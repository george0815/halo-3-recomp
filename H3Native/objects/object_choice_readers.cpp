// Choices and tests over small records: fades, bit sets, props an actor or a
// squad knows, riders' states, contact ages (docs/ROADMAP.md 6.3 readers;
// addresses 8210-8256). Decompiled with H3_REPLACE_INT / _FLOAT (replace.h).
// Callees are called (guest_call.h), their outputs in a GuestFrame. Names are
// guesses ("name unconfirmed").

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

PPC_EXTERN_FUNC(sub_82087C20);
PPC_EXTERN_FUNC(sub_8209F748);  // an object's permutation list
PPC_EXTERN_FUNC(sub_820A0538);  // unit_in_animation_mode
PPC_EXTERN_FUNC(sub_820AE678);  // vector2d_normalize
PPC_EXTERN_FUNC(sub_820DF848);
PPC_EXTERN_FUNC(sub_820FE330);
PPC_EXTERN_FUNC(sub_82104E40);
PPC_EXTERN_FUNC(sub_82198EF8);
PPC_EXTERN_FUNC(sub_8221D5E0);  // any_element_in_bit_sets
PPC_EXTERN_FUNC(sub_82240B88);
PPC_EXTERN_FUNC(sub_822AD068);
PPC_EXTERN_FUNC(sub_82553738);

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
    int32_t Byte(uint32_t address) { return int8_t(Load8(address)); }
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }

    constexpr uint32_t kScenario = 0x827CFF08;

    double LoadDouble(uint32_t address)
    {
        uint64_t bits = uint64_t(Load32(address)) << 32 | Load32(address + 4);
        double value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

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

    constexpr uint32_t kProps = 144;
    constexpr uint32_t kPropSize = 196;
    constexpr uint32_t kHierarchies = 0x828C425C;  // lis -32116 + 16988
}

// distance_fade_get(r3 record) -> f1: 1.0 up to its definition's (+4) near
// (+12), 0.0 from its far (+16): the camera's (0x828C46DC: +4) distance to
// the record's point (+64), scaled.
H3_REPLACE_FLOAT(82230060, distance_fade_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t record = ctx.r3.u32, camera = Load32(0x828C46DC), definition = objects::RawTagAddress(Load32(record + 4));
    double x = Single(Real(camera + 4) - Real(record + 64)), y = Single(Real(camera + 8) - Real(record + 68));
    double z = Single(Real(camera + 12) - Real(record + 72));
    double distance = Single(std::sqrt(Single(y * y + Single(z * z + Single(x * x)))));
    distance = Single(distance * Real(0x82745CD8));  // lis -32140 + 23768
    double far = Real(definition + 16), near = Real(definition + 12);
    double fade = Single(Single(far - distance) / Single(far - near));
    if (!(fade > 0.0))
        return 0.0f;
    return fade < 1.0 ? float(fade) : 1.0f;
})

// machine_is_listed(r3 value) -> bool: one of the list (TLS 100: +58536,
// count +59560), for a session state 1 to 10 with a handler and a game of
// kind 5 in progress (TLS 128).
H3_REPLACE_INT(8226D710, machine_is_listed, {
    uint32_t session = objects::TlsSlot(ctx, 100), game = objects::TlsSlot(ctx, 128) + 16;
    int32_t state = int32_t(Load32(session + 81228));
    if (state < 1 || state > 10 || Load32(0x827C5F00 + uint32_t(state) * 4) == 0)
        return 0;
    if (Load32(game) != 2 || int16_t(uint16_t(Load32(game + 552))) != 5)
        return 0;
    for (int32_t i = 0; i < int32_t(Load32(session + 59560)); i++)
        if (Load32(session + 58536 + uint32_t(i) * 4) == ctx.r3.u32)
            return 1;
    return 0;
})

