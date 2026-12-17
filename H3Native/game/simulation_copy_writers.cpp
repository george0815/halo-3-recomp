// Simulation-range writers that copy with the game's memcpy (docs/
// ROADMAP.md 6.4; addresses 8209-8223): a mapped byte set, a 20-slot
// keyed record table, a definition lookup's summary, a keyed table's
// append and a source's point list update (copies plus a plane push),
// decompiled as H3_REPLACE_STORES (replace.h), plus a definition
// lookup's three-word reference (821019E0, no memcpy) and an actor
// timer's conditional copy-out (820CAD60). The memcpy calls
// (sub_8258E090) go through cseries::Memcpy (guest_memcpy.h): its
// red-zone save of the dest register and the copy are recorded;
// overlapping ranges decline. 82141B80 / 821019E0 inline their pure leaf
// callee 8221C388 (a three-part table lookup). Frames (__savegprlr_N,
// saved floats or LR / back chain) are recorded. Only 8223B1E0 has float
// math: it declines in flush mode (ppc::FlushModeOn) and on any NaN input
// or intermediate (Batch 30's rule). Reads that follow a store go
// through a StoreOverlay. Names are guesses ("name unconfirmed").

#include "cseries/guest_memcpy.h"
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
    using h3::native::GuestStores;
    using h3::native::cseries::Memcpy;
    using h3::native::cseries::StoreOverlay;
    namespace ppc = h3::native::cseries::ppc;
    using objects::FloatRegisterBits;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kGameTime = 188;   // TLS 188: +12 game time
    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kSources = 136;    // TLS 136: a data array (+36 element size, +56 limit, +68 elements)
    constexpr uint32_t kPoints = 236;     // TLS 236: 64-byte elements (+8 next, +12 the 52-byte copy)

    // lis -32131 (0x827D0000) - 244 = 0x827CFF0C (the tag table: 8-byte
    // entries, address at +4). lis -32254 (0x82020000) + 9500 = 0x8202251C
    // (0.0), - 800 = 0x820221FC (1.0); lis -32256 (0x82000000) + 8540 =
    // 0x8200215C (2^-12).
    constexpr uint32_t kTagTable = 0x827CFF0C;
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealPlaneEpsilon = 0x8200215C;
    // 8223B1E0: chains (outer count, inner steps) past these are stale.
    constexpr int32_t kMaxPointLists = 4096;
    constexpr uint32_t kMaxPointSteps = 0x10000;

    // 821019E0's owner: the table pointer at +0x2ACB4, the reference
    // words at +0x2ABA8 (index 0xAC2F - 5 words), the 28-byte reference
    // array header at +0x2B0BC (+0x2B0D0 - 20).
    constexpr uint32_t kLookupTable = 0x2ACB4;  // lis 2 | 44212
    constexpr uint32_t kReferenceIndex = 0xAC2F;  // ori 44079
    constexpr uint32_t kReferenceArray = 0x2B0D0;  // lis 2 | 45264, from owner - 20

    uint32_t Tls(const PPCContext& ctx, uint32_t slot) { return objects::TlsSlot(ctx, slot); }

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

    // A frame of size bytes below the caller's r1 (stwu): the back chain.
    uint32_t PushFrame(GuestStores& stores, const PPCContext& ctx, uint32_t size)
    {
        stores.Store32(ctx.r1.u32 - size, ctx.r1.u32);
        return ctx.r1.u32 - size;
    }
}

