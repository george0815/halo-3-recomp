// What bodies may touch, barrel errors, damage kinds, surfaces that hold a
// point, speeds toward a place (docs/ROADMAP.md 6.3 readers; addresses
// 820E-8252). Decompiled with H3_REPLACE_INT / _FLOAT (replace.h). Callees
// are called (guest_call.h), their outputs in a GuestFrame. Names are guesses
// ("name unconfirmed").

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>

PPC_EXTERN_FUNC(sub_82088CD0);  // a user's camera position, or 0
PPC_EXTERN_FUNC(sub_820AE098);
PPC_EXTERN_FUNC(sub_820CB738);
PPC_EXTERN_FUNC(sub_82261FA0);
PPC_EXTERN_FUNC(sub_82325780);
PPC_EXTERN_FUNC(sub_82327B38);
PPC_EXTERN_FUNC(sub_82564120);

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }


    constexpr uint32_t kZero = 0x8202251C;  // lis -32254 + 9500

    // An element of the data array at Load32(global), `size` bytes each.
    uint32_t Element(uint32_t array, uint32_t handle, uint32_t size)
    {
        return Load32(array + 68) + (handle & 0xFFFF) * size;
    }

    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }

    constexpr uint32_t kActorSize = 2700;
    constexpr uint32_t kOne = 0x820221FC;       // lis -32254 + 8700
    constexpr uint32_t kUnitKinds = 4099;
    constexpr uint32_t kHierarchies = 0x828C425C;  // lis -32116 + 16988

    // The squared distance of two points, summed the original's way.
    double DistanceSquared(uint32_t a, uint32_t b)
    {
        double x = Single(Real(a) - Real(b)), y = Single(Real(a + 4) - Real(b + 4)), z = Single(Real(a + 8) - Real(b + 8));
        return Single(y * y + Single(x * x + Single(z * z)));
    }

    // The physics model (+60) of an object's model (+64).
    uint32_t PhysicsModel(const PPCContext& ctx, uint32_t object)
    {
        uint32_t model = objects::RawTagAddress(Load32(objects::RawTagAddress(Load32(Data(ctx, object))) + 64));
        return objects::RawTagAddress(Load32(model + 60));
    }

    uint32_t TypeBit(const PPCContext& ctx, uint32_t object)
    {
        return objects::ShiftBit(Load8(Header(ctx, object) + 3));
    }

    uint32_t HierarchyElement(uint32_t hierarchy)
    {
        return Element(Load32(kHierarchies), hierarchy, 144);
    }
}

// phantom_affects_body(r3, r4 u16 hierarchies, r5 index) -> bool: the
// phantom type (104 bytes, +56; by s16 +8 of the phantom's 12, +104) of the
// first's object may act on the second's: by its flags 8, 0x10 (with a
// player +380 or without) and 0x8000000 (flag 4 of a biped's +276).
H3_REPLACE_INT(822523E8, phantom_affects_body, {
    uint32_t owner = Load32(HierarchyElement(ctx.r3.u32) + 8), other = Load32(HierarchyElement(ctx.r4.u32) + 8);
    uint32_t physics = PhysicsModel(ctx, owner), data = Data(ctx, other), bit = TypeBit(ctx, other);
    uint32_t phantom = Load32(physics + 104) + ctx.r5.u32 * 12;
    uint32_t flags = Load32(Load32(physics + 56) + uint32_t(Short(phantom + 8) * 104));
    bool manned = (bit & kUnitKinds) != 0 && Load32(data + 380) != kNone;
    bool hidden = (bit & 1) != 0 && (Load32(data + 276) & 4) != 0;
    if (((flags & 8) != 0 && manned) || ((flags & 0x10) != 0 && !manned) || ((flags & 0x8000000) != 0 && hidden))
        return 0;
    return 1;
})

// objects_may_touch(r3, r4 objects) -> bool: not two bipeds in the engines
// 4 and 5 (TLS 128: s8 +20), no biped in state 6 (u8 +1218), and
// sub_82261FA0 of the second doesn't forbid it.
H3_REPLACE_INT(82261E38, objects_may_touch, {
    uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    auto biped = [&](uint32_t object) { return (TypeBit(ctx, object) & 1) != 0; };
    uint32_t engine = Load8(objects::TlsSlot(ctx, 128) + 20);
    if ((engine == 4 || engine == 5) && biped(first) && biped(second))
        return 0;
    for (uint32_t object : {first, second})
        if (biped(object) && Load8(Data(ctx, object) + 1218) == 6)
            return 0;
    return (Call(ctx, base, sub_82261FA0, second) & 0xFF) != 0 ? 0u : 1u;
})

