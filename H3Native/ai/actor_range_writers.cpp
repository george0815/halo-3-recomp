// Actor-range writers (docs/ROADMAP.md 6.4 simulation, AI; addresses
// 820B-8257): a prop reference range gather, an actor's five-slot key
// table, a squad's member position average, a heap's sift-down, a
// firing record's reset, a two-level key lookup and a 2D segment
// closest-approach solve, decompiled as H3_REPLACE_STORES (825189B8:
// H3_REPLACE_STORES_FLOAT, its distance in f1). Actors are TLS 92 (2700
// bytes), prop references TLS 104 (60 bytes), squads TLS 160 (264 bytes);
// objects TLS 168 (16-byte headers, the object at +12). None of them calls
// anything (820B4F70 / 82518B90 save registers with __savegprlr_29 / 23;
// 825189B8 spills f31; red-zone conversions: all recorded). Float natives
// decline when the host is in flush mode (ppc::FlushModeOn); 825545D8
// also declines non-finite or very large inputs (no NaN or infinity is
// generated then) and 825189B8 any NaN input or intermediate, so host NaN
// rules never matter. Loops whose
// counts or links come from memory decline past a cap. Reads that follow a
// store go through a StoreOverlay. Names are guesses ("name unconfirmed").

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
    constexpr uint32_t kActors = 92, kActorBytes = 2700;
    constexpr uint32_t kPropReferences = 104, kPropReferenceBytes = 60;
    constexpr uint32_t kSquads = 160, kSquadBytes = 264;
    constexpr uint32_t kObjects = 168;
    constexpr uint32_t kMaximumSteps = 1u << 16;

    // lis -32254 (0x82020000) + 9500 = 0x8202251C (0.0); + 9200 more =
    // 0x8202490C (1e-4). lis -32253 (0x82030000) + 10552 = 0x82032938
    // (-1.0). lis -32252 (0x82040000) - 21896 = 0x8203AA78 (0.001); + 80 +
    // 28 = 0x8203AAE4 (0, 0, 1); + 24 = 0x8203AA90 (0, 0, 0). lis -32092
    // (0x82A40000) + 12500 = 0x82A430D4 (a u16).
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealEpsilon = 0x8202490C;
    constexpr uint32_t kRealMinusOne = 0x82032938;
    constexpr uint32_t kRealThousandth = 0x8203AA78;
    constexpr uint32_t kVectorUp = 0x8203AAE4;
    constexpr uint32_t kVectorZero = 0x8203AA90;
    constexpr uint32_t kFiringDefaultHalf = 0x82A430D4;
    // 82518B90's tables: lis -32254 + 12712 = 0x820231A8 (35 keys), +
    // 12856 = 0x82023238 (35 rows of ten entry indices, 40 bytes), + 14816
    // = 0x820239E0 (20-byte entries, key at +4); lis -32119 (0x82890000) +
    // 32288 = 0x82897E20 (s16 row counts).
    constexpr uint32_t kGroupKeys = 0x820231A8;
    constexpr uint32_t kGroupRows = 0x82023238;
    constexpr uint32_t kGroupEntries = 0x820239E0;
    constexpr uint32_t kGroupCounts = 0x82897E20;
    constexpr int32_t kGroupCount = 35, kGroupRowCapacity = 10;

    uint32_t Tls(const PPCContext& ctx, uint32_t slot) { return objects::TlsSlot(ctx, slot); }
    uint32_t Element(const PPCContext& ctx, uint32_t slot, uint32_t index, uint32_t bytes)
    {
        return objects::Load32(Tls(ctx, slot) + kDataOffset) + (index & 0xFFFF) * bytes;
    }
    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    float FloatFromBits(uint32_t bits)
    {
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    // __savegprlr_N: rN .. r31 at -8 x (33 - N) .. -16 from the caller's
    // r1, LR (r12) at -8.
    void SaveGprLr(GuestStores& stores, const PPCContext& ctx, int first)
    {
        const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
            &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        for (int n = first; n <= 31; n++)
            stores.Store64(ctx.r1.u32 - 8 * uint32_t(33 - n), registers[n - 14]->u64);
        stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }
}

