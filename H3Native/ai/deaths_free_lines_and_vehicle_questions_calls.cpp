// Functions for the AI: what its characters do when somebody dies, who uses vehicles, free lines, behaviors that forget something, and
// questions that scripts and squads ask about characters.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "types/speech_names.h"
#include "types/fight_names.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/character_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"

#include <cstdint>
#include <iterator>

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209CA90, teams_are_allied);
H3_GAME_FUNCTION(820A9460, ai_iterator_next);
H3_GAME_FUNCTION(820AA188, ai_task_actor_iterator_new);
H3_GAME_FUNCTION(820AA338, ai_task_actor_iterator_next);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820B0178, objective_task_reference_valid);
H3_GAME_FUNCTION(820B01F0, line_of_sight_get);
H3_GAME_FUNCTION(820B4710, actor_get_style);
H3_GAME_FUNCTION(820B6668, actor_get_vehicle_properties);
H3_GAME_FUNCTION(820D2FF0, ai_dialogue_purge_finished_vocalizations);
H3_GAME_FUNCTION(820D4F60, ai_reference_search_begin);
H3_GAME_FUNCTION(820D5040, squad_actors_iterator_next);
H3_GAME_FUNCTION(820FAF30, object_tell_groups_nearby);
H3_GAME_FUNCTION(8211AB20, squad_actor_iterator_new);
H3_GAME_FUNCTION(8211AB80, squad_actor_iterator_next);
H3_GAME_FUNCTION(82223638, ai_allegiance_break);
H3_GAME_FUNCTION(824F8F38, unit_get_controlled);
H3_GAME_FUNCTION(824FD1B0, actor_plan_step_end);
H3_GAME_FUNCTION(8251E3B0, speech_event_begin);
H3_GAME_FUNCTION(8251E898, ai_dialogue_say_fitting);
H3_GAME_FUNCTION(82523068, vocalization_timers_get_for_team);
H3_GAME_FUNCTION(82523CE8, vocalization_unlink);
H3_GAME_FUNCTION(82523D68, vocalization_delete);
H3_GAME_FUNCTION(8254E998, record_has_prop);
H3_GAME_FUNCTION(825538A0, actor_find_prop_of_object);
H3_GAME_FUNCTION(825627D0, point_get_cluster_ahead);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace characters = h3::native::characters;  // the kinds of characters
    namespace combat_status = h3::native::combat_status;
    namespace damage_kinds = h3::native::damage_kinds;
    namespace speech = h3::native::speech;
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
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;


    // The data of a tag, by its number
    uint32_t TagOf(uint32_t tag) { return Load32(Load32(kTagAddresses) + (tag & 0xFFFF) * 8 + 4); }
}

// Tells whether nothing is in the way between two places, up to a little before the second one, and at most 3 units (10 meters) far.
//   In:  r3 the AI character that asks; r4 an object that isn't in the way; r5 from; r6 to
//   Out: r3 = 1 or 0; also 0 when the places are close together
// (name unconfirmed)
H3_REPLACE_INT(824F8A38, actor_line_is_free, {
    constexpr uint32_t kLittle = 0x82033BC0, kFarthest = 0x820242D4, kUp = 0x8203AAE4;  // 0.25; 3; {0, 0, 1}
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = ctx.r3.u32, ignored = ctx.r4.u32, from = ctx.r5.u32, to = ctx.r6.u32;
    GuestFrame frame(ctx, base, 144);
    const uint32_t end = frame.Address(32);
    double start[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        start[i] = Real(from + i * 4);
        StoreFloat(end + i * 4, Single(Real(to + i * 4) - start[i]));
    }
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, end);
    const double length = ctx.f1.f64;
    if (!(length > Real(kLittle)))
        return 0;
    // Up to a quarter before the end, and at most 3
    double far = Single(length - Real(kLittle));
    if (far > Real(kFarthest))
        far = Real(kFarthest);
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(end + i * 4, Single(far * Real(end + i * 4) + start[i]));
    const uint32_t startCluster = Call(ctx, base, point_get_cluster_ahead, from, kUp),
        endCluster = Call(ctx, base, point_get_cluster_ahead, end, kUp);

    // The character itself, or what it sits in, isn't in the way either
    uint32_t outermost = kNone;
    for (uint32_t object = Load32(Actor(ctx, actor) + 20); object != kNone; object = Load32(Data(ctx, object) + 16))
        outermost = object;
    // Is something solid in the way?
    Store32(frame.Address(28), 0);
    Store32(frame.Address(20), 0);
    Store8(frame.Address(15), 0);
    Store8(frame.Address(7), 0);
    return int16_t(Call(ctx, base, line_of_sight_get, from, startCluster, end, endCluster, 0u, 1u, ignored, outermost)) == 0 ? 1 : 0;
})

