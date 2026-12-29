// Ways to go through objects one by one (all of a type, all children of one, everybody in a vehicle, all areas an object is
// in), and some functions that give something about an object.
//
// A cursor ("iterator") is a small record of the caller's that remembers where one is.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_objects.h"

#include <cstdint>

H3_GAME_FUNCTION(8209F748, object_get_node_counts);
H3_GAME_FUNCTION(820C1510, cluster_is_visible);
H3_GAME_FUNCTION(820FE330, havok_body_get_object);
H3_GAME_FUNCTION(82112C68, object_memory_free_get);
H3_GAME_FUNCTION(82116480, object_cluster_reference_iterator_new);
H3_GAME_FUNCTION(82164458, object_get_node_mask_first);
H3_GAME_FUNCTION(8231AD80, datum_list_iterator_next);
H3_GAME_FUNCTION(8231BFF0, object_get_node_mask_second);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadS16;
    using objects::Single;
    using objects::TlsSlot;
    using objects::TruncateToInt32;
    using objects::LoadS8;
    using objects::ShiftBit;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are

    // Unit types (biped, vehicle, giant) as an object type mask.
    constexpr uint32_t kUnitTypes = 4099;

    // On to the next one that is on the same object. "link" is where the handle of the next one is; "kind" says
    // which objects have such a list. Both cursors work like this, only the order of their stores is different
    uint32_t ChildListNext(const PPCContext& ctx, uint32_t iterator, uint32_t kind, uint32_t link,
        bool currentFirst)
    {
        uint32_t object = Load32(iterator);
        // Remember which one it is. The two originals do that at different moments
        if (currentFirst)
            Store32(iterator + 4, object);
        if (object == kNone)
            return 0;
        if (!currentFirst)
            Store32(iterator + 4, object);
        uint32_t data = Data(ctx, object);
        uint32_t next = kNone;
        // A creature of a swarm knows the next one
        if (Load32(data + 368) == kind)
        {
            uint32_t at = data + uint32_t(int32_t(LoadS16(data + 374)));
            if (at != 0)
                next = Load32(at + link);
        }
        Store32(iterator, next);
        return data;
    }
}

// Gives the next object of certain types, with certain flags.
//   In:  r3 cursor {+0 the object's data, +4 types, one bit each, +8 flags, +16 which number it is at, +20 the object}
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(82103118, object_iterator_next, {
    const uint32_t cursor = ctx.r3.u32;
    const uint32_t objects = TlsSlot(ctx, tls::kObjects), end = Load32(objects + 56);
    uint32_t number = Load32(cursor + 16), data = 0;
    while (int32_t(number) < int32_t(end))
    {
        // The first two bytes of an entry are the upper half of the object's handle. 0 means that nothing is in this place
        const uint32_t entry = Load32(objects + 68) + number * 16, upperHalf = Load16(entry), wanted = Load32(cursor + 8);
        if (upperHalf != 0 && (Load8(entry + 2) & wanted) == wanted && (ShiftBit(Load8(entry + 3)) & Load32(cursor + 4)) != 0)
        {
            // All wanted flags, and one of the wanted types
            data = Load32(entry + 12);
            Store32(cursor + 20, upperHalf << 16 | number);
            number++;
            break;
        }
        number++;
    }
    // Remember where to go on, and what was found
    Store32(cursor + 16, number);
    Store32(cursor, data);
    return data != 0 ? 1 : 0;
})

namespace
{
    // Whether an object, given by its data, is one of the types of units: a biped, a vehicle or a giant
    bool IsUnit(uint32_t data)
    {
        return (ShiftBit(Signed8(Load8(data + 154))) & kUnitTypes) != 0;
    }
}

// Gives the next unit that is attached to something: who sits in a vehicle.
//   In:  r3 cursor {+4 the unit, +8 its seat, +12 where to go on}
//   Out: r3 = the unit's data, or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(821031D8, unit_child_iterator_next, {
    const uint32_t cursor = ctx.r3.u32;
    while (Load32(cursor + 12) != kNone)
    {
        // Each one knows the next that is attached to the same. Leave out things such as weapons
        const uint32_t object = Load32(cursor + 12), data = Data(ctx, object);
        Store32(cursor + 12, Load32(data + 8));
        if (!IsUnit(data))
            continue;
        Store32(cursor + 4, object);
        Store16(cursor + 8, Load16(data + 582));
        return data;
    }
    return 0;
})

