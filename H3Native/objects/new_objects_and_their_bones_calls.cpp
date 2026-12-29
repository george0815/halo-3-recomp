// Making objects (characters, weapons, vehicles, scenery ...), putting them away, and working out where all of their bones (nodes) are.
//
// What an object can do depends on its type. Each type is made of parts, such as "object", "item" and "weapon" for a weapon, and each part
// has its own functions for these moments. So most functions here ask all parts of a type in turn.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <algorithm>
#include <cstdint>

H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8209F748, object_get_node_counts);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820DBB28, matrix4x3_from_orientation);
H3_GAME_FUNCTION(820DC770, animation_state_keyframes_enabled);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E3120, object_header_block_allocate);
H3_GAME_FUNCTION(820E3258, object_place_with_children);
H3_GAME_FUNCTION(820E61D0, unit_state_ask_at_32);
H3_GAME_FUNCTION(820F53B0, object_set_vector_192);
H3_GAME_FUNCTION(820F5460, object_begin_damage);
H3_GAME_FUNCTION(820FC488, object_new_attachments);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(82103460, resources_make_room);
H3_GAME_FUNCTION(82107888, bones_follow_physics);
H3_GAME_FUNCTION(82107D58, palette_copy_padded);
H3_GAME_FUNCTION(82107DD8, matrix4x3_multiply_by_pose);
H3_GAME_FUNCTION(821098A0, biped_get_leap_fade);
H3_GAME_FUNCTION(82109AD8, biped_put_feet_on_ground);
H3_GAME_FUNCTION(8210ECF8, skinning_matrices_set);
H3_GAME_FUNCTION(82112470, object_is_affected_by_phantom_volumes);
H3_GAME_FUNCTION(82112528, object_end_impacts);
H3_GAME_FUNCTION(821125F8, object_early_mover_remove);
H3_GAME_FUNCTION(82112830, object_run_noted_parts);
H3_GAME_FUNCTION(821B4308, tag_resource_is_loaded);
H3_GAME_FUNCTION(821BBD00, object_reconnect_physics);
H3_GAME_FUNCTION(821BBDA0, object_remove_physics);
H3_GAME_FUNCTION(821BBFC8, object_definition_can_create_havok_component);
H3_GAME_FUNCTION(821BE450, object_versions_changed);
H3_GAME_FUNCTION(82233E08, effect_start_at_object);
H3_GAME_FUNCTION(82242238, object_hanging_things_delete);
H3_GAME_FUNCTION(822635A8, object_choose_region_variants);
H3_GAME_FUNCTION(8226D7E8, forge_is_running);
H3_GAME_FUNCTION(82285DD0, heap_allocate);
H3_GAME_FUNCTION(8228E0E0, object_animation_state_initialize);
H3_GAME_FUNCTION(8228E1A8, animations_choose_set);
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);
H3_GAME_FUNCTION(823030C0, node_set_shorten);
H3_GAME_FUNCTION(82307A60, node_mask_is_empty);
H3_GAME_FUNCTION(82318760, object_deactivate);
H3_GAME_FUNCTION(82319108, scenario_object_find_by_id);
H3_GAME_FUNCTION(823191F0, object_apply_placed_pose);
H3_GAME_FUNCTION(8231A730, object_put_to_rest);
H3_GAME_FUNCTION(8231A7D0, object_delete_now);
H3_GAME_FUNCTION(8231A950, object_connect_to_map);
H3_GAME_FUNCTION(8231ABC8, object_disconnect_from_map);
H3_GAME_FUNCTION(8231ACF8, object_wake_physics);
H3_GAME_FUNCTION(8231AE90, object_attach_to_marker);
H3_GAME_FUNCTION(8231B7E0, object_let_go_of_parent);
H3_GAME_FUNCTION(8231BB18, object_set_hidden);
H3_GAME_FUNCTION(8231BDA0, object_set_model_variant_index);
H3_GAME_FUNCTION(8231BE68, object_choose_look);
H3_GAME_FUNCTION(8231C050, object_compute_node_mask);
H3_GAME_FUNCTION(8231CF08, object_delete_with_offset_entry);
H3_GAME_FUNCTION(8231E398, object_animate_nodes);
H3_GAME_FUNCTION(8231E4D0, object_make_matrix);
H3_GAME_FUNCTION(8231EB20, object_adjust_nodes);
H3_GAME_FUNCTION(8231EC30, object_choose_colors);
H3_GAME_FUNCTION(8231F2A8, object_update_colors);
H3_GAME_FUNCTION(8231F558, object_create_attachments);
H3_GAME_FUNCTION(8231F778, object_delete_attachments);
H3_GAME_FUNCTION(8231FA68, object_move_attached_effects);
H3_GAME_FUNCTION(8231FFB8, object_find_cluster);
H3_GAME_FUNCTION(82320120, object_ids_equal);
H3_GAME_FUNCTION(8232F468, object_inherit_root_slot_flags);
H3_GAME_FUNCTION(823362D8, object_set_damage_reals);
H3_GAME_FUNCTION(82349360, object_type_complete_placement);
H3_GAME_FUNCTION(82349448, object_type_new);
H3_GAME_FUNCTION(82351830, multiplayer_object_properties_build);
H3_GAME_FUNCTION(823ACE30, object_correction_get_position);
H3_GAME_FUNCTION(823ACF00, object_correction_get_directions);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kObjects = game::tls::kObjects;
    constexpr uint32_t kTypeCount = 14;
    constexpr uint32_t kNodeSize = 52, kPoseSize = 32;
    constexpr uint32_t kNoneShort = 0xFFFF;
    // Kinds of objects, as bits
    constexpr uint32_t kIsBiped = 1;

    uint32_t TypeOf(uint32_t object) { return Load32(kObjectTypes + uint32_t(Byte(object + 154)) * 4); }
    // How many bones an object has, and where they are: each 52 bytes {size, forward, left, up, place}
    uint32_t NodeCountOf(uint32_t object) { return uint32_t(Short(object + 314)) / kNodeSize; }
    uint32_t NodesOf(uint32_t object) { return object + uint32_t(Short(object + 316)); }
    bool Bit(uint32_t bits, uint32_t which) { return (bits >> which & 1) != 0; }
    void SetBits(uint32_t address, uint32_t mask, bool on)
    {
        const uint32_t bits = Load32(address);
        Store32(address, on ? bits | mask : bits & ~mask);
    }

    // Goes through the parts of an object type that have a function for some moment
    //   which: where that function's address is in the description of a part; run(the function's address, number of the part)
    template <typename Run>
    void ForEachPart(uint32_t type, uint32_t which, Run run)
    {
        constexpr uint32_t kParts = 172;
        int32_t i = 0;
        for (uint32_t part = Load32(type + kParts); part != 0; part = Load32(type + kParts + uint32_t(i) * 4))
        {
            if (const uint32_t function = Load32(part + which); function != 0)
                run(function, uint32_t(i));
            i = int16_t(i + 1);
        }
    }

    // Is a list of flags for the whole game there and switched on?
    bool GameKeepsMap(const PPCContext& ctx)
    {
        const uint32_t globals = TlsSlot(ctx, tls::kObjectGlobals);
        return globals != 0 && Load8(globals) != 0;
    }

    // What an object hangs on: that one's bone, and whether it is mirrored
    struct Holder
    {
        uint32_t node = 0, isMirrored = 0;
    };
    Holder HolderOf(const PPCContext& ctx, uint32_t object)
    {
        Holder holder;
        if (const uint32_t parent = Load32(object + 16); parent != kNone)
        {
            const uint32_t data = Data(ctx, parent);
            holder.isMirrored = Load32(data + 4) >> 10 & 1;
            holder.node = NodesOf(data) + uint32_t(Byte(object + 20)) * kNodeSize;
        }
        return holder;
    }
}

