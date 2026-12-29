// Functions for the AI: running somebody over with a vehicle, throwing grenades, which behaviors a character may use, what it may say,
// and whether it could see something from another place.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/speech_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209BB88, level_find_leaf_of_point);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209E788, structure_bsp_leaf_get_cluster_reference);
H3_GAME_FUNCTION(820AA658, objective_task_is_open);
H3_GAME_FUNCTION(820ADCF0, character_get_general_properties);
H3_GAME_FUNCTION(820AE098, object_or_carrying_vehicle);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820AFB40, actor_get_current_weapon_properties);
H3_GAME_FUNCTION(820AFF38, object_aim_state_get);
H3_GAME_FUNCTION(820B0178, objective_task_reference_valid);
H3_GAME_FUNCTION(820B01F0, line_of_sight_get);
H3_GAME_FUNCTION(820B3838, actor_get_posture);
H3_GAME_FUNCTION(820B47C8, prop_is_attached);
H3_GAME_FUNCTION(820B4F70, actor_key_slot_set);
H3_GAME_FUNCTION(820B6668, actor_get_vehicle_properties);
H3_GAME_FUNCTION(820BBF40, prop_reference_record_initialize);
H3_GAME_FUNCTION(820BEFB0, actor_get_current_grenade_properties);
H3_GAME_FUNCTION(820C3C40, prop_has_vehicle);
H3_GAME_FUNCTION(820C3EC0, actor_get_grenade_delay);
H3_GAME_FUNCTION(820C4510, actor_squad_task_recently_started);
H3_GAME_FUNCTION(820CB738, actor_get_squad_leader_relation);
H3_GAME_FUNCTION(820D4F60, ai_reference_search_begin);
H3_GAME_FUNCTION(820D5040, squad_actors_iterator_next);
H3_GAME_FUNCTION(8211E510, object_get_point);
H3_GAME_FUNCTION(8211EBA8, actor_set_destination);
H3_GAME_FUNCTION(823548E8, vehicle_find_driver_seat);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(82501738, actor_squad_has_low_rank_member);
H3_GAME_FUNCTION(82502E70, actor_end_waiting);
H3_GAME_FUNCTION(82502F20, actor_set_active_camouflage);
H3_GAME_FUNCTION(82503010, actor_unit_has_mark);
H3_GAME_FUNCTION(825054D0, actor_may_charge_with_vehicle);
H3_GAME_FUNCTION(82513B38, actor_notice_danger);
H3_GAME_FUNCTION(82514ED8, actor_notice_other);
H3_GAME_FUNCTION(82515F70, actor_stay_here);
H3_GAME_FUNCTION(8251AEF8, vehicle_seat_get_next_user);
H3_GAME_FUNCTION(8251E6D0, actor_cry);
H3_GAME_FUNCTION(825211A0, speech_kind_is_always_allowed);
H3_GAME_FUNCTION(8252F9E0, actor_sees_target_facing);
H3_GAME_FUNCTION(8252FAF8, actor_vehicle_lead_get);
H3_GAME_FUNCTION(8252FD48, actor_vehicle_range_get);
H3_GAME_FUNCTION(825530F0, actor_learn_about_object);
H3_GAME_FUNCTION(8256FF70, actor_try_throwing_grenade);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace behaviors = h3::native::behaviors;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kGoalSize = 104;         // a place to go to {.., +2 (2 bytes) bits, .., +40 how near is near enough, ..}
    constexpr uint32_t kRunsOver = 4;           // of a goal's bits: it doesn't stop there

    // The data of a tag, by its number
    uint32_t TagOf(uint32_t tag) { return Load32(Load32(kTagAddresses) + (tag & 0xFFFF) * 8 + 4); }

    // What an object is a part of: its parent, as long as it is fixed to that one
    uint32_t WholeOf(const PPCContext& ctx, uint32_t object)
    {
        constexpr uint32_t kIsPart = 1u << 26;
        while (object != kNone && (Load32(Data(ctx, object) + 4) & kIsPart) != 0)
            object = Load32(Data(ctx, object) + 16);
        return object;
    }

    // How many seconds ago something happened
    double SecondsSince(const PPCContext& ctx, uint32_t when)
    {
        const uint32_t time = TlsSlot(ctx, kGameTime);  // {.., +4 (2 bytes) ticks per second, +8 seconds per tick, +12 now}
        return Single(Single(double(int32_t(Load32(time + 12) - when))) * Real(time + 8));
    }

    // Is an object a character or a vehicle?
    bool IsUnit(uint32_t object)
    {
        constexpr uint32_t kUnits = 4099;  // one bit for each kind of object
        const uint32_t kind = uint32_t(int32_t(int8_t(Load8(object + 154)))) & 63;
        return kind < 32 && (1u << kind & kUnits) != 0;
    }
}

