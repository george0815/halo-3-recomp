// Several functions that have to do with time or with small tables: how far loading has come, values that scripts change
// slowly, flashes that fade out, a script's thread that goes on.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::GuestStores;
    using h3::native::cseries::StoreOverlay;
    using objects::FloatRegisterBits;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kGameTime = 188;   // TLS 188: +4 s16 ticks per second, +12 game time
    constexpr uint32_t kFades = 300;      // TLS 300: 32 20-byte entries, keys at +640
    constexpr uint32_t kScriptThreads = 108;  // TLS 108: the threads that run the level's scripts, 1316 bytes each
    constexpr uint32_t kSurfaceSet = 116; // TLS 116: a table index
    constexpr uint32_t kScriptThreadBytes = 1316;

    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealEpsilon = 0x8202490C;  // 0.0001
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kRealTen = 0x82022850;  // 10.0
    constexpr uint32_t kRealOneAndHalf = 0x82026484;  // 1.5
    constexpr uint32_t kRealRadiusSquared = 0x82000A10;  // 2.25
    constexpr uint32_t kRealQuantizeScale = 0x82000A80;  // 65535.0
    constexpr uint32_t kLoadingGlobals = 0x829DC200;  // what is being loaded: the level, and how far
    constexpr uint32_t kLoadingSource = 0x8275DE6C;  // what is being loaded, and from where
    constexpr uint32_t kCameraGlobals = 0x828C3FF0;  // what some particle systems are drawn with
    constexpr uint32_t kVectorZero = 0x8203AA90;  // (0, 0, 0)
    constexpr uint32_t kVectorForward = 0x8203AACC;  // (1, 0, 0): forward
    constexpr uint32_t kVectorUpAxis = 0x8203AAD8;  // (0, 1, 0): left
    constexpr uint32_t kVectorDown = 0x8203AB18;  // (0, 0, -1): down
    constexpr uint32_t kScriptParts = 0x827EA8E0;  // the address of the scripts' parts, 24 bytes each
    constexpr uint32_t kStructureGlobals = 0x827CFF08;  // the level's definition (the "scenario")
    constexpr uint32_t kTagTable = 0x827CFF0C;  // the tag table: 8 bytes for each definition, +4 where it is
    constexpr uint32_t kSurfaceTables = 0x827CF608;  // where the shape of each part of the level is, for bumping into (256 bytes for each thread)
    constexpr uint32_t kFetchedPlane = 0x827E8C48;  // the plane that was fetched last

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
    float FloatFromBits(uint32_t bits)
    {
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }
    uint32_t Tls(const PPCContext& ctx, uint32_t slot) { return objects::TlsSlot(ctx, slot); }

    // Keeps a number between 0 and 1. "Not a number" (NaN) becomes 0
    double ClampUnit(double x, double zero, double one)
    {
        // "Not a number" becomes 0
        if (x > zero)
            return x < one ? x : one;
        return zero;
    }

    // What the original function leaves on the stack: its registers from "first" on, and the return address
    void SaveGprLr(GuestStores& stores, const PPCContext& ctx, int first)
    {
        const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
            &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        for (int n = first; n <= 31; n++)
            stores.Store64(ctx.r1.u32 - 8 * uint32_t(33 - n), registers[n - 14]->u64);
        stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }
}

// Gives how far loading a level has come, 0 to 1.
//   In:  r3 where to put it, or 0
//   Out: r3 = 1, or 0 when nothing is loaded
// (name unconfirmed)
H3_REPLACE_STORES(821F5280, loading_progress_get, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t out = ctx.r3.u32, sp = ctx.r1.u32;
    double zero = Real(kRealZero), one = Real(kRealOne);
    double value = zero;
    uint32_t result = 0;
    // 0: nothing is loaded. Below 15: it has only begun
    int32_t state = int32_t(objects::Load32(kLoadingGlobals + 12320));
    if (state == 0)
    {
        result = objects::Load8(kLoadingGlobals + 12876) != 0 ? 1u : 0u;
    }
    else
    {
        if (state >= 15)
        {
            if (objects::Load8(kLoadingSource + 21) != 0)
            {
                // How much of how much. The original leaves the numbers on the stack; so do we
                uint32_t done = objects::Load32(kLoadingSource + 8);
                uint32_t total = objects::Load32(kLoadingGlobals + 12308);
                stores.Store64(sp - 16, done);
                stores.Store64(sp - 8, total);
                double a = Single(double(int64_t(done))), b = Single(double(int64_t(total)));
                value = Single(a / b);
            }
            else
            {
                value = one;
            }
        }
        result = 1;
        // Keep the result between 0 and 1, and give it only to a caller that wants it
        value = ClampUnit(value, zero, one);
    }
    if (out != 0)
        stores.Store32(out, SingleBits(value));
    return result;
})

