// Functions for playing sounds: the memory for them, chains of sounds that belong together, picking one of several versions
// at random, and where a sound comes from.
//
// A sound often has several versions ("permutations"), so that ten shots don't all sound the same.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_menus.h"
#include "types/variables_sound.h"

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
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are

    // The entry of a letter in the table of those that are kept (24 bytes) {.., +8 where the letter is, +20 when it was used}
    uint32_t EntryOf(uint32_t cache, uint32_t letter)
    {
        constexpr uint32_t kEntryBytes = 24;
        return Element(Load32(Load32(cache + 12) + 112), letter, kEntryBytes);
    }

    // The letter itself {.., +4 when it was used, +8 whom it belongs to}. The table counts in units of a fixed size, a power of two
    uint32_t KeptLetter(uint32_t cache, uint32_t letter)
    {
        return Load32(cache + 16) + Load32(EntryOf(cache, letter) + 8) * ShiftBit(Load32(Load32(cache + 12) + 60));
    }
}

// Notes for one of the letters that are kept in memory whom it belongs to (see font_letter_find).
//   In:  r4 which kept letter, or NONE; r5 whom
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821F13C0, font_kept_letter_set_owner, {
    const uint32_t letter = ctx.r4.u32, owner = ctx.r5.u32;
    // When the fonts are stopped, nothing may be changed
    if (letter != kNone && Load8(kFonts + 2) == 0)
        Store32(KeptLetter(TlsSlot(ctx, tls::kFontCache), letter) + 8, owner);
    return ctx.r3.u32;
})

// Marks one of the letters that are kept in memory as "used just now", so that another one is thrown out first.
//   In:  r4 which kept letter, or NONE
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8218AEB8, font_kept_letter_mark_used, {
    const uint32_t letter = ctx.r4.u32;
    // When the fonts are stopped, nothing may be changed
    if (letter == kNone || Load8(kFonts + 2) != 0)
        return ctx.r3.u32;
    // Note it in the letter itself, and in the table
    const uint32_t cache = TlsSlot(ctx, tls::kFontCache);
    Store32(KeptLetter(cache, letter) + 4, Load32(cache));
    Store32(EntryOf(cache, letter) + 20, Load32(Load32(cache + 12) + 68));
    return ctx.r3.u32;
})

// Whether one of the letters that are kept in memory was used in this or the last picture, so that it may not be thrown out.
//   In:  r3 which kept letter
//   Out: r3 = 1 or 0
// (name unconfirmed; the older name says "sound", but the place and what it holds are those of the letters)
H3_REPLACE_INT(821F1960, sound_slot_marked_recently, {
    const uint32_t cache = TlsSlot(ctx, tls::kFontCache);
    // The number of the present picture, and of the one in which it was used
    return int32_t(Load32(cache) - Load32(KeptLetter(cache, ctx.r3.u32) + 4)) <= 1;
})

// Goes on to the next one of the sounds that belong together. They form a ring, so stop where it began.
//   In:  r3 cursor {+0 the first, +4 this one, +8 how many so far}
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(821F7DF8, looping_sound_chain_next, {
    const uint32_t cursor = ctx.r3.u32;
    constexpr uint32_t kSoundBytes = 192;
    const uint32_t soFar = Load32(cursor + 8), current = Load32(cursor + 4);
    // The first call gives the first one. Back at that one, it is over
    if (int32_t(soFar) > 0 && current != kNone)
    {
        const uint32_t next = Load32(Element(Load32(kPlayedSounds), current, kSoundBytes) + 116);
        Store32(cursor + 4, next == Load32(cursor) ? kNone : next);
    }
    Store32(cursor + 8, soFar + 1);
    return Load32(cursor + 4) != kNone;
})

