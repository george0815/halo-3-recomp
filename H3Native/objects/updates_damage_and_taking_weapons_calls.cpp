// Unpacking of compressed data, how objects are put together and updated, what happens to a character after damage, and how it takes and
// drops weapons.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/string_names.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"

#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(820800C8, large_memset);
H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(820817B0, memory_copy_fast);
H3_GAME_FUNCTION(82098818, game_has_several_coop_players);
H3_GAME_FUNCTION(8209A030, weapon_is_melee_only);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209F748, object_get_node_counts);
H3_GAME_FUNCTION(820A1CB8, vehicle_passenger_iterator_new);
H3_GAME_FUNCTION(820A1D78, object_passenger_iterator_next);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820A94D0, object_get_root_location);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820C04A8, unit_get_muzzle);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820D5C20, player_next_user_get);
H3_GAME_FUNCTION(820D9470, unit_choose_next_weapon);
H3_GAME_FUNCTION(820DB468, animation_state_record_initialize);
H3_GAME_FUNCTION(820DB4C8, animation_state_record_clear);
H3_GAME_FUNCTION(820DCD10, record44_reset);
H3_GAME_FUNCTION(820E0028, animation_graph_find_animation);
H3_GAME_FUNCTION(820E3258, object_place_with_children);
H3_GAME_FUNCTION(820E4140, object_get_function_value);
H3_GAME_FUNCTION(820ED798, animation_channel_start_playing);
H3_GAME_FUNCTION(820EDAF8, animation_state_seek);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820F4318, object_placement_data_initialize);
H3_GAME_FUNCTION(820F64D0, material_hit_find_effects);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(820FC7C8, object_set_persistent);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(820FD160, sound_play_impulse);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(82107888, bones_follow_physics);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(82116480, object_cluster_reference_iterator_new);
H3_GAME_FUNCTION(82122888, effects_start_three_at_place);
H3_GAME_FUNCTION(82122958, sound_play_three_at_point);
H3_GAME_FUNCTION(8212BA38, unit_get_zoom_magnification);
H3_GAME_FUNCTION(82130598, unit_get_first_other_weapon);
H3_GAME_FUNCTION(82143A28, game_fmod);  // fmod
H3_GAME_FUNCTION(821BE450, object_versions_changed);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(822197A0, argument_list_initialize);
H3_GAME_FUNCTION(82233E08, effect_start_at_object);
H3_GAME_FUNCTION(8223E4B8, damage_response_start_for_users);
H3_GAME_FUNCTION(822635A8, object_choose_region_variants);
H3_GAME_FUNCTION(82275968, engine_unit_was_killed);
H3_GAME_FUNCTION(822FB1A8, animation_with_blends_update);
H3_GAME_FUNCTION(82314990, bitstream_read_byte);
H3_GAME_FUNCTION(82314BB0, inflate_bits_read);
H3_GAME_FUNCTION(82314EE8, unpack_stored_block);
H3_GAME_FUNCTION(82315170, inflate_stored);
H3_GAME_FUNCTION(823163B8, inflate_make_codes_and_unpack);
H3_GAME_FUNCTION(82316440, inflate_own_codes);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(8231AD80, datum_list_iterator_next);
H3_GAME_FUNCTION(8231AF60, object_attach_marker_to_marker);
H3_GAME_FUNCTION(8231B438, object_attach_to_node);
H3_GAME_FUNCTION(8231C050, object_compute_node_mask);
H3_GAME_FUNCTION(8231D1C8, object_update_from_physics);
H3_GAME_FUNCTION(8231D560, object_update_all);
H3_GAME_FUNCTION(8231D8D0, object_place_nodes);
H3_GAME_FUNCTION(8231E6B0, object_update_sphere_and_place);
H3_GAME_FUNCTION(8231EB20, object_adjust_nodes);
H3_GAME_FUNCTION(8231FA68, object_move_attached_effects);
H3_GAME_FUNCTION(8231FBA0, object_update_lights);
H3_GAME_FUNCTION(82320120, object_ids_equal);
H3_GAME_FUNCTION(823216E8, unit_begin_recovery_wait);
H3_GAME_FUNCTION(82324878, unit_stop_zoom);
H3_GAME_FUNCTION(823269B8, object_remember_attacker);
H3_GAME_FUNCTION(82326DF8, unit_begin_death);
H3_GAME_FUNCTION(823282F0, unit_cancel_weapon_pickup);
H3_GAME_FUNCTION(823287F0, unit_empty_hands);
H3_GAME_FUNCTION(82329008, unit_draw_weapon);
H3_GAME_FUNCTION(823291B0, unit_may_hold_weapon);
H3_GAME_FUNCTION(82329390, unit_get_ways_to_take_weapon);
H3_GAME_FUNCTION(8232A300, unit_drop_item);
H3_GAME_FUNCTION(8232A728, unit_set_weapon);
H3_GAME_FUNCTION(8232DBB8, unit_fade_reduce);
H3_GAME_FUNCTION(8232E440, unit_describe_killer);
H3_GAME_FUNCTION(8232E608, object_describe_attachment);
H3_GAME_FUNCTION(82336398, object_destroy_or_kill);
H3_GAME_FUNCTION(82336BC0, damage_area);
H3_GAME_FUNCTION(8234B158, weapon_can_be_dual_wielded);
H3_GAME_FUNCTION(82351508, unit_take_into_hand);
H3_GAME_FUNCTION(82352890, unit_say_damage);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(82355A60, motor_stop_slots);
H3_GAME_FUNCTION(8235C440, item_set_owner);
H3_GAME_FUNCTION(8235CE28, item_take_in_hand);
H3_GAME_FUNCTION(8235CE88, object_put_on_other);
H3_GAME_FUNCTION(82361E60, object_has_animation_or_for_fighting);
H3_GAME_FUNCTION(8240A6C8, network_event_send_to_player);
H3_GAME_FUNCTION(824738C0, first_person_weapons_set_hidden);
H3_GAME_FUNCTION(82491C10, message_choose);
H3_GAME_FUNCTION(824F8FC8, ai_handle_death);
H3_GAME_FUNCTION(824F9DC0, ai_note_damage);
H3_GAME_FUNCTION(824F9FE0, unit_actor_damage_direction_set);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258F458, game_abort);
H3_GAME_FUNCTION(8259FE40, SwitchToFiber);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    namespace names = h3::native::names;
    constexpr uint32_t kNoDirection = 0x8203AA90, kForward = 0x8203AACC;  // (0, 0, 0) and (1, 0, 0)
    constexpr uint32_t kIsCampaign = 1, kIsMultiplayer = 2;  // the kind of game, at +16 of the game's state
    constexpr uint32_t kPlayerBytes = 880;

    bool Bit(uint32_t word, uint32_t which) { return (word >> which & 1) != 0; }
    uint32_t Now(const PPCContext& ctx) { return Load32(TlsSlot(ctx, kGameTime) + 12); }
    int32_t ToTicks(const PPCContext& ctx, double seconds)
    {
        const double ticksPerSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
        return ppc::Fctiwz(Single(ticksPerSecond * seconds + Real(kHalf)));
    }
    void Clear(uint32_t at, uint32_t bytes)
    {
        for (uint32_t i = 0; i < bytes; i += 4)
            Store32(at + i, 0);
    }
    // The weapon in a unit's first (0) or second hand (1), or -1
    uint32_t WeaponInHand(uint32_t data, uint32_t hand)
    {
        const int32_t slot = Byte(data + 602 + hand);
        return slot == -1 ? kNone : Load32(data + uint32_t(slot + 152) * 4);
    }

    // Every kind of object is made of parts (one that all have, one for units, one for bipeds...). Each part has a list of functions for
    // what can happen to an object. Gives where the addresses of the lists for this object begin; a 0 ends them
    uint32_t PartsOf(uint32_t data)
    {
        return Load32(kObjectTypes + uint32_t(Byte(data + 154)) * 4) + 172;
    }
    // The first part's function at this place in the lists, or 0
    uint32_t FirstPartFunction(uint32_t data, uint32_t which)
    {
        for (uint32_t part = PartsOf(data); Load32(part) != 0; part += 4)
            if (const uint32_t function = Load32(Load32(part) + which); function != 0)
                return function;
        return 0;
    }

    // Writes how something is turned and where it is: {how large, forward, left, up, the place}. Not turned at all
    void MakeStraight(uint32_t matrix, double scale)
    {
        const double zero = Real(kZero), one = Real(kOne);
        StoreFloat(matrix, scale);
        for (uint32_t i = 0; i < 9; ++i)
            StoreFloat(matrix + 4 + i * 4, i % 4 == 0 ? one : zero);
    }
    void Negate(uint32_t vector)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(vector + i, -Real(vector + i));
    }

    // The state of unpacking {the next bits, up to 64, +8 how many, .., +6140 -> how many bytes came in, +6144 -> how many may go out,
    // +6148 the next byte in, +6152 how many are left, .., +6160 where to write, +6164 how much room is left, .., +6172 the answer,
    // .., +6180 who waits for it, +6184 the last 32 kB, .., +38952 how many bytes wait to be written, +38956 bits}
    constexpr uint32_t kUnpackAnswer = 6172, kUnpackWaits = 38952, kUnpackBits = 38956;
    // Notes how far it is, and lets the one that waits for the data go on
    void ReportUnpacking(PPCContext& ctx, uint8_t* base, uint32_t state, int32_t answer)
    {
        const uint32_t cameIn = Load32(state + 6140);
        Store32(cameIn, Load32(cameIn) - Load32(state + 6152));
        const uint32_t goesOut = Load32(state + 6144);
        Store32(goesOut, Load32(goesOut) - Load32(state + 6164));
        Store32(state + kUnpackAnswer, uint32_t(answer));
        const uint32_t waiter = Load32(state + 6180);
        ctx.r3.u64 = waiter;
        if (waiter != 0)
            Call(ctx, base, SwitchToFiber, waiter);
    }
}

