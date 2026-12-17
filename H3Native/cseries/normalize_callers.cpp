// Callers of vector3d_normalize (docs/ROADMAP.md 6.4 simulation;
// cseries-shaped math called from object / camera / AI code): orthonormal
// bases from a forward and an up vector, a weighted three-vector combine,
// a turn-limited direction step, a point pair's offset direction, a
// planar offset scaled toward a radius, object axis resets, a 2D
// direction / normal and a circle tangent point, decompiled as
// H3_REPLACE_STORES(_FLOAT) (replace.h). vector3d_normalize 8209B308 and
// vector2d_normalize 820AE678 (verified H3_REPLACE_STORES_FLOAT natives,
// real_math.cpp, frameless) are inlined as their native computes them
// (fsqrts of y^2, then + x^2, then + z^2; below 1e-4 nothing stored and
// 0.0); 8231B138 also inlines vector3d_up_perpendicular 8209AED0 with
// its frame; 8224A370 / 82557338 (Batch 36) inline object_get_origin
// 8209A080 with its frame. Float steps follow the listings one
// single-precision rounding at a time (fmsubs: a * b - c in double, then
// rounded). Batch 30's rule throughout: any NaN input or intermediate
// declines (the original runs), so host operand order can't change a NaN's
// bits; declines in flush mode (ppc::FlushModeOn). Reads that follow a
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
#include <initializer_list>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    // lis -32254 (0x82020000) + 9500 = 0x8202251C (0.0), - 800 =
    // 0x820221FC (1.0), - 12 = 0x82022510 (0.8), + 18700 = 0x8202490C
    // (1e-4); lis -32253 + 10552 = 0x82032938 (-1.0), + 10496 = 0x82032900
    // (20.0); lis -32250 - 30392 = 0x82058948 (0.2380952); lis -32256 +
    // 2392 = 0x82000958 (400.0); lis -32252 - 21816 + 4 / + 28 =
    // 0x8203AACC (1, 0, 0) / 0x8203AAE4 (0, 0, 1); lis -32254 + 21704 =
    // 0x820254C8, the middle of three weights (0.2126, 0.7152, 0.0722).
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealPointEight = 0x82022510;
    constexpr uint32_t kRealEpsilon = 0x8202490C;
    constexpr uint32_t kRealMinusOne = 0x82032938;
    constexpr uint32_t kRealTwenty = 0x82032900;
    constexpr uint32_t kRealTurnScale = 0x82058948;
    constexpr uint32_t kRealRange400 = 0x82000958;
    constexpr uint32_t kAxisX = 0x8203AACC;
    constexpr uint32_t kAxisZ = 0x8203AAE4;
    constexpr uint32_t kWeights = 0x820254C8;
    // lis -32252 - 21816 + 16 = 0x8203AAD8 (0, 1, 0); lis -32254 + 11712
    // = 0x82022DC0 (0.5); lis -32119 + 30624 = 0x828977A0 (+136 / +140: a
    // planar offset).
    constexpr uint32_t kAxisY = 0x8203AAD8;
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kPlanarOffset = 0x828977A0;

    constexpr uint32_t kTlsObjects = 168;  // TLS 168: objects (16-byte headers, +12 data)
    // lis -32131 - 244 = 0x827CFF0C: the tag table (8-byte entries, +4).
    constexpr uint32_t kTagTable = 0x827CFF0C;

    constexpr uint32_t kGameTime = 188;  // TLS 188: +8 seconds per tick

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
        void CopyWords(uint32_t to, uint32_t from)
        {
            for (uint32_t o = 0; o < 12; o += 4)
                memory.Store32(to + o, memory.Load32(from + o));
        }

        // vector3d_normalize (8209B308) as its native computes it (or
        // vector2d_normalize 820AE678 with components 2, also frameless): the
        // length, the unit vector stored in place unless the length is
        // below 1e-4 (then 0.0 read from 0x8202251C, nothing stored);
        // nullopt on a NaN (the native declines there too).
        std::optional<double> Normalize(uint32_t v, uint32_t components = 3)
        {
            double y = L(v + 4), x = L(v + 0), z = components == 3 ? L(v + 8) : 0.0;
            double squared = S(y * y);
            squared = S(x * x + squared);
            if (components == 3)
                squared = S(z * z + squared);
            double length = S(std::sqrt(squared));
            if (nan)
                return std::nullopt;
            if (std::fabs(length) < double(objects::LoadFloat(kRealEpsilon)))
                return double(objects::LoadFloat(kRealZero));
            double inverse = S(double(objects::LoadFloat(kRealOne)) / length);
            double out[3] = { S(x * inverse), S(y * inverse), S(z * inverse) };
            if (nan)
                return std::nullopt;
            for (uint32_t i = 0; i < components; i++)
                Store(v + 4 * i, out[i]);
            return length;
        }
    };

    // __savegprlr_N: rN .. r31 (64 bits) at -8 x (33 - N) .. -16 from the
    // caller's r1, LR at -8.
    void SaveGprLr(StoreOverlay& memory, const PPCContext& ctx, int first)
    {
        const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
            &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        for (int n = first; n <= 31; n++)
            cseries::StoreRegister(memory, ctx.r1.u32 - 8 * uint32_t(33 - n), registers[n - 14]->u64);
        memory.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }

    // The registers a nested callee's prologue saves, as its caller holds
    // them at the bl: the stack pointer, the return address, r14 .. r31
    // and f30 / f31 (64 bits). Entry(ctx) is a replacement's own entry
    // state; a caller inlining the callee changes what its code changed.
    struct CallFrame
    {
        uint32_t sp = 0, lr = 0;
        uint64_t r[18] = {};  // r14 .. r31
        uint64_t f29 = 0, f30 = 0, f31 = 0;

        static CallFrame Entry(const PPCContext& ctx)
        {
            CallFrame call;
            call.sp = ctx.r1.u32;
            call.lr = uint32_t(ctx.lr);
            const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
                &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
            for (int n = 14; n <= 31; n++)
                call.r[n - 14] = registers[n - 14]->u64;
            call.f29 = ctx.f29.u64;
            call.f30 = ctx.f30.u64;
            call.f31 = ctx.f31.u64;
            return call;
        }
        uint64_t& R(int n) { return r[n - 14]; }
        // __savegprlr_N: rN .. r31 at -8 x (33 - N) .. -16, LR at -8.
        void SaveGprLr(StoreOverlay& memory, int first) const
        {
            for (int n = first; n <= 31; n++)
                cseries::StoreRegister(memory, sp - 8 * uint32_t(33 - n), r[n - 14]);
            memory.Store32(sp - 8, lr);
        }
    };

    // The pick both basis builders make when their first cross product is
    // too short: v (0x8203AACC (1, 0, 0) or 0x8203AAE4 (0, 0, 1)) through
    // the frame words +80 .. +88 (stw, then lfs).
    void FrameVector(Math& m, uint32_t frame, uint32_t source, double v[3])
    {
        for (uint32_t i = 0; i < 3; i++)
            m.memory.Store32(frame + 80 + 4 * i, m.memory.Load32(source + 4 * i));
        for (uint32_t i = 0; i < 3; i++)
            v[i] = m.L(frame + 80 + 4 * i);
    }
}

// weighted_vector_combine_normalize(r3 a, r4 b, r5 c, r6 out) -> f1 (the
// tail-called normalize's length): weights w0 / w1 / w2 at 0x820254C4 /
// C8 / CC; out +0 / +4 = -(b w1 + (a w0 + c w2)) of the inputs' +12 / +4,
// out +8 = b w1 + (a w0 + c w2) of +8 (fnmadds / fmadds, one rounding
// each); then normalize(out). The original returns r3 = out; its callers
// reload r3 (name unconfirmed).
H3_REPLACE_STORES_FLOAT(82161F78, weighted_vector_combine_normalize, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, c = ctx.r5.u32, out = ctx.r6.u32;
    StoreOverlay memory(stores);
    Math m{ memory };
    double w0 = m.L(kWeights - 4), w1 = m.L(kWeights), w2 = m.L(kWeights + 4);
    const uint32_t offsets[3] = { 12, 4, 8 };
    for (uint32_t i = 0; i < 3; i++)
    {
        uint32_t o = offsets[i];
        double t = m.S(m.L(c + o) * w2);
        t = m.S(m.L(a + o) * w0 + t);
        double bv = m.L(b + o);
        double r = i < 2 ? m.S(-(bv * w1 + t)) : m.S(bv * w1 + t);
        if (m.nan)
            return std::nullopt;
        m.Store(out + 4 * i, r);
    }
    std::optional<double> length = m.Normalize(out);
    if (!length)
        return std::nullopt;
    return float(*length);
})

// basis_from_forward_and_up(r3 forward, r4 fallback, r5 up or null, r6
// out) -> r6: out +0 = forward (words). With up: left (out +12) = (f.z u.y
// - u.z f.y, u.z f.x - f.z u.x, u.x f.y - f.x u.y) stored z, x, y,
// normalized; out +0 = (u.z l.y - l.z u.y, l.z u.x - u.z l.x, l.x u.y -
// l.y u.x) stored y, z, x, normalized. Without: out.z = 0.0, normalized;
// a zero length (`bne`) retries with the fallback's words (z = 0.0), then
// (1, 0, 0); out +12 = (-out.y, out.x, 0.0). __savegprlr_29, f31 at -40
// and the 128-byte frame recorded (name unconfirmed).
namespace
{
    std::optional<uint32_t> BasisFromForwardAndUp(Math& m, const CallFrame& call, uint32_t forward, uint32_t fallback, uint32_t up, uint32_t out)
    {
        StoreOverlay& memory = m.memory;
        uint32_t sp = call.sp;
        call.SaveGprLr(memory, 29);
        cseries::StoreRegister(memory, sp - 40, call.f31);
        memory.Store32(sp - 128, sp);
        m.CopyWords(out, forward);
        if (up != 0)
        {
            uint32_t left = out + 12;
            double uy = m.L(up + 4), fx = m.L(forward + 0), ux = m.L(up + 0);
            double f8 = m.S(fx * uy);
            double fy = m.L(forward + 4), uz = m.L(up + 8), fz = m.L(forward + 8);
            double f6 = m.S(uz * fy), f7 = m.S(fz * ux);
            double lz = m.S(ux * fy - f8), lx = m.S(fz * uy - f6), ly = m.S(uz * fx - f7);
            if (m.nan)
                return std::nullopt;
            m.Store(left + 8, lz);
            m.Store(left + 0, lx);
            m.Store(left + 4, ly);
            if (!m.Normalize(left))
                return std::nullopt;
            uy = m.L(up + 4);
            ux = m.L(up + 0);
            uz = m.L(up + 8);
            lx = m.L(left + 0);
            ly = m.L(left + 4);
            lz = m.L(left + 8);
            f7 = m.S(uz * lx);
            f8 = m.S(ly * ux);
            f6 = m.S(lz * uy);
            double o4 = m.S(lz * ux - f7), o8 = m.S(lx * uy - f8), o0 = m.S(uz * ly - f6);
            if (m.nan)
                return std::nullopt;
            m.Store(out + 4, o4);
            m.Store(out + 8, o8);
            m.Store(out + 0, o0);
            if (!m.Normalize(out))
                return std::nullopt;
            return out;
        }
        double zero = m.L(kRealZero);
        m.Store(out + 8, zero);
        std::optional<double> length = m.Normalize(out);
        if (!length)
            return std::nullopt;
        if (*length == zero)
        {
            m.CopyWords(out, fallback);
            m.Store(out + 8, zero);
            length = m.Normalize(out);
            if (!length)
                return std::nullopt;
            if (*length == zero)
                m.CopyWords(out, kAxisX);
        }
        double y = m.L(out + 4), x = m.L(out + 0);
        if (m.nan)
            return std::nullopt;
        m.Store(out + 12, -y);
        m.Store(out + 16, x);
        m.Store(out + 20, zero);
        return out;
    }
}

H3_REPLACE_STORES(8236DAA0, basis_from_forward_and_up, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    Math m{ memory };
    return BasisFromForwardAndUp(m, CallFrame::Entry(ctx), ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32);
})