// Gives the next creature of an actor's swarm. See ChildListNext above.
//   In:  r3 cursor {+0 the next one, +4 the present one}
//   Out: r3 = address of its data, or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(820D35E0, swarm_creature_iterator_next, {
    return ChildListNext(ctx, ctx.r3.u32, 1, 4, true);
})

// The same by another list that the creatures have.
//   In:  r3 cursor {+0 the next one, +4 the present one}
//   Out: r3 = address of its data, or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(82528238, creature_second_list_iterator_next, {
    return ChildListNext(ctx, ctx.r3.u32, 0, 12, false);
})

namespace
{
    // Where an object keeps a set of 64 bits, one for each bone, or 0 when it has none
    //   beforeEnd: how many bytes before the end of its lists (see object_get_node_counts)
    uint32_t BoneBits(const PPCContext& ctx, uint32_t object, uint32_t beforeEnd)
    {
        constexpr uint32_t kHasBones = 1 << 11;
        const uint32_t data = Data(ctx, object);
        if ((Load32(data + 4) & kHasBones) == 0)
            return 0;
        return data + SignedShort(data + 320) + SignedShort(data + 318) - beforeEnd;
    }

    // The object to which another one is attached in the end: the first that is itself attached to nothing. NONE for none
    uint32_t TopmostObject(const PPCContext& ctx, uint32_t object)
    {
        uint32_t topmost = kNone;
        for (; object != kNone; object = Load32(Data(ctx, object) + 16))
            topmost = object;
        return topmost;
    }
}

// Gives where an object keeps its first set of 64 bits, one for each bone: which bones are needed at all.
//   In:  r3 object; r4 where to put the address
//   Out: r3 = 1, or 0 when it has none
// (name unconfirmed)
H3_REPLACE_INT(82164458, object_get_node_mask_first, {
    const uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    const uint32_t bits = BoneBits(ctx, object, 8);
    if (bits == 0)
        return 0;
    Store32(out, bits);
    return 1;
})

// Gives where an object keeps its second set of 64 bits, one for each bone.
//   In:  r3 object; r4 where to put the address
//   Out: r3 = 1, or 0 when it has none
// (name unconfirmed)
H3_REPLACE_INT(8231BFF0, object_get_node_mask_second, {
    const uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    const uint32_t bits = BoneBits(ctx, object, 16);
    if (bits == 0)
        return 0;
    Store32(out, bits);
    return 1;
})

// Gives in which area of the level (BSP and cluster) an object is. For something attached to another object, that one's.
//   In:  r3 object; r4 where to put it (4 bytes)
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_INT(820A94D0, object_get_root_location, {
    const uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    // Each object knows its own area: two numbers of 16 bits
    const uint32_t area = Data(ctx, TopmostObject(ctx, object)) + 28;
    Store16(out, Load16(area));
    Store16(out + 2, Load16(area + 2));
    return out;
})

// Gives where an object keeps, for each part of its model (region), what it looks like: 10 bytes for each, in three lists.
//   In:  r3 object {+318 how many bytes, +320 where}; r4 where to put how many parts; r5 where to put the second list; r6 the third; r7 the
//          first
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8209F748, object_get_node_counts, {
    const uint32_t object = ctx.r3.u32, countAt = ctx.r4.u32, secondAt = ctx.r5.u32, thirdAt = ctx.r6.u32, firstAt = ctx.r7.u32;
    constexpr uint32_t kHasBones = 1 << 11;
    const uint32_t data = Data(ctx, object), lists = data + SignedShort(data + 320);
    Store32(countAt, SignedShort(data + 318));
    // The last 16 bytes can be the sets of bits for its bones
    if ((Load32(data + 4) & kHasBones) != 0)
        Store32(countAt, Load32(countAt) - 16);
    Store32(countAt, int32_t(Load32(countAt)) / 10);
    // 8 bytes for each part in the first list, 1 in the second, 1 in the third
    if (firstAt != 0)
        Store32(firstAt, lists);
    if (secondAt != 0)
        Store32(secondAt, lists + Load32(countAt) * 8);
    if (thirdAt != 0)
        Store32(thirdAt, lists + Load32(countAt) * 9);
    return object;
})