// mapped_bytes_set(r3 out, r4 map, r5 key, r6 source) -> r3, or out + 4
// when it copies: +0 = key, +20 = NONE. No source -> +4..+16 = 0. No map
// -> memcpy(out + 4, source, 16) (tail call). Else count = min(map +160,
// 16) (signed); +4..+16 = NONE, then for each of count 20-byte entries
// from map +164 + 4 (s8 +0 slot, -1 skips): source byte i (s8, below 0
// or at or past the entry's s32 +4 skips) picks the 8-byte item (entry
// +8) whose byte +5 (255 skips) goes to out + 4 + slot. Those stores are
// recorded byte by byte (a byte store at any slot can land in the words
// stored before it) (name unconfirmed).
H3_REPLACE_STORES(8209F8F0, mapped_bytes_set, {
    uint32_t out = ctx.r3.u32, map = ctx.r4.u32, key = ctx.r5.u32, source = ctx.r6.u32;
    StoreOverlay memory(stores);
    bool bytes = source != 0 && map != 0;
    auto storeWord = [&](uint32_t address, uint32_t value) {
        if (!bytes)
            memory.Store32(address, value);
        else
            for (uint32_t i = 0; i < 4; i++)
                memory.Store8(address + i, uint8_t(value >> (24 - 8 * i)));
    };
    storeWord(out + 0, key);
    storeWord(out + 20, 0xFFFFFFFF);
    if (source == 0)
    {
        for (uint32_t offset = 4; offset <= 16; offset += 4)
            memory.Store32(out + offset, 0);
        return out;
    }
    if (map == 0)
    {
        if (!Memcpy(memory, ctx.r1.u32, ctx.r3.u64 + 4, source, 16))
            return std::nullopt;
        return out + 4;
    }
    int32_t count = int32_t(memory.Load32(map + 160));
    if (count > 16)
        count = 16;
    for (uint32_t offset = 4; offset <= 16; offset += 4)
        storeWord(out + offset, 0xFFFFFFFF);
    if (count <= 0)
        return out;
    uint32_t entry = memory.Load32(map + 164) + 4;
    for (int32_t i = 0; i < count; i++, entry += 20)
    {
        int32_t slot = int8_t(memory.Load8(entry));
        int32_t value = int8_t(memory.Load8(source + uint32_t(i)));
        if (slot == -1 || value < 0 || value >= int32_t(memory.Load32(entry + 4)))
            continue;
        uint8_t mapped = memory.Load8((uint32_t(value) << 3) + memory.Load32(entry + 8) + 5);
        if (mapped == 255)
            continue;
        memory.Store8(uint32_t(slot) + out + 4, mapped);
    }
    return out;
})

// keyed_record_store(r3 table, r4 source) -> the slot (memcpy's result):
// 20 112-byte slots, byte +44 in use, key +0. A used slot with the
// source's key: memcpy(slot, source, 44), +48 = game time. Else the first
// free slot, or the used one with the oldest +48 below the game time
// (-1 when none: slot -112, as the original); that index == +2288 ->
// +2240 = +2288 = NONE; then memcpy(slot, source, 44), +100 = NONE, byte
// +44 = 1, +104 = 0, +48 = game time. __savegprlr_29 and the 112-byte
// frame recorded (name unconfirmed).
H3_REPLACE_STORES(82133240, keyed_record_store, {
    uint32_t table = ctx.r3.u32, source = ctx.r4.u32;
    SaveGprLr(stores, ctx, 29);
    uint32_t sp = PushFrame(stores, ctx, 112);
    StoreOverlay memory(stores);
    uint32_t time = Tls(ctx, kGameTime);
    auto slotRegister = [&](int32_t index) { return ctx.r3.u64 + uint64_t(int64_t(index) * 112); };
    for (int32_t i = 0; i < 20; i++)
    {
        uint32_t slot = table + uint32_t(i) * 112;
        if (memory.Load8(slot + 44) != 0 && memory.Load32(slot) == memory.Load32(source))
        {
            if (!Memcpy(memory, sp, slotRegister(i), source, 44))
                return std::nullopt;
            memory.Store32(slot + 48, memory.Load32(time + 12));
            return slot;
        }
    }
    int32_t oldest = -1, chosen = -1;
    int32_t best = int32_t(memory.Load32(time + 12));
    for (int32_t i = 0; i < 20; i++)
    {
        uint32_t slot = table + uint32_t(i) * 112;
        if (memory.Load8(slot + 44) == 0)
        {
            chosen = i;
            break;
        }
        int32_t stamp = int32_t(memory.Load32(slot + 48));
        if (stamp < best)
        {
            best = stamp;
            oldest = i;
        }
    }
    if (chosen < 0)
    {
        chosen = oldest;
        if (chosen == int32_t(memory.Load32(table + 2288)))
        {
            memory.Store32(table + 2240, 0xFFFFFFFF);
            memory.Store32(table + 2288, 0xFFFFFFFF);
        }
    }
    uint64_t slotValue = slotRegister(chosen);
    uint32_t slot = uint32_t(slotValue);
    if (!Memcpy(memory, sp, slotValue, source, 44))
        return std::nullopt;
    memory.Store32(slot + 100, 0xFFFFFFFF);
    memory.Store8(slot + 44, 1);
    memory.Store32(slot + 104, 0);
    memory.Store32(slot + 48, memory.Load32(time + 12));
    return slot;
})