// basis_from_forward_with_up_fallback(r3 forward, r4 up, r5 out forward,
// r6 out left, r7 out up) -> r7: F = forward (words), normalized, (1, 0,
// 0) when that gives 0.0 (`bne`); L = (F.z u.y - u.z F.y, u.z F.x - F.z
// u.x, u.x F.y - F.x u.y) stored z, x, y, normalized; a zero length: F
// within 1e-4 of (0, 0, +-1) (`bge` / `blt`: NaN fails) picks v = (1, 0,
// 0), else (0, 0, 1), through the frame +80 .. +88, L = (F.z v.y - F.y
// v.z, F.x v.z - F.z v.x, F.y v.x - F.x v.y) stored z, y, x, normalized;
// U = (L.z F.y - L.y F.z, L.x F.z - L.z F.x, L.y F.x - L.x F.y) stored z,
// x, y, normalized. __savegprlr_26, f31 at -64 and the 160-byte frame
// recorded (name unconfirmed).
namespace
{
    std::optional<uint32_t> BasisFromForwardWithUpFallback(Math& m, const CallFrame& call, uint32_t source, uint32_t up, uint32_t forward, uint32_t left, uint32_t upOut)
    {
        StoreOverlay& memory = m.memory;
        uint32_t sp = call.sp, frame = sp - 160;
        call.SaveGprLr(memory, 26);
        cseries::StoreRegister(memory, sp - 64, call.f31);
        memory.Store32(frame, sp);
        m.CopyWords(forward, source);
        std::optional<double> length = m.Normalize(forward);
        if (!length)
            return std::nullopt;
        double zero = m.L(kRealZero);
        if (*length == zero)
            m.CopyWords(forward, kAxisX);
        double uy = m.L(up + 4), fx = m.L(forward + 0), ux = m.L(up + 0);
        double f8 = m.S(fx * uy);
        double fy = m.L(forward + 4), uz = m.L(up + 8), fz = m.L(forward + 8);
        double f6 = m.S(uz * fy), f7 = m.S(fz * ux);
        double lz = m.S(ux * fy - f8), lx = m.S(fz * uy - f6), ly = m.S(uz * fx - f7);
        if (m.nan)
            return std::nullopt;
        m.Store(left + 8, lz);
        m.Store(left + 0, lx);
        m.Store(left + 4, ly);
        length = m.Normalize(left);
        if (!length)
            return std::nullopt;
        if (*length == zero)
        {
            double eps = m.L(kRealEpsilon);
            fx = m.L(forward + 0);
            auto near = [&](double value) { return ppc::Abs(value) < eps; };
            bool axis = near(fx) && near(m.L(forward + 4)) && near(m.S(m.L(forward + 8) - m.L(kRealOne)));
            if (!axis)
                axis = near(fx) && near(m.L(forward + 4)) && near(m.S(m.L(forward + 8) - m.L(kRealMinusOne)));
            double v[3];
            FrameVector(m, frame, axis ? kAxisX : kAxisZ, v);
            fy = m.L(forward + 4);
            fz = m.L(forward + 8);
            f7 = m.S(fz * v[0]);
            f8 = m.S(fx * v[1]);
            f6 = m.S(fy * v[2]);
            double a = m.S(fy * v[0] - f8), b = m.S(fx * v[2] - f7), c = m.S(fz * v[1] - f6);
            if (m.nan)
                return std::nullopt;
            m.Store(left + 8, a);
            m.Store(left + 4, b);
            m.Store(left + 0, c);
            if (!m.Normalize(left))
                return std::nullopt;
        }
        fy = m.L(forward + 4);
        lx = m.L(left + 0);
        fx = m.L(forward + 0);
        f8 = m.S(lx * fy);
        ly = m.L(left + 4);
        fz = m.L(forward + 8);
        lz = m.L(left + 8);
        f6 = m.S(ly * fz);
        f7 = m.S(lz * fx);
        double u8 = m.S(ly * fx - f8), u0 = m.S(lz * fy - f6), u4 = m.S(lx * fz - f7);
        if (m.nan)
            return std::nullopt;
        m.Store(upOut + 8, u8);
        m.Store(upOut + 0, u0);
        m.Store(upOut + 4, u4);
        if (!m.Normalize(upOut))
            return std::nullopt;
        return upOut;
    }
}

H3_REPLACE_STORES(820BBCF0, basis_from_forward_with_up_fallback, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    Math m{ memory };
    return BasisFromForwardWithUpFallback(m, CallFrame::Entry(ctx), ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32);
})

// basis_from_forward_and_up_axis(r3 up, r4 forward, r5 out up, r6 out
// left, r7 out forward) -> r5: F (r7) = forward (words), normalized, (0,
// 0, 1) when that gives 0.0; L = (u.z F.y - F.z u.y, F.z u.x - u.z F.x,
// F.x u.y - u.x F.y) stored z, x, y, normalized; a zero length: F within
// 1e-4 of (+-1, 0, 0) picks v = (0, 0, 1), else (1, 0, 0), through the
// frame +80 .. +88, L = (F.y v.z - F.z v.y, F.z v.x - F.x v.z, F.x v.y -
// F.y v.x) stored z, y, x, normalized; U (r5) = (L.y F.z - L.z F.y, L.z
// F.x - L.x F.z, L.x F.y - L.y F.x) stored z, x, y, normalized.
// __savegprlr_26, f31 at -64 and the 160-byte frame recorded (name
// unconfirmed).
namespace
{
    std::optional<uint32_t> BasisFromForwardAndUpAxis(Math& m, const CallFrame& call, uint32_t up, uint32_t source, uint32_t upOut, uint32_t left, uint32_t forward)
    {
        StoreOverlay& memory = m.memory;
        uint32_t sp = call.sp, frame = sp - 160;
        call.SaveGprLr(memory, 26);
        cseries::StoreRegister(memory, sp - 64, call.f31);
        memory.Store32(frame, sp);
        m.CopyWords(forward, source);
        std::optional<double> length = m.Normalize(forward);
        if (!length)
            return std::nullopt;
        double zero = m.L(kRealZero);
        if (*length == zero)
            m.CopyWords(forward, kAxisZ);
        double fy = m.L(forward + 4), ux = m.L(up + 0), fx = m.L(forward + 0);
        double f8 = m.S(ux * fy);
        double uy = m.L(up + 4), fz = m.L(forward + 8), uz = m.L(up + 8);
        double f6 = m.S(fz * uy), f7 = m.S(uz * fx);
        double lz = m.S(fx * uy - f8), lx = m.S(uz * fy - f6), ly = m.S(fz * ux - f7);
        if (m.nan)
            return std::nullopt;
        m.Store(left + 8, lz);
        m.Store(left + 0, lx);
        m.Store(left + 4, ly);
        length = m.Normalize(left);
        if (!length)
            return std::nullopt;
        if (*length == zero)
        {
            fx = m.L(forward + 0);
            double eps = m.L(kRealEpsilon);
            auto near = [&](double value) { return ppc::Abs(value) < eps; };
            bool axis = near(m.S(fx - m.L(kRealOne))) && near(m.L(forward + 4)) && near(m.L(forward + 8));
            if (!axis)
                axis = near(m.S(fx - m.L(kRealMinusOne))) && near(m.L(forward + 4)) && near(m.L(forward + 8));
            double v[3];
            FrameVector(m, frame, axis ? kAxisZ : kAxisX, v);
            fy = m.L(forward + 4);
            fz = m.L(forward + 8);
            f7 = m.S(fy * v[0]);
            f8 = m.S(fx * v[2]);
            f6 = m.S(fz * v[1]);
            double a = m.S(fx * v[1] - f7), b = m.S(fz * v[0] - f8), c = m.S(fy * v[2] - f6);
            if (m.nan)
                return std::nullopt;
            m.Store(left + 8, a);
            m.Store(left + 4, b);
            m.Store(left + 0, c);
            if (!m.Normalize(left))
                return std::nullopt;
        }
        ly = m.L(left + 4);
        fx = m.L(forward + 0);
        lx = m.L(left + 0);
        f8 = m.S(ly * fx);
        fy = m.L(forward + 4);
        lz = m.L(left + 8);
        fz = m.L(forward + 8);
        f6 = m.S(lz * fy);
        f7 = m.S(lx * fz);
        double u8 = m.S(lx * fy - f8), u0 = m.S(ly * fz - f6), u4 = m.S(lz * fx - f7);
        if (m.nan)
            return std::nullopt;
        m.Store(upOut + 8, u8);
        m.Store(upOut + 0, u0);
        m.Store(upOut + 4, u4);
        if (!m.Normalize(upOut))
            return std::nullopt;
        return upOut;
    }
}

H3_REPLACE_STORES(8219CA28, basis_from_forward_and_up_axis, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    Math m{ memory };
    return BasisFromForwardAndUpAxis(m, CallFrame::Entry(ctx), ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32);
})

// direction_step_limited(r3 reference, r4 vector, r5 out, r7 limit flag,
// r8 out flag, f1 rate) -> 1 when out = n x step, else 0 (out = vector's
// words): n = vector (words) normalized in the frame +80; step = rate x
// TLS 188 +8. With r7's low byte: dot(reference, n) (z, y, x) below 0.0
// (`bge`) and |vector| above 0.8 (`ble`): t = (|v| - 0.8) x 0.2380952
// capped at 1.0 (`blt`: NaN caps), *r8 = 1, step += t^2 x 20 x the tick
// seconds. |v| above step (`ble`) scales. __savegprlr_27, f31 at -56 and
// the 160-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(822B19F8, direction_step_limited, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t reference = ctx.r3.u32, vector = ctx.r4.u32, out = ctx.r5.u32, sp = ctx.r1.u32, frame = sp - 160;
    StoreOverlay memory(stores);
    SaveGprLr(memory, ctx, 27);
    cseries::StoreRegister(memory, sp - 56, ctx.f31.u64);
    memory.Store32(frame, sp);
    Math m{ memory };
    double rate = m.Check(ctx.f1.f64);
    uint32_t n = frame + 80;
    m.CopyWords(n, vector);
    std::optional<double> length = m.Normalize(n);
    if (!length)
        return std::nullopt;
    double seconds = m.L(objects::TlsSlot(ctx, kGameTime) + 8);
    double step = m.S(seconds * rate);
    double nz = m.L(n + 8), ny = m.L(n + 4), nx = m.L(n + 0);
    if ((ctx.r7.u32 & 0xFF) != 0)
    {
        double d = m.S(m.L(reference + 8) * nz);
        d = m.S(m.L(reference + 4) * ny + d);
        d = m.S(m.L(reference + 0) * nx + d);
        if (m.nan)
            return std::nullopt;
        if (d < m.L(kRealZero) && *length > m.L(kRealPointEight))
        {
            double t = m.S(m.S(*length - m.L(kRealPointEight)) * m.L(kRealTurnScale));
            double one = m.L(kRealOne);
            if (!(t < one))
                t = one;
            memory.Store8(ctx.r8.u32, 1);
            t = m.S(t * t);
            t = m.S(t * m.L(kRealTwenty));
            step = m.S(t * seconds + step);
        }
    }
    if (m.nan)
        return std::nullopt;
    if (*length > step)
    {
        double x = m.S(nx * step), y = m.S(ny * step), z = m.S(nz * step);
        if (m.nan)
            return std::nullopt;
        m.Store(out + 0, x);
        m.Store(out + 4, y);
        m.Store(out + 8, z);
        return 1u;
    }
    m.CopyWords(out, vector);
    return 0u;
})

// actor_offset_direction_update(r3 record, r4 actor) -> r3, or the frame
// vector's address when it normalizes: d = record +12..+20 - actor
// +1824..+1832 to the frame +80 (x, z, y stored in that order); d^2 =
// (y^2 + (z^2 + x^2)) below 400.0 (`bge`: NaN skips) -> record +40 =
// normalize(frame +80), and with actor byte +85 record +52..+60 = the
// unit vector's words. LR, r30 / r31 and the 128-byte frame recorded
// (name unconfirmed).
H3_REPLACE_STORES(82561B00, actor_offset_direction_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t record = ctx.r3.u32, actor = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 128;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    Math m{ memory };
    double x = m.S(m.L(record + 12) - m.L(actor + 1824));
    m.Store(frame + 80, x);
    double xx = m.S(x * x);
    double z = m.S(m.L(record + 20) - m.L(actor + 1832));
    m.Store(frame + 88, z);
    double y = m.S(m.L(record + 16) - m.L(actor + 1828));
    m.Store(frame + 84, y);
    double d = m.S(z * z + xx);
    d = m.S(y * y + d);
    if (m.nan)
        return std::nullopt;
    if (!(d < m.L(kRealRange400)))
        return ctx.r3.u32;
    std::optional<double> length = m.Normalize(frame + 80);
    if (!length)
        return std::nullopt;
    m.Store(record + 40, *length);
    if (memory.Load8(actor + 85) != 0)
        m.CopyWords(record + 52, frame + 80);
    return frame + 80;
})

