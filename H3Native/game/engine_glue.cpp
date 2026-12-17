// Small glue functions of the engine: sessions, sound channels, caches,
// targets, device state (docs/ROADMAP.md 6.4; addresses 8208-821F). Plain
// H3_REPLACE_INT / _FLOAT (replace.h) that store directly, in the original's
// order (missed_stores.h). Names are guesses ("name unconfirmed").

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

PPC_EXTERN_FUNC(sub_820800C8);
PPC_EXTERN_FUNC(sub_820846A8);
PPC_EXTERN_FUNC(sub_82086780);
PPC_EXTERN_FUNC(sub_82095EA0);
PPC_EXTERN_FUNC(sub_82098870);
PPC_EXTERN_FUNC(sub_8209C9F8);
PPC_EXTERN_FUNC(sub_8209CA90);
PPC_EXTERN_FUNC(sub_8209CE30);
PPC_EXTERN_FUNC(sub_820A2DC0);
PPC_EXTERN_FUNC(sub_820B3C10);
PPC_EXTERN_FUNC(sub_820DCD10);
PPC_EXTERN_FUNC(sub_820E4140);
PPC_EXTERN_FUNC(sub_820E8F68);
PPC_EXTERN_FUNC(sub_820EA558);
PPC_EXTERN_FUNC(sub_820EAA18);
PPC_EXTERN_FUNC(sub_820FA848);
PPC_EXTERN_FUNC(sub_820FA928);
PPC_EXTERN_FUNC(sub_82107D58);
PPC_EXTERN_FUNC(sub_82120020);
PPC_EXTERN_FUNC(sub_82147618);
PPC_EXTERN_FUNC(sub_8221C490);
PPC_EXTERN_FUNC(sub_82221398);
PPC_EXTERN_FUNC(sub_8228E698);
PPC_EXTERN_FUNC(sub_823559C8);
PPC_EXTERN_FUNC(sub_823EE168);
PPC_EXTERN_FUNC(sub_824470D0);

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

    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }
    void StoreFloat(uint32_t address, double value) { h3::GuestRef<float>(address) = float(value); }

    constexpr uint32_t kPropRefs = 104, kPropRefSize = 60;

    bool True(uint32_t result) { return (result & 0xFF) != 0; }

    // A game runs in the simulation (TLS 128).
    bool GameIsRunning(uint32_t game)
    {
        return game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    }

    // A sound channel (192 bytes).
    uint32_t SoundChannel(uint32_t handle) { return Element(Load32(0x827D1F0C), handle, 192); }
}

// attract_mode_may_start() -> bool: not while the byte at 0x828C48D8 is set,
// nor both the word at 0x82809CC8 and the byte at 0x8272C4E3.
H3_REPLACE_INT(820909D8, attract_mode_may_start, {
    return Load8(0x828C48D8) == 0 && (Load32(0x82809CC8) == 0 || Load8(0x8272C4E3) == 0) ? 1u : 0u;
})

// network_session_is_busy() -> bool: the life cycle (0x82808560) is up with
// a session whose state (+24) isn't 4.
H3_REPLACE_INT(82098258, network_session_is_busy, {
    constexpr uint32_t kLifeCycle = 0x82808560;  // lis -32127 - 31392
    if (Load8(kLifeCycle) == 0 || Load8(kLifeCycle + 3) != 0)
        return 0;
    uint32_t session = Load32(kLifeCycle + 20);
    return Load32(session + 8) != 0 && Load32(session + 24) != 4 ? 1u : 0u;
})

// display_refresh_rate_get() -> sub_824470D0's (+20) rounded, or 60.
H3_REPLACE_INT(821A8248, display_refresh_rate_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t mode = Call(ctx, base, sub_824470D0);
    int32_t rate = objects::TruncateToInt32(Single(Real(mode + 20) + Real(0x82022DC0)));
    return rate > 0 ? uint32_t(rate) : 60u;
})

// shader_parameter_get(r3 {u16 index}) -> its word in the current thread's
// (TLS 116) block.
H3_REPLACE_INT(82088C60, shader_parameter_get, {
    uint32_t tables = Load32(Load32(0x8274B8A0) + 175360 + 800 + 84);  // lis -32139 - 18272
    uint32_t block = Load32(tables + objects::TlsSlot(ctx, 116) * 4);
    return Load32(Load32(block + 12) + (Load32(ctx.r3.u32) & 0xFFFF) * 4);
})

