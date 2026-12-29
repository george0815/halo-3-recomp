// Small functions of the AI (actors, their squads and what they know), and of menu lists and screens.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"

#include <algorithm>
#include <cstdint>

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8209BB88, level_find_leaf_of_point);
H3_GAME_FUNCTION(8209E788, structure_bsp_leaf_get_cluster_reference);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820AFA48, prop_reference_is_visible_target);
H3_GAME_FUNCTION(820B4F70, actor_key_slot_set);
H3_GAME_FUNCTION(820B57F0, objective_task_get);
H3_GAME_FUNCTION(820B67E0, actor_behavior_choose_child);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(82110A38, object_delete_at_once);
H3_GAME_FUNCTION(82319108, scenario_object_find_by_id);
H3_GAME_FUNCTION(823272C8, unit_update_held_flags);
H3_GAME_FUNCTION(8232E920, vehicle_list_seats);
H3_GAME_FUNCTION(82352E30, unit_cry_if_silent);
H3_GAME_FUNCTION(823C3070, wanted_file_construct);
H3_GAME_FUNCTION(82485008, menu_screen_new);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C120, widget_find_child_by_type_second_list);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(82501138, actor_delete);
H3_GAME_FUNCTION(82501C08, actor_forget_points);
H3_GAME_FUNCTION(82517540, actor_jump_to_place);
H3_GAME_FUNCTION(8251E3B0, speech_event_begin);
H3_GAME_FUNCTION(8251E728, ai_dialogue_find_fitting);
H3_GAME_FUNCTION(8251E7D0, speech_pick_line);
H3_GAME_FUNCTION(8251E898, ai_dialogue_say_fitting);
H3_GAME_FUNCTION(82520130, speech_find_rules);
H3_GAME_FUNCTION(82524E58, swarm_delete);
H3_GAME_FUNCTION(8254BC78, squad_remove_vehicle);
H3_GAME_FUNCTION(82564DF8, actor_line_fits_situation);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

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
    using objects::TlsSlot;

    constexpr uint32_t kSquadSize = 176;    // slot: the squads {+0 (2 bytes) its salt, .., +48 of an actor says which one}
    constexpr uint32_t kPropSize = 60;                     // what an actor knows about somebody
    constexpr uint32_t kActorUnit = 20;                    // in an actor: its character, or -1
    constexpr uint32_t kFocusable = 5;                     // a kind of menu part: an entry of a list

    // The character of an actor, or -1
    uint32_t UnitOf(const PPCContext& ctx, uint32_t actor) { return Load32(Actor(ctx, actor) + kActorUnit); }
}

// Sets up a menu screen in which nothing is chosen yet.
//   In:  r3 screen; r4 its name
//   Out: r3 = the screen
// (name unconfirmed)
H3_REPLACE_INT(824C0F38, choosing_screen_construct, {
    constexpr uint32_t kFunctions = 0x82053398;
    const uint32_t screen = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // It begins as every page does; its functions make it this kind of page
    Call(ctx, base, menu_screen_new, screen, name);
    // Nothing is chosen, and nothing is asked for. (What each of these numbers means isn't known)
    Store32(screen + 6800, kNone);
    Store32(screen, kFunctions);
    Store32(screen + 6804, kNone);
    Store32(screen + 6812, kNone);
    Store32(screen + 6832, 0);
    Store32(screen + 6836, 0);
    Store8(screen + 6840, 0);
    Store8(screen + 6841, 0);
    return screen;
})

// Sets up the job of getting a small file from the network, with room for it (2465 bytes) in the job itself.
//   In:  r3 job {(see wanted_file_step, 8208F7E8), .., +1680 the room, +4148 how often the file wasn't there, +4152, +4156}
//   Out: r3 = the job
// (name unconfirmed)
H3_REPLACE_INT(824C6390, wanted_small_file_construct, {
    constexpr uint32_t kFunctions = 0x82044674, kRoom = 2465;
    const uint32_t job = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // The general part of such a job, then what a small file has of its own
    Call(ctx, base, wanted_file_construct, job, job + 1680, kRoom);
    const uint32_t misses = Load32(job + 1676);
    Store32(job + 4152, 0);
    Store32(job, kFunctions);
    Store32(job + 4156, 0);
    Store32(job + 4148, misses);
    return job;
})