// planar_offset_toward_radius(r3 owner, r4 a, r5 out, r6 b, f1 scale, f2
// turn) -> 1: d = (a.x - b.x, a.y - b.y, 0.0) in the frame +80 (+88 =
// 0.0 first); inside = d.x^2 + d.y^2 below (owner +3260)^2 (`blt`: NaN
// outside). Outside: normalize(d) and d = n x +3260. out +0 = ((d.y f1 -
// d.x f2) x +3264), +4 = ((d.x f1 + d.y f2) x +3264 re-read), bytes +12 =
// 5 / 6, +14 = 1 / 2 (inside / outside), +13 = 0. __savegprlr_29, f30 /
// f31 at -48 / -40 and the 144-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(824A3E58, planar_offset_toward_radius, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t owner = ctx.r3.u32, a = ctx.r4.u32, out = ctx.r5.u32, b = ctx.r6.u32, sp = ctx.r1.u32, frame = sp - 144;
    StoreOverlay memory(stores);
    SaveGprLr(memory, ctx, 29);
    cseries::StoreRegister(memory, sp - 48, ctx.f30.u64);
    cseries::StoreRegister(memory, sp - 40, ctx.f31.u64);
    memory.Store32(frame, sp);
    Math m{ memory };
    double scale = m.Check(ctx.f1.f64), turn = m.Check(ctx.f2.f64);
    m.Store(frame + 88, m.L(kRealZero));
    double dx = m.S(m.L(a + 0) - m.L(b + 0));
    double dy = m.S(m.L(a + 4) - m.L(b + 4));
    double radius = m.L(owner + 3260);
    radius = m.S(radius * radius);
    m.Store(frame + 80, dx);
    m.Store(frame + 84, dy);
    double d = m.S(dy * dy + m.S(dx * dx));
    if (m.nan)
        return std::nullopt;
    bool inside = d < radius;
    if (!inside)
    {
        if (!m.Normalize(frame + 80))
            return std::nullopt;
        double r = m.L(owner + 3260);
        dx = m.S(r * m.L(frame + 80));
        dy = m.S(r * m.L(frame + 84));
    }
    double f12 = m.S(dx * turn), f10 = m.S(dy * turn);
    double x = m.S(dy * scale - f12), y = m.S(dx * scale + f10);
    x = m.S(x * m.L(owner + 3264));
    if (m.nan)
        return std::nullopt;
    m.Store(out + 0, x);
    memory.Store8(out + 12, inside ? 5 : 6);
    y = m.S(y * m.L(owner + 3264));
    if (m.nan)
        return std::nullopt;
    m.Store(out + 4, y);
    memory.Store8(out + 14, inside ? 1 : 2);
    memory.Store8(out + 13, 0);
    return 1u;
})

// axes_from_planar_offset(r3 source, r4 out) -> 1: frame +80 = source
// +24 / +28 (ld / std), copied as reals to frame +112 / +116, +120 = 0.0.
// Defaults: row 1 = (1, 0, 0), row 2 = (0, 1, 0). Source +32 above 0.0
// (`ble`: NaN keeps the defaults): frame +88 = 0.0, frame +80 / +84 =
// -(o x 0.5 - p) for the offset at 0x828977A0 +136 / +140 (fnmsubs),
// normalized (n) -> row 2 = n's words, row 1 = (n.y - n.z 0, n.x 0 - n.y
// 0, n.z 0 - n.x) (frame +96 .. +104). out +0 = 1.0, +4 = row 1, +16 =
// row 2, +28 = (0, 0, 1), +40 = frame +112 .. +120. __savegprlr_27, f31
// at -56 and the 192-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(8249B908, axes_from_planar_offset, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t source = ctx.r3.u32, out = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 192;
    StoreOverlay memory(stores);
    SaveGprLr(memory, ctx, 27);
    cseries::StoreRegister(memory, sp - 56, ctx.f31.u64);
    memory.Store32(frame, sp);
    Math m{ memory };
    memory.Store32(frame + 80, memory.Load32(source + 24));
    memory.Store32(frame + 84, memory.Load32(source + 28));
    uint32_t xBits = memory.Load32(frame + 80), yBits = memory.Load32(frame + 84);
    memory.Store32(frame + 112, objects::FloatRegisterBits(xBits));
    memory.Store32(frame + 116, objects::FloatRegisterBits(yBits));
    double zero = m.L(kRealZero);
    memory.Store32(frame + 120, objects::FloatRegisterBits(memory.Load32(kRealZero)));
    uint32_t row1[3], row2[3];
    for (uint32_t i = 0; i < 3; i++)
    {
        row1[i] = memory.Load32(kAxisX + 4 * i);
        row2[i] = memory.Load32(kAxisY + 4 * i);
    }
    if (double(memory.LoadFloat(source + 32)) > zero)
    {
        double half = m.L(kRealHalf);
        memory.Store32(frame + 88, objects::FloatRegisterBits(memory.Load32(kRealZero)));
        double x = m.S(-(m.L(kPlanarOffset + 136) * half - m.L(frame + 80)));
        double y = m.S(-(m.L(kPlanarOffset + 140) * half - m.L(frame + 84)));
        if (m.nan)
            return std::nullopt;
        m.Store(frame + 80, x);
        m.Store(frame + 84, y);
        if (!m.Normalize(frame + 80))
            return std::nullopt;
        double nz = m.L(frame + 88), ny = m.L(frame + 84), nx = m.L(frame + 80);
        for (uint32_t i = 0; i < 3; i++)
            row2[i] = memory.Load32(frame + 80 + 4 * i);
        double f0 = m.S(nz * zero), f11 = m.S(ny * zero);
        double a = m.S(ny - f0), c = m.S(nx * zero - f11), b = m.S(f0 - nx);
        if (m.nan)
            return std::nullopt;
        m.Store(frame + 96, a);
        m.Store(frame + 104, c);
        m.Store(frame + 100, b);
        for (uint32_t i = 0; i < 3; i++)
            row1[i] = memory.Load32(frame + 96 + 4 * i);
    }
    memory.Store32(out + 0, objects::FloatRegisterBits(memory.Load32(kRealOne)));
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(out + 4 + 4 * i, row1[i]);
    uint32_t last[3] = { memory.Load32(frame + 112), memory.Load32(frame + 116), memory.Load32(frame + 120) };
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(out + 16 + 4 * i, row2[i]);
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(out + 28 + 4 * i, memory.Load32(kAxisZ + 4 * i));
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(out + 40 + 4 * i, last[i]);
    return 1u;
})

// object_up_vectors_reset(r3 object handle, r5 vector or null, r6 up or
// null) -> r3 as it came, or r5 when it normalizes: for an object (TLS
// 168) with no parent (+16 NONE), its definition's +908 bit 3 clear, the
// word at its s16 +358 offset neither 7 nor 8 and byte +1218 not 3: r6
// with +8 not 1.0 (`beq`: NaN differs) -> (0, 0, 1); r5 with +8 not 0.0
// -> +8 = 0.0, normalized, a zero length (`bne`) -> (1, 0, 0). LR, r30 /
// r31, f31 and the 112-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(82345E80, object_up_vectors_reset, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t vector = ctx.r5.u32, up = ctx.r6.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    cseries::StoreRegister(memory, sp - 32, ctx.f31.u64);
    memory.Store32(sp - 112, sp);
    uint32_t header = memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + 68) + ((ctx.r3.u32 << 4) & 0x000FFFF0);
    uint32_t object = memory.Load32(header + 12);
    if (memory.Load32(object + 16) != 0xFFFFFFFF)
        return ctx.r3.u32;
    uint32_t definition = memory.Load32(memory.Load32(kTagTable) + ((memory.Load32(object) << 3) & 0x7FFF8) + 4);
    if (((memory.Load32(definition + 908) >> 3) & 1) != 0)
        return ctx.r3.u32;
    int32_t kind = int32_t(memory.Load32(object + uint32_t(int32_t(int16_t(memory.Load16(object + 358))))));
    if (kind == 7)
        return ctx.r3.u32;
    kind = int32_t(memory.Load32(object + uint32_t(int32_t(int16_t(memory.Load16(object + 358))))));
    if (kind == 8 || memory.Load8(object + 1218) == 3)
        return ctx.r3.u32;
    Math m{ memory };
    if (up != 0 && !(double(memory.LoadFloat(up + 8)) == double(objects::LoadFloat(kRealOne))))
        m.CopyWords(up, kAxisZ);
    if (vector == 0)
        return ctx.r3.u32;
    double zero = double(objects::LoadFloat(kRealZero));
    if (double(memory.LoadFloat(vector + 8)) == zero)
        return ctx.r3.u32;
    m.Store(vector + 8, zero);
    std::optional<double> length = m.Normalize(vector);
    if (!length)
        return std::nullopt;
    if (*length == zero)
        m.CopyWords(vector, kAxisX);
    return vector;
})

namespace
{
    // vector3d_up_perpendicular (8209AED0) as its original runs, called
    // with call's stack pointer / LR / r30 / r31 / f30 / f31: LR, r30 /
    // r31, f30 at -40, f31 at -32 and its 144-byte frame recorded; the
    // frame vector u = (v.y, -v.x, 0.0) normalized, (1, 0, 0) when that
    // gives 0.0 (`bne`); b = v x u stored z, y, x. false on a NaN.
    bool UpPerpendicular(Math& m, const CallFrame& call, uint32_t a, uint32_t b)
    {
        StoreOverlay& memory = m.memory;
        double zero = double(objects::LoadFloat(kRealZero));
        uint32_t sp2 = call.sp, frame2 = sp2 - 144, u = frame2 + 80;
        memory.Store32(sp2 - 8, call.lr);
        cseries::StoreRegister(memory, sp2 - 24, call.r[30 - 14]);
        cseries::StoreRegister(memory, sp2 - 16, call.r[31 - 14]);
        cseries::StoreRegister(memory, sp2 - 40, call.f30);
        cseries::StoreRegister(memory, sp2 - 32, call.f31);
        memory.Store32(frame2, sp2);
        double vy = m.L(a + 4), vx = m.L(a + 0);
        m.Store(u + 0, vy);
        m.Store(u + 8, zero);
        m.Store(u + 4, -vx);
        if (m.nan)
            return false;
        std::optional<double> length = m.Normalize(u);
        if (!length)
            return false;
        if (*length == zero)
            m.CopyWords(u, kAxisX);
        double u1 = m.L(u + 4);
        vy = m.L(a + 4);
        double f9 = m.S(vx * u1);
        double vz = m.L(a + 8), u0 = m.L(u + 0), u2 = m.L(u + 8);
        double f8 = m.S(vz * u0);
        double f7 = m.S(vy * u2);
        double z = m.S(vy * u0 - f9);
        double y = m.S(vx * u2 - f8);
        double x = m.S(vz * u1 - f7);
        if (m.nan)
            return false;
        m.Store(b + 8, z);
        m.Store(b + 4, y);
        m.Store(b + 0, x);
        return true;
    }
}

// object_axes_orthonormalize(r3 object handle, r4 forward, r5 up) -> r4,
// or r5 once up normalizes: c = up x forward (b.x a.z - a.x b.z, b.z a.y
// - b.y a.z, a.x b.y - b.x a.y), up = forward x c (stored z, y, x);
// normalize(forward) not above 0.0 (`ble`: NaN too) -> forward / up =
// the object's (TLS 168) +96 / +108 words; else normalize(up) not above
// 0.0 -> vector3d_up_perpendicular(forward, up) (8209AED0, inlined as its
// original runs it: its LR / r30 / r31 / f30 / f31 saves, back chain and
// the frame vector (f.y, -f.x, 0.0) normalized, (1, 0, 0) when that
// gives 0.0, recorded below our frame; up = f x u stored z, y, x).
// __savegprlr_29, f31 at -40 and the 128-byte frame recorded (name
// unconfirmed).
H3_REPLACE_STORES(8231B138, object_axes_orthonormalize, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t a = ctx.r4.u32, b = ctx.r5.u32, sp = ctx.r1.u32, frame = sp - 128;
    StoreOverlay memory(stores);
    SaveGprLr(memory, ctx, 29);
    cseries::StoreRegister(memory, sp - 40, ctx.f31.u64);
    memory.Store32(frame, sp);
    Math m{ memory };
    double bz = m.L(b + 8), ay = m.L(a + 4), az = m.L(a + 8), ax = m.L(a + 0), by = m.L(b + 4);
    double f7 = m.S(ax * bz);
    double bx = m.L(b + 0);
    double f8 = m.S(by * az), f6 = m.S(bx * ay);
    double cy = m.S(bx * az - f7), cx = m.S(bz * ay - f8), cz = m.S(ax * by - f6);
    f7 = m.S(ax * cy);
    f8 = m.S(az * cx);
    f6 = m.S(ay * cz);
    double z = m.S(ay * cx - f7), y = m.S(ax * cz - f8), x = m.S(az * cy - f6);
    if (m.nan)
        return std::nullopt;
    m.Store(b + 8, z);
    m.Store(b + 4, y);
    m.Store(b + 0, x);
    std::optional<double> length = m.Normalize(a);
    if (!length)
        return std::nullopt;
    double zero = m.L(kRealZero);
    if (!(*length > zero))
    {
        uint32_t object = memory.Load32(memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + 68) + ((ctx.r3.u32 << 4) & 0x000FFFF0) + 12);
        m.CopyWords(a, object + 96);
        m.CopyWords(b, object + 108);
        return a;
    }
    length = m.Normalize(b);
    if (!length)
        return std::nullopt;
    if (*length > zero)
        return b;
    // 8209AED0(a, b) with r30 / r31 = r4 / r5, f31 = 0.0 (ours), f30 the
    // caller's.
    CallFrame call = CallFrame::Entry(ctx);
    call.sp = frame;
    call.lr = 0x8231B1DC;
    call.R(30) = ctx.r4.u64;
    call.R(31) = ctx.r5.u64;
    call.f31 = ppc::Bits(zero);
    if (!UpPerpendicular(m, call, a, b))
        return std::nullopt;
    return b;
})

