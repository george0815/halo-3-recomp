// What the level's scripts can ask of AI characters (reserve a seat, say a line, go to a point), and how a squad begins a new task of the
// level's plan. The flood also chooses there which of its members change their form.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(820A9DD0, ai_task_update_mood);
H3_GAME_FUNCTION(820B0178, objective_task_reference_valid);
H3_GAME_FUNCTION(820B57F0, objective_task_get);
H3_GAME_FUNCTION(820C5078, firing_position_get);
H3_GAME_FUNCTION(820D4F60, ai_reference_search_begin);
H3_GAME_FUNCTION(820D5040, squad_actors_iterator_next);
H3_GAME_FUNCTION(820F8500, sound_class_get);
H3_GAME_FUNCTION(82115A00, sort_values);
H3_GAME_FUNCTION(8211AB20, squad_actor_iterator_new);
H3_GAME_FUNCTION(8211AB80, squad_actor_iterator_next);
H3_GAME_FUNCTION(821FD468, scripted_sound_play);
H3_GAME_FUNCTION(8224D160, script_expression_get_value);
H3_GAME_FUNCTION(824FBA58, command_script_order_begin);
H3_GAME_FUNCTION(824FBB30, actor_begin_command_script);
H3_GAME_FUNCTION(824FD380, cs_point_reference_valid);
H3_GAME_FUNCTION(82502D80, actor_stand_still);
H3_GAME_FUNCTION(82504EE8, actor_begin_at_place);
H3_GAME_FUNCTION(8250B5C8, character_get_morph_form);
H3_GAME_FUNCTION(8250B920, squad_choose_flood_forms);
H3_GAME_FUNCTION(825103B8, ai_task_choose_leader);
H3_GAME_FUNCTION(82511550, squad_set_task);
H3_GAME_FUNCTION(82512108, objective_task_has_exclusive_vehicle_filter);
H3_GAME_FUNCTION(82512878, command_script_look_at);
H3_GAME_FUNCTION(8254AFF0, squad_place_members);
H3_GAME_FUNCTION(8254C840, squad_set_style);
H3_GAME_FUNCTION(8254E000, squad_follow_player);
H3_GAME_FUNCTION(82562508, actor_take_firing_position);
H3_GAME_FUNCTION(82567A88, actor_say_prepared_line);
H3_GAME_FUNCTION(82567CC0, scenario_table_entry_find);
H3_GAME_FUNCTION(82577D68, unit_find_near_seats);

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kSquadSize = 176, kObjectiveSize = 20, kTaskSize = 204, kTaskRecordSize = 56;
    constexpr uint32_t kSoundPlace = 0x82035F08;                     // where a sound of somebody comes from: nothing special
    constexpr uint32_t kTicksPerSecond = 0x8202AF7C;                 // 30: scripts count in thirtieths of a second
    constexpr uint32_t kNoFiringPosition = 0x8272D274;
    constexpr uint32_t kNoneShort = 0xFFFF;

    // A task of the level's plan: an objective has a list of them
    uint32_t TaskOf(int32_t objective, int32_t task)
    {
        const uint32_t list = Load32(Load32(kScenario) + 1824) + uint32_t(objective) * kObjectiveSize;
        return Load32(list + 12) + uint32_t(task) * kTaskSize;
    }
    // What is known about a task while the game runs. The records of all tasks are in one list; an objective knows where its own begin
    uint32_t TaskRecord(const PPCContext& ctx, uint32_t objective, uint32_t task)
    {
        const uint32_t first = Load16(TlsElement(ctx, tls::kObjectives, objective, 10) + 2);
        return TlsSlot(ctx, tls::kTaskRecords) + uint32_t(int32_t(int16_t(first + task))) * kTaskRecordSize;
    }

    // A length in seconds, as a script gets it
    uint32_t ScriptTime(double seconds)
    {
        const int32_t ticks = int32_t(ppc::Fctiwz(Single(seconds * Real(kTicksPerSecond) + Real(kHalf))));
        return uint32_t(int32_t(int16_t(ticks)));
    }
    // The same in ticks of the game
    int32_t GameTicks(const PPCContext& ctx, double seconds)
    {
        const double perSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
        return int32_t(ppc::Fctiwz(Single(perSecond * seconds + Real(kHalf))));
    }

    // The flood creature that can be one of three things: 0 shoots, 1 is strong, 2 sneaks. These three kinds of actors are its forms
    bool CanChangeForm(uint32_t actor) { return (ShiftBit(uint32_t(Short(actor + 4))) & 0x700000) != 0; }
    void ForgetForm(uint32_t actor)
    {
        Store16(actor + 1168, kNoneShort);
        Store16(actor + 1170, kNoneShort);
        Store8(actor + 1165, 0);
        Store8(actor + 1166, 0);
    }
    // Asks for a form, but not when something more important has asked for one
    void AskForForm(uint32_t actor, uint32_t form)
    {
        if (Short(actor + 1170) > 1)
            return;
        Store16(actor + 1170, 1);
        Store8(actor + 1165, 1);
        Store8(actor + 1166, 0);
        Store16(actor + 1168, form);
        Store16(actor + 1162, form);
    }

    // Begins to go through the actors of a squad that are awake {+0 squad, +4 this one, +8 next one, +12 only those}
    void BeginAwakeActors(const PPCContext& ctx, uint32_t cursor, uint32_t squad)
    {
        const uint32_t globals = TlsSlot(ctx, tls::kAiGlobals);
        if (Load8(globals + 1) == 0)
            return;
        Store32(cursor, squad);
        Store32(cursor + 4, kNone);
        Store8(cursor + 12, 1);
        Store32(cursor + 8, squad == kNone ? Load32(globals + 20) : Load32(TlsElement(ctx, tls::kSquads, squad, kSquadSize) + 108));
    }
}

