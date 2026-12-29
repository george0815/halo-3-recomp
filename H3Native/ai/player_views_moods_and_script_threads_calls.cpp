// What creatures know and say about the players, how brave a group of them still is, and the threads in which the mission's scripts run.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_program.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209A6A8, unit_get_eye_place);
H3_GAME_FUNCTION(820A0D80, objects_find_near);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820A94D0, object_get_root_location);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820AA188, ai_task_actor_iterator_new);  // squad_cell_actor_iterator_new
H3_GAME_FUNCTION(820AA338, ai_task_actor_iterator_next);  // squad_cell_actor_iterator_next
H3_GAME_FUNCTION(820AA420, task_choose_stage);
H3_GAME_FUNCTION(820AAF90, script_thread_evaluate);
H3_GAME_FUNCTION(820ABB28, script_datum_delete_clearing_references);
H3_GAME_FUNCTION(820B56D0, unit_has_enemy_rider);
H3_GAME_FUNCTION(820D5218, object_lists_collect_garbage);
H3_GAME_FUNCTION(8224D348, script_call_script);
H3_GAME_FUNCTION(8224D840, script_thread_stack_allocate);
H3_GAME_FUNCTION(82505C88, ai_reference_get_object);
H3_GAME_FUNCTION(8251E3B0, speech_event_begin);
H3_GAME_FUNCTION(8251E898, ai_dialogue_say_fitting);
H3_GAME_FUNCTION(82564510, actor_group_get_first_unit);
H3_GAME_FUNCTION(82564A18, clump_choose_line_for_change);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    using namespace h3::native::cseries::vectors;

    enum : uint32_t { kCampaign = 1, kMultiplayer = 2 };
    uint32_t Mode(PPCContext& ctx) { return Load32(TlsSlot(ctx, kGame) + 16); }

    // Something that a creature wants to say: a place on the stack, 2348 bytes
    void WantsToSay(PPCContext& ctx, uint8_t* base, uint32_t speech, uint32_t what, uint32_t speaker)
    {
        Call(ctx, base, speech_event_begin, speech, what, speaker, kNone, kNone, kNone, 0u);
        Call(ctx, base, ai_dialogue_say_fitting, speech);
    }

    // How many of a group are in which mood. A mood is a number from 0 (calm) to 13: the higher, the more they fight
    constexpr uint32_t kMoodCount = 14, kActorMood = 1178, kActorWaits = 832, kFights = 7;
    void ClearMoods(uint32_t moods)
    {
        for (uint32_t i = 0; i < kMoodCount; ++i)
            Store32(moods + i * 4, 0);
    }
    // Counts one creature: in the list of those with exactly this mood, and in the list of those with at least each one up to it
    void CountMood(uint32_t exact, uint32_t atLeast, uint32_t actor)
    {
        const int32_t mood = Short(actor + kActorMood);
        const auto AddOne = [](uint32_t at) { StoreFloat(at, Single(Real(at) + 1.0)); };
        for (int32_t i = 0; i <= mood; ++i)
            AddOne(atLeast + uint32_t(i) * 4);
        AddOne(exact + uint32_t(mood) * 4);
    }

    // The scripts of the scenario, 52 bytes each {name, +32 kind, .., +36 what it does, +40 how many values it takes, ..}
    constexpr uint32_t kScripts = 1016, kScriptSize = 52;
    uint32_t ScriptAt(int32_t script) { return script == -1 ? 0 : Load32(Load32(kScenario) + kScripts) + uint32_t(script) * kScriptSize; }
}

// Begins the description of what a creature shall do in this tick: nothing, and it looks forward.
//   In:  r3 control: the description, 124 bytes: {bits, .., +40, +52 and +64 directions, .., +88 what it aims at, 36 bytes}
//   Out: r3 = the address of the direction forward, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A8730, unit_control_begin, {
    constexpr uint32_t kForward = 0x8203AACC, kUsualBits = 138;
    const uint32_t control = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, memory_fill, control, 0u, 124u);
    Store32(control, kUsualBits);
    Store16(control + 4, 0);
    // Keep the weapons, the grenades and the rest as they are
    Store16(control + 6, 0xFFFF);
    Store8(control + 8, 0xFF);
    Store8(control + 9, 0xFF);
    Store16(control + 10, 0xFFFF);
    Store16(control + 12, 0xFFFF);
    // Body, weapon and eyes point forward, and it aims at nothing
    for (const uint32_t direction : {40u, 52u, 64u})
        Copy(control + direction, kForward, 12);
    for (uint32_t i = 0; i < 36; i += 4)
        Store32(control + 88 + i, i < 12 ? kNone : 0);
    return kForward;
})