// Tells scripts how it goes with a task of the AI.
//   In:  r3 the task as an AI reference: its upper 3 bits are 5, then 13 bits which task, 16 bits which objective
//   Out: r3 = see State below, or NONE when it isn't a task of this level
H3_REPLACE_INT(82511AF8, ai_task_status, {
    enum State : uint32_t { kNotUsed = 0, kOccupied = 1, kOpen = 2, kClosed = 3, kOver = 4 };
    constexpr uint32_t kIsTask = 0xA0000000, kIsUsed = 32;
    const uint32_t reference = ctx.r3.u32, task = reference >> 16 & 0x1FFF;
    const int32_t objective = int16_t(reference);
    const uint32_t scenario = Load32(kScenario);  // {.., +1820 how many objectives, +1824 {.., +8 how many tasks, ..}, 20 bytes each}
    if ((reference & 0xE0000000) != kIsTask || objective < 0 || objective >= int32_t(Load32(scenario + 1820)) ||
        int32_t(task) >= int32_t(Load32(Load32(scenario + 1824) + uint32_t(objective) * 20 + 8)))
        return kNone;
    GuestFrame frame(ctx, base, 112);
    const uint32_t first = Load16(Load32(TlsSlot(ctx, tls::kObjectives) + 68) + uint32_t(objective) * 10 + 2);
    if ((Load16(TlsSlot(ctx, tls::kTaskRecords) + uint32_t(int32_t(int16_t(first + task))) * 56 + 10) & kIsUsed) == 0)
        return kNotUsed;

    // Has it somebody?
    const uint32_t search = frame.Address(16), isOver = frame.Address(0);
    Call(ctx, base, ai_reference_search_begin, reference, search);
    if (Call(ctx, base, squad_actors_iterator_next, search) != 0)
        return kOccupied;
    if (True(Call(ctx, base, objective_task_is_open, uint32_t(objective), task, 0u, 0u, isOver)))
        return kOpen;
    return Load8(isOver) != 0 ? kOver : kClosed;
})

// Lets a character react to having been hurt or attacked: it turns to where that came from, and its squad's task notes it.
//   In:  r3 the character; r5 bits: 2 it was serious; r6 who did it (what it knows about them), or NONE; r8 the direction in which the shot
//        flew, or 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82514A28, actor_react_to_attack, {
    constexpr uint32_t kIsSerious = 2, kShortest = 0x82033BC0, kMinusOne = 0x82032938;  // 0.25; -1
    constexpr uint32_t kTrackingSize = 256, kTargetSize = 196;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = ctx.r3.u32, bits = ctx.r5.u32, who = ctx.r6.u32, shot = ctx.r8.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 80);

    // Where did it come from? As the character knows about the attacker, or against the way the shot flew
    uint32_t known = 0, direction = 0;
    if (who != kNone)
    {
        known = TlsElement(ctx, kProps, who, 60);
        const uint32_t tracking = Load32(known + 20) != kNone ? TlsElement(ctx, kTrackings, Load32(known + 20), kTrackingSize) : 0;
        if (tracking != 0)
            direction = tracking + 156;
    }
    if (direction == 0 && shot != 0)
    {
        const double x = Real(shot), y = Real(shot + 4), z = Real(shot + 8);
        const double square = Single(z * z + Single(x * x + Single(y * y)));
        if (square > Real(kShortest))
        {
            const double scale = Single(Real(kMinusOne) / Single(std::sqrt(square)));
            direction = frame.Address(0);
            StoreFloat(direction, Single(x * scale));
            StoreFloat(direction + 4, Single(y * scale));
            StoreFloat(direction + 8, Single(z * scale));
        }
    }

    uint32_t result = actor;
    if ((bits & kIsSerious) != 0)
        result = Call(ctx, base, actor_key_slot_set, actor, 3u, 1u, 3u);
    // {.., +43 (byte) it is worth a reaction, ..}
    const auto IsImportant = [&] { return Load8(TlsElement(ctx, kTargets, Load32(known + 12), kTargetSize) + 43) != 0; };
    if ((known == 0 || IsImportant()) && Short(data + 768) < 4)
        result = Call(ctx, base, actor_notice_danger, actor, 2u, who, direction);
    if (known != 0 && IsImportant())
        return Call(ctx, base, actor_end_waiting, actor);
    return result;
})