// Reserves a seat of a vehicle, so that no AI character takes it by itself, or gives it free again. For the script function
// "ai_vehicle_reserve_seat".
//   In:  r3 vehicle; r4 name of the seats; r5 1 to reserve, 0 to give free
//   Out: r3 = 1 if there are such seats
// (name unconfirmed)
H3_REPLACE_INT(8250A460, vehicle_reserve_seats, {
    constexpr uint32_t kSeatSize = 12, kReservedSeats = 324;  // one bit for each seat, from this word on
    const uint32_t vehicle = ctx.r3.u32, name = ctx.r4.u32;
    const bool isReserved = True(ctx.r5.u32);
    if (vehicle == kNone)
        return 0;
    GuestFrame frame(ctx, base, 800);
    const uint32_t seats = frame.Address(0);  // {+0 vehicle, +4 seat} each
    const int32_t count = int16_t(Call(ctx, base, unit_find_near_seats, vehicle, name, 4u, 0u, seats));
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t entry = seats + uint32_t(i) * kSeatSize;
        const int32_t seat = Short(entry + 4);
        const uint32_t word = Data(ctx, Load32(entry)) + uint32_t((seat >> 5) + int32_t(kReservedSeats)) * 4, bit = 1u << (seat & 31);
        Store32(word, isReserved ? Load32(word) | bit : Load32(word) & ~bit);
    }
    return count > 0 ? 1 : 0;
})

