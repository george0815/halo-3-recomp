// Limits of motion and bounds (docs/ROADMAP.md 6.4 simulation; addresses
// 820E, 8236, 8257): a creature's velocity against a steep surface, the
// push of a hovering body along its up, the sphere around a box's corners,
// decompiled as H3_REPLACE_STORES (replace.h). The callees store only to an
// iterator given in a GuestFrame; they are called (guest_call.h). Frames
// are recorded (cseries/call_frame.h). Float natives turn flush mode off
// and decline on NaN inputs. Reads that follow a store go through a
// StoreOverlay. Names are guesses ("name unconfirmed").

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

PPC_EXTERN_FUNC(sub_820E7880);  // object_frame_event_iterator_next
PPC_EXTERN_FUNC(sub_820E7990);  // whether the iterator is on an entry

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
    // lis -32254 (0x82020000) + 9500 0.0, + 8700 1.0, + 11712 0.5, + 17112
    // 2.0, + 20224, + 37444, + 5940, + 8228, + 38704; lis -32015 - 25348 a
    // slope; lis -32250 - 30776; lis -32116 + 16988 the bodies.
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kRealTwo = 0x820242D8;
    constexpr uint32_t kMostForce = 0x82024F00;
    constexpr uint32_t kLeastSlope = 0x82029244;
    constexpr uint32_t kForceSlope = 0x82021734;
    constexpr uint32_t kForceBase = 0x820587C8;
    constexpr uint32_t kNoSurface = 0x82022024;
    constexpr uint32_t kLooseSlope = 0x82029730;
    constexpr uint32_t kSlope = 0x82F09CFC;
    constexpr uint32_t kBodies = 0x828C425C;

    uint32_t ObjectData(const StoreOverlay& memory, const PPCContext& ctx, uint32_t object)
    {
        return memory.Load32(memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0) + 12);
    }
    double Absolute(double value) { return value < 0.0 ? -value : value; }  // the originals' fsel keeps -0.0
}

// creature_slope_slow(r3 object, r4 velocity) -> the r3 the last call
// leaves: the steepest contact of its body (+160; normal +36, its z above
// the slope at 0x82F09CFC, or a looser one with flag 4 of +352) takes the
// part of the velocity that isn't along it, by the definition's +424 and
// the tick. Saves r27-r31, a 160-byte frame (name unconfirmed).
H3_REPLACE_STORES(820EBE68, creature_slope_slow, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t object = ctx.r3.u32, velocity = ctx.r4.u32, data = ObjectData(memory, ctx, object);
    PushFrame(memory, ctx, 27, 160);
    uint32_t body = memory.Load32(data + 160);
    double zero = real(kRealZero), one = real(kRealOne), strength = real(RawTagAddress(memory.Load32(data)) + 424);
    if (body == kNone || strength == zero)
        return object;
    double slope = real((memory.Load8(data + 352) & 4) != 0 ? kLooseSlope : kSlope), best = real(kNoSurface), normal[3] = {};
    uint32_t groups = memory.Load32(memory.Load32(memory.Load32(kBodies) + 68) + (body & 0xFFFF) * 144 + 32), result = 0;
    GuestFrame buffer(ctx, base, 16);
    uint32_t iterator = buffer.Address(0);
    h3::GuestRef<uint8_t>(iterator) = 0;
    h3::GuestRef<uint32_t>(iterator + 4) = object;
    h3::GuestRef<uint16_t>(iterator + 8) = 0;
    h3::GuestRef<uint16_t>(iterator + 10) = 0xFFFF;
    bool found = false;
    for (uint32_t steps = 0;; steps++)
    {
        if (steps > 0x4000)
            return std::nullopt;
        Call(ctx, base, sub_820E7880, iterator);
        result = Call(ctx, base, sub_820E7990, iterator);
        if ((result & 0xFF) == 0)
            break;
        int32_t group = int16_t(objects::Load16(iterator + 8)), index = int16_t(objects::Load16(iterator + 10));
        uint32_t entry = memory.Load32(groups + uint32_t(group * 72)) + uint32_t(index * 68);
        if (!(real(entry + 44) > best))
            continue;
        for (uint32_t i = 0; i < 3; i++)
            normal[i] = real(entry + 36 + i * 4);
        best = normal[2];
        found = true;
    }
    if (!(best > slope))
        return result;
    double part = Single(Single(Single(best - slope) / Single(one - slope)) * real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8));
    part = Single(part * strength);
    const double v[3] = { real(velocity), real(velocity + 4), real(velocity + 8) };
    double dot = Single(v[2] * normal[2] + Single(v[0] * normal[0] + Single(v[1] * normal[1])));
    if (!found || std::isnan(part) || std::isnan(dot))
        return std::nullopt;
    double rest = Single(one - (!(part > zero) ? zero : part < one ? part : one));
    for (uint32_t i = 0; i < 3; i++)
    {
        double along = Single(v[i] * -dot);
        memory.Store32(velocity + i * 4, SingleBits(Single(Single(Single(v[i] - along) * rest) + along)));
    }
    return result;
})

