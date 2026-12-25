// Vector maths for directions: work out "forward, left and up" of something, turn a direction step by step, find where a
// line touches a circle, how far away is the nearest player, unpack small vectors.
//
// To "normalize" a vector is to make it one long without changing its direction. Three such directions that stand straight on
// each other are a "basis"; together with a size and a position they are a matrix (13 numbers: size, forward, left, up,
// position). The cross product of two vectors stands straight on both; it is how the third direction is found from two. When
// the two point the same way it is 0 long, so another direction has to be taken instead.
//
// All of it has to come out exactly as on the console, to the last bit, or saved films would go differently. So every single
// step is rounded as the original does it (Math::S below), and in the original's order. "Not a number" (NaN) can't be
// imitated for sure: as soon as one comes up, the original function runs instead.
//
// Many originals leave their registers and results on the stack, where another function may read them by mistake. So these
// write them, too (SaveGprLr, CallFrame and "frame" below).
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/motor_names.h"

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

    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealPointEight = 0x82022510;  // 0.8
    constexpr uint32_t kRealEpsilon = 0x8202490C;  // 0.0001
    constexpr uint32_t kRealMinusOne = 0x82032938;  // -1.0
    constexpr uint32_t kRealTwenty = 0x82032900;  // 20.0
    constexpr uint32_t kRealTurnScale = 0x82058948;  // 0.2380952
    constexpr uint32_t kRealRange400 = 0x82000958;  // 400.0
    constexpr uint32_t kAxisX = 0x8203AACC;  // (1, 0, 0): forward
    constexpr uint32_t kAxisZ = 0x8203AAE4;  // (0, 0, 1): up
    constexpr uint32_t kWeights = 0x820254C8;  // how bright red, green and blue look to the eye: 0.2126, 0.7152, 0.0722 (this is the middle one)
    constexpr uint32_t kAxisY = 0x8203AAD8;  // (0, 1, 0): left
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kPlanarOffset = 0x828977A0;  // the player's view: +136 and +140 by how much its middle is moved

    constexpr uint32_t kTlsObjects = 168;  // TLS 168: objects (16-byte headers, +12 data)
    constexpr uint32_t kTagTable = 0x827CFF0C;  // the tag table: 8 bytes for each definition, +4 where it is

    constexpr uint32_t kGameTime = 188;  // TLS 188: +8 seconds per tick

    // Works with numbers of 32 bits, like the original, and notes whether any of them was "not a number" (NaN).
    // Then the original function has to run itself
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
        // L: load a number. S: make it a single, as the original does after each step. Both look for numbers that
        // aren't valid
        double L(uint32_t address) { return Check(double(memory.LoadFloat(address))); }
        double S(double value) { return Check(Single(value)); }
        void Store(uint32_t address, double value) { memory.Store32(address, SingleBits(value)); }
        void CopyWords(uint32_t to, uint32_t from)
        {
            for (uint32_t o = 0; o < 12; o += 4)
                memory.Store32(to + o, memory.Load32(from + o));
        }

        // Makes a direction 1 long, and returns how long it was. If it is nearly 0, it stays as it is, and the
        // result is 0. (The code of vector3d_normalize, or with 2 components vector2d_normalize)
        std::optional<double> Normalize(uint32_t v, uint32_t components = 3)
        {
            double y = L(v + 4), x = L(v + 0), z = components == 3 ? L(v + 8) : 0.0;
            // By Pythagoras: the root of x * x + y * y + z * z
            double squared = S(y * y);
            squared = S(x * x + squared);
            if (components == 3)
                squared = S(z * z + squared);
            double length = S(std::sqrt(squared));
            if (nan)
                return std::nullopt;
            // Almost 0 long: it has no direction. Leave it as it is
            if (std::fabs(length) < double(objects::LoadFloat(kRealEpsilon)))
                return double(objects::LoadFloat(kRealZero));
            // Dividing once and multiplying three times is faster than dividing three times
            double inverse = S(double(objects::LoadFloat(kRealOne)) / length);
            double out[3] = { S(x * inverse), S(y * inverse), S(z * inverse) };
            if (nan)
                return std::nullopt;
            for (uint32_t i = 0; i < components; i++)
                Store(v + 4 * i, out[i]);
            return length;
        }
    };

    // What the original function leaves on the stack: its registers from "first" on, and the return address
    void SaveGprLr(StoreOverlay& memory, const PPCContext& ctx, int first)
    {
        const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
            &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        for (int n = first; n <= 31; n++)
            cseries::StoreRegister(memory, ctx.r1.u32 - 8 * uint32_t(33 - n), registers[n - 14]->u64);
        // The address to return to
        memory.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }

    // The registers as they are when the original calls another function: that one leaves some of them on the
    // stack. Entry(ctx) is how they are at our own beginning
    struct CallFrame
    {
        uint32_t sp = 0, lr = 0;
        uint64_t r[18] = {};  // r14 .. r31
        uint64_t f29 = 0, f30 = 0, f31 = 0;

        static CallFrame Entry(const PPCContext& ctx)
        {
            // Copy everything the original function would save when it begins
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
        // One register by its number; the list begins with r14
        uint64_t& R(int n) { return r[n - 14]; }
        // What a function leaves on the stack: its registers from "first" on, and the return address
        void SaveGprLr(StoreOverlay& memory, int first) const
        {
            for (int n = first; n <= 31; n++)
                cseries::StoreRegister(memory, sp - 8 * uint32_t(33 - n), r[n - 14]);
            memory.Store32(sp - 8, lr);
        }
    };

    // A direction to take when the first choice doesn't work: forward or up. The original keeps it on the stack
    // on the way
    void FrameVector(Math& m, uint32_t frame, uint32_t source, double v[3])
    {
        for (uint32_t i = 0; i < 3; i++)
            m.memory.Store32(frame + 80 + 4 * i, m.memory.Load32(source + 4 * i));
        for (uint32_t i = 0; i < 3; i++)
            v[i] = m.L(frame + 80 + 4 * i);
    }
}

// Works out in which direction light comes, from the light of the three colours red, green and blue: each counts as
// much as the eye sees it (21, 72 and 7 percent).
//   In:  r3, r4 and r5 the light of the three colours; r6 where to put the direction
//   Out: f1 = its length before it was made one long
// (name unconfirmed)
H3_REPLACE_STORES_FLOAT(82161F78, weighted_vector_combine_normalize, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, c = ctx.r5.u32, out = ctx.r6.u32;
    StoreOverlay memory(stores);
    Math m{ memory };
    double w0 = m.L(kWeights - 4), w1 = m.L(kWeights), w2 = m.L(kWeights + 4);
    // The numbers of each colour are in another order: x is the fourth, y the second, z the third
    const uint32_t offsets[3] = { 12, 4, 8 };
    for (uint32_t i = 0; i < 3; i++)
    {
        uint32_t o = offsets[i];
        double t = m.S(m.L(c + o) * w2);
        t = m.S(m.L(a + o) * w0 + t);
        double bv = m.L(b + o);
        // x and y the other way round
        double r = i < 2 ? m.S(-(bv * w1 + t)) : m.S(bv * w1 + t);
        if (m.nan)
            return std::nullopt;
        m.Store(out + 4 * i, r);
    }
    // Make it 1 long; its length before that is the result
    std::optional<double> length = m.Normalize(out);
    if (!length)
        return std::nullopt;
    return float(*length);
})

namespace
{
    std::optional<uint32_t> BasisFromForwardAndUp(Math& m, const CallFrame& call, uint32_t forward, uint32_t fallback, uint32_t up, uint32_t out)
    {
        StoreOverlay& memory = m.memory;
        uint32_t sp = call.sp;
        // The original leaves its registers on the stack; so do we
        call.SaveGprLr(memory, 29);
        cseries::StoreRegister(memory, sp - 40, call.f31);
        memory.Store32(sp - 128, sp);
        m.CopyWords(out, forward);
        // With an up vector: left is the cross product of forward and up
        if (up != 0)
        {
            // Read all numbers first, and only then store: "out" may be the same memory as "forward"
            uint32_t left = out + 12;
            double uy = m.L(up + 4), fx = m.L(forward + 0), ux = m.L(up + 0);
            double f8 = m.S(fx * uy);
            double fy = m.L(forward + 4), uz = m.L(up + 8), fz = m.L(forward + 8);
            double f6 = m.S(uz * fy), f7 = m.S(fz * ux);
            double lz = m.S(ux * fy - f8), lx = m.S(fz * uy - f6), ly = m.S(uz * fx - f7);
            if (m.nan)
                return std::nullopt;
            // Store it, and make its length 1
            m.Store(left + 8, lz);
            m.Store(left + 0, lx);
            m.Store(left + 4, ly);
            if (!m.Normalize(left))
                return std::nullopt;
            // Then forward anew from left and up, so that all three stand straight on each other
            uy = m.L(up + 4);
            ux = m.L(up + 0);
            uz = m.L(up + 8);
            lx = m.L(left + 0);
            ly = m.L(left + 4);
            lz = m.L(left + 8);
            // The cross product of the two. The order of the steps is the original's, so that it is rounded the same
            // way
            f7 = m.S(uz * lx);
            f8 = m.S(ly * ux);
            f6 = m.S(lz * uy);
            double o4 = m.S(lz * ux - f7), o8 = m.S(lx * uy - f8), o0 = m.S(uz * ly - f6);
            // Something isn't a number: let the original function handle it
            if (m.nan)
                return std::nullopt;
            m.Store(out + 4, o4);
            m.Store(out + 8, o8);
            m.Store(out + 0, o0);
            // Make it one long
            if (!m.Normalize(out))
                return std::nullopt;
            return out;
        }
        // Without: everything is flat, "up" is the sky
        double zero = m.L(kRealZero);
        m.Store(out + 8, zero);
        std::optional<double> length = m.Normalize(out);
        if (!length)
            return std::nullopt;
        // It pointed straight up or down: take the other direction, or else the x axis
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
        // Left of a flat direction: turn it by a quarter, (x, y) becomes (-y, x)
        double y = m.L(out + 4), x = m.L(out + 0);
        if (m.nan)
            return std::nullopt;
        m.Store(out + 12, -y);
        m.Store(out + 16, x);
        m.Store(out + 20, zero);
        return out;
    }
}