// Sets up the menu screen that shows what is known about one user.
//   In:  r3 screen {.., +6808 the record (200 and 72 bytes), +7084, +7088 user or -1, +7092, +7096, +7100}; r4 its name
//   Out: r3 = the screen
// (name unconfirmed)
H3_REPLACE_INT(824CD628, user_screen_construct, {
    constexpr uint32_t kFunctions = 0x82054920, kFirstPart = 200, kSecondPart = 72;
    const uint32_t screen = ctx.r3.u32, name = ctx.r4.u32, record = screen + 6808, second = record + kFirstPart;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, menu_screen_new, screen, name);
    Store32(screen, kFunctions);
    // Begin with everything 0
    Call(ctx, base, memory_fill, record, 0u, kFirstPart);
    // Begin with everything 0
    Call(ctx, base, memory_fill, second, 0u, kSecondPart);
    Store32(second + 36, kNone);
    Store32(second + 32, kNone);
    Store32(screen + 7084, 0);
    Store32(screen + 7088, kNone);
    Store16(screen + 7092, 0);
    Store32(screen + 7096, kNone);
    Store16(screen + 7100, 0);
    return screen;
})

// Counts the entries of a menu's list.
//   In:  r3 list; r4 1: all, 0: only up to the first one that shows nothing
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(824E2788, menu_list_count, {
    constexpr uint32_t kGetLine = 20;  // a place in the list of an entry's functions: which line it shows, or -1
    const uint32_t list = ctx.r3.u32;
    const bool all = True(ctx.r4.u32);
    GuestFrame frame(ctx, base, 32);
    uint32_t count = 0;
    uint32_t entry = Call(ctx, base, widget_find_child_by_type, list, kFocusable);
    // Go from entry to entry. The question for the line is a function of the entry
    while (entry != 0)
    {
        if (all || CallMethod(ctx, base, entry, kGetLine) != kNone)
            ++count;
        entry = Call(ctx, base, widget_find_child_by_type_second_list, entry, kFocusable);
        if (entry != 0 && !all && CallMethod(ctx, base, entry, kGetLine) == kNone)
            break;
    }
    return count;
})

// Gives which line of a menu's list the player has gone to.
//   In:  r3 list {.., +308 the last line that may be chosen, or -1}
//   Out: r3 = the line, 0 when there is none
// (name unconfirmed)
H3_REPLACE_INT(824E2830, menu_list_get_line, {
    constexpr uint32_t kGetLine = 20;
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t entry = Call(ctx, base, list_widget_get_data, list);
    if (entry == 0)
        return 0;
    // Lines behind the last one that may be chosen don't count
    const bool hasLast = Load32(list + 308) != kNone;
    const int32_t line = int32_t(CallMethod(ctx, base, entry, kGetLine));
    return uint32_t(hasLast ? std::min(line, int32_t(Load32(list + 308))) : line);
})

// Gives the number of a menu's line in the data that the list shows. Some lines may be left out there, so it goes from one to the next.
//   In:  r3 list {.., +296 the last line that may be chosen}
//   Out: r3 = the number, or -1 when there is none
// (name unconfirmed)
H3_REPLACE_INT(824E2C78, menu_list_get_data_line, {
    constexpr uint32_t kGetLine = 20, kGetFirst = 24, kGetNext = 28;  // places in the list of an entry's functions
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t entry = Call(ctx, base, list_widget_get_data, list);
    if (entry == 0)
        return kNone;
    uint32_t number = CallMethod(ctx, base, entry, kGetFirst);
    const int32_t line = int32_t(CallMethod(ctx, base, entry, kGetLine));
    for (int32_t left = std::min(int32_t(Load32(list + 296)), line); left > 0; --left)
        number = CallMethod(ctx, base, entry, kGetNext, number);
    return number;
})

// Copies the entry of a stored film.
//   In:  r3 where to; r4 where from
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(824EF3F0, film_file_copy, {
    const uint32_t to = ctx.r3.u32, from = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // The first 8 bytes stay: they belong to the place, not to the film
    for (uint32_t at = 8; at < 20; at += 4)
        Store32(to + at, Load32(from + at));
    for (uint32_t at = 20; at < 23; ++at)
        Store8(to + at, Load8(from + at));
    // The head of the file, and where it is stored
    Call(ctx, base, memory_copy, to + 24, from + 24, 376u);
    Store32(to + 400, Load32(from + 400));
    Call(ctx, base, memory_copy, to + 404, from + 404, 272u);
    Store64(to + 680, Load64(from + 680));
    Store32(to + 688, Load32(from + 688));
    return to;
})

// Is there such a point for scripts in the level? The level's makers put them into sets, and a script names one with a pair of numbers.
//   In:  r3 the pair {upper half: which set, lower half: which point in it, -1 for the whole set}, or -1
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(824FD400, scenario_group_reference_is_valid, {
    // in the level's data {.., +1060 how many script data (one), +1064 {how many sets, +4 the sets}}
    constexpr uint32_t kCount = 1060, kLists = 1064;
    constexpr uint32_t kGroupSize = 52;               // a set {its name, 32 letters, +32 how many points, ..}
    const uint32_t reference = ctx.r3.u32;
    if (reference == kNone)
        return 0;
    const uint32_t scenario = Load32(kScenario);
    if (int32_t(Load32(scenario + kCount)) <= 0)
        return 0;
    // Is there such a set?
    const uint32_t group = reference >> 16, lists = Load32(scenario + kLists);
    if (int32_t(group) >= int32_t(Load32(lists)))
        return 0;
    const int32_t which = int16_t(reference);
    // The whole set is meant; otherwise the point must exist, too
    if (which == -1)
        return 1;
    return which >= 0 && which < int32_t(Load32(Load32(lists + 4) + group * kGroupSize + 32));
})

