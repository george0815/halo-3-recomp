// Simulation record initializers (docs/ROADMAP.md 6.4 simulation): small
// records set to their defaults (constant words, NONE handles, the zero /
// axis vectors of 0x8203AA90 / 0x8203AACC / 0x8203AAE4 / 0x8203AB18), a
// slot table's ranges, a byte getter, a TLS 440 entry filled from a
// source, and a scaled rate under a global state, decompiled as
// H3_REPLACE_STORES (replace.h), plus (Batch 35) callers of
// record_96_initialize that inline it. The others call nothing. Constant
// reals are moved through a float register (lfs / stfs: the bits as
// FloatRegisterBits gives them). 82130E28 and 82536800 decline when the
// host is in flush mode (ppc::FlushModeOn); the others have no float
// arithmetic.
// Reads that follow a store go through a StoreOverlay; the originals'
// stack writes (red-zone saves, the caller's parameter area) are
// recorded. Names are guesses ("name unconfirmed").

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
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    // lis -32252 (0x82040000) - 21872: (0, 0, 0); - 21816: (1, 0, 0) at
    // + 4 more; + 28 more: (0, 0, 1); + 80 more: (0, 0, -1).
    constexpr uint32_t kZeroVector = 0x8203AA90;
    constexpr uint32_t kForwardVector = 0x8203AACC;
    constexpr uint32_t kUpVector = 0x8203AAE4;
    constexpr uint32_t kDownVector = 0x8203AB18;
    // lis -32254 (0x82020000) + 9500: 0.0; + 9200 more: 1e-4.
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealEpsilon = 0x8202490C;
    // lis -32253 (0x82030000) - 20768: 0.2666667 (4 / 15).
    constexpr uint32_t kRecordReal = 0x8202AEE0;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

    // Three words copied from one place to another, each read just before
    // it is stored (lwz / stw pairs).
    void CopyVector(StoreOverlay& memory, uint32_t to, uint32_t from)
    {
        for (uint32_t o = 0; o < 12; o += 4)
            memory.Store32(to + o, memory.Load32(from + o));
    }

    // record_96_initialize (8211EAC8, frameless) through a StoreOverlay:
    // the defaults its native stores, in the original's order (shared with
    // the callers below, which inline it).
    void Record96Initialize(StoreOverlay& memory, uint32_t record)
    {
        uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
        memory.Store16(record + 0, 0);
        memory.Store16(record + 2, 0);
        for (uint32_t o = 4; o <= 20; o += 4)
            memory.Store32(record + o, 0);
        memory.Store32(record + 4, 0);
        memory.Store32(record + 4, 0);
        memory.Store32(record + 28, zero);
        memory.Store32(record + 24, 0xFFFFFFFF);
        memory.Store32(record + 32, zero);
        memory.Store32(record + 36, zero);
        memory.Store32(record + 40, zero);
        memory.Store32(record + 56, 0);
        memory.Store8(record + 60, 0);
        memory.Store8(record + 61, 0);
        memory.Store16(record + 62, 0);
        memory.Store32(record + 64, 0);
        memory.Store32(record + 68, memory.Load32(kZeroVector + 0));
        memory.Store32(record + 72, memory.Load32(kZeroVector + 4));
        uint32_t z = memory.Load32(kZeroVector + 8);
        memory.Store16(record + 80, 0xFFFF);
        memory.Store16(record + 82, 0xFFFF);
        memory.Store32(record + 76, z);
        memory.Store32(record + 84, 0xFFFFFFFF);
        memory.Store32(record + 88, memory.Load32(kForwardVector + 0));
        memory.Store32(record + 92, memory.Load32(kForwardVector + 4));
        z = memory.Load32(kForwardVector + 8);
        memory.Store16(record + 100, 0xFFFF);
        memory.Store16(record + 102, 0xFFFF);
        memory.Store32(record + 96, z);
        CopyVector(memory, record + 44, kZeroVector);
    }
}

