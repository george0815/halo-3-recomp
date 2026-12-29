// What actors forget when a thing or an enemy is gone, one step of an actor, how it reacts to an attack, and the tasks of an objective: which
// squad may take which task, and how far away it is.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/character_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"
#include "types/string_names.h"
#include "types/way_links.h"

#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace characters = h3::native::characters;  // the kinds of characters

H3_GAME_FUNCTION(82088C60, tag_resource_data_get);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A8730, unit_control_begin);
H3_GAME_FUNCTION(820A8828, unit_control_apply);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820AA268, squad_iterator_next);
H3_GAME_FUNCTION(820AAA70, scenario_tree_iterator_next);
H3_GAME_FUNCTION(820AAB70, scenario_tree_query_new);
H3_GAME_FUNCTION(820ADB80, actor_has_free_unit);
H3_GAME_FUNCTION(820AE510, actor_get_current_weapon);
H3_GAME_FUNCTION(820AE6C8, actor_stamp_behaviors);
H3_GAME_FUNCTION(820AE780, actor_perception_update);
H3_GAME_FUNCTION(820AFBC8, actor_alertness_drift);
H3_GAME_FUNCTION(820B4980, actor_update_squad_zone_choice);
H3_GAME_FUNCTION(820B4A98, actor_update_conversation_target);
H3_GAME_FUNCTION(820B4C98, actor_choose_target);
H3_GAME_FUNCTION(820B4F70, actor_key_slot_set);
H3_GAME_FUNCTION(820B5DA8, actor_update_orders);
H3_GAME_FUNCTION(820B6060, actor_group_slots_expire);
H3_GAME_FUNCTION(820B6130, actor_choose_behaviors);
H3_GAME_FUNCTION(820B75A0, actor_obey_command_script);
H3_GAME_FUNCTION(820B7C88, actor_update_way);
H3_GAME_FUNCTION(820B7FD8, ai_point_distance_squared_to_position);
H3_GAME_FUNCTION(820B8238, actor_release_point);
H3_GAME_FUNCTION(820B8308, actor_update_movement);
H3_GAME_FUNCTION(820BC0D8, actor_update_looking);
H3_GAME_FUNCTION(820BD378, actor_update_shooting);
H3_GAME_FUNCTION(820BF420, actor_update_timers);
H3_GAME_FUNCTION(820C3C40, prop_has_vehicle);
H3_GAME_FUNCTION(820D4C50, ai_handle_get_actor);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820FAF30, object_tell_groups_nearby);
H3_GAME_FUNCTION(8211AB20, squad_actor_iterator_new);
H3_GAME_FUNCTION(8211AB80, squad_actor_iterator_next);
H3_GAME_FUNCTION(8222B760, breakable_surface_is_whole);
H3_GAME_FUNCTION(823272C8, unit_update_held_flags);
H3_GAME_FUNCTION(824FAE50, driver_wait_for_player);
H3_GAME_FUNCTION(824FB468, actor_comment_on_stare);
H3_GAME_FUNCTION(824FD228, script_actions_forget_object);
H3_GAME_FUNCTION(82503B98, actor_update_sense_timers);
H3_GAME_FUNCTION(82503D08, actor_update_boarding);
H3_GAME_FUNCTION(82504330, actor_activity_counters_update);
H3_GAME_FUNCTION(82504CD0, actor_send_controls);
H3_GAME_FUNCTION(825061D8, ai_reference_iterator_new);
H3_GAME_FUNCTION(825063C0, squad_iterator_next_filtered);
H3_GAME_FUNCTION(8250B5C8, character_get_morph_form);
H3_GAME_FUNCTION(8250E038, objective_give_out_tasks);
H3_GAME_FUNCTION(8250EC78, squad_is_in_vehicle_kind);
H3_GAME_FUNCTION(8250EEF0, squad_may_take_task);
H3_GAME_FUNCTION(8250F880, task_get_distance_to_squad_once);
H3_GAME_FUNCTION(82511550, squad_set_task);
H3_GAME_FUNCTION(82514A28, actor_react_to_attack);
H3_GAME_FUNCTION(82518ED8, character_get_morph_properties);
H3_GAME_FUNCTION(8251A030, actor_set_vehicle_to_enter);
H3_GAME_FUNCTION(8251E3B0, speech_event_begin);
H3_GAME_FUNCTION(8251E898, ai_dialogue_say_fitting);
H3_GAME_FUNCTION(82521138, actor_show_feeling);
H3_GAME_FUNCTION(825268F0, swarm_step);
H3_GAME_FUNCTION(82527560, swarm_stand_still);
H3_GAME_FUNCTION(82528238, creature_second_list_iterator_next);
H3_GAME_FUNCTION(8254E998, record_has_prop);
H3_GAME_FUNCTION(8254EB88, look_target_forget_object);
H3_GAME_FUNCTION(825530F0, actor_learn_about_object);
H3_GAME_FUNCTION(825538A0, actor_find_prop_of_object);
H3_GAME_FUNCTION(8255A1B8, actor_set_conversation_target);
H3_GAME_FUNCTION(82562508, actor_take_firing_position);
H3_GAME_FUNCTION(82567EC8, actor_find_remembered_obstacle);
H3_GAME_FUNCTION(825695A8, actor_forget_looking_at);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    using h3::native::ai::wishes::ForgetDestination;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    using objects::LoadFloat;
    constexpr uint32_t kBehaviorEntry = 12;
    constexpr uint32_t kNoPoint = 0x8272D274, kSpecialPoint = 0x8272D278;
    constexpr uint32_t kForwards = 0x8203AACC;  // (1, 0, 0)
    constexpr uint32_t kSwarmSize = 52, kSquadSize = 176, kObjectiveStateSize = 10;
    constexpr uint32_t kObjectiveSize = 20, kTaskSize = 204;
    constexpr uint32_t kLevel = 644, kLevels = 8;  // how many behaviors lie on top of each other, less one

    uint32_t Objective(uint32_t index) { return Load32(Load32(kScenario) + 1824) + index * kObjectiveSize; }
    uint32_t Task(uint32_t objective, uint32_t task) { return Load32(Objective(objective) + 12) + task * kTaskSize; }

    // The memory of one of the behaviors that an actor is in, or 0: {+0 (2 bytes) which, +12 (byte) has a target, +13 (byte) its
    // kind, +16 it}
    uint32_t BehaviorState(uint32_t actor, int32_t level)
    {
        if (level < 0 || level >= int32_t(kLevels))
            return 0;
        return actor + uint32_t(Short(actor + 628 + uint32_t(level) * 2)) + 116;
    }
    uint32_t BehaviorFunctions(int32_t which) { return Load32(kBehaviorTable + uint32_t(which) * kBehaviorEntry); }

    // Calls something for each behavior, from the lowest to the one on top. How many there are may change meanwhile
    template <typename Function>
    void ForEachBehavior(uint32_t actor, const Function& function)
    {
        if (Load16(actor + kLevel) >= 0x8000)
            return;
        for (int32_t level = 0; level <= Short(actor + kLevel); level = int16_t(level + 1))
            function(level);
    }

    // The actor no longer looks at, or walks to, a thing: {kind, which one, .., +16 and +18 (2 bytes) where}
    void ForgetTarget(uint32_t target, uint32_t kind, uint32_t which)
    {
        if (Load32(target) != kind || Load32(target + 4) != which)
            return;
        Store32(target, kNone);
        Copy(target + 4, kForwards, 12);
        Store16(target + 16, kNone);
        Store16(target + 18, kNone);
    }

    // Is the thing (or what carries it) in a part of the map that is marked in a list of bits? Things outside of the map are not
    bool IsInMarkedPart(const PPCContext& ctx, uint32_t object, uint32_t marks)
    {
        uint32_t carrier = kNone;
        for (uint32_t next = object; next != kNone; next = Load32(Data(ctx, next) + 16))
            carrier = next;
        const uint32_t place = Data(ctx, carrier) + 28;  // {map part (byte), cluster (byte)}
        if (Load8(place) == 0xFF)
            return false;
        const uint32_t cluster = Load8(place + 1), word = uint32_t(Byte(place)) * 8 + cluster / 32;
        return (Load32(marks + word * 4) & (1u << cluster % 32)) != 0;
    }

    // Time in game steps from seconds, rounded
    uint32_t Steps(const PPCContext& ctx, uint32_t seconds)
    {
        const double rate = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
        return uint32_t(ppc::Fctiwz(Single(rate * LoadFloat(seconds) + LoadFloat(kHalf))));
    }

    uint32_t First(PPCContext& ctx, uint8_t* base, uint32_t search, uint32_t squad)
    {
        Call(ctx, base, squad_actor_iterator_new, search, squad, 0u);
        return Call(ctx, base, squad_actor_iterator_next, search);
    }
}

