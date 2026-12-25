// Physics of vehicles: springs, how fast the two tracks of a tank go, and how far something that flies leans.
//
// These versions keep what they want to change in "stores", and it is written at the end. "stores.Watch" is for the check
// against the original function: it compares these bytes as well.
// H3Native/README.md explains how to read these functions; names are guesses.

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

    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealThousandth = 0x8203AA78;  // 0.001
    constexpr uint32_t kSignTable = 0x820585D0;  // {-1, 1}: the sign, by whether a number is below 0

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

    bool Overlap(uint32_t a, uint32_t aBytes, uint32_t b, uint32_t bBytes) { return a < b + bBytes && b < a + aBytes; }

    // A number without its sign
    double SignSelect(double value)
    {
        // A table gives -1 for a number below 0, else 1. The original does it this way because an "if" is slow on
        // the console
        double sign = Real(kSignTable + (value < Real(kRealZero) ? 0u : 4u));
        return sign >= 0.0 ? value : -value;
    }
}

// Gives the numbers for a spring that pulls something to a place, and is slowed down so that it doesn't swing for
// ever.
//   In:  r3 record {+8 definition, +28 place, +56 where it should be, +88 velocity}; r4 to r7 where to put place,
//        goal, how it is slowed down, and how it is pulled
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(82367C28, physics_body_get_spring_vectors, {
    uint32_t body = ctx.r3.u32;
    uint32_t outs[4] = { ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32 };
    for (int i = 0; i < 4; i++)
    {
        // If they lie on each other, the order matters: let the original function handle it
        if (Overlap(outs[i], 12, body, 100))
            return std::nullopt;
        // Nor may two of the results lie on each other
        for (int j = i + 1; j < 4; j++)
            if (Overlap(outs[i], 12, outs[j], 12))
                return std::nullopt;
    }
    // For testing: tell the checker which places we are going to write
    if (run == Run::Check)
        for (uint32_t out : outs)
            if (out >= 0x10000)
                stores.Watch(out, 12);
    uint32_t tag = objects::RawTagAddress(objects::Load32(body + 8));
    // Read everything first: where it is, where it should be, and how fast it moves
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
    // Then write the three just as they are
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(outs[0] + i * 4, position[i]);
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(outs[1] + i * 4, target[i]);
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(outs[2] + i * 4, velocity[i]);
    // Where will it be in a moment if it goes on like this? From there to the goal is the way
    double factor = Single(Real(tag + 60) * Real(tag + 48));
    double spring[3];
    for (uint32_t i = 0; i < 3; i++)
    {
        double reached = Single(real(velocity[i]) * factor + real(position[i]));
        spring[i] = Single(real(target[i]) - reached);
        stores.StoreFloat(outs[3] + i * 4, float(spring[i]));
    }
    // The faster, the more it is slowed down
    double damping = Real(tag + 52);
    for (uint32_t i = 0; i < 3; i++)
        stores.StoreFloat(outs[2] + i * 4, float(Single(real(velocity[i]) * damping)));
    // The farther, the more it is pulled
    double stiffness = Real(tag + 56);
    for (uint32_t i = 0; i < 3; i++)
        stores.StoreFloat(outs[3] + i * 4, float(Single(spring[i] * stiffness)));
    return target[2];
})