// Tells a creature what it shall do in this tick.
//   In:  r3 creature; r4 the description: see unit_control_begin (820A8730)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A8828, unit_control_apply, {
    constexpr uint32_t kNoChange = 0xFFFF;
    const uint32_t control = ctx.r4.u32, data = Data(ctx, ctx.r3.u32);
    GuestFrame frame(ctx, base, 64);
    Copy(data + 496, control + 20, 12);  // where it moves
    StoreFloat(data + 524, Real(control + 32));
    StoreFloat(data + 528, Real(control + 36));
    Store8(data + 521, Load16(control + 4));
    if (Load16(control + 6) == Load16(data + 604))  // it still means the same weapons
    {
        Store16(data + 604, Load16(control + 6));
        Store16(data + 606, Load16(control + 8));
    }
    if (Load16(control + 10) != kNoChange)
        Store8(data + 651, Load16(control + 10));
    Store8(data + 657, Load16(control + 12));
    Store32(data + 392, Load32(control + 16));
    Copy(data + 448, control + 64, 12);
    Copy(data + 412, control + 52, 12);
    Copy(data + 400, control + 40, 12);
    Store32(data + 396, Load32(control));
    Copy(data + 484, control + 76, 12);
    Copy(data + 532, control + 88, 36);
    Call(ctx, base, object_changed, ctx.r3.u32, 0x30000u);
    return ctx.r3.u32;
})