// Is an actor, or a creature of its swarm, in one of the marked parts of the map?
//   In:  r3 the actor, r4 the marks: 8 words for each part, one bit for each cluster
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(825008B8, actor_is_in_marked_part, {
    const uint32_t actor = ctx.r3.u32, marks = ctx.r4.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 48);
    if (!True(Call(ctx, base, actor_has_free_unit, actor)))
        return 0;
    // One unit; or a swarm, whose creatures are asked one after the other
    if (Load8(data + 7) == 0)
        return IsInMarkedPart(ctx, Load32(data + 20), marks) ? 1 : 0;
    const uint32_t swarm = Load32(data + 24);
    if (swarm == kNone)
        return 0;
    const uint32_t search = frame.Address(8);  // {the next creature, this one}
    Store32(search + 4, kNone);
    Store32(search, Load32(TlsElement(ctx, tls::kSwarms, swarm, kSwarmSize) + 24));
    while (Call(ctx, base, creature_second_list_iterator_next, search) != 0)
        if (IsInMarkedPart(ctx, Load32(search + 4), marks))
            return 1;
    return 0;
})

// An object is removed from the world: everything in the actor that named it is cleared.
//   In:  r3 the actor, r4 the object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82500D78, actor_forget_object, {
    constexpr uint32_t kObjectTarget = 7, kOnForget = 44;
    const uint32_t actor = ctx.r3.u32, object = ctx.r4.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 80);
    if (Load32(data + 904) == object)  // the vehicle that it is in
    {
        Store32(data + 904, kNone);
        Store8(data + 899, 0);
        Store8(data + 900, 0);
        Store16(data + 908, 0);
    }
    if (Load32(data + 912) == object)
    {
        Store32(data + 912, kNone);
        Store8(data + 901, 0);
    }
    // Some with a time that belongs to them
    for (const auto& [which, time] : { std::pair{ 1228u, 1220u }, { 1892u, 1896u }, { 2128u, 2132u } })
        if (Load32(data + which) == object)
        {
            Store32(data + which, kNone);
            Store16(data + time, 0);
        }
    if (Load32(data + 1208) == object)
        Store32(data + 1208, kNone);
    // An obstacle on its way
    if (const uint32_t slot = Call(ctx, base, actor_find_remembered_obstacle, actor, object); slot != 0)
    {
        Store32(slot, kNone);
        Store16(slot + 4, 0);
        Store16(slot + 6, 0);
    }
    if (Load32(data + 1388) == object)
        Store32(data + 1388, kNone);
    // The vehicle that it wants to enter
    if (Load32(data + 1360) == object || Load32(data + 1364) == object)
        Call(ctx, base, actor_set_vehicle_to_enter, actor, kNone, 0u);
    if (Load32(data + 2524) == object)
        Store32(data + 2524, kNone);
    // Where it looks, and what it wants to look at
    Call(ctx, base, actor_forget_looking_at, actor, object);
    ForgetTarget(data + 1700, kObjectTarget, object);

    const uint32_t again = Actor(ctx, actor);
    if (Load8(again + 1836) != 0 && Load16(again + 1828) == 1 && Load32(data + 1780) != 0)
        Call(ctx, base, look_target_forget_object, data + 1808, object);
    if (Load32(data + 1456) == object)
        Call(ctx, base, actor_set_conversation_target, actor, kNone);

    // Every behavior it is in
    ForEachBehavior(data, [&](int32_t level) {
        const uint32_t state = BehaviorState(data, level);
        if (state == 0)
            return;
        const uint32_t functions = BehaviorFunctions(Short(state));
        if (Load8(state + 13) == 0 && Load32(state + 16) == object)
        {
            Store8(state + 12, 0);
            Store32(state + 16, kNone);
        }
        // Some behaviors have a function of their own for this
        if (const uint32_t function = Load32(functions + kOnForget); function != 0)
            CallIndirect(ctx, base, function, actor, state, object);
    });
    return Call(ctx, base, script_actions_forget_object, actor, object);
})

