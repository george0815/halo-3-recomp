// Different functions that go through tables: all definitions of a kind, the parts of effects that wait to be used again,
// and places with a certain strength.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_sound.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(821A1B68, tag_iterator_next);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::vectors;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;

    constexpr uint32_t kRealMinusEpsilon = 0x8273A1C4;  // -0.0001
    constexpr uint32_t kRealThousand = 0x820336F0;  // 1000.0

    // a1 * a2 + b1 * b2 + c1 * c2. Only the first product is rounded alone, as in the original
    double Sum(double a1, double a2, double b1, double b2, double c1, double c2)
    {
        return Single(c1 * c2 + Single(b1 * b2 + Single(a1 * a2)));
    }

    // Many lists here have one bit for each number, 32 in each word. This is the address of the word
    uint32_t BitWord(uint32_t bits, uint32_t number)
    {
        return bits + (number >> 5) * 4;
    }
    void SetBit(uint32_t bits, uint32_t number)
    {
        const uint32_t word = BitWord(bits, number);
        Store32(word, Load32(word) | 1u << (number & 31));
    }
    void ClearBit(uint32_t bits, uint32_t number)
    {
        const uint32_t word = BitWord(bits, number);
        Store32(word, Load32(word) & ~(1u << (number & 31)));
    }

    // Adds to one list of bits what is in another one
    void AddBits(uint32_t bits, uint32_t others, uint32_t count)
    {
        // Round up to whole words
        const int32_t words = int32_t(count + 31) >> 5;
        for (int32_t i = 0; i < words; i++)
            Store32(bits + uint32_t(i) * 4, Load32(others + uint32_t(i) * 4) | Load32(bits + uint32_t(i) * 4));
    }
}

// Goes on to the next definition ("tag") of a kind.
//   In:  r3 cursor {+8 this one, +12 next number, +16 kind, or NONE for all}
//   Out: r3 = its handle, NONE at the end
// (name unconfirmed)
H3_REPLACE_INT(821A1B68, tag_iterator_next, {
    const uint32_t cursor = ctx.r3.u32;
    constexpr uint32_t kPlaceBytes = 8, kKindBytes = 16;
    const uint32_t table = Load32(kTagTable), kinds = Load32(table + 4), places = Load32(kTagAddresses);
    const int32_t count = int32_t(Load32(table + 8));
    while (int32_t(Load32(cursor + 12)) < count)
    {
        const uint32_t index = Load32(cursor + 12), place = places + index * kPlaceBytes;
        Store32(cursor + 12, index + 1);
        // This place isn't used
        if (place == 0 || Load16(place + 2) == 0xFFFF || Load16(place) == 0xFFFF)
            continue;
        // Is it of the kind that is wanted? A kind can belong to a more general one ("weapon" is an "item", that is an "object")
        const uint32_t kind = kinds + SignedShort(place) * kKindBytes, wanted = Load32(cursor + 16);
        if (wanted != kNone && wanted != Load32(kind) && wanted != Load32(kind + 4) && wanted != Load32(kind + 8))
            continue;
        // The lower half of a handle is the number, the upper half tells it from others that had this place before
        const uint32_t tag = uint32_t(Load16(place + 2)) << 16 | index;
        Store32(cursor + 8, tag);
        return tag;
    }
    return kNone;
})

// Lets all sounds that have several steps begin anew.
//   Out: r3 = NONE
// (name unconfirmed)
H3_REPLACE_INT(820F9A98, sound_tags_playback_reset, {
    constexpr uint32_t kSound = 0x736E6421;  // "snd!": the kind of tag that sounds have
    constexpr uint32_t kSettingsBytes = 36;
    GuestFrame frame(ctx, base, 64);
    // Look at one sound after another. The cursor is the one of tag_iterator_next
    const uint32_t cursor = frame.Address(0);
    Store32(cursor + 12, 0);
    Store32(cursor + 16, kSound);
    for (uint32_t sound = Call(ctx, base, tag_iterator_next, cursor); sound != kNone; sound = Call(ctx, base, tag_iterator_next, cursor))
    {
        // Which of the settings for sounds with steps does it use? NONE: it has no steps
        const uint32_t which = Signed8(Load8(TagData(sound) + 16)), settings = Load32(Load32(kSoundTags) + 164) + which * kSettingsBytes;
        if (which == kNone || settings == 0)
            continue;
        Store32(settings + 24, kNone);
        Store32(settings + 28, 0);
        Store32(settings + 32, 0);
    }
    return kNone;
})

