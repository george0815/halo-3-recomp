// Questions about effects, particles, sounds, teams and their tables,
// falloffs and comparisons for sorts (docs/ROADMAP.md 6.3 readers;
// addresses 8222-822A). Decompiled with H3_REPLACE_INT / _FLOAT
// (replace.h); those that leave an argument on the stack as
// H3_REPLACE_STORES. Callees are called (guest_call.h), their outputs in a
// GuestFrame. Names are guesses ("name unconfirmed").

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

PPC_EXTERN_FUNC(sub_82098C90);  // pow
PPC_EXTERN_FUNC(sub_8209B148);  // arc cosine
PPC_EXTERN_FUNC(sub_820E84A8);  // object_animation_find
PPC_EXTERN_FUNC(sub_820F5268);
PPC_EXTERN_FUNC(sub_821031D8);  // a unit iterator's next
PPC_EXTERN_FUNC(sub_82153458);
PPC_EXTERN_FUNC(sub_821E15F0);
PPC_EXTERN_FUNC(sub_8234ACB0);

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

    bool BitAt(uint32_t bits, uint32_t index) { return (Load32(bits + (index >> 5) * 4) >> (index & 31) & 1) != 0; }
    // A handle's element in a TLS slot's array, 0 when it isn't there.
    uint32_t Datum(const PPCContext& ctx, uint32_t slot, uint32_t handle)
    {
        return h3::native::cseries::DatumTryAndGet(objects::TlsSlot(ctx, slot), handle);
    }
    // Held in [0, 1] as the originals do it (0.0 for a NaN).
    double Part(double value) { return !(value > 0.0) ? 0.0 : value < 1.0 ? value : 1.0; }
    // pow as a single. Its original stores in its caller's frame.
    double Power(PPCContext& ctx, uint8_t* base, double value, double exponent)
    {
        GuestFrame buffer(ctx, base, 32);
        ctx.f1.f64 = value;
        ctx.f2.f64 = exponent;
        Call(ctx, base, sub_82098C90, ctx.r3.u32);
        return Single(ctx.f1.f64);
    }
    // A particle system's (+8, TLS 436, 80 bytes) buffers: one of two pairs
    // by its flag 1 (+12): vertices and states.
    uint32_t ParticleBuffers(const PPCContext& ctx, bool states)
    {
        uint32_t system = Load32(objects::TlsSlot(ctx, 436) + 68) + (Load32(ctx.r3.u32 + 8) & 0xFFFF) * 80;
        return (Load32(system + 12) & 1 ? 0x827830C0 : 0x827830F0) + (states ? 24 : 0);  // lis -32136 + 12480 ..
    }
    // A row's (handle at + row of the record) place in one of them, in its
    // units.
    uint32_t ParticleOffset(const PPCContext& ctx, bool states, uint32_t row)
    {
        uint32_t buffers = Load32(ParticleBuffers(ctx, states) + 16), index = Load32(ctx.r3.u32 + row) & 0xFFFF;
        uint32_t place = Load32(Load32(Load32(buffers + 112) + 68) + index * 24 + 8), shift = Load32(buffers + 60) & 63;
        return shift < 32 ? place << shift : 0;
    }
    bool DrivenMachine(const PPCContext& ctx, uint32_t object)  // 82274E20
    {
        if (object == kNone)
            return false;
        uint32_t data = Data(ctx, object);
        return (objects::ShiftBit(uint32_t(Byte(data + 154))) & 0xC) != 0 && Load8(data + 353) != 0;
    }
}

// voice_ranks_higher(r3, r4 voices, r5 mixer) -> bool: by s8 +3378 of their
// 26 bytes, then by u8 +3379 (822B1180's twin).
H3_REPLACE_INT(82222E18, voice_ranks_higher, {
    uint32_t a = ctx.r5.u32 + ctx.r3.u32 * 26 + 3378, b = ctx.r5.u32 + ctx.r4.u32 * 26 + 3378;
    return Byte(a) != Byte(b) ? (Byte(a) > Byte(b) ? 1u : 0u) : (Load8(a + 1) > Load8(b + 1) ? 1u : 0u);
})