// Separates an actor from its character: neither knows the other any more.
//   In:  r3 actor
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82500860, actor_leave_unit, {
    constexpr uint32_t kUnitActor = 364;  // in a character: who controls it
    const uint32_t actor = Actor(ctx, ctx.r3.u32), unit = Load32(actor + kActorUnit);
    if (unit == kNone)
        return unit;
    Store32(Data(ctx, unit) + kUnitActor, kNone);
    Store32(actor + kActorUnit, kNone);
    return Call(ctx, base, unit_update_held_flags, unit, 0u);
})

// Removes an actor, and with it the character or the swarm that it controls.
//   In:  r3 actor {.., +20 its character, +24 its swarm}; r4 atOnce: remove the character at once, 0: the usual way
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(825025C8, actor_delete_with_unit, {
    const uint32_t handle = ctx.r3.u32, atOnce = ctx.r4.u32, actor = Actor(ctx, handle);
    // Both must be read first, because the actor is gone after the call
    const uint32_t unit = Load32(actor + kActorUnit), swarm = Load32(actor + 24);
    GuestFrame frame(ctx, base, 32);
    const uint32_t result = Call(ctx, base, actor_delete, handle, 0u);
    if (unit != kNone)
        return True(atOnce) ? Call(ctx, base, object_delete_at_once, unit) : Call(ctx, base, object_delete, unit);
    return swarm != kNone ? Call(ctx, base, swarm_delete, swarm) : result;
})

// Lets an actor go along with a player, or no longer. If it goes along, that is also a wish (number 15) that the actor remembers.
//   In:  r3 actor; r4 1 or 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(825051F0, actor_set_wish_15, {
    constexpr uint32_t kWish = 15, kImportance = 1, kUntil = 3;
    const uint32_t handle = ctx.r3.u32, isOn = ctx.r4.u32, actor = Actor(ctx, handle);
    GuestFrame frame(ctx, base, 32);
    uint32_t result = handle;
    // With the wish it isn't dropped as soon as something else comes up
    if (True(isOn))
        result = Call(ctx, base, actor_key_slot_set, handle, kWish, kImportance, kUntil);
    Store8(actor + 833, isOn);
    return result;
})

// Has the task of an actor's squad one of its settings from 64 on?
//   In:  r3 actor; r4 which setting, 0 for the one with 64
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8250B640, actor_task_has_setting, {
    const uint32_t squad = Load32(Actor(ctx, ctx.r3.u32) + 48);
    const uint32_t bit = uint32_t(int32_t(int16_t(ctx.r4.u16)) + 6) & 63;
    if (squad == kNone)
        return 0;
    GuestFrame frame(ctx, base, 16);
    const uint32_t task = Call(ctx, base, objective_task_get, TlsElement(ctx, tls::kSquads, squad, kSquadSize));
    if (task == 0 || bit > 31)
        return 0;
    return (uint32_t(Short(task + 2)) & 1u << bit) != 0;
})

// Lets an actor jump to a point, without knowing in which part of the level the point is.
//   In:  r3 actor; r4 the point; r5 passed on
//   Out: r3 = what actor_jump_to_place gave
// (name unconfirmed)
H3_REPLACE_INT(825174E0, actor_jump_to_point, {
    const uint32_t actor = ctx.r3.u32, point = ctx.r4.u32, last = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t place = frame.Address(0);  // {the point, +12 (2 bytes) which part of the level, +14 (2 bytes) -1}
    Copy(place, point, 12);
    Store16(place + 12, kNone);
    Store16(place + 14, kNone);
    return Call(ctx, base, actor_jump_to_place, actor, 0u, 0u, 0u, place, Load32(kUsualPathSettings), last);
})

// Counts the seats of a vehicle, and of all that is attached to it, that the AI may use.
//   In:  r3 vehicle
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(8251B420, vehicle_count_seats_for_ai, {
    constexpr uint32_t kMost = 64, kNotForAi = 1u << 11;
    const uint32_t vehicle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 800);
    const uint32_t countAt = frame.Address(0), seats = frame.Address(16);  // 12 bytes each {.., +8 the seat's settings}
    Store16(countAt, 0);
    Call(ctx, base, vehicle_list_seats, vehicle, seats, countAt, kMost, 0u);
    int32_t usable = 0;
    for (int32_t i = 0, count = Short(countAt); i < count; ++i)
        usable += (Load32(Load32(seats + uint32_t(i) * 12 + 8)) & kNotForAi) == 0;
    return uint32_t(usable);
})

