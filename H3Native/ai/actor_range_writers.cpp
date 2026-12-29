// Functions of the AI that look for what is near, sort, and remember.
//
// Actors are the AI's soldiers (2700 bytes each), prop references what an actor knows about somebody (60 bytes), clumps
// groups of actors who fight together (264 bytes).
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_ai.h"
#include "types/variables_objects.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;

    constexpr uint32_t kRealMinusOne = 0x82032938;  // -1.0
    constexpr uint32_t kRealThousandth = 0x8203AA78;  // 0.001
    constexpr uint32_t kVectorUp = 0x8203AAE4;  // (0, 0, 1): up
    constexpr uint32_t kGroupKeys = 0x820231A8;  // 35 numbers, one for each group
    constexpr uint32_t kGroupRows = 0x82023238;  // for each group a line of ten numbers of entries
    constexpr uint32_t kGroupEntries = 0x820239E0;  // the table of the 60 postures, 20 bytes for each

    constexpr uint32_t kReferenceBytes = 60, kClumpBytes = 264;

    // a1 * a2 + b1 * b2 + c1 * c2. Only the first product is rounded alone, as in the original
    double Sum(double a1, double a2, double b1, double b2)
    {
        return Single(b1 * b2 + Single(a1 * a2));
    }
    double Sum(double a1, double a2, double b1, double b2, double c1, double c2)
    {
        return Single(c1 * c2 + Sum(a1, a2, b1, b2));
    }
}

// Finds all objects an actor knows of that are near a point; 16 at most.
//   In:  r3 actor {+100 the first thing it knows about {+2 kind, +16 object, +36 the next one}}; r4 point; r6 where to put them; f1 how near
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(82505670, prop_references_in_range, {
    const uint32_t actorId = ctx.r3.u32, point = ctx.r4.u32, found = ctx.r6.u32;
    constexpr uint32_t kMost = 16, kIsObject = 1;
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t howMany = 0;
    for (uint32_t link = Load32(Actor(ctx, actorId) + 100); link != kNone && howMany < kMost;)
    {
        const uint32_t reference = TlsElement(ctx, tls::kPropReferences, link, kReferenceBytes);
        link = Load32(reference + 36);
        if (Load8(reference + 2) != kIsObject)
            continue;
        // An object has a size, too: its radius counts {+32 position, +44 radius}
        const uint32_t object = Load32(reference + 16), data = Data(ctx, object);
        const double near = Single(Real(data + 44) + ctx.f1.f64);
        // By Pythagoras. Compare the squares: that saves a square root
        const double dx = Single(Real(data + 32) - Real(point)), dy = Single(Real(data + 36) - Real(point + 4)),
                     dz = Single(Real(data + 40) - Real(point + 8));
        // The original leaves the position on the stack; so do we
        Copy(ctx.r1.u32 - 16, data + 32, 12);
        if (Sum(dz, dz, dx, dx, dy, dy) > Single(near * near))
            continue;
        Store32(found + howMany * 4, object);
        howMany++;
    }
    return howMany;
})

// Lets an actor remember a wish or an order for a while; five at most.
//   In:  r3 actor {+776 five places {which one, +4 for how many ticks, +6 how important}, +816 one bit for each kind}; r4 which one; r5 for
//          how many ticks; r6 how important
//   Out: r3 = 1 when it was noted, else 0
// (name unconfirmed)
H3_REPLACE_INT(820B4F70, actor_key_slot_set, {
    const uint32_t actorId = ctx.r3.u32, order = ctx.r4.u32, ticks = ctx.r5.u32;
    constexpr uint32_t kPlaces = 5, kPlaceBytes = 8;
    const uint32_t actor = Actor(ctx, actorId);
    int32_t importance = int16_t(ctx.r6.u32), least = importance;
    uint32_t chosen = 0;
    for (uint32_t i = 0; i < kPlaces; i++)
    {
        const uint32_t place = actor + 776 + i * kPlaceBytes, known = Load32(place);
        if (known == kNone)
        {
            chosen = place;
            break;
        }
        // It is known already: only write over it if it lasts longer now. It never gets less important
        if (known == order)
        {
            chosen = int16_t(ticks) > Short(place + 4) ? place : 0;
            importance = std::max(importance, Short(place + 6));
            break;
        }
        // When all are used, the least important one has to go, if it is less important than the new one
        if (Short(place + 6) < least)
        {
            least = Short(place + 6);
            chosen = place;
        }
    }
    if (chosen == 0)
        return 0;
    // The new one takes the place. One look at the bits tells which ones there are
    if (Load32(chosen) != kNone)
        Store32(actor + 816, Load32(actor + 816) & ~ShiftBit(Load32(chosen)));
    Store32(chosen, order);
    Store16(chosen + 4, ticks);
    Store16(chosen + 6, importance);
    Store32(actor + 816, Load32(actor + 816) | ShiftBit(order));
    return 1;
})