// Makes a new object from a description of what it is and where it goes.
//   In:  r3 the description {its tag, +4 the name that it has in the network game or in the script, +11 who made it (255: nobody), +12
//        variant, +16 its number in the scenario, +20 .., +24 bits, +28 place, +40 forward, +52 up, +64 speed, +76 turning, +88 size, +96
//        the object that it hangs on, +104 .., +116 .., +172 colors, +300 .., +304 .., +314 whether its place on the map is known, +316
//        that place, +320 .., +324 to +332 how it is attached, +336 what is special in multiplayer}
//   Out: r3 = the new object, or -1
// (name unconfirmed)
H3_REPLACE_INT(823195B0, object_new, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kHasOwnMatrix = 1 << 0, kIsHidden = 1 << 1, kIsHiddenUnless = 1 << 2, kIsReady = 1 << 4;  // bits in the description
    // Bits of the object
    constexpr uint32_t kIsNew = 1 << 2, kHasOwnSize = 1 << 9, kKeepsMatrix = 1 << 10, kHasLights = 1 << 11, kIsOnMap = 1 << 17;
    constexpr uint32_t kIsOfMap = 1 << 26, kIsDone = 1u << 31;
    constexpr uint32_t kIsAwake = 1 << 3;                          // of its entry in the list of objects
    constexpr uint32_t kKindsWithoutSteps = 9200, kKindsWithSteps = 400;  // bits for the types
    constexpr uint32_t kSpecialId = 442, kSpecialNumber = 30000;
    const uint32_t data = ctx.r3.u32;
    GuestFrame frame(ctx, base, 192);
    const uint32_t hasFailed = frame.Address(16);
    Store8(hasFailed, 0);

    if ((Load32(data + 24) & kIsReady) == 0)
    {
        if (Load32(data) == kNone)
            return kNone;
        Call(ctx, base, object_type_complete_placement, data);  // lets the type fill in the rest of the description
    }
    const uint32_t tag = Load32(data);
    if (tag == kNone || !True(Call(ctx, base, tag_resource_is_loaded, tag)))
        return kNone;
    const uint32_t definition = TagData(tag), type = Load32(kObjectTypes + uint32_t(Short(definition)) * 4);
    const uint32_t modelTag = Load32(definition + 64), model = modelTag == kNone ? 0 : TagData(modelTag);
    if (True(Call(ctx, base, object_is_affected_by_phantom_volumes, kNone, tag)))
        Call(ctx, base, resources_make_room);

    // An entry in the list of objects, and memory
    const uint32_t objects = TlsSlot(ctx, kObjects), size = Load16(type + 8);
    const uint32_t handle = Call(ctx, base, datum_new, objects);
    if (handle == kNone)
        return kNone;
    const uint32_t entry = ObjectEntry(ctx, handle);
    const uint32_t offset = Call(ctx, base, heap_allocate, TlsSlot(ctx, tls::kObjectPool), handle, uint32_t(int32_t(int16_t(size))));
    Store32(entry + 8, offset);
    if (offset == 0)
    {
        Call(ctx, base, datum_delete, TlsSlot(ctx, kObjects), handle);
        return kNone;
    }
    Store16(entry + 6, size);
    Store32(entry + 12, TlsSlot(ctx, tls::kObjectPool) + offset);
    Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kObjectPool) + offset, 0u, uint32_t(int32_t(int16_t(size))));

    // What it is
    uint32_t object = Load32(entry + 12);
    const bool hasGameRules = int32_t(Load32(definition + 236)) > 0;
    const uint32_t objectBits = object + 4;
    Store8(entry + 2, Load8(entry + 2) | kIsAwake);
    Store8(entry + 3, Load16(definition));
    SetBits(objectBits, kIsNew, true);
    Store16(object + 24, kNoneShort);
    for (const uint32_t field : { 284, 288, 292, 296, 348, 344 })
        Store32(object + field, kNone);
    Store32(object, tag);
    if (Load8(data + 11) == 0xFF)
    {
        // Nobody has named it: it gets the next number
        const uint32_t globals = TlsSlot(ctx, tls::kObjectGlobals);
        Store32(globals + 24, Load32(globals + 24) + 1);
        Store8(object + 154, Load16(definition));
        Store8(object + 155, 2);
        Store16(object + 152, kNoneShort);
        Store32(object + 148, Load32(globals + 24));
        Store16(object + 22, kNoneShort);
    }
    else
    {
        Copy(object + 148, data + 4, 8);
        Store16(object + 22, Load32(data + 16));
    }

    // Where it is, how it moves, and how large it is
    Copy(object + 84, data + 28, 64);
    SetBits(objectBits, kKeepsMatrix, (Load32(data + 24) & kHasOwnMatrix) != 0);
    SetBits(objectBits, kHasOwnSize, model != 0 && Load32(model + 28) != kNone);
    SetBits(objectBits, kIsDone, false);
    SetBits(objectBits, kIsOfMap, Load8(object + 155) == 5);
    if (modelTag != kNone)
    {
        bool hasLights = false;
        if (const uint32_t look = Load32(TagData(modelTag) + 12); look != kNone)
            hasLights = int32_t(Load32(TagData(look) + 32)) > 0 && Load32(TagData(look) + 28) != kNone;
        SetBits(objectBits, kHasLights, hasLights);
    }

    // It hangs on nothing, nothing hangs on it, nobody owns it, ...
    Store16(entry + 4, kNoneShort);
    for (const uint32_t field : { 28, 80, 16, 8, 12, 232 })
        Store32(object + field, kNone);
    Store8(object + 158, Load8(data + 20));
    Store16(object + 156, kNoneShort);
    Store8(object + 280, 0xFF);
    Store8(object + 281, 0xFF);
    Call(ctx, base, object_set_hidden, handle, 0u);
    Call(ctx, base, object_set_vector_192, handle, data + 104, 1u);
    Store8(object + 186, 0xFF);
    Store16(object + 204, kNoneShort);
    Store32(object + 160, kNone);
    const uint32_t physicsBits = object + 172;
    Store32(physicsBits, 0);
    SetBits(physicsBits, 1 << 21, Bit(Load16(definition + 2), 14));
    SetBits(physicsBits, 1 << 22, Bit(Load16(definition + 186), 0));
    SetBits(physicsBits, 1 << 9, Bit(Load32(data + 24), 3));
    Store32(object + 208, kNone);
    Store16(object + 212, kNoneShort);
    Store8(object + 215, 0xFF);
    Store16(object + 180, 0x8000);
    Copy(object + 236, data + 304, 4);
    Store8(object + 214, Load8(data + 320) != 0 ? 2 : 0);
    Store32(object + 216, kNone);

    // How much room its bones, regions and animations need
    uint32_t nodeCount = 1;
    uint32_t regionCount = 1;
    uint32_t impactCount = 0;
    bool isAnimated = false;
    bool keepsLastPose = false;  // so that pictures between two steps of the game can be worked out
    if (model != 0)
    {
        nodeCount = uint32_t(std::max(int32_t(Load32(model + 172)), 1));
        regionCount = uint32_t(std::max(int32_t(Load32(model + 160)), 1));
        if (int32_t(Load32(model + 136)) > 0)
            impactCount = Load32(Load32(model + 140) + 196);
        // Its animations must have been made for the same bones as its model
        const uint32_t graph = Load32(model + 44);
        if (graph != kNone && (modelTag == kNone || uint32_t(Short(TagData(graph) + 22)) == Load32(TagData(modelTag) + 172)))
        {
            const uint32_t kind = ShiftBit(uint32_t(Short(definition)));
            isAnimated = true;
            keepsLastPose = (kind & kKindsWithoutSteps) == 0;
            if ((kind & kKindsWithSteps) != 0 && Bit(Load32(TagData(tag) + 248), 2))
                keepsLastPose = true;
        }
    }
    const uint32_t lightRoom = Bit(Load32(objectBits), 11) ? 16 : 0, poseRoom = keepsLastPose ? nodeCount * kPoseSize : 0;
    // Makes room for a part of the object behind it. `at` is where it notes how much, and where that is
    const auto MakeRoom = [&](uint32_t at, uint32_t bytes, uint32_t alignment) {
        return True(Call(ctx, base, object_header_block_allocate, handle, at, bytes, alignment));
    };
    const auto Signed = [](uint32_t bytes) { return uint32_t(int32_t(int16_t(bytes))); };
    bool hasRoom = MakeRoom(322, Signed(Load32(definition + 188) * 8), 2) && MakeRoom(326, Signed(impactCount * 8), 1) &&
        MakeRoom(330, Signed(Load32(definition + 212) * 24), 2) && MakeRoom(314, Signed(nodeCount * kNodeSize), 2) &&
        MakeRoom(318, Signed(regionCount * 10 + lightRoom), 2) && MakeRoom(310, poseRoom & 0xFFFF, 4) &&
        MakeRoom(306, poseRoom & 0xFFFF, 4);
    uint32_t animationRoom = 0;
    if (isAnimated)
    {
        const uint32_t steps = Load32(type + 20);
        animationRoom = 176 + (steps <= 2 ? Load32(kMixingBoards + steps * 300 + 4) : 0);
    }
    hasRoom = hasRoom && MakeRoom(334, Signed(animationRoom), 3) && MakeRoom(338, hasGameRules ? 76 : 0, 2);
    hasRoom = hasRoom && True(Call(ctx, base, object_definition_can_create_havok_component, tag));
    if (!hasRoom)
        Store8(hasFailed, 1);

    // Prepare those parts
    object = Data(ctx, handle);
    bool startsHidden = false;
    bool isMade = false;
    if (hasRoom)
    {
        if (isAnimated)
        {
            const uint32_t animation = object + uint32_t(Short(object + 336));
            Call(ctx, base, object_animation_state_initialize, animation, handle, Load32(type + 20));
            Call(ctx, base, animations_choose_set, animation, Load32(model + 44), Load32(definition + 64), 1u);
        }
        if (hasGameRules)
        {
            const uint32_t rules =
                Call(ctx, base, multiplayer_object_properties_build, object + uint32_t(Short(object + 340)), Load32(data),
                    Load32(definition + 240), data + 336);
            startsHidden = Bit(Load16(rules), 0) && !True(Call(ctx, base, forge_is_running));
        }
        if (int32_t(Load32(definition + 188)) > 0)
            Call(ctx, base, memory_fill, object + uint32_t(Short(object + 324)), kNone, uint32_t(Short(object + 322)) & ~7u);
        isMade = True(Call(ctx, base, object_type_new, handle, data, hasFailed));  // each part of its type prepares itself
        object = Data(ctx, handle);
    }

    // Let go of what the thing that it belongs to has remembered
    if (uint32_t top = Load32(data + 96); top != kNone)
    {
        for (uint32_t next = Load32(Data(ctx, top) + 16); next != kNone; next = Load32(Data(ctx, top) + 16))
            top = next;
        Call(ctx, base, object_inherit_root_slot_flags, top, handle);
    }

    if (isMade)
    {
        const bool wasOnMap = Bit(Load32(object + 4), 17);
        if ((Load32(data + 24) & (kIsHidden | kIsHiddenUnless)) != 0)
            SetBits(object + 4, kIsOnMap, false);
        // Some objects are kept in a short list of their own
        const uint32_t list = TlsSlot(ctx, tls::kEarlyMovers), current = Data(ctx, handle);
        if (Bit(Load16(TagData(Load32(current)) + 2), 6) && int32_t(Load32(list + 9856)) < 32)
        {
            SetBits(current + 172, 1, true);
            Store32(list + (Load32(list + 9856) + 2432) * 4, handle);
            Store32(list + 9856, Load32(list + 9856) + 1);
        }
        // So that scripts find it by its number in the scenario
        if (Load32(TlsSlot(ctx, kGame) + 16) != 2)
        {
            const uint32_t now = Data(ctx, handle), globals = TlsSlot(ctx, tls::kObjectGlobals), number = uint32_t(Short(now + 22));
            if (number != kNone)
                if (const uint32_t first = Load32(globals + uint32_t(Byte(now + 154) + 147) * 4); first != kNone)
                    Store32(globals + (first + number + 161) * 4, handle);
        }

        // How it looks
        const uint32_t variant = Call(ctx, base, object_set_model_variant_index, handle, Load32(data + 12));
        Call(ctx, base, object_choose_look, variant, Load32(data + 300), data + 172, Load32(data + 168));
        Call(ctx, base, object_choose_colors, handle, Load32(data + 116), data + 120);
        Call(ctx, base, object_set_damage_reals, handle, 0u, 0u);
        Call(ctx, base, object_update_colors, handle);
        const double zero = Real(kZero);
        if (const uint32_t now = Data(ctx, handle); Load16(now + 336) != kNoneShort)
        {
            // Its animation begins without a step from the last one
            const uint32_t animation = now + uint32_t(Short(now + 336));
            StoreFloat(animation + 104, zero);
            StoreFloat(animation + 108, zero);
            Store16(animation + 114, 0);
            Call(ctx, base, object_wake, handle);
        }
        Call(ctx, base, object_wake, handle);
        const bool hasMoved = True(Call(ctx, base, object_apply_placed_pose, handle));
        if (!hasMoved)
            Call(ctx, base, object_place_with_children, handle);  // works out where its bones are

        // Where it is on the map, and in the world of the physics
        if (GameKeepsMap(ctx))
        {
            if (Load8(data + 314) == 0)
                Store8(data + 314, Call(ctx, base, object_find_cluster, handle, data + 316));
            Call(ctx, base, object_connect_to_map, handle, 1u, Load8(data + 314) != 0 ? data + 316 : 0u);
        }
        Call(ctx, base, object_reconnect_physics, handle, 0u, 0u);
        if (!hasMoved)
            Call(ctx, base, object_adjust_nodes, handle);
        SetBits(object + 172, 1 << 1, Bit(Load32(data + 24), 5));
        Call(ctx, base, object_wake_physics, handle);
        if (Load8(ObjectEntry(ctx, handle) + 3) != 5)
            Call(ctx, base, object_new_attachments, handle);
        Call(ctx, base, object_create_attachments, handle);
        ForEachPart(TypeOf(Data(ctx, handle)), 68, [&](uint32_t function, uint32_t) { CallIndirect(ctx, base, function, handle); });

        // Its first effect
        if (const uint32_t effect = Load32(definition + 124); effect != kNone)
        {
            Store32(frame.Address(24), effect);
            Store32(frame.Address(4), 1);
            ctx.f1.f64 = zero;
            ctx.f2.f64 = zero;
            Call(ctx, base, effect_start_at_object, effect, data + 104, 0u, handle);
        }
        Call(ctx, base, object_begin_damage, handle);
        SetBits(object + 4, kIsOnMap, wasOnMap);
        if (const uint32_t holder = Load32(data + 324); holder != kNone)
            Call(ctx, base, object_attach_to_marker, holder, Load32(data + 328), handle, Load32(data + 332));
        if (startsHidden)
            Call(ctx, base, object_set_hidden, handle, 1u);
        if (Bit(Load32(object + 4), 17) && !Bit(Load8(entry + 2), 0) && GameKeepsMap(ctx))
        {
            const uint32_t bits = Load32(data + 24);
            if ((bits & kIsHidden) == 0 && ((bits & kIsHiddenUnless) == 0 || Load8(object + 28) != 0xFF))
                Call(ctx, base, object_delete, handle);
        }
    }
    SetBits(object + 4, kIsNew, false);
    if (!isMade)
    {
        if (hasRoom)
            Call(ctx, base, object_run_noted_parts, handle);
        Call(ctx, base, object_delete_with_offset_entry, handle);
        return kNone;
    }

    // Does the scenario say something about this object? Then note what
    const uint32_t globalsTag = Load32(kScenario), listTag = Load32(globalsTag + 1788);
    if (listTag == kNone)
        return handle;
    const uint32_t lists = TagData(listTag), name = object + 148;
    if (int32_t(Load32(lists + 40)) > 0)
        if (const uint32_t found = Call(ctx, base, scenario_object_find_by_id, name, globalsTag, frame.Address(24)); found != 0)
            if (const uint32_t id = Load32(found + 52); id != 0)
            {
                uint32_t number = id == kSpecialId ? kSpecialNumber : kNone;
                const int32_t count = int32_t(Load32(lists + 40));
                for (int32_t i = 0; i < count; ++i)
                    if (Load32(Load32(lists + 44) + uint32_t(i) * 92 + 12) == id)
                    {
                        number = uint32_t(i);
                        break;
                    }
                Store32(object + 344, number);
            }
    const auto FindName = [&](uint32_t list, uint32_t entrySize) {
        const int32_t count = int32_t(Load32(list));
        for (int32_t i = 0; i < count; ++i)
            if (True(Call(ctx, base, object_ids_equal, name, Load32(list + 4) + uint32_t(i) * entrySize)))
            {
                Store32(object + 348, uint32_t(i));
                break;
            }
    };
    FindName(lists + 52, 80);
    if (Load32(object + 348) == kNone)
        FindName(lists + 64, 44);
    return handle;
})

