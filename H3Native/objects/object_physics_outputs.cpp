// Physics helper queries that fill the caller's stack vectors (a body's
// position / target / velocity split, a damping pair by state), decompiled
// as H3_REPLACE_STORES (docs/ROADMAP.md 6.3 milestone A; replace.h for the
// mechanism). Tags and state are read in guest memory the way the
// originals read them. Names are guesses ("name unconfirmed").

#ifdef H3_HAVE_TAG_LAYOUTS

#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::Run;
    using objects::Single;

    // lis -32254 = 0x82020000 + 8700 (1.0), + 800 more (0.0); lis -32252 =
    // 0x82040000 - 21896 (0.001); lis -32250 = 0x82060000 - 31280: the
    // sign table (-1, 1).
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealThousandth = 0x8203AA78;
    constexpr uint32_t kSignTable = 0x820585D0;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

    bool Overlap(uint32_t a, uint32_t aBytes, uint32_t b, uint32_t bBytes) { return a < b + bBytes && b < a + aBytes; }

    // mfcr / rlwinm 27,29,29 / xori 4 / lfsx / fsel on a compare with 0:
    // value when it isn't below 0 (table +4 = 1 >= 0), else -value.
    double SignSelect(double value)
    {
        double sign = Real(kSignTable + (value < Real(kRealZero) ? 0u : 4u));
        return sign >= 0.0 ? value : -value;
    }
}

// physics_body_get_spring_vectors(r3 body (+8 datum, +28 position, +56
// target, +88 velocity), r4 / r5 / r6 / r7 out vectors) -> r3 = the body's
// +64 word: r4 = position, r5 = target, r6 = velocity x tag +52, r7 =
// (target - (position + velocity x tag +60 x +48)) x tag +56 (name
// unconfirmed).
H3_REPLACE_STORES(82367C28, physics_body_get_spring_vectors, {
    uint32_t body = ctx.r3.u32;
    uint32_t outs[4] = { ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32 };
    for (int i = 0; i < 4; i++)
    {
        if (Overlap(outs[i], 12, body, 100))
            return std::nullopt;
        for (int j = i + 1; j < 4; j++)
            if (Overlap(outs[i], 12, outs[j], 12))
                return std::nullopt;
    }
    if (run == Run::Check)
        for (uint32_t out : outs)
            if (out >= 0x10000)
                stores.Watch(out, 12);
    uint32_t tag = objects::RawTagAddress(objects::Load32(body + 8));
    uint32_t position[3], target[3], velocity[3];
    for (uint32_t i = 0; i < 3; i++)
    {
        position[i] = objects::Load32(body + 28 + i * 4);
        target[i] = objects::Load32(body + 56 + i * 4);
        velocity[i] = objects::Load32(body + 88 + i * 4);
    }
    auto real = [](uint32_t bits) {
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return double(value);
    };
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(outs[0] + i * 4, position[i]);
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(outs[1] + i * 4, target[i]);
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(outs[2] + i * 4, velocity[i]);
    double factor = Single(Real(tag + 60) * Real(tag + 48));
    double spring[3];
    for (uint32_t i = 0; i < 3; i++)
    {
        double reached = Single(real(velocity[i]) * factor + real(position[i]));
        spring[i] = Single(real(target[i]) - reached);
        stores.StoreFloat(outs[3] + i * 4, float(spring[i]));
    }
    double damping = Real(tag + 52);
    for (uint32_t i = 0; i < 3; i++)
        stores.StoreFloat(outs[2] + i * 4, float(Single(real(velocity[i]) * damping)));
    double stiffness = Real(tag + 56);
    for (uint32_t i = 0; i < 3; i++)
        stores.StoreFloat(outs[3] + i * 4, float(Single(spring[i] * stiffness)));
    return target[2];
})

