// Different small functions that look something up in a table or change an entry of it. Among them: agreements between two
// sides, shaking controllers, and holding back the players' controls from a script.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"

#include <algorithm>
#include <cstdint>
#include <initializer_list>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    namespace simulation = h3::native::simulation;  // how this console works together with others
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kRealSixty = 0x82035AD0;  // 60.0
}

// Finds an animation for one object playing on another (such as jumping onto a vehicle) by three words and a number.
//   In:  r3 where to put its handle, or NONE; r4 table {+40 how many, +44 lists, 24 bytes each {+4 first word, +10 and +11 255, +12 how many,
//          +16 animations, 20 bytes each {+4 second word, +8 third word, +12 number, +14 and +15 255, +16 handle}}}; r5 first word; r8 second and r9
//          third word; on the stack: the number
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82120A90, keyed_pair_find, {
    const uint32_t out = ctx.r3.u32, table = ctx.r4.u32, firstWord = ctx.r5.u32, secondWord = ctx.r8.u32, thirdWord = ctx.r9.u32;
    constexpr uint32_t kListBytes = 24, kAnimationBytes = 20, kAny = 0xFFFF;
    const uint32_t number = Load8(ctx.r1.u32 + 95);
    // The original leaves this on the stack; so do we
    Store32(ctx.r1.u32 - 48, kNone);
    for (int32_t i = 0; i < int32_t(Load32(table + 40)); i++)
    {
        // The first word leads to a list. What the 255 at +10 and +11 stands for isn't known (perhaps "for all"); others don't count
        const uint32_t list = Load32(table + 44) + uint32_t(i) * kListBytes;
        if (Load32(list + 4) != firstWord || Load16(list + 10) != kAny)
            continue;
        for (int32_t j = 0; j < int32_t(Load32(list + 12)); j++)
        {
            // In it the other two words and the number have to fit
            const uint32_t animation = Load32(list + 16) + uint32_t(j) * kAnimationBytes;
            if (Load32(animation + 4) != secondWord || Load32(animation + 8) != thirdWord || Load16(animation + 14) != kAny
                || Load8(animation + 12) != number)
                continue;
            // Read both halves first; the caller's place could be in the table
            const uint32_t graph = Load16(animation + 16), which = Load16(animation + 18);
            Store16(out, graph);
            Store16(out + 2, which);
            return out;
        }
    }
    Store32(out, kNone);
    return out;
})

namespace
{
    // Goes on from where the cursor is to the next list that has something at its place; false when there is none any more. The owner has
    // {the lists, how many} there
    bool GoToNext(uint32_t cursor, uint32_t listsAt)
    {
        while (int32_t(Load32(cursor + 4)) < int32_t(Load32(Load32(cursor + 12) + listsAt + 4)))
        {
            const uint32_t number = Load32(cursor + 4), list = Load32(Load32(Load32(cursor + 12) + listsAt) + number * 4);
            if (int32_t(Load32(cursor + 8)) < int32_t(Load32(list + 80)))
                return true;
            // This one is at its end: go to the beginning of the one after it
            Store32(cursor + 8, 0);
            Store32(cursor + 4, number + 1);
        }
        return false;
    }
}

// Goes on to the next one in a list of lists: when one list is at its end, the next begins.
//   In:  r3 cursor {+1 the first part is over, +4 which list, NONE at the beginning, +8 which place in it, +12 owner {+40 and +52 the lists of
//          the two parts}, +16 which parts: 1 only the second, 2 both, else only the first}
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(82106D08, block_cursor_advance, {
    const uint32_t cursor = ctx.r3.u32;
    constexpr uint32_t kOnlySecond = 1, kBoth = 2, kFirstPart = 40, kSecondPart = 52;
    if (Load32(cursor + 4) == kNone)
    {
        // The first call: begin at the beginning
        const uint32_t parts = Load32(cursor + 16);
        Store32(cursor + 4, 0);
        Store32(cursor + 8, 0);
        if (parts == kOnlySecond)
            Store8(cursor + 1, 1);
    }
    else
        Store32(cursor + 8, Load32(cursor + 8) + 1);
    if (Load8(cursor + 1) == 0)
    {
        if (GoToNext(cursor, kFirstPart))
            return 1;
        // Nothing is left in the first part: go on to the second, from its beginning
        Store8(cursor + 1, 1);
        Store32(cursor + 4, 0);
        Store32(cursor + 8, 0);
    }
    const uint32_t parts = Load32(cursor + 16);
    return (parts == kBoth || parts == kOnlySecond) && GoToNext(cursor, kSecondPart) ? 1 : 0;
})