// Gives whether a player's weapons in both hands are ready to be used, and whether it is a player at all.
//   In:  r3 unit {+380 player, +602 and +603 which of its weapons is in each hand, +608 the weapons}; r4 where to put whether they are empty;
//          r5 where to put whether it is a player
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(823556B0, unit_get_weapon_flags, {
    const uint32_t unit = ctx.r3.u32, isEmptyAt = ctx.r4.u32, isPlayerAt = ctx.r5.u32;
    // Only a unit (a biped or a vehicle) that belongs to a player counts
    Store8(isEmptyAt, 0);
    Store8(isPlayerAt, 0);
    const uint32_t entry = ObjectEntry(ctx, unit);
    if ((ShiftBit(Load8(entry + 3)) & kUnitTypes) == 0)
        return unit;
    const uint32_t data = Load32(entry + 12);
    if (Load32(data + 380) == kNone)
        return unit;
    // The weapon in one hand, or NONE
    const auto WeaponInHand = [&](uint32_t hand) {
        const uint32_t place = Signed8(Load8(data + 602 + hand));
        return place != kNone ? Load32(data + 608 + place * 4) : kNone;
    };
    // Is there nothing left in its magazine? With a weapon in the second hand, both have to be empty
    const uint32_t right = WeaponInHand(0);
    if (right != kNone)
        Store8(isEmptyAt, Short(Data(ctx, right) + 386) <= 0 ? 1 : 0);
    const uint32_t left = WeaponInHand(1);
    if (left != kNone && Short(Data(ctx, left) + 386) > 0)
        Store8(isEmptyAt, 0);
    Store8(isPlayerAt, 1);
    return unit;
})

// Gives which animation an object uses instead of its own, if somebody has told it to.
//   In:  r3 object {+336 where its animation state is}; r4 and r5 where to put its mode and its last name, or NONE
//   Out: r3 = 1 when there is one, else 0
// (name unconfirmed)
H3_REPLACE_INT(820B38F0, object_get_attachment_pair, {
    const uint32_t object = ctx.r3.u32, modeAt = ctx.r4.u32, nameAt = ctx.r5.u32;
    // The object's data says how far into it the animation state begins. Flag 0x40: there is such an animation
    const uint32_t data = Data(ctx, object), state = data + SignedShort(data + 336);
    const bool isGiven = (Load16(state + 128) & 0x40) != 0;
    Store32(modeAt, isGiven ? Load32(state + 132) : kNone);
    Store32(nameAt, isGiven ? Load32(state + 144) : kNone);
    return isGiven ? 1 : 0;
})

// Gives one of an object's points (a vehicle's wheel, say).
//   In:  r3 object {+330 and +332 where they are}; r4 which one, from 1 on; 0 is the usual point; r5 where to put it
//   Out: r3 = 1 for one of its own, 0 when it has no such point or for the usual one
// (name unconfirmed)
H3_REPLACE_INT(821171B0, object_get_marker_point, {
    const uint32_t object = ctx.r3.u32, number = ctx.r4.u32, out = ctx.r5.u32;
    constexpr uint32_t kUsualPoint = 0x8203AC94;
    if (number == 0)
    {
        Copy(out, kUsualPoint, 12);
        return 0;
    }
    // A point has 12 bytes. The list is there twice (now, and a tick ago, probably): take the second one
    const uint32_t data = Data(ctx, object), count = SignedShort(data + 330) / 12 / 2, points = data + SignedShort(data + 332);
    if (int32_t(number) < 1 || int32_t(number) > int32_t(count))
        return 0;
    Copy(out, points + (count + number - 1) * 12, 12);
    return 1;
})