// prop_references_in_range(r3 actor index, r4 point, r6 out handles, f1
// radius) -> r3 = the count (at most 16). Chain from actor +100 through
// prop reference +36 (TLS 104 data +68 + 60 (index & 0xFFFF)); a
// reference whose byte +2 is 1 has its object (+16, TLS 168 data +68 + 16
// (handle & 0xFFFF), +12): position +32..+40 (copied through the red zone
// -16 / -8 / -12: recorded), d^2 = single(dx^2 + single(dy^2 + single(dz^2)))
// with single differences; `ble` d^2 vs single((object +44 + radius)^2):
// inside unless d^2 > r^2 (NaN is inside) -> out[count++] = the handle
// (name unconfirmed).
H3_REPLACE_STORES(82505670, prop_references_in_range, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32, point = ctx.r4.u32, out = ctx.r6.u32;
    StoreOverlay memory(stores);
    uint32_t actor = Element(ctx, kActors, ctx.r3.u32, kActorBytes);
    uint32_t link = memory.Load32(actor + 100);
    int32_t count = 0;
    for (uint32_t steps = 0;; steps++)
    {
        if (link == 0xFFFFFFFF)
            return uint32_t(count);
        if (steps > kMaximumSteps)
            return std::nullopt;
        uint32_t reference = memory.Load32(Tls(ctx, kPropReferences) + kDataOffset) + (link & 0xFFFF) * kPropReferenceBytes;
        uint8_t kind = memory.Load8(reference + 2);
        link = memory.Load32(reference + 36);
        if (kind == 1)
        {
            uint32_t handle = memory.Load32(reference + 16);
            double px = Real(memory, point + 0), pz = Real(memory, point + 8), py = Real(memory, point + 4);
            uint32_t header = memory.Load32(Tls(ctx, kObjects) + kDataOffset) + ((handle << 4) & 0x000FFFF0);
            uint32_t object = memory.Load32(header + 12);
            double limit = Single(Real(memory, object + 44) + ctx.f1.f64);
            uint32_t x = memory.Load32(object + 32);
            stores.Store32(sp - 16, x);
            double dx = Single(double(FloatFromBits(x)) - px);
            limit = Single(limit * limit);
            uint32_t z = memory.Load32(object + 40);
            stores.Store32(sp - 8, z);
            double dz = Single(double(FloatFromBits(z)) - pz);
            uint32_t y = memory.Load32(object + 36);
            stores.Store32(sp - 12, y);
            double dy = Single(double(FloatFromBits(y)) - py);
            dz = Single(dz * dz);
            double d = Single(dx * dx + dz);
            d = Single(dy * dy + d);
            if (!(d > limit))
            {
                memory.Store32(out + uint32_t(count) * 4, handle);
                count = int16_t(count + 1);
            }
        }
        if (!(int16_t(count) < 16))
            return uint32_t(count);
    }
})

