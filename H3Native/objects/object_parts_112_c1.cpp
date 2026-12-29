// More small functions from many places: loading maps, hitting models, light on surfaces, sound channels, walking around
// obstacles, vibration, sessions, curves for animations, contacts in the physics, starting animations of the player's arms.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/variables_players.h"
#include "types/variables_sound.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

namespace motor_tasks = h3::native::motor_tasks;

H3_GAME_FUNCTION(82080668, game_time_paused);
H3_GAME_FUNCTION(82080800, controller_set_vibration);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(8209E5D0, collision_bsp_test_line);
H3_GAME_FUNCTION(8209EFA0, unit_control_flags_pack);
H3_GAME_FUNCTION(8209F098, ray_intersects_sphere);
H3_GAME_FUNCTION(8209F170, collision_test_object_list);
H3_GAME_FUNCTION(8209F8F0, mapped_bytes_set);
H3_GAME_FUNCTION(8209F9D0, model_section_iterator_next);
H3_GAME_FUNCTION(8209FB10, matrix4x3_inverse_transform_point);
H3_GAME_FUNCTION(8209FBF0, matrix4x3_inverse_transform_vector);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820C8AD8, segments_come_near);
H3_GAME_FUNCTION(820CB690, actor_get_squad_role_value);
H3_GAME_FUNCTION(820CB910, actor_get_target_morph_form);
H3_GAME_FUNCTION(820CB988, actor_mobility_get);
H3_GAME_FUNCTION(820CBA08, firing_places_begin);
H3_GAME_FUNCTION(820CBDB0, ai_group_iterator_next);
H3_GAME_FUNCTION(820D5E80, bit_iterator_next);
H3_GAME_FUNCTION(820DCD10, record44_reset);
H3_GAME_FUNCTION(820E61D0, unit_state_ask_at_32);
H3_GAME_FUNCTION(82102A20, animation_record_pick_next_all);
H3_GAME_FUNCTION(82103460, resources_make_room);
H3_GAME_FUNCTION(82106280, physics_contact_add);
H3_GAME_FUNCTION(821067C0, surface_get_material);
H3_GAME_FUNCTION(82112470, object_is_affected_by_phantom_volumes);
H3_GAME_FUNCTION(8211BF10, actor_add_area_places);
H3_GAME_FUNCTION(821205D0, object_animation_find_kind);
H3_GAME_FUNCTION(821214B0, animation_search_modes);
H3_GAME_FUNCTION(82137AA8, recording_use_ended);
H3_GAME_FUNCTION(82137BD8, decoder_get_status);
H3_GAME_FUNCTION(821394C0, channel_stop_voice);
H3_GAME_FUNCTION(8213D038, sound_fade_is_audible);
H3_GAME_FUNCTION(821BB850, object_update_fixed_state);
H3_GAME_FUNCTION(821BBFC8, object_definition_can_create_havok_component);
H3_GAME_FUNCTION(821BE128, physics_make_room);
H3_GAME_FUNCTION(821F39B8, map_copy_is_off);
H3_GAME_FUNCTION(821F4460, map_get_importance_of_copy);
H3_GAME_FUNCTION(821F44C8, map_get_importance_of_waiting);
H3_GAME_FUNCTION(821F46E8, map_copy_failure_find);
H3_GAME_FUNCTION(821F56E0, map_file_find);
H3_GAME_FUNCTION(821F5CA8, map_name_make_path);
H3_GAME_FUNCTION(82250618, physics_body_record_new);
H3_GAME_FUNCTION(82250708, body_choose_how_it_moves);
H3_GAME_FUNCTION(82251F00, physics_object_set_moving);
H3_GAME_FUNCTION(8228E698, weapon_animation_start);
H3_GAME_FUNCTION(822A6A28, tone_curve_get);
H3_GAME_FUNCTION(822E0678, physics_memory_part_in_use);
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(823B3190, session_update_map_loading);
H3_GAME_FUNCTION(823B38D8, session_update_own_players);
H3_GAME_FUNCTION(823B5630, network_session_report_frame_rate);
H3_GAME_FUNCTION(824F86A8, actor_list_obstacles);
H3_GAME_FUNCTION(82503138, actor_change_squad);
H3_GAME_FUNCTION(8251A030, actor_set_vehicle_to_enter);
H3_GAME_FUNCTION(8254E638, actor_find_squad_to_join);
H3_GAME_FUNCTION(8255A1B8, actor_set_conversation_target);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F280, game_strncmp);  // strncmp

