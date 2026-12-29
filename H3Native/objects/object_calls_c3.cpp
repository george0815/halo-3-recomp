// More small functions from many places: the menus, effects, cutscenes, memory, animations, what actors want, vehicles,
// settings, the picture's frame.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/string_names.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"

#include <cstdint>
#include <initializer_list>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(8208B288, menu_page_find_for_controller);
H3_GAME_FUNCTION(8208B4F8, game_end_should_start);
H3_GAME_FUNCTION(8208B8E8, screen_close_current);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820B4560, actor_has_weapon_that_shoots);
H3_GAME_FUNCTION(820C3C40, prop_has_vehicle);
H3_GAME_FUNCTION(820DD8D8, motor_slot_interrupt);
H3_GAME_FUNCTION(820E0ED0, biped_turn_on_ground);
H3_GAME_FUNCTION(820EDA90, animation_part_frame);
H3_GAME_FUNCTION(820F0D58, unit_update_boosting_flag);
H3_GAME_FUNCTION(820F0E68, vehicle_steer_towards);
H3_GAME_FUNCTION(82151DF0, render_set_view_part);
H3_GAME_FUNCTION(82152178, device_set_rectangle);
H3_GAME_FUNCTION(82152328, device_set_camera);
H3_GAME_FUNCTION(82152610, particle_system_lists_build);
H3_GAME_FUNCTION(8218E800, rectangle2d_scale);
H3_GAME_FUNCTION(82198EF8, scenario_object_name_find);
H3_GAME_FUNCTION(8221D818, block_release_resources);
H3_GAME_FUNCTION(8221FB88, object_visit_what_it_shows);
H3_GAME_FUNCTION(8221FCC0, object_definition_visit);
H3_GAME_FUNCTION(8222D830, part_reader_next);
H3_GAME_FUNCTION(822388A0, effect_part_next_phase);
H3_GAME_FUNCTION(822402A0, screen_get_letterbox);
H3_GAME_FUNCTION(822DFC60, shared_store_create);
H3_GAME_FUNCTION(822FBBA0, effect_color_block_get);
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);
H3_GAME_FUNCTION(82301B60, pose_mix_animation);
H3_GAME_FUNCTION(82302918, node_masks_combine);
H3_GAME_FUNCTION(8234B158, weapon_can_be_dual_wielded);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(82366800, vehicle_throttle_speed_get);
H3_GAME_FUNCTION(823FDBD8, system_session_update_players);
H3_GAME_FUNCTION(823FE4A8, session_descriptions_count_ready);
H3_GAME_FUNCTION(82482628, online_request_get_next);
H3_GAME_FUNCTION(82482A48, triple_value_get);
H3_GAME_FUNCTION(82488B10, screen_update_aspect_scale);
H3_GAME_FUNCTION(82491048, pause_menu_open);
H3_GAME_FUNCTION(8249BA60, display_get_anchor_matrix);
H3_GAME_FUNCTION(8249C6E8, chud_piece_animate);
H3_GAME_FUNCTION(8249D718, rectangle_from_center_extents);
H3_GAME_FUNCTION(8249EC38, chud_widget_get_matrix);
H3_GAME_FUNCTION(82501738, actor_squad_has_low_rank_member);
H3_GAME_FUNCTION(8258DEF0, memory_move);