// Gives a number of an object (for its looks) that a script changes slowly from one value to another.
//   In:  r3 object; r4 name; r5 where to put the number; r6 where to put its place in the table
//   Out: r3 = 1, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_STORES(8232FF10, fade_value_get, {
    uint32_t sp = ctx.r1.u32, outReal = ctx.r5.u32, outIndex = ctx.r6.u32;
    int32_t key = ctx.r3.s32, owner = ctx.r4.s32;
    // The original leaves its registers on the stack; so do we
    stores.Store64(sp - 16, ctx.r30.u64);
    stores.Store64(sp - 8, ctx.r31.u64);
    StoreOverlay memory(stores);
    memory.Store32(outIndex, 0xFFFFFFFF);
    if (key == -1)
        return 0u;
    uint32_t table = memory.Load32(memory.Load32(ctx.r13.u32) + kFades);
    // There are 32 places at most
    for (uint32_t i = 0; i < 32; i++)
    {
        // Is it this one, and does it belong to the caller's thing?
        if (int32_t(memory.Load32(table + 640 + 4 * i)) != key || int32_t(memory.Load32(table + 20 * i)) != owner)
            continue;
        // When did it begin, how long does it take, from which value to which?
        uint32_t tick = memory.Load32(memory.Load32(memory.Load32(ctx.r13.u32) + kGameTime) + 12);
        uint32_t entry = table + 20 * i;
        uint32_t start = memory.Load32(entry + 12);
        uint32_t fromBits = memory.Load32(entry + 4);
        int32_t ticks = int32_t(memory.Load32(entry + 16));
        uint32_t toBits = memory.Load32(entry + 8);
        // How many ticks have gone by since then?
        int32_t elapsed = int32_t(tick - start);
        // It is over: the last value
        if (elapsed >= ticks || ticks == 0)
        {
            memory.Store32(outReal, FloatRegisterBits(toBits));
            memory.Store32(outIndex, i);
            return 1u;
        }
        if (ppc::FlushModeOn())
            return std::nullopt;
        // Still under way: a value between the first and the last
        float from = FloatFromBits(fromBits), to = FloatFromBits(toBits);
        if (!std::isfinite(from) || !std::isfinite(to) || std::fabs(from) > 1e30f || std::fabs(to) > 1e30f)
            return std::nullopt;
        double span = Single(double(to) - double(from));
        memory.Store32(outIndex, i);
        stores.Store64(sp - 32, uint64_t(int64_t(elapsed)));
        stores.Store64(sp - 24, uint64_t(int64_t(ticks)));
        // What part of the time is over? Just as far it is between both values
        double fraction = Single(Single(double(int64_t(elapsed))) / Single(double(int64_t(ticks))));
        memory.Store32(outReal, SingleBits(fraction * span + double(from)));
        return 1u;
    }
    return 0u;
})