namespace
{
    // 8221C388 (pure leaf): the 88-byte element for index (low half) in a
    // table of three parts (r3 +0 / +4 / +8: each a pointer to a header
    // whose +8 / +60 is the count, +12 / +68 the elements; the second's +32
    // also offsets the third), or 0.
    uint32_t TableElement(const StoreOverlay& memory, uint32_t table, uint32_t key)
    {
        int32_t index = int32_t(key & 0xFFFF);
        uint32_t first = memory.Load32(table);
        int32_t firstCount = int32_t(memory.Load32(first + 8));
        if (index < firstCount)
            return uint32_t(index) * 88 + memory.Load32(first + 12);
        uint32_t second = memory.Load32(memory.Load32(table + 4));
        int32_t past = index - firstCount;
        if (past >= 0 && past < int32_t(memory.Load32(second + 60)))
            return ((key - uint32_t(firstCount)) & 0xFFFF) * 88 + memory.Load32(second + 68);
        uint32_t skipped = memory.Load32(second + 32);
        int32_t third = index - int32_t(skipped + uint32_t(firstCount));
        if (third < 0)
            return 0;
        uint32_t last = memory.Load32(memory.Load32(table + 8));
        if (third >= int32_t(memory.Load32(last + 60)))
            return 0;
        return ((key - skipped - uint32_t(firstCount)) & 0xFFFF) * 88 + memory.Load32(last + 68);
    }
}

// definition_summary_get(r3 owner, r4 index, r5 out) -> 1: element =
// 8221C388(owner +4, index) (inlined); out +0 = 0, +4 = element +12;
// element byte +2 bit 0x20 or bit 1 -> memcpy(out + 17, element + 24,
// 20), byte +16 = 1, else byte +16 = 0. Element u16 +86 NONE -> +8 =
// element +16, +12 = s8 +3 & 0x7FFFFFFF or NONE for -1; else +8 = the
// word at (owner +4 -> +0 -> +4) + 16 s16, +12 = s16 | 0x80000000.
// __savegprlr_29 and the 112-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(82141B80, definition_summary_get, {
    uint32_t owner = ctx.r3.u32, key = ctx.r4.u32, out = ctx.r5.u32;
    SaveGprLr(stores, ctx, 29);
    uint32_t sp = PushFrame(stores, ctx, 112);
    StoreOverlay memory(stores);
    uint32_t element = TableElement(memory, memory.Load32(owner + 4), key);
    memory.Store32(out + 0, 0);
    memory.Store32(out + 4, memory.Load32(element + 12));
    uint8_t flags = memory.Load8(element + 2);
    if ((flags & 0x20) != 0 || (flags & 1) != 0)
    {
        if (!Memcpy(memory, sp, ctx.r5.u64 + 17, element + 24, 20))
            return std::nullopt;
        memory.Store8(out + 16, 1);
    }
    else
        memory.Store8(out + 16, 0);
    if (memory.Load16(element + 86) == 0xFFFF)
    {
        memory.Store32(out + 8, memory.Load32(element + 16));
        int32_t value = int8_t(memory.Load8(element + 3));
        memory.Store32(out + 12, value == -1 ? 0xFFFFFFFF : uint32_t(value) & 0x7FFFFFFF);
        return 1;
    }
    uint32_t list = memory.Load32(memory.Load32(memory.Load32(owner + 4)) + 4);
    int32_t index = int16_t(memory.Load16(element + 86));
    memory.Store32(out + 8, memory.Load32((uint32_t(index) << 4) + list));
    memory.Store32(out + 12, uint32_t(int16_t(memory.Load16(element + 86))) | 0x80000000);
    return 1;
})