// Gets the next 32 bits of compressed data ready.
//   In:  r3 the state of unpacking
// (name unconfirmed)
H3_REPLACE_INT(82314AE8, unpack_get_more_bits, {
    const uint32_t state = ctx.r3.u32, leftAt = state + 6152;
    GuestFrame frame(ctx, base, 32);
    const int32_t left = int32_t(Load32(leftAt) - 4);
    Store32(leftAt, uint32_t(left));
    uint32_t next = 0;
    if (left < 0)
    {
        // Fewer than four bytes are left: get them one by one, which waits for more data
        Store32(leftAt, uint32_t(left) + 4);
        for (uint32_t i = 0; i < 4; ++i)
            next |= Call(ctx, base, bitstream_read_byte, state) << (i * 8);
    }
    else
    {
        // The lowest byte comes first
        const uint32_t at = Load32(state + 6148);
        next = __builtin_bswap32(Load32(at));
        Store32(state + 6148, at + 4);
    }
    // There can be fewer than no bits: some were already taken from the ones that come now
    const uint32_t count = Load32(state + 8) + 32;
    Store32(state + 8, count);
    Store64(state, Load64(state) | ((count & 127) > 63 ? 0 : uint64_t(next) << (count & 63)));
    return ctx.r3.u32;
})

// Writes unpacked data to where it is wanted. When there is no room left, it says so and waits.
//   In:  r3 the state of unpacking
// (name unconfirmed)
H3_REPLACE_INT(82314DB0, unpack_write_out, {
    constexpr uint32_t kIsSlowMemory = 0x20;  // reading it back would be slow, so another way of copying is better
    constexpr int32_t kNeedsRoom = -7;
    const uint32_t state = ctx.r3.u32, window = state + 6184, toAt = state + 6160, roomAt = state + 6164;
    GuestFrame frame(ctx, base, 80);
    int32_t left = int32_t(Load32(state + kUnpackWaits));
    uint32_t done = 0;
    while (left != 0)
    {
        // As much at once as fits
        const int32_t room = int32_t(Load32(roomAt)), now = left < room ? left : room;
        const bool isSlow = (Load8(state + kUnpackBits) & kIsSlowMemory) != 0;
        Call(ctx, base, isSlow ? memory_copy_fast : memory_copy, Load32(toAt), window + done, uint32_t(now));
        left -= now;
        done += uint32_t(now);
        const uint32_t roomLeft = Load32(roomAt) - uint32_t(now);
        Store32(roomAt, roomLeft);
        Store32(toAt, Load32(toAt) + uint32_t(now));
        // No room left: whoever wants the data takes what is there and maybe gives new room
        if (roomLeft != 0)
            continue;
        ReportUnpacking(ctx, base, state, 0);
        if (left > 0 && Load32(roomAt) == 0)
            ReportUnpacking(ctx, base, state, kNeedsRoom);
    }
    // All of it is written
    Store32(state + kUnpackWaits, 0);
    return ctx.r3.u32;
})

// Unpacks one block. Its first two bits say how it is packed.
//   In:  r3 the state of unpacking
// (name unconfirmed)
H3_REPLACE_INT(82316758, unpack_block, {
    constexpr uint32_t kIsStored = 0, kUsesUsualCodes = 1, kHasOwnCodes = 2, kIsBroken = 3;
    constexpr uint32_t kIsWritten = 0x40;
    constexpr int32_t kBadData = -3;
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    switch (Call(ctx, base, inflate_bits_read, state, 2u))
    {
    case kIsStored:
        // Not packed at all
        Call(ctx, base, (Load8(state + kUnpackBits) & kIsWritten) != 0 ? unpack_stored_block : inflate_stored, state);
        break;
    case kUsesUsualCodes:
    {
        // How many bits the code for each byte or length has is always the same: fill the list in
        struct Part { uint32_t begin, bits, count; };
        for (const Part& part : {Part{16, 8, 144}, Part{160, 9, 112}, Part{272, 7, 24}, Part{296, 8, 8}, Part{304, 5, 32}})
            Call(ctx, base, large_memset, state + part.begin, part.bits, part.count);
        Call(ctx, base, inflate_make_codes_and_unpack, state);
        break;
    }
    case kHasOwnCodes:
        Call(ctx, base, inflate_own_codes, state);
        break;
    case kIsBroken:
        ReportUnpacking(ctx, base, state, kBadData);
        Call(ctx, base, game_abort);  // never comes back
        break;
    }
    return ctx.r3.u32;
})

// Is an object in one of the rooms of a list?
//   In:  r3 the object's handle; r4 the list: one bit for each room, 256 for each part of the level
//   Out: r3 = 1 if so, or if the object counts everywhere
// (name unconfirmed)
H3_REPLACE_INT(823180B8, object_is_in_rooms, {
    constexpr uint32_t kIsEverywhere = 1, kDecide = 88;
    constexpr uint32_t kLargeTypes = 704;  // one bit for each type that can fill several rooms
    const uint32_t object = ctx.r3.u32, rooms = ctx.r4.u32, entry = ObjectEntry(ctx, object), data = Load32(entry + 12);
    GuestFrame frame(ctx, base, 64);
    const uint32_t answer = frame.Address(0);
    Store8(answer, 0);
    if (Bit(Load32(data + 4), kIsEverywhere) || Load32(TlsSlot(ctx, kGame) + 16) == kIsMultiplayer)
        return 1;
    // Large ones know it better by themselves
    if ((ShiftBit(Load8(entry + 3)) & kLargeTypes) != 0)
        for (uint32_t part = PartsOf(data); Load32(part) != 0; part += 4)
            if (const uint32_t decide = Load32(Load32(part) + kDecide); decide != 0)
                if (True(CallIndirect(ctx, base, decide, object, rooms, answer)))
                    return Load8(answer);
    const int32_t levelPart = Byte(entry + 4);
    if (levelPart == -1)
        return Load8(answer);
    const uint32_t room = Load8(entry + 5);
    return Bit(Load32(rooms + (uint32_t(levelPart) * 8 + (room >> 5)) * 4), room & 31) ? 1 : 0;
})

// Attaches an object to another one, where both have a place with a name. Some kinds of objects do that in their own way.
//   In:  r3 the object to attach it to; r4 the name of the place there; r5 the object; r6 the name of its own place
// (name unconfirmed)
H3_REPLACE_INT(8231AE90, object_attach_to_marker, {
    constexpr uint32_t kAttach = 104;
    const uint32_t to = ctx.r3.u32, place = ctx.r4.u32, object = ctx.r5.u32, ownPlace = ctx.r6.u32, data = Data(ctx, object);
    GuestFrame frame(ctx, base, 48);
    if (Load32(data + 16) == kNone)
        if (const uint32_t attach = FirstPartFunction(data, kAttach); attach != 0)
            CallIndirect(ctx, base, attach, to, place, object, ownPlace);
    // Still not attached: do it in the usual way
    if (Load32(data + 16) == kNone)
        Call(ctx, base, object_attach_marker_to_marker, to, place, object, ownPlace);
    return ctx.r3.u32;
})