// point_list_nearest_squared(r3 point, r4 points, r5 count) -> f1: the least
// squared distance, or a very large number.
H3_REPLACE_FLOAT(82363660, point_list_nearest_squared, {
    ppc::FlushModeOff flushModeOff(ctx);
    double nearest = Real(0x820330B0);  // lis -32253 + 12464
    for (int32_t i = 0; i < ctx.r5.s32; i++)
        if (double distance = DistanceSquared(ctx.r3.u32, ctx.r4.u32 + uint32_t(i) * 12); nearest > distance)
            nearest = distance;
    return float(nearest);
})

// effect_is_in_view(r3 effect) -> bool: for a definition (+4) with
// distances (+76, +80) and a place (+104: cluster {s8, u8} +24, point +8):
// a camera is within the first, or none past the second and the cluster is
// in the visible set (0x8313CEC0).
H3_REPLACE_INT(82233B10, effect_is_in_view, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t tag = Load32(ctx.r3.u32 + 4), place = Load32(ctx.r3.u32 + 104);
    if (tag == kNone || place == 0 || Load8(place + 24) == 255)
        return 1;
    if (uint32_t globals = objects::TlsSlot(ctx, 184); globals != 0 && Load8(globals + 5) != 0)
        return 1;
    uint32_t definition = objects::RawTagAddress(tag);
    double always = Real(definition + 76), never = Real(definition + 80), nearest = Real(0x82021694);
    if (always == 0.0 || never == 0.0)
        return 1;
    for (uint32_t user = 0; user < 4; user++)
    {
        uint32_t camera = Call(ctx, base, sub_82088CD0, user);
        if (camera == 0)
            continue;
        double x = Single(Real(place + 8) - Real(camera)), y = Single(Real(place + 12) - Real(camera + 4));
        double z = Single(Real(place + 16) - Real(camera + 8));
        double distance = Single(y * y + Single(z * z + Single(x * x)));
        if (distance < nearest)
            nearest = distance;
    }
    if (nearest < Single(always * always))
        return 1;
    if (nearest > Single(never * never))
        return 0;
    int32_t bsp = int8_t(Load8(place + 24));
    uint32_t cluster = Load8(place + 25);
    return Load32(0x8313CEC0 + (uint32_t(bsp * 8) + (cluster >> 5)) * 4) >> (cluster & 31) & 1;
})

// collision_surface_contains(r3 bsp, r4 s16 breakable count, r5 their bits
// or 0, r6 surface, r7 s16 axis, r8 u8 which side, r9 2D point) -> bool: the
// surface (12 bytes, +64) isn't broken, and the point is inside all its
// edges (12 bytes, +76; vertices 16 bytes, +88) on the axis's plane.
H3_REPLACE_INT(822B35A0, collision_surface_contains, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kPlaneAxes = 0x8203AB30;  // lis -32252 - 21712: six {s16 u, v, ..}
    uint32_t bsp = ctx.r3.u32, broken = ctx.r5.u32, index = ctx.r6.u32, surface = Load32(bsp + 64) + index * 12;
    int32_t set = Short(surface + 8);
    if (broken != 0 && (Load8(surface + 10) & 8) != 0 && set >= 0 && set < int16_t(uint16_t(ctx.r4.u32)))
    {
        int32_t bit = Short(surface + 6);
        if ((Load32(broken + uint32_t(set * 14 + (bit >> 5) + 2) * 4) >> (bit & 31) & 1) == 0)
            return 0;
    }
    uint32_t plane = uint32_t(int16_t(uint16_t(ctx.r7.u32)) * 2) + (ctx.r8.u32 & 0xFF);
    uint32_t u = uint32_t(Short(kPlaneAxes + plane * 6)) * 4, v = uint32_t(Short(kPlaneAxes + plane * 6 + 2)) * 4;
    double x = Real(ctx.r9.u32), y = Real(ctx.r9.u32 + 4);
    uint32_t first = Load16(surface + 2), current = first, steps = 0;
    do
    {
        uint32_t edge = Load32(bsp + 76) + current * 12, side = uint32_t(Short(edge + 10)) == index ? 1 : 0;
        uint32_t from = Load32(bsp + 88) + Load16(edge + side * 2) * 16;
        uint32_t to = Load32(bsp + 88) + Load16(edge + (side ^ 1) * 2) * 16;
        double dx = Single(x - Real(from + u)), dy = Single(y - Real(from + v));
        double across = Single(Single(Real(to + u) - Real(from + u)) * dy);
        if (Single(Single(Real(to + v) - Real(from + v)) * dx - across) > Real(kZero))
            return 0;
        current = Load16(edge + (side + 2) * 2);
        if (++steps > 4096)
            return std::nullopt;
    } while (current != first);
    return 1;
})

