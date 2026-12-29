// The state that all consoles of a match share about things, vehicles and shots: making them, taking over new values, writing and
// reading; and the names of the events about shots.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/bit_streams.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/variables_objects.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82087AF0, tag_get);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820BBCF0, basis_from_forward_with_up_fallback);
H3_GAME_FUNCTION(820DF6E0, device_has_moving_body);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820E3EC8, object_set_active);
H3_GAME_FUNCTION(820EFBE8, body_part_get_place);
H3_GAME_FUNCTION(820FCAA0, object_recycling_candidate_set);
H3_GAME_FUNCTION(82103258, placed_thing_get_transform);
H3_GAME_FUNCTION(8212B7D0, vectors_are_perpendicular_units);
H3_GAME_FUNCTION(8212B898, vector3d_is_unit);
H3_GAME_FUNCTION(82220C70, bits_read_axes);
H3_GAME_FUNCTION(82221030, axes_are_same_when_packed);
H3_GAME_FUNCTION(82221228, bitstream_write_memory);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(82251388, group_place_body);
H3_GAME_FUNCTION(82254858, body_update_all_parts);
H3_GAME_FUNCTION(822AFC18, vector3d_unpack_19_bits);
H3_GAME_FUNCTION(822AFD40, vector3d_equal_when_packed);
H3_GAME_FUNCTION(82353AC8, vehicle_get_turret_physics_state);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(823ADDB0, bitstream_read_point);
H3_GAME_FUNCTION(823ADE48, place_is_same_when_packed);
H3_GAME_FUNCTION(823D2398, shared_object_get_object);
H3_GAME_FUNCTION(8240B128, shared_object_begin_state);
H3_GAME_FUNCTION(8240B3A8, shared_object_begin_making);
H3_GAME_FUNCTION(8240B530, shared_object_make_from_state);
H3_GAME_FUNCTION(8240B6C0, shared_object_compare_state);
H3_GAME_FUNCTION(8240BFF0, shared_object_apply_state);
H3_GAME_FUNCTION(8240C818, shared_object_write_description);
H3_GAME_FUNCTION(8240C8E0, shared_object_read_description);
H3_GAME_FUNCTION(8240C9D0, shared_object_get_fewest_bits);
H3_GAME_FUNCTION(8240D178, shared_object_read_state);
H3_GAME_FUNCTION(8240D840, shared_object_compare_states);
H3_GAME_FUNCTION(82434788, generic_shared_make_object);
H3_GAME_FUNCTION(82435008, device_get_loose_parts);
H3_GAME_FUNCTION(82446E00, console_knows_shared_thing);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace bit_streams = h3::native::cseries::bit_streams;
    namespace actions = h3::native::actions;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kNearlyZero = 0x8202490C;  // 0.0001
    constexpr uint32_t kLeastTurned = 0x820265BC;  // 0.9: how much its directions must agree with the right ones
    constexpr uint32_t kUpX = 0x82029720;  // the direction with which a turret begins
    constexpr uint32_t kMostAway = 0x82033BC0;  // 0.25: how far a part may be away from its place, squared
}

// Finds the object in this console for the thing to which a shared thing is attached.
//   In:  r3 firstGiven: only handed on or given back
//        r4 changes: which values are new
//        r6 the state: +104 what stands for the thing; +108 is filled in here
// (name unconfirmed)
H3_REPLACE_INT(82434748, shared_object_find_parent, {
    const uint32_t firstGiven = ctx.r3.u32, changes = ctx.r4.u32, state = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    if ((changes & 0x3FFF) == 0)
        return firstGiven;
    // Nothing new about it
    if ((changes & 0x800) == 0)
        return firstGiven;
    const uint32_t object = Call(ctx, base, shared_object_get_object, Load32(state + 104));
    Store32(state + 108, object);
    return object;
})

// Makes a thing that another console has.
//   In:  r3 kind: the functions of its kind
//        r5 description: what kind of thing it is
//        r6 changes: which values the state has
//        r8 state: its state
//   Out: r3 = the new object, or -1
// (name unconfirmed)
H3_REPLACE_INT(82434788, generic_shared_make_object, {
    const uint32_t kind = ctx.r3.u32, description = ctx.r5.u32, changes = ctx.r6.u32, state = ctx.r8.u32;
    GuestFrame frame(ctx, base, 432);
    const uint32_t definitionTag = Load32(description + 8);
    // The description of the new object for this console: 348 bytes. It has no parts of its own yet
    Store16(frame.Address(340), 0);
    Store8(frame.Address(347), 0);
    if (definitionTag == kNone)
        return kNone;
    const uint32_t sceneryTag = Call(ctx, base, tag_get, 0x7363656Eu, definitionTag);
    // A piece of scenery, or a box and the like?
    if (sceneryTag == 0)
    {
        const uint32_t crateTag = Call(ctx, base, tag_get, 0x626C6F63u, definitionTag);
        if (crateTag == 0)
            return kNone;
    }
    Call(ctx, base, shared_object_begin_making, description, state, changes, frame.Address(0));
    // To which team it belongs is told by the other console, not by the tag
    Store32(frame.Address(12), Load32(description + 16));
    const uint32_t newObject = Call(ctx, base, shared_object_make_from_state, kind, description, state, 0u, frame.Address(0));
    if (newObject == kNone)
        return newObject;
    // It stays where it is until this console may move it
    Call(ctx, base, object_set_fixed_in_physics, newObject, 1u);
    return newObject;
})