// Gives which player sits in or on an object.
//   In:  r3 object {+12 the first one attached to it, +664 its driver}; r4 where to put the player's body, or 0; r5 1 for the driver only
//   Out: r3 = player, or NONE
// (name unconfirmed)
H3_REPLACE_INT(820B48C8, object_find_player_inside, {
    const uint32_t object = ctx.r3.u32, bodyAt = ctx.r4.u32, onlyDriver = ctx.r5.u32;
    constexpr uint32_t kBiped = 0;
    if (bodyAt != 0)
        Store32(bodyAt, kNone);
    // Go through everything that is attached to it. Only a biped that belongs to a player counts
    const uint32_t data = Data(ctx, object), driver = Load32(data + 664);
    for (uint32_t child = Load32(data + 12); child != kNone; child = Load32(Data(ctx, child) + 8))
    {
        const uint32_t childData = Data(ctx, child), player = Load32(childData + 380);
        if (Load8(childData + 154) != kBiped || player == kNone || True(onlyDriver) && child != driver)
            continue;
        // Found: the first one is enough
        if (bodyAt != 0)
            Store32(bodyAt, child);
        return player;
    }
    return kNone;
})

// Gives a time of a biped that is in state 6 (it holds on to something, probably).
//   In:  r3 biped {+1218 state, +1332 ticks}; r4 where to put the seconds, times 0.15
//   Out: r3 = 1, or 0 when it isn't in that state
// (name unconfirmed)
H3_REPLACE_INT(821084B8, object_get_scaled_timer_seconds, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t biped = ctx.r3.u32, out = ctx.r4.u32;
    constexpr uint32_t kHoldsOn = 6, kScale = 0x8202B10C;  // 0.15
    const uint32_t data = Data(ctx, biped), ticks = Load32(data + 1332);
    if (Load8(data + 1218) != kHoldsOn || ticks == 0)
        return 0;
    // Ticks times seconds per tick, and times 0.15
    Store64(ctx.r1.u32 - 16, int32_t(ticks));
    const double seconds = Single(Real(TlsSlot(ctx, tls::kGameTimeGlobals) + 8) * ToReal(ticks));
    StoreFloat(out, Single(seconds * Real(kScale)));
    return 1;
})

// Whether a dead character is in the air: for at least 0.18 seconds, and attached to nothing.
//   In:  r3 object {+358 where its record is}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82389EA0, motor_dead_is_airborne, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t data = Data(ctx, ctx.r3.u32);
    if ((Load32(data + 172) >> 9) & 1)
        return 0;
    constexpr uint32_t kFactor = 0x82035D3C;  // 0.18
    const int32_t value = LoadS8(data + uint32_t(int32_t(LoadS16(data + 358))) + 12);
    const int32_t ticks = LoadS16(TlsSlot(ctx, tls::kGameTimeGlobals) + 4);
    const double ticksReal = double(float(double(ticks)));
    // Seconds times ticks per second, plus a half to round to the nearest
    const double threshold = Single(ticksReal * Real(kFactor) + Real(kHalf));
    if (value < TruncateToInt32(threshold))
        return 0;
    return Load32(data + 16) == kNone ? 1u : 0u;
})

// Tells whether the room for objects gets scarce, so that the game has to throw some away.
//   In:  r3 where to put the answer: 1 little memory, 2 few numbers left, 4 many objects that wait to be deleted, probably, 8 it is urgent
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82363A60, objects_memory_get_pressure_flags, {
    const uint32_t out = ctx.r3.u32;
    constexpr uint32_t kLittleMemory = 0x8279DC2C, kUrgentlyLittle = 0x8279DC28;  // where it says how little free memory that is
    constexpr uint32_t kLittle = 1, kFewNumbers = 2, kManyWait = 4, kIsUrgent = 8;
    GuestFrame frame(ctx, base, 16);
    Store32(out, 0);
    // How much memory is free, how many more objects there can be, and how many wait
    const uint32_t freeBytes = Call(ctx, base, object_memory_free_get), objects = TlsSlot(ctx, tls::kObjects),
                   waiting = Load32(TlsSlot(ctx, tls::kObjectGlobals) + 4);
    const uint32_t left = Load32(objects + 32) - Load32(objects + 56);
    uint32_t flags = int32_t(freeBytes) < int32_t(Load32(kLittleMemory)) ? kLittle : 0;
    if (int32_t(left) < 102)
        flags |= kFewNumbers;
    if (int32_t(waiting) > 120)
        flags |= kManyWait;
    if (int32_t(freeBytes) < int32_t(Load32(kUrgentlyLittle)) || int32_t(left) < 51)
        flags |= kIsUrgent;
    Store32(out, flags);
    return out;
})