// Lets some of a group of AI characters say a line. For the script function "ai_play_line".
//   In:  r3 the group; r4 which line
//   Out: r3 = how long the longest takes, in thirtieths of a second
// (name unconfirmed)
H3_REPLACE_INT(8250A6C8, ai_group_say_line, {
    constexpr uint32_t kSpeech = 47;           // a class of sounds
    constexpr uint32_t kByNearness = 0x8250A638;  // the function that says who comes first
    constexpr int32_t kMostActors = 30, kUsualVoices = 4;
    const uint32_t group = ctx.r3.u32, line = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    double longest = Real(kZero);
    if (line == kNone)
        return ScriptTime(longest);
    GuestFrame frame(ctx, base, 272);
    const uint32_t length = frame.Address(0), search = frame.Address(16), actors = frame.Address(80);
    // How many can speak at the same time
    int32_t voices = kUsualVoices;
    if (const uint32_t speech = Call(ctx, base, sound_class_get, kSpeech); speech != 0 && Short(speech) > 0)
        voices = Short(speech);
    // All that have a body
    int32_t count = 0;
    Call(ctx, base, ai_reference_search_begin, group, search);
    for (uint32_t actor = Call(ctx, base, squad_actors_iterator_next, search); actor != 0 && count < kMostActors;
         actor = Call(ctx, base, squad_actors_iterator_next, search))
        if (Load32(actor + 20) != kNone)
            Store32(actors + uint32_t(count++) * 4, Load32(search));
    if (count > voices && count >= 2)
        Call(ctx, base, sort_values, actors, uint32_t(count), kByNearness, 0u);
    // Try one after the other, until enough of them speak
    int32_t speaking = 0;
    for (int32_t i = 0; i < count && speaking < voices; ++i)
    {
        Call(ctx, base, actor_say_prepared_line, Load32(actors + uint32_t(i) * 4), kNone, 0u, line, length);
        const double seconds = Real(length);
        if (!(seconds > Real(kZero)))
            continue;
        if (seconds > longest)
            longest = seconds;
        ++speaking;
    }
    return ScriptTime(longest);
})

// Lets a line of an AI character come from an object, such as a radio. For the script function "ai_play_line_on_object".
//   In:  r3 the object
//        r4 line: which line, or -1
//   Out: r3 = how long it takes, in thirtieths of a second
// (name unconfirmed)
H3_REPLACE_INT(8250AA60, object_say_line, {
    const uint32_t object = ctx.r3.u32, line = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    double seconds = Real(kZero);
    // Nothing to say takes no time
    if (line == kNone)
        return ScriptTime(seconds);
    GuestFrame frame(ctx, base, 32);
    const uint32_t number = frame.Address(0), length = frame.Address(4);
    StoreFloat(length, seconds);
    Store32(number, 0);
    // Look for the line in the scenario. It may have several recordings, so note which one
    const uint32_t found = Call(ctx, base, scenario_table_entry_find, line, 0u, number);
    if (found != 0 && Load32(found + 16) != kNone)
    {
        const uint32_t place = Load32(kSoundPlace), which = Load32(number);
        ctx.f1.f64 = Real(kOne);
        // Play it at the object as loud as it is, and find out how long it is
        Call(ctx, base, scripted_sound_play, Load32(found + 16), object, ctx.r5.u32, place, place, which, length);
        seconds = Real(length);
    }
    return ScriptTime(seconds);
})

// Lets a squad of the level appear, and remembers which one that was, so that a script can ask for the last one.
//   In:  r3 the squad {highest three bits: 1 for a squad}; r4 how many characters; r5 handed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8250B100, ai_place_squad, {
    constexpr uint32_t kKind = 0xE0000000, kIsSquad = 0x20000000;
    const uint32_t group = ctx.r3.u32, count = ctx.r4.u32, extra = ctx.r5.u32;
    if (group == kNone)
        return group;
    GuestFrame frame(ctx, base, 16);
    // Only a squad has places where its characters appear
    if ((group & kKind) == kIsSquad && int16_t(count) > 0)
        Call(ctx, base, squad_place_members, uint32_t(int32_t(int16_t(group))), kNone, kNone, count, 0u, 1u, extra);
    // It counts as the last one, even if nobody has appeared
    Store32(TlsSlot(ctx, tls::kAiGlobals) + 1004, group);
    return ctx.r3.u32;
})