// Puts an object to rest, with all that hangs on it: it is taken off the map, and each kind of object may do something of its own.
//   In:  r3 object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8231A730, object_put_to_rest, {
    constexpr uint32_t kFunctions = 0x8273CB08, kFunctionCount = 11;
    const uint32_t handle = ctx.r3.u32, object = Data(ctx, handle);
    GuestFrame frame(ctx, base, 48);
    // It goes first, then all that hangs on it
    Call(ctx, base, object_delete, handle);
    for (uint32_t child = Load32(object + 12); child != kNone;)
    {
        const uint32_t next = Load32(Data(ctx, child) + 8);
        Call(ctx, base, object_put_to_rest, child);
        child = next;
    }
    // The kinds of objects
    for (uint32_t i = 0; i < kFunctionCount; ++i)
        CallIndirect(ctx, base, Load32(kFunctions + i * 4), handle);
    return ctx.r3.u32;
})

// Deletes an object at once, with all that hangs on it.
//   In:  r3 handle: the object: {.., +12 the first thing that hangs on it, +16 what it hangs on itself, .., +232 first entry in the list of
//          what belongs to it}
//        r4 isFirst: 1: also take it off what it hangs on. For the things on it this isn't needed
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8231A7D0, object_delete_now, {
    constexpr uint32_t kOwnerSize = 64;
    const uint32_t handle = ctx.r3.u32, isFirst = ctx.r4.u32, object = Data(ctx, handle);
    GuestFrame frame(ctx, base, 80);
    // Take it out of the world
    if (True(isFirst))
    {
        if (Load32(object + 16) != kNone)
            Call(ctx, base, object_let_go_of_parent, handle);
        Call(ctx, base, object_deactivate, handle, 0u);
        if (Bit(Load32(object + 4), 8))
            Call(ctx, base, object_disconnect_from_map, handle, 1u);
    }
    // What belongs to it: a list, each with the number of the next one
    const uint32_t current = Data(ctx, handle);
    for (uint32_t which = Load32(current + 232); which != kNone;)
    {
        const uint32_t link = TlsElement(ctx, tls::kWidgets, which, 12), thing = Load32(link + 4), next = Load32(link + 8);
        if (thing != kNone)
            CallIndirect(ctx, base, Load32(kAttachmentEnds + uint32_t(Short(link + 2)) * kOwnerSize), thing);
        Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kWidgets), which);
        which = next;
    }
    Store32(current + 232, kNone);
    Call(ctx, base, object_delete_attachments, handle);
    // Then the objects that hang on it, in the same way
    for (uint32_t child = Load32(object + 12); child != kNone;)
    {
        const uint32_t next = Load32(Data(ctx, child) + 8);
        Call(ctx, base, object_delete_now, child, 0u);
        child = next;
    }
    // Physics, shadows and so on, and at last its memory
    Call(ctx, base, object_end_impacts, handle);
    Call(ctx, base, object_hanging_things_delete, handle, 1u);
    Call(ctx, base, object_remove_physics, handle, 0u);
    Call(ctx, base, object_early_mover_remove, handle);
    Call(ctx, base, object_run_noted_parts, handle);
    return Call(ctx, base, object_delete_with_offset_entry, handle);
})