// player_get_team(r3 player) -> in the campaign its unit's (+40) team
// (+376), in multiplayer its own (+312), else NONE.
H3_REPLACE_INT(82223240, player_get_team, {
    uint32_t player = Datum(ctx, 96, ctx.r3.u32), mode = Load32(objects::TlsSlot(ctx, 128) + 16);
    if (player == 0)
        return kNone;
    if (mode == 1)
        return Load32(player + 40) != kNone ? Load32(Data(ctx, Load32(player + 40)) + 376) : kNone;
    return mode == 2 ? Load32(player + 312) : kNone;
})

// teams_are_allied_now(r3, r4 teams) -> bool, in the campaign: their bit in
// TLS 276's +324, not in +356 (16 x 16 each).
H3_REPLACE_INT(822232F0, teams_are_allied_now, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    if (a == kNone || b == kNone || a == b || Load32(objects::TlsSlot(ctx, 128) + 16) != 1 || a > 15 || b > 15)
        return 0;
    uint32_t teams = objects::TlsSlot(ctx, 276);
    return BitAt(teams + 324, a * 16 + b) && !BitAt(teams + 356, a * 16 + b) ? 1u : 0u;
})

// user_both_bits_set(r3 user, r4 bit) -> bool: in both sets (+444, +452)
// of its 532 bytes (TLS 212).
H3_REPLACE_INT(82224338, user_both_bits_set, {
    if (ctx.r3.u32 == kNone)
        return 0;
    uint32_t sets = objects::TlsSlot(ctx, 212) + ctx.r3.u32 * 532 + 444 + uint32_t((ctx.r4.s32 >> 5) * 4);
    return Load32(sets) >> (ctx.r4.u32 & 31) & Load32(sets + 8) >> (ctx.r4.u32 & 31) & 1u;
})

// particle_vertex_buffer_get(r3 row) / particle_state_buffer_get(r3) -> the
// system's buffers' addresses; their rows' places / 32 and / 2.
H3_REPLACE_INT(8222D3A0, particle_vertex_buffer_get, { return ParticleBuffers(ctx, false); })
H3_REPLACE_INT(8222D3F0, particle_state_buffer_get, { return ParticleBuffers(ctx, true); })
H3_REPLACE_INT(82230558, particle_vertex_offset_get, { return ParticleOffset(ctx, false, 16) >> 5; })
H3_REPLACE_INT(822305E0, particle_state_offset_get, { return ParticleOffset(ctx, true, 20) >> 1; })

// fade_part_get(r3 fade) -> f1: (+36 - +32) / +40, held in [0, 1].
H3_REPLACE_FLOAT(8222D440, fade_part_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t fade = ctx.r3.u32;
    return float(Part(Single(Single(1.0 / Real(fade + 40)) * Single(Real(fade + 36) - Real(fade + 32)))));
})

// emitters_compare(r3, r4 s16 indices, r5 entries of 36 bytes) -> whether
// the first comes before: higher u32 +0, then real +4, then +8.
H3_REPLACE_INT(822319C8, emitters_compare, {
    uint32_t a = ctx.r5.u32 + uint32_t(int32_t(int16_t(uint16_t(ctx.r3.u32))) * 36);
    uint32_t b = ctx.r5.u32 + uint32_t(int32_t(int16_t(uint16_t(ctx.r4.u32))) * 36);
    if (Load32(a) != Load32(b))
        return Load32(a) > Load32(b) ? 1u : 0u;
    if (Real(a + 4) > Real(b + 4))
        return 1;
    return !(Real(a + 4) < Real(b + 4)) && Real(a + 8) > Real(b + 8) ? 1u : 0u;
})

// Elements by handle: TLS 520's, and whether an effect (TLS 136) is there.
H3_REPLACE_INT(82232C40, contrail_try_and_get, { return Datum(ctx, 520, ctx.r3.u32); })
H3_REPLACE_INT(8223B178, effect_exists, { return Datum(ctx, 136, ctx.r3.u32) != 0 ? 1u : 0u; })

// effect_is_persistent(r3 effect data) -> flags 1 or 0x200 (+4).
H3_REPLACE_INT(82232D30, effect_is_persistent, { return (Load32(ctx.r3.u32 + 4) & 0x201) != 0 ? 1u : 0u; })