// record_41_initialize(r3 record, r5 value, r8 optional vector) -> r3 as
// it came: +12 = r5, +20 = 0.2666667 (0x8202AEE0), +8 = 32, +16 = 871,
// +4 = 41; with a vector: byte +24 = 1, +28..+36 = its words, byte +0 =
// 1 (stored between the third word's load and store); without: byte +24 =
// 0, byte +0 = 1 (name unconfirmed).
H3_REPLACE_STORES(82102B18, record_41_initialize, {
    uint32_t record = ctx.r3.u32, vector = ctx.r8.u32;
    StoreOverlay memory(stores);
    uint32_t real = objects::FloatRegisterBits(objects::Load32(kRecordReal));
    memory.Store32(record + 12, ctx.r5.u32);
    memory.Store32(record + 20, real);
    memory.Store32(record + 8, 32);
    memory.Store32(record + 16, 871);
    memory.Store32(record + 4, 41);
    if (vector == 0)
    {
        memory.Store8(record + 24, 0);
        memory.Store8(record + 0, 1);
        return record;
    }
    memory.Store8(record + 24, 1);
    memory.Store32(record + 28, memory.Load32(vector + 0));
    memory.Store32(record + 32, memory.Load32(vector + 4));
    uint32_t z = memory.Load32(vector + 8);
    memory.Store8(record + 0, 1);
    memory.Store32(record + 36, z);
    return record;
})

// record_110_initialize(r3 record) -> r3 as it came: +40..+48 and
// +76..+84 = (0, 0, 0) (0x8203AA90), +0 / +68 / +92 = NONE, u16 +72 /
// +74 / +88 / +90 = 0xFFFF, byte +101 = 1, bytes +100 and +102..+110 =
// 0, +96 = 0 (name unconfirmed).
H3_REPLACE_STORES(82120098, record_110_initialize, {
    uint32_t record = ctx.r3.u32;
    StoreOverlay memory(stores);
    memory.Store32(record + 40, memory.Load32(kZeroVector + 0));
    memory.Store32(record + 44, memory.Load32(kZeroVector + 4));
    uint32_t z = memory.Load32(kZeroVector + 8);
    memory.Store8(record + 107, 0);
    memory.Store8(record + 103, 0);
    memory.Store8(record + 100, 0);
    memory.Store8(record + 105, 0);
    memory.Store32(record + 48, z);
    memory.Store8(record + 102, 0);
    memory.Store32(record + 0, 0xFFFFFFFF);
    memory.Store8(record + 101, 1);
    memory.Store8(record + 104, 0);
    memory.Store8(record + 109, 0);
    memory.Store8(record + 106, 0);
    memory.Store32(record + 68, 0xFFFFFFFF);
    memory.Store8(record + 108, 0);
    memory.Store32(record + 76, memory.Load32(kZeroVector + 0));
    memory.Store32(record + 80, memory.Load32(kZeroVector + 4));
    z = memory.Load32(kZeroVector + 8);
    memory.Store16(record + 88, 0xFFFF);
    memory.Store16(record + 90, 0xFFFF);
    memory.Store32(record + 84, z);
    memory.Store16(record + 72, 0xFFFF);
    memory.Store16(record + 74, 0xFFFF);
    memory.Store8(record + 110, 0);
    memory.Store32(record + 92, 0xFFFFFFFF);
    memory.Store32(record + 96, 0);
    return record;
})

// record_96_initialize(r3 record) -> r3 as it came: u16 +0 / +2 = 0,
// +4..+20 = 0, +24 = NONE, +28..+40 = 0.0 (0x8202251C), +56 = 0, bytes
// +60 / +61 = 0, u16 +62 = 0, +64 = 0, +68..+76 = (0, 0, 0), u16 +80 /
// +82 = 0xFFFF, +84 = NONE, +88..+96 = (1, 0, 0) (0x8203AACC), u16 +100
// / +102 = 0xFFFF, +44..+52 = (0, 0, 0); in the original's order (+4
// three times) (name unconfirmed).
H3_REPLACE_STORES(8211EAC8, record_96_initialize, {
    uint32_t record = ctx.r3.u32;
    StoreOverlay memory(stores);
    Record96Initialize(memory, record);
    return record;
})