// Gives some parts of an object (its regions, such as an arm or a helmet) another look, for example a damaged one.
//   In:  r3 handle: the object
//        r4 region: which region, or -1 for all: for object_choose_region_variants
//        r5 look: which look
//        r6 how: how it is chosen
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8231C1B0, object_change_regions, {
    const uint32_t handle = ctx.r3.u32, region = ctx.r4.u32, look = ctx.r5.u32, how = ctx.r6.u32;
    const uint32_t object = Data(ctx, handle), definition = TagData(Load32(object));
    // No model, no parts
    if (Load32(definition + 64) == kNone)
        return handle;
    GuestFrame frame(ctx, base, 128);
    const uint32_t countAt = frame.Address(16), regionsAt = frame.Address(20), moreAt = frame.Address(24), before = frame.Address(32);
    Call(ctx, base, object_get_node_counts, handle, countAt, regionsAt, 0u, moreAt);
    const uint32_t count = Load32(countAt), regions = Load32(regionsAt);
    // Remember how it looked, then choose
    Call(ctx, base, memory_copy, before, regions, count);
    Store32(frame.Address(4), regions);
    Store32(frame.Address(12), Load32(moreAt));
    Call(ctx, base, object_choose_region_variants, handle, Load32(definition + 64), uint32_t(Byte(object + 186)), region, look, how, kNone,
        0u);
    // Everything that depends on the looks: which bones are there, what hangs on them, the physics
    Call(ctx, base, object_compute_node_mask, handle);
    Call(ctx, base, object_move_attached_effects, handle);
    Call(ctx, base, object_versions_changed, handle, count, before);  // the physics compares them with those from before
    return Call(ctx, base, object_wake, handle);
})

