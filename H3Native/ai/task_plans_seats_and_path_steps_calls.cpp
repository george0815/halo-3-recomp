// The level's plan for the AI: how squads are given out to the tasks of an objective so that all together fit best. And characters that take
// seats in vehicles, notice an enemy through a friend, or follow the special steps of a path such as jumps and climbs.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/speech_names.h"
#include "types/variables_levels.h"
#include "types/way_links.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820AA268, squad_iterator_next);
H3_GAME_FUNCTION(820AA658, objective_task_is_open);
H3_GAME_FUNCTION(820AAB70, scenario_tree_query_new);
H3_GAME_FUNCTION(820ADCF0, character_get_general_properties);
H3_GAME_FUNCTION(820AE098, object_or_carrying_vehicle);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B33D8, actor_update_own_location);
H3_GAME_FUNCTION(820B4F70, actor_key_slot_set);
H3_GAME_FUNCTION(820B7FD8, ai_point_distance_squared_to_position);
H3_GAME_FUNCTION(820C1188, target_find_way_place);
H3_GAME_FUNCTION(820C7868, target_kind_is_allowed);
H3_GAME_FUNCTION(82327AB0, unit_find_driver_seat);
H3_GAME_FUNCTION(82327B38, unit_seat_test_flag);
H3_GAME_FUNCTION(8232E920, vehicle_list_seats);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(824FAD58, user_record_find);
H3_GAME_FUNCTION(82503138, actor_change_squad);
H3_GAME_FUNCTION(8250DBE0, objective_distribute_squads);
H3_GAME_FUNCTION(8250DDB8, task_choose_squad_to_leave);
H3_GAME_FUNCTION(8250DEC8, squad_move_up_to_task);
H3_GAME_FUNCTION(8250DF90, squad_candidate_append);
H3_GAME_FUNCTION(8250EA98, scenario_tree_mark_subtree);
H3_GAME_FUNCTION(8250EB78, objective_gather_squads);
H3_GAME_FUNCTION(8250EEF0, squad_may_take_task);
H3_GAME_FUNCTION(8250F640, task_get_distance_to_squad);
H3_GAME_FUNCTION(8250F900, task_count_nearer_members);
H3_GAME_FUNCTION(8250FA20, objective_plan_tasks);
H3_GAME_FUNCTION(82511550, squad_set_task);
H3_GAME_FUNCTION(82517540, actor_jump_to_place);
H3_GAME_FUNCTION(82519920, actor_take_seat);
H3_GAME_FUNCTION(8251AEF8, vehicle_seat_get_next_user);
H3_GAME_FUNCTION(8251E3B0, speech_event_begin);
H3_GAME_FUNCTION(8251E898, ai_dialogue_say_fitting);
H3_GAME_FUNCTION(8254BD20, vehicle_set_squad);
H3_GAME_FUNCTION(8254F8B0, actor_tell_unit_alertness);
H3_GAME_FUNCTION(825530F0, actor_learn_about_object);
H3_GAME_FUNCTION(8256A038, pathfinding_hint_reference_valid);

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    namespace speech = h3::native::speech;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kSquadSize = 176, kObjectiveSize = 20, kTaskSize = 204, kTaskRecordSize = 56;
    constexpr uint32_t kForwardVector = 0x8203AACC;  // (1, 0, 0)
    constexpr uint32_t kUpVector = 0x8203AAE4;       // (0, 0, 1)
    constexpr uint32_t kNoneShort = 0xFFFF;

    // A task of the level's plan {+0 bits, .., +140 priority, +142 first task inside of it, +144 the next beside it, +146 the one
    // around it, +162 how many may be used up, +164 bits and +166 kind of its filter, +168 how many it wants, +170 how many fit}
    uint32_t TaskOf(uint32_t objective, uint32_t task)
    {
        const uint32_t list = Load32(Load32(kScenario) + 1824) + uint32_t(int32_t(int16_t(objective))) * kObjectiveSize;
        return Load32(list + 12) + uint32_t(int32_t(int16_t(task))) * kTaskSize;
    }
    // What is known about a task while the game runs. The records of all tasks are in one list; an objective knows where its own begin
    uint32_t TaskRecord(const PPCContext& ctx, uint32_t objective, uint32_t task)
    {
        const uint32_t first = Load16(TlsElement(ctx, tls::kObjectives, objective, 10) + 2);
        return TlsSlot(ctx, tls::kTaskRecords) + uint32_t(int32_t(int16_t(first + task))) * kTaskRecordSize;
    }
    uint32_t Squad(const PPCContext& ctx, uint32_t squad) { return TlsElement(ctx, tls::kSquads, squad, kSquadSize); }

    // How many members a task has while the plan is made: 8 bytes each {+0 has now, +2 would get, +4 size of its squads, +6 is locked}
    uint32_t Tally(uint32_t tallies, uint32_t task) { return tallies + uint32_t(int32_t(int16_t(task))) * 8; }

    // A set of tasks or squads: one bit each
    bool IsInSet(uint32_t set, uint32_t which)
    {
        const int32_t index = int16_t(which);
        return (Load32(set + uint32_t(index >> 5) * 4) & 1u << (index & 31)) != 0;
    }

    // How many ticks a time in seconds is, rounded
    int32_t Ticks(const PPCContext& ctx, uint32_t secondsAt)
    {
        const double perSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
        return int32_t(ppc::Fctiwz(Single(perSecond * Real(secondsAt) + Real(kHalf))));
    }

    // The seats of a vehicle and of all that belongs to it, as the function that lists them writes them
    constexpr uint32_t kSeatEntry = 12, kMostSeats = 64;  // {+0 vehicle, +4 seat, +8 what the tag says about the seat}
    int32_t ListSeats(PPCContext& ctx, uint8_t* base, uint32_t vehicle, uint32_t seats, uint32_t countAt)
    {
        Store16(countAt, 0);
        Call(ctx, base, vehicle_list_seats, vehicle, seats, countAt, kMostSeats, 0u);
        return Short(countAt);
    }
    // Some seats are not for the AI
    bool IsForOthers(uint32_t entry) { return (Load32(Load32(entry + 8)) >> 11 & 1) != 0; }
}

