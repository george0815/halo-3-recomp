// Callers of the vector / matrix leaves (docs/ROADMAP.md 6.4 simulation;
// cseries-shaped math called from object code): a record of two points
// around a normalized direction and a point picked from a vector set by
// an object's matrix,
// decompiled as H3_REPLACE_STORES (replace.h). The leaves are verified
// natives inlined as their natives compute them:
// vector3d_normalize_with_fallback 820D93F8 (real_math.cpp, frameless:
// fsqrts of y^2, then + x^2, then + z^2; below 1e-4 the fallback's words)
// and matrix4x3_transform_point 820ADE58 (real_math.cpp, frameless).
// Float steps follow the listings one single-precision rounding at a
// time (fmadds: a * b + c in double, then rounded). Batch 30's rule
// throughout: any NaN input or intermediate declines (the original
// runs); declines in flush mode (ppc::FlushModeOn). Reads that follow a
// store go through a StoreOverlay; frames (saved registers, LR, back
// chain, frame vectors) are recorded. Names are guesses ("name
// unconfirmed").

#include "cseries/data_array.h"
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
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    // lis -32254 (0x82020000) + 8700 = 0x820221FC (1.0), + 9500 + 9200 =
    // 0x8202490C (1e-4); lis -32252
    // - 21764 + 28 = 0x8203AB18 (0, 0, -1); lis -32252 - 21676 = 0x8203AB54
    // (s16 index triples, 6 bytes each); lis -32131 - 248 = 0x827CFF08
    // (the scenario: +1808 count, +1812 16-byte entries).
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealEpsilon = 0x8202490C;
    constexpr uint32_t kAxisMinusZ = 0x8203AB18;
    constexpr uint32_t kIndexTriples = 0x8203AB54;
    constexpr uint32_t kScenario = 0x827CFF08;

    constexpr uint32_t kTlsObjects = 168;     // 16-byte object headers (+12 data)
    constexpr uint32_t kTlsObjectMarkers = 524;  // 8-byte entries, +0 an object handle

    // Single-precision steps with the decline-any-NaN rule: every load and
    // result goes through Check, and nan says whether any was NaN.
    struct Math
    {
        StoreOverlay& memory;
        bool nan = false;

        double Check(double value)
        {
            if (std::isnan(value))
                nan = true;
            return value;
        }
        double L(uint32_t address) { return Check(double(memory.LoadFloat(address))); }
        double S(double value) { return Check(Single(value)); }
        void Store(uint32_t address, double value) { memory.Store32(address, SingleBits(value)); }
    };

    // matrix4x3_transform_point (820ADE58) as its native computes it: out =
    // position + forward (x s) + left (y s) + up (z s), s = the scale.
    void TransformPoint(Math& m, uint32_t matrix, uint32_t point, uint32_t out)
    {
        double y = m.L(point + 4), z = m.L(point + 8), x = m.L(point + 0);
        double scale = m.L(matrix + 0);
        y = m.S(y * scale);
        z = m.S(z * scale);
        x = m.S(x * scale);
        for (uint32_t o = 0; o < 12; o += 4)
        {
            double v = m.S(m.L(matrix + 16 + o) * y);
            v = m.S(m.L(matrix + 28 + o) * z + v);
            v = m.S(m.L(matrix + 4 + o) * x + v);
            v = m.S(v + m.L(matrix + 40 + o));
            m.Store(out + o, v);
        }
    }
}