// The same for a bone instead of a place with a name.
//   In:  r3 the object to attach it to; r4 the object; r5 which bone
// (name unconfirmed)
H3_REPLACE_INT(8231B370, object_attach_to_bone, {
    constexpr uint32_t kAttach = 108;
    const uint32_t to = ctx.r3.u32, object = ctx.r4.u32, bone = ctx.r5.u32, data = Data(ctx, object);
    GuestFrame frame(ctx, base, 48);
    // Only if it hangs on nothing yet. Some kinds of objects have a function of their own for that
    if (Load32(data + 16) == kNone)
        if (const uint32_t attach = FirstPartFunction(data, kAttach); attach != 0)
            CallIndirect(ctx, base, attach, to, object, bone);
    // The others are attached in the usual way
    if (Load32(data + 16) == kNone)
        Call(ctx, base, object_attach_to_node, to, object, bone);
    return ctx.r3.u32;
})

// Moves an object from the place that it has inside another one to the same place in the level.
//   In:  r3 the object's handle; r4 how the other one is turned and where it is (13 numbers)
// (name unconfirmed)
H3_REPLACE_INT(8231B8B0, object_move_out_of, {
    const uint32_t object = ctx.r3.u32, outside = ctx.r4.u32;
    GuestFrame frame(ctx, base, 208);
    const uint32_t result = frame.Address(0), turned = frame.Address(64), moved = frame.Address(128);
    const uint32_t data = Data(ctx, object);  // {.., +84 the place, +96 forward, +108 up}
    MakeStraight(result, Real(kOne));
    Copy(result + 40, data + 84, 12);
    Call(ctx, base, matrix4x3_from_forward_and_up, turned, data + 96, data + 108);
    // First where it is, then how it is turned there
    Call(ctx, base, matrix4x3_multiply, outside, result, moved);
    Call(ctx, base, matrix4x3_multiply, moved, turned, result);
    Call(ctx, base, object_move_and_tell, object, result + 40, result + 4, result + 28, 0u, 0u);
    return ctx.r3.u32;
})

// Chooses again which version of each of its parts an object shows (whole, damaged, gone...), and updates what depends on that.
//   In:  r3 the object's handle; r5, r6, r7 are passed on
// (name unconfirmed)
H3_REPLACE_INT(8231C2A0, object_choose_versions_again, {
    const uint32_t object = ctx.r3.u32, a = ctx.r5.u32, b = ctx.r6.u32, c = ctx.r7.u32;
    const uint32_t data = Data(ctx, object), tag = TagData(Load32(data));
    GuestFrame frame(ctx, base, 128);
    if (Load32(tag + 64) == kNone)
        return ctx.r3.u32;  // it has no model
    const uint32_t bytesAt = frame.Address(16), listAt = frame.Address(20), moreAt = frame.Address(24), before = frame.Address(32);
    Call(ctx, base, object_get_node_counts, object, bytesAt, listAt, 0u, moreAt);
    const uint32_t bytes = Load32(bytesAt), versions = Load32(listAt);
    // Remember which versions it showed until now, to see afterwards what has changed
    Call(ctx, base, memory_copy, before, versions, bytes);
    // The ninth and the tenth value, for which there are no registers
    Store32(frame.Address(4), versions);
    Store32(frame.Address(12), Load32(moreAt));
    Call(ctx, base, object_choose_region_variants, object, Load32(tag + 64), uint32_t(Byte(data + 186)), kNone, kNone, c, a, b);
    // Which bones count depends on the versions, too, and so do effects that hang on parts
    Call(ctx, base, object_compute_node_mask, object);
    Call(ctx, base, object_move_attached_effects, object);
    return Call(ctx, base, object_versions_changed, object, bytes, before);
})

// May a player see an object, or be so close that its disappearing would be noticed?
//   In:  r3 the object's handle
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8231CB70, object_players_would_notice, {
    constexpr uint32_t kRoomsInUse = 63544;                // in the game's state: one bit for each room that is active
    constexpr uint32_t kNoRoom = 0xFF, kIsConnected = 1, kIsInRooms = 8, kIsHidden = 18;
    constexpr uint32_t kFarther = 0x8202B128, kUsualSquare = 0x82058A7C;  // 1.2; 1600 = 40 * 40
    constexpr uint32_t kHalfView = 0x82029244;  // 0.7853982: 45 degrees
    const uint32_t object = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 288);
    const uint32_t room = frame.Address(0), scratch = frame.Address(8), marker = frame.Address(32);

    // What it is attached to is in the rooms' lists
    uint32_t whole = kNone;
    for (uint32_t next = object; next != kNone; next = Load32(Data(ctx, next) + 16))
        whole = next;
    const auto IsInActiveRoom = [&] {
        const uint32_t entry = ObjectEntry(ctx, whole), bits = Load32(Load32(entry + 12) + 4);
        if ((Load8(entry + 2) & kIsConnected) == 0 || !Bit(bits, kIsInRooms) || Bit(bits, kIsHidden))
            return false;
        const uint32_t active = TlsSlot(ctx, kGame) + kRoomsInUse;
        Store16(room, Call(ctx, base, object_cluster_reference_iterator_new, scratch, whole));
        while (Load8(room) != kNoRoom)
        {
            const uint32_t which = Load8(room + 1);
            if (Bit(Load32(active + uint32_t(Byte(room) * 8 + int32_t(which >> 5)) * 4), which & 31))
                return true;
            Store16(room, Call(ctx, base, datum_list_iterator_next, scratch));
        }
        return false;
    };
    if (!IsInActiveRoom())
        return 0;

    // Up to which distance it can be noticed at all: its model says how far away it is still drawn
    const uint32_t data = Data(ctx, object), model = Load32(TagData(Load32(data)) + 64);  // data {.., +32 its middle, +44 its radius}
    const double radius = Real(data + 44), squareRadius = Single(radius * radius);
    double squareFar = Real(kZero);
    if (model != kNone)
    {
        const double drawnTo = Real(TagData(model) + 64);
        const double far = Single(drawnTo * Real(kFarther));
        squareFar = drawnTo > Real(kZero) ? Single(far * far) : Real(kUsualSquare);
    }

    // Look from each player's head
    const uint32_t eye = marker + 96;
    uint32_t player = Call(ctx, base, data_next_handle, TlsSlot(ctx, kPlayers), kNone);
    while (player != kNone)
    {
        const uint32_t playerData = TlsElement(ctx, kPlayers, player, kPlayerBytes);
        if (const uint32_t unit = Load32(playerData + 40); unit != kNone)
        {
            Call(ctx, base, object_markers_get, unit, names::kHead, marker, 1u, 0u);
            const double eyeX = Real(eye), eyeY = Real(eye + 4), eyeZ = Real(eye + 8);
            const double x = Single(Real(data + 32) - eyeX), y = Single(Real(data + 36) - eyeY), z = Single(Real(data + 40) - eyeZ);
            double square = Single(x * x + Single(z * z + Single(y * y)));
            // Through a sight everything is closer
            const uint32_t looker = Load32(playerData + 40);
            Call(ctx, base, unit_get_zoom_magnification, looker, uint32_t(Byte(Data(ctx, looker) + 656)));
            const double magnifies = ctx.f1.f64;
            if (magnifies > Real(kAlmostNothing))
                square = Single(square / Single(magnifies * magnifies));
            if (square < squareRadius)
                return 1;
            if (square < squareFar)
            {
                // Is it inside of what the player sees? Its size counts, too
                const uint32_t way = scratch;
                StoreFloat(way, Single(Real(data + 32) - eyeX));
                StoreFloat(way + 4, Single(Real(data + 36) - eyeY));
                StoreFloat(way + 8, Single(Real(data + 40) - eyeZ));
                Call(ctx, base, vector3d_normalize, way);
                const uint32_t look = Data(ctx, Load32(playerData + 40)) + 412;
                const double side = Single(Real(look + 8) * Real(way + 8) + Single(Real(look + 4) * Real(way + 4)));
                const double ahead = Single(Real(way) * Real(look) + side);
                ctx.f2.f64 = ctx.f1.f64;  // how far away it is
                ctx.f1.f64 = Real(data + 44);
                Call(ctx, base, game_atan2);
                ctx.f1.f64 = Single(Single(ctx.f1.f64) + Real(kHalfView));
                Call(ctx, base, math_cosine);
                if (ahead > Single(ctx.f1.f64))
                    return 1;
            }
        }
        // The next player
        const uint32_t players = TlsSlot(ctx, kPlayers), index = Call(ctx, base, data_next_index, players, (player + 1) & 0xFFFF);
        player = index == kNone ? kNone : uint32_t(Load16(Load32(players + 68) + Load32(players + 36) * index)) << 16 | index;
    }
    return 0;
})