// object_get_lightmap_probe(r3 object) -> +164, for flag 8 and one of 2 and
// 4 of +172, or NONE.
H3_REPLACE_INT(82099EE0, object_get_lightmap_probe, {
    uint32_t data = Data(ctx, ctx.r3.u32), flags = Load32(data + 172);
    return (flags & 8) != 0 && (flags & 6) != 0 ? Load32(data + 164) : kNone;
})

// object_function_value_get(r3, r4, r5) -> f1: sub_820E4140's, or 0.0.
H3_REPLACE_FLOAT(820DE710, object_function_value_get, {
    GuestFrame buffer(ctx, base, 16);
    uint32_t active = buffer.Address(0), value = buffer.Address(4);
    bool found = True(Call(ctx, base, sub_820E4140, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, value, active));
    return objects::LoadFloat(found ? value : kZero);
})

// critical_section_scope_enter(r3 scope {section, u8 held}, r4 section or
// NONE) -> r3.
H3_REPLACE_INT(821E5040, critical_section_scope_enter, {
    uint32_t scope = ctx.r3.u32, section = ctx.r4.u32;
    Store32(scope, section);
    Store8(scope + 4, 0);
    if (section != kNone)
        Call(ctx, base, sub_820846A8, section);
    Store8(scope + 4, 1);
    return scope;
})

// game_has_several_coop_players() -> bool: in a campaign (TLS 128: +16 is
// 1) with over one player.
H3_REPLACE_INT(82098818, game_has_several_coop_players, {
    if (Load32(objects::TlsSlot(ctx, 128) + 16) != 1)
        return 0;
    return int32_t(Call(ctx, base, sub_82098870, 1u)) > 1 ? 1u : 0u;
})

// user_is_online_enabled(r3 user {s16 +2 controller}) -> bool: its xuid's
// (392 bytes, 0x82F284C8) top halfword is of an online account.
H3_REPLACE_INT(8208A698, user_is_online_enabled, {
    int32_t controller = Short(ctx.r3.u32 + 2);
    if (controller < 0 || controller >= 4)
        return 0;
    uint32_t xuid = Load16(0x82F284C8 + uint32_t(controller) * 392);  // lis -32013 - 31544
    return (xuid & 0xF) == 9 && (xuid & 0xC0) != 0 ? 1u : 0u;
})

// session_has_other_peers(r3 owner {+12 session}) -> bool: established
// (state 2, +0x679F8), with more than one peer (+64).
H3_REPLACE_INT(820982A8, session_has_other_peers, {
    uint32_t session = Load32(ctx.r3.u32 + 12);
    if (session == 0 || Load32(session + 24) != 2 || Load32(session + 0x679F8) == 0 || Load32(session + 40) == kNone)
        return 0;
    return int32_t(Load32(session + 64)) > 1 ? 1u : 0u;
})

// function_evaluate(r3 function {size, .., +12 data}, f1 input) -> f1: 0.0
// for an empty one.
H3_REPLACE_FLOAT(820EA4F8, function_evaluate, {
    uint32_t function = ctx.r3.u32;
    if (Load32(function + 12) == 0 || int32_t(Load32(function)) <= 0)
        return objects::LoadFloat(kZero);
    Call(ctx, base, sub_820EA558, function);
    Call(ctx, base, sub_820EAA18, function);
    return float(ctx.f1.f64);
})

// object_play_animation(r3 object state, r4 channel, r5, r6 s16 options) ->
// sub_8228E698's, or 0 without a graph (+124).
H3_REPLACE_INT(820ED738, object_play_animation, {
    uint32_t state = ctx.r3.u32, channel = ctx.r4.u32, animation = ctx.r5.u32, options = ctx.r6.u32;
    if (Load32(state + 124) == kNone)
        return 0;
    GuestFrame buffer(ctx, base, 96);
    uint32_t request = buffer.Address(0);
    Call(ctx, base, sub_820DCD10, request);
    Store32(request + 8, animation);
    Store16(request + 12, options);
    Store32(request, Load32(state + 124));
    return Call(ctx, base, sub_8228E698, state, channel, request);
})