// direction2d_from_points(r3 source, r4 fallback, r5 out, r6 out normal)
// -> r3 as it came, or r5 when it falls back: out = source +0 / +4
// (words), normalized in place (vector2d_normalize's steps, inlined: y^2
// then + x^2); a length below 1e-4 or 0.0 (`bne`) -> out = the fallback's
// two words, negated when source +8 is above 0.0 (`ble`: NaN keeps them),
// vector2d_normalize(out) (820AE678, frameless), (1, 0) (ld / std of
// 0x8203AACC) when that gives 0.0. Then r6 +0 = -out.y, +4 = out.x. LR,
// r30 / r31, f31 and the 112-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(820F0500, direction2d_from_points, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t source = ctx.r3.u32, fallback = ctx.r4.u32, out = ctx.r5.u32, normal = ctx.r6.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    cseries::StoreRegister(memory, sp - 32, ctx.f31.u64);
    memory.Store32(sp - 112, sp);
    Math m{ memory };
    uint32_t result = ctx.r3.u32;
    memory.Store32(out + 0, memory.Load32(source + 0));
    double x = m.L(out + 0);
    memory.Store32(out + 4, memory.Load32(source + 4));
    double y = m.L(out + 4);
    double zero = m.L(kRealZero);
    double length = m.S(y * y);
    length = m.S(x * x + length);
    length = m.S(std::sqrt(length));
    if (m.nan)
        return std::nullopt;
    bool fall = true;
    if (!(ppc::Abs(length) < m.L(kRealEpsilon)))
    {
        double inverse = m.S(m.L(kRealOne) / length);
        double nx = m.S(x * inverse), ny = m.S(y * inverse);
        if (m.nan)
            return std::nullopt;
        m.Store(out + 0, nx);
        m.Store(out + 4, ny);
        fall = length == zero;
    }
    if (fall)
    {
        memory.Store32(out + 0, memory.Load32(fallback + 0));
        memory.Store32(out + 4, memory.Load32(fallback + 4));
        if (double(memory.LoadFloat(source + 8)) > zero)
        {
            double a = m.L(out + 0), b = m.L(out + 4);
            if (m.nan)
                return std::nullopt;
            m.Store(out + 0, -a);
            m.Store(out + 4, -b);
        }
        result = out;
        std::optional<double> normalized = m.Normalize(out, 2);
        if (!normalized)
            return std::nullopt;
        if (*normalized == zero)
        {
            memory.Store32(out + 0, memory.Load32(kAxisX + 0));
            memory.Store32(out + 4, memory.Load32(kAxisX + 4));
        }
    }
    double ny = m.L(out + 4);
    if (m.nan)
        return std::nullopt;
    m.Store(normal + 0, -ny);
    memory.Store32(normal + 4, objects::FloatRegisterBits(memory.Load32(out + 0)));
    return result;
})

namespace
{
    // circle_tangent_point's body (82575930) called with the caller's
    // registers at the bl (CallFrame: sp, LR, r30 / r31, f29 .. f31): its
    // frame recorded; r3 as it leaves it (the point, or its frame + 80).
    std::optional<uint32_t> CircleTangentPoint(StoreOverlay& memory, const CallFrame& call, uint32_t point, uint32_t center,
        uint32_t side, uint32_t out, double radius)
    {
        uint32_t sp = call.sp, frame = sp - 144;
        memory.Store32(sp - 8, call.lr);
        cseries::StoreRegister(memory, sp - 24, call.r[30 - 14]);
        cseries::StoreRegister(memory, sp - 16, call.r[31 - 14]);
        cseries::StoreRegister(memory, sp - 48, call.f29);
        cseries::StoreRegister(memory, sp - 40, call.f30);
        cseries::StoreRegister(memory, sp - 32, call.f31);
        memory.Store32(frame, sp);
        Math m{ memory };
        radius = m.Check(radius);
        double ay = m.L(point + 4), ax = m.L(point + 0), cy = m.L(center + 4), cx = m.L(center + 0);
        double dy = m.S(ay - cy), dx = m.S(ax - cx);
        double zero = m.L(kRealZero);
        double d2 = m.S(dx * dx + m.S(dy * dy));
        if (m.nan)
            return std::nullopt;
        double k = d2 > zero ? m.S(radius / d2) : zero;
        double h = m.S(-(radius * radius - d2));
        if (m.nan)
            return std::nullopt;
        if (h > zero)
        {
            double s = m.S(std::sqrt(h));
            double f11 = m.S(dy * radius), f8 = m.S(dy * s), f9 = m.S(dx * s), f13 = m.S(dx * radius);
            double f5 = m.S(f11 - f9), f7 = m.S(f13 + f8);
            f8 = m.S(f13 - f8);
            double f4 = m.S(f9 + f11);
            double y1 = m.S(f5 * k + cy), x1 = m.S(f7 * k + cx), x2 = m.S(f8 * k + cx), y2 = m.S(f4 * k + cy);
            if (m.nan)
                return std::nullopt;
            m.Store(frame + 84, y1);
            m.Store(frame + 80, x1);
            m.Store(frame + 88, x2);
            m.Store(frame + 92, y2);
            double ey = m.L(point + 4);
            double e1 = m.S(y1 - ey), e2 = m.S(x1 - ax), e3 = m.S(x2 - ax), e4 = m.S(y2 - ey);
            double cross = m.S(e4 * e2 - m.S(e3 * e1));
            if (m.nan)
                return std::nullopt;
            uint32_t positive = cross > zero ? 1 : 0;
            uint32_t pick = (side & 0xFF) == positive ? 0 : 8;
            uint32_t a = memory.Load32(frame + 80 + pick), b = memory.Load32(frame + 84 + pick);
            memory.Store32(out + 0, a);
            memory.Store32(out + 4, b);
            return point;
        }
        m.Store(frame + 80, dx);
        m.Store(frame + 84, dy);
        std::optional<double> length = m.Normalize(frame + 80, 2);
        if (!length)
            return std::nullopt;
        if (*length == zero)
        {
            memory.Store32(frame + 80, memory.Load32(kAxisY + 0));
            memory.Store32(frame + 84, memory.Load32(kAxisY + 4));
        }
        double x = m.S(m.L(frame + 80) * radius + cx);
        if (m.nan)
            return std::nullopt;
        m.Store(out + 0, x);
        double y = m.S(m.L(frame + 84) * radius + m.L(center + 4));
        if (m.nan)
            return std::nullopt;
        m.Store(out + 4, y);
        return frame + 80;
    }
}

// circle_tangent_point(r3 point, r4 center, r5 unused, r6 side, r7 out,
// f1 radius) -> r3 as it came, or the frame vector when the point is
// inside: d = point - center, d2 = d.x^2 + d.y^2 (single steps); k =
// radius / d2 when d2 > 0.0 (`ble`: NaN -> 0.0); h = d2 - radius^2
// (fnmsubs). h above 0.0 (`ble`): the two tangent points (frame +80 / +88
// as (x, y) pairs) from s = sqrt(h): (c.x + (d.x r + d.y s) k, c.y + (d.y
// r - d.x s) k) and (c.x + (d.x r - d.y s) k, c.y + (s d.x + d.y r) k);
// the second pair unless the side byte equals (cross of the two offsets
// above 0.0, `bgt`); out = its two words. Otherwise d (frame +80) through
// vector2d_normalize (820AE678, inlined), (0, 1) (0x8203AAD8, ld / std)
// for 0.0; out = c + n x radius (fmadds). LR, r30 / r31, f29 .. f31 and the
// 144-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(82575930, circle_tangent_point, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    return CircleTangentPoint(memory, CallFrame::Entry(ctx), ctx.r3.u32, ctx.r4.u32, ctx.r6.u32, ctx.r7.u32, ctx.f1.f64);
})

// circle_tangent_pair_point(r3 a, r4 center, r5 b, r6 unused, r7 side, r10
// out, f1 radius) -> what the second circle_tangent_point left in r3:
// radius' = f1 + 0.05 (0x82022838); out = the center's words; t1 =
// 82575930(a, side) into frame +80, t2 = 82575930(b, side == 0) into frame
// +88 (inlined with their frames: LR 0x8211F92C / 0x8211F94C, r30 / r31 =
// r10 / r4, f31 = radius'). d = (t2.y - c.y)(t1.x - c.x) - (t1.y - c.y)
// (t2.x - c.x) (fmsubs); |d| not below 1e-4 (`blt`: NaN computes) -> q =
// radius'^2 / d, out = (-((t1.y - t2.y) q - c.x) (fnmsubs), (t1.x - t2.x) q
// + c.y), kept when |out - c|^2 is not above 4 radius'^2 (`ble`: NaN
// keeps). Otherwise (or for a short d) out = t1 + u radius', u = (t1 - a)
// normalized in 2D (fsqrts), (0, 1) (0x8203AAD8, ld / std into frame +80)
// below 1e-4 or for 0.0. __savegprlr_26, f31 at -64 and the 160-byte frame
// recorded (name unconfirmed).
H3_REPLACE_STORES(8211F8D0, circle_tangent_pair_point, {
    // lis -32254 + 9500 + 796 = 0x82022838 (0.05), + 31880 = 0x8202A1A4
    // (4.0).
    constexpr uint32_t kRealTwentieth = 0x82022838;
    constexpr uint32_t kRealFour = 0x8202A1A4;
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t a = ctx.r3.u32, center = ctx.r4.u32, b = ctx.r5.u32, out = ctx.r10.u32, sp = ctx.r1.u32, frame = sp - 160;
    StoreOverlay memory(stores);
    SaveGprLr(memory, ctx, 26);
    cseries::StoreRegister(memory, sp - 64, ctx.f31.u64);
    memory.Store32(frame, sp);
    Math m{ memory };
    double radius = m.S(m.Check(ctx.f1.f64) + m.L(kRealTwentieth));
    if (m.nan)
        return std::nullopt;
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(out + o, memory.Load32(center + o));
    CallFrame call = CallFrame::Entry(ctx);
    call.sp = frame;
    call.R(30) = ctx.r10.u64;
    call.R(31) = ctx.r4.u64;
    call.f31 = ppc::Bits(radius);
    call.lr = 0x8211F92C;
    uint32_t side = ctx.r7.u32 & 0xFF;
    if (!CircleTangentPoint(memory, call, a, center, side, frame + 80, radius))
        return std::nullopt;
    call.lr = 0x8211F94C;
    std::optional<uint32_t> result = CircleTangentPoint(memory, call, b, center, side == 0 ? 1 : 0, frame + 88, radius);
    if (!result)
        return std::nullopt;
    double cx = m.L(center + 0), cy = m.L(center + 4);
    double t1y = m.L(frame + 84), t2x = m.L(frame + 88);
    double e1 = m.S(t1y - cy), e2 = m.S(t2x - cx);
    double t2y = m.L(frame + 92), t1x = m.L(frame + 80);
    double e3 = m.S(t2y - cy), e4 = m.S(t1x - cx);
    double epsilon = m.L(kRealEpsilon);
    double d = m.S(e3 * e4 - m.S(e1 * e2));
    if (m.nan)
        return std::nullopt;
    bool solved = false;
    if (!(std::fabs(d) < epsilon))
    {
        solved = true;
        double r2 = m.S(radius * radius);
        double dy = m.S(e1 - e3), dx = m.S(e4 - e2);
        double y = m.L(center + 4);
        double q = m.S(r2 / d);
        double oy = m.S(dx * q + y);
        double ox = m.S(ppc::Fnmsub(dy, q, cx));
        if (m.nan)
            return std::nullopt;
        m.Store(out + 4, oy);
        m.Store(out + 0, ox);
    }
    if (solved)
    {
        double px = m.L(out + 0) , qx = m.L(center + 0);
        double sx = m.S(px - qx);
        double py = m.L(out + 4), qy = m.L(center + 4);
        double sy = m.S(py - qy);
        double limit = m.S(m.S(radius * radius) * m.L(kRealFour));
        double s2 = m.S(sx * sx + m.S(sy * sy));
        if (m.nan)
            return std::nullopt;
        if (!(s2 > limit))
            return result;
    }
    double ux = m.S(t1x - m.L(a + 0)), uy = m.S(t1y - m.L(a + 4));
    double length = m.S(std::sqrt(m.S(uy * uy + m.S(ux * ux))));
    if (m.nan)
        return std::nullopt;
    double nx, ny;
    bool fallback = std::fabs(length) < epsilon;
    if (!fallback)
    {
        double inverse = m.S(m.L(kRealOne) / length);
        nx = m.S(inverse * ux);
        ny = m.S(uy * inverse);
        fallback = length == m.L(kRealZero);
    }
    if (fallback)
    {
        memory.Store32(frame + 80, memory.Load32(kAxisY + 0));
        memory.Store32(frame + 84, memory.Load32(kAxisY + 4));
        ny = m.L(frame + 84);
        nx = m.L(frame + 80);
    }
    double x = m.S(nx * radius + t1x);
    double y = m.S(ny * radius + t1y);
    if (m.nan)
        return std::nullopt;
    m.Store(out + 0, x);
    m.Store(out + 4, y);
    return result;
})