// effect_location_next(r4 location, r5 s16 which) -> from it on (+8; TLS
// 236, 64 bytes) the first of that kind: 1 first person (u16 +2's upper
// bit), 3 any, else third person.
H3_REPLACE_INT(8223AEB0, effect_location_next, {
    uint32_t location = ctx.r4.u32;
    int32_t which = int16_t(uint16_t(ctx.r5.u32));
    for (uint32_t steps = 0; location != kNone; steps++)
    {
        uint32_t element = Load32(objects::TlsSlot(ctx, 236) + 68) + ((location << 6) & 0x003FFFC0), node = Load16(element + 2);
        bool first = node != 0xFFFF && (node & 0x8000) != 0;
        if (steps > 0x1000)
            return std::nullopt;
        if (which == 3 || first == (which == 1))
            break;
        location = Load32(element + 8);
    }
    return location;
})

// falloff_get(f1 from, f2 least, f3 exponent, f4 to) -> f1: ((to - from) /
// (to - least)) ^ the exponent, held in [0, 1]; 1.0 without a range.
H3_REPLACE_FLOAT(8223D168, falloff_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    double from = ctx.f1.f64, least = ctx.f2.f64, exponent = ctx.f3.f64, to = ctx.f4.f64;
    if (!(to > least))
        return 1.0f;
    return float(Power(ctx, base, Part(Single(Single(to - from) / Single(to - least))), exponent));
})

// cutscene_title_find(r3 name) -> the value (+32) of the entry (40 bytes,
// TLS 156 from +20, count +16) of that name, or NONE.
H3_REPLACE_INT(82240B88, cutscene_title_find, {
    uint32_t table = objects::TlsSlot(ctx, 156);
    for (int32_t i = 0; i < int32_t(Load32(table + 16)); i++)
    {
        uint32_t entry = table + 20 + uint32_t(i) * 40, at = 0;
        while (Load8(ctx.r3.u32 + at) == Load8(entry + at) && Load8(entry + at) != 0 && at < 256)
            at++;
        if (Load8(ctx.r3.u32 + at) == Load8(entry + at) && Load32(entry + 32) != kNone)
            return Load32(entry + 32);
    }
    return kNone;
})

// cinematic_object_is_shown(r3 id) -> bool: an element of TLS 580 with it
// (+4) and without flag 1 (u16 +10).
H3_REPLACE_INT(82241E68, cinematic_object_is_shown, {
    uint32_t array = objects::TlsSlot(ctx, 580), handle = kNone;
    while ((handle = h3::native::cseries::DataNextHandle(array, handle)) != kNone)
    {
        uint32_t element = Load32(array + 68) + (handle & 0xFFFF) * Load32(array + 36);
        if (Load32(element + 4) == ctx.r3.u32 && (Load16(element + 10) & 1) == 0)
            return 1;
    }
    return 0;
})

// unit_has_player(r3 unit) -> bool: it or one of its riders is a player's
// (+380).
H3_REPLACE_INT(82242650, unit_has_player, {
    uint32_t unit = ctx.r3.u32;
    if ((objects::ShiftBit(Load8(Header(ctx, unit) + 3)) & 4099) == 0)
        return 0;
    if (Load32(Data(ctx, unit) + 380) != kNone)
        return 1;
    GuestFrame buffer(ctx, base, 32);
    uint32_t iterator = buffer.Address(0);
    h3::GuestRef<uint32_t>(iterator) = unit;
    h3::GuestRef<uint32_t>(iterator + 4) = kNone;
    h3::GuestRef<uint16_t>(iterator + 8) = 0xFFFF;
    h3::GuestRef<uint32_t>(iterator + 12) = Load32(Data(ctx, unit) + 12);
    for (uint32_t steps = 0; uint32_t rider = Call(ctx, base, sub_821031D8, iterator); steps++)
    {
        if (steps > 256)
            return std::nullopt;
        if (Load32(rider + 380) != kNone)
            return 1;
    }
    return 0;
})

// object_get_looping_sound(r3 object) -> the element of TLS 416 for it
// (+60) when it has any (flag 0x4000 of +172), else NONE.
H3_REPLACE_INT(82242710, object_get_looping_sound, {
    if ((Load32(Data(ctx, ctx.r3.u32) + 172) & 0x4000) == 0)
        return kNone;
    uint32_t array = objects::TlsSlot(ctx, 416), handle = kNone;
    while ((handle = h3::native::cseries::DataNextHandle(array, handle)) != kNone)
        if (Load32(Load32(array + 68) + (handle & 0xFFFF) * Load32(array + 36) + 60) == ctx.r3.u32)
            break;
    return handle;
})