// vector_pair_set_with_axes(r3 point, r4 out) -> r3 as it came: out +12
// = (0, 0, -1) (0x8203AB18), +0 = the point, +24 = 180, +40 = (0, 0, 1)
// (0x8203AAE4), +28 = the point, +52 = 187 (each point's third word read
// before the count is stored). r31 is saved at -8 in the red zone
// (recorded) (name unconfirmed).
H3_REPLACE_STORES(82233C90, vector_pair_set_with_axes, {
    uint32_t point = ctx.r3.u32, out = ctx.r4.u32;
    stores.Store64(ctx.r1.u32 - 8, ctx.r31.u64);
    StoreOverlay memory(stores);
    CopyVector(memory, out + 12, kDownVector);
    memory.Store32(out + 0, memory.Load32(point + 0));
    memory.Store32(out + 4, memory.Load32(point + 4));
    uint32_t z = memory.Load32(point + 8);
    memory.Store32(out + 24, 180);
    memory.Store32(out + 8, z);
    CopyVector(memory, out + 40, kUpVector);
    memory.Store32(out + 28, memory.Load32(point + 0));
    memory.Store32(out + 32, memory.Load32(point + 4));
    z = memory.Load32(point + 8);
    memory.Store32(out + 52, 187);
    memory.Store32(out + 36, z);
    return point;
})

// slot_table_initialize(r3 table, r4, r5 base, r6, r7 byte) -> r3 as it
// came: +88 keeps its low 2 bits; bytes +93 / +94 = 0, +100 / +104 /
// +112 / +116 = 0; count = min(2, (r5 + 0xFFFF) >> 16 as u16) in byte +92,
// byte +93 = (1 << count) - 1; each of the count 12-byte entries at +100
// gets (high word of r5's register + 0x10000 i, 0x10000) as a 64-bit
// store; +120 / +124 / +128 = 0, +132 = r4, +136 = r6, bytes +140..+143 =
// 0, byte +144 = r7. Stack: r30 / r31 saved at -16 / -8, r5's register
// stored whole at +32 (the caller's parameter area), 0x10000 at -28 and
// each entry's high word at -32 (red zone, read back with ld): all
// recorded (name unconfirmed).
H3_REPLACE_STORES(8221AEC0, slot_table_initialize, {
    uint32_t table = ctx.r3.u32, r1 = ctx.r1.u32;
    uint32_t ranges = table + 88;
    StoreOverlay memory(stores);
    stores.Store64(r1 - 16, ctx.r30.u64);
    stores.Store64(r1 - 8, ctx.r31.u64);
    memory.Store32(r1 + 32, uint32_t(ctx.r5.u64 >> 32));
    memory.Store32(r1 + 36, ctx.r5.u32);
    uint32_t sum = memory.Load32(r1 + 36) + 0x10000 - 1;
    uint32_t mode = memory.Load32(ranges) & 3;
    uint32_t count = sum >> 16;
    memory.Store32(ranges, mode);
    memory.Store8(ranges + 5, 0);
    memory.Store8(ranges + 6, 0);
    memory.Store32(ranges + 12, 0);
    memory.Store32(ranges + 16, 0);
    memory.Store32(ranges + 24, 0);
    memory.Store32(ranges + 28, 0);
    memory.Store8(ranges + 5, 0);
    memory.Store8(ranges + 6, 0);
    if (count >= 2)
        count = 2;
    memory.Store8(ranges + 4, uint8_t(count));
    memory.Store8(ranges + 5, uint8_t((1u << count) + 255));
    if (count > 0)
    {
        uint32_t high = memory.Load32(r1 + 32);
        uint32_t entry = ranges + 12;
        memory.Store32(r1 - 28, 0x10000);
        for (uint32_t i = 0; i < memory.Load8(ranges + 4); i++)
        {
            if (i >= 2)
                return std::nullopt;
            memory.Store32(r1 - 32, high);
            memory.Store32(entry + 0, memory.Load32(r1 - 32));
            memory.Store32(entry + 4, memory.Load32(r1 - 28));
            high += 0x10000;
            entry += 12;
        }
    }
    memory.Store32(table + 120, 0);
    memory.Store32(table + 124, 0);
    memory.Store32(table + 128, 0);
    memory.Store32(table + 132, ctx.r4.u32);
    memory.Store32(table + 136, ctx.r6.u32);
    memory.Store8(table + 140, 0);
    memory.Store8(table + 141, 0);
    memory.Store8(table + 142, 0);
    memory.Store8(table + 143, 0);
    memory.Store8(table + 144, ctx.r7.u8);
    return table;
})