// Lets the AI react when a character dies: its friends turn against somebody who killed one of their own without need, those of its group
// look at the killer, and the ones nearby hear of it and say something.
//   In:  r3 who died; r4 what killed it; r5 (2 bytes) by what kind of damage (see damage_kinds in types/fight_names.h)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824F8FC8, ai_handle_death, {
    constexpr auto Kinds = [](auto... kinds) { return ((1u << kinds) | ...); };  // one bit for each kind of character
    constexpr uint32_t kFloodKinds = Kinds(characters::kCombatForm, characters::kInfectionForm, characters::kCarrierForm, characters::kJuggernaut,
        characters::kPureFormStealth, characters::kPureFormTank, characters::kPureFormRanged);
    constexpr uint32_t kNobodyMindsKinds = kFloodKinds | Kinds(characters::kSentinel, characters::kGuardian);  // may be killed by friends
    constexpr uint32_t kHasKilledBrute = 1, kHasKilledFlood = 2;  // notes of a group (+58)
    constexpr int32_t kInFullFight = 3;                           // the last stage of a group's fight (+60): 0 calm, 1 it is over, 2 and 3 it fights
    constexpr uint32_t kNearby = 0x8202AF7C;                      // 30 units
    constexpr uint32_t kSpread = 0x820242D8, kLeast = 0x820242D4;  // 2 and 3 seconds
    // In an object: its character, its team, its swarm. In a character: its group, the next one of that group, how much it is in a fight, where it
    // is, what it looks at for a short time (how important that is, for how many ticks, what for, which object), the orders of a script
    constexpr uint32_t kCharacter = 364, kTeam = 376, kSwarm = 380;
    constexpr uint32_t kGroup = 108, kNextOfGroup = 112, kStatus = 770, kPlace = 856;
    constexpr uint32_t kLookImportance = 2192, kLookTicks = 2194, kLookWhat = 2196, kLookObject = 2200, kAnObject = 7, kScript = 2688;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t victim = ctx.r3.u32, damage = ctx.r5.u32, victimData = Data(ctx, victim);
    const int32_t how = int16_t(damage);
    const auto VictimActor = [&] { return Load32(victimData + kCharacter); };
    const auto VictimTeam = [&] { return Load32(victimData + kTeam); };
    const auto Group = [&](uint32_t handle) { return TlsElement(ctx, kActorSquads, handle, 264); };
    // Nobody of the AI
    if (VictimActor() == kNone && Load32(victimData + kSwarm) == kNone)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 336);
    const uint32_t killer = Call(ctx, base, unit_get_controlled, ctx.r4.u32, how != damage_kinds::kVehicle ? 1u : 0u);

    // The killer's own group remembers that it has fought brutes or the flood; they talk about that later
    const auto NoteFight = [&](uint32_t killerActor) {
        const uint32_t group = Load32(Actor(ctx, killerActor) + kGroup);
        if (group == kNone)
            return;
        const int32_t kind = Short(Actor(ctx, VictimActor()) + 4);
        const uint32_t notes = Group(group) + 58;
        if (kind == characters::kBrute)
            Store16(notes, Load16(notes) | kHasKilledBrute);
        else if ((ShiftBit(uint32_t(kind)) & kFloodKinds) != 0)
            Store16(notes, Load16(notes) | kHasKilledFlood);
    };
    // Did somebody of a side do it that was a friend until now?
    const auto IsBetrayal = [&](uint32_t killerData, uint32_t character) {
        if (VictimTeam() == Load32(killerData + kTeam) || !True(Call(ctx, base, teams_are_allied, VictimTeam(), Load32(killerData + kTeam))))
            return false;
        return (ShiftBit(SignedShort(character + 4)) & kNobodyMindsKinds) == 0;
    };
    // Does anybody notice a betrayal? If a script has brought the victim forward, always; or else when a group is near that isn't
    // an enemy of the victim's team
    const auto IsNoticed = [&](uint32_t character) {
        const uint32_t globals = TlsSlot(ctx, tls::kAiGlobals);
        for (uint32_t i = 0; i < 8; ++i)
            if (Load32(globals + 1020 + i * 16) == victim)
                return true;
        const uint32_t search = frame.Address(16);
        if (Load8(globals + 1) != 0)  // the AI is turned on; if not, there is no first one
        {
            Store32(search + 12, kNone);
            Store32(search + 8, kNone);
            Store32(search + 4, TlsSlot(ctx, kActorSquads));
        }
        // {.., +4 its middle, .., +18 team, .., +24 how far it is spread}
        while (const uint32_t near = Call(ctx, base, ai_iterator_next, search))
        {
            const uint32_t team = VictimTeam(), otherTeam = uint32_t(Short(near + 18));
            if (team != otherTeam && True(Call(ctx, base, teams_are_enemies, team, otherTeam)))
                continue;  // enemies don't mind
            const double reach = Single(Real(near + 24) + Real(kNearby)), x = Single(Real(character + kPlace) - Real(near + 4));
            const double y = Single(Real(character + kPlace + 4) - Real(near + 8)), z = Single(Real(character + kPlace + 8) - Real(near + 12));
            if (Single(x * x + Single(z * z + Single(y * y))) < Single(reach * reach))
                return true;
        }
        return false;
    };
    // The others of its group look at the killer for a few seconds, and those that weren't in the fight yet are now
    const auto AlarmGroup = [&](uint32_t character) {
        const uint32_t group = Load32(character + kGroup);
        if (group == kNone)
            return;
        for (uint32_t next = Load32(Group(group) + 32); next != kNone;)
        {
            const uint32_t handle = next, friendData = Actor(ctx, handle);
            next = Load32(friendData + kNextOfGroup);
            // Not those that see an enemy
            if (friendData == character || Short(friendData + kStatus) >= combat_status::kVisible)
                continue;
            const double part = NextRandomUnit(TlsSlot(ctx, kRandomSeed));
            if (Short(friendData + kLookImportance) > 2)
                continue;
            const double seconds = Single(part * Real(kSpread) + Real(kLeast));
            const double perSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
            Store16(friendData + kLookTicks, ToWhole(Single(seconds * perSecond + Real(kHalf))));
            Store32(friendData + kLookWhat, kAnObject);
            Store32(friendData + kLookObject, killer);
            Store16(friendData + kLookImportance, 2);
            if (Short(friendData + kStatus) < combat_status::kActive && Load32(friendData + kScript) == kNone)
            {
                Store16(Actor(ctx, handle) + kStatus, combat_status::kActive);
                Store32(Actor(ctx, handle) + kStatus + 2, 0);
            }
        }
    };

    bool isSilent = false;
    if (VictimActor() != kNone && killer != kNone)
    {
        const uint32_t killerData = Data(ctx, killer), character = Actor(ctx, VictimActor());
        // An enemy that was hit from close by before it knew of anybody: nobody hears of that
        if (how == damage_kinds::kMelee && True(Call(ctx, base, teams_are_enemies, VictimTeam(), Load32(killerData + kTeam))) &&
            Short(character + kStatus) < combat_status::kCertain)
            isSilent = true;
        if (Load32(killerData + kCharacter) != kNone)
            NoteFight(Load32(killerData + kCharacter));
        if (IsBetrayal(killerData, character))
        {
            // In a fight mistakes happen: a death by a grenade, an explosion or a vehicle only counts when the group wasn't in the middle of a fight
            const uint32_t group = Load32(character + kGroup);
            const bool wasCalm = group != kNone && Short(Group(group) + 60) < kInFullFight;
            const bool isAccident = how == damage_kinds::kGrenade || how == damage_kinds::kExplosive || how == damage_kinds::kVehicle;
            if ((wasCalm || !isAccident) && IsNoticed(character))
            {
                const uint32_t deed = wasCalm && how != damage_kinds::kGrenade ? 1u : 0u;  // how bad it was: 1 is worse
                Call(ctx, base, ai_allegiance_break, Load32(killerData + kTeam), VictimTeam(), deed);
                AlarmGroup(character);
            }
        }
    }

    // It doesn't say anything any more. A line that is spoken: {.., +4 who says it, .., +80 (byte) finished, .., +88 the next one}
    const auto Speech = [&](uint32_t handle) { return TlsElement(ctx, tls::kSpokenLines, handle, 92); };
    const uint32_t timers = Call(ctx, base, vocalization_timers_get_for_team, uint32_t(int32_t(int16_t(Load32(Data(ctx, victim) + kTeam)))));
    for (uint32_t said = Load32(timers + 2000); said != kNone;)
    {
        const uint32_t next = Load32(Speech(said) + 88);
        if (Load32(Speech(said) + 4) == victim && True(Call(ctx, base, vocalization_unlink, timers, said)))
            Call(ctx, base, vocalization_delete, said);
        said = next;
    }
    if (Load32(victimData + kSwarm) != kNone)
    {
        // One of a swarm: nobody finishes a sentence
        const uint32_t isNoted = Load8(TlsSlot(ctx, kGame) + 63521);
        for (uint32_t i = 0; i < 2; ++i)
        {
            const uint32_t side = TlsSlot(ctx, tls::kSpeechTimers) + i * 2012;
            for (uint32_t said = Load32(side + 2000); said != kNone; said = Load32(Speech(said) + 88))
                Store8(Speech(said) + 80, 1);
            Call(ctx, base, ai_dialogue_purge_finished_vocalizations, side);
            if (isNoted != 0)
                Store32(side + 2008, victim);
        }
    }
    if (isSilent)
        return ctx.r3.u32;

    // Somebody may say something about it
    const uint32_t situation = frame.Address(96);
    Call(ctx, base, speech_event_begin, situation, speech::kSomebodyWasKilled, victim, killer, kNone, damage, 0u);
    Call(ctx, base, ai_dialogue_say_fitting, situation);
    if (VictimActor() == kNone)
        return kNone;

    // Those near it hear of it; who did it only if the victim knew that
    const uint32_t event = frame.Address(16), message = frame.Address(64);  // {what, who, 0, 0, 0, 0}; {0, 1, the event}, 2 bytes for the first two
    for (uint32_t i = 0; i < 5; ++i)
        Store32(event + 4 + i * 4, 0);
    uint32_t known = Call(ctx, base, actor_find_prop_of_object, VictimActor(), killer, 0u, 0u);
    if (known != kNone)
    {
        const uint32_t awareness = Load8(TlsElement(ctx, kProps, known, 60) + 30) & 15;
        if (awareness == 4 || how == damage_kinds::kGrenade || how == damage_kinds::kExplosive || how == damage_kinds::kVehicle)
            known = kNone;
    }
    Store32(event + 4, known);
    Store16(message, 0);
    Store16(message + 2, 1);
    Store32(event, 5);
    Copy(message + 4, event, 24);
    return Call(ctx, base, object_tell_groups_nearby, VictimActor(), victim, 0u, 1u, message);
})