// The same for something that the actor knew of.
//   In:  r3 the actor, r4 what it knew
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(825018A0, actor_forget_prop, {
    constexpr uint32_t kPropTarget = 1, kOnForget = 40, kPropDestination = 4;
    constexpr int32_t kIsProp = 1, kIsFirst = 2, kIsSecond = 7;
    const uint32_t actor = ctx.r3.u32, prop = ctx.r4.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 80);
    // Empties one place of the actor if this was in it
    const auto Forget = [&](uint32_t at) {
        if (Load32(data + at) != prop)
            return false;
        Store32(data + at, kNone);
        return true;
    };
    // Its target, and other things that it kept in mind
    const bool wasFirst = Forget(1196);
    Forget(1180);
    Forget(1204);
    const bool wasSecond = Forget(1236);
    if (wasSecond)
        Store16(data + 1220, 0);
    if (Load16(data + 2342) == 1 && Forget(2344))
        Store16(data + 2342, 0);
    Forget(2520);
    Forget(1312);
    // It was on its way to it
    if (Load16(data + 1724) == kPropDestination && Load32(data + 1728) == prop)
        ForgetDestination(ctx, base, Actor(ctx, actor));
    for (uint32_t at : { 2196, 2228, 2248 })
        ForgetTarget(data + at, kPropTarget, prop);

    // The creatures of a swarm
    if (Load8(data + 7) != 0 && Load32(data + 24) != kNone)
        for (uint32_t creature = Load32(TlsElement(ctx, tls::kSwarms, Load32(data + 24), kSwarmSize) + 24); creature != kNone;)
        {
            const uint32_t creatureData = Data(ctx, creature);
            if (Load32(creatureData + 368) != 0)
                break;
            const uint32_t memory = creatureData + uint32_t(Short(creatureData + 374));
            if (memory == 0)
                break;
            for (uint32_t at : { 16, 80 })
                if (Load32(memory + at) == prop)
                    Store32(memory + at, kNone);
            creature = Load32(memory + 12);
        }

    // Every behavior it is in
    ForEachBehavior(data, [&](int32_t level) {
        const uint32_t state = BehaviorState(data, level);
        const int32_t kind = Byte(state + 13);
        const uint32_t functions = BehaviorFunctions(Short(state));
        // The behavior was about this, or about one of those above
        if ((kind == kIsProp && Load32(state + 16) == prop) || (kind == kIsFirst && wasFirst) || (kind == kIsSecond && wasSecond))
        {
            Store8(state + 12, 0);
            Store32(state + 16, kNone);
        }
        if (const uint32_t function = Load32(functions + kOnForget); function != 0)
            CallIndirect(ctx, base, function, actor, state, prop);
    });
    return ctx.r3.u32;
})

// The points of the map that an actor knew are no longer valid: it forgets them.
//   In:  r3 the actor, r4 (byte) only those that were made while playing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82501C08, actor_forget_points, {
    constexpr uint32_t kMade = 0x8000, kPointDestination = 3, kRemembered = 4, kOnForget = 52;
    constexpr int32_t kHowManyBehaviors = 197;
    const uint32_t actor = ctx.r3.u32, onlyMade = ctx.r4.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 80);
    // A point: {number (2 bytes), number in its list (2 bytes)}
    const auto IsForgotten
        = [&](uint32_t point) { return !True(onlyMade) || ((Load16(point + 2) & kMade) != 0 && Load32(point) != Load32(kSpecialPoint)); };
    // Its own firing position, the point to which it goes, and the last four that it left
    if (Load32(data + 1488) != Load32(kNoPoint) && IsForgotten(data + 1488))
        Call(ctx, base, actor_take_firing_position, actor, Load32(kNoPoint));
    if (Load16(data + 1724) == kPointDestination && IsForgotten(data + 1728))
        ForgetDestination(ctx, base, Actor(ctx, actor));
    for (uint32_t i = 0; i < kRemembered; ++i)
        if (const uint32_t point = data + 1466 + i * 6; IsForgotten(point))
            Store32(point, Load32(kNoPoint));

    ForEachBehavior(data, [&](int32_t level) {
        const uint32_t state = BehaviorState(data, level);
        const int32_t which = state != 0 ? Short(state) : -1;
        if (which < 0 || which >= kHowManyBehaviors)
            return;
        // Some behaviors have a function of their own for this
        const uint32_t functions = BehaviorFunctions(which);
        if (functions == 0)
            return;
        if (const uint32_t function = Load32(functions + kOnForget); function != 0)
            CallIndirect(ctx, base, function, actor, state, onlyMade);
    });
    return ctx.r3.u32;
})