// For two things that touch in the physics, of which one is a light thing (a projectile or scenery): gives a flag of the other one's body.
//   In:  r3 and r4 the two {+16 how far from here the physics object is, +24 kind: 2 is a body}; r5 where to put the flag
//   Out: r3 = 1, or 0 when that isn't so
// (name unconfirmed)
H3_REPLACE_INT(822626A0, object_havok_component_get_flag_9, {
    const uint32_t one = ctx.r3.u32, other = ctx.r4.u32, out = ctx.r5.u32;
    constexpr uint32_t kBody = 2, kOtherTypes = 7391;  // one bit for each type of object that is none of the light things
    GuestFrame frame(ctx, base, 32);
    if (Load8(other + 24) != kBody)
        return 0;
    // To which body of the game does it belong, and is that a light thing?
    const uint32_t light = Call(ctx, base, havok_body_get_object, other + Signed8(Load8(other + 16)));
    if (light == kNone)
        return 0;
    const uint32_t bodies = Load32(Load32(kPhysicsBodies) + 68), object = Load32(bodies + (light & 0xFFFF) * 144 + 8);
    if ((ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & kOtherTypes) != 0)
        return 0;
    // The same for the other one: a body has 144 bytes, with its flags at +4
    const uint32_t body = Call(ctx, base, havok_body_get_object, one + Signed8(Load8(one + 16)));
    if (body == kNone)
        return 0;
    Store8(out, Load32(bodies + (body & 0xFFFF) * 144 + 4) >> 9 & 1);
    return 1;
})

// Gives the next contact of an object: a place where something touches it.
//   In:  r3 cursor {+0 1 for all, 0 to leave some out, +4 object, +8 group, +10 number}
//   Out: r3 as it came; the cursor has the next one. At the end its group is one that doesn't exist
// (name unconfirmed)
H3_REPLACE_INT(820E7880, object_contact_iterator_next, {
    const uint32_t cursor = ctx.r3.u32;
    constexpr uint32_t kDoesNotReallyTouch = 2;
    const uint32_t data = Data(ctx, Load32(cursor + 4)), bodies = Load32(kPhysicsBodies);
    for (;;)
    {
        Store16(cursor + 10, Load16(cursor + 10) + 1);
        // Its body in the physics (144 bytes) has groups of contacts (72 bytes each)
        const uint32_t number = SignedShort(cursor + 10), group = SignedShort(cursor + 8), bodyId = Load32(data + 160);
        if (bodyId == kNone)
            return cursor;
        const uint32_t body = Element(bodies, bodyId, 144);
        if (int32_t(group) < 0 || int32_t(group) >= int32_t(Load32(body + 36)))
            return cursor;
        const uint32_t contacts = Load32(body + 32) + group * 72;
        if (int32_t(number) < 0 || int32_t(number) >= int32_t(Load32(contacts + 4)))
        {
            // The end of this group: on to the next
            Store16(cursor + 10, 0xFFFF);
            Store16(cursor + 8, group + 1);
            continue;
        }
        // A contact has 68 bytes
        if (Load8(cursor) != 0 || (Load16(Load32(contacts) + number * 68 + 62) & kDoesNotReallyTouch) == 0)
            return cursor;
    }
})