// Works out where all bones of an object are in the world: first how its animation bends them, then one after another from the root,
// because each hangs on another. What the physics moves ("ragdoll") stays as it is.
//   In:  r3 object {+84 place, +96 forward, +108 up, +144 size, +160 its body in the physics, +312 how each bone is bent, +336 its
//        animation}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8231D8D0, object_place_nodes, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kIsMasked = 1 << 30, kIsStale = 1 << 14;  // bits of the object
    constexpr uint32_t kMaskMade = 0x831DB0E4, kMask = 0x8319A59C, kNoTurn = 0x8203AAA8, kMaskSize = 32;
    const uint32_t handle = ctx.r3.u32, object = Data(ctx, handle), definition = TagData(Load32(object));
    GuestFrame frame(ctx, base, 352);
    const uint32_t nodeCount = NodeCountOf(object), nodes = NodesOf(object), done = frame.Address(112);
    const auto HasKind = [&](uint32_t from) { return (ShiftBit(uint32_t(Short(from))) & kIsBiped) != 0; };
    const auto IsAlone = [&] { return Bit(Load16(Data(ctx, handle) + 1096), 9); };  // of a biped
    Store32(frame.Address(16), nodeCount);
    SetBits(object + 4, kIsMasked, false);
    SetBits(object + 4, kIsStale, false);

    // Which bones has the physics placed already?
    for (uint32_t i = 0; i < kMaskSize; i += 8)
        Store64(done + i, 0);
    if (const uint32_t body = Load32(object + 160); body != kNone && Bit(Load32(object + 172), 7))
    {
        const bool isBiped = HasKind(definition);
        if (!isBiped || !IsAlone())
        {
            const uint32_t bodyData = Load32(Load32(kPhysicsBodies) + 68) + (body & 0xFFFF) * 144;
            if (isBiped)
                Call(ctx, base, biped_get_leap_fade, handle);
            else
                ctx.f1.f64 = Real(kZero);
            Call(ctx, base, bones_follow_physics, bodyData, done);
        }
    }

    const uint32_t model = Load32(definition + 64) == kNone ? 0 : TagData(Load32(definition + 64));
    if (model == 0 || Load32(model + 12) == kNone)
    {
        // It has no bones to speak of: only the place of the whole object
        const Holder holder = HolderOf(ctx, object);
        ctx.f1.f64 = Real(object + 144);
        Store32(frame.Address(4), nodes);
        return Call(ctx, base, object_make_matrix, handle, object + 84, object + 96, object + 108, 0u, Load32(object + 4) >> 10 & 1,
            holder.node, holder.isMirrored);
    }

    // How each bone is bent
    const uint32_t look = TagData(Load32(model + 12));
    const bool hasPoses = Load16(Data(ctx, handle) + 312) != kNoneShort;
    const uint32_t poses =
        hasPoses ? object + uint32_t(Short(object + 312)) : Call(ctx, base, skinning_matrices_set, look, nodeCount);
    const Holder holder = HolderOf(ctx, object);
    bool isRootAnimated = false;
    const auto KeepsPose = [&] {
        if (Bit(Load32(Data(ctx, handle) + 4), 29))
            return true;
        return HasKind(definition) && int16_t(Call(ctx, base, unit_state_ask_at_32, handle)) != 0 && !IsAlone();
    };
    if (!KeepsPose())
    {
        if (hasPoses)
            Call(ctx, base, palette_copy_padded, look, nodeCount, poses);
        const uint32_t animation = object + uint32_t(Short(object + 336));
        if (Load16(Data(ctx, handle) + 336) != kNoneShort && Load32(animation + 124) != kNone)
        {
            // Some bones may be left out, but only if their last pose is still there
            uint32_t mask = 0;
            if ((Load32(kMaskMade) & 1) == 0)
                Store32(kMaskMade, Load32(kMaskMade) | 1);
            if (hasPoses && !True(Call(ctx, base, node_mask_is_empty, model + 240)))
            {
                mask = kMask;
                Copy(mask, model + 240, kMaskSize);
                for (uint32_t i = 0; i < kMaskSize; i += 4)
                    Store32(mask + i, ~Load32(mask + i));
                Call(ctx, base, node_set_shorten, mask, nodeCount);
            }
            ctx.f1.f64 = Real(kOne);
            Call(ctx, base, object_animate_nodes, handle, 0u, look, animation, mask, nodeCount, poses, 1u);
            SetBits(object + 4, kIsMasked, mask != 0);
            if (True(Call(ctx, base, animation_state_keyframes_enabled, animation)))
            {
                uint32_t playing = 0;
                if (Load16(animation + 10) < 0x8000)
                    playing = Call(ctx, base, animation_graph_get_animation, TagData(Load32(animation)), Load32(animation + 8));
                ctx.r3.u64 = playing;
                isRootAnimated = Bit(Load16(playing + 22), 1);
            }
        }
    }
    if (Load32(look + 48) == 0)
        Copy(poses, kNoTurn, kPoseSize);

    // The root
    if ((Load32(done) & 1) == 0)
    {
        if (isRootAnimated)
            Call(ctx, base, matrix4x3_from_orientation, nodes, poses);
        else
        {
            const uint32_t place = frame.Address(40), up = frame.Address(56), forward = frame.Address(72);
            const uint32_t first = frame.Address(24), second = frame.Address(88), root = frame.Address(144);
            Copy(place, object + 84, 12);
            Copy(forward, object + 96, 12);
            Copy(up, object + 108, 12);
            if (Load32(object + 208) != kNone && (Load8(object + 214) & 1) != 0)
            {
                // In a network game it may be shown a bit elsewhere, so that it doesn't jump when its true place comes in
                if (True(Call(ctx, base, object_correction_get_position, handle, first)))
                    Copy(place, first, 12);
                if (True(Call(ctx, base, object_correction_get_directions, handle, first, second)))
                {
                    Copy(forward, first, 12);
                    Copy(up, second, 12);
                }
            }
            ctx.f1.f64 = Real(object + 144);
            Store32(frame.Address(4), root);
            Call(ctx, base, object_make_matrix, handle, place, forward, up, 0u, Load32(object + 4) >> 10 & 1, holder.node,
                holder.isMirrored);
            Call(ctx, base, matrix4x3_multiply_by_pose, root, poses, nodes);
        }
        ForEachPart(TypeOf(Data(ctx, handle)), 152, [&](uint32_t function, uint32_t) { CallIndirect(ctx, base, function, handle, nodes); });
    }
    // All others, each from the one that it hangs on. That one always comes earlier in the list
    for (int32_t i = 1; i < int32_t(Load32(look + 48)); ++i)
    {
        const uint32_t which = uint32_t(i);
        if (Bit(Load32(done + (which >> 5) * 4), which & 31))
            continue;
        const uint32_t parent = uint32_t(Short(Load32(look + 52) + which * 96 + 4));
        Call(ctx, base, matrix4x3_multiply_by_pose, nodes + parent * kNodeSize, poses + which * kPoseSize, nodes + which * kNodeSize);
    }
    if (nodes != 0 && int32_t(nodeCount) > 0 && HasKind(TagData(Load32(Data(ctx, handle)))))
        Call(ctx, base, biped_put_feet_on_ground, handle, nodeCount, nodes);
    return ctx.r3.u32;
})