// Takes over a new state of a thing from another console. Its loose parts are only moved if they are too far from where they should be.
//   In:  r3 kind: the functions of its kind
//        r4 the object
//        r5 changes: which values are new
//        r7 state: the new state
// (name unconfirmed)
H3_REPLACE_INT(82434848, generic_shared_apply_state, {
    const uint32_t kind = ctx.r3.u32, object = ctx.r4.u32, changes = ctx.r5.u32, state = ctx.r7.u32;
    constexpr uint32_t kOfAllObjects = 0x3FFF, kLooseParts = 0x4000;  // bits of the values
    constexpr uint32_t kMostParts = 8, kPlaceBytes = 52, kBodyBytes = 144;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    // First what all objects have in common
    uint32_t last = kind;
    if ((changes & kOfAllObjects) != 0)
        last = Call(ctx, base, shared_object_apply_state, kind, object, changes & kOfAllObjects, state);
    if ((changes & kLooseParts) == 0)
        return last;
    // The same parts must hang loose here as over there: {.., +160 one bit for each part, +164 their places}
    Call(ctx, base, object_set_active, object);
    const uint32_t loose = Call(ctx, base, device_get_loose_parts, object);
    if (loose == 0 || loose != Load32(state + 160))
        return loose;
    const uint32_t body = Element(Load32(kPhysicsBodies), Load32(Data(ctx, object) + 160), kBodyBytes);
    bool isMoved = false;
    for (uint32_t part = 0; part < kMostParts; ++part)
    {
        if ((Load32(state + 160) & ShiftBit(part)) == 0)
            continue;
        // Where the part is, and where it should be. A place: {how large, +4 forward, +16 left, +28 up, +40 where}
        const uint32_t wanted = state + 164 + part * kPlaceBytes, now = frame.Address(0), transform = frame.Address(64);
        Call(ctx, base, body_part_get_place, body, part, now);
        // Too far away?
        const auto Away = [&](uint32_t at) { return Single(Real(wanted + 40 + at) - Real(now + 40 + at)); };
        const double x = Away(0), y = Away(4), z = Away(8);
        const bool isAway = Single(x * x + Single(z * z + Single(y * y))) > Real(kMostAway);
        // Turned too far? Each of the three directions must point nearly to the same side
        const auto IsTurned = [&](uint32_t at) {
            const auto Product = [&](uint32_t axis) { return Real(wanted + at + axis) * Real(now + at + axis); };
            return Single(Product(0) + Single(Product(4) + Single(Product(8)))) < Real(kLeastTurned);
        };
        if (!isAway && !IsTurned(4) && !IsTurned(28) && !IsTurned(16))
            continue;
        // Put it where it should be
        Call(ctx, base, placed_thing_get_transform, transform, wanted);
        Call(ctx, base, group_place_body, body, part, transform);
        isMoved = true;
    }
    if (isMoved)
        Call(ctx, base, body_update_all_parts, body);
    return Call(ctx, base, object_set_fixed_in_physics, object, 0u);
})

// Tells how many bits the smallest of the changed values about things of all other kinds takes in a packet.
//   In:  r5 changesAt: which values have changed, one bit for each
H3_REPLACE_INT(82434B90, generic_shared_get_fewest_bits, {
    const uint32_t changesAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, shared_object_get_fewest_bits, 0u, changesAt, frame.Address(0));
    const uint32_t objectBits = Load32(frame.Address(0));
    if ((Load32(changesAt) & 0x4000) == 0)
        return objectBits;
    // 366 bits at most
    if (int32_t(objectBits) <= 366)
        return objectBits;
    return 366;
})

// Reads the changed values about things of all other kinds from a packet. Each has a bit in front of it that says whether it is there.
//   In:  r5 changesAt: which values were in the packet goes here
//        r7 state: filled in here {.., +160 one bit for each part that hangs loose, +164 the places of the parts}
//        r8 stream: the packet
//        r9 isShort: 1 if another object is named by its short number
//   Out: r3 = 1 if everything in it makes sense
// (name unconfirmed)
H3_REPLACE_INT(82434D48, generic_shared_read_state, {
    const uint32_t changesAt = ctx.r5.u32, state = ctx.r7.u32, stream = ctx.r8.u32, isShort = ctx.r9.u32;
    constexpr uint32_t kLooseParts = 0x4000, kMostParts = 8, kPlaceBytes = 52, kBitsOfPlace = 16;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    // First what all objects have in common
    const bool isObjectGood = True(Call(ctx, base, shared_object_read_state, 0u, changesAt, state, stream, isShort));
    bool isGood = true;
    if (True(Call(ctx, base, bitstream_read_bool, stream)))
    {
        Store32(state + 160, Call(ctx, base, bitstream_read_bits, stream, kMostParts));
        for (uint32_t part = 0; part < kMostParts; ++part)
        {
            if ((Load32(state + 160) & ShiftBit(part)) == 0)
                continue;
            // The place of the part {how large, +4 forward, +16 left, +28 up, +40 where}. The size is always 1, and "left" follows from the
            // two other directions
            const uint32_t place = state + 164 + part * kPlaceBytes, up = frame.Address(0), forward = frame.Address(16);
            StoreFloat(place, Real(kOne));
            Call(ctx, base, bits_read_axes, stream, 0u, forward, up);
            Call(ctx, base, basis_from_forward_with_up_fallback, forward, up, place + 4, place + 16, place + 28);
            Call(ctx, base, bitstream_read_point, stream, place + 40, kBitsOfPlace, 0u);
            // The directions must stand upright on each other
            isGood = isGood && True(Call(ctx, base, vectors_are_perpendicular_units, forward, up));
        }
        Store32(changesAt, Load32(changesAt) | kLooseParts);
    }
    return isGood && isObjectGood && !bit_streams::EndedTooEarly(stream) ? 1 : 0;
})

