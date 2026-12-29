// Consoles that wait to join a session, places at which an actor looks for somebody, and glass that hangs together.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820B4838, record_object_is_creature);
H3_GAME_FUNCTION(820C5078, firing_position_get);
H3_GAME_FUNCTION(8222CD88, breakable_surface_break);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(823D16C8, party_status_get_text_index);
H3_GAME_FUNCTION(823EE8A8, view_add_message);
H3_GAME_FUNCTION(823FE418, system_session_get_id);
H3_GAME_FUNCTION(824079E8, join_queue_check_all);
H3_GAME_FUNCTION(8253B518, target_place_was_searched);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;

    // ---- consoles that wait to join ----

    // {.., +472 whom they want to join, +476 how many wait, +480, .., +488 the list}
    constexpr uint32_t kJoining = 0x8280A6B8, kJoinTarget = kJoining + 472, kJoinCount = kJoining + 476, kJoinList = kJoining + 488;
    constexpr uint32_t kMostWaiting = 32, kWaitingSize = 2208;  // {the address, +24 the wish, .., +2192 since when, +2196, +2200 how badly it fits}

    // Tells a console that it can't join, and why
    void RefuseToJoin(PPCContext& ctx, uint8_t* base, uint32_t session, uint32_t address, uint32_t reason, uint32_t message)
    {
        constexpr uint32_t kSessionNumber = 0x682F0, kKind = 11, kSize = 12;
        for (uint32_t i = 0; i < 16; i += 4)
            Store32(message + i, 0);
        Call(ctx, base, system_session_get_id, Load32(session + kSessionNumber), message);
        const uint32_t view = Load32(session + 4);
        Store32(message + 8, reason);
        Call(ctx, base, view_add_message, view, address, kKind, kSize, message);
    }

    // Has the session this console already, or does it wait?
    bool IsKnown(PPCContext& ctx, uint8_t* base, uint32_t members, uint32_t wish, uint32_t count)
    {
        constexpr uint32_t kMemberSize = 280, kNumber = 288;
        for (uint32_t member = Call(ctx, base, bit_vector16_first_set, members); member != kNone; member = Call(ctx, base,
            bit_vector16_next_set, members, member)) if (Load64(wish) == Load64(members + member * kMemberSize + kNumber)) return true;
        for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
            if (Load64(wish) == Load64(kJoinList + i * kWaitingSize + 24))
                return true;
        return false;
    }

    // ---- glass ----

    struct Glass
    {
        uint32_t map, placed, pane, shape, held, point, eighth;
        uint32_t done;  // one bit for each surface that was looked at
    };

    // The bit of a surface in a list of bits: which word, and the bit in it
    uint32_t Word(uint32_t bits, uint32_t surface) { return bits + uint32_t(int32_t(surface) >> 5) * 4; }
    bool HasBit(uint32_t bits, uint32_t surface) { return (Load32(Word(bits, surface)) & ShiftBit(surface & 31)) != 0; }
    void SetBit(uint32_t bits, uint32_t surface) { Store32(Word(bits, surface), Load32(Word(bits, surface)) | ShiftBit(surface & 31)); }

    // Breaks one surface, and then goes around its edges to the next ones
    void BreakFrom(PPCContext& ctx, uint8_t* base, const Glass& glass, uint32_t surface)
    {
        // {.., +2 (2 bytes) its first edge, .., +6 (2 bytes) which one of the pane, +8 (2 bytes) which pane, ..}
        const auto Surface = [&](uint32_t which) { return Load32(glass.shape + 64) + which * 12; };
        const uint32_t entry = Surface(surface);
        uint32_t edgeNumber = Load16(entry + 2);
        const bool stays = HasBit(glass.held, surface);
        SetBit(glass.done, surface);
        if (!stays)
            Call(ctx, base, breakable_surface_break, glass.map, glass.placed, glass.pane, SignedShort(entry + 6), surface, glass.point,
                glass.eighth, 0u);
        do
        {
            // An edge {.., +4 and +6 the next edge on each side, +8 and +10 the surface on each side} (2 bytes each)
            const uint32_t edge = Load32(glass.shape + 76) + edgeNumber * 12;
            const uint32_t side = SignedShort(edge + 10) == surface ? 1 : 0;
            const uint32_t next = SignedShort(edge + 10 - side * 2);
            if (!HasBit(glass.done, next))
            {
                SetBit(glass.done, next);
                if (SignedShort(Surface(next) + 8) == glass.pane)
                    BreakFrom(ctx, base, glass, next);
            }
            edgeNumber = Load16(edge + 4 + side * 2);
        } while (edgeNumber != Load16(entry + 2));
    }
}