// Tells an actor that it was attacked: it learns about the attacker, reacts, says something and tells the others.
//   In:  r3 the actor, r4 (2 bytes) the kind of attack, r5 what did it, r6 the attacker, or -1, r8 handed on, f1 how much it hurt
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82502128, actor_was_attacked, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kKnowFor = 0x82026484, kAngryFor = 0x82022514;  // 1.5 and .6 seconds
    constexpr uint32_t kPlayerMarkSize = 44, kProjectile = 5, kMostStuck = 50, kSticks = 1 << 3;
    constexpr int32_t kStuckAttack = 11;
    const uint32_t actor = ctx.r3.u32, attack = ctx.r4.u32, with = ctx.r5.u32, attacker = ctx.r6.u32, last = ctx.r8.u32;
    const double hurt = ctx.f1.f64;
    const int32_t kind = int16_t(attack);
    GuestFrame frame(ctx, base, 272);
    // Whoever attacks gives itself away: the actor knows now where that one is
    if (attacker != kNone)
    {
        uint32_t prop = Call(ctx, base, actor_find_prop_of_object, actor, attacker, 1u, 6u);
        if (prop != kNone)
        {
            const uint32_t time = uint32_t(int32_t(int16_t(Steps(ctx, kKnowFor))));
            Call(ctx, base, actor_learn_about_object, actor, attacker, 0u, 3u, time, prop, kNone, kNone);
            const uint32_t entry = TlsElement(ctx, kProps, prop, 60), target = TlsElement(ctx, kTargets, Load32(entry + 12), 196);
            if (Byte(entry + 28) < 1)
                prop = kNone;
            else if (Load8(target + 43) != 0 && True(Call(ctx, base, prop_has_vehicle, prop)))
                // The vehicle that it wanted to enter is the one that attacks
                if (const uint32_t vehicle = Load32(Actor(ctx, actor) + 1360); vehicle != kNone)
                    if (Call(ctx, base, vehicle_get_physics_type, vehicle) == 5)
                        Call(ctx, base, actor_set_vehicle_to_enter, actor, kNone, 0u);

            // Hit by a player while it is in a vehicle: remember which player, and for how long
            const uint32_t data = Actor(ctx, actor);
            if (Load8(target + 45) != 0 && Load8(target + 43) == 0 && Load32(data + 904) != kNone)
                if (const uint32_t player = Load32(Data(ctx, attacker) + 380); player != kNone)
                {
                    const uint32_t marks = TlsSlot(ctx, tls::kAiPlayerStates);
                    int32_t which = -1;
                    for (int32_t i = 0; i < 4 && which == -1; ++i)
                        if (Load32(marks + uint32_t(i) * kPlayerMarkSize) == player)
                            which = i;
                    if (which == Short(data + 1420) || which == -1)
                    {
                        Store16(data + 1420, uint32_t(which));
                        Store16(data + 1422, Steps(ctx, kAngryFor) + Load16(data + 1422));
                    }
                }
        }
        ctx.f1.f64 = hurt;
        Call(ctx, base, actor_react_to_attack, actor, attack, with, prop, 0u, last);
    }

    const uint32_t data = Actor(ctx, actor);
    if (hurt > LoadFloat(kZero))
    {
        // It says something, at most once in a second
        const uint32_t clock = TlsSlot(ctx, kGameTime), now = Load32(clock + 12), before = Load32(data + 1068);
        if (before == kNone || int32_t(now - before) > Short(clock + 4))
        {
            const uint32_t words = frame.Address(80);
            Call(ctx, base, speech_event_begin, words, 2u, Load32(data + 20), attacker, kNone, attack, 0u);
            Call(ctx, base, ai_dialogue_say_fitting, words);
            Store32(data + 1068, now);
        }
        if (const uint32_t object = Load32(data + 20); object != kNone)
        {
            if (kind < 3 || (kind > 4 && kind != 9))
            {
                // {kind (2 bytes), how much (2 bytes), {3, -1, the attacker, ..}}. The original makes the second part elsewhere first
                const uint32_t content = frame.Address(16), message = frame.Address(48);
                Store16(message, 0);
                for (uint32_t i = 12; i < 24; i += 4)
                    Store32(content + i, 0);
                Store16(message + 2, 1);
                Store32(content + 8, attacker);
                Store32(content, 3);
                Store32(content + 4, kNone);
                Copy(message + 4, content, 24);
                Call(ctx, base, object_tell_groups_nearby, actor, object, 0u, 1u, message);
            }
            Call(ctx, base, actor_show_feeling, actor, 7u, uint32_t(int32_t(int16_t(Load16(TlsSlot(ctx, kGameTime) + 4) * 2))));
        }
    }

    // Something stuck to it: with enough of them it does something about it
    if (kind != kStuckAttack || Load32(Actor(ctx, actor) + 20) == kNone)
        return ctx.r3.u32;
    uint32_t first = 0, most = kMostStuck;
    int32_t count = 0;
    for (uint32_t part = Load32(Data(ctx, Load32(Actor(ctx, actor) + 20)) + 12); part != kNone;)
    {
        const uint32_t partData = Data(ctx, part);
        if (Load8(partData + 154) == kProjectile)
            if (const uint32_t tag = TagData(Load32(partData)); (Load32(tag + 248) & kSticks) != 0)
            {
                if (first == 0)
                {
                    most = Load16(tag + 290);
                    first = tag;
                }
                count = int16_t(count + 1);
            }
        part = Load32(partData + 8);
    }
    if (count >= int16_t(most))
        Call(ctx, base, actor_key_slot_set, actor, 8u, 1u, 3u);
    return ctx.r3.u32;
})

// Lets an actor stand still where it is, and look and aim to where it does now.
//   In:  r3 the actor
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82502D80, actor_stand_still, {
    constexpr uint32_t kPatrol = names::kPatrol;  // the name of the way it holds its weapon
    const uint32_t data = Actor(ctx, ctx.r3.u32);
    GuestFrame frame(ctx, base, 176);
    // A swarm stands still as a whole
    if (Load8(data + 7) != 0 && Load32(data + 24) != kNone)
    {
        const uint32_t result = Call(ctx, base, swarm_stand_still, Load32(data + 24));
        Store8(data + 8, 1);
        return result;
    }
    const uint32_t object = Load32(data + 20), control = frame.Address(0);
    // The orders for its unit: hold the weapon as on patrol, look and aim to where it does already
    Call(ctx, base, unit_control_begin, control);
    Store32(control, kPatrol);
    Store16(control + 4, 1);
    Call(ctx, base, object_get_orientation, object, control + 40, 0u);
    const uint32_t unit = Data(ctx, object);
    Copy(control + 52, unit + 424, 12);
    Copy(control + 64, unit + 460, 12);
    Call(ctx, base, unit_control_apply, object, control);
    const uint32_t result = Call(ctx, base, unit_update_held_flags, object, 0u);
    Store8(data + 8, 1);
    return result;
})