namespace
{
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    // Reads a 16-bit number that can be below 0
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    // An object's entry in the table of all objects: 16 bytes, with its type at +3 and the address of its data at +12
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    // An object's data: where it is, how fast it moves, what it belongs to, and so on
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }

    // An element of the data array at `array`, `size` bytes each.
    uint32_t Element(uint32_t array, uint32_t handle, uint32_t size)
    {
        return Load32(array + 68) + (handle & 0xFFFF) * size;
    }

    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }
    void StoreFloat(uint32_t address, double value) { h3::GuestRef<float>(address) = float(value); }

    bool True(uint32_t result) { return (result & 0xFF) != 0; }

    // An element of one of the game's tables: which slot has the table, which element, and how large each one is
    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }

    uint32_t Actor(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, tls::kActors, handle, 2700); }

    // The network session the manager (0x82F11308) has, in any state but 0, or 0.
    uint32_t LiveSession()
    {
        if (Load8(kLifeCycle) == 0)  // the network games: whether there are any, +88 the first
            return 0;
        uint32_t session = Load32(kLifeCycle + 88);
        return Load32(session + 0x679F8) != 0 ? session : 0;
    }

    // A signed 3-bit count in a halfword's bits (from `shift` up), and the halfword with it one less.
    // Moving up and down again leaves the 3 bits, and fills the rest with the sign
    int32_t Count3(uint32_t value, uint32_t shift) { return int32_t(value << (29 - shift)) >> 29; }
    uint32_t OneLess3(uint32_t value, uint32_t shift)
    {
        uint32_t mask = 7u << shift;
        return (value & ~mask) | ((value - (1u << shift)) & mask);
    }

    // A network session in the states 4 to 9 with its parameter (+20272 flag 1).
    bool SessionHasParameter(uint32_t session)
    {
        uint32_t state = Load32(session + 0x679F8);
        // States 4 to 9: the session is there, and has said which map or game it wants
        return state >= 4 && state < 10 && (Load32(session + 20272) & 1) != 0;
    }

    // The object that a physics body belongs to: first to the outermost body, and from there to the object
    uint32_t BodyOwner(uint32_t body)
    {
        // Shapes can be inside of others: go to the outermost
        while (Load32(body + 12) != 0)
            body = Load32(body + 12);
        // Kind 1 is a body of its own; a byte says how far before or after this its owner's data is
        return Load8(body + 24) == 1 ? body + uint32_t(int32_t(int8_t(Load8(body + 16)))) : 0;
    }
}

// Tells how far a map has been loaded. The game copies maps from the disc to the hard disk while one is in the
// menus.
//   In:  r3 the map's name
//   Out: r3 = 0 (not at all), 1 (it waits), 2 (it is being copied), 3 (it is there), 4 (enough is there to start)
// (name unconfirmed)
H3_REPLACE_INT(82081E90, map_get_load_state, {
    uint32_t name = ctx.r3.u32;
    GuestFrame frame(ctx, base, 272);
    // Is it one of those that are always there?
    uint32_t path = frame.Address(0);
    Store8(path, 0);
    Call(ctx, base, map_name_make_path, name, path);
    if (Call(ctx, base, map_file_find, path) != kNone)
        return 3;
    uint32_t copy = Call(ctx, base, map_copy_failure_find, name);
    // Copied as far as state 3
    if (copy != 0 && int32_t(Load32(copy + 260)) >= 3)
        return 4;
    if (Call(ctx, base, map_get_importance_of_copy, name) != kNone)
        return 2;
    // Nothing is copied now
    if (True(Call(ctx, base, map_copy_is_off)))
        return 0;
    return Call(ctx, base, map_get_importance_of_waiting, name) != kNone ? 1u : 0u;
})

// Tests whether a line (a bullet's way) hits an object's collision model, and gives the nearest hit.
//   In:  r3 the model as it is now {+4 to +12 which parts, +16 bones (52 bytes each)}; r4 flags; r5 where the line
//        begins; r6 how far it goes; r7 where to put the hit {surface, bone, region, how far (0 to 1)}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8209F7F8, collision_model_test_vector, {
    uint32_t instance = ctx.r3.u32, flags = ctx.r4.u32, point = ctx.r5.u32, vector = ctx.r6.u32, hit = ctx.r7.u32, found = 0;
    GuestFrame frame(ctx, base, 160);
    uint32_t iterator = frame.Address(48), localPoint = frame.Address(32), localVector = frame.Address(16);
    // A very large number, so that the first hit is nearer
    StoreFloat(hit + 8, Real(0x82021694));
    Call(ctx, base, mapped_bytes_set, iterator, Load32(instance + 4), Load32(instance + 8), Load32(instance + 12));
    // Each part of the model belongs to a bone
    while (True(Call(ctx, base, model_section_iterator_next, iterator)))
    {
        uint32_t place = Load32(iterator + 20), node = place & 0xFF;
        // The line as seen from the bone: so the part itself needn't be moved
        Call(ctx, base, matrix4x3_inverse_transform_point, Load32(instance + 16) + node * 52, point, localPoint);
        Call(ctx, base, matrix4x3_inverse_transform_vector, Load32(instance + 16) + node * 52, vector, localVector);
        // Only hits that are nearer than the last one count
        ctx.f1.f64 = Real(hit + 8);
        Store32(frame.Address(4), hit + 8);  // stack argument
        if (!True(Call(ctx, base, collision_bsp_test_line, flags, Load32(iterator + 24), 0u, 0u, 0u, localPoint, localVector)))
            continue;
        Store32(hit, place);
        found = 1;
        Store16(hit + 4, node);
        Store16(hit + 6, place >> 24);
    }
    return found;
})