// Finds an earlier hit of the same kind near this one, so that both can be handled together; or notes a new one.
//   In:  r3 table (8 at most, 52 bytes each, +416 how many); r4 hit
//   Out: r3 = its place, or -1 when the table is full
// (name unconfirmed)
H3_REPLACE_STORES(8233DEA8, keyed_record_find_or_add, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    SaveGprLr(stores, ctx, 29);
    uint32_t table = ctx.r3.u32, record = ctx.r4.u32;
    StoreOverlay memory(stores);
    // The table has room for eight records
    int32_t count = int32_t(memory.Load32(table + 416));
    if (count > 8)
        return std::nullopt;
    if (count > 0)
    {
        // Look for a record with the same key that is also close enough
        uint32_t key = memory.Load32(record + 0);
        double limit = Real(kRealRadiusSquared);
        for (int32_t i = 0; i < int32_t(memory.Load32(table + 416)); i++)
        {
            uint32_t entry = table + 52 * uint32_t(i);
            if (memory.Load32(entry + 0) != key)
                continue;
            // Is it the same kind from the same one?
            bool same = true;
            for (uint32_t b = 0; b < 12 && same; b++)
                same = memory.Load8(entry + 4 + b) == memory.Load8(record + 8 + b);
            if (!same || memory.Load8(entry + 16) != memory.Load8(record + 136))
                continue;
            // And is it less than 1.5 away? Compare the squares: that saves a square root
            double dz = Single(Real(memory, entry + 32) - Real(memory, record + 44));
            double dx = Single(Real(memory, entry + 24) - Real(memory, record + 36));
            double dy = Single(Real(memory, entry + 28) - Real(memory, record + 40));
            dz = Single(dz * dz);
            double d = Single(dx * dx + dz);
            d = Single(dy * dy + d);
            if (!(d < limit))
                continue;
            // And did it hit the same part?
            int32_t halves = int32_t(memory.Load32(entry + 48));
            // There is room for four parts, so a larger number can't be right
            if (halves > 4)
                return std::nullopt;
            int32_t j = 0;
            if (halves > 0)
            {
                int32_t wanted = int16_t(memory.Load16(record + 32));
                for (; j < halves; j++)
                    if (int16_t(memory.Load16(entry + 40 + 2 * uint32_t(j))) == wanted)
                        break;
            }
            // It is in the list: this is the entry
            if (j != int32_t(memory.Load32(entry + 48)))
                return uint32_t(i);
        }
    }
    // New: is there room for it?
    if (count >= 8)
        return 0xFFFFFFFFu;
    memory.Store32(table + 416, uint32_t(count + 1));
    memory.Store32(table + 52 * uint32_t(count) + 20, 0);
    return uint32_t(count);
})

// Makes a point smaller, to send or save it: instead of three reals, how far it is in a box, 0 to 65535 each.
//   In:  r3 where to put it (three times 16 bits); r4 box {smallest and largest x, y, z}; r5 point
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82335F20, point_quantize_in_box, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t out = ctx.r3.u32, box = ctx.r4.u32, point = ctx.r5.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    double extent[3];
    for (uint32_t k = 0; k < 3; k++)
        // How large is the box?
        extent[k] = Single(Real(memory, box + 8 * k + 4) - Real(memory, box + 8 * k));
    memory.Store16(out + 4, 0);
    memory.Store16(out + 2, 0);
    memory.Store16(out + 0, 0);
    double scale = Real(kRealQuantizeScale);
    double zero = Real(kRealZero), one = Real(kRealOne);
    // For x, y and z: where in the box is the point, from 0 to 1? A box that is flat in this direction gives 0
    for (uint32_t k = 0; k < 3; k++)
    {
        if (!(extent[k] > zero))
            continue;
        double low = Real(memory, box + 8 * k);
        double inverse = Single(one / extent[k]);
        double d = Single(Real(memory, point + 4 * k) - low);
        // 0 at one side, 1 at the other; not outside
        double t = Single(inverse * d);
        double f;
        if (t > zero && !(Single(d * inverse) < one))
            f = one;
        else
            f = Single(inverse * d) > zero ? Single(inverse * d) : zero;
        int64_t n = ppc::Fctidz(Single(f * scale));
        // The original leaves the number on the stack; so do we
        stores.Store64(sp - 16, uint64_t(n));
        memory.Store16(out + 2 * k, uint16_t(uint64_t(n)));
    }
    return out;
})