// Lets an actor cry out, if it is silent now.
//   In:  r3 the actor; r4 which cry, see cries in types/speech_names.h
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(8251E6D0, actor_cry, {
    constexpr uint32_t kImportance = 11;
    const uint32_t unit = UnitOf(ctx, ctx.r3.u32), how = ctx.r4.u32;
    if (unit == kNone)
        return 0;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, unit_cry_if_silent, unit, how, kNone, kImportance, 0u);
    return 0;
})

// Lists the AI's dialogue that fits a situation, if speaking is allowed now.
//   In:  r3 the situation; r4 where to put what fits; r5 where to put how much it is
//   Out: r3 = 1 when there is any; as it came when nobody may speak
// (name unconfirmed)
H3_REPLACE_INT(8251E728, ai_dialogue_find_fitting, {
    constexpr uint32_t kMost = 100;
    const uint32_t situation = ctx.r3.u32, list = ctx.r4.u32, countAt = ctx.r5.u32;
    // The dialogue is a tag that the shared data names
    uint32_t dialogue = 0;
    if (const uint32_t globals = Load32(kGameGlobalsTag); globals != 0 && int32_t(Load32(globals + 200)) > 0)
        if (const uint32_t tag = Load32(Load32(globals + 204) + 120); tag != kNone)
            dialogue = Load32(Load32(kTagAddresses) + (tag & 0xFFFF) * 8 + 4);
    const uint32_t speech = TlsSlot(ctx, tls::kAiGlobals);
    if (Load8(speech + 32) == 0 || Short(speech + 34) > 0 || dialogue == 0)
        return situation;
    return Call(ctx, base, speech_find_rules, dialogue, situation, list, kMost, countAt);
})

// Lets the AI say something that fits a situation, if there is anything.
//   In:  r3 the situation
//   Out: r3 = 1 when something was said, else 0
// (name unconfirmed)
H3_REPLACE_INT(8251E898, ai_dialogue_say_fitting, {
    const uint32_t situation = ctx.r3.u32;
    GuestFrame frame(ctx, base, 10032);
    const uint32_t countAt = frame.Address(0), list = frame.Address(16);
    Store16(countAt, 0);
    Call(ctx, base, ai_dialogue_find_fitting, situation, list, countAt);
    const uint32_t count = Load16(countAt);
    // No line fits
    if (int16_t(count) <= 0)
        return 0;
    return int16_t(Call(ctx, base, speech_pick_line, list, count)) != -1;
})

// Marks a group of the AI as awake. Then goes up through all the groups that it belongs to, and marks each one that follows somebody awake.
//   In:  r4 which one {.., +76 whom it follows, +80 (byte) awake, .., +88 the group that it belongs to, or -1}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82524288, group_note_awake, {
    constexpr uint32_t kSize = 92;  // slot: a table {.., +36 size of an entry, .., +56 how many places, .., +68 the entries}
    uint32_t result = ctx.r3.u32;
    const uint32_t groups = TlsSlot(ctx, tls::kSpokenLines), first = Load32(groups + 68) + (ctx.r4.u32 & 0xFFFF) * kSize;
    uint32_t above = Load32(first + 88);
    Store8(first + 80, 1);
    while (above != kNone)
    {
        const uint32_t entry = Load32(groups + 68) + (above & 0xFFFF) * kSize, followed = Load32(entry + 76), index = followed & 0xFFFF;
        if (followed != kNone && int32_t(index) < int32_t(Load32(groups + 56)))
        {
            result = Load32(groups + 36);
            const uint32_t leader = Load32(groups + 68) + result * index;
            // The handle must still mean the same one, and that one must be awake
            const int32_t salt = Short(leader);
            if (salt != 0 && salt == int32_t(followed) >> 16 && Load8(leader + 80) != 0)
                Store8(entry + 80, 1);
        }
        above = Load32(entry + 88);
    }
    return result;
})

// Ends one of the places where a swarm wants to go, and lets the swarm know.
//   In:  r3 which one (2 bytes) {the swarm or -1, +4 (2 bytes), .., +16, ..}, 120 bytes each
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(825281E0, swarm_target_end, {
    constexpr uint32_t kSwarmSize = 52;  // slots
    const uint32_t target = TlsSlot(ctx, tls::kSwarmSpawners) + uint32_t(int32_t(int16_t(ctx.r3.u16))) * 120, swarm = Load32(target);
    if (swarm != kNone)
        Store8(TlsElement(ctx, tls::kSwarms, swarm, kSwarmSize) + 49, 0);
    Store16(target + 4, 0);
    Store32(target + 16, kNone);
    Store32(target, kNone);
    return ctx.r3.u32;
})