// Tells whether two states of a thing are the same, as far as a packet can tell them apart. The parts that were compared are set to 0
// afterwards.
//   In:  r4 one: the first state {.., +160 which parts move on their own, one bit each, +164 the parts, 52 bytes each {(byte) bits, +4 and
//          +28 how it is turned, .., +40 where it is}}
//        r5 other: the second one
//   Out: r3 = 1 if they are
// (name unconfirmed)
H3_REPLACE_INT(82434EE0, generic_shared_compare_states, {
    const uint32_t one = ctx.r4.u32, other = ctx.r5.u32;
    constexpr uint32_t kParts = 8, kPartBytes = 52;
    GuestFrame frame(ctx, base, 64);
    // First what all objects have, and which parts move on their own
    if (!True(Call(ctx, base, shared_object_compare_states, one, other)) || Load32(one + 160) != Load32(other + 160))
        return 0;
    bool isSame = true;
    for (uint32_t i = 0; i < kParts; ++i)
    {
        if ((Load32(one + 160) & ShiftBit(i)) == 0)
            continue;
        // After the first difference nothing more is compared
        const uint32_t part = one + 164 + i * kPartBytes, otherPart = other + 164 + i * kPartBytes;
        isSame = isSame && True(Call(ctx, base, axes_are_same_when_packed, part + 4, part + 28, otherPart + 4, otherPart + 28))
            && True(Call(ctx, base, place_is_same_when_packed, part + 40, otherPart + 40, 0u, 0u));
        // Now nobody can compare these bytes once more, and take a rounded value for a change
        Call(ctx, base, memory_fill, part, 0u, kPartBytes);
        Call(ctx, base, memory_fill, otherPart, 0u, kPartBytes);
    }
    return isSame ? 1 : 0;
})

// Finds the parts of an object that move on their own.
//   In:  r3 the object
//   Out: r3 = one bit for each part
// (name unconfirmed)
H3_REPLACE_INT(82435008, device_get_loose_parts, {
    const uint32_t object = ctx.r3.u32;
    constexpr uint32_t kIsAnimated = 6, kStandsStill = 7;  // how a part moves; all other ways are loose
    GuestFrame frame(ctx, base, 16);
    if (!True(Call(ctx, base, device_has_moving_body, object)))
        return 0;
    // The physics body of the object {.., +32 the parts, 72 bytes each {.., +64 {.., +168 (byte) how it moves}}, +36 how many}
    const uint32_t body = Element(Load32(kPhysicsBodies), Load32(Data(ctx, object) + 160), 144);
    const int32_t count = int32_t(Load32(body + 36));
    uint32_t loose = 0;
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t moves = Load8(Load32(Load32(body + 32) + uint32_t(i) * 72 + 64) + 168), bit = ShiftBit(uint32_t(i));
        loose = moves == kIsAnimated || moves == kStandsStill ? loose & ~bit : loose | bit;
    }
    return loose;
})

// Gives the name of the values that all consoles share about things that lie around and are taken away some time.
//   Out: r3 = the address of the text
H3_REPLACE_INT(824350E8, garbage_shared_get_name, {
    constexpr uint32_t kTextGenericGarbage = 0x82049058;
    return kTextGenericGarbage;
})

// Makes a thing that lies around, which another console has, and lets the game take it away when there are too many.
//   In:  r3 kind: the functions of its kind
//        r5 description: what kind of thing it is
//        r6 changes: which values the state has
//        r8 state: its state
//   Out: r3 = the new object, or -1
H3_REPLACE_INT(824350F8, garbage_shared_make_object, {
    const uint32_t kind = ctx.r3.u32, description = ctx.r5.u32, changes = ctx.r6.u32, state = ctx.r8.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t newObject = Call(ctx, base, generic_shared_make_object, kind, 0u, description, changes, 0u, state);
    if (newObject == kNone)
        return newObject;
    // It may be taken away first
    Call(ctx, base, object_recycling_candidate_set, newObject, 1u, 0u);
    return newObject;
})

// Gives the name of the values that all consoles share about vehicles.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82435130, vehicle_shared_get_name, {
    constexpr uint32_t kTextVehicle = 0x8203EBB4;
    return kTextVehicle;
})

// Gives the size of the values that all consoles share about vehicles, in bytes.
H3_REPLACE_INT(82435140, vehicle_shared_get_size, {
    return 180;
})

// Gives a number with one bit for each of the values of a vehicle that matter to the other consoles.
H3_REPLACE_INT(82435148, vehicle_shared_get_usual_changes, {
    return 0x1DB3F;
})

// Tells whether another console may become responsible for a vehicle: not for a destroyed one that belongs to nothing.
//   In:  r4 object: the vehicle
//   Out: r3 = 1 if it may
// (name unconfirmed)
H3_REPLACE_INT(82435158, vehicle_shared_may_change_owner, {
    constexpr uint32_t kGoesWithOther = 1 << 26, kIsDestroyed = 1 << 2, kMadeWhileGameRuns = 2;
    // What counts is the thing on which it sits
    uint32_t outermost = ctx.r4.u32;
    while (outermost != kNone && (Load32(Data(ctx, outermost) + 4) & kGoesWithOther) != 0)
        outermost = Load32(Data(ctx, outermost) + 16);
    const uint32_t data = Data(ctx, outermost);
    // Does it come from a place of the map where such things appear again and again (+24)? Then always
    const bool comesFromMap = Load16(data + 24) != 0xFFFF;
    return comesFromMap || Load8(data + 155) != kMadeWhileGameRuns || (Load32(data + 276) & kIsDestroyed) == 0 ? 1 : 0;
})