// arc_cosine_safe(f1) -> the arc cosine; 0.0 from 1.0 up, pi from -1.0
// down.
H3_REPLACE_FLOAT(82242978, arc_cosine_safe, {
    double value = ctx.f1.f64;
    if (!(ppc::Abs(value) < 1.0))
        return value > 0.0 ? 0.0f : objects::LoadFloat(0x82024F00);
    Call(ctx, base, sub_8209B148, ctx.r3.u32);
    return float(ctx.f1.f64);
})

// Comparisons for sorts: TLS 260's elements (180 bytes) by +8, the larger
// first; reals by index, the larger first; reals, the smaller first.
H3_REPLACE_INT(82249090, light_compare, {
    uint32_t lights = Load32(objects::TlsSlot(ctx, 260) + 68);
    return Real(lights + (ctx.r3.u32 & 0xFFFF) * 180 + 8) > Real(lights + (ctx.r4.u32 & 0xFFFF) * 180 + 8) ? 1u : 0u;
})
H3_REPLACE_INT(8228E050, reals_compare_at,
    { return Real(ctx.r5.u32 + ctx.r3.u32 * 4) > Real(ctx.r5.u32 + ctx.r4.u32 * 4) ? 1u : 0u; })
H3_REPLACE_INT(8228AEA8, reals_compare, {
    double a = Real(ctx.r3.u32), b = Real(ctx.r4.u32);
    return a > b ? 1u : a < b ? kNone : 0u;
})

// high_short_to_real(r3) -> the bits of its upper half as a real; and
// real_to_high_short(r3 bits) -> the real as a short in the upper half.
// Their home (sp + 20) and sp - 16 recorded.
H3_REPLACE_STORES(8224DEB0, high_short_to_real, {
    uint32_t bits = objects::SingleBits(double(ctx.r3.s32 >> 16));
    stores.Store32(ctx.r1.u32 + 20, ctx.r3.u32);
    stores.Store32(ctx.r1.u32 - 16, bits);
    stores.Store32(ctx.r1.u32 - 12, uint32_t(ctx.r3.s32 >> 16));
    return bits;
})
H3_REPLACE_STORES(8224DF28, real_to_high_short, {
    float value;
    uint32_t bits = ctx.r3.u32;
    std::memcpy(&value, &bits, sizeof(value));
    uint32_t result = uint32_t(objects::TruncateToInt32(double(value))) << 16;
    stores.Store32(ctx.r1.u32 + 20, bits);
    stores.Store32(ctx.r1.u32 - 16, result);
    return result;
})

// track_last_marked_key(r3 track) -> one past the last of its keys (12
// bytes, +64, count +60) without flag 0x10 (byte +10); 0 for none.
H3_REPLACE_INT(8225EF50, track_last_marked_key, {
    uint32_t track = ctx.r3.u32;
    int32_t count = int32_t(Load32(track + 60));
    while (count > 0 && (Load8(Load32(track + 64) + uint32_t(count - 1) * 12 + 10) & 0x10) != 0)
        count--;
    return uint32_t(count);
})

// biped_is_crouched(r3 object) -> bool: of type 0 in mode 4 or 5 (byte
// +1218).
H3_REPLACE_INT(82261FA0, biped_is_crouched, {
    if (Load8(Header(ctx, ctx.r3.u32) + 3) != 0)
        return 0;
    uint32_t mode = Load8(Data(ctx, ctx.r3.u32) + 1218);
    return mode == 4 || mode == 5 ? 1u : 0u;
})

// machine_is_driven(r3 object) / weapon_lies_free(r3 object) -> bool: kinds
// 2 and 3 with byte +353; type 2, neither held (sub_8234ACB0) nor that.
H3_REPLACE_INT(82274E20, machine_is_driven, { return DrivenMachine(ctx, ctx.r3.u32) ? 1u : 0u; })
H3_REPLACE_INT(82275580, weapon_lies_free, {
    uint32_t object = ctx.r3.u32;
    if (Load8(Header(ctx, object) + 3) != 2 || (Call(ctx, base, sub_8234ACB0, object) & 0xFF) != 0)
        return 0;
    return DrivenMachine(ctx, object) ? 0u : 1u;
})

// engine_has_teams() -> sub_820F5268 and flag 8 of the engine's globals.
H3_REPLACE_INT(82277EE8, engine_has_teams, {
    return (Call(ctx, base, sub_820F5268, ctx.r3.u32) & 0xFF) != 0 && (Load32(objects::TlsSlot(ctx, 100)) & 8) != 0 ? 1u : 0u;
})