// Tells which AI character is on its way to the driver's seat of a vehicle.
//   In:  r3: an object in the vehicle, or the vehicle
//        r4 team: the team that asks
//   Out: r3 = the character, or -1; also when there is no place for a driver
// (name unconfirmed)
H3_REPLACE_INT(8251B3B8, vehicle_get_next_driver, {
    const uint32_t team = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t vehicle = frame.Address(0);
    Store32(vehicle, kNone);
    // The place for the driver may be in another part of the vehicle
    const uint32_t seat = Call(ctx, base, vehicle_find_driver_seat, Call(ctx, base, object_or_carrying_vehicle, ctx.r3.u32), vehicle);
    if (Load32(vehicle) == kNone)
        return kNone;
    return Call(ctx, base, vehicle_seat_get_next_user, Load32(vehicle), uint32_t(int32_t(int16_t(seat))), team);
})

// Lets a character hear about something from another one on its side.
//   In:  r3 actor: the character
//        r4 other: the other one, or -1
//        r5 the what: {its kind, +4 who did it, +8 about whom}
//   Out: r3 = 1 when that is all that has to be done about it
// (name unconfirmed)
H3_REPLACE_INT(8251BC58, actor_hear_from_friend, {
    enum Kind : uint32_t { kNothing = 1, kNoted2 = 2, kSomebodyIsThere = 3, kNoted4 = 4, kDeath = 5 };
    const uint32_t actor = ctx.r3.u32, other = ctx.r4.u32, what = ctx.r5.u32;
    // Only from somebody of its own side
    if (other == kNone)
        return 0;
    GuestFrame frame(ctx, base, 48);
    const auto TeamOf = [&](uint32_t handle) { return uint32_t(int32_t(Short(Actor(ctx, handle) + 32))); };
    if (True(Call(ctx, base, teams_are_enemies, TeamOf(actor), TeamOf(other))))
        return 0;
    // Somebody is there: now it knows of them. Somebody died: it looks at who did that
    switch (Load32(what))
    {
        case kSomebodyIsThere:
            if (const uint32_t whom = Load32(what + 8); whom != kNone)
                Call(ctx, base, actor_learn_about_object, actor, whom, kNone, kNone, 0u, kNone, kNone, kNone);
            return 1;
        case kDeath: Call(ctx, base, actor_notice_other, actor, Load32(what + 4), other); return 1;
        case kNoted2:
        case kNoted4: return 1;
        default: return 0;
    }
})

// Tells whether a character is too busy for something: for more than a second, or with too many things.
//   In:  r3 the character {.., +2322 (2 bytes) for how many ticks, .., +2340 (2 bytes) how many}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8251E098, actor_is_too_busy, {
    const uint32_t data = Actor(ctx, ctx.r3.u32), ticksPerSecond = TlsSlot(ctx, kGameTime) + 4;
    return Short(data + 2322) > Short(ticksPerSecond) || Short(data + 2340) > 6 ? 1 : 0;
})