// header_24_initialize(r3 header, r4 first, r7..r10 varargs) -> r3 as it
// came: +0 = r4, +4..+20 = 0. The varargs registers r7..r10 go to the
// caller's parameter area at +48..+72 (std, recorded) (name unconfirmed).
H3_REPLACE_STORES(822197A0, header_24_initialize, {
    uint32_t header = ctx.r3.u32, r1 = ctx.r1.u32;
    stores.Store64(r1 + 48, ctx.r7.u64);
    stores.Store64(r1 + 56, ctx.r8.u64);
    stores.Store64(r1 + 64, ctx.r9.u64);
    stores.Store64(r1 + 72, ctx.r10.u64);
    stores.Store32(header + 0, ctx.r4.u32);
    for (uint32_t o = 4; o <= 20; o += 4)
        stores.Store32(header + o, 0);
    return header;
})

// record_get_byte_12(r3 record, r4 out) -> 0: *r4 = byte +12 (name
// unconfirmed).
H3_REPLACE_STORES(8213F6B0, record_get_byte_12, {
    stores.Store8(ctx.r4.u32, objects::Load8(ctx.r3.u32 + 12));
    return 0;
})

// tls440_entry_set_from_source(r3 handle, r4 source) -> r3 as it came:
// the TLS 136 element (156 bytes) of the handle's low half names, by its
// +124 word's low half, a TLS 440 entry (40 bytes): +4 = the handle, +8 =
// source +8. Source +104 a pointer: +12..+20 = its +8..+16, +24..+32 =
// its +36..+44 (the pointer reread), +36 = 0.0; null: +24..+32 = (0, 0,
// 0) (0x8203AA90), +36 = 0.0 (0x8202251C, stored before the third word)
// (name unconfirmed).
H3_REPLACE_STORES(8223B788, tls440_entry_set_from_source, {
    constexpr uint32_t kTlsOwners = 136, kTlsEntries = 440, kDataOffset = 68;
    uint32_t handle = ctx.r3.u32, source = ctx.r4.u32;
    uint32_t tls = objects::Load32(ctx.r13.u32);
    uint32_t owner = objects::Load32(objects::Load32(tls + kTlsOwners) + kDataOffset) + (handle & 0xFFFF) * 156;
    uint32_t index = objects::Load32(owner + 124) & 0xFFFF;
    uint32_t entry = index * 40 + objects::Load32(objects::Load32(tls + kTlsEntries) + kDataOffset);
    StoreOverlay memory(stores);
    memory.Store32(entry + 4, handle);
    memory.Store32(entry + 8, memory.Load32(source + 8));
    uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
    uint32_t from = memory.Load32(source + 104);
    if (from == 0)
    {
        memory.Store32(entry + 24, memory.Load32(kZeroVector + 0));
        memory.Store32(entry + 28, memory.Load32(kZeroVector + 4));
        uint32_t z = memory.Load32(kZeroVector + 8);
        memory.Store32(entry + 36, zero);
        memory.Store32(entry + 32, z);
        return handle;
    }
    CopyVector(memory, entry + 12, from + 8);
    from = memory.Load32(source + 104) + 36;
    memory.Store32(entry + 24, memory.Load32(from + 0));
    memory.Store32(entry + 28, memory.Load32(from + 4));
    uint32_t z = memory.Load32(from + 8);
    memory.Store32(entry + 36, zero);
    memory.Store32(entry + 32, z);
    return handle;
})