// Should an actor flee from the one that it fears?
//   In:  r3: the actor: {.., +1204 whom it fears, or -1}
//   Out: r3 = 3 if that one can be seen, and two notes about it allow that (what these say exactly isn't known); else 0
// (name from the game's own list of behaviors: "flee")
H3_REPLACE_INT(825340C8, behavior_flee_wants, {
    constexpr uint32_t kMuch = 3, kDoesNotCount = 4;  // not known why
    const uint32_t known = Load32(Actor(ctx, ctx.r3.u32) + 1204);
    if (known == kNone)
        return 0;
    const uint32_t prop = TlsElement(ctx, kProps, known, kPropSize);
    GuestFrame frame(ctx, base, 16);
    if (!True(Call(ctx, base, prop_reference_is_visible_target, prop)))
        return 0;
    // The upper half of the byte at +30 is a number of its own, from -8 to 7
    if (Byte(prop + 30) < 16 || (Load8(prop + 31) & kDoesNotCount) != 0)
        return 0;
    return kMuch;
})

// Up to which distance does an actor care about an object?
//   In:  r3 actor {.., +904 not -1: it follows somebody}; r4 object {.., +582 (2 bytes) not -1: something special};
//        r5 where to put the distance, or 0; r6 where to put a longer one, 2.25 times that, or 0
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82534D70, actor_get_care_distance, {
    constexpr uint32_t kUsual = 0x82022BA0, kFar = 0x82022BA4, kLonger = 0x82000A10;  // 16, 100 and 2.25
    const bool isFar = Load16(Data(ctx, ctx.r4.u32) + 582) != 0xFFFF || Load32(Actor(ctx, ctx.r3.u32) + 904) != kNone;
    const double distance = Real(isFar ? kFar : kUsual);
    if (ctx.r5.u32 != 0)
        StoreFloat(ctx.r5.u32, distance);
    if (ctx.r6.u32 != 0)
        StoreFloat(ctx.r6.u32, distance * Real(kLonger));
    return ctx.r3.u32;
})

// After a fight, when all is said and done: chooses what an actor does next. Members of a larger group don't just stand guard then.
//   In:  r3 handle: the actor: {.., +108 its own squad group, or -1}
//        r4 level: at which level of its behaviors this one is
//        r5 last: passed on
//   Out: r3 = the behavior, or -1
// (name from the game's own list of behaviors: "post_postcombat")
H3_REPLACE_INT(82539020, behavior_post_postcombat_decide, {
    constexpr int32_t kBehaviors = 197, kNotHere = 5;  // guard
    constexpr uint32_t kGroupSize = 264, kSingle = 1;  // {.., +60 (2 bytes) its kind}
    const uint32_t handle = ctx.r3.u32, level = ctx.r4.u32, last = ctx.r5.u32, actor = Actor(ctx, handle);
    GuestFrame frame(ctx, base, 32);
    const uint32_t behavior = Call(ctx, base, actor_behavior_choose_child, handle, level, last);
    const uint32_t group = Load32(actor + 108);
    if (group == kNone || Load16(TlsElement(ctx, kActorSquads, group, kGroupSize) + 60) == kSingle)
        return behavior;
    const int32_t number = int16_t(behavior);
    return number >= 0 && number < kBehaviors && number != kNotHere ? behavior : kNone;
})

// Finds the vehicle in the level that the map's makers have given a certain number.
//   In:  r3 the number (2 bytes): which one in the level's list
//   Out: r3 = the object, or -1
// (name unconfirmed)
H3_REPLACE_INT(8254AC70, scenario_vehicle_get_object, {
    constexpr uint32_t kVehicles = 2, kObjectId = 148;  // the bit of the type; in an object's data what the level calls it
    const int32_t wanted = int16_t(ctx.r3.u16);
    GuestFrame frame(ctx, base, 80);
    const uint32_t numberAt = frame.Address(0), search = frame.Address(16);
    BeginObjectSearch(search, kVehicles);
    // Go through all objects of the kinds that are wanted
    if (!True(Call(ctx, base, object_iterator_next, search)))
        return kNone;
    const uint32_t scenario = Load32(kScenario);
    do
    {
        // Which number has it in the level? Only those that the level itself has placed have one
        const uint32_t placed = Call(ctx, base, scenario_object_find_by_id, Load32(search) + kObjectId, scenario, numberAt);
        if (placed != 0 && int32_t(Load32(numberAt)) == wanted)
            return Load32(search + 20);
    // Go through all objects of the kinds that are wanted
    } while (True(Call(ctx, base, object_iterator_next, search)));
    return kNone;
})