// Lets two values (a flash on a shield, for example) fade out. Each first stays for a while and then goes down.
//   In:  r3 definition {+48 how long the first stays, +52 how long it takes to fade, +56 and +60 the same for the
//        second}, or 0; r4 1 end the first now; r5 and r6 the values; r7 counter in ticks, -1 when it is over
//   Out: r3 = 1, or 0 when it is over
// (name unconfirmed)
H3_REPLACE_STORES(82338E98, decay_counters_step, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t rates = ctx.r3.u32, first = ctx.r5.u32, second = ctx.r6.u32, counter = ctx.r7.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    int32_t current = int8_t(memory.Load8(counter));
    if (current == -1)
        return 0u;
    double zero = Real(kRealZero), two = Real(kRealTwo);
    double rateFirst = zero, stepFirst = two, rateSecond = two, stepSecond = two;
    // Else the usual times
    if (rates != 0)
    {
        rateFirst = Real(memory, rates + 48);
        stepFirst = Real(memory, rates + 52);
        rateSecond = Real(memory, rates + 56);
        stepSecond = Real(memory, rates + 60);
    }
    if (std::isinf(stepFirst) || std::isinf(stepSecond) || std::isinf(Real(memory, first)) || std::isinf(Real(memory, second)))
        return std::nullopt;
    // One more tick; it stops at 127, because it is only a byte
    int32_t next = current + 1;
    if (next > 127)
        next = 127;
    memory.Store8(counter, uint8_t(next));
    double epsilon = Real(kRealEpsilon), half = Real(kRealHalf), one = Real(kRealOne);
    auto step = [&](uint32_t value, double rate, double decay) {
        // At 0 it stays at 0
        if (!(Real(memory, value) > zero))
            return;
        int32_t tps = int16_t(memory.Load16(Tls(ctx, kGameTime) + 4));
        int32_t count = int8_t(memory.Load8(counter));
        stores.Store64(sp - 16, uint64_t(int64_t(tps)));
        double ticks = Single(double(int64_t(tps)));
        // Seconds times ticks per second, plus a half to round to the nearest. Still in the first part?
        int32_t limit = ppc::Fctiwz(Single(ticks * rate + half));
        stores.Store32(sp - 16, uint32_t(limit));
        if (count < limit)
            return;
        if (!(decay > epsilon))
        {
            memory.Store32(value, SingleBits(zero));
            return;
        }
        // So much less in each tick, but never below 0
        double f = Single(ticks * decay);
        double v = Real(memory, value);
        f = Single(one / f);
        f = Single(v - f);
        memory.Store32(value, SingleBits(f));
        if (f < zero)
            f = zero;
        memory.Store32(value, SingleBits(f));
    };
    // Both values go down, each at its own speed
    step(first, rateFirst, stepFirst);
    step(second, rateSecond, stepSecond);
    // Is one of them still above 0? Then the caller has to go on with it
    if (ctx.r4.u8 != 0)
        memory.Store32(first, SingleBits(zero));
    else if (Real(memory, first) != zero)
        return 1u;
    if (Real(memory, second) != zero)
        return 1u;
    // Both are 0: it is over
    memory.Store8(counter, 0xFF);
    return 1u;
})

// Sets the numbers that some particle systems are drawn with back to the usual ones: three directions, a place, and sizes.
//   In:  r3 the settings of the particle system {+64 its size}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8223BC40, particle_draw_globals_reset, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    SaveGprLr(stores, ctx, 27);
    StoreOverlay memory(stores);
    uint32_t g = kCameraGlobals;
    memory.Store32(g + 0, FloatRegisterBits(objects::Load32(kRealOne)));
    // Down, the two other directions, and the place 0, 0, 0
    const uint32_t sources[] = { kVectorDown, kVectorUpAxis, kVectorForward, kVectorZero };
    for (uint32_t v = 0; v < 4; v++)
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(g + 4 + 12 * v + i, objects::Load32(sources[v] + i));
    // At least one and a half times as large
    uint32_t bits = SingleBits(Real(memory, ctx.r3.u32 + 64) * Real(kRealOneAndHalf));
    uint32_t currentBits = memory.Load32(g + 56);
    if (double(FloatFromBits(currentBits)) > double(FloatFromBits(bits)))
        bits = FloatRegisterBits(currentBits);
    memory.Store32(g + 52, FloatRegisterBits(objects::Load32(kRealTen)));
    memory.Store32(g + 56, bits);
    memory.Store32(g + 60, bits);
    return ctx.r3.u32;
})

