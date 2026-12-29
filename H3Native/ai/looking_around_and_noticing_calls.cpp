// An AI character looks around: what does it know about the others, whom does it notice, whom does it forget? And a line test of the physics library.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_ai.h"

#include <cstdint>

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(820AEFB8, actor_update_senses);
H3_GAME_FUNCTION(820AF7D0, prop_reference_is_relevant);
H3_GAME_FUNCTION(820AF858, actor_call_out_traitor);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820AFA48, prop_reference_is_visible_target);
H3_GAME_FUNCTION(820AFAF0, prop_reference_get_visibility_record);
H3_GAME_FUNCTION(820AFB40, actor_get_current_weapon_properties);
H3_GAME_FUNCTION(820AFF38, object_aim_state_get);
H3_GAME_FUNCTION(820B2590, actor_update_prop);
H3_GAME_FUNCTION(820C7FD0, prop_ref_clear);
H3_GAME_FUNCTION(820D1A18, actor_update_knowledge);
H3_GAME_FUNCTION(820D1C58, actor_damage_or_copy);
H3_GAME_FUNCTION(8211FD90, actor_know_target_for_sure);  // actor_note_target_seen
H3_GAME_FUNCTION(825018A0, actor_forget_prop);
H3_GAME_FUNCTION(82562880, actor_choose_followed_targets);
H3_GAME_FUNCTION(82563240, actor_update_danger);
H3_GAME_FUNCTION(825642A8, actor_get_noticing_speed);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;
}