// Tells where a plane is as seen from an object: moves, turns and scales it back with the object's matrix.
//   In:  r3 matrix {size, forward, left, up, position}; r4 plane {vector, distance}; r5 where to put it
//   Out: r3 = where it was put
// (name unconfirmed)
H3_REPLACE_INT(821ECD58, plane_transform, {
    const uint32_t matrix = ctx.r3.u32, plane = ctx.r4.u32, out = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // Move it back: how far is the object along the plane's vector?
    const double moved = Sum(Real(matrix + 44), Real(plane + 4), Real(matrix + 48), Real(plane + 8), Real(matrix + 40), Real(plane));
    const double distance = Single(Real(plane + 12) - moved);
    StoreFloat(out + 12, distance);
    // Scale it back. Keep the size away from 0
    double size = Real(matrix);
    if (size != Real(kOne))
    {
        if (size < Real(kZero))
            size = size > Real(kRealMinusEpsilon) ? Real(kRealMinusEpsilon) : size;
        else
            size = size > Real(kAlmostNothing) ? size : Real(kAlmostNothing);
        StoreFloat(out + 12, Single(distance / size));
    }
    // Turn it back: how much of the vector goes forward, left, up?
    const Vector vector = ReadVector(plane);
    for (uint32_t i = 0; i < 3; i++)
    {
        const uint32_t side = matrix + 4 + i * 12;
        StoreFloat(out + i * 4, Sum(Real(side + 4), vector.y, Real(side + 8), vector.z, Real(side), vector.x));
    }
    return out;
})

// Puts lists of clusters or the like together: what is in one of them is in the result. One bit for each.
//   In:  r3 {how many bits, the first list, how many bits, the second list, +16 a flag}; r4 where to take from {+4 and +40 for the first list,
//          the latter only with the flag, +88 for the second}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82220088, bit_masks_merge, {
    const uint32_t lists = ctx.r3.u32, source = ctx.r4.u32;
    // Each list only if there is one. The first can take from two others
    if (Load32(lists + 4) != 0)
    {
        AddBits(Load32(lists + 4), Load32(source + 4), Load32(lists));
        if (Load8(lists + 16) != 0)
            AddBits(Load32(lists + 4), Load32(source + 40), Load32(lists));
    }
    if (Load32(lists + 12) != 0)
        AddBits(Load32(lists + 12), Load32(source + 88), Load32(lists + 8));
    return lists;
})

// Says that a part of a cache is used one time less. When nobody uses it any more, its place may be used for something else.
//   In:  r3 cache {.. {+0 table of parts {+3 state, +4 how many use it}, +28 and +36 lists of parts, one bit each}}; r4 number
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822ACD30, pooled_entry_release, {
    const uint32_t cache = ctx.r3.u32, number = ctx.r4.u32;
    constexpr uint32_t kPartBytes = 20, kUnused = 3;  // the state "there, but nobody uses it"
    const uint32_t lists = Load32(cache), index = number & 0xFFFF, part = Element(Load32(lists), index, kPartBytes);
    Store16(part + 4, Load16(part + 4) - 1);
    // Others still use it
    if (Short(part + 4) > 0)
        return cache;
    const uint32_t state = Load8(part + 3);
    Store8(part + 3, kUnused);
    // Take it out of one list, or put it into another
    if (state > kUnused)
        ClearBit(Load32(lists + 36), index);
    else if (state < kUnused)
        SetBit(Load32(lists + 28), index);
    return cache;
})

// Lets go of a part of a cache at once, whoever may still use it.
//   In:  r3 cache {+8 table of parts {+2 flags, +4 what it holds on to}, +28 and +44 lists of parts, one bit each, +68 the other table}; r4
//          number
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822AEB40, pooled_reference_drop, {
    const uint32_t cache = ctx.r3.u32, number = ctx.r4.u32;
    constexpr uint32_t kPartBytes = 8, kHeldBytes = 20, kOwnerBytes = 24, kHolds = 0x40;
    const uint32_t index = number & 0xFFFF, part = Element(Load32(cache + 8), index, kPartBytes);
    if ((Load8(part + 2) & kHolds) != 0)
    {
        // It holds on to something in another table: nobody uses that any more
        Store8(part + 2, Load8(part + 2) & ~kHolds);
        const uint32_t tables = Load32(Load32(cache + 68)), held = Load32(part + 4);
        const uint32_t entry = Element(Load32(tables), held, kHeldBytes);
        const int32_t uses = Short(entry + 6);
        Store16(entry + 6, 0);
        // Tell the owner, too
        if ((Load8(entry + 2) & 1) != 0 && uses >= 2)
        {
            const uint32_t flags = Element(Load32(Load32(tables + 12) + 112), held, kOwnerBytes) + 2;
            Store16(flags, Load16(flags) & ~2u);
        }
    }
    // And take it out of both lists
    ClearBit(Load32(cache + 28), index);
    ClearBit(Load32(cache + 44), index);
    return cache;
})