namespace
{
    namespace actions = h3::native::actions;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::cseries::whole_numbers::ShiftLeft;
    using h3::native::Call;
    using h3::native::GuestFrame;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kZero = 0x8202251C;  // 0.0
    constexpr uint32_t kOne = 0x820221FC;  // 1.0
    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    // Reads a 16-bit number that can be below 0
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    // Reads an 8-bit number that can be below 0
    int32_t Byte(uint32_t address) { return int8_t(Load8(address)); }
    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }
    void Store64(uint32_t address, uint64_t value) { h3::GuestRef<uint64_t>(address) = value; }
    void StoreFloat(uint32_t address, double value) { h3::GuestRef<float>(address) = float(value); }
    // An element of a data array of `size` bytes each.
    uint32_t Element(uint32_t array, uint32_t handle, uint32_t size)
    {
        return Load32(array + 68) + (handle & 0xFFFF) * size;
    }
    // An element of one of the game's tables: which slot has the table, which element, and how large each one is
    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }
    uint32_t Actor(const PPCContext& ctx, uint32_t actor) { return TlsElement(ctx, tls::kActors, actor, 2700); }
    // An object's entry in the table of all objects: 16 bytes, with its type at +3 and the address of its data at +12
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    // An object's data: where it is, how fast it moves, what it belongs to, and so on
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }
    // The structure bsp tag of a scenario's bsp.
    uint32_t Bsp(uint32_t bsp) { return objects::RawTagAddress(Load32(Load32(Load32(kScenario) + 24) + bsp * 108 + 12)); }
    // The element that a handle names, or 0 when it no longer exists
    uint32_t DataAt(uint32_t array, uint32_t handle)
    {
        // Outside the array
        if (handle == kNone || int32_t(handle & 0xFFFF) >= int32_t(Load32(array + 56)))
            return 0;
        uint32_t element = Load32(array + 68) + (handle & 0xFFFF) * Load32(array + 36);
        // The upper half of a handle has to be the element's number, or it is an old handle
        int32_t salt = Short(element);
        return salt != 0 && salt == int32_t(handle) >> 16 ? element : 0;
    }

    // An interface's child (+28 the list's iterator, +40 the next of one) of a kind (+8) and name (+64), the direct
    // ones before theirs.
    uint32_t FindChild(PPCContext& ctx, uint8_t* base, uint32_t parent, uint32_t kind, uint32_t name)
    {
        // It is the one itself
        if (Load32(parent + 8) == kind && Load32(parent + 64) == name)
            return parent;
        // First only the direct children, then their children (the function calls itself for each)
        for (bool deep : {false, true})
            for (uint32_t child = Call(ctx, base, triple_value_get, parent + 28), found = 0; child != 0;)
            {
                // In the second round each child looks through its own children
                if (deep)
                    found = FindChild(ctx, base, child, kind, name);
                else if (Load32(child + 8) == kind && Load32(child + 64) == name)
                    found = child;
                child = Call(ctx, base, triple_value_get, child + 40);
                if (found != 0)
                    return found;
            }
        return 0;
    }
}

// Finds an element inside an element of the menu. See FindChild above.
//   In:  r3 element; r4 kind; r5 name (a string id)
//   Out: r3 = the element, or 0
// (name unconfirmed)
H3_REPLACE_INT(8248BFA0, widget_find_child, {
    return FindChild(ctx, base, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
})

// Goes on to the next of up to four clusters (small areas of the level) an object is in.
//   In:  r3 cursor {+4 the clusters, +12 where we are}
//   Out: r3 is what the last function left, or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(8222D758, cluster_iterator_next_cluster, {
    uint32_t iterator = ctx.r3.u32, index = Load32(iterator + 12);
    if (index >= 4)
        return 0;
    uint32_t reference = Load16(Load32(iterator + 4) + index * 2);
    // Each has a BSP in its upper byte and a cluster in its lower
    int32_t bsp = int8_t(uint8_t(reference >> 8));
    if (bsp == -1)
        return 0;
    Store32(iterator + 8, uint32_t(bsp));
    uint32_t structure = Bsp(uint32_t(bsp));
    Store32(iterator + 16, structure);
    // 220 bytes for each cluster of the BSP
    uint32_t cluster = Load32(structure + 184) + (reference & 0xFF) * 220;
    Store32(iterator + 20, cluster);
    // And 76 bytes for its list of what is to be drawn
    uint32_t instances = Load32(Load32(iterator + 16) + 744) + uint32_t(Short(cluster + 156)) * 76;
    Store32(iterator + 24, instances);
    uint32_t count = Load32(instances + 52);
    Store32(iterator + 12, index + 1);
    Store32(iterator + 28, count);
    return Call(ctx, base, part_reader_next, iterator);
})

// Has an effect jump to one of its events (an effect is a list of events that follow each other).
//   In:  r3 effect; r4 event
//   Out: r3 is what sub_822388A0 left, or the effect
// (name unconfirmed)
H3_REPLACE_INT(82235650, effect_set_event, {
    uint32_t handle = ctx.r3.u32, event = ctx.r4.u32, effect = DataAt(objects::TlsSlot(ctx, tls::kEffects), handle);
    int32_t index = int16_t(uint16_t(event));
    // It is gone, or has no such event
    if (effect == 0 || index < 0 || index >= int32_t(Load32(objects::RawTagAddress(Load32(effect + 8)) + 44)))
        return handle;
    uint32_t location = TlsElement(ctx, tls::kEffectEvents, Load32(effect + 72), 20);
    // A new one: 251 turns flag 4 off
    if (int32_t(Load8(location + 3)) != index)
        Store8(location + 2, Load8(location + 2) & 251u);
    Store8(location + 3, event);
    Store8(location + 2, Load8(location + 2) | 1u);
    return Call(ctx, base, effect_part_next_phase, handle, Load32(effect + 72));
})