// Checks one condition of a sentence that somebody could say: where is another object, seen from the one who speaks?
//   In:  r3 who speaks; r4 the other object; r5 (2 bytes) the condition, see below
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8251F560, vocalization_place_condition_holds, {
    enum Condition : uint32_t
    {
        kVeryNear = 1, kNear = 2, kMiddling = 3, kFar = 4, kVeryFar = 5, kInFront = 6, kBehind = 7, kAbove = 8, kBelow = 9, kIsQuiet = 10,
        kInRange = 11
    };
    constexpr uint32_t kSix = 0x820588BC, kEight = 0x82058810, kFifteen = 0x820588B8, kThree = 0x82024440;  // squares: 2.5, 8, 15 and 3 units
    constexpr uint32_t kUpwards = 0x820588B4, kDownwards = 0x820588B0;                                   // 11 degrees up and down
    constexpr uint32_t kMinusOne = 0x82032938, kGroupSize = 264;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t speaker = ctx.r3.u32, other = ctx.r4.u32, condition = ctx.r5.u32, data = Data(ctx, speaker);
    GuestFrame frame(ctx, base, 64);
    const uint32_t from = frame.Address(0), to = frame.Address(16);
    Call(ctx, base, object_get_origin, speaker, from);
    Call(ctx, base, object_get_origin, other, to);
    const double x = Single(Real(to) - Real(from)), y = Single(Real(to + 4) - Real(from + 4)), z = Single(Real(to + 8) - Real(from + 8));
    const double square = Single(x * x + Single(z * z + Single(y * y)));

    // More than 0 when the other one is in front of the speaker {.., +96 where it looks, ..}
    const auto Ahead = [&] { return Single(x * Real(data + 96) + Single(Real(data + 104) * z + Single(Real(data + 100) * y))); };
    const auto Angle = [&] {
        ctx.f1.f64 = z;
        ctx.f2.f64 = Single(std::sqrt(square));
        Call(ctx, base, game_atan2);
        return Single(ctx.f1.f64);
    };
    switch (uint32_t(int32_t(int16_t(condition))))
    {
        case kVeryNear: return square > Real(kOne) ? 0 : 1;
        case kNear: return square > Real(kSix) ? 0 : 1;
        case kMiddling: return !(square > Real(kEight)) && square > Real(kSix) ? 1 : 0;
        case kFar: return square > Real(kEight) ? 1 : 0;
        case kVeryFar: return square > Real(kFifteen) ? 1 : 0;
        case kInFront: return square < Real(kThree) && Ahead() > Real(kZero) ? 1 : 0;
        case kBehind: return square < Real(kThree) && Ahead() < Real(kZero) ? 1 : 0;
        case kAbove: return z > Real(kOne) && Angle() > Real(kUpwards) ? 1 : 0;
        case kBelow: return z < Real(kMinusOne) && Angle() < Real(kDownwards) ? 1 : 0;
        case kIsQuiet:
        {
            // Its group isn't fighting
            const uint32_t actor = IsUnit(data) ? Load32(data + 364) : kNone, group = actor != kNone ? Load32(Actor(ctx, actor) + 108) : kNone;
            return group != kNone && Short(TlsElement(ctx, kActorSquads, group, kGroupSize) + 16) <= 3 ? 1 : 0;
        }
        case kInRange:
        {
            const uint32_t actor = IsUnit(data) ? Load32(data + 364) : kNone;
            // {.., +20 how far it shoots, ..}
            const uint32_t weapon = actor != kNone ? Call(ctx, base, actor_get_current_weapon_properties, actor) : 0;
            if (weapon == 0)
                return 0;
            const double range = Real(weapon + 20);
            return square > Single(range * range) ? 0 : 1;
        }
        default: return 0;
    }
})