// Brings an object up to date after it was moved: its bones, its sphere, its light, and everything that is attached to it.
//   In:  r3 the object's handle
// (name unconfirmed)
H3_REPLACE_INT(8231D560, object_update_all, {
    constexpr uint32_t kMovedByPhysics = 4224;  // one bit for each type whose bones the physics doesn't tell
    constexpr uint32_t kIsLimp = 7, kHasAnimatedParts = 10, kBoneBytes = 52, kWasUpdated = 84;
    constexpr uint32_t kIsInLevel = 0x40;  // it is on the lists of the rooms it is in
    const uint32_t object = ctx.r3.u32, entry = ObjectEntry(ctx, object), data = Load32(entry + 12), bitsAt = data + 172;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t bones = frame.Address(0);
    if (Load32(data + 160) != kNone)
        Call(ctx, base, object_update_from_physics, object);

    if ((ShiftBit(Load8(entry + 3)) & kMovedByPhysics) == 0)
        Call(ctx, base, object_place_nodes, object);
    else if (const uint32_t body = Load32(data + 160); body != kNone && Bit(Load32(bitsAt), kIsLimp))
    {
        const uint32_t bodyData = Load32(Load32(kPhysicsBodies) + 68) + (body & 0xFFFF) * 144;
        if (Bit(Load32(bodyData + 4), kHasAnimatedParts))
        {
            // One bit for each bone; those that exist are cleared
            if (const uint32_t count = uint32_t(Short(data + 314)) / kBoneBytes; count != 0)
            {
                const uint32_t last = (count + 31) / 32 - 1;
                if (last != 0)
                    Call(ctx, base, large_memset, bones, 0u, last * 4);
                Store32(bones + last * 4, Load32(bones + last * 4) & ~(ShiftBit(count - last * 32) - 1));
            }
            ctx.f1.f64 = Real(kZero);
            Call(ctx, base, bones_follow_physics, bodyData, bones);
        }
    }
    // Tell each of its parts
    for (uint32_t part = PartsOf(Data(ctx, object)); Load32(part) != 0; part += 4)
        if (const uint32_t tell = Load32(Load32(part) + kWasUpdated); tell != 0)
            CallIndirect(ctx, base, tell, object);

    // What was new is now what was new before. In a new tick the same goes for another pair of bits
    const auto Set = [&](uint32_t bit, bool isOn) { Store32(bitsAt, isOn ? Load32(bitsAt) | 1u << bit : Load32(bitsAt) & ~(1u << bit)); };
    Set(1, Bit(Load32(bitsAt), 2));
    Set(2, false);
    if (Load32(TlsSlot(ctx, tls::kPhysicsGameState)) != Now(ctx))
    {
        Set(15, Bit(Load32(bitsAt), 16));
        Set(16, false);
    }
    // Has it moved so far that it was put into other rooms? Then its lights were brought along, too
    const bool isInOtherRooms = True(Call(ctx, base, object_update_sphere_and_place, object));
    if ((Load8(entry + 2) & kIsInLevel) != 0 && !isInOtherRooms)
        Call(ctx, base, object_update_lights, object, 1u, 1u, 0u, 0u);

    // And what is attached to it: {.., +8 the next one that hangs on the same, +12 the first one that hangs on this}
    for (uint32_t attached = Load32(data + 12); attached != kNone; attached = Load32(Data(ctx, attached) + 8))
        Call(ctx, base, object_update_all, attached);
    return Call(ctx, base, object_adjust_nodes, object);
})

// Moves the bones of an object by the animations that depend on its values: a needle that shows how much is left, a wheel that turns...
//   In:  r3 the object's handle; r5 its animations {.., +124 their tag {.., +116 how many such, +120 the list, 20 bytes each: {.., +4 the
//        animation's name, .., +10 how it is used, +12 the value's name}}}; r4, r6, r7, r8 are passed on
// (name unconfirmed)
H3_REPLACE_INT(8231E108, object_play_value_animations, {
    constexpr uint32_t kShowsValue = 0, kRunsAlone = 1;           // the value says which picture; or how strong it is
    constexpr uint32_t kObjectAnimation = 93;                     // the name of what an object does
    constexpr uint32_t kThirtieth = 0x8202AED4;                  // 1/30
    const uint32_t object = ctx.r3.u32, passedOn = ctx.r4.u32, animations = ctx.r5.u32;
    const uint32_t a = ctx.r6.u32, b = ctx.r7.u32, c = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 304);
    const uint32_t hasValue = frame.Address(0), found = frame.Address(4), value = frame.Address(8);
    const uint32_t channel = frame.Address(48), wanted = frame.Address(112);
    Call(ctx, base, animation_state_record_initialize, channel);
    for (int32_t i = 0;; ++i)
    {
        const uint32_t tag = Load32(animations + 124), tagData = TagData(tag);
        if (i >= int32_t(Load32(tagData + 116)))
            break;
        const uint32_t use = Load32(tagData + 120) + uint32_t(i) * 20;
        const uint32_t valueName = Load32(use + 12), animation = Load32(use + 4);
        const int32_t how = Short(use + 10);
        // Without a value there is nothing to show
        if (valueName == 0 || tag == kNone)
            continue;
        Call(ctx, base, record44_reset, wanted);
        Store32(wanted + 8, animation);
        Store16(wanted + 12, kObjectAnimation);
        const uint32_t from = Load32(animations + 124);
        Store32(wanted, from);
        if (from == kNone || !True(Call(ctx, base, animation_channel_start_playing, channel, wanted)))
            continue;

        uint32_t playing = 0;  // {.., +16 how many pictures it has}
        if (Short(channel + 10) >= 0)
        {
            Store32(found, 0);
            Call(ctx, base, animation_graph_find_animation, TagData(Load32(channel)), Load32(channel + 8), 0u, found);
            playing = Load32(found);
        }
        // How large is the value now? 0 to 1
        Call(ctx, base, object_get_function_value, object, valueName, Load32(animations + 124), value, hasValue);
        const auto Play = [&](double at, double strength) {
            ctx.f1.f64 = at;
            Call(ctx, base, animation_state_seek, channel);
            ctx.f1.f64 = strength;
            // (The called function gets what this one has got)
            ctx.r6.u64 = a;
            ctx.r7.u64 = b;
            ctx.r8.u64 = c;
            ctx.r9.u64 = 0;
            ctx.r10.u64 = object;
            Call(ctx, base, animation_with_blends_update, channel, passedOn);
        };
        if (how == int32_t(kShowsValue))
        {
            const double last = Single(double(Short(playing + 16) - 1));
            Play(Single(last * Real(value)), Real(kOne));
        }
        else if (how == int32_t(kRunsAlone))
        {
            // Not all objects of a kind at the same picture: the handle moves them apart
            const uint32_t time = TlsSlot(ctx, kGameTime);
            const double seconds = Single(Single(double(Load32(time + 12) + object)) * Real(time + 8));
            ctx.f1.f64 = Single(seconds * Real(kThirtieth));
            ctx.f2.f64 = double(Short(playing + 16));
            Call(ctx, base, game_fmod);
            const double at = Single(ctx.f1.f64);
            Play(at, Real(value));
        }
    }
    return Call(ctx, base, animation_state_record_clear, channel);
})

// Puts together where an object is and how it is turned: its own place and directions, and those of its model's first bone.
//   In:  f1 how large it is; r4 its place; r5 forward; r6 up; r8 1 to mirror it; r9 the first bone (13 numbers), or 0; r10 1 to mirror
//        that; 9th: where to put the result
// (name unconfirmed)
H3_REPLACE_INT(8231E4D0, object_make_matrix, {
    const uint32_t placeFrom = ctx.r4.u32, forward = ctx.r5.u32, up = ctx.r6.u32, isMirrored = ctx.r8.u32, bone = ctx.r9.u32;
    const uint32_t isBoneMirrored = ctx.r10.u32, out = Load32(ctx.r1.u32 + 84);
    ppc::FlushModeOff flushModeOff(ctx);
    const double scale = ctx.f1.f64, one = Real(kOne);
    GuestFrame frame(ctx, base, 288);
    const uint32_t scratch = frame.Address(0), place = frame.Address(64), turned = frame.Address(128), both = frame.Address(192);
    // Two matrices: one that only moves, and one that only turns
    Copy(place + 40, placeFrom, 12);
    MakeStraight(place, one);
    Call(ctx, base, matrix4x3_from_forward_and_up, turned, forward, up);
    if (True(isMirrored))
        Negate(turned + 16);
    // The size goes into the one that turns
    if (scale != one)
    {
        MakeStraight(scratch, scale);
        Copy(scratch + 40, kNoDirection, 12);
        Call(ctx, base, matrix4x3_multiply, turned, scratch, turned);
    }
    // With a bone: its own turning and place come before everything else
    uint32_t first = place;
    if (bone != 0)
    {
        uint32_t own = bone;
        if (Real(bone) != one || True(isBoneMirrored))
        {
            // The bone's size moves the place instead
            Call(ctx, base, memory_copy, scratch, bone, 52u);
            if (const double size = Real(scratch); size != one)
            {
                for (uint32_t i = 40; i <= 48; i += 4)
                    StoreFloat(place + i, Single(Real(place + i) * size));
                StoreFloat(scratch, one);
            }
            if (True(isBoneMirrored))
                Negate(scratch + 16);
            own = scratch;
        }
        Call(ctx, base, matrix4x3_multiply, own, place, both);
        first = both;
    }
    Call(ctx, base, matrix4x3_multiply, first, turned, out);
    return ctx.r3.u32;
})