// Fills in the state of a vehicle as it is at the beginning, before anything has changed.
//   In:  r5 description: what kind of vehicle it is
//        r7 the state, 180 bytes
//   Out: r3 = 1 if there is such a kind
H3_REPLACE_INT(824351F0, vehicle_shared_begin_state, {
    const uint32_t description = ctx.r5.u32, state = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    // Begin with everything 0
    Call(ctx, base, memory_fill, state, 0u, 180u);
    const uint32_t isGood = Call(ctx, base, shared_object_begin_state, description, state);
    // Its turret looks forward
    if (!True(isGood))
        return 0;
    const uint32_t directionY = Load32(state + 16);
    const uint32_t directionZ = Load32(state + 20);
    Store32(state + 164, Load32(state + 12));
    Store32(state + 168, directionY);
    Store32(state + 172, directionZ);
    return 1;
})

// Compares a vehicle with the state that the other consoles know, writes the new values into it, and tells what has changed.
//   In:  r4 object: the vehicle
//        r5 wanted: which values are to be compared, one bit for each
//        r7 state: the state that the others know, changed here
//   Out: r3 = the values that have changed, one bit for each
// (name unconfirmed)
H3_REPLACE_INT(82435268, vehicle_shared_collect_changes, {
    const uint32_t object = ctx.r4.u32, wanted = ctx.r5.u32, state = ctx.r7.u32;
    constexpr uint32_t kOfAllObjects = 0x3FFF, kFlags = 0x4000, kTurret = 0x8000, kBroken = 0x10000;  // bits of the values
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = Data(ctx, object);
    uint32_t changes = Call(ctx, base, shared_object_compare_state, object, wanted & kOfAllObjects, state);
    // Three flags: bits 7 to 9 of the vehicle's, a byte each in the state
    if ((wanted & kFlags) != 0)
    {
        const uint32_t flags = Load16(data + 1096);
        const auto Flag = [&](uint32_t i) { return flags >> (7 + i) & 1; };
        if (Load8(state + 160) != Flag(0) || Load8(state + 161) != Flag(1) || Load8(state + 162) != Flag(2))
        {
            for (uint32_t i = 0; i < 3; ++i)
                Store8(state + 160 + i, Flag(i));
            changes |= kFlags;
        }
    }
    // Where its turret looks. A difference that is too small counts as none
    if ((wanted & kTurret) != 0)
    {
        const auto IsSame = [&](uint32_t axis) {
            return std::fabs(Single(Real(state + 164 + axis) - Real(data + 1896 + axis))) < Real(kNearlyZero);
        };
        if (!IsSame(0) || !IsSame(4) || !IsSame(8))
        {
            Copy(state + 164, data + 1896, 12);
            changes |= kTurret;
        }
    }
    // Which of its parts are broken
    if (const uint32_t broken = SignedShort(data + 874); (wanted & kBroken) != 0 && Load32(state + 176) != broken)
    {
        Store32(state + 176, broken);
        changes |= kBroken;
    }
    return changes;
})

// Makes a vehicle that another console has.
//   In:  r3 kind: the functions of its kind
//        r5 description: what kind of vehicle it is
//        r6 changes: which values the state has
//        r8 state: its state
//   Out: r3 = the new object, or -1
// (name unconfirmed)
H3_REPLACE_INT(824353B8, vehicle_shared_make_object, {
    const uint32_t kind = ctx.r3.u32, description = ctx.r5.u32, changes = ctx.r6.u32, state = ctx.r8.u32;
    GuestFrame frame(ctx, base, 432);
    const uint32_t definitionTag = Load32(description + 8);
    // The description of the new object for this console: 348 bytes. It has no parts of its own yet
    Store16(frame.Address(340), 0);
    Store8(frame.Address(347), 0);
    if (definitionTag == kNone)
        return kNone;
    // Does this map have such a vehicle ("vehi")?
    const uint32_t isThere = Call(ctx, base, tag_get, 0x76656869u, definitionTag);
    if (isThere == 0)
        return kNone;
    Call(ctx, base, shared_object_begin_making, description, state, changes, frame.Address(0));
    Store32(frame.Address(12), Load32(description + 16));
    const uint32_t newObject = Call(ctx, base, shared_object_make_from_state, kind, description, state, 0u, frame.Address(0));
    if (newObject == kNone)
        return newObject;
    // It stays where it is until this console may move it
    Call(ctx, base, object_set_fixed_in_physics, newObject, 1u);
    // Bit 13 of its tag: a turret that somebody has thrown. It is closed at first, and then unfolds
    if (((Load32(TagData(Load32(description + 8)) + 780) >> 13) & 1) == 0)
        return newObject;
    Call(ctx, base, unit_begin_plain_task, newObject, actions::kClose);
    return newObject;
})