// Goes on with one step of a character's plan. When the step is over, the plan's own function decides what comes next.
//   In:  r3 and r4 passed on; r5 the step {(byte) its kind, ..}; r6 the plan {(2 bytes) kind, +2 how many ticks are left, +4 how it goes:
//        2 it goes on}; r7 passed on
//   Out: r3 = how it goes now
// (name unconfirmed)
H3_REPLACE_INT(824FD0E8, actor_plan_step_run, {
    constexpr uint32_t kGoesOn = 2;
    const uint32_t first = ctx.r3.u32, script = ctx.r4.u32, step = ctx.r5.u32, plan = ctx.r6.u32, last = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    uint32_t state = Load16(plan + 4);
    if (state != kGoesOn)
        return state;
    // Each kind of step has a function that does it
    if (const int32_t kind = int8_t(Load8(step)); kind >= 0 && kind < 29)
        if (const uint32_t function = Load32(Load32(kPlanStepKinds + uint32_t(kind) * 4) + 4); function != 0)
        {
            state = CallIndirect(ctx, base, function, first, script, step, plan, last);
            // It is over: let the step clean up
            if (int16_t(state) != int32_t(kGoesOn))
            {
                Call(ctx, base, actor_plan_step_end, first, script, step, plan, last);
                Store16(plan + 4, state);
            }
        }
    // Count down the time for it
    if (const int32_t left = Short(plan + 2); left > 0)
        Store16(plan + 2, uint32_t(left - 1));
    return state;
})