// Finds the light on a surface of the level, or of a piece that is built into it many times (an "instance").
//   In:  r3 where to put it; r4 which BSP; r5, r6 passed on; r7 the instance, or -1
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821066C8, lightmap_sample_for_surface, {
    uint32_t out = ctx.r3.u32, structure = ctx.r4.u32, a = ctx.r5.u32, b = ctx.r6.u32, instance = ctx.r7.u32, bsp;
    // Each thread has a list of its own of the level's collision data (256 bytes)
    uint32_t thread = kStructureTable + objects::TlsSlot(ctx, tls::kThreadIndex) * 256;
    // The level itself
    if (instance == kNone)
        bsp = Load32(thread + structure * 4);
    else
    {
        // From the scenario to the BSP, there to the instance (120 bytes each), and that says which definition it
        // has (184 bytes each)
        uint32_t tag = Load32(Load32(Load32(kScenario) + 24) + structure * 108 + 12);  // the level's definition (the "scenario")
        uint32_t entry = Load32(objects::RawTagAddress(tag) + 436) + instance * 120;
        bsp = Load32(thread + structure * 12 + 68) + uint32_t(Short(entry + 52)) * 184 + 20;
    }
    Call(ctx, base, surface_get_material, out, structure, bsp, a, b, instance);
    return out;
})

// Frees a channel (one of the sounds the hardware can play at once), if its sound has ended.
//   In:  r3 channel {+0 state and how many pieces wait, +2 flags, +12 voice}; r4 1 to stop it now
//   Out: r3 = 1, or 0 when it still plays
// (name unconfirmed)
H3_REPLACE_INT(82137FE8, sound_channel_try_release, {
    uint32_t channel = ctx.r3.u32, now = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, decoder_get_status, Load32(channel + 12), frame.Address(0));
    // It still plays, and may go on
    if ((Load8(frame.Address(0)) & 7) != 0 && !True(now))
        return 0;
    Call(ctx, base, channel_stop_voice, channel);
    Store16(channel, Load16(channel) & 0xFFF);
    // Give the pieces back that wait. Their number is in 3 of the bits
    while (Count3(Load16(channel), 6) > 0)
    {
        Call(ctx, base, recording_use_ended, Load32(channel + uint32_t(Count3(Load16(channel), 6)) * 4));
        Store16(channel, OneLess3(Load16(channel), 6));
    }
    // All bits except 1, 4 and 0x40
    Store16(channel + 2, Load16(channel + 2) & ~0x45u);
    return 1;
})

// Tests whether nothing stands in an actor's way in one direction.
//   In:  r3 actor; r4 an obstacle that doesn't count; r5 from where; r6 how far; r7 where to put the obstacle, or 0
//   Out: r3 = 1 when the way is clear, else 0
// (name unconfirmed)
H3_REPLACE_INT(820C8960, actor_path_is_clear, {
    uint32_t actor = ctx.r3.u32, ignored = ctx.r4.u32, point = ctx.r5.u32, vector = ctx.r6.u32, out = ctx.r7.u32;
    uint32_t clear = 1, obstacle = kNone;
    GuestFrame frame(ctx, base, 1360);
    uint32_t obstacles = frame.Address(0);
    // Gather the obstacles nearby, 32 at most (40 bytes each)
    int32_t count = int16_t(Call(ctx, base, actor_list_obstacles, actor, 32u, obstacles));
    for (int32_t i = 0; i < count; ++i)
    {
        uint32_t entry = obstacles + uint32_t(i) * 40, hit;
        if (Load32(entry + 32) == ignored)
            continue;
        ctx.f1.f64 = Real(entry + 36);
        // Its shape is a ball, or a pill (a cylinder with round ends)
        if (Load8(entry) == 0)
            hit = Call(ctx, base, segments_come_near, point, vector, entry + 4, entry + 16);
        else
            hit = Call(ctx, base, ray_intersects_sphere, point, vector, entry + 4);
        // Something is in the way: remember what, and stop looking
        if (!True(hit))
            continue;
        clear = 0;
        obstacle = Load32(entry + 28);
        break;
    }
    if (out != 0)
        Store32(out, obstacle);
    return clear;
})

