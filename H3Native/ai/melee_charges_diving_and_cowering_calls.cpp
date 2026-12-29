// Functions for the AI: how its characters run or leap at an enemy to hit it, throw themselves out of the way of a danger, and cower.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/speech_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AE510, actor_get_current_weapon);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B33D8, actor_update_own_location);
H3_GAME_FUNCTION(820B4560, actor_has_weapon_that_shoots);
H3_GAME_FUNCTION(820B4630, actor_get_charge_properties);
H3_GAME_FUNCTION(820B47C8, prop_is_attached);
H3_GAME_FUNCTION(820B4F70, actor_key_slot_set);
H3_GAME_FUNCTION(820B67E0, actor_behavior_choose_child);
H3_GAME_FUNCTION(820C1188, target_find_way_place);
H3_GAME_FUNCTION(820C21D8, actor_unit_has_equipment_with_ai_type);
H3_GAME_FUNCTION(820C2288, actor_test_danger);
H3_GAME_FUNCTION(820C3490, actor_get_evasion_properties);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820C7AA0, actor_get_pathfinding_settings);
H3_GAME_FUNCTION(820CC3B8, shared_buffer_take);
H3_GAME_FUNCTION(820CD5F0, path_search_prepare);
H3_GAME_FUNCTION(820CD758, path_search_start);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(8210AB90, biped_get_collision_pill);
H3_GAME_FUNCTION(8211EAC8, destination_initialize);
H3_GAME_FUNCTION(82340750, aim_with_gravity);
H3_GAME_FUNCTION(82352F98, unit_speak);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(82501738, actor_squad_has_low_rank_member);
H3_GAME_FUNCTION(8250C960, shared_buffer_release);
H3_GAME_FUNCTION(82516AC0, actor_make_gesture);
H3_GAME_FUNCTION(8251E6D0, actor_cry);
H3_GAME_FUNCTION(8252AED8, actor_choose_side);
H3_GAME_FUNCTION(8252B278, actor_dive);
H3_GAME_FUNCTION(8252C398, actor_charge_follow_target);
H3_GAME_FUNCTION(8252CF50, actor_begin_charge);
H3_GAME_FUNCTION(825340C8, behavior_flee_wants);
H3_GAME_FUNCTION(825508C8, path_get_farthest_straight_place);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::ai::wishes::LookAtVector;
    namespace wishes = h3::native::ai::wishes;
    using namespace h3::native::vars;
    namespace behaviors = h3::native::behaviors;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kForwards = 0x8203AACC;   // {1, 0, 0}

    // The data of a tag, by its number
    uint32_t TagOf(uint32_t tag) { return Load32(Load32(kTagAddresses) + (tag & 0xFFFF) * 8 + 4); }

    // The game's random numbers: a new one between 0 and 1. Something can be added to it
    double Random(const PPCContext& ctx, double add = 0.0)
    {
        const uint32_t seedAt = TlsSlot(ctx, kRandomSeed), seed = Load32(seedAt) * 0x19660D + 0x3C6EF35F;
        Store32(seedAt, seed);
        return Single(double(seed >> 16) * Real(kRandomToUnit) + add);
    }

    // So many seconds, more or less, in ticks
    uint32_t RandomTicks(const PPCContext& ctx, double seconds)
    {
        const double perSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
        return uint32_t(ppc::Fctiwz(Single(seconds * perSecond + Real(kHalf))));
    }

    // May characters use a behavior now? See actor_update_allowed_behaviors
    bool IsAllowed(uint32_t behavior)
    {
        const uint32_t description = Load32(kBehaviorTable + behavior * 12), needed = Load32(kBehaviorMask);  // {.., +4 bits, +8 its kind, ..}
        return Load32(description + 8) != Load32(kBehaviorRound) && (Load32(description + 4) & needed) == needed &&
               (Load32(kBehaviorsAllowed + behavior / 32 * 4) >> behavior % 32 & 1) != 0;
    }

    // The character has nowhere to go any more
    void ClearGoal(PPCContext& ctx, uint8_t* base, uint32_t actor)
    {
        constexpr uint32_t kGoal = 1724;
        const uint32_t data = Actor(ctx, actor);
        Store8(data + 1836, 0);
        Store32(data + 1892, kNone);
        Store16(data + 1896, 0);
        Store16(data + 2012, 0);
        Store16(data + 2014, 0);
        Store16(data + 1828, 0);
        Call(ctx, base, destination_initialize, data + kGoal);
    }

    // A direction along the ground at an address, made 1 long; when it has none, where the character looks, or else forwards
    void MakeDirection(PPCContext& ctx, uint8_t* base, uint32_t direction, uint32_t data, uint32_t size)
    {
        Call(ctx, base, vector2d_normalize, direction);
        if (ctx.f1.f64 != Real(kZero))
            return;
        Copy(direction, data + 940, size);
        Call(ctx, base, vector2d_normalize, direction);
        if (ctx.f1.f64 == Real(kZero))
            Copy(direction, kForwards, size);
    }

    // How a character hits
    enum Hit : uint32_t { kInFront = 0, kBehind = 1, kSecondInFront = 2, kJumping = 3, kToTheLeft = 4, kToTheRight = 5 };

    // Lets a character hit in a direction (an address), and shout. The place for the action has 52 bytes
    void HitNow(PPCContext& ctx, uint8_t* base, uint32_t actor, uint32_t state, uint32_t action, uint32_t hit, uint32_t direction, uint32_t shout)
    {
        constexpr uint32_t kMelee = 43, kActionSize = 52;
        const uint32_t data = Actor(ctx, actor), way = action + 8;  // {which action, +4 (2 bytes) how, +6 (byte), +8 where to, ..}
        const uint64_t to = Load64(direction);
        for (uint32_t at = 0; at < kActionSize; at += 4)
            Store32(action + at, 0);
        Store16(action + 4, hit);
        Store64(way, to);
        Store8(action + 6, 1);
        Store32(action, kMelee);
        Store16(data + 1150, 0);
        MakeDirection(ctx, base, way, data, 8);
        if (!True(Call(ctx, base, object_submit_action, Load32(data + 20), action)))
            return;
        if (Load32(data + 20) != kNone)
            Call(ctx, base, unit_speak, Load32(data + 20), shout, kNone, 13u, 0u, 0u);
        Store8(state + 42, 1);
    }

    // How much something that moves gets away from somebody who looks at it: 0 it comes nearer, 1 it flees. The direction is given as three
    // numbers; "way" is where it moves to in a second
    double GetsAway(uint32_t way, double x, double y, double z)
    {
        const double wayX = Real(way), wayY = Real(way + 4), wayZ = Real(way + 8);
        const double speed = Single(std::sqrt(Single(wayZ * wayZ + Single(wayX * wayX + Single(wayY * wayY)))));
        if (!(speed > Real(kZero)))
            return Real(kZero);
        const double along = Single(x * wayX + Single(wayZ * z + Single(wayY * y)));
        return Single(Single(Single(along / speed) + Real(kOne)) * Real(kHalf));
    }
}