// Works out forward and left from a direction and an up vector.
//   In:  r3 direction; r4 another one, in case the first has none; r5 up, or 0 to stay flat; r6 where to put
//        forward and left
//   Out: r3 = that address
// (name unconfirmed)
H3_REPLACE_STORES(8236DAA0, basis_from_forward_and_up, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    Math m{ memory };
    return BasisFromForwardAndUp(m, CallFrame::Entry(ctx), ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32);
})

namespace
{
    std::optional<uint32_t> BasisFromForwardWithUpFallback(Math& m, const CallFrame& call, uint32_t source, uint32_t up, uint32_t forward, uint32_t left, uint32_t upOut)
    {
        StoreOverlay& memory = m.memory;
        uint32_t sp = call.sp, frame = sp - 160;
        // The original leaves its registers on the stack; so do we
        call.SaveGprLr(memory, 26);
        cseries::StoreRegister(memory, sp - 64, call.f31);
        memory.Store32(frame, sp);
        m.CopyWords(forward, source);
        std::optional<double> length = m.Normalize(forward);
        if (!length)
            return std::nullopt;
        double zero = m.L(kRealZero);
        // Forward has no direction: take the x axis
        if (*length == zero)
            m.CopyWords(forward, kAxisX);
        // Left is the cross product of up and forward
        double uy = m.L(up + 4), fx = m.L(forward + 0), ux = m.L(up + 0);
        double f8 = m.S(fx * uy);
        double fy = m.L(forward + 4), uz = m.L(up + 8), fz = m.L(forward + 8);
        double f6 = m.S(uz * fy), f7 = m.S(fz * ux);
        double lz = m.S(ux * fy - f8), lx = m.S(fz * uy - f6), ly = m.S(uz * fx - f7);
        if (m.nan)
            return std::nullopt;
        // Store it, and make its length 1
        m.Store(left + 8, lz);
        m.Store(left + 0, lx);
        m.Store(left + 4, ly);
        length = m.Normalize(left);
        if (!length)
            return std::nullopt;
        // Up and forward point the same way: take another direction for up
        if (*length == zero)
        {
            double eps = m.L(kRealEpsilon);
            fx = m.L(forward + 0);
            auto near = [&](double value) { return ppc::Abs(value) < eps; };
            // Is forward the z axis? Then the x axis will do, otherwise the z axis
            bool axis = near(fx) && near(m.L(forward + 4)) && near(m.S(m.L(forward + 8) - m.L(kRealOne)));
            if (!axis)
                axis = near(fx) && near(m.L(forward + 4)) && near(m.S(m.L(forward + 8) - m.L(kRealMinusOne)));
            // The direction to work with, and the cross product of it and forward
            double v[3];
            FrameVector(m, frame, axis ? kAxisX : kAxisZ, v);
            fy = m.L(forward + 4);
            fz = m.L(forward + 8);
            f7 = m.S(fz * v[0]);
            f8 = m.S(fx * v[1]);
            f6 = m.S(fy * v[2]);
            // Left again, now with that one
            double a = m.S(fy * v[0] - f8), b = m.S(fx * v[2] - f7), c = m.S(fz * v[1] - f6);
            if (m.nan)
                return std::nullopt;
            m.Store(left + 8, a);
            m.Store(left + 4, b);
            m.Store(left + 0, c);
            if (!m.Normalize(left))
                return std::nullopt;
        }
        // Up is the cross product of forward and left
        fy = m.L(forward + 4);
        lx = m.L(left + 0);
        fx = m.L(forward + 0);
        // In the order of the original, so that it is rounded the same way
        f8 = m.S(lx * fy);
        ly = m.L(left + 4);
        fz = m.L(forward + 8);
        lz = m.L(left + 8);
        f6 = m.S(ly * fz);
        f7 = m.S(lz * fx);
        double u8 = m.S(ly * fx - f8), u0 = m.S(lz * fy - f6), u4 = m.S(lx * fz - f7);
        if (m.nan)
            return std::nullopt;
        // Store it as the new up
        m.Store(upOut + 8, u8);
        m.Store(upOut + 0, u0);
        m.Store(upOut + 4, u4);
        // Make it one long
        if (!m.Normalize(upOut))
            return std::nullopt;
        return upOut;
    }
}

// Works out forward, left and up, so that all three stand straight on each other. Forward counts most: up is changed
// to fit.
//   In:  r3 forward; r4 up; r5, r6 and r7 where to put forward, left and up
//   Out: r3 = the address for up
// (name unconfirmed)
H3_REPLACE_STORES(820BBCF0, basis_from_forward_with_up_fallback, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    Math m{ memory };
    return BasisFromForwardWithUpFallback(m, CallFrame::Entry(ctx), ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32);
})

namespace
{
    std::optional<uint32_t> BasisFromForwardAndUpAxis(Math& m, const CallFrame& call, uint32_t up, uint32_t source, uint32_t upOut, uint32_t left, uint32_t forward)
    {
        StoreOverlay& memory = m.memory;
        uint32_t sp = call.sp, frame = sp - 160;
        // The original leaves its registers on the stack; so do we
        call.SaveGprLr(memory, 26);
        cseries::StoreRegister(memory, sp - 64, call.f31);
        memory.Store32(frame, sp);
        m.CopyWords(forward, source);
        std::optional<double> length = m.Normalize(forward);
        if (!length)
            return std::nullopt;
        double zero = m.L(kRealZero);
        // Forward has no direction: take the z axis
        if (*length == zero)
            m.CopyWords(forward, kAxisZ);
        // Left is the cross product of the two
        double fy = m.L(forward + 4), ux = m.L(up + 0), fx = m.L(forward + 0);
        double f8 = m.S(ux * fy);
        double uy = m.L(up + 4), fz = m.L(forward + 8), uz = m.L(up + 8);
        double f6 = m.S(fz * uy), f7 = m.S(uz * fx);
        double lz = m.S(fx * uy - f8), lx = m.S(uz * fy - f6), ly = m.S(fz * ux - f7);
        if (m.nan)
            return std::nullopt;
        // Store it, and make its length 1
        m.Store(left + 8, lz);
        m.Store(left + 0, lx);
        m.Store(left + 4, ly);
        length = m.Normalize(left);
        if (!length)
            return std::nullopt;
        // Both point the same way: take another direction
        if (*length == zero)
        {
            fx = m.L(forward + 0);
            double eps = m.L(kRealEpsilon);
            auto near = [&](double value) { return ppc::Abs(value) < eps; };
            // Is it the x axis? Then the z axis will do, otherwise the x axis
            bool axis = near(m.S(fx - m.L(kRealOne))) && near(m.L(forward + 4)) && near(m.L(forward + 8));
            if (!axis)
                axis = near(m.S(fx - m.L(kRealMinusOne))) && near(m.L(forward + 4)) && near(m.L(forward + 8));
            // The direction to work with, and the cross product of it and forward
            double v[3];
            FrameVector(m, frame, axis ? kAxisZ : kAxisX, v);
            fy = m.L(forward + 4);
            fz = m.L(forward + 8);
            f7 = m.S(fy * v[0]);
            f8 = m.S(fx * v[2]);
            f6 = m.S(fz * v[1]);
            // Left again, now with that one
            double a = m.S(fx * v[1] - f7), b = m.S(fz * v[0] - f8), c = m.S(fy * v[2] - f6);
            if (m.nan)
                return std::nullopt;
            m.Store(left + 8, a);
            m.Store(left + 4, b);
            m.Store(left + 0, c);
            if (!m.Normalize(left))
                return std::nullopt;
        }
        // The third one is the cross product of the other two
        ly = m.L(left + 4);
        fx = m.L(forward + 0);
        lx = m.L(left + 0);
        // In the order of the original, so that it is rounded the same way
        f8 = m.S(ly * fx);
        fy = m.L(forward + 4);
        lz = m.L(left + 8);
        fz = m.L(forward + 8);
        f6 = m.S(lz * fy);
        f7 = m.S(lx * fz);
        double u8 = m.S(lx * fy - f8), u0 = m.S(ly * fz - f6), u4 = m.S(lz * fx - f7);
        if (m.nan)
            return std::nullopt;
        // Store it as the new up
        m.Store(upOut + 8, u8);
        m.Store(upOut + 0, u0);
        m.Store(upOut + 4, u4);
        // Make it one long
        if (!m.Normalize(upOut))
            return std::nullopt;
        return upOut;
    }
}

// The same, but here up counts most: forward is changed to fit.
//   In:  r3 forward; r4 up; r5, r6 and r7 where to put forward, left and up
//   Out: r3 = the address for forward
// (name unconfirmed)
H3_REPLACE_STORES(8219CA28, basis_from_forward_and_up_axis, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    Math m{ memory };
    return BasisFromForwardAndUpAxis(m, CallFrame::Entry(ctx), ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32);
})

// Works out how far something moves towards a place in this tick: not faster than its speed allows. When it is far
// behind and has to go back, it may be faster.
//   In:  r3 the direction in which it goes now; r4 the way that is left; r5 where to put the step; r7 1 when it may
//        be faster; r8 a byte to set to 1 when it is; f1 speed
//   Out: r3 = 1 when that isn't the whole way, else 0
// (name unconfirmed)
H3_REPLACE_STORES(822B19F8, direction_step_limited, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t reference = ctx.r3.u32, vector = ctx.r4.u32, out = ctx.r5.u32, sp = ctx.r1.u32, frame = sp - 160;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    SaveGprLr(memory, ctx, 27);
    cseries::StoreRegister(memory, sp - 56, ctx.f31.u64);
    memory.Store32(frame, sp);
    Math m{ memory };
    // How fast it may turn, and the direction, made 1 long
    double rate = m.Check(ctx.f1.f64);
    uint32_t n = frame + 80;
    m.CopyWords(n, vector);
    std::optional<double> length = m.Normalize(n);
    if (!length)
        return std::nullopt;
    double seconds = m.L(objects::TlsSlot(ctx, kGameTime) + 8);
    // Speed times seconds per tick
    double step = m.S(seconds * rate);
    double nz = m.L(n + 8), ny = m.L(n + 4), nx = m.L(n + 0);
    if ((ctx.r7.u32 & 0xFF) != 0)
    {
        // Below 0 means that the two directions point away from each other
        double d = m.S(m.L(reference + 8) * nz);
        d = m.S(m.L(reference + 4) * ny + d);
        d = m.S(m.L(reference + 0) * nx + d);
        if (m.nan)
            return std::nullopt;
        if (d < m.L(kRealZero) && *length > m.L(kRealPointEight))
        {
            // The farther behind, the faster: from 0 to 1, squared, times 20 per second
            double t = m.S(m.S(*length - m.L(kRealPointEight)) * m.L(kRealTurnScale));
            double one = m.L(kRealOne);
            if (!(t < one))
                t = one;
            // And tell the caller about it
            memory.Store8(ctx.r8.u32, 1);
            t = m.S(t * t);
            t = m.S(t * m.L(kRealTwenty));
            step = m.S(t * seconds + step);
        }
    }
    if (m.nan)
        return std::nullopt;
    // It can't get there in this tick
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
    // It can: go all the way
    m.CopyWords(out, vector);
    return 0u;
})

