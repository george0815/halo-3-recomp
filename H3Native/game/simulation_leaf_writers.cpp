// Small functions of the simulation that call no others: memory for the physics library and for objects, a cache, and how
// things move that something else moves.
//
// Two ways to manage memory are found here. The first (pool_...) has blocks of a few fixed sizes: free ones of the same
// size form a list, so that getting one and giving it back is very fast. The second (offset_list_...) has blocks of any
// size, one after the other; they point to each other by their distance from the beginning, not by address.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    // More than this can't be right: then the original function handles it
    constexpr int32_t kMaxCount = 0x100000;

    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }

    // The result, unless a number isn't one (NaN): then the bits could be others than on the console, and there
    // is no value
    std::optional<double> Exact(double a, double b, double result)
    {
        // The usual case. The others are about "not a number", of which there are several kinds: ours could be
        // another one
        if (!std::isnan(result))
            return result;
        if (std::isnan(a) != std::isnan(b))
            return result;
        return std::nullopt;
    }
}

// Gives a number about one of the game's threads or devices. While the game is being closed it is taken from a
// copy.
//   In:  r3 record
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_STORES(8208B050, record_cached_byte_get, {
    constexpr uint32_t kRecords = 0x831401E8;  // the players at this console, 2512 bytes each
    constexpr uint32_t kCachedFlag = 0x83142B34;  // whether the copy can be used
    constexpr uint32_t kCache = 0x8319AE98;  // a copy, for looking it up faster
    constexpr uint32_t kRows = 0x82806461;  // a byte for each player, 72 bytes apart
    uint32_t record = ctx.r3.u32;
    StoreOverlay memory(stores);
    int32_t kind = int16_t(memory.Load16(record + 2));
    if (kind < 0 || kind >= 4)
        return 0u;
    // Which record is it? Its distance from the first, divided by 2512. The compiler has made a multiplication of
    // it, which is faster
    int32_t offset = int32_t(record - kRecords);
    int32_t high = int32_t((int64_t(offset) * int64_t(int32_t(0x342DA7F3))) >> 32);
    int32_t index = high >> 9;
    index += int32_t(uint32_t(index) >> 31);
    if (memory.Load8(kCachedFlag) != 0)
        return uint32_t(memory.Load8(kCache + uint32_t(index)));
    // Remember it for later
    uint8_t value = memory.Load8(kRows + uint32_t(index) * 72);
    memory.Store8(kCache + uint32_t(index), value);
    return uint32_t(value);
})

// Gives a block of memory back to the physics library's memory.
//   In:  r3 memory; r4 block; r5 size
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(822E0608, pool_free_block_push, {
    uint32_t pool = ctx.r3.u32, block = ctx.r4.u32;
    int32_t size = ctx.r5.s32;
    StoreOverlay memory(stores);
    // Which size? Small ones have a table by the byte, large ones by the kilobyte
    uint32_t sizeClass;
    if (size <= 512)
        sizeClass = uint32_t(int32_t(int8_t(memory.Load8(uint32_t(size) + pool + 2756))));
    else
        sizeClass = memory.Load32(((uint32_t((size - 1) >> 10) + 818) << 2) + pool);
    uint32_t used = (sizeClass + 832) << 2;
    uint32_t freed = (sizeClass + 0xE1373) << 2;
    uint32_t head = (sizeClass + 655) << 2;
    // One less is in use, one more is free
    uint32_t usedCount = memory.Load32(used + pool) - 1;
    uint32_t freedCount = memory.Load32(freed + pool) + 1;
    uint32_t first = memory.Load32(head + pool);
    memory.Store32(used + pool, usedCount);
    memory.Store32(freed + pool, freedCount);
    // The block goes to the head of the list of free ones
    memory.Store32(block, first);
    memory.Store32(head + pool, block);
    return pool;
})