// render_pass_kind_get(r3 pass) -> 0 to 3 by its definition's (+16) flags
// (u8 +2: 0x20 in use), its byte +8 and sub_82087C20.
H3_REPLACE_INT(822AECB8, render_pass_kind_get, {
    uint32_t pass = ctx.r3.u32, flags = Load8(Load32(pass + 16) + 2);
    if ((flags & 0x20) == 0)
        return 0;
    if (Load8(pass + 8) == 0 && (flags & 2) == 0 && (flags & 8) != 0)
        return 2;
    if ((Call(ctx, base, sub_82087C20, pass) & 0xFF) != 0)
        return 1;
    return (flags & 6) != 0 ? 3u : 0u;
})

// pools_have_large_block() -> bool: either of two pools (0x82DEEA80, A84)
// has a free block over 8192 bytes (its list: +2608 + +2612, count +2616).
H3_REPLACE_INT(821035F0, pools_have_large_block, {
    for (uint32_t global : {0x82DEEA84u, 0x82DEEA80u})
    {
        uint32_t pool = Load32(global);
        if (pool == 0)
            continue;
        uint32_t entry = Load32(pool + 2612) + Load32(pool + 2608) - 4;
        for (int32_t i = 0; i < int32_t(Load32(pool + 2616)); i++)
            if (Load32(entry - uint32_t(i) * 8) > 8192)
                return 1;
    }
    return 0;
})

// any_element_in_bit_sets(r3 tables, r4 list index) -> bool: an element
// (u16 of +288's words) of the list is in one of the sets (32 bytes, +264,
// count +260: words +4, in use +28).
H3_REPLACE_INT(8221D5E0, any_element_in_bit_sets, {
    uint32_t tables = ctx.r3.u32, list = Element(Load32(tables + 292), ctx.r4.u32, 8);
    for (uint32_t i = 0; i < Load16(list + 4); i++)
    {
        uint32_t element = Load32(Load32(tables + 288) + (Load16(list + 2) + i) * 4) & 0xFFFF;
        for (int32_t set = 0; set < int32_t(Load32(tables + 260)); set++)
        {
            uint32_t record = Load32(tables + 264) + uint32_t(set) * 32;
            if (Load8(record + 28) != 0 && (Load32(Load32(record + 4) + (element >> 5) * 4) >> (element & 31) & 1) != 0)
                return 1;
        }
    }
    return 0;
})

// segment_is_near_center(r3, r4 2D points) -> bool: the point of the segment
// nearest the center is within it on both axes.
H3_REPLACE_INT(82230A88, segment_is_near_center, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kCenter = 0x82022DC0;  // lis -32254 + 11712
    double center = Real(kCenter);
    double ax = Single(Real(ctx.r3.u32) - center), ay = Single(Real(ctx.r3.u32 + 4) - center);
    double bx = Single(Real(ctx.r4.u32) - center), by = Single(Real(ctx.r4.u32 + 4) - center);
    double dx = Single(bx - ax), dy = Single(by - ay), t = 0.0;
    if (Single(dy * dy + Single(dx * dx)) > 0.0)
    {
        bool opposed = Single(dy * dx) < 0.0;
        t = opposed ? Single(Single(ay - ax) / Single(dy - dx)) : Single(Single(ay + ax) / Single(dy + dx));
        t = -t;
        if (t > 0.0 && !(t < 1.0))
            t = 1.0;
        if (!(t > 0.0))
            t = 0.0;
    }
    double rest = Single(1.0 - t);
    double x = std::fabs(Single(rest * ax + Single(t * bx))), y = std::fabs(Single(rest * ay + Single(t * by)));
    return (x > y ? x : y) < center ? 1u : 0u;
})