// Can the AI use a vehicle or gun now? Not while one of its settings (4, whose meaning isn't known) is on, or while characters come out of it.
//   In:  r3 the object {.., +276 settings}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8254AD28, vehicle_is_ready_for_ai, {
    constexpr uint32_t kNotNow = 4;
    const uint32_t vehicle = ctx.r3.u32;
    if ((Load32(Data(ctx, vehicle) + 276) & kNotNow) != 0)
        return 0;
    // The movement for letting characters out (such as from a dropship) has to end first
    GuestFrame frame(ctx, base, 16);
    return !True(Call(ctx, base, unit_does_action, vehicle, uint32_t(h3::native::actions::kEmitAi)));
})

// Takes a vehicle out of the list of those that a squad has.
//   In:  r3 squad {.., +116 its first vehicle, or -1}; r4 vehicle {.., +1280 its squad, +1284 the next one of the list, or -1}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8254BC78, squad_remove_vehicle, {
    constexpr uint32_t kSquad = 1280, kNext = 1284;
    const uint32_t vehicle = ctx.r4.u32;
    // at: where the number of the one that we look at is written
    uint32_t at = TlsElement(ctx, tls::kSquads, ctx.r3.u32, kSquadSize) + 116;
    while (Load32(at) != kNone && Load32(at) != vehicle)
        at = Data(ctx, Load32(at)) + kNext;
    if (Load32(at) == kNone)
        return ctx.r3.u32;
    // Whoever was in front of it now leads to the one after it
    Store32(at, Load32(Data(ctx, vehicle) + kNext));
    Store32(Data(ctx, vehicle) + kSquad, kNone);
    return ctx.r3.u32;
})

// Gives a vehicle to a squad, and takes it away from the one that had it.
//   In:  r3 vehicle {.., +1280 its squad, +1284 the next one of the squad's list}; r4 squad, or -1 for none
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8254BD20, vehicle_set_squad, {
    constexpr uint32_t kSquad = 1280, kNext = 1284;
    const uint32_t vehicle = ctx.r3.u32, squad = ctx.r4.u32, data = Data(ctx, vehicle);
    GuestFrame frame(ctx, base, 48);
    uint32_t result = Load32(data + kSquad);
    if (result != kNone)
        result = Call(ctx, base, squad_remove_vehicle, result, vehicle);
    if (squad == kNone)
        return result;
    // It becomes the first of the list
    const uint32_t entry = TlsElement(ctx, tls::kSquads, squad, kSquadSize);
    Store32(Data(ctx, vehicle) + kNext, Load32(entry + 116));
    Store32(entry + 116, vehicle);
    // The squad may come as a plain number. Then its salt has to be added
    Store32(data + kSquad, squad >> 16 != 0 ? squad : uint32_t(Load16(entry)) << 16 | squad);
    return result;
})

// Puts an actor in front of the list of those that are on.
//   In:  r3 actor {.., +10 (byte) on, .., +28 the next one of the list, .., +80 since when}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8254DC60, actor_switch_on, {
    const uint32_t handle = ctx.r3.u32, ai = TlsSlot(ctx, tls::kAiGlobals);
    if (Load8(ai + 1) == 0)
        return handle;
    const uint32_t actor = Actor(ctx, handle);
    // It becomes the first one, and the one that was first comes behind it
    Store32(actor + 28, Load32(ai + 20));
    Store32(ai + 20, handle);
    Store8(actor + 10, 1);
    Store32(actor + 80, Load32(TlsSlot(ctx, kGameTime) + 12));
    // What it knew about points of the map can be out of date by now
    return Call(ctx, base, actor_forget_points, handle, 0u);
})

// Tells an actor's character how alert the actor is (the message 12 to an object).
//   In:  r3 actor {.., +9 (byte) busy, .., +768 (2 bytes) how alert, 4 and more in a fight}
//   Out: r3 = what sub_820EDFF8 (which tells it) gave, or 0 without a character
// (name unconfirmed)
H3_REPLACE_INT(8254F8B0, actor_tell_unit_alertness, {
    constexpr uint32_t kMessage = 12, kInFight = 4;
    const uint32_t actor = Actor(ctx, ctx.r3.u32);
    if (Load32(actor + kActorUnit) == kNone)
        return 0;
    GuestFrame frame(ctx, base, 64);
    const uint32_t message = frame.Address(0);  // {which one, +4 (byte) calm, +5 (byte) not busy, .. 52 bytes in all}
    for (uint32_t at = 0; at < 52; at += 4)
        Store32(message + at, 0);
    Store32(message, kMessage);
    Store8(message + 4, Short(actor + 768) < int32_t(kInFight));
    Store8(message + 5, Load8(actor + 9) == 0);
    return Call(ctx, base, object_submit_action, Load32(actor + kActorUnit), message);
})