// Gives a random number in one of several parts of the way from 0 to 1.
//   In:  r3 where the number is from which the next one is made; r7 which part; r8 how many parts
//   Out: f1
// (name unconfirmed)
H3_REPLACE_FLOAT(821F6E10, seeded_random_real_in_range, {
    const uint32_t seed = ctx.r3.u32, part = ctx.r7.u32, parts = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    if (parts == 0)
        return float(Real(kZero));
    const uint32_t random = NextRandom(seed) >> 16;
    // The original leaves its numbers on the stack; so do we
    Store64(ctx.r1.u32 - 8, uint64_t(int64_t(int32_t(parts))));
    Store64(ctx.r1.u32 - 16, random);
    // (part + random) / parts, with random from 0 to 1
    return float(Single(ToReal(random) * Real(kRandomToUnit) + ToReal(part)) * Single(Real(kOne) / ToReal(parts)));
})

// Turns how far a controller's stick is pushed into a number: near the middle it counts as "not at all", because a stick never rests exactly in
// the middle. (It is in the sound's part of the program, but it isn't about sound.)
//   In:  r3 1 left stick, 0 right stick; r4 where to put x and y; r5 x; r6 y
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821F5F50, controller_stick_apply_dead_zone, {
    const uint32_t isLeft = ctx.r3.u32, out = ctx.r4.u32, x = ctx.r5.u32, y = ctx.r6.u32;
    // How far is "not at all"? The two sticks differ
    constexpr double kLeftMiddle = 7849, kRightMiddle = 8689, kMost = 32767, kLeast = -32768;
    ppc::FlushModeOff flushModeOff(ctx);
    const double middle = True(isLeft) ? kLeftMiddle : kRightMiddle;
    // What is beyond that is stretched, so that all the way is still 32767 or -32768
    const auto Stretch = [&](uint32_t pushed) {
        const double value = int16_t(pushed);
        if (value > middle)
            return ppc::Fctiwz((value - middle) * kMost / (kMost - middle));
        if (value < -middle)
            return ppc::Fctiwz((value + middle) * kLeast / (middle + kLeast));
        return ppc::Fctiwz(0.0);
    };
    const int32_t stretchedX = Stretch(x), stretchedY = Stretch(y);
    Store16(out, uint32_t(stretchedX));
    Store16(out + 2, uint32_t(stretchedY));
    // The original leaves both numbers on the stack; so do we
    Store64(ctx.r1.u32 - 16, uint64_t(int64_t(stretchedX)));
    Store64(ctx.r1.u32 - 8, uint64_t(int64_t(stretchedY)));
    return ctx.r3.u32;
})

namespace
{
    // How many versions a pitch range has. Two kinds of level files write this down in different places of the same word
    uint32_t VersionsOf(uint32_t range)
    {
        const uint32_t packed = Load32(range + 8);
        return Load8(kSoundTags + 4) != 0 ? packed >> 26 : packed >> 20 & 0x3F;
    }
}

// Picks one of a sound's versions at random. Each comes once before any comes again, and some are rarer than others.
//   In:  r3 sound {+6 its first pitch range}; r4 which of them; r5 the version before, or NONE; r6 where it is noted which were used, one bit
//          each; r7 the number from which the next random one is made; r8 where to put whether all were used, or 0; r9 1 when rare ones should come
//          more often
//   Out: r3 = version
// (name unconfirmed)
H3_REPLACE_INT(820FA4F8, sound_permutation_pick_random, {
    const uint32_t sound = ctx.r3.u32, whichRange = ctx.r4.u32, before = ctx.r5.u32, used = ctx.r6.u32, seed = ctx.r7.u32, allUsed = ctx.r8.u32,
                   isRareWanted = ctx.r9.u32;
    constexpr uint32_t kRangeBytes = 12, kVersionBytes = 16;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t definitions = Load32(kSoundTags), range = Load32(definitions + 64) + (SignedShort(sound + 6) + Signed16(whichRange)) * kRangeBytes;
    const uint32_t versions = VersionsOf(range), allBits = ShiftBit(versions) - 1;
    if (allUsed != 0)
        Store8(allUsed, 0);
    uint32_t version = 0, last = Signed16(before);
    uint32_t tries = 0;
    while (true)
    {
        version = NextRandomBelow(seed, versions);
        // All were used: begin anew, but not with the one before
        if ((allBits & ~Load32(used)) == 0)
        {
            Store32(used, versions > 1 && last != kNone ? ShiftBit(last) : 0);
            last = kNone;
        }
        // This one was used: take another. That doesn't count as a try
        const uint32_t bit = ShiftBit(version);
        if ((Load32(used) & bit) != 0)
            continue;
        // Remember that it was used now. When all have been used, tell the caller
        Store32(used, Load32(used) | bit);
        if (allUsed != 0 && (allBits & ~Load32(used)) == 0)
            Store8(allUsed, 1);
        // Each version says how often it is left out, 0 to 65535. Make it 0 to 1. The first version's number has 20 bits, with a sign
        const uint32_t first = uint32_t(int32_t(Load32(range + 8) << 12) >> 12),
                       leftOut = Load16(Load32(definitions + 76) + (first + version) * kVersionBytes + 2);
        double chance = Single(ToReal(leftOut) * Real(kRandomToUnit));
        if (True(isRareWanted) && !(chance < Real(kHalf)))
            chance = Single(Real(kOne) - chance);
        // A second random number decides
        const uint32_t random = NextRandom(seed) >> 16;
        // The original leaves both numbers on the stack; so do we
        Store64(ctx.r1.u32 - 128, leftOut);
        Store64(ctx.r1.u32 - 120, random);
        const bool isLeftOut = chance > Single(ToReal(random) * Real(kRandomToUnit));
        // Try at most two times as often as there are versions
        if (!isLeftOut || ++tries == versions * 2)
            break;
    }
    return version;
})

