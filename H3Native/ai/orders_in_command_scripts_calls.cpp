// Functions that carry out what the scripts of actors say: go, look, shoot, sit, teleport, hit; and that choose how an actor reaches a
// goal.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/speech_names.h"
#include "types/variables_levels.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209AED0, vector3d_up_perpendicular);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820AAA70, scenario_tree_iterator_next);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820B4630, actor_get_charge_properties);
H3_GAME_FUNCTION(820B4710, actor_get_style);
H3_GAME_FUNCTION(820B71F8, cs_approach_stop);
H3_GAME_FUNCTION(820B7B98, actor_command_script_is_busy);
H3_GAME_FUNCTION(820B7FD8, ai_point_distance_squared_to_position);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820CB800, squad_get_task_state_word);
H3_GAME_FUNCTION(820CCF60, actor_wish_get_goal);
H3_GAME_FUNCTION(820D4F60, ai_reference_search_begin);
H3_GAME_FUNCTION(820D5040, squad_actors_iterator_next);
H3_GAME_FUNCTION(820E32F8, object_restart_physics);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(8211EAC8, destination_initialize);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82330508, object_set_velocity);
H3_GAME_FUNCTION(82340750, aim_with_gravity);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(824FAD58, user_record_find);
H3_GAME_FUNCTION(824FBA58, command_script_order_begin);
H3_GAME_FUNCTION(824FD380, cs_point_reference_valid);
H3_GAME_FUNCTION(825016D0, actor_get_gravity_scale);
H3_GAME_FUNCTION(82512250, slot_732_state_allocate);
H3_GAME_FUNCTION(825123B8, actor_find_nearest_player);
H3_GAME_FUNCTION(82512878, command_script_look_at);
H3_GAME_FUNCTION(82512F58, cs_aim_player);
H3_GAME_FUNCTION(82513008, cs_look_at_object);
H3_GAME_FUNCTION(82513100, cs_face_object);
H3_GAME_FUNCTION(825172F8, actor_jump_distance_get);
H3_GAME_FUNCTION(82518B28, posture_find);
H3_GAME_FUNCTION(8252A068, surface_matrix_get);
H3_GAME_FUNCTION(8254F8B0, actor_tell_unit_alertness);
H3_GAME_FUNCTION(82564E60, actor_say);
H3_GAME_FUNCTION(8256AD78, cover_find_standing_place);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace speech = h3::native::speech;
    using namespace h3::native::game::state_pieces;
    namespace actions = h3::native::actions;
    namespace motor_states = h3::native::motor_states;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list
    constexpr uint32_t kTaskRecords = 732;  // what goes on in the tasks, 56 bytes each

    // Places in the game's memory
    constexpr uint32_t kNoName = 0x820009C0;  // an empty name
    constexpr uint32_t kFullSpeed = 0x82000C88;  // full speed
    constexpr uint32_t kFullSpeedBack = 0x82000D48;  // full speed back
    constexpr uint32_t kPostures = 0x820239E0;  // sixty ways to sit or stand, 20 bytes each
    constexpr uint32_t kPostureNames = 0x820239E4;  // their names
    constexpr uint32_t kNoSpeed = 0x82026484;  // 1.5: what counts as standing
    constexpr uint32_t kForwardX = 0x8203AACC;  // the usual direction forward: its first number
    constexpr uint32_t kForwardY = 0x8203AAD0;  // its second number
    constexpr uint32_t kForwardZ = 0x8203AAD4;  // its third number
    constexpr uint32_t kUpX = 0x8203AAE4;  // the usual direction up, three numbers
    constexpr uint32_t kStraightAngle = 0x820586DC;  // 45.0: below this angle it goes straight on
    constexpr uint32_t kRightLimit = 0x82058744;  // -135.0: up to this angle it goes to the one side
    constexpr uint32_t kLeftLimit = 0x82058748;  // 135.0: up to this angle it goes to the other side
}

// Gives back the piece of the game's state in the thread's slot 368.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(82512230, slot_368_state_free, {
    const uint32_t handle = ctx.r3.u32;
    Store32(tls::kObjectives + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, Load32(handle + 4));
})

// Makes room for data in the state of the game, and puts its address into the thread's slot 732.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82512250, slot_732_state_allocate, {
    constexpr uint32_t kGameStateSetTaskRecords = 0x8250D018;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kSharedBlock, owner, name, secondName, bytes, tls::kTaskRecords, kGameStateSetTaskRecords);
})

// Makes room for data in the state of the game, without a kind.
//   In:  r3 handle: where to remember which piece it is
//        r4 size: how many bytes
//        r5 name: its name
// (name unconfirmed)
H3_REPLACE_INT(825122F0, state_allocate_unnamed_122f0, {
    const uint32_t handle = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, slot_732_state_allocate, handle, name, kNoName, size);
})

// Gives back the piece of the game's state in the thread's slot 732.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(82512308, slot_732_state_free, {
    const uint32_t handle = ctx.r3.u32;
    const uint32_t value = Load32(handle + 4);
    Store32(tls::kTaskRecords + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, value);
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(8251388C, do_nothing_388c, {
    return ctx.r3.u32;
})

// Tells whether a task or a squad has a leader.
//   In:  r3 ai: whom it is about: a task, or a squad
//   Out: r3 = 1 if so
H3_REPLACE_INT(82511D50, ai_leadership, {
    const uint32_t ai = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t scenario = Load32(kScenario);
    // The upper three bits say what the rest means: 5 a task of an objective, 1 a squad
    const uint32_t kind = ai >> 29;
    if (kind == 5)
    {
        if (int16_t(ai) < 0)
            return 0;
        if (int16_t(ai) >= int32_t(Load32(scenario + 1820)))
            return 0;
        const uint32_t taskPart = uint32_t(int32_t(ai) >> 16);
        if (int16_t(taskPart & 0x1FFF) < 0)
            return 0;
        if (int16_t(taskPart & 0x1FFF) >= int32_t(Load32(Signed16(ai) * 20 + Load32(scenario + 1824) + 8)))
            return 0;
        // (The records of all tasks lie in one row: each objective knows the number of its first one)
        return (((Load32((Signed16(uint32_t(Load16(TlsElement(ctx, tls::kObjectives, ai, 10) + 2)) + (taskPart & 0x1FFF))) * 56 + TlsSlot(ctx,
            kTaskRecords))) + 1) != 0 ? 1u : 0u);
    }
    if (kind != 1)
        return 0;
    if (int16_t(ai) < 0)
        return 0;
    if (int16_t(ai) >= int32_t(Load32(scenario + 908)))
        return 0;
    // kNone (-1) + 1 is 0: nobody
    const uint32_t leader = Call(ctx, base, squad_get_task_state_word, Signed16(ai));
    return (leader != kNone ? 1u : 0u);
})