namespace
{
    // Takes something out of a list in which the entries know their neighbors by how far away they are in memory.
    // (The code of offset_list_unlink)
    std::optional<uint32_t> OffsetListUnlink(StoreOverlay& memory, uint32_t owner, uint32_t r4)
    {
        // Before each block there are 16 bytes about it
        uint32_t offset = r4 - 16;
        uint32_t node = offset == 0 ? 0 : offset + owner;
        // So much more memory is free
        memory.Store32(owner + 44, memory.Load32(node + 0) + memory.Load32(owner + 44));
        uint32_t next = memory.Load32(node + 12);
        // The next one gets the previous one as its previous; if there is none, it is the end of the list that moves
        uint32_t first = next != 0 ? next + owner + 8 : owner + 52;
        memory.Store32(first, memory.Load32(node + 8));
        uint32_t previous = memory.Load32(node + 8);
        next = memory.Load32(node + 12);
        // And the other way round
        uint32_t second = previous != 0 ? previous + owner + 12 : owner + 56;
        memory.Store32(second, next);
        // Can't be right: let the original function handle it. (The check compares stores by address, so words
        // that partly overlap don't work either)
        const uint32_t at[3] = { owner + 44, first, second };
        for (uint32_t i = 0; i < 3; i++)
            for (uint32_t j = i + 1; j < 3; j++)
                if (at[i] != at[j] && (at[i] - at[j] < 4 || at[j] - at[i] < 4))
                    return std::nullopt;
        return owner;
    }
}

// Takes a block of memory out of the list of those in use: it is free now.
//   In:  r3 the memory; r4 the block's place in it
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82286040, offset_list_unlink, {
    StoreOverlay memory(stores);
    return OffsetListUnlink(memory, ctx.r3.u32, ctx.r4.u32);
})

// Deletes an object: gives its memory back, then its place in the list.
//   In:  r3 object
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(8231CF08, object_delete_with_offset_entry, {
    constexpr uint32_t kTlsPool = 8;
    constexpr uint32_t kTlsObjects = 168;
    uint32_t handle = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 96;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    uint32_t header = memory.Load32(memory.Load32(tls + kTlsObjects) + 68) + ((handle << 4) & 0x000FFFF0);
    uint32_t data = memory.Load32(header + 12);
    // Its memory
    if (data != 0)
    {
        uint32_t pool = memory.Load32(tls + kTlsPool);
        if (!OffsetListUnlink(memory, pool, data - pool))
            return std::nullopt;
        memory.Store32(header + 12, 0);
    }
    // Its place in the list
    uint32_t array = memory.Load32(tls + kTlsObjects);
    if (!cseries::DatumDeleteCall(memory, frame, 0x8231CF60, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64, array, handle))
        return std::nullopt;
    return array;
})

namespace
{
    // Works out the flags of a movement. (The code of motion_record_update_flags)
    std::optional<uint32_t> MotionRecordUpdateFlags(StoreOverlay& memory, uint32_t source, uint32_t out, uint32_t motion)
    {
        constexpr uint32_t kRealHundredth = 0x82058714;  // 0.01
        // Is it still the same thing that moves it?
        bool changed = memory.Load16(source + 36) != memory.Load16(motion + 80) || memory.Load16(source + 38) != memory.Load16(motion + 82);
        if (!changed)
        {
            // By Pythagoras, but without the root: has it moved by more than 10 cm since then?
            double d0 = Single(Real(memory, motion + 44) - Real(memory, motion + 56));
            double d1 = Single(Real(memory, motion + 52) - Real(memory, motion + 64));
            double d2 = Single(Real(memory, motion + 48) - Real(memory, motion + 60));
            double squared = Single(d1 * d1 + Single(d0 * d0));
            squared = Single(d2 * d2 + squared);
            if (squared > double(objects::LoadFloat(kRealHundredth)))
                memory.Store32(out + 0, memory.Load32(out + 0) | 4);
        }
        if (memory.Load8(source + 41) == 0)
            return source;
        // A push that was asked for from outside: add it, once
        for (uint32_t o = 0; o < 12; o += 4)
        {
            double a = Real(memory, motion + 248 + o), b = Real(memory, source + 12 + o);
            std::optional<double> sum = Exact(a, b, Single(a + b));
            if (!sum)
                return std::nullopt;
            memory.Store32(out + 88 + o, SingleBits(*sum));
        }
        memory.Store8(out + 84, 1);
        memory.Store8(source + 41, 0);
        return source;
    }
}

// Notes for the physics whether something that moves a body has jumped, and adds a push that was asked for.
//   In:  r3 what is known from the last tick; r4 result; r5 how it moves now
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(822DFB90, motion_record_update_flags, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    return MotionRecordUpdateFlags(memory, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
})