// impact_kind_get(r3, r4, r5 objects) -> without the first, by the second's
// type: 0 biped or creature, 1 vehicle; 2 between two bodies that both move
// freely, else 3.
H3_REPLACE_INT(822490D8, impact_kind_get, {
    uint32_t second = ctx.r4.u32, third = ctx.r5.u32;
    if (ctx.r3.u32 == kNone)
    {
        uint32_t bit = TypeBit(ctx, second);
        if ((bit & 2049) != 0)
            return 0;
        if ((bit & 2) != 0)
            return 1;
    }
    if (second == kNone || third == kNone)
        return 3;
    uint32_t hierarchies[] = {Load32(Data(ctx, second) + 160), Load32(Data(ctx, third) + 160)};
    if (hierarchies[0] == kNone || hierarchies[1] == kNone)
        return 3;
    for (uint32_t hierarchy : hierarchies)
    {
        uint32_t element = HierarchyElement(hierarchy);
        int32_t body = int8_t(Load8(element + 12));
        if (body < 0 || body >= int32_t(Load32(element + 36)))
            return 3;
        uint32_t motion = Load8(Load32(Load32(element + 32) + uint32_t(body) * 72 + 64) + 168);
        if (motion == 7 || motion == 6)
            return 3;
    }
    return 2;
})

// actor_weapon_score_get(r3 actor, r4 weapon, r5 s16 barrel, r7 at hand, f1
// distance) -> f1: 0.0 too far; more for the one in use (+1364, s16 +1374)
// and by nearness, scaled by the barrel's flags.
H3_REPLACE_FLOAT(8251A838, actor_weapon_score_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t actor = ctx.r3.u32, weapon = ctx.r4.u32, barrel = ctx.r5.u32;
    int32_t index = int16_t(uint16_t(barrel));
    bool atHand = (ctx.r7.u32 & 0xFF) != 0;
    double distance = ctx.f1.f64, score = Real(kZero), bonus = Real(0x82022BA4);
    uint32_t data = TlsElement(ctx, tls::kActors, actor, kActorSize);
    uint32_t definition = objects::RawTagAddress(Load32(Data(ctx, weapon)));
    if (!atHand && distance > Real(0x8202AF7C))  // lis -32253 - 20612
        return float(score);
    if (Load32(data + 1364) == weapon && Short(data + 1374) == index)
        score = bonus;
    else if (Load32(data + 1360) == Call(ctx, base, sub_820AE098, weapon) && Short(data + 1376) >= 3)
        return float(score);
    if ((Call(ctx, base, sub_820CB738, actor) & 0xFFFF) == 3
        && (Call(ctx, base, sub_82327B38, weapon, barrel, 21u) & 0xFF) != 0)
        score = Single(score + bonus);
    if (atHand)
        score = Single(score + Real(kOne));
    else
        score = Single(Single(Real(0x82022850) / Single(distance + Real(kOne))) + score);
    uint32_t unit = Load32(data + 20);
    if (unit == kNone || (Call(ctx, base, sub_82564120, unit) & 0xFF) == 0)
        return float(score);
    uint32_t flags = Load32(Load32(definition + 676) + uint32_t(index * 228));
    return float(Single(score * Real((flags & 0xC) != 0 ? 0x82022DBC : 0x82024264)));
})

