// Functions of the AI: taking away all actors, alarms from equipment, what an actor does when a projectile sticks to it, and forgetting
// an object.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(820A8BF0, ai_iterator_next_marked);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820B0178, objective_task_reference_valid);
H3_GAME_FUNCTION(820B4F70, actor_key_slot_set);
H3_GAME_FUNCTION(820B57F0, objective_task_get);
H3_GAME_FUNCTION(825025C8, actor_delete_with_unit);
H3_GAME_FUNCTION(82510700, ai_task_begin_now);
H3_GAME_FUNCTION(8251E3B0, speech_event_begin);
H3_GAME_FUNCTION(8251E898, ai_dialogue_say_fitting);
H3_GAME_FUNCTION(82524E58, swarm_delete);
H3_GAME_FUNCTION(825530F0, actor_learn_about_object);
H3_GAME_FUNCTION(82564E60, actor_say);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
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

    // Where the addresses of some of the game's tables are in the thread's list

    // The record of a squad's task {the character that leads it, .., +10 (2 bytes) bits, .., +12 since when}. The objective's entry {.., +2 (2 bytes)
    // where
    // the records of its tasks begin} and the number of the task are at +96 and +98 of the squad
    uint32_t TaskRecord(const PPCContext& ctx, uint32_t squad)
    {
        const uint32_t first = Load16(TlsElement(ctx, tls::kObjectives, Load16(squad + 96), 10) + 2);
        return TlsSlot(ctx, tls::kTaskRecords) + Signed16(first + Load16(squad + 98)) * 56;
    }
}

// Takes away all swarms (many small creatures that one actor leads), with their creatures.
//   In:  r6 isLeftAt: where to put 0: nothing is left
//   Out: r3 = how many creatures were taken away
H3_REPLACE_INT(824F81A8, swarms_delete_all, {
    const uint32_t isLeftAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kActorOf = 4, kCreatures = 20;  // in a swarm
    const uint32_t entryAt = frame.Address(0), swarms = frame.Address(4), handleAt = frame.Address(16);
    const auto IsRunning = [&] { return Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0; };  // is there an AI in this game at all?
    if (IsRunning())
    {
        Store32(swarms + 8, kNone);
        Store32(swarms + 4, kNone);
        Store32(handleAt, kNone);
        Store32(swarms, TlsSlot(ctx, tls::kSwarms));
    }
    uint32_t creatures = 0;
    // Take one swarm after the other
    while (IsRunning())
    {
        const uint32_t swarm = Call(ctx, base, data_iterator_next, swarms);
        Store32(entryAt, swarm);
        const uint32_t handle = Load32(swarms + 4);
        Store32(handleAt, handle);
        if (swarm == 0)
            break;
        const uint32_t actorHandle = Load32(swarm + kActorOf), count = SignedShort(swarm + kCreatures);
        if (actorHandle == kNone)
            // Nobody leads it: only the swarm itself
            Call(ctx, base, swarm_delete, handle);
        else
        {
            // The actor goes too, and the swarm with it. (Unless it is going away already, or belongs to nothing)
            const uint32_t actor = Actor(ctx, actorHandle);
            if (Load8(actor + 9) != 0 || Load32(actor + 76) == kNone)
                continue;
            Call(ctx, base, actor_delete_with_unit, actorHandle, 1u);
        }
        creatures += count;
    }
    Store8(isLeftAt, 0);
    return creatures;
})

// Compares two entries for sorting: the one with the smaller number first, then the one with the larger first byte.
//   In:  r3 first: {1 byte, .., +8 number}
//        r4 second: the other
//   Out: r3 = 1 if they stand in the wrong order
// (name unconfirmed)
H3_REPLACE_INT(824F82C8, ai_entries_compare, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    const uint32_t number1 = Load32(first + 8);
    const uint32_t number2 = Load32(second + 8);
    // By the number; if both are the same, by the byte
    if (int32_t(number2) < int32_t(number1))
        return 1;
    if (int32_t(number2) > int32_t(number1))
        return 0;
    return Load8(first) < uint32_t(Load8(second)) ? 1 : 0;
})