// record_rate_from_ticks(r3 record) -> r3 as it came: only while the word
// at 0x82793954 (lis -32136 + 13272 = 0x827833D8, + 0x1057C) is 3..15:
// byte +24 = 1; +20 = 0.0 (0x8202251C) when real +0 is below 1e-4
// (0x8202490C), else single(TLS 188 +8 x single(the tick word at
// 0x82793810 (+ 0x10438))) / +0 (NaN +0 divides). The tick goes through
// the red zone (std -16, extsw'd; recorded) (name unconfirmed).
H3_REPLACE_STORES(82130E28, record_rate_from_ticks, {
    constexpr uint32_t kState = 0x82793954;
    constexpr uint32_t kTicks = 0x82793810;
    constexpr uint32_t kTlsTime = 188;
    int32_t state = int32_t(objects::Load32(kState));
    if (state < 3 || state > 15)
        return ctx.r3.u32;
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t record = ctx.r3.u32;
    double value = Real(record + 0);
    int32_t ticks = int32_t(objects::Load32(kTicks));
    double scale = Real(objects::TlsSlot(ctx, kTlsTime) + 8);
    if (!std::isfinite(value) || !std::isfinite(scale))
        return std::nullopt;
    stores.Store64(ctx.r1.u32 - 16, uint64_t(int64_t(ticks)));
    stores.Store8(record + 24, 1);
    double rate = Single(scale * Single(double(int64_t(ticks))));
    if (value < Real(kRealEpsilon))
        stores.Store32(record + 20, objects::FloatRegisterBits(objects::Load32(kRealZero)));
    else
        stores.Store32(record + 20, SingleBits(Single(rate / value)));
    return record;
})

// ---------------------------------------------------------------------------
// Batch 35: callers of record_96_initialize (8211EAC8, inlined through
// Record96Initialize above, frameless) that fill the record's kind and
// reference afterwards, and two actor resets around it. Frames
// (__savegprlr_N or LR, back chain) and their callees' stack stores are
// recorded.

namespace
{
    namespace cseries = h3::native::cseries;

    constexpr uint32_t kDataOffset = 68;      // data array: the elements
    constexpr uint32_t kTlsActors = 92;       // TLS 92: actors (2700 bytes)
    constexpr uint32_t kTlsPropRefs = 104;    // TLS 104: prop references (60 bytes)
    constexpr uint32_t kTlsProps = 144;       // TLS 144: props (196 bytes)
    constexpr uint32_t kTlsPropTargets = 360; // TLS 360: 256-byte elements
    constexpr uint32_t kTlsDynamicFiringPositions = 408;
    constexpr uint32_t kTlsRandomSeed = 700;  // TLS 700: the random seed word

    // lis -32141 (0x82730000) - 11660 / - 11656 = 0x8272D274 / 0x8272D278:
    // the NONE and shared firing position references; lis -32116 + 18774 =
    // 0x828C4956 (the shared position's enable byte), lis -32118 + 7812 =
    // 0x828A1E84 (the shared position); lis -32131 - 248 = 0x827CFF08 (the
    // global scenario); lis -32256 + 2868 = 0x82000B34 (1 / 65535), lis
    // -32254 + 11712 = 0x82022DC0 (0.5).
    constexpr uint32_t kFiringPositionNone = 0x8272D274;
    constexpr uint32_t kFiringPositionShared = 0x8272D278;
    constexpr uint32_t kSharedFiringPositionEnabled = 0x828C4956;
    constexpr uint32_t kSharedFiringPosition = 0x828A1E84;
    constexpr uint32_t kGlobalScenario = 0x827CFF08;
    constexpr uint32_t kRealInverse65535 = 0x82000B34;
    constexpr uint32_t kRealHalf = 0x82022DC0;

    // __savegprlr_N: rN .. r31 (64 bits) at -8 x (33 - N) .. -16 from the
    // caller's r1, LR at -8.
    void SaveGprLr(StoreOverlay& memory, const PPCContext& ctx, int first)
    {
        const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
            &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        for (int n = first; n <= 31; n++)
        {
            uint64_t value = registers[n - 14]->u64;
            uint32_t at = ctx.r1.u32 - 8 * uint32_t(33 - n);
            memory.Store32(at, uint32_t(value >> 32));
            memory.Store32(at + 4, uint32_t(value));
        }
        memory.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }

    // firing_position_get (820C5078, an H3_REPLACE_INT native) as its
    // original reads guest memory (the static path from the scenario's
    // zones block, +924: 64-byte zones, +40 count, +44 40-byte
    // positions, no zone bound check). Its `stw r3,20(r1)` into the
    // caller's frame is the caller's to record.
    uint32_t FiringPositionGet(const StoreOverlay& memory, const PPCContext& ctx, uint32_t reference)
    {
        if (reference == memory.Load32(kFiringPositionNone))
            return 0;
        if (reference == memory.Load32(kFiringPositionShared))
            return memory.Load8(kSharedFiringPositionEnabled) != 0 ? kSharedFiringPosition : 0;
        uint32_t low = reference & 0xFFFF;
        int32_t index = int16_t(uint16_t(reference >> 16));
        if (low & 0x8000)
        {
            int32_t set = int32_t(low & 0x7FFF);
            uint32_t array = objects::TlsSlot(ctx, kTlsDynamicFiringPositions);
            if (set >= int32_t(memory.Load32(array + 56)))
                return 0;
            uint32_t element = memory.Load32(array + 36) * uint32_t(set) + memory.Load32(array + kDataOffset);
            if (memory.Load16(element) == 0 || index < 0 || index >= int16_t(memory.Load16(element + 8)))
                return 0;
            uint32_t bits = memory.Load32(element + 64 + uint32_t(index >> 5) * 4);
            if ((bits & (1u << (uint32_t(index) & 31))) == 0)
                return 0;
            return element + uint32_t(index) * 40 + 68;
        }
        uint32_t zone = memory.Load32(memory.Load32(kGlobalScenario) + 924) + (low << 6);
        if (index < 0 || index >= int32_t(memory.Load32(zone + 40)))
            return 0;
        return memory.Load32(zone + 44) + uint32_t(index) * 40;
    }

    // The actor resets' shared head: bytes / words around the actor's
    // +1724 record, then record_96_initialize on it.
    void ActorPendingRecordReset(StoreOverlay& memory, uint32_t actor)
    {
        memory.Store8(actor + 1836, 0);
        memory.Store32(actor + 1892, 0xFFFFFFFF);
        memory.Store16(actor + 1896, 0);
        memory.Store16(actor + 2012, 0);
        memory.Store16(actor + 2014, 0);
        memory.Store16(actor + 1828, 0);
        Record96Initialize(memory, actor + 1724);
    }
}

// firing_position_record_initialize(r3 record, r4 reference) -> 1 when
// the reference resolves (firing_position_get, inlined), else 0: record
// reset (record_96_initialize); found -> +4 = reference, u16 +0 = 3; the
// position's s16 +16 bit 0x20 -> u16 +2 |= 0x20; else without bit 0x40:
// u16 +2 |= 0x40, then |= 4 (two sth). __savegprlr_29, the 112-byte
// frame and the callee's stw of the reference at our frame +20 recorded
// (name unconfirmed).
H3_REPLACE_STORES(8211EA28, firing_position_record_initialize, {
    uint32_t record = ctx.r3.u32, reference = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    SaveGprLr(memory, ctx, 29);
    memory.Store32(frame, sp);
    Record96Initialize(memory, record);
    memory.Store32(frame + 20, reference);
    uint32_t position = FiringPositionGet(memory, ctx, reference);
    if (position == 0)
        return 0u;
    memory.Store32(record + 4, reference);
    memory.Store16(record + 0, 3);
    uint32_t flags = memory.Load16(position + 16);
    if (flags & 0x20)
    {
        memory.Store16(record + 2, uint16_t(memory.Load16(record + 2) | 0x20));
        return 1u;
    }
    if ((flags & 0x40) == 0)
    {
        uint16_t value = uint16_t(memory.Load16(record + 2) | 0x40);
        memory.Store16(record + 2, value);
        memory.Store16(record + 2, uint16_t(value | 4));
    }
    return 1u;
})

// prop_reference_record_initialize(r3 record, r4 prop reference handle) ->
// 1: the reference (TLS 104 element) with a target (+20 not NONE) reads
// TLS 360's element (256 bytes, index of +20) + 4, else TLS 144's prop
// (196 bytes, low half of +12) + 84; record reset (record_96_initialize),
// +4 = handle, u16 +0 = 4, +24 = that source's +68, or the reference's
// +16 when it is NONE. __savegprlr_28 and the 128-byte frame recorded
// (name unconfirmed).
H3_REPLACE_STORES(820BBF40, prop_reference_record_initialize, {
    uint32_t record = ctx.r3.u32, handle = ctx.r4.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    SaveGprLr(memory, ctx, 28);
    memory.Store32(sp - 128, sp);
    uint32_t reference = memory.Load32(objects::TlsSlot(ctx, kTlsPropRefs) + kDataOffset) + (handle & 0xFFFF) * 60;
    uint32_t target = memory.Load32(reference + 20);
    uint32_t source;
    if (target != 0xFFFFFFFF)
        source = memory.Load32(objects::TlsSlot(ctx, kTlsPropTargets) + kDataOffset) + ((target << 8) & 0x00FFFF00) + 4;
    else
        source = memory.Load32(objects::TlsSlot(ctx, kTlsProps) + kDataOffset) + (memory.Load32(reference + 12) & 0xFFFF) * 196 + 84;
    Record96Initialize(memory, record);
    memory.Store32(record + 4, handle);
    memory.Store16(record + 0, 4);
    uint32_t value = memory.Load32(source + 68);
    if (value == 0xFFFFFFFF)
        value = memory.Load32(reference + 16);
    memory.Store32(record + 24, value);
    return 1u;
})