// Tells how scarce the memory of the physics gets. The physics library (Havok) takes its memory from three pools.
//   In:  nothing
//   Out: r3 = 0 (enough) to 3 (nothing left)
// (name unconfirmed)
H3_REPLACE_INT(821034F0, physics_memory_get_pressure, {
    // Two of the three count as full as soon as their count at +2616 is above 0
    auto waiting = [](uint32_t pool) { return pool != 0 && int32_t(Load32(pool + 2616)) > 0 ? 3u : 0u; };
    uint32_t first = waiting(Load32(kPhysicsStoreSecond + 8)), second = waiting(Load32(kPhysicsStoreSecond + 4)), pool = Load32(kPhysicsStoreSecond),
        level = 0;
    if (pool != 0)
    {
        constexpr uint32_t kLimits = 0x8202B1FC;  // three limits in a row
        Call(ctx, base, physics_memory_part_in_use, pool);
        // How full is the third? There are three limits
        double used = ctx.f1.f64;
        level = !(used < Real(kLimits)) ? 3 : !(used < Real(kLimits + 4)) ? 2 : !(used < Real(kLimits + 8)) ? 1 : 0;
    }
    // The worst of the three counts
    uint32_t most = level > first ? level : first;
    return second > most ? second : most;
})

// Copies from an object's physics body to the object whether it is held still, and tells a biped so.
//   In:  r3 object {+160 physics body, +172 flags}; r4 1 to work it out anew first
//   Out: r3 is what the last function left, or the object
// (name unconfirmed)
H3_REPLACE_INT(821BB850, object_update_fixed_state, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object), result = object;
    uint32_t light = Element(Load32(kPhysicsBodies), Load32(data + 160), 144);  // the physics bodies, 144 bytes each
    if (True(ctx.r4.u32))
        result = Call(ctx, base, physics_object_set_moving, light);
    // Two flags of the body count
    bool on = (Load32(light + 4) & 0x4200) != 0;
    Store32(data + 172, on ? Load32(data + 172) | 0x2000 : Load32(data + 172) & ~0x2000u);
    // Only bipeds (type 0)
    if ((objects::ShiftBit(Load8(Header(ctx, object) + 3)) & 1) == 0)
        return result;
    GuestFrame frame(ctx, base, 128);
    // Its body has to work out its pose for lying still again. Fill in the wish for that on the stack
    uint32_t wish = frame.Address(0);
    Store8(wish, 1);
    Store8(wish + 1, 0);
    Store32(wish + 8, kNone);
    Store32(wish + 4, motor_tasks::kBipedRelaxationPoseRebuild);
    return Call(ctx, base, motor_submit_task, object, wish);
})

// Lets the four controllers vibrate as the game has worked out, or stops them.
//   In:  nothing
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(821A1F78, input_update_rumble, {
    // Input is off
    bool still = Load8(kInputState + 2) != 0 || Load8(kInputState + 1) != 0;
    uint32_t game = objects::TlsSlot(ctx, tls::kGameGlobals), result = 0;
    // No game runs, or it is paused
    bool running = game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    if (!running || True(Call(ctx, base, game_time_paused)))
        still = true;
    GuestFrame frame(ctx, base, 48);
    // Each controller has two motors, a weak and a strong one
    uint32_t motors = frame.Address(0);
    for (uint32_t i = 0; i < 4; ++i)
    {
        Store16(motors, still ? 0u : uint32_t(Load16(kInputState + 340 + i * 4)));
        Store16(motors + 2, still ? 0u : uint32_t(Load16(kInputState + 342 + i * 4)));
        result = Call(ctx, base, controller_set_vibration, i, motors);
    }
    return result;
})

// Whether the network sessions that the present state (menu, lobby, game...) needs are ready.
//   In:  r3 {+0 state, +4 what belongs to each state, +80 and +88 the two sessions}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82093F18, life_cycle_sessions_are_ready, {
    uint32_t cycle = ctx.r3.u32, needs = Load8(Load32(cycle + (Load32(cycle) + 1) * 4) + 16);
    // Flag 1: it needs the first; flag 2: it needs the second
    bool ready = (needs & 1) == 0 || SessionHasParameter(Load32(cycle + 80));
    if ((needs & 2) != 0)
        ready = ready && SessionHasParameter(Load32(cycle + 88));
    return ready ? 1u : 0u;
})

// Gives how much of the time after a jump is still left, as a factor for the first-person arms.
//   In:  r3 biped {+1218 state (3 is landing, probably), +1268 when it began}
//   Out: f1
// (name unconfirmed)
H3_REPLACE_FLOAT(821098A0, biped_get_leap_fade, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    double zero = Real(0x8202251C);  // 0.0
    if (int16_t(Call(ctx, base, unit_state_ask_at_32, object)) != 1 || Load8(data + 1218) != 3)
        return float(zero);
    double left = zero;
    uint32_t start = Load32(data + 1268);
    if (start != kNone)
    {
        uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
        // Ticks times seconds per tick
        double seconds = Single(Single(double(int32_t(Load32(time + 12) - start))) * Real(time + 8)), one = Real(0x820221FC);
        // From 1 down to 0, and limited to that
        left = Single(one - Single(seconds * Real(0x82058718)));  // 6.666667
        if (left > zero)
        {
            if (!(left < one))
                left = one;
        }
        else
            left = zero;
    }
    return float(left * Real(0x82033840));  // -0.125
})