// Takes over a new state of a vehicle from another console.
//   In:  r3 kind: the functions of its kind
//        r4 object: the vehicle
//        r5 changes: which values are new
//        r7 state: the new state, see vehicle_shared_read_state
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82435498, vehicle_shared_apply_state, {
    const uint32_t kind = ctx.r3.u32, object = ctx.r4.u32, changes = ctx.r5.u32, state = ctx.r7.u32, data = Data(ctx, object);
    constexpr uint32_t kOfAllObjects = 0x3FFF, kSwitches = 0x4000, kTurret = 0x8000, kBroken = 0x10000;  // bits of the values
    constexpr uint32_t kTurretWorks = 128;  // bit of the vehicle (+1096); the two other switches are the two next bits
    constexpr uint32_t kLooks = 96, kTurretLooks = 1896, kIsBroken = 874, kTimers = 684;  // in the vehicle
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    uint32_t last = kind;
    if ((changes & kOfAllObjects) != 0)
        last = Call(ctx, base, shared_object_apply_state, kind, object, changes & kOfAllObjects, state);
    if ((changes & kSwitches) != 0)
    {
        // If the turret begins to work now, all is as at the beginning
        if (Load8(state + 160) != 0 && (Load16(data + 1096) & kTurretWorks) == 0)
        {
            // {four handles, +16 a direction, +28 (byte), +32 a handle, +36 three numbers}
            last = Call(ctx, base, vehicle_get_turret_physics_state, data + 1112, object);
            if (const uint32_t turret = last; turret != 0)
            {
                Store8(turret + 28, 0);
                Copy(turret + 16, kUpX, 12);
                for (uint32_t at : { 0u, 4u, 8u, 12u, 32u })
                    Store32(turret + at, kNone);
                for (uint32_t at : { 36u, 40u, 44u })
                    StoreFloat(turret + at, Real(kZero));
                // And it begins by looking where the vehicle looks
                const uint32_t now = Data(ctx, object);
                Copy(now + kTurretLooks, now + kLooks, 12);
            }
        }
        for (uint32_t i = 0; i < 3; ++i)
        {
            const uint32_t bit = kTurretWorks << i, isOn = Load8(state + 160 + i), bits = Load16(data + 1096);
            Store16(data + 1096, isOn != 0 ? bits | bit : bits & ~bit);
        }
    }
    if ((changes & kTurret) != 0)
        Copy(data + kTurretLooks, state + 164, 12);
    if ((changes & kBroken) != 0)
    {
        const uint32_t broken = Load32(state + 176);
        const bool isNew = int32_t(broken) > 0 && Load16(data + kIsBroken) == 0;
        Store16(data + kIsBroken, broken);
        // Something of it has just broken: all its timers begin again
        if (isNew)
            for (uint32_t i = 0, tag = TagData(Load32(data)); int32_t(i) < int32_t(Load32(tag + 648)); ++i)
                StoreFloat(data + kTimers + i * 4, Real(kZero));
    }
    return last;
})

// Writes into a packet what another console must know to make the same thing.
//   In:  r5 description: what kind of thing it is
//        r7 stream: the packet
H3_REPLACE_INT(82435738, generic_shared_write_description, {
    const uint32_t description = ctx.r5.u32, stream = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, shared_object_write_description, description, stream);
    Call(ctx, base, bitstream_write_memory, stream, description + 16, 32u);
    return stream;
})

// Tells how many bits the smallest of the changed values about vehicles takes in a packet.
//   In:  r5 changesAt: which values have changed, one bit for each
H3_REPLACE_INT(82435790, vehicle_shared_get_fewest_bits, {
    const uint32_t changesAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t changes = Load32(changesAt);
    Call(ctx, base, shared_object_get_fewest_bits, 0u, changesAt, frame.Address(0));
    const uint32_t objectBits = Load32(frame.Address(0));
    // 3 bits say which of a vehicle's own three values follow
    const uint32_t mostBits = objectBits + 3;
    uint32_t answer = mostBits;
    // Each value has its own size
    // Three flags: 21 bits with everything before them
    if ((changes & 0x4000) != 0 && int32_t(mostBits) > 21)
        answer = 21;
    // Where its turret looks: 36
    if ((changes & 0x8000) != 0 && int32_t(answer) > 36)
        answer = 36;
    // Its broken parts: 25
    if ((changes & 0x10000) == 0)
        return answer;
    if (int32_t(answer) <= 25)
        return answer;
    return 25;
})

// Reads the changed values about vehicles from a packet. Each has a bit in front of it that says whether it is there.
//   In:  r5 changesAt: the bits of the values that were there are added here
//        r7 state: filled in here {what all objects have, +160 three switches, a byte each, +164 where its turret looks, +176 what is broken}
//        r8 stream: the packet
//        r9 isShort: 1 if other objects are named by their short numbers
//   Out: r3 = 1 if all are good
// (name unconfirmed)
H3_REPLACE_INT(82435998, vehicle_shared_read_state, {
    const uint32_t changesAt = ctx.r5.u32, state = ctx.r7.u32, stream = ctx.r8.u32, isShort = ctx.r9.u32;
    constexpr uint32_t kSwitches = 0x4000, kTurret = 0x8000, kBroken = 0x10000;  // bits of the values
    constexpr uint32_t kDirectionBits = 19, kBrokenBits = 8;
    GuestFrame frame(ctx, base, 48);
    const auto Note = [&](uint32_t value) { Store32(changesAt, Load32(changesAt) | value); };
    // First what all objects have, then the values that only vehicles have
    bool isGood = True(Call(ctx, base, shared_object_read_state, 0u, changesAt, state, stream, isShort));
    if (True(Call(ctx, base, bitstream_read_bool, stream)))
    {
        for (uint32_t i = 0; i < 3; ++i)
            Store8(state + 160 + i, Call(ctx, base, bitstream_read_bool, stream));
        Note(kSwitches);
    }
    if (True(Call(ctx, base, bitstream_read_bool, stream)))
    {
        // A direction, packed into 19 bits. Its length must be 1
        const uint32_t direction = state + 164;
        Call(ctx, base, vector3d_unpack_19_bits, Call(ctx, base, bitstream_read_bits, stream, kDirectionBits), direction);
        Note(kTurret);
        isGood = isGood && True(Call(ctx, base, vector3d_is_unit, direction));
    }
    if (True(Call(ctx, base, bitstream_read_bool, stream)))
    {
        Store32(state + 176, Call(ctx, base, bitstream_read_bits, stream, kBrokenBits));
        Note(kBroken);
    }
    return isGood && !bit_streams::EndedTooEarly(stream) ? 1 : 0;
})