// Finds the object that was made from one of the places that the level's makers set.
//   In:  r3 the place {.., +6 the object's type, +7 where it comes from, 0xFF: nowhere}
//   Out: r3 the object's handle, or -1
// (name unconfirmed)
H3_REPLACE_INT(82320050, object_find_by_placement, {
    const uint32_t placement = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t search = frame.Address(0);
    // It doesn't come from the level
    if (Load8(placement + 7) == 0xFF)
        return kNone;
    // Only objects of that type have to be looked at
    const uint32_t type = ShiftBit(uint32_t(Byte(placement + 6)));
    BeginObjectSearch(search, type != 0 ? type : kNone);
    uint32_t found = kNone;
    while (True(Call(ctx, base, object_iterator_next, search)))
        if (True(Call(ctx, base, object_ids_equal, placement, Load32(search) + 148)))
            found = Load32(search + 20);  // looks on: the last one counts
    return found;
})

// Applies the special settings that a character gets at its place in the level: how healthy it is, and if it is dead from the beginning.
//   In:  r3 the character's handle; r4 the settings {how much health, or 0 for the usual, +4 bits}
// (name unconfirmed)
H3_REPLACE_INT(82321558, unit_apply_placement, {
    constexpr uint32_t kIsDead = 1, kHasNoLight = 4;            // bits of the settings
    constexpr uint32_t kStaysDark = 0x1000, kBeganDead = 0x40;  // bits of the unit
    constexpr uint32_t kNothing = 0x82029720, kIsAsleep = 9;
    const uint32_t unit = ctx.r3.u32, settings = ctx.r4.u32, entry = ObjectEntry(ctx, unit), data = Load32(entry + 12);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t damage = frame.Address(0);
    if (const double health = Real(settings); health > Real(kZero))
        StoreFloat(data + 248, health);
    if ((Load32(settings + 4) & kHasNoLight) != 0)
        Store32(data + 372, Load32(data + 372) | kStaysDark);
    Call(ctx, base, object_set_persistent, unit, 1u);
    Store16(data + 180, 0x8000);
    if ((Load32(settings + 4) & kIsDead) == 0)
        return ctx.r3.u32;

    // Kill it quietly: no damage came from anywhere, it drops nothing, and its body lies there at once
    Store32(data + 372, Load32(data + 372) | kBeganDead);
    Clear(damage, 60);
    Store8(damage + 56, 1);
    Call(ctx, base, object_destroy_or_kill, unit, 0u, kNothing, damage, 1u, 0u);
    Call(ctx, base, unit_empty_hands, unit);
    Call(ctx, base, unit_cancel_weapon_pickup, unit);
    Store32(data + 652, 0);
    Call(ctx, base, unit_begin_death, unit, kNone, 0u, 1u, 0u);
    Call(ctx, base, object_place_with_children, unit);
    if (Bit(Load32(data + 172), kIsAsleep) && Load32(data + 16) == kNone)
    {
        const uint32_t bitsAt = ObjectEntry(ctx, unit) + 2;
        Store8(bitsAt, Load8(bitsAt) & ~2u);  // needn't be updated
    }
    return ctx.r3.u32;
})

// Does somebody sit in a certain seat of a vehicle, one that only a gunner has?
//   In:  r3 the vehicle's handle; r4 which group of seats
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(82325178, vehicle_has_gunner, {
    constexpr uint32_t kIsGunner = 11, kSeatBytes = 228;
    const uint32_t vehicle = ctx.r3.u32, group = ctx.r4.u32, tag = TagData(Load32(Data(ctx, vehicle)));
    GuestFrame frame(ctx, base, 64);
    const uint32_t search = frame.Address(0);  // {.., +12 the vehicle that somebody is in, .., +20 the seat}
    Call(ctx, base, vehicle_passenger_iterator_new, search, vehicle);
    while (True(Call(ctx, base, object_passenger_iterator_next, search)))
    {
        const int32_t which = Short(search + 20);
        // Not in this vehicle but in one that hangs on it, or in no seat
        if (Load32(search + 12) != vehicle || which == -1)
            continue;
        const uint32_t seat = Load32(tag + 676) + uint32_t(which) * kSeatBytes;
        if (Bit(Load32(seat), kIsGunner) && Short(seat + 66) == int16_t(group))
            return 1;
    }
    return 0;
})