// visibility_element_passes(r3 state, r4 index) -> bool: an element (20
// bytes) with a list in the state's bit sets, or that passes
// sub_822AD068, or of kind 2 (u8 +3).
H3_REPLACE_INT(822ACAB0, visibility_element_passes, {
    uint32_t state = ctx.r3.u32, index = ctx.r4.u32, tables = Load32(state + 52);
    uint32_t element = Element(Load32(state), index, 20);
    if (Short(element + 4) > 0 && (Call(ctx, base, sub_8221D5E0, Load32(tables), index) & 0xFF) != 0)
        return 1;
    GuestFrame buffer(ctx, base, 48);
    uint32_t query = buffer.Address(0);
    h3::GuestRef<uint32_t>(query) = index;
    h3::GuestRef<uint32_t>(query + 4) = element;
    h3::GuestRef<uint32_t>(query + 8) = Load32(state + 48);
    h3::GuestRef<uint32_t>(query + 12) = tables;
    if ((Call(ctx, base, sub_822AD068, query) & 0xFF) != 0)
        return 1;
    return Load8(element + 3) == 2 ? 1u : 0u;
})

// actor_is_in_flight_animation(r3 actor) -> bool: its unit is in mode 42,
// with one of the actions 54 to 57 (+144) playing (flag 0x40 of u16 +128).
H3_REPLACE_INT(8254F958, actor_is_in_flight_animation, {
    uint32_t unit = Load32(TlsElement(ctx, tls::kActors, ctx.r3.u32, 2700) + 20);
    if (unit == kNone || (Call(ctx, base, sub_820A0538, unit, 42u) & 0xFF) == 0)
        return 0;
    uint32_t data = Data(ctx, unit), state = data + uint32_t(Short(data + 336));
    uint32_t action = Load32(state + 144);
    return (Load16(state + 128) & 0x40) != 0 && action >= 54 && action <= 57 ? 1u : 0u;
})

// atan(f1) -> f1: the C library's, of the constants at 0x82720998. |f1| (sp
// - 16) recorded.
H3_REPLACE_STORES_DOUBLE(8211A510, atan_double, {
    constexpr uint32_t kTable = 0x82720998;  // lis -32142 + 2456
    auto constant = [](uint32_t offset) { return LoadDouble(kTable + offset); };
    double value = ctx.f1.f64, x = std::fabs(value), result;
    if (std::isnan(value))
        return std::nullopt;
    uint64_t bits;
    std::memcpy(&bits, &x, sizeof(bits));
    stores.Store64(ctx.r1.u32 - 16, bits);
    double one = Real(kTable + 176);
    if (x > one && x > constant(48))
        result = constant(8);
    else
    {
        uint32_t part = 0;
        if (x > one)
        {
            part = 2;
            x = one / x;
        }
        if (x > constant(24))
        {
            part++;
            double root = constant(40);
            x = (root * x - one) / (root + x);
        }
        double square = x * x;
        double below = constant(112) + square, above = constant(80) * square + constant(72);
        below = below * square + constant(104);
        above = above * square + constant(64);
        below = below * square + constant(96);
        above = above * square + constant(56);
        below = below * square + constant(88);
        result = above * square * x / below + x;
        if (part > 1)
            result = -result;
        result = constant(128 + part * 8) + result;
    }
    if (bits == 0)
        return value;
    return value >= 0.0 ? result : -result;
})

// team_allows_either(r3 state, r4, r5 {.., +8 count, +12 record}, r6 team or
// NONE) -> bool: the state's mask (u16 +1056) has a bit of either record's
// (u16 +36), for a team it knows (five, 84 bytes, +20).
H3_REPLACE_INT(82135F00, team_allows_either, {
    uint32_t state = ctx.r3.u32, team = ctx.r6.u32;
    uint32_t first = Load32(ctx.r4.u32 + 8) != 0 ? Load32(ctx.r4.u32 + 12) : 0;
    uint32_t second = Load32(ctx.r5.u32 + 8) != 0 ? Load32(ctx.r5.u32 + 12) : 0;
    if (first == 0 && second == 0)
        return 0;
    if (team != kNone)
    {
        uint32_t i = 0;
        while (i < 5 && Load32(state + 20 + i * 84) != team)
            i++;
        if (i == 5)
            return 0;
    }
    uint32_t mask = (first != 0 ? Load16(first + 36) : 0u) | (second != 0 ? Load16(second + 36) : 0u);
    return (Load16(state + 1056) & mask) != 0 ? 1u : 0u;
})