// Tells whether a task or one of the tasks in it has a leader.
//   In:  r3 taskHandle: the task's handle
//   Out: r3 = 1 if so
H3_REPLACE_INT(82511E60, ai_leadership_all, {
    const uint32_t taskHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if ((taskHandle & 0xE0000000) != 0xA0000000 || int16_t(taskHandle) < 0)
        return 0;
    const uint32_t scenario = Load32(kScenario);
    if (int16_t(taskHandle) >= int32_t(Load32(scenario + 1820)))
        return 0;
    const uint32_t taskPart = uint32_t(int32_t(taskHandle) >> 16);
    // Which part of the group's task is meant?
    if (int16_t(taskPart & 0x1FFF) < 0)
        return 0;
    const uint32_t objectives = Load32(scenario + 1824);
    const uint32_t offset = Signed16(taskHandle) * 20;
    const uint32_t objective = offset + objectives;
    if (int16_t(taskPart & 0x1FFF) >= int32_t(Load32(objective + 8)))
        return 0;
    const uint32_t firstTask = Load16(TlsElement(ctx, tls::kObjectives, taskHandle, 10) + 2);
    // Go through the task and those below it.
    if ((Load32(Signed16(firstTask + (taskPart & 0x1FFF)) * 56 + TlsSlot(ctx, tls::kTaskRecords))) != kNone)
        return 1;
    const uint32_t tasks = Load32(objective + 12);
    Store16(frame.Address(0), Signed16(taskHandle));
    Store16(frame.Address(2), 0);
    // +142 of a task (204 bytes): the first of the tasks below it
    const uint32_t firstChild = Load16(Signed16(taskPart & 0x1FFF) * 204 + tasks + 142);
    Store16(frame.Address(6), kNone);
    Store16(frame.Address(4), firstChild);
    const uint32_t innerTask = Call(ctx, base, scenario_tree_iterator_next, frame.Address(0));
    if (innerTask == 0)
        return 0;
    uint32_t records = TlsSlot(ctx, tls::kTaskRecords);
    while (true)
    {
        if ((Load32((Signed16(firstTask + uint32_t(Load16(frame.Address(6))))) * 56 + records)) != kNone)
            return 1;
        const uint32_t nextTask = Call(ctx, base, scenario_tree_iterator_next, frame.Address(0));
        if (nextTask == 0)
            break;
    }
    return 0;
})

// Makes room in the shared memory for the table with the objectives.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82512190, objectives_share, {
    constexpr uint32_t kObjectivesConnect = 0x8250D000;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kSharedBlock, owner, name, bytes, tls::kObjectives, kObjectivesConnect);
})

// Tells whether one of the actors of a group is busy with an order of some kind from its script.
//   In:  r3 ai: whom it is about
//        r4 kind: which kind of order
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(82512328, vs_running_atom, {
    const uint32_t ai = ctx.r3.u32, kind = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    Call(ctx, base, ai_reference_search_begin, ai, frame.Address(0));
    // Go through all characters of the squad
    const uint32_t firstActor = Call(ctx, base, squad_actors_iterator_next, frame.Address(0));
    uint32_t answer = 0;
    if (firstActor != 0)
    {
        answer = firstActor;
        while (true)
        {
            const uint32_t script = Load32(answer + 2692);
            // Only actors that follow a script now
            if (script != kNone)
            {
                const uint32_t isBusy = Call(ctx, base, actor_command_script_is_busy, Load32(frame.Address(0)), script, kind);
                if (True(isBusy))
                    return 1;
            }
            // (The loop leaves with 1 or 0 in the same variable)
            const uint32_t nextActor = Call(ctx, base, squad_actors_iterator_next, frame.Address(0));
            if (nextActor == 0)
                return 0;
            answer = nextActor;
        }
    }
    return answer;
})

// An actor goes to the point of a set that is nearest to it.
//   In:  r3 actorHandle: the actor
//        r4 script: its script
//        r5 thread: which part of the script waits for it
//        r6 pointSet: the set, as the handle of one of its points
//   Out: r3 = the order
// (name unconfirmed)
H3_REPLACE_INT(82512530, cs_go_to_nearest, {
    const uint32_t actorHandle = ctx.r3.u32, script = ctx.r4.u32, thread = ctx.r5.u32, pointSet = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    if (actorHandle == kNone)
        return actorHandle;
    const uint32_t scenario = Load32(kScenario);
    if (int32_t(Load32(scenario + 1060)) <= 0)
        return actorHandle;
    // The upper half of the handle is the set (52 bytes: .., +32 how many points, +36 the points, 60 bytes each)
    const uint32_t setNumber = uint32_t(int32_t(pointSet) >> 16);
    if (int16_t(setNumber) < 0)
        return actorHandle;
    if (int16_t(setNumber) >= int32_t(Load32(Load32(scenario + 1064))))
        return actorHandle;
    const uint32_t sets = Load32(Load32(scenario + 1064) + 4);
    const uint32_t offset = Signed16(setNumber) * 52;
    const uint32_t set = sets + offset;
    const uint32_t pointCount = Load32(set + 32);
    uint32_t bestPoint = kNone;
    if (int32_t(pointCount) > 0)
    {
        const uint32_t points = Load32(set + 36);
        double bestDistance = Real(kLargest);
        uint32_t point = 0;
        uint32_t pointNumber = 0;
        // Which point is the nearest?
        do
        {
            Call(ctx, base, ai_point_distance_squared_to_position, pointNumber * 60 + points + 32, Actor(ctx, actorHandle) + 856);
            const double distance = ctx.f1.f64;
            if (distance < bestDistance)
            {
                bestPoint = point;
                bestDistance = distance;
            }
            const uint32_t next = pointNumber + 1;
            point = Signed16(next);
            pointNumber = Signed16(next);
        } while (int32_t(pointNumber) < int32_t(pointCount));
    }
    // A set without points
    if (int16_t(bestPoint) == -1)
        return ctx.r3.u32;
    if (script == kNone)
        return ctx.r3.u32;
    // Go there.
    const uint32_t order = Call(ctx, base, command_script_order_begin, script, 1u, thread);
    StoreFloat(order + 4, Real(kZero));
    Store32(order + 36, uint32_t(uint16_t(bestPoint)) | ((Signed16(setNumber) << 16) & 0xFFFF0000));
    return order;
})

// An actor follows an object.
//   In:  r3 actorHandle: the actor
//        r4 scriptHandle: its script
//        r5 thread: which part of the script waits for it
//        r6 the object
//        f1 distance: how near it goes
//        f2 maximumDistance: from where on it goes on
//        f3 followDistance: how far it follows
//   Out: r3 = the script
// (name unconfirmed)
H3_REPLACE_INT(82512650, cs_approach, {
    const double followDistance = ctx.f3.f64;
    const double maximumDistance = ctx.f2.f64;
    const double distance = ctx.f1.f64;
    const uint32_t actorHandle = ctx.r3.u32, scriptHandle = ctx.r4.u32, thread = ctx.r5.u32, object = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    if (scriptHandle == kNone)
        return actorHandle;
    Call(ctx, base, command_script_order_begin, scriptHandle, 21u, thread);
    Call(ctx, base, cs_approach_stop, scriptHandle);
    // Its record: {.., +372 it follows somebody, +376 whom, +380 three distances}. They are compared as squares, which saves a root
    const uint32_t script = TlsElement(ctx, tls::kCommandScripts, scriptHandle, 392);
    StoreFloat(script + 380, Single(distance * distance));
    StoreFloat(script + 384, Single(maximumDistance * maximumDistance));
    StoreFloat(script + 388, Single(followDistance * followDistance));
    Store32(script + 376, object);
    Store8(script + 372, 1);
    if (object == kNone)
        return scriptHandle;
    // And it looks there
    return Call(ctx, base, cs_face_object, actorHandle, scriptHandle, 1u, object);
})

