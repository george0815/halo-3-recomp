// Conditions of actors, their targets, behaviors and the objects they deal
// with (docs/ROADMAP.md 6.3 readers, AI; addresses 820B-820C). Decompiled
// with H3_REPLACE_INT / _FLOAT (replace.h); they store nothing. Callees are
// called (guest_call.h), iterators in a GuestFrame. Comparisons with NaN go
// the way the originals' branches do. Names are guesses ("name
// unconfirmed").

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_8209B148);  // arc cosine
PPC_EXTERN_FUNC(sub_8209C9F8);
PPC_EXTERN_FUNC(sub_820A1CB8);  // a unit's riders: the iterator
PPC_EXTERN_FUNC(sub_820A1D78);  // and its next
PPC_EXTERN_FUNC(sub_820AE5E0);  // an actor's behavior level by type
PPC_EXTERN_FUNC(sub_820B38F0);  // a unit's weapon definitions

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
    constexpr uint32_t kUnitKinds = 4099;           // s8 +154: 0, 1, 12
    constexpr uint32_t kBehaviors = 0x8272D358;     // lis -32141 - 11432: 12 bytes each
    constexpr int32_t kBehaviorCount = 197;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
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
    // The behavior type at a level (0 to 7) of an actor, -1 outside.
    int32_t BehaviorAt(uint32_t actor, int32_t level)
    {
        return level >= 0 && level < 8 ? Short(actor + uint32_t(Short(actor + uint32_t(level + 314) * 2)) + 116) : -1;
    }
    // Whether the actor's target (+1196) is of kind 1.
    bool TargetIsKind1(const PPCContext& ctx)
    {
        uint32_t target = Load32(Actor(ctx) + 1196);
        return target != kNone && Load8(Element(ctx, tls::kPropReferences, target, 60) + 2) == 1;
    }
    // Held in [-1, 1] as the arc cosine's callers do it.
    double Cosine(double value) { return !(value > -1.0) ? -1.0 : value < 1.0 ? value : 1.0; }
}

// object_stands_still_allowed(r3 object) -> bool, by its outermost object: a
// biped (kind 0) flying or climbing (byte +1218 == 1) unless flag 2 of
// +1216; a crate (11) of state 1 (+442) unless flag 0x80 of +364; else 1.
H3_REPLACE_INT(820B35E0, object_stands_still_allowed, {
    uint32_t object = ctx.r3.u32, data = 0;
    if (object == kNone)
        return std::nullopt;
    for (uint32_t steps = 0; object != kNone; object = Load32(data + 16))
    {
        if (++steps > 256)
            return std::nullopt;
        data = Data(ctx, object);
    }
    int32_t kind = Byte(data + 154);
    if (kind == 0)
        return Load8(data + 1218) != 1 || (Load16(data + 1216) & 2) == 0 ? 1u : 0u;
    return kind != 11 || Load8(data + 442) != 1 || (Load16(data + 364) & 0x80) == 0 ? 1u : 0u;
})

// actor_can_search(r3 actor) -> bool: aware (byte +9) and in a state above
// 3 (s16 +1178) for at most 20 seconds (s16 +1064), without a behavior 82.
H3_REPLACE_INT(820B3780, actor_can_search, {
    uint32_t actor = Actor(ctx);
    if (Load8(actor + 9) == 0 || Short(actor + 1178) <= 3
        || Short(actor + 1064) > Short(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4) * 20)
        return 0;
    return int16_t(uint16_t(Call(ctx, base, sub_820AE5E0, ctx.r3.u32, 82u))) == -1 ? 1u : 0u;
})

// actor_weapon_class_get(r3 actor) -> the index of its unit's (+20) weapon
// in a table of 60 (20 bytes, name +4), 0 without.
H3_REPLACE_INT(820B3838, actor_weapon_class_get, {
    constexpr uint32_t kClasses = 0x820239E0;  // lis -32254 + 14816
    uint32_t unit = Load32(Actor(ctx) + 20), found = 0;
    if (unit == kNone)
        return 0;
    GuestFrame buffer(ctx, base, 16);
    if ((Call(ctx, base, sub_820B38F0, unit, buffer.Address(0), buffer.Address(4)) & 0xFF) == 0)
        return 0;
    uint32_t name = Load32(buffer.Address(0));
    for (uint32_t i = 0; i < 60; i++)
        if (Load32(kClasses + i * 20 + 4) == name)
            found = i;
    return found;
})