// actor_key_slot_set(r3 actor index, r4 key, r5 value, r6 limit) -> r3 1
// when a slot is written, else 0. Five 8-byte slots at actor +776 (word
// key, s16 +4 value, s16 +6 limit). The first NONE slot is taken; a slot
// with the key is kept when s16 r5 > its value (limit = min(r6, slot +6)
// by s16 compare), else nothing is written; with neither, the slot with
// the lowest limit below r6 is replaced. Replacing clears the old key's
// bit in mask +816 (slw: shift counts with bit 0x20 give 0) and stores
// NONE first; then key, u16 +6 = limit, u16 +4 = r5, +816 |= 1 << key.
// __savegprlr_29 recorded (name unconfirmed).
H3_REPLACE_STORES(820B4F70, actor_key_slot_set, {
    SaveGprLr(stores, ctx, 29);
    uint32_t key = ctx.r4.u32, value = ctx.r5.u32, limit = ctx.r6.u32;
    StoreOverlay memory(stores);
    uint32_t actor = Element(ctx, kActors, ctx.r3.u32, kActorBytes);
    auto slotAt = [&](int32_t i) { return actor + uint32_t(97 + i) * 8; };
    int32_t pick = -1;
    uint32_t lowest = limit;  // r31 (low half compared)
    for (int32_t i = 0; i < 5; i++)
    {
        uint32_t slot = slotAt(i);
        uint32_t word = memory.Load32(slot);
        if (word == 0xFFFFFFFF)
        {
            pick = i;
            break;
        }
        if (key == word)
        {
            if (int16_t(value) <= int16_t(memory.Load16(slot + 4)))
            {
                pick = -1;
                break;
            }
            pick = i;
            uint16_t slotLimit = memory.Load16(slot + 6);
            if (!(int16_t(limit) > int16_t(slotLimit)))
                limit = slotLimit;
            break;
        }
        uint16_t slotLimit = memory.Load16(slot + 6);
        if (int16_t(slotLimit) < int16_t(lowest))
        {
            lowest = slotLimit;
            pick = i;
        }
    }
    if (pick == -1)
        return 0u;
    uint32_t slot = slotAt(pick);
    uint32_t old = memory.Load32(slot);
    if (old != 0xFFFFFFFF)
    {
        uint32_t bit = (old & 0x20) ? 0 : (1u << (old & 0x3F));
        memory.Store32(actor + 816, memory.Load32(actor + 816) & ~bit);
        memory.Store32(slot, 0xFFFFFFFF);
    }
    memory.Store32(slot, key);
    uint32_t bit = (key & 0x20) ? 0 : (1u << (key & 0x3F));
    memory.Store16(slot + 6, uint16_t(limit));
    memory.Store16(slot + 4, uint16_t(value));
    memory.Store32(actor + 816, bit | memory.Load32(actor + 816));
    return 1u;
})

// squad_member_position_average(r3 squad index) -> r3 as it came. Squad
// (TLS 160, 264 bytes): +4..+12 = (0, 0, 0) (0x8203AA90), u16 +16 = 0;
// members from +32 chained through actor +112: += actor +856..+864
// (single adds, the words through the red zone -16 / -12 / -8: recorded),
// u16 +16 + 1. Count s16 > 0: scale = single(1.0 (double 0x82000C88) /
// double(count)) (std -16 recorded), +4 / +8 / +12 x= scale. Declines
// non-finite or very large positions and long chains (name unconfirmed).
H3_REPLACE_STORES(825545D8, squad_member_position_average, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    uint32_t squad = Element(ctx, kSquads, ctx.r3.u32, kSquadBytes);
    memory.Store32(squad + 4, objects::Load32(kVectorZero + 0));
    memory.Store32(squad + 8, objects::Load32(kVectorZero + 4));
    memory.Store16(squad + 16, 0);
    memory.Store32(squad + 12, objects::Load32(kVectorZero + 8));
    uint32_t link = memory.Load32(memory.Load32(Tls(ctx, kSquads) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * kSquadBytes + 32);
    auto usable = [](uint32_t bits) {
        float value = FloatFromBits(bits);
        return std::isfinite(value) && std::fabs(value) <= 1e30f;
    };
    for (uint32_t steps = 0; link != 0xFFFFFFFF; steps++)
    {
        if (steps > 4096)
            return std::nullopt;
        uint32_t actor = memory.Load32(Tls(ctx, kActors) + kDataOffset) + (link & 0xFFFF) * kActorBytes;
        double sumX = Real(memory, squad + 4);
        link = memory.Load32(actor + 112);
        uint32_t x = memory.Load32(actor + 856), y = memory.Load32(actor + 860), z = memory.Load32(actor + 864);
        if (!usable(x) || !usable(y) || !usable(z) || !usable(memory.Load32(squad + 4)) || !usable(memory.Load32(squad + 8)) ||
            !usable(memory.Load32(squad + 12)))
            return std::nullopt;
        stores.Store32(sp - 16, x);
        stores.Store32(sp - 12, y);
        memory.Store32(squad + 4, SingleBits(sumX + double(FloatFromBits(x))));
        memory.Store32(squad + 8, SingleBits(Real(memory, squad + 8) + double(FloatFromBits(y))));
        stores.Store32(sp - 8, z);
        memory.Store32(squad + 12, SingleBits(Real(memory, squad + 12) + double(FloatFromBits(z))));
        memory.Store16(squad + 16, uint16_t(memory.Load16(squad + 16) + 1));
    }
    int16_t count = int16_t(memory.Load16(squad + 16));
    if (count <= 0)
        return ctx.r3.u32;
    stores.Store64(sp - 16, uint64_t(int64_t(count)));
    double scale = Single(ppc::LoadDouble(0x82000C88) / double(int64_t(count)));
    memory.Store32(squad + 4, SingleBits(scale * Real(memory, squad + 4)));
    memory.Store32(squad + 8, SingleBits(Real(memory, squad + 8) * scale));
    memory.Store32(squad + 12, SingleBits(Real(memory, squad + 12) * scale));
    return ctx.r3.u32;
})