// May a character say a certain sentence now? Some characters never keep quiet; the others don't speak when they are asleep, retreat, have
// a task that forbids it, or are in a posture in which nobody speaks.
//   In:  r3 actor: the character
//        r4 the situation: {(2 bytes) which one: see h3::native::speech, .., +48 who it is about, .., +64 somebody else}
//        r5 the sentence: {.., +6 (2 bytes) how important it is, ..}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82521288, actor_may_say, {
    constexpr uint32_t kAlwaysSpeaks = 16, kIsQuietTask = 16, kSpeaksAnyway = 1u << 11, kImportant = 13;
    constexpr uint32_t kPostures = 0x820239E0;  // for each posture {.., +16 (byte) no speaking}, 20 bytes each
    const uint32_t actor = ctx.r3.u32, situation = ctx.r4.u32, sentence = ctx.r5.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 48);
    const auto MaySay = [&]() -> uint32_t {
        const uint32_t general = Call(ctx, base, character_get_general_properties, Load32(data + 92));
        // Some always speak: it is in their tag
        if (general != 0 && (Load32(general) & kAlwaysSpeaks) != 0)
            return 1;
        // Asleep, and it isn't about them
        if (Load16(data + 768) == 1 && data != Load32(situation + 48) && data != Load32(situation + 64))
            return 0;
        // When it is furious or retreats, only important things
        if (Load8(data + 834) != 0 || int16_t(Call(ctx, base, actor_find_behavior_depth, actor, behaviors::kRetreat)) != -1)
            if (Short(sentence + 6) < int32_t(kImportant))
                return 0;

        // A task can ask for silence
        if (Load32(data + 48) == kNone)
            return 1;
        const uint32_t squad = TlsElement(ctx, tls::kSquads, Load32(data + 48), 176);
        if (!True(Call(ctx, base, objective_task_reference_valid, squad)))
            return 1;
        const uint32_t objective = Load16(squad + 96), task = Load16(squad + 98);
        const uint32_t tasks = Load32(Load32(Load32(kScenario) + 1824) + uint32_t(int32_t(int16_t(objective))) * 20 + 12);
        if ((Load16(tasks + uint32_t(int32_t(int16_t(task))) * 204) & kIsQuietTask) == 0)
            return 1;
        // But not when the task is already past that, or for some situations
        const uint32_t first = Load16(Load32(TlsSlot(ctx, tls::kObjectives) + 68) + objective * 10 + 2);
        if ((Load16(TlsSlot(ctx, tls::kTaskRecords) + uint32_t(int32_t(int16_t(first + task))) * 56 + 10) & kSpeaksAnyway) != 0)
            return 1;
        return True(Call(ctx, base, speech_kind_is_always_allowed, Load16(situation))) ? 1 : 0;
    };
    const uint32_t result = MaySay();
    if (result == 0)
        return 0;
    // How does it stand? A cowering one, for example, doesn't speak
    const uint32_t posture = Call(ctx, base, actor_get_posture, actor);
    return posture != 0 && Load8(kPostures + posture * 20 + 16) != 0 ? 0 : result;
})

// Finds out which behaviors a character may use now: what its style allows (that of the script it follows, of its squad, or the usual one),
// without those that its vehicle or its kind of character can't do.
//   In:  r3 the character
//   Out: the list at 0x8315FBB4, one bit for each behavior; r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8252A8A0, actor_update_allowed_behaviors, {
    constexpr uint32_t kSize = 28;
    constexpr uint32_t kBehaviorCount = 197, kNeedsPermission = 8;              // of a behavior's bits at +6
    const uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor);
    uint32_t result = actor;
    GuestFrame frame(ctx, base, 64);
    const uint32_t script = Load32(data + 2688) != kNone ? TlsElement(ctx, tls::kCommandScripts, Load32(data + 2688), 392) : 0;
    if (script != 0 && Load8(script + 337) != 0)
        Copy(kBehaviorsAllowed, TagOf(Load32(script + 340)) + 40, kSize);
    else if (Load32(data + 48) == kNone)
        Copy(kBehaviorsAllowed, kWatchedActors, kSize);
    else
        Copy(kBehaviorsAllowed, TlsElement(ctx, tls::kSquads, Load32(data + 48), 176) + 136, kSize);

    // A style's definition {.., +40 the behaviors it allows}
    // Takes away what another style doesn't allow
    const auto KeepOnly = [&](uint32_t style) {
        const uint32_t allowed = TagOf(style) + 40;
        for (uint32_t at = 0; at < kSize; at += 4)
            Store32(kBehaviorsAllowed + at, Load32(kBehaviorsAllowed + at) & Load32(allowed + at));
    };
    bool isDone = false;
    if (const uint32_t vehicle = Load32(data + 904); vehicle != kNone && Load8(data + 902) == 0)
    {
        const uint32_t properties = result = Call(ctx, base, actor_get_vehicle_properties, actor, Load32(Data(ctx, vehicle)));
        if (properties != 0 && Load32(properties + 28) != kNone)
        {
            KeepOnly(Load32(properties + 28));
            isDone = true;
        }
    }
    if (!isDone)
    {
        if (const uint32_t style = Load32(TagOf(Load32(data + 92)) + 64); style != kNone)
            KeepOnly(style);
    }

    // Some behaviors must be permitted for the whole level
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 960) != 0)
        return result;
    for (uint32_t behavior = 0; behavior < kBehaviorCount; ++behavior)
    {
        if ((Load16(kBehaviorTable + behavior * 12 + 6) & kNeedsPermission) != 0)
            Store32(kBehaviorsAllowed + behavior / 32 * 4, Load32(kBehaviorsAllowed + behavior / 32 * 4) & ~(1u << behavior % 32));
    }
    return result;
})

