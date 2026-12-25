// Functions for playing sounds: the memory for them, chains of sounds that belong together, picking one of several versions
// at random, and where a sound comes from.
//
// A sound often has several versions ("permutations"), so that ten shots don't all sound the same.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Run;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;

    constexpr uint32_t kSlotWriteGate = 0x8293DDF0;  // the file of fonts: +2 it is stopped, so nothing may be changed
    // The letters that are kept: +12 descriptor (+60 shift, +112 -> +68 24-byte entries), +16 base
    constexpr uint32_t kTlsSlotTable = 244;
    constexpr uint32_t kLoopingSounds = 0x827D1F0C;  // the looping sounds, 192 bytes each
    constexpr uint32_t kDataOffset = 68;

    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kHalfwordScale = 0x82000B34;  // 1 / 65535
    constexpr uint32_t kDoubleZero = 0x82000CA0;  // 0 (64 bits)
    constexpr uint32_t kDoublePositiveRange = 0x82001088;  // 32767 (64 bits)
    constexpr uint32_t kDoubleNegativeBias = 0x82000C90;  // 32768 (64 bits)
    constexpr uint32_t kDoubleNegativeRange = 0x82000CB0;  // -32768 (64 bits)

    // slw: a shift count with bit 0x20 set gives 0.
    // How the processor shifts: 32 places or more give 0
    uint32_t Slw(uint32_t value, uint32_t shift) { return (shift & 0x20) ? 0u : value << (shift & 0x1F); }
}

// Notes for one of the letters that are kept in memory whom it belongs to (see font_letter_find).
//   In:  r4 which kept letter, or NONE; r5 whom
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(821F13C0, font_kept_letter_set_owner, {
    uint32_t index = ctx.r4.u32;
    if (index == objects::kNone)
        return ctx.r3.u32;
    // The fonts are stopped: nothing may be changed
    if (objects::Load8(kSlotWriteGate + 2) != 0)
        return ctx.r3.u32;
    uint32_t table = objects::TlsSlot(ctx, kTlsSlotTable);
    uint32_t descriptor = objects::Load32(table + 12);
    uint32_t base = objects::Load32(table + 16);
    uint32_t entries = objects::Load32(objects::Load32(descriptor + 112) + 68);
    uint32_t shift = objects::Load32(descriptor + 60);
    // Where is the block? The table counts in units of a fixed size
    uint32_t offset = objects::Load32(entries + (index & 0xFFFF) * 24 + 8);
    stores.Store32(Slw(offset, shift) + base + 8, ctx.r5.u32);
    return ctx.r3.u32;
})

// Marks one of the letters that are kept in memory as "used just now", so that another one is thrown out first.
//   In:  r4 which kept letter, or NONE
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8218AEB8, font_kept_letter_mark_used, {
    uint32_t index = ctx.r4.u32;
    if (index == objects::kNone)
        return ctx.r3.u32;
    // The fonts are stopped: nothing may be changed
    if (objects::Load8(kSlotWriteGate + 2) != 0)
        return ctx.r3.u32;
    StoreOverlay memory(stores);
    // Where the entries are; each has 24 bytes
    uint32_t table = objects::TlsSlot(ctx, kTlsSlotTable);
    uint32_t offset = (index & 0xFFFF) * 24;
    uint32_t descriptor = memory.Load32(table + 12);
    uint32_t base = memory.Load32(table + 16);
    uint32_t stamp = memory.Load32(table + 0);
    uint32_t entries = memory.Load32(memory.Load32(descriptor + 112) + 68);
    uint32_t shift = memory.Load32(descriptor + 60);
    // Where is the block? The table counts in units of a fixed size
    uint32_t slot = Slw(memory.Load32(entries + offset + 8), shift) + base;
    memory.Store32(slot + 4, stamp);
    // And in the table, too
    descriptor = memory.Load32(table + 12);
    uint32_t value = memory.Load32(descriptor + 68);
    entries = memory.Load32(memory.Load32(descriptor + 112) + 68);
    memory.Store32(entries + offset + 20, value);
    return ctx.r3.u32;
})