// actor_pending_record_reset(r3 actor handle) -> 1: actor (TLS 92, low
// half of the handle) byte +1836 = 0, +1892 = NONE, u16 +1896 / +2012 /
// +2014 / +1828 = 0, record_96_initialize(actor +1724). LR and the
// 96-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(82535068, actor_pending_record_reset, {
    uint32_t sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 96, sp);
    uint32_t actor = memory.Load32(objects::TlsSlot(ctx, kTlsActors) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * 2700;
    ActorPendingRecordReset(memory, actor);
    return 1u;
})

// actor_pending_record_reset_with_choice(r3 actor handle, r4 out) -> 1: u16
// out +44 / +46 = actor u16 +1488 / +1490, actor byte +1445 = 0, then
// 82535068's reset (the actor re-read from TLS 92), u16 out +42 = 0. Actor
// u16 +4 == 7: the TLS 700 seed advances (x 0x19660D + 0x3C6EF35F), its
// high half (std at the frame +80, zero-extended) x 1/65535 above 0.5
// (`ble`) -> byte out +39 = 1, else 0; otherwise byte out +39 = 0.
// __savegprlr_28 and the 128-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(82536800, actor_pending_record_reset_with_choice, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t out = ctx.r4.u32, index = ctx.r3.u32 & 0xFFFF, sp = ctx.r1.u32, frame = sp - 128;
    StoreOverlay memory(stores);
    SaveGprLr(memory, ctx, 28);
    memory.Store32(frame, sp);
    uint32_t actors = objects::TlsSlot(ctx, kTlsActors);
    uint32_t actor = memory.Load32(actors + kDataOffset) + index * 2700;
    memory.Store16(out + 44, memory.Load16(actor + 1488));
    memory.Store16(out + 46, memory.Load16(actor + 1490));
    memory.Store8(actor + 1445, 0);
    ActorPendingRecordReset(memory, memory.Load32(actors + kDataOffset) + index * 2700);
    memory.Store16(out + 42, 0);
    uint8_t choice = 0;
    if (memory.Load16(actor + 4) == 7)
    {
        uint32_t seedAddress = objects::TlsSlot(ctx, kTlsRandomSeed);
        uint32_t seed = memory.Load32(seedAddress) * 0x0019660Du + 0x3C6EF35Fu;
        uint32_t high = seed >> 16;
        memory.Store32(seedAddress, seed);
        memory.Store32(frame + 80, 0);
        memory.Store32(frame + 84, high);
        double value = Single(double(int64_t(high)));
        value = Single(value * Real(kRealInverse65535));
        if (value > Real(kRealHalf))
            choice = 1;
    }
    memory.Store8(out + 39, choice);
    return 1u;
})