// Gives how fast the left and the right track of a tank go. To turn, one goes faster than the other; or one forward
// and one backwards.
//   In:  r3 state {+4 speed, +12 gear, +24 how much it turns}; r4 vehicle; r5 and r6 where to put left and right
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8236FE10, tank_get_track_speeds, {
    uint32_t state = ctx.r3.u32, outFirst = ctx.r5.u32, outSecond = ctx.r6.u32;
    uint32_t data = objects::ObjectData(ctx, ctx.r4.u32);
    // The part of the definition that is only for tanks
    uint32_t properties = objects::Load32(objects::RawTagAddress(objects::Load32(data)) + 788);
    int32_t index = objects::LoadS8(state + 12);
    double zero = Real(kRealZero);
    double scale = zero;
    // How fast is it in this gear?
    if (index >= 0 && index < int32_t(objects::Load32(properties + 52)))
        scale = Real(objects::Load32(properties + 56) + uint32_t(index) * 68 + 56);
    double k = Single(Real(state + 4) * scale);
    // How much can it turn? Not 0: we divide by it
    double limit = Real(properties + (index == 0 ? 28 : 12));
    double minimum = Real(kRealThousandth);
    double divisor = limit > minimum ? limit : minimum;
    double m = Single(Real(state + 24) / divisor);
    double product = Single(SignSelect(k) * m);
    // The more it turns, the less it goes straight on
    double rest = Single(Real(kRealOne) - SignSelect(m));
    if (run == Run::Check)
    {
        if (outFirst >= 0x10000)
            stores.Watch(outFirst, 4);
        if (outSecond >= 0x10000)
            stores.Watch(outSecond, 4);
    }
    // One side gets the turn taken away, the other gets it added
    stores.StoreFloat(outFirst, float(Single(rest * k - product)));
    stores.StoreFloat(outSecond, float(Single(rest * k + product)));
    return state;
})

PPC_EXTERN_FUNC(sub_82081228);  // atan2 (f1 y, f2 x -> f1)

// Gives how the pilot of a VTOL (a Hornet) steers: forward, sideways, and up or down.
//   In:  r3 vehicle {+400 where the pilot looks, +496 how they steer}; r4 where to put it (three numbers, -1 to 1)
//   Out: r3 as it came
// (name after what it does; the kind of vehicle is known from vehicle_step, 0x820F1B88, and from its tag)
H3_REPLACE_STORES(82375980, vtol_get_steering, {
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    constexpr uint32_t kRealMinusOne = 0x82032938;  // -1.0
    uint32_t data = objects::ObjectData(ctx, object);
    if (Overlap(out, 12, data + 400, 112))
        return std::nullopt;
    if (run == Run::Check && out >= 0x10000)
        stores.Watch(out, 12);
    stores.Store32(out + 4, objects::Load32(data + 500));
    stores.Store32(out, objects::Load32(data + 496));
    stores.Store32(out + 8, objects::Load32(data + 504));
    uint32_t range = objects::Load32(objects::RawTagAddress(objects::Load32(data)) + 872);
    // Who steers it?
    uint32_t holder = data;
    uint32_t parent = objects::Load32(data + 664);
    if (parent != objects::kNone)
        holder = objects::ObjectData(ctx, parent);
    double minusOne = Real(kRealMinusOne), one = Real(kRealOne);
    uint32_t minusOneBits = objects::FloatRegisterBits(objects::Load32(kRealMinusOne));
    uint32_t oneBits = objects::FloatRegisterBits(objects::Load32(kRealOne));
    double value;
    // The AI: it says so itself
    if (objects::Load32(holder + 364) != objects::kNone)
        value = Real(data + 504);
    else
    {
        // A player: by how far up or down they look
        double y = Real(data + 404);
        // The direction it looks: how long is the part on the ground, by Pythagoras? With the height
        // that gives the angle
        double squares = Single(y * y);
        squares = Single(Real(data + 400) * Real(data + 400) + squares);
        h3::native::GuestFrame frame(ctx, base, 0);
        ctx.f1.f64 = Real(data + 408);
        ctx.f2.f64 = double(float(std::sqrt(squares)));
        h3::native::Call(ctx, base, sub_82081228);
        double angle = Single(ctx.f1.f64);
        double minimum = Real(kRealThousandth);
        double low = Real(range + 28);
        // Up: from "a bit" to "as far as it goes" makes 0 to 1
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
            // Straight ahead: neither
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
            // Down
            value = Single(Single(angle - low2) / Single(high2 - low2));
        }
    }
    // Keep it between -1 and 1
    if (!(value > minusOne))
        stores.Store32(out + 8, minusOneBits);
    else if (!(value < one))
        stores.Store32(out + 8, oneBits);
    else
        stores.Store32(out + 8, objects::SingleBits(value));
    return object;
})

#endif