// Whether a machine (a door) is on the border of a cluster that is in a list: what stands in a doorway is in both rooms.
//   In:  r3 object {+562 first portal, +564 how many, +566 part of the level}; r4 list of clusters, one bit each, 32 bytes for each part of
//          the level; r5 where to put a 1 when it is so
//   Out: r3 = 1, or 0 when the object isn't in any portal
// (named after its place in the game's table of what objects of each type do)
H3_REPLACE_INT(82348ED0, machine_is_in_clusters, {
    const uint32_t object = ctx.r3.u32, clusters = ctx.r4.u32, isInside = ctx.r5.u32;
    constexpr uint32_t kPartBytes = 108, kPortalBytes = 40, kSetBytes = 36, kLoadedBytes = 44, kDoorsBytes = 24;
    const uint32_t data = Data(ctx, object), first = SignedShort(data + 562), count = SignedShort(data + 564), part = SignedShort(data + 566);
    if (int32_t(count) <= 0)
        return 0;
    // All portals of that part of the level
    const uint32_t level = Load32(kScenario), portals = Load32(TagData(Load32(Load32(level + 24) + part * kPartBytes + 12)) + 112);
    // For each set of parts that are loaded together, the level knows which portals belong to the doors
    const uint32_t loaded = Load32(level + 64) + Load32(Load32(level + 88) + Load32(kZoneSet) * kSetBytes + 4) * kLoadedBytes;
    const uint32_t doors = Load32(Load32(loaded + 36) + part * kDoorsBytes + 16);
    for (uint32_t i = first; int32_t(i) < int32_t(first + count); i++)
    {
        // The number has 10 bits, the highest one is its sign
        const int32_t index = int32_t(Load16(doors + i * 2) << 22) >> 22;
        // A portal has a cluster on both sides
        const uint32_t portal = portals + uint32_t(index) * kPortalBytes;
        for (uint32_t side = 0; side < 2; side++)
        {
            const uint32_t cluster = SignedShort(portal + side * 2);
            const uint32_t word = Load32(clusters + part * 32 + uint32_t(int32_t(cluster) >> 5) * 4);
            if ((word >> (cluster & 31) & 1) == 0)
                continue;
            Store8(isInside, 1);
            return 1;
        }
    }
    return 1;
})

// Sets all six places that an object remembers of where it was: when it is put somewhere else, for example.
//   In:  r3 object {+716 the places}; r4 point
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82329B30, object_history_points_set, {
    const uint32_t object = ctx.r3.u32, point = ctx.r4.u32;
    constexpr uint32_t kPlaces = 6;
    const uint32_t places = Data(ctx, object) + 716;
    for (uint32_t i = 0; i < kPlaces; i++)
        Copy(places + i * 12, point, 12);
    return object;
})

// Gives how strongly certain places act on a point: 1 when near, fading to 0. Those of several places are added up.
//   In:  r3 table {+416 how many groups, +420 places {position, +12 group}, +2980 how many, +2984 which group counts, +2992 and +2996 where
//          fading begins and ends}; r4 point; r5 where to put the nearest place; r6 where to put how strong, 0 to 1
//   Out: r3 = 1 when it is more than 0, else 0
// (name unconfirmed)
H3_REPLACE_INT(8233E310, positions_weight_at_point, {
    const uint32_t table = ctx.r3.u32, point = ctx.r4.u32, nearestPlace = ctx.r5.u32, strength = ctx.r6.u32;
    constexpr uint32_t kPlaceBytes = 20;
    ppc::FlushModeOff flushModeOff(ctx);
    // Which group of places counts now? There may be none
    const uint32_t group = Load32(table + 2984);
    if (int32_t(group) < 0 || int32_t(group) >= int32_t(Load32(table + 416)))
        return 0;
    double nearest = Real(kRealThousand), sum = Real(kZero);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(table + 2980)); i++)
    {
        const uint32_t place = table + 420 + i * kPlaceBytes;
        if (Load32(place + 12) != Load32(table + 2984))
            continue;
        // By Pythagoras
        const double dx = Single(Real(point) - Real(place)), dy = Single(Real(point + 4) - Real(place + 4)),
                     dz = Single(Real(point + 8) - Real(place + 8));
        const double distance = Single(std::sqrt(Sum(dz, dz, dx, dx, dy, dy)));
        // Too far
        if (!(distance < Real(table + 2996)))
            continue;
        if (distance < nearest)
        {
            nearest = distance;
            Copy(nearestPlace, place, 12);
        }
        // 1 up to where fading begins, then less and less
        const double from = Real(table + 2992), width = Single(Real(table + 2996) - from);
        const double part = width > Real(kZero) ? ClampToUnit(Single(Real(kOne) - Single(Single(distance - from) / width))) : Real(kOne);
        sum = Single(part + sum);
    }
    sum = ClampToUnit(sum);
    StoreFloat(strength, sum);
    return sum > Real(kZero);
})