// Works out the middle of a clump of actors.
//   In:  r3 clump {+4 middle, +16 how many, +32 first actor {+112 the next one, +856 position}}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(825545D8, clump_member_position_average, {
    const uint32_t clumpId = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t clump = TlsElement(ctx, tls::kClumps, clumpId, kClumpBytes), middle = clump + 4, stack = ctx.r1.u32 - 16;
    Copy(middle, kZeroVector, 12);
    Store16(clump + 16, 0);
    // Add up where they all are. The original leaves the last position on the stack, and then how many there are; so do we
    for (uint32_t link = Load32(clump + 32); link != kNone;)
    {
        const uint32_t actor = Actor(ctx, link);
        link = Load32(actor + 112);
        Copy(stack, actor + 856, 12);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(middle + i, Single(Real(middle + i) + Real(actor + 856 + i)));
        Store16(clump + 16, Load16(clump + 16) + 1);
    }
    const int32_t howMany = Short(clump + 16);
    if (howMany <= 0)
        return clumpId;
    Store64(stack, uint64_t(int64_t(howMany)));
    // And divide by how many
    const double part = Single(Real(kOne) / double(howMany));
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(middle + i, Single(Real(middle + i) * part));
    return clumpId;
})

// Puts the first element of a "heap" where it belongs. That is a list in which the smallest is always first, and which can be
// kept that way with little work: the search for ways uses it to always go on at the most promising place.
//   In:  r3 heap {+88 how far, 56 bytes each, +3632 how many, +3634 the order: numbers of 16 bits}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82575D28, heap_sift_down, {
    const uint32_t heap = ctx.r3.u32, number = ctx.r4.u32;
    constexpr uint32_t kEntryBytes = 56;
    ppc::FlushModeOff flushModeOff(ctx);
    // The original leaves this on the stack; so do we
    Store16(ctx.r1.u32 + 30, number);
    const auto Place = [&](int32_t at) { return heap + 3634 + uint32_t(at) * 2; };
    const auto HowFar = [&](int32_t at) { return Real(heap + SignedShort(Place(at)) * kEntryBytes + 88); };
    const int32_t howMany = Short(heap + 3632);
    int32_t at = 0;
    while (howMany > 0)
    {
        // Each element has two below it, at twice its place plus 1 and 2. Which of the three is the smallest?
        const int32_t left = int16_t(at * 2 + 1), right = int16_t(at * 2 + 2);
        int32_t smallest = at;
        if (left < howMany && HowFar(at) > HowFar(left))
            smallest = left;
        if (right < howMany && HowFar(smallest) > HowFar(right))
            smallest = right;
        if (smallest == at)
            break;
        // Change places with that one, and go on there
        const uint32_t other = Load16(Place(smallest));
        Store16(Place(smallest), Load16(Place(at)));
        Store16(Place(at), other);
        at = smallest;
    }
    return heap;
})

// Prepares a step of a search for a way: which way to go, and how far at most.
//   In:  r3 search {+2896 the steps, 236 bytes each {+112, +116, +128 an object, +136 how far, +140 how far at most, +168 the direction of the
//          ground, +180 how it moves, +192, +196 its material}}; r4 what is in the way {+0 is there something, +4 how far to keep away, +8 material,
//          +12 how it moves, +24 direction, +40 object, +48, +52}; r5 which step
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(825799C0, firing_record_reset, {
    const uint32_t search = ctx.r3.u32, hit = ctx.r4.u32, which = ctx.r5.u32;
    constexpr uint32_t kStepBytes = 236;
    ppc::FlushModeOff flushModeOff(ctx);
    // Nothing in the way: up, and nowhere
    const uint32_t step = search + 2896 + which * kStepBytes;
    Copy(step + 168, kVectorUp, 12);
    Copy(step + 180, kZeroVector, 12);
    Store16(step + 196, Load16(kUsualMaterial));
    StoreFloat(step + 136, Real(kZero));
    if (Load8(hit) == 0)
        return search;
    // Stop before what is in the way, but go a millimeter at least
    const double most = Real(step + 140), least = Real(kRealThousandth), before = Single(most - Real(hit + 4)), far = before > least ? before : least;
    StoreFloat(step + 136, far < most ? far : most);
    // What the rest says: which object, where, in which direction, and how that moves
    Store16(step + 196, Load16(hit + 8));
    Copy(step + 168, hit + 24, 12);
    Store32(step + 192, kNone);
    Store8(step + 112, Load8(hit + 48));
    Copy(step + 116, hit + 52, 12);
    Store32(step + 128, Load32(hit + 40));
    Copy(step + 180, hit + 12, 12);
    return search;
})