// Begins the tasks of all squads now that have an enemy of this equipment's team near it.
//   In:  r3 equipment: the piece of equipment
//   Out: r3 = nothing of use
H3_REPLACE_INT(824F9A68, equipment_alarm_tasks, {
    const uint32_t equipment = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    constexpr uint32_t kSquadOf = 48, kTeamOf = 32, kPlaceOf = 856, kSquadSize = 176, kHasBegun = 1 << 2;
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
        return equipment;
    // The equipment's tag says how near they have to come {.., +4 the distance, squared}
    const uint32_t data = Data(ctx, equipment), alarm = Load32(TagData(Load32(data)) + 504);
    // Who has put it there {.., +8 the team}, and where it lies
    const uint32_t owner = frame.Address(0), place = frame.Address(16), actors = frame.Address(32);
    Copy(owner, data + 192, 12);
    Call(ctx, base, object_get_center_of_mass, equipment, place);
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
    {
        Store32(actors + 12, kNone);
        Store32(actors + 8, kNone);
        Store8(actors + 16, 0);
        Store32(actors + 4, TlsSlot(ctx, kActors));
    }
    while (const uint32_t actor = Call(ctx, base, ai_iterator_next_marked, actors))
    {
        // Has its squad a task that waits?
        if (Load32(actor + kSquadOf) == kNone)
            continue;
        const auto Squad = [&] { return TlsElement(ctx, tls::kSquads, Load32(actor + kSquadOf), kSquadSize); };
        const uint32_t squad = Squad();
        if (!True(Call(ctx, base, objective_task_reference_valid, squad)))
            continue;
        if (True(Call(ctx, base, objective_task_reference_valid, squad)) && (Load16(TaskRecord(ctx, squad) + 10) & kHasBegun) != 0)
            continue;
        // Is it an enemy, and near enough?
        if (!True(Call(ctx, base, teams_are_enemies, SignedShort(actor + kTeamOf), Signed8(Load8(owner + 8)))))
            continue;
        const double x = Single(Real(actor + kPlaceOf) - Real(place)), y = Single(Real(actor + kPlaceOf + 4) - Real(place + 4)),
                     z = Single(Real(actor + kPlaceOf + 8) - Real(place + 8));
        if (Single(y * y + Single(z * z + Single(x * x))) < Real(alarm + 4))
            Call(ctx, base, ai_task_begin_now, uint32_t(Load16(Squad() + 96)), uint32_t(Load16(Squad() + 98)));
    }
    return 0;
})

// A projectile sticks to a unit: its actor learns about it, cries out and becomes afraid, and others speak about it.
//   In:  r3 the unit
//        r4 the projectile
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824FA0D8, actor_notice_stuck_projectile, {
    const uint32_t unit = ctx.r3.u32, projectile = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    // No AI, nobody who could notice it
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
        return unit;
    const uint32_t actor = Load32(Data(ctx, unit) + 364);
    const double nothing = Real(kZero);
    const uint32_t definition = TagData(Load32(Data(ctx, projectile)));
    uint32_t last = unit;
    if (actor != kNone)
    {
        // Does it do damage when it goes off (+264 of its tag)? Then the actor knows about it now, and cries out
        if (Real(definition + 264) > nothing)
        {
            Call(ctx, base, actor_learn_about_object, actor, projectile, 5u, 2u, 1u, kNone, 0u, kNone);
            last = Call(ctx, base, actor_say, actor, 87u, projectile);
        }
        // It remembers for a while that something sticks to it
        if ((uint32_t(Load16(definition + 248)) & 1) != 0)
            last = Call(ctx, base, actor_key_slot_set, actor, 7u, 30u, 3u);
    }
    if (!(Real(definition + 264) > nothing))
        return last;
    const uint32_t data = Data(ctx, projectile);
    // Who has thrown it? Perhaps that one doesn't exist any more
    const uint32_t thrower = Load32(data + 196);
    const uint32_t team = Load32(data + 200);
    Store32(frame.Address(0), Load32(data + 192));
    Store32(frame.Address(8), team);
    const uint32_t answer = Call(ctx, base, object_try_and_get_and_verify_type, thrower, kNone);
    const uint32_t thrower2 = answer == 0 ? kNone : thrower;
    // What the others may say: event 15 of the talks.
    Call(ctx, base, speech_event_begin, frame.Address(16), 15u, unit, thrower2, kNone, kNone, 0u);
    return Call(ctx, base, ai_dialogue_say_fitting, frame.Address(16));
})

// Lets an actor's scripts forget an object: places that belong to it are emptied, and each action hears about it.
//   In:  r3 actorHandle: the actor
//        r4 the object
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824FD228, script_actions_forget_object, {
    const uint32_t actorHandle = ctx.r3.u32, object = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    // What a script lets the actor look at, and aim at {is there something (byte), .., +4 (2 bytes) 1 = an object, .., +8 the object}; and the steps
    // that
    // it does just now, one after the other, 44 bytes each {(byte) of which kind, ..}
    constexpr uint32_t kLooksAt = 288, kAimsAt = 302, kSteps = 36, kStepSize = 44, kScriptSize = 392, kIsObject = 1;
    constexpr int32_t kStepKinds = 29;
    const uint32_t actor = Actor(ctx, actorHandle);
    uint32_t last = actorHandle;
    // One script may have been begun out of another: go through all of them
    for (uint32_t handle = Load32(actor + 2688); handle != kNone;)
    {
        const uint32_t script = TlsElement(ctx, tls::kCommandScripts, handle, kScriptSize);
        if (Load8(script + kLooksAt) != 0 && Load16(script + 292) == kIsObject && Load32(script + 296) == object)
        {
            Store8(script + kLooksAt, 0);
            Store32(script + 296, kNone);
        }
        if (Load8(script + kAimsAt) != 0 && Load16(script + 304) == kIsObject && Load32(script + 308) == object)
        {
            Store8(script + kAimsAt, 0);
            Store32(script + 308, kNone);
        }
        // Some kinds of steps have a function of their own to forget an object
        const uint32_t count = Load8(actor + 7) != 0 ? 1 : 3;
        for (uint32_t i = 0; i < count; ++i)
        {
            const int32_t kind = int8_t(Load8(script + kSteps + i * kStepSize));
            if (kind < 0 || kind >= kStepKinds)
                continue;
            if (const uint32_t forget = Load32(Load32(kPlanStepKinds + uint32_t(kind) * 4) + 12); forget != 0)
                last = CallIndirect(ctx, base, forget, actorHandle, handle, object);
        }
        handle = Load32(script + 16);
    }
    return last;
})