// directions_are_within(r4, r5 vectors, r6 in 3D, f1 cosine) -> bool: their
// dot product is over it; else of their normalized x and y.
H3_REPLACE_INT(82568568, directions_are_within, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t a = ctx.r4.u32, b = ctx.r5.u32;
    double cosine = ctx.f1.f64;
    if ((ctx.r6.u32 & 0xFF) != 0)
        return Single(Real(a) * Real(b) + Single(Real(a + 8) * Real(b + 8) + Single(Real(a + 4) * Real(b + 4)))) > cosine
            ? 1u : 0u;
    GuestFrame buffer(ctx, base, 32);
    uint32_t flatB = buffer.Address(0), flatA = buffer.Address(8);
    for (uint32_t i = 0; i < 8; i += 4)
    {
        h3::GuestRef<uint32_t>(flatB + i) = Load32(b + i);
        h3::GuestRef<uint32_t>(flatA + i) = Load32(a + i);
    }
    for (uint32_t flat : {flatB, flatA})
    {
        Call(ctx, base, sub_820AE678, flat);
        if (!(ctx.f1.f64 > Real(kZero)))
            return 0;
    }
    return Single(Real(flatA) * Real(flatB) + Single(Real(flatB + 4) * Real(flatA + 4))) > cosine ? 1u : 0u;
})

// variant_allows_object(r3 tables, r4 object, r6 group, r7 entry) -> bool:
// the entry (136 bytes) has two limits {least s16 +68, list index s16 +70}
// and {+76, +78} on the object's list (8 bytes: s8 +1): below the first,
// and below the second where that is in the list.
H3_REPLACE_INT(8233A760, variant_allows_object, {
    uint32_t entry = Load32(Load32(ctx.r3.u32 + 200) + ctx.r6.u32 * 68 + 16) + ctx.r7.u32 * 136;
    GuestFrame buffer(ctx, base, 32);
    uint32_t list = buffer.Address(0), count = buffer.Address(4);
    Call(ctx, base, sub_8209F748, ctx.r4.u32, count, buffer.Address(12), buffer.Address(8), list);
    auto reached = [&](uint32_t limit) {
        int32_t index = Short(limit + 2);
        return index >= 0 && index < int32_t(Load32(count))
            && Byte(Load32(list) + uint32_t(index) * 8 + 1) >= Short(limit);
    };
    return reached(entry + 68) || reached(entry + 76) ? 0u : 1u;
})

// actor_find_prop_of(r3 actor, r4 object) -> the first of its prop refs
// (TLS 104, 60 bytes: next +36) in use (s8 +28) to the object (+16), or
// whose prop stands for the same target (+36, u8 +42), or NONE.
H3_REPLACE_INT(825537B8, actor_find_prop_of, {
    uint32_t actor = ctx.r3.u32, object = ctx.r4.u32;
    uint32_t target = Call(ctx, base, sub_82553738, object);
    uint32_t handle = Load32(TlsElement(ctx, tls::kActors, actor, 2700) + 100);
    for (uint32_t steps = 0; handle != kNone; steps++)
    {
        if (steps > 0x4000)
            return std::nullopt;
        uint32_t reference = TlsElement(ctx, 104, handle, 60);
        if (Byte(reference + 28) >= 1)
        {
            if (Load32(reference + 16) == object)
                return handle;
            uint32_t prop = TlsElement(ctx, kProps, Load32(reference + 12), kPropSize);
            if (Load8(prop + 42) != 0 && Load32(prop + 36) != kNone && Load32(prop + 36) == target)
                return handle;
        }
        handle = Load32(reference + 36);
    }
    return kNone;
})