// Lets the flood creatures of a squad change their form as its task wants: none may keep a form that the task forbids, and then the wanted
// number of each form is chosen, by who is nearest to the places where that form is needed.
//   In:  r3 squad; r4 how many of each form are wanted (three numbers), or 0; r5 places of the task {how many, where}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8250B920, squad_choose_flood_forms, {
    // What suits a distance to the enemy {up to how far, three forms, the best first}: up to 5, up to 10, and further
    constexpr uint32_t kFormsByDistance = 0x827C5F54, kRowSize = 16;
    constexpr uint32_t kFirstForbidden = 6;  // bits 6 to 8 of a task: these forms are not allowed
    constexpr uint32_t kSixTenths = 0x82022514, kTen = 0x82022850, kFive = 0x82024264;
    const uint32_t squadId = ctx.r3.u32, wantedAt = ctx.r4.u32, places = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    const uint32_t others = frame.Address(16), awake = frame.Address(32);
    const auto NextOf = [&](uint32_t cursor) { return Call(ctx, base, squad_actor_iterator_next, cursor); };
    const auto FormOf = [&](uint32_t actor) {
        return CanChangeForm(actor) ? int32_t(Call(ctx, base, character_get_morph_form, Load32(actor + 92))) : -1;
    };
    int32_t creatures = 0;

    const uint32_t task = Call(ctx, base, objective_task_get, TlsElement(ctx, tls::kSquads, squadId, kSquadSize));
    if (task != 0)
    {
        const auto IsForbidden = [&](int32_t form) {
            return (ShiftBit(uint32_t(int32_t(int16_t(form)) + int32_t(kFirstForbidden))) & uint32_t(Short(task + 2))) != 0;
        };
        if (IsForbidden(0) && IsForbidden(1) && IsForbidden(2))
            return task;
        Call(ctx, base, squad_actor_iterator_new, awake, squadId, 1u);
        while (const uint32_t found = NextOf(awake))
        {
            if (!CanChangeForm(found))
                continue;
            ++creatures;
            const uint32_t actor = Actor(ctx, Load32(awake + 4));
            if (!IsForbidden(FormOf(actor)))
            {
                // It can stay as it is. But it may be about to become something else
                if (Short(found + 1168) != -1 && IsForbidden(Short(found + 1168)))
                    ForgetForm(actor);
                continue;
            }
            // How far away is its target?
            double distance = Real(kZero);
            if (const uint32_t target = Load32(found + 1196); target != kNone)
                distance = Real(TlsElement(ctx, kProps, target, 60) + 52);
            ForgetForm(actor);
            for (uint32_t row = 0; row < 3; ++row)
            {
                const uint32_t forms = kFormsByDistance + row * kRowSize;
                if (!(distance < Real(forms)))
                    continue;
                for (uint32_t i = 0; i < 3; ++i)
                {
                    if (const uint32_t form = Load32(forms + 4 + i * 4); !IsForbidden(int32_t(form)))
                    {
                        AskForForm(actor, form);
                        break;
                    }
                }
                break;
            }
        }
    }

    if (wantedAt != 0)
    {
        // The middle of all places for each form {+4 bits of the forms, 0 for all; +6 zone, +8 area in it}
        int32_t wanted[3] = { Short(wantedAt), Short(wantedAt + 2), Short(wantedAt + 4) };
        int32_t counted[3] = {};
        double middle[3][3];
        for (auto& point : middle)
        {
            for (uint32_t axis = 0; axis < 3; ++axis)
                point[axis] = Real(kZeroVector + axis * 4);
        }
        const int32_t placeCount = int32_t(Load32(places));
        const uint32_t level = Load32(kScenario);
        if (placeCount > 0)
            ctx.r3.u64 = level;
        for (int32_t i = 0; i < placeCount; ++i)
        {
            const uint32_t place = Load32(places + 4) + uint32_t(i) * 10;
            if (Load16(place + 6) == kNoneShort || Short(place + 8) == -1)
                continue;
            const uint32_t zone = Load32(level + 924) + Load16(place + 6) * 64;
            const uint32_t area = Load32(zone + 56) + uint32_t(Short(place + 8)) * 108;
            if (Short(area + 58) <= 0)
                continue;  // nothing to stand on
            const uint32_t forms = uint32_t(Short(place + 4));
            for (uint32_t form = 0; form < 3; ++form)
            {
                if (forms != 0 && (forms & 1u << form) == 0)
                    continue;
                for (uint32_t axis = 0; axis < 3; ++axis)
                    middle[form][axis] = Single(middle[form][axis] + Real(area + 36 + axis * 4));
                counted[form] = int16_t(counted[form] + 1);
            }
        }
        for (uint32_t form = 0; form < 3; ++form)
        {
            if (counted[form] <= 0)
                continue;
            const double part = Single(Real(kOne) / Single(double(counted[form])));
            for (double& value : middle[form])
                value = Single(value * part);
        }

        // In turns: one more for each form that is still wanted
        bool isMissing;
        do
        {
            isMissing = false;
            for (uint32_t form = 0; form < 3; ++form)
            {
                if (wanted[form] <= 0)
                    continue;
                isMissing = true;
                uint32_t best = kNone;
                double bestMark = Real(kZero);
                BeginAwakeActors(ctx, others, squadId);
                while (const uint32_t actor = NextOf(others))
                {
                    if (!CanChangeForm(actor) || Short(actor + 1170) >= 1)
                        continue;
                    double mark = Real(kZero);
                    if (counted[form] > 0)
                    {
                        const double y = Single(middle[form][1] - Real(actor + 860)), z = Single(middle[form][2] - Real(actor + 864));
                        const double x = Single(middle[form][0] - Real(actor + 856));
                        const double distance = Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y)))));
                        mark = Single(Real(kTen) / Single(distance * Real(kSixTenths) + Real(kOne)));
                    }
                    // One that has this form already doesn't need to change
                    const uint32_t id = Load32(others + 4);
                    if (FormOf(Actor(ctx, id)) == int32_t(form))
                        mark = Single(mark + Real(kFive));
                    if (mark > bestMark)
                    {
                        best = id;
                        bestMark = mark;
                    }
                }
                if (best != kNone)
                {
                    const uint32_t actor = Actor(ctx, best);
                    AskForForm(actor, form);
                    // The strong one doesn't shoot, so it leaves a place that is for shooters
                    if (const uint32_t position = Load32(actor + 1488); form == 1 && position != Load32(kNoFiringPosition))
                    {
                        if ((Load16(Call(ctx, base, firing_position_get, position) + 16) & 0x20) != 0)
                        {
                            Call(ctx, base, actor_take_firing_position, best, Load32(kNoFiringPosition));
                            Store8(actor + 822, 0);
                        }
                    }
                }
                --wanted[form];
            }
        } while (isMissing);
    }

    // Those that shoot and are there for more than half a second stay shooters, if nobody has asked for anything else
    if (int16_t(creatures) > 0)
    {
        BeginAwakeActors(ctx, awake, squadId);
        while (const uint32_t found = NextOf(awake))
        {
            const uint32_t actor = Actor(ctx, Load32(awake + 4));
            if (!CanChangeForm(actor) || FormOf(actor) != 0)
                continue;
            if (Load16(found + 1168) != kNoneShort || Load32(found + 72) == kNone)
                continue;
            const int32_t since = int32_t(Load32(TlsSlot(ctx, kGameTime) + 12) - Load32(found + 72));
            if (since > GameTicks(ctx, Real(kHalf)))
                AskForForm(actor, 0);
        }
    }
    return ctx.r3.u32;
})