// Works out how fast something moves that others stand on (a lift), so that they move with it without lagging
// behind.
//   In:  r3 what is known from the last tick; r4 result {+12 speed}; r5 how it moves now {+44 where, +56 where
//        before, +68 how fast}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(822DF9E0, motion_record_extrapolate, {
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kTlsGameTime = 188;
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t source = ctx.r3.u32, out = ctx.r4.u32, motion = ctx.r5.u32, sp = ctx.r1.u32, frame = sp - 128;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.f30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.f31.u64);
    memory.Store32(frame, sp);
    std::optional<uint32_t> result = MotionRecordUpdateFlags(memory, source, out, motion);
    if (!result)
        return std::nullopt;
    bool nan = false;
    // When a number is "not a number", let the original function handle it
    auto check = [&](double value) {
        if (std::isnan(value))
            nan = true;
        return value;
    };
    auto load = [&](uint32_t address) { return check(Real(memory, address)); };
    uint32_t time = objects::TlsSlot(ctx, kTlsGameTime);
    // Seconds per tick and ticks per second
    double dt = load(time + 8);
    int64_t tickCount = int16_t(memory.Load16(time + 4));
    cseries::StoreRegister(memory, frame + 80, uint64_t(tickCount));
    double ticks = Single(double(tickCount));
    double vx = load(motion + 68), vy = load(motion + 72), vz = load(motion + 76);
    // Where it would be by its speed, less where it is: that is what is missing, for each second
    double y = check(Single(vy * dt + load(motion + 60)));
    double z = check(Single(vz * dt + load(motion + 64)));
    double x = check(Single(vx * dt + load(motion + 56)));
    y = check(Single(y - load(motion + 48)));
    z = check(Single(z - load(motion + 52)));
    // Half a tick, squared: a difference in speed below this doesn't count (see below)
    double halfStep = check(Single(dt * double(objects::LoadFloat(kRealHalf))));
    x = check(Single(x - load(motion + 44)));
    double limit = check(Single(halfStep * halfStep));
    // A second has this many ticks
    y = check(Single(y * ticks));
    z = check(Single(z * ticks));
    x = check(Single(x * ticks));
    // How much does this differ from its own speed?
    double ey = check(Single(y - vy)), ez = check(Single(z - vz)), ex = check(Single(x - vx));
    // Compare the squares: that saves a square root
    double squared = check(Single(ey * ey));
    squared = check(Single(ez * ez + squared));
    squared = check(Single(ex * ex + squared));
    if (nan)
        return std::nullopt;
    memory.Store32(frame + 84, SingleBits(y));
    memory.Store32(frame + 88, SingleBits(z));
    memory.Store32(frame + 80, SingleBits(x));
    // Nearly the same, or another kind of movement: then just copy it
    bool copy = squared < limit;
    if (!copy)
        copy = memory.Load16(motion + 80) != memory.Load16(source + 36) || memory.Load16(motion + 82) != memory.Load16(source + 38);
    // Only a little, or it is something new: take it as it is
    if (copy)
    {
        uint32_t a = memory.Load32(frame + 80), b = memory.Load32(frame + 84), c = memory.Load32(frame + 88);
        memory.Store32(out + 12, a);
        memory.Store32(out + 16, b);
        memory.Store32(out + 20, c);
    }
    else
    {
        // Too much: go only a part of the way. The scale turns the whole way into just the part that is allowed in this
        // tick
        double length = check(Single(std::sqrt(squared)));
        double scale = check(Single(halfStep / check(Single(length * dt))));
        double px = check(Single(scale * ex)), py = check(Single(ey * scale)), pz = check(Single(ez * scale));
        // New place = old place + that part, for x, y and z. A number that isn't valid is left to the original
        double ox = check(Single(load(motion + 68) + px));
        if (nan)
            return std::nullopt;
        memory.Store32(out + 12, SingleBits(ox));
        // The same for y
        double oy = check(Single(load(motion + 72) + py));
        if (nan)
            return std::nullopt;
        memory.Store32(out + 16, SingleBits(oy));
        // And for z
        double oz = check(Single(load(motion + 76) + pz));
        if (nan)
            return std::nullopt;
        memory.Store32(out + 20, SingleBits(oz));
    }
    // Remember it for the next tick
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(source + 24 + o, memory.Load32(motion + 68 + o));
    memory.Store16(source + 36, memory.Load16(motion + 80));
    memory.Store16(source + 38, memory.Load16(motion + 82));
    return *result;
})