// One step of an actor: what it sees, what it wants, and what it does.
//   In:  r3 the actor
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82503288, actor_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kOnUpdate = 72;
    const uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 144);
    Store32(kActorNow, actor);
    // It isn't awake: nothing to do
    if (Load8(data + 6) == 0)
    {
        Store32(kActorNow, kNone);
        return ctx.r3.u32;
    }
    const auto Do = [&](PPCFunc* step) { return Call(ctx, base, *step, actor); };
    // What it sees and hears, whom it fights, and how much on guard it is
    for (PPCFunc* step : { &actor_stamp_behaviors, &actor_activity_counters_update, &actor_perception_update,
        &actor_update_squad_zone_choice, &actor_update_conversation_target, &actor_choose_target, &actor_alertness_drift,
        &actor_comment_on_stare, &driver_wait_for_player, &actor_update_sense_timers }) Do(step);
    // Three things it remembers for some time
    for (uint32_t i = 0; i < 3; ++i)
    {
        const uint32_t memory = Actor(ctx, actor) + 1028 + i * 8;  // {what, how long (2 bytes), flags (2 bytes)}
        if ((Load16(memory + 6) & 2) == 0)
            continue;
        const int32_t left = int16_t(Load16(memory + 4) - 1);
        Store16(memory + 4, uint32_t(left));
        if (left > 0)
            continue;
        Store32(memory, kNone);
        Store16(memory + 4, 0);
        Store16(memory + 6, 0);
    }
    Do(&actor_update_boarding);

    // Its orders
    Call(ctx, base, memory_fill, data + 1512, 0u, 160u);
    Store32(data + 1572, kNone);
    Store32(data + 1612, kNone);
    Do(&actor_update_orders);
    Do(&actor_group_slots_expire);
    Do(&actor_choose_behaviors);

    // Before the behaviors say otherwise, it does not move and looks to where it did
    StoreFloat(data + 2632, LoadFloat(kZero));
    StoreFloat(data + 2636, LoadFloat(kZero));
    Store32(data + 2616, 0);
    Copy(data + 2640, data + 940, 12);
    Copy(data + 2652, data + 952, 12);
    Copy(data + 2664, data + 964, 12);
    Copy(data + 2620, kZeroVector, 12);
    Store32(data + 2600, kNone);
    Store32(data + 2596, names::kCombat);
    // The behavior that it is in now
    const uint32_t state = BehaviorState(data, Short(data + kLevel)), functions = BehaviorFunctions(state != 0 ? Short(state) : -1);
    if (Load16(functions + 2) == 2 && Load32(functions + kOnUpdate) != 0)
        CallIndirect(ctx, base, Load32(functions + kOnUpdate), actor, state);

    // Carry it out: go, look, shoot. A swarm does it in its own way
    if (Load8(data + 7) == 0)
        for (PPCFunc* step : { &actor_obey_command_script, &actor_update_way, &actor_release_point, &actor_update_movement,
            &actor_update_looking, &actor_update_shooting, &actor_send_controls }) Do(step);
    else if (Load32(data + 24) != 0)
        Do(&swarm_step);
    const uint32_t result = Do(&actor_update_timers);
    Store32(kActorNow, kNone);
    return result;
})

// Counts the actors that a name in a script stands for, and how healthy they are.
//   In:  r3 the name: its upper 3 bits say what it names (3 and 4: one actor), r4 (2 bytes) which: 0 to 2 numbers of a squad, 3 those
//        in a vehicle; r5 where to put how many bodies, or 0, r6 where to put their health (0 to 1), or 0
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(82507CB8, ai_reference_count, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr int32_t kInVehicle = 3;
    const uint32_t reference = ctx.r3.u32, bodiesAt = ctx.r5.u32, healthAt = ctx.r6.u32, kind = reference >> 29;
    const int32_t which = ctx.r4.s16;
    GuestFrame frame(ctx, base, 128);
    const double zero = LoadFloat(kZero);
    double full = zero, health = zero;
    uint32_t count = 0;
    int32_t bodies = 0;
    // One single actor
    if (kind == 3 || kind == 4)
    {
        if (const uint32_t actor = Call(ctx, base, ai_handle_get_actor, reference); actor != kNone)
        {
            const uint32_t data = Actor(ctx, actor), unit = Data(ctx, Load32(data + 20));
            if (which != kInVehicle || Load32(data + 904) != kNone)
                count = 1;
            bodies = 1;
            full = LoadFloat(data + 16);
            health = Single(LoadFloat(unit + 248) * LoadFloat(unit + 240));
        }
    }
    else
    {
        const uint32_t bodiesNow = frame.Address(0), actors = frame.Address(16), search = frame.Address(32);  // {.., +24 which squad}
        // Squads: go through all of them
        Call(ctx, base, ai_reference_iterator_new, reference, search);
        for (uint32_t squad = Call(ctx, base, squad_iterator_next_filtered, search); squad != 0; squad = Call(ctx, base,
            squad_iterator_next_filtered, search))
        {
            // Each squad has three numbers of actors ready; those in a vehicle must be counted
            if (which >= 0 && which < 3)
                count += uint32_t(Short(squad + 16 + uint32_t(which) * 2));
            else
                for (uint32_t actor = First(ctx, base, actors, Load32(search + 24)); actor != 0; actor = Call(ctx, base,
                    squad_actor_iterator_next, actors)) if (Load32(actor + 904) != kNone) ++count;
            // The mean of the health, in which larger squads count more
            const double part = LoadFloat(squad + 8);
            full = Single(part + full);
            health = Single(LoadFloat(squad + 24) * part + health);
            bodies = ppc::Fctiwz(Single(LoadFloat(squad + 12) + Single(double(bodies))));
            Store32(bodiesNow, uint32_t(bodies));
        }
    }
    if (bodiesAt != 0)
        Store32(bodiesAt, uint32_t(bodies));
    if (healthAt != 0)
        StoreFloat(healthAt, full > zero ? Single(health / full) : zero);
    return count;
})