// Everything that follows when a character was damaged: what its player sees, hears and feels, who did it, how it reacts, and, if it died,
// who is told about that.
//   In:  r3 the character's handle; r4 the report {bits: where it was hit, +4 bits, +8 the damage's tag, +12 the player who did it, +16 the
//        object that did it, +20 its team, +24 the direction, .., +48 how strong, +52 how strong it looks, +56 .. , +60 how it dies, ..,
//        +64 damage to the shield, +68 damage to the body, +72 what is left of the shield, +76 how it flinches, +80 special}
// (name unconfirmed)
H3_REPLACE_INT(82325F28, unit_damage_aftermath, {
    // Bits of the report
    constexpr uint32_t kDied = 0, kHasNoSource = 2, kIsHidden = 3, kFromTeam = 4, kIsQuiet = 5, kSpecialDeath = 6, kSpecialFall = 9;
    constexpr uint32_t kStuns = 10;
    // Slots, and sizes of what they hold
    constexpr uint32_t kActorBytes = 2700, kCameraBytes = 968;
    constexpr uint32_t kUnitTypes = 0x1003;                        // characters, vehicles and creatures: one bit each
    constexpr uint32_t kStopsFor = 0x82026484;                     // 1.5 seconds
    constexpr uint32_t kDeathFunction = 0x82042B80, kUnitFunctions = 0x82042B78;                    // "death", "units"
    constexpr uint32_t kMultiplayerFunctions = 0x8203D53C, kCampaignFunctions = 0x8203D190;  // "multiplayer", "campaign"
    const uint32_t unit = ctx.r3.u32, report = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 496);
    const uint32_t scratch = frame.Address(48), other = frame.Address(64), motion = frame.Address(96), blast = frame.Address(160);
    const double zero = Real(kZero), one = Real(kOne);
    const uint32_t damageTag = TagData(Load32(report + 8)), data = Data(ctx, unit);
    const double total = Single(Real(report + 68) + Real(report + 64));
    const bool hasDied = Bit(Load32(report + 4), kDied);
    const auto Flag = [&](uint32_t which) { return Bit(Load32(report + 4), which); };
    const auto IsHurt = [&] { return Real(report + 64) > zero || Real(report + 68) > zero; };
    const auto IsGame = [&](uint32_t kind) { return Load32(TlsSlot(ctx, kGame) + 16) == kind; };
    const auto DamageKind = [&] { return uint32_t(Load16(damageTag + 18)); };

    // With a certain setting of the campaign, small enemies that are hit in the head burst with a bang
    const auto Bursts = [&] {
        if (Load32(report + 80) != 1)
            return false;
        const uint32_t settings = IsGame(kIsCampaign) ? Load32(TlsSlot(ctx, kGame) + 344) : 0;
        const uint32_t actor = Load32(data + 364);
        return Bit(settings, 3) && actor != kNone && Load16(TlsElement(ctx, kActors, actor, kActorBytes) + 4) == 2;
    };
    if (Bursts())
    {
        const uint32_t globals = Load32(kGameGlobalsTag), first = Load32(globals + 284) != 0 ? Load32(globals + 288) + 68 : 0;
        const uint32_t burst = TagData(Load32(first + 48)), place = data + 192;  // {.., +336 a damage, .., +376 an effect}
        Copy(other, place, 12);
        const uint32_t x = Load32(place), y = Load32(place + 4), z = Load32(place + 8);
        if (Load32(burst + 336) != kNone)
        {
            // It hurts others, too
            Store16(blast + 128, 0xFFFF);
            Call(ctx, base, object_get_origin, unit, scratch);
            Call(ctx, base, object_placement_data_initialize, blast, Load32(burst + 336));
            StoreFloat(blast + 84, one);
            Store32(blast + 8, x);
            Store32(blast + 12, y);
            Store32(blast + 16, z);
            Store8(blast + 136, 16);
            Call(ctx, base, object_get_root_location, unit, blast + 32);
            Copy(blast + 48, scratch, 12);
            Copy(blast + 36, scratch, 12);
            Call(ctx, base, damage_area, blast, kNone, kNone);
        }
        const uint32_t special = Load32(kDisplaySettings);
        const uint32_t effect = special != 0 && Load32(special + 204) != kNone ? Load32(special + 204) : Load32(burst + 376);
        Store32(scratch, effect);
        Store32(frame.Address(4), 1);
        ctx.f1.f64 = zero;
        ctx.f2.f64 = zero;
        ctx.r9.u64 = 0;
        ctx.r10.u64 = 0;
        Call(ctx, base, effect_start_at_object, effect, other, 0u, unit);
    }

    // Shake the picture and the controller of everybody who plays this character
    const uint32_t shownPlayer = Load32(Data(ctx, unit) + 380), isHidden = Flag(kIsHidden) ? 1 : 0;
    uint32_t user = kNone;
    const auto NextUser = [&] {
        if (shownPlayer != kNone)
            user = Call(ctx, base, player_next_user_get, shownPlayer, user);
        return user != kNone;
    };
    while (NextUser())
    {
        const uint32_t from = scratch;
        Copy(from, report + 24, 12);
        const uint32_t attacker = Load32(report + 16);
        if (!Flag(kHasNoSource) && attacker != kNone && attacker != unit)
        {
            // Better: from where the attacker's weapon is to the camera
            const uint32_t attackerData = Call(ctx, base, object_try_and_get_and_verify_type, attacker, kNone);
            if (attackerData != 0 && (ShiftBit(uint32_t(Byte(attackerData + 154))) & kUnitTypes) != 0 &&
                True(Call(ctx, base, unit_get_muzzle, attacker, 1u, other)))
            {
                const uint32_t camera = TlsSlot(ctx, tls::kObservers) + user * kCameraBytes + 272;
                for (uint32_t i = 0; i < 12; i += 4)
                    StoreFloat(from + i, Single(Real(camera + i) - Real(other + i)));
                Call(ctx, base, vector3d_normalize, from);
            }
        }
        Store8(frame.Address(7), 0);
        ctx.f1.f64 = Real(report + 48);
        ctx.f2.f64 = Real(report + 52);
        ctx.r10.u64 = isHidden;
        Call(ctx, base, damage_response_start_for_users, unit, user, Load32(report + 8), report + 12, from);
    }

    // Remember the strongest hit of late, and what it was
    if (const double recent = Single(Real(data + 268) + Real(data + 264)); recent > zero)
    {
        const double strongest = Real(data + 888);
        Store16(data + 884, DamageKind());
        Store16(data + 886, uint32_t(ToTicks(ctx, Real(kStopsFor))));
        StoreFloat(data + 888, strongest > recent ? strongest : recent);
        if (Load32(report + 16) != kNone)
            Store32(data + 892, Load32(report + 16));
    }
    if (IsHurt())
    {
        ctx.f1.f64 = Real(damageTag + 48);
        ctx.f2.f64 = zero;
        Call(ctx, base, unit_fade_reduce, unit);
    }

    // It flinches
    uint32_t doesFlinch = 0;
    if (const int32_t how = int32_t(Load32(report + 76)); how > 0)
    {
        constexpr uint32_t kFlinches = 7;
        Clear(motion, 52);
        Store8(motion + 20, 1);
        Store8(motion + 4, uint32_t(how));
        Store32(motion, kFlinches);
        Store8(motion + 5, Load32(report + 56));
        Copy(motion + 8, report + 24, 12);
        doesFlinch = Call(ctx, base, object_submit_action, unit, motion);
    }
    if (!True(doesFlinch) && hasDied)
        Call(ctx, base, motor_stop_slots, unit, 15u, 0u);

    // Who did it?
    const uint32_t player = Load32(data + 380);
    const bool isPlayer = player != kNone;
    if (Load32(report + 12) != kNone && isPlayer && Single(Real(report + 68) + Real(report + 64)) > Real(kAlmostNothing))
        Call(ctx, base, engine_unit_was_killed, Load32(report + 12), Load32(report + 16), player, Flag(kFromTeam) ? 1u : 0u);
    if (IsGame(kIsCampaign) && isPlayer && True(Call(ctx, base, game_has_several_coop_players)))
    {
        // The others in a campaign for several see that on this player's sign
        const uint32_t search = other;  // {.., +4 the table, +8 the handle, +12 the index}
        Store32(search + 12, kNone);
        Store32(search + 8, kNone);
        Store32(search + 4, TlsSlot(ctx, kPlayers));
        for (uint32_t sign = 336; True(Call(ctx, base, players_iterator_next_active, search)); sign += 24)
            if (Load32(search + 8) == player)
                Call(ctx, base, message_choose, TlsSlot(ctx, tls::kChudGlobalData) + sign, 3u);
    }
    if (Load32(report + 12) != kNone || Load32(report + 16) != kNone)
    {
        ctx.f1.f64 = total;
        ctx.r5.u64 = DamageKind();
        ctx.r6.u64 = hasDied ? 1 : 0;
        ctx.r7.u64 = Load32(report + 12);
        ctx.r8.u64 = uint32_t(Byte(report + 20));
        ctx.r9.u64 = Load32(report + 16);
        ctx.r10.u64 = Load8(report);
        Call(ctx, base, object_remember_attacker, unit);
    }
    if (!Flag(kIsQuiet) && (Flag(kDied) || IsHurt()))
    {
        // It cries out
        ctx.f1.f64 = Real(data + 260);
        ctx.f2.f64 = Real(data + 256);
        Call(ctx, base, unit_say_damage, unit, Load32(report + 8), hasDied ? 1u : 0u, Flag(kSpecialDeath) ? 1u : 0u);
    }
    if (IsHurt())
        Call(ctx, base, unit_stop_zoom, unit, 0u);  // look normally again, not through the sight

    // Tell the computer's characters
    const uint32_t attacker = Load32(report + 16), attackerData = Call(ctx, base, object_try_and_get_and_verify_type, attacker, kUnitTypes);
    if (Load32(data + 364) != kNone || Load32(data + 380) != kNone || (attackerData != 0 && Load32(attackerData + 364) != kNone))
    {
        constexpr uint32_t kMelee = 9;
        constexpr uint32_t kMayBeMelee = 0x1CAF;  // one bit for each part of the body from 39 on
        uint32_t kind = DamageKind();
        const uint32_t hit = Load8(report), part = (hit >> 2) - 39;
        if (part <= 12 && Bit(kMayBeMelee, part) && (hit & 3) == 3)
            kind = kMelee;
        ctx.r5.u64 = kind;
        if (hasDied)
        {
            if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
                Call(ctx, base, ai_handle_death, unit, attacker);
        }
        else if (!Bit(Load32(data + 276), 2))
        {
            ctx.f1.f64 = total;
            ctx.r6.u64 = Load32(report + 4);
            ctx.r8.u64 = report + 24;
            ctx.r9.u64 = 0;
            Call(ctx, base, ai_note_damage, unit, attacker);
        }
    }
    const uint32_t game = TlsSlot(ctx, kGame);
    if (Load8(game + 20) != simulation::kClient && Load32(data + 364) != kNone && Flag(kHasNoSource))
        if (const double left = Real(report + 72), full = Real(damageTag + 92); left < full)
        {
            const double lost = Single(Single(full - left) / full), least = Real(damageTag + 96);
            ctx.f1.f64 = Single(lost * Single(Real(damageTag + 100) - least) + least);
            ctx.r5.u64 = report + 24;
            Call(ctx, base, unit_actor_damage_direction_set, unit);
        }

    // In games against others some damage makes a player slow for a while
    if (const double slows = Real(damageTag + 52); Load32(data + 380) != kNone && slows > zero && Load32(game + 16) == kIsMultiplayer)
    {
        const uint32_t settings = Load32(Load32(kGameGlobalsTag) + 348);  // {.., +64 the least and +68 the most seconds}
        const double strength = Real(report + 48);
        double more = Single(strength * slows), most = Single(Real(damageTag + 56) * strength);
        if (more < zero)
            more = zero;
        if (most < zero)
            most = zero;
        else if (!(most < one))
            most = one;
        if (const double now = Real(data + 912); now < most)
        {
            const double next = Single(now + more);
            StoreFloat(data + 912, next);
            if (next > most)
                StoreFloat(data + 912, most);
        }
        const int32_t longer = int16_t(ToTicks(ctx, Real(damageTag + 60))), least = int16_t(ToTicks(ctx, Real(settings + 64)));
        const int32_t longest = int16_t(ToTicks(ctx, Real(settings + 68)));
        const uint32_t ticksAt = data + 916;
        if (Short(ticksAt) < least)
            Store16(ticksAt, uint32_t(least));
        const int32_t next = int16_t(longer + Load16(ticksAt));
        Store16(ticksAt, uint32_t(next));
        if (next > longest)
            Store16(ticksAt, uint32_t(longest));
    }
    if (Flag(kStuns))
        Call(ctx, base, unit_begin_recovery_wait, unit, Real(report + 68) == zero ? 0u : 1u);
    if (!hasDied)
        return ctx.r3.u32;

    // It is dead. Tell the game's rules
    const uint32_t event = other;
    const auto Describe = [&](uint32_t whose) { Call(ctx, base, argument_list_initialize, event, 0u, kDeathFunction, 2u, kUnitFunctions,
        whose); };
    const uint32_t state = TlsSlot(ctx, kGame);
    if (Load32(state + 16) == kIsMultiplayer && Load8(state + 20) != 4 && Load32(data + 380) != kNone)
    {
        const uint32_t playerData = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kPlayers), Load32(data + 380));
        if (playerData != 0 && Load32(playerData + 40) != kNone)
        {
            Describe(kMultiplayerFunctions);
            Call(ctx, base, unit_describe_killer, event, Load32(playerData + 40), report);
        }
    }
    if (IsGame(kIsCampaign))
    {
        if (Load32(data + 364) != kNone)
            Call(ctx, base, object_describe_attachment, unit, report);
        if (Load32(data + 380) != kNone && unit != kNone)
        {
            Describe(kCampaignFunctions);
            Call(ctx, base, unit_describe_killer, event, unit, report);
        }
    }
    Call(ctx, base, unit_begin_death, unit, uint32_t(Short(report + 60)), report + 24, 0u, Flag(kSpecialFall) ? 1u : 0u);
    return ctx.r3.u32;
})

