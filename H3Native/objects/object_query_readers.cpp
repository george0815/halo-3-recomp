// Questions about objects, seats and weapons, searches in tables, ranks and
// comparisons (docs/ROADMAP.md 6.3 readers; addresses 822A-8237).
// Decompiled with H3_REPLACE_INT / _FLOAT (replace.h); those that leave a
// number on the stack as H3_REPLACE_STORES. Names are guesses ("name
// unconfirmed").

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_82087C20);
PPC_EXTERN_FUNC(sub_820E8850);  // an animation table's entry by name
PPC_EXTERN_FUNC(sub_820F4228);
PPC_EXTERN_FUNC(sub_82208008);

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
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

    // Whether a player steers the object (+353) through its vehicle's
    // driver (+364, player +380) in multiplayer (82350F90).
    bool SteeredByPlayer(PPCContext& ctx, uint8_t* base, uint32_t object)
    {
        if (Load32(objects::TlsSlot(ctx, 128) + 16) != 2)
            return false;
        uint32_t data = Data(ctx, object), driver = Load32(data + 364);
        if (Load8(data + 353) == 0 || driver == kNone)
            return false;
        uint32_t player = Load32(Data(ctx, driver) + 380);
        return player != kNone && (Call(ctx, base, sub_82208008, player) & 0xFF) != 0;
    }
}

// channel_is_playing_kind(r3 channel) -> bool: its sound's (+4) state (s16
// +6) is 2 or up, or 0 with flag 8 (+2).
H3_REPLACE_INT(822AD068, channel_is_playing_kind, {
    uint32_t sound = Load32(ctx.r3.u32 + 4);
    int32_t state = Short(sound + 6);
    return state >= 2 || (state == 0 && (Load8(sound + 2) & 8) != 0) ? 1u : 0u;
})

// resource_entry_get_handle(r3 manager, r4 index) -> the handle (+8) of an
// entry with flag 0x20 whose resource is loaded (byte +3 at least 3), else
// NONE.
H3_REPLACE_INT(822AEC30, resource_entry_get_handle, {
    uint32_t manager = ctx.r3.u32, entry = Load32(Load32(manager + 8) + 68) + ((ctx.r4.u32 << 3) & 0x0007FFF8);
    if ((Load8(entry + 2) & 0x20) == 0)
        return kNone;
    uint32_t index = Load32(entry + 4) & 0xFFFF, cache = Load32(Load32(manager + 68));
    if (Load8(Load32(Load32(cache) + 68) + index * 20 + 3) < 3)
        return kNone;
    return Load32(Load32(Load32(Load32(cache + 12) + 112) + 68) + index * 24 + 8);
})

// sound_stream_may_start(r3 stream) -> bool: its source (+16) has flag 2 or
// 4 (+2), but not 8 without 2, it isn't held (byte +8, sub_82087C20).
H3_REPLACE_INT(822AED90, sound_stream_may_start, {
    uint32_t stream = ctx.r3.u32, flags = Load8(Load32(stream + 16) + 2);
    if ((flags & 6) == 0 || Load8(stream + 8) != 0 || (Call(ctx, base, sub_82087C20, stream) & 0xFF) != 0)
        return 0;
    return (flags & 2) != 0 || (flags & 8) == 0 ? 1u : 0u;
})

// channel_ranks_higher(r3, r4 channels, r5 mixer) -> bool: by s8 +3378 of
// their 26 bytes, then by u8 +3379.
H3_REPLACE_INT(822B1180, channel_ranks_higher, {
    uint32_t a = ctx.r5.u32 + ctx.r3.u32 * 26 + 3378, b = ctx.r5.u32 + ctx.r4.u32 * 26 + 3378;
    return Byte(a) != Byte(b) ? (Byte(a) > Byte(b) ? 1u : 0u) : (Load8(a + 1) > Load8(b + 1) ? 1u : 0u);
})

// effect_color_block_get(r3 effect) -> its definition's +152 with flag
// 0x800 (u16 +12), +184 with 0x400, else 0.
H3_REPLACE_INT(822FBBA0, effect_color_block_get, {
    uint32_t flags = Load16(ctx.r3.u32 + 12);
    if ((flags & 0xC00) == 0)
        return 0;
    return objects::RawTagAddress(Load32(ctx.r3.u32)) + ((flags & 0x800) != 0 ? 152 : 184);
})

// animation_graph_find_mode_class(r3 graph, r4 mode, r5 class) -> the
// class's (28 bytes) entry in the mode's (40 bytes, +92), or 0.
H3_REPLACE_INT(822FC468, animation_graph_find_mode_class, {
    uint32_t name = ctx.r5.u32, mode = Call(ctx, base, sub_820E8850, ctx.r3.u32 + 92, ctx.r4.u32, 40u);
    return mode != 0 ? Call(ctx, base, sub_820E8850, mode + 4, name, 28u) : 0u;
})