// Leaves a place that was reserved in a list of up to 16 (12 bytes each).
//   In:  r3 the reservation {(2 bytes) state, +2 (2 bytes) which place, +4, +8 in which list, or -1, +12}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82559190, reservation_leave, {
    constexpr uint32_t kListSize = 204, kPlaceSize = 12, kIsFree = 1;  // slot
    const uint32_t reservation = ctx.r3.u32;
    const uint32_t list = TlsElement(ctx, tls::kJointStates, Load32(reservation + 8), kListSize);
    Store32(list + uint32_t(Short(reservation + 2)) * kPlaceSize + 4, kNone);
    Store16(list + uint32_t(Short(reservation + 2)) * kPlaceSize + 8, kIsFree);
    // The reservation itself becomes empty
    Store16(reservation, kNone);
    Store32(reservation + 12, 0);
    Store32(reservation + 8, kNone);
    Store16(reservation + 2, kNone);
    Store32(reservation + 4, 0);
    return 1;
})

// Finds an entry in the table at slot 408 by the two numbers that it has.
//   In:  r3 the number at +4; r4 the one at +2 (2 bytes)
//   Out: r3 = the entry's handle, or -1
// (name unconfirmed)
H3_REPLACE_INT(82559E90, table_408_find, {
    const uint32_t first = ctx.r3.u32;
    const int32_t second = int16_t(ctx.r4.u16);
    GuestFrame frame(ctx, base, 64);
    const uint32_t walk = frame.Address(4);  // {the table, +4 the entry's handle, +8 its index}
    BeginTableSearch(walk, TlsSlot(ctx, tls::kDynamicFiringPoints));
    // Go through all entries of the table that are in use
    while (const uint32_t entry = Call(ctx, base, data_iterator_next, walk))
        if (Load32(entry + 4) == first && Short(entry + 2) == second)
            return Load32(walk + 4);
    return kNone;
})

// Lets all parts of the game that want to know about a kind of event deal with it.
//   In:  r3 passed on; r4 the event {(2 bytes) its kind, ..}; r5 and r6 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82561630, ai_event_tell_all, {
    constexpr uint32_t kListeners = 0x820225F0;  // {(2 bytes) the kinds it wants, one bit each, .., +4 function}, ends with function 0
    const uint32_t first = ctx.r3.u32, event = ctx.r4.u32, third = ctx.r5.u32, fourth = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    uint32_t result = first;
    for (uint32_t listener = kListeners; Load32(listener + 4) != 0; listener += 8)
    {
        const uint32_t kind = uint32_t(Short(event)) & 63;
        if (kind <= 31 && (uint32_t(Short(listener)) & 1u << kind) != 0)
            result = CallIndirect(ctx, base, Load32(listener + 4), first, event, third, fourth);
    }
    return result;
})

// Asks all parts of the game that have a say in a kind of event whether it may happen. The first "no" ends it.
//   In:  r3 whom it is about: for those who are asked; r4 the event {(2 bytes) its kind, ..}; r5 more for those who are asked
//   Out: r3 = not 0 (as a byte) when it may happen
// (name unconfirmed)
H3_REPLACE_INT(825616C0, ai_event_is_allowed, {
    constexpr uint32_t kJudges = 0x82022660;  // {(2 bytes) the kinds it cares for, one bit each, .., +4 function}, ends with function 0
    const uint32_t first = ctx.r3.u32, event = ctx.r4.u32, third = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t result = 1;
    for (uint32_t judge = kJudges; Load32(judge + 4) != 0; judge += 8)
    {
        const uint32_t kind = uint32_t(Short(event)) & 63;
        // Does this one care for this kind of event?
        if (kind > 31 || (uint32_t(Short(judge)) & 1u << kind) == 0)
            continue;
        result = CallIndirect(ctx, base, Load32(judge + 4), first, event, third);
        if (!True(result))
            break;
    }
    return result;
})

// Gives in which part (cluster) of the level the place is that lies a little further in a direction.
//   In:  r3 point; r4 direction: a tenth of it is added
//   Out: r3 = BSP * 256 + cluster, or -1 outside of the level
// (name unconfirmed)
H3_REPLACE_INT(825627D0, point_get_cluster_ahead, {
    constexpr uint32_t kTenth = 0x82022DBC;  // 0.1
    const uint32_t point = ctx.r3.u32, direction = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t bspAt = frame.Address(0), ahead = frame.Address(8);
    {
        ppc::FlushModeOff flushModeOff(ctx);
        const double tenth = Real(kTenth);
        const double x = Real(direction) * tenth + Real(point), y = Real(direction + 4) * tenth + Real(point + 4);
        const double z = Real(direction + 8) * tenth + Real(point + 8);
        StoreFloat(ahead, x);
        StoreFloat(ahead + 4, y);
        StoreFloat(ahead + 8, z);
    }
    // The level is divided into small spaces (leaves); each belongs to a cluster
    const uint32_t leaf = Call(ctx, base, level_find_leaf_of_point, ahead, bspAt);
    return leaf != kNone ? Call(ctx, base, structure_bsp_leaf_get_cluster_reference, Load32(bspAt), leaf) : kNone;
})

