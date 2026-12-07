// Vector frame writers (docs/ROADMAP.md 6.4 simulation; cseries-shaped
// math called from object / AI code): an orthonormalize of one vector
// against another through two cross products, and a direction / distance
// between two points, decompiled as H3_REPLACE_STORES(_FLOAT) (replace.h).
// Both call vector3d_normalize 8209B308 (verified native, real_math.cpp)
// on a vector in their own frame; it is inlined here as that native
// computes it (fsqrts of y^2 then + x^2 then + z^2; below 1e-4 nothing
// stored and 0.0; a NaN result declines, so the original runs). Float
// steps follow the listings one single-precision rounding at a time
// (fmsubs: a * b - c in double, then rounded); NaN per `fcmpu` + branch
// sense. Float natives decline when the host is in flush mode
// (ppc::FlushModeOn). Reads that follow a store go through a
// StoreOverlay; the frames (saved registers, LR, back chain, the vector
// in the frame) are recorded. Names are guesses ("name unconfirmed").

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
    using h3::native::GuestStores;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    // lis -32254 (0x82020000) + 8700: 1.0; + 9500: 0.0; + 18700: 1e-4.
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealEpsilon = 0x8202490C;
    // lis -32252 (0x82040000) - 21816 + 28: (0, 0, 1), the direction used
    // when the points coincide.
    constexpr uint32_t kDefaultDirection = 0x8203AAE4;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }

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

    // vector3d_normalize (8209B308) as its native computes it: the length,
    // the unit vector stored in place unless the length is below 1e-4 (then
    // 0.0 and nothing stored); nullopt where the native declines (a NaN
    // length or component).
    std::optional<double> Normalize3(StoreOverlay& memory, uint32_t v)
    {
        double y = Real(memory, v + 4), x = Real(memory, v + 0), z = Real(memory, v + 8);
        double squared = Single(y * y);
        squared = Single(x * x + squared);
        squared = Single(z * z + squared);
        double length = Single(std::sqrt(squared));
        if (std::fabs(length) < Real(kRealEpsilon))
            return Real(kRealZero);
        double inverse = Single(Real(kRealOne) / length);
        double out[3] = { Single(x * inverse), Single(y * inverse), Single(z * inverse) };
        for (double value : out)
            if (std::isnan(value))
                return std::nullopt;
        if (std::isnan(length))
            return std::nullopt;
        for (uint32_t i = 0; i < 3; i++)
            memory.Store32(v + 4 * i, SingleBits(out[i]));
        return length;
    }
}

// vector3d_orthonormalize_against(r3 a, r4 b) -> f1: c = (b.y a.z - b.z
// a.y, a.x b.z - b.x a.z, b.x a.y - a.x b.y) in the frame (-48(r1)),
// normalized; then b = (a.y c.z - a.z c.y, a.z c.x - a.x c.z, a.x c.y -
// a.y c.x) (stored z, y, x), normalized; f1 = b's length (0.0 when short).
// Frame of 128: LR, r30 / r31, f31, back chain, c (recorded). The
// original returns with r3 = b; its callers reload r3 (name unconfirmed).
H3_REPLACE_STORES_FLOAT(823348F0, vector3d_orthonormalize_against, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, sp = ctx.r1.u32;
    stores.Store32(sp - 8, uint32_t(ctx.lr));
    stores.Store64(sp - 24, ctx.r30.u64);
    stores.Store64(sp - 16, ctx.r31.u64);
    stores.Store64(sp - 32, ctx.f31.u64);
    stores.Store32(sp - 128, sp);
    uint32_t c = sp - 128 + 80;
    StoreOverlay memory(stores);
    double ay = Real(memory, a + 4), bz = Real(memory, b + 8), bx = Real(memory, b + 0);
    double f9 = Single(bz * ay);
    double az = Real(memory, a + 8), by = Real(memory, b + 4);
    double f8 = Single(bx * az);
    double ax = Real(memory, a + 0);
    double f7 = Single(ax * by);
    memory.Store32(c + 0, SingleBits(Single(by * az - f9)));
    memory.Store32(c + 4, SingleBits(Single(ax * bz - f8)));
    memory.Store32(c + 8, SingleBits(Single(bx * ay - f7)));
    if (!Normalize3(memory, c))
        return std::nullopt;
    double f0 = Real(memory, a + 4), f13 = Real(memory, a + 8);
    double cx = Real(memory, c + 0), cz = Real(memory, c + 8);
    f8 = Single(f0 * cx);
    double cy = Real(memory, c + 4);
    f9 = Single(ax * cz);
    f7 = Single(f13 * cy);
    memory.Store32(b + 8, SingleBits(Single(ax * cy - f8)));
    memory.Store32(b + 4, SingleBits(Single(f13 * cx - f9)));
    memory.Store32(b + 0, SingleBits(Single(f0 * cz - f7)));
    std::optional<double> length = Normalize3(memory, b);
    if (!length)
        return std::nullopt;
    return float(*length);
})

// points_get_direction_and_distance(r4 from, r5 to, r6 out direction, r7
// out distance, r8 out ratio, r9 out length, f1 distance) -> 1: d = to -
// from in the frame (-64(r1)), normalized; out = d's words, or (0, 0, 1)
// (0x8203AAE4) when the length is 0.0; *r9 = the length, *r7 = f1, *r8 =
// length / f1 when f1 is above 1e-4 (else 0.0); each optional output
// skipped when null. Frame of 144: __savegprlr_28, f31 at -48, back chain,
// d (recorded) (name unconfirmed).
H3_REPLACE_STORES(820C0B78, points_get_direction_and_distance, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t from = ctx.r4.u32, to = ctx.r5.u32, sp = ctx.r1.u32;
    uint32_t direction = ctx.r6.u32, distanceOut = ctx.r7.u32, ratioOut = ctx.r8.u32, lengthOut = ctx.r9.u32;
    double distance = ctx.f1.f64;
    SaveGprLr(stores, ctx, 28);
    stores.Store64(sp - 48, ctx.f31.u64);
    stores.Store32(sp - 144, sp);
    uint32_t d = sp - 144 + 80;
    StoreOverlay memory(stores);
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(d + o, SingleBits(Single(Real(memory, to + o) - Real(memory, from + o))));
    std::optional<double> normalized = Normalize3(memory, d);
    if (!normalized)
        return std::nullopt;
    double length = *normalized;
    double f0 = Real(kRealZero);
    uint32_t words = length != f0 ? d : kDefaultDirection;
    uint32_t w0 = memory.Load32(words + 0), w1 = memory.Load32(words + 4), w2 = memory.Load32(words + 8);
    if (distance > Real(kRealEpsilon))
        f0 = Single(length / distance);
    memory.Store32(direction + 0, w0);
    memory.Store32(direction + 4, w1);
    memory.Store32(direction + 8, w2);
    if (lengthOut != 0)
        memory.Store32(lengthOut, SingleBits(length));
    if (distanceOut != 0)
        memory.Store32(distanceOut, SingleBits(distance));
    if (ratioOut != 0)
        memory.Store32(ratioOut, SingleBits(f0));
    return 1;
})
