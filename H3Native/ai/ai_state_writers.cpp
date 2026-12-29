// Going through squads and their actors, and changing single settings of an actor.
//
// A squad is a group of actors that the level's builder made (176 bytes each); an actor has 2700 bytes. Squads that belong
// together form a list: +168 is the next one. A squad's actors do as well: the first one is at the squad's +108, the next
// one at the actor's +28. A "cell" (10 bytes) here is one of the parts of a level's fight, called objective.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/motor_names.h"
#include "types/variables_ai.h"

#include <cstdint>

H3_GAME_FUNCTION(820AE510, actor_get_current_weapon);
H3_GAME_FUNCTION(820C0430, character_get_weapon_properties);
H3_GAME_FUNCTION(82512088, squad_iterator_next_with_value);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::ai::wishes;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::TlsSlot;
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kSquadBytes = 176;
    constexpr uint32_t kLast = 0xFFFF;  // no more squads

    // A squad's address {.., +98 its task, +102 the one it changes to, +108 its first actor, +168 the next squad, +170 it is about to change}
    uint32_t Squad(const PPCContext& ctx, uint32_t squad)
    {
        return TlsElement(ctx, tls::kSquads, squad, kSquadBytes);
    }

    // How the character of an actor uses the weapon that it holds {+0 flags: 1 it doesn't shoot in short bursts, 2 it crouches or stands still}.
    // 0 when its definition says nothing about that weapon, NONE without a weapon
    uint32_t WeaponProperties(PPCContext& ctx, uint8_t* base, uint32_t actorId)
    {
        const uint32_t weapon = Call(ctx, base, actor_get_current_weapon, actorId);
        return weapon != kNone ? Call(ctx, base, character_get_weapon_properties, Load32(Actor(ctx, actorId) + 92), Load32(Data(ctx, weapon)))
                               : kNone;
    }
}

// Goes on to the next squad that has one of several tasks.
//   In:  r3 cursor {+0 this one, +2 next one, +4 task, +6 only the task that it has now counts, +8 more tasks, one bit each}
//   Out: r3 = address of the squad, or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(820AA268, squad_iterator_next, {
    const uint32_t cursor = ctx.r3.u32;
    // Unless one is found
    Store16(cursor, kLast);
    while (Load16(cursor + 2) != kLast)
    {
        // Which task does it have? A squad that is about to change has two
        const uint32_t next = Load16(cursor + 2), squad = Squad(ctx, next);
        const bool changes = Load8(cursor + 6) == 0 && Load8(squad + 170) != 0;
        const int32_t task = SignedShort(squad + (changes ? 102 : 98));
        // Is it the one wanted, or one of the others (32 bits in a word)?
        const bool fits =
            task == int32_t(SignedShort(cursor + 4)) || (task != -1 && (Load32(cursor + 8 + uint32_t(task >> 5) * 4) >> (task & 31) & 1) != 0);
        if (fits)
            Store16(cursor, next);
        Store16(cursor + 2, Load16(squad + 168));
        if (fits)
            return squad;
    }
    return 0;
})

// Goes on to the next squad that has a task.
//   In:  r3 cursor {+8 this one, +12 next one, +18 task}
//   Out: r3 = address of the squad, or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(82512088, squad_iterator_next_with_value, {
    const uint32_t cursor = ctx.r3.u32;
    Store32(cursor + 8, kNone);
    while (Load32(cursor + 12) != kNone)
    {
        const uint32_t next = Load32(cursor + 12), squad = Squad(ctx, next);
        Store32(cursor + 8, next);
        Store32(cursor + 12, SignedShort(squad + 168));
        if (Load16(squad + 98) == Load16(cursor + 18))
            return squad;
        // It has another one
        Store32(cursor + 8, kNone);
    }
    return 0;
})

// Takes a squad out of a list.
//   In:  r3 where the first one's number is (2 bytes); r4 squad
//   Out: r3 = 1, or 0 when it isn't in it
// (name unconfirmed)
H3_REPLACE_INT(82510F20, squad_list_remove, {
    const uint32_t first = ctx.r3.u32, wanted = ctx.r4.u32;
    // "link" is where the number of the next one stands
    uint32_t link = first;
    while (Load16(link) != kLast)
    {
        const uint32_t squad = Load16(link), next = Squad(ctx, squad) + 168;
        if (squad == (wanted & 0xFFFF))
        {
            // Found: let the one before point to the next
            Store16(link, Load16(next));
            return 1;
        }
        link = next;
    }
    return 0;
})

// Notes that an actor crouches or stands still when it fires, if its kind does that with this weapon.
//   In:  r3 actor {+1628}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820BF9A8, actor_update_steady_fire_flag, {
    const uint32_t actorId = ctx.r3.u32;
    constexpr uint32_t kStaysDown = 2;
    GuestFrame frame(ctx, base, 16);
    const uint32_t properties = WeaponProperties(ctx, base, actorId);
    if (properties != kNone && properties != 0 && (Load32(properties) & kStaysDown) != 0)
        Store8(Actor(ctx, actorId) + 1628, 1);
    return properties;
})