// cover_quality_get(r3, r4 unit vectors, f1 distance) -> 0 (none) to 4
// (full): how far a direction is behind the other (the cosine) and how far
// to the side that is at the distance.
H3_REPLACE_INT(820B3B40, cover_quality_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    double behind = -Single(Real(a) * Real(b) + Single(Real(a + 8) * Real(b + 8) + Single(Real(a + 4) * Real(b + 4))));
    double side = Real(0x82021694);  // lis -32254 + 5780
    if (behind > 0.0)
        side = !(behind < 1.0) ? 0.0 : Single(Single(std::sqrt(Single(-(behind * behind - 1.0)))) * ctx.f1.f64);
    if (behind > Real(0x82000B7C) || side < 0.5)
        return 0;
    if (behind > Real(0x82000B6C) || side < Real(0x82026484))
        return 1;
    return behind > 0.5 ? 2u : behind > 0.0 ? 3u : 4u;
})

// prop_is_attached(r3 prop reference) -> bool: its perception record has an
// object at +172.
H3_REPLACE_INT(820B47C8, prop_is_attached, {
    uint32_t record = Perception(ctx, Element(ctx, tls::kPropReferences, ctx.r3.u32, 60));
    return record != 0 && Load32(record + 172) != kNone ? 1u : 0u;
})

// record_object_is_creature(r3 record) -> bool: the object (+20), or the
// one it hangs on (flag 0x4000000 of +4, parent +16), is of type 12.
H3_REPLACE_INT(820B4838, record_object_is_creature, {
    uint32_t object = Load32(ctx.r3.u32 + 20), at = object;
    if (object == kNone)
        return 0;
    if (Load8(Header(ctx, object) + 3) == 12)
        return 1;
    for (uint32_t steps = 0; (Load32(Data(ctx, at) + 4) & 0x04000000) != 0; steps++)
    {
        at = Load32(Data(ctx, at) + 16);
        if (at == kNone || steps > 256)
            return std::nullopt;  // the original looks up the handle NONE
    }
    return at != object && Load8(Header(ctx, at) + 3) == 12 ? 1u : 0u;
})

// actor_look_request_wins(r3 actor, r4 target, f1 time, r6 s16 priority) ->
// bool: above the current one's priority (s16 +1220), or the same for
// another target (+1228) when sooner (+1280) or it may be replaced (byte
// +1227).
H3_REPLACE_INT(820B50A0, actor_look_request_wins, {
    uint32_t actor = Actor(ctx);
    int32_t wanted = int16_t(uint16_t(ctx.r6.u32)), current = Short(actor + 1220);
    if (current != wanted)
        return current < wanted ? 1u : 0u;
    if (Load32(actor + 1228) == ctx.r4.u32)
        return 0;
    return ctx.f1.f64 < Real(actor + 1280) || Load8(actor + 1227) != 0 ? 1u : 0u;
})

// unit_has_enemy_rider(r3 unit, r4 team) -> bool: a rider with an actor or
// player (+364 / +380) whose team (+376) is hostile to that one, in a seat
// (228 bytes) without flag 0x800.
H3_REPLACE_INT(820B56D0, unit_has_enemy_rider, {
    uint32_t unit = ctx.r3.u32, team = ctx.r4.u32;
    GuestFrame buffer(ctx, base, 80);
    uint32_t iterator = buffer.Address(0);
    Call(ctx, base, sub_820A1CB8, iterator, unit);
    for (uint32_t steps = 0; (Call(ctx, base, sub_820A1D78, iterator) & 0xFF) != 0; steps++)
    {
        if (steps > 256)
            return std::nullopt;
        uint32_t rider = Data(ctx, Load32(iterator + 16));
        if (Load32(rider + 364) == kNone && Load32(rider + 380) == kNone)
            continue;
        if ((Call(ctx, base, sub_8209C9F8, Load32(rider + 376), team) & 0xFF) == 0)
            continue;
        uint32_t vehicle = objects::RawTagAddress(Load32(Data(ctx, Load32(iterator + 12))));
        int32_t seat = Short(rider + 582);
        if (seat < 0 || seat >= int32_t(Load32(vehicle + 672)))
            continue;
        if ((Load32(Load32(vehicle + 676) + uint32_t(Short(iterator + 20) * 228)) & 0x800) == 0)
            return 1;
    }
    return 0;
})

// unit_rider_in_seat(r3 unit, r4 s16 seat) -> the rider (first child +12,
// next +8; seat s16 +582), or NONE.
H3_REPLACE_INT(820B5D30, unit_rider_in_seat, {
    uint32_t rider = Load32(Data(ctx, ctx.r3.u32) + 12);
    int32_t seat = int16_t(uint16_t(ctx.r4.u32));
    for (uint32_t steps = 0; rider != kNone; steps++)
    {
        uint32_t data = Data(ctx, rider);
        if (steps > 0x1000)
            return std::nullopt;
        if ((objects::ShiftBit(uint32_t(Byte(data + 154))) & kUnitKinds) != 0 && Short(data + 582) == seat)
            break;
        rider = Load32(data + 8);
    }
    return rider;
})