// A console wants to join: puts its wish into the list of those who wait, or tells it at once why it can't. When the list is full, the
// least fitting one is sent away.
//   In:  r3 session: the session that it wants to join {.., +4 for messages, .., +20 which kind, .., +32 its members}
//        r4 address: the network address of the console
//        r5 the wish, 2168 bytes; it begins with a number that no other wish has
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(82407670, join_queue_add, {
    enum { kNobody = 0, kGroup = 1, kLobby = 2, kMatch = 3, kNotNow = 4 };                             // whom they can join
    enum { kIsNotOpen = 6, kIsAnother = 18, kIsFull = 24 };                                              // why it doesn't work
    enum { kGroupSession = 1, kMatchSession = 2 };                                                       // the kinds of sessions
    constexpr uint32_t kClockIsHeld = 0x828C447C, kHeldTime = 0x828C4480, kWishSize = 2168;
    const uint32_t session = ctx.r3.u32, address = ctx.r4.u32, wish = ctx.r5.u32, members = session + 32;
    GuestFrame frame(ctx, base, 176 - 80);
    const uint32_t message = frame.Address(0), count = Load32(kJoinCount);
    uint32_t reason = Call(ctx, base, party_status_get_text_index, session);
    if (reason == 0)
        switch (Load32(kJoinTarget))
        {
        case kNobody: reason = kIsNotOpen; break;
        case kGroup: reason = Load32(session + 20) == kGroupSession ? 0 : kIsAnother; break;
        case kLobby:
        case kMatch: reason = Load32(session + 20) == kMatchSession ? 0 : kIsAnother; break;
        case kNotNow: reason = kIsAnother; break;
        default: break;
        }
    if (reason != 0)
    {
        RefuseToJoin(ctx, base, session, address, reason, message);
        return ctx.r3.u32;
    }
    if (IsKnown(ctx, base, members, wish, count))
        return ctx.r3.u32;

    // A new entry at the end: the address, the wish, and since when it waits
    const uint32_t entry = kJoinList + count * kWaitingSize;
    Call(ctx, base, memory_fill, entry, 0u, kWaitingSize);
    Copy(entry, address, 20);
    Call(ctx, base, memory_copy, entry + 24, wish, kWishSize);
    const uint32_t now = Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds);
    Store32(entry + 2192, now);
    Store32(entry + 2196, kNone);
    const uint32_t countNow = Load32(kJoinCount) + 1;
    Store32(kJoinCount, countNow);
    Store32(kJoining + 480, kNone);
    if (countNow != kMostWaiting)
        return ctx.r3.u32;

    // The list is full: the one that fits worst has to go. If there are several, the one that waits the longest
    if (Load32(kJoinTarget) != kGroup)
        Call(ctx, base, join_queue_check_all, members);
    uint32_t worst = 0, since = kNone, badness = kNone;
    for (uint32_t i = 0; i < kMostWaiting; ++i)
    {
        const uint32_t its = kJoinList + i * kWaitingSize, itsBadness = Load32(its + 2200);
        if (int32_t(itsBadness) > int32_t(badness) || (itsBadness == badness && since > Load32(its + 2192)))
        {
            worst = its;
            badness = itsBadness;
            since = Load32(its + 2192);
        }
    }
    RefuseToJoin(ctx, base, session, worst, kIsFull, message);
    Call(ctx, base, memory_copy, worst, kJoinList + (Load32(kJoinCount) - 1) * kWaitingSize, kWaitingSize);
    Store32(kJoinCount, Load32(kJoinCount) - 1);
    return ctx.r3.u32;
})