// Is this piece of the walkable ground gone, because it was a floor that can break (such as glass)? Follows its links to the one that says
// which surface of the level it is.
//   In:  r3 (2 bytes) which part of the level; r4 the walkable ground {.., +76 the links, see types/way_links.h}; r5 the piece {.., +2 (2
//        bytes) its first link, or -1}
//   Out: r3 = 1 if it is broken, 0 if it is whole or can't break
// (name unconfirmed)
H3_REPLACE_INT(8250B318, ground_is_broken, {
    constexpr uint32_t kConditionSize = 20, kCharacterSize = 108, kPartSize = 12, kHasPart = 8;
    constexpr uint32_t kDependsOnPart = 7;
    const uint32_t list = Load32(ctx.r4.u32 + 76), character = uint32_t(int32_t(ctx.r3.s16));
    GuestFrame frame(ctx, base, 16);
    int32_t index = Short(ctx.r5.u32 + 2);
    // Go along the chain of conditions to the first one that asks for a part of an object
    while (index != -1 && Load16(list + uint32_t(index) * kConditionSize) != kDependsOnPart)
        index = Short(list + uint32_t(index) * kConditionSize + 2);
    if (index == -1)
        return 0;
    const uint32_t condition = list + uint32_t(index) * kConditionSize;
    // The parts are in the character's tag, or in a piece of the file that is loaded when needed
    const uint32_t tag = TagData(Load32(Load32(Load32(kScenario) + 24) + character * kCharacterSize + 12)), source = tag + 880;
    const uint32_t parts = Load32(source + 20) != 0 ? Call(ctx, base, tag_resource_data_get, source + 12) : Load32(source + 4);
    const uint32_t part = Load32(Load32(parts + 4) + 64) + Load32(condition + 4) * kPartSize;
    if ((Load8(part + 10) & kHasPart) == 0)
        return 0;
    const uint32_t first = uint32_t(Short(part + 8)), second = uint32_t(Short(part + 6));
    // As long as that surface is whole, nobody can go through there
    return True(Call(ctx, base, breakable_surface_is_whole, character, Load32(condition + 8), first, second)) ? 0 : 1;
})

// Lets an actor of the Flood change into another form.
//   In:  r3 the actor, r4 which form, r5 and r6 (bytes) how
//   Out: r3 = 1 if it has that form or begins to change
// (name unconfirmed)
H3_REPLACE_INT(8250B490, actor_change_form, {
    constexpr uint32_t kCanChange = 0x00700000, kChangeAction = 8, kFormSize = 16;  // the kinds 20 to 22
    const uint32_t actor = ctx.r3.u32, wanted = ctx.r4.u32, how = ctx.r5.u32, now = ctx.r6.u32, data = Actor(ctx, actor);
    const uint32_t character = Load32(data + 92);
    GuestFrame frame(ctx, base, 128);
    // {+12 a character for each form, 16 bytes each, +60 with what effect}
    const uint32_t forms = Call(ctx, base, character_get_morph_properties, character);
    const uint32_t form = (ShiftBit(uint32_t(Short(data + 4))) & kCanChange) != 0 ? Call(ctx, base, character_get_morph_form, character)
        : kNone;
    if (form != wanted)
    {
        if (forms == 0)
            return 0;
        const uint32_t next = Load32(forms + wanted * kFormSize + 12);
        if (next == character)  // it is that one already
            return 0;
        const uint32_t action = frame.Address(0);
        for (uint32_t i = 0; i < 52; i += 4)
            Store32(action + i, 0);
        Store32(action, kChangeAction);
        Store32(action + 4, next);
        Store8(action + 14, wanted);
        Store8(action + 12, how);
        Store8(action + 13, now);
        Store8(action + 15, 0);
        Store32(action + 8, Load32(forms + 60));
        return Call(ctx, base, object_submit_action, Load32(data + 20), action);
    }
    // It has that form already: the wish to change is done
    if (True(now))
    {
        if (Load8(data + 1165) != 0)
            Store8(data + 1164, 1);
        Store16(data + 1168, kNone);
        Store16(data + 1170, kNone);
        Store8(data + 1165, 0);
        Store8(data + 1166, 0);
    }
    return 1;
})

// Gives the squads of an objective their tasks: tasks of the same importance that follow each other are given out together.
//   In:  r3 (2 bytes) the objective, r4 (2 bytes) the task whose parts are given out, or -1 for all; r5, r6 and r7 handed on
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8250DBE0, objective_distribute_squads, {
    constexpr uint32_t kReturnsToParent = 1 << 2;
    const uint32_t objective = ctx.r3.u32, parent = ctx.r4.u32, first = ctx.r5.u32, costs = ctx.r6.u32, known = ctx.r7.u32;
    const uint32_t which = uint32_t(int32_t(int16_t(objective)));
    const int32_t parentIndex = int16_t(parent);
    GuestFrame frame(ctx, base, 96);
    // The first task: that of the objective, or the first part of the given task
    uint32_t task = parentIndex == -1 ? Load16(Objective(which) + 6) : Load16(Task(which, uint32_t(parentIndex)) + 142);
    uint32_t groupStart = kNone, groupKind = kNone;
    int32_t groupSize = 0;
    // Go along the chain of tasks. Behind the last one comes a kind that no task has (-2), so that the last group is given out, too
    for (;;)
    {
        const bool isTask = int16_t(task) != -1;
        const uint32_t entry = isTask ? Task(which, uint32_t(int32_t(int16_t(task)))) : 0, kind = isTask ? Load16(entry + 140) : uint32_t(-2);
        // One more of the same importance
        if (int16_t(groupKind) != -1 && int16_t(groupKind) == int16_t(kind))
            groupSize = int16_t(groupSize + 1);
        else
        {
            // Another importance: give out the group that has ended, and begin a new one with this task
            if (groupSize > 0)
                Call(ctx, base, objective_give_out_tasks, objective, parent, groupStart, uint32_t(groupSize), task, first, costs, known);
            groupStart = task;
            groupKind = kind;
            groupSize = 1;
        }
        if (entry == 0)
            break;
        task = Load16(entry + 144);
    }

    // Squads that are left over in this task go back to the task above it
    if (parentIndex == -1 || (Load16(Task(which, uint32_t(parentIndex))) & kReturnsToParent) == 0)
        return 1;
    const uint32_t entry = Task(which, uint32_t(parentIndex));
    for (int32_t squad = Short(TlsElement(ctx, tls::kObjectives, objective, kObjectiveStateSize) + 4); squad != -1;)
    {
        const uint32_t data = TlsElement(ctx, tls::kSquads, uint32_t(squad), kSquadSize);
        const int32_t next = Short(data + 168);
        // (+98 is the squad's task, +168 the next squad of this objective)
        if (Short(data + 98) == parentIndex)
            Call(ctx, base, squad_set_task, uint32_t(squad), objective, Load16(entry + 146), 1u);
        squad = next;
    }
    return 1;
})