// object_set_planar_forward(r3 object handle, r4 direction) -> r3 as it
// came (the object has a parent: +16 not NONE), else the frame vector:
// frame +80 = the direction's two words (ld / std), vector2d_normalize
// (820AE678, inlined); a length above 0.0 (`ble`) -> the object's (TLS
// 168) +96 / +100 = the unit x / y, +104 = 0.0, +108 .. +116 = (0, 0, 1).
// LR, r31 and the 112-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(82354B38, object_set_planar_forward, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    uint32_t object = memory.Load32(memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + 68) + ((ctx.r3.u32 << 4) & 0x000FFFF0) + 12);
    if (memory.Load32(object + 16) != 0xFFFFFFFF)
        return ctx.r3.u32;
    memory.Store32(frame + 80, memory.Load32(ctx.r4.u32 + 0));
    memory.Store32(frame + 84, memory.Load32(ctx.r4.u32 + 4));
    Math m{ memory };
    std::optional<double> length = m.Normalize(frame + 80, 2);
    if (!length)
        return std::nullopt;
    double zero = m.L(kRealZero);
    if (*length > zero)
    {
        memory.Store32(object + 96, objects::FloatRegisterBits(memory.Load32(frame + 80)));
        memory.Store32(object + 100, objects::FloatRegisterBits(memory.Load32(frame + 84)));
        m.Store(object + 104, zero);
        m.CopyWords(object + 108, kAxisZ);
    }
    return frame + 80;
})

namespace
{
    // object_get_origin (8209A080, a verified H3_REPLACE_STORES native,
    // object_output_queries.cpp) called at sp with return address lr: its
    // LR and back chain (96 bytes) recorded, then out = the object's +84
    // words without a parent (+16 NONE), else the point transformed by the
    // parent's node matrix (s16 parent +316 + 52 x s8 +20) as its native
    // computes it (820ADE58 inlined, frameless), every step through m.
    void ObjectOriginCall(Math& m, const PPCContext& ctx, uint32_t sp, uint32_t lr, uint32_t handle, uint32_t out)
    {
        StoreOverlay& memory = m.memory;
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 96, sp);
        uint32_t objectsData = memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + 68);
        uint32_t data = memory.Load32(objectsData + ((handle << 4) & 0x000FFFF0) + 12);
        uint32_t parent = memory.Load32(data + 16);
        uint32_t point = data + 84;
        if (parent == 0xFFFFFFFF)
        {
            for (uint32_t i = 0; i < 12; i += 4)
                memory.Store32(out + i, memory.Load32(point + i));
            return;
        }
        uint32_t parentData = memory.Load32(objectsData + ((parent << 4) & 0x000FFFF0) + 12);
        uint32_t matrix = parentData +
            uint32_t(int32_t(int16_t(memory.Load16(parentData + 316))) + int32_t(int8_t(memory.Load8(data + 20))) * 52);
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

// object_facing_refresh(r3 record) -> record +100: LR, r30 / r31, stfd f31
// at -32 and the 112-byte frame recorded. o = the object of record +44;
// record +112 .. = o +108 .. (words); object_get_origin(record +44,
// record +124) (its frame below ours); +84 / +88 = 0.0; +100 .. = o +120
// .. (words), normalized (vector3d_normalize inlined); a length equal to
// 0.0 (`bne`: NaN doesn't copy, and declines anyway) -> +100 .. = o +96
// .. (words) (name unconfirmed).
H3_REPLACE_STORES(8224A370, object_facing_refresh, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32, frame = sp - 112, record = ctx.r3.u32;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    cseries::StoreRegister(memory, sp - 32, ctx.f31.u64);
    memory.Store32(frame, sp);
    uint32_t handle = memory.Load32(record + 44);
    uint32_t object = memory.Load32(memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + 68) + ((handle << 4) & 0x000FFFF0) + 12);
    Math m{ memory };
    m.CopyWords(record + 112, object + 108);
    ObjectOriginCall(m, ctx, frame, 0x8224A3D4, handle, record + 124);
    if (m.nan)
        return std::nullopt;
    uint32_t zero = objects::Load32(kRealZero);
    memory.Store32(record + 84, zero);
    memory.Store32(record + 88, zero);
    m.CopyWords(record + 100, object + 120);
    std::optional<double> length = m.Normalize(record + 100);
    if (!length)
        return std::nullopt;
    if (*length == double(objects::LoadFloat(kRealZero)))
        m.CopyWords(record + 100, object + 96);
    return record + 100;
})

// prop_reference_attach_to_actor(r3 actor, r4 reference) -> frame +80
// (object_get_origin's out, as the original leaves r3): LR and the
// 112-byte frame recorded. Actor (TLS 92) +100 head: the old head's (TLS
// 104) +40 = r4 when not NONE; reference +36 = the old head, head = r4,
// reference +8 = r3; object_get_origin(reference +16, frame +80) (its
// frame below ours); reference +52 = single(sqrt(single(dy^2 + single(dx^2
// + single(dz^2))))) with d = actor +856 .. - the origin (any NaN
// declines) (name unconfirmed).
H3_REPLACE_STORES(82557338, prop_reference_attach_to_actor, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    uint32_t actor = memory.Load32(objects::TlsSlot(ctx, 92) + 68) + (ctx.r3.u32 & 0xFFFF) * 2700;
    uint32_t references = memory.Load32(objects::TlsSlot(ctx, 104) + 68);
    uint32_t reference = references + (ctx.r4.u32 & 0xFFFF) * 60;
    uint32_t head = memory.Load32(actor + 100);
    if (head != 0xFFFFFFFF)
        memory.Store32(references + (head & 0xFFFF) * 60 + 40, ctx.r4.u32);
    memory.Store32(reference + 36, memory.Load32(actor + 100));
    memory.Store32(actor + 100, ctx.r4.u32);
    uint32_t object = memory.Load32(reference + 16);
    memory.Store32(reference + 8, ctx.r3.u32);
    Math m{ memory };
    uint32_t out = frame + 80;
    ObjectOriginCall(m, ctx, frame, 0x825573B8, object, out);
    double dx = m.S(m.L(actor + 856) - m.L(out + 0));
    double dz = m.S(m.L(actor + 864) - m.L(out + 8));
    double dy = m.S(m.L(actor + 860) - m.L(out + 4));
    double sum = m.S(dz * dz);
    sum = m.S(dx * dx + sum);
    sum = m.S(dy * dy + sum);
    double distance = m.S(std::sqrt(sum));
    if (m.nan)
        return std::nullopt;
    m.Store(reference + 52, distance);
    return out;
})

// ---------------------------------------------------------------------------
// Batch 37: callers of the basis builders (820BBCF0 / 8219CA28 / 8236DAA0,
// run through their helpers above with the caller's registers at the bl),
// of vector3d_up_perpendicular / object_get_orientation, of
// vectors_are_perpendicular_units, and data_iterator_next +
// object_get_origin loops.

namespace
{
    // lis -32252 - 21816 = 0x8203AAC8 (r29 in 820E2808 / 8245BE20: lis +
    // addi, a sign-extended 64-bit register); lis -32254 + 26044 =
    // 0x820265BC (0.9); lis -32256 + 3020 = 0x82000BCC (0.995); lis -32252
    // - 21896 = 0x8203AA78 (0.001); lis -32254 + 9500 + 7612 = 0x820242D8
    // (2.0), + 7608 = 0x820242D4 (3.0), - 3720 = 0x82021694 (FLT_MAX); lis
    // -32253 + 14428 = 0x8203385C (0.2).
    constexpr uint64_t kAxisTableRegister = 0xFFFFFFFF8203AAC8ull;
    constexpr uint32_t kRealPointNine = 0x820265BC;
    constexpr uint32_t kRealUnitLength = 0x82000BCC;
    constexpr uint32_t kRealThousandth = 0x8203AA78;
    constexpr uint32_t kRealThree = 0x820242D4;
    constexpr uint32_t kRealMax = 0x82021694;
    constexpr uint32_t kRealPointTwo = 0x8203385C;
    // lis -32254 + 9500 (0.0) as the 64-bit register lis + addi leaves.
    constexpr uint64_t kRealZeroRegister = 0xFFFFFFFF8202251Cull;

    constexpr uint32_t kTlsPlayers = 96;   // TLS 96: players data array (+40 the unit)
    constexpr uint32_t kTlsZones = 308;    // TLS 308: 76-byte elements (+4 a tag, +28 / +48 u16, +52 .. +72 bounds)
    constexpr uint32_t kTlsTargets = 160;  // TLS 160: 264-byte elements (+4 a point, +20 a real)

    // A frame address as the 64-bit register addi r3,r1,N builds (stwu
    // keeps r1's high word).
    uint64_t FrameRegister(const PPCContext& ctx, uint32_t address)
    {
        return (ctx.r1.u64 & 0xFFFFFFFF00000000ull) | address;
    }