// Tells whether two states of a vehicle are the same, as far as a packet can tell them apart. The directions that were compared are set
// to 0 afterwards, so that the bytes of both are the same from now on.
//   In:  r4 one: the first state {.., +164 where its turret looks}
//        r5 other: the second one
//   Out: r3 = 1 if they are
// (name unconfirmed)
H3_REPLACE_INT(82435B08, vehicle_shared_compare_states, {
    const uint32_t one = ctx.r4.u32, other = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const bool isSame = True(Call(ctx, base, shared_object_compare_states, one, other))
        && True(Call(ctx, base, vector3d_equal_when_packed, one + 164, other + 164));
    Copy(other + 164, kZeroVector, 12);
    Copy(one + 164, other + 164, 12);
    return isSame ? 1 : 0;
})

// Gives the name of this kind of event: a shot sticks to something.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82435BB8, projectile_attached_get_name, {
    constexpr uint32_t kTextProjectileAttached = 0x82049290;
    return kTextProjectileAttached;
})

// Tells how this kind of event is sent: a shot sticks to something. It takes 80 bits and has to do with 2 things, which the other
// console must know.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
H3_REPLACE_INT(82435BC8, projectile_attached_get_importance, {
    const uint32_t answerAt = ctx.r3.u32;
    Store32(answerAt, 0x4800050);
    return ctx.r3.u32;
})

// Gives the name of this kind of event: a shot shows an effect.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82435BD8, projectile_effect_get_name, {
    constexpr uint32_t kTextProjectileEffect = 0x820492A4;
    return kTextProjectileEffect;
})

// Tells how this kind of event is sent: a shot shows an effect. It takes 72, 100 or 108 bits, depending on what is known about the
// place.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
//        r5 the event, +24 its bytes
// (name unconfirmed)
H3_REPLACE_INT(82435BE8, projectile_effect_get_importance, {
    const uint32_t answerAt = ctx.r3.u32, event = ctx.r5.u32;
    const uint32_t before = Load32(answerAt);
    const uint32_t bytes = Load32(event + 24);
    const uint32_t flags = Load32(bytes + 28);
    Store32(answerAt, (before & 0x7FFFFF) | 0x800000);
    uint32_t bits = 72;
    // With a place, and perhaps a direction
    if ((flags & 4) != 0)
    {
        bits = Load8(bytes + 48) != 0 ? 108 : 100;
    }
    Store32(answerAt, (((before & 0x7FFFFF) | 0x800000) & 0xFF800000) | (bits & 0x7FFFFF));
    return ctx.r3.u32;
})

// Gives the name of this kind of event: a shot hits the map.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82435C30, projectile_impact_get_name, {
    constexpr uint32_t kTextProjectileImpactEffect = 0x820492B8;
    return kTextProjectileImpactEffect;
})

// Tells how this kind of event is sent: a shot hits the map. It takes 85 bits.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
H3_REPLACE_INT(82435C40, projectile_impact_get_importance, {
    const uint32_t answerAt = ctx.r3.u32;
    Store32(answerAt, 0x800055);
    return ctx.r3.u32;
})

// Gives the name of this kind of event: a shot hits an object.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82435C50, projectile_object_impact_get_name, {
    constexpr uint32_t kTextProjectileObjectImpactEffect = 0x820492D4;
    return kTextProjectileObjectImpactEffect;
})

// Tells how this kind of event is sent: a shot hits an object. It takes 94 bits and has to do with 1 thing, which the other console must
// know.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
H3_REPLACE_INT(82435C60, projectile_object_impact_get_importance, {
    const uint32_t answerAt = ctx.r3.u32;
    Store32(answerAt, 0x280005E);
    return ctx.r3.u32;
})

// Gives the number 31. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(82435C70, number_get_31, {
    return 31;
})

// Gives the name of this kind of event: enough needles stick in somebody that they explode together.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82435C78, supercombine_request_get_name, {
    constexpr uint32_t kTextProjectileSupercombineRequest = 0x820492F4;
    return kTextProjectileSupercombineRequest;
})

// Tells how this kind of event is sent: enough needles stick in somebody that they explode together. It takes 12 bits and has to do with
// 1 thing, which the other console must know.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
H3_REPLACE_INT(82435C88, supercombine_request_get_importance, {
    const uint32_t answerAt = ctx.r3.u32;
    Store32(answerAt, 0x280000C);
    return ctx.r3.u32;
})

// Gives the name of the values that all consoles share about shots.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82435C98, projectile_shared_get_name, {
    constexpr uint32_t kTextProjectile = 0x82042DE0;
    return kTextProjectile;
})

// Gives the size of the values that all consoles share about shots, in bytes.
H3_REPLACE_INT(82435CA8, projectile_shared_get_size, {
    return 164;
})