// The idea to throw oneself out of the way of a danger, such as a grenade or a vehicle. When there is no way out, the character may curl up
// instead, or run away.
//   In:  r3 the character
//   Out: r3 = kRetreat when it should run away next, else NONE
H3_REPLACE_INT(8252B4B0, impulse_dive, {
    enum DangerKind : int32_t { kKind1 = 1, kKind2 = 2, kKind3 = 3, kKind4 = 4 };  // (what they are isn't known; 3 is something that moves)
    constexpr uint32_t kVerySoon = 0x82033BC0, kFast = 0x8202A1A4, kLeastSeconds = 0x82024264;  // 0.25 seconds; 4 units per second; 5 seconds
    constexpr uint32_t kDivingWords = h3::native::cries::kDive, kCurlUp = 778, kWish = 19, kNoSide = 0xFFFF;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 128);
    // Those with this equipment don't need it, and drivers can't
    if (True(Call(ctx, base, actor_unit_has_equipment_with_ai_type, actor)) || Load32(data + 904) != kNone)
        return kNone;
    const uint32_t hurry = frame.Address(0), isInDanger = frame.Address(2), seconds = frame.Address(4), distance = frame.Address(8);
    const uint32_t direction = frame.Address(16);
    StoreFloat(seconds, Real(kZero));
    Store8(hurry, 0);
    ctx.f1.f64 = Real(kZero);
    if (!True(Call(ctx, base, actor_test_danger, actor, 0u, 0u, isInDanger, 0u, hurry, seconds)) || Load8(isInDanger) == 0)
        return kNone;
    const bool mustHurry = Load8(hurry) != 0;
    const int32_t kind = Short(data + 1220);
    uint32_t next = kNone;
    bool isDiving = false;

    // {.., +1224 (byte) it could dive, +1225 (byte) it could curl up}
    if (Load8(data + 1224) != 0)
    {
        const uint32_t side = frame.Address(2), isGood = frame.Address(0);
        const uint32_t isFar = Call(ctx, base, actor_choose_side, actor, side, distance, direction, isGood), chosen = Load16(side);
        const auto ShouldDive = [&] {
            if (kind < kKind1 || kind > kKind4)
                return false;
            if (kind != kKind4 && (True(isFar) || Load8(isGood) != 0))
                if (kind == kKind1 ? !(Real(seconds) > Real(kZero)) : Real(seconds) < Real(kVerySoon))
                    return true;
            return mustHurry;
        };
        if (chosen != kNoSide && ShouldDive())
        {
            ctx.f1.f64 = Real(distance);
            ctx.f2.f64 = Real(kZero);
            if (True(Call(ctx, base, actor_dive, actor, chosen, 0u, direction)))
            {
                // {.., +16 how likely it runs away afterwards, ..}
                const uint32_t evasion = Call(ctx, base, actor_get_evasion_properties, actor);
                Call(ctx, base, actor_cry, actor, kDivingWords);
                const uint32_t game = TlsSlot(ctx, kGame);
                const bool isOff = Load32(game + 16) == 1 && (Load32(game + 340) & 4) != 0;  // one of the campaign's settings
                if (evasion != 0 && !isOff && Real(evasion + 16) > Real(kZero) && Random(ctx) < Real(evasion + 16))
                    next = behaviors::kRetreat;
                isDiving = true;
            }
        }
    }
    if (!mustHurry || isDiving || Load8(data + 1225) == 0)
        return next;

    // It can't get away: curl up, unless the thing is too fast for that
    if (kind == kKind3)
    {
        const double x = Real(data + 1256), y = Real(data + 1260);
        if (!(Single(std::sqrt(Single(x * x + Single(y * y)))) < Real(kFast)))
            return next;
    }
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(direction + i, Single(Real(data + 1244 + i) - Real(data + 856 + i)));
    if (True(Call(ctx, base, actor_make_gesture, actor, kCurlUp, 0u, direction)) || !IsAllowed(behaviors::kRangedTurtle))
        return next;
    const double wait = Single(Random(ctx) * Real(kFast) + Real(kLeastSeconds));  // 5 to 9 seconds
    Call(ctx, base, actor_key_slot_set, actor, kWish, uint32_t(int32_t(int16_t(RandomTicks(ctx, wait)))), 3u);
    return next;
})