// Works out how far a place where an AI character could stand is from where it is now, and in which direction, if it is less than
// 20 units.
//   In:  r3 place {+12 where, +40 the distance, +52 the direction}; r4 the choice {+85 whether it wants the direction,
//        +1824 where the character is}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_STORES(82561B00, firing_position_measure_distance, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t record = ctx.r3.u32, choice = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 128;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    // From the character to the place: x, y and z of the way between them
    Math m{ memory };
    double x = m.S(m.L(record + 12) - m.L(choice + 1824));
    m.Store(frame + 80, x);
    double xx = m.S(x * x);
    double z = m.S(m.L(record + 20) - m.L(choice + 1832));
    m.Store(frame + 88, z);
    double y = m.S(m.L(record + 16) - m.L(choice + 1828));
    m.Store(frame + 84, y);
    // Its length, squared
    double d = m.S(z * z + xx);
    d = m.S(y * y + d);
    if (m.nan)
        return std::nullopt;
    // Compare the squares (20 * 20 = 400): that saves a square root
    if (!(d < m.L(kRealRange400)))
        return ctx.r3.u32;
    std::optional<double> length = m.Normalize(frame + 80);
    if (!length)
        return std::nullopt;
    m.Store(record + 40, *length);
    if (memory.Load8(choice + 85) != 0)
        m.CopyWords(record + 52, frame + 80);
    return frame + 80;
})

// Works out where a mark on the radar of the display (HUD) belongs. What is too far away is put on its border.
//   In:  r3 {+3260 how far the radar sees, +3264 its size}; r4 the thing; r5 where to put the mark {+0 x, +4 y, +12
//        kind of mark, +14 size}; r6 the player; f1 and f2 cosine and sine of where the player looks
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_STORES(824A3E58, planar_offset_toward_radius, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t owner = ctx.r3.u32, a = ctx.r4.u32, out = ctx.r5.u32, b = ctx.r6.u32, sp = ctx.r1.u32, frame = sp - 144;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    SaveGprLr(memory, ctx, 29);
    cseries::StoreRegister(memory, sp - 48, ctx.f30.u64);
    cseries::StoreRegister(memory, sp - 40, ctx.f31.u64);
    memory.Store32(frame, sp);
    Math m{ memory };
    double scale = m.Check(ctx.f1.f64), turn = m.Check(ctx.f2.f64);
    m.Store(frame + 88, m.L(kRealZero));
    double dx = m.S(m.L(a + 0) - m.L(b + 0));
    double dy = m.S(m.L(a + 4) - m.L(b + 4));
    // Compare the squares: that saves a square root
    double radius = m.L(owner + 3260);
    radius = m.S(radius * radius);
    m.Store(frame + 80, dx);
    m.Store(frame + 84, dy);
    double d = m.S(dy * dy + m.S(dx * dx));
    if (m.nan)
        return std::nullopt;
    bool inside = d < radius;
    // Shorten the way so that it ends at the border
    if (!inside)
    {
        if (!m.Normalize(frame + 80))
            return std::nullopt;
        double r = m.L(owner + 3260);
        dx = m.S(r * m.L(frame + 80));
        dy = m.S(r * m.L(frame + 84));
    }
    // Turn it, so that "ahead" is up on the radar
    double f12 = m.S(dx * turn), f10 = m.S(dy * turn);
    double x = m.S(dy * scale - f12), y = m.S(dx * scale + f10);
    // Make it as large as the radar is on this screen
    x = m.S(x * m.L(owner + 3264));
    if (m.nan)
        return std::nullopt;
    m.Store(out + 0, x);
    // These small numbers tell a point inside the radar from one held at its border
    memory.Store8(out + 12, inside ? 5 : 6);
    y = m.S(y * m.L(owner + 3264));
    if (m.nan)
        return std::nullopt;
    m.Store(out + 4, y);
    memory.Store8(out + 14, inside ? 1 : 2);
    memory.Store8(out + 13, 0);
    return 1u;
})

// Works out the matrix of an element of the display (HUD), which can point away from the middle of the screen.
//   In:  r3 element {+24 x and y, +32 above 0 to let it point}; r4 where to put the matrix
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_STORES(8249B908, axes_from_planar_offset, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t source = ctx.r3.u32, out = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 192;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    SaveGprLr(memory, ctx, 27);
    cseries::StoreRegister(memory, sp - 56, ctx.f31.u64);
    memory.Store32(frame, sp);
    Math m{ memory };
    // The direction, as seen from above: z is 0
    memory.Store32(frame + 80, memory.Load32(source + 24));
    memory.Store32(frame + 84, memory.Load32(source + 28));
    uint32_t xBits = memory.Load32(frame + 80), yBits = memory.Load32(frame + 84);
    memory.Store32(frame + 112, objects::FloatRegisterBits(xBits));
    memory.Store32(frame + 116, objects::FloatRegisterBits(yBits));
    double zero = m.L(kRealZero);
    memory.Store32(frame + 120, objects::FloatRegisterBits(memory.Load32(kRealZero)));
    // Begin with the usual directions: x to the right, y down
    uint32_t row1[3], row2[3];
    for (uint32_t i = 0; i < 3; i++)
    {
        row1[i] = memory.Load32(kAxisX + 4 * i);
        row2[i] = memory.Load32(kAxisY + 4 * i);
    }
    if (double(memory.LoadFloat(source + 32)) > zero)
    {
        // From half of the screen's size to the element: that is the direction
        double half = m.L(kRealHalf);
        memory.Store32(frame + 88, objects::FloatRegisterBits(memory.Load32(kRealZero)));
        double x = m.S(-(m.L(kPlanarOffset + 136) * half - m.L(frame + 80)));
        double y = m.S(-(m.L(kPlanarOffset + 140) * half - m.L(frame + 84)));
        if (m.nan)
            return std::nullopt;
        // Make the direction 1 long
        m.Store(frame + 80, x);
        m.Store(frame + 84, y);
        if (!m.Normalize(frame + 80))
            return std::nullopt;
        // Keep it: the other direction is made from it
        double nz = m.L(frame + 88), ny = m.L(frame + 84), nx = m.L(frame + 80);
        for (uint32_t i = 0; i < 3; i++)
            row2[i] = memory.Load32(frame + 80 + 4 * i);
        // The other direction stands straight on it, and on the screen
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
    // Size 1, the three directions, the position
    memory.Store32(out + 0, objects::FloatRegisterBits(memory.Load32(kRealOne)));
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(out + 4 + 4 * i, row1[i]);
    // (These may lie where the result goes, so they are read before that)
    uint32_t last[3] = { memory.Load32(frame + 112), memory.Load32(frame + 116), memory.Load32(frame + 120) };
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(out + 16 + 4 * i, row2[i]);
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(out + 28 + 4 * i, memory.Load32(kAxisZ + 4 * i));
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(out + 40 + 4 * i, last[i]);
    return 1u;
})

// Whoever turns a biped has to keep it upright: its up is the sky, and its direction gets flat. Not for one that is on a wall,
// leaps or is dead.
//   In:  r3 biped; r5 its direction, or 0; r6 its up, or 0
//   Out: r3 as it came, or the direction's address
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_STORES(82345E80, biped_correct_orientation, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t vector = ctx.r5.u32, up = ctx.r6.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    cseries::StoreRegister(memory, sp - 32, ctx.f31.u64);
    memory.Store32(sp - 112, sp);
    uint32_t header = memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + 68) + ((ctx.r3.u32 << 4) & 0x000FFFF0);
    uint32_t object = memory.Load32(header + 12);
    // It is attached to something
    if (memory.Load32(object + 16) != 0xFFFFFFFF)
        return ctx.r3.u32;
    uint32_t definition = memory.Load32(memory.Load32(kTagTable) + ((memory.Load32(object) << 3) & 0x7FFF8) + 4);
    // This kind may lean (a creature that walks on walls)
    if (((memory.Load32(definition + 908) >> 3) & 1) != 0)
        return ctx.r3.u32;
    int32_t state = int32_t(memory.Load32(object + uint32_t(int32_t(int16_t(memory.Load16(object + 358))))));
    // Nor while it climbs or leaps, or while its body is limp (these are states of its motor, see types/motor_names.h)
    if (state == int32_t(h3::native::motor_states::kClimb))
        return ctx.r3.u32;
    state = int32_t(memory.Load32(object + uint32_t(int32_t(int16_t(memory.Load16(object + 358))))));
    if (state == int32_t(h3::native::motor_states::kLeap) || memory.Load8(object + 1218) == 3)
        return ctx.r3.u32;
    Math m{ memory };
    // It isn't exactly (0, 0, 1)
    if (up != 0 && !(double(memory.LoadFloat(up + 8)) == double(objects::LoadFloat(kRealOne))))
        m.CopyWords(up, kAxisZ);
    if (vector == 0)
        return ctx.r3.u32;
    double zero = double(objects::LoadFloat(kRealZero));
    if (double(memory.LoadFloat(vector + 8)) == zero)
        return ctx.r3.u32;
    // Flat, and one long
    m.Store(vector + 8, zero);
    std::optional<double> length = m.Normalize(vector);
    if (!length)
        return std::nullopt;
    // It pointed straight up or down: take the x axis
    if (*length == zero)
        m.CopyWords(vector, kAxisX);
    return vector;
})