// Lets a character forget something that is about to go away: all behaviors that it is in now are told.
//   In:  r3 the character {.., +628 where the data of its behaviors are, 2 bytes each, .., +644 how deep it is in them, .., +1336}; r4 what
//        goes away
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82500C58, actor_behaviors_forget, {
    const uint32_t actor = ctx.r3.u32, what = ctx.r4.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 48);
    if (Load32(data + 1336) == what)
        Store32(data + 1336, kNone);
    uint32_t result = actor;
    if (Load16(data + 644) >= 0x8000)
        return result;
    for (int32_t depth = 0;;)
    {
        const bool isDeeper = depth >= 0 && depth < 8;
        // Where the data of the behavior at this depth begins
        const auto At = [&] { return data + uint32_t(Short(data + (uint32_t(depth) + 314) * 2)); };
        const int32_t behavior = isDeeper ? Short(At() + 116) : -1;
        if (behavior >= 0 && behavior < 197)
            // Only behaviors with a function for this
            if (const uint32_t description = Load32(kBehaviorTable + uint32_t(behavior) * 12); description != 0 && Load32(description + 36) != 0)
                result = CallIndirect(ctx, base, Load32(description + 36), actor, isDeeper ? At() + 116 : 0, what);
        depth = int16_t(depth + 1);
        if (depth > Short(data + 644))
            return result;
    }
})