// Gives the squads of an objective out to a group of its tasks that are equally important. Squads that must leave their task and
// those of less important tasks are collected first. Then the tasks are planned; a task that wouldn't get enough members is closed,
// and it is planned again without it.
//   In:  r3 objective; r4 the task that contains them, or -1; r5 the first of them; r6 how many; r7 the first task that is less important;
//        r8 how many members the tasks have (8 bytes each); r9 list of costs, r10 which of those are known (one bit each)
//   Out: r3 = 1 if a plan was found
// (name unconfirmed)
H3_REPLACE_INT(8250E038, objective_give_out_tasks, {
    constexpr uint32_t kIsLimited = 1 << 3, kIsEmptied = 1 << 6;  // a bit of a task and one of its record
    constexpr uint32_t kMustLeave = 0, kIsWilling = 1, kIsLessImportant = 2;  // why a squad is in the list
    constexpr uint32_t kCandidate = 16;  // bytes: {+0 squad, +2 its new task, +4 its old one, +8 why}
    const uint32_t objective = ctx.r3.u32, parent = ctx.r4.u32, first = ctx.r5.u32, next = ctx.r7.u32, tallies = ctx.r8.u32;
    const uint32_t costs = ctx.r9.u32, known = ctx.r10.u32, countRaw = ctx.r6.u32 & 0xFFFF;
    const int32_t count = int16_t(countRaw);
    // The original keeps its arguments in the room that the caller has for them
    Store16(ctx.r1.u32 + 30, parent);
    Store16(ctx.r1.u32 + 38, first);
    Store16(ctx.r1.u32 + 46, countRaw);
    Store32(ctx.r1.u32 + 68, costs);
    Store32(ctx.r1.u32 + 76, known);
    GuestFrame frame(ctx, base, 5680);
    const uint32_t sizeAt = frame.Address(18), closed = frame.Address(32), cursor = frame.Address(48), excluded = frame.Address(80);
    const uint32_t moved = frame.Address(112), list = frame.Address(160);
    for (uint32_t i = 0; i < 4; ++i)
    {
        Store32(closed + i * 4, 0);
        Store32(excluded + i * 4, 0);
    }
    for (uint32_t i = 0; i < 11; ++i)
        Store32(moved + i * 4, 0);
    Store16(sizeAt, 0);
    const auto Close = [&](uint32_t task, uint32_t set) { Call(ctx, base, scenario_tree_mark_subtree, objective, task, set); };
    const auto SetTask = [&](uint32_t squad, uint32_t inObjective, uint32_t task) {
        Call(ctx, base, squad_set_task, uint32_t(int32_t(int16_t(squad))), inObjective, task, 1u);
    };
    const auto MoveUp = [&](uint32_t squad) { Call(ctx, base, squad_move_up_to_task, squad, objective, parent, tallies); };
    // Goes through all squads that have a task (or one inside of it)
    const auto ForSquads = [&](uint32_t at, uint32_t task, uint32_t withInner, const auto& what) {
        Call(ctx, base, scenario_tree_query_new, at, objective, task, withInner, 1u);
        while (const uint32_t squad = Call(ctx, base, squad_iterator_next, at))
            what(uint32_t(Load16(at)), squad);
    };
    // Goes through the tasks of the group
    const auto ForTasks = [&](const auto& what) {
        uint32_t task = first;
        if (int16_t(first) == -1)
            return;
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t definition = TaskOf(objective, task);
            what(task, definition);
            task = Load16(definition + 144);
            if (task == kNoneShort)
                return;
        }
    };
    const auto AddSquads = [&](uint32_t task, uint32_t withInner, uint32_t why) {
        ForSquads(cursor, task, withInner,
            [&](uint32_t id, uint32_t) { Call(ctx, base, squad_candidate_append, id, why, tallies, list, sizeAt); });
    };
    const auto AddWilling = [&](uint32_t set) { Call(ctx, base, objective_gather_squads, objective, parent, tallies, set, list, sizeAt); };

    // Which tasks are open? Squads that don't fit any more leave them, and so do some when there are too many
    int32_t members = 0;
    ForTasks([&](uint32_t task, uint32_t definition) {
        const uint32_t tally = Tally(tallies, task);
        const bool isOpen = True(Call(ctx, base, objective_task_is_open, objective, task, tally, 1u, 0u));
        if (Load8(tally + 6) != 0)
            return;
        if (!isOpen)
        {
            Close(task, closed);
            return;
        }
        if (Short(definition + 166) > 0 && (Load16(definition + 164) & 1) != 0)
        {
            const uint32_t record = TaskRecord(ctx, objective, task);
            ForSquads(cursor, task, 1, [&](uint32_t id, uint32_t) {
                const uint32_t squad = uint32_t(int32_t(int16_t(id)));
                if (!True(Call(ctx, base, squad_may_take_task, squad, definition, tally, record, kNone, 1u, 0u)))
                    MoveUp(id);
            });
        }
        while (Short(definition + 170) > 0 && Short(tally) > Short(definition + 170))
        {
            const uint32_t squad = Call(ctx, base, task_choose_squad_to_leave, objective, task, uint32_t(Load16(tally)));
            if (int16_t(squad) == -1)
                break;
            MoveUp(squad);
        }
        members = int16_t(members + Short(tally));
    });
    // Those that are in the task around the group, and those whose task has just been closed
    AddSquads(parent, 0, kMustLeave);
    AddWilling(closed);
    // Nobody new comes to a task that is locked, or that has used up as many members as it may
    ForTasks([&](uint32_t task, uint32_t definition) {
        const uint32_t record = TaskRecord(ctx, objective, task);
        const bool isEmptied = (Load16(definition) & kIsLimited) != 0 && (Load16(record + 10) & kIsEmptied) != 0;
        const int32_t most = Short(definition + 162);
        if (Load8(Tally(tallies, task) + 6) != 0)
            Close(task, closed);
        else if (isEmptied || (most > 0 && Short(record + 30) >= most))
            Close(task, excluded);
    });
    for (uint32_t task = next; int16_t(task) != -1;)
    {
        const uint32_t definition = TaskOf(objective, task);
        AddSquads(task, 1, kIsLessImportant);
        task = Load16(definition + 144);
    }

    bool isFound = true;
    if (Short(sizeAt) > 0 || members > 0)
    {
        // How big is the biggest squad?
        int32_t biggest = 1;
        for (int32_t i = 0; i < Short(sizeAt); ++i)
            biggest = std::max(biggest, Short(Squad(ctx, Load16(list + uint32_t(i) * kCandidate)) + 172));
        const uint32_t closedNow = cursor;  // the same room is used again
        uint32_t excludedBefore[4];
        for (uint32_t i = 0; i < 4; ++i)
        {
            excludedBefore[i] = Load32(excluded + i * 4);
            Store32(closedNow + i * 4, 0);
        }
        for (;;)
        {
            const uint32_t size = Load16(sizeAt);
            for (uint32_t i = 0; i < 4; ++i)
            {
                Store32(closed + i * 4, Load32(closed + i * 4) | Load32(closedNow + i * 4));
                Store32(excluded + i * 4, excludedBefore[i] | Load32(closed + i * 4));
            }
            // Forget the last plan, and make a new one
            for (int32_t i = 0; i < int16_t(size); ++i)
                Store16(list + uint32_t(i) * kCandidate + 2, kNoneShort);
            uint32_t reset = first & 0xFFFF;
            for (int32_t i = 0; i < count; ++i)
            {
                const uint32_t definition = TaskOf(objective, reset);
                Store16(Tally(tallies, reset) + 2, 0);
                reset = Load16(definition + 144);
            }
            Store32(frame.Address(12), known);  // on the stack, for the next function
            Store32(frame.Address(4), costs);
            if (!True(Call(ctx, base, objective_plan_tasks, objective, first & 0xFFFF, countRaw, uint32_t(biggest) & 0xFFFF, list, size,
                tallies, excluded)))
            {
                isFound = false;
                break;
            }
            // Which task lacks the most members?
            uint32_t worst = kNone;
            int32_t mostMissing = 0;
            ForTasks([&](uint32_t task, uint32_t definition) {
                if (IsInSet(closed, task))
                    return;
                const uint32_t tally = Tally(tallies, task);
                const int32_t missing = int16_t(Short(definition + 168) - Short(tally + 2) - Short(tally));
                if (missing > mostMissing)
                {
                    worst = task;
                    mostMissing = missing;
                }
            });
            if (int16_t(worst) != -1)
            {
                Close(worst, closedNow);
                AddWilling(closedNow);
                continue;
            }
            // None: the plan is good
            for (int32_t i = 0; i < int16_t(size); ++i)
            {
                const uint32_t entry = list + uint32_t(i) * kCandidate, id = Load16(entry), task = Load16(entry + 2);
                const uint32_t squad = Squad(ctx, id);
                if (task == kNoneShort)
                {
                    if (Load32(entry + 8) == kIsWilling)
                        SetTask(id, Load16(squad + 96), Load16(squad + 98));
                }
                else
                {
                    // It doesn't count any more for its old task and those around that
                    for (int32_t old = Short(entry + 4); old != -1; old = Short(TaskOf(objective, uint32_t(old)) + 146))
                    {
                        const uint32_t tally = Tally(tallies, uint32_t(old));
                        Store16(tally, Load16(tally) - Load16(squad + 20));
                    }
                    if (Load32(entry + 8) == kIsLessImportant)
                    {
                        const uint32_t word = moved + uint32_t(int16_t(id) >> 5) * 4;
                        Store32(word, Load32(word) | 1u << (id & 31));
                    }
                    SetTask(id, objective, task);
                }
            }
            break;
        }
    }

    // The same for the tasks inside of each of these
    if (isFound)
    {
        ForTasks([&](uint32_t task, uint32_t) { Call(ctx, base, objective_distribute_squads, objective, task & 0xFFFF, tallies, costs,
            known); });
    }
    // Squads that still have no better task go back to what they did
    ForSquads(excluded, parent & 0xFFFF, 0, [&](uint32_t id, uint32_t squad) {
        if (!IsInSet(moved, id))
            return;
        const uint32_t before = Load16(squad + 102);
        SetTask(id, Load16(squad + 100), before);
        for (int32_t task = int16_t(before); task != -1 && task != int16_t(parent);)
        {
            const uint32_t tally = Tally(tallies, uint32_t(task));
            Store16(tally, Load16(tally) + Load16(squad + 20));
            task = Short(TaskOf(objective, uint32_t(task)) + 146);
        }
    });
    return isFound ? 1 : 0;
})

