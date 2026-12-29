// Where an AI character looks: its body, its head and its weapon can each point into another direction.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820B3838, actor_get_posture);
H3_GAME_FUNCTION(820BCF00, actor_get_vision_cosines);
H3_GAME_FUNCTION(8211FC98, unit_set_emotion);
H3_GAME_FUNCTION(821963B0, actor_get_direction_to_goal);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(8254F8B0, actor_tell_unit_alertness);
H3_GAME_FUNCTION(82568568, directions_are_within);
H3_GAME_FUNCTION(825689B8, actor_recent_target_remember);
H3_GAME_FUNCTION(82568A60, actor_choose_interesting_object);  // actor_choose_liked_object
H3_GAME_FUNCTION(825690D8, actor_look_around);
H3_GAME_FUNCTION(825694C8, actor_may_throw_grenade);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;
}

// Decides in which directions an AI character's body, weapon and head point in this step of the game: at the enemy, along its way, or at something
// interesting. The weapon may only turn as far away from the body as the character's kind allows.
//   In:  r3 the character {.., +20 its body, .., +768 (short) how alert, 4 and more in a fight, +940 forward, .., +1512 (short) how much it wants to
//        look at +1516, .., +1536 (short) the same for its head and +1540, .., +1720 bits, .., +2192 (short) the same for +2196, for a short time
//        only: +2194 (short) how many steps still}
//   Out: +2272 where the body points, +2284 the weapon, +2296 the head, and the same for the body itself at +2640, +2652 and +2664; r3 is a leftover,
//        which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820BC0D8, actor_update_looking, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kActorSize = 2700, kPostureKinds = 0x820239E8, kPostureSize = 20;
    constexpr uint32_t kNarrow = 0x8202974C, kEmotionSeconds = 0x82022C0C;  // cosine of 45 degrees; 2.5
    constexpr uint32_t kForward = 940, kBits = 1720, kBody = 2272, kWeapon = 2284, kHead = 2296;
    constexpr uint32_t kIdleSteps = 2220, kIdleHeadSteps = 2224, kIdleTarget = 2228, kIdleHeadTarget = 2248;
    constexpr uint32_t kShortInterest = 2192, kShortSteps = 2194, kShortTarget = 2196;
    constexpr uint32_t kInterest = 1512, kTarget = 1516, kHeadInterest = 1536, kHeadTarget = 1540;
    enum : uint32_t  // the character's bits
    {
        kGoes = 0x1,
        kAimsAnyway = 0x2,
        kLooksAlongWay = 0x200,
        kAims = 0x400,
        kWeaponIsUp = 0x800
    };
    enum : uint32_t  // what a direction is for
    {
        kForMovingBody = 1,
        kForEyes = 2,
        kForWeapon = 3
    };
    const uint32_t actor = ctx.r3.u32, data = TlsElement(ctx, kActors, actor, kActorSize), bitsAt = data + kBits, forward = data + kForward;
    GuestFrame frame(ctx, base, 240);
    const uint32_t looksAtPlace = frame.Address(0), bodyCosine = frame.Address(4), bodyWay = frame.Address(8), way = frame.Address(24);
    const uint32_t place = frame.Address(48);
    const double zero = Real(kZero);
    Store8(looksAtPlace, 0);
    const auto Alert = [&] { return Short(data + 768); };
    const auto HasBits = [&](uint32_t bits) { return (Load32(bitsAt) & bits) != 0; };
    const auto MoveOf = [&] {  // how its body moves now
        const uint32_t body = Data(ctx, Load32(data + 20));
        return Load32(body + uint32_t(Short(body + 358)));
    };

    // Is it behind a corner? 0 no, 1 it looks out, 2 it hides
    const uint32_t posture = Call(ctx, base, actor_get_posture, actor);
    const uint32_t cover = posture != 0 ? Load32(kPostureKinds + posture * kPostureSize) : 0;
    for (uint32_t field : {kIdleSteps, kIdleHeadSteps})
    {
        const double left = double(float(int32_t(Load32(data + field) - 1)));
        Store32(data + field, uint32_t(objects::TruncateToInt32(left > zero ? left : zero)));
    }
    Call(ctx, base, actor_choose_interesting_object, actor);
    Copy(data + kWeapon, forward, 12);
    Copy(data + kHead, forward, 12);

    // The direction to something that the character wants to look at
    const auto Find = [&](uint32_t target, uint32_t purpose, uint32_t to) {
        const bool forEyes = purpose == kForEyes;
        return True(Call(ctx, base, actor_get_direction_to_goal, target, actor, purpose, 0u, to, forEyes ? looksAtPlace : 0,
            forEyes ? place : 0));
    };
    // The same for looking around without any reason
    const auto MayLookAround = [&](uint32_t withWeapon) { return True(Call(ctx, base, actor_may_throw_grenade, actor, withWeapon)); };
    const auto LookAround = [&](uint32_t withHead, uint32_t how) {
        return True(Call(ctx, base, actor_look_around, actor, bodyWay, withHead, how, way, withHead != 0 ? looksAtPlace : 0,
            withHead != 0 ? place : 0));
    };
    const auto PointWeapon = [&] {
        Copy(data + kWeapon, way, 12);
        Store32(bitsAt, Load32(bitsAt) | kWeaponIsUp);
    };

    if (True(Call(ctx, base, actor_get_vision_cosines, actor, bodyWay, bodyCosine, way, frame.Address(28))))
    {
        const bool hasShort = Short(data + kShortSteps) > 0;  // there is something that it looks at for a short time only
        bool looksAround = false, usedShort = false;
        Copy(bodyWay, forward, 12);

        // The body: along the way, or (in no special posture) at something
        if (HasBits(kLooksAlongWay) && (ShiftBit(MoveOf()) & 0x93) != 0)
        {
            bool isFound = false;
            if (posture == 0)
            {
                if (hasShort && Short(data + kShortInterest) >= 2)
                    isFound = usedShort = Find(data + kShortTarget, kForMovingBody, bodyWay);
                else if (const int32_t interest = Short(data + kInterest); interest == 3 || interest == 4)
                    isFound = Find(data + kTarget, kForMovingBody, bodyWay);
            }
            if (!isFound)
                Copy(bodyWay, forward, 12);
            Store32(bitsAt, Load32(bitsAt) & ~kLooksAlongWay);
            Copy(data + kBody, bodyWay, 12);
        }

        // The weapon
        bool hasWay = false, atAnyAngle = false, isHeldLow = false;
        const auto LookAroundWithWeapon = [&] {
            if (!MayLookAround(1) || !LookAround(0, 1))
                return;
            if (!HasBits(kGoes))
                atAnyAngle = true;
            looksAround = hasWay = true;
        };
        const auto FindWeaponWay = [&] {
            if (Short(data + 2342) > 0 && Load16(data + 2314) == 2 && Load8(data + 1638) == 0)
            {
                // It shoots: the direction is known already
                Copy(way, data + 2392, 12);
                Call(ctx, base, vector3d_normalize, way);
                hasWay = ctx.f1.f64 > zero;
                return;
            }
            const int32_t interest = Short(data + kInterest), shortInterest = Short(data + kShortInterest);
            if (hasShort && (shortInterest >= 2 || (shortInterest == 1 && interest < 4)))
            {
                if (Find(data + kShortTarget, kForWeapon, way))
                    hasWay = atAnyAngle = usedShort = true;
                return;
            }
            switch (interest)
            {
            case 2:
                if (Find(data + kTarget, kForWeapon, way))
                {
                    hasWay = true;
                    return;
                }
                [[fallthrough]];
            case 0:
            case 3:
                if (Alert() >= 4 && HasBits(kGoes))
                {
                    // In a fight it looks where it goes: a target without anything means that
                    for (uint32_t i = 0; i < 20; i += 4)
                        Store32(place + i, 0);
                    if (Find(place, kForWeapon, way))
                        hasWay = atAnyAngle = true;
                    return;
                }
                [[fallthrough]];
            case 1:
                LookAroundWithWeapon();
                return;
            case 4:
                if (!Find(data + kTarget, kForWeapon, way))
                    return;
                hasWay = true;
                if (cover == 1)
                {
                    isHeldLow = true;
                    Store32(bodyCosine, Load32(kNarrow));
                }
                return;
            default:
                return;
            }
        };
        FindWeaponWay();
        const auto IsPossible = [&] {
            if (!hasWay)
                return false;
            if (HasBits(kLooksAlongWay) || atAnyAngle || (posture == 0 && HasBits(kAimsAnyway)))
                return true;
            ctx.f1.f64 = Real(bodyCosine);
            return True(Call(ctx, base, directions_are_within, 0u, forward, way, uint32_t(Load8(data + 825))));
        };
        if (IsPossible())
            PointWeapon();
        else if (isHeldLow)
        {
            // It has to raise the weapon first
            if (!True(Call(ctx, base, unit_has_active_stimulus, Load32(data + 20))))
                Call(ctx, base, actor_tell_unit_alertness, actor);
            PointWeapon();
        }
        else if (MayLookAround(1) && LookAround(0, 2))
        {
            looksAround = true;
            PointWeapon();
        }
        else if (!hasWay)
        {
            Store32(bitsAt, Load32(bitsAt) & ~kWeaponIsUp);
            Copy(data + kWeapon, data + kBody, 12);
        }

        // The head
        const auto FindHeadWay = [&] {
            if (hasShort && (Short(data + kInterest) < 4 || Short(data + kShortInterest) >= 2))
            {
                if (!Find(data + kShortTarget, kForEyes, way))
                    return false;
                usedShort = true;
                return true;
            }
            const uint32_t interest = uint32_t(int32_t(Short(data + kHeadInterest)));
            if (interest == 2)
                return Find(data + kHeadTarget, kForEyes, way);
            if (interest > 2)
                return false;
            const bool isBusy = Short(data + kInterest) >= 4 || Short(data + 1178) >= 5 || (Alert() >= 4 && HasBits(kGoes));
            if (isBusy || !MayLookAround(0))
            {
                Copy(way, data + kWeapon, 12);  // the same as the weapon
                return true;
            }
            if (!LookAround(1, 0))
                return false;
            looksAround = true;
            return true;
        };
        const bool hasHeadWay = FindHeadWay();
        Copy(data + kHead, hasHeadWay ? way : forward, 12);
        if (!looksAround)
        {
            // It waits a second before it looks around again, beginning with straight ahead
            constexpr uint32_t kDirection = 5;
            const double ticks = double(float(Short(TlsSlot(ctx, kGameTime) + 4)));
            const uint32_t steps = uint32_t(int32_t(int16_t(objects::TruncateToInt32(Single(ticks + Real(kHalf))))));
            Store32(data + kIdleSteps, steps);
            Store32(data + kIdleHeadSteps, steps);
            for (uint32_t target : {kIdleTarget, kIdleHeadTarget})
            {
                Store32(data + target, kDirection);
                Copy(data + target + 4, forward, 12);
            }
        }
        constexpr uint32_t kProp = 7;  // a target that is somebody
        if (usedShort && Load32(data + kShortTarget) == kProp)
            Call(ctx, base, actor_recent_target_remember, actor, Load32(data + kShortTarget + 4));
    }

    // A body on the ground never points up or down
    if (Load8(data + 825) == 0)
        if (const uint32_t move = MoveOf(); move != 7 && move != 8)
        {
            StoreFloat(data + kBody + 8, zero);
            Call(ctx, base, vector3d_normalize, data + kBody);
            if (ctx.f1.f64 == zero)
                Copy(data + kBody, forward, 12);
        }

    // Two things that end after a while: what it looks at for a short time, and the look on its face
    const auto CountDown = [&](uint32_t field) {
        if (Short(data + field) <= 0)
            return false;
        Store16(data + field, Load16(data + field) - 1);
        return Short(data + field) <= 0;
    };
    if (CountDown(kShortSteps))
        Store16(data + kShortInterest, 0);
    if (CountDown(2310))
    {
        ctx.f1.f64 = Real(kOne);
        ctx.f2.f64 = Real(kEmotionSeconds);
        Call(ctx, base, unit_set_emotion, Load32(data + 20), kNone);
    }

    // Tell the body
    constexpr uint32_t kBodyBits = 2616;
    Copy(data + 2640, data + kBody, 12);
    Copy(data + 2652, data + kWeapon, 12);
    Copy(data + 2664, data + kHead, 12);
    Store32(data + kBodyBits, HasBits(kAims) ? Load32(data + kBodyBits) | 8 : Load32(data + kBodyBits) & ~8u);
    if (Load8(looksAtPlace) != 0)
    {
        Store32(data + kBodyBits, Load32(data + kBodyBits) | 0x8000);
        Copy(data + 2676, place, 12);
    }
    const uint32_t behavior = Load32(data + 2596);  // 138 fall_sleep, 139
    const bool isAwake = Short(data + 770) >= 2 || Alert() >= 4 || behavior == 138 || behavior == 139;
    Store16(data + 2612, isAwake ? 0 : 1);
    return Load32(data + kHead + 4);  // what the original leaves there
})