// Reads one of the marks of a character's body.
//   In:  r3 the character
//   Out: r3 = 1 or 0 (bit 3 of the unit's bits at +372); 0 without a body
// (name unconfirmed)
H3_REPLACE_INT(82503010, actor_unit_has_mark, {
    const uint32_t unit = Load32(Actor(ctx, ctx.r3.u32) + 20);
    return unit != kNone ? Load32(Data(ctx, unit) + 372) >> 3 & 1 : 0;
})

// Tells whether one more character of a squad may fight with its vehicle. The AI's style can forbid it, and for each kind of vehicle
// there is a limit to how many of those with the same task do it at once.
//   In:  r3 the character
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(825054D0, actor_may_charge_with_vehicle, {
    enum Rule : uint32_t { kUsual = 0, kNever = 1 };
    const uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor);
    // Without a squad, or a task, nothing forbids it
    if (Load32(data + 48) == kNone)
        return 1;
    GuestFrame frame(ctx, base, 80);
    const uint32_t squad = TlsElement(ctx, tls::kSquads, Load32(data + 48), 176);
    if (!True(Call(ctx, base, objective_task_reference_valid, squad)))
        return 1;
    if (const uint32_t style = Call(ctx, base, actor_get_style, actor); style != 0 && Load16(style + 34) != kUsual)
        return Load16(style + 34) == kNever ? 0 : 1;

    // {.., +204 how many at once, or 0}
    const auto KindOf = [&](uint32_t vehicle) { return Load32(Data(ctx, vehicle)); };
    // The limit for this kind of vehicle
    const uint32_t kind = KindOf(Load32(data + 904)), properties = Call(ctx, base, actor_get_vehicle_properties, actor, kind);
    int32_t limit = 32767, count = 0;
    if (properties != 0 && Short(properties + 204) > 0)
        limit = Short(properties + 204);
    const uint32_t search = frame.Address(0);  // {which one, ..}
    Call(ctx, base, ai_task_actor_iterator_new, Load16(squad + 96), Load16(squad + 98), search);
    for (uint32_t other = Call(ctx, base, ai_task_actor_iterator_next, search); other != 0; other = Call(ctx, base,
        ai_task_actor_iterator_next, search))
    {
        const uint32_t vehicle = Load32(other + 904), handle = Load32(search);
        // Count those with the same kind of vehicle that fight or take cover with it
        if (vehicle == kNone)
            continue;
        const auto Does = [&](uint32_t behavior) { return int16_t(Call(ctx, base, actor_find_behavior_depth, handle, behavior)) != -1; };
        if ((Does(behaviors::kVehicleCharge) || Does(behaviors::kVehicleCover)) && KindOf(vehicle) == kind)
            count = int16_t(count + 1);
    }
    return count < limit ? 1 : 0;
})

// Gives the object that a script means when it names a character of the AI: its body, or the vehicle it is in.
//   In:  r3 the AI reference; r4 what the script wants: 65 an object, 66 a unit, 67 a vehicle
//   Out: r3 = the object, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82505C88, ai_reference_get_object, {
    enum Type : uint32_t { kObject = 65, kUnit = 66, kVehicle = 67 };
    constexpr uint32_t kIsPart = 1u << 26;  // of an object's bits: it is fixed to its parent
    const uint32_t reference = ctx.r3.u32, wanted = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t search = frame.Address(0);
    Call(ctx, base, ai_reference_search_begin, reference, search);
    // Go through all characters of the squad
    const uint32_t actor = Call(ctx, base, squad_actors_iterator_next, search), unit = actor != 0 ? Load32(actor + 20) : kNone;
    if (unit == kNone || wanted < kObject || wanted > kVehicle)
        return kNone;
    const auto IsVehicle = [&](uint32_t object) { return Load8(ObjectEntry(ctx, object) + 3) == 1; };
    if (wanted != kVehicle || IsVehicle(unit))
        return unit;

    // What it is a part of...
    uint32_t object = unit;
    while (object != kNone && (Load32(Data(ctx, object) + 4) & kIsPart) != 0)
        object = Load32(Data(ctx, object) + 16);
    if (object != unit && IsVehicle(object))
        return object;
    // ...or the outermost thing that carries it
    object = unit;
    while (Load32(Data(ctx, object) + 16) != kNone)
        object = Load32(Data(ctx, object) + 16);
    return object != unit && IsVehicle(object) ? object : kNone;
})