// Plans which squad gets which task. First each squad takes the task that costs it the least; if another squad fits better there, the first
// one has to look again. Then pairs of squads change their tasks if that makes both together cheaper.
//   In:  r3 the objective
//        r4 first: the first task (2 bytes)
//        r5 countRaw: how many tasks (2 bytes)
//        r6 biggest: size of the biggest squad (2 bytes)
//        r7 list: list of squads, 16 bytes each: {(2 bytes) squad, +2 (2 bytes) its new task, .., +12 (byte) it still looks}
//        r8 sizeRaw: how many (2 bytes)
//        r9 tallies: how many members the tasks have
//        r10 closed: the closed tasks, one bit each
//        on the stack costs: what each squad pays for each task; known: which of those are known already, one bit each
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8250FA20, objective_plan_tasks, {
    constexpr uint32_t kImpossible = 0x82024078;  // 100000: a squad can't take a task that costs this much
    constexpr uint32_t kCandidate = 16, kMostTasks = 100, kOnlyBiggest = 1;
    const uint32_t objective = ctx.r3.u32, first = ctx.r4.u32, biggest = ctx.r6.u32, list = ctx.r7.u32, sizeRaw = ctx.r8.u32;
    const uint32_t tallies = ctx.r9.u32, closed = ctx.r10.u32, countRaw = ctx.r5.u32;
    const uint32_t costs = Load32(ctx.r1.u32 + 84), known = Load32(ctx.r1.u32 + 92);
    const int32_t size = int16_t(sizeRaw);
    // The original keeps its arguments in the room that the caller has for them
    Store16(ctx.r1.u32 + 22, objective);
    Store16(ctx.r1.u32 + 30, first);
    Store16(ctx.r1.u32 + 38, countRaw);
    Store16(ctx.r1.u32 + 46, biggest);
    Store32(ctx.r1.u32 + 52, list);
    Store16(ctx.r1.u32 + 62, sizeRaw);
    Store32(ctx.r1.u32 + 76, closed);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    const auto Entry = [&](int32_t i) { return list + uint32_t(i) * kCandidate; };
    const auto SizeOf = [&](uint32_t entry) { return Short(Squad(ctx, Load16(entry)) + 20); };
    // Changes how many members a task would get
    const auto Add = [](uint32_t tally, int32_t members) { Store16(tally + 2, uint32_t(Short(tally + 2) + members)); };
    // What a task costs a squad, such as the way to it. This is worked out only once
    const auto Cost = [&](uint32_t entry, uint32_t task) {
        const uint32_t squad = Load16(entry), place = (squad * kMostTasks + (task & 0xFFFF)) & 0xFFFF;
        const uint32_t word = known + (place >> 5) * 4, bit = 1u << (place & 31);
        if ((Load32(word) & bit) == 0)
        {
            Call(ctx, base, task_get_distance_to_squad, objective, task, squad, biggest, tallies, costs, known);
            StoreFloat(costs + place * 4, ctx.f1.f64);
            Store32(word, Load32(word) | bit);
            return ctx.f1.f64;
        }
        return Real(costs + place * 4);
    };

    for (int32_t i = 0; i < size; ++i)
        Store8(Entry(i) + 12, 1);
    bool isChanged;
    do
    {
        isChanged = false;
        for (int32_t i = 0; i < size; ++i)
        {
            const uint32_t entry = Entry(i);
            if (Load8(entry + 12) == 0)
                continue;
            const uint32_t squad = Squad(ctx, Load16(entry));
            const auto MayTake = [&](uint32_t task, uint32_t definition, double cost) {
                // Those who are there already and suit it better stay
                Store32(frame.Address(4), known);
                ctx.f1.f64 = cost;
                const uint32_t better = Call(ctx, base, task_count_nearer_members, objective, task, biggest, ctx.r6.u32, list,
                    sizeRaw & 0xFFFF, tallies, costs);
                if (!(cost < Real(kImpossible)))
                    return false;
                const uint32_t tally = Tally(tallies, task);
                const int32_t most = Short(definition + 170), would = int16_t(better) + Short(squad + 20);
                if (most <= 0 || Short(tally) + would <= most)
                    return true;
                // Too many. But if the task wants only the biggest squad, a bigger one may replace those that are there
                if (Load16(definition + 166) != kOnlyBiggest || (Load16(definition + 164) & 1) == 0)
                    return false;
                return Short(squad + 172) > Short(tally + 4) && would <= most;
            };
            // Go through the tasks, which hang on each other in a chain, and take the cheapest
            uint32_t best = kNone, task = first;
            double lowest = Real(kLargest);
            for (int32_t left = int16_t(countRaw); int16_t(task) != -1 && left > 0; --left)
            {
                const uint32_t definition = TaskOf(objective, task);
                if (!IsInSet(closed, task))
                {
                    const double cost = Cost(entry, task);
                    if (MayTake(task, definition, cost) && (int16_t(best) == -1 || cost < lowest))
                    {
                        best = task;
                        lowest = cost;
                    }
                }
                task = Load16(definition + 144);
            }
            if (int16_t(best) != -1)
            {
                const uint32_t tally = Tally(tallies, best);
                const double cost = Cost(entry, best);
                Store16(entry + 2, best);
                Add(tally, Short(squad + 20));
                // Others that wanted it too, but would have it harder there, look again
                for (int32_t k = 0; k < size; ++k)
                {
                    const uint32_t other = Entry(k);
                    if (k == i || Short(other + 2) != int16_t(best) || !(Cost(other, best) > cost))
                        continue;
                    isChanged = true;
                    Store16(other + 2, kNoneShort);
                    Add(tally, -SizeOf(other));
                    Store8(other + 12, 1);
                }
            }
            Store8(entry + 12, 0);
        }
    } while (isChanged);

    for (int32_t i = 0; i < size; ++i)
    {
        const uint32_t one = Entry(i);
        const auto TallyOf = [&](uint32_t entry) { return Tally(tallies, Load16(entry + 2)); };
        const auto HasTask = [](uint32_t entry) { return Load16(entry + 2) != kNoneShort; };
        // Does a squad fit into the task of another one, when that leaves?
        const auto FitsInstead = [&](uint32_t comes, uint32_t leaves) {
            const uint32_t tally = TallyOf(leaves);
            const int32_t would = int16_t(SizeOf(comes) - SizeOf(leaves) + Short(tally + 2) + Short(tally));
            return would <= Short(TaskOf(objective, Load16(leaves + 2)) + 170);
        };
        int32_t best = -1;
        double mostSaved = Real(kZero);
        for (int32_t k = 0; k < size; ++k)
        {
            const uint32_t other = Entry(k);
            if (k == i || (HasTask(one) && !FitsInstead(other, one)) || (HasTask(other) && !FitsInstead(one, other)))
                continue;
            // What do both pay now, and what would they pay after the change?
            double now = Real(kZero), then = Real(kZero);
            if (HasTask(one))
                now = Cost(one, Load16(one + 2));
            if (HasTask(other))
                now = Single(Cost(other, Load16(other + 2)) + now);
            if (HasTask(one))
                then = Cost(other, Load16(one + 2));
            if (HasTask(other))
                then = Single(Cost(one, Load16(other + 2)) + then);
            if (const double saved = Single(now - then); saved > mostSaved)
            {
                best = k;
                mostSaved = saved;
            }
        }
        if (best == -1)
            continue;
        // They change their tasks
        const uint32_t other = Entry(best), taskOfOne = Load16(one + 2), taskOfOther = Load16(other + 2);
        const int32_t sizeOfOne = SizeOf(one), sizeOfOther = SizeOf(other);
        Store16(one + 2, taskOfOther);
        Store16(other + 2, taskOfOne);
        if (taskOfOne != kNoneShort)
            Add(Tally(tallies, taskOfOne), sizeOfOther - sizeOfOne);
        if (taskOfOther != kNoneShort)
            Add(Tally(tallies, taskOfOther), sizeOfOne - sizeOfOther);
    }
    return 1;
})