// Fills in what another console must know to make the same shot: which kind, who fired it, and what it flies after.
//   In:  r4 object: the shot
//        r6 description: filled in here, 36 bytes {which thing of the level, +4 (2 bytes) the place of the map, +6 (byte) a bit, +8 what it is,
//          +12 its team, +16 the player who fired it, +20 the shared thing that it flies after, +24 which place of that, +28 and +29
//          (bytes) two switches}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82435CB0, projectile_shared_describe, {
    const uint32_t object = ctx.r4.u32, description = ctx.r6.u32, data = Data(ctx, object);
    constexpr uint32_t kDescriptionBytes = 36, kSharedThingBytes = 16;
    GuestFrame frame(ctx, base, 32);
    SetToZero(description, kDescriptionBytes);
    // What it is, and where it comes from
    Store32(description + 8, Load32(data));
    Store32(description, SignedShort(data + 22));
    Store16(description + 4, Load16(data + 24));
    Store8(description + 6, Load8(data + 214) >> 2 & 1);
    Store32(description + 12, Signed8(Load8(data + 215)));
    // Who fired it. Consoles only tell each other the lower half, the player's number
    const uint32_t player = Load32(data + 192);
    Store32(description + 16, player == kNone ? kNone : player & 0xFFFF);
    Store32(description + 20, kNone);
    Store32(description + 24, kNone);
    // Does its target still exist? Then name the shared thing that stands for it
    uint32_t last = Load32(data + 380);
    if (last != kNone)
    {
        last = Call(ctx, base, object_try_and_get_and_verify_type, last, kNone);
        if (last != 0)
        {
            const uint32_t shared = Load32(Data(ctx, Load32(data + 380)) + 208);
            Store32(description + 20, shared != kNone ? Load32(TlsElement(ctx, tls::kNetworkEntities, shared, kSharedThingBytes) + 4) : kNone);
            Store32(description + 24, SignedShort(data + 384));
        }
    }
    // Two of its bits
    const uint32_t bits = Load32(data + 352);
    Store8(description + 28, bits >> 1 & 1);
    Store8(description + 29, bits >> 8 & 1);
    return last;
})

// Fills in the state of a shot as it is at the beginning, before anything has changed.
//   In:  r5 description: what kind of shot it is
//        r7 the state, 164 bytes
//   Out: r3 = 1 if there is such a kind
H3_REPLACE_INT(82435E00, projectile_shared_begin_state, {
    const uint32_t description = ctx.r5.u32, state = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, memory_fill, state, 0u, 164u);
    const uint32_t isGood = Call(ctx, base, shared_object_begin_state, description, state);
    if (True(isGood))
    {
        // What only shots have
        Store8(state + 160, 0);
        return 1;
    }
    return 0;
})

// Compares a shot with the state that the other consoles know, writes the new values into it, and tells what has changed.
//   In:  r4 object: the shot
//        r5 wanted: which values are to be compared, one bit for each
//        r7 state: the state that the others know, changed here
//   Out: r3 = the values that have changed, one bit for each
// (name unconfirmed)
H3_REPLACE_INT(82435E60, projectile_shared_collect_changes, {
    const uint32_t object = ctx.r4.u32, wanted = ctx.r5.u32, state = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    // The lower 14 bits stand for what all objects have
    const uint32_t objectChanges = Call(ctx, base, shared_object_compare_state, object, wanted & 0x3FFF, state);
    // Whether it lies still
    if ((wanted & 0x4000) == 0)
        return objectChanges;
    const uint32_t flags = Load32(Data(ctx, object) + 172);
    const uint32_t flagsNow = flags >> 9;
    if ((flagsNow & 1) == uint32_t(Load8(state + 160)))
        return objectChanges;
    Store8(state + 160, flagsNow & 1);
    return objectChanges | 0x4000;
})

// Finds the object in this console after which a shot of another console flies.
//   In:  r5 description: +20 what stands for the target; +32 is filled in here
// (name unconfirmed)
H3_REPLACE_INT(82435ED8, projectile_shared_find_target, {
    const uint32_t description = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t object = Call(ctx, base, shared_object_get_object, Load32(description + 20));
    Store32(description + 32, object);
    return object;
})

// A shared shot is over: notes that it may be taken away.
//   In:  r4 object: the shot
//   Out: r3 = always 0
// (name unconfirmed)
H3_REPLACE_INT(824360E0, projectile_shared_end, {
    const uint32_t object = ctx.r4.u32;
    const uint32_t data = Data(ctx, object);
    if (int8_t(uint32_t(Load8(data + 356))) >= 2)
        return 0;
    Store8(data + 356, 2);
    return 0;
})

// Takes over a new state of a shot from another console.
//   In:  r3 kind: the functions of its kind
//        r4 object: the shot
//        r5 changes: which values are new
//        r7 state: the new state
H3_REPLACE_INT(82436120, projectile_shared_apply_state, {
    const uint32_t kind = ctx.r3.u32, object = ctx.r4.u32, changes = ctx.r5.u32, state = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t answer = kind;
    // The lower 14 bits stand for what all objects have
    if ((changes & 0x3FFF) != 0)
        answer = Call(ctx, base, shared_object_apply_state, kind, object, changes & 0x3FFF, state);
    // Whether it lies still
    if ((changes & 0x4000) == 0)
        return answer;
    return Call(ctx, base, object_set_fixed_in_physics, object, uint32_t(Load8(state + 160)));
})

// Tells whether the other console already knows the things that a shot names: its target, and what it is attached to.
//   In:  r4 entry: the entry of the shared thing, +28 its description, +36 its state
//        r5 consoleAt: the console
//   Out: r3 = 1 if it can be sent
// (name unconfirmed)
H3_REPLACE_INT(82436170, projectile_shared_can_be_sent, {
    const uint32_t entry = ctx.r4.u32, consoleAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t state = Load32(entry + 36);
    const uint32_t target = Load32(Load32(entry + 28) + 20);
    // What it flies after
    if (target != kNone)
    {
        const uint32_t isKnown = Call(ctx, base, console_knows_shared_thing, Load32(consoleAt), target);
        if (!True(isKnown))
            return 0;
    }
    const uint32_t parentThing = Load32(state + 104);
    uint32_t isParentKnown = 1;
    // What it is attached to
    if (parentThing != kNone)
        isParentKnown = Call(ctx, base, console_knows_shared_thing, Load32(consoleAt), parentThing);
    if (True(isParentKnown))
        return 1;
    return 0;
})