// definition_reference_get(r3 owner, r4 index, r5 out) -> 1: element =
// 8221C388(owner +0x2ACB4, index) (inlined). Its s16 +4 v picks a word:
// -2 or 3 -> owner +60; else the word (0xAC2F + (v + 1)) at owner - 20
// (v == -1: index 0). Its low half picks a 28-byte item of the array at
// (owner - 20 + 0x2B0D0) +68: out +0 = item +12; picked again (the s16
// re-read), out +4 = item +20 + element +8; out +8 = element +12. LR and
// the 96-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(821019E0, definition_reference_get, {
    uint32_t owner = ctx.r3.u32, out = ctx.r5.u32;
    stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    PushFrame(stores, ctx, 96);
    StoreOverlay memory(stores);
    uint32_t element = TableElement(memory, memory.Load32(owner + kLookupTable), ctx.r4.u32);
    uint32_t base = owner - 20;
    auto item = [&]() {
        int32_t v = int16_t(memory.Load16(element + 4));
        uint32_t word;
        if (v == -2 || v == 3)
            word = memory.Load32(base + 80);
        else
            word = memory.Load32(base + ((uint32_t(v == -1 ? 0 : v + 1) + kReferenceIndex) << 2));
        return memory.Load32(memory.Load32(base + kReferenceArray) + 68) + (word & 0xFFFF) * 28;
    };
    memory.Store32(out + 0, memory.Load32(item() + 12));
    uint32_t second = item();
    uint32_t offset = memory.Load32(element + 8);
    memory.Store32(out + 4, memory.Load32(second + 20) + offset);
    memory.Store32(out + 8, memory.Load32(element + 12));
    return 1;
})

// keyed_table_append(r3 table, r4 key, r5 value) -> 1 when appended, else
// 0: count +8 unsigned at or past 128 -> 0; any of the count 124-byte
// entries from +16 matching the value's +8 and +0 -> 0; else +8 = count
// + 1, entry (+12 + 124 count) +0 = key, memcpy(entry + 4, value, 48).
// LR and the 96-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(8222E550, keyed_table_append, {
    uint32_t table = ctx.r3.u32, key = ctx.r4.u32, value = ctx.r5.u32;
    stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    uint32_t sp = PushFrame(stores, ctx, 96);
    StoreOverlay memory(stores);
    uint32_t count = memory.Load32(table + 8);
    if (count >= 128)
        return 0;
    for (uint32_t i = 0; i < count; i++)
    {
        uint32_t entry = table + 16 + i * 124;
        if (memory.Load32(entry + 8) == memory.Load32(value + 8) && memory.Load32(entry) == memory.Load32(value))
            return 0;
    }
    uint64_t entry = uint64_t(count) * 124 + ctx.r3.u64 + 12;
    memory.Store32(table + 8, count + 1);
    memory.Store32(uint32_t(entry), key);
    if (!Memcpy(memory, sp, entry + 4, value, 48))
        return std::nullopt;
    return 1;
})