// Looks after what creatures have to know about the up to four players: does an enemy that has noticed the player stand in front of them, how do
// they drive (friends in the car scream when it jumps or lies on its roof), could they take a car nearby, and where have they looked lately.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A8C90, ai_players_update, {
    // For each player 44 bytes {player, +4 a thing they were at, +8 .., +10 for how many ticks still, +12 how long they live, +14 for how many ticks
    // no enemy was in view, .., +24 (bool) wheels off the ground, +25 (bool) on its roof, +26 (bool) no car nearby, +28 when that changed, +32 looks}
    constexpr uint32_t kViewSize = 44, kPlayerCount = 4, kPlayerSize = 880;
    constexpr uint32_t kSquadSize = 264, kClumpSize = 196, kPropSize = 60, kActorSize = 2700;
    constexpr uint32_t kVehicleKinds = 0x10B;  // the kinds of vehicles that drive on the ground, one bit each
    constexpr uint32_t kJumps = 46, kLiesOnRoof = 48;  // what is said
    constexpr uint32_t kInView = 0x82000C00, kThreeQuarters = 0x82022B14, kFar = 0x82024440, kNearby = 0x82022850;  // 0.866 (30 degrees), .., 9, 10
    constexpr uint32_t kSlowly = 0x820226B4, kFaster = 0x82022DBC;                                                  // 0.005 and 0.1
    GuestFrame frame(ctx, base, 2496);
    ppc::FlushModeOff flushModeOff(ctx);
    const double one = Real(kOne), zero = Real(kZero), half = Real(kHalf);
    const uint32_t eye = frame.Address(72), search = frame.Address(48);
    const auto IsGroundVehicle
        = [&](uint32_t vehicle) { return (ShiftBit(Call(ctx, base, vehicle_get_physics_type, vehicle)) & kVehicleKinds) != 0; };

    // Does a group fight against the player's? In the campaign each group has a list of its friends
    const auto IsEnemy = [&](int32_t team) {
        const uint32_t mode = Mode(ctx);
        if (mode == kMultiplayer)
        {
            const uint32_t rules = EngineOfMatch(ctx);
            return rules != 0 && True(CallMethod(ctx, base, rules, 180, uint32_t(team), 1u));
        }
        if (team == 1)
            return false;
        if (team == -1 || mode != kCampaign || uint32_t(team) > 15)
            return true;
        const int32_t bit = team * 16 + 1;
        return (Load32(TlsSlot(ctx, tls::kAllegiances) + uint32_t((bit >> 5) + 89) * 4) & 1u << (bit & 31)) == 0;
    };
    // Is one of the creatures that know of the player within 30 degrees of where they look?
    const auto IsWatchedBy = [&](uint32_t squad, uint32_t unit, const Vector& looks) {
        const Vector from = ReadVector(eye);
        for (uint32_t clump = Load32(squad + 28); clump != kNone;)
        {
            const uint32_t entry = Element(TlsSlot(ctx, tls::kProps), clump, kClumpSize);
            clump = Load32(entry + 28);
            if (Load32(entry + 8) != unit)
                continue;
            for (uint32_t prop = Load32(entry + 32); prop != kNone;)
            {
                const uint32_t known = TlsElement(ctx, kProps, prop, kPropSize);
                prop = Load32(known + 44);
                if (int32_t(Load8(known + 30) << 28) > 1 << 28)
                    continue;
                const uint32_t actor = TlsElement(ctx, kActors, Load32(known + 8), kActorSize);
                if (Load32(actor + 20) == kNone)
                    continue;
                const double x = Single(Real(actor + 856) - from.x), y = Single(Real(actor + 860) - from.y), z = Single(Real(actor + 864) - from.z);
                const double distance = Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y)))));
                if (std::fabs(distance) < Real(kAlmostNothing))
                    continue;
                const double scale = Single(one / distance);
                const double ahead = Single(looks.x * Single(scale * x) + Single(looks.z * Single(z * scale) + Single(looks.y * Single(y * scale))));
                if (distance > zero && ahead > Real(kInView))
                    return true;
            }
        }
        return false;
    };

    for (uint32_t i = 0; i < kPlayerCount; ++i)
    {
        const uint32_t view = TlsSlot(ctx, tls::kAiPlayerStates) + i * kViewSize;
        if (Load32(view) == kNone)
            continue;
        const uint32_t player = TlsElement(ctx, h3::native::objects::call_helpers::kPlayers, Load32(view), kPlayerSize), unit = Load32(player + 40);
        if (unit == kNone)
            continue;
        const uint32_t data = Data(ctx, unit);
        if (Load16(view + 12) < 0xFFFF)
            Store16(view + 12, Load16(view + 12) + 1);

        // An enemy in view?
        const Vector looks = ReadVector(data + 424);
        Call(ctx, base, unit_get_eye_place, unit, eye);
        if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
            BeginTableSearch(search + 4, TlsSlot(ctx, tls::kClumps));
        bool isWatched = false;
        while (!isWatched && Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
        {
            const uint32_t squad = Call(ctx, base, data_iterator_next, search + 4);
            Store32(search, squad);
            if (squad == 0)
                break;
            const uint32_t handle = Load32(search + 8);
            if (Load8(squad + 36) != 0 && IsEnemy(Short(squad + 18)))
                isWatched = IsWatchedBy(TlsElement(ctx, tls::kClumps, handle, kSquadSize), Load32(player + 40), looks);
        }
        Store16(view + 14, isWatched ? 0 : Load16(view + 14) + 1);

        // The thing at which they were is forgotten when they are far from it for some time
        const auto IsNearIt = [&] {
            const uint32_t thing = Data(ctx, Load32(view + 4));
            const double x = Single(Real(thing + 32) - Real(data + 32)), y = Single(Real(thing + 36) - Real(data + 36)),
                         z = Single(Real(thing + 40) - Real(data + 40));
            return Single(Single(std::sqrt(Single(z * z + Single(y * y + Single(x * x))))) - Real(thing + 44)) < Real(kFar);
        };
        if (Short(view + 10) <= 0 || Load32(view + 4) == kNone)
            Store16(view + 10, 0);
        else if (!IsNearIt())
        {
            const int32_t ticks = int16_t(Short(view + 10) - 1);
            Store16(view + 10, uint32_t(ticks));
            if (ticks <= 0)
            {
                Store32(view + 4, kNone);
                Store16(view + 8, 0xFFFF);
                Store16(view + 10, 0);
            }
        }

        // Are they in a vehicle?
        constexpr uint32_t kVehicle = 1, kDriver = 664, kWheelsUp = 1099, kIsInAir = 1102;
        const uint32_t parent = Load32(data + 16);
        if (Load16(data + 582) == 0xFFFF || Load8(ObjectEntry(ctx, parent) + 3) != kVehicle)
        {
            Store8(view + 24, 0);
            Store8(view + 25, 0);
        }
        else
        {
            const uint32_t vehicle = Data(ctx, parent), up = frame.Address(112), speech = frame.Address(144);
            Call(ctx, base, object_get_orientation, parent, frame.Address(128), up);
            const uint32_t driver = Load32(player + 40);
            if (Load32(vehicle + kDriver) == driver && IsGroundVehicle(parent))
            {
                const double upright = Real(up + 8);
                const auto WasUpLong = [&] {
                    const double ticks = double(Short(TlsSlot(ctx, kGameTime) + 4));
                    const int32_t limit = int32_t(objects::TruncateToInt32(Single(Single(ticks) * Real(kThreeQuarters) + half)));
                    return int32_t(int8_t(Load8(view + 24))) > limit;
                };
                if (Load8(vehicle + kIsInAir) != 0 && WasUpLong() && upright > half)
                    WantsToSay(ctx, base, speech, kJumps, driver);
                else if (upright < zero && Load8(view + 25) == 0)
                {
                    WantsToSay(ctx, base, speech, kLiesOnRoof, driver);
                    if (True(ctx.r3.u32))
                        Store8(view + 25, 1);
                }
            }
            Store8(view + 24, Load8(vehicle + kWheelsUp));
        }

        // On foot: is there a car nearby that they could take?
        bool hasNoCar = false;
        if (Load32(data + 16) == kNone)
        {
            constexpr uint32_t kMostVehicles = 512, kVehicles = 2;
            const uint32_t walker = Load32(player + 40), room = frame.Address(36), place = frame.Address(96), found = frame.Address(224);
            Call(ctx, base, object_get_root_location, walker, room);
            Call(ctx, base, object_get_origin, walker, place);
            ctx.f1.f64 = Real(kNearby);
            const int32_t count = int16_t(Call(ctx, base, objects_find_near, 0u, kVehicles, room, place, 0u, found, kMostVehicles));
            hasNoCar = true;
            for (int32_t j = 0; j < count; ++j)
            {
                const uint32_t vehicle = Load32(found + uint32_t(j) * 4);
                if ((Load32(Data(ctx, vehicle) + 276) >> 2 & 1) != 0 || !IsGroundVehicle(vehicle))
                    continue;
                if (!True(Call(ctx, base, unit_has_enemy_rider, vehicle, Load32(player + 312))))
                {
                    hasNoCar = false;
                    break;
                }
            }
        }
        if (Load8(view + 26) != (hasNoCar ? 1u : 0u))
            Store32(view + 28, Load32(TlsSlot(ctx, kGameTime) + 12));
        Store8(view + 26, hasNoCar ? 1 : 0);

        // Where they have looked lately: a slow average, faster while they aim
        const uint32_t average = view + 32;
        if (Load32(data + 16) != kNone)
        {
            Copy(average, kZeroVector, 12);
            continue;
        }
        const double part = Real(data + 524) < one ? Real(kSlowly) : Real(kFaster), rest = Single(one - part);
        const Vector looksNow = ReadVector(Data(ctx, Load32(player + 40)) + 424), old = ReadVector(average);
        WriteVector(average, {Single(Single(rest * old.x) + Single(looksNow.x * part)), Single(Single(old.y * rest) + Single(looksNow.y * part)),
                              Single(Single(old.z * rest) + Single(looksNow.z * part))});
    }
    return ctx.r3.u32;
})