// Finds in which group of behaviors a behavior is, and where in it.
//   In:  r3 behavior; r4 where to put the group, or 0; r5 where to put the place, or 0 (2 bytes each)
//   Out: r3 = 1 or 0; the place is NONE for the group itself
// (name unconfirmed)
H3_REPLACE_INT(82518B90, group_key_find, {
    const uint32_t behavior = ctx.r3.u32, groupAt = ctx.r4.u32, placeAt = ctx.r5.u32;
    constexpr uint32_t kGroups = 35, kRowBytes = 40, kEntryBytes = 20;
    const auto Tell = [&](uint32_t group, uint32_t place) {
        if (groupAt != 0)
            Store16(groupAt, group);
        if (placeAt != 0)
            Store16(placeAt, place);
        return 1;
    };
    for (uint32_t group = 0; group < kGroups; group++)
    {
        // Is it the group itself?
        if (Load32(kGroupKeys + group * 4) == behavior)
            return Tell(group, kNone);
        // Or one in it? Its row has the numbers of the entries
        const int32_t count = Short(kBehaviorChildCounts + group * 2);
        for (uint32_t i = 0; int32_t(i) < count; i++)
        {
            const uint32_t entry = Load32(kGroupRows + group * kRowBytes + i * 4);
            if (Load32(kGroupEntries + entry * kEntryBytes + 4) == behavior)
                return Tell(group, i);
        }
    }
    return 0;
})

// Two walk straight on, seen from above: how near will the first come to the line of the second?
//   In:  r3 and r4 the first: point and direction; r5 and r6 the second; r7 where to put whether they meet ahead (1 byte); r8 and r9 how far
//          each has to go to there
//   Out: f1 = how far they are from each other there
// (name unconfirmed)
H3_REPLACE_FLOAT(825189B8, segment_closest_approach, {
    const uint32_t first = ctx.r3.u32, firstWay = ctx.r4.u32, second = ctx.r5.u32, secondWay = ctx.r6.u32, isAhead = ctx.r7.u32,
                   firstGoes = ctx.r8.u32, secondGoes = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double x = Real(first), y = Real(first + 4), wayX = Real(firstWay), wayY = Real(firstWay + 4);
    const double otherX = Real(second), otherY = Real(second + 4), otherWayX = Real(secondWay), otherWayY = Real(secondWay + 4);
    const double zero = Real(kZero), betweenX = Single(otherX - x), betweenY = Single(otherY - y);
    // Unless something better is found: they meet right at the beginning
    Store8(isAhead, 1);
    StoreFloat(firstGoes, zero);
    StoreFloat(secondGoes, zero);
    // How far are the lines apart, and how much do the directions differ? 0: both go the same way, or against each other
    const double apart = Sum(betweenX, -wayY, betweenY, wayX), differ = Sum(otherWayY, wayX, otherWayX, -wayY);
    if (std::fabs(differ) > Real(kAlmostNothing))
    {
        // The lines meet somewhere. Where, on the second? Not behind its beginning
        double far = Single(apart * Single(Real(kRealMinusOne) / differ));
        far = far > zero ? far : zero;
        StoreFloat(secondGoes, far);
        const double meetX = Single(otherWayX * far + otherX), meetY = Single(otherWayY * far + otherY);
        // And on the first, where is it nearest to that place?
        far = Sum(wayX, Single(meetX - x), wayY, Single(meetY - y));
        Store8(isAhead, far < zero ? 0 : 1);
        far = far > zero ? far : zero;
        StoreFloat(firstGoes, far);
        // From there to there: by Pythagoras
        const double dx = Single(meetX - Single(wayX * far + x)), dy = Single(meetY - Single(wayY * far + y));
        return Single(std::sqrt(Sum(dx, dx, dy, dy)));
    }
    // Side by side. Do both go the same way, and is the other one ahead?
    const bool goSameWay = Sum(otherWayY, wayY, otherWayX, wayX) > zero, otherIsAhead = Sum(wayY, betweenY, wayX, betweenX) > zero;
    Store8(isAhead, otherIsAhead);
    // Neither: they are as near as they'll ever be
    if (!goSameWay && !otherIsAhead)
        return Single(std::sqrt(Sum(betweenY, betweenY, betweenX, betweenX)));
    return std::fabs(apart);
})