// source_points_update(r3 source handle, r6 template, r7 point, r8 pair,
// r9 plane, f1 / f2) -> 0 when the handle isn't a live TLS 136 element
// (index below +56, salt s16 +0 nonzero and == handle >> 16), else 1:
// +4 |= 0x200 unless its bit 5 is set; r7 -> +36..+44 (word copies, each
// read after the last store), r8 -> +84 / +88, +76 / +80 = f1 / f2. With
// a template: for each of the tag's (+8 through 0x827CFF0C) s32 +32
// lists, handle words from +92, each chain of TLS 236 elements (64
// bytes, next +8): memcpy(+12, template, 52), +12 = 1.0; with a plane
// (r9: normal +0..+8, d +12) and the copied point (+52..+60) at signed
// distance below 2^-12 (`bge`: NaN skips): t = -(single(n . p - d) /
// single(n . n)) (0.0 when n . n == 0.0), p += n t, then p += n x 2^-12
// (fmadds, one store per axis). __savegprlr_24, f29..f31 at -96..-80
// and the 176-byte frame recorded; declines NaN inputs / intermediates
// in the plane math (Batch 30's rule), flush mode, unaligned elements
// (the copy's words and the later stores must line up) and chains past
// kMaxPointLists / kMaxPointSteps (name unconfirmed).
H3_REPLACE_STORES(8223B1E0, source_points_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t handle = ctx.r3.u32, point = ctx.r7.u32, pair = ctx.r8.u32, plane = ctx.r9.u32;
    uint32_t sp = ctx.r1.u32;
    SaveGprLr(stores, ctx, 24);
    stores.Store64(sp - 96, ctx.f29.u64);
    stores.Store64(sp - 88, ctx.f30.u64);
    stores.Store64(sp - 80, ctx.f31.u64);
    sp = PushFrame(stores, ctx, 176);
    StoreOverlay memory(stores);
    uint32_t source = 0;
    if (handle != 0xFFFFFFFF)
    {
        uint32_t header = Tls(ctx, kSources);
        int32_t index = int32_t(handle & 0xFFFF);
        if (index < int32_t(memory.Load32(header + 56)))
        {
            uint32_t element = memory.Load32(header + 36) * uint32_t(index) + memory.Load32(header + 68);
            int32_t salt = int16_t(memory.Load16(element));
            if (salt != 0 && salt == (int32_t(handle) >> 16))
                source = element;
        }
    }
    if (source == 0)
        return 0;
    uint32_t tag = memory.Load32(((memory.Load32(source + 8) << 3) & 0x0007FFF8) + memory.Load32(kTagTable) + 4);
    if (((memory.Load32(source + 4) >> 5) & 1) == 0)
        memory.Store32(source + 4, memory.Load32(source + 4) | 512);
    if (point != 0)
        for (uint32_t o = 0; o < 12; o += 4)
            memory.Store32(source + 36 + o, memory.Load32(point + o));
    if (pair != 0)
    {
        uint32_t a = memory.Load32(pair), b = memory.Load32(pair + 4);
        memory.Store32(source + 84, a);
        memory.Store32(source + 88, b);
    }
    memory.Store32(source + 76, SingleBits(ctx.f1.f64));
    memory.Store32(source + 80, SingleBits(ctx.f2.f64));
    uint32_t templ = ctx.r6.u32;
    if (templ == 0)
        return 1;
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t oneBits = FloatRegisterBits(memory.Load32(kRealOne));
    double epsilon = real(kRealPlaneEpsilon), zero = real(kRealZero);
    uint32_t steps = 0;
    for (int32_t list = 0; list < int32_t(memory.Load32(tag + 32)); list++)
    {
        if (list >= kMaxPointLists)
            return std::nullopt;
        uint32_t next = memory.Load32(source + 92 + 4 * uint32_t(list));
        while (next != 0xFFFFFFFF)
        {
            if (++steps > kMaxPointSteps)
                return std::nullopt;
            uint32_t elements = memory.Load32(Tls(ctx, kPoints) + kDataOffset);
            uint32_t offset = (next << 6) & 0x003FFFC0;
            uint32_t at = elements + offset;
            if ((at & 3) != 0)
                return std::nullopt;
            if (!Memcpy(memory, sp, uint64_t(elements) + offset + 12, templ, 52))
                return std::nullopt;
            next = memory.Load32(at + 8);
            memory.Store32(at + 12, oneBits);
            if (plane == 0)
                continue;
            double nx = real(plane + 0), ny = real(plane + 4), nz = real(plane + 8), d = real(plane + 12);
            double px = real(at + 52), py = real(at + 56), pz = real(at + 60);
            if (std::isnan(nx) || std::isnan(ny) || std::isnan(nz) || std::isnan(d) || std::isnan(px) || std::isnan(py) || std::isnan(pz))
                return std::nullopt;
            double distance = Single(pz * nz);
            distance = Single(py * ny + distance);
            distance = Single(px * nx + distance);
            distance = Single(distance - d);
            if (std::isnan(distance))
                return std::nullopt;
            if (!(distance < epsilon))
                continue;
            double length = Single(nz * nz);
            length = Single(ny * ny + length);
            length = Single(nx * nx + length);
            if (std::isnan(length))
                return std::nullopt;
            double t = zero;
            if (!(length == zero))
            {
                double again = Single(pz * nz);
                again = Single(py * ny + again);
                again = Single(nx * px + again);
                again = Single(again - d);
                t = ppc::Neg(Single(again / length));
            }
            if (std::isnan(t))
                return std::nullopt;
            for (uint32_t axis = 0; axis < 3; axis++)
            {
                double normal = axis == 0 ? nx : real(plane + 4 * axis);  // y / z re-read after the stores
                double moved = Single(normal * t + real(at + 52 + 4 * axis));
                if (std::isnan(moved))
                    return std::nullopt;
                memory.Store32(at + 52 + 4 * axis, SingleBits(moved));
            }
            for (uint32_t axis = 0; axis < 3; axis++)
            {
                double pushed = Single(real(plane + 4 * axis) * epsilon + real(at + 52 + 4 * axis));
                if (std::isnan(pushed))
                    return std::nullopt;
                memory.Store32(at + 52 + 4 * axis, SingleBits(pushed));
            }
        }
    }
    return 1;
})