// Lets one sound get quieter while another gets louder.
//   In:  r3 which curve; r6 the one that ends, or NONE; r7 the one that begins, or NONE; f1 seconds
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(82129B10, sound_instances_crossfade, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t curve = ctx.r3.u32, going = ctx.r6.u32, coming = ctx.r7.u32, result = curve;
    // In thousandths of a second
    uint32_t time = uint32_t(objects::TruncateToInt32(Single(ctx.f1.f64 * Real(0x820336F0))));  // 1000.0
    if (going != kNone)
    {
        // From how loud it is now (-64 decibels when it isn't heard yet)
        uint32_t sound = Element(Load32(kPlayedSounds), going, 192), volume = 0xC2800000;  // the looping sounds, 192 bytes each
        if ((Load16(sound + 4) & 0x80) != 0)
            volume = result = Call(ctx, base, sound_fade_is_audible, going);
        Store32(sound + 180, volume);
        Store8(sound + 178, curve);
        Store32(sound + 184, kNone);
        Store32(sound + 188, time);
        Store16(sound + 4, Load16(sound + 4) | 0x80);
    }
    if (coming != kNone)
    {
        // The same for the other. +188 is the time for ending, +184 for beginning
        uint32_t sound = Element(Load32(kPlayedSounds), coming, 192);
        result = Call(ctx, base, sound_fade_is_audible, coming);
        Store32(sound + 180, result);
        Store8(sound + 178, curve);
        Store32(sound + 188, kNone);
        Store32(sound + 184, time);
        Store16(sound + 4, Load16(sound + 4) | 0x80);
    }
    return result;
})

// Tests whether a line hits an object: first quickly by its type, its flags and the ball around it, then exactly.
//   In:  r3 test {+4 hit, +8 flags, +16 on what is passed on, +52 how far the nearest hit is}; r4 object {+4 type,
//        +6 flags,
//        +8 ball, +24 the object}
//   Out: f1 = how far the nearest hit is
// (name unconfirmed)
H3_REPLACE_FLOAT(8209EE90, collision_test_object_reference, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t test = ctx.r3.u32, reference = ctx.r4.u32;
    uint64_t flags = ppc::Load64(test + 8);
    // Is this type wanted at all? Each type has a bit
    if ((objects::ShiftBit(uint32_t(int32_t(int8_t(Load8(reference + 4))))) & ((Load32(test + 12) >> 1) & 0x3FFF)) == 0)
        return objects::LoadFloat(test + 52);
    GuestFrame frame(ctx, base, 48);
    // And with these flags?
    ctx.r3.u64 = flags;
    Call(ctx, base, unit_control_flags_pack);
    if ((ctx.r3.u32 & Load16(reference + 6)) != 0)
        return objects::LoadFloat(test + 52);
    // Does the line hit the ball around it?
    ctx.f1.f64 = Real(reference + 20);
    if (!True(Call(ctx, base, ray_intersects_sphere, Load32(test + 20), Load32(test + 24), reference + 8)))
        return objects::LoadFloat(test + 52);
    // Now exactly. The function has more arguments than registers; the rest go over the stack
    Store32(frame.Address(12), Load32(test + 40));  // stack arguments
    Store32(frame.Address(4), Load32(test + 36));
    // The first eight go in registers: what to test, the flags, and the line
    ctx.r3.u64 = Load32(reference + 24);
    ctx.r4.u64 = 0;
    ctx.r5.u64 = ppc::Load64(test + 8);
    ctx.r6.u64 = Load32(test + 16);
    ctx.r7.u64 = Load32(test + 20);
    ctx.r8.u64 = Load32(test + 24);
    ctx.r9.u64 = Load32(test + 28);
    ctx.r10.u64 = Load32(test + 32);
    Call(ctx, base, collision_test_object_list);
    // Not hit: what was found before stays
    if (!True(ctx.r3.u32))
        return objects::LoadFloat(test + 52);
    double fraction;
    // Only "yes or no" is wanted, not where
    if ((Load16(test + 8) & 1) == 0)
        fraction = Single(Single(Real(Load32(test + 40) + 4) - Real(test + 44)) * Real(test + 48));
    else
        fraction = Real(0x8202251C);  // 0.0
    Store8(test + 4, 1);
    StoreFloat(test + 52, fraction);
    return objects::LoadFloat(test + 52);
})

// Has an actor change to another squad when it should.
//   In:  r3 actor {+34 whether it should, +36 the squad it may go to, +40 ticks to wait, +42 how often it has tried,
//        +48 squad}
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(820B4980, actor_update_squad_zone_choice, {
    uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    if (Load8(actor + 34) == 0)
        return handle;
    // One tick less to wait
    if (Short(actor + 40) > 0)
        Store16(actor + 40, Load16(actor + 40) - 1);
    if (Load16(actor + 40) != 0)
        return handle;
    // Look for one
    uint32_t zone = Call(ctx, base, actor_find_squad_to_join, handle, Call(ctx, base, actor_mobility_get, handle));
    if (zone == kNone)
    {
        zone = Load32(actor + 36);
        // None: try again in 3 seconds. After 3 times take the one that was given
        if (zone == kNone || Short(actor + 42) < 3)
        {
            uint32_t ticks = Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4);
            Store16(actor + 42, Load16(actor + 42) + 1);
            Store16(actor + 40, ticks * 3);
            return zone;
        }
    }
    uint32_t result = zone;
    // Change over, and forget what it was doing for the old one
    if (zone != Load32(actor + 48))
    {
        Call(ctx, base, actor_change_squad, handle, uint32_t(int32_t(int16_t(zone))));
        result = Call(ctx, base, actor_set_vehicle_to_enter, handle, kNone, 0u);
        if (Load32(actor + 1456) != kNone)
            result = Call(ctx, base, actor_set_conversation_target, handle, kNone);
    }
    Store8(actor + 34, 0);
    return result;
})

