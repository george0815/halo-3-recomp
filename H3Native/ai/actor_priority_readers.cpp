// Priorities of actors' behaviors and what they know of their targets (docs/
// ROADMAP.md 6.3 readers, AI; addresses 820C-820D). Decompiled with
// H3_REPLACE_INT / _FLOAT (replace.h); those that leave an argument on the
// stack as H3_REPLACE_STORES. Callees are called (guest_call.h), their
// outputs in a GuestFrame. Names are guesses ("name unconfirmed").

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_82098C90);  // pow
PPC_EXTERN_FUNC(sub_8209C9F8);  // whether two teams are enemies
PPC_EXTERN_FUNC(sub_820AE5E0);  // an actor's behavior level by type
PPC_EXTERN_FUNC(sub_820C82C0);
PPC_EXTERN_FUNC(sub_8221A048);  // game_difficulty_get_real_value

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
    uint32_t Element(const PPCContext& ctx, uint32_t slot, uint32_t index, uint32_t bytes)
    {
        return Load32(objects::TlsSlot(ctx, slot) + 68) + (index & 0xFFFF) * bytes;
    }
    uint32_t Actor(const PPCContext& ctx) { return Element(ctx, tls::kActors, ctx.r3.u32, 2700); }
    // The object perception record (256 bytes, TLS 360) of a prop
    // reference, 0 without one.
    uint32_t Perception(const PPCContext& ctx, uint32_t reference)
    {
        uint32_t known = Load32(reference + 20);
        return known == kNone ? 0 : Load32(objects::TlsSlot(ctx, 360) + 68) + ((known << 8) & 0x00FFFF00);
    }
    // The actor's target (+1196), as its prop reference, 0 without one.
    uint32_t Target(const PPCContext& ctx, uint32_t actor)
    {
        uint32_t target = Load32(actor + 1196);
        return target == kNone ? 0 : Element(ctx, tls::kPropReferences, target, 60);
    }
    // Held in [0, 1] as the originals do it.
    double Part(double value) { return !(value > 0.0) ? 0.0 : value < 1.0 ? value : 1.0; }
    // The lowest bit of a byte from bit first on, up to bit 3, or NONE.
    uint32_t BitFrom(uint32_t bits, int32_t first)
    {
        for (int32_t i = first; i < 4; i++)
            if ((objects::ShiftBit(uint32_t(i)) & bits) != 0)
                return uint32_t(i);
        return kNone;
    }
}

// actor_attends_target(r3 actor) -> bool: flag 0x800 (+1720), looking (s16
// +1512 at least 2) at its target (+1516 == 2, or == 1 and +1520 is it).
H3_REPLACE_INT(820C1688, actor_attends_target, {
    uint32_t actor = Actor(ctx), kind = Load32(actor + 1516);
    if ((Load32(actor + 1720) & 0x800) == 0 || Short(actor + 1512) < 2)
        return 0;
    return kind == 2 || (kind == 1 && Load32(actor + 1520) == Load32(actor + 1196)) ? 1u : 0u;
})

// prop_has_vehicle(r3 prop reference) -> bool: its perception record has
// one at +176.
H3_REPLACE_INT(820C3C40, prop_has_vehicle, {
    uint32_t record = Perception(ctx, Element(ctx, tls::kPropReferences, ctx.r3.u32, 60));
    return record != 0 && Load32(record + 176) != kNone ? 1u : 0u;
})

// tick_part_of_second(f1 part of a second) -> that of a tick: 1 - (1 -
// part) ^ the tick's seconds.
H3_REPLACE_FLOAT(820C4370, tick_part_of_second, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame buffer(ctx, base, 16);  // the callee stores in its caller's frame
    ctx.f1.f64 = Single(1.0 - Part(ctx.f1.f64));
    ctx.f2.f64 = Real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8);
    Call(ctx, base, sub_82098C90, ctx.r3.u32);
    return float(Single(1.0 - Single(ctx.f1.f64)));
})

// actor_stimulus_recent(r3 actor, r4 s16 kind) -> bool: one of its four
// (16 bytes: kind s16 +648, until +660) still lasts.
H3_REPLACE_INT(820C4968, actor_stimulus_recent, {
    uint32_t actor = Actor(ctx);
    for (uint32_t i = 0; i < 4; i++)
        if (Short(actor + i * 16 + 648) == int16_t(uint16_t(ctx.r4.u32))
            && int32_t(Load32(actor + i * 16 + 660)) > int32_t(Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12)))
            return 1;
    return 0;
})