// Fills in where a sound comes from, how loud it is and so on, from a sound that already plays.
//   In:  r3 sound {+16 flags, +19 its upper four bits: what kind of place, +20 a number, +28 position, +40 how it is turned, +56 how it moves,
//          from +68 on limits, +94 2 it is about to go}; r5 place {position, +12 flags: 8 take the number at +20, too, 16 it may stop}; r6 where to
//          put it
//   Out: r3 = 1, or 0 when that sound is gone
// (name unconfirmed)
H3_REPLACE_INT(821F8F90, sound_source_from_sound, {
    const uint32_t soundId = ctx.r3.u32, place = ctx.r5.u32, source = ctx.r6.u32;
    constexpr uint32_t kIsGoing = 2, kTakesNumber = 8, kMayStop = 0x10, kIsStopped = 0xC000, kLimits = 0x7C, kPlaceKind = 0xF0, kIsRelative = 0x10;
    constexpr uint32_t kNotTurned = 0x8203AAA8;  // a turn that changes nothing
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t sound = cseries::DatumTryAndGet(Load32(kLoopingSoundTable), soundId);
    if ((sound == 0 || Load8(sound + 94) == kIsGoing) && (Load32(place + 12) & kMayStop) != 0)
    {
        Store16(source, Load16(source) | kIsStopped);
        return 0;
    }
    if (sound == 0)
        return 0;
    // Does it come from a place in the world? If not, it is straight ahead and doesn't move
    const bool hasPlace = (Load8(sound + 19) & kPlaceKind) != 0;
    Copy(source + 40, hasPlace ? sound + 56 : kZeroVector, 12);
    Copy(source + 24, hasPlace ? sound + 40 : kNotTurned, 16);
    if (hasPlace)
    {
        // What limits it has. For five of them there is a flag that says if they count
        Store16(source + 52, Load16(sound + 68));
        Store16(source + 54, Load16(sound + 70));
        Store16(source, (Load16(source) & ~kLimits) | (Load16(sound + 16) & kLimits));
        StoreFloat(source + 60, Real(sound + 76));
        StoreFloat(source + 64, Real(sound + 80));
        Store16(source + 68, Load16(sound + 84));
        Store16(source + 70, Load16(sound + 86));
        Store32(source + 72, Load32(sound + 88));
    }
    Copy(source + 12, place, 12);
    // Both are meant as seen from something else: add them
    if ((Load8(source + 3) & kPlaceKind) == kIsRelative && (Load8(sound + 19) & kPlaceKind) == kIsRelative)
        for (uint32_t i = 12; i < 24; i += 4)
            StoreFloat(source + i, Single(Real(sound + 16 + i) + Real(source + i)));
    if ((Load32(place + 12) & kTakesNumber) != 0)
        StoreFloat(source + 4, Real(sound + 20));
    return 1;
})