// While a character runs at somebody with a vehicle: sends it to where that one is now, or notes that there is no way.
//   In:  r3 actor: the character
//        r4 behavior: what the behavior remembers: {.., +71 (byte) it has shouted already}
//        r6 needsWay: where "it must find a way" is (1 byte), cleared when there is none
//        r7 hasNoWay: where to put that there is no way (1 byte)
//        r8 isAttached: where to put whether the target is attached to something (1 byte)
//        f1 near: how near is near enough
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8252C398, actor_charge_follow_target, {
    constexpr uint32_t kShout = h3::native::cries::kCharge;
    const uint32_t actor = ctx.r3.u32, behavior = ctx.r4.u32, needsWay = ctx.r6.u32, hasNoWay = ctx.r7.u32, isAttached = ctx.r8.u32;
    const double near = ctx.f1.f64;
    const uint32_t data = Actor(ctx, actor);
    // It has to stay where it is
    if (Load8(data + 60) == 0)
        return actor;
    GuestFrame frame(ctx, base, 208);
    Store8(hasNoWay, 0);
    if (Load8(needsWay) == 0)
        return actor;
    // The goal is the enemy themself, wherever they are, and it may run over things on the way
    const uint32_t goal = frame.Address(0);
    for (uint32_t at = 0; at < kGoalSize; at += 8)
        Store64(goal + at, 0);
    Call(ctx, base, prop_reference_record_initialize, goal, Load32(data + 1196));
    StoreFloat(goal + 40, near);
    Store16(goal + 2, Load16(goal + 2) | kRunsOver);
    const uint32_t hasWay = Call(ctx, base, actor_set_destination, actor, goal, 0u);
    // No way there: forget about it
    if (!True(hasWay))
    {
        Store8(data + 60, 0);
        Store8(hasNoWay, 1);
        Store8(needsWay, 0);
        return hasWay;
    }
    uint32_t isAttachedToo = Call(ctx, base, prop_is_attached, Load32(data + 1196));
    Store8(isAttached, isAttachedToo);
    // It shouts once
    if (Load8(behavior + 71) == 0)
    {
        isAttachedToo = Call(ctx, base, actor_cry, actor, kShout);
        Store8(behavior + 71, 1);
    }
    return isAttachedToo;
})