// sound_channel_start(r3 channel, r4 class, r5, r6 u8, r7 u16) -> r3:
// sub_820FA848's.
H3_REPLACE_INT(820FA7E8, sound_channel_start, {
    uint32_t channel = SoundChannel(ctx.r3.u32), kind = ctx.r4.u32, a = ctx.r5.u32, b = ctx.r6.u32, c = ctx.r7.u32;
    uint32_t result = Call(ctx, base, sub_820FA848, channel);
    Store32(channel + 12, kind);
    Store8(channel + 164, a);
    Store8(channel + 165, b);
    Store16(channel + 166, c);
    return result;
})

// actor_unit_is_busy(r3 actor) -> bool: sub_823559C8 of its unit (+20).
H3_REPLACE_INT(820C1570, actor_unit_is_busy, {
    uint32_t unit = Load32(TlsElement(ctx, tls::kActors, ctx.r3.u32, kActorSize) + 20);
    return unit != kNone && True(Call(ctx, base, sub_823559C8, unit)) ? 1u : 0u;
})

// object_move_by(r3 object, r4, r5 offset) -> r3: sub_820E8F68 of its
// position plus the offset.
H3_REPLACE_INT(820EC098, object_move_by, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t offset = ctx.r5.u32;
    GuestFrame buffer(ctx, base, 32);
    uint32_t position = buffer.Address(0);
    uint32_t object = Call(ctx, base, sub_8209CE30, ctx.r3.u32, ctx.r4.u32, position);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(position + i, Single(Real(offset + i) + Real(position + i)));
    ctx.r3.u64 = object;
    ctx.r5.u64 = position;
    sub_820E8F68(ctx, base);  // r4 as sub_8209CE30 leaves it
    return ctx.r3.u32;
})

// sound_channel_is_audible(r3 channel) -> bool: sub_820FA928 of it.
H3_REPLACE_INT(8213ADB8, sound_channel_is_audible, {
    return True(Call(ctx, base, sub_820FA928, SoundChannel(ctx.r3.u32))) ? 1u : 0u;
})

// skinning_matrices_set(r3 matrices, r4 count) -> the 255 at 0x82804480,
// the rest zero.
H3_REPLACE_INT(8210ECF8, skinning_matrices_set, {
    constexpr uint32_t kMatrices = 0x82804480;  // lis -32128 + 17536
    uint32_t count = ctx.r4.u32;
    Call(ctx, base, sub_82107D58, ctx.r3.u32, count, kMatrices);
    if (count != 255)
        Call(ctx, base, sub_820800C8, kMatrices + count * 32, 0u, (255 - count) * 32);
    return kMatrices;
})

// async_result_get(r3 out of 8 bytes, r4 task {u8 +8 has one}) -> r3:
// sub_82086780's, or zeros.
H3_REPLACE_INT(82086A60, async_result_get, {
    uint32_t out = ctx.r3.u32, task = ctx.r4.u32, low = 0, high = 0;
    if (Load8(task + 8) != 0)
    {
        GuestFrame buffer(ctx, base, 32);
        uint32_t result = Call(ctx, base, sub_82086780, buffer.Address(0), task);
        low = Load32(result);
        high = Load32(result + 4);
    }
    Store32(out, low);
    Store32(out + 4, high);
    return out;
})

// object_is_hidden_or_dormant(r3, r4) -> bool: without sub_8209C9F8, or with
// sub_8209CA90.
H3_REPLACE_INT(8209C990, object_is_hidden_or_dormant, {
    uint32_t object = ctx.r3.u32, other = ctx.r4.u32;
    return !True(Call(ctx, base, sub_8209C9F8, object, other)) || True(Call(ctx, base, sub_8209CA90, object, other)) ? 1u : 0u;
})

// actor_set_target(r3 actor, r4 prop ref or NONE) -> r3: +1196, with
// sub_820B3C10 for the old and the new.
H3_REPLACE_INT(820B4F08, actor_set_target, {
    uint32_t actor = ctx.r3.u32, target = ctx.r4.u32, data = TlsElement(ctx, tls::kActors, actor, kActorSize);
    uint32_t old = Load32(data + 1196), result = actor;
    Store32(data + 1196, target);
    if (old != kNone)
        result = Call(ctx, base, sub_820B3C10, actor, old, kNone);
    if (target != kNone)
        result = Call(ctx, base, sub_820B3C10, actor, Load32(data + 1196), kNone);
    return result;
})