// actor_grenade_priority_get(r3 actor) -> 3 when sub_820C82C0 finds a
// reason (asked with {actor, -1, 192, 0}), else 0.
H3_REPLACE_INT(820C8248, actor_grenade_priority_get, {
    GuestFrame buffer(ctx, base, 32);
    h3::GuestRef<uint32_t>(buffer.Address(0)) = ctx.r3.u32;
    h3::GuestRef<uint16_t>(buffer.Address(4)) = 0xFFFF;
    h3::GuestRef<uint16_t>(buffer.Address(6)) = 192;
    h3::GuestRef<uint8_t>(buffer.Address(8)) = 0;
    return Call(ctx, base, sub_820C82C0, buffer.Address(0)) != 0 ? 3u : 0u;
})

// Priorities of single behaviors: 3 when told to (byte +1316); 82 with flag
// 1 of u16 +2312, else none (-1); 3 armed (+826), not exposed (+832), with a
// target; 3 for a target of kind 1.
H3_REPLACE_INT(820C84A0, actor_ordered_priority_get, { return Load8(Actor(ctx) + 1316) != 0 ? 3u : 0u; })
H3_REPLACE_INT(820CA598, actor_forced_behavior_get, { return (Load16(Actor(ctx) + 2312) & 1) != 0 ? 82u : kNone; })
H3_REPLACE_INT(820CA768, actor_fire_priority_get, {
    uint32_t actor = Actor(ctx);
    return Load8(actor + 826) != 0 && Load8(actor + 832) == 0 && Load32(actor + 1196) != kNone ? 3u : 0u;
})
H3_REPLACE_INT(820D14B0, actor_kind_1_target_priority_get, {
    uint32_t target = Target(ctx, Actor(ctx));
    return target != 0 && Load8(target + 2) == 1 ? 3u : 0u;
})

// team_difficulty_value_get(r3 s16 kind, r4 team) -> f1: sub_8221A048 for the
// kind and the campaign's difficulty (s16 +332 of the game globals; 1
// elsewhere); for an ally in the campaign the kind's other one (a table),
// or normal difficulty.
H3_REPLACE_FLOAT(820CA4E0, team_difficulty_value_get, {
    constexpr uint32_t kAllyKinds = 0x820359C0;  // lis -32253 + 22976
    uint32_t globals = objects::TlsSlot(ctx, 128), kind = ctx.r3.u32, mode = Load32(globals + 16);
    uint32_t difficulty = mode == 1 ? uint32_t(Short(globals + 332)) : 1;
    if (mode == 1 && (Call(ctx, base, sub_8209C9F8, 1u, ctx.r4.u32) & 0xFF) == 0)
    {
        uint32_t other = Load16(kAllyKinds + uint32_t(int32_t(int16_t(uint16_t(kind))) * 2));
        if (other == 0xFFFF)
            difficulty = 1;
        else
            kind = other;
    }
    Call(ctx, base, sub_8221A048, kind, difficulty);
    return float(ctx.f1.f64);
})

// behavior_wait_for_grenade(r3 actor, r4 state) -> 79 (throw) once told to
// (byte +37) and behavior 79 is allowed, -2 for a target of kind 1, else -1.
H3_REPLACE_INT(820CABB8, behavior_wait_for_grenade, {
    uint32_t actor = Actor(ctx), target = Target(ctx, actor);
    if (target == 0 || Load8(actor + 834) != 0)
        return kNone;
    if (Load8(ctx.r4.u32 + 37) == 0)
        return Load8(target + 2) == 1 ? uint32_t(-2) : kNone;
    uint32_t definition = Load32(0x8272D70C), wanted = Load32(0x82897E68);  // type 79; lis -32119 + 32360
    bool allowed = Load32(definition + 8) != Load32(0x8272DFB4) && (Load32(definition + 4) & wanted) == wanted
        && (Load32(0x8315FBB4 + 8) & 0x8000) != 0;  // lis -31978 - 1100
    return allowed ? 79u : kNone;
})

// actor_seen_target_priority_get(r3 actor) -> 3 when it may (byte +822) and
// its target, known by sight (s8 +28 at least 3), hasn't flag 0x10 (u16
// +116 of its perception record), else 0.
H3_REPLACE_INT(820CB4A8, actor_seen_target_priority_get, {
    uint32_t actor = Actor(ctx), target = Load8(actor + 822) != 0 ? Target(ctx, actor) : 0;
    uint32_t record = target != 0 ? Perception(ctx, target) : 0;
    return record != 0 && Byte(target + 28) >= 3 && (Load16(record + 116) & 0x10) == 0 ? 3u : 0u;
})

// prop_reference_seen_flag_40(r3 prop reference data) -> bool: flag 0x40 of
// the same, known by sight.
H3_REPLACE_INT(820D2F90, prop_reference_seen_flag_40, {
    uint32_t record = Byte(ctx.r3.u32 + 28) >= 3 ? Perception(ctx, ctx.r3.u32) : 0;
    return record != 0 ? Load16(record + 116) >> 6 & 1u : 0u;
})