// animation_state_part_get(r3 state) -> f1: +28 while it plays, else 0.0.
H3_REPLACE_FLOAT(8228EF18, animation_state_part_get, {
    uint32_t state = ctx.r3.u32;
    bool plays = Load8(state + 17) != 0 && Load32(state) != kNone && Load16(state + 10) < 0x8000;
    return plays ? objects::LoadFloat(state + 28) : 0.0f;
})

// object_has_animation(r3 object, r4 mode, r7 name) -> bool:
// object_animation_find for it finds one.
H3_REPLACE_INT(8228EFF0, object_has_animation, {
    GuestFrame buffer(ctx, base, 80);
    uint32_t handle = buffer.Address(16);
    h3::GuestRef<uint32_t>(handle) = kNone;
    h3::GuestRef<uint32_t>(buffer.Address(4)) = handle;  // the stack argument
    Call(ctx, base, sub_820E84A8, ctx.r3.u32, ctx.r4.u32, 226u, 226u, ctx.r7.u32, 0u, buffer.Address(48), buffer.Address(32));
    return Short(handle + 2) >= 0 ? 1u : 0u;
})

// scripted_field_of_view_get() -> f1: the usual one, or (byte +5 of TLS
// 184) the scripted camera's (TLS 140): from +12 to +16 in +8 of time (+4).
H3_REPLACE_FLOAT(82292E38, scripted_field_of_view_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t cinematic = objects::TlsSlot(ctx, 184), camera = objects::TlsSlot(ctx, 140);
    float usual = objects::LoadFloat(0x82761454);  // lis -32138 + 5204
    if (cinematic == 0 || Load8(cinematic + 5) == 0)
        return usual;
    double to = Real(camera + 16), time = Real(camera + 4), length = Real(camera + 8), from = Real(camera + 12);
    if (to == 0.0)
        return usual;
    if (!(time < length))
        return float(to);
    return float(Single(Single(to - from) * Part(Single(time / length)) + from));
})

// Two checks by others: 2 when sub_82153458 gives NONE; whether +336 is 0
// unless sub_821E15F0 says otherwise.
H3_REPLACE_INT(822930A8, device_state_unless_lost, { return Call(ctx, base, sub_82153458, ctx.r3.u32) == kNone ? 2u : 0u; })
H3_REPLACE_INT(822940F0, director_is_idle, {
    uint32_t director = ctx.r3.u32;
    return (Call(ctx, base, sub_821E15F0, 0u) & 0xFF) == 0 && Load32(director + 336) == 0 ? 1u : 0u;
})

// tone_curve_get(r3 curve, f1 value) -> f1: a cubic of (value - +16) / +20
// to the power +24 (odd below 0); power_range_get(r3 range, f1) -> from +0
// to +4 by the value to the power +8.
H3_REPLACE_FLOAT(822A6A28, tone_curve_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t curve = ctx.r3.u32;
    double x = Single(Single(ctx.f1.f64 - Real(curve + 16)) / Real(curve + 20)), exponent = Real(curve + 24);
    double y = x < 0.0 ? -Power(ctx, base, -x, exponent) : Power(ctx, base, x, exponent);
    double square = Single(y * y), sum = Single(Real(curve + 4) * square + Single(Real(curve + 8) * y));
    return float(Single(Single(Real(curve) * Single(square * y) + sum) + Real(curve + 12)));
})
H3_REPLACE_FLOAT(822A6AB8, power_range_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t range = ctx.r3.u32;
    double value = ctx.f1.f64, exponent = Real(range + 8), small = Real(0x8202490C);
    if (ppc::Abs(exponent) < small || (exponent < 0.0 && ppc::Abs(value) < small))
        return 1.0f;
    double part = Power(ctx, base, value, exponent);
    return float(Single(Single(Real(range + 4) - Real(range)) * part + Real(range)));
})

// function_list_end_get(r3 {count, functions}) -> the address after its
// functions: 16, 24 or 36 bytes each by their type (byte +0: 4, 7, other).
H3_REPLACE_INT(822A6C18, function_list_end_get, {
    uint32_t at = ctx.r3.u32 + 4;
    int32_t count = int32_t(Load32(ctx.r3.u32));
    if (count > 255)
        return std::nullopt;
    for (int32_t i = 0; i < count; i++)
        at += Load8(at) == 4 ? 16 : Load8(at) == 7 ? 24 : 36;
    return at;
})
