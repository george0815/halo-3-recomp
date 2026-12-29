// AI actors: behaviours, targets, teams and vehicle seats (docs/ROADMAP.md 6.4).
//
// Actors changing what they do: entering a stance, taking or dropping a target, moving to the next step of a plan,
// switching team, waking up, and choosing a seat in a vehicle.
//
// Natives: each H3_REPLACE_* below replaces the recompiled function at its address, checked against it by replaying
// recorded calls (H3Native/README.md explains how to read them). Names are ours, not the original symbols ("name
// unconfirmed"). Each stores in the original's order (missed_stores.h).
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "native_helpers.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"

#include <atomic>
#include <climits>
#include <cmath>
#include <cstdint>
#include <optional>

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CA90, teams_are_allied);
H3_GAME_FUNCTION(820AA188, ai_task_actor_iterator_new);
H3_GAME_FUNCTION(820AA338, ai_task_actor_iterator_next);
H3_GAME_FUNCTION(820ADB80, actor_has_free_unit);
H3_GAME_FUNCTION(820ADCF0, character_get_general_properties);
H3_GAME_FUNCTION(820AFAF0, prop_reference_get_visibility_record);
H3_GAME_FUNCTION(820B67E0, actor_behavior_choose_child);
H3_GAME_FUNCTION(820B6938, actor_choose_next_behavior);
H3_GAME_FUNCTION(820C49E0, behavior_melee_charge_wants);
H3_GAME_FUNCTION(820C8898, actor_get_morph_form);
H3_GAME_FUNCTION(820C9B58, ai_sector_path_test);
H3_GAME_FUNCTION(820CB738, actor_get_squad_leader_relation);
H3_GAME_FUNCTION(820FB3F8, game_audibility_lookup_new);
H3_GAME_FUNCTION(820FB4D0, game_audibility_rooms_door_bit);
H3_GAME_FUNCTION(820FB5B0, game_audibility_get_room_distance);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(8250B430, actor_request_morph);  // actor_request_set
H3_GAME_FUNCTION(8250B490, actor_change_form);
H3_GAME_FUNCTION(8250B640, actor_task_has_setting);
H3_GAME_FUNCTION(8250B6E8, actor_may_change_form);
H3_GAME_FUNCTION(8250B800, actor_get_morph_forms);
H3_GAME_FUNCTION(825123B8, actor_find_nearest_player);
H3_GAME_FUNCTION(82518ED8, character_get_morph_properties);
H3_GAME_FUNCTION(82519CF8, actor_entered_vehicle);
H3_GAME_FUNCTION(8251AE28, actor_forget_target_slot);
H3_GAME_FUNCTION(8251AF98, actor_give_up_seat);
H3_GAME_FUNCTION(8252A618, behavior_choose_from_list);
H3_GAME_FUNCTION(8254D740, squad_wake_up);
H3_GAME_FUNCTION(8254F7D0, actor_set_weapon_raised);
H3_GAME_FUNCTION(82559FA0, actor_leave_moving_cover);
H3_GAME_FUNCTION(8255A1B8, actor_set_conversation_target);
H3_GAME_FUNCTION(825622D8, actor_recent_values_reset);
H3_GAME_FUNCTION(82564B68, actor_prop_raise_awareness);
H3_GAME_FUNCTION(825722D0, actor_perceived_target_priority_get);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    namespace behaviors = h3::native::behaviors;
    using h3::native::Call;
    using h3::native::GuestFrame;

    // The s16 at an address, sign-extended.
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }

    // An object's entry in the object table (16 bytes): +0 its salt, +3 its type, +12 where its data is
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }

    // An object's data from its handle (the same as ObjectOf).
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }
}

// Begins to idle: the actor goes into state 3 (+768) with its weapon raised.
//   In:  r3 actor
//   Out: r3 = 1
// (name from the game's own list of behaviors: "idle")
H3_REPLACE_INT(82536B40, behavior_idle_begin, {
    uint32_t actor = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    uint32_t data = Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (actor & 0xFFFF) * 2700;
    // An actor without a body has no weapon to raise
    uint32_t unit = Load32(data + 20);
    Store16(data + 768, 3);
    if (unit != kNone)
        Call(ctx, base, actor_set_weapon_raised, actor, 1u, 0u);
    return 1;
})

