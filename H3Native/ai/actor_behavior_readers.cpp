// Whether actors' behaviors start, go on or end (docs/ROADMAP.md 6.3
// readers, AI; addresses 8253-8257): priorities (3: wants to, 0: not) and
// results (-1: go on, -2: done). Decompiled with H3_REPLACE_INT
// (replace.h). Names are guesses ("name unconfirmed").

#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820C82C0);

namespace
{
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    int32_t Byte(uint32_t address) { return int8_t(Load8(address)); }
    uint32_t Element(const PPCContext& ctx, uint32_t slot, uint32_t index, uint32_t bytes)
    {
        return Load32(objects::TlsSlot(ctx, slot) + 68) + (index & 0xFFFF) * bytes;
    }
    uint32_t Actor(const PPCContext& ctx) { return Element(ctx, tls::kActors, ctx.r3.u32, 2700); }
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }
    // The object perception record (256 bytes, TLS 360) of a prop
    // reference, 0 without one.
    uint32_t Perception(const PPCContext& ctx, uint32_t reference)
    {
        uint32_t known = Load32(reference + 20);
        return known == kNone ? 0 : Load32(objects::TlsSlot(ctx, 360) + 68) + ((known << 8) & 0x00FFFF00);
    }
    // The actor's target (+1196), as its prop reference, 0 without one.
    uint32_t Target(const PPCContext& ctx)
    {
        uint32_t target = Load32(Actor(ctx) + 1196);
        return target == kNone ? 0 : Element(ctx, tls::kPropReferences, target, 60);
    }
    // A biped's state word (s16 +358).
    uint32_t BipedState(uint32_t data) { return Load32(data + uint32_t(Short(data + 358))); }

    constexpr uint32_t kGoOn = kNone, kDone = uint32_t(-2);
}

// actor_alone_priority_get(r3 actor) -> 3 in state 1 (u16 +1352).
H3_REPLACE_INT(82537E88, actor_alone_priority_get, { return Load16(Actor(ctx) + 1352) == 1 ? 3u : 0u; })

// actor_last_of_group_priority_get(r3 actor) -> 3 when it may (byte +822)
// and is the only one left in its group (+108, TLS 160: u16 +60).
H3_REPLACE_INT(82539630, actor_last_of_group_priority_get, {
    uint32_t actor = Actor(ctx), group = Load32(actor + 108);
    return group != kNone && Load8(actor + 822) != 0 && Load16(Element(ctx, 160, group, 264) + 60) == 1 ? 3u : 0u;
})

// behavior_follow_result(r3 actor) -> done on foot, with a leader to follow
// and without flag 8 (+1720), else go on.
H3_REPLACE_INT(8253E790, behavior_follow_result, {
    uint32_t actor = Actor(ctx);
    bool follows = Load32(actor + 904) == kNone && Load16(actor + 1374) != 0xFFFF && Load32(actor + 1360) != kNone
        && Load32(actor + 1364) != kNone && Load16(actor + 1376) == 3 && (Load32(actor + 1720) & 8) == 0;
    return follows ? kDone : kGoOn;
})

// actor_target_on_foot_priority_get(r3 actor) -> 3 for a target it knows
// well (s8 +29 at least 2) without a vehicle.
H3_REPLACE_INT(82540450, actor_target_on_foot_priority_get, {
    uint32_t target = Target(ctx);
    if (target == 0 || Byte(target + 29) < 2)
        return 0;
    uint32_t record = Perception(ctx, target);
    return record != 0 && Load32(record + 176) != kNone ? 0u : 3u;
})

// behavior_until_free_result(r3 actor) -> done once it may act (byte +822).
H3_REPLACE_INT(82540CC8, behavior_until_free_result, { return Load8(Actor(ctx) + 822) != 0 ? kDone : kGoOn; })

// actor_slot_121_priority_get(r3 actor) -> 3 when sub_820C82C0 finds one
// for {actor, -1, 121, 0}.
H3_REPLACE_INT(82541688, actor_slot_121_priority_get, {
    GuestFrame buffer(ctx, base, 32);
    h3::GuestRef<uint32_t>(buffer.Address(0)) = ctx.r3.u32;
    h3::GuestRef<uint16_t>(buffer.Address(4)) = 0xFFFF;
    h3::GuestRef<uint16_t>(buffer.Address(6)) = 121;
    h3::GuestRef<uint8_t>(buffer.Address(8)) = 0;
    return Call(ctx, base, sub_820C82C0, buffer.Address(0)) != 0 ? 3u : 0u;
})

// actor_stuck_priority_get(r3 actor) -> 3 above 5 failures (s16 +2054).
H3_REPLACE_INT(82547390, actor_stuck_priority_get, { return Short(Actor(ctx) + 2054) > 5 ? 3u : 0u; })

// behavior_biped_state_9_result(r3 actor) -> done while its unit (+20) is in
// state 9.
H3_REPLACE_INT(82547E50, behavior_biped_state_9_result, {
    uint32_t unit = Load32(Actor(ctx) + 20);
    if (unit == kNone)
        return std::nullopt;
    return BipedState(Data(ctx, unit)) == 9 ? kDone : kGoOn;
})

// record_has_prop(r3 record, r4 prop) -> bool: in the list from its (TLS
// 132, 176 bytes) +112 (TLS 324, 36 bytes: next +16).
H3_REPLACE_INT(8254E998, record_has_prop, {
    uint32_t entry = Load32(Element(ctx, 132, ctx.r3.u32, 176) + 112);
    for (uint32_t steps = 0; entry != kNone; steps++)
    {
        if (entry == ctx.r4.u32)
            return 1;
        if (steps > 0x1000)
            return std::nullopt;
        entry = Load32(Element(ctx, 324, entry, 36) + 16);
    }
    return 0;
})

// object_get_actor(r3 object) -> a unit's actor (+364), the owner (+4) of a
// free crate's (kind 11, +368 == 0) record (s16 +374), else NONE.
H3_REPLACE_INT(82553738, object_get_actor, {
    if (ctx.r3.u32 == kNone)
        return kNone;
    uint32_t data = Data(ctx, ctx.r3.u32), kind = uint32_t(Byte(data + 154));
    if ((objects::ShiftBit(kind) & 4099) != 0)
        return Load32(data + 364);
    return kind == 11 && Load32(data + 368) == 0 ? Load32(data + uint32_t(Short(data + 374)) + 4) : kNone;
})

// actor_command_slot_find(r3 actor, r4 command) -> its slot's address (three
// of 8 bytes at +1028, used with flag 2 of u16 +6), or 0.
H3_REPLACE_INT(82567EC8, actor_command_slot_find, {
    uint32_t slot = Actor(ctx) + 1028;
    for (uint32_t i = 0; i < 3; i++, slot += 8)
        if ((Load16(slot + 6) & 2) != 0 && Load32(slot) == ctx.r4.u32)
            return slot;
    return 0;
})

// actor_outside_priority_get(r3 actor) -> 3 for a biped with both flags 1
// and 2 of byte +21.
H3_REPLACE_INT(82569B40, actor_outside_priority_get, {
    uint32_t unit = Load32(Actor(ctx) + 20);
    if (unit == kNone || Load8(Header(ctx, unit) + 3) != 0)
        return 0;
    return (Load8(Data(ctx, unit) + 21) & 3) == 3 ? 3u : 0u;
})

// actor_perceived_target_priority_get(r3 actor) -> 3 with a perception
// record of its target.
H3_REPLACE_INT(825722D0, actor_perceived_target_priority_get, {
    uint32_t target = Target(ctx);
    return target != 0 && Perception(ctx, target) != 0 ? 3u : 0u;
})