// An actor goes a way in a direction.
//   In:  r3 scriptHandle: its script
//        r4 thread: which part of the script waits for it
//        f1 angle: the direction
//        f2 distance: how far
//        f3 moveAngle: how it moves its legs: 0 forward, or to a side, or back
//   Out: r3 = the order
// (name unconfirmed)
H3_REPLACE_INT(82512710, cs_move_in_direction, {
    const double moveAngle = ctx.f3.f64;
    const double distance = ctx.f2.f64;
    const double angle = ctx.f1.f64;
    const uint32_t scriptHandle = ctx.r3.u32, thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // Order 5: go in a direction
    const uint32_t order = Call(ctx, base, command_script_order_begin, scriptHandle, 5u, thread);
    // An order: {kind, +2 how it moves its legs: 0 forward, 1 and 2 to a side, 3 back, +4 how far, +8 the direction, .., +36 a point}
    StoreFloat(order + 4, distance);
    StoreFloat(order + 8, angle);
    const double straight = Real(kStraightAngle);
    Store32(order + 36, kNone);
    // Up to 45 degrees counts as forward, more than 135 as back
    if (std::fabs(moveAngle) > straight)
    {
        const double nothing = Real(kZero);
        const double sideLimit = Real(kLeftLimit);
        if (moveAngle > nothing && moveAngle < sideLimit)
            Store16(order + 2, 1);
        else if (moveAngle < nothing && moveAngle > Real(kRightLimit))
            Store16(order + 2, 2);
        else if (!(std::fabs(moveAngle) < sideLimit))
            Store16(order + 2, 3);
    }
    else
        Store16(order + 2, 0);
    return order;
})

// An actor waits.
//   In:  r3 scriptHandle: its script
//        r4 thread: which part of the script waits for it
//        f1 seconds: how long
//   Out: r3 = the order
// (name unconfirmed)
H3_REPLACE_INT(825127E8, cs_pause, {
    const double seconds = ctx.f1.f64;
    const uint32_t scriptHandle = ctx.r3.u32, thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t order = Call(ctx, base, command_script_order_begin, scriptHandle, 0u, thread);
    // Orders count in steps of the game
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    const double half = Real(kHalf);
    StoreFloat(order + 4, ToReal(ToWhole(Single(ToReal(ticksPerSecond) * seconds + half))));
    return order;
})

// An actor does something and looks at the nearest player.
//   In:  r3 actorHandle: the actor
//        r4 scriptHandle: its script
//        r5 thread: which part of the script waits for it
//        r6 action: what it does
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82512A70, cs_action_at_player, {
    const uint32_t actorHandle = ctx.r3.u32, scriptHandle = ctx.r4.u32, thread = ctx.r5.u32, action = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    uint32_t answer = actorHandle;
    if (actorHandle != kNone && scriptHandle != kNone)
    {
        // {the player, +4 the table, +8 .., +12 ..}: a search through the table
        Store32(frame.Address(28), kNone);
        Store32(frame.Address(24), kNone);
        const double largest = Real(kLargest);
        Store32(frame.Address(20), TlsSlot(ctx, kPlayers));
        // Go through all entries of the table that are in use
        const uint32_t player = Call(ctx, base, data_iterator_next, frame.Address(20));
        Store32(frame.Address(16), player);
        answer = player;
        if (player != 0)
        {
            double bestDistance = largest;
            uint32_t bestUnit = kNone;
            // Which player is the nearest?
            do
            {
                const uint32_t unit = Load32(answer + 40);
                if (unit != kNone)
                {
                    // How far is it from the actor (+856: where it is)? The square of the distance is enough to compare
                    Call(ctx, base, object_get_origin, unit, frame.Address(0));
                    const double x1 = Real(frame.Address(0));
                    const uint32_t actor = Actor(ctx, actorHandle);
                    const double x2 = Real(actor + 856);
                    const double z1 = Real(frame.Address(8));
                    const double z2 = Real(actor + 864);
                    const double y1 = Real(frame.Address(4));
                    const double y2 = Real(actor + 860);
                    const double y = Single(y1 - y2);
                    const double ySquared = y * y;
                    const double z = Single(z1 - z2);
                    const double zSquared = z * z;
                    const double x = Single(x1 - x2);
                    const double xSquared = Single(x * x);
                    const double sum = Single(zSquared + xSquared);
                    const double distance = Single(ySquared + sum);
                    if (distance < bestDistance)
                    {
                        bestUnit = unit;
                        bestDistance = distance;
                    }
                }
                const uint32_t nextPlayer = Call(ctx, base, data_iterator_next, frame.Address(20));
                Store32(frame.Address(16), nextPlayer);
                answer = nextPlayer;
            } while (answer != 0);
            // Look at that player.
            if (bestUnit != kNone)
            {
                Store32(frame.Address(16), 0);
                Store32(frame.Address(20), 0);
                Store32(frame.Address(24), 0);
                Store32(frame.Address(28), 0);
                Store32(frame.Address(32), 0);
                // What to look at: {7 = an object, +4 which one}
                Store32(frame.Address(20), bestUnit);
                Store32(frame.Address(16), 7);
                return Call(ctx, base, command_script_look_at, actorHandle, scriptHandle, thread, frame.Address(16),
                    action);
            }
        }
    }
    return answer;
})

// An actor aims at the nearest player, or no more.
//   In:  r3 actorHandle: the actor
//        r4 scriptHandle: its script
//        r5 isOn: 1 = aim
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82512F58, cs_aim_player, {
    const uint32_t actorHandle = ctx.r3.u32, scriptHandle = ctx.r4.u32, isOn = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    if (scriptHandle == kNone)
        return actorHandle;
    if (actorHandle == kNone)
        return actorHandle;
    if (True(isOn))
    {
        const uint32_t nearestPlayer = Call(ctx, base, actor_find_nearest_player, actorHandle);
        // Nobody is there: stop looking and aiming
        if (nearestPlayer == kNone)
        {
            const uint32_t script = TlsElement(ctx, tls::kCommandScripts, scriptHandle, 392);
            Store8(script + 302, 0);
            Store8(TlsElement(ctx, tls::kCommandScripts, scriptHandle, 392) + 288, 0);
            return nearestPlayer;
        }
        const uint32_t script2 = TlsElement(ctx, tls::kCommandScripts, scriptHandle, 392);
        // {.., +288 it looks, +292 at what kind (1 an object), +296 at which, +300 whole body, .., +302 it aims, +304 at what kind, +308 at which}
        Store8(script2 + 303, 0);
        Store8(script2 + 300, 0);
        Store32(script2 + 308, nearestPlayer);
        Store8(script2 + 302, 1);
        Store16(script2 + 304, 1);
        const uint32_t script3 = TlsElement(ctx, tls::kCommandScripts, scriptHandle, 392);
        Store8(script3 + 288, 1);
        Store16(script3 + 292, 1);
        Store32(script3 + 296, nearestPlayer);
        Store8(script2 + 301, 0);
        return nearestPlayer;
    }
    const uint32_t script4 = TlsElement(ctx, tls::kCommandScripts, scriptHandle, 392);
    // Not any more
    Store8(script4 + 302, 0);
    Store8(TlsElement(ctx, tls::kCommandScripts, scriptHandle, 392) + 288, 0);
    return actorHandle;
})