// Tells whether an AI reference means a squad, or something that the squad belongs to.
//   In:  r3 the squad; r4 the reference: its upper 3 bits tell what kind it is
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82505DD8, ai_reference_contains_squad, {
    enum Kind : uint32_t { kSquad = 1, kSquadGroup = 2, kTask = 5 };
    constexpr uint32_t kWholeObjective = 0x1FFF;
    const uint32_t squad = ctx.r3.u32, reference = ctx.r4.u32;
    // The squad itself, a group that it belongs to, or its task (or any task of its objective)
    switch (reference >> 29)
    {
        case kSquad: return squad == (reference & 0xFFFF) ? 1 : 0;
        // A group: the squad may belong to it through other groups
        case kSquadGroup: return Call(ctx, base, record_has_prop, squad, reference & 0xFFFF);
        // A task: +96 of the squad is its objective, +98 its task
        case kTask:
        {
            const uint32_t data = TlsElement(ctx, tls::kSquads, squad, 176), task = reference >> 16 & kWholeObjective;
            const bool isObjective = Short(data + 96) == int16_t(reference);
            return isObjective && (task == kWholeObjective || Short(data + 98) == int32_t(task)) ? 1 : 0;
        }
        default: return 0;
    }
})

// Tells whether most characters of a squad are in a certain kind of vehicle, as the condition of a task asks.
//   In:  r3 the squad; r4 the task's definition {.., +166 (2 bytes) the condition}; r8 (byte) 1: those without a vehicle count as well when
//        they are marked
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8250EC78, squad_is_in_vehicle_kind, {
    // The conditions 34 to 46: any vehicle, scorpion, ghost, warthog, spectre, wraith, phantom, pelican, banshee, hornet, chopper, mauler,
    // mongoose. Vehicles have their kind's name in their definition
    static constexpr uint32_t kNames[] = { 0, 856, 857, 858, 859, 860, 861, 862, 863, 865, 866, 867, 868 };
    constexpr uint32_t kFirstCondition = 34, kIsPart = 1u << 26, kHalfOfThem = 0x8205874C;  // the last one is 0.49
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t task = ctx.r4.u32, countsMarked = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t search = frame.Address(0);
    Call(ctx, base, squad_actor_iterator_new, search, ctx.r3.u32, 0u);
    double all = Real(kZero), fitting = Real(kZero);
    for (uint32_t actor = Call(ctx, base, squad_actor_iterator_next, search); actor != 0; actor = Call(ctx, base, squad_actor_iterator_next,
        search))
    {
        // The vehicle that it goes to or is in; swarms and others can be a part of one
        uint32_t vehicle = Load32(actor + 1360);
        if (vehicle == kNone || Short(actor + 1376) < 2)
        {
            vehicle = Load16(actor + 4) == characters::kMountedWeapon ? Load32(actor + 20) : kNone;
            while (vehicle != kNone && (Load32(Data(ctx, vehicle) + 4) & kIsPart) != 0)
                vehicle = Load32(Data(ctx, vehicle) + 16);
        }
        bool fits = false;
        if (vehicle == kNone)
            fits = True(countsMarked) && Load8(actor + 34) != 0;
        else if (const uint32_t definition = TagOf(Load32(Data(ctx, vehicle))); int32_t(Load32(definition + 160)) > 0)
        {
            const uint32_t condition = uint32_t(int32_t(Short(task + 166))) - kFirstCondition;
            if (condition < std::size(kNames))
                fits = condition == 0 || Load32(Load32(definition + 164) + 4) == kNames[condition];
        }
        if (fits)
            fitting = Single(fitting + Real(kOne));
        all = Single(all + Real(kOne));
    }
    return all > Real(kZero) && Single(fitting / all) > Real(kHalfOfThem) ? 1 : 0;
})