// Works out how a mission's task goes, from the moods of all creatures that do it: it can go to the next stage, or back.
//   In:  r3 the objective to which the task belongs; r4 which of its tasks
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A9DD0, ai_task_update_mood, {
    constexpr uint32_t kObjectiveSize = 10, kTaskSize = 56;
    constexpr uint32_t kHasFought = 1;  // bit
    const uint32_t objective = Element(TlsSlot(ctx, tls::kObjectives), ctx.r3.u32, kObjectiveSize);
    // {.., +28 how many creatures it wants, .., +48 stage, +50 bits, +52 since when}
    const uint32_t task = TlsSlot(ctx, tls::kTaskRecords) + uint32_t(int32_t(int16_t(Load16(objective + 2) + ctx.r4.u32))) * kTaskSize;
    GuestFrame frame(ctx, base, 272);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t atLeast = frame.Address(16), exact = frame.Address(80), search = frame.Address(144);
    ClearMoods(atLeast);
    ClearMoods(exact);
    uint32_t allWait = 1;
    int32_t count = 0;
    Call(ctx, base, ai_task_actor_iterator_new, ctx.r3.u32, ctx.r4.u32, search);
    while (const uint32_t actor = Call(ctx, base, ai_task_actor_iterator_next, search))
    {
        CountMood(exact, atLeast, actor);
        count = int16_t(count + 1);
        allWait &= Load8(actor + kActorWaits);
    }
    if (count > 0)
    {
        // From numbers to shares
        const double scale = Single(Real(kOne) / Single(double(count)));
        for (uint32_t i = 0; i < kMoodCount; ++i)
        {
            StoreFloat(exact + i * 4, Single(scale * Real(exact + i * 4)));
            StoreFloat(atLeast + i * 4, Single(scale * Real(atLeast + i * 4)));
        }
    }
    const uint32_t state = task + 48;
    if ((Load16(state + 2) & kHasFought) == 0 && Real(atLeast + kFights * 4) > Real(kZero) && allWait == 0)
        Store16(state + 2, Load16(state + 2) | kHasFought);
    const uint32_t answer = Call(ctx, base, task_choose_stage, state, exact, atLeast);
    const int32_t stage = int16_t(answer), stageNow = Short(state);
    if (stage == -1)
        return answer;
    // It doesn't go back from the first stage while the task still wants somebody
    if (stage < stageNow && Short(task + 28) > 0 && stageNow == 1)
        return answer;
    Store16(state, answer);
    Store32(state + 4, Load32(TlsSlot(ctx, kGameTime) + 12));
    if (stage == 0)
        Store16(state + 2, Load16(state + 2) & ~kHasFought);
    return answer;
})