// An actor aims at an object, or no more.
//   In:  r4 scriptHandle: its script
//        r5 isOn: 1 = aim
//        r6 the object
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82513008, cs_look_at_object, {
    const uint32_t scriptHandle = ctx.r4.u32, isOn = ctx.r5.u32, object = ctx.r6.u32;
    if (scriptHandle == kNone)
        return ctx.r3.u32;
    const uint32_t script = TlsElement(ctx, tls::kCommandScripts, scriptHandle, 392);
    // +302: it aims, +304 at what kind of thing (1 an object), +308 at which
    Store8(script + 302, isOn);
    if (True(isOn))
    {
        Store16(script + 304, 1);
        Store32(script + 308, object);
        Store8(script + 288, 0);
        Store8(script + 303, 0);
        Store8(script + 300, 0);
        Store8(script + 301, 0);
    }
    const uint32_t script2 = TlsElement(ctx, tls::kCommandScripts, scriptHandle, 392);
    // +288: it looks, +292 at what kind of thing, +296 at which
    Store8(script2 + 288, isOn);
    if (!True(isOn))
        return 1;
    Store16(script2 + 292, 1);
    Store32(script2 + 296, object);
    return 1;
})

// An actor turns to an object, or no more.
//   In:  r3 actorHandle: the actor
//        r4 scriptHandle: its script
//        r5 isOn: 1 = turn to it
//        r6 the object
//   Out: r3 = nothing of use
H3_REPLACE_INT(82513100, cs_face_object, {
    const uint32_t actorHandle = ctx.r3.u32, scriptHandle = ctx.r4.u32, isOn = ctx.r5.u32, object = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    if (scriptHandle == kNone)
        return actorHandle;
    // Its eyes and its weapon first
    const uint32_t result = Call(ctx, base, cs_look_at_object, actorHandle, scriptHandle, isOn, object);
    // Then its whole body, too
    if (True(isOn))
    {
        const uint32_t script = TlsElement(ctx, tls::kCommandScripts, scriptHandle, 392);
        Store8(script + 300, 1);
        Store8(script + 301, 1);
        Store8(script + 303, 1);
        return result;
    }
    const uint32_t script2 = TlsElement(ctx, tls::kCommandScripts, scriptHandle, 392);
    Store8(script2 + 303, 0);
    return result;
})

// An actor turns to the nearest player, or no more.
//   In:  r3 actorHandle: the actor
//        r4 scriptHandle: its script
//        r5 isOn: 1 = turn
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82513170, cs_face_player, {
    const uint32_t actorHandle = ctx.r3.u32, scriptHandle = ctx.r4.u32, isOn = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    if (scriptHandle == kNone)
        return actorHandle;
    // Its eyes and its weapon first
    const uint32_t result = Call(ctx, base, cs_aim_player, actorHandle, scriptHandle, isOn);
    // Then its whole body, too
    if (True(isOn))
    {
        const uint32_t script = TlsElement(ctx, tls::kCommandScripts, scriptHandle, 392);
        Store8(script + 300, 1);
        Store8(script + 301, 1);
        Store8(script + 303, 1);
        return result;
    }
    const uint32_t script2 = TlsElement(ctx, tls::kCommandScripts, scriptHandle, 392);
    Store8(script2 + 303, 0);
    return result;
})

// An actor shoots at an object, or no more.
//   In:  r3 actorHandle: the actor
//        r4 scriptHandle: its script
//        r5 isOn: 1 = shoot
//        r6 object: at what, or -1
// (name unconfirmed)
H3_REPLACE_INT(825131F0, cs_shoot_object, {
    const uint32_t actorHandle = ctx.r3.u32, scriptHandle = ctx.r4.u32, isOn = ctx.r5.u32, object = ctx.r6.u32;
    if (scriptHandle == kNone)
        return ctx.r3.u32;
    const uint32_t script = TlsElement(ctx, tls::kCommandScripts, scriptHandle, 392);
    Store8(script + 276, isOn);
    if (!True(isOn))
        return ctx.r3.u32;
    if (object == kNone)
        return ctx.r3.u32;
    // To hit something it must aim there: 1 = at an object
    Store8(script + 302, 1);
    Store16(script + 304, 1);
    Store32(script + 308, object);
    Store8(script + 288, 0);
    // It must be alert for that: at least 3
    if (Short(Actor(ctx, actorHandle) + 770) >= 3)
        return ctx.r3.u32;
    Store16(TlsElement(ctx, tls::kCommandScripts, scriptHandle, 392) + 338, 3);
    return ctx.r3.u32;
})

// An actor shoots at a point, or no more.
//   In:  r3 actorHandle: the actor
//        r4 scriptHandle: its script
//        r5 isOn: 1 = shoot
//        r6 point: at which point, or -1
// (name unconfirmed)
H3_REPLACE_INT(82513290, cs_shoot_point, {
    const uint32_t actorHandle = ctx.r3.u32, scriptHandle = ctx.r4.u32, isOn = ctx.r5.u32, point = ctx.r6.u32;
    if (scriptHandle == kNone)
        return ctx.r3.u32;
    const uint32_t script = TlsElement(ctx, tls::kCommandScripts, scriptHandle, 392);
    Store8(script + 276, isOn);
    if (!True(isOn))
        return ctx.r3.u32;
    if (point == kNone)
        return ctx.r3.u32;
    // To hit something it must aim there: 2 = at a point
    Store8(script + 302, 1);
    Store32(script + 308, point);
    Store16(script + 304, 2);
    Store8(script + 288, 0);
    // It must be alert for that: at least 3
    if (Short(Actor(ctx, actorHandle) + 770) >= 3)
        return ctx.r3.u32;
    Store16(TlsElement(ctx, tls::kCommandScripts, scriptHandle, 392) + 338, 3);
    return ctx.r3.u32;
})