// Does a character want to run its enemy over with the vehicle that it drives?
//   In:  r3 the character
//   Out: r3 = how much: 4, or 0 for no
H3_REPLACE_INT(8252FE60, behavior_vehicle_charge_wants, {
    constexpr uint32_t kWants = 4, kSeesIt = 0x20000000;  // the upper half of the byte at +30 of what it knows: at least 2
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 80);
    // How it drives {.., +148 seconds between two charges, .., +156 how near the enemy must be, or 0}
    const uint32_t properties = Call(ctx, base, actor_get_vehicle_properties, actor, Load32(Data(ctx, Load32(data + 904))));
    const uint32_t enemy = Load32(data + 1196);
    if (properties == 0 || enemy == kNone || True(Call(ctx, base, prop_is_attached, enemy))
        || !True(Call(ctx, base, actor_may_charge_with_vehicle, actor))) return 0;
    const uint32_t known = TlsElement(ctx, kProps, enemy, 60);  // {.., +30 how well it knows that, .., +52 how far away}
    const uint32_t place = Call(ctx, base, prop_reference_position, known);
    Call(ctx, base, actor_vehicle_range_get, actor);
    double range = ctx.f1.f64;
    if (Real(properties + 156) > range)
        range = Real(properties + 156);
    if (Load8(data + 825) == 0 && Load8(place + 105) != 0)
        return 0;
    if (Real(properties + 156) != Real(kZero) && !(Real(known + 52) < range))
        return 0;
    if (int32_t((Load8(known + 30) & 0xF0) << 24) < int32_t(kSeesIt))
        return 0;

    // It mustn't be so fast that the vehicle can't turn to it any more
    const uint32_t margin = frame.Address(0);
    if (!True(Call(ctx, base, actor_vehicle_lead_get, actor, margin, Load32(data + 1196))))
        return 0;
    ctx.f1.f64 = Real(margin);
    if (!True(Call(ctx, base, actor_sees_target_facing, actor, properties, 0u, Load32(data + 1196), 0u)))
        return 0;
    const uint32_t last = Load32(data + 1440);
    return last == kNone || SecondsSince(ctx, last) > Real(properties + 148) ? kWants : 0;
})

// Does a character that runs its enemy over go on with it?
//   In:  r3 the character
//   Out: r3 = 1 or 0
H3_REPLACE_INT(825303E8, behavior_vehicle_charge_decide, {
    const uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor), enemy = Load32(data + 1196);
    if (enemy == kNone)
        return 0;
    // It stays where it is, and may shoot
    if (Load8(data + 60) == 0)
        return 1;
    GuestFrame frame(ctx, base, 176);
    // Drive to the enemy, and over things on the way
    const uint32_t goal = frame.Address(0);
    for (uint32_t at = 0; at < kGoalSize; at += 8)
        Store64(goal + at, 0);
    Call(ctx, base, prop_reference_record_initialize, goal, enemy);
    Store16(goal + 2, Load16(goal + 2) | kRunsOver);
    if (True(Call(ctx, base, actor_set_destination, actor, goal, 0u)) && Load16(Actor(ctx, actor) + 1828) != 2)
        return 1;
    // There is no way to it
    Call(ctx, base, actor_stay_here, actor);
    Store8(Actor(ctx, actor) + 60, 0);
    return 0;
})

// The idea to throw a grenade at somebody in a vehicle or at a gun, whom bullets can't hurt. Only the leader of a squad has it.
//   In:  r3 the character
//   Out: r3 = NONE: it never becomes a behavior of its own
H3_REPLACE_INT(82532B08, impulse_unassailable_grenade, {
    constexpr uint32_t kIsLeader = 3, kNotAllowed = 0xFFFF;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 48);
    // Only a leader without weaker fighters around them, who isn't busy, and only if the enemy sits in a vehicle
    if (int16_t(Call(ctx, base, actor_get_squad_leader_relation, actor)) != int32_t(kIsLeader))
        return kNone;
    const uint32_t enemy = Load32(data + 1196);
    if (enemy == kNone || True(Call(ctx, base, actor_squad_has_low_rank_member, actor))
        || True(Call(ctx, base, unit_has_active_stimulus, Load32(data + 20)))
        || !True(Call(ctx, base, prop_has_vehicle, enemy))) return kNone;
    // It must know well where the enemy is, and how to throw
    const uint32_t grenade = Call(ctx, base, actor_get_current_grenade_properties, actor), known = TlsElement(ctx, kProps, enemy, 60);
    const int32_t knownKind = int8_t(Load8(known + 28));
    if (grenade == 0 || knownKind < 1 || knownKind > 2 || Load16(grenade + 6) == kNotAllowed)
        return kNone;

    // Not again too soon
    const uint32_t place = Call(ctx, base, prop_reference_position, known), last = Load32(data + 2500);
    if (last != kNone)
    {
        const double seconds = SecondsSince(ctx, last);
        Call(ctx, base, actor_get_grenade_delay, actor);
        if (seconds < ctx.f1.f64)
            return kNone;
    }
    // Throw it
    if (True(Call(ctx, base, actor_squad_task_recently_started, actor, 1u)))
        Call(ctx, base, actor_try_throwing_grenade, actor, place + 76, enemy, 0u);
    return kNone;
})