    // object_get_orientation (820A1B48, frameless; a verified
    // H3_REPLACE_STORES native) as it computes, through the overlay:
    // without a parent (data +16 NONE) the forward (+96) / up (+108) words;
    // with one, each rotated by the parent's node matrix (data + s16 +316
    // + 52 x s8 node +20): out.i = row1.i y, + row2.i z, + row0.i x
    // (fmuls, two fmadds). An out of 0 is skipped.
    void ObjectOrientation(Math& m, const PPCContext& ctx, uint32_t handle, uint32_t outForward, uint32_t outUp)
    {
        StoreOverlay& memory = m.memory;
        uint32_t objectsData = memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + 68);
        uint32_t data = memory.Load32(objectsData + ((handle << 4) & 0x000FFFF0) + 12);
        uint32_t parent = memory.Load32(data + 16);
        if (parent == 0xFFFFFFFF)
        {
            if (outForward != 0)
                m.CopyWords(outForward, data + 96);
            if (outUp != 0)
                m.CopyWords(outUp, data + 108);
            return;
        }
        uint32_t parentData = memory.Load32(objectsData + ((parent << 4) & 0x000FFFF0) + 12);
        uint32_t matrix = parentData +
            uint32_t(int32_t(int16_t(memory.Load16(parentData + 316))) + int32_t(int8_t(memory.Load8(data + 20))) * 52);
        auto rotate = [&](uint32_t vector, uint32_t out) {
            double y = m.L(vector + 4), z = m.L(vector + 8), x = m.L(vector + 0);
            for (uint32_t o = 0; o < 12; o += 4)
            {
                double v = m.S(m.L(matrix + 16 + o) * y);
                v = m.S(m.L(matrix + 28 + o) * z + v);
                v = m.S(m.L(matrix + 4 + o) * x + v);
                m.Store(out + o, v);
            }
        };
        if (outForward != 0)
            rotate(data + 96, outForward);
        if (outUp != 0)
            rotate(data + 108, outUp);
    }

    // vector3d_is_unit (8212B898, frameless) as its original runs with
    // the stack pointer sp: d = single(z^2 + single(x^2 + single(y^2))) -
    // 1.0, stfs at sp - 16; unit when d's exponent isn't all ones and |d|
    // < 0.001.
    bool IsUnitCall(Math& m, uint32_t sp, uint32_t v)
    {
        double y = m.L(v + 4);
        double squared = m.S(y * y);
        double x = m.L(v + 0), z = m.L(v + 8);
        squared = m.S(x * x + squared);
        squared = m.S(z * z + squared);
        double d = m.S(squared - double(objects::LoadFloat(kRealOne)));
        m.Store(sp - 16, d);
        if ((SingleBits(d) & 0x7F800000u) == 0x7F800000u)
            return false;
        return ppc::Abs(d) < double(objects::LoadFloat(kRealThousandth));
    }

    // vectors_are_perpendicular_units (8212B7D0) as its original runs with
    // the stack pointer sp, return address lr and the caller's r30 / r31:
    // LR, r30 / r31 and its 112-byte frame recorded; both unit (8212B898
    // each, red zone below its frame) and the dot (a.y b.y, + a.z b.z, +
    // a.x b.x) stfs at its frame +80, exponent not all ones and |dot| <
    // 0.001 -> 1, else 0.
    uint32_t PerpendicularUnitsCall(Math& m, uint32_t sp, uint32_t lr, uint64_t r30, uint64_t r31, uint32_t a, uint32_t b)
    {
        StoreOverlay& memory = m.memory;
        uint32_t frame = sp - 112;
        memory.Store32(sp - 8, lr);
        cseries::StoreRegister(memory, sp - 24, r30);
        cseries::StoreRegister(memory, sp - 16, r31);
        memory.Store32(frame, sp);
        if (!IsUnitCall(m, frame, a) || !IsUnitCall(m, frame, b))
            return 0;
        double dot = m.S(m.L(a + 4) * m.L(b + 4));
        double bz = m.L(b + 8), az = m.L(a + 8), ax = m.L(a + 0), bx = m.L(b + 0);
        dot = m.S(az * bz + dot);
        dot = m.S(ax * bx + dot);
        m.Store(frame + 80, dot);
        if ((SingleBits(dot) & 0x7F800000u) == 0x7F800000u)
            return 0;
        return ppc::Abs(dot) < double(objects::LoadFloat(kRealThousandth)) ? 1u : 0u;
    }
}

// matrix4x3_from_forward_up(r3 matrix, r4 position, r5 forward, r6 up)
// -> matrix + 28 (820BBCF0's r3): +0 = 1.0, +40 .. +48 = 0.0 (lfs /
// stfs), basis_from_forward_with_up_fallback(r5, r6, +4, +16, +28) (its
// frame below ours, r30 / r31 = r4 / r3), then +40 .. = the position's
// words. LR, r30 / r31 and the 112-byte frame recorded (name
// unconfirmed).
H3_REPLACE_STORES(8210B0B8, matrix4x3_from_forward_up, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t matrix = ctx.r3.u32, position = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    Math m{ memory };
    memory.Store32(matrix + 0, objects::FloatRegisterBits(objects::Load32(kRealOne)));
    uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
    for (uint32_t o = 40; o <= 48; o += 4)
        memory.Store32(matrix + o, zero);
    CallFrame call = CallFrame::Entry(ctx);
    call.sp = frame;
    call.lr = 0x8210B10C;
    call.R(30) = ctx.r4.u64;
    call.R(31) = ctx.r3.u64;
    std::optional<uint32_t> result =
        BasisFromForwardWithUpFallback(m, call, ctx.r5.u32, ctx.r6.u32, matrix + 4, matrix + 16, matrix + 28);
    if (!result)
        return std::nullopt;
    m.CopyWords(matrix + 40, position);
    return *result;
})

// vector_to_basis_local(r3, r4 flag byte, r5 vector, r6 forward, r7 out)
// -> r7: flag set -> basis_from_forward_with_up_fallback(r6, (0, 0, 1)
// at 0x8203AAE4, frame +112 F, +80 L, +96 U) (its frame below ours); out
// = (v . r6, v . L, v . U) (x first: v.z w.z, + v.y w.y, + v.x w.x for the
// first, v.x w.x, + v.z w.z, + v.y w.y for the others). Clear -> out =
// (v.x f.x + v.y f.y, v.x (-f.y) + v.y f.x, 0.0) (2D). Then
// normalize(out). __savegprlr_29 and the 160-byte frame recorded; the
// original leaves f1 = the length (callers checked: none reads it)
// (name unconfirmed).
H3_REPLACE_STORES(820BBBD0, vector_to_basis_local, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t v = ctx.r5.u32, forward = ctx.r6.u32, out = ctx.r7.u32, sp = ctx.r1.u32, frame = sp - 160;
    StoreOverlay memory(stores);
    SaveGprLr(memory, ctx, 29);
    memory.Store32(frame, sp);
    Math m{ memory };
    if ((ctx.r4.u32 & 0xFF) != 0)
    {
        CallFrame call = CallFrame::Entry(ctx);
        call.sp = frame;
        call.lr = 0x820BBC14;
        call.R(29) = ctx.r6.u64;
        call.R(30) = ctx.r7.u64;
        call.R(31) = ctx.r5.u64;
        if (!BasisFromForwardWithUpFallback(m, call, forward, kAxisZ, frame + 112, frame + 80, frame + 96))
            return std::nullopt;
        double d = m.S(m.L(forward + 8) * m.L(v + 8));
        d = m.S(m.L(forward + 4) * m.L(v + 4) + d);
        d = m.S(m.L(v + 0) * m.L(forward + 0) + d);
        if (m.nan)
            return std::nullopt;
        m.Store(out + 0, d);
        for (uint32_t axis : { frame + 80, frame + 96 })
        {
            d = m.S(m.L(v + 0) * m.L(axis + 0));
            d = m.S(m.L(v + 8) * m.L(axis + 8) + d);
            d = m.S(m.L(v + 4) * m.L(axis + 4) + d);
            if (m.nan)
                return std::nullopt;
            m.Store(out + (axis == frame + 80 ? 4 : 8), d);
        }
    }
    else
    {
        double fy = m.L(forward + 4), vy = m.L(v + 4);
        double d = m.S(vy * fy);
        double fx = m.L(forward + 0), vx = m.L(v + 0);
        d = m.S(vx * fx + d);
        if (m.nan)
            return std::nullopt;
        m.Store(out + 0, d);
        d = m.S(m.L(v + 4) * fx);
        vx = m.L(v + 0);
        m.Store(out + 8, double(objects::LoadFloat(kRealZero)));
        d = m.S(vx * ppc::Neg(fy) + d);
        if (m.nan)
            return std::nullopt;
        m.Store(out + 4, d);
    }
    if (!m.Normalize(out))
        return std::nullopt;
    return out;
})

// camera_target_offset_update(r3 counter, r4 out, r5 record) -> frame +80
// (normalize's r3): basis_from_forward_with_up_fallback(record +260, (0,
// 0, 1), frame +112 F, +96 L, +80 U) (its frame below ours; r26 = r3,
// r28 = r4, r29 = 0x8203AAC8 as lis / addi leave it, r30 = record +260,
// r31 = r5); s = record +340 .. +348 x record +32; definition (record +8)
// +176 bit 0 -> U = (0, 0, 1) words; step = TLS 188 +8 x record +352; d =
// (F s.x + L s.y + U s.z) - record +308 .., stfs at frame +96 .., copied as
// words to +80 ..; normalize(+80) > step (`ble`: NaN copies) -> d =
// unit x step, else the +96 words again; out +12 .. = record +308 .. + d;
// *r3 = *r3 - 1, 0 when not above 0 (addic.). __savegprlr_26, f31 at
// -64 and the 192-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(820E2808, camera_target_offset_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t counter = ctx.r3.u32, out = ctx.r4.u32, record = ctx.r5.u32, sp = ctx.r1.u32, frame = sp - 192;
    StoreOverlay memory(stores);
    SaveGprLr(memory, ctx, 26);
    cseries::StoreRegister(memory, sp - 64, ctx.f31.u64);
    memory.Store32(frame, sp);
    Math m{ memory };
    uint32_t source = record + 260;
    CallFrame call = CallFrame::Entry(ctx);
    call.sp = frame;
    call.lr = 0x820E2848;
    call.R(26) = ctx.r3.u64;
    call.R(28) = ctx.r4.u64;
    call.R(29) = kAxisTableRegister;
    call.R(30) = ctx.r5.u64 + 260;
    call.R(31) = ctx.r5.u64;
    if (!BasisFromForwardWithUpFallback(m, call, source, kAxisZ, frame + 112, frame + 96, frame + 80))
        return std::nullopt;
    uint32_t definition = memory.Load32(record + 8);
    double scale = m.L(record + 32);
    double sx = m.S(m.L(record + 340) * scale);
    double sy = m.S(m.L(record + 344) * scale);
    double sz = m.S(m.L(record + 348) * scale);
    if ((memory.Load32(definition + 176) & 1) != 0)
        m.CopyWords(frame + 80, kAxisZ);
    double step = m.S(m.L(objects::TlsSlot(ctx, kGameTime) + 8) * m.L(record + 352));
    double d[3];
    for (uint32_t i = 0; i < 3; i++)
    {
        // F (record +260) x s.x, + L (+96) x s.y, + U (+80) x s.z.
        double v = m.S(m.L(source + 4 * i) * sx);
        v = m.S(m.L(frame + 96 + 4 * i) * sy + v);
        v = m.S(m.L(frame + 80 + 4 * i) * sz + v);
        d[i] = v;
    }
    for (uint32_t i = 0; i < 3; i++)
    {
        d[i] = m.S(d[i] - m.L(record + 308 + 4 * i));
        m.Store(frame + 96 + 4 * i, d[i]);
    }
    if (m.nan)
        return std::nullopt;
    uint32_t words[3];
    for (uint32_t i = 0; i < 3; i++)
        words[i] = memory.Load32(frame + 96 + 4 * i);
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(frame + 80 + 4 * i, words[i]);
    std::optional<double> length = m.Normalize(frame + 80);
    if (!length)
        return std::nullopt;
    if (*length > step)
    {
        for (uint32_t i = 0; i < 3; i++)
            d[i] = m.S(m.L(frame + 80 + 4 * i) * step);
    }
    else
    {
        for (uint32_t i = 0; i < 3; i++)
        {
            memory.Store32(frame + 96 + 4 * i, words[i]);
            d[i] = m.L(frame + 96 + 4 * i);
        }
    }
    for (uint32_t i = 0; i < 3; i++)
    {
        double v = m.S(m.L(record + 308 + 4 * i) + d[i]);
        if (m.nan)
            return std::nullopt;
        m.Store(out + 12 + 4 * i, v);
    }
    int32_t count = int32_t(memory.Load32(counter)) - 1;
    memory.Store32(counter, uint32_t(count > 0 ? count : 0));
    return frame + 80;
})

namespace
{
    // matrix4x3_from_axis_matrix's body (8238CD68) called with call (sp,
    // LR and the registers as the caller holds them at the bl): what it
    // stores and returns (out + 4, 8219CA28's r3).
    std::optional<uint32_t> AxisMatrixCall(Math& m, const CallFrame& call, uint32_t forward, uint32_t source, uint32_t out)
    {
        StoreOverlay& memory = m.memory;
        uint32_t frame = call.sp - 96;
        memory.Store32(call.sp - 8, call.lr);
        cseries::StoreRegister(memory, call.sp - 16, call.r[31 - 14]);
        memory.Store32(frame, call.sp);
        memory.Store32(out + 40, memory.Load32(source + 40));
        uint32_t word44 = memory.Load32(source + 44);
        memory.Store32(out + 44, word44);
        memory.Store32(out + 48, memory.Load32(source + 48));
        memory.Store32(out + 0, objects::FloatRegisterBits(memory.Load32(source + 0)));
        CallFrame inner = call;
        inner.sp = frame;
        inner.lr = 0x8238CDC0;
        inner.R(31) = word44;
        return BasisFromForwardAndUpAxis(m, inner, source + 4, forward, out + 4, out + 16, out + 28);
    }
}