// Lets one thread of the mission's scripts run until it has to wait or is finished. A thread that is finished ends, or begins again.
//   In:  r3 the thread {.., +2 which script, +4 which one comes instead of it, +8 until when it sleeps, -1 for ever, .., +16 where on its stack it
//        is, 0 when it has finished, .., +28 its kind, +29 bits, +30 bits, .., +36 the stack ..}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820AB278, script_thread_run, {
    constexpr uint32_t kThreadSize = 1316;  // slots; {(bool) scripts run, .., +2 and +3 bits, +4 which thread}
    constexpr uint32_t kNodeSize = 24, kFunctions = 0x8273E758;                 // the functions that scripts can use
    enum : uint32_t { kIsFirstTime = 0x01, kMustStop = 0x40, kBegins = 0x80 };  // bits at +29
    enum : uint32_t { kGoesBack = 0x10 };                                       // bit at +30
    enum : uint32_t { kFromScenario = 0, kOnce = 2, kOnceToo = 4 };             // kinds of threads
    enum : int32_t { kStartsItself = 0, kSleeps = 1, kRunsOnce = 3 };           // kinds of scripts; names unconfirmed
    const uint32_t handle = ctx.r3.u32, thread = TlsElement(ctx, tls::kScriptThreads, handle, kThreadSize);
    GuestFrame frame(ctx, base, 96);
    Store32(TlsSlot(ctx, tls::kScriptRuntime) + 4, handle);
    uint32_t script = ScriptAt(Short(thread + 2));
    Store32(thread + 8, 0);
    if (Load16(thread + 16) == 0)
    {
        // It begins with the first part of the script
        const uint32_t placeAt = frame.Address(0), place = frame.Address(4);
        Store16(thread + 52, 0);
        if (Call(ctx, base, script_thread_stack_allocate, handle, 4u, 2u, placeAt) != 0)
        {
            Store16(place, 1);
            Store16(place + 2, Load16(placeAt));
            Call(ctx, base, script_thread_evaluate, handle, Load32(script + 36), Load32(place), 0u);
        }
    }

    // One function of the script after the other
    while (Load16(thread + 16) != 0)
    {
        const int32_t wakes = int32_t(Load32(thread + 8));
        if (wakes < 0)
            break;
        if (True(Call(ctx, base, game_in_progress)) && wakes > int32_t(Load32(TlsSlot(ctx, kGameTime) + 12)))
            break;
        const uint32_t bits = Load8(thread + 29);
        if ((bits & kMustStop) != 0 || Load8(TlsSlot(ctx, tls::kScriptRuntime)) == 0)
            break;
        const uint32_t step = thread + uint32_t(Short(thread + 16));
        Store16(step + 52, 0);
        Store8(thread + 29, Load8(thread + 29) & ~kIsFirstTime);
        const uint32_t node = Load32(Load32(kScriptNodes) + 68) + (Load32(step + 36) & 0xFFFF) * kNodeSize;
        const uint32_t function = Load16(node + 2), isFirstTime = bits & kIsFirstTime;
        if ((Load16(node + 6) & 2) == 0)
        {
            const uint32_t entry = Load32(kFunctions + uint32_t(int32_t(int16_t(function))) * 4);
            CallIndirect(ctx, base, Load32(entry + 4), function, handle, isFirstTime);
        }
        else
            Call(ctx, base, script_call_script, function, handle, isFirstTime);  // another script
    }
    const uint32_t state = TlsSlot(ctx, tls::kScriptRuntime);
    if (Load8(state + 2) != 0 && Load8(state + 3) == 0)
    {
        Call(ctx, base, object_lists_collect_garbage);
        Store8(state + 2, 0);
    }

    // Finished? Then perhaps another script goes on in its place, and afterwards the first one again
    const auto SwapScripts = [&] {
        const uint32_t other = Load16(thread + 4);
        Store16(thread + 4, Load16(thread + 2));
        Store16(thread + 2, other);
    };
    if (Load16(thread + 16) == 0 || (Load8(thread + 29) & kMustStop) != 0)
    {
        const uint32_t moreBits = Load8(thread + 30);
        const int32_t other = Short(thread + 4);
        bool isOver = true;
        if ((moreBits & kGoesBack) == 0)
        {
            if (other != -1 && Load16(ScriptAt(other) + 32) == kRunsOnce && int32_t(Load32(ScriptAt(other) + 40)) <= 0)
            {
                isOver = false;
                SwapScripts();
                Store16(thread + 16, 0);
                Store8(thread + 30, moreBits | kGoesBack);
                Store8(thread + 29, (Load8(thread + 29) & 0x3F) | kBegins);
            }
        }
        else
        {
            SwapScripts();
            script = ScriptAt(other);
        }
        if (isOver)
        {
            const uint32_t kind = Load8(thread + 28);
            if (kind == kFromScenario)
            {
                if (const int32_t scriptKind = Short(script + 32); scriptKind == kStartsItself || scriptKind == kSleeps)
                    Store32(thread + 8, kNone);
            }
            else if (kind == kOnce || kind == kOnceToo)
                Call(ctx, base, script_datum_delete_clearing_references, handle);
        }
    }
    Store32(state + 4, kNone);
    return ctx.r3.u32;
})