// The idea of characters that stalk somebody to become invisible, and visible again when they fight or drive.
//   In:  r3 the character
//   Out: r3 = NONE: it never becomes a behavior of its own
H3_REPLACE_INT(82532C68, impulse_stalker_camo_control, {
    constexpr uint32_t kSeconds = 0x8202A1A4;  // 4
    const uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 16);
    // {.., +904 its vehicle, .., +1008 more than 0 for those that can do it}
    const bool wants = Real(data + 1008) > Real(kZero) && Load32(data + 904) == kNone &&
                       int16_t(Call(ctx, base, actor_find_behavior_depth, actor, behaviors::kCombat)) != -1;
    if (True(Call(ctx, base, actor_unit_has_mark, actor)) != wants)
    {
        ctx.f1.f64 = Real(kSeconds);
        Call(ctx, base, actor_set_active_camouflage, actor, wants ? 1u : 0u);
    }
    return kNone;
})

// Would a character see somebody it knows from another place?
//   In:  r3 the character; r4 the place; r5 whom (what it knows about them); r6 (2 bytes) how it would stand there, or 0 for just the place
//   Out: r3 = 0 nothing is in the way, else see line_of_sight_get
// (name unconfirmed)
H3_REPLACE_INT(82533828, actor_test_line_from_place, {
    constexpr uint32_t kALittle = 0x82022838, kNoCluster = 255;  // 0.05
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t from = ctx.r4.u32, stance = ctx.r6.u32, data = Actor(ctx, ctx.r3.u32);
    const uint32_t known = TlsElement(ctx, kProps, ctx.r5.u32, 60), target = Load32(known + 16);
    GuestFrame frame(ctx, base, 224);
    // Where it thinks that they are {.., +52 which part of the level, +56 the place of the head}
    const uint32_t where = Load32(known + 20) != kNone ? TlsElement(ctx, kTrackings, Load32(known + 20), 256) + 4 :
                                                       TlsElement(ctx, kTargets, Load32(known + 12), 196) + 84;
    const uint32_t place = frame.Address(56), aim = frame.Address(80), eyes = frame.Address(40), bsp = frame.Address(32);
    Copy(place, from, 12);
    const uint32_t targetData = Data(ctx, target);
    Call(ctx, base, object_aim_state_get, target, aim);

    // What the other one is in isn't in the way
    uint32_t vehicle = Load32(known + 16);
    if (Load8(ObjectEntry(ctx, vehicle) + 3) == 0 && Load32(targetData + 16) != kNone)
        vehicle = Load32(targetData + 16);
    vehicle = WholeOf(ctx, vehicle);

    if (int16_t(stance) == 0)
    {
        Copy(eyes, place, 8);
        StoreFloat(eyes + 8, Single(Real(place + 8) + Real(kALittle)));
    }
    else
        Call(ctx, base, object_get_point, Load32(data + 20), stance, place, 0u, 0u, 0u, eyes);
    const uint32_t leaf = Call(ctx, base, level_find_leaf_of_point, eyes, bsp);
    const uint32_t cluster = leaf != kNone ? Call(ctx, base, structure_bsp_leaf_get_cluster_reference, Load32(bsp), leaf) : kNone;
    const uint32_t own = WholeOf(ctx, Load32(data + 20)), otherCluster = Load8(where + 52) != kNoCluster ? Load16(where + 52) : kNone;
    Store32(frame.Address(28), 0);
    Store32(frame.Address(20), 0);
    Store8(frame.Address(15), 1);
    Store8(frame.Address(7), Load32(data + 904) != kNone ? 1 : 0);
    return Call(ctx, base, line_of_sight_get, eyes, cluster, where + 56, otherCluster, 0u, 1u, vehicle, own);
})