// prop_ref_clear(r3 actor, r4 prop ref) -> r3: its firing position (+20)
// given back, its weight (+24) 0.0, out of use (u8 +28).
H3_REPLACE_INT(820C7FD0, prop_ref_clear, {
    uint32_t actor = ctx.r3.u32, handle = ctx.r4.u32, reference = TlsElement(ctx, kPropRefs, handle, kPropRefSize);
    if (Load32(reference + 20) != kNone)
        Call(ctx, base, sub_82120020, Load32(reference + 20));
    Store32(reference + 24, Load32(kZero));
    Store8(reference + 28, 0);
    return Call(ctx, base, sub_820B3C10, actor, handle, kNone);
})

// simulation_view_flush(r3 view) -> r3: sends what waits (u8 +20).
H3_REPLACE_INT(82126AC8, simulation_view_flush, {
    uint32_t view = ctx.r3.u32, message = view + 1584;
    if (Load8(view + 20) == 0)
        return view;
    uint32_t stream = Call(ctx, base, sub_82221398, message, 0u);
    Call(ctx, base, sub_820A2DC0, stream, 0u);
    uint32_t result = Call(ctx, base, sub_823EE168, Load32(view + 8), message, view + 1560, 0u);
    Store8(view + 20, 0);
    return result;
})

// sound_is_spatial(r3 {u16 flags}, r4 sound tag) -> bool: flag 0x10 or 0x20,
// or its class (68 bytes; s16 +12 of the tag) lacks 0x10.
H3_REPLACE_INT(8213D510, sound_is_spatial, {
    if ((Load16(ctx.r3.u32) & 0x30) != 0)
        return 1;
    int32_t kind = Short(objects::RawTagAddress(ctx.r4.u32) + 12);
    return (Load32(Load32(Load32(0x827E3640) + 16) + uint32_t(kind * 68)) & 0x10) != 0 ? 0u : 1u;
})

// d3d_set_event_kind(r3 device, r4 kind) -> the cursor left: register
// 0x0F01's bits 12 and 13 (+10916).
H3_REPLACE_INT(82195710, d3d_set_event_kind, {
    uint32_t device = ctx.r3.u32, cursor = Load32(device + 48);
    Store32(device + 10916, (Load32(device + 10916) & ~0x3000u) | (ctx.r4.u32 << 12 & 0x3000));
    if (cursor > Load32(device + 56))
        cursor = Call(ctx, base, sub_82147618, device);
    Store32(cursor + 4, 1480);
    Store32(cursor + 8, 0x20000);
    Store32(cursor + 12, 3841);
    Store32(cursor + 16, Load32(device + 10916));
    Store32(device + 48, cursor + 16);
    return cursor + 16;
})

// cluster_part_is_resident(r3 query, r4 u16 part) -> bool: a part (64
// bytes) with flag 1 (u16 +32) whose resource (s16 +34) sub_8221C490 finds.
H3_REPLACE_INT(820866C8, cluster_part_is_resident, {
    uint32_t query = ctx.r3.u32, table = Load32(Load32(query + 4) + 12);
    uint32_t entry = Load32(table + uint32_t(int32_t(int16_t(uint16_t(Load32(query + 8)))) * 8) + 4);
    uint32_t part = Load32(entry + 92) + (ctx.r4.u32 & 0xFFFF) * 64;
    if ((Load16(part + 32) & 1) == 0)
        return 0;
    return Call(ctx, base, sub_8221C490, Load32(query + 24), Short(part + 34)) != kNone ? 1u : 0u;
})

// game_may_pause() -> bool: no game runs, or nothing is queued (+8 of
// 0x83142B28's).
H3_REPLACE_INT(8208CC70, game_may_pause, {
    if (!GameIsRunning(objects::TlsSlot(ctx, 128)))
        return 1;
    return Load32(Load32(0x83142B28) + 8) == 0 ? 1u : 0u;  // lis -31980 + 11048
})

// saved_film_find(r3 films of 1060 bytes, r4, r5, r6) -> the first of 32
// that sub_82095EA0 matches, or 0.
H3_REPLACE_INT(82095E28, saved_film_find, {
    uint32_t films = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32, c = ctx.r6.u32;
    for (uint32_t film = films; film < films + 32 * 1060; film += 1060)
        if (True(Call(ctx, base, sub_82095EA0, film, a, b, c)))
            return film;
    return 0;
})