// Changes a value of a script into another kind, for example the name of an object into the object.
//   In:  r4 from: which kind it has (2 bytes)
//        r5 to: which kind it shall have (2 bytes)
//        r6 the value. (r3 isn't used)
//   Out: r3 = the value of the new kind
// (name unconfirmed)
H3_REPLACE_INT(820ABA10, script_value_convert, {
    enum : int32_t { kAnything = 3, kObjectList = 19, kFirstObject = 65, kLastObject = 71, kFirstName = 72, kLastName = 78, kKindCount = 83 };
    constexpr uint32_t kUsedByScript = 0x10000000, kConverters = 0x827EAD10;
    const int32_t from = ctx.r4.s16, to = ctx.r5.s16;
    const uint32_t value = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    // Nothing to change
    if (from == to || from == kAnything || (to >= kFirstName && to <= kLastName))
        return value;
    // Not an object: there is a function for each pair of kinds
    if (to < kFirstObject || to > kLastObject)
        return CallIndirect(ctx, base, Load32(kConverters + uint32_t(to * kKindCount + from) * 4), value, uint32_t(to));

    uint32_t object;
    if (from >= kFirstName && from <= kLastName)
    {
        const int32_t name = int16_t(value >> 16);  // a short value is in the upper half
        object = name >= 0 && name < 2048 ? Load32(TlsSlot(ctx, tls::kNamedObjects) + uint32_t(name) * 4) : kNone;
    }
    else
    {
        if (from != kObjectList)
            return value;
        object = Call(ctx, base, ai_reference_get_object, value, uint32_t(to));
    }
    // A script uses it now, so the game doesn't take it away to save memory
    if (object != kNone)
        Store32(Data(ctx, object) + 4, Load32(Data(ctx, object) + 4) | kUsedByScript);
    return object;
})