// Gives a character a weapon, if it may have it: makes room for it, puts it into a hand or on its back, and plays the animation.
//   In:  r3 the character's handle; r4 the weapon's; r5 how: 0 put it away, 1 take it into the hand if that is best, 2 instead of all
//        others, 3 instead of the one in the second hand, 4 instead of the second one or the one on its back, 5 to 7 into the second hand
//   Out: r3 = 1 if it has it now
// (name unconfirmed)
H3_REPLACE_INT(82328908, unit_give_weapon, {
    constexpr uint32_t kInsteadOfAll = 2, kInsteadOfSecond = 3, kInsteadOfOther = 4, kIntoSecond = 5, kIntoSecondNow = 6,
        kIntoSecondQuietly = 7;
    constexpr uint32_t kTakeAtOnce = 1;
    // Things that a character can do with its arms
    constexpr uint32_t kPutAway = 46, kDropSecond = 47, kDrawFirst = 54, kDrawSecond = 55;
    constexpr uint32_t kNeedsBothHands = 13, kIsLocked = 7, kOrderBytes = 236;
    const uint32_t unit = ctx.r3.u32, weapon = ctx.r4.u32, how = ctx.r5.u32;
    const uint32_t weaponData = Data(ctx, weapon), unitData = Data(ctx, unit);
    GuestFrame frame(ctx, base, 400);
    const uint32_t report = frame.Address(0), counts = frame.Address(8), reportText = frame.Address(12);
    const uint32_t drawsFirst = frame.Address(32), drawsSecond = frame.Address(96), dropsSecond = frame.Address(160);
    const uint32_t putsAway = frame.Address(224);

    // Not one that is locked or that somebody holds, and only if it may have weapons at all
    if (Bit(Load32(weaponData + 4), kIsLocked) || Load8(weaponData + 353) != 0
        || !True(Call(ctx, base, unit_may_hold_weapon, unit, kNone, weapon))) return 0;
    if (unit != kNone)
        Call(ctx, base, first_person_weapons_set_hidden, unit, 1u);  // hide its own view of the weapon meanwhile
    const auto Finish = [&](uint32_t result) {
        if (unit != kNone)
            Call(ctx, base, first_person_weapons_set_hidden, unit, 0u);
        return result;
    };
    const auto IsForOneHand = [&](uint32_t which) { return True(Call(ctx, base, weapon_can_be_dual_wielded, which)); };
    const auto DoPlain = [&](uint32_t action) { return Call(ctx, base, unit_begin_plain_task, unit, action); };
    // The same with settings {what, +4 at once?, .., +6 1: even if it is that already}
    const auto DoAtOnce = [&](uint32_t at, uint32_t action, bool always) {
        Clear(at, 52);
        Store8(at + 4, 1);
        if (always)
            Store8(at + 6, 1);
        Store32(at, action);
        return Call(ctx, base, object_submit_action, unit, at);
    };

    // Make room
    bool isFine = true;
    if (how == kInsteadOfAll)
        Call(ctx, base, unit_empty_hands, unit);
    else if (how == kInsteadOfSecond || how == kInsteadOfOther)
    {
        // A second weapon stays only if both are small enough
        const uint32_t second = WeaponInHand(Data(ctx, unit), 1);
        if (second != kNone && !(IsForOneHand(weapon) && IsForOneHand(second)))
        {
            uint32_t isGone = 0;
            if (True(Call(ctx, base, unit_get_ways_to_take_weapon, unit, second, how, report)) && Load8(report + 1) != 0)
                isGone = Call(ctx, base, unit_draw_weapon, unit, 1u, 1u);
            if (!True(isGone))
                DoPlain(kDropSecond);
        }
        if (how == kInsteadOfOther)
        {
            if (Call(ctx, base, unit_get_first_other_weapon, unit) != kNone)
                isFine = True(DoAtOnce(putsAway, kPutAway, false));
            else if (second != kNone)
                isFine = True(Call(ctx, base, unit_draw_weapon, unit, 0u, 1u));
            else
                isFine = True(DoPlain(kPutAway));
        }
    }
    else if (how >= kIntoSecond && how <= kIntoSecondQuietly)
    {
        const uint32_t first = WeaponInHand(Data(ctx, unit), 0);
        isFine = first != kNone && IsForOneHand(first) && IsForOneHand(weapon);
        if (isFine && how == kIntoSecondNow)
            isFine = True(DoAtOnce(dropsSecond, kDropSecond, false));
    }
    if (isFine && how == kInsteadOfSecond)
        if (const uint32_t first = WeaponInHand(Data(ctx, unit), 0);
            first != kNone && Bit(Load32(TagData(Load32(Data(ctx, first))) + 428), kNeedsBothHands))
            isFine = True(DoPlain(kPutAway));

    // May it have the weapon in that hand, and is one of its four places free?
    if (isFine)
    {
        const uint32_t hand = how >= kIntoSecond && how <= kIntoSecondQuietly ? 1 : 0;
        isFine = True(Call(ctx, base, unit_get_ways_to_take_weapon, unit, weapon, how, report)) && Load8(report + hand) != 0;
    }
    if (!isFine)
        return Finish(0);
    uint32_t slot = 0;
    for (const uint32_t slots = Data(ctx, unit) + 608; slot < 4 && Load32(slots + slot * 4) != kNone;)
        ++slot;
    if (slot == 4)
        return Finish(0);

    // From here on nothing can go wrong any more: it gets the weapon
    if (Load32(weaponData + 16) != kNone)
        Call(ctx, base, objects_detach, weapon);
    Call(ctx, base, unit_set_weapon, unit, slot, weapon, kNone);
    // Into the hand with it, or only on the back
    switch (how)
    {
    case 0:
    case kTakeAtOnce:
    {
        const uint32_t best = Call(ctx, base, unit_choose_next_weapon, unit, kNone, uint32_t(Byte(unitData + 602)), 0u);
        Store8(unitData + 606, best);
        if (how != kTakeAtOnce)
            break;
        if (int8_t(best) == int32_t(slot))
            DoAtOnce(drawsFirst, kDrawFirst, true);
        else
        {
            Call(ctx, base, item_take_in_hand, weapon);
            Call(ctx, base, unit_take_into_hand, weapon, unit);
        }
        break;
    }
    case kInsteadOfAll:
    case kInsteadOfSecond:
    case kInsteadOfOther:
        Store8(unitData + 606, slot);
        DoPlain(kDrawFirst);
        break;
    case kIntoSecond:
    case kIntoSecondNow:
        Store8(unitData + 607, slot);
        DoPlain(kDrawSecond);
        break;
    case kIntoSecondQuietly:
        Store8(unitData + 607, slot);
        DoAtOnce(drawsSecond, kDrawSecond, true);
        break;
    }

    // If the player's friends were told to give it a weapon, that is done
    if (const uint32_t player = Load32(unitData + 380); player != kNone)
        if (const uint32_t order = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + ((player & 0xFFFF) + 29) * 4); order != kNone)
        {
            const uint32_t orderData = TlsSlot(ctx, tls::kPlayerControlGlobals) + order * kOrderBytes;
            if (Load8(orderData + 218) != 0)
                Store8(orderData + 219, 1);
            Store16(orderData + 52, 0xFFFF);
        }
    // Tell the other consoles
    if (const uint32_t tag = Load32(weaponData); how != kTakeAtOnce && how != kIntoSecondQuietly && unit != kNone && tag != kNone)
        if (const uint32_t player = Load32(Data(ctx, unit) + 380); player != kNone)
        {
            constexpr uint32_t kTookWeapon = 9, kReportBytes = 12;
            Store32(report, unit);
            Store32(reportText, 0);
            Store32(reportText + 4, 0);
            Store32(reportText, tag);
            Store32(reportText + 8, 0);
            Store16(counts, 0);
            Call(ctx, base, network_event_send_to_player, kTookWeapon, 1u, report, player, kReportBytes, counts,
                Load32(kNetworkSettings + 1324));
        }
    return Finish(1);
})