// Gives how far a number is between two others, 0 to 1, on something that repeats like a clock ("from 11 to 2").
//   In:  f1 number; f2 from; f3 to; f4 after how much it repeats; r7 where to put it
//   Out: r3 = 1, or 0 when it isn't between them
// (name unconfirmed)
H3_REPLACE_STORES(8228FA80, range_fraction_wrapped, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    uint32_t out = ctx.r7.u32;
    double x = ctx.f1.f64, low = ctx.f2.f64, high = ctx.f3.f64, period = ctx.f4.f64;
    StoreOverlay memory(stores);
    double zero = double(objects::LoadFloat(kRealZero));
    uint32_t oneBits = objects::FloatRegisterBits(objects::Load32(kRealOne));
    uint32_t zeroBits = objects::FloatRegisterBits(objects::Load32(kRealZero));
    uint32_t result = 0;
    bool clamp = true;
    // Past the end and on from the beginning, like "from 11 to 2"
    if (low > high)
    {
        // The range goes over the end: its length is the part up to the end plus the part after the beginning
        double span = Single(period - low);
        double total = Single(span + high);
        std::optional<double> numerator;
        // In which of the two parts is x? In neither: it is outside the range
        if (!(x < low))
            numerator = Single(x - low);
        else if (!(x > high))
            numerator = Single(span + x);
        if (numerator)
        {
            // How far through the range x is, from 0 to 1
            double fraction = Single(*numerator / total);
            memory.Store32(out, SingleBits(fraction));
            result = 1;
        }
    }
    else if (!(x < low) && !(x > high))
    {
        double span = Single(high - low);
        result = 1;
        // From and to are the same
        if (!(span > zero))
        {
            memory.Store32(out, oneBits);
            memory.Store32(out, oneBits);
            clamp = false;
        }
        else
            memory.Store32(out, SingleBits(Single(Single(x - low) / span)));
    }
    if (!clamp)
        return result;
    // Between 0 and 1
    double value = Real(memory, out);
    if (!(value > zero))
        memory.Store32(out, zeroBits);
    else if (!(value < double(objects::LoadFloat(kRealOne))))
        memory.Store32(out, oneBits);
    else
        memory.Store32(out, objects::FloatRegisterBits(memory.Load32(out)));
    return result;
})

namespace
{
    // A stored number, times a factor. False when a number isn't one (NaN)
    bool ScaleReal(StoreOverlay& memory, uint32_t address, double scale)
    {
        double value = Real(memory, address);
        // Read, multiply, write back
        std::optional<double> product = Exact(value, scale, Single(value * scale));
        if (!product)
            return false;
        memory.Store32(address, SingleBits(*product));
        return true;
    }
}

// Multiplies certain numbers of a list, for the physics.
//   In:  r3 numbers; r4 which ones {how many, address of their places}; f1 by what
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82289B90, reals_scale_indexed, {
    // In this mode the console makes very small numbers 0, and we don't: let the original function handle it
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t reals = ctx.r3.u32;
    double scale = ctx.f1.f64;
    StoreOverlay memory(stores);
    // The list comes in a register: its upper half says how many, its lower half where they are. The original stores
    // it on the stack and reads both from there
    cseries::StoreRegister(memory, ctx.r1.u32 + 24, ctx.r4.u64);
    int32_t count = int32_t(memory.Load32(ctx.r1.u32 + 24));
    uint32_t indices = memory.Load32(ctx.r1.u32 + 28);
    // So many can't be right
    if (count > kMaxCount)
        return std::nullopt;
    // Multiply each of them. An address has 4 bytes per number
    for (int32_t i = 0; i < count; i++)
        if (!ScaleReal(memory, reals + (memory.Load32(indices + 4 * uint32_t(i)) << 2), scale))
            return std::nullopt;
    return reals;
})