// Gives a squad another task of the same objective. The numbers of how many characters work on each task are kept right: the squad leaves
// all the tasks between its old one and the new one, which contains them.
//   In:  r3 squad; r4 objective; r5 the new task; r6 how many work on each task (8 bytes each)
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8250DEC8, squad_move_up_to_task, {
    const uint32_t squadId = ctx.r3.u32, objective = ctx.r4.u32, newTask = ctx.r5.u32, counts = ctx.r6.u32;
    const uint32_t squad = TlsElement(ctx, tls::kSquads, squadId, kSquadSize);
    // Go up from the old task to the new one: the squad doesn't count there any more
    for (int32_t task = Short(squad + 98); task != -1 && task != int16_t(newTask);)
    {
        const uint32_t count = counts + uint32_t(task) * 8;
        Store16(count, Load16(count) - Load16(squad + 20));
        task = Short(TaskOf(int16_t(objective), task) + 146);
    }
    GuestFrame frame(ctx, base, 32);
    return Call(ctx, base, squad_set_task, uint32_t(int32_t(int16_t(squadId))), objective, newTask, 1u);
})

// Starts the script that belongs to a task of the level's plan, when the task is taken for the first time.
//   In:  r3 objective: the objective (2 bytes)
//        r4 task: the task (2 bytes)
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82511808, objective_task_run_script, {
    constexpr uint32_t kIsTask = 0xA0000000, kTaskMask = 0x1FFF, kWasTaken = 2, kScriptSize = 52;
    const uint32_t objective = ctx.r3.u32, task = ctx.r4.u32;
    const uint32_t record = TaskRecord(ctx, objective, task), definition = TaskOf(int16_t(objective), int16_t(task));
    uint32_t result = (objective & 0xFFFF) * 10;
    // Only the first time
    if ((Load16(record + 10) & kWasTaken) != 0)
        return result;
    GuestFrame frame(ctx, base, 32);
    if (const uint32_t script = Load16(definition + 116); script != kNoneShort)
    {
        // While the script runs, everybody can see for which task it runs
        Store32(kScriptOwner, 0);
        Store32(kScriptOwner + 4, kIsTask | (task & kTaskMask) << 16 | (objective & 0xFFFF));
        const uint32_t scripts = Load32(Load32(kScenario) + 1016);
        const uint32_t entry = scripts + uint32_t(Short(definition + 116)) * kScriptSize;
        result = Call(ctx, base, script_expression_get_value, Load32(entry + 36));
        Store32(kScriptOwner, 0);
        Store32(kScriptOwner + 4, 0);
    }
    // Note that somebody has taken it
    Store16(record + 10, Load16(record + 10) | kWasTaken);
    return result;
})