// Whether a block of a cache was used in this or the last picture, so that it may not be thrown out.
//   In:  r3 block
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821F1960, sound_slot_marked_recently, {
    // The cache: what it is like, where its data is, and the number of the present picture
    uint32_t table = objects::TlsSlot(ctx, kTlsSlotTable);
    uint32_t descriptor = objects::Load32(table + 12);
    uint32_t base = objects::Load32(table + 16);
    uint32_t stamp = objects::Load32(table + 0);
    // Its list of blocks, 24 bytes for each
    uint32_t entries = objects::Load32(objects::Load32(descriptor + 112) + 68);
    uint32_t shift = objects::Load32(descriptor + 60);
    // A block says where its data begins, counted in pages. One page is 2^shift bytes
    uint32_t slot = Slw(objects::Load32(entries + (ctx.r3.u32 & 0xFFFF) * 24 + 8), shift) + base;
    // In that data is the number of the picture in which it was last used. How many pictures ago was that?
    int32_t age = int32_t(stamp - objects::Load32(slot + 4));
    return age > 1 ? 0u : 1u;
})

// Goes on to the next one of the sounds that belong together. They form a ring, so stop where it began.
//   In:  r3 cursor {+0 the first, +4 this one, +8 how many so far}
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(821F7DF8, looping_sound_chain_next, {
    uint32_t it = ctx.r3.u32;
    StoreOverlay memory(stores);
    int32_t steps = int32_t(memory.Load32(it + 8));
    uint32_t current = memory.Load32(it + 4);
    // The first call gives the first one
    if (steps > 0 && current != objects::kNone)
    {
        // Go on to the next one. They are in a ring: back at the first one, it is over
        uint32_t stop = memory.Load32(it + 0);
        uint32_t data = memory.Load32(memory.Load32(kLoopingSounds) + kDataOffset);
        uint32_t next = memory.Load32(data + (current & 0xFFFF) * 192 + 116);
        memory.Store32(it + 4, next);
        if (next == stop)
            memory.Store32(it + 4, objects::kNone);
    }
    current = memory.Load32(it + 4);
    memory.Store32(it + 8, uint32_t(steps + 1));
    return current != objects::kNone ? 1u : 0u;
})

// Gives a random number in a range.
//   In:  r3 where the number is from which the next one is made; r7 from; r8 how many parts
//   Out: f1
// (name unconfirmed)
H3_REPLACE_STORES_FLOAT(821F6E10, seeded_random_real_in_range, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    if (ctx.r8.u32 == 0)
        return objects::LoadFloat(kRealZero);
    uint32_t seedAddress = ctx.r3.u32, sp = ctx.r1.u32;
    int64_t count = int32_t(ctx.r8.u32);
    int64_t low = int32_t(ctx.r7.u32);
    if (run == Run::Check && seedAddress >= 0x10000)
        stores.Watch(seedAddress, 4);
    // The original leaves its numbers on the stack; so do we
    stores.Store64(sp - 8, uint64_t(count));
    // The game's random step. The upper half is the number, 0 to 65535; make it 0 to 1
    uint32_t seed = objects::Load32(seedAddress) * 0x19660Du + 0x3C6EF35Fu;
    stores.Store64(sp - 16, uint64_t(low));
    uint64_t random = seed >> 16;
    stores.Store32(seedAddress, seed);
    // (low + random) / count: evenly spread over the steps
    double f12 = Single(double(count));
    stores.Store64(sp - 16, random);
    double f11 = Single(double(low));
    double f13 = Single(double(objects::LoadFloat(kRealOne)) / f12);
    f12 = Single(double(int64_t(random)));
    double f0 = Single(f12 * double(objects::LoadFloat(kHalfwordScale)) + f11);
    return float(f0 * f13);
})