// Has everything loaded that will be seen in a shot of a cutscene.
//   In:  r3 the scene's definition {+60 how many objects, +64 the objects}; r4 which shot; r6 who collects it
//   Out: r3 is what the last function left, or the scene
// (name unconfirmed)
H3_REPLACE_INT(822413A0, cinematic_objects_mark_resources, {
    uint32_t scene = ctx.r3.u32, shot = objects::ShiftBit(ctx.r4.u32), resources = ctx.r6.u32, result = scene;
    for (int32_t i = 0; i < int32_t(Load32(scene + 60)); i++)
    {
        uint32_t entry = Load32(scene + 64) + uint32_t(i) * 116;
        // Each object says with one bit for each shot whether it is in it
        if ((Load32(entry + 76) & shot) == 0)
            continue;
        // The cutscene makes this one itself: go by its definition
        if ((Load32(entry + 72) & 3) == 0)
        {
            result = Call(ctx, base, object_definition_visit, resources, Load32(entry + 68));
            continue;
        }
        // This one is the level's own: find it by name
        int32_t name = int16_t(uint16_t(Call(ctx, base, scenario_object_name_find, Load32(kScenario), entry)));
        uint32_t object = name >= 0 && name < 2048 ? Load32(objects::TlsSlot(ctx, tls::kNamedObjects) + uint32_t(name) * 4) : kNone;
        result = Call(ctx, base, object_visit_what_it_shows, resources, object);
    }
    return result;
})

// Sets up a heap (memory that is given out in pieces) in a fixed block of 0xC8000 bytes: 800 KB.
//   In:  nothing
//   Out: r3 is what the setup function left
// (name unconfirmed)
H3_REPLACE_INT(8225E680, static_heap_initialize, {
    constexpr uint32_t kHeap = kPhysicsMemory + 0x3AA4A0, kBuffer = kPhysicsMemory + 0x3AB9A8;
    // The first time
    if (Load32(kBuffer) == 0)
    {
        Store32(kBuffer + 4, 0xC8000);
        Store32(kBuffer, kPhysicsMemory + 0x3AB9B0);
    }
    // Begin at a multiple of 16 bytes
    uint32_t buffer = Load32(kBuffer), size = Load32(kBuffer + 4), padding = (0u - buffer) & 15;
    uint32_t newSharedStore = Call(ctx, base, shared_store_create, kHeap, buffer + padding, size - padding);
    // A C++ object begins with the address of its table of functions
    Store32(kHeap, 0x82002110);  // its functions
    Store32(kPhysicsMemory + 0x3AB9A0, kHeap);
    return newSharedStore;
})

// Moves a block of a cache to another place in memory, to close a gap.
//   In:  r3 cache; r4 which block; r5 from which page; r6 to which page
//   Out: r3 is what the last function left, or the cache
// (name unconfirmed)
H3_REPLACE_INT(822ACB98, cache_block_move, {
    uint32_t cache = ctx.r3.u32, block = ctx.r4.u32, from = ctx.r5.u32, to = ctx.r6.u32, pages = Load32(cache + 12);
    uint32_t shift = Load32(pages + 60), element = Element(Load32(cache), block, 20), result = cache;
    // Shifting to the left multiplies by the size of a page, which is a power of 2
    uint32_t size = ShiftLeft(Load32(Element(Load32(pages + 112), block, 24) + 4), shift), start = Load32(cache + 16);
    from = start + ShiftLeft(from, shift);
    to = start + ShiftLeft(to, shift);
    // In use: tell its user first
    if (Load8(element + 3) >= 3)
        result = Call(ctx, base, block_release_resources, Load32(Load32(cache + 52)), block);
    // It is loaded: move what is in it
    if (Load8(element + 3) == 3)
        result = Call(ctx, base, memory_move, to, from, size);
    Store32(element + 12, to);
    Store32(element + 16, size);
    return result;
})

