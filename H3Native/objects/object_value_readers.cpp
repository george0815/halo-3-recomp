// Values of objects and directions (docs/ROADMAP.md 6.3 readers; addresses
// 820C-820D): hidden parents, clusters in sight, a seat's animations, zoom
// and camouflage parts, signed angles. Decompiled with H3_REPLACE_INT /
// _FLOAT (replace.h). Callees are called (guest_call.h), their outputs in a
// GuestFrame. Names are guesses ("name unconfirmed").

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_8209B148);  // arc cosine
PPC_EXTERN_FUNC(sub_820A00B0);  // vector3d_angle_between
PPC_EXTERN_FUNC(sub_820C0CC8);
PPC_EXTERN_FUNC(sub_820E84A8);  // object_animation_find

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
}

// physics_state_is_idle(r3 object) -> bool: sub_820C0CC8 for its physics
// (s16 +336) gives 0.
H3_REPLACE_INT(820C0C60, physics_state_is_idle, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    GuestFrame buffer(ctx, base, 16);
    Call(ctx, base, sub_820C0CC8, buffer.Address(0), data + uint32_t(Short(data + 336)), 3u, 1u);
    return Load16(buffer.Address(0)) == 0 ? 1u : 0u;
})

// cluster_is_visible(r3 {s8 bsp, u8 cluster}) -> its bit in the game
// globals' (TLS 128) set at +64568.
H3_REPLACE_INT(820C1510, cluster_is_visible, {
    int32_t bsp = Byte(ctx.r3.u32);
    uint32_t cluster = Load8(ctx.r3.u32 + 1);
    if (bsp == -1)
        return 0;
    uint32_t word = uint32_t(bsp * 8) + (cluster >> 5) + 16142;
    return Load32(objects::TlsSlot(ctx, 128) + word * 4) >> (cluster & 31) & 1u;
})

// animation_channel_is_first(r3 channel) -> bool: active (+8, byte +26) and
// its tag (+0) 0.
H3_REPLACE_INT(820C1638, animation_channel_is_first, {
    uint32_t channel = ctx.r3.u32;
    return Load32(channel) == 0 && Load32(channel + 8) != kNone && Load8(channel + 26) != 0 ? 1u : 0u;
})

// object_or_parent_is_hidden(r3 object) -> bool: it or one it is attached
// to has header flag 0x10 (+2) or flag 1 (+4).
H3_REPLACE_INT(820C7F60, object_or_parent_is_hidden, {
    uint32_t object = ctx.r3.u32;
    if (object == kNone)
        return std::nullopt;
    for (uint32_t steps = 0; object != kNone; steps++)
    {
        uint32_t data = Data(ctx, object);
        if (steps > 256)
            return std::nullopt;
        if ((Load8(Header(ctx, object) + 2) & 0x10) != 0 || (Load32(data + 4) & 1) != 0)
            return 1;
        object = Load32(data + 16);
    }
    return 0;
})

// arc_cosine_clamped(f1) -> the arc cosine of it held in [-1, 1].
H3_REPLACE_FLOAT(820D1468, arc_cosine_clamped, {
    double value = ctx.f1.f64;
    ctx.f1.f64 = !(value > -1.0) ? -1.0 : value < 1.0 ? value : 1.0;
    Call(ctx, base, sub_8209B148, ctx.r3.u32);
    return float(ctx.f1.f64);
})

// vector3d_signed_angle(r3 from, r4 to, r5 up) -> the angle, negative when
// they turn the other way round the up.
H3_REPLACE_FLOAT(820D8608, vector3d_signed_angle, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, up = ctx.r5.u32;
    Call(ctx, base, sub_820A00B0, a, b);
    double angle = ctx.f1.f64;
    double x = Single(Real(b + 8) * Real(a + 4) - Single(Real(b + 4) * Real(a + 8)));
    double y = Single(Real(b) * Real(a + 8) - Single(Real(a) * Real(b + 8)));
    double z = Single(Real(a) * Real(b + 4) - Single(Real(b) * Real(a + 4)));
    double side = Single(Real(up) * x + Single(Real(up + 8) * z + Single(Real(up + 4) * y)));
    return float(side < 0.0 ? -angle : angle);
})

// unit_weapon_ready_part(r3 unit, r4 weapon) -> f1: how far its current
// weapon (by byte +581) or another (+580) is ready, 0.0 to 1.0: the ticks'
// seconds x a rate; 1.0 without one. The ticks (sp - 16) recorded.
H3_REPLACE_STORES_FLOAT(820D83C0, unit_weapon_ready_part, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t unit = ctx.r3.u32, weapon = ctx.r4.u32;
    if (unit == kNone || weapon == kNone)
        return 1.0f;
    uint32_t data = Data(ctx, unit);
    int32_t slot = Byte(data + 602);
    uint32_t current = slot == -1 ? kNone : Load32(data + uint32_t(slot + 152) * 4);
    uint32_t ticks = Load8(data + (current == weapon ? 581 : 580));
    if (ticks == 0)
        return 0.0f;
    stores.Store64(ctx.r1.u32 - 16, ticks);
    double part = Single(Real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8) * double(ticks));
    part = Single(part * Real(0x82000A0C));  // lis -32256 + 2572
    return float(!(part > 0.0) ? 0.0 : part < 1.0 ? part : 1.0);
})

// seat_has_boarding_animation(r3 unit, r4 vehicle, r5 s16 seat) -> bool: one
// of five animations for the seat's (228 bytes) mode (+4).
H3_REPLACE_INT(820D9308, seat_has_boarding_animation, {
    constexpr uint32_t kNames = 0x8273D504;  // lis -32140 - 11004
    uint32_t seats = Load32(objects::RawTagAddress(Load32(Data(ctx, ctx.r4.u32))) + 676);
    uint32_t mode = Load32(seats + uint32_t(int32_t(int16_t(uint16_t(ctx.r5.u32))) * 228) + 4);
    uint32_t data = Data(ctx, ctx.r3.u32), animations = data + uint32_t(Short(data + 336));
    GuestFrame buffer(ctx, base, 144);
    uint32_t handle = buffer.Address(16);
    for (uint32_t i = 0; i < 5; i++)
    {
        h3::GuestRef<uint32_t>(handle) = kNone;
        h3::GuestRef<uint32_t>(buffer.Address(4)) = handle;  // the stack argument
        Call(ctx, base, sub_820E84A8, animations, mode, 226u, 226u, Load32(kNames + i * 4), 0u, buffer.Address(48),
            buffer.Address(32));
        if (Short(handle + 2) >= 0)
            return 1;
    }
    return 0;
})

// weapon_overcharge_part(r3 weapon) -> f1: its charge (+992) as a part of
// the definition's +724 (1.0 from there on), or past a release at +996 of
// +732.
H3_REPLACE_FLOAT(820DA2E8, weapon_overcharge_part, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t data = Data(ctx, ctx.r3.u32), definition = objects::RawTagAddress(Load32(data));
    double charge = Real(data + 992), released = Real(data + 996);
    if (!(charge > 0.0))
        return 0.0f;
    if (released == 0.0)
        return charge < Real(definition + 724) ? float(Single(charge / Real(definition + 724))) : 1.0f;
    return charge > released ? float(Single(Single(charge - released) / Real(definition + 732))) : 0.0f;
})