// Lets an actor that has seen a new enemy know as much about that one as about another it knew before: it takes over what it knows.
//   In:  r3 handle: the actor
//        r4 seenId: the one it has seen (an entry of what it knows)
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82513FC8, actor_notice_enemy, {
    constexpr uint32_t kKnowsWhere = 3, kEntry = 60, kPerson = 1;
    constexpr uint32_t kFromLevel = 1 << 0 | 1 << 1;  // +155 of an object: where it comes from. 0 and 1: the level itself brought it along
    constexpr uint32_t kTwoSeconds = 0x820242D8;
    const uint32_t handle = ctx.r3.u32, seenId = ctx.r4.u32, actor = Actor(ctx, handle);
    // It knows already where the enemies are
    if (Short(actor + 770) >= int32_t(kKnowsWhere))
        return handle;
    const auto Known = [&](uint32_t id) { return TlsElement(ctx, kProps, id, kEntry); };
    const uint32_t seen = Known(seenId);
    if ((ShiftBit(uint32_t(Byte(Data(ctx, Load32(seen + 16)) + 155))) & kFromLevel) != 0)
        return handle;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    // Which of those that it knows? Best is one that is there now, else the last that isn't endlessly far
    uint32_t oldId = kNone;
    for (uint32_t id = Load32(actor + 100); id != kNone; id = Load32(Known(id) + 36))
    {
        if (Load8(Known(id) + 2) != kPerson)
            continue;
        const bool isThere = Load8(TlsElement(ctx, kTargets, Load32(Known(id) + 12), 196) + 45) != 0;
        if (isThere || Real(Known(id) + 52) < Real(kLargest))
            oldId = id;
        if (isThere)
            break;
    }
    bool isHandled = false;
    if (oldId != kNone)
    {
        const uint32_t old = Known(oldId);
        if (True(Call(ctx, base, actor_learn_about_object, handle, Load32(old + 16), 1u, kNone, 0u, oldId, kNone, kNone)))
        {
            const uint32_t from = Call(ctx, base, prop_reference_position, seen), to = Call(ctx, base, prop_reference_position, old);
            if (from != 0 && to != 0)
            {
                Call(ctx, base, target_find_way_place, handle, seenId);
                isHandled = true;
                // Where it is, where it goes, and on which part of the ground
                Copy(to + 56, from + 56, 12);
                Copy(to + 4, from + 4, 12);
                Copy(to + 52, from + 52, 4);
                Copy(to + 72, from + 72, 4);
                Copy(to + 76, from + 76, 16);
            }
        }
    }
    // It reacts for two seconds
    const uint32_t ticks = uint32_t(int32_t(int16_t(Ticks(ctx, kTwoSeconds))));
    const uint32_t result = Call(ctx, base, actor_key_slot_set, handle, 2u, ticks, 3u);
    if (!isHandled)
    {
        Store16(actor + 770, kKnowsWhere);
        Store32(actor + 772, 0);
    }
    return result;
})

