// Limits for moving objects: slower uphill, hovering at a height, and a ball around a box.
//
// These versions keep what they want to change in "stores", and it is written at the end. The functions they call can only
// write to a buffer on the stack (a GuestFrame).
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/call_frame.h"
#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820E7880);  // object_contact_iterator_next
PPC_EXTERN_FUNC(sub_820E7990);  // object_frame_event_iterator_is_valid: whether the iterator is on an entry

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using cseries::PushFrame;
    using cseries::Store64;
    using cseries::StoreOverlay;
    using objects::RawTagAddress;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kMostForce = 0x82024F00;  // pi, half a turn
    constexpr uint32_t kLeastSlope = 0x82029244;  // 0.7853982
    constexpr uint32_t kForceSlope = 0x82021734;  // 14.0
    constexpr uint32_t kForceBase = 0x820587C8;  // 4.712389
    constexpr uint32_t kNoSurface = 0x82022024;  // the lowest number there is
    constexpr uint32_t kLooseSlope = 0x82029730;  // 0.72
    constexpr uint32_t kSlope = 0x82F09CFC;  // the usual slope
    constexpr uint32_t kBodies = 0x828C425C;  // the physics bodies, 144 bytes each

    uint32_t ObjectData(const StoreOverlay& memory, const PPCContext& ctx, uint32_t object)
    {
        return memory.Load32(memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0) + 12);
    }
    double Absolute(double value) { return value < 0.0 ? -value : value; }
}

// Slows an object down that runs up a steep slope.
//   In:  r3 object {+160 physics body, +352 flags}; r4 its velocity (x, y, z), is changed
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(820EBE68, creature_slope_slow, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t object = ctx.r3.u32, velocity = ctx.r4.u32, data = ObjectData(memory, ctx, object);
    // What the original function leaves on the stack
    PushFrame(memory, ctx, 27, 160);
    uint32_t body = memory.Load32(data + 160);
    double zero = real(kRealZero), one = real(kRealOne), strength = real(RawTagAddress(memory.Load32(data)) + 424);
    // It has no physics body, or its kind isn't slowed down
    if (body == kNone || strength == zero)
        return object;
    // How steep is steep? The less upright a surface's normal (the direction it faces), the steeper it is
    double slope = real((memory.Load8(data + 352) & 4) != 0 ? kLooseSlope : kSlope), best = real(kNoSurface), normal[3] = {};
    uint32_t groups = memory.Load32(memory.Load32(memory.Load32(kBodies) + 68) + (body & 0xFFFF) * 144 + 32), result = 0;
    // Set up a cursor over all places where it touches something, on the stack
    GuestFrame buffer(ctx, base, 16);
    uint32_t iterator = buffer.Address(0);
    h3::GuestRef<uint8_t>(iterator) = 0;
    h3::GuestRef<uint32_t>(iterator + 4) = object;
    h3::GuestRef<uint16_t>(iterator + 8) = 0;
    h3::GuestRef<uint16_t>(iterator + 10) = 0xFFFF;
    bool found = false;
    // Go through them, until one is found
    for (uint32_t steps = 0;; steps++)
    {
        if (steps > 0x4000)
            return std::nullopt;
        // On to the next; is there still one?
        Call(ctx, base, sub_820E7880, iterator);
        result = Call(ctx, base, sub_820E7990, iterator);
        if ((result & 0xFF) == 0)
            break;
        // Find the group (72 bytes each), and the place in it (68 bytes each)
        int32_t group = int16_t(objects::Load16(iterator + 8)), index = int16_t(objects::Load16(iterator + 10));
        uint32_t entry = memory.Load32(groups + uint32_t(group * 72)) + uint32_t(index * 68);
        // Look for the one that faces up the most: that is what it stands on
        if (!(real(entry + 44) > best))
            continue;
        for (uint32_t i = 0; i < 3; i++)
            normal[i] = real(entry + 36 + i * 4);
        best = normal[2];
        found = true;
    }
    // Nothing to do
    if (!(best > slope))
        return result;
    // How far past that, 0 to 1; times the length of a tick and how strong
    double part = Single(Single(Single(best - slope) / Single(one - slope)) * real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8));
    part = Single(part * strength);
    const double v[3] = { real(velocity), real(velocity + 4), real(velocity + 8) };
    // How much of the velocity goes into the surface?
    double dot = Single(v[2] * normal[2] + Single(v[0] * normal[0] + Single(v[1] * normal[1])));
    if (!found || std::isnan(part) || std::isnan(dot))
        return std::nullopt;
    // Only slow down what goes along it. Keep it between 0 and 1
    double rest = Single(one - (!(part > zero) ? zero : part < one ? part : one));
    for (uint32_t i = 0; i < 3; i++)
    {
        double along = Single(v[i] * -dot);
        memory.Store32(velocity + i * 4, SingleBits(Single(Single(Single(v[i] - along) * rest) + along)));
    }
    return result;
})