// One of the rules by which an actor rates the places to which it could go: for looking for somebody who has hidden. Places that were
// searched already, or that lie in the wrong direction, are left out; near ones get more points.
//   In:  r3 actor
//        r4 wish: what kind of place is looked for {.., +4 (byte) and +8 who is looked for, .., +17 (byte) distances don't count so
//          much, .., +20 (byte) places are only marked and not left out, +24 the farthest, .., +85 and +86 (bytes) which directions
//          count, .., +1816 (byte) all rules count, .., +1900 (byte) and +1904 the direction}
//        r5 count: (16 bits) how many places
//        r6 the places, 136 bytes each {.., +4 which one, +6 (2 bytes) its area, .., +24 how far, .., +40 a distance, .., +52 a
//          direction, +64 another one, +76 (byte) it still counts, +77 (byte) something speaks against it, .., +88 points}
//   Out: r3 as it was
H3_REPLACE_INT(8255F288, firing_positions_search_score, {
    constexpr uint32_t kUsualPoints = 0x82024264, kMostPoints = 0x82022BBC, kPerCosine = 0x820588AC, kNoPlace = 0x8272D278;
    constexpr uint32_t kNear = 0x82032900, kNearForGiant = 0x82033B90, kPlaceSize = 136, kKnownSize = 60;
    const uint32_t actor = ctx.r3.u32, wish = ctx.r4.u32, places = ctx.r6.u32;
    const int32_t count = int16_t(ctx.r5.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192 - 80);
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf);
    const uint32_t direction = wish + 1904;
    // How much of the wished direction is in the one at an address. The order of adding differs
    const auto Along = [&](uint32_t at, uint32_t first, uint32_t second, uint32_t third) {
        const auto Part = [&](uint32_t i, double added) { return Single(std::fma(Real(at + i), Real(direction + i), added)); };
        return Part(third, Part(second, Single(Real(at + first) * Real(direction + first))));
    };
    bool looksAtWay = false, looksAtView = false;
    if (Load8(wish + 1900) != 0)
    {
        const double y = Single(Real(direction + 4) * Real(direction + 4)), x = Real(direction), z = Real(direction + 8);
        if (Single(std::fma(z, z, Single(std::fma(x, x, y)))) > zero)
        {
            looksAtView = Load8(wish + 86) != 0;
            looksAtWay = Load8(wish + 85) != 0;
        }
    }
    const uint32_t target = Load8(wish + 4) != 0 ? Load32(wish + 8) : kNone;

    // The answer for the last place counts for all with the same area and number
    int32_t lastArea = -1, lastNumber = -1;
    bool wasSearched = false;
    const auto WasSearched = [&](uint32_t place) {
        constexpr uint32_t kIsMade = 0x8000;  // it was worked out during the game
        const uint32_t area = Load16(place + 6), which = Load32(place + 4);
        if ((area & kIsMade) != 0 || which == Load32(kNoPlace))
            return true;
        const uint32_t position = Call(ctx, base, firing_position_get, which);
        const uint32_t number = position != 0 ? Load16(position + 20) : kNone;
        if (int16_t(area) != lastArea || int16_t(number) != lastNumber)
        {
            const uint32_t prop = Load32(TlsElement(ctx, kProps, target, kKnownSize) + 12);
            wasSearched = True(Call(ctx, base, target_place_was_searched, prop, area, number));
            lastArea = int16_t(area);
            lastNumber = int16_t(number);
        }
        return wasSearched;
    };

    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t place = places + uint32_t(i) * kPlaceSize, points = place + 88;
        // Something speaks against it. Gives whether it is left out
        const auto Mark = [&] {
            Store8(place + 77, 1);
            if (Load8(wish + 20) != 0)
                return false;
            Store8(place + 76, 0);
            return true;
        };
        if (target != kNone && WasSearched(place) && Mark())
            continue;
        if (Load8(place + 76) == 0)
            continue;
        // All points up to half of the farthest distance, then fewer and fewer
        const double most = Load8(wish + 17) != 0 ? one : Real(kUsualPoints), farthest = Real(wish + 24), distance = Real(place + 24);
        const double middle = Single(farthest * half);
        double worth = most;
        if (!(distance < middle))
            worth = distance < farthest ? Single(Single(Single(one / middle) * Single(farthest - distance)) * most) : zero;
        const double sum = Single(worth + Real(points));
        StoreFloat(points, sum);
        if (Load8(wish + 1816) == 0)
            continue;

        // How far it is from where the wanted one was seen last
        const bool isGiant = True(Call(ctx, base, record_object_is_creature, Actor(ctx, actor)));
        // The nearer, the more points; what is too far away is left out
        const double near = Real(isGiant ? kNearForGiant : kNear), away = Real(place + 40);
        if (away < near)
            StoreFloat(points, Single(std::fma(Single(Single(near - away) / near), Real(kUsualPoints), sum)));
        else if (Load8(wish + 17) == 0 && Mark())
            continue;
        // Points for a place that lies in the wished direction
        const auto Worth = [&](double along) {
            const double share = Single(along * Real(kPerCosine));
            return share < zero ? zero : share;
        };
        if (looksAtWay)
        {
            const double along = Along(place + 52, 0, 8, 4);
            if (along < zero && Mark())
                continue;
            const double more = along < zero ? zero : Single(Worth(along) * Real(kMostPoints));
            StoreFloat(points, Single(more + Real(points)));
        }
        if (looksAtView)
        {
            const double along = Along(place + 64, 4, 8, 0);
            if (along < zero)
                Mark();
            else
                StoreFloat(points, Single(std::fma(Worth(along), Real(kMostPoints), Real(points))));
        }
    }
    return ctx.r3.u32;
})

// Breaks a surface of glass and all others of the same pane that hang together with it, except for those that still have a hold.
//   In:  r3 map: the part of the level
//        r4 placed: which thing in it, or kNone
//        r5 pane: which pane
//        r6 surface: where to begin
//        r7 shape: {.., +60 how many surfaces, +64 the surfaces, 12 bytes each, .., +76 the edges, 12 bytes each}
//        r8 held: one bit for each surface that stays
//        r9 point: where it was hit; is handed on
//        r10 eighth: is handed on
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(8222AA38, glass_break_connected, {
    constexpr uint32_t kDone = 20576 - 80;
    GuestFrame frame(ctx, base, 24784 - 80);
    const uint32_t shape = ctx.r7.u32;
    const Glass glass = {ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, shape, ctx.r8.u32, ctx.r9.u32, ctx.r10.u32, frame.Address(kDone)};
    const uint32_t surface = Signed16(ctx.r6.u32);
    // One bit for each surface: which were looked at already. None yet
    Call(ctx, base, memory_fill, glass.done, 0u, uint32_t(int32_t(Load32(shape + 60) + 31) >> 5) * 4);
    BreakFrom(ctx, base, glass, surface);
    return ctx.r3.u32;
})