// Gives where the first part of an element of the player's display is, and how it is turned.
//   In:  r3 passed on; r4 element; r5 matrix, which is multiplied
//   Out: r3 = 1, or 0 when it can't be seen
// (name unconfirmed)
H3_REPLACE_INT(8249B830, gui_model_node_matrix, {
    uint32_t model = ctx.r4.u32, matrix = ctx.r5.u32, animation = Load32(model + 12), first = Load32(animation + 24);
    // It has no parts
    if (Load32(animation + 20) == 0 || first == 0)
        return 0;
    // Room on the stack for the places of all nodes, and for what the animation says
    GuestFrame buffer(ctx, base, 6416 - 80);
    uint32_t local = buffer.Address(0), spec = buffer.Address(64);
    if ((Call(ctx, base, display_get_anchor_matrix, ctx.r3.u32, model, uint32_t(Load16(first)), local) & 0xFF) == 0)
        return 0;
    for (uint32_t i = 52; i < 68; i += 4)
        StoreFloat(spec + i, Real(kZero));
    Store32(spec + 44, kNone);
    Call(ctx, base, rectangle_from_center_extents, first, spec);
    // Pretend for a moment that this part is the present one, and put it back afterwards
    uint32_t saved = Load32(model + 16);
    Store32(model + 16, Load32(model + 12));
    Call(ctx, base, chud_piece_animate, model, local, spec, 0u);
    Store32(model + 16, saved);
    Call(ctx, base, chud_widget_get_matrix, spec, matrix);
    Call(ctx, base, matrix4x3_multiply, local, matrix, matrix);
    return 1;
})

// Whether an actor wants to stand and shoot at its target. It has to see it well enough.
//   In:  r3 actor {+1196 target}
//   Out: r3 = 3 or 0
// (name from the game's own list of behaviors: "fight")
H3_REPLACE_INT(82533278, behavior_fight_wants, {
    uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor);
    // It has to be one that can
    if ((Call(ctx, base, actor_has_weapon_that_shoots, actor) & 0xFF) == 0
        && (Call(ctx, base, actor_squad_has_low_rank_member, actor) & 0xFF) == 0) return 0;
    // Whom does it fight against?
    uint32_t target = Load32(data + 1196);
    if (target == kNone)
        return 0;
    uint32_t reference = TlsElement(ctx, tls::kPropReferences, target, 60);
    // It must know where it is (1 and 2), and see it well enough. (>> 4 takes the upper half of the byte)
    if (Byte(reference + 28) < 1 || Byte(reference + 28) > 2 || Byte(reference + 30) >> 4 < (Load8(data + 822) == 0 ? 2 : 1))
        return 0;
    // Not somebody in a vehicle
    return (Call(ctx, base, prop_has_vehicle, target) & 0xFF) == 0 ? 3u : 0u;
})

// Plays the events (footsteps, sounds) an animation has between two moments, which are given as parts of its
// length.
//   In:  r3 channel; r4 animation; r5 and r8 the channels it is mixed from and with, or 0; r9 what to call for each
//        event, or 0; r10 passed on; f1 from; f2 to
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(822FB6B8, animation_channel_process_events, {
    uint32_t channel = ctx.r3.u32, animation = ctx.r4.u32, callback = ctx.r9.u32, data = ctx.r10.u32, before = ctx.r8.u32;
    double from = ctx.f1.f64, to = ctx.f2.f64;
    GuestFrame buffer(ctx, base, 144);
    uint32_t blended = buffer.Address(48);
    // Which bones does it move? Only the events for those count
    uint32_t result = Call(ctx, base, effect_color_block_get, channel);
    result = Call(ctx, base, node_masks_combine, result, before, blended);
    if ((result & 0xFF) == 0)
        blended = 0;
    uint32_t tag = Load32(channel);
    // Nobody wants to know
    if (callback == 0)
        return result;
    uint32_t frames = Call(ctx, base, animation_graph_get_animation, objects::RawTagAddress(tag), animation);
    ctx.f1.f64 = from;
    Store32(buffer.Address(32), 1);
    // Which frame is that? The answer is left in f1, for the next call
    Call(ctx, base, animation_part_frame, frames);
    ctx.f2.f64 = to;
    ctx.f3.f64 = ctx.f4.f64 = Real(kZero);
    Store8(buffer.Address(7), 0);
    return Call(ctx, base, pose_mix_animation, tag, animation, callback, 0u, 0u, blended, data, 1u);
})