// Gives the value of a curve at a place. The curve is put together of pieces: straight lines, cubic ones, and one
// more kind.
//   In:  r3 curve {+0 how many pieces, +4 the first}; f1 where
//   Out: f1 = the value; 0 behind the end
// (name unconfirmed)
H3_REPLACE_FLOAT(820EA900, animation_function_evaluate, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t function = ctx.r3.u32, piece = function + 4;
    double x = ctx.f1.f64;
    for (int32_t i = 0; i < int32_t(Load32(function)); ++i)
    {
        uint32_t kind = Load8(piece);
        // Each piece says how far it goes
        if ((kind == 4 || kind == 7 || kind == 10) && !(x > Real(piece + 4)))
        {
            // A line: a * x + b
            if (kind == 4)
                return float(Real(piece + 8) * x + Real(piece + 12));
            if (kind == 7)
            {
                // A cubic: a * x^3 + b * x^2 + c * x + d
                double square = Single(x * x), cube = Single(square * x);
                double sum = Single(Real(piece + 12) * square + Single(Real(piece + 16) * x));
                return float(Single(cube * Real(piece + 8) + sum) + Real(piece + 20));
            }
            ctx.f1.f64 = x;
            Call(ctx, base, tone_curve_get, piece + 8);
            return float(ctx.f1.f64);
        }
        // The kinds have different sizes
        piece += kind == 4 ? 16 : kind == 7 ? 24 : 36;
    }
    return objects::LoadFloat(0x8202251C);  // 0.0
})

// Whether an edge of a net of triangles can be used: at its ends, at least 3 edges have to meet.
//   In:  r3 {+8 edges, +68 points}; r4 edge; its highest bit says that both ends count
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82085EB8, hull_edge_is_usable, {
    uint32_t hull = ctx.r3.u32, edge = ctx.r4.u32, edges = Load32(Load32(hull + 8) + 68);
    uint32_t entry = edges + (edge & 0xFFFF) * 8;
    // It isn't at the border
    if ((Load8(entry + 2) & 0x20) == 0)
        return 1;
    uint32_t vertices = Load32(Load32(Load32(Load32(hull + 68))) + 68);
    auto usable = [&](uint32_t end) { return Load8(vertices + (Load32(end + 4) & 0xFFFF) * 20 + 3) >= 3; };
    // The edge's other half has the next number (| 1)
    if ((edge & 0x80000000) != 0 && !usable(edges + ((edge | 1) & 0xFFFF) * 8))
        return 0;
    return usable(entry) ? 1u : 0u;
})

// Works out how much work there is in each of the next 30 ticks, from all things that are done only every few ticks.
// See update_phase_choose in object_contact_readers.cpp, which uses it.
//   In:  nothing (16 bytes for each, +632 which are in use, one bit each, +512 the 30 sums)
//   Out: r3 = NONE
// (name unconfirmed)
H3_REPLACE_INT(820D5D60, update_phases_count_work, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t values = objects::TlsSlot(ctx, tls::kObjectSchedule), used = values + 632;
    GuestFrame frame(ctx, base, 48);
    // Go through all in use. Take those out that haven't been renewed in time
    uint32_t iterator = frame.Address(0);
    Store32(iterator, 0);
    Store32(iterator + 4, Load32(used));
    for (uint32_t i = Call(ctx, base, bit_iterator_next, iterator); i != kNone; i = Call(ctx, base, bit_iterator_next, iterator))
    {
        uint32_t value = values + i * 16, now = Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12);
        uint32_t word = used + uint32_t(int32_t(i) >> 5) * 4;
        if (int32_t(now - Load32(value + 8)) > Short(value + 14))
            // >> 5 picks the word (32 bits in each), & 31 the bit
            Store32(word, Load32(word) & ~(1u << (i & 31)));
    }
    // Begin with 0
    Call(ctx, base, memory_fill, values + 512, 0u, 120u);
    Store32(iterator, 0);
    Store32(iterator + 4, Load32(used));
    for (uint32_t i = Call(ctx, base, bit_iterator_next, iterator); i != kNone; i = Call(ctx, base, bit_iterator_next, iterator))
    {
        uint32_t value = values + i * 16;
        // Each one adds its work to each tick in which it is done
        for (int32_t tick = Short(value + 12); tick < 30; tick += Short(value + 14))
        {
            uint32_t sum = values + 512 + uint32_t(tick) * 4;
            StoreFloat(sum, Single(Real(sum) + Real(value)));
        }
    }
    return kNone;
})