// Puts six numbers of a symmetric matrix into a larger one, each a certain distance after the other, and multiplies
// them.
//   In:  r3 six numbers; r4 where to; r5 the first place; r6 distance; f1 for the 2nd, 3rd and 6th; f2 for the
//        others
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82289C58, reals_scatter_scaled, {
    // In this mode the console makes very small numbers 0, and we don't: let the original function handle it
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t reals = ctx.r3.u32, out = ctx.r4.u32, start = ctx.r5.u32, stride = ctx.r6.u32;
    StoreOverlay memory(stores);
    cseries::StoreRegister(memory, ctx.r1.u32 - 8, ctx.r31.u64);
    // Where the k-th number goes
    auto slot = [&](uint32_t k) { return out + ((k * stride + start) << 2); };
    // First copy all six
    for (uint32_t k = 0; k < 6; k++)
        memory.Store32(slot(k), objects::FloatRegisterBits(memory.Load32(reals + 4 * k)));
    // Then multiply them: three by one number, and three by the other, in the original's order
    for (uint32_t k : { 1u, 5u, 2u })
        if (!ScaleReal(memory, slot(k), ctx.f1.f64))
            return std::nullopt;
    for (uint32_t k : { 0u, 4u, 3u })
        if (!ScaleReal(memory, slot(k), ctx.f2.f64))
            return std::nullopt;
    return reals;
})