// Tells how many bits the description of a shot takes in a packet.
//   In:  r4 entry: the entry of the shared thing, +28 its description
// (name unconfirmed)
H3_REPLACE_INT(824361F8, projectile_shared_get_description_bits, {
    const uint32_t entry = ctx.r4.u32;
    const uint32_t description = Load32(entry + 28);
    const uint32_t target = Load32(description + 20);
    const uint32_t yes = target == kNone ? 0 : 14;
    // With a target
    if (target != kNone || target != kNone)
    {
        const uint32_t placeBits = Load32(description + 24) == kNone ? 0 : 5;
        return (((uint32_t(std::countl_zero(Load32(description + 16) + 1)) >> 3) & 4) ^ 4) + placeBits + 1 + yes + 114;
    }
    return (((uint32_t(std::countl_zero(Load32(description + 16) + 1)) >> 3) & 4) ^ 4) + 114;
})

// Writes into a packet what another console must know to make the same shot.
//   In:  r5 description: what kind of shot it is, see projectile_shared_read_description
//        r7 stream: the packet
//        r8 isForOthers: (byte) 1 to name the target by its shared thing, 0 by the object itself
//   Out: r3 = the packet
// (name unconfirmed)
H3_REPLACE_INT(824362C8, projectile_shared_write_description, {
    const uint32_t description = ctx.r5.u32, stream = ctx.r7.u32, isForOthers = ctx.r8.u32;
    GuestFrame frame(ctx, base, 48);
    // Says with a bit whether there is a value (it isn't -1), and gives it back
    const auto WriteIsThere = [&](uint32_t at) {
        Call(ctx, base, bitstream_write_bool, stream, Load32(description + at) != kNone ? 1u : 0u);
        return Load32(description + at);
    };
    Call(ctx, base, shared_object_write_description, description, stream);
    // The player who fired it
    if (const uint32_t player = WriteIsThere(16); player != kNone)
        Call(ctx, base, bitstream_write_bits, stream, player, 4u);
    // What it flies after
    const uint32_t target = WriteIsThere(True(isForOthers) ? 20 : 32);
    if (target != kNone)
    {
        if (True(isForOthers))
        {
            Call(ctx, base, bitstream_write_bits, stream, target & 0x3FF, 10u);
            Call(ctx, base, bitstream_write_bits, stream, target >> 28, 4u);
        }
        else
            Call(ctx, base, bitstream_write_bits, stream, target, 32u);
        // Which place of it
        if (const uint32_t place = WriteIsThere(24); place != kNone)
            Call(ctx, base, bitstream_write_bits, stream, place, 5u);
    }
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(description + 28)));
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(description + 29)));
    return stream;
})

// Reads from a packet what kind of shot another console has.
//   In:  r5 description: filled in here {.., +16 the player who fired it, +20 or +32 what it flies after, +24 at which place of that, +28 and
//          +29 (bytes) two switches}
//        r6 stream: the packet
//        r7 isForOthers: (byte) 1 if the target is named by its shared thing (+20), 0 by the object itself (+32)
//   Out: r3 = 1 if it makes sense
// (name unconfirmed)
H3_REPLACE_INT(82436400, projectile_shared_read_description, {
    const uint32_t description = ctx.r5.u32, stream = ctx.r6.u32, isForOthers = ctx.r7.u32;
    constexpr uint32_t kMostPlayers = 16;
    GuestFrame frame(ctx, base, 48);
    const auto ReadBits = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, stream, bits); };
    const auto ReadBool = [&] { return Call(ctx, base, bitstream_read_bool, stream); };
    bool isGood = True(Call(ctx, base, shared_object_read_description, description, stream));
    // The player who fired it. A bit in front of it says whether there is one
    uint32_t player = kNone;
    if (True(ReadBool()))
    {
        player = ReadBits(4);
        isGood = isGood && player < kMostPlayers;
    }
    Store32(description + 16, player);
    // What it flies after, and which place of that
    if (True(ReadBool()))
    {
        if (True(isForOthers))
        {
            // The handle of a shared thing: 10 bits for the number, and 4 at the upper end that say how often the number was used
            const uint32_t number = ReadBits(10), round = ReadBits(4);
            Store32(description + 20, round << 28 | number);
        }
        else
            Store32(description + 32, ReadBits(32));
        Store32(description + 24, True(ReadBool()) ? ReadBits(5) : kNone);
    }
    else
        for (uint32_t at : { 20u, 32u, 24u })
            Store32(description + at, kNone);
    Store8(description + 28, ReadBool());
    Store8(description + 29, ReadBool());
    return isGood && !bit_streams::EndedTooEarly(stream) ? 1 : 0;
})

// Tells how many bits the smallest of the changed values about shots takes in a packet.
//   In:  r5 changesAt: which values have changed, one bit for each
H3_REPLACE_INT(82436600, projectile_shared_get_fewest_bits, {
    const uint32_t changesAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, shared_object_get_fewest_bits, 0u, changesAt, frame.Address(0));
    const uint32_t objectBits = Load32(frame.Address(0));
    // Is the value new that only shots have?
    if ((Load32(changesAt) & 0x4000) == 0)
        return objectBits + 1;
    const uint32_t withFlag2 = objectBits + 1;
    // It is one bit; with everything that has to stand before it, 16
    if (int32_t(withFlag2) <= 16)
        return withFlag2;
    return 16;
})