// Turns how far a controller's stick is pushed into a number: near the middle it counts as "not at all", because a
// stick never rests exactly in the middle. (It is in the sound's part of the program, but it isn't about sound.)
//   In:  r3 1 left stick, 0 right stick; r4 where to put x and y; r5 x; r6 y
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(821F5F50, controller_stick_apply_dead_zone, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32, out = ctx.r4.u32;
    int64_t a = int16_t(uint16_t(ctx.r5.u32));
    int64_t b = int16_t(uint16_t(ctx.r6.u32));
    // How far is "not at all"? The two sticks differ: 7849 and 8689 of 32767
    int64_t center = int16_t(uint16_t((ctx.r3.u32 & 0xFF) != 0 ? 8689 - 840 : 8689));
    // The original leaves its numbers on the stack; so do we
    stores.Store64(sp - 16, uint64_t(a));
    double f8 = ppc::LoadDouble(kDoubleZero);
    stores.Store64(sp - 16, uint64_t(center));
    double f11 = ppc::LoadDouble(kDoublePositiveRange);
    double f0 = double(center);
    double f9 = ppc::LoadDouble(kDoubleNegativeBias);
    double f10 = ppc::LoadDouble(kDoubleNegativeRange);
    // What is beyond that is stretched, so that all the way is still 32767 or -32768
    auto scale = [&](double v) {
        double result = f8;
        if (v > f0)
            result = ((v - f0) * f11) / (f11 - f0);
        if (v < ppc::Neg(f0))
            result = ((v + f0) * f10) / (f0 - f9);
        return result;
    };
    // First the one direction, then the other; as whole numbers without what is after the point
    int32_t first = ppc::Fctiwz(scale(double(a)));
    stores.Store64(sp - 16, uint64_t(int64_t(first)));
    stores.Store64(sp - 8, uint64_t(b));
    stores.Store16(out + 0, uint16_t(uint32_t(first)));
    int32_t second = ppc::Fctiwz(scale(double(b)));
    stores.Store64(sp - 8, uint64_t(int64_t(second)));
    stores.Store16(out + 2, uint16_t(uint32_t(second)));
    return ctx.r3.u32;
})