// Gives the vehicle of an actor a speed at once.
//   In:  r3 actorHandle: the actor
//        r4 scriptHandle: its script
//        f1 speed: how fast
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82513330, cs_vehicle_speed_instantaneous, {
    const double speed = ctx.f1.f64;
    const uint32_t actorHandle = ctx.r3.u32, scriptHandle = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    if (actorHandle == kNone)
        return actorHandle;
    if (scriptHandle == kNone)
        return actorHandle;
    const uint32_t actor = Actor(ctx, actorHandle);
    // Only the one who drives can do that
    if (Load8(actor + 899) == 0)
        return actorHandle;
    const double nothing = Real(kZero);
    ctx.f2.f64 = nothing;
    ctx.f3.f64 = nothing;
    // The speed counts at once.
    const uint32_t result = Call(ctx, base, object_set_velocity, Load32(actor + 904));
    const double standing = Real(kNoSpeed);
    const uint32_t script = TlsElement(ctx, tls::kCommandScripts, scriptHandle, 392);
    // And it is kept: {.., +312 a speed is wished, +316 which one}
    StoreFloat(script + 316, speed);
    Store8(script + 312, 1);
    double throttle = nothing;
    // Set the throttle to match, so that the vehicle doesn't slow down at once. Two kinds of steering (3 and 5) have their own
    if (!(std::fabs(speed) < standing))
    {
        if (speed > nothing)
        {
            const double fullSpeed = std::bit_cast<double>(Load64(kFullSpeed));
            const uint32_t vehicleKind = SignedShort(actor + 908);
            if (vehicleKind != 3)
            {
                if (vehicleKind != 5)
                    return result;
                StoreFloat(actor + 2172, Single(fullSpeed));
                return result;
            }
            StoreFloat(actor + 2144, Single(fullSpeed));
            return result;
        }
        throttle = Single(std::bit_cast<double>(Load64(kFullSpeedBack)));
    }
    const uint32_t vehicleKind2 = SignedShort(actor + 908);
    if (vehicleKind2 != 3)
    {
        if (vehicleKind2 != 5)
            return result;
        StoreFloat(actor + 2172, throttle);
        return result;
    }
    StoreFloat(actor + 2144, throttle);
    return result;
})

// An actor sits or stands in a special way.
//   In:  r3 actorHandle: the actor
//        r4 scriptHandle: its script
//        r5 posture: the name of the way
//        r6 isAtOnce: 1 if it doesn't move there first
//   Out: r3 = 1 if it does
// (name unconfirmed)
H3_REPLACE_INT(82513430, cs_posture_set, {
    const uint32_t actorHandle = ctx.r3.u32, scriptHandle = ctx.r4.u32, posture = ctx.r5.u32, isAtOnce = ctx.r6.u32;
    GuestFrame frame(ctx, base, 96);
    if (scriptHandle == kNone)
        return actorHandle;
    if (actorHandle == kNone)
        return actorHandle;
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load32(actor + 20) == kNone)
        return actorHandle;
    // Is there a posture with this name?
    const uint32_t postureEntry = Call(ctx, base, posture_find, posture);
    if (postureEntry == 0)
        return 0;
    SetToZero(frame.Address(0), 52);
    // Ask the body for it: {which action, .., +32 the posture, +36 at once, +37 a mark of the posture}
    Store8(frame.Address(28), 0);
    Store32(frame.Address(32), posture);
    Store8(frame.Address(36), isAtOnce);
    Store32(frame.Address(0), actions::kPosture);
    Store8(frame.Address(37), Load8(postureEntry + 14));
    const uint32_t isDone = Call(ctx, base, object_submit_action, Load32(actor + 20), frame.Address(0));
    if (!True(isDone))
        return isDone;
    // +278: the script has put it into a posture
    Store8(TlsElement(ctx, tls::kCommandScripts, scriptHandle, 392) + 278, 1);
    return isDone;
})

// An actor doesn't sit or stand in a special way any more.
//   In:  r3 actorHandle: the actor
//        r4 scriptHandle: its script
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82513508, cs_posture_exit, {
    const uint32_t actorHandle = ctx.r3.u32, scriptHandle = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (scriptHandle == kNone)
        return actorHandle;
    if (actorHandle == kNone)
        return actorHandle;
    const uint32_t unit = Load32(Actor(ctx, actorHandle) + 20);
    if (unit == kNone)
        return actorHandle;
    const uint32_t data = Data(ctx, unit);
    // Its body does something else already
    if ((Load32(SignedShort(data + 358) + data)) != motor_states::kExternal)
        return actorHandle;
    const uint32_t result = Call(ctx, base, actor_tell_unit_alertness, actorHandle);
    // +278: the script has put it into a posture
    Store8(TlsElement(ctx, tls::kCommandScripts, scriptHandle, 392) + 278, 0);
    return result;
})

// Puts an actor to a point, with all that they sit in, so that they look at another point.
//   In:  r3 the actor
//        r5 the point where they go: the upper half is its set, the lower half its number in that
//        r6 the point where they look
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(825135B8, cs_teleport, {
    constexpr uint32_t kPointSets = 1064, kSetSize = 52, kPoints = 36, kPointSize = 60, kPlace = 32;  // in the tag of the level
    constexpr uint32_t kUnit = 20, kWalksOnWalls = 825;                                            // in the actor's data
    const uint32_t actorHandle = ctx.r3.u32, point = ctx.r5.u32, lookPoint = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    if (actorHandle == kNone)
        return actorHandle;
    if (const uint32_t isValid = Call(ctx, base, cs_point_reference_valid, point); !True(isValid))
        return isValid;
    const uint32_t isValid = Call(ctx, base, cs_point_reference_valid, lookPoint), actor = Actor(ctx, actorHandle);
    if (!True(isValid) || Load32(actor + kUnit) == kNone)
        return isValid;
    const uint32_t unit = Load32(actor + kUnit);

    // Both points as places in the world, and the direction from one to the other
    const uint32_t forward = frame.Address(0), lookAt = frame.Address(16), place = frame.Address(32);
    const uint32_t sets = Load32(Load32(Load32(kScenario) + kPointSets) + 4);
    const auto PlaceOf = [&](uint32_t which) { return Load32(sets + (which >> 16) * kSetSize + kPoints) + (which & 0xFFFF) * kPointSize + kPlace; };
    Call(ctx, base, ai_point_get_world_position, PlaceOf(point), place);
    Call(ctx, base, ai_point_get_world_position, PlaceOf(lookPoint), lookAt);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(forward + i, Single(Real(lookAt + i) - Real(place + i)));
    // Both functions leave the length in f1. It is 0 if the two points are at the same place, or one above the other
    const auto MakeFlat = [&] {
        StoreFloat(forward + 8, Real(kZero));
        Call(ctx, base, vector2d_normalize, forward);
        return ctx.f1.f64 != Real(kZero);
    };
    const uint32_t up = lookAt;  // the same room on the stack
    if (Load8(actor + kWalksOnWalls) != 0)
    {
        // They can stand in any direction. Without a direction they keep that of their body
        Call(ctx, base, vector3d_normalize, forward);
        if (ctx.f1.f64 == Real(kZero))
            Call(ctx, base, object_get_orientation, unit, forward, 0u);
        Call(ctx, base, vector3d_up_perpendicular, forward, up);
    }
    else
    {
        // All others stand upright: their direction has no height. Without a direction they keep that of their body, or take any
        if (!MakeFlat())
        {
            Call(ctx, base, object_get_orientation, unit, forward, 0u);
            if (!MakeFlat())
                Copy(forward, kForwardX, 12);
        }
        Copy(up, kUpX, 12);
    }

    // All that they sit in goes with them
    uint32_t outermost = kNone;
    for (uint32_t object = Load32(actor + kUnit); object != kNone; object = Load32(Data(ctx, object) + 16))
        outermost = object;
    Call(ctx, base, object_move_and_tell, outermost, place, forward, up, 0u, 0u);
    Call(ctx, base, object_restart_physics, outermost);
    // Forget where they were going
    const uint32_t actorNow = Actor(ctx, actorHandle), goal = actorNow + 1724;
    Store8(actorNow + 1836, 0);
    Store32(actorNow + 1892, kNone);
    Store16(actorNow + 1896, 0);
    Store16(actorNow + 2012, 0);
    Store16(actorNow + 2014, 0);
    Store16(actorNow + 1828, 0);
    Call(ctx, base, destination_initialize, goal);
    return goal;
})