namespace
{
    // Makes a direction at right angles to another one, as near to "up" as possible. The original calls a
    // function for this (vector3d_up_perpendicular), which leaves some registers on the stack; so do we. False
    // when a number isn't one (NaN)
    bool UpPerpendicular(Math& m, const CallFrame& call, uint32_t a, uint32_t b)
    {
        StoreOverlay& memory = m.memory;
        double zero = double(objects::LoadFloat(kRealZero));
        uint32_t sp2 = call.sp, frame2 = sp2 - 144, u = frame2 + 80;
        // The original leaves its registers on the stack; so do we
        memory.Store32(sp2 - 8, call.lr);
        cseries::StoreRegister(memory, sp2 - 24, call.r[30 - 14]);
        cseries::StoreRegister(memory, sp2 - 16, call.r[31 - 14]);
        cseries::StoreRegister(memory, sp2 - 40, call.f30);
        cseries::StoreRegister(memory, sp2 - 32, call.f31);
        memory.Store32(frame2, sp2);
        // A flat direction that stands straight on the given one: (y, -x, 0)
        double vy = m.L(a + 4), vx = m.L(a + 0);
        m.Store(u + 0, vy);
        m.Store(u + 8, zero);
        m.Store(u + 4, -vx);
        if (m.nan)
            return false;
        std::optional<double> length = m.Normalize(u);
        if (!length)
            return false;
        // The given one points straight up or down: take the x axis
        if (*length == zero)
            m.CopyWords(u, kAxisX);
        // The cross product of the two points up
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
        // Store it as the second point
        m.Store(b + 8, z);
        m.Store(b + 4, y);
        m.Store(b + 0, x);
        return true;
    }
}

// Makes sure that an object's forward and up are one long and stand straight on each other.
// Good, unless it has no length after all
//   In:  r3 object; r4 forward; r5 up
//   Out: r3 = r4 or r5
// (name unconfirmed)
H3_REPLACE_STORES(8231B138, object_axes_orthonormalize, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t a = ctx.r4.u32, b = ctx.r5.u32, sp = ctx.r1.u32, frame = sp - 128;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    SaveGprLr(memory, ctx, 29);
    cseries::StoreRegister(memory, sp - 40, ctx.f31.u64);
    memory.Store32(frame, sp);
    Math m{ memory };
    // Two cross products in a row: what is left of up is only the part that stands straight on forward
    double bz = m.L(b + 8), ay = m.L(a + 4), az = m.L(a + 8), ax = m.L(a + 0), by = m.L(b + 4);
    double f7 = m.S(ax * bz);
    double bx = m.L(b + 0);
    double f8 = m.S(by * az), f6 = m.S(bx * ay);
    // c = a x b stands straight on both
    double cy = m.S(bx * az - f7), cx = m.S(bz * ay - f8), cz = m.S(ax * by - f6);
    f7 = m.S(ax * cy);
    f8 = m.S(az * cx);
    f6 = m.S(ay * cz);
    // c x a lies in the plane of a and b, and stands straight on a
    double z = m.S(ay * cx - f7), y = m.S(ax * cz - f8), x = m.S(az * cy - f6);
    if (m.nan)
        return std::nullopt;
    m.Store(b + 8, z);
    m.Store(b + 4, y);
    m.Store(b + 0, x);
    // Make forward one long. A length of 0 means that it has no direction
    std::optional<double> length = m.Normalize(a);
    if (!length)
        return std::nullopt;
    double zero = m.L(kRealZero);
    // Forward has no direction: take both from the object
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
    // All is well
    if (*length > zero)
        return b;
    // Up and forward pointed the same way: choose another up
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

// Gives a flat direction, and the one that stands straight on it.
//   In:  r3 {+0 direction, +8 above 0 to turn the other one around}; r4 another one, in case the first has none; r5
//        where to put the direction; r6 where to put the other one
//   Out: r3 as it came, or r5
// (name unconfirmed)
H3_REPLACE_STORES(820F0500, direction2d_from_points, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t source = ctx.r3.u32, fallback = ctx.r4.u32, out = ctx.r5.u32, normal = ctx.r6.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    cseries::StoreRegister(memory, sp - 32, ctx.f31.u64);
    memory.Store32(sp - 112, sp);
    Math m{ memory };
    uint32_t result = ctx.r3.u32;
    // Copy x and y
    memory.Store32(out + 0, memory.Load32(source + 0));
    double x = m.L(out + 0);
    memory.Store32(out + 4, memory.Load32(source + 4));
    double y = m.L(out + 4);
    double zero = m.L(kRealZero);
    // By Pythagoras
    double length = m.S(y * y);
    length = m.S(x * x + length);
    length = m.S(std::sqrt(length));
    if (m.nan)
        return std::nullopt;
    bool fall = true;
    // If the length isn't nearly 0, divide by it, so the direction has a length of 1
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
    // It has no direction: take the other one
    if (fall)
    {
        memory.Store32(out + 0, memory.Load32(fallback + 0));
        memory.Store32(out + 4, memory.Load32(fallback + 4));
        // The fallback has to look the other way when z is above 0
        if (double(memory.LoadFloat(source + 8)) > zero)
        {
            double a = m.L(out + 0), b = m.L(out + 4);
            if (m.nan)
                return std::nullopt;
            m.Store(out + 0, -a);
            m.Store(out + 4, -b);
        }
        result = out;
        // Make it 1 long; only x and y count
        std::optional<double> normalized = m.Normalize(out, 2);
        if (!normalized)
            return std::nullopt;
        // Neither has that one: take the x axis
        if (*normalized == zero)
        {
            memory.Store32(out + 0, memory.Load32(kAxisX + 0));
            memory.Store32(out + 4, memory.Load32(kAxisX + 4));
        }
    }
    double ny = m.L(out + 4);
    if (m.nan)
        return std::nullopt;
    // Turn it by a quarter: (x, y) becomes (-y, x)
    m.Store(normal + 0, -ny);
    memory.Store32(normal + 4, objects::FloatRegisterBits(memory.Load32(out + 0)));
    return result;
})