// An AI character goes through all that it knows about others, once in each step of the game: how well each is noticed, who becomes known, and who
// is forgotten. Because looking takes long, in each step it only looks at one of them closely, and brings one other up to date; who has waited
// longest comes first.
//   In:  r3 the character {.., +14 (bool) it can see, .., +61 (bool) choose whom it follows closely, .., +88 and +90 (shorts) how long the longest
//        waited for the two, +100 the first it knows about (prop), .., +1188 (short) bits, +1196 the prop of its target}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820AE780, actor_perception_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    // For each kind of prop: {.., +2 (short) how much its waiting counts per step, .., +6 (short) it isn't known at once, ..}
    constexpr uint32_t kKindSize = 16;
    constexpr uint32_t kActorSize = 2700, kPropSize = 60, kTrackingSize = 256, kTargetSize = 196, kSight = 116;
    constexpr uint32_t kThird = 0x820340AC, kShortTime = 0x82026484, kLongTime = 0x82022850;  // 1.5 and 10 seconds
    constexpr int32_t kTargetIsFirst = 25;
    enum : int32_t  // how well it is known
    {
        kUnknown = 0,
        kNew = 1,
        kKnown = 2,
        kLost = 3,
        kSuspected = 4
    };
    const uint32_t actor = ctx.r3.u32, data = TlsElement(ctx, kActors, actor, kActorSize);
    GuestFrame frame(ctx, base, 368);
    const uint32_t originAt = frame.Address(16), other = frame.Address(48), eyes = frame.Address(112);
    const double zero = Real(kZero), one = Real(kOne);

    if (Load8(data + 61) != 0)
        Call(ctx, base, actor_choose_followed_targets, actor);
    Call(ctx, base, actor_update_danger, actor);

    uint32_t longestLook = 1, longestUpdate = 1;     // how long the others have waited
    bool hasLooked = false, hasUpdated = false;      // it was somebody's turn
    for (uint32_t prop = Load32(data + 100), next = kNone; prop != kNone; prop = next)
    {
        const uint32_t known = TlsElement(ctx, kProps, prop, kPropSize);
        const auto KindField =
            [&](uint32_t field) { return Load16(kKnowledgeKinds + uint32_t(int32_t(int8_t(Load8(known + 2)))) * kKindSize + field); };
        const auto Stage = [&] { return int32_t(int8_t(Load8(known + 28))); };
        // How well the actor notices it now (the left half of a byte): above 0 it does
        const auto Notices = [&] { return int32_t(int8_t(Load8(known + 30))) >> 4; };
        // What it remembers about how well it could be seen, or 0
        const auto Sight = [&]() -> uint32_t {
            const uint32_t tracking = Load32(known + 20);
            return tracking != kNone ? TlsElement(ctx, kTrackings, tracking, kTrackingSize) + kSight : 0;
        };
        const auto IsTarget = [&] { return prop == Load32(data + 1196); };
        const auto WaitOn = [&](uint32_t field) {
            Store16(field, KindField(2) + Load16(field));
            if (IsTarget())
                Store16(field, Load16(field) + kTargetIsFirst);
        };
        next = Load32(known + 36);
        if (const uint32_t left = Load8(known + 7); left != 0)
        {
            Store8(known + 7, left - 1);
            if (left == 1)
            {
                Store8(known + 6, 0xFF);
                Store8(known + 31, Load8(known + 31) | 8);
            }
        }
        if (const uint32_t sight = Sight(); sight != 0)
        {
            if (Short(sight + 120) > 0)
                Store16(sight + 120, Load16(sight + 120) - 1);
            if (Notices() < 1)
                Store16(sight + 10, 0);
            else if (Short(sight + 10) < 32767)
                Store16(sight + 10, Load16(sight + 10) + 1);
        }

        // Is it this one's turn to be looked at, or to be brought up to date?
        bool mustUpdate = false, mustLook = false;
        if (True(Call(ctx, base, prop_reference_is_relevant, known)))
        {
            if (!hasLooked && Load8(data + 14) != 0 && Short(known + 32) >= Short(data + 88))
            {
                Store16(known + 32, 0);
                mustUpdate = mustLook = hasLooked = true;
            }
            else
                WaitOn(known + 32);
            if (Short(known + 32) > int16_t(longestLook))
                longestLook = Load16(known + 32);
        }
        const int32_t stageBefore = Stage();
        const bool isActive = stageBefore >= kNew && (stageBefore <= kKnown || int8_t(Load8(known + 29)) > 0);
        if (isActive)
        {
            if (!hasUpdated && Short(known + 34) >= Short(data + 90))
            {
                mustUpdate = hasUpdated = true;
                Store16(known + 34, 0);
            }
            else
                WaitOn(known + 34);
        }
        else
            Store16(known + 34, 0);
        if (IsTarget())
            mustUpdate = true;
        if (mustUpdate)
        {
            Call(ctx, base, object_aim_state_get, Load32(known + 16), other);
            mustUpdate = True(Call(ctx, base, actor_damage_or_copy, actor, other + 12, eyes));
            if (mustUpdate && mustLook)
                Call(ctx, base, actor_update_senses, actor, prop, eyes, other);
        }

        const auto Update = [&](uint32_t inAnyCase) { return True(Call(ctx, base, actor_update_knowledge, actor, prop, inAnyCase)); };
        const auto KnowForSure = [&] { Call(ctx, base, actor_know_target_for_sure, actor, prop, 0u); };
        const auto CanBeTarget = [&] { return True(Call(ctx, base, prop_reference_is_visible_target, known)); };
        const auto Forget = [&] { Call(ctx, base, prop_ref_clear, actor, prop); };
        const auto LoseAndForget = [&] {
            Call(ctx, base, actor_forget_prop, actor, prop);
            Forget();
        };
        // The better it is noticed, the sooner it is recognized: adds this step's part, and tells whether it is enough
        const auto IsRecognized = [&] {
            Call(ctx, base, actor_get_noticing_speed, actor, prop, uint32_t(int32_t(int8_t(Load8(known + 29)))));
            const double sum = Single(ctx.f1.f64 + Real(known + 24));
            StoreFloat(known + 24, sum);
            return !(sum < one);
        };
        const auto HandleStage = [&] {
            switch (Stage())
            {
            case kUnknown:
            {
                const uint32_t target = TlsElement(ctx, kTargets, Load32(known + 12), kTargetSize);
                if (Load16(target + 4) == 1 && KindField(6) == 0)
                {
                    Update(1);
                    StoreFloat(known + 24, one);
                    return;
                }
                if (int8_t(Load8(known + 29)) > 0)
                {
                    if (!IsRecognized())
                        return;
                    if (Update(Notices() > 0 ? 1 : 0))
                    {
                        StoreFloat(known + 24, one);
                        return;
                    }
                }
                StoreFloat(known + 24, zero);
                return;
            }
            case kNew:
                if (Notices() != 0 || !True(Call(ctx, base, prop_reference_is_relevant, known)))
                    return;
                if (!CanBeTarget())
                    return Forget();
                {
                    const uint32_t sight = Sight();
                    Store8(known + 28, uint32_t(kKnown));
                    if (sight == 0)
                        return;
                    const double ticks = double(float(Short(TlsSlot(ctx, kGameTime) + 4)));  // in a second
                    Store16(sight + 120, uint32_t(objects::TruncateToInt32(Single(ticks * Real(kThird) + Real(kHalf)))));
                }
                return;
            case kKnown:
            {
                if (!CanBeTarget())
                    return LoseAndForget();
                if (Notices() > 0)
                {
                    Update(1);
                    return;
                }
                // Just out of sight: for a short time it is still clear where it is, unless it has moved more than 1
                const uint32_t sight = Sight();
                Call(ctx, base, object_get_origin, Load32(known + 16), originAt);
                if (sight != 0 && Load16(sight + 120) != 0)
                {
                    const uint32_t believed = Call(ctx, base, prop_reference_position, known);
                    const double x = Single(Real(believed + 4) - Real(originAt)), y = Single(Real(believed + 8) - Real(originAt + 4));
                    if (!(Single(y * y + Single(x * x)) > one))
                        return;
                }
                KnowForSure();
                return;
            }
            case kLost:
            {
                if (!CanBeTarget())
                    return LoseAndForget();
                constexpr uint32_t kHasSearched = 0x40;
                const uint32_t sight = Call(ctx, base, prop_reference_get_visibility_record, prop);
                if (sight != 0 && (Load16(sight) & kHasSearched) == 0)
                {
                    // It looks at the place where it was last for some time, longer with some weapons
                    const uint32_t bits = Load16(sight), weapon = Call(ctx, base, actor_get_current_weapon_properties, actor);
                    const double enough = Real(weapon != 0 && Real(weapon + 36) > zero ? kLongTime : kShortTime);
                    if (Short(sight + 100) >= 2 || Short(sight + 106) > 0)
                    {
                        Store16(sight + 106, Load16(sight + 106) + 1);
                        const double steps = double(float(Short(sight + 106)));
                        if (!(Single(Real(TlsSlot(ctx, kGameTime) + 8) * steps) < enough))
                            Store16(sight, bits | kHasSearched);
                    }
                }
                if (Notices() > 0)
                {
                    StoreFloat(known + 24, zero);
                    Store8(known + 28, uint32_t(kSuspected));
                    return;
                }
                if (sight == 0)
                    return;
                // Counts down until it is forgotten; the target is remembered longer
                const uint32_t faster = Load16(sight) >> 3 & 2;
                Store16(sight + 104, Load16(sight + 104) - (IsTarget() ? faster : faster | 1));
                if (Short(sight + 104) < 0)
                    LoseAndForget();
                return;
            }
            case kSuspected:
                if (Notices() == 0)
                {
                    KnowForSure();
                    StoreFloat(known + 24, zero);
                }
                else if (IsRecognized())
                    Update(1);
                return;
            default:
                return;
            }
        };
        HandleStage();
        if (mustUpdate)
            Call(ctx, base, actor_update_prop, actor, prop, eyes, other, 0u);
        if (Stage() >= kNew)
            Call(ctx, base, actor_call_out_traitor, actor, prop);
        if (Short(known + 34) > int16_t(longestUpdate))
            longestUpdate = Load16(known + 34);
    }

    // Has the target been out of reach for a while?
    const uint32_t target = Load32(data + 1196);
    const uint32_t sight = target != kNone ? Call(ctx, base, prop_reference_get_visibility_record, target) : 0;
    if (sight != 0 && Short(sight + 2) >= 6)
        Store16(data + 1188, Load16(data + 1188) | 1);
    Store16(data + 90, longestUpdate);
    Store16(data + 88, longestLook);
    return target != kNone ? sight : kNone;
})

// Asks a shape of the physics library whether a line hits it.
//   In:  r5 the line; r6 the shape {its functions, ..}
//   Out: r3 is what the shape's function gives; how far away the hit is isn't handed on
// (name unconfirmed)
H3_REPLACE_INT(820B0A50, shape_is_hit_by_line, {
    const uint32_t line = ctx.r5.u32, shape = ctx.r6.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t hit = frame.Address(0);  // {.., +16 how far, 1 = the whole line, +20 which part, .., +32, .., +64 how deep in parts of parts}
    Store32(hit + 16, Load32(kOne));
    Store32(hit + 20, kNone);
    Store32(hit + 64, 0);
    Store32(hit + 32, kNone);
    CallMethod(ctx, base, shape, 0, line, hit);
    return ctx.r3.u32;
})