// An actor ends the animation that a script gave it.
//   In:  r3 actorHandle: the actor
//        r4 scriptHandle: its script
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82513820, cs_stop_custom_animation, {
    const uint32_t actorHandle = ctx.r3.u32, scriptHandle = ctx.r4.u32;
    if (scriptHandle == kNone)
        return actorHandle;
    if (actorHandle == kNone)
        return actorHandle;
    const uint32_t unit = Load32(Actor(ctx, actorHandle) + 20);
    if (unit == kNone)
        return unit;
    const uint32_t data = Data(ctx, unit);
    // Is it playing one at all?
    if ((Load32(SignedShort(data + 358) + data)) != motor_states::kCustomAnimation)
        return unit;
    // The animation isn't cut off, but ends as it should
    return Call(ctx, base, unit_begin_plain_task, unit, actions::kStopCustomAnimation);
})

// An actor hits in a direction.
//   In:  r3 actorHandle: the actor
//        r4 scriptHandle: its script
//        r5 thread: which part of the script waits for it
//        r6 direction: which direction: 0 to 5
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82513890, cs_melee_direction, {
    const uint32_t actorHandle = ctx.r3.u32, scriptHandle = ctx.r4.u32, thread = ctx.r5.u32, direction = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    if (scriptHandle == kNone)
        return scriptHandle;
    if (actorHandle == kNone)
        return scriptHandle;
    // There are six directions
    if (direction > 5)
        return scriptHandle;
    const uint32_t order = Call(ctx, base, command_script_order_begin, scriptHandle, 25u, thread);
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load32(actor + 20) == kNone)
        return order;
    // Ask the body for it: {which action, +4 the direction}. (The original clears it twice)
    SetToZero(frame.Address(0), 52);
    SetToZero(frame.Address(0), 52);
    Store16(frame.Address(4), direction);
    Store32(frame.Address(0), actions::kMeleeAi);
    return Call(ctx, base, object_submit_action, Load32(actor + 20), frame.Address(0));
})

// An actor hits as a player would.
//   In:  r3 actorHandle: the actor
//        r5 hit: which hit: 1 to 3
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82513968, cs_player_melee, {
    const uint32_t actorHandle = ctx.r3.u32, hit = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    if (actorHandle == kNone)
        return actorHandle;
    // There are three hits
    if ((hit - 1) > 2)
        return actorHandle;
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load32(actor + 20) == kNone)
        return actorHandle;
    // Ask the body for it: {which action, +4 which hit, .., +12 whom, here nobody}. (The original clears it twice)
    SetToZero(frame.Address(0), 52);
    SetToZero(frame.Address(0), 52);
    Store32(frame.Address(0), actions::kMeleePlayer);
    const uint32_t hitNumber = int32_t(hit) >= 3 ? 3 : hit;
    Store16(frame.Address(4), hitNumber);
    Store32(frame.Address(12), kNone);
    return Call(ctx, base, object_submit_action, Load32(actor + 20), frame.Address(0));
})

// An actor smashes to one side.
//   In:  r3 actorHandle: the actor
//        r4 scriptHandle: its script
//        r5 thread: which part of the script waits for it
//        r6 direction: which direction: 0 to 2
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82513A30, cs_smash_direction, {
    const uint32_t actorHandle = ctx.r3.u32, scriptHandle = ctx.r4.u32, thread = ctx.r5.u32, direction = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    if (scriptHandle == kNone)
        return actorHandle;
    if (actorHandle == kNone)
        return actorHandle;
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load32(actor + 20) == kNone)
        return actorHandle;
    // Begin the order.
    Call(ctx, base, command_script_order_begin, scriptHandle, 26u, thread);
    // Ask the body for it: {which action, +4 the side, +6 .., +8 whom, here nobody}. (The original clears it twice)
    SetToZero(frame.Address(0), 52);
    SetToZero(frame.Address(0), 52);
    Store32(frame.Address(0), actions::kSmash);
    if (int32_t(direction) > 0)
    {
        // From which side the blow comes.
        if (int32_t(direction) >= 2)
        {
            Store16(frame.Address(4), 2);
            Store32(frame.Address(8), kNone);
            Store16(frame.Address(6), 1);
            return Call(ctx, base, object_submit_action, Load32(actor + 20), frame.Address(0));
        }
        Store16(frame.Address(4), direction);
        Store32(frame.Address(8), kNone);
        Store16(frame.Address(6), 1);
        return Call(ctx, base, object_submit_action, Load32(actor + 20), frame.Address(0));
    }
    Store16(frame.Address(4), 0);
    Store32(frame.Address(8), kNone);
    Store16(frame.Address(6), 1);
    return Call(ctx, base, object_submit_action, Load32(actor + 20), frame.Address(0));
})

// An actor makes room for a player: it says something, gets out, and remembers which seat it was.
//   In:  r3 actorHandle: the actor
//        r4 the player
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82515070, actor_leave_seat_for_player, {
    const uint32_t actorHandle = ctx.r3.u32, player = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t answer = actorHandle;
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load32(actor + 904) != kNone)
    {
        const uint32_t unit = Load32(actor + 20);
        const uint32_t data = Data(ctx, unit);
        const uint32_t seat = SignedShort(data + 582);
        const uint32_t vehicle = Load32(data + 16);
        constexpr uint32_t kNoLine = 64;
        uint32_t line = 0;
        // "How come you get to drive?" if it drives (+899), "I was having fun!" if it shoots (+901). For all others there is no line
        if (Load8(actor + 899) == 0)
            line = Load8(actor + 901) == 0 ? kNoLine : speech::kGivesUpGunnersSeat;
        else
            line = speech::kGivesUpDriversSeat;
        // Say something to the player who wants the seat.
        Call(ctx, base, actor_say, actorHandle, line, Load32(TlsElement(ctx, kPlayers, player, 880) + 40));
        const uint32_t isLeaving = Call(ctx, base, unit_begin_plain_task, Load32(actor + 20), actions::kVehicleExit);
        answer = isLeaving;
        if (True(isLeaving))
        {
            const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
            // It doesn't get in again for 15 seconds
            Store16(actor + 1396, (ticksPerSecond << 4) - ticksPerSecond);
            // Remember that this player was let in.
            if (player != kNone)
            {
                const uint32_t playerState = Call(ctx, base, user_record_find, player);
                if (playerState == 0)
                    return 0;
                Store32(playerState + 4, vehicle);
                Store16(playerState + 8, seat);
                Store16(playerState + 10, SignedShort(TlsSlot(ctx, kGameTime) + 4) * 5);
                return playerState;
            }
        }
    }
    return answer;
})