namespace
{
    // Where a line through a point just touches a circle. The original calls a function for this
    // (circle_tangent_point), which leaves some registers on the stack; so do we
    std::optional<uint32_t> CircleTangentPoint(StoreOverlay& memory, const CallFrame& call, uint32_t point, uint32_t center,
        uint32_t side, uint32_t out, double radius)
    {
        uint32_t sp = call.sp, frame = sp - 144;
        // The original leaves its registers on the stack; so do we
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
        // From the circle's middle to the point
        double dy = m.S(ay - cy), dx = m.S(ax - cx);
        double zero = m.L(kRealZero);
        double d2 = m.S(dx * dx + m.S(dy * dy));
        if (m.nan)
            return std::nullopt;
        double k = d2 > zero ? m.S(radius / d2) : zero;
        // By Pythagoras: this is the square of how far it is from the point to where the line touches the circle
        double h = m.S(-(radius * radius - d2));
        if (m.nan)
            return std::nullopt;
        // The point is outside: there are two such places, one on each side
        if (h > zero)
        {
            // Work out both places: from the middle of the circle towards the point, and then to the left or to the
            // right
            double s = m.S(std::sqrt(h));
            double f11 = m.S(dy * radius), f8 = m.S(dy * s), f9 = m.S(dx * s), f13 = m.S(dx * radius);
            double f5 = m.S(f11 - f9), f7 = m.S(f13 + f8);
            f8 = m.S(f13 - f8);
            double f4 = m.S(f9 + f11);
            double y1 = m.S(f5 * k + cy), x1 = m.S(f7 * k + cx), x2 = m.S(f8 * k + cx), y2 = m.S(f4 * k + cy);
            if (m.nan)
                return std::nullopt;
            // Remember both on the stack, as the original does
            m.Store(frame + 84, y1);
            m.Store(frame + 80, x1);
            m.Store(frame + 88, x2);
            m.Store(frame + 92, y2);
            // How far is each of them from the point of the caller?
            double ey = m.L(point + 4);
            double e1 = m.S(y1 - ey), e2 = m.S(x1 - ax), e3 = m.S(x2 - ax), e4 = m.S(y2 - ey);
            // On which side is the first one?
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
        // The point is inside: no line from it only touches the circle. Take the nearest place on the circle
        m.Store(frame + 80, dx);
        m.Store(frame + 84, dy);
        // Make the direction from the middle to the point 1 long
        std::optional<double> length = m.Normalize(frame + 80, 2);
        if (!length)
            return std::nullopt;
        // The point is exactly in the middle: any direction will do, so take the y axis
        if (*length == zero)
        {
            memory.Store32(frame + 80, memory.Load32(kAxisY + 0));
            memory.Store32(frame + 84, memory.Load32(kAxisY + 4));
        }
        // From the middle, go in this direction as far as the circle is large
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

// Finds where a line from a point touches a circle: that is the way around something round.
//   In:  r3 point; r4 the circle's middle; r6 on which side to go; r7 where to put it; f1 radius
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_STORES(82575930, circle_tangent_point, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    return CircleTangentPoint(memory, CallFrame::Entry(ctx), ctx.r3.u32, ctx.r4.u32, ctx.r6.u32, ctx.r7.u32, ctx.f1.f64);
})

// Finds the place where one has to turn when going around something round, from one point to another.
//   In:  r3 from where; r4 the circle's middle; r5 to where; r7 on which side to go; r10 where to put it; f1 radius
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_STORES(8211F8D0, circle_tangent_pair_point, {
    constexpr uint32_t kRealTwentieth = 0x82022838;  // 0.05
    constexpr uint32_t kRealFour = 0x8202A1A4;  // 4.0
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t a = ctx.r3.u32, center = ctx.r4.u32, b = ctx.r5.u32, out = ctx.r10.u32, sp = ctx.r1.u32, frame = sp - 160;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    SaveGprLr(memory, ctx, 26);
    cseries::StoreRegister(memory, sp - 64, ctx.f31.u64);
    memory.Store32(frame, sp);
    Math m{ memory };
    // A little more than the radius, to be safe
    double radius = m.S(m.Check(ctx.f1.f64) + m.L(kRealTwentieth));
    if (m.nan)
        return std::nullopt;
    // Begin at the middle of the circle
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(out + o, memory.Load32(center + o));
    CallFrame call = CallFrame::Entry(ctx);
    call.sp = frame;
    call.R(30) = ctx.r10.u64;
    call.R(31) = ctx.r4.u64;
    call.f31 = ppc::Bits(radius);
    call.lr = 0x8211F92C;
    // Where do the lines from both points touch the circle?
    uint32_t side = ctx.r7.u32 & 0xFF;
    if (!CircleTangentPoint(memory, call, a, center, side, frame + 80, radius))
        return std::nullopt;
    call.lr = 0x8211F94C;
    std::optional<uint32_t> result = CircleTangentPoint(memory, call, b, center, side == 0 ? 1 : 0, frame + 88, radius);
    if (!result)
        return std::nullopt;
    // From the middle of the circle to both places
    double cx = m.L(center + 0), cy = m.L(center + 4);
    double t1y = m.L(frame + 84), t2x = m.L(frame + 88);
    double e1 = m.S(t1y - cy), e2 = m.S(t2x - cx);
    double t2y = m.L(frame + 92), t1x = m.L(frame + 80);
    double e3 = m.S(t2y - cy), e4 = m.S(t1x - cx);
    double epsilon = m.L(kRealEpsilon);
    // Where do the two lines meet? Not at all when they go the same way
    double d = m.S(e3 * e4 - m.S(e1 * e2));
    if (m.nan)
        return std::nullopt;
    bool solved = false;
    // They do meet if this number isn't nearly 0
    if (!(std::fabs(d) < epsilon))
    {
        solved = true;
        // Work out where: this is the usual formula for two lines
        double r2 = m.S(radius * radius);
        double dy = m.S(e1 - e3), dx = m.S(e4 - e2);
        double y = m.L(center + 4);
        double q = m.S(r2 / d);
        double oy = m.S(dx * q + y);
        // One step from the middle, at right angles to the way
        double ox = m.S(ppc::Fnmsub(dy, q, cx));
        if (m.nan)
            return std::nullopt;
        m.Store(out + 4, oy);
        m.Store(out + 0, ox);
    }
    // Too far away (more than twice the radius)? Then that place isn't any good
    if (solved)
    {
        double px = m.L(out + 0) , qx = m.L(center + 0);
        // How far is it from the center? Compare the squares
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
    // Otherwise go from the first place on for one radius
    double ux = m.S(t1x - m.L(a + 0)), uy = m.S(t1y - m.L(a + 4));
    // The length of the way; almost 0 can't be made 1 long
    double length = m.S(std::sqrt(m.S(uy * uy + m.S(ux * ux))));
    if (m.nan)
        return std::nullopt;
    double nx, ny;
    bool fallback = std::fabs(length) < epsilon;
    if (!fallback)
    {
        // Divide by the length, and it is 1 long
        double inverse = m.S(m.L(kRealOne) / length);
        nx = m.S(inverse * ux);
        ny = m.S(uy * inverse);
        fallback = length == m.L(kRealZero);
    }
    // The point is right there: take the y axis
    if (fallback)
    {
        memory.Store32(frame + 80, memory.Load32(kAxisY + 0));
        memory.Store32(frame + 84, memory.Load32(kAxisY + 4));
        ny = m.L(frame + 84);
        nx = m.L(frame + 80);
    }
    // From the first place, go in this direction as far as the circle is large
    double x = m.S(nx * radius + t1x);
    double y = m.S(ny * radius + t1y);
    if (m.nan)
        return std::nullopt;
    m.Store(out + 0, x);
    m.Store(out + 4, y);
    return result;
})

// Lets an object look in a flat direction, and stand upright.
//   In:  r3 object; r4 direction
//   Out: r3 as it came, or something the original left there
// (name unconfirmed)
H3_REPLACE_STORES(82354B38, object_set_planar_forward, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    uint32_t object = memory.Load32(memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + 68) + ((ctx.r3.u32 << 4) & 0x000FFFF0) + 12);
    // It is attached to something: that decides
    if (memory.Load32(object + 16) != 0xFFFFFFFF)
        return ctx.r3.u32;
    memory.Store32(frame + 80, memory.Load32(ctx.r4.u32 + 0));
    memory.Store32(frame + 84, memory.Load32(ctx.r4.u32 + 4));
    Math m{ memory };
    std::optional<double> length = m.Normalize(frame + 80, 2);
    if (!length)
        return std::nullopt;
    double zero = m.L(kRealZero);
    // The direction is good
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
    // Where an object is. If it is on another one, its place is stored relative to that one's node, and has to be
    // worked out. The original calls a function for this (object_get_origin), which leaves some registers on the
    // stack; so do we
    void ObjectOriginCall(Math& m, const PPCContext& ctx, uint32_t sp, uint32_t lr, uint32_t handle, uint32_t out)
    {
        StoreOverlay& memory = m.memory;
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 96, sp);
        uint32_t objectsData = memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + 68);
        uint32_t data = memory.Load32(objectsData + ((handle << 4) & 0x000FFFF0) + 12);
        uint32_t parent = memory.Load32(data + 16);
        uint32_t point = data + 84;
        // It isn't attached to anything: its position is that in the world
        if (parent == 0xFFFFFFFF)
        {
            for (uint32_t i = 0; i < 12; i += 4)
                memory.Store32(out + i, memory.Load32(point + i));
            return;
        }
        uint32_t parentData = memory.Load32(objectsData + ((parent << 4) & 0x000FFFF0) + 12);
        // Otherwise it is as seen from a bone of what it is attached to: work out where that is
        uint32_t matrix = parentData +
            uint32_t(int32_t(int16_t(memory.Load16(parentData + 316))) + int32_t(int8_t(memory.Load8(data + 20))) * 52);
        double y = m.L(point + 4), z = m.L(point + 8), x = m.L(point + 0);
        // First the size of the bone, then turn it, and then add the bone's place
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

// Copies into a record where an object is, where its up is, and in which direction it moves.
//   In:  r3 record {+44 object, +100 direction, +112 up, +124 position}
//   Out: r3 = the record's address + 100
// (name unconfirmed)
H3_REPLACE_STORES(8224A370, object_facing_refresh, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32, frame = sp - 112, record = ctx.r3.u32;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    cseries::StoreRegister(memory, sp - 32, ctx.f31.u64);
    memory.Store32(frame, sp);
    // Find the object that the record is about
    uint32_t handle = memory.Load32(record + 44);
    uint32_t object = memory.Load32(memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + 68) + ((handle << 4) & 0x000FFFF0) + 12);
    Math m{ memory };
    // Copy where the object is, and its place in the world
    m.CopyWords(record + 112, object + 108);
    ObjectOriginCall(m, ctx, frame, 0x8224A3D4, handle, record + 124);
    if (m.nan)
        return std::nullopt;
    // The numbers after that begin at 0
    uint32_t zero = objects::Load32(kRealZero);
    memory.Store32(record + 84, zero);
    memory.Store32(record + 88, zero);
    // How it moves...
    m.CopyWords(record + 100, object + 120);
    std::optional<double> length = m.Normalize(record + 100);
    if (!length)
        return std::nullopt;
    // ... or where it looks, when it stands still
    if (*length == double(objects::LoadFloat(kRealZero)))
        m.CopyWords(record + 100, object + 96);
    return record + 100;
})

// Puts something an actor knows (a "prop") at the front of the actor's list, and notes how far away it is.
//   In:  r3 actor {+100 the first in its list, +856 where its eyes are}; r4 reference to a prop {+8 actor, +16
//        object, +36 next, +40 the one before, +52 distance}
//   Out: r3 is something the original left there
// (name unconfirmed)
H3_REPLACE_STORES(82557338, prop_reference_attach_to_actor, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    uint32_t actor = memory.Load32(objects::TlsSlot(ctx, 92) + 68) + (ctx.r3.u32 & 0xFFFF) * 2700;
    uint32_t references = memory.Load32(objects::TlsSlot(ctx, 104) + 68);
    uint32_t reference = references + (ctx.r4.u32 & 0xFFFF) * 60;
    uint32_t head = memory.Load32(actor + 100);
    // The one that was first comes after it now
    if (head != 0xFFFFFFFF)
        memory.Store32(references + (head & 0xFFFF) * 60 + 40, ctx.r4.u32);
    memory.Store32(reference + 36, memory.Load32(actor + 100));
    memory.Store32(actor + 100, ctx.r4.u32);
    uint32_t object = memory.Load32(reference + 16);
    memory.Store32(reference + 8, ctx.r3.u32);
    Math m{ memory };
    uint32_t out = frame + 80;
    ObjectOriginCall(m, ctx, frame, 0x825573B8, object, out);
    // How far away is it? By Pythagoras
    double dx = m.S(m.L(actor + 856) - m.L(out + 0));
    double dz = m.S(m.L(actor + 864) - m.L(out + 8));
    double dy = m.S(m.L(actor + 860) - m.L(out + 4));
    double sum = m.S(dz * dz);
    sum = m.S(dx * dx + sum);
    sum = m.S(dy * dy + sum);
    double distance = m.S(std::sqrt(sum));
    if (m.nan)
        return std::nullopt;
    // Note it, for the AI
    m.Store(reference + 52, distance);
    return out;
})

// ---------------------------------------------------------------------------
// Functions that use the ones above: matrices, things that lean or hang, and distances to players.

namespace
{
    constexpr uint64_t kAxisTableRegister = 0xFFFFFFFF8203AAC8ull;  // a matrix that changes nothing: size 1, not turned, not moved
    constexpr uint32_t kRealPointNine = 0x820265BC;  // 0.9
    constexpr uint32_t kRealUnitLength = 0x82000BCC;  // 0.995
    constexpr uint32_t kRealThousandth = 0x8203AA78;  // 0.001
    constexpr uint32_t kRealThree = 0x820242D4;  // 3.0
    constexpr uint32_t kRealMax = 0x82021694;  // the largest number there is
    constexpr uint32_t kRealPointTwo = 0x8203385C;  // 0.2
    constexpr uint64_t kRealZeroRegister = 0xFFFFFFFF8202251Cull;  // 0.0