// Gives an actor the order to do something at a point that the level's scripts use.
//   In:  r3 actor; r4 what is to do, or NONE; r5 handed on; r6 the point {higher half: which list, lower half: which one}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(825129A0, actor_order_to_point, {
    constexpr uint32_t kIsPoint = 4;
    const uint32_t actor = ctx.r3.u32, order = ctx.r4.u32, extra = ctx.r5.u32, point = ctx.r6.u32;
    if (actor == kNone || order == kNone)
        return actor;
    GuestFrame frame(ctx, base, 48);
    if (!True(Call(ctx, base, cs_point_reference_valid, point)))
        return ctx.r3.u32;
    // Where: a kind, and the four words of the point
    const uint32_t lists = Load32(Load32(Load32(kScenario) + 1064) + 4), list = Load32(lists + (point >> 16) * 52 + 36);
    const uint32_t target = frame.Address(0);
    Store32(target, kIsPoint);
    Copy(target + 4, list + (point & 0xFFFF) * 60 + 32, 16);
    return Call(ctx, base, command_script_look_at, actor, order, extra, target);
})

// Lets an actor say a certain sound because a script commands it to, and lets the script or the actor wait until that is over.
//   In:  r3 handle: the actor
//        r4 script: the script that waits, or -1
//        r5 isInOrder: 1 if the order must be finished first
//        r6 the sound
//        r7 extra: handed on
//        f1 part: which part of the sound to wait for
//        f2: how loud
//   Out: f1 = how long to wait, in seconds
// (name unconfirmed)
H3_REPLACE_FLOAT(82512BA8, actor_say_sound, {
    constexpr uint32_t kWaitForTime = 24;  // a kind of order
    const uint32_t handle = ctx.r3.u32, script = ctx.r4.u32, isInOrder = ctx.r5.u32, sound = ctx.r6.u32, extra = ctx.r7.u32;
    const double part = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t length = frame.Address(0), place = Load32(kSoundPlace);
    StoreFloat(length, Real(kZero));
    ctx.f1.f64 = ctx.f2.f64;
    Call(ctx, base, scripted_sound_play, sound, Load32(Actor(ctx, handle) + 20), isInOrder, place, place, extra, length);
    const double seconds = Single(Real(length) * part);
    const int32_t ticks = GameTicks(ctx, seconds);
    // Without a script the actor itself says nothing else for that long; a script waits
    if (script == kNone)
    {
        if (const uint32_t speaksFor = Actor(ctx, handle) + 2104; Short(speaksFor) < int16_t(ticks))
            Store16(speaksFor, uint32_t(ticks));
    }
    else
        StoreFloat(Call(ctx, base, command_script_order_begin, script, kWaitForTime, isInOrder) + 4, Single(double(ticks)));
    return seconds;
})