// Writes into what an actor wants that it goes to a place behind cover.
//   In:  r3 wish: what the actor wants: {+0 kind, +2 bits, .., +56 how it goes there, .., +64, +68 the place, +84 where to look}
//        r4 actorHandle: the actor
//        r5 the place, 16 bytes
//        r6 lookAt: where to look
//        r7 firstStance: which way to stand
//        r8 secondStance: which other way
//   Out: r3 = 1 if it can go there
// (name unconfirmed)
H3_REPLACE_INT(82515290, actor_wish_go_to_cover, {
    const uint32_t wish = ctx.r3.u32, actorHandle = ctx.r4.u32, place = ctx.r5.u32, lookAt = ctx.r6.u32, firstStance = ctx.r7.u32;
    const uint32_t secondStance = ctx.r8.u32;
    GuestFrame frame(ctx, base, 176);
    if (Load16(wish) == 0)
        return 0;
    // (0: it doesn't know yet how to go)
    Store32(wish + 56, 0);
    // The place that the actor wants.
    const uint32_t goal = Call(ctx, base, actor_wish_get_goal, wish, actorHandle, frame.Address(64), 0u);
    if (!True(goal) || SignedShort(place + 12) != SignedShort(frame.Address(76)))
        return 0;
    const uint32_t surface = Load32(frame.Address(92));
    Store32(frame.Address(4), frame.Address(16));
    const uint32_t standingPlace = Call(ctx, base, cover_find_standing_place, actorHandle, frame.Address(64), surface, place,
        lookAt, firstStance, secondStance, frame.Address(32));
    // The actor can stand there.
    if (!True(standingPlace))
        return 0;
    Store32(frame.Address(32), 0);
    Store32(frame.Address(36), 0);
    Store32(frame.Address(40), 0);
    Store32(frame.Address(44), 0);
    Store32(frame.Address(48), 0);
    const uint32_t lookX = Load32(lookAt);
    Store32(frame.Address(32), 5);
    Store32(frame.Address(36), lookX);
    Store32(frame.Address(40), Load32(lookAt + 4));
    const uint32_t lookZ = Load32(lookAt + 8);
    // 2: to a place behind cover. Then the place, how to stand there, and where to look (5 = a place)
    Store32(wish + 56, 2);
    Store8(wish + 60, 1);
    const uint32_t placeX = Load32(place);
    Store32(frame.Address(44), lookZ);
    Store32(wish + 68, placeX);
    Store32(wish + 72, Load32(place + 4));
    Store32(wish + 76, Load32(place + 8));
    Store32(wish + 80, Load32(place + 12));
    Copy(wish + 84, frame.Address(32), 20);
    Store16(wish + 64, firstStance);
    Store8(wish + 66, secondStance);
    // Bit 3: it is worked out
    Store16(wish + 2, uint32_t(Load16(wish + 2)) | 8);
    return 1;
})

// Writes into what an actor wants that it goes to a place and stands there in a certain way.
//   In:  r3 wish: what the actor wants: {+0 kind, +2 bits, .., +56 how it goes there, .., +64, +68 the place, +84 where to look}
//        r4 actorHandle: the actor, or -1
//        r5 the place, 16 bytes
//        r6 lookAt: where to look
//        r7 stance: the way to stand
//   Out: r3 = 1 if it can go there
// (name unconfirmed)
H3_REPLACE_INT(825153E8, actor_wish_go_to_place, {
    const uint32_t wish = ctx.r3.u32, actorHandle = ctx.r4.u32, place = ctx.r5.u32, lookAt = ctx.r6.u32, stance = ctx.r7.u32;
    GuestFrame frame(ctx, base, 144);
    if (Load16(wish) == 0)
        return 0;
    // (0: it doesn't know yet how to go)
    Store32(wish + 56, 0);
    const uint32_t goal = Call(ctx, base, actor_wish_get_goal, wish, actorHandle, frame.Address(0), 0u);
    // The place that the actor wants.
    if (!True(goal) || SignedShort(place + 12) != SignedShort(frame.Address(12)))
        return 0;
    uint32_t isPossible = 0;
    // The surface below it.
    if (actorHandle == kNone)
        isPossible = 1;
    else
    {
        const uint32_t canStand = Call(ctx, base, surface_matrix_get, Load32(Actor(ctx, actorHandle) + 20), stance, 84u, place,
            lookAt, frame.Address(0));
        isPossible = True(canStand) ? 1u : 0u;
    }
    if (!True(isPossible))
        return 0;
    Store32(frame.Address(0), 0);
    Store32(frame.Address(4), 0);
    Store32(frame.Address(8), 0);
    Store32(frame.Address(12), 0);
    Store32(frame.Address(16), 0);
    const uint32_t lookX = Load32(lookAt);
    Store32(frame.Address(0), 5);
    Store32(frame.Address(4), lookX);
    Store32(frame.Address(8), Load32(lookAt + 4));
    const uint32_t lookZ = Load32(lookAt + 8);
    // 1: to a place, and stand there in this way. Then where to look (5 = a place)
    Store32(wish + 56, 1);
    Store8(wish + 60, 1);
    Store32(frame.Address(12), lookZ);
    Store32(wish + 68, Load32(place));
    Store32(wish + 72, Load32(place + 4));
    Store32(wish + 76, Load32(place + 8));
    Store32(wish + 80, Load32(place + 12));
    Copy(wish + 84, frame.Address(0), 20);
    Store32(wish + 64, stance);
    Store16(wish + 2, uint32_t(Load16(wish + 2)) | 8);
    return 1;
})

// Writes into what an actor wants that it goes straight to its goal.
//   In:  r3 wish: what the actor wants: {+0 kind, +2 bits, .., +56 how it goes there, .., +68 the place}
//        r4 actorHandle: the actor
//   Out: r3 = 1 if there is a goal
// (name unconfirmed)
H3_REPLACE_INT(82515560, actor_wish_go_to_goal, {
    const uint32_t wish = ctx.r3.u32, actorHandle = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    if (Load16(wish) == 0)
        return 0;
    // (0: it doesn't know yet how to go)
    Store32(wish + 56, 0);
    const uint32_t goal = Call(ctx, base, actor_wish_get_goal, wish, actorHandle, frame.Address(0), 0u);
    if (!True(goal))
        return 0;
    const uint32_t placeX = Load32(frame.Address(0));
    // 4: straight to the goal; kNone at +84: it doesn't matter where it looks
    Store32(wish + 56, 4);
    const uint32_t placeY = Load32(frame.Address(4));
    const uint32_t placeZ = Load32(frame.Address(8));
    const uint32_t placePart = Load32(frame.Address(12));
    Store8(wish + 60, 1);
    Store32(wish + 68, placeX);
    Store32(wish + 72, placeY);
    Store32(wish + 76, placeZ);
    Store32(wish + 80, placePart);
    Store32(wish + 84, kNone);
    Store32(wish + 88, Load32(kForwardX));
    Store32(wish + 92, Load32(kForwardY));
    const uint32_t forwardZ = Load32(kForwardZ);
    Store16(wish + 100, kNone);
    Store16(wish + 102, kNone);
    Store32(wish + 96, forwardZ);
    // Bit 3: it is worked out
    Store16(wish + 2, uint32_t(Load16(wish + 2)) | 8);
    return 1;
})