// Puts an actor in state 4 (+768) with its weapon lowered.
//   In:  r3 actor handle
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8252E2A0, actor_set_stance_4, {
    uint32_t actor = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    uint32_t data = Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (actor & 0xFFFF) * 2700;
    // An actor without a body has no weapon to lower
    uint32_t unit = Load32(data + 20);
    Store16(data + 768, 4);
    if (unit != kNone)
        Call(ctx, base, actor_set_weapon_raised, actor, 0u, 0u);
    return 1;
})

// Begins to save itself: the actor goes into state 4 (+768) with its weapon lowered. Not if it has gone berserk (+834).
//   In:  r3 actor; r4 the behavior's state {+36 done}
//   Out: r3 = 1, or 0 when it doesn't
// (name from the game's own list of behaviors: "self_preservation")
H3_REPLACE_INT(8253CB68, behavior_self_preservation_begin, {
    uint32_t actor = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t data = Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (actor & 0xFFFF) * 2700;
    // Refused
    if (Load8(data + 834) != 0)
        return 0;
    // An actor without a body has no weapon to lower
    uint32_t unit = Load32(data + 20);
    Store8(data + 831, 0);
    Store16(data + 768, 4);
    if (unit != kNone)
        Call(ctx, base, actor_set_weapon_raised, actor, 0u, 0u);
    // Tell the behaviour that this is done
    Store8(state + 36, 1);
    Call(ctx, base, actor_recent_values_reset, actor);
    return 1;
})

// Chooses what an actor does on its retreat; it is in state 5 (+768) then.
//   In:  r3 actor; r4 and r5 passed along
// The registers r8 to r11 are set as the original leaves them, in case sub_820B67E0 reads them.
// (name from the game's own list of behaviors: "retreat")
H3_REPLACE_INT(8253AB00, behavior_retreat_decide, {
    // Actors are 2700 bytes each
    uint32_t actors = Load32(objects::TlsSlot(ctx, tls::kActors) + 68), data = (ctx.r3.u32 & 0xFFFF) * 2700 + actors;
    Store16(data + 768, 5);
    Store8(data + 1630, 1);
    ctx.r8.u64 = 5;  // the registers the original leaves for the callee
    ctx.r9.u64 = 1;
    ctx.r10.u64 = actors;
    ctx.r11.u64 = data;
    Call(ctx, base, actor_behavior_choose_child);
    return ctx.r3.u32;
})

// Gives an actor a vehicle that it should get into, or none.
// Letting go of the old one clears the actor's name from the seat there (vehicle_seat_get_next_user reads it) and its
// part in a conversation about it.
//   In:  r3 actor handle; r4 vehicle or NONE; r5 whether it was ordered to: then it starts sooner
//   Out: actor +1360 = the vehicle, +1376 = how far it has come (1 = just begun, 3 = it goes to its seat, more = it
//        sits there), +1378 = when it may start: one second from now, or half a second, in ticks
// (name unconfirmed)
H3_REPLACE_INT(8251A030, actor_set_vehicle_to_enter, {
    uint32_t actor = ctx.r3.u32, vehicle = ctx.r4.u32;
    bool quick = (ctx.r5.u32 & 0xFF) != 0;
    GuestFrame frame(ctx, base, 112);
    // It is on its way to that one already
    uint32_t data = TlsElement(ctx, tls::kActors, actor, 2700), old = Load32(data + 1360);
    if (vehicle == old)
        return actor;
    constexpr uint32_t kOne = 0x820221FC, kQuick = 0x82022DC0;  // 1.0; 0.5
    // Let go of the old one: +1364 which part of the vehicle, +1374 which seat of that
    uint32_t oldPart = Load32(data + 1364), oldSeat = Load16(data + 1374);
    uint32_t result = Call(ctx, base, actor_forget_target_slot, actor);
    // ... and what the actor was saying about it
    if (Load32(data + 1456) == Load32(data + 1360))
        result = Call(ctx, base, actor_set_conversation_target, actor, kNone);
    // Then store the new one, with everything about the old one cleared
    uint32_t global = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    Store16(data + 1384, 0);
    int32_t time = int16_t(Load16(global + 4));
    Store32(data + 1364, kNone);
    Store16(data + 1374, 0xFFFF);
    Store32(data + 1360, vehicle);
    Store16(data + 1372, 0);
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // In how many ticks it may start: ticks a second * 1 or 0.5, plus a half to round to the nearest. The
        // original works this out on the stack
        uint32_t slot = frame.Address(0);
        Store64(slot, uint64_t(int64_t(time)));
        double value = Single(Single(double(time)) * Real(quick ? kQuick : kOne) + Real(kQuick));
        int32_t ticks = ppc::Fctiwz(value);
        Store32(slot, uint32_t(ticks));
        Store16(data + 1378, uint32_t(ticks));
    }
    if (quick)
        Store16(data + 1372, 4);
    // A new vehicle: begin at step 1
    if (vehicle != kNone)
    {
        Store16(data + 1382, 0);
        Store16(data + 1376, 1);
        return result;
    }
    // No vehicle any more. If it was under way with the old one, finish that properly
    if (Short(data + 1376) >= 2)
        result = Call(ctx, base, actor_entered_vehicle, actor, old, oldPart, oldSeat);
    Store16(data + 1376, 0);
    return result;
})