// Picks one of a sound's versions at random. Each comes once before any comes again, and some are rarer than
// others.
//   In:  r3 sound; r4 which pitch; r5 the version before; r6 where it is noted which were used, one bit each; r7 the
//        number from which the next random one is made; r8 where to put whether all were used, or 0; r9 1 when rare
//        ones should come more often
//   Out: r3 = version
// (name unconfirmed)
H3_REPLACE_STORES(820FA4F8, sound_permutation_pick_random, {
    constexpr uint32_t kGestalt = 0x827E3640;  // the file with what is known about all sounds; +4 which way its numbers are stored
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32, used = ctx.r6.u32, seedAt = ctx.r7.u32, played = ctx.r8.u32;
    StoreOverlay memory(stores);
    const PPCRegister* saved[] = { &ctx.r20, &ctx.r21, &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29,
        &ctx.r30, &ctx.r31 };
    for (int n = 20; n <= 31; n++)
    {
        uint64_t value = saved[n - 20]->u64;
        // What the original function leaves on the stack
        memory.Store32(sp - 8 * uint32_t(33 - n), uint32_t(value >> 32));
        memory.Store32(sp - 8 * uint32_t(33 - n) + 4, uint32_t(value));
    }
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    auto slw = [](uint32_t value, uint32_t shift) { return (shift & 0x20) ? 0u : value << (shift & 0x1F); };
    auto std64 = [&](uint32_t address, uint64_t value) {
        memory.Store32(address, uint32_t(value >> 32));
        memory.Store32(address + 4, uint32_t(value));
    };
    uint8_t format = memory.Load8(kGestalt + 4);
    uint32_t gestalt = memory.Load32(kGestalt + 0);
    int32_t first = int16_t(memory.Load16(ctx.r3.u32 + 6));
    uint32_t entry = uint32_t(first + int32_t(int16_t(ctx.r4.u16))) * 12 + memory.Load32(gestalt + 64);
    // How many versions are there?
    auto countOf = [&] {
        uint32_t word = memory.Load32(entry + 8);
        return format != 0 ? (word >> 26) & 0x3F : (word >> 20) & 0x3F;
    };
    // Forget what was played before
    uint32_t count = countOf();
    if (played != 0)
        memory.Store8(played, 0);
    double half = double(objects::LoadFloat(kRealHalf)), one = double(objects::LoadFloat(0x820221FC));
    double scale = double(objects::LoadFloat(kHalfwordScale));
    // Try at most two times as often as there are versions
    int32_t attempts = 0, limit = int32_t(count << 1);
    int32_t extended = int16_t(uint16_t(count));
    uint32_t previous = ctx.r5.u32;
    uint32_t pick = 0;
    // Try until one is good
    for (uint32_t steps = 0;; steps++)
    {
        if (steps > 0x10000)
            return std::nullopt;
        // The game's random step. The upper half is the number; make it 0 to "how many"
        uint32_t seed = memory.Load32(seedAt) * 0x19660D + 0x3C6EF35F;
        uint32_t scaled = (seed >> 16) * uint32_t(extended);
        memory.Store32(seedAt, seed);
        pick = (scaled >> 16) & 0xFFFF;
        uint32_t bits = countOf();
        // All were used: begin anew, but not with the one before
        if (((slw(1, bits) - 1) & ~memory.Load32(used)) == 0)
        {
            memory.Store32(used, 0);
            int32_t last = int16_t(uint16_t(previous));
            if (int32_t(bits) > 1 && last != -1)
                memory.Store32(used, slw(1, uint32_t(last)));
            previous = 0xFFFFFFFF;
        }
        int32_t index = int16_t(uint16_t(pick));
        uint32_t mask = memory.Load32(used);
        uint32_t bit = slw(1, uint32_t(index));
        // This one was used: try another
        if ((bit & mask) != 0)
            continue;
        // Remember that it was used now. When all have been used, tell the caller
        mask |= bit;
        memory.Store32(used, mask);
        if (played != 0 && ((slw(1, count) - 1) & ~mask) == 0)
            memory.Store8(played, 1);
        // How likely is this one? That is in the table of permutations, 16 bytes each
        uint32_t word = memory.Load32(entry + 8);
        int32_t base = int32_t(word << 12) >> 12;
        uint32_t weightAt = (uint32_t(base + index) << 4) + memory.Load32(gestalt + 76);
        int64_t weightValue = int64_t(memory.Load16(weightAt + 2));
        std64(sp - 128, uint64_t(weightValue));
        // Some versions are left out at random: how often, 0 to 1?
        double weight = Single(Single(double(weightValue)) * scale);
        if ((ctx.r9.u32 & 0xFF) != 0 && !(weight < half))
            weight = Single(one - weight);
        // A second random number decides
        uint32_t next = memory.Load32(seedAt) * 0x19660D + 0x3C6EF35F;
        uint32_t random = next >> 16;
        memory.Store32(seedAt, next);
        std64(sp - 120, uint64_t(random));
        double r = Single(Single(double(random)) * scale);
        if (!(weight > r))
            break;
        // But don't try forever
        attempts++;
        if (attempts == limit)
            break;
    }
    return pick;
})