// Has a unit drop its second weapon if the two can't be held together.
//   In:  r3 unit {+602 and +603 which weapons are in its hands, +608 the four weapons}
//   Out: r3 is what the last function left, or the unit
// (name unconfirmed)
H3_REPLACE_INT(8232E278, unit_check_dual_weapons, {
    uint32_t unit = ctx.r3.u32, data = Data(ctx, unit);
    // It doesn't have two. (255 is -1 in 8 bits)
    if (Load8(data + 602) == 255 || Load8(data + 603) == 255)
        return unit;
    // +608 is 152 words
    uint32_t first = Load32(data + uint32_t(Byte(data + 602) + 152) * 4);
    uint32_t second = Load32(data + uint32_t(Byte(data + 603) + 152) * 4);
    if ((Call(ctx, base, weapon_can_be_dual_wielded, first) & 0xFF) != 0)
        if (uint32_t canBeDualWielded = Call(ctx, base, weapon_can_be_dual_wielded, second); (canBeDualWielded & 0xFF) != 0)
            return canBeDualWielded;
    // 47 says why
    return Call(ctx, base, unit_begin_plain_task, unit, actions::kSecondaryWeaponDrop);
})

// Stops some of what a unit does at the moment: the slots that use certain channels (parts of the body).
//   In:  r3 unit; r4 which channels, one bit each; r5 0, or: only the slots that use no other channels than these
//   Out: r3 is what the last function left, or the unit
// (name unconfirmed)
H3_REPLACE_INT(82355A60, motor_stop_slots, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object), result = object;
    // +354 says where the object keeps them, 28 bytes each {.., +24 which channels it uses, +26 1 = it plays}
    uint32_t kinds = ctx.r4.u32, functions = data + uint32_t(Short(data + 354));
    int32_t within = int16_t(uint16_t(ctx.r5.u32));
    for (uint32_t i = 0; i < 4; i++)
    {
        uint32_t function = functions + i * 28;
        // Nothing plays here
        if (Load32(function) == kNone || Load32(function + 8) == kNone || Load8(function + 26) == 0)
            continue;
        int32_t flags = Short(function + 24);
        // Does it use one of the wanted channels, and no other than allowed?
        if (int16_t(uint16_t(kinds & uint32_t(flags))) != 0 && (within == 0 || (flags & ~within) == 0))
            result = Call(ctx, base, motor_slot_interrupt, object, function, 1u);
    }
    return result;
})

// Steers a Chopper: how far to turn its wheel, and how fast to go.
//   In:  r3 its state {+12, +48, +58}; r4 the vehicle
//   Out: r3 is what sub_820F0E68 left
// (name unconfirmed)
H3_REPLACE_INT(82377540, chopper_update_steering, {
    uint32_t input = ctx.r3.u32, vehicle = ctx.r4.u32, data = Data(ctx, vehicle);
    uint32_t definition = Load32(objects::RawTagAddress(Load32(data)) + 884);
    GuestFrame buffer(ctx, base, 96);
    Call(ctx, base, unit_update_boosting_flag, vehicle, 0u);
    // How fast does it want to go? The answer is left in f1
    Call(ctx, base, vehicle_throttle_speed_get, vehicle);
    ctx.f2.f64 = Real(kZero);
    // The function has more arguments than registers; the rest go over the stack
    Store8(buffer.Address(15), Load8(input + 12) == 0 ? 1 : 0);
    Store32(buffer.Address(28), input + 48);
    Store32(buffer.Address(4), 0);
    Store8(buffer.Address(23), 0);
    Store32(buffer.Address(36), 0);
    Store32(buffer.Address(44), 0);
    uint32_t result = Call(ctx, base, vehicle_steer_towards, vehicle, data + 96, data + 108, data, vehicle, definition, definition + 8, 0u);
    // The driver pulls the handbrake: flag 11
    Store8(input + 58, Load32(Data(ctx, vehicle) + 392) >> 11 & 1);
    return result;
})