// Gets a block of memory from the physics library's memory.
//   In:  r3 memory; r4 size, 8192 at most
//   Out: r3 = block, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_STORES(82103AE8, pool_block_allocate, {
    uint32_t pool = ctx.r3.u32, sp = ctx.r1.u32;
    int32_t size = ctx.r4.s32;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    const PPCRegister* saved[] = { &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
    for (int n = 24; n <= 31; n++)
        cseries::StoreRegister(memory, sp - 8 * uint32_t(33 - n), saved[n - 24]->u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    if (size > 8192)
        return 0u;
    // Which size? Small ones have a table by the byte, large ones by the kilobyte
    uint32_t sizeClass;
    if (size <= 512)
        sizeClass = uint32_t(int32_t(int8_t(memory.Load8(uint32_t(size) + pool + 2756))));
    else
        sizeClass = memory.Load32(((uint32_t((size - 1) >> 10) + 818) << 2) + pool);
    // Each size has its counts and its list of free blocks in the pool. Here is where this size keeps them
    uint32_t used = ((sizeClass + 832) << 2) + pool;
    uint32_t head = ((sizeClass + 655) << 2) + pool;
    uint32_t freed = ((sizeClass + 0xE1373) << 2) + pool;
    uint32_t carved = ((sizeClass + 0xE1362) << 2) + pool;
    // One more block of this size is in use
    memory.Store32(used, memory.Load32(used) + 1);
    // Is there a free one of this size? Take the first
    uint32_t block = memory.Load32(head);
    if (block != 0)
    {
        memory.Store32(head, memory.Load32(block));
        memory.Store32(freed, memory.Load32(freed) - 1);
        return block;
    }
    constexpr uint32_t kPagesLow = 0x384D80, kPagesHigh = 0x384D84;
    uint32_t blockSize = memory.Load32(((sizeClass + 672) << 2) + pool);
    uint32_t usedAfter;
    // Small ones are cut from a page of 8 KB
    if (size <= 512)
    {
        uint32_t cursor = memory.Load32(pool + 2616) + blockSize;
        // The page is full: begin a new one, if there is any left (450 in all)
        if (cursor > memory.Load32(pool + 2612))
        {
            // Two counters share the pages of the pool; together they can't pass 450
            uint32_t pages = memory.Load32(pool + kPagesLow);
            if (int32_t(memory.Load32(pool + kPagesHigh) + pages) >= 450)
                return 0u;
            // Each page is 8,192 bytes; the last 64 aren't used for blocks
            uint32_t page = ((pages << 13) & 0xFFFFE000u) + pool + 3408;
            uint32_t total = memory.Load32(pool + 3304) + 1;
            memory.Store32(pool + kPagesLow, pages + 1);
            memory.Store32(pool + 3304, total);
            memory.Store32(pool + 2608, page);
            memory.Store32(pool + 2616, page);
            memory.Store32(pool + 2612, page + 8128);
        }
        // Cut the block from the page: the next one begins right after it
        block = memory.Load32(pool + 2616);
        cursor = block + blockSize;
        memory.Store32(pool + 2616, cursor);
        usedAfter = memory.Load32(used);
        // Cut a few more at once, and put them into the list of free ones. How much has been cut in this round
        uint32_t running = blockSize;
        for (uint32_t steps = 0;; steps++)
        {
            // Stop after 512 bytes or more, when a multiple of 256 is reached...
            if (int32_t(running) >= 512 && (running & 0xFF) == 0)
                break;
            // ...or when the room for new blocks is used up
            if (!(cursor + blockSize < memory.Load32(pool + 2612)))
                break;
            // This many can't be right: let the original function handle it
            if (steps > 0x10000)
                return std::nullopt;
            // The new block goes to the front of the list of free ones: its first word points at the one that was the
            // first. The counts of blocks in use, cut and free change with it. Reads and writes are in the original's
            // order, because the counts can lie next to each other
            uint32_t usedNow = memory.Load32(used) - 1;
            uint32_t first = memory.Load32(head);
            uint32_t carvedNow = memory.Load32(carved) + 1;
            // One less in use, one more that was cut off and is free
            memory.Store32(used, usedNow);
            uint32_t freedNow = memory.Load32(freed) + 1;
            running += blockSize;
            memory.Store32(carved, carvedNow);
            memory.Store32(freed, freedNow);
            // It goes to the front of the list: its first word points to the one that was first before
            memory.Store32(cursor, first);
            memory.Store32(head, cursor);
            // On to where the next block begins
            cursor = memory.Load32(pool + 2616) + blockSize;
            memory.Store32(pool + 2616, cursor);
        }
    }
    else
    {
        // Large ones have a page of their own, taken from the other end
        uint32_t high = memory.Load32(pool + kPagesHigh);
        // The small pages grow from one end and the large ones from the other. All 450 are taken:
        // there is no memory left
        if (int32_t(memory.Load32(pool + kPagesLow) + high) >= 450)
            return 0u;
        uint32_t total = memory.Load32(pool + 3304) + 1;
        high += 1;
        memory.Store32(pool + kPagesHigh, high);
        memory.Store32(pool + 3304, total);
        usedAfter = memory.Load32(used);
        // A page has 8192 bytes
        block = pool - ((high << 13) & 0xFFFFE000u) + 0x384D50;
        uint32_t at = block + blockSize;
        // Cut the rest of the page too, and put it into the list of free ones
        if (int32_t(blockSize) < 8192)
        {
            // How much of the page (8192 bytes) has been cut
            uint32_t offset = blockSize;
            for (uint32_t steps = 0;; steps++)
            {
                if (steps > 0x10000)
                    return std::nullopt;
                uint32_t carvedNow = memory.Load32(carved) + 1;
                uint32_t freedNow = memory.Load32(freed) + 1;
                // The same as above: put it to the front of the list, and count it
                offset += blockSize;
                uint32_t usedNow = memory.Load32(used) - 1;
                uint32_t first = memory.Load32(head);
                memory.Store32(carved, carvedNow);
                memory.Store32(freed, freedNow);
                memory.Store32(used, usedNow);
                // The first word of a free block points to the next free block
                memory.Store32(at, first);
                memory.Store32(head, at);
                at += blockSize;
                if (!(int32_t(offset) < 8192))
                    break;
            }
        }
    }
    // The block that the caller gets counts as in use
    memory.Store32(used, usedAfter);
    memory.Store32(carved, memory.Load32(carved) + 1);
    return block;
})