    constexpr uint32_t kTlsPlayers = 96;   // TLS 96: players data array (+40 the unit)
    constexpr uint32_t kTlsZones = 308;    // TLS 308: 76-byte elements (+4 a tag, +28 / +48 u16, +52 .. +72 bounds)
    constexpr uint32_t kTlsTargets = 160;  // TLS 160: 264-byte elements (+4 a point, +20 a real)

    // The address of something on the console's stack, the way a console register holds it: registers have 64 bits,
    // and the upper half stays what it is in the stack register
    uint64_t FrameRegister(const PPCContext& ctx, uint32_t address)
    {
        return (ctx.r1.u64 & 0xFFFFFFFF00000000ull) | address;
    }

    // How an object is turned: forward and up. If it is on another one, that is stored relative to that one's
    // node. (The code of object_get_orientation.) An address of 0 means that it isn't wanted
    void ObjectOrientation(Math& m, const PPCContext& ctx, uint32_t handle, uint32_t outForward, uint32_t outUp)
    {
        StoreOverlay& memory = m.memory;
        uint32_t objectsData = memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + 68);
        uint32_t data = memory.Load32(objectsData + ((handle << 4) & 0x000FFFF0) + 12);
        uint32_t parent = memory.Load32(data + 16);
        // It isn't attached to anything
        if (parent == 0xFFFFFFFF)
        {
            if (outForward != 0)
                m.CopyWords(outForward, data + 96);
            if (outUp != 0)
                m.CopyWords(outUp, data + 108);
            return;
        }
        uint32_t parentData = memory.Load32(objectsData + ((parent << 4) & 0x000FFFF0) + 12);
        // Otherwise turn both with the bone it is attached to
        uint32_t matrix = parentData +
            uint32_t(int32_t(int16_t(memory.Load16(parentData + 316))) + int32_t(int8_t(memory.Load8(data + 20))) * 52);
        auto rotate = [&](uint32_t vector, uint32_t out) {
            double y = m.L(vector + 4), z = m.L(vector + 8), x = m.L(vector + 0);
            // The three directions of the bone, each times one of the numbers. That is how a matrix turns a vector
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

    // Whether a direction is 1 long, or nearly so (0.001). The original leaves the difference on the stack; so do we
    bool IsUnitCall(Math& m, uint32_t sp, uint32_t v)
    {
        // One long means that the square of the length is 1, too
        double y = m.L(v + 4);
        double squared = m.S(y * y);
        double x = m.L(v + 0), z = m.L(v + 8);
        squared = m.S(x * x + squared);
        squared = m.S(z * z + squared);
        double d = m.S(squared - double(objects::LoadFloat(kRealOne)));
        m.Store(sp - 16, d);
        // Infinite, or not a number
        if ((SingleBits(d) & 0x7F800000u) == 0x7F800000u)
            return false;
        return ppc::Abs(d) < double(objects::LoadFloat(kRealThousandth));
    }

    // Whether two directions are 1 long and at right angles to each other: then the dot product is 0. The
    // original calls a function for this, which leaves some registers on the stack; so do we
    uint32_t PerpendicularUnitsCall(Math& m, uint32_t sp, uint32_t lr, uint64_t r30, uint64_t r31, uint32_t a, uint32_t b)
    {
        StoreOverlay& memory = m.memory;
        uint32_t frame = sp - 112;
        // The original leaves its registers on the stack; so do we
        memory.Store32(sp - 8, lr);
        cseries::StoreRegister(memory, sp - 24, r30);
        cseries::StoreRegister(memory, sp - 16, r31);
        memory.Store32(frame, sp);
        if (!IsUnitCall(m, frame, a) || !IsUnitCall(m, frame, b))
            return 0;
        // Two directions stand straight on each other when their dot product is 0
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

// Makes a matrix from a position, forward and up.
//   In:  r3 where to put it; r4 position; r5 forward; r6 up
//   Out: r3 = the matrix's address + 28
// (name unconfirmed)
H3_REPLACE_STORES(8210B0B8, matrix4x3_from_forward_up, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t matrix = ctx.r3.u32, position = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    Math m{ memory };
    // Size 1, position 0 for now
    memory.Store32(matrix + 0, objects::FloatRegisterBits(objects::Load32(kRealOne)));
    uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
    for (uint32_t o = 40; o <= 48; o += 4)
        memory.Store32(matrix + o, zero);
    CallFrame call = CallFrame::Entry(ctx);
    call.sp = frame;
    call.lr = 0x8210B10C;
    call.R(30) = ctx.r4.u64;
    call.R(31) = ctx.r3.u64;
    // The three directions
    std::optional<uint32_t> result =
        BasisFromForwardWithUpFallback(m, call, ctx.r5.u32, ctx.r6.u32, matrix + 4, matrix + 16, matrix + 28);
    if (!result)
        return std::nullopt;
    m.CopyWords(matrix + 40, position);
    return *result;
})

// Gives a direction as seen by somebody who looks forward: how much of it is ahead, to the left, and up.
//   In:  r4 0 to stay flat; r5 direction; r6 forward; r7 where to put it
//   Out: r3 = that address
// (name unconfirmed)
H3_REPLACE_STORES(820BBBD0, vector_to_basis_local, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t v = ctx.r5.u32, forward = ctx.r6.u32, out = ctx.r7.u32, sp = ctx.r1.u32, frame = sp - 160;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    SaveGprLr(memory, ctx, 29);
    memory.Store32(frame, sp);
    Math m{ memory };
    if ((ctx.r4.u32 & 0xFF) != 0)
    {
        // Work out left and up for this forward
        CallFrame call = CallFrame::Entry(ctx);
        call.sp = frame;
        call.lr = 0x820BBC14;
        call.R(29) = ctx.r6.u64;
        call.R(30) = ctx.r7.u64;
        call.R(31) = ctx.r5.u64;
        if (!BasisFromForwardWithUpFallback(m, call, forward, kAxisZ, frame + 112, frame + 80, frame + 96))
            return std::nullopt;
        // The dot product with each direction says how much goes there. The first direction is "forward"
        double d = m.S(m.L(forward + 8) * m.L(v + 8));
        d = m.S(m.L(forward + 4) * m.L(v + 4) + d);
        d = m.S(m.L(v + 0) * m.L(forward + 0) + d);
        if (m.nan)
            return std::nullopt;
        m.Store(out + 0, d);
        // The other two were put on the stack before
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
        // Flat: left is (-y, x)
        double fy = m.L(forward + 4), vy = m.L(v + 4);
        // How much of v goes forward
        double d = m.S(vy * fy);
        double fx = m.L(forward + 0), vx = m.L(v + 0);
        d = m.S(vx * fx + d);
        if (m.nan)
            return std::nullopt;
        m.Store(out + 0, d);
        // And how much of it goes to the left
        d = m.S(m.L(v + 4) * fx);
        vx = m.L(v + 0);
        m.Store(out + 8, double(objects::LoadFloat(kRealZero)));
        d = m.S(vx * ppc::Neg(fy) + d);
        if (m.nan)
            return std::nullopt;
        m.Store(out + 4, d);
    }
    // Make it one long
    if (!m.Normalize(out))
        return std::nullopt;
    return out;
})

// Moves something a step towards the place it should have as seen from its owner. Used for things that are held and
// swing.
//   In:  r3 a counter that goes down; r4 where to put the new place (at +12); r5 {+8 definition, +32 size, +260
//        forward,
//        +308 where it is, +340 where it should be, +352 speed}
//   Out: r3 is something the original left there
// (name unconfirmed)
H3_REPLACE_STORES(820E2808, held_object_sway_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t counter = ctx.r3.u32, out = ctx.r4.u32, record = ctx.r5.u32, sp = ctx.r1.u32, frame = sp - 192;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    SaveGprLr(memory, ctx, 26);
    cseries::StoreRegister(memory, sp - 64, ctx.f31.u64);
    memory.Store32(frame, sp);
    Math m{ memory };
    uint32_t source = record + 260;
    // Left and up for its forward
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
    // The definition, and how large it is
    uint32_t definition = memory.Load32(record + 8);
    double scale = m.L(record + 32);
    // Where should it be? Forward, left and up, each times its number and the size
    double sx = m.S(m.L(record + 340) * scale);
    double sy = m.S(m.L(record + 344) * scale);
    double sz = m.S(m.L(record + 348) * scale);
    // This one is always moved straight up, not along its own up
    if ((memory.Load32(definition + 176) & 1) != 0)
        m.CopyWords(frame + 80, kAxisZ);
    // Speed times seconds per tick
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
        // The way that is left
        d[i] = m.S(d[i] - m.L(record + 308 + 4 * i));
        m.Store(frame + 96 + 4 * i, d[i]);
    }
    if (m.nan)
        return std::nullopt;
    // Make a copy of it that is 1 long, and keep its length
    uint32_t words[3];
    for (uint32_t i = 0; i < 3; i++)
        words[i] = memory.Load32(frame + 96 + 4 * i);
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(frame + 80 + 4 * i, words[i]);
    std::optional<double> length = m.Normalize(frame + 80);
    if (!length)
        return std::nullopt;
    // Too far for this tick: only go one step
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
    // The new place: where it was, and the step
    for (uint32_t i = 0; i < 3; i++)
    {
        double v = m.S(m.L(record + 308 + 4 * i) + d[i]);
        if (m.nan)
            return std::nullopt;
        m.Store(out + 12 + 4 * i, v);
    }
    // One less, but not below 0
    int32_t count = int32_t(memory.Load32(counter)) - 1;
    memory.Store32(counter, uint32_t(count > 0 ? count : 0));
    return frame + 80;
})

namespace
{
    // Makes a matrix from a direction. The original calls a function for this (matrix4x3_from_axis_matrix), which
    // leaves some registers on the stack; so do we
    std::optional<uint32_t> AxisMatrixCall(Math& m, const CallFrame& call, uint32_t forward, uint32_t source, uint32_t out)
    {
        StoreOverlay& memory = m.memory;
        uint32_t frame = call.sp - 96;
        // The original leaves its registers on the stack; so do we
        memory.Store32(call.sp - 8, call.lr);
        cseries::StoreRegister(memory, call.sp - 16, call.r[31 - 14]);
        memory.Store32(frame, call.sp);
        // Position and size stay
        memory.Store32(out + 40, memory.Load32(source + 40));
        uint32_t word44 = memory.Load32(source + 44);
        memory.Store32(out + 44, word44);
        memory.Store32(out + 48, memory.Load32(source + 48));
        memory.Store32(out + 0, objects::FloatRegisterBits(memory.Load32(source + 0)));
        // The three directions anew
        CallFrame inner = call;
        inner.sp = frame;
        inner.lr = 0x8238CDC0;
        inner.R(31) = word44;
        return BasisFromForwardAndUpAxis(m, inner, source + 4, forward, out + 4, out + 16, out + 28);
    }
}