// What does a character that cowers do next? It looks for a place where its enemy can't see it. When it is brave again it stops.
//   In:  r3 the character; r4 (2 bytes) how deep this behavior is in the others; r5 passed on
//   Out: r3 = 2 it goes on, else what it does next, see actor_behavior_choose_child
H3_REPLACE_INT(82532330, behavior_cower_decide, {
    constexpr uint32_t kGoesOn = 2, kWords = h3::native::cries::kCower, kSearchSize = 36, kProblemSize = 76;
    constexpr uint32_t kTwoSeconds = 0x820242D8, kDepths = 314;
    const uint32_t actor = ctx.r3.u32, depth = ctx.r4.u32, last = ctx.r5.u32, data = Actor(ctx, actor);
    const int32_t level = int16_t(depth);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 288);
    // This behavior's own data {.., +36 and +38 (2 bytes) ticks until something, +40 until it says something, +42 (byte) it has a place,
    // +44 the place, ..}
    const uint32_t state = level >= 0 && level < 8 ? data + uint32_t(Short(data + (uint32_t(level) + kDepths) * 2)) + 116 : 0;
    Store8(data + 1628, 1);
    for (const uint32_t timer : { state + 36, state + 38 })
        if (Short(timer) > 0)
            Store16(timer, uint32_t(Short(timer) - 1));

    if (const uint32_t enemy = Load32(data + 1204); Load8(data + 60) != 0 && enemy != kNone)
    {
        // Look for a way that leads away from the enemy
        const uint32_t properties = Call(ctx, base, character_get_movement_properties, Load32(data + 92)),
            known = TlsElement(ctx, kProps, enemy, 60);
        const uint32_t place = Call(ctx, base, prop_reference_position, known), search = Call(ctx, base, shared_buffer_take);
        const uint32_t searchAt = frame.Address(8), settings = frame.Address(32), problem = frame.Address(80);
        Store8(state + 42, 0);
        Store32(searchAt, search);
        if (int8_t(Load8(known + 28)) >= 1)
            Call(ctx, base, target_find_way_place, actor, Load32(data + 1204));
        Call(ctx, base, actor_get_pathfinding_settings, actor, settings);
        const uint32_t object = Load32(place + 68) != kNone ? Load32(place + 68) : Load32(known + 16);
        for (uint32_t at = 0; at < kProblemSize; at += 4)
            Store32(problem + at, 0);
        Store32(problem + 4, object);
        StoreFloat(problem, Real(properties + 4));
        Store8(problem + 69, 0);
        StoreFloat(problem + 64, Real(kZero));
        Store8(problem + 68, 1);
        Copy(problem + 12, place + 76, 16);
        Store32(problem + 28, Load32(place + 72));
        Store32(problem + 8, Load32(data + 20));
        Call(ctx, base, path_search_prepare, problem, search, 0u, 0u, settings, 0u);

        // It begins where the character is now
        Call(ctx, base, actor_update_own_location, actor);
        const uint32_t start = settings;  // the same place on the stack
        Copy(start, data + 920, 16);
        StoreFloat(start + 32, Real(kZero));
        Store32(start + 28, Load32(data + 936));
        Copy(start + 16, kZeroVector, 12);
        Copy(search + 80, start, kSearchSize);
        Store8(search + 116, 1);
        if (True(Call(ctx, base, path_search_start, search)))
            Store8(state + 42, Call(ctx, base, path_get_farthest_straight_place, search, data + 920, Load32(data + 936), frame.Address(0),
                state + 44));
        Call(ctx, base, shared_buffer_release, searchAt);
    }
    if (Load8(state + 42) != 0)
    {
        const uint32_t to = frame.Address(16);
        Call(ctx, base, ai_point_get_world_position, state + 44, to);
        LookAtVector(data, wishes::kAimsAndTurns, wishes::kPlace, to);
    }

    // Does it want to fight again? Then it goes away first
    uint32_t next = kNone;
    if (int16_t(Call(ctx, base, behavior_flee_wants, actor)) >= 3 && IsAllowed(behaviors::kFlee))
        next = behaviors::kFlee;
    else if (Load16(state + 36) == 0)
        next = Call(ctx, base, actor_behavior_choose_child, actor, depth, last);
    if (int16_t(next) != -1)
        return next;

    // It stays, and whimpers now and then, unless it is still speaking {.., +1022 (2 bytes) where the data of its voice is {.., +14}}
    const uint32_t unit = Data(ctx, Load32(data + 20));
    if (int8_t(Load8(unit + uint32_t(Short(unit + 1022)) + 14)) > 0)
        return kGoesOn;
    if (Short(state + 40) > 0)
    {
        Store16(state + 40, uint32_t(Short(state + 40) - 1));
        return kGoesOn;
    }
    Call(ctx, base, actor_cry, actor, kWords);
    Store16(state + 40, RandomTicks(ctx, Random(ctx, Real(kTwoSeconds))));
    return kGoesOn;
})