// physics_object_get_damping_pair(r3 state (s8 +12 index, +4, +24 reals),
// r4 object, r5 / r6 out reals) -> entry r3. With the definition's +788
// properties p: k = state +4 x (p +56 block (68 bytes) [index] +56, 0
// when out of range or NONE); m = state +24 / max(p +28 for index 0
// else +12, 0.001); r5 = (1 - |m|) k - |k| m, r6 = (1 - |m|) k + |k| m
// (name unconfirmed).
H3_REPLACE_STORES(8236FE10, physics_object_get_damping_pair, {
    uint32_t state = ctx.r3.u32, outFirst = ctx.r5.u32, outSecond = ctx.r6.u32;
    uint32_t data = objects::ObjectData(ctx, ctx.r4.u32);
    uint32_t properties = objects::Load32(objects::RawTagAddress(objects::Load32(data)) + 788);
    int32_t index = objects::LoadS8(state + 12);
    double zero = Real(kRealZero);
    double scale = zero;
    if (index >= 0 && index < int32_t(objects::Load32(properties + 52)))
        scale = Real(objects::Load32(properties + 56) + uint32_t(index) * 68 + 56);
    double k = Single(Real(state + 4) * scale);
    double limit = Real(properties + (index == 0 ? 28 : 12));
    double minimum = Real(kRealThousandth);
    double divisor = limit > minimum ? limit : minimum;
    double m = Single(Real(state + 24) / divisor);
    double product = Single(SignSelect(k) * m);
    double rest = Single(Real(kRealOne) - SignSelect(m));
    if (run == Run::Check)
    {
        if (outFirst >= 0x10000)
            stores.Watch(outFirst, 4);
        if (outSecond >= 0x10000)
            stores.Watch(outSecond, 4);
    }
    stores.StoreFloat(outFirst, float(Single(rest * k - product)));
    stores.StoreFloat(outSecond, float(Single(rest * k + product)));
    return state;
})

PPC_EXTERN_FUNC(sub_82081228);  // atan2 (f1 y, f2 x -> f1) (recompiled; stores f1 / f2 at r1 + 16 / 24, its caller's frame)

// object_get_tilt_vector(r3 object, r4 out 3 reals) -> entry r3: out =
// the object's data +496..+504, then out +8 = its pitch fraction: data
// +504 when the object (or its data +664 parent) has a +364 actor, else
// atan2(+408, |+400, +404|) scaled into the definition's +872 range
// (above +28: (a - +28) / (+24 - +28); below +36: (a - +36) / (+32 -
// +36); 0 between; 1 / -1 when a range is under 0.001), clamped to -1..1
// (name unconfirmed).
H3_REPLACE_STORES(82375980, object_get_tilt_vector, {
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    constexpr uint32_t kRealMinusOne = 0x82032938;  // lis -32253 = 0x82030000 + 10552
    uint32_t data = objects::ObjectData(ctx, object);
    if (Overlap(out, 12, data + 400, 112))
        return std::nullopt;
    if (run == Run::Check && out >= 0x10000)
        stores.Watch(out, 12);
    stores.Store32(out + 4, objects::Load32(data + 500));
    stores.Store32(out, objects::Load32(data + 496));
    stores.Store32(out + 8, objects::Load32(data + 504));
    uint32_t range = objects::Load32(objects::RawTagAddress(objects::Load32(data)) + 872);
    uint32_t holder = data;
    uint32_t parent = objects::Load32(data + 664);
    if (parent != objects::kNone)
        holder = objects::ObjectData(ctx, parent);
    double minusOne = Real(kRealMinusOne), one = Real(kRealOne);
    uint32_t minusOneBits = objects::FloatRegisterBits(objects::Load32(kRealMinusOne));
    uint32_t oneBits = objects::FloatRegisterBits(objects::Load32(kRealOne));
    double value;
    if (objects::Load32(holder + 364) != objects::kNone)
        value = Real(data + 504);
    else
    {
        double y = Real(data + 404);
        double squares = Single(y * y);
        squares = Single(Real(data + 400) * Real(data + 400) + squares);
        h3::native::GuestFrame frame(ctx, base, 0);
        ctx.f1.f64 = Real(data + 408);
        ctx.f2.f64 = double(float(std::sqrt(squares)));
        h3::native::Call(ctx, base, sub_82081228);
        double angle = Single(ctx.f1.f64);
        double minimum = Real(kRealThousandth);
        double low = Real(range + 28);
        if (angle > low)
        {
            double high = Real(range + 24);
            if (!(Single(high - low) > minimum))
            {
                stores.Store32(out + 8, oneBits);
                return object;
            }
            value = Single(Single(angle - low) / Single(high - low));
        }
        else
        {
            double low2 = Real(range + 36);
            if (!(angle < low2))
            {
                stores.Store32(out + 8, objects::FloatRegisterBits(objects::Load32(kRealZero)));
                return object;
            }
            double high2 = Real(range + 32);
            if (!(Single(high2 - low2) > minimum))
            {
                stores.Store32(out + 8, minusOneBits);
                return object;
            }
            value = Single(Single(angle - low2) / Single(high2 - low2));
        }
    }
    if (!(value > minusOne))
        stores.Store32(out + 8, minusOneBits);
    else if (!(value < one))
        stores.Store32(out + 8, oneBits);
    else
        stores.Store32(out + 8, objects::SingleBits(value));
    return object;
})

#endif