// Turns a matrix so that one of its directions is a given one. Position and size stay.
//   In:  r3 the direction; r4 matrix; r5 where to put the new one
//   Out: r3 = the new one's address + 4
// (name unconfirmed)
H3_REPLACE_STORES(8238CD68, matrix4x3_from_axis_matrix, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    Math m{ memory };
    return AxisMatrixCall(m, CallFrame::Entry(ctx), ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
})

// Gives in which direction a character wants to walk in the world, where its body points and where it aims.
//   In:  r3 the character {+400 where its body should point, +412 where it should aim, +496 and +500 how fast forwards and to
//        the left}; r4 0 to stay flat; r5 where to put where the body points; r6 where it aims; r7 the way
//   Out: r3 = r6
// (name unconfirmed)
H3_REPLACE_STORES(8236DC20, biped_get_walk_way, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t handle = ctx.r3.u32, upOut = ctx.r6.u32, offset = ctx.r7.u32, sp = ctx.r1.u32, frame = sp - 160;
    bool flag = (ctx.r4.u32 & 0xFF) != 0;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    SaveGprLr(memory, ctx, 28);
    cseries::StoreRegister(memory, sp - 48, ctx.f31.u64);
    memory.Store32(frame, sp);
    Math m{ memory };
    uint32_t data = memory.Load32(memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + 68) + ((handle << 4) & 0x000FFFF0) + 12);
    ObjectOrientation(m, ctx, handle, ctx.r5.u32, 0);
    if (m.nan)
        return std::nullopt;
    // Forward and left for its direction
    CallFrame call = CallFrame::Entry(ctx);
    call.sp = frame;
    call.lr = 0x8236DC88;
    call.R(28) = ctx.r4.u64 & 0xFF;
    call.R(29) = ctx.r6.u64;
    call.R(30) = ctx.r7.u64;
    call.R(31) = data;
    if (!BasisFromForwardAndUp(m, call, data + 400, data + 96, flag ? data + 108 : 0, frame + 80))
        return std::nullopt;
    // So far forward...
    double a = m.L(data + 496);
    double p[3];
    for (uint32_t i = 0; i < 3; i++)
    {
        p[i] = m.S(m.L(frame + 80 + 4 * i) * a);
        if (m.nan)
            return std::nullopt;
        m.Store(offset + 4 * i, p[i]);
    }
    // ... and so far to the left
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
    // Take only the part that stands straight on the object's up: two cross products
    if (flag)
    {
        double ax = m.L(data + 108), ay = m.L(data + 112), az = m.L(data + 116);
        double uz = m.L(upOut + 8), uy = m.L(upOut + 4), ux = m.L(upOut + 0);
        // The first cross product, ...
        double f4 = m.S(ax * uz), f5 = m.S(uy * az), f3 = m.S(ux * ay);
        double cx = m.S(ux * az - f4), cz = m.S(uz * ay - f5), cy = m.S(ax * uy - f3);
        // ... and the second one, with the up again
        double f10 = m.S(ax * cx), f11 = m.S(az * cz), f9 = m.S(ay * cy);
        double z = m.S(ay * cz - f10), y = m.S(ax * cy - f11), x = m.S(az * cx - f9);
        if (m.nan)
            return std::nullopt;
        m.Store(upOut + 8, z);
        m.Store(upOut + 4, y);
        m.Store(upOut + 0, x);
    }
    else
        // Or only the flat part
        m.Store(upOut + 8, zero);
    std::optional<double> length = m.Normalize(upOut);
    if (!length)
        return std::nullopt;
    // Nothing is left: take it as it is
    if (*length == zero)
        m.CopyWords(upOut, data + 412);
    return upOut;
})

// Works out forward and up for a unit that walks, so that it leans with the ground.
//   In:  r3 unit {+364 flags, +442 how it moves (1 is walking, probably), +548 the ground's direction}; r4 {+128
//        forward,
//        +140 where to put up}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_STORES(82525328, object_axes_from_ground_normal, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t handle = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 144;
    uint32_t forward = ctx.r4.u32 + 128, up = ctx.r4.u32 + 140;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    SaveGprLr(memory, ctx, 28);
    cseries::StoreRegister(memory, sp - 48, ctx.f31.u64);
    memory.Store32(frame, sp);
    Math m{ memory };
    uint32_t data = memory.Load32(memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + 68) + ((handle << 4) & 0x000FFFF0) + 12);
    // It doesn't walk: stay upright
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
    // Up is where the ground's direction points
    m.CopyWords(up, data + 548);
    uint32_t c = frame + 80;
    // Two cross products: what is left of forward is the part that goes along the ground
    double bz = m.L(up + 8), ay = m.L(forward + 4), az = m.L(forward + 8);
    double f8 = m.S(ay * bz);
    double bx = m.L(up + 0), ax = m.L(forward + 0);
    double f7 = m.S(bx * az);
    double by = m.L(up + 4);
    double f6 = m.S(ax * by);
    // c = forward x up points to the side
    double c0 = m.S(az * by - f8), c1 = m.S(ax * bz - f7), c2 = m.S(bx * ay - f6);
    if (m.nan)
        return std::nullopt;
    m.Store(c + 0, c0);
    m.Store(c + 4, c1);
    m.Store(c + 8, c2);
    // A length of 0 means that forward points straight up or down: there is no way along the ground then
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
        // up x c points forward again, but now along the ground
        double y = m.S(ux * cz - g7), x = m.S(uz * cy - g6), z = m.S(uy * cx - g8);
        if (m.nan)
            return std::nullopt;
        m.Store(forward + 4, y);
        m.Store(forward + 0, x);
        m.Store(forward + 8, z);
        length = m.Normalize(forward);
        if (!length)
            return std::nullopt;
        // It has a length: done
        if (!(*length == zero))
            return forward;
    }
    // That didn't work: take the object's own directions
    ObjectOrientation(m, ctx, handle, forward, up);
    if (m.nan)
        return std::nullopt;
    return handle;
})

// Finds a direction that stands straight on a given one.
//   In:  r3 direction; r4 where to put the other one; r5 a direction it should have to do with, or 0 for the y axis
//   Out: r3 = 1 when it worked, else something the original left there
// (name unconfirmed)
H3_REPLACE_STORES(8245BE20, perpendicular_unit_from_reference, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t a = ctx.r3.u32, out = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 112;
    uint32_t reference = ctx.r5.u32 != 0 ? ctx.r5.u32 : kAxisY;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    SaveGprLr(memory, ctx, 29);
    memory.Store32(frame, sp);
    Math m{ memory };
    // This only decides which way to go on. So a number that isn't one (NaN) does no harm here
    double ax = m.L(a + 0), rx = double(memory.LoadFloat(reference + 0));
    double f8 = Single(rx * ax);
    double ay = m.L(a + 4), ry = double(memory.LoadFloat(reference + 4)), az = m.L(a + 8), rz = double(memory.LoadFloat(reference + 8));
    double dot = Single(ry * ay + f8);
    dot = Single(az * rz + dot);
    if (m.nan)
        return std::nullopt;
    double cz, cx, cy;
    // The two don't point almost the same way: take their cross product
    if (ppc::Abs(dot) < m.L(kRealPointNine))
    {
        double g8 = m.S(ay * rx), g6 = m.S(az * ry), g7 = m.S(rz * ax);
        cz = m.S(ry * ax - g8);
        cx = m.S(rz * ay - g6);
        cy = m.S(az * rx - g7);
    }
    else
    {
        // They do: take the cross product with the y axis, turned around
        double zero = m.L(kRealZero), minusOne = m.L(kRealMinusOne);
        double g13 = m.S(ax * zero), g8 = m.S(az * zero);
        cz = m.S(ppc::Fnmsub(ay, minusOne, g13));
        cx = m.S(ay * zero - g8);
        cy = m.S(az * minusOne - g13);
    }
    if (m.nan)
        return std::nullopt;
    // Store it, and make its length 1
    m.Store(out + 8, cz);
    m.Store(out + 0, cx);
    m.Store(out + 4, cy);
    if (!m.Normalize(out))
        return std::nullopt;
    // Then its length once more, squared: was there a direction at all?
    double y = m.L(out + 4);
    double squared = m.S(y * y);
    double x = m.L(out + 0), z = m.L(out + 8);
    squared = m.S(x * x + squared);
    squared = m.S(z * z + squared);
    // Is it one long, and does it stand straight on the first?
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
    // No: take the z axis
    m.CopyWords(out, kAxisZ);
    return result;
})