namespace
{
    // Puts something into a table for looking it up faster. The original calls a function for this
    // (hashed_cache_insert), which leaves some registers on the stack; so do we
    uint32_t HashedCacheInsert(StoreOverlay& memory, uint32_t kind, uint32_t key, uint32_t sp, uint32_t lr, uint64_t r29, uint64_t r30,
        uint64_t r31)
    {
        constexpr uint32_t kCache = 0x82EE94E0;  // a store of blocks to give out
        constexpr uint32_t kCount = 0x19800, kCursor = 0x19804;
        // The original leaves its registers on the stack; so do we
        cseries::StoreRegister(memory, sp - 32, r29);
        cseries::StoreRegister(memory, sp - 24, r30);
        cseries::StoreRegister(memory, sp - 16, r31);
        memory.Store32(sp - 8, lr);
        // How the processor shifts: 32 places or more give 0
        auto slw = [&](uint32_t shift) { return (shift & 0x20) ? 0u : key << (shift & 0x1F); };
        auto srw = [&](uint32_t shift) { return (shift & 0x20) ? 0u : key >> (shift & 0x1F); };
        uint32_t cursor = memory.Load32(kCache + kCursor);
        int32_t count = int32_t(memory.Load32(kCache + kCount));
        uint32_t a = srw(kind + 12) | slw(kind + 20);
        uint32_t b = srw(kind + 24) | slw(kind + 8);
        uint32_t c = slw(kind + 36) | slw(kind - 4);
        // From the key to one of 4096 lists: mixed so that similar keys land in different ones
        uint32_t bucket = (a + b + c + key) & 0xFFF;
        uint32_t entry = cursor * 12 + kCache + 8192;
        auto entryAt = [](int32_t index, uint32_t offset) { return uint32_t(index) * 12 + kCache + offset; };
        // All 512 places are taken: the oldest has to go
        bool evicted = count == 512;
        if (evicted)
        {
            // Take it out of its list The one before now points to the one after. With none before, the list itself
            // begins with the one after
            int32_t previous = int16_t(memory.Load16(entry + 10));
            if (previous != -1)
                memory.Store16(entryAt(previous, 8200), memory.Load16(entry + 8));
            else
                memory.Store16((uint32_t(int32_t(int16_t(memory.Load16(entry + 6)))) << 1) + kCache, memory.Load16(entry + 8));
            // The other way round too: the one after now points back to the one before
            int32_t next = int16_t(memory.Load16(entry + 8));
            if (next != -1)
                memory.Store16(entryAt(next, 8202), memory.Load16(entry + 10));
            // The entry itself is empty now
            memory.Store32(entry + 0, 0xFFFFFFFF);
            memory.Store32(entry + 4, 0xFFFFFFFF);
            memory.Store32(entry + 8, 0xFFFFFFFF);
        }
        else
            memory.Store32(kCache + kCount, uint32_t(count + 1));
        uint16_t self = uint16_t(cursor);
        // The new one goes to the head of its list
        int32_t head = int16_t(memory.Load16((bucket << 1) + kCache));
        // What it is found by, its kind, which list it is in, and nothing before it
        memory.Store32(entry + 0, key);
        memory.Store16(entry + 4, uint16_t(kind));
        memory.Store16(entry + 6, uint16_t(bucket));
        memory.Store16(entry + 10, 0xFFFF);
        memory.Store16(entry + 8, uint16_t(head));
        memory.Store16((bucket << 1) + kCache, self);
        // The one that was first comes after it now
        if (head != -1)
            memory.Store16(entryAt(head, 8202), self);
        uint32_t result = cursor * 176 + kCache + 14336;
        // Next time the next place; after 511 comes 0
        int32_t next = int32_t(memory.Load32(kCache + kCursor)) + 1;
        int32_t quotient = next >> 9;
        if (next < 0 && (next & 0x1FF) != 0)
            quotient += 1;
        memory.Store32(kCache + kCursor, uint32_t(next - (quotient << 9)));
        if (evicted)
        {
            memory.Store32(entry + 4, memory.Load32(entry + 4));
            memory.Store32(entry + 8, memory.Load32(entry + 8));
        }
        return result;
    }
}

// Makes a place in a cache for something that was worked out, so that it needn't be done again.
//   In:  r3 and r4 the key: what it is about
//   Out: r3 = the place (176 bytes)
// (name unconfirmed)
H3_REPLACE_STORES(82260350, hashed_cache_insert, {
    StoreOverlay memory(stores);
    return HashedCacheInsert(memory, ctx.r3.u32, ctx.r4.u32, ctx.r1.u32, uint32_t(ctx.lr), ctx.r29.u64, ctx.r30.u64, ctx.r31.u64);
})