// animation_resource_group_get(r3 graph, r4 index, r5 group) -> the group's
// (48 bytes) address in the loaded resource of its member (12 bytes, +252).
H3_REPLACE_INT(822FCB30, animation_resource_group_get, {
    if (ctx.r4.u32 == kNone)
        return std::nullopt;  // the original reads through null
    uint32_t handle = Load32(Load32(ctx.r3.u32 + 252) + ctx.r4.u32 * 12 + 4);
    uint32_t cache = Load32(0x8274B898 + 8) + 0x2AD00;  // lis -32139 - 18280
    uint32_t tables = Load32((cache != 0 ? cache + 800 : 0) + 84);
    uint32_t table = Load32(Load32(tables + objects::TlsSlot(ctx, 116) * 4) + 12);
    return Load32(Load32(table + ((handle << 2) & 0x0003FFFC)) + 4) + ctx.r5.u32 * 48;
})

// node_mask_is_empty(r3 eight words).
H3_REPLACE_INT(82307A60, node_mask_is_empty, {
    uint32_t bits = 0;
    for (uint32_t i = 0; i < 32; i += 4)
        bits |= Load32(ctx.r3.u32 + i);
    return bits == 0 ? 1u : 0u;
})

// object_flag_20000_free(r3 object) -> flag 0x20000 (+4), unless
// sub_820F4228 says otherwise.
H3_REPLACE_INT(82318200, object_flag_20000_free, {
    uint32_t object = ctx.r3.u32;
    return (Call(ctx, base, sub_820F4228, object) & 0xFF) != 0 ? 0u : Load32(Data(ctx, object) + 4) >> 17 & 1u;
})

// object_try_and_get_2(r3 object, r4 type bits) -> its data, or 0: another
// copy of object_try_and_get (820AC748).
H3_REPLACE_INT(8231C7E0, object_try_and_get_2, {
    uint32_t object = ctx.r3.u32, array = objects::TlsSlot(ctx, tls::kObjects);
    if (object == kNone || int32_t(object & 0xFFFF) >= int32_t(Load32(array + 56)))
        return 0;
    uint32_t header = Load32(array + 68) + Load32(array + 36) * (object & 0xFFFF);
    if (Load16(header) == 0 || Load16(header) != object >> 16 || (objects::ShiftBit(Load8(header + 3)) & ctx.r4.u32) == 0)
        return 0;
    return Load32(header + 12);
})

// seat_references_equal(r3, r4) -> bool: word +0, bytes +6 and +7, and with
// byte +7 0 also u16 +4.
H3_REPLACE_INT(82320120, seat_references_equal, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    if (Load32(a) != Load32(b) || Load16(a + 6) != Load16(b + 6))
        return 0;
    return Load8(a + 7) != 0 || Load16(a + 4) == Load16(b + 4) ? 1u : 0u;
})

// unit_or_driver_is_player(r3 unit) -> bool: a player's (+380) with flag 2
// (+372), or in (+664) one that is.
H3_REPLACE_INT(823273C0, unit_or_driver_is_player, {
    if (ctx.r3.u32 == kNone)
        return 0;
    uint32_t data = Data(ctx, ctx.r3.u32), other = Load32(data + 664);
    if (Load32(data + 380) != kNone && (Load32(data + 372) & 2) != 0)
        return 1;
    return other != kNone && Load32(Data(ctx, other) + 380) != kNone ? 1u : 0u;
})

// definition_block_element_get(r3 definition, r4 kind, r5 index) -> the
// element of one of 14 kinds of blocks (where: s16 +10, how large: s16 +14
// of the kind's record), or 0.
H3_REPLACE_INT(823322B0, definition_block_element_get, {
    constexpr uint32_t kKinds = 0x8273E2DC;  // lis -32140 - 7460
    if (ctx.r4.u32 > 13)
        return 0;
    uint32_t kind = Load32(kKinds + ctx.r4.u32 * 4), block = ctx.r3.u32 + uint32_t(Short(kind + 10));
    if (ctx.r5.s32 < 0 || ctx.r5.s32 >= int32_t(Load32(block)))
        return 0;
    return Load32(block + 4) + uint32_t(Short(kind + 14)) * ctx.r5.u32;
})