// Lets an actor do the next special step of its path: a jump, a climb or a drop that the level's makers have marked. Says to where its body
// has to point for that.
//   In:  r3 actor {+1720 bits, +1724 the path, +1898 how many steps, +1899 which one, +1900 the steps, 28 bytes each}; r4 where it wants to
//        go; r5 where to put its forward direction, or 0; r6 where to put whether it goes up or down, or 0
//   Out: r3 = 1 when it has arrived
// (name unconfirmed)
H3_REPLACE_INT(82516C40, actor_follow_path_step, {
    // Bits of the path, and kinds of steps
    constexpr uint32_t kGoes = 1 << 0, kWasBlocked = 1 << 9, kIsOnStep = 1 << 10;
    constexpr uint32_t kEnd = 0xFFFF;
    constexpr uint32_t kTakeOff = 27;             // what the body is told
    constexpr uint32_t kCanAlsoFly = 1 << 9, kCanFly = 1 << 1;  // bits of the character's tag
    constexpr uint32_t kTenth = 0x82022DBC, kTurnFor = 0x82026484, kMinusOne = 0x82032938;  // 0.1, 1.5, -1
    const uint32_t handle = ctx.r3.u32, wants = ctx.r4.u32, forwardAt = ctx.r5.u32, upAt = ctx.r6.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    const uint32_t body = frame.Address(0), up = frame.Address(16), point = frame.Address(32), bits = actor + 1720;
    uint32_t forward[3] = { Load32(actor + 940), Load32(actor + 944), Load32(actor + 948) };
    const auto SetForward = [&](uint32_t from) {
        for (uint32_t i = 0; i < 3; ++i)
            forward[i] = Load32(from + i * 4);
    };
    Copy(up, kZeroVector, 12);
    Store32(body, forward[0]);
    Store32(body + 4, forward[1]);
    Store32(bits, Load32(bits) & ~kWasBlocked);
    bool hasArrived = false;
    const auto StopGoing = [&] { Store32(bits, Load32(bits) & ~kGoes); };
    const auto IsOnPath = [&] { return Load8(actor + 1836) != 0 && Load16(actor + 1828) == 1; };

    const auto Follow = [&] {
        const int32_t index = Byte(actor + 1899);
        if ((Load32(bits) & kGoes) == 0 || index < 0 || index >= Byte(actor + 1898))
            return;
        // How far is it from the step? Its feet count
        const uint32_t unit = Load32(actor + 20);
        Copy(point, actor + 856, 12);
        if (unit != kNone)
        {
            const uint32_t data = Data(ctx, unit);
            StoreFloat(point + 8, Real(data + uint32_t(Short(data + 316)) + 48));
        }
        uint32_t step = 0, link = 0;
        double distance = Real(kLargest);
        if (IsOnPath())
        {
            step = actor + uint32_t(index) * 28 + 1900;
            if (True(Call(ctx, base, pathfinding_hint_reference_valid, step + 8)))
            {
                const uint32_t paths = Call(ctx, base, structure_bsp_get_pathfinding_data, uint32_t(Load16(step + 8)));
                link = Load32(paths + 76) + uint32_t(Short(step + 10)) * 20;
            }
            Call(ctx, base, ai_point_distance_squared_to_position, step + 12, point);
            distance = Single(std::sqrt(ctx.f1.f64));
        }
        // From here on, this is the direction that it wants
        Copy(point, wants, 12);
        Call(ctx, base, vector3d_normalize, point);
        if (ctx.f1.f64 == Real(kZero))
            Copy(point, kUpVector, 12);
        // Its body, on the level
        Call(ctx, base, object_get_orientation, unit, body, 0u);
        StoreFloat(body + 8, Real(kZero));
        Call(ctx, base, vector3d_normalize, body);
        if (ctx.f1.f64 == Real(kZero))
        {
            StoreFloat(body + 8, Real(kZero));
            Copy(body, actor + 940, 8);
            Call(ctx, base, vector3d_normalize, body);
        }
        SetForward(ctx.f1.f64 == Real(kZero) ? kForwardVector : body);

        const auto DoStep = [&](uint32_t movement) {
            const uint32_t ownUnit = Load32(actor + 20);
            if (True(Call(ctx, base, unit_has_active_stimulus, ownUnit)) || !IsOnPath())
                return;
            const auto Kind = [&] { return Load16(step); };
            bool isDone = false;
            if (Kind() == kEnd && distance < Real(kTenth))
                hasArrived = isDone = true;
            // Who walks and can fly as well takes off if there is nothing to follow any more
            if (!isDone && Load16(actor + 1724) == 3 && !True(Call(ctx, base, target_kind_is_allowed, actor + 1724)))
                if (Load8(actor + 825) == 0 && (Load32(movement) & kCanAlsoFly) != 0)
                {
                    Call(ctx, base, unit_begin_plain_task, ownUnit, kTakeOff);
                    isDone = true;
                }
            if (!isDone && Kind() == kEnd)
            {
                const uint32_t general = Call(ctx, base, character_get_general_properties, Load32(actor + 92));
                if ((Load32(movement) & kCanAlsoFly) != 0 || (general != 0 && (Load32(general) & kCanFly) != 0))
                    Call(ctx, base, unit_begin_plain_task, Load32(actor + 20), kTakeOff);
                else
                    Call(ctx, base, actor_tell_unit_alertness, handle);
                isDone = true;
            }
            if ((!isDone && Kind() == way_links::kJump) || Kind() == way_links::kWallJump)
            {
                isDone = true;
                Call(ctx, base, actor_update_own_location, handle);
                Copy(upAt, kZeroVector, 12);
                Store32(bits, (Load32(bits) & ~(kWasBlocked | kIsOnStep)) | kIsOnStep);
                if (Load16(actor + 936) == Load16(step + 4) && Load16(actor + 938) == Load16(step + 6))
                    hasArrived = true;  // it stands where the step leads to
                else
                {
                    // Two sides: does the step connect different places?
                    const bool connects = link != 0 && int16_t(Load32(link + 16)) != int32_t(Load32(link + 16)) >> 16;
                    const uint32_t direction = link != 0 ? uint32_t(int32_t(int8_t(Load32(link + 12) >> 8))) : 0;
                    const uint32_t begins = Call(ctx, base, actor_jump_to_place, handle, step + 8, link != 0 ? 1u : 0u, direction,
                        step + 12, Load32(step + 4), connects ? 0u : 1u);
                    if (True(begins))
                        Copy(upAt, kForwardVector, 12);
                    else if (connects)
                    {
                        Copy(upAt, kZeroVector, 12);
                        StopGoing();
                    }
                    else
                    {
                        // Turn to it first, for up to 1.5 seconds
                        Store8(actor + 1592, 1);
                        StoreFloat(actor + 1604, Real(kTurnFor));
                        Store8(actor + 1595, 1);
                        StoreFloat(actor + 1608, Real(kTurnFor));
                        Copy(actor + 1596, point, 8);
                        Store32(actor + 1612, kNone);
                    }
                }
            }
            if (isDone)
                StopGoing();
        };
        if ((Load32(bits) & kGoes) != 0)
            if (const uint32_t movement = Call(ctx, base, character_get_movement_properties, Load32(actor + 92)); movement != 0)
                DoStep(movement);
        if (hasArrived || (Load32(bits) & kGoes) == 0)
            return;
        // It flies or falls: straight up or down
        const double z = Real(point + 8), zero = Real(kZero);
        if (z > zero || z < zero)
        {
            StoreFloat(up, zero);
            StoreFloat(up + 4, zero);
            StoreFloat(up + 8, z > zero ? Real(kOne) : Real(kMinusOne));
        }
    };
    Follow();
    if (forwardAt != 0)
        for (uint32_t i = 0; i < 3; ++i)
            Store32(forwardAt + i * 4, forward[i]);
    if (upAt != 0)
        Copy(upAt, up, 12);
    return hasArrived ? 1 : 0;
})