// Chooses which squad of a task leaves it when there are too many actors in it.
//   In:  r3 (2 bytes) the objective, r4 (2 bytes) the task, r5 (2 bytes) how many actors are in it
//   Out: r3 (2 bytes) = the smallest squad that is enough, or else the largest one, or -1
// (name unconfirmed)
H3_REPLACE_INT(8250DDB8, task_choose_squad_to_leave, {
    const uint32_t objective = ctx.r3.u32, task = ctx.r4.u32;
    const int32_t actors = ctx.r5.s16;
    const uint32_t entry = Task(uint32_t(int32_t(int16_t(objective))), uint32_t(int32_t(int16_t(task))));
    GuestFrame frame(ctx, base, 80);
    const uint32_t search = frame.Address(0);
    // Go through the squads of this task
    Call(ctx, base, scenario_tree_query_new, search, objective, task, 1u, 1u);
    uint32_t chosen = kNone, largest = kNone, squad = Call(ctx, base, squad_iterator_next, search);
    int32_t least = 0x7FFF, most = 0;
    if (squad != 0)
        for (const int32_t limit = Short(entry + 170); squad != 0; squad = Call(ctx, base, squad_iterator_next, search))
        {
            const int32_t size = Short(squad + 20);
            const uint32_t handle = Load16(search);
            if (size > most)
            {
                largest = handle;
                most = size;
            }
            // This one alone is more than the task may have
            if (size > limit)
            {
                chosen = handle;
                break;
            }
            // Without it there would be few enough left
            if (actors - size <= limit && size < least)
            {
                chosen = handle;
                least = size;
            }
        }
    return int16_t(chosen) == -1 && int16_t(largest) != -1 ? largest : chosen;
})

// May a squad take a task?
//   In:  r3 the squad, r4 the task {+118 (2 bytes) what it must know of, or -1, +166 (2 bytes) which squads: 0 all, 1 and 2 by how many are
//        left, 5 and 6 by a flag, 8 to 13 by strength, 14 to 19 by the team (human, covenant, flood, sentinel, heretic, prophet), 34 to 46 by
//        their vehicle, and others by their actors}, r5 {+4 (2 bytes) how many there are}, r6 {+10 (2 bytes) flags}, r7 (2 bytes) how many are
// wanted, or -1, r9 where to put (byte)
//        that only the filter forbids it, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8250EEF0, squad_may_take_task, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kQuarter = 0x82033BC0, kThreeQuarters = 0x82022B14, kIsFull = 1 << 2;
    const uint32_t squad = ctx.r3.u32, task = ctx.r4.u32, counts = ctx.r5.u32, state = ctx.r6.u32, more = ctx.r8.u32, onlyFilter = ctx.r9.u32;
    const int32_t wanted = ctx.r7.s16;
    GuestFrame frame(ctx, base, 64);
    if (onlyFilter != 0)
        Store8(onlyFilter, 1);
    // First of all it must know of what the task is about
    if (const int32_t place = Short(task + 118); place != -1 && !True(Call(ctx, base, record_has_prop, squad, uint32_t(place))))
    {
        if (onlyFilter != 0)
            Store8(onlyFilter, 0);
        return 0;
    }
    // Which squads the task takes (the filter that was chosen in the editor)
    const int32_t filter = Short(task + 166);
    if (filter >= 34 && filter <= 46)
        return Call(ctx, base, squad_is_in_vehicle_kind, squad, task, counts, state, uint32_t(wanted), more);
    if (filter == 0)
        return 1;

    const uint32_t data = TlsElement(ctx, tls::kSquads, squad, kSquadSize);
    // How many are left, and how strong the squad is compared with its beginning (+24, 0 to 1)
    const int32_t left = Short(data + 172);
    const auto IsMore = [&](uint32_t than) { return LoadFloat(data + 24) > LoadFloat(than) ? 1u : 0u; };
    const auto IsLess = [&](uint32_t than) { return LoadFloat(data + 24) < LoadFloat(than) ? 1u : 0u; };
    switch (filter)
    {
    // By the number: a squad that is large enough
    case 1:
        if (left == 0)
            return Short(counts + 4) > 0 ? 1 : 0;
        if (left < Short(counts + 4) || left <= 0)
            return 0;
        return wanted == -1 || ((Load16(state + 10) & kIsFull) == 0 && left >= wanted) ? 1 : 0;
    case 2: return wanted == -1 || left < wanted ? 1 : 0;
    // By the squad's own flags
    case 5: return (Load16(data + 2) >> 3) & 1;
    case 6: return (Load16(data + 2) >> 4) & 1;
    // By its strength: more than a quarter, a half, three quarters, or less than that
    case 8: return IsMore(kQuarter);
    case 9: return IsMore(kHalf);
    case 10: return IsMore(kThreeQuarters);
    case 11: return IsLess(kQuarter);
    case 12: return IsLess(kHalf);
    case 13: return IsLess(kThreeQuarters);
    // By its team: human, covenant, flood, sentinel, heretic, prophet
    case 14:
    case 15:
    case 16:
    case 17:
    case 18:
    case 19: return Byte(data + 122) == filter - 12 ? 1 : 0;
    default: break;
    }

    // The others ask the actors of the squad: all of them must fit, or for some filters only one
    const uint32_t search = frame.Address(0);
    const auto HasKind = [&](uint32_t object, uint32_t name) {  // the first kind that the tag of an object names
        const uint32_t tag = TagData(Load32(Data(ctx, object)));
        return int32_t(Load32(tag + 160)) > 0 && Load32(Load32(tag + 164) + 4) == name;
    };
    bool oneIsEnough = false, may = true;
    Call(ctx, base, squad_actor_iterator_new, search, squad, 0u);
    while (oneIsEnough || may)
    {
        const uint32_t actor = Call(ctx, base, squad_actor_iterator_next, search);
        if (actor == 0)
            break;
        const uint32_t kind = SignedShort(actor + 4);
        bool fits = false;
        switch (filter)
        {
        // Is the Arbiter among them?
        case 3:
            if (const uint32_t object = Load32(actor + 20); object != kNone)
            {
                fits = HasKind(object, names::kArbiter);
                oneIsEnough = true;
            }
            break;
        // Is one of them allowed to fight anybody? (+903; not sure)
        case 4:
            fits = Load8(actor + 903) != 0;
            oneIsEnough = true;
            break;
        case 7: fits = Load32(actor + 1360) == kNone; break;
        // By the kind of character: all must be of that kind
        case 20: fits = kind == characters::kElite; break;
        case 21: fits = kind == characters::kJackal; break;
        case 22: fits = kind == characters::kGrunt; break;
        case 23: fits = kind == characters::kHunter; break;
        case 24: fits = kind == characters::kMarine; break;
        case 25: fits = kind == characters::kCombatForm; break;
        case 26: fits = kind == characters::kCarrierForm; break;
        case 27: fits = kind == characters::kSentinel; break;
        case 28: fits = kind == characters::kBrute; break;
        case 29: fits = kind == characters::kProphet; break;
        case 30: fits = kind == characters::kBugger; break;
        case 31: fits = kind >= characters::kPureFormStealth && kind <= characters::kPureFormRanged; break;
        case 32: fits = kind == characters::kGuardian; break;
        // Does one of them hold a sniper rifle?
        case 33:
        {
            const uint32_t weapon = Call(ctx, base, actor_get_current_weapon, Load32(search + 4));
            oneIsEnough = true;
            fits = weapon != kNone && HasKind(weapon, names::kSniper);
            break;
        }
        default: break;
        }
        if (oneIsEnough && fits)
            return 1;
        may = !oneIsEnough && fits && may;
    }
    return may ? 1 : 0;
})