// object_saved_flags_get(r3 object) -> u16: its flags gathered from the
// header (u8 +2), +4, +172, u8 +187, and by type (s8 +154) +276 or +352.
H3_REPLACE_INT(820E3938, object_saved_flags_get, {
    uint32_t header = Header(ctx, ctx.r3.u32), data = Load32(header + 12), flags = Load32(data + 4), result = 0;
    uint32_t more = Load32(data + 172), type = uint32_t(int32_t(int8_t(Load8(data + 154))));
    auto set = [&](uint32_t bit, bool on) { result |= on ? bit : 0; };
    set(1, (Load8(header + 2) & 0x10) != 0 || (flags & 1) != 0);
    set(2, (flags & 0x100000) != 0);
    set(4, (flags & 0x400000) == 0);
    set(8, (Load8(data + 187) & 4) != 0);
    set(0x10, (flags & 0x80000000) == 0);
    set(0x20, type == 0 && (Load32(data + 276) & 4) != 0);
    set(0x40, type == 10 && (Load32(data + 352) & 2) != 0);
    set(0x80, type == 6 && (Load32(data + 352) & 8) != 0);
    set(0x100, (more & 0x200000) != 0);
    set(0x200, (objects::ShiftBit(type) & 7307) != 0);
    set(0x400, (more & 0x400000) != 0);
    return result;
})

// arrival_acceleration_get(f1 distance, f2 speed, f3 least, f4 most, f5
// final speed) -> f1: the acceleration that brings a speed over the
// distance to the final one, of this tick's length (TLS 188 +8), within the
// limits.
H3_REPLACE_FLOAT(82377118, arrival_acceleration_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kSelect = 0x820585D0;  // lis -32250 - 31280: {if negative, else}
    double current = ctx.f1.f64, f2 = ctx.f2.f64, least = ctx.f3.f64, most = ctx.f4.f64, rate = ctx.f5.f64;
    double tick = Real(objects::TlsSlot(ctx, 188) + 8), zero = Real(kZero), half = Real(0x82022DC0);
    double wanted = Single(-(tick * f2 - Single(rate / tick)));
    double limit = std::fabs(current > zero ? f2 : Single(f2 + most));
    double time = limit < Real(0x8202490C) ? Real(0x820336F0)  // lis -32253 + 14064
                                           : Single(std::fabs(Single(current / limit)) / tick);
    double reach = std::fabs(Single(Single(Single(tick * time) * current) * half));
    if (!(Single(reach - Real(0x82022DBC)) < std::fabs(rate)))
    {
        double sign = rate == zero ? 0.0 : rate < zero ? -1.0 : 1.0;
        double root = Single(std::sqrt(std::fabs(Single(Single(limit * rate) / Single(tick * half)))));
        wanted = Single(root * sign - Single(tick * f2));
    }
    double bound = Single(std::sqrt(Single(Single(limit * std::fabs(rate)) * Real(0x820242D8))));
    double select = Real(kSelect + (bound < zero ? 0 : 4));
    double upper = select >= 0.0 ? bound : Real(0x82021694);
    double lower = select >= 0.0 ? Real(0x82022024) : bound;
    double least2 = wanted > lower ? wanted : lower;
    wanted = least2 < upper ? least2 : upper;
    double result = Single(Single(wanted - current) / tick);
    double atLeast = result > least ? result : least;
    return float(atLeast < most ? atLeast : most);
})

// damage_reaction_kind_get(r3 object, r4 dead, r5, r6, r7, r8, r9 how, f2
// amount) -> 0 to 7: dead 6, 5, 7 (past the definition's +388 with +260)
// or 3; else sub_82325780's, 2 or 1 when held down.
H3_REPLACE_INT(82325898, damage_reaction_kind_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    auto set = [](uint32_t value) { return (value & 0xFF) != 0; };
    uint32_t object = ctx.r3.u32, data = Data(ctx, object), definition = objects::RawTagAddress(Load32(data));
    bool held = set(ctx.r7.u32);
    bool fixed = set(ctx.r8.u32);
    if (set(ctx.r4.u32))
    {
        if (set(ctx.r5.u32))
            return 6;
        if (set(ctx.r6.u32))
            return 5;
        double most = Real(definition + 388);
        if (!set(ctx.r9.u32) && most > Real(kZero) && Single(Real(data + 260) + ctx.f2.f64) > most)
            return 7;
        return 3;
    }
    if ((Load32(data + 276) & 4) != 0)
        return 0;
    GuestFrame buffer(ctx, base, 32);
    uint32_t kind = buffer.Address(0);
    h3::GuestRef<uint32_t>(kind) = 0;
    Call(ctx, base, sub_82325780, object, 0u, ctx.r5.u32, kind);
    int32_t result = fixed ? 2 : int32_t(Load32(kind));
    bool small = (!fixed && held) || (Load32(data + 372) & 0x20) != 0 || Load32(data + 380) != kNone;
    return uint32_t(small && result > 1 ? 1 : result);
})