// Tells the AI that a player has got into a vehicle: friends get in too, and those that have already chosen a seat wait for no more.
//   In:  r3 player; r4 vehicle; r5 the seat
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82519570, ai_player_enters_vehicle, {
    constexpr uint32_t kIsVehicle = 1;                   // a type of object
    constexpr uint32_t kSeatKinds[] = { 11, 2, 3 };             // bits of a seat: who gets in there isn't greeted
    constexpr uint32_t kHasChosen = 2, kFiveSeconds = 0x82024264;
    const uint32_t playerId = ctx.r3.u32, vehicle = ctx.r4.u32, seat = ctx.r5.u32;
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0 || Load8(ObjectEntry(ctx, vehicle) + 3) != kIsVehicle)
        return playerId;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 928);
    const uint32_t countAt = frame.Address(0), message = frame.Address(16), seats = frame.Address(96);
    // For whom it has waited doesn't matter any more
    if (const uint32_t record = Call(ctx, base, user_record_find, playerId); record != 0)
    {
        Store16(record + 10, 0);
        Store32(record + 4, kNone);
        Store16(record + 8, kNoneShort);
    }
    const uint32_t player = TlsElement(ctx, kPlayers, playerId, 880);
    bool isQuiet = false;
    for (const uint32_t kind : kSeatKinds)
        isQuiet = isQuiet || True(Call(ctx, base, unit_seat_test_flag, vehicle, seat, kind));
    if (!isQuiet)
    {
        Call(ctx, base, speech_event_begin, message, speech::kSomebodyGotIn, Load32(player + 40), vehicle, kNone, kNone, 0u);
        Call(ctx, base, ai_dialogue_say_fitting, message);
    }
    const uint32_t team = Load32(player + 312);
    const int32_t count = ListSeats(ctx, base, Call(ctx, base, object_or_carrying_vehicle, vehicle), seats, countAt);
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t entry = seats + uint32_t(i) * kSeatEntry;
        ctx.r3.u64 = Load32(entry);
        if (IsForOthers(entry))
            continue;
        const uint32_t who = Call(ctx, base, vehicle_seat_get_next_user, Load32(entry), uint32_t(Short(entry + 4)), team);
        if (who != kNone && Load16(Actor(ctx, who) + 1376) == kHasChosen)
            Store16(Actor(ctx, who) + 1384, uint32_t(Ticks(ctx, kFiveSeconds)));
    }
    return ctx.r3.u32;
})