// heap_sift_down(r3 heap) -> r3 as it came (r4's low half stored at the
// caller's +30: recorded). s16 count +3632 (re-read per step), s16 index
// slots at +3634; keys real +88 of 56-byte entries at r3 + 56 index. From
// slot 0: the smaller key of the children 2i + 1 / 2i + 2 (`ble`: a child
// wins only when the current best's key > it; NaN never wins) is swapped
// up until no child wins (name unconfirmed).
H3_REPLACE_STORES(82575D28, heap_sift_down, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t heap = ctx.r3.u32;
    StoreOverlay memory(stores);
    stores.Store16(ctx.r1.u32 + 30, uint16_t(ctx.r4.u32));
    if (int16_t(memory.Load16(heap + 3632)) <= 0)
        return heap;
    auto slot = [&](int32_t i) { return heap + uint32_t(i + 1817) * 2; };
    auto key = [&](int32_t i) { return Real(memory, heap + uint32_t(int32_t(int16_t(memory.Load16(slot(i)))) * 56) + 88); };
    int32_t current = 0;
    for (uint32_t steps = 0;; steps++)
    {
        if (steps > kMaximumSteps)
            return std::nullopt;
        int32_t count = int16_t(memory.Load16(heap + 3632));
        int32_t left = int16_t(current * 2 + 1), right = int16_t(current * 2 + 2);
        int32_t best = current;
        if (left < count && key(current) > key(left))
            best = left;
        if (right < count && key(best) > key(right))
            best = right;
        if (best == current)
            return heap;
        uint16_t a = memory.Load16(slot(best)), b = memory.Load16(slot(current));
        memory.Store16(slot(best), b);
        memory.Store16(slot(current), a);
        current = best;
    }
})