// Makes an entry of 96 bytes ready to be used again, together with the 256 or 512 bytes of memory that belong to it.
//   In:  r3 owner {+8 entries}; r4 number
//   Out: r3 = 0
// (name unconfirmed: this is from a library, for sound probably)
H3_REPLACE_INT(82138F38, slot_clear, {
    const uint32_t owner = ctx.r3.u32, number = ctx.r4.u32;
    constexpr uint32_t kEntryBytes = 96, kIsLarge = 0x20000000, kLineBytes = 128, kCleared = 32;
    const uint32_t entry = Load32(owner + 8) + number * kEntryBytes, bytes = (Load32(entry + 4) & kIsLarge) != 0 ? 512 : 256;
    // The original keeps its numbers on the stack and leaves them there; so do we
    const uint32_t locals = ctx.r1.u32 - 16;
    Store32(locals, 0);
    Store32(locals + 4, entry);
    Store32(locals + 12, entry);
    Store32(locals + 8, bytes);
    // The processor has an instruction that clears 128 bytes at once. The recompiled code only clears 32 of them; we do the same, so that
    // both can be compared
    for (uint32_t done = 0; done < bytes; done += kLineBytes)
    {
        const uint32_t line = (Load32(entry + 72) + done) & ~(kCleared - 1);
        FillWords(line, 0, kCleared / 4);
        Store32(locals, done + kLineBytes);
    }
    // These words are made of several values with a few bits each: clear those that say how it is used, and leave the rest
    Store32(entry + 16, Load32(entry + 16) & 0x7FFFFFFF);
    Store32(entry, Load32(entry) & 0x07CFF000);
    Store32(entry + 36, Load32(entry + 36) & 0xFFFFFFE0);
    Store32(entry + 4, (Load32(entry + 4) & 0x7FFFF000) | 0x80000000);
    Store32(entry + 12, Load32(entry + 12) & 0x03FFFFFF);
    for (uint32_t at : {8, 20, 24, 76, 84, 88})
        Store32(entry + at, 0);
    Store16(entry + 82, 0);
    return 0;
})

// Adds one list of bits (256 of them) to another, and tells whether that changed anything.
//   In:  r3 list; r4 what to add
//   Out: r3 = 1 when one of the first 128 changed, else 0
// (name unconfirmed)
H3_REPLACE_INT(82223C78, mask_merge_256, {
    const uint32_t list = ctx.r3.u32, added = ctx.r4.u32;
    constexpr uint32_t kWords = 8, kWordsThatCount = 4;
    bool isChanged = false;
    for (uint32_t i = 0; i < kWords; i++)
    {
        const uint32_t before = Load32(list + i * 4), after = before | Load32(added + i * 4);
        Store32(list + i * 4, after);
        // The original only looks at the first four words
        isChanged |= i < kWordsThatCount && after != before;
    }
    return isChanged;
})