// Lets an actor go to a seat that it has chosen, and joins it to the squad to which the vehicle belongs. Who gets the driver's seat
// takes the vehicle for its own squad, and the others who want to get in join that.
//   In:  r3 handle: the actor: {.., +36 its squad before, .., +48 its squad}
//        r4 vehicleOfSeat: the vehicle, or a part of it such as its gun
//        r5 the seat
//   Out: r3 = 1, or 0 if it can't
// (name unconfirmed)
H3_REPLACE_INT(82519920, actor_take_seat, {
    constexpr uint32_t kIsVehicle = 1, kIsDriversSeat = 2, kGuardian = 5, kTenSeconds = 0x82022850;
    const uint32_t handle = ctx.r3.u32, vehicleOfSeat = ctx.r4.u32, seat = ctx.r5.u32;
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0 || Load8(ObjectEntry(ctx, vehicleOfSeat) + 3) != kIsVehicle)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 896);
    const uint32_t countAt = frame.Address(0), seats = frame.Address(16);
    const bool drives = True(Call(ctx, base, unit_seat_test_flag, vehicleOfSeat, seat, kIsDriversSeat));
    const uint32_t vehicle = Call(ctx, base, object_or_carrying_vehicle, vehicleOfSeat), data = Data(ctx, vehicle),
        actor = Actor(ctx, handle);
    const auto OwnSquad = [&] { return Load32(actor + 48); };
    const auto SquadOfVehicle = [&] { return Load32(data + 1280); };
    const auto Team = [&] { return uint32_t(Short(actor + 32)); };
    const auto Join = [&](uint32_t who, uint32_t squad) { Call(ctx, base, actor_change_squad, who, uint32_t(int32_t(int16_t(squad)))); };
    // Who has reserved a seat?
    const auto OwnerOf = [&](uint32_t object, uint32_t which) {
        return Call(ctx, base, vehicle_seat_get_next_user, object, uint32_t(int32_t(int16_t(which))), Team());
    };
    // It remembers its first squad, to go back there later
    if (Load8(actor + 34) == 0)
    {
        if (OwnSquad() != kNone && Load32(actor + 36) == kNone)
            Store32(actor + 36, OwnSquad());
    }
    else
        Store8(actor + 34, 0);

    bool canTake = true;
    const auto ChooseSquad = [&] {
        // Is somebody there who decides to whom the vehicle belongs? The driver, one who is about to be, or a player
        bool isDecided = drives, byPlayer = false;
        if (!drives)
        {
            const uint32_t driver = OwnerOf(vehicle, Call(ctx, base, unit_find_driver_seat, vehicle));
            isDecided = driver != kNone && Short(Actor(ctx, driver) + 1376) >= 3;
        }
        if (!isDecided && Load32(data + 664) != kNone)
        {
            const uint32_t driver = Data(ctx, Load32(data + 664));
            if (Load32(driver + 380) != kNone && !True(Call(ctx, base, teams_are_enemies, Team(), Load32(driver + 376))))
                isDecided = byPlayer = true;
        }
        if (!isDecided)
            return;
        const uint32_t squad = SquadOfVehicle() == kNone ? 0 : Squad(ctx, SquadOfVehicle());
        if (squad != 0 && !True(Call(ctx, base, teams_are_enemies, uint32_t(Byte(squad + 122)), Team())))
            Join(handle, SquadOfVehicle());
        else if (drives)
        {
            // The vehicle goes to the driver's squad
            if (OwnSquad() == kNone && Load32(actor + 36) != kNone)
                Join(handle, Load32(actor + 36));
            if (OwnSquad() != kNone)
                Call(ctx, base, vehicle_set_squad, vehicle, OwnSquad());
        }
        else if (!byPlayer)
        {
            if (squad == 0)
                Join(handle, kNone);
            else
                canTake = false;  // it belongs to the enemy
        }
    };
    if (OwnSquad() != SquadOfVehicle())
    {
        if (Call(ctx, base, vehicle_get_physics_type, vehicle) != kGuardian || Load32(data + 16) != kNone)
            ChooseSquad();
    }
    if (!canTake)
        return 0;

    // It has ten seconds to get there
    Store16(actor + 1392, kNoneShort);
    Store32(actor + 1388, kNone);
    Store16(actor + 1394, kNoneShort);
    Store16(actor + 1398, uint32_t(Ticks(ctx, kTenSeconds)));
    if (!drives)
        return 1;
    // The driver's squad has the vehicle now: whoever comes with it joins that squad
    const int32_t count = ListSeats(ctx, base, vehicle, seats, countAt);
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t entry = seats + uint32_t(i) * kSeatEntry;
        if (IsForOthers(entry))
            continue;
        const uint32_t who = OwnerOf(Load32(entry), Load16(entry + 4));
        if (who != kNone && Short(Actor(ctx, who) + 1376) >= 2 && Load32(Actor(ctx, who) + 48) != OwnSquad())
            Join(who, OwnSquad());
    }
    return 1;
})