// firing_record_reset(r3 owner, r4 source, r5 index) -> r3 as it came.
// Record = r3 + 2896 + 236 r5: +168..+176 = (0, 0, 1) (0x8203AAE4),
// +180..+188 = (0, 0, 0) (0x8203AA90), u16 +196 = u16 0x82A430D4, +136 =
// 0.0. Source byte +0 set: u16 +196 = source u16 +8, +168..+176 = source
// +24..+32, +136 = clamp(single(+140 - source +4)): f = max(d, 0.001)
// (`ble`: NaN -> 0.001); f `bge` +140 -> +140 (copied), else d > 0.001 ?
// d : 0.001; +192 = NONE, byte +112 = source byte +48, +116..+124 =
// source +52..+60, +128 = source +40, +180..+188 = source +12..+20 (name
// unconfirmed).
H3_REPLACE_STORES(825799C0, firing_record_reset, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t source = ctx.r4.u32;
    uint32_t record = ctx.r3.u32 + ctx.r5.u32 * 236 + 2896;
    StoreOverlay memory(stores);
    uint32_t zeroBits = FloatRegisterBits(objects::Load32(kRealZero));
    memory.Store32(record + 168, objects::Load32(kVectorUp + 0));
    memory.Store32(record + 172, objects::Load32(kVectorUp + 4));
    memory.Store32(record + 176, objects::Load32(kVectorUp + 8));
    memory.Store32(record + 180, objects::Load32(kVectorZero + 0));
    memory.Store32(record + 184, objects::Load32(kVectorZero + 4));
    memory.Store32(record + 188, objects::Load32(kVectorZero + 8));
    memory.Store16(record + 196, objects::Load16(kFiringDefaultHalf));
    memory.Store32(record + 136, zeroBits);
    if (memory.Load8(source + 0) == 0)
        return ctx.r3.u32;
    memory.Store16(record + 196, memory.Load16(source + 8));
    double floor = Real(kRealThousandth);
    uint32_t ceilingBits = memory.Load32(record + 140);
    double ceiling = double(FloatFromBits(ceilingBits));
    memory.Store32(record + 168, memory.Load32(source + 24));
    memory.Store32(record + 172, memory.Load32(source + 28));
    memory.Store32(record + 176, memory.Load32(source + 32));
    double d = Single(ceiling - Real(memory, source + 4));
    double f = d > floor ? d : floor;
    uint32_t result;
    if (!(f < ceiling))
        result = FloatRegisterBits(ceilingBits);
    else
        result = d > floor ? SingleBits(d) : FloatRegisterBits(objects::Load32(kRealThousandth));
    memory.Store32(record + 136, result);
    memory.Store32(record + 192, 0xFFFFFFFF);
    memory.Store8(record + 112, memory.Load8(source + 48));
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(record + 116 + i, memory.Load32(source + 52 + i));
    memory.Store32(record + 128, memory.Load32(source + 40));
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(record + 180 + i, memory.Load32(source + 12 + i));
    return ctx.r3.u32;
})

// group_key_find(r3 key, r4 out group, r5 out entry) -> r3 1 found, 0 not.
// For each of 35 groups (keys 0x820231A8): the group's key -> u16 *r4 =
// group, *r5 = NONE; else its s16 count (0x82897E20) of entry indices
// (row 40 bytes at 0x82023238) whose entry (20 bytes at 0x820239E0) +4 ==
// key -> *r4 = group, *r5 = position. Null outs are skipped. Counts past a
// row's ten indices decline. __savegprlr_23 recorded (name unconfirmed).
H3_REPLACE_STORES(82518B90, group_key_find, {
    SaveGprLr(stores, ctx, 23);
    int32_t key = ctx.r3.s32;
    uint32_t outGroup = ctx.r4.u32, outEntry = ctx.r5.u32;
    StoreOverlay memory(stores);
    for (int32_t group = 0; group < kGroupCount; group++)
    {
        if (int32_t(memory.Load32(kGroupKeys + uint32_t(group) * 4)) == key)
        {
            if (outGroup != 0)
                memory.Store16(outGroup, uint16_t(group));
            if (outEntry != 0)
                memory.Store16(outEntry, 0xFFFF);
            return 1u;
        }
        int32_t count = int16_t(memory.Load16(kGroupCounts + uint32_t(group) * 2));
        if (count > kGroupRowCapacity)
            return std::nullopt;
        uint32_t row = kGroupRows + uint32_t(group) * 40;
        for (int32_t i = 0; i < count; i++)
        {
            uint32_t entry = memory.Load32(row + uint32_t(i) * 4);
            if (int32_t(memory.Load32(kGroupEntries + 4 + entry * 20)) != key)
                continue;
            if (outGroup != 0)
                memory.Store16(outGroup, uint16_t(group));
            if (outEntry != 0)
                memory.Store16(outEntry, uint16_t(i));
            return 1u;
        }
    }
    return 0u;
})