// Gives a command script something to shoot at, or tells it to stop.
//   In:  r3 actor handle; r4 command script; r5 whether to shoot
//   Out: script +288 = shooting or not, +292 = 1, +296 = the target (sub_825123B8)
// (name unconfirmed)
H3_REPLACE_INT(82512E60, actor_set_firing_target_slot, {
    uint32_t actor = ctx.r3.u32, handle = ctx.r4.u32;
    // No script or no actor
    if (handle == kNone || actor == kNone)
        return actor;
    GuestFrame frame(ctx, base, 16);
    // Command scripts are 392 bytes each
    uint32_t slot = Load32(objects::TlsSlot(ctx, tls::kCommandScripts) + 68) + (handle & 0xFFFF) * 392;
    if ((ctx.r5.u32 & 0xFF) != 0)
    {
        // Shoot: let sub_825123B8 pick at what
        uint32_t target = Call(ctx, base, actor_find_nearest_player, actor);
        if (target != kNone)
        {
            Store32(slot + 296, target);
            Store16(slot + 292, 1);
            Store8(slot + 288, 1);
            return target;
        }
        // Nothing to shoot at
        Store8(slot + 288, 0);
        return target;
    }
    Store8(slot + 288, 0);
    return actor;
})

// Moves one of an actor's running groups of behaviours on to its next behaviour.
// Tries the current one first (sub_820B6938). When that has nothing more to do, the next in the list for this
// type of actor (the table at 0x8289CE70) is chosen by sub_8252A618.
//   In:  r3 actor handle; r4 which group (0 to 7); r5 passed along
//   Out: r3 = the behaviour, or NONE; the group's +2 = its place in the list
// (name from the game's own list of behaviors: "scarab_search")
H3_REPLACE_INT(8252A740, behavior_scarab_search_decide, {
    uint32_t actor = ctx.r3.u32, slot = ctx.r4.u32, r5 = ctx.r5.u32;
    GuestFrame frame(ctx, base, 96);
    // `at(98)` is the place that is at +98 in the original's stack
    auto at = [&](uint32_t offset) { return frame.Address(offset - 80); };
    Store16(at(98), 0);
    Store16(at(96), 0xFFFF);
    uint32_t data = TlsElement(ctx, tls::kActors, actor, 2700);
    // There are 8 groups; a list at +628 (314 * 2) says where each one is
    int32_t index = int16_t(slot);
    if (index < 0 || index >= 8)
        return kNone;
    uint32_t move = data + uint32_t(Short(data + uint32_t(index + 314) * 2)) + 116;
    if (move == 0)
        return kNone;
    // Which place in the list it is at now
    uint32_t step = Load16(move + 2);
    // First ask the present behaviour. -3 means stop altogether, -1 "nothing more to do", anything else is the
    // answer
    uint32_t result = Call(ctx, base, actor_choose_next_behavior, actor, slot, r5, at(100));
    int32_t answer = int16_t(result);
    if (answer == -3)
        return kNone;
    if (answer != -1)
        return result;
    // The list for this kind of group (25 entries each) and this type of actor: where it begins and how long it is
    uint32_t row = uint32_t((Short(data + 4) + Short(move) * 25) * 4);
    uint32_t steps = kAllBehaviorChildren + uint32_t(Short(kBehaviorChildLists + row) << 2);
    int32_t count = int8_t(Load8(kBehaviorChildLists + 2 + row)), current = int16_t(step);
    // That was the last one
    if (current >= count - 1)
        return result;
    // Try the ones after it
    int32_t next = current == -1 ? 0 : current + 1;
    Store32(at(84), at(96));
    result = Call(ctx, base, behavior_choose_from_list, actor, steps, uint32_t(int32_t(int16_t(next))), uint32_t(count), move, r5, kNone,
        at(98));
    // Remember which one it is now
    if (int16_t(result) != -1)
        Store16(move + 2, Load16(at(96)));
    return result;
})