// Lets a thread of a script that is waiting go on, by a script's order: what it waited for counts as done.
//   In:  r3 thread
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(8224D940, script_thread_wake, {
    StoreOverlay memory(stores);
    uint32_t element = memory.Load32(Tls(ctx, kScriptThreads) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * kScriptThreadBytes;
    int32_t word = int32_t(memory.Load32(element + 8));
    // It isn't waiting
    if (word == -1 || word == -3)
        return ctx.r3.u32;
    // Don't wait any longer
    memory.Store32(element + 8, 0);
    uint8_t flags = memory.Load8(element + 29);
    // It was asleep because of an order from outside: back to what it did before
    if (flags & 2)
    {
        uint8_t cleared = flags & 253;
        uint32_t next = memory.Load32(element + 12);
        memory.Store8(element + 29, cleared);
        memory.Store32(element + 8, next);
        memory.Store8(element + 29, cleared | 32);
        return ctx.r3.u32;
    }
    // What is it doing? The topmost call on its stack
    uint32_t node = element + uint32_t(int32_t(int16_t(memory.Load16(element + 16))));
    uint32_t kinds = memory.Load32(kScriptParts);
    auto isKind21 = [&](uint32_t handle) {
        return memory.Load16(memory.Load32(kinds + kDataOffset) + (handle & 0xFFFF) * 24 + 2) == 21;
    };
    // Take that call off the stack
    auto advance = [&]() {
        uint32_t base = memory.Load32(Tls(ctx, kScriptThreads) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * kScriptThreadBytes;
        uint32_t at = base + uint32_t(int32_t(int16_t(memory.Load16(base + 16))));
        memory.Store16(base + 16, memory.Load16(at + 50));
    };
    uint32_t handle = memory.Load32(node + 36);
    // 21 is the function "sleep until": it is over
    if (handle != 0xFFFFFFFF && isKind21(handle))
    {
        advance();
        memory.Store8(element + 29, memory.Load8(element + 29) | 32);
        return node;
    }
    // Or the call before that one is
    int32_t step = int16_t(memory.Load16(node + 50));
    if (step != -1)
    {
        uint32_t other = memory.Load32(element + uint32_t(step) + 36);
        // That one is of the same kind: step over both
        if (other != 0xFFFFFFFF && isKind21(other))
        {
            advance();
            advance();
            memory.Store8(element + 29, memory.Load8(element + 29) & 0xFE);
        }
    }
    // Note that this was done
    memory.Store8(element + 29, memory.Load8(element + 29) | 32);
    return node;
})

// Collects everything about a surface of the level: for when something has hit it.
//   In:  r3 where to put it {tag, map of surfaces, which part, which piece, which surface, surface, plane, material};
//        r4 which part of the level; r5 which movable piece, or NONE; r6 which surface
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8222D9D0, surface_reference_build, {
    uint32_t out = ctx.r3.u32, instance = ctx.r4.u32, reference = ctx.r5.u32, surface = ctx.r6.u32;
    StoreOverlay memory(stores);
    uint32_t tag = memory.Load32(memory.Load32(memory.Load32(kStructureGlobals) + 24) + instance * 108 + 12);
    memory.Store32(out + 0, memory.Load32(memory.Load32(kTagTable) + ((tag << 3) & 0x0007FFF8) + 4));
    uint32_t set = Tls(ctx, kSurfaceSet);
    // Pieces that are there several times (instances) have their own map of surfaces
    uint32_t bsp;
    if (reference != 0xFFFFFFFF)
        bsp = memory.Load32(kSurfaceTables + 68 + (set << 8) + instance * 12) + reference * 184 + 20;
    else
        bsp = memory.Load32(kSurfaceTables + ((set << 6) + instance) * 4);
    memory.Store32(out + 4, bsp);
    memory.Store32(out + 8, instance);
    memory.Store32(out + 12, reference);
    memory.Store32(out + 16, surface);
    // 12 bytes for each surface
    uint32_t entry = memory.Load32(bsp + 64) + surface * 12;
    memory.Store32(out + 20, entry);
    // Two surfaces can share a plane, one for each side; the highest bit says that it is the other side
    uint32_t half = uint32_t(int32_t(int16_t(memory.Load16(entry + 0))));
    uint32_t plane = ((half << 4) & 0x0007FFF0) + memory.Load32(bsp + 16);
    if (half & 0x8000)
    {
        if (ppc::FlushModeOn())
            return std::nullopt;
        for (uint32_t i = 0; i < 16; i += 4)
            // Turn it round
            memory.Store32(kFetchedPlane + i, FloatRegisterBits(memory.Load32(plane + i)) ^ 0x80000000u);
    }
    else
    {
        for (uint32_t i = 0; i < 16; i += 4)
            memory.Store32(kFetchedPlane + i, memory.Load32(plane + i));
    }
    for (uint32_t i = 0; i < 16; i += 4)
        memory.Store32(out + 24 + i, memory.Load32(kFetchedPlane + i));
    memory.Store32(out + 40, memory.Load16(memory.Load32(out + 20) + 2));
    return out;
})