// segment_closest_approach(r3 a, r4 d, r5 b, r6 e, r7 out flag, r8 out t,
// r9 out s) -> f1 = the distance; r3 as it came. 2D: a / b points, d / e
// directions (+0 / +4). f31 spilled to -8 (recorded); *r7 = 1, *r8 = *r9
// = 0.0. cross = single(e.x (-d.y) + single(e.y d.x)); |cross| > 1e-4
// (`ble`, 0x8202490C): s = single(single(single(b.y - a.y) d.x +
// single(single(b.x - a.x) (-d.y))) x single(-1.0 / cross)), NaN or <= 0
// -> 0.0, *r9 = s; q = b + e s (fmadds), t = single(d.y single(q.y - a.y) +
// single(d.x single(q.x - a.x))); *r7 = !(t < 0.0) (`bge`); t <= 0 -> 0.0,
// *r8 = t; f1 = single(sqrt(|q - (a + d t)|^2)). Else (parallel): flags e.d
// > 0 and d.(b - a) > 0; neither -> *r7 = 0, f1 = |b - a|; else *r7 = the
// second, f1 = |single((b.y - a.y) d.x + single((b.x - a.x) (-d.y)))|.
// Declines when an input or any intermediate is NaN (without NaN every
// step is plain IEEE arithmetic, infinities included, whatever operand
// order the host compiler picks) (name unconfirmed).
H3_REPLACE_STORES_FLOAT(825189B8, segment_closest_approach, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t a = ctx.r3.u32, dir = ctx.r4.u32, b = ctx.r5.u32, e = ctx.r6.u32;
    uint32_t outFlag = ctx.r7.u32, outT = ctx.r8.u32, outS = ctx.r9.u32;
    bool nan = false;
    auto S = [&](double x) {
        double r = Single(x);
        nan |= std::isnan(r);
        return r;
    };
    double dy = S(Real(dir + 4)), dx = S(Real(dir + 0)), ey = S(Real(e + 4)), ex = S(Real(e + 0));
    double bx = S(Real(b + 0)), ax = S(Real(a + 0)), by = S(Real(b + 4)), ay = S(Real(a + 4));
    stores.Store64(ctx.r1.u32 - 8, ctx.f31.u64);
    double ndy = ppc::Neg(dy);
    double f12 = S(ey * dx);
    double f4 = S(bx - ax);
    double eps = Real(kRealEpsilon);
    double f3 = S(by - ay);
    double zero = Real(kRealZero);
    stores.Store8(outFlag, 1);
    stores.Store32(outT, SingleBits(zero));
    stores.Store32(outS, SingleBits(zero));
    double cross = S(ex * ndy + f12);
    float result;
    if (ppc::Abs(cross) > eps)
    {
        double f2 = S(f4 * ndy);
        double inverse = S(Real(kRealMinusOne) / cross);
        double f4b = S(f3 * dx + f2);
        double s = S(f4b * inverse);
        if (!(s > zero))
            s = zero;
        double qx = S(ex * s + bx);
        stores.Store32(outS, SingleBits(s));
        double qy = S(ey * s + by);
        double t = S(qx - ax);
        double f6 = S(qy - ay);
        t = S(dx * t);
        t = S(dy * f6 + t);
        uint8_t flag = t < zero ? 0 : 1;
        stores.Store8(outFlag, flag);
        if (!(t > zero))
            t = zero;
        double px = S(dx * t + ax);
        stores.Store32(outT, SingleBits(t));
        double py = S(dy * t + ay);
        px = S(qx - px);
        py = S(qy - py);
        double sum = S(px * px);
        sum = S(py * py + sum);
        result = float(S(std::sqrt(sum)));
    }
    else
    {
        double dot = S(ey * dy);
        dot = S(ex * dx + dot);
        uint8_t first = dot > zero ? 1 : 0;
        double along = S(dy * f3);
        along = S(dx * f4 + along);
        uint8_t second = along > zero ? 1 : 0;
        if (first == 0 && second == 0)
        {
            double sum = S(f3 * f3);
            stores.Store8(outFlag, 0);
            sum = S(f4 * f4 + sum);
            result = float(S(std::sqrt(sum)));
        }
        else
        {
            double side = S(f4 * ndy);
            stores.Store8(outFlag, second);
            side = S(f3 * dx + side);
            result = float(ppc::Abs(side));
        }
    }
    if (nan)
        return std::nullopt;
    return result;
})