// How far a squad is from a task, or from the nearest of the tasks in it.
//   In:  r3 (2 bytes) the objective, r4 (2 bytes) the task, r5 the squad, r6 (2 bytes) how many are wanted, r7 the counts of the tasks, 8
//        bytes each, r8 and r9 what is known already
//   Out: f1 = the distance; 100000 if the squad may not take it
// (name unconfirmed)
H3_REPLACE_FLOAT(8250F640, task_get_distance_to_squad, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kFar = 0x82024078, kDetour = 0x8202407C;  // 100000 and 24
    constexpr uint32_t kTaskStateSize = 56, kAreaSize = 64, kPointSize = 108, kNoDetour = 1;
    const uint32_t objective = ctx.r3.u32, task = ctx.r4.u32, squad = ctx.r5.u32, wanted = ctx.r6.u32, counts = ctx.r7.u32;
    const uint32_t known = ctx.r8.u32, knownBits = ctx.r9.u32, scenario = Load32(kScenario), taskIndex = uint32_t(int32_t(int16_t(task)));
    const uint32_t entry = Task(uint32_t(int32_t(int16_t(objective))), taskIndex);
    const uint32_t firstState = Load16(TlsElement(ctx, tls::kObjectives, objective, kObjectiveStateSize) + 2);
    const uint32_t state = TlsSlot(ctx, tls::kTaskRecords) + uint32_t(int32_t(int16_t(firstState + task))) * kTaskStateSize;
    const uint32_t data = TlsElement(ctx, tls::kSquads, squad, kSquadSize);
    GuestFrame frame(ctx, base, 176);
    const uint32_t onlyFilter = frame.Address(0), search = frame.Address(8);
    double distance = LoadFloat(kFar), nearest = distance;
    Store8(onlyFilter, 0);
    // May the squad take it at all? If only the filter is against it, a task inside of this one may still fit: at a distance of 24 more
    const bool may = True(Call(ctx, base, squad_may_take_task, uint32_t(int32_t(int16_t(squad))), entry, counts + taskIndex * 8, state,
        wanted, 0u, onlyFilter));
    if (!may && (Load8(onlyFilter) == 0 || (Load16(entry + 164) & kNoDetour) != 0))
        return float(distance);

    // The nearest of its points: {+6 (2 bytes) the area, +8 (2 bytes) which point of it}
    const int32_t places = int32_t(Load32(entry + 180));
    const uint32_t list = Load32(entry + 184);
    for (int32_t i = 0; i < places; i = int16_t(i + 1))
    {
        const uint32_t place = list + uint32_t(i) * 10, area = Load16(place + 6);
        const int32_t index = Short(place + 8);
        if (area == 0xFFFF)
            continue;
        const uint32_t areaData = Load32(scenario + 924) + area * kAreaSize;
        if (index < 0 || index >= int32_t(Load32(areaData + 52)))
            continue;
        Call(ctx, base, ai_point_distance_squared_to_position, Load32(areaData + 56) + uint32_t(index) * kPointSize + 36, data + 32);
        if (ctx.f1.f64 < nearest)
            nearest = ctx.f1.f64;
    }
    if (places <= 0 || nearest > LoadFloat(kZero))
        distance = Single(std::sqrt(nearest));

    // The tasks in it: {objective, .., the first one, this one}, 2 bytes each
    Store16(search, objective);
    Store16(search + 2, 0);
    Store16(search + 4, Load16(entry + 142));
    Store16(search + 6, kNone);
    while (Call(ctx, base, scenario_tree_iterator_next, search) != 0)
    {
        Call(ctx, base, task_get_distance_to_squad_once, objective, Load16(search + 6), squad, wanted, counts, known, knownBits);
        if (ctx.f1.f64 < distance)
            distance = ctx.f1.f64;
    }
    return float(may ? distance : Single(distance + LoadFloat(kDetour)));
})