// Gives an object a body in the physics.
//   In:  r3 object {+160 its body, or NONE}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(821BB730, object_physics_body_create, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    uint32_t result = Call(ctx, base, resources_make_room);
    // It has one already
    if (Load32(data + 160) != kNone)
        return result;
    result = Call(ctx, base, object_is_affected_by_phantom_volumes, object, Load32(data));
    // It isn't one that has any
    if (!True(result))
        return result;
    Store32(data + 172, Load32(data + 172) & ~0x2000u);
    // The settings of the physics (+80 it is on, +83 its memory is being cleaned up), and whether an update waits
    if (Load8(kPhysicsWorld + 80) != 0)
    {
        // No room: first take some away, from the outermost object on
        if (!True(Call(ctx, base, object_definition_can_create_havok_component, Load32(data))))
        {
            uint32_t root = kNone;
            for (uint32_t parent = object; parent != kNone; parent = Load32(Data(ctx, parent) + 16))
                root = parent;
            Call(ctx, base, physics_make_room, root);
        }
        // Make it, and put it into the world
        uint32_t body = Call(ctx, base, physics_body_record_new, object);
        Store32(data + 160, body);
        Call(ctx, base, body_choose_how_it_moves, body);
        Call(ctx, base, object_update_fixed_state, object, (Load32(data + 172) >> 7) & 1);
    }
    // An update that waits can be dropped now
    if (Load8(kPhysicsMustWait) != 0 && Load8(kPhysicsWorld + 83) == 0)
    {
        Store8(kPhysicsWorld + 83, 0);
        Store8(kPhysicsMustWait, 0);
    }
    return Call(ctx, base, resources_make_room);
})

// Gathers the places from which an actor could shoot, and works out how good each is.
//   In:  r3 actor; r4 kind of places; r5, r6 passed on; r8 options, or 0
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8211BDE8, actor_collect_firing_points, {
    uint32_t actor = ctx.r3.u32, kind = ctx.r4.u32, a = ctx.r5.u32, b = ctx.r6.u32, options = ctx.r8.u32;
    // Where may it go, and how does it move?
    uint32_t zones = Call(ctx, base, actor_get_squad_role_value, actor), all = options != 0 ? Load8(options + 2008) : 0;
    uint32_t vehicle = Call(ctx, base, actor_get_target_morph_form, actor), place = Call(ctx, base, actor_mobility_get, actor);
    GuestFrame frame(ctx, base, 112);
    // Go through all areas that belong to its task
    uint32_t iterator = frame.Address(16);
    uint32_t result = Call(ctx, base, firing_places_begin, iterator, uint32_t(int32_t(int16_t(kind))), zones, place, all, vehicle);
    if (Load16(iterator) == 2 && options != 0)
        Store16(options + 2010, Load16(iterator + 12));
    while (int16_t(Call(ctx, base, ai_group_iterator_next, iterator)) != -1)
    {
        uint32_t first = 0, second = 0;
        if (Load16(iterator) == 2)
        {
            // Kind 2: the task names the areas itself (10 bytes each)
            uint32_t point = Load32(Load32(iterator + 24) + 4) + uint32_t(Short(iterator + 8)) * 10;
            first = Load16(point);
            second = Load16(point + 2);
        }
        Store16(frame.Address(6), second);  // stack argument
        Call(ctx, base, actor_add_area_places, actor, uint32_t(Short(iterator + 10)), uint32_t(Short(iterator + 4)), a, b, 512u, options,
            first);
    }
    return result;
})

// The physics calls this when two bodies touch at a new point, before it works out what comes of it.
//   In:  r3 listener; r4 the event {+0 and +4 the two bodies, +8 kind, +12 whose event it is, +32 who has sent it}
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(82106158, physics_contact_point_callback, {
    uint32_t listener = ctx.r3.u32, event = ctx.r4.u32;
    // It has been told already
    if (Load32(event + 32) == 1)
        return listener;
    uint32_t bodies[] = {Load32(event), Load32(event + 4)};
    // Which of the two is it about? That one goes first
    uint32_t owners[] = {BodyOwner(bodies[0]), BodyOwner(bodies[1])};
    if (owners[0] == 0 || owners[1] == 0 || Load32(event + 8) != 1)
        return listener;
    uint32_t own = Load32(event + 12) == owners[0] ? 0 : 1, other = 1 - own;
    GuestFrame frame(ctx, base, 16);
    Store32(frame.Address(4), bodies[other]);  // stack argument
    return Call(ctx, base, physics_contact_add, listener - 4, own, Load32(event + 36), uint32_t(Load16(event + 48)), bodies[own],
        bodies[other], owners[own], owners[other]);
})