// clump_find_prop_of(r3 clump, r4 object) -> the first of its props (next
// +28) of the object (+8), or for a creature-like one (kind 11) of the same
// swarm (+36, u8 +42), or NONE.
H3_REPLACE_INT(820FB958, clump_find_prop_of, {
    uint32_t object = ctx.r4.u32, header = Header(ctx, object), swarm = kNone;
    uint32_t handle = Load32(TlsElement(ctx, 160, ctx.r3.u32, 264) + 28);
    bool swarming = (objects::ShiftBit(Load8(header + 3)) & 0x800) != 0;
    if (swarming)
    {
        uint32_t data = Load32(header + 12);
        if (Load32(data + 368) == 0)
            swarm = Load32(data + uint32_t(Short(data + 374)) + 4);
    }
    for (uint32_t steps = 0; handle != kNone; steps++)
    {
        if (steps > 0x4000)
            return std::nullopt;
        uint32_t prop = TlsElement(ctx, kProps, handle, kPropSize);
        if ((Load8(prop + 42) != 0 && swarming && Load32(prop + 36) == swarm) || Load32(prop + 8) == object)
            return handle;
        handle = Load32(prop + 28);
    }
    return kNone;
})

// cinematic_object_get(r3 index) -> the object of an entry (116 bytes, +64,
// count +60) of the scene playing (TLS 156): by its name (flag 1 of +72)
// from the scenario's (TLS 560), or sub_82240B88's; or NONE.
H3_REPLACE_INT(82240C08, cinematic_object_get, {
    uint32_t tag = Load32(objects::TlsSlot(ctx, 156) + 4);
    int32_t index = ctx.r3.s32;
    if (tag == kNone)
        return kNone;
    uint32_t scene = objects::RawTagAddress(tag);
    if (index < 0 || index >= int32_t(Load32(scene + 60)))
        return kNone;
    uint32_t entry = Load32(scene + 64) + uint32_t(index) * 116;
    if ((Load32(entry + 72) & 1) == 0)
        return Call(ctx, base, sub_82240B88, entry);
    int32_t name = int16_t(uint16_t(Call(ctx, base, sub_82198EF8, Load32(kScenario), entry)));
    return name >= 0 && name < 2048 ? Load32(objects::TlsSlot(ctx, 560) + uint32_t(name) * 4) : kNone;
})

// biped_is_in_flying_animation(r3 biped) -> bool: the animation its state's
// mode (+116) asks for is there and sub_820DF848 agrees, with flag 0x200
// of the u16 that s16 +1018 places.
H3_REPLACE_INT(82361B98, biped_is_in_flying_animation, {
    uint32_t data = Data(ctx, ctx.r3.u32), state = data + uint32_t(Short(data + 336)), mode = Load32(state + 116);
    if (mode > 2)
        return std::nullopt;  // the original reads address 28 then
    uint32_t offset = Load32(0x8279D458 + mode * 300 + 28) + (Load32(0x8273DDF8) + 88) * 2;
    uint32_t channel = state + offset;
    if (Load8(channel + 17) == 0 || Load32(channel) == kNone || Load16(channel + 10) >= 0x8000)
        return 0;
    if ((Call(ctx, base, sub_820DF848, channel) & 0xFF) == 0)
        return 0;
    return Load16(data + uint32_t(Short(data + 1018))) >> 9 & 1;
})

// contact_bodies_are_special(r3, r4 collidables) -> bool: both of rigid
// bodies (u8 +24 == 1, s8 +16 back to them), the second of motion 6 or 7
// (u8 +168): flag 4 of the first's entry (72 bytes: u8 +68).
H3_REPLACE_INT(82262790, contact_bodies_are_special, {
    auto body = [](uint32_t collidable) {
        return Load8(collidable + 24) == 1 ? collidable + uint32_t(Byte(collidable + 16)) : 0u;
    };
    uint32_t first = body(ctx.r3.u32), second = body(ctx.r4.u32);
    if (first == 0 || second == 0 || (Load8(second + 168) != 7 && Load8(second + 168) != 6))
        return 0;
    uint32_t hierarchy = Call(ctx, base, sub_820FE330, first);
    if (hierarchy == kNone)
        return 0;
    uint32_t index = Call(ctx, base, sub_82104E40, first);
    uint32_t element = Element(Load32(kHierarchies), hierarchy, 144);
    return Load8(Load32(element + 32) + index * 72 + 68) >> 2 & 1;
})