// Notes which players are near a flock of creatures (within its box, or a little outside).
//   In:  r3 flock {+4 definition, +28 the players near it, one bit each, +48 ticks to wait, +52 to +72 its box: least
//        and most of x, y and z}
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_STORES(8255BE80, flock_players_near_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32, frame = sp - 144;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    SaveGprLr(memory, ctx, 29);
    memory.Store32(frame, sp);
    Math m{ memory };
    uint32_t zones = memory.Load32(objects::TlsSlot(ctx, kTlsZones) + 68);
    uint64_t zoneRegister = uint64_t(zones) + uint64_t((ctx.r3.u32 & 0xFFFF) * 76);
    uint32_t zone = uint32_t(zoneRegister);
    double zero = m.L(kRealZero);
    double radius = m.L(kRealThree);
    uint32_t tag = memory.Load32(memory.Load32(kTagTable) + ((memory.Load32(zone + 4) << 3) & 0x0007FFF8) + 4);
    // How far outside still counts? The definition can say it, else it is 3 units
    double size = m.L(tag + 24);
    if (size > zero)
        radius = m.S(size + m.L(kRealPointTwo));
    if (m.nan)
        return std::nullopt;
    // Set up a cursor over all players on the stack
    uint32_t iterator = frame + 100;
    memory.Store32(frame + 108, 0xFFFFFFFF);
    // Nobody has been counted yet
    memory.Store16(zone + 28, 0);
    memory.Store32(frame + 104, 0xFFFFFFFF);
    memory.Store32(frame + 100, objects::TlsSlot(ctx, kTlsPlayers));
    uint64_t ordinal = 0;
    // Go over all players
    std::optional<uint32_t> element =
        cseries::DataIteratorNextCall(memory, frame, 0x8255BF14, ordinal, zoneRegister, FrameRegister(ctx, iterator));
    if (!element)
        return std::nullopt;
    memory.Store32(frame + 96, *element);
    for (uint32_t steps = 0; *element != 0; steps++)
    {
        // Can't be right: let the original function handle it
        if (steps > 0x10000)
            return std::nullopt;
        uint32_t unit = memory.Load32(*element + 40);
        if (unit != 0xFFFFFFFF)
        {
            ObjectOriginCall(m, ctx, frame, 0x8255BF38, unit, frame + 80);
            double outside[3];
            for (uint32_t i = 0; i < 3; i++)
            {
                // How far outside of the box is the player, along each axis? 0 when between the two sides
                double high = m.L(zone + 56 + 8 * i), value = m.L(frame + 80 + 4 * i);
                if (value > high)
                    outside[i] = m.S(value - high);
                else
                {
                    double low = m.L(zone + 52 + 8 * i);
                    outside[i] = value < low ? m.S(low - value) : zero;
                }
            }
            // How far away is the box? Compare the squares: that saves a square root
            double squared = m.S(outside[1] * outside[1]);
            double limit = m.S(radius * radius);
            squared = m.S(outside[2] * outside[2] + squared);
            squared = m.S(outside[0] * outside[0] + squared);
            if (m.nan)
                return std::nullopt;
            // Compare the squares: that saves a square root
            if (squared < limit)
            {
                // Which of the zones is it? Turn on its bit
                uint32_t shift = uint32_t(int32_t(int16_t(uint16_t(ordinal))));
                uint32_t bit = (shift & 0x20) != 0 ? 0 : 1u << (shift & 0x1F);
                memory.Store16(zone + 28, uint16_t(bit | memory.Load16(zone + 28)));
            }
        }
        // Go on with the next one
        ordinal = uint64_t(int64_t(int16_t(uint16_t(ordinal + 1))));
        element = cseries::DataIteratorNextCall(memory, frame, 0x8255C018, ordinal, zoneRegister, FrameRegister(ctx, iterator));
        if (!element)
            return std::nullopt;
        memory.Store32(frame + 96, *element);
    }
    int32_t count = int16_t(memory.Load16(zone + 48));
    // One tick less to wait
    if (count > 0)
        memory.Store16(zone + 48, uint16_t(count - 1));
    return 0u;
})

// Notes how far away the nearest player is from a clump (a group of actors near each other).
//   In:  r3 clump {+4 its middle, +20 the distance}
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_STORES(825559A8, clump_nearest_player_distance_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32, frame = sp - 144;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    SaveGprLr(memory, ctx, 29);
    memory.Store32(frame, sp);
    Math m{ memory };
    // A very large number, so that the first one is nearer
    double best = m.L(kRealMax);
    // Set up a cursor over all players on the stack
    uint32_t iterator = frame + 100;
    memory.Store32(frame + 108, 0xFFFFFFFF);
    memory.Store32(frame + 104, 0xFFFFFFFF);
    memory.Store32(frame + 100, objects::TlsSlot(ctx, kTlsPlayers));
    // Find the target (264 bytes each)
    uint32_t targets = memory.Load32(objects::TlsSlot(ctx, kTlsTargets) + 68);
    uint64_t targetRegister = uint64_t(targets) + uint64_t((ctx.r3.u32 & 0xFFFF) * 264);
    uint32_t target = uint32_t(targetRegister);
    bool found = false;
    // Go over the players, one after another
    std::optional<uint32_t> element =
        cseries::DataIteratorNextCall(memory, frame, 0x82555A00, kRealZeroRegister, targetRegister, FrameRegister(ctx, iterator));
    if (!element)
        return std::nullopt;
    memory.Store32(frame + 96, *element);
    for (uint32_t steps = 0; *element != 0; steps++)
    {
        // Can't be right: let the original function handle it
        if (steps > 0x10000)
            return std::nullopt;
        uint32_t unit = memory.Load32(*element + 40);
        if (unit != 0xFFFFFFFF)
        {
            ObjectOriginCall(m, ctx, frame, 0x82555A20, unit, frame + 80);
            // By Pythagoras
            double dx = m.S(m.L(target + 4) - m.L(frame + 80));
            double dz = m.S(m.L(target + 12) - m.L(frame + 88));
            double dy = m.S(m.L(target + 8) - m.L(frame + 84));
            double squared = m.S(dz * dz);
            squared = m.S(dx * dx + squared);
            squared = m.S(dy * dy + squared);
            double distance = m.S(std::sqrt(squared));
            if (m.nan)
                return std::nullopt;
            // The nearest so far?
            if (distance < best)
            {
                best = distance;
                found = true;
            }
        }
        // Go on to the next player
        element = cseries::DataIteratorNextCall(memory, frame, 0x82555A6C, kRealZeroRegister, targetRegister, FrameRegister(ctx, iterator));
        if (!element)
            return std::nullopt;
        memory.Store32(frame + 96, *element);
    }
    // 0 when there is no player at all
    if (found)
        m.Store(target + 20, best);
    else
        memory.Store32(target + 20, objects::FloatRegisterBits(objects::Load32(kRealZero)));
    return 0u;
})

// .. and the other way. During a long jump, a character turns around its middle and not around its feet.
//   In:  r3 biped {+108 up, +160 physics body, +1218 how it is supported}; r4 matrix
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_STORES(8238E760, motor_leap_turn_matrix_back, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t matrix = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    Math m{ memory };
    // The original leaves its registers on the stack; so do we
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    cseries::StoreRegister(memory, sp - 32, ctx.f31.u64);
    memory.Store32(frame, sp);
    uint32_t data = memory.Load32(memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + 68) + ((ctx.r3.u32 << 4) & 0x000FFFF0) + 12);
    // It has no body in the physics, or isn't in the air
    if (memory.Load32(data + 160) == 0xFFFFFFFF || memory.Load8(data + 1218) != 1)
        return ctx.r3.u32;
    uint32_t axis = data + 108;
    uint32_t definition = memory.Load32(memory.Load32(kTagTable) + ((memory.Load32(data + 0) << 3) & 0x0007FFF8) + 4);
    // How high is its middle? The definition says it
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
    // Go up by that...
    double scaled = m.S(offset * zero);
    double negative = -offset;
    // The place is in the last three numbers of the matrix. Only z changes; x and y get 0 added, as in the original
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
        // ... and then back along the biped's own up
        double v = m.S(m.L(axis + o) * negative + m.L(matrix + 40 + o));
        if (m.nan)
            return std::nullopt;
        m.Store(matrix + 40 + o, v);
    }
    return *result;
})

// Makes a vector one long without changing its direction.
//   In:  r3 vector
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8219E8C8, vector3d_normalize_in_place, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t v = ctx.r3.u32;
    double x = double(objects::LoadFloat(v + 0)), y = double(objects::LoadFloat(v + 4)), z = double(objects::LoadFloat(v + 8));
    if (std::isnan(x) || std::isnan(y) || std::isnan(z))
        return std::nullopt;
    // Its length, squared
    double squared = Single(y * y);
    squared = Single(x * x + squared);
    squared = Single(z * z + squared);
    if (std::isnan(squared))
        return std::nullopt;
    // It has no direction: leave it as it is
    if (squared == double(objects::LoadFloat(kRealZero)))
        return v;
    // Dividing once and multiplying three times is faster than dividing three times
    double inverse = Single(double(objects::LoadFloat(kRealOne)) / Single(std::sqrt(squared)));
    double nx = Single(x * inverse), ny = Single(y * inverse), nz = Single(z * inverse);
    if (std::isnan(inverse) || std::isnan(nx) || std::isnan(ny) || std::isnan(nz))
        return std::nullopt;
    stores.Store32(v + 0, SingleBits(nx));
    stores.Store32(v + 4, SingleBits(ny));
    stores.Store32(v + 8, SingleBits(nz));
    return v;
})

// Unpacks a direction that was squeezed into 32 bits: 10 bits for x, 11 for y and 11 for z.
//   In:  r3 the packed one; r4 where to put it
//   Out: f1 = its length before it was made one long
// (name unconfirmed)
H3_REPLACE_STORES_FLOAT(82335DC0, packed_normal_unpack_normalize, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    constexpr uint32_t kScales = 0x82000F50;  // three factors: 1 / 511, 1 / 1023, 1 / 1023
    uint32_t sp = ctx.r1.u32, frame = sp - 128, out = ctx.r4.u32;
    StoreOverlay memory(stores);
    Math m{ memory };
    // The original leaves its registers on the stack; so do we
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    uint32_t word = memory.Load32(ctx.r3.u32);
    memory.Store32(frame + 80, word);
    // Moving the bits up and down again takes out one number and fills the rest with its sign
    int32_t lanes[4] = { int32_t(word << 22) >> 22, int32_t(word << 11) >> 21, int32_t(word) >> 21, int32_t(word) };
    uint32_t bits[4];
    for (uint32_t i = 0; i < 3; i++)
        // From whole numbers (-511 to 511, -1023 to 1023) to -1 to 1
        bits[i] = SingleBits(Single(double(float(lanes[i])) * double(objects::LoadFloat(kScales + 4 * i))));
    bits[3] = lanes[3] < 0 ? 0x80000000u : 0u;  // float(word) x 0.0
    uint32_t vector = (frame + 96) & ~15u;
    for (uint32_t i = 0; i < 4; i++)
        // The original works with a vector register that it writes to the stack
        memory.Store32(vector + 4 * i, bits[i]);
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(out + 4 * i, memory.Load32(frame + 96 + 4 * i));
    std::optional<double> length = m.Normalize(out);
    if (!length)
        return std::nullopt;
    return float(*length);
})