// Adds the push that lets something float at its height: it gets faster at first, and slower in time, so that it
// stops just there.
//   In:  r3 {+0 object, +92 how heavy}; r4 gravity; r5 push so far, is changed; r6 1 it moves; f1 and f2 how strong;
//        f3 how far to go, below 0 the other way
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82366DA0, hover_push_add, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t engine = ctx.r3.u32, gravity = ctx.r4.u32, out = ctx.r5.u32, data = ObjectData(memory, ctx, memory.Load32(engine));
    double part = ctx.f1.f64, amount = ctx.f2.f64, distance = ctx.f3.f64, zero = real(kRealZero), one = real(kRealOne);
    double tick = real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8), half = real(kRealHalf), two = real(kRealTwo);
    if (amount == zero)
        return engine;
    // All in the direction that is "up" for the object
    const double up[3] = { real(data + 108), real(data + 112), real(data + 116) };
    double speed, force;
    if ((ctx.r6.u32 & 0xFF) == 0)
    {
        // It doesn't move by itself: half of what gravity does to it
        speed = Single(Single(up[2] + one) * real(gravity + 8) + Single(up[1] * real(gravity + 4)));
        speed = Single(Single(real(gravity) * up[0] + speed) * half);
        force = real(kForceBase);
        // It goes the wrong way: allow more force, the faster it goes
        if ((distance > zero) != (speed > zero))
        {
            double least = real(kLeastSlope), most = real(kMostForce), size = Absolute(speed);
            size = !(size > least) ? least : size < most ? size : most;
            force = Single(Single(size - least) * real(kForceSlope) + force);
        }
    }
    else
    {
        // How fast does it go up now?
        speed = Single(real(data + 140) * up[2] + Single(real(data + 136) * up[1]));
        speed = Single(real(data + 132) * up[0] + speed);
        force = real(kMostForce);
    }
    // +1, 0 or -1
    auto sign = [&](double value) { return value == zero ? 0 : value < zero ? -1 : 1; };
    int32_t way = sign(distance);
    Store64(memory, ctx.r1.u32 - 16, uint64_t(int64_t(way)));
    // How fast may it be, to be able to stop in time? As in the textbook: v = sqrt(2 * acceleration * way)
    double wanted = Single(std::sqrt(Single(Single(ppc::Abs(distance) * force) * two)));
    wanted = Single(wanted * Single(double(way)));
    // Nearly there: just as fast as is needed to be there in two ticks
    if (way == sign(wanted) && Absolute(distance) < Single(Single(Absolute(wanted) * tick) * two))
        wanted = Single(Single(distance / tick) * half);
    // The change of speed that is needed, at most the force
    double push = Single(Single(wanted - speed) * Single(one / tick));
    if (std::isnan(push) || std::isnan(part) || std::isnan(amount))
        return std::nullopt;
    push = !(push > -force) ? -force : push < force ? push : force;
    push = Single(Single(Single(real(engine + 92) * push) * part) * amount);
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(out + i * 4, SingleBits(Single(up[i] * push + real(out + i * 4))));
    return engine;
})

// Gives a ball around the eight corners of a box.
//   In:  r3 corners; r5 where to put the center; r6 where to put the radius
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82577AA8, corners_bounding_sphere, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t corners = ctx.r3.u32, center = ctx.r5.u32, radius = ctx.r6.u32, sp = ctx.r1.u32, first = 0, second = 0;
    // What the original function leaves on the stack
    cseries::SaveRegisters(memory, ctx, 29);
    double points[8][3], zero = real(kRealZero), half = real(kRealHalf), most = zero;
    for (uint32_t i = 0; i < 8; i++)
        for (uint32_t axis = 0; axis < 3; axis++)
        {
            points[i][axis] = real(corners + i * 12 + axis * 4);
            if (std::isnan(points[i][axis]))
                return std::nullopt;
        }
    // By Pythagoras. The square is good enough to compare
    auto squared = [](double a, double b, double c) { return Single(c * c + Single(b * b + Single(a * a))); };
    // Which two are the farthest apart? Compare each with each
    for (uint32_t i = 0; i < 7; i++)
        for (uint32_t j = i + 1; j < 8; j++)
        {
            const double *a = points[i], *b = points[j];
            double apart = squared(Single(a[0] - b[0]), Single(a[2] - b[2]), Single(a[1] - b[1]));
            if (!(apart > most))
                continue;
            most = apart;
            first = i;
            second = j;
        }
    // The center is in the middle between them, and the radius half their distance
    double size = Single(Single(std::sqrt(most)) * half), outside = zero, middle[3];
    for (uint32_t axis = 0; axis < 3; axis++)
    {
        middle[axis] = Single(Single(points[first][axis] + points[second][axis]) * half);
        memory.Store32(sp - 48 + axis * 4, SingleBits(middle[axis]));
        memory.Store32(center + axis * 4, SingleBits(middle[axis]));
    }
    // Is one still outside? Then make the ball larger
    for (const auto& point : points)
    {
        double away = Single(std::sqrt(
            squared(Single(middle[2] - point[2]), Single(middle[0] - point[0]), Single(middle[1] - point[1]))));
        if (away > size && away > outside)
            outside = away;
    }
    memory.Store32(radius, SingleBits(outside > zero ? outside : size));
    return corners;
})