namespace
{
    // Looks for the next unit among those that are attached to one object, and writes it into a cursor. See object_passenger_iterator_next
    bool NextPassenger(const PPCContext& ctx, uint32_t cursor)
    {
        while (Load32(cursor + 8) != kNone)
        {
            // Note the one after it first, so that the next search goes on there
            const uint32_t object = Load32(cursor + 8), data = Data(ctx, object);
            Store32(cursor + 8, Load32(data + 8));
            if (!IsUnit(data))
                continue;
            // A unit: tell about it, about its seat, and about what it sits in
            Store32(cursor + 16, object);
            Store16(cursor + 20, Load16(data + 582));
            Store32(cursor + 12, Load32(data + 16));
            return true;
        }
        return false;
    }

    // Goes on to the next part of a vehicle in which somebody can sit, such as a turret: a unit with this flag. Gives it, or NONE
    //   object: the first one that it can be; the others are attached to the same
    uint32_t NextPartWithSeats(const PPCContext& ctx, uint32_t cursor, uint32_t object)
    {
        constexpr uint32_t kHasSeats = 1 << 26;
        while (object != kNone && !(IsUnit(Data(ctx, object)) && (Load32(Data(ctx, object) + 4) & kHasSeats) != 0))
            object = Load32(Data(ctx, object) + 8);
        // This is the present part now, and the search goes on with the first object that is attached to it
        Store32(cursor + 4, object);
        if (object != kNone)
            Store32(cursor + 8, Load32(Data(ctx, object) + 12));
        return object;
    }
}

// Gives the next unit in a vehicle, and also those in the turrets that are attached to it.
//   In:  r3 cursor {+0 the vehicle, +4 which part it is at, +8 where to go on, +12 to +20 the answer: what the unit sits in, the unit, its
//          seat}
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(820A1D78, object_passenger_iterator_next, {
    const uint32_t cursor = ctx.r3.u32;
    const uint32_t vehicle = Load32(cursor);
    uint32_t part = Load32(cursor + 4);
    // First the vehicle itself, then its parts: the first of those is the first object attached to it
    if (part == vehicle)
    {
        if (NextPassenger(ctx, cursor))
            return 1;
        part = NextPartWithSeats(ctx, cursor, Load32(Data(ctx, vehicle) + 12));
        if (part == vehicle)
            return 0;
    }
    // One part after the other
    while (part != kNone)
    {
        if (NextPassenger(ctx, cursor))
            return 1;
        part = NextPartWithSeats(ctx, cursor, Load32(Data(ctx, part) + 8));
    }
    return 0;
})

namespace
{
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kRealOneAndQuarter = 0x8202B210;  // 1.25
    constexpr uint32_t kRealSettleSeconds = 0x820271B8;  // 0.45
    constexpr uint32_t kRealStillSpeedSquared = 0x820586FC;  // 3.0625

    // Seconds times ticks per second, plus a half to round to the nearest
    int32_t SecondsToTicks(const PPCContext& ctx, double seconds)
    {
        int32_t ticks = LoadS16(TlsSlot(ctx, tls::kGameTimeGlobals) + 4);
        double ticksReal = double(float(double(ticks)));
        // Seconds times ticks per second, plus a half to round to the nearest
        return TruncateToInt32(Single(ticksReal * seconds + Real(kHalf)));
    }
}

// Whether an object died less than 2 seconds ago.
//   In:  r3 object {+276 flag 4 dead, +358 where its record is}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82389F80, object_timer_running_under_two_seconds, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t data = Data(ctx, ctx.r3.u32);
    if (((Load32(data + 276) >> 2) & 1) == 0)
        return 0;
    const uint32_t start = Load32(data + uint32_t(int32_t(LoadS16(data + 358))) + 20);
    // The time isn't known
    if (start == kNone)
        return 0;
    const int32_t elapsed = int32_t(Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12) - start);
    return elapsed < SecondsToTicks(ctx, Real(kRealTwo)) ? 1u : 0u;
})