// matrix4x3_from_axis_matrix(r3 forward, r4 source matrix, r5 out matrix)
// -> out + 4 (8219CA28's r3): out +40 .. = source +40 .. (words), out +0
// = source +0 (lfs / stfs), then basis_from_forward_and_up_axis(source
// +4, r3, out +4, out +16, out +28) (its frame below ours; r31 = the
// source +44 word as the copy left it). LR, r31 and the 96-byte frame
// recorded (AxisMatrixCall; name unconfirmed).
H3_REPLACE_STORES(8238CD68, matrix4x3_from_axis_matrix, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    Math m{ memory };
    return AxisMatrixCall(m, CallFrame::Entry(ctx), ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
})

// object_basis_offset_get(r3 object, r4 flag byte, r5 out forward, r6 out
// up, r7 out offset) -> r6 (normalize's r3): object_get_orientation(r3,
// r5, 0) (frameless); basis_from_forward_and_up(data +400, data +96,
// data +108 or 0 by the flag, frame +80) (its frame below ours; r29 / r30
// / r31 = r6 / r7 / data); *r7 = +80 .. x data +496, + left (+92 ..) x
// data +500 (fmuls, then fmadds); *r6 = data +412 .. words; flag -> *r6 =
// a x (*r6 x a) with a = data +108 .. (two cross products), else *r6 +8
// = 0.0; normalize(*r6) == 0.0 (`bne`) -> data +412 .. words again.
// __savegprlr_28, f31 at -48 and the 160-byte frame recorded (name
// unconfirmed).
H3_REPLACE_STORES(8236DC20, object_basis_offset_get, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t handle = ctx.r3.u32, upOut = ctx.r6.u32, offset = ctx.r7.u32, sp = ctx.r1.u32, frame = sp - 160;
    bool flag = (ctx.r4.u32 & 0xFF) != 0;
    StoreOverlay memory(stores);
    SaveGprLr(memory, ctx, 28);
    cseries::StoreRegister(memory, sp - 48, ctx.f31.u64);
    memory.Store32(frame, sp);
    Math m{ memory };
    uint32_t data = memory.Load32(memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + 68) + ((handle << 4) & 0x000FFFF0) + 12);
    ObjectOrientation(m, ctx, handle, ctx.r5.u32, 0);
    if (m.nan)
        return std::nullopt;
    CallFrame call = CallFrame::Entry(ctx);
    call.sp = frame;
    call.lr = 0x8236DC88;
    call.R(28) = ctx.r4.u64 & 0xFF;
    call.R(29) = ctx.r6.u64;
    call.R(30) = ctx.r7.u64;
    call.R(31) = data;
    if (!BasisFromForwardAndUp(m, call, data + 400, data + 96, flag ? data + 108 : 0, frame + 80))
        return std::nullopt;
    double a = m.L(data + 496);
    double p[3];
    for (uint32_t i = 0; i < 3; i++)
    {
        p[i] = m.S(m.L(frame + 80 + 4 * i) * a);
        if (m.nan)
            return std::nullopt;
        m.Store(offset + 4 * i, p[i]);
    }
    double b = m.L(data + 500);
    for (uint32_t i = 0; i < 3; i++)
    {
        double v = m.S(m.L(frame + 92 + 4 * i) * b + p[i]);
        if (m.nan)
            return std::nullopt;
        m.Store(offset + 4 * i, v);
    }
    m.CopyWords(upOut, data + 412);
    double zero = m.L(kRealZero);
    if (flag)
    {
        double ax = m.L(data + 108), ay = m.L(data + 112), az = m.L(data + 116);
        double uz = m.L(upOut + 8), uy = m.L(upOut + 4), ux = m.L(upOut + 0);
        double f4 = m.S(ax * uz), f5 = m.S(uy * az), f3 = m.S(ux * ay);
        double cx = m.S(ux * az - f4), cz = m.S(uz * ay - f5), cy = m.S(ax * uy - f3);
        double f10 = m.S(ax * cx), f11 = m.S(az * cz), f9 = m.S(ay * cy);
        double z = m.S(ay * cz - f10), y = m.S(ax * cy - f11), x = m.S(az * cx - f9);
        if (m.nan)
            return std::nullopt;
        m.Store(upOut + 8, z);
        m.Store(upOut + 4, y);
        m.Store(upOut + 0, x);
    }
    else
        m.Store(upOut + 8, zero);
    std::optional<double> length = m.Normalize(upOut);
    if (!length)
        return std::nullopt;
    if (*length == zero)
        m.CopyWords(upOut, data + 412);
    return upOut;
})

// object_axes_from_ground_normal(r3 object, r4 record) -> r3 / r4 +128 /
// +140 as the original leaves it: data byte +442 == 1 and u16 +364 bit 5
// clear -> record +140 .. = data +548 .. (words), c = +128 x +140 (a.z
// b.y ... stored at frame +80 ..), normalize(c) > 0.0 (`ble`) -> +128 =
// +140 x c stored y, x, z, normalize(+128) != 0.0 (`beq`) -> done (r3 =
// record +128); a failed test -> object_get_orientation(r3, +128, +140)
// (frameless; r3 = the object). Otherwise vector3d_up_perpendicular(+128,
// +140) (8209AED0 with its frame; r30 / r31 = r4 + 140 / + 128, r3 =
// record +140). __savegprlr_28, f31 at -48 and the 144-byte frame
// recorded (name unconfirmed).
H3_REPLACE_STORES(82525328, object_axes_from_ground_normal, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t handle = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 144;
    uint32_t forward = ctx.r4.u32 + 128, up = ctx.r4.u32 + 140;
    StoreOverlay memory(stores);
    SaveGprLr(memory, ctx, 28);
    cseries::StoreRegister(memory, sp - 48, ctx.f31.u64);
    memory.Store32(frame, sp);
    Math m{ memory };
    uint32_t data = memory.Load32(memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + 68) + ((handle << 4) & 0x000FFFF0) + 12);
    if (memory.Load8(data + 442) != 1 || ((memory.Load16(data + 364) >> 5) & 1) != 0)
    {
        CallFrame call = CallFrame::Entry(ctx);
        call.sp = frame;
        call.lr = 0x82525458;
        call.R(28) = ctx.r3.u64;
        call.R(29) = 0;
        call.R(30) = ctx.r4.u64 + 140;
        call.R(31) = ctx.r4.u64 + 128;
        if (!UpPerpendicular(m, call, forward, up))
            return std::nullopt;
        return up;
    }
    m.CopyWords(up, data + 548);
    uint32_t c = frame + 80;
    double bz = m.L(up + 8), ay = m.L(forward + 4), az = m.L(forward + 8);
    double f8 = m.S(ay * bz);
    double bx = m.L(up + 0), ax = m.L(forward + 0);
    double f7 = m.S(bx * az);
    double by = m.L(up + 4);
    double f6 = m.S(ax * by);
    double c0 = m.S(az * by - f8), c1 = m.S(ax * bz - f7), c2 = m.S(bx * ay - f6);
    if (m.nan)
        return std::nullopt;
    m.Store(c + 0, c0);
    m.Store(c + 4, c1);
    m.Store(c + 8, c2);
    std::optional<double> length = m.Normalize(c);
    if (!length)
        return std::nullopt;
    double zero = m.L(kRealZero);
    if (*length > zero)
    {
        double uy = m.L(up + 4), ux = m.L(up + 0), uz = m.L(up + 8);
        double cx = m.L(c + 0), cz = m.L(c + 8);
        double g7 = m.S(uz * cx);
        double cy = m.L(c + 4);
        double g6 = m.S(uy * cz), g8 = m.S(ux * cy);
        double y = m.S(ux * cz - g7), x = m.S(uz * cy - g6), z = m.S(uy * cx - g8);
        if (m.nan)
            return std::nullopt;
        m.Store(forward + 4, y);
        m.Store(forward + 0, x);
        m.Store(forward + 8, z);
        length = m.Normalize(forward);
        if (!length)
            return std::nullopt;
        if (!(*length == zero))
            return forward;
    }
    ObjectOrientation(m, ctx, handle, forward, up);
    if (m.nan)
        return std::nullopt;
    return handle;
})

// perpendicular_unit_from_reference(r3 a, r4 out, r5 reference or 0 for
// (0, 1, 0) at 0x8203AAD8) -> 1 when out is a unit perpendicular to a,
// else 0, or out (r4) after a short cross: |a . r| < 0.9 (`bge`: NaN
// takes the other; the dot alone may be NaN: a stale reference) -> out
// = a x r stored z, x, y (a.y r.x ... fmsubs);
// else out = a x (0, -1, 0) through 0.0 / -1.0 (stored z (fnmsubs), x,
// y); normalize(out); its length recomputed (fsqrts) > 0.995 (`ble`) and
// vectors_are_perpendicular_units(a, out) (8212B7D0 with its frame, r30 /
// r31 = r3 / r4) -> r3 = 1; else out = (0, 0, 1) (0x8203AAE4) words.
// __savegprlr_29 and the 112-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(8245BE20, perpendicular_unit_from_reference, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t a = ctx.r3.u32, out = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 112;
    uint32_t reference = ctx.r5.u32 != 0 ? ctx.r5.u32 : kAxisY;
    StoreOverlay memory(stores);
    SaveGprLr(memory, ctx, 29);
    memory.Store32(frame, sp);
    Math m{ memory };
    // The dot product only picks the branch (a NaN takes the second, which
    // doesn't read the reference): computed outside Math's NaN rule.
    double ax = m.L(a + 0), rx = double(memory.LoadFloat(reference + 0));
    double f8 = Single(rx * ax);
    double ay = m.L(a + 4), ry = double(memory.LoadFloat(reference + 4)), az = m.L(a + 8), rz = double(memory.LoadFloat(reference + 8));
    double dot = Single(ry * ay + f8);
    dot = Single(az * rz + dot);
    if (m.nan)
        return std::nullopt;
    double cz, cx, cy;
    if (ppc::Abs(dot) < m.L(kRealPointNine))
    {
        double g8 = m.S(ay * rx), g6 = m.S(az * ry), g7 = m.S(rz * ax);
        cz = m.S(ry * ax - g8);
        cx = m.S(rz * ay - g6);
        cy = m.S(az * rx - g7);
    }
    else
    {
        double zero = m.L(kRealZero), minusOne = m.L(kRealMinusOne);
        double g13 = m.S(ax * zero), g8 = m.S(az * zero);
        cz = m.S(ppc::Fnmsub(ay, minusOne, g13));
        cx = m.S(ay * zero - g8);
        cy = m.S(az * minusOne - g13);
    }
    if (m.nan)
        return std::nullopt;
    m.Store(out + 8, cz);
    m.Store(out + 0, cx);
    m.Store(out + 4, cy);
    if (!m.Normalize(out))
        return std::nullopt;
    double y = m.L(out + 4);
    double squared = m.S(y * y);
    double x = m.L(out + 0), z = m.L(out + 8);
    squared = m.S(x * x + squared);
    squared = m.S(z * z + squared);
    double length = m.S(std::sqrt(squared));
    if (m.nan)
        return std::nullopt;
    uint32_t result = out;
    if (length > m.L(kRealUnitLength))
    {
        result = PerpendicularUnitsCall(m, frame, 0x8245BF1C, ctx.r3.u64, ctx.r4.u64, a, out);
        if (m.nan)
            return std::nullopt;
        if (result != 0)
            return result;
    }
    m.CopyWords(out, kAxisZ);
    return result;
})