// Lets all characters that have looked for a seat in a vehicle go there at the same time.
//   In:  r3 the vehicle
//        r4 the team
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8251A388, vehicle_all_take_seats, {
    constexpr uint32_t kChooses = 1, kGoes = 3, kIsTold = 1 << 1;
    const uint32_t vehicle = ctx.r3.u32, team = ctx.r4.u32;
    GuestFrame frame(ctx, base, 864);
    const uint32_t countAt = frame.Address(0), seats = frame.Address(16);
    const int32_t count = ListSeats(ctx, base, vehicle, seats, countAt);
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t entry = seats + uint32_t(i) * kSeatEntry, object = Load32(entry), seat = Load16(entry + 4);
        // Each seat, if it may be used by such characters
        if (IsForOthers(entry))
            continue;
        const uint32_t who = Call(ctx, base, vehicle_seat_get_next_user, object, uint32_t(int32_t(int16_t(seat))), team);
        // Only somebody who has chosen it, but doesn't go there yet
        if (who == kNone || Load16(Actor(ctx, who) + 1376) != kChooses)
            continue;
        Call(ctx, base, actor_take_seat, who, object, seat);
        const uint32_t actor = Actor(ctx, who);
        Store16(actor + 1376, kGoes);
        Store16(actor + 1380, 0);
        Store16(actor + 1372, Load16(actor + 1372) & ~kIsTold);
    }
    return ctx.r3.u32;
})