// point_pair_record_build(r3 out, r4 a, r5 direction, r6 b, r7 s16 value)
// -> the a +4 word: frame +80 = the direction's words, normalized in place
// by vector3d_normalize_with_fallback (820D93F8, inlined; fallback (0, 0,
// -1) at 0x8203AB18); u16 out +36 = r7 (820D93F8 leaves r7 alone); out
// +0 / +4 / +8 = a's words, +12 .. +20 = the frame words, +24 .. +32 =
// b's words (the listing's load / store order). LR and the 112-byte frame
// recorded; f1 is left as on entry (the original leaves the length)
// (name unconfirmed).
H3_REPLACE_STORES(82314810, point_pair_record_build, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t out = ctx.r3.u32, a = ctx.r4.u32, direction = ctx.r5.u32, b = ctx.r6.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    Math m{ memory };
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(frame + 80 + o, memory.Load32(direction + o));
    uint32_t v = frame + 80;
    double y = m.L(v + 4), x = m.L(v + 0), z = m.L(v + 8);
    double squared = m.S(y * y);
    squared = m.S(x * x + squared);
    squared = m.S(z * z + squared);
    double length = m.S(std::sqrt(squared));
    if (m.nan)
        return std::nullopt;
    if (std::fabs(length) < double(objects::LoadFloat(kRealEpsilon)))
    {
        for (uint32_t o = 0; o < 12; o += 4)
            memory.Store32(v + o, memory.Load32(kAxisMinusZ + o));
    }
    else
    {
        double inverse = m.S(double(objects::LoadFloat(kRealOne)) / length);
        double nx = m.S(x * inverse), ny = m.S(y * inverse), nz = m.S(z * inverse);
        if (m.nan)
            return std::nullopt;
        m.Store(v + 0, nx);
        m.Store(v + 4, ny);
        m.Store(v + 8, nz);
    }
    memory.Store16(out + 36, uint16_t(ctx.r7.u32));
    uint32_t a0 = memory.Load32(a + 0);
    uint32_t f0 = memory.Load32(v + 0), f1 = memory.Load32(v + 4), f2 = memory.Load32(v + 8);
    memory.Store32(out + 0, a0);
    uint32_t a1 = memory.Load32(a + 4);
    memory.Store32(out + 4, a1);
    uint32_t a2 = memory.Load32(a + 8);
    memory.Store32(out + 12, f0);
    memory.Store32(out + 16, f1);
    memory.Store32(out + 20, f2);
    memory.Store32(out + 8, a2);
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(out + 24 + o, memory.Load32(b + o));
    return a1;
})

// object_marker_point_get(r3 s16 marker, r4 vectors, r5 out) -> 1 or 0: a
// marker index outside the scenario's +1808 count -> out = r4's first
// three words, 1. Else its 16-byte entry (+1812): the object of the TLS
// 524 8-byte entry (NONE -> the copy, 0), its s16 +8 node (negative or
// not below the object's s16 +314 / 52, as mulhwu of the sign-extended
// value -> the copy, 0); matrix = the object data + s16 +316 + 52 node;
// frame +80 .. +88 = r4's reals at the s16 indices (x 4) of the
// 0x8203AB54 triple (2 x s16 +10 + (u16 +12 bit 0)), then
// matrix4x3_transform_point (820ADE58, inlined) into out; 1. LR, r30 / r31
// and the 128-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(8250CCC8, object_marker_point_get, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t vectors = ctx.r4.u32, out = ctx.r5.u32, sp = ctx.r1.u32, frame = sp - 128;
    StoreOverlay memory(stores);
    Math m{ memory };
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    auto copy = [&](uint32_t result) -> std::optional<uint32_t> {
        for (uint32_t o = 0; o < 12; o += 4)
            memory.Store32(out + o, memory.Load32(vectors + o));
        return result;
    };
    int32_t marker = int16_t(uint16_t(ctx.r3.u32));
    uint32_t scenario = memory.Load32(kScenario);
    if (marker < 0 || marker >= int32_t(memory.Load32(scenario + 1808)))
        return copy(1);
    uint32_t entry = memory.Load32(scenario + 1812) + (uint32_t(marker) << 4);
    uint32_t handle = memory.Load32(objects::TlsSlot(ctx, kTlsObjectMarkers) + (uint32_t(marker) << 3));
    if (handle == 0xFFFFFFFF)
        return copy(0);
    uint32_t data = memory.Load32(memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + 68) + ((handle << 4) & 0x000FFFF0) + 12);
    int32_t node = int16_t(memory.Load16(entry + 8));
    if (node < 0)
        return copy(0);
    uint32_t extended = uint32_t(int32_t(int16_t(memory.Load16(data + 314))));
    uint32_t nodes = uint32_t((uint64_t(extended) * 0x4EC4EC4Fu) >> 32) >> 4;
    if (node >= int32_t(nodes))
        return copy(0);
    uint32_t matrix = uint32_t(int32_t(int16_t(memory.Load16(data + 316)))) + uint32_t(node) * 52 + data;
    int32_t pick = int32_t(int16_t(memory.Load16(entry + 10))) * 2 + (memory.Load16(entry + 12) & 1);
    uint32_t triple = uint32_t(pick * 6);
    for (uint32_t i = 0; i < 3; i++)
    {
        int32_t index = int16_t(memory.Load16(kIndexTriples + triple + 2 * i));
        uint32_t bits = objects::FloatRegisterBits(memory.Load32(vectors + uint32_t(index) * 4));
        memory.Store32(frame + 80 + 4 * i, bits);
    }
    TransformPoint(m, matrix, frame + 80, out);
    if (m.nan)
        return std::nullopt;
    return 1u;
})