// Tells whether a squad has a moving member whose rank is below what its task asks for.
// Only asked by an actor whose relation to the squad's leader is 3 (actor_get_squad_leader_relation).
//   In:  r3 actor handle
//   Out: r3 = 1 when another member's rank (its character's +6) is under the task's (+8 of its record)
// (name unconfirmed)
H3_REPLACE_INT(82501738, actor_squad_has_low_rank_member, {
    uint32_t actor = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    uint32_t iterator = frame.Address(0);
    // Only for the squad's leader
    if (int16_t(Call(ctx, base, actor_get_squad_leader_relation, actor)) != 3)
        return 0;
    // Go from the actor to its squad, and from there to the objective and the task it has
    uint32_t actors = Load32(objects::TlsSlot(ctx, tls::kActors) + 68);
    uint32_t data = actors + (actor & 0xFFFF) * 2700;
    uint32_t squads = Load32(objects::TlsSlot(ctx, tls::kSquads) + 68), places = objects::TlsSlot(ctx, tls::kTaskRecords);
    uint32_t groups = Load32(objects::TlsSlot(ctx, tls::kObjectives) + 68);
    uint32_t squad = (Load32(data + 48) & 0xFFFF) * 176 + squads;
    uint32_t group = Load16(squad + 96), member = Load16(squad + 98);
    // The task's record has the rank it asks for. All tasks are in one list; the objective says where its own begin
    int32_t place = int16_t(Load16(groups + group * 10 + 2) + member);
    int32_t rank = int16_t(Load16(places + uint32_t(place * 56) + 8));
    // Go through everyone who has the same task
    Call(ctx, base, ai_task_actor_iterator_new, group, member, iterator);
    while (Call(ctx, base, ai_task_actor_iterator_next, iterator) != 0)
    {
        double zero = Real(0x8202251C);  // 0.0
        uint32_t other = Load32(iterator);
        // Not ourselves
        if (other == actor)
            continue;
        uint32_t otherData = (other & 0xFFFF) * 2700 + actors, theirs = 0;
        // The rank is in the character's tag
        uint32_t info = Call(ctx, base, character_get_general_properties, Load32(otherData + 92));
        if (info != 0)
            theirs = Load16(info + 6);
        uint32_t unit = Load32(otherData + 20);
        if (unit != kNone)
        {
            // A unit for which both of these are 0 doesn't count
            uint32_t unitData = Data(ctx, unit);
            if (Real(unitData + 248) == zero && Real(unitData + 252) == zero)
                continue;
        }
        // Found one below it
        if (int16_t(theirs) < rank)
            return 1;
    }
    return 0;
})

// Moves an actor, and the unit or swarm it controls, to another team.
//   In:  r3 actor handle; r4 team
//   Out: actor +32 and its units' teams. If that makes it an ally or an enemy of the players, it looks at all its
//        targets again (sub_8251AF98)
// (name unconfirmed)
H3_REPLACE_INT(82500580, actor_set_team, {
    uint32_t actor = ctx.r3.u32, team = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t data = TlsElement(ctx, tls::kActors, actor, 2700);
    // +7 says whether it controls a swarm (many small creatures) instead of one unit
    uint32_t swarm = Load8(data + 7), old = Load16(data + 32);
    Store16(data + 32, team);
    if (swarm == 0)
    {
        // Just one unit
        uint32_t unit = Load32(data + 20);
        if (unit != kNone)
            Store32(Data(ctx, unit) + 376, uint32_t(int32_t(int16_t(team))));
    }
    else
    {
        // Go through all creatures of the swarm
        uint32_t group = Load32(objects::TlsSlot(ctx, tls::kSwarms) + 68) + (Load32(data + 24) & 0xFFFF) * 52;
        for (uint32_t member = Load32(group + 24); member != kNone;)
        {
            uint32_t memberData = Data(ctx, member);
            // The list should end before this; the original stops here too
            if (Load32(memberData + 368) != 0)
                break;
            uint32_t link = memberData + uint32_t(Short(memberData + 374));
            if (link == 0)
                break;
            Store16(memberData + 366, team);
            member = Load32(link + 12);
        }
    }
    // Without a target there is nothing to look at again
    if (Load32(data + 1360) == kNone)
        return actor;
    int32_t was = int16_t(old), now = int16_t(team);
    uint32_t result = uint32_t(now);
    if (was == now)
        return result;
    // Was it on the players' side (team 1), and is it now?
    bool friendlyNow = true, friendlyWas = true;
    if (now != 1)
    {
        result = Call(ctx, base, teams_are_allied, uint32_t(now), 1u);
        friendlyNow = True(result);
    }
    if (was != 1)
    {
        result = Call(ctx, base, teams_are_allied, uint32_t(was), 1u);
        friendlyWas = True(result);
    }
    // It has changed sides
    if (friendlyNow != friendlyWas)
        return Call(ctx, base, actor_give_up_seat, actor);
    return result;
})