// Lets each part of an object's type change its bones after they were placed, such as the wheels of a vehicle.
//   In:  r3 object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8231EB20, object_adjust_nodes, {
    const uint32_t handle = ctx.r3.u32, object = Data(ctx, handle), modelTag = Load32(TagData(Load32(object)) + 64);
    if (modelTag == kNone)
        return handle;
    // Only if it has a visible model and animations
    const uint32_t model = TagData(modelTag);
    if (Load32(model + 12) == kNone || Load32(model + 44) == kNone)
        return handle;
    GuestFrame frame(ctx, base, 48);
    const uint32_t count = NodeCountOf(object), nodes = NodesOf(object);
    ForEachPart(TypeOf(object), 156,
        [&](uint32_t function, uint32_t) { CallIndirect(ctx, base, function, handle, count, nodes); });
    return ctx.r3.u32;
})

// Lets each part of an object's type complete the description of a new object.
//   In:  r3 the description, see object_new {its tag, ..}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82349360, object_type_complete_placement, {
    const uint32_t data = ctx.r3.u32;
    // The kind of the tag (four letters) says which type it is
    const uint32_t kinds = Load32(Load32(kTagTable) + 4), kind = uint32_t(Short(Load32(kTagAddresses) + uint32_t(Short(data + 2)) * 8));
    const uint32_t letters = Load32(kinds + kind * 16);
    GuestFrame frame(ctx, base, 32);
    for (uint32_t i = 0; i < kTypeCount; ++i)
    {
        const uint32_t type = Load32(kObjectTypes + i * 4);
        if (Load32(type + 4) != letters)
            continue;
        ForEachPart(type, 52, [&](uint32_t function, uint32_t) { CallIndirect(ctx, base, function, data); });
        break;
    }
    return ctx.r3.u32;
})

// Lets each part of a new object's type prepare itself, until one says that it can't.
//   In:  r3 handle: the object: {.., +300 notes which parts have done it: a bit for each}
//        r4 data: the description, see object_new
//        r5 hasFailed: where to note that it has failed
//   Out: r3 = 1 if all could
// (name unconfirmed)
H3_REPLACE_INT(82349448, object_type_new, {
    const uint32_t handle = ctx.r3.u32, data = ctx.r4.u32, hasFailed = ctx.r5.u32, object = Data(ctx, handle);
    GuestFrame frame(ctx, base, 64);
    const uint32_t partsDone = object + 300;
    bool isMade = true;
    Store32(partsDone, 0);
    ForEachPart(TypeOf(object), 56, [&](uint32_t function, uint32_t which) {
        // The bits tell later which parts have to clean up again
        SetBits(partsDone + (which >> 5) * 4, 1u << (which & 31), isMade);
        if (isMade)
            isMade = True(CallIndirect(ctx, base, function, handle, data, hasFailed));
    });
    return isMade ? 1 : 0;
})