// Gives how sure it is that a vehicle has turned over and lies still: it grows from 0 to 1 while it lies.
//   In:  r3 address of a counter of ticks (see object_update_still_ticks); r4 vehicle
//   Out: f1 = 0 to 1
// (name unconfirmed)
H3_REPLACE_FLOAT(82366998, object_get_still_fraction, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t time = TlsSlot(ctx, tls::kGameTimeGlobals);
    const int32_t count = Load8(ctx.r3.u32);
    const uint32_t data = Data(ctx, ctx.r4.u32);
    const double settle = Real(kRealSettleSeconds);
    const double zero = Real(kZero);
    // Not for the first 0.45 seconds
    if (count <= SecondsToTicks(ctx, settle))
        return float(zero);
    if (!(Real(data + 684) == zero))
    {
        // It has to be slow; by Pythagoras, compared as squares
        const double y = Real(data + 124), x = Real(data + 120), z = Real(data + 128);
        double sum = Single(y * y);
        sum = Single(x * x + sum);
        sum = Single(z * z + sum);
        if (!(sum < Real(kRealStillSpeedSquared)))
            return float(zero);
    }
    // From then on it takes 0.8 seconds (1.25 is 1 / 0.8)
    const double elapsed = Single(Real(time + 8) * double(float(double(count))) - settle);
    const double fraction = Single(elapsed * Real(kRealOneAndQuarter));
    if (fraction > zero && fraction >= Real(kOne))
        return float(Real(kOne));
    if (!(fraction > zero))
        return float(zero);
    return float(fraction);
})

// Begins to go through the areas of the level (clusters) that an object is in: a large one can be in several.
//   In:  r3 cursor {+0 which list, +4 the next entry}; r4 object
//   Out: r3 = the first area, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82116480, object_cluster_reference_iterator_new, {
    const uint32_t cursor = ctx.r3.u32, object = ctx.r4.u32;
    constexpr uint32_t kCanBeTouched = 1 << 9;
    const uint32_t data = Data(ctx, TopmostObject(ctx, object));
    // Things one can bump into have a list of their own
    const uint32_t list = Load32(ctx.r13.u32) + ((Load32(data + 4) & kCanBeTouched) != 0 ? 12 : 24), first = Load32(data + 80);
    Store32(cursor, list);
    Store32(cursor + 4, first);
    if (first == kNone)
        return kNone;
    // The entry has the area, and knows the next one
    const uint32_t areas = Load32(list + 4), entry = Element(areas, first, Load32(areas + 36));
    Store32(cursor + 4, Load32(entry + 8));
    return Signed16(Load32(entry + 4));
})

// Works out which bones an object needs: those that any part of its model uses, the way it looks now. The others needn't be moved.
//   In:  r3 object
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8231C050, object_compute_node_mask, {
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Where are its lists? One says which version of each part of the model it shows, two have a bit for each bone
    const uint32_t countAt = frame.Address(0) + 12, versionsAt = frame.Address(4), neededAt = frame.Address(0), possibleAt = frame.Address(8);
    Call(ctx, base, object_get_node_counts, object, countAt, versionsAt, neededAt, possibleAt);
    if (!True(Call(ctx, base, object_get_node_mask_second, ctx.r3.u32, possibleAt))
        || !True(Call(ctx, base, object_get_node_mask_first, object, neededAt)))
        return ctx.r3.u32;
    // From the definition to the model, and from that to the one that is drawn
    const uint32_t needed = Load32(neededAt), definition = TagData(Load32(Data(ctx, object))), model = TagData(Load32(definition + 64)),
                   drawn = TagData(Load32(model + 12));
    Store32(needed, 0);
    Store32(needed + 4, 0);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(drawn + 12)); i++)
    {
        // Which version of this part does it show?
        const uint32_t version = Signed8(Load8(Load32(versionsAt) + i));
        if (version == kNone)
            continue;
        // Each version (16 bytes) knows its bones, one bit for each: put them together
        const uint32_t bones = Load32(Load32(drawn + 16) + i * 16 + 8) + version * 16 + 8;
        Store32(needed, Load32(needed) | Load32(bones));
        Store32(needed + 4, Load32(needed + 4) | Load32(bones + 4));
    }
    // Leave out those that it can't have at all
    const uint32_t possible = Load32(possibleAt);
    Store32(needed, Load32(needed) & Load32(possible));
    Store32(needed + 4, Load32(needed + 4) & Load32(possible + 4));
    return ctx.r3.u32;
})