// May a character hold a weapon, where it is now (on foot, or in a seat)?
//   In:  r3 the character's handle; r4 the name of a way to stand, or -1 or "current" for the one that it has; r5 the weapon's handle
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(823291B0, unit_may_hold_weapon, {
    constexpr uint32_t kNeedsBothHands = 13, kNeedsBothHandsToo = 3, kNotForPlayers = 29;  // bits of the weapon's tag
    constexpr uint32_t kIsVehicle = 2, kSeatBytes = 228;
    const uint32_t unit = ctx.r3.u32, stand = ctx.r4.u32, weapon = ctx.r5.u32;
    const uint32_t weaponData = Data(ctx, weapon), unitData = Data(ctx, unit), tag = TagData(Load32(weaponData)), bits = Load32(tag + 428);
    GuestFrame frame(ctx, base, 32);

    uint32_t ownStand = names::kCurrent;
    bool mayHoldNothing = false, hasSmallRoom = false;
    uint32_t asksForBoth = 0;
    const int32_t seat = Short(unitData + 582);
    if (const uint32_t vehicle = Load32(unitData + 16); vehicle != kNone && seat != -1)
    {
        const uint32_t seatData = Load32(TagData(Load32(Data(ctx, vehicle))) + 676) + uint32_t(seat) * kSeatBytes;
        const uint32_t seatBits = Load32(seatData);
        ownStand = Load32(seatData + 4);
        mayHoldNothing = !Bit(seatBits, 5);
        hasSmallRoom = Bit(seatBits, 2) || Bit(seatBits, 3);
    }
    else
        asksForBoth = Bit(bits, kNeedsBothHandsToo) || Bit(bits, kNeedsBothHands) ? 1 : 0;

    uint32_t may = 0;
    if ((ShiftBit(uint32_t(Byte(unitData + 154))) & kIsVehicle) != 0)
        may = 1;
    else if (!(Bit(bits, kNeedsBothHands) && hasSmallRoom) && !mayHoldNothing)
        // Is there an animation for it?
        may = Call(ctx, base, object_has_animation_or_for_fighting, unit, stand == kNone || stand == names::kCurrent ? ownStand : stand,
            Load32(tag + 1020), Load32(tag + 1024), asksForBoth);
    if (Load32(unitData + 380) != kNone && Bit(Load32(tag + 428), kNotForPlayers))
        may = 0;
    // Some weapons belong to one team
    if (const int32_t team = Short(weaponData + 212); True(may) && team != -1)
        may = Load32(unitData + 376) == uint32_t(team) ? 1 : 0;
    return may;
})

// Lets a character lose a thing that it carries.
//   In:  r3 the character's handle; r4 the thing's; r5 how: 0 drop it, 1 let it vanish, 2 or 3 throw it from another place of its body
// (name unconfirmed)
H3_REPLACE_INT(8232A060, unit_lose_item, {
    constexpr uint32_t kVanishes = 1, kFromBack = 2, kFromSide = 3;
    constexpr uint32_t kNeverDrops = 15, kIsInHand = 2, kIsOnBack = 3;
    constexpr uint32_t kBackPlace = 583, kSidePlace = 464;  // names of places on its body
    const uint32_t unit = ctx.r3.u32, item = ctx.r4.u32, itemData = Data(ctx, item), unitData = Data(ctx, unit);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    uint32_t how = ctx.r5.u32;
    if (Bit(Load32(unitData + 372), kNeverDrops) || Load32(TagData(Load32(itemData)) + 64) == kNone)
        how = kVanishes;
    // Take it off
    if (const uint32_t where = Load8(itemData + 353); where == kIsOnBack)
        Call(ctx, base, object_put_on_other, item, unit, 0u, 0u);
    else if (where == kIsInHand)
        Call(ctx, base, item_take_in_hand, item);
    Call(ctx, base, item_set_owner, item, kNone);
    if (how == kVanishes)
        return Call(ctx, base, object_delete, item);
    ctx.f1.f64 = Real(kOne);
    ctx.r7.u64 = how == kFromBack || how == kFromSide ? 0 : 1;
    return Call(ctx, base, unit_drop_item, unit, item, how == kFromBack ? kBackPlace : how == kFromSide ? kSidePlace : 0u);
})

// Shows and lets hear that a character has struck something with its weapon or its hands.
//   In:  r3 the character's handle; r4 a tag that can have a sound of its own, or -1; r5 the object that was struck, or -1; r6 which
//        sound of the material; r7 the material; r8, r9, r10 directions and the place
// (name unconfirmed)
H3_REPLACE_INT(8232A940, unit_show_melee_hit, {
    constexpr uint32_t kMaterialBytes = 368, kNoRoom = 0x827832DC;
    const uint32_t unit = ctx.r3.u32, ownTag = ctx.r4.u32, struck = ctx.r5.u32, which = ctx.r6.u32, material = ctx.r7.u32;
    const uint32_t direction = ctx.r8.u32, place = ctx.r9.u32, otherDirection = ctx.r10.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t effects = frame.Address(16);
    const double one = Real(kOne);

    // The weapon's own effect, if it has one. Blades have a second one for while they are charged
    const uint32_t weapon = WeaponInHand(Data(ctx, unit), 0);
    uint32_t hasSound = 0;
    if (weapon != kNone)
    {
        const uint32_t weaponData = Data(ctx, weapon), tag = TagData(Load32(weaponData));
        uint32_t effect = Load32(tag + 140);
        if (True(Call(ctx, base, weapon_is_melee_only, weapon)) && Load32(tag + 1228) != kNone && !(Real(weaponData + 400) < one))
            effect = Load32(tag + 1228);
        if (effect != kNone)
        {
            // It is shown where the one who holds the weapon is, or the vehicle of that one
            // Up to the one that hangs on nothing
            uint32_t whole = weapon;
            while (Load32(Data(ctx, whole) + 16) != kNone)
                whole = Load32(Data(ctx, whole) + 16);
            const uint32_t room = Data(ctx, whole) + 28;
            Store32(frame.Address(4), effects);
            Call(ctx, base, material_hit_find_effects, 0u, place, effect, uint32_t(Load16(kNoRoom)), material, 1u, 22u, which);
            Call(ctx, base, effects_start_three_at_place, effects, place, direction, otherDirection, room, 0u);
            if (True(Call(ctx, base, weapon_is_melee_only, weapon)))
            {
                ctx.f1.f64 = one;
                hasSound = Call(ctx, base, sound_play_three_at_point, effects, place, direction, otherDirection, room, unit);
            }
        }
    }
    if (True(hasSound))
        return ctx.r3.u32;

    // Else what the material or the struck object sounds like
    const uint32_t globals = Load32(kGameGlobalsTag);
    const int32_t index = int16_t(material);
    uint32_t materialData = 0;
    if (index >= 0 && index < int32_t(Load32(globals + 380)))
        materialData = Load32(globals + 384) + uint32_t(index) * kMaterialBytes;
    uint32_t sound = Load32(materialData + which * 16 + 156);
    // Something that was struck may have a sound of its own
    if (struck != kNone)
        if (const uint32_t own = Load32(TagData(Load32(Data(ctx, struck))) + 156); own != kNone)
            sound = own;
    const auto Play = [&](uint32_t tag) {
        ctx.f1.f64 = one;
        Call(ctx, base, sound_play_impulse, unit, tag, kNone, kNoDirection, kForward);
    };
    if (sound != kNone)
        Play(sound);
    if (ownTag != kNone)
        if (const uint32_t own = Load32(TagData(ownTag) + 212); own != kNone)
            Play(own);
    return ctx.r3.u32;
})