// actor_firing_point_flags_get(r3 actor) -> what firing points it can use:
// bits 0-9 its combat state (s16 +770), 10-19 its stance (bytes +899 /
// +900), 20-24 what it lacks and 25-29 what it has (bytes +831 .. +835).
H3_REPLACE_INT(820B66F8, actor_firing_point_flags_get, {
    uint32_t actor = Actor(ctx), stance = Load8(actor + 900) != 0 ? 2 : Load8(actor + 899) != 0 ? 1 : 0, has = 0;
    has |= Load8(actor + 831) != 0 ? 1 : 0;
    has |= Load8(actor + 832) != 0 ? 2 : 0;
    has |= Load8(actor + 834) != 0 ? 4 : 0;
    has |= Load8(actor + 833) != 0 ? 8 : 0;
    has |= (Load8(actor + 835) & 1) != 0 ? 16 : 0;
    uint32_t both = (~has & ~0x3E0u) | ((has << 5) & 0x3E0);
    uint32_t upper = ((both << 10) & 0x000FFC00) | 1u << stance;
    return upper << 10 | objects::ShiftBit(uint32_t(Short(actor + 770)));
})

// actor_behavior_definition_at(r3 actor data, r4 s16 level) -> the behavior
// type's definition, or 0.
H3_REPLACE_INT(820B6B68, actor_behavior_definition_at, {
    int32_t type = BehaviorAt(ctx.r3.u32, int16_t(uint16_t(ctx.r4.u32)));
    return type >= 0 && type < kBehaviorCount ? Load32(kBehaviors + uint32_t(type) * 12) : 0u;
})

// actor_behavior_level_for(r3 actor data, r4 s16 level, r5 s16 type) -> the
// level below its parent type's (s16 +32) or the root's (4), from the given
// one up; without a parent type below the given one; -1 past 7.
H3_REPLACE_INT(820B7250, actor_behavior_level_for, {
    uint32_t actor = ctx.r3.u32;
    int32_t type = int16_t(uint16_t(ctx.r5.u32)), level = int16_t(uint16_t(ctx.r4.u32));
    int32_t parent = Short(Load32(kBehaviors + uint32_t(type * 12)) + 32);
    if (parent != -1)
    {
        while (level >= 0 && BehaviorAt(actor, level) != parent && BehaviorAt(actor, level) != 4)
            level--;
        level = level < 0 ? 0 : level;
    }
    return level < 7 ? uint32_t(level + 1) : kNone;
})

// bsp2d_find_leaf(r3 tree, r4 point, r5 node) -> the leaf the point is in,
// or NONE: nodes (+4, 16 bytes) are a line {a, b, c} and two children.
H3_REPLACE_INT(820BA938, bsp2d_find_leaf, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t nodes = Load32(ctx.r3.u32 + 4), point = ctx.r4.u32, node = ctx.r5.u32;
    for (uint32_t steps = 0; (node & 0x8000) == 0; steps++)
    {
        if (steps > 0x10000)
            return std::nullopt;
        uint32_t at = nodes + ((node << 4) & 0x0007FFF0);
        double side = Single(Single(Real(at + 4) * Real(point + 4) + Single(Real(at) * Real(point))) - Real(at + 8));
        node = uint32_t(Short(at + (side < 0.0 ? 12 : 14)));
    }
    return node == kNone ? kNone : node & 0x7FFF;
})

// vector2d_angle_between(r3 from, r4 to) -> the signed angle in the plane.
H3_REPLACE_FLOAT(820BB210, vector2d_angle_between, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t from = ctx.r3.u32, to = ctx.r4.u32;
    ctx.f1.f64 = Cosine(Single(Real(from) * Real(to) + Single(Real(to + 4) * Real(from + 4))));
    Call(ctx, base, sub_8209B148, from);
    double angle = Single(ctx.f1.f64);
    double cross = Single(Real(to + 4) * Real(from) - Single(Real(to) * Real(from + 4)));
    return float(cross < 0.0 ? -angle : angle);
})