namespace
{
    // Whether an area of the level is in a set.
    //   area: where its number is (two bytes): which BSP, and which area in it
    //   set: one bit for each area, 8 words for each BSP
    bool IsInSet(uint32_t area, uint32_t set)
    {
        // The upper 3 bits of the area's number pick the word, the lower 5 the bit
        const uint32_t number = Load8(area + 1), word = Signed8(Load8(area)) * 8 + (number >> 5);
        return (Load32(set + word * 4) >> (number & 31) & 1) != 0;
    }
}

// Whether a piece of scenery is in one of the areas in a set. Only for objects with a certain flag.
//   In:  r3 object {+352 flag 4}; r4 the set, one bit for each area; r5 where to put 1
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823614C8, scenery_is_in_clusters, {
    const uint32_t object = ctx.r3.u32, set = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    if ((Load32(Data(ctx, object) + 352) & 4) == 0)
        return 0;
    // Go through the areas that it is in
    const uint32_t area = frame.Address(0), search = frame.Address(8);
    uint32_t next = Call(ctx, base, object_cluster_reference_iterator_new, search, object);
    for (;;)
    {
        // 255 is no BSP: the end of the list
        Store16(area, next);
        if (Load8(area) == 255)
            return 0;
        if (IsInSet(area, set))
        {
            Store8(out, 1);
            return 1;
        }
        next = Call(ctx, base, datum_list_iterator_next, search);
    }
})

// The same for a sound that the level's maker has placed: every one.
//   In:  r3 object; r4 the set, one bit for each area; r5 where to put 1
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(825779A8, sound_scenery_is_in_clusters, {
    const uint32_t object = ctx.r3.u32, set = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t area = frame.Address(0), search = frame.Address(8);
    Store16(area, Call(ctx, base, object_cluster_reference_iterator_new, search, object));
    const uint32_t table = Load32(search);
    uint32_t next = Load32(search + 4);
    // Go through all areas that it is in, until one is in the set
    while (Load8(area) != 255)
    {
        if (IsInSet(area, set))
        {
            Store8(out, 1);
            return 1;
        }
        // On to the next: each entry has the area at +4, and knows the next one (+8). NONE as an area is the end
        uint32_t number = kNone;
        if (next != kNone)
        {
            const uint32_t areas = Load32(table + 4), entry = Element(areas, next, Load32(areas + 36));
            next = Load32(entry + 8);
            number = Load32(entry + 4);
        }
        Store16(area, number);
    }
    return 0;
})

// Works out where an effect is that belongs to an object: in which area, preferring one that somebody can see now.
//   In:  r3 effect {+32 the area, +36 how it moves, +48 object}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82238ED8, object_location_pick_active_cluster, {
    const uint32_t effect = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Go up to the object that is attached to nothing
    uint32_t object = kNone;
    for (uint32_t at = Load32(effect + 48); at != kNone; at = Load32(Data(ctx, at) + 16))
        object = at;
    const uint32_t data = Data(ctx, object), areaAt = effect + 32;
    if ((Load32(data + 4) >> 8 & 1) == 0)
    {
        // It isn't in the level
        Store32(areaAt, kNone);
        return ctx.r3.u32;
    }
    Copy(effect + 36, data + 120, 12);
    Store16(areaAt, Load16(data + 28));
    Store16(areaAt + 2, Load16(data + 30));
    // Is its main area good enough? Otherwise look at the others that it touches
    if (True(Call(ctx, base, cluster_is_visible, areaAt)))
        return ctx.r3.u32;
    const uint32_t area = frame.Address(0), search = frame.Address(8);
    uint32_t next = Call(ctx, base, object_cluster_reference_iterator_new, search, object);
    for (;;)
    {
        // 255 is no BSP: the end of the list
        Store16(area, next);
        if (Load8(area) == 255)
            return ctx.r3.u32;
        if (True(Call(ctx, base, cluster_is_visible, area)))
        {
            Store16(areaAt, next);
            return ctx.r3.u32;
        }
        next = Call(ctx, base, datum_list_iterator_next, search);
    }
})