// Lets a character run at its enemy, and hit it when it is near enough. It foresees where the enemy will be.
//   In:  r3 the character; r4 the behavior's data {.., +36 until when, .., +42 (byte) it hits now, +43 (byte) done, +44 (byte) too late,
//        +45 (byte) it uses the second kind of hit, .., +68 (byte) it needs a way, +69 (byte) there is none, +70 (byte) the enemy is
//        attached to something, .., +72 (byte) it needn't look there, +73 (byte) bits: 1 only in front, 2 also behind, 4 also to the
//        sides, +74 and +76 (2 bytes) how many ticks a hit takes, and one with a jump, .., +80 and +84 how far each of them reaches}
//   Out: r3 = 1 it goes on, 0 it is over
H3_REPLACE_INT(8252C4E0, behavior_melee_charge_decide, {
    constexpr uint32_t kTooHigh = 0x82022B14, kTouching = 0x82022510;          // 0.75 of its height; 0.8
    constexpr uint32_t kLimitInFront = 0x82058A18, kLimitAround = 0x82000930;  // cosines of 114 and 135 degrees
    constexpr uint32_t kSide = 0x8202974C, kAhead = 0x82022160, kMinusOne = 0x82032938, kTwo = 0x820242D8;  // of 45 and 30 degrees
    constexpr uint32_t kFlies = 256, kShout = h3::native::cries::kMelee;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = ctx.r3.u32, state = ctx.r4.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 304);
    // {.., +12 how near it wants to be, +16 how far it follows, ..}
    const uint32_t properties = Call(ctx, base, actor_get_charge_properties, actor), enemy = Load32(data + 1196);
    const auto IsOver = [&] { return Load8(state + 43) != 0 || Load8(state + 44) != 0 || Load8(state + 69) != 0; };
    if (properties == 0 || IsOver() || enemy == kNone)
        return 0;
    const uint32_t known = TlsElement(ctx, kProps, enemy, 60);      // {.., +16 the object, .., +52 how far away}
    const uint32_t place = Call(ctx, base, prop_reference_position, known);  // {.., +4 where it is, .., +28 how it moves}
    double near = Real(properties + 12);
    const uint32_t time = TlsSlot(ctx, kGameTime), to = frame.Address(16), direction = frame.Address(32);
    const double now = ToReal(Load32(time + 12));
    Call(ctx, base, object_get_origin, Load32(known + 16), to);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(direction + i, Single(Real(to + i) - Real(data + 856 + i)));
    Call(ctx, base, vector3d_normalize, direction);
    const bool isHitting = Load8(state + 42) != 0;
    if (isHitting)
    {
        // It is done with a hit: begin another one, but not for longer than before
        const uint32_t isBusy = Call(ctx, base, unit_has_active_stimulus, Load32(data + 20));
        Store8(state + 69, 0);
        Store8(state + 43, True(isBusy) ? 0 : 1);
        if (!True(isBusy))
        {
            const double until = ToReal(Load32(state + 36));
            Call(ctx, base, actor_begin_charge, actor, state, 0u);
            Store8(state + 42, 0);
            Store32(state + 36, ToWhole(until));
            Store8(state + 43, 0);
        }
        ClearGoal(ctx, base, actor);
        return IsOver() ? 0 : 1;
    }
    // Does it take too long, or is the enemy too far away?
    if (Load8(data + 834) == 0)
    {
        const bool canShoot = True(Call(ctx, base, actor_has_weapon_that_shoots, actor));
        const double farthest = canShoot ? Real(kLargest) : Real(properties + 16);
        if (!canShoot && !True(Call(ctx, base, actor_squad_has_low_rank_member, actor)))
        {
            Store8(state + 44, 0);
            Store8(state + 68, 1);
        }
        else if (Real(known + 52) > farthest || !(now < ToReal(Load32(state + 36))))
            Store8(state + 44, 1);
        else
            Store8(state + 68, 1);
    }
    else
    {
        Store8(state + 44, 0);
        Store8(state + 68, 1);
    }

    // Can it reach the enemy at all?
    const uint32_t unit = Load32(data + 20), radius = frame.Address(0), length = frame.Address(8);
    const double above = std::fabs(Single(Real(data + 864) - Real(place + 12)));
    Call(ctx, base, biped_get_collision_pill, unit, to, length, radius);
    const double height = Single(Real(radius) * Real(kTwo) + Real(length));
    const bool flies = unit != kNone && (Load32(TagOf(Load32(Data(ctx, unit))) + 248) & kFlies) != 0;
    bool canHit = false, hits = false;
    if (!flies && above > Single(height * Real(kTooHigh)))
        near = Real(kZero);
    else if (!True(Call(ctx, base, unit_has_active_stimulus, unit)))
    {
        const uint32_t body = Data(ctx, unit);
        canHit = Load32(body + uint32_t(Short(body + 358))) == 0;
    }

    uint32_t hit = kNone;
    if (canHit)
    {
        const double distance = Real(known + 52), x = Real(direction), y = Real(direction + 4), z = Real(direction + 8);
        const uint32_t usual = Load8(state + 45) != 0 ? kSecondInFront : kInFront;

        // Near, but not in front: hit backwards or to a side
        const int32_t sides = int8_t(Load8(state + 73));
        if (distance < Real(properties + 12) && Load8(data + 896) == 0 && Load8(state + 45) == 0 && sides != 1)
        {
            const double lookX = Real(data + 940), lookY = Real(data + 944), lookZ = Real(data + 948);
            const double facing = Single(lookX * x + Single(lookZ * z + Single(lookY * y)));
            const bool canTurn = (sides & 4) != 0;
            if (facing < Real(canTurn ? kLimitAround : kLimitInFront))
            {
                if ((sides & 2) != 0)
                {
                    hit = kBehind;
                    StoreFloat(to, Single(x * Real(kMinusOne)));
                    StoreFloat(to + 4, Single(y * Real(kMinusOne)));
                    StoreFloat(to + 8, Single(z * Real(kMinusOne)));
                    hits = true;
                }
            }
            else if (facing < Real(kSide) && canTurn)
            {
                Copy(to, data + 940, 12);
                const double left = Single(z * Real(kZero) + Single(lookX * y + Single(-lookY * x)));
                hit = left > Real(kZero) ? kToTheLeft : kToTheRight;
                hits = true;
            }
        }
        if (!hits)
        {
            if (distance < Real(kTouching))
            {
                hit = usual;
                Copy(to, direction, 12);
                hits = true;
            }
            else if (Load16(data + 1828) == 2 && Load16(data + 1724) == 4 && Load32(data + 1728) == Load32(data + 1196))
            {
                // It has arrived at the enemy, where it went to
                hits = true;
                Copy(to, direction, 12);
                hit = usual == kInFront && Real(state + 84) > Real(kZero) ? kJumping : usual;
            }
            else
            {
                // Where will the enemy be when the hit arrives? What comes nearer needs no foresight
                const double getsAway = GetsAway(place + 28, x, y, z);
                const auto Foresee = [&](uint32_t ticks, uint32_t there) {
                    const double seconds = Single(Single(Single(double(Short(ticks))) * Real(time + 8)) * getsAway);
                    for (uint32_t i = 0; i < 12; i += 4)
                        StoreFloat(there + i, Single(Single(Real(place + 28 + i) * seconds + Real(place + 4 + i)) - Real(data + 856 + i)));
                };
                Foresee(state + 74, to);
                double there = Real(kZero);
                if (!(Single(Real(to + 4) * y + Single(Real(to) * x + Single(Real(to + 8) * z))) < Real(kZero)))
                {
                    Call(ctx, base, vector3d_normalize, to);
                    there = ctx.f1.f64;
                }
                if (there == Real(kZero))
                    Copy(to, direction, 12);
                if (there < Real(state + 80))
                {
                    hit = usual;
                    hits = true;
                }
                else if (Real(state + 84) > Real(kZero) && Load8(state + 45) == 0)
                {
                    // A hit with a jump reaches farther
                    const double farther = Real(state + 84);
                    Foresee(state + 76, direction);
                    Call(ctx, base, vector3d_normalize, direction);
                    if (ctx.f1.f64 < farther)
                    {
                        hit = kJumping;
                        Copy(to, direction, 12);
                        hits = true;
                    }
                }
            }
        }
    }

    // It must look there
    if (hits && Load8(state + 72) == 0 && (hit == kInFront || hit == kSecondInFront || hit == kJumping))
    {
        const uint32_t along = frame.Address(8);
        Store64(along, Load64(to));
        Call(ctx, base, vector2d_normalize, along);
        if (ctx.f1.f64 > Real(kZero) &&
            Single(Real(data + 944) * Real(along + 4) + Single(Real(data + 940) * Real(along))) < Real(kAhead))
            hits = false;
    }
    if (hits)
        HitNow(ctx, base, actor, state, frame.Address(48), hit, to, kShout);
    ctx.f1.f64 = near;
    Call(ctx, base, actor_charge_follow_target, actor, state, 0u, state + 68, state + 69, state + 70);
    return IsOver() ? 0 : 1;
})