// vector3d_angle_between_any(r3, r4) -> the angle between two vectors of
// any length (by the double angle's cosine), 0.0 when one has none.
H3_REPLACE_FLOAT(820BB2A8, vector3d_angle_between_any, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    auto squared = [](uint32_t v) {
        return Single(Real(v + 8) * Real(v + 8) + Single(Real(v) * Real(v) + Single(Real(v + 4) * Real(v + 4))));
    };
    double lengths = Single(squared(a) * squared(b));
    if (lengths == 0.0)
        return 0.0f;
    double dot = Single(Real(a + 4) * Real(b + 4) + Single(Real(a) * Real(b) + Single(Real(a + 8) * Real(b + 8))));
    ctx.f1.f64 = Cosine(Single(Single(Single(dot / lengths) * dot) * 2.0 - 1.0));
    Call(ctx, base, sub_8209B148, a);
    double angle = Single(Single(ctx.f1.f64) * 0.5);
    return float(dot < 0.0 ? Single(Real(0x8274B814) - angle) : angle);  // lis -32139 - 18412: pi
})

// actor_may_leave_cover(r3 actor) -> bool: told to (+1560 / +1662), or
// nothing holds it (+829, +1636, +1663) and it isn't in combat (s16 +770
// below 6).
H3_REPLACE_INT(820BF180, actor_may_leave_cover, {
    uint32_t actor = Actor(ctx);
    if (Load8(actor + 1560) != 0)
        return 1;
    if (Load8(actor + 829) != 0 || Load8(actor + 1636) != 0 || Load8(actor + 1663) != 0)
        return 0;
    return Load8(actor + 1662) != 0 || Short(actor + 770) < 6 ? 1u : 0u;
})

// prop_reference_get_state(r3 reference) -> its perception record's state
// (+4), or its prop's own (+84).
H3_REPLACE_INT(820BF508, prop_reference_get_state, {
    uint32_t reference = Element(ctx, tls::kPropReferences, ctx.r3.u32, 60), record = Perception(ctx, reference);
    return record != 0 ? record + 4 : Element(ctx, 144, Load32(reference + 12), 196) + 84;
})

// vehicle_contact_object_get(r3 vehicle) -> the object its physics (s16
// +336, kind +116, where by the kind's table) touches, or NONE.
H3_REPLACE_INT(820BF570, vehicle_contact_object_get, {
    constexpr uint32_t kPhysicsKinds = 0x8279D458;  // lis -32134 - 11176: 300 bytes each
    uint32_t data = Data(ctx, ctx.r3.u32), physics = data + uint32_t(Short(data + 336)), kind = Load32(physics + 116);
    if (kind > 2)
        return std::nullopt;  // the original reads through null
    uint32_t contact = physics + Load32(kPhysicsKinds + kind * 300 + 28);
    return Load8(contact + 193) != 0 && Load32(contact + 176) != kNone && Load16(contact + 186) < 0x8000 ? Load32(contact + 180)
                                                                                                       : kNone;
})

// Behavior results by the target: -2 (done) for a target of kind 1, else -1
// (go on). Two of them, the same.
H3_REPLACE_INT(820BF608, behavior_result_by_target, { return TargetIsKind1(ctx) ? uint32_t(-2) : kNone; })
H3_REPLACE_INT(820BF770, behavior_result_by_target_2, { return TargetIsKind1(ctx) ? uint32_t(-2) : kNone; })

// actor_conversation_priority_get(r3 actor, r5 optional s16 state) -> 3
// when its conversation (+2692, TLS 148, 392 bytes) is in that state (s16
// +2; 0 without one given), else 0.
H3_REPLACE_INT(820BF678, actor_conversation_priority_get, {
    uint32_t conversation = Load32(Actor(ctx) + 2692);
    if (conversation == kNone)
        return 0;
    int32_t wanted = ctx.r5.u32 != 0 ? Short(ctx.r5.u32) : 0;
    return Short(Element(ctx, 148, conversation, 392) + 2) == wanted ? 3u : 0u;
})

// actor_follow_priority_get(r3 actor) -> 3 with a leader to follow (u16
// +1376 == 3, +1364, +1360, u16 +1374), on foot (+904) and nothing else to
// do (+2688, u16 +2054), else 0.
H3_REPLACE_INT(820BF6F0, actor_follow_priority_get, {
    uint32_t actor = Actor(ctx);
    bool follows = Load16(actor + 1376) == 3 && Load32(actor + 2688) == kNone && Load32(actor + 1364) != kNone
        && Load32(actor + 1360) != kNone && Load16(actor + 1374) != 0xFFFF && Load32(actor + 904) == kNone
        && Load16(actor + 2054) == 0;
    return follows ? 3u : 0u;
})

// behavior_wait_for_path(r3 actor, r4 state) -> -1 while it has to (byte
// +38) and the path (u16 +1828) is in state 2, else -2.
H3_REPLACE_INT(820BF960, behavior_wait_for_path, {
    return Load8(ctx.r4.u32 + 38) != 0 && Load16(Actor(ctx) + 1828) == 2 ? kNone : uint32_t(-2);
})