// Fills in where a sound comes from, how loud it is and so on, from a sound that already plays.
//   In:  r3 sound; r5 place {+0 where, +12 flags}; r6 where to put it
//   Out: r3 = 1, or 0 when that sound is gone
// (name unconfirmed)
H3_REPLACE_STORES(821F8F90, sound_source_from_sound, {
    constexpr uint32_t kSounds = 0x827E3650;  // the sounds that play, 292 bytes each
    constexpr uint32_t kDefault24 = 0x8203AAA8;  // 24 bytes: a turn and a place that change nothing
    constexpr uint32_t kDefault40 = 0x8203AA90;  // (0, 0, 0)
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t handle = ctx.r3.u32, location = ctx.r5.u32, source = ctx.r6.u32;
    StoreOverlay memory(stores);
    memory.Store32(ctx.r1.u32 - 8, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(ctx.r1.u32 - 4, uint32_t(ctx.r31.u64));
    uint32_t sound = 0;
    if (handle != 0xFFFFFFFF)
    {
        // Is there such a sound? The lower half of the handle is its place in the array
        uint32_t array = memory.Load32(kSounds);
        int32_t index = int32_t(handle & 0xFFFF);
        if (index < int32_t(memory.Load32(array + 56)))
        {
            uint32_t element = memory.Load32(array + 36) * uint32_t(index) + memory.Load32(array + 68);
            // The upper half of the handle has to be the element's number (salt), or it is an old handle
            int32_t salt = int16_t(memory.Load16(element));
            if (salt != 0 && salt == (int32_t(handle) >> 16))
                sound = element;
        }
    }
    // It is gone, or about to go
    if (sound == 0 || memory.Load8(sound + 94) == 2)
    {
        if ((memory.Load32(location + 12) & 0x10) != 0)
        {
            memory.Store16(source + 0, uint16_t(memory.Load16(source + 0) | 0xC000));
            return 0u;
        }
    }
    if (sound == 0)
        return 0u;
    auto copyWords = [&](uint32_t to, uint32_t from, uint32_t count) {
        for (uint32_t i = 0; i < count; i++)
            memory.Store32(to + 4 * i, memory.Load32(from + 4 * i));
    };
    // Copy one flag at a time; the original does that, too
    auto flag = [&](uint32_t bit, uint32_t mask) {
        uint32_t flags = memory.Load16(source + 0);
        flags = ((memory.Load16(sound + 16) >> bit) & 1) != 0 ? (flags | mask) : (flags & ~mask & 0xFFFF);
        memory.Store16(source + 0, uint16_t(flags));
    };
    // Does it come from a place in the world? The upper four bits say what kind of place
    if ((memory.Load8(sound + 19) & 0xF0) != 0)
    {
        // Where it is, how it is turned, and what limits it has. Each value comes with a flag that says if it counts
        copyWords(source + 40, sound + 56, 3);
        copyWords(source + 24, sound + 40, 4);
        memory.Store16(source + 52, memory.Load16(sound + 68));
        memory.Store16(source + 54, memory.Load16(sound + 70));
        flag(2, 4);
        memory.Store32(source + 60, objects::FloatRegisterBits(memory.Load32(sound + 76)));
        flag(3, 8);
        memory.Store32(source + 64, objects::FloatRegisterBits(memory.Load32(sound + 80)));
        flag(4, 16);
        memory.Store16(source + 68, memory.Load16(sound + 84));
        flag(5, 32);
        memory.Store16(source + 70, memory.Load16(sound + 86));
        flag(6, 64);
        memory.Store32(source + 72, memory.Load32(sound + 88));
    }
    else
    {
        // No: straight ahead, and it doesn't move
        copyWords(source + 24, kDefault24, 4);
        copyWords(source + 40, kDefault40, 3);
    }
    copyWords(source + 12, location, 3);
    // Both are meant as seen from something else: add them
    if ((memory.Load8(source + 3) & 0xF0) == 16 && (memory.Load8(sound + 19) & 0xF0) == 16)
    {
        for (uint32_t o = 0; o < 12; o += 4)
        {
            double a = double(memory.LoadFloat(sound + 28 + o)), b = double(memory.LoadFloat(source + 12 + o));
            double sum = Single(a + b);
            if (std::isnan(sum) && std::isnan(a) == std::isnan(b))
                return std::nullopt;
            memory.Store32(source + 12 + o, objects::SingleBits(sum));
        }
    }
    // The request says that this number counts, too
    if ((memory.Load32(location + 12) & 8) != 0)
        memory.Store32(source + 4, objects::FloatRegisterBits(memory.Load32(sound + 20)));
    return 1u;
})