// Tells whether an actor can jump from one place to another.
//   In:  r3 actorHandle: the actor
//        r4 from: from where
//        r5 to: where to
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(82517438, actor_can_jump_to, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actorHandle = ctx.r3.u32, from = ctx.r4.u32, to = ctx.r5.u32;
    GuestFrame frame(ctx, base, 96);
    Call(ctx, base, actor_jump_distance_get, actorHandle, frame.Address(48));
    const double speed = ctx.f1.f64;
    // It can jump as far as it wants
    if (Load8(frame.Address(48)) != 0)
        return 1;
    const uint32_t gravityScale = Call(ctx, base, actor_get_gravity_scale, actorHandle);
    const double gravity = ctx.f1.f64;
    Store32(frame.Address(4), frame.Address(56));
    Store32(frame.Address(12), 0);
    Store32(frame.Address(20), 0);
    Store32(frame.Address(28), 0);
    Store32(frame.Address(36), 0);
    Store32(frame.Address(44), 0);
    // Is there a way through the air from there to there, with this speed?
    ctx.f1.f64 = speed;
    ctx.f2.f64 = gravity;
    return Call(ctx, base, aim_with_gravity, gravityScale, 0u, from, to, 0u, 0u, 0u, 0u);
})

// Looks for a way to sit or stand by its name.
//   In:  r3 the name
//   Out: r3 = its description, 20 bytes, or 0
// (name unconfirmed)
H3_REPLACE_INT(82518B28, posture_find, {
    const uint32_t name = ctx.r3.u32;
    uint32_t found = 0;
    for (uint32_t index = 0; index < 60; ++index)
    {
        if (Load32(kPostureNames + index * 20) == name)
            found = index;
    }
    // (The first entry is the one for "no posture")
    if (found == 0)
        return 0;
    return found * 20 + kPostures;
})

// Gives the points between which an actor patrols: from its starting place, or from its fire team (a part of the squad).
//   In:  r3 actorHandle: the actor
//        r4 patrolModeAt: 0, or where to put how it goes from one to the next (the "patrol mode")
//   Out: r3 = {how many, the points, 56 bytes each}, or 0
// (name unconfirmed)
H3_REPLACE_INT(82518DD8, actor_get_patrol_points, {
    const uint32_t actorHandle = ctx.r3.u32, patrolModeAt = ctx.r4.u32;
    if (patrolModeAt != 0)
        Store16(patrolModeAt, kNone);
    const uint32_t actor = Actor(ctx, actorHandle);
    // {.., +1352 how many points, .., +1356 .., +1358 they come from its starting place}
    // It doesn't patrol at all
    if (Short(actor + 1352) <= 0)
        return 0;
    if (Load16(actor + 1356) == 0xFFFF)
        return 0;
    const uint32_t squad = Load32(actor + 48);
    if (squad == kNone)
        return 0;
    // Its squad (64 bytes: .., +48 the fire teams, 96 bytes each: .., +84 the starting places, 136 bytes each)
    const uint32_t teamNumber = SignedShort(actor + 56);
    const uint32_t squads = Load32(Load32(kScenario) + 912);
    if (int32_t(teamNumber) < 0)
        return 0;
    const uint32_t offset = squad << 6;
    const uint32_t squadEntry = (offset & 0x3FFFC0) + squads;
    if (int32_t(teamNumber) >= int32_t(Load32(squadEntry + 48)))
        return 0;
    const uint32_t teams = Load32(squadEntry + 52);
    // +122 of a starting place: the patrol mode, +124: the points
    if (Load8(actor + 1358) != 0)
    {
        const uint32_t placeNumber = SignedShort(actor + 58);
        if (int32_t(placeNumber) < 0)
            return 0;
        const uint32_t offset2 = teamNumber * 96;
        const uint32_t team = offset2 + teams;
        if (int32_t(placeNumber) >= int32_t(Load32(team + 84)))
            return 0;
        const uint32_t places = Load32(team + 88);
        const uint32_t place = placeNumber * 136 + places;
        if (patrolModeAt != 0)
            Store16(patrolModeAt, Load16(place + 122));
        return place + 124;
    }
    // +68 of a fire team: the patrol mode, +72: the points
    const uint32_t team = teamNumber * 96 + teams;
    if (patrolModeAt != 0)
        Store16(patrolModeAt, Load16(team + 68));
    return team + 72;
})

// Gives what a character's tag says for the style of an actor about how it gets ready to fight.
//   In:  r3 actorHandle: the actor
//   Out: r3 = its address, or 0
// (name unconfirmed)
H3_REPLACE_INT(82519000, actor_get_ready_properties, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t character = Load32(Actor(ctx, actorHandle) + 92);
    const uint32_t style = Call(ctx, base, actor_get_style, actorHandle);
    const uint32_t styleNumber = style != 0 ? uint32_t(Load16(style + 34)) : 0;
    if (character == kNone)
        return 0;
    // A tag without it takes it from the tag that it was made from (+16)
    uint32_t character2 = character;
    do
    {
        const uint32_t definition = TagData(character2);
        if (int32_t(Load32(definition + 204)) > 0)
        {
            // 8 bytes for each style; without one of its own the first counts
            if (int16_t(styleNumber) < int32_t(Load32(definition + 204)))
                return (Signed16(styleNumber) << 3) + Load32(definition + 208);
            return Load32(definition + 208);
        }
        character2 = Load32(definition + 16);
    } while (character2 != kNone);
    return 0;
})

// Gives how many actors of a group may run at an enemy to explode, or go berserk, at the same time, for this difficulty.
//   In:  r3 actorHandle: the actor
//   Out: r3 = its address, or 0
// (name unconfirmed)
H3_REPLACE_INT(825191C0, actor_get_charge_limits, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t chargeProperties = Call(ctx, base, actor_get_charge_properties, actorHandle);
    if (chargeProperties == 0)
        return 0;
    const uint32_t count = Load32(chargeProperties + 112);
    // {how many may explode, +2 how many may go berserk, +4 how many should}, 6 bytes for each difficulty
    if (int32_t(count) <= 0)
        return 0;
    // What kind of game is it? 1 is the campaign, 2 a multiplayer game
    if (Load32(TlsSlot(ctx, kGame) + 16) == 1)
    {
        const uint32_t difficulty = SignedShort(TlsSlot(ctx, kGame) + 332);
        if (int32_t(difficulty) < int32_t(count))
            return difficulty * 6 + Load32(chargeProperties + 116);
        return Load32(chargeProperties + 116);
    }
    if (1 < int32_t(count))
        return 6 + Load32(chargeProperties + 116);
    return Load32(chargeProperties + 116);
})