// One side has hurt another with which it has an agreement, such as the marines and the player: begins to count anew the time after which a
// bit of that harm is forgotten.
//   In:  r3 the side that did it; r4 the side that was hurt
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82223918, game_allegiance_begin_forgetting_anew, {
    const uint32_t side = ctx.r3.u32, hurtSide = ctx.r4.u32;
    constexpr uint32_t kAgreementBytes = 20, kNever = 0xFFFF;
    // Only the leading console keeps account of this
    if (Load8(TlsSlot(ctx, tls::kGameGlobals) + 20) == simulation::kClient)
        return side;
    const uint32_t list = TlsSlot(ctx, tls::kAllegiances);
    for (int32_t i = 0; i < Short(list); i++)
    {
        // {one side, +2 the other, +6 after how many ticks harm is forgotten, +8 and +9 whether it ends when the first or the second is hurt,
        // +12 harm, +14 ticks until the next time}. Two sides are in the list only once, so look both ways
        const uint32_t agreement = list + 4 + uint32_t(i) * kAgreementBytes;
        const uint32_t first = SignedShort(agreement), second = SignedShort(agreement + 2);
        const bool secondIsHurt = first == side && second == hurtSide && Load8(agreement + 9) != 0;
        const bool firstIsHurt = second == side && first == hurtSide && Load8(agreement + 8) != 0;
        if (!secondIsHurt && !firstIsHurt)
            continue;
        // Is there any harm, and is it ever forgotten?
        if (Short(agreement + 12) > 0 && Load16(agreement + 6) != kNever)
            Store16(agreement + 14, Load16(agreement + 6));
        return side;
    }
    return side;
})

// Lets a user's controller shake: notes it in one of eight places, the one that was not used for the longest time.
//   In:  r3 user; r4 and r5 what, NONE for nothing; f1 how strong
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82217148, slot_pick_replace, {
    const uint32_t user = ctx.r3.u32, what = ctx.r4.u32, secondWhat = ctx.r5.u32;
    constexpr uint32_t kUserBytes = 136, kPlaces = 8, kPlaceBytes = 12;
    if (what == kNone || secondWhat == kNone)
        return user;
    // {8 places {what, +4 what, +8 how strong}, +96 for each how long ago it was used}. Look for the one that waits longest
    const uint32_t rumble = TlsSlot(ctx, tls::kRumble) + user * kUserBytes;
    uint32_t oldest = 0;
    for (uint32_t i = 1; i < kPlaces; i++)
        if (Real(rumble + 96 + i * 4) > Real(rumble + 96 + oldest * 4))
            oldest = i;
    // Write over that one, and count its time from 0 again
    const uint32_t place = rumble + oldest * kPlaceBytes;
    StoreFloat(place + 8, ctx.f1.f64);
    Store32(place, what);
    Store32(place + 4, secondWhat);
    StoreFloat(rumble + 96 + oldest * 4, Real(kZero));
    return user;
})

// Sets by how much a script slows down or holds back the players' controls, at once or bit by bit.
//   In:  f1 how much is left, 0 to 1; f2 in how many seconds, 0 at once
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82216A40, player_control_set_blend, {
    const double zero = Real(kZero), one = Real(kOne), aLittle = Real(kAlmostNothing), seconds = ctx.f2.f64;
    const double left = ctx.f1.f64 > zero ? std::min(ctx.f1.f64, one) : zero;
    // {+1392 it is running, +1396 how much is left now, +1400 the goal, +1404 seconds}
    const uint32_t controls = TlsSlot(ctx, tls::kPlayerControlGlobals);
    StoreFloat(controls + 1400, left);
    if (seconds > zero)
    {
        // Bit by bit: 60 seconds at most, and not less than almost nothing, or dividing by it goes wrong
        StoreFloat(controls + 1404, std::max(aLittle, std::min(seconds, Real(kRealSixty))));
        Store8(controls + 1392, 1);
        return ctx.r3.u32;
    }
    // At once. There is only something to do when it isn't 1
    StoreFloat(controls + 1396, left);
    StoreFloat(controls + 1404, zero);
    Store8(controls + 1392, !(ppc::Abs(Single(left - one)) < aLittle));
    return ctx.r3.u32;
})