// Goes on with all network sessions, and notes when the name of the map they want has changed.
//   In:  nothing
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82090828, network_sessions_update, {
    Call(ctx, base, session_update_map_loading);
    // Three sessions at most: the party, the game, and one more
    for (uint32_t i = 0; i < 3; ++i)
    {
        uint32_t session = Load32(Load32(0x82F28D80) + i * 4);
        if (Load32(session + 0x679F8) != 0)
            Call(ctx, base, session_update_own_players, session);
    }
    uint32_t result = Call(ctx, base, network_session_report_frame_rate), session = LiveSession();
    if (session == 0)
        return result;
    // Has the session said which map it wants?
    uint32_t parameter = session + 20232 + 0x62974;
    if ((Load32(parameter + 40) & 1) == 0)
        return result;
    constexpr uint32_t kKnown = 0x8280A278;
    GuestFrame frame(ctx, base, 96);
    // Copy it, and always end with a 0
    uint32_t name = frame.Address(0);
    Call(ctx, base, csstrncpy, name, parameter + 44, 64u);
    Store8(name + 63, 0);
    result = Call(ctx, base, game_strncmp, name, kKnown, 64u);
    // The same as before
    if (result == 0)
        return 0;
    result = Call(ctx, base, csstrncpy, kKnown, name, 64u);
    Store8(kKnown + 63, 0);
    Store32(kNetworkFilesVersion, Load32(kNetworkFilesVersion) + 1);
    return result;
})

// Starts an animation of the player's own arms, by its name.
//   In:  r3 arms {+124 their animations, +132 mode, +136 and +140 kind of weapon}; r4 the weapon; r5 and r6 kind of
//        weapon,
//        226 or NONE for their own; r7 name; r8 flags
//   Out: r3 is what sub_8228E698<weapon_animation_start> left, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_INT(82122200, animation_manager_start_named, {
    uint32_t manager = ctx.r3.u32, target = ctx.r4.u32, weaponClass = ctx.r5.u32, weaponType = ctx.r6.u32, name = ctx.r7.u32, flags = ctx.r8.u32;
    // 226 is "any"
    if (weaponClass == 226 || weaponClass == kNone)
        weaponClass = Load32(manager + 136);
    if (weaponType == 226 || weaponType == kNone)
        weaponType = Load32(manager + 140);
    if (Load32(manager + 124) == kNone)
        return 0;
    GuestFrame frame(ctx, base, 144);
    uint32_t found = frame.Address(16), any = frame.Address(20), weight = frame.Address(24), request = frame.Address(32);
    Store32(frame.Address(4), 0);  // stack argument
    uint32_t graph = objects::RawTagAddress(Load32(manager + 124));
    // Look for it
    Call(ctx, base, animation_search_modes, found, graph, Load32(manager + 132), weaponClass, weaponType, name);
    Store32(any, kNone);
    // And whether there is one more for changing over to it
    Call(ctx, base, object_animation_find_kind, weight, manager, Load32(manager + 132), weaponClass, weaponType, name, any);
    if (Short(found + 2) < 0)
        return 0;
    // Fill in a record on the stack that says what to play
    Call(ctx, base, record44_reset, request);
    Store32(request + 4, name);
    Store16(request + 12, flags);
    // From the group of animations, the animation we found, and how strong it should be
    Store32(request, Load32(manager + 124));
    Store32(request + 8, Load32(found));
    Store8(request + 14, 2);
    Store32(request + 28, Load32(weight));
    // Hand it over, and start it
    Call(ctx, base, animation_record_pick_next_all, manager, request);
    return Call(ctx, base, weapon_animation_start, manager, target, request);
})

// Gives who aims for a unit: itself, or the vehicle it sits in, or a turret on that vehicle.
//   In:  r3 unit, or NONE
//   Out: r3 = object
// (name unconfirmed)
H3_REPLACE_INT(82099D70, unit_get_aiming_object, {
    uint32_t unit = ctx.r3.u32;
    if (unit == kNone)
        return unit;
    uint32_t data = Data(ctx, unit), vehicle = Load32(data + 16);
    int32_t seat = Short(data + 582);
    // It sits in nothing
    if (vehicle == kNone || seat == -1)
        return unit;
    uint32_t vehicleData = Data(ctx, vehicle), seats = Load32(objects::RawTagAddress(Load32(vehicleData)) + 676);
    // Driver and gunner aim with the vehicle (flags 1 and 8 of the seat)
    uint32_t result = (Load32(seats + uint32_t(seat) * 228) & 9) != 0 ? vehicle : unit;
    // Has the vehicle a turret of its own that is a unit? 4099 is the bits of all unit types
    for (uint32_t child = Load32(vehicleData + 12); child != kNone; child = Load32(Data(ctx, child) + 8))
    {
        uint32_t childData = Call(ctx, base, object_try_and_get_and_verify_type, child, 4099u);
        if (childData != 0 && (Load32(objects::RawTagAddress(Load32(childData)) + 248) & 0x08000000) != 0 &&
            (Load32(childData + 4) & 0x04000000) != 0)
            return child;
    }
    return result;
})