// path_point_record_initialize(r3 out, r4 point (16 bytes), r5 sector
// reference) -> 1 when set: record_96_initialize(out) (8211EAC8,
// Record96Initialize); pathfinding_sector_reference_valid(r5) (820B36B8,
// frameless, inlined as its original reads guest memory: s16 bsp index
// in [0, scenario (0x827CFF08) +20), at most 15 and active in the mask
// 0x828A1ECC, its 108-byte entry's +12 tag with +240 > 0 and +244 not
// null, u16 sector below that block's +0) -> u16 out +0 = 1, out +4 ..
// +16 = the point's words, u16 out +20 / +22 = the reference's halves
// (recorded as one word over record_96's +20 word: rule 10); else 0.
// __savegprlr_28 and the 128-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(82515190, path_point_record_initialize, {
    // lis -32131 - 248 = 0x827CFF08 (the scenario), - 244 = 0x827CFF0C
    // (the tag table); lis -32118 + 7884 = 0x828A1ECC (active BSP mask).
    constexpr uint32_t kScenario = 0x827CFF08;
    constexpr uint32_t kTagTable = 0x827CFF0C;
    constexpr uint32_t kActiveBsps = 0x828A1ECC;
    uint32_t out = ctx.r3.u32, point = ctx.r4.u32, reference = ctx.r5.u32, sp = ctx.r1.u32, frame = sp - 128;
    StoreOverlay memory(stores);
    SaveGprLr(memory, ctx, 28);
    memory.Store32(frame, sp);
    Record96Initialize(memory, out);
    auto valid = [&]() {
        int32_t index = int16_t(memory.Load16(reference + 0));
        if (index < 0)
            return false;
        uint32_t scenario = memory.Load32(kScenario);
        if (index >= int32_t(memory.Load32(scenario + 20)) || uint32_t(index) > 15)
            return false;
        if (((1u << index) & memory.Load32(kActiveBsps)) == 0)
            return false;
        uint32_t entry = memory.Load32(scenario + 24) + uint32_t(index) * 108;
        uint32_t tag = memory.Load32(memory.Load32(kTagTable) + ((memory.Load32(entry + 12) << 3) & 0x0007FFF8) + 4);
        if (int32_t(memory.Load32(tag + 240)) <= 0)
            return false;
        uint32_t block = memory.Load32(tag + 244);
        if (block == 0)
            return false;
        return int32_t(memory.Load16(reference + 2)) < int32_t(memory.Load32(block + 0));
    };
    if (!valid())
        return 0u;
    memory.Store16(out + 0, 1);
    for (uint32_t o = 0; o < 16; o += 4)
        memory.Store32(out + 4 + o, memory.Load32(point + o));
    uint16_t high = memory.Load16(reference + 0);
    memory.Store16(out + 20, high);
    uint16_t low = memory.Load16(reference + 2);
    memory.Store16(out + 22, low);
    // record_96_initialize stored a word at +20: record the two halves as
    // that word (GuestStores::Match pairs same-size stores only).
    memory.Store32(out + 20, uint32_t(memory.Load16(out + 20)) << 16 | memory.Load16(out + 22));
    return 1u;
})

// record_96_initialize_with_point(r3 record, r4 four words) -> 1:
// record_96_initialize, then u16 +0 = 2, +4..+16 the words, u16 +20 / +22
// = 0xFFFF. LR, r30 / r31 and the 112-byte frame recorded (name
// unconfirmed).
H3_REPLACE_STORES(82515218, record_96_initialize_with_point, {
    uint32_t record = ctx.r3.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    stores.Store64(sp - 24, ctx.r30.u64);
    stores.Store64(sp - 16, ctx.r31.u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 112, sp);
    Record96Initialize(memory, record);
    memory.Store16(record, 2);
    for (uint32_t i = 0; i < 16; i += 4)
        memory.Store32(record + 4 + i, memory.Load32(ctx.r4.u32 + i));
    memory.Store32(record + 20, 0xFFFFFFFF);  // two sth; one word, as Record96Initialize's store there
    return 1;
})

// actor_search_reset(r3 actor, r4 state) -> whether state s8 +12 is 1:
// the actor's (TLS 92, 2700 bytes) byte +1836 = 0, +1892 = NONE, u16 +1896,
// +2012, +2014, +1828 = 0, and record_96_initialize on +1724. LR, r31 and
// the 96-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(8252AC18, actor_search_reset, {
    uint32_t sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    stores.Store64(sp - 16, ctx.r31.u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 96, sp);
    uint32_t actor = objects::Load32(objects::TlsSlot(ctx, 92) + 68) + (ctx.r3.u32 & 0xFFFF) * 2700;
    memory.Store8(actor + 1836, 0);
    memory.Store32(actor + 1892, 0xFFFFFFFF);
    for (uint32_t offset : { 1896u, 2012u, 2014u, 1828u })
        memory.Store16(actor + offset, 0);
    Record96Initialize(memory, actor + 1724);
    return int8_t(memory.Load8(ctx.r4.u32 + 12)) == 1 ? 1u : 0u;
})