// actor_mobility_get(r3 actor) -> 1 in a vehicle (+904), 2 armed (+826) with
// a behavior 196, else 0.
H3_REPLACE_INT(820CB988, actor_mobility_get, {
    uint32_t actor = Actor(ctx);
    if (Load32(actor + 904) != kNone)
        return 1;
    if (Load8(actor + 826) == 0)
        return 0;
    return int16_t(uint16_t(Call(ctx, base, sub_820AE5E0, ctx.r3.u32, 196u))) != -1 ? 2u : 0u;
})

// squad_group_matches(r3 s16 filter, r4 group) -> bool: 0 neither flag (+32)
// 1 nor 8, 1 flag 1, 2 flag 8, 3 any.
H3_REPLACE_INT(820CC120, squad_group_matches, {
    uint32_t flags = Load32(ctx.r4.u32 + 32);
    switch (int16_t(uint16_t(ctx.r3.u32)))
    {
    case 0: return (flags & 9) == 0 ? 1u : 0u;
    case 1: return flags & 1;
    case 2: return (flags & 8) != 0 ? 1u : 0u;
    case 3: return 1u;
    default: return 0u;
    }
})

// prop_reference_weight_get(r3 prop reference) -> f1: how much it counts as
// a target, 0.0 to 1.0: its own (+56), more as the current one and when
// perceived, sharpened when the group (TLS 160) has many (+20 above 10.0);
// 1.0 for a prop with byte +45.
H3_REPLACE_FLOAT(820CC240, prop_reference_weight_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t reference = Element(ctx, tls::kPropReferences, ctx.r3.u32, 60);
    uint32_t actor = Element(ctx, tls::kActors, Load32(reference + 8), 2700);
    if (Load8(Element(ctx, 144, Load32(reference + 12), 196) + 45) != 0)
        return 1.0f;
    double weight = Real(reference + 56), step = Real(0x82022DBC);  // lis -32254 + 11708
    if (Load32(actor + 1196) == ctx.r3.u32)
        weight = Single(weight + Real(0x8203385C));  // 0.2
    if (Load32(reference + 20) != kNone)
        weight = Single(weight + step);
    double many = Real(Element(ctx, 160, Load32(actor + 108), 264) + 20), most = Real(0x82022850), factor = 1.0;
    if (many > most)
    {
        GuestFrame buffer(ctx, base, 32);  // the callee stores in its caller's frame
        ctx.f1.f64 = weight;
        ctx.f2.f64 = Single(Single(many - most) * step + 1.0);
        Call(ctx, base, sub_82098C90, ctx.r3.u32);
        factor = Part(Single(ctx.f1.f64));
    }
    return float(Part(Single(factor * weight)));
})

// zone_pair_differs(r3, r4 s16 zones) -> bool: two different ones of which
// one has flag 1 (TLS 524, 8 bytes: u16 +4).
H3_REPLACE_INT(820CD8D0, zone_pair_differs, {
    int32_t a = int16_t(uint16_t(ctx.r3.u32)), b = int16_t(uint16_t(ctx.r4.u32));
    auto flagged = [&](int32_t zone) {
        return zone != -1 && (Load16(objects::TlsSlot(ctx, 524) + uint32_t(zone * 8) + 4) & 1) != 0;
    };
    return a != b && (flagged(a) || flagged(b)) ? 1u : 0u;
})

// path_node_find(r3 path state, r4 sector {u16 bsp, u16 index}) -> its
// node's index in the hash table (u16 each, from + 2 x 73821; 8192 places),
// or 0xFFFF. r4's home (sp + 28) recorded.
H3_REPLACE_STORES(820CE180, path_node_find, {
    uint32_t state = ctx.r3.u32, sector = ctx.r4.u32, place = (sector << 3) & 0x1FF8;
    stores.Store32(ctx.r1.u32 + 28, sector);
    for (uint32_t steps = 0; steps < 8192; steps++, place = (place + 1) & 0x1FFF)
    {
        uint32_t node = Load16(state + (place + 73821) * 2);
        if (node == 0xFFFF)
            return node;
        uint32_t entry = state + uint32_t(int32_t(int16_t(uint16_t(node))) * 68);
        if (Load16(entry + 188) == sector >> 16 && Load16(entry + 190) == (sector & 0xFFFF))
            return node;
    }
    return std::nullopt;
})

// user_first_controller_get(r3 player) / user_next_controller_get(r3
// player, r4 after) -> the lowest of the bits 0-3 of its byte (TLS 216,
// +216), or NONE.
H3_REPLACE_INT(820D5BC8, user_first_controller_get,
    { return BitFrom(Load8(objects::TlsSlot(ctx, 216) + (ctx.r3.u32 & 0xFFFF) + 216), 0); })
H3_REPLACE_INT(820D5C20, user_next_controller_get, {
    return BitFrom(Load8(objects::TlsSlot(ctx, 216) + (ctx.r3.u32 & 0xFFFF) + 216), ctx.r4.u32 == kNone ? 0 : ctx.r4.s32 + 1);
})