// ---------------------------------------------------------------------------
// Batch 35: re-added (Batch 31 drop) now that private/calls_rich runs its
// store paths.

namespace
{
    constexpr uint32_t kActors = 92;  // TLS 92: actors (2700 bytes)
    // lis -32141 (0x82730000) - 8268 = 0x8272DFB4 (a key word), - 11432 =
    // 0x8272D358 (globals: +804 / +816 records); lis -32119 + 32360 =
    // 0x82897E68 (a mask word); lis -31978 - 1100 = 0x8315FBB4 (+8 flags).
    constexpr uint32_t kTimerKey = 0x8272DFB4;
    constexpr uint32_t kTimerGlobals = 0x8272D358;
    constexpr uint32_t kTimerMask = 0x82897E68;
    constexpr uint32_t kTimerFlags = 0x8315FBB4;
}

// actor_timer_copy_out(r3 actor handle, r4 source, r5 out) -> -2 when
// source u16 +36 lacks bit 8; else globals (0x8272D358) +804 +8 = the key
// word 0x8272DFB4, then 820C4968 (inlined, frameless: one of the actor's
// four 16-byte timers from +648 with s16 key 79 and +660 past the game
// time). No such timer, source bit 4 set, globals +816 +8 != key, (+816
// +4 & mask 0x82897E68) == mask and 0x8315FBB4 +8 bit 4 set ->
// memcpy(out, source, 60), source u16 +36 |= 0x40, 68. Otherwise u16 +36
// &= ~0x40, -1. __savegprlr_29 and the 112-byte frame recorded (name
// unconfirmed).
H3_REPLACE_STORES(820CAD60, actor_timer_copy_out, {
    uint32_t handle = ctx.r3.u32, source = ctx.r4.u32;
    SaveGprLr(stores, ctx, 29);
    uint32_t sp = PushFrame(stores, ctx, 112);
    StoreOverlay memory(stores);
    if ((memory.Load16(source + 36) & 0x8) == 0)
        return 0xFFFFFFFEu;
    uint32_t key = memory.Load32(kTimerKey);
    memory.Store32(memory.Load32(kTimerGlobals + 804) + 8, key);
    bool timed = false;
    uint32_t actor = memory.Load32(Tls(ctx, kActors) + kDataOffset) + (handle & 0xFFFF) * 2700;
    for (uint32_t i = 0; i < 4 && !timed; i++)
    {
        uint32_t timer = actor + i * 16;
        if (int16_t(memory.Load16(timer + 648)) == 79 &&
            int32_t(memory.Load32(timer + 660)) > int32_t(memory.Load32(Tls(ctx, kGameTime) + 12)))
            timed = true;
    }
    bool copy = false;
    if (!timed && (memory.Load16(source + 36) & 0x4) != 0)
    {
        uint32_t other = memory.Load32(kTimerGlobals + 816);
        uint32_t mask = memory.Load32(kTimerMask);
        if (memory.Load32(other + 8) != key && (memory.Load32(other + 4) & mask) == mask &&
            ((memory.Load32(kTimerFlags + 8) >> 4) & 1) != 0)
            copy = true;
    }
    if (copy)
    {
        if (!Memcpy(memory, sp, ctx.r5.u64, source, 60))
            return std::nullopt;
        memory.Store16(source + 36, uint16_t(memory.Load16(source + 36) | 64));
        return 68u;
    }
    memory.Store16(source + 36, uint16_t(memory.Load16(source + 36) & 0xFFBF));
    return 0xFFFFFFFFu;
})