// Tells whether an actor is the one that counts for a task which both actors have.
//   In:  r3 actorHandle: the actor whose task it may be too
//        r4 the other actor
//   Out: r3 = 1 if that is so
// (name unconfirmed)
H3_REPLACE_INT(82505B80, actor_leads_task_of, {
    const uint32_t actorHandle = ctx.r3.u32, otherActor = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kSquadOf = 48, kSquadSize = 176;
    // Both have to belong to a squad, and the squad has to have a task
    const uint32_t squadNumber = Load32(Actor(ctx, otherActor) + kSquadOf);
    if (squadNumber == kNone || Load32(Actor(ctx, actorHandle) + kSquadOf) == kNone)
        return 0;
    const uint32_t squad = TlsElement(ctx, tls::kSquads, squadNumber, kSquadSize);
    if (!True(Call(ctx, base, objective_task_reference_valid, squad)))
        return 0;
    // (The game means to compare the tasks of both squads, but it asks twice for the same one)
    const uint32_t task = Call(ctx, base, objective_task_get, squad);
    if (Call(ctx, base, objective_task_get, squad) != task)
        return 0;
    return Load32(TaskRecord(ctx, squad)) == otherActor ? 1 : 0;
})

// Tells whether a player sits in a vehicle, or in something that the vehicle carries.
//   In:  r3 the vehicle
//   Out: r3 = 1 if one does
// (name unconfirmed)
H3_REPLACE_INT(82505FD0, player_in_vehicle, {
    const uint32_t vehicle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kIsPlaying = 1, kIsLeaving = 2, kBodyOf = 40, kHangsOn = 16, kHangs = 1 << 26;
    // From an object to the one that it hangs on, and so on
    const auto Topmost = [&](uint32_t object) {
        while (object != kNone)
        {
            const uint32_t data = Data(ctx, object);
            if ((Load32(data + 4) & kHangs) == 0)
                break;
            object = Load32(data + kHangsOn);
        }
        return object;
    };
    // What does the vehicle hang on in the end? Often it is the vehicle itself
    const uint32_t carrier = Topmost(vehicle);
    // Go through all players
    const uint32_t playerAt = frame.Address(0), players = frame.Address(4);
    Store32(players + 8, kNone);
    Store32(players + 4, kNone);
    Store32(players, TlsSlot(ctx, kPlayers));
    const auto Next = [&] {
        // Go through all entries of the table that are in use
        const uint32_t player = Call(ctx, base, data_iterator_next, players);
        Store32(playerAt, player);
        return player;
    };
    while (const uint32_t player = Next())
    {
        // Only those who play and have a body
        if ((Load32(player + 4) & (kIsPlaying | kIsLeaving)) != kIsPlaying || Load32(player + kBodyOf) == kNone)
            continue;
        // Does this one sit in the vehicle, or in one that hangs on it?
        const uint32_t seat = Load32(Data(ctx, Load32(player + kBodyOf)) + kHangsOn);
        if (seat != kNone && Topmost(seat) == carrier)
            return 1;
    }
    return 0;
})

// Lets all scripts of the AI forget the thread they belong to, for a new map.
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82506518, hs_scripts_forget_threads, {
    GuestFrame frame(ctx, base, 48);
    // (The game also goes through the scripts of the level first, but does nothing there any more)
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
        return 1;
    constexpr uint32_t kThread = 12;
    const uint32_t scriptAt = frame.Address(0), scripts = frame.Address(4);
    Store32(scripts + 8, kNone);
    Store32(scripts + 4, kNone);
    Store32(scripts, TlsSlot(ctx, tls::kCommandScripts));
    const auto Next = [&] {
        const uint32_t script = Call(ctx, base, data_iterator_next, scripts);
        Store32(scriptAt, script);
        return script;
    };
    // Go through all entries of the table that are in use
    while (const uint32_t script = Next())
        Store32(script + kThread, kNone);
    return 1;
})