// Lets a character run at its enemy and leap at it, to hit it when it comes down there.
//   In:  r3 the character; r4 the behavior's data, as above {.., +40 (2 bytes) what it does next, .., +46 (byte) it is in the air, +47
//        (byte) it wants to leap, +48 and +50 (2 bytes) for how many ticks, +52 the direction, +60 and +64 how fast along the ground and
//        up}
//   Out: r3 = 1 it goes on, 0 it is over
H3_REPLACE_INT(8252D760, behavior_melee_leaping_charge_decide, {
    constexpr uint32_t kTouching = 0x82022510, kTwoSeconds = 0x820242D8, kThreeSeconds = 0x820242D4;  // 0.8; 2; 3
    constexpr uint32_t kALittle = 0x82042914, kLowest = 0x8203385C, kMeets = 0x820226CC;              // 0.03; 0.2; 0.7
    constexpr uint32_t kStraight = 0x8202215C;                                                       // cosine of 18 degrees: 0.95
    constexpr uint32_t kShout = h3::native::cries::kMeleeLeap, kFixedToSomething = 2;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = ctx.r3.u32, state = ctx.r4.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 336);
    // {.., +16 how far it follows, .., +28 and +32 from how far away it leaps, .., +40 and +44 how fast}
    const uint32_t properties = Call(ctx, base, actor_get_charge_properties, actor), enemy = Load32(data + 1196);
    const auto IsOver = [&] { return Load8(state + 43) != 0 || Load8(state + 44) != 0 || Load8(state + 69) != 0; };
    if (IsOver() || properties == 0 || enemy == kNone)
        return 0;
    const uint32_t known = TlsElement(ctx, kProps, enemy, 60);      // {.., +16 the object, .., +52 how far away}
    // {.., +4 where it is, .., +28 how it moves, .., +105 (byte) a guess}
    const uint32_t place = Call(ctx, base, prop_reference_position, known);
    if (Load32(known + 20) == kNone)
        return 0;
    const uint32_t tracking = TlsElement(ctx, kTrackings, Load32(known + 20), 256);
    if (tracking == 0)
        return 0;
    const uint32_t towards = tracking + 156, time = TlsSlot(ctx, kGameTime);  // a direction
    const auto Flag = [&](uint32_t at) { return Load8(state + at) != 0; };
    const uint32_t kHits = 42, kIsInAir = 46, kWantsToLeap = 47, unit = Load32(data + 20);
    const double near = Real(properties + 28);
    const bool isHitting = Flag(kHits);

    // Is the enemy too far away, or already so near that a usual charge is better?
    const bool runs = !isHitting && !Flag(kIsInAir) && !Flag(kWantsToLeap);
    const auto CanLeapOver = [&] { return Load8(place + 105) == 0 && !True(Call(ctx, base, prop_is_attached, Load32(data + 1196)))
        && !Flag(70); };
    double farthest = Real(kLargest);
    if (runs && (Load8(data + 834) != 0 || !True(Call(ctx, base, actor_has_weapon_that_shoots, actor))))
        farthest = Real(properties + 16);
    if (runs && Real(known + 52) > farthest && True(Call(ctx, base, actor_has_weapon_that_shoots, actor)))
        Store8(state + 44, 1);
    else
    {
        Store8(state + 68, 1);
        if (runs && Real(known + 52) < Real(properties + 28) && CanLeapOver())
        {
            Store16(state + 40, behaviors::kMeleeCharge);
            Store8(state + 44, 1);
        }
    }

    const uint32_t to = frame.Address(64), own = frame.Address(96), along = frame.Address(56);
    bool hits = false, beginsToLeap = false;
    if (isHitting)
        Store8(state + 43, unit != kNone && True(Call(ctx, base, unit_has_active_stimulus, unit)) ? 0 : 1);
    else if (!Flag(kWantsToLeap))
    {
        if (Real(known + 52) < Real(kTouching))
        {
            hits = true;
            Copy(to, towards, 12);
        }
        else
        {
            // Where will the enemy be when the hit arrives? What comes nearer needs no foresight
            const double x = Real(towards), y = Real(towards + 4), z = Real(towards + 8);
            const double ticks = Single(Single(double(Short(state + 74))) * GetsAway(place + 28, x, y, z)), seconds = Single(ticks * Real(time + 8));
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(to + i, Single(Single(Real(place + 28 + i) * seconds + Real(place + 4 + i)) - Real(data + 856 + i)));
            double distance = Real(kZero);
            if (!(Single(Real(to) * x + Single(z * Real(to + 8) + Single(y * Real(to + 4)))) < Real(kZero)))
            {
                Call(ctx, base, vector3d_normalize, to);
                distance = ctx.f1.f64;
            }
            if (distance == Real(kZero))
                Copy(to, towards, 12);

            if (Flag(kIsInAir))
            {
                if (Flag(72))
                {
                    if (distance < Real(state + 80))
                        hits = true;
                    else if (distance < Real(kZero))
                    {
                        // Do they fly past each other?
                        Call(ctx, base, object_get_velocities, unit, own, 0u);
                        const double otherX = Single(Real(place + 28) - Real(own)), otherY = Single(Real(place + 32) - Real(own + 4));
                        const double otherZ = Single(Real(place + 36) - Real(own + 8));
                        hits = Single(otherX * Real(to) + Single(otherZ * Real(to + 8) + Single(otherY * Real(to + 4)))) > Real(kMeets);
                    }
                }
                else
                {
                    // How far is it still when the hit arrives, as fast as the character flies?
                    Call(ctx, base, object_get_velocities, unit, own, 0u);
                    const double speed =
                        Single(Real(own) * Real(to) + Single(Real(own + 8) * Real(to + 8) + Single(Real(own + 4) * Real(to + 4))));
                    const double way = Single(speed * Single(double(Short(state + 74))));
                    if (-Single(way * Real(time + 8) - distance) < Real(kHalf))
                        hits = true;
                    else if (unit != kNone && Load8(ObjectEntry(ctx, unit) + 3) == 0 && Flag(kIsInAir) && Short(state + 50) > 0
                        && (Load16(Data(ctx, unit) + 1216) & kFixedToSomething) == 0)
                    {
                        // It has landed
                        if (Call(ctx, base, actor_get_current_weapon, actor) == kNone)
                            Store8(state + 44, 1);
                        else
                            hits = true;
                    }
                }
            }
            else if (distance < Real(properties + 28) && !True(Call(ctx, base, prop_is_attached, Load32(data + 1196))) && !Flag(70) &&
                Load8(place + 105) == 0)
                Store8(state + 44, 1);
            else if (distance < Real(properties + 32))
            {
                // Leap to where the enemy will be in two seconds
                const uint32_t direction = frame.Address(80), target = own, lowest = along, up = frame.Address(48), ahead = frame.Address(52);
                Copy(direction, place + 28, 12);
                StoreFloat(target, Single(Real(direction) * Real(kTwoSeconds) + Real(place + 4)));
                StoreFloat(target + 4, Single(Real(direction + 4) * Real(kTwoSeconds) + Real(place + 8)));
                StoreFloat(target + 8, Real(place + 12));
                const auto Aim = [&](double speed, uint32_t needed) {
                    ctx.f1.f64 = speed;
                    ctx.f2.f64 = Real(kOne);
                    Store32(frame.Address(4), direction);
                    Store32(frame.Address(12), 0);
                    Store32(frame.Address(20), 0);
                    Store32(frame.Address(28), 0);
                    Store32(frame.Address(36), up);
                    Store32(frame.Address(44), ahead);
                    return True(Call(ctx, base, aim_with_gravity, 0u, 0u, data + 856, target, needed, 0u, 0u, 0u));
                };
                bool canLeap = Aim(Real(properties + 40), lowest);
                if (!canLeap && Real(lowest) < Real(properties + 44))
                    canLeap = Aim(Single(Real(lowest) + Real(kALittle)), 0);
                if (const double upwards = Real(up); canLeap && upwards > Real(kLowest))
                {
                    MakeDirection(ctx, base, direction, data, 12);
                    beginsToLeap = true;
                    StoreFloat(state + 60, Real(ahead));
                    StoreFloat(state + 64, upwards);
                    Store8(state + kWantsToLeap, 1);
                    Store64(state + 52, Load64(direction));
                }
            }
        }

        // It must look there; in the air it is enough when the enemy isn't behind it
        if (Flag(kWantsToLeap) || (hits && !Flag(72)))
        {
            Store64(along, Load64(to));
            Call(ctx, base, vector2d_normalize, along);
            if (ctx.f1.f64 > Real(kZero) && Single(Real(data + 944) * Real(along + 4) + Single(Real(data + 940) * Real(along))) <
                                                Real(Flag(kIsInAir) ? kZero : kStraight))
            {
                hits = false;
                Store8(state + kWantsToLeap, 0);
            }
        }
        if (hits)
            HitNow(ctx, base, actor, state, frame.Address(112), kInFront, to, kShout);
    }

    // Does it take too long? Three seconds in the air are enough
    if (!Flag(kHits) && !Flag(kWantsToLeap))
    {
        if (Flag(kIsInAir))
        {
            const int32_t longest = ppc::Fctiwz(Single(Single(double(Short(time + 4))) * Real(kThreeSeconds) + Real(kHalf)));
            if (Short(state + 48) > longest)
                Store8(state + 44, 1);
        }
        else if (int32_t(Load32(time + 12)) >= int32_t(Load32(state + 36)))
            Store8(state + 44, 1);
    }
    ctx.f1.f64 = near;
    Call(ctx, base, actor_charge_follow_target, actor, state, 0u, state + 68, state + 69, state + 70);
    if (beginsToLeap)
        Store8(state + 69, 0);
    if (Flag(kHits) || Flag(kIsInAir) || Flag(kWantsToLeap))
        ClearGoal(ctx, base, actor);
    return IsOver() ? 0 : 1;
})