// Lets an actor aim at its target and shoot as it likes.
//   In:  r3 actor
//   Out: r3 is a leftover
// (name from the game's own list of behaviors: "vehicle_charge")
H3_REPLACE_INT(82530508, behavior_vehicle_charge_act, {
    const uint32_t actorId = ctx.r3.u32;
    constexpr uint32_t kNoBursts = 1;
    GuestFrame frame(ctx, base, 16);
    const uint32_t actor = Actor(ctx, actorId);
    LookAt(actor, kAimsAndTurns, kEnemy);
    Store8(actor + 1567, 1);
    Store8(actor + 1636, 1);
    // Some characters don't shoot in short bursts with this weapon
    const uint32_t properties = WeaponProperties(ctx, base, actorId);
    if (properties != kNone && properties != 0)
        Store8(actor + 1636, (Load32(properties) & kNoBursts) == 0);
    return properties;
})

// Keeps a flood creature that sneaks from jumping aside while it stands still, and lets it wait a bit longer.
//   In:  r3 actor {+20 its body, +2054 the counter}
//   Out: r3 = NONE
// (name from the game's own list of behaviors: "stealth_active_camo_control")
H3_REPLACE_INT(82571FC0, impulse_stealth_active_camo_control, {
    const uint32_t actorId = ctx.r3.u32;
    constexpr uint32_t kEntryBytes = 12;
    const uint32_t actor = Actor(ctx, actorId), data = Data(ctx, Load32(actor + 20));
    // Is it on the ground, and not on a wall? Then the evasion impulse is forbidden in this round
    if (Load32(data + SignedShort(data + 358)) == motor_states::kGround)
        Store32(Load32(kBehaviorTable + behaviors::kEvasionImpulse * kEntryBytes) + 8, Load32(kBehaviorRound));
    // From 1 to 9 go to 11 to 19
    const int32_t counter = SignedShort(actor + 2054);
    if (counter > 0 && counter < 10)
        Store16(actor + 2054, counter + 10);
    return kNone;
})

// Sets or clears a flag of an actor. It can't be set for one who drives certain vehicles.
//   In:  r3 actor {+825, +904 its vehicle, +2616 flags}; r4 1 set, 0 clear
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82504C30, actor_set_flag_2616_bit_11, {
    const uint32_t actorId = ctx.r3.u32, isSet = ctx.r4.u32;
    constexpr uint32_t kFlag = 0x800;
    const uint32_t actor = Actor(ctx, actorId);
    // Is it in a vehicle that forbids it? (What +825 means isn't known)
    if (True(isSet) && Load8(actor + 825) == 0 && Load32(actor + 904) != kNone && Load8(Data(ctx, Load32(actor + 904)) + 1099) != 0)
        return actorId;
    const uint32_t flags = Load32(actor + 2616);
    Store32(actor + 2616, True(isSet) ? flags | kFlag : flags & ~kFlag);
    return actorId;
})

// Begins to go through all actors that work on one task of an AI objective (or on a part of that task).
//   In:  r3 objective; r4 task; r5 cursor {+0 this one, +4 next one, +8 squad, +12 next squad, +16 objective, +18 task, +20 at the end}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820AA188, ai_task_actor_iterator_new, {
    const uint32_t objective = ctx.r3.u32, task = ctx.r4.u32, cursor = ctx.r5.u32;
    constexpr uint32_t kObjectiveBytes = 10;
    GuestFrame frame(ctx, base, 32);
    Store8(cursor + 20, 0);
    // The AI is off: nothing to go through
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
    {
        Store8(cursor + 20, 1);
        return objective;
    }
    Store16(cursor + 16, objective);
    Store16(cursor + 18, task);
    Store32(cursor, kNone);
    Store32(cursor + 8, kNone);
    // The objective knows its first squad, and the squad its first actor
    Store32(cursor + 12, SignedShort(TlsElement(ctx, tls::kObjectives, objective, kObjectiveBytes) + 4));
    const uint32_t squad = Call(ctx, base, squad_iterator_next_with_value, cursor);
    if (squad == 0)
        Store8(cursor + 20, 1);
    else
        Store32(cursor + 4, Load32(Squad(ctx, Load32(cursor + 8)) + 108));
    return squad;
})

// Goes on to the next actor that works on a task.
//   In:  r3 cursor from ai_task_actor_iterator_new
//   Out: r3 = address of the actor, or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(820AA338, ai_task_actor_iterator_next, {
    const uint32_t cursor = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    while (Load8(cursor + 20) == 0)
    {
        // The next one of this squad {.., +28 the one after it}
        const uint32_t actorId = Load32(cursor + 4);
        if (actorId != kNone)
        {
            const uint32_t actor = Actor(ctx, actorId);
            Store32(cursor, actorId);
            Store32(cursor + 4, Load32(actor + 28));
            return actor;
        }
        // No more actors in it: on to the next squad
        if (Call(ctx, base, squad_iterator_next_with_value, cursor) == 0)
            Store8(cursor + 20, 1);
        else
            Store32(cursor + 4, Load32(Squad(ctx, Load32(cursor + 8)) + 108));
    }
    Store32(cursor, kNone);
    return 0;
})