// Works out how a group of creatures feels from the moods of its members, and tells the game's story when it begins to fight or calms down. Some time
// after the first contact one of them says so.
//   In:  r3 the group (squad)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820AC8E0, squad_update_mood, {
    constexpr uint32_t kSquadSize = 264, kActorSize = 2700, kNextActor = 112;
    constexpr uint32_t kHasFought = 1, kSawEnemy = 54;  // a bit; what is said
    const uint32_t handle = ctx.r3.u32;
    // {.., +16 how many members, .., +32 the first one, .., +58 .., +60 stage, +62 bits, +64 since when, .., +81 .., +82 .., +84 who has spoken}
    const uint32_t squad = TlsElement(ctx, tls::kClumps, handle, kSquadSize);
    GuestFrame frame(ctx, base, 400);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t atLeast = frame.Address(112), exact = frame.Address(176);
    ClearMoods(atLeast);
    ClearMoods(exact);
    uint32_t allWait = 1;
    for (uint32_t next = Load32(squad + 32); next != kNone;)
    {
        const uint32_t actor = TlsElement(ctx, kActors, next, kActorSize);
        next = Load32(actor + kNextActor);
        CountMood(exact, atLeast, actor);
        allWait &= Load8(actor + kActorWaits);
    }
    if (Short(squad + 16) > 0)
    {
        // From numbers to shares
        const double count = Single(double(Short(squad + 16)));
        for (uint32_t i = 0; i < kMoodCount; ++i)
        {
            StoreFloat(exact + i * 4, Single(Real(exact + i * 4) / count));
            StoreFloat(atLeast + i * 4, Single(Real(atLeast + i * 4) / count));
        }
    }
    const uint32_t state = squad + 60;
    if ((Load16(state + 2) & kHasFought) == 0 && Real(atLeast + kFights * 4) > Real(kZero) && allWait == 0)
        Store16(state + 2, Load16(state + 2) | kHasFought);
    const uint32_t answer = Call(ctx, base, task_choose_stage, state, exact, atLeast);
    const int32_t stage = int16_t(answer);
    if (stage != -1 && stage != Short(state))
    {
        Store16(state, answer);
        Store32(state + 4, Load32(TlsSlot(ctx, kGameTime) + 12));
        if (stage != 0)
            return answer;
        // Calm again: everything about the fight is forgotten
        Store16(state + 2, 0);
        Store8(squad + 81, 0);
        Store16(squad + 82, 0);
        Store16(squad + 58, 0);
        return answer;
    }

    // One second after the first contact
    if (Load16(state) != 1)
        return answer;
    const uint32_t clock = TlsSlot(ctx, kGameTime);
    const uint32_t second = objects::TruncateToInt32(Single(Single(double(Short(clock + 4))) + Real(kHalf)));
    if (Load32(clock + 12) - Load32(state + 4) != second)
        return answer;
    const uint32_t speaker = Call(ctx, base, actor_group_get_first_unit, handle);
    if (speaker == kNone)
        return speaker;
    const uint32_t enemy = frame.Address(0), enemyObject = frame.Address(8);
    Store16(enemy, 0xFFFF);
    if (!True(Call(ctx, base, clump_choose_line_for_change, handle, kNone, 1u, 1u, enemy, enemyObject)))
        return ctx.r3.u32;
    WantsToSay(ctx, base, frame.Address(240), kSawEnemy, speaker);
    if (const uint32_t object = Load32(enemyObject); object != 0)
        Store32(squad + 84, object);
    return ctx.r3.u32;
})