// cache_entry_is_before(r3 cache, r5, r6 entries {+4 time, +12 size}) ->
// bool, by the cache's way (+52): 0 older, then smaller; 1 older by over
// 150 (ages up to 300), then smaller; else the larger age per size.
H3_REPLACE_INT(82286888, cache_entry_is_before, {
    uint32_t cache = ctx.r3.u32, a = ctx.r5.u32, b = ctx.r6.u32, way = Load32(cache + 52);
    bool smaller = int32_t(Load32(a + 12)) < int32_t(Load32(b + 12));
    if (way == 0)
    {
        uint32_t timeA = Load32(a + 4), timeB = Load32(b + 4);
        return timeA < timeB || (timeA == timeB && smaller) ? 1u : 0u;
    }
    uint32_t now = Load32(cache + 68), ageA = now - Load32(a + 4), ageB = now - Load32(b + 4);
    if (way != 1)
        return int32_t(Load32(b + 12) * ageA) > int32_t(Load32(a + 12) * ageB) ? 1u : 0u;
    ageA = ageA < 300 ? ageA : 300;
    ageB = ageB < 300 ? ageB : 300;
    if (ageA + 150 < ageB)
        return 0;
    return ageA > ageB + 150 || smaller ? 1u : 0u;
})

// vehicle_find_engaged_slot(r3 vehicle, r4 bit) -> the last of its four (28
// bytes, at s16 +354) for the bit (s16 +24) that is in use (+0, +8, u8 +26)
// and not of kind 0 (+0), or 0.
H3_REPLACE_INT(823558D0, vehicle_find_engaged_slot, {
    uint32_t data = Data(ctx, ctx.r3.u32), slots = data + uint32_t(Short(data + 354)), result = 0;
    uint32_t bit = objects::ShiftBit(ctx.r4.u32);
    for (uint32_t i = 0; i < 4; i++)
    {
        uint32_t slot = slots + i * 28;
        if ((Load16(slot + 24) & bit) == 0)
            continue;
        uint32_t kind = Load32(slot);
        bool used = kind != kNone && Load32(slot + 8) != kNone && Load8(slot + 26) != 0;
        if (used && kind != 0)
            result = slot;
    }
    return result;
})

// device_has_moving_body(r3 object) -> bool: for kind 10 (u8 +154) with a
// hierarchy (+160) and +208: flag 0x80 of it, or one of its bodies (72
// bytes, +32, count +36: +64) of motion 6 or 7.
H3_REPLACE_INT(820DF6E0, device_has_moving_body, {
    uint32_t data = Data(ctx, ctx.r3.u32), hierarchy = Load32(data + 160);
    if (Load32(data + 208) == kNone || hierarchy == kNone || Load8(data + 154) != 10)
        return 0;
    uint32_t element = Element(Load32(kHierarchies), hierarchy, 144);
    if ((Load32(element + 4) & 0x80) != 0)
        return 1;
    for (int32_t i = 0; i < int32_t(Load32(element + 36)); i++)
    {
        uint32_t motion = Load8(Load32(Load32(element + 32) + uint32_t(i) * 72 + 64) + 168);
        if (motion == 6 || motion == 7)
            return 1;
    }
    return 0;
})

// sound_format_is_valid(r3 six s16) -> bool: each in its range.
H3_REPLACE_INT(821F2C60, sound_format_is_valid, {
    uint32_t values = ctx.r3.u32, second = Load16(values + 2);
    int32_t first = Short(values), third = Short(values + 4), fourth = Short(values + 6);
    int32_t fifth = Short(values + 8), sixth = Short(values + 10);
    return std::abs(first) <= 256 && second >= 1 && second <= 8192 && third >= 1 && third <= 256 && fourth >= 1
            && fourth <= 64 && std::abs(fifth) < 256 && std::abs(sixth) < 64
        ? 1u : 0u;
})