// emitter_mode_get(r3 emitter) -> by byte +64: 1: 0, 2: 2; 0: by bytes +63
// (below 2) and +62 whether its kind is free; else NONE.
H3_REPLACE_INT(82332408, emitter_mode_get, {
    uint32_t emitter = ctx.r3.u32, mode = Load8(emitter + 64);
    if (mode == 1 || mode == 2)
        return mode == 1 ? 0u : 2u;
    if (mode != 0 || Load8(emitter + 63) >= 2)
        return kNone;
    return (objects::ShiftBit(uint32_t(Byte(emitter + 62))) & 7183) == 0 ? 1u : 0u;
})

// vehicle_steered_by_player(r3 vehicle) / vehicle_camouflage_get(r3) -> f1:
// its +400, 0.0 when it is.
H3_REPLACE_INT(82350F90, vehicle_steered_by_player, { return SteeredByPlayer(ctx, base, ctx.r3.u32) ? 1u : 0u; })
H3_REPLACE_FLOAT(82351268, vehicle_camouflage_get, {
    uint32_t vehicle = ctx.r3.u32;
    return SteeredByPlayer(ctx, base, vehicle) ? 0.0f : objects::LoadFloat(Data(ctx, vehicle) + 400);
})

// object_get_outermost_vehicle(r3 object) -> the last of kind 1 up its
// parents, or NONE when it isn't one.
H3_REPLACE_INT(82354898, object_get_outermost_vehicle, {
    uint32_t object = ctx.r3.u32, found = kNone;
    for (uint32_t steps = 0; object != kNone && Load8(Data(ctx, object) + 154) == 1; steps++)
    {
        if (steps > 256)
            return std::nullopt;
        found = object;
        object = Load32(Data(ctx, object) + 16);
    }
    return found;
})

// object_channel_find(r3 object, r4 name) -> the animation channel (28
// bytes at s16 +354) that plays it, or 0.
H3_REPLACE_INT(82355EC8, object_channel_find, {
    uint32_t data = Data(ctx, ctx.r3.u32), channel = data + uint32_t(Short(data + 354));
    for (uint32_t i = 0; i < 4; i++, channel += 28)
        if (Load32(channel) != kNone && Load32(channel + 8) != kNone && Load8(channel + 26) != 0
            && Load32(channel + 4) == ctx.r4.u32)
            return channel;
    return 0;
})

// entry_words_compare_descending(r3, r4) -> -1, 0, 1: the larger first.
H3_REPLACE_INT(82363638, entry_words_compare_descending, {
    int32_t a = int32_t(Load32(ctx.r3.u32)), b = int32_t(Load32(ctx.r4.u32));
    return a == b ? 0u : a > b ? kNone : 1u;
})

// vehicle_throttle_speed_get(r3 vehicle) -> f1: how far its two throttles
// (+496, +500) are pushed, at most 1.0, with the first one's sign, x +684.
// The sign (sp - 16) recorded.
H3_REPLACE_STORES_FLOAT(82366800, vehicle_throttle_speed_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t data = Data(ctx, ctx.r3.u32);
    double ahead = Real(data + 496), aside = Real(data + 500);
    double pushed = Single(std::sqrt(Single(aside * aside + Single(ahead * ahead))));
    pushed = pushed < 1.0 ? pushed : 1.0;
    int32_t sign = ahead == 0.0 ? 0 : ahead < 0.0 ? -1 : 1;
    stores.Store64(ctx.r1.u32 - 16, uint64_t(int64_t(sign)));
    return float(Single(Single(double(sign) * pushed) * Real(data + 684)));
})

// vehicle_boost_goes_on(r3 ticks, r4 vehicle) -> bool: in its first half
// second, or while flag 2 (+392) is set. The ticks (sp - 16) recorded.
H3_REPLACE_STORES(82366BE8, vehicle_boost_goes_on, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t ticks = Load8(ctx.r3.u32);
    if (ticks == 0)
        return 0;
    stores.Store64(ctx.r1.u32 - 16, ticks);
    if (Single(Real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8) * double(ticks)) < 0.5)
        return 1;
    return Load32(Data(ctx, ctx.r4.u32) + 392) >> 1 & 1u;
})

// unit_weapon_in_hand_is_ready(r3 unit, r4 hand) -> bool: its weapon (byte
// +602 + hand) has flag 2 but not 4 (u16 +372).
H3_REPLACE_INT(8237E5B0, unit_weapon_in_hand_is_ready, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    int32_t slot = Byte(data + ctx.r4.u32 + 602);
    uint32_t weapon = slot == -1 ? kNone : Load32(data + uint32_t(slot + 152) * 4);
    return weapon != kNone && (Load16(Data(ctx, weapon) + 372) & 6) == 2 ? 1u : 0u;
})