// zone_players_inside_update(r3 zone handle) -> 0: zone = TLS 308 element
// (76 bytes); radius = 3.0, or the zone's tag (+4) +24 + 0.2 when that is
// above 0.0 (`ble`); u16 +28 = 0; for each player (TLS 96, an iterator at
// frame +100: data_iterator_next with its frame below ours) whose unit
// (+40) isn't NONE: object_get_origin(unit, frame +80); per axis the
// distance outside [+52, +56] / [+60, +64] / [+68, +72] (`bgt` above,
// `bge` inside -> 0.0); squared sum (y^2, + z^2, + x^2) < radius^2
// (`blt`) -> u16 +28 |= 1 << the player's ordinal (slw: bit 0x20 gives
// 0); the iterator's element at frame +96 each step. Then s16 +48 above
// 0 -> - 1. __savegprlr_29 and the 144-byte frame recorded (name
// unconfirmed).
H3_REPLACE_STORES(8255BE80, zone_players_inside_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32, frame = sp - 144;
    StoreOverlay memory(stores);
    SaveGprLr(memory, ctx, 29);
    memory.Store32(frame, sp);
    Math m{ memory };
    uint32_t zones = memory.Load32(objects::TlsSlot(ctx, kTlsZones) + 68);
    uint64_t zoneRegister = uint64_t(zones) + uint64_t((ctx.r3.u32 & 0xFFFF) * 76);
    uint32_t zone = uint32_t(zoneRegister);
    double zero = m.L(kRealZero);
    double radius = m.L(kRealThree);
    uint32_t tag = memory.Load32(memory.Load32(kTagTable) + ((memory.Load32(zone + 4) << 3) & 0x0007FFF8) + 4);
    double size = m.L(tag + 24);
    if (size > zero)
        radius = m.S(size + m.L(kRealPointTwo));
    if (m.nan)
        return std::nullopt;
    uint32_t iterator = frame + 100;
    memory.Store32(frame + 108, 0xFFFFFFFF);
    memory.Store16(zone + 28, 0);
    memory.Store32(frame + 104, 0xFFFFFFFF);
    memory.Store32(frame + 100, objects::TlsSlot(ctx, kTlsPlayers));
    uint64_t ordinal = 0;
    std::optional<uint32_t> element =
        cseries::DataIteratorNextCall(memory, frame, 0x8255BF14, ordinal, zoneRegister, FrameRegister(ctx, iterator));
    if (!element)
        return std::nullopt;
    memory.Store32(frame + 96, *element);
    for (uint32_t steps = 0; *element != 0; steps++)
    {
        if (steps > 0x10000)
            return std::nullopt;
        uint32_t unit = memory.Load32(*element + 40);
        if (unit != 0xFFFFFFFF)
        {
            ObjectOriginCall(m, ctx, frame, 0x8255BF38, unit, frame + 80);
            double outside[3];
            for (uint32_t i = 0; i < 3; i++)
            {
                double high = m.L(zone + 56 + 8 * i), value = m.L(frame + 80 + 4 * i);
                if (value > high)
                    outside[i] = m.S(value - high);
                else
                {
                    double low = m.L(zone + 52 + 8 * i);
                    outside[i] = value < low ? m.S(low - value) : zero;
                }
            }
            double squared = m.S(outside[1] * outside[1]);
            double limit = m.S(radius * radius);
            squared = m.S(outside[2] * outside[2] + squared);
            squared = m.S(outside[0] * outside[0] + squared);
            if (m.nan)
                return std::nullopt;
            if (squared < limit)
            {
                uint32_t shift = uint32_t(int32_t(int16_t(uint16_t(ordinal))));
                uint32_t bit = (shift & 0x20) != 0 ? 0 : 1u << (shift & 0x1F);
                memory.Store16(zone + 28, uint16_t(bit | memory.Load16(zone + 28)));
            }
        }
        ordinal = uint64_t(int64_t(int16_t(uint16_t(ordinal + 1))));
        element = cseries::DataIteratorNextCall(memory, frame, 0x8255C018, ordinal, zoneRegister, FrameRegister(ctx, iterator));
        if (!element)
            return std::nullopt;
        memory.Store32(frame + 96, *element);
    }
    int32_t count = int16_t(memory.Load16(zone + 48));
    if (count > 0)
        memory.Store16(zone + 48, uint16_t(count - 1));
    return 0u;
})

// target_nearest_player_distance_update(r3 target handle) -> 0: target =
// TLS 160 element (264 bytes); best = FLT_MAX (0x82021694); for each
// player (TLS 96, an iterator at frame +100: data_iterator_next with its
// frame below ours; r30 = 0x8202251C as lis / addi leave it) whose unit
// (+40) isn't NONE: object_get_origin(unit, frame +80); distance =
// single(sqrt(dy^2 + (dx^2 + dz^2))) (target +4 .. - origin) < best
// (`bge`: NaN no) -> best, found; the element at frame +96 each step.
// Target +20 = best when found, else 0.0 (words). __savegprlr_29 and the
// 144-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(825559A8, target_nearest_player_distance_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32, frame = sp - 144;
    StoreOverlay memory(stores);
    SaveGprLr(memory, ctx, 29);
    memory.Store32(frame, sp);
    Math m{ memory };
    double best = m.L(kRealMax);
    uint32_t iterator = frame + 100;
    memory.Store32(frame + 108, 0xFFFFFFFF);
    memory.Store32(frame + 104, 0xFFFFFFFF);
    memory.Store32(frame + 100, objects::TlsSlot(ctx, kTlsPlayers));
    uint32_t targets = memory.Load32(objects::TlsSlot(ctx, kTlsTargets) + 68);
    uint64_t targetRegister = uint64_t(targets) + uint64_t((ctx.r3.u32 & 0xFFFF) * 264);
    uint32_t target = uint32_t(targetRegister);
    bool found = false;
    std::optional<uint32_t> element =
        cseries::DataIteratorNextCall(memory, frame, 0x82555A00, kRealZeroRegister, targetRegister, FrameRegister(ctx, iterator));
    if (!element)
        return std::nullopt;
    memory.Store32(frame + 96, *element);
    for (uint32_t steps = 0; *element != 0; steps++)
    {
        if (steps > 0x10000)
            return std::nullopt;
        uint32_t unit = memory.Load32(*element + 40);
        if (unit != 0xFFFFFFFF)
        {
            ObjectOriginCall(m, ctx, frame, 0x82555A20, unit, frame + 80);
            double dx = m.S(m.L(target + 4) - m.L(frame + 80));
            double dz = m.S(m.L(target + 12) - m.L(frame + 88));
            double dy = m.S(m.L(target + 8) - m.L(frame + 84));
            double squared = m.S(dz * dz);
            squared = m.S(dx * dx + squared);
            squared = m.S(dy * dy + squared);
            double distance = m.S(std::sqrt(squared));
            if (m.nan)
                return std::nullopt;
            if (distance < best)
            {
                best = distance;
                found = true;
            }
        }
        element = cseries::DataIteratorNextCall(memory, frame, 0x82555A6C, kRealZeroRegister, targetRegister, FrameRegister(ctx, iterator));
        if (!element)
            return std::nullopt;
        memory.Store32(frame + 96, *element);
    }
    if (found)
        m.Store(target + 20, best);
    else
        memory.Store32(target + 20, objects::FloatRegisterBits(objects::Load32(kRealZero)));
    return 0u;
})

// object_matrix_offset_back(r3 object, r4 matrix) -> r3 as it came, or
// matrix4x3_from_axis_matrix's (8238CD68, AxisMatrixCall, LR 0x8238E7DC,
// r30 = data + 108, r31 = r4, f31 = the offset): the object data's +160
// not NONE and byte +1218 == 1 -> d = the definition (data +0 tag) +920;
// 8238CD68(data +108, r4, r4) (in place); +40 / +44 += d x 0.0 (fmuls,
// fadds), +48 += d; then +40 .. +48 += data +108 .. x -d (fmadds). LR, r30
// / r31, f31 (stfd) and the 112-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(8238E760, object_matrix_offset_back, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t matrix = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    Math m{ memory };
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    cseries::StoreRegister(memory, sp - 32, ctx.f31.u64);
    memory.Store32(frame, sp);
    uint32_t data = memory.Load32(memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + 68) + ((ctx.r3.u32 << 4) & 0x000FFFF0) + 12);
    if (memory.Load32(data + 160) == 0xFFFFFFFF || memory.Load8(data + 1218) != 1)
        return ctx.r3.u32;
    uint32_t axis = data + 108;
    uint32_t definition = memory.Load32(memory.Load32(kTagTable) + ((memory.Load32(data + 0) << 3) & 0x0007FFF8) + 4);
    double offset = m.L(definition + 920);
    CallFrame call = CallFrame::Entry(ctx);
    call.sp = frame;
    call.lr = 0x8238E7DC;
    call.R(30) = uint64_t(data) + 108;
    call.R(31) = ctx.r4.u64;
    call.f31 = ppc::Bits(offset);
    std::optional<uint32_t> result = AxisMatrixCall(m, call, axis, matrix, matrix);
    if (!result)
        return std::nullopt;
    double zero = double(objects::LoadFloat(kRealZero));
    double scaled = m.S(offset * zero);
    double negative = -offset;
    double x = m.S(m.L(matrix + 40) + scaled);
    if (m.nan)
        return std::nullopt;
    m.Store(matrix + 40, x);
    double y = m.S(m.L(matrix + 44) + scaled);
    if (m.nan)
        return std::nullopt;
    m.Store(matrix + 44, y);
    double z = m.S(m.L(matrix + 48) + offset);
    if (m.nan)
        return std::nullopt;
    m.Store(matrix + 48, z);
    for (uint32_t o = 0; o < 12; o += 4)
    {
        double v = m.S(m.L(axis + o) * negative + m.L(matrix + 40 + o));
        if (m.nan)
            return std::nullopt;
        m.Store(matrix + 40 + o, v);
    }
    return *result;
})

// vector3d_normalize_in_place(r3 vector) -> r3: length^2 = z^2 + (x^2 +
// y^2) (fmuls, fmadds unfused) equal to 0.0 (`beqlr`) -> nothing; else
// each component x single(1 / single(sqrt)), stored x, y, z. A leaf (f1
// untouched). Any NaN declines (rule 5); flush mode declines (name
// unconfirmed).
H3_REPLACE_STORES(8219E8C8, vector3d_normalize_in_place, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t v = ctx.r3.u32;
    double x = double(objects::LoadFloat(v + 0)), y = double(objects::LoadFloat(v + 4)), z = double(objects::LoadFloat(v + 8));
    if (std::isnan(x) || std::isnan(y) || std::isnan(z))
        return std::nullopt;
    double squared = Single(y * y);
    squared = Single(x * x + squared);
    squared = Single(z * z + squared);
    if (std::isnan(squared))
        return std::nullopt;
    if (squared == double(objects::LoadFloat(kRealZero)))
        return v;
    double inverse = Single(double(objects::LoadFloat(kRealOne)) / Single(std::sqrt(squared)));
    double nx = Single(x * inverse), ny = Single(y * inverse), nz = Single(z * inverse);
    if (std::isnan(inverse) || std::isnan(nx) || std::isnan(ny) || std::isnan(nz))
        return std::nullopt;
    stores.Store32(v + 0, SingleBits(nx));
    stores.Store32(v + 4, SingleBits(ny));
    stores.Store32(v + 8, SingleBits(nz));
    return v;
})

// packed_normal_unpack_normalize(r3 packed, r4 out) -> f1 the normalize's
// length: LR and the 128-byte frame recorded. The word *r3 stored at frame
// +80 (lvlx, splat); the shifts at 0x82000F60 (lis -32256 + 3936: 22 /
// 11 / 0 / 0 left, 22 / 21 / 21 / 0 arithmetic right) give x = bits 0..9,
// y = bits 10..20, z = bits 21..31 (signed), lane 3 = the word; vcfsx, x
// the scales at 0x82000F50 (+3920: 1/511, 1/1023, 1/1023, 0.0; vmulfp) ->
// the 16 bytes at frame +96 (stvx; lane 3 = -0.0 for a negative word,
// else 0.0); out = lanes 0..2 (lfs / stfs), then vector3d_normalize(out)
// (Math::Normalize). The original returns r3 = out; its callers reload r3
// (after.py) (name unconfirmed).
H3_REPLACE_STORES_FLOAT(82335DC0, packed_normal_unpack_normalize, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    constexpr uint32_t kScales = 0x82000F50;
    uint32_t sp = ctx.r1.u32, frame = sp - 128, out = ctx.r4.u32;
    StoreOverlay memory(stores);
    Math m{ memory };
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    uint32_t word = memory.Load32(ctx.r3.u32);
    memory.Store32(frame + 80, word);
    int32_t lanes[4] = { int32_t(word << 22) >> 22, int32_t(word << 11) >> 21, int32_t(word) >> 21, int32_t(word) };
    uint32_t bits[4];
    for (uint32_t i = 0; i < 3; i++)
        bits[i] = SingleBits(Single(double(float(lanes[i])) * double(objects::LoadFloat(kScales + 4 * i))));
    bits[3] = lanes[3] < 0 ? 0x80000000u : 0u;  // float(word) x 0.0
    uint32_t vector = (frame + 96) & ~15u;
    for (uint32_t i = 0; i < 4; i++)
        memory.Store32(vector + 4 * i, bits[i]);
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(out + 4 * i, memory.Load32(frame + 96 + 4 * i));
    std::optional<double> length = m.Normalize(out);
    if (!length)
        return std::nullopt;
    return float(*length);
})