// Wakes an actor up or puts it to sleep.
// Sleeping actors cost no time, so the game only keeps the ones that matter awake.
//   In:  r3 actor handle; r4 1 to wake, 0 to sleep
//   Out: actor +9, +72 when it first woke, +76 when it fell asleep; the count of active actors (the globals of the AI
//        +1010); waking also wakes its clump and squad. r3 = 1, or 0 when it can't wake
// (name unconfirmed)
H3_REPLACE_INT(825006F0, actor_set_active, {
    uint32_t actor = ctx.r3.u32, on = ctx.r4.u32 & 0xFF;
    GuestFrame frame(ctx, base, 32);
    uint32_t data = TlsElement(ctx, tls::kActors, actor, 2700);
    // Nothing changes
    if (Load8(data + 9) == on)
        return 1;
    if (on != 0)
    {
        // Waking up needs a unit that is free
        if (!True(Call(ctx, base, actor_has_free_unit, actor)))
            return 0;
        // Note when it first woke up
        uint32_t started = Load32(data + 72);
        Store8(data + 9, 1);
        if (started == kNone)
            Store32(data + 72, Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
        // One more actor is awake
        uint32_t counts = objects::TlsSlot(ctx, tls::kAiGlobals);
        Store16(counts + 1010, Load16(counts + 1010) + 1);
        // Wake its clump (group of actors) as well
        uint32_t position = Load32(data + 108);
        if (position != kNone)
        {
            uint32_t entry = Load32(objects::TlsSlot(ctx, tls::kClumps) + 68) + (position & 0xFFFF) * 264;
            if (Load8(entry + 36) == 0)
            {
                Store8(entry + 36, 1);
                Store32(entry + 44, Load32(0x82022838));  // 0.05
            }
        }
        // And its squad, unless flag 0x80 says otherwise
        uint32_t squad = Load32(data + 48);
        if (squad != kNone && (Load16(Load32(objects::TlsSlot(ctx, tls::kSquads) + 68) + (squad & 0xFFFF) * 176 + 2) & 0x80) == 0)
            Call(ctx, base, squad_wake_up, squad);
        return 1;
    }
    // Going to sleep: note when, and end what it was doing
    uint32_t task = Load32(data + 1452);
    Store8(data + 9, 0);
    Store32(data + 76, Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
    if (task != kNone)
        Call(ctx, base, actor_leave_moving_cover, actor);
    // One fewer is awake
    uint32_t counts = objects::TlsSlot(ctx, tls::kAiGlobals);
    Store16(counts + 1010, Load16(counts + 1010) - 1);
    return 1;
})

// Whether an actor goes on sneaking up to its enemy. When it is near enough and the enemy doesn't know it, that is over: it hits.
//   In:  r3 actor; r4 to r6 passed along
//   Out: r3 = -2 (go on) or -1 (over: another behavior is chosen). Without a target, r3 is what the check left in r7
// (name from the game's own list of behaviors: "stealth_stalk")
H3_REPLACE_INT(82572418, behavior_stealth_stalk_check, {
    uint32_t actor = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Set r7 by hand: the original sets it before this call, and returns what is left in it
    ctx.r7.u64 = kNone;
    Call(ctx, base, actor_perceived_target_priority_get);
    // It can't sneak any more
    if (int16_t(ctx.r3.u32) == 0)
        return ctx.r7.u32;
    uint32_t data = TlsElement(ctx, tls::kActors, actor, 2700);
    // What the character's tag says about changing form, and what the actor knows about its target
    uint32_t role = Call(ctx, base, character_get_morph_properties, Load32(data + 92));
    uint32_t entry = Load32(objects::TlsSlot(ctx, tls::kPropReferences) + 68) + (Load32(data + 1196) & 0xFFFF) * 60;
    // What the actor itself remembers about the target (256 bytes each; what we need starts at +116)
    uint32_t target = 0, handle = Load32(entry + 20);
    if (handle != kNone)
    {
        uint32_t element = Load32(objects::TlsSlot(ctx, tls::kTrackings) + 68) + ((handle & 0xFFFF) << 8);
        if (element != 0)
            target = element + 116;
    }
    // A long list of limits, all of which have to be met
    int32_t kindOf = int8_t(Load8(entry + 28));
    bool nearEnough = kindOf >= 1 && kindOf <= 2 && Load8(data + 822) != 0 && Real(entry + 52) < Real(role + 188) &&
                Short(target + 2) >= 6 && int8_t(Load8(target + 52)) >= 3 && Real(target + 64) < Real(0x82022510);  // 0.8
    // And would it hit the enemy now (behavior_melee_charge_wants)? Then let it
    if (nearEnough && int16_t(Call(ctx, base, behavior_melee_charge_wants, actor)) > 0)
        return behaviors::kIsOver;
    return behaviors::kGoOn;
})

// Has a flood creature that shoots change its form when its enemy comes nearer than its character's limit (+200).
// Tries form 1 (tank), then 2 (sneaks), whichever is allowed and isn't its form already.
//   In:  r3 actor
//   Out: r3 = NONE always; the change itself is begun by sub_8250B490
// (name from the game's own list of behaviors: "ranged_proximity_morph")
H3_REPLACE_INT(82573278, impulse_ranged_proximity_morph, {
    uint32_t actor = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t data = TlsElement(ctx, tls::kActors, actor, 2700), character = Load32(data + 92);
    // What the character's tag says about changing form; most characters can't
    uint32_t forms = Call(ctx, base, character_get_morph_properties, character);
    if (forms == 0)
        return kNone;
    // It is in the middle of something
    if (True(Call(ctx, base, unit_has_active_stimulus, Load32(data + 20))))
        return kNone;
    // Without a target there is no distance
    uint32_t handle = Load32(data + 1196);
    if (handle == kNone)
        return kNone;
    // The limit from the tag, or 2 when that isn't filled in
    double limit = Real(forms + 200);
    uint32_t entry = Load32(objects::TlsSlot(ctx, tls::kPropReferences) + 68) + (handle & 0xFFFF) * 60;
    constexpr uint32_t kBase = 0x820242D8;  // 2.0
    if (!(limit > Real(kBase - 7612)))
        limit = Real(kBase);
    // Too far away
    if (!(Real(entry + 52) < limit))
        return kNone;
    // May it take form 1? Or else form 2?
    uint32_t form;
    if (True(Call(ctx, base, actor_may_change_form, actor, 0u, 1u)))
        form = 1;
    else
    {
        if (!True(Call(ctx, base, actor_may_change_form, actor, 0u, 2u)))
            return kNone;
        form = 2;
    }
    // It has that form already
    if (Load32(forms + form * 16 + 12) == character)
        return kNone;
    // Start the change
    if (!True(Call(ctx, base, actor_change_form, actor, form, form == 1 ? 1u : 0u, 0u)))
        return kNone;
    if (form == 1)
        return kNone;
    if (True(Call(ctx, base, actor_task_has_setting, actor, 1u)))
        return kNone;
    // sub_8250B430 also uses r4, so set the other registers by hand and leave that one alone
    ctx.r3.u64 = actor;  // r4 as sub_8250B640 left it, as in the original
    ctx.r5.u64 = 1;
    ctx.r6.u64 = 0;
    ctx.r7.u64 = 0;
    Call(ctx, base, actor_request_morph);
    return kNone;
})

// Lets a Flood actor take the form others in its clump have.
// Asks each actor of the clump near enough (+224 of the character's morph properties) for its form.
//   In:  r3 actor handle
//   Out: r3 = NONE always; the change itself is started by sub_8250B490
// (name from the game's own list of behaviors: "group_morph_impulse")
H3_REPLACE_INT(8250C148, impulse_group_morph, {
    uint32_t actor = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    uint32_t actors = Load32(objects::TlsSlot(ctx, tls::kActors) + 68), data = actors + (actor & 0xFFFF) * 2700;
    // What the character's tag says about changing form; most characters can't
    uint32_t vehicle = Call(ctx, base, character_get_morph_properties, Load32(data + 92));
    if (vehicle == 0)
        return kNone;
    // Its clump (group of actors)
    uint32_t position = Load32(data + 108);
    if (position == kNone)
        return kNone;
    // The form it has now
    int32_t own = int16_t(Call(ctx, base, actor_get_morph_form, actor));
    uint32_t entry = Load32(objects::TlsSlot(ctx, tls::kClumps) + 68) + (position & 0xFFFF) * 264;
    int32_t chosen = -1;
    // Go through the actors of the clump
    for (uint32_t next = Load32(entry + 32); next != kNone;)
    {
        uint32_t current = next, other = actors + (current & 0xFFFF) * 2700;
        next = Load32(other + 112);
        // How far away is it? Pythagoras in three directions
        double distance;
        {
            ppc::FlushModeOff flushModeOff(ctx);
            double dz = Single(Real(other + 864) - Real(data + 864)), dx = Single(Real(other + 856) - Real(data + 856));
            double dy = Single(Real(other + 860) - Real(data + 860));
            double sum = Single(dy * dy + Single(dx * dx + Single(dz * dz)));
            distance = Single(std::sqrt(sum));
        }
        if (!(distance < Real(vehicle + 224)))  // so that "not a number" counts as too far, as on the console
            continue;
        // Ask for its forms; the answers go to the stack
        Store32(frame.Address(8), kNone);
        Store32(frame.Address(4), kNone);
        Store8(frame.Address(0), 0);
        if (!True(Call(ctx, base, actor_get_morph_forms, current, frame.Address(8), frame.Address(4), frame.Address(0))))
            continue;
        if (Load8(frame.Address(0)) == 0)
            continue;
        // Only a form that we don't have, and not form 2
        uint32_t seat = Load32(frame.Address(4));
        if (seat == kNone || int32_t(seat) == own || seat == 2)
            continue;
        // And only if we may
        if (!True(Call(ctx, base, actor_may_change_form, actor, 0u, seat)))
            continue;
        chosen = int16_t(seat);
        break;
    }
    if (chosen == -1)
        return kNone;
    // Start the change
    Call(ctx, base, actor_change_form, actor, uint32_t(chosen), 1u, 0u);
    return kNone;
})

// Notes that an actor has reacted to something it knows about, and makes it more aware of it.
//   In:  r3 actor handle; r4 prop reference; r5 the kind of reaction (1, 2 or 3)
//   Out: flag 16 on the prop's state, and 32 for kind 3; r3 is what sub_82564B68 left
// (name unconfirmed)
H3_REPLACE_INT(82553698, actor_prop_acknowledge, {
    uint32_t actor = ctx.r3.u32, seat = ctx.r4.u32;
    int32_t kind = int16_t(ctx.r5.u32);
    if (seat == kNone)
        return actor;
    GuestFrame frame(ctx, base, 16);
    // Find what the actor knows about it
    uint32_t entry = Call(ctx, base, prop_reference_get_visibility_record, seat);
    if (entry == 0)
        return 0;
    // Turn on flag 16, and 32 as well for kind 3
    uint32_t flags = Load16(entry) | 16;
    Store16(entry, flags);
    if (kind == 3)
        Store16(entry, flags | 32);
    // Each kind of reaction has a number for what caused it
    uint32_t mode = kind == 1 ? 25u : kind == 2 ? 24u : kind == 3 ? 27u : kNone;
    ctx.f1.f64 = Real(0x820221FC);  // 1.0
    return Call(ctx, base, actor_prop_raise_awareness, actor, seat, 4u, mode);
})

// Finds every cluster (a small area of the level) from which sound can reach one cluster.
// The answer is kept until another cluster is asked for.
//   In:  r3 the cluster {BSP, cluster}
//   Out: r3 = a set with one bit per cluster, 32 bytes per BSP: those less than 40 away through open doors
// (name unconfirmed)
H3_REPLACE_INT(8251B9D8, clusters_in_earshot_get, {
    uint32_t team = ctx.r3.u32;
    uint32_t table = objects::TlsSlot(ctx, tls::kAiGlobals);
    // The same cluster as last time: the answer is still there
    if (int16_t(team) == Short(table + 1148))
        return table + 1152;
    // Set up a lookup on the stack
    GuestFrame frame(ctx, base, 256);
    uint32_t key = frame.Address(0), state = frame.Address(16);
    Call(ctx, base, game_audibility_lookup_new, state, Load32(kScenarioTagNumber), Load32(kZoneSet));
    // Which parts (BSPs) of the map are loaded: one bit each
    uint32_t active = Load32(kActiveParts);  // which parts of the level are loaded: a bit for each
    uint32_t types = Load32(kScenario);  // the level's definition (the "scenario")
    // Start with an empty set
    Call(ctx, base, memory_fill, table + 1152, 0u, 512u);
    double limit = Real(0x8202A318);  // 40.0
    // Go through all parts that are loaded
    for (int32_t i = 0; i < int32_t(Load32(types + 20)); ++i)
    {
        if ((objects::ShiftBit(uint32_t(i)) & active) == 0)
            continue;
        int32_t type = int8_t(uint32_t(i));
        Store8(key + 1, 0);
        Store8(key, uint32_t(type));
        // How many clusters does this one have?
        uint32_t definition = objects::RawTagAddress(Load32(Load32(types + 24) + uint32_t(i) * 108 + 12));
        if (int32_t(Load32(definition + 180)) <= 0)
            continue;
        for (uint32_t marker = 0;;)
        {
            // Is there a closed door in between?
            if (!True(Call(ctx, base, game_audibility_rooms_door_bit, state, team, uint32_t(Load16(key)))))
            {
                // How far does the sound have to go? (r4 and r5 are still right from the call before)
                ctx.r3.u64 = state;  // r4 and r5 as sub_820FB4D0 left them
                Call(ctx, base, game_audibility_get_room_distance);
                bool near;
                {
                    ppc::FlushModeOff flushModeOff(ctx);
                    near = ctx.f1.f64 < limit;
                }
                if (near)
                {
                    // Near enough: turn on its bit. >> 5 finds the word (32 bits in each), & 31 the bit in it. (type
                    // + 36) << 5 is 1152 + 32 bytes for each part of the map
                    uint32_t word = table + uint32_t((type + 36) << 5) + (marker >> 5) * 4;
                    Store32(word, objects::ShiftBit(marker & 31) | Load32(word));
                }
            }
            // On to the next one; the number is one byte
            marker = (marker + 1) & 0xFF;
            Store8(key + 1, marker);
            if (!(int32_t(marker) < int32_t(Load32(definition + 180))))
                break;
        }
    }
    // Remember which cluster this answer is for
    Store16(table + 1148, team);
    return table + 1152;
})

// Finds the ground surface under a point by going there in a straight line from a known one.
//   In:  r3 start; r4 the surface it is on; r5 the point; r6 where to put the answer; r7 passed along
//   Out: r3 = 1 with the surface, or 0 when something is in the way. No distance gives r4 back
// (name unconfirmed)
H3_REPLACE_INT(8251B830, ai_surface_reached_get, {
    uint32_t from = ctx.r3.u32, id = ctx.r4.u32, point = ctx.r5.u32, out = ctx.r6.u32;
    uint64_t seventh = ctx.r7.u64;
    GuestFrame frame(ctx, base, 96);
    uint32_t offset = frame.Address(0), hit = frame.Address(16);
    double zero;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // The direction to the point, seen from above: the height is left at 0
        double x = Single(Real(point) - Real(from)), y = Real(point + 4);
        zero = Real(0x8202251C);  // 0.0
        StoreFloat(offset, x);
        y = Single(y - Real(from + 4));
        StoreFloat(offset + 8, zero);
        StoreFloat(offset + 4, y);
    }
    // Make its length 1. The old length comes back in f1
    Call(ctx, base, vector3d_normalize, offset);
    // We are there already
    if (!(ctx.f1.f64 > zero))
    {
        Store32(out, id);
        return 1;
    }
    // Set the registers by hand for the function that follows a ray along the ground
    ctx.r3.u64 = from;
    ctx.r4.u64 = id;
    ctx.r5.u64 = Load32(kUsualPathSettings);
    ctx.r6.u64 = offset;
    ctx.r7.u64 = seventh;
    ctx.r8.u64 = 0;
    ctx.r9.u64 = hit;
    Call(ctx, base, ai_sector_path_test);
    // Something is in the way
    if ((ctx.r3.u32 & 0xFF) != 0)
        return 0;
    // The surface where the ray ended
    Store32(out, Load32(hit + 16));
    return 1;
})