// Looks for something in a cache, and makes a place for it when it isn't there.
//   In:  r3 and r4 the key: what it is about; r5 where to put the place
//   Out: r3 = 1 found, 0 new
// (name unconfirmed)
H3_REPLACE_STORES(821042E0, hashed_cache_find_or_insert, {
    constexpr uint32_t kCache = 0x82EE94E0;  // a store of blocks to give out
    constexpr uint32_t kMaxChain = 4096;
    uint32_t kind = ctx.r3.u32, key = ctx.r4.u32, out = ctx.r5.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    cseries::StoreRegister(memory, sp - 32, ctx.r29.u64);
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    // How the processor shifts: 32 places or more give 0
    auto slw = [&](uint32_t shift) { return (shift & 0x20) ? 0u : key << (shift & 0x1F); };
    auto srw = [&](uint32_t shift) { return (shift & 0x20) ? 0u : key >> (shift & 0x1F); };
    uint32_t a = srw(kind + 12) | slw(kind + 20);
    uint32_t b = srw(kind + 24) | slw(kind + 8);
    uint32_t c = slw(kind + 36) | slw(kind - 4);
    // From the key to one of 4096 lists, as above
    uint32_t bucket = (a + b + c + key) & 0xFFF;
    int32_t index = int16_t(memory.Load16((bucket << 1) + kCache));
    // Go through that list
    for (uint32_t steps = 0; index != -1; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        uint32_t entry = uint32_t(index) * 12 + kCache + 8192;
        // This is the one: give out where its data is (176 bytes each)
        if (memory.Load32(entry + 0) == key && int32_t(int16_t(memory.Load16(entry + 4))) == int32_t(kind))
        {
            memory.Store32(out, uint32_t(index) * 176 + kCache + 14336);
            return 1u;
        }
        index = int16_t(memory.Load16(entry + 8));
    }
    // It isn't in there yet: put it in
    uint32_t result = HashedCacheInsert(memory, kind, key, frame, 0x821043C0, ctx.r3.u64 - 4, ctx.r5.u64, 0);
    memory.Store32(out, result);
    return 0u;
})

// Puts a block of memory into the list of those in use, between two others.
//   In:  r3 the memory; r4 block; r5 size; r8 the one before it, or 0; r9 the one after it, or 0
//   Out: r3 = the record about it
// (name unconfirmed)
H3_REPLACE_STORES(822861E8, offset_list_insert, {
    constexpr uint32_t kTimeStampBundleImport = 0x82000630;  // where the system keeps its clock: at +16 of it, the time in milliseconds
    constexpr uint32_t kTickCount = 16;
    uint32_t owner = ctx.r3.u32, block = ctx.r4.u32, previous = ctx.r8.u32, next = ctx.r9.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    const PPCRegister* saved[] = { &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
    for (uint32_t i = 0; i < 7; i++)
        cseries::StoreRegister(memory, sp - 64 + 8 * i, saved[i]->u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 144, sp);
    // For finding mistakes there can be another record before it: with "head" and the time
    bool debug = memory.Load8(owner + 63) != 0;
    uint32_t node = debug ? block + 16 : block;
    if (debug && block != 0)
    {
        memory.Store32(block + 4, 0);
        memory.Store32(block + 8, 0);
        memory.Store32(block + 0, 0x68656164);
        memory.Store32(block + 12, memory.Load32(memory.Load32(kTimeStampBundleImport) + kTickCount));
    }
    // Its size, and the distances of its neighbours from the beginning
    memory.Store32(node + 0, ctx.r5.u32);
    memory.Store32(node + 8, previous != 0 ? previous - owner : 0);
    memory.Store32(node + 12, next != 0 ? next - owner : 0);
    // Its neighbours point to it. If there is none, it is the first or the last
    uint32_t offset = node - owner;
    if (next == 0)
        memory.Store32(owner + 52, offset);
    else
        memory.Store32(next + 8, offset);
    if (previous == 0)
        memory.Store32(owner + 56, offset);
    else
        memory.Store32(previous + 12, offset);
    // Can't be right: let the original function handle it. (Words that partly overlap)
    std::vector<uint32_t> at = { node + 0, node + 8, node + 12, next == 0 ? owner + 52 : next + 8, previous == 0 ? owner + 56 : previous + 12 };
    if (debug && block != 0)
        at.insert(at.end(), { block + 0, block + 4, block + 8, block + 12 });
    for (size_t i = 0; i < at.size(); i++)
        for (size_t j = i + 1; j < at.size(); j++)
            if (at[i] != at[j] && (at[i] - at[j] < 4 || at[j] - at[i] < 4))
                return std::nullopt;
    return node;
})