// hover_push_add(r3 engine, r4 gravity direction, r5 acceleration, r6 bool
// moving, f1 / f2 parts, f3 distance to go) -> r3 as it came: along the
// object's (+0) up (+108) the push that covers the distance and stops there:
// the speed wanted (sqrt(2 x force x distance)) less the one it has (with
// its velocity +132, or half of gravity's), at most the force a tick, x the
// engine's +92. The distance's sign (sp - 16) recorded, no frame (name
// unconfirmed).
H3_REPLACE_STORES(82366DA0, hover_push_add, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t engine = ctx.r3.u32, gravity = ctx.r4.u32, out = ctx.r5.u32, data = ObjectData(memory, ctx, memory.Load32(engine));
    double part = ctx.f1.f64, amount = ctx.f2.f64, distance = ctx.f3.f64, zero = real(kRealZero), one = real(kRealOne);
    double tick = real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8), half = real(kRealHalf), two = real(kRealTwo);
    if (amount == zero)
        return engine;
    const double up[3] = { real(data + 108), real(data + 112), real(data + 116) };
    double speed, force;
    if ((ctx.r6.u32 & 0xFF) == 0)
    {
        speed = Single(Single(up[2] + one) * real(gravity + 8) + Single(up[1] * real(gravity + 4)));
        speed = Single(Single(real(gravity) * up[0] + speed) * half);
        force = real(kForceBase);
        if ((distance > zero) != (speed > zero))
        {
            double least = real(kLeastSlope), most = real(kMostForce), size = Absolute(speed);
            size = !(size > least) ? least : size < most ? size : most;
            force = Single(Single(size - least) * real(kForceSlope) + force);
        }
    }
    else
    {
        speed = Single(real(data + 140) * up[2] + Single(real(data + 136) * up[1]));
        speed = Single(real(data + 132) * up[0] + speed);
        force = real(kMostForce);
    }
    auto sign = [&](double value) { return value == zero ? 0 : value < zero ? -1 : 1; };
    int32_t way = sign(distance);
    Store64(memory, ctx.r1.u32 - 16, uint64_t(int64_t(way)));
    double wanted = Single(std::sqrt(Single(Single(ppc::Abs(distance) * force) * two)));
    wanted = Single(wanted * Single(double(way)));
    if (way == sign(wanted) && Absolute(distance) < Single(Single(Absolute(wanted) * tick) * two))
        wanted = Single(Single(distance / tick) * half);
    double push = Single(Single(wanted - speed) * Single(one / tick));
    if (std::isnan(push) || std::isnan(part) || std::isnan(amount))
        return std::nullopt;
    push = !(push > -force) ? -force : push < force ? push : force;
    push = Single(Single(Single(real(engine + 92) * push) * part) * amount);
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(out + i * 4, SingleBits(Single(up[i] * push + real(out + i * 4))));
    return engine;
})

// corners_bounding_sphere(r3 corners, r5 out center, r6 out radius) -> r3 as
// it came: of 8 points: the middle of the two furthest apart and half of
// that, or the furthest point from there if it's outside. r29-r31 and the
// center (sp - 48) recorded, no frame (name unconfirmed).
H3_REPLACE_STORES(82577AA8, corners_bounding_sphere, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t corners = ctx.r3.u32, center = ctx.r5.u32, radius = ctx.r6.u32, sp = ctx.r1.u32, first = 0, second = 0;
    cseries::SaveRegisters(memory, ctx, 29);
    double points[8][3], zero = real(kRealZero), half = real(kRealHalf), most = zero;
    for (uint32_t i = 0; i < 8; i++)
        for (uint32_t axis = 0; axis < 3; axis++)
        {
            points[i][axis] = real(corners + i * 12 + axis * 4);
            if (std::isnan(points[i][axis]))
                return std::nullopt;
        }
    auto squared = [](double a, double b, double c) { return Single(c * c + Single(b * b + Single(a * a))); };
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
    double size = Single(Single(std::sqrt(most)) * half), outside = zero, middle[3];
    for (uint32_t axis = 0; axis < 3; axis++)
    {
        middle[axis] = Single(Single(points[first][axis] + points[second][axis]) * half);
        memory.Store32(sp - 48 + axis * 4, SingleBits(middle[axis]));
        memory.Store32(center + axis * 4, SingleBits(middle[axis]));
    }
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