// Gives the first character of an actors' group.
//   In:  r3 the number of the group {.., +32 its first actor, or -1}; each actor has the next one at +112
//   Out: r3 = the character, or -1 when none of them has one
// (name unconfirmed)
H3_REPLACE_INT(82564510, actor_group_get_first_unit, {
    constexpr uint32_t kGroupSize = 264;
    uint32_t next = Load32(TlsElement(ctx, kActorSquads, ctx.r3.u32, kGroupSize) + 32);
    while (next != kNone)
    {
        const uint32_t actor = Actor(ctx, next), unit = Load32(actor + kActorUnit);
        // Some have no character, because they aren't in the level yet
        if (unit != kNone)
            return unit;
        next = Load32(actor + 112);
    }
    return kNone;
})

// Lets an actor's character say something.
//   In:  r3 actor; r4 what it is about (2 bytes); r5 about whom, or -1
//   Out: r3 = 1 when something was said, else 0
// (name unconfirmed)
H3_REPLACE_INT(82564E60, actor_say, {
    const uint32_t unit = UnitOf(ctx, ctx.r3.u32), about = ctx.r4.u32, whom = ctx.r5.u32;
    if (unit == kNone)
        return 0;
    GuestFrame frame(ctx, base, 96);
    const uint32_t situation = frame.Address(0);  // {what it is about, .., +12 how important, .., +40 who speaks, .., +56 about whom}
    Call(ctx, base, speech_event_begin, situation, about, unit, whom, kNone, kNone, 0u);
    Store32(situation + 12, 0);
    return Call(ctx, base, ai_dialogue_say_fitting, situation);
})

// Lets an actor's character say something about somebody whom the actor knows of, if it is the right one of its group to do so.
//   In:  r3 actor; r4 what it is about (2 bytes); r5 what the actor knows about that one; r6 how important it is
//   Out: r3 = 1 when something was said, else 0
// (name unconfirmed)
H3_REPLACE_INT(82564F90, actor_say_about_known, {
    const uint32_t handle = ctx.r3.u32, about = ctx.r4.u32, known = ctx.r5.u32, importance = ctx.r6.u32, actor = Actor(ctx, handle);
    if (Load32(actor + kActorUnit) == kNone)
        return 0;
    GuestFrame frame(ctx, base, 144);
    // Would it be the right thing to say now?
    if (!True(Call(ctx, base, actor_line_fits_situation, handle, known, importance)))
        return 0;
    const uint32_t situation = frame.Address(0), whom = Load32(TlsElement(ctx, kProps, known, kPropSize) + 16);
    // Note what has happened, who speaks, and about whom
    Call(ctx, base, speech_event_begin, situation, about, Load32(actor + kActorUnit), whom, kNone, kNone, 0u);
    Store32(situation + 12, importance);
    return Call(ctx, base, ai_dialogue_say_fitting, situation);
})

// Finds a match of the online service by its number: the chosen one, or one from the list.
//   In:  r3 the number (2 bytes)
//   Out: r3 = the match (608 bytes) {.., +52 (2 bytes) its number}, or 0
// (name unconfirmed)
H3_REPLACE_INT(8257AF18, hopper_find_by_number, {
    constexpr uint32_t kCount = 0x2DCE0, kList = 0x2DD78, kMatchSize = 608, kNumber = 52;
    const uint32_t number = ctx.r3.u32 & 0xFFFF, chosen = Load32(kOnlineSettings);
    // Mostly the chosen one is asked for
    if (chosen != 0 && Load16(chosen + kNumber) == number)
        return chosen;
    for (int32_t i = 0, count = int32_t(Load32(kOnlineSettings + kCount)); i < count; ++i)
        if (const uint32_t match = kOnlineSettings + kList + uint32_t(i) * kMatchSize; Load16(match + kNumber) == number)
            return match;
    return 0;
})

// Gets a piece of memory. When there isn't enough, the memory's owner first throws away what isn't needed.
//   In:  r3 {the owner, +4 how many pieces are in use}; r4 how much
//   Out: r3 = the piece, or 0
// (name unconfirmed)
H3_REPLACE_INT(8257EAD8, heap_get_or_make_room, {
    constexpr uint32_t kGet = 20, kMakeRoom = 40;  // places in the list of the owner's functions
    const uint32_t heap = ctx.r3.u32, size = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t piece = CallMethod(ctx, base, Load32(heap), kGet, size, 0u, 0u);
    if (piece == 0)
    {
        CallMethod(ctx, base, Load32(heap), kMakeRoom, 0u);
        piece = CallMethod(ctx, base, Load32(heap), kGet, size, 0u, 0u);
        if (piece == 0)
            return 0;
    }
    Store32(heap + 4, Load32(heap + 4) + 1);
    return piece;
})