// Works out how far a biped leans into its turn.
//   In:  r3 biped
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(8238A788, biped_update_lean, {
    uint32_t biped = ctx.r3.u32, data = Data(ctx, biped), tag = objects::RawTagAddress(Load32(data));
    uint32_t state = data + uint32_t(Short(data + 358)), time = Load32(data + 1224);
    // Not for a while after a landing, or something like it
    if (int32_t(time) > 0)
    {
        StoreFloat(state + 16, Real(kZero));
        return 0;
    }
    // How strongly? By the definition, or a fixed number while flag 8 is on
    ctx.f1.f64 = Real((Load32(data + 392) & 8) != 0 ? kZero + 26320 : tag + 876);
    Call(ctx, base, biped_turn_on_ground, biped, tag + 1040, data + 400, data + 496, time, state + 16);
    return 0;
})

// Sends a player's own data to Xbox Live when it has changed.
//   In:  r3 state {+0 session, +19053 sent before, +19054 waiting}
//   Out: r3 = 1 when nothing was sent, else what the send function left
// (name unconfirmed)
H3_REPLACE_INT(823CBBB0, user_storage_flush, {
    uint32_t state = ctx.r3.u32, session = Load32(state);
    // Nothing is waiting, or there is no session
    if (Load8(state + 19054) == 0 || session == 0)
        return 1;
    uint32_t user = Load32(session + 0x682F0);
    // The first time wait until the connection is ready
    if (Load8(state + 19053) == 0 && user != kNone
        && (Load32(kSystemSessionTasks + 16 + user * 1592) >> 1 & 1) != 0
        && Call(ctx, base, session_descriptions_count_ready) != 1)
        return 1;
    uint32_t result = Call(ctx, base, system_session_update_players, Load32(session + 0x682F0), state);
    Store8(state + 19053, 1);
    Store8(state + 19054, 0);
    return result;
})

// Prepares to draw the player's display and the menus: the part of the screen, and the camera.
//   In:  r3 view {+4 and +140 camera, +52 rectangle, +10688 which player}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8244CDC0, interface_view_begin, {
    uint32_t view = ctx.r3.u32, state = objects::TlsSlot(ctx, tls::kCinematics);
    GuestFrame buffer(ctx, base, 64);
    uint32_t window = buffer.Address(0), rectangle = buffer.Address(8);
    Store64(window, ppc::Load64(view + 52));
    // In a cutscene without the black bars of a wide picture the rectangle is smaller
    if (state != 0 && Load8(state + 5) != 0 && Load8(0x8272CD3F) != 0)
    {
        Call(ctx, base, screen_get_letterbox, window, buffer.Address(16), rectangle);
        Call(ctx, base, screen_update_aspect_scale);
        Store64(rectangle, ppc::Load64(kPictureScale));
        Call(ctx, base, rectangle2d_scale, window, rectangle);
    }
    // A rectangle has four numbers of 16 bits: 64 bits together
    uint64_t scaled = ppc::Load64(window), whole = ppc::Load64(view + 52);
    Store64(rectangle, whole);
    ctx.f2.f64 = Real(kOne);
    ctx.f1.f64 = Real(kOne + 800);
    Call(ctx, base, render_set_view_part, rectangle);
    // Remember both, for all who draw later
    Store64(kDrawnArea + 8, whole);
    Call(ctx, base, device_set_rectangle, window);
    Store64(kDrawnArea, scaled);
    Call(ctx, base, device_set_camera, view + 4, view + 140);
    return Call(ctx, base, particle_system_lists_build, Load32(view + 10688));
})

// Keeps the loading screen up to date: opens it, closes it, and notes how far loading is.
//   In:  nothing
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8246F498, loading_screen_update, {
    double progress = Real(kZero);
    // 255 stands for "no certain player". The element that is looked for has the name "title"
    if (uint32_t window = Call(ctx, base, menu_page_find_for_controller, 255u); window != 0)
        if (uint32_t widget = FindChild(ctx, base, window, 0, names::kTitle); widget != 0)
            progress = Real(widget + 112);
    StoreFloat(0x828C4944, progress);
    // It isn't needed: close it
    if ((Call(ctx, base, game_end_should_start, 0u) & 0xFF) == 0)
        return Call(ctx, base, screen_close_current, 255u);
    // It is there already
    if (uint32_t window = Call(ctx, base, menu_page_find_for_controller, 255u); window != 0)
        if (uint32_t found = Call(ctx, base, online_request_get_next, kMenus, 4u, window); found != 0)  // lists of what the menu shows
            return found;
    // Open it
    return Call(ctx, base, pause_menu_open, 255u, 0u);
})