// Lets a squad begin its new task of the level's plan: wakes its characters or lets them sleep, tells each one, runs the script of the
// task, chooses new leaders for the old and the new task, and counts who works on what.
//   In:  r3 squad {+2 bits, +96 objective, +98 task, +100 and +102 the ones before, +104 since when, +170 whether they have changed}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82510F88, squad_begin_task, {
    // Bits of a task, of its record, and of a squad
    constexpr uint32_t kIsQuick = 1 << 5, kSleeps = 1 << 8, kIsBlind = 1 << 9;
    constexpr uint32_t kHadLimit = 1 << 3, kIsTaken = 1 << 4, kWasLimited = 1 << 7, kHasLimit = 1 << 8;
    constexpr uint32_t kIsEmptied = 1 << 9, kIsOver = 1 << 11;
    constexpr uint32_t kSquadIsBlind = 1 << 10, kOnlyVehicles = 1 << 11;
    constexpr uint32_t kAsleep = 0, kAwake = 3;  // how alert an actor is
    const uint32_t squadId = ctx.r3.u32, squad = TlsElement(ctx, tls::kSquads, squadId, kSquadSize);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t cursor = frame.Address(0);
    const uint32_t objective = Load16(squad + 96), taskId = Load16(squad + 98);
    const bool hasTask = objective != kNoneShort && taskId != kNoneShort;
    const uint32_t task = hasTask ? TaskOf(int16_t(objective), int16_t(taskId)) : 0;
    const bool exists = True(Call(ctx, base, objective_task_reference_valid, squad));
    Store32(squad + 104, exists ? Load32(TlsSlot(ctx, kGameTime) + 12) : kNone);

    const auto NextActor = [&] { return Call(ctx, base, squad_actor_iterator_next, cursor); };
    int32_t members = 0;
    Call(ctx, base, squad_actor_iterator_new, cursor, squadId, 0u);
    while (const uint32_t actor = NextActor())
    {
        const uint32_t handle = Load32(cursor + 4);
        Call(ctx, base, actor_begin_at_place, handle, task != 0 ? 1u : 0u, task != 0 && (Load16(task) & kIsQuick) != 0 ? 1u : 0u);
        if (task != 0 && Load16(task + 114) != kNoneShort)
            Call(ctx, base, actor_begin_command_script, handle, uint32_t(Load16(task + 114)), kNone);
        if (Load8(actor + 7) == 0)  // flocks of small creatures don't count
            members = int16_t(members + 1);
    }

    bool sleeps = false, isBlind = false, onlyVehicles = false;
    if (task != 0)
    {
        const uint32_t record = TaskRecord(ctx, objective, taskId);
        Store32(squad + 132, kNone);
        if (Load16(task + 8) == 1)
        {
            // It follows a player, at a distance
            ctx.f1.f64 = Real(task + 12);
            Call(ctx, base, squad_follow_player, squadId, task + 180);
        }
        const bool wantsForms = int32_t(Load32(task + 124)) > 0;
        Call(ctx, base, squad_choose_flood_forms, squadId, wantsForms ? Load32(task + 128) : 0u, wantsForms ? task + 180 : 0u);
        if ((Load16(record + 10) & kHadLimit) == 0)
            Store16(record + 10, Load16(record + 10) | kIsTaken);
        if ((Load16(record + 10) & kWasLimited) == 0 && Load16(task + 120) != 0)
            Store16(record + 10, Load16(record + 10) | kHasLimit);
        sleeps = (Load16(task) & kSleeps) != 0;
        isBlind = (Load16(task) & kIsBlind) != 0;
        const uint32_t objectiveIndex = uint32_t(int32_t(int16_t(objective))), taskIndex = uint32_t(int32_t(int16_t(taskId)));
        onlyVehicles = True(Call(ctx, base, objective_task_has_exclusive_vehicle_filter, objectiveIndex, taskIndex));
    }

    Call(ctx, base, squad_actor_iterator_new, cursor, squadId, 0u);
    while (NextActor() != 0)
    {
        const uint32_t handle = Load32(cursor + 4), alertness = Actor(ctx, handle) + 768;
        // Some tasks begin with everybody asleep
        if (sleeps)
        {
            Store16(alertness, kAsleep);
            Call(ctx, base, actor_stand_still, handle);
        }
        else if (Load16(alertness) == kAsleep)
            Store16(alertness, kAwake);
    }
    const auto SetBit = [&](uint32_t at, uint32_t bit, bool isSet) { Store16(at, isSet ? Load16(at) | bit : Load16(at) & ~bit); };
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
        SetBit(squad + 2, kOnlyVehicles, onlyVehicles);
    SetBit(squad + 2, kSquadIsBlind, isBlind);
    // The task may say how its squads fight
    Call(ctx, base, squad_set_style, squadId, task != 0 ? uint32_t(Short(task + 174)) : kNone);

    // Who left the old task may have been its leader, so both tasks choose anew
    const auto ChooseLeader = [&](uint32_t ofObjective, uint32_t ofTask) {
        return Call(ctx, base, ai_task_choose_leader, ofObjective, ofTask, kNone, kNone);
    };
    const uint32_t objectiveBefore = Load16(squad + 100), taskBefore = Load16(squad + 102);
    if (hasTask)
    {
        if (objectiveBefore != kNoneShort && taskBefore != kNoneShort)
        {
            // The new task takes over how long the old one was held
            const uint32_t before = TaskRecord(ctx, objectiveBefore, taskBefore), now = TaskRecord(ctx, objective, taskId);
            Store32(now + 20, Load32(before + 20));
            Store32(now + 24, Load32(before + 24));
            const uint32_t bits = Load16(before + 10);
            SetBit(now + 10, kIsOver, (bits & kIsOver) != 0);
            SetBit(now + 10, kIsEmptied, (bits & kIsEmptied) != 0);
        }
        ChooseLeader(objective, taskId);
    }
    uint32_t result = Load16(squad + 100);
    if (Load16(squad + 100) != kNoneShort && Load16(squad + 102) != kNoneShort)
        result = ChooseLeader(Load16(squad + 100), Load16(squad + 102));

    // Its members count for the new task and for all tasks that contain it, up to the one that they were in before
    if (Load16(squad + 96) != kNoneShort && Load16(squad + 98) != kNoneShort)
    {
        int32_t old = -1, aroundOld = -1;
        if (Load16(squad + 96) == Load16(squad + 100) && Load16(squad + 102) != kNoneShort)
        {
            old = Short(squad + 102);
            aroundOld = Short(TaskOf(Short(squad + 96), old) + 146);
        }
        for (int32_t id = Short(squad + 98); id != -1 && id != old && id != aroundOld;)
        {
            const uint32_t record = TaskRecord(ctx, Load16(squad + 96), uint32_t(id));
            Store16(record + 30, Load16(record + 30) + uint32_t(members));
            id = Short(TaskOf(Short(squad + 96), id) + 146);
        }
        result = Call(ctx, base, ai_task_update_mood, uint32_t(Load16(squad + 96)), uint32_t(Load16(squad + 98)));
    }
    // Done: from now on this is the task before
    Store8(squad + 170, 0);
    Store16(squad + 100, Load16(squad + 96));
    Store16(squad + 102, Load16(squad + 98));
    return result;
})
