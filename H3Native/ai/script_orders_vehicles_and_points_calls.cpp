// Functions of the AI that scripts call: giving actors to objects, places near players, the Flood, seeing by magic, friendship of teams,
// getting into vehicles, moving actors and speaking lines.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "types/motor_names.h"
#include "objects/object_lists.h"
#include "ai/what_actors_know.h"
#include "ai/all_actors.h"
#include "ai/actor_wishes.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/character_names.h"
#include "types/variables_levels.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820AE098, object_or_carrying_vehicle);
H3_GAME_FUNCTION(820B4F70, actor_key_slot_set);
H3_GAME_FUNCTION(820B5580, actor_can_board_vehicle);
H3_GAME_FUNCTION(820B5A38, vehicle_seat_is_taken);
H3_GAME_FUNCTION(820B7FD8, ai_point_distance_squared_to_position);
H3_GAME_FUNCTION(820B8188, point_to_marker_point_vector);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820D4F60, ai_reference_search_begin);
H3_GAME_FUNCTION(820D5040, squad_actors_iterator_next);
H3_GAME_FUNCTION(820D9308, seat_has_boarding_animation);
H3_GAME_FUNCTION(820E32F8, object_restart_physics);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820FB958, clump_find_prop_of);
H3_GAME_FUNCTION(82120570, object_list_get_next);
H3_GAME_FUNCTION(8221A520, bits_count_set);
H3_GAME_FUNCTION(822233A0, game_allegiance_add);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(823244B8, unit_may_use_seat_animations);
H3_GAME_FUNCTION(82327AB0, unit_find_driver_seat);
H3_GAME_FUNCTION(82336950, object_break_completely);
H3_GAME_FUNCTION(824FD380, cs_point_reference_valid);
H3_GAME_FUNCTION(82501138, actor_delete);
H3_GAME_FUNCTION(82502650, actor_destroy);
H3_GAME_FUNCTION(82502D80, actor_stand_still);
H3_GAME_FUNCTION(825061D8, ai_reference_iterator_new);
H3_GAME_FUNCTION(825063C0, squad_iterator_next_filtered);
H3_GAME_FUNCTION(825066F0, object_attach_actor);
H3_GAME_FUNCTION(8250B490, actor_change_form);
H3_GAME_FUNCTION(8250CA68, reference_frame_attach_object);
H3_GAME_FUNCTION(82511550, squad_set_task);
H3_GAME_FUNCTION(82519920, actor_take_seat);
H3_GAME_FUNCTION(8251A030, actor_set_vehicle_to_enter);
H3_GAME_FUNCTION(8251A178, actor_set_vehicle_seat);
H3_GAME_FUNCTION(8251A6D8, vehicle_seat_score_for_actor);
H3_GAME_FUNCTION(8251A838, actor_seat_score_get);
H3_GAME_FUNCTION(8251AEF8, vehicle_seat_get_next_user);
H3_GAME_FUNCTION(82557670, actor_group_force_target);
H3_GAME_FUNCTION(82564120, unit_current_weapon_is_scary);
H3_GAME_FUNCTION(82567A88, actor_say_prepared_line);
H3_GAME_FUNCTION(82569C60, actor_eject_parasite);
H3_GAME_FUNCTION(8256A108, object_places_collect);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace characters = h3::native::characters;  // the kinds of characters
    using h3::native::ai::wishes::ForgetDestination;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    using namespace h3::native::ai::all_actors;
    using namespace h3::native::object_lists;
    namespace actions = h3::native::actions;           // what a unit can do
    namespace knowledge = h3::native::ai::knowledge;   // what an actor knows about others

    // Numbers that the game keeps in its memory
    constexpr uint32_t kMostDegrees = 0x82000B28, kTen = 0x82022850, kPerDegree = 0x82024FD4;  // 180; 10; makes an angle of degrees
    constexpr uint32_t kTwo = 0x820242D8, kFour = 0x8202A1A4, kFive = 0x82024264, kFifteen = 0x82022BBC, kThirty = 0x8202AF7C;
    constexpr uint32_t kLowest = 0x82022024, kHundred = 0x82022BA4;  // -3.4e38, the lowest number, to begin a search for the highest; 100
    constexpr uint32_t kTooFarSquared = 0x820588B8;                  // 225: 15 units, squared
    constexpr uint32_t kALittle = 0x82022DBC, kALot = 0x82058BD4;    // 0.1; 15.1: how much it counts whom an actor knows
    constexpr uint32_t kAboveGround = 0x8202B10C;                    // 0.15: small creatures are put a little above the ground

    // Seconds in ticks, rounded. The original converts on its stack, and what it leaves there stays the same.
    // number: 8 bytes for the ticks per second, result: 4 bytes for the answer
    uint32_t TicksOnStack(const PPCContext& ctx, uint32_t number, uint32_t result, double seconds)
    {
        const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
        Store64(number, uint64_t(int64_t(int32_t(ticksPerSecond))));
        Store32(result, ToWhole(Single(ToReal(ticksPerSecond) * seconds + Real(kHalf))));
        return Load32(result);
    }

    // Lists of bits: one for each seat, or for each actor
    uint32_t WordOf(uint32_t bits, uint32_t i) { return bits + (i >> 5) * 4; }
    bool HasBit(uint32_t bits, uint32_t i) { return (Load32(WordOf(bits, i)) & ShiftBit(i & 31)) != 0; }
    void SetBit(uint32_t bits, uint32_t i) { Store32(WordOf(bits, i), Load32(WordOf(bits, i)) | ShiftBit(i & 31)); }
    void ClearBit(uint32_t bits, uint32_t i) { Store32(WordOf(bits, i), Load32(WordOf(bits, i)) & ~ShiftBit(i & 31)); }

    // The points that a level's makers have placed for scripts. A script names one by its set (upper half) and its number (lower half)
    namespace points
    {
        constexpr uint32_t kSetCount = 1060, kSets = 1064, kSetSize = 52, kCount = 32, kPoints = 36, kPointSize = 60, kPlace = 32;
    }

    // The unit that a player steers, or kNone. player: the record {.., +4 bits: 1 = takes part, 2 = has left, .., +40 the unit}
    uint32_t UnitOfPlayer(uint32_t player)
    {
        constexpr uint32_t kBits = 4, kTakesPart = 1, kHasLeft = 2, kUnit = 40;
        return (Load32(player + kBits) & (kTakesPart | kHasLeft)) == kTakesPart ? Load32(player + kUnit) : kNone;
    }
}

// Gives all objects of a list a mind of their own: each gets an actor, as described for a squad of the level.
//   In:  r3 list: the list of objects
//        r4 squad: what kind of actors they become
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(825067A8, object_list_attach_actors, {
    const uint32_t list = ctx.r3.u32, squad = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    ForEachObject(ctx, base, list, frame.Address(0), [&](uint32_t object) { Call(ctx, base, object_attach_actor, object, squad); });
    return kNone;
})

// Takes the actors away from all units of a list, so that nobody steers them any more.
//   In:  r3 list: the list of objects
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82506880, object_list_detach_actors, {
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kActorOfUnit = 364;
    // Things without an actor, such as empty vehicles, stay as they are
    ForEachObject(ctx, base, list, frame.Address(0), [&](uint32_t object) {
        if (const uint32_t actor = Load32(Data(ctx, object) + kActorOfUnit); actor != kNone)
            Call(ctx, base, actor_delete, actor, 0u);
    });
    return kNone;
})

// Chooses the best point of a set: one in front of a player, and neither too near nor too far away. (The name says "random", but there
// is no chance in it.)
//   In:  r3 points: the set of points, in the upper half
//        f1 least: how near at least
//        f2 most: how far at most
//        f3 angle: how wide a player sees, in degrees
//   Out: r3 = the point, or -1
// (name unconfirmed)
H3_REPLACE_INT(82506D90, ai_random_smart_point, {
    const uint32_t wanted = ctx.r3.u32;
    double least = ctx.f1.f64, most = ctx.f2.f64, angle = ctx.f3.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 432);
    // Does the level have this set?
    const uint32_t scenario = Load32(kScenario);
    const int32_t setNumber = int16_t(wanted >> 16);
    if (int32_t(Load32(scenario + points::kSetCount)) <= 0 || setNumber < 0 || setNumber >= int32_t(Load32(Load32(scenario + points::kSets))))
        return kNone;

    // Values that make sense: at least half a unit away, a range of one unit, and an angle from 10 to 180 degrees
    const double half = Real(kHalf), one = Real(kOne), nothing = Real(kZero);
    if (!(least > half))
        least = half;
    if (!(most > Single(least + one)))
        most = Single(least + one);
    const double middle = Single(Single(least + most) * half);
    if (!(angle > Real(kTen)))
        angle = Real(kTen);
    else if (!(angle < Real(kMostDegrees)))
        angle = Real(kMostDegrees);
    ctx.f1.f64 = Single(Single(angle * Real(kPerDegree)) * half);
    Call(ctx, base, math_cosine);
    const double border = Single(ctx.f1.f64);  // the cosine of the angle between a player's direction and the edge of the view

    // For each point a value, and whether it is good for at least one player
    const uint32_t set = Load32(Load32(Load32(kScenario) + points::kSets) + 4) + uint32_t(setNumber) * points::kSetSize;
    const uint32_t isGoodAt = frame.Address(64), values = frame.Address(96), search = frame.Address(4), eye = frame.Address(48),
        look = frame.Address(32);
    const uint32_t towards = frame.Address(16);
    const auto Count = [&] { return int32_t(Load32(set + points::kCount)); };
    SetToZero(isGoodAt, 32);
    for (int32_t i = 0, count = Count(); i < count; ++i)
        StoreFloat(values + uint32_t(i) * 4, Real(kLowest));

    const auto NextPlayer = [&] {
        const uint32_t player = Call(ctx, base, data_iterator_next, search);
        Store32(frame.Address(0), player);
        return player;
    };
    BeginTableSearch(search, TlsSlot(ctx, kPlayers));
    while (const uint32_t player = NextPlayer())
    {
        const uint32_t unit = UnitOfPlayer(player);
        if (unit == kNone)
            continue;
        // Where is this player, and where do they look?
        Call(ctx, base, object_get_origin, unit, eye);
        Call(ctx, base, object_get_orientation, unit, look, 0u);
        Call(ctx, base, vector3d_normalize, look);
        const bool hasDirection = ctx.f1.f64 > nothing;
        const double lookX = Real(look), lookY = Real(look + 4), lookZ = Real(look + 8);
        const uint32_t all = Load32(set + points::kPoints);
        for (int32_t i = 0, count = Count(); i < count; ++i)
        {
            const uint32_t point = all + uint32_t(i) * points::kPointSize + points::kPlace;
            Call(ctx, base, ai_point_distance_squared_to_position, point, eye);
            const double distance = Single(std::sqrt(ctx.f1.f64));

            // 0 to 1 within the range, 1 for its middle. Below 0 outside of it
            bool isGood = false;
            double value = 0;
            if (distance < least)
                value = Single(Single(distance / least) - Real(kTwo));
            else if (distance > most)
                value = Single(Single(most / distance) - one);
            else
            {
                isGood = true;
                value = distance > middle ? Single(Single(distance - middle) / Single(most - middle))
                                          : Single(Single(middle - distance) / Single(middle - least));
                value = Single(one - value);
            }

            // Up to 1 more if the player looks there. A point outside of the view isn't good
            double inView = nothing;
            if (hasDirection)
            {
                Call(ctx, base, point_to_marker_point_vector, eye, point, towards);
                Call(ctx, base, vector3d_normalize, towards);
                if (ctx.f1.f64 > nothing)
                {
                    const double cosine =
                        Single(Real(towards + 8) * lookZ + Single(Real(towards + 4) * lookY + Single(lookX * Real(towards))));
                    inView = one;
                    if (cosine < border)
                    {
                        isGood = false;
                        inView = cosine > nothing ? Single(cosine / border) : cosine;
                    }
                }
            }
            // The player for whom it is best counts
            const uint32_t valueAt = values + uint32_t(i) * 4, goodAt = isGoodAt + uint32_t(i);
            const double before = Real(valueAt), now = Single(inView + value);
            StoreFloat(valueAt, before > now ? before : now);
            Store8(goodAt, Load8(goodAt) | (isGood ? 1 : 0));
        }
    }

    // Take the best of the good points, or the best of all if none is good
    int32_t best = -1;
    double bestValue = Real(kLowest);
    const auto Choose = [&](bool onlyGood) {
        for (int32_t i = 0, count = Count(); i < count; ++i)
            if (const double value = Real(values + uint32_t(i) * 4); (!onlyGood || Load8(isGoodAt + uint32_t(i)) != 0) && value > bestValue)
            {
                best = i;
                bestValue = value;
            }
    };
    Choose(true);
    if (best == -1)
        Choose(false);
    return uint32_t(setNumber) << 16 | uint16_t(best);
})

// Lets the Flood of a squad leave its bodies: the pure forms change into small ones, combat forms fall down, carriers burst. The small
// ones run away and hide for a while, and the squad gets another task.
//   In:  r3 squad: which actors
//        r4 task: which task the squad gets, or something else for none
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(825073D0, ai_flood_disperse, {
    const uint32_t squad = ctx.r3.u32, task = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    constexpr uint32_t kQuietUntil = 964, kIsOn = 1, kActorKind = 4, kUnit = 20, kSwarm = 24, kLivesFor = 572;
    // How an actor of the pure forms may change: {.., +1162 what it does, .., +1165 (byte) and +1166 (byte) how, +1168 the form, +1170 how
    // important that is}
    constexpr uint32_t kWay = 1162, kNow = 1165, kSlowly = 1166, kNewForm = 1168, kImportance = 1170, kSmallOnes = 2;
    constexpr uint32_t kHides = 20, kVeryImportant = 7, kPureForms = 7u << characters::kPureFormStealth;  // three kinds, one bit each
    const uint32_t number = frame.Address(0), search = frame.Address(80), squads = frame.Address(32);
    const uint32_t longTime = TicksOnStack(ctx, number, number, Real(kThirty)), shortTime = TicksOnStack(ctx, number, number, Real(kFifteen));
    Store32(TlsSlot(ctx, tls::kAiGlobals) + kQuietUntil, shortTime == kNone ? kNone : Load32(TlsSlot(ctx, kGameTime) + 12) + shortTime);
    ForEachActor(ctx, base, squad, search, [&](uint32_t data) {
        const uint32_t kind = SignedShort(data + kActorKind);
        if ((ShiftBit(kind) & kPureForms) != 0)
        {
            // These change their form. If nothing more important was planned, they do it at once
            if (const uint32_t actor = Actor(ctx, Load32(search)); Short(actor + kImportance) <= 1)
            {
                Store16(actor + kNewForm, kSmallOnes);
                Store16(actor + kImportance, 1);
                Store8(actor + kNow, 1);
                Store8(actor + kSlowly, 0);
                Store16(actor + kWay, 2);
            }
            Call(ctx, base, actor_change_form, Load32(search), kSmallOnes, 0u, 1u);
        }
        else if (kind == characters::kCombatForm)
        {
            // The small one that sits in the body comes out, and the body falls down
            Call(ctx, base, actor_eject_parasite, Load32(search));
            Call(ctx, base, actor_destroy, Load32(search), 0u, 1u);
        }
        else if (kind == characters::kCarrierForm)
            Call(ctx, base, object_break_completely, Load32(data + kUnit), kNone, kNone, 0u, 0u);
    });
    ForEachActor(ctx, base, squad, search, [&](uint32_t data) {
        if (Load16(data + kActorKind) != characters::kInfectionForm)
            return;
        // The small ones run away. Each creature of the swarm gets its own time, 10 to 15 seconds, so that they don't all act at once
        Call(ctx, base, actor_key_slot_set, Load32(search), kHides, Signed16(longTime), kVeryImportant);
        uint32_t creature = Load32(TlsElement(ctx, tls::kSwarms, Load32(data + kSwarm), 52) + 24);
        while (creature != kNone)
        {
            const uint32_t creatureData = Data(ctx, creature);
            creature = NextCreature(ctx, creature);
            const uint32_t random = NextRandom(TlsSlot(ctx, tls::kRandomState)) >> 16;
            const double seconds = Single(Single(Single(double(random)) * Real(kRandomToUnit)) * Real(kFive) + Real(kTen));
            Store64(frame.Address(8), random);
            Store16(creatureData + kLivesFor, TicksOnStack(ctx, frame.Address(16), number, seconds));
        }
    });
    if (MeaningOf(task) != kTaskOfObjective || Load8(TlsSlot(ctx, tls::kAiGlobals) + kIsOn) == 0)
        return ctx.r3.u32;
    // Which task of which plan? The lower half is the plan, the 13 bits above it the task
    constexpr uint32_t kPlanCount = 1820, kPlans = 1824, kPlanSize = 20, kTaskCount = 8;
    uint32_t plan = kNone, taskOfPlan = kNone;
    if (const uint32_t scenario = Load32(kScenario); int16_t(task) >= 0 && int16_t(task) < int32_t(Load32(scenario + kPlanCount)))
    {
        plan = Signed16(task);
        const uint32_t wanted = task >> 16 & 0x1FFF;
        if (int32_t(wanted) < int32_t(Load32(Load32(scenario + kPlans) + plan * kPlanSize + kTaskCount)))
            taskOfPlan = wanted;
    }
    ForEachSquad(ctx, base, squad, squads, [&](uint32_t, uint32_t handle) { Call(ctx, base, squad_set_task, handle, plan, taskOfPlan, 0u); });
    return ctx.r3.u32;
})

// Lets the actors of a squad know about others without having seen them, for at least five seconds.
//   In:  r3 squad: who shall know
//        r4 targets: about whom
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82507988, ai_magically_see, {
    const uint32_t squad = ctx.r3.u32, targets = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    constexpr uint32_t kGroup = 108, kUnit = 20, kTargetSize = 196, kTimeLeft = 52, kHowGood = 6;
    const uint32_t groupsDone = frame.Address(0), inner = frame.Address(32), outer = frame.Address(96);
    Store32(groupsDone, 0);
    ForEachActor(ctx, base, squad, outer, [&](uint32_t seer) {
        // Actors of a group share what they know, so it is enough to tell each group once
        const uint32_t group = Load32(seer + kGroup);
        if (group == kNone || HasBit(groupsDone, uint16_t(group)))
            return;
        SetBit(groupsDone, uint16_t(group));
        ForEachActor(ctx, base, targets, inner, [&](uint32_t target) {
            const uint32_t unit = Load32(target + kUnit);
            if (unit == kNone)
                return;
            // Does the group know them already? If not, make them a target
            uint32_t known = Call(ctx, base, clump_find_prop_of, group, unit);
            if (known == kNone)
                known = Call(ctx, base, actor_group_force_target, group, unit, kHowGood);
            if (known == kNone)
                return;
            // They don't forget it before five seconds are over
            const uint32_t timeLeftAt = TlsElement(ctx, kTargets, known, kTargetSize) + kTimeLeft, before = SignedShort(timeLeftAt);
            Store32(frame.Address(8), before);
            const uint32_t fiveSeconds = TicksOnStack(ctx, frame.Address(16), frame.Address(4), Real(kFive));
            Store16(timeLeftAt, int32_t(before) > int32_t(fiveSeconds) ? before : fiveSeconds);
        });
    });
    return ctx.r3.u32;
})

// Makes two teams friends. If one of them is the players' team, the friendship ends when the players hit the others too often.
//   In:  r3 team1: the one team
//        r4 team2: the other
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(825083B8, ai_make_allegiance, {
    const uint32_t team1 = ctx.r3.u32, team2 = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    constexpr int32_t kPlayersTeam = 1, kNoTeam = -1;
    constexpr uint32_t kKindOfGame = 16, kCampaign = 1, kDifficulty = 332, kNormal = 1, kMostHits = 5;
    constexpr uint32_t kSecondsUntilForgiven[] = {kTwo, kFive, kTen, 0x82032900};  // 2, 5, 10 and 20: for each difficulty
    const uint32_t one = Signed16(team1), two = Signed16(team2);
    if (int32_t(one) == kNoTeam || int32_t(two) == kNoTeam)
        return one;
    // Whom could the players hit?
    const uint32_t friends = int32_t(one) == kPlayersTeam ? two : int32_t(two) == kPlayersTeam ? one : kNone;
    if (friends == kNone)
        return Call(ctx, base, game_allegiance_add, one, 0u, two, 0u, kNone, kNone);
    // The more difficult the game, the longer they remember a hit
    const uint32_t table = frame.Address(0);
    for (uint32_t i = 0; i < 4; ++i)
        StoreFloat(table + i * 4, Real(kSecondsUntilForgiven[i]));
    const uint32_t game = TlsSlot(ctx, kGame), difficulty = Load32(game + kKindOfGame) == kCampaign ? SignedShort(game + kDifficulty) : kNormal;
    const uint32_t ticks = Signed16(TicksOnStack(ctx, table, table, Real(table + difficulty * 4)));
    return Call(ctx, base, game_allegiance_add, one, one == friends ? 1u : 0u, two, two == friends ? 1u : 0u, kMostHits, ticks);
})

// Divides actors among the seats of vehicles. First the most useful seats, each for the actor that fits best; actors with dangerous
// weapons are kept for the seats where they can use them.
//   In:  r3 the actors, 4 bytes each, at most 320
//        r4 actorCount: how many
//        r5 the seats: {vehicle, seat, its bits}, 12 bytes each, at most 320
//        r6 seatCount: how many
//        r7 atOnce: 1 = they sit there at once, 0 = they walk there
//   Out: r3 = how many got a seat
// (name unconfirmed)
H3_REPLACE_INT(82508660, ai_choose_vehicle_seats, {
    const uint32_t atOnce = ctx.r7.u32 & 0xFF, seats = ctx.r5.u32, actors = ctx.r3.u32, home = ctx.r1.u32;
    const int32_t seatCount = int16_t(ctx.r6.u32), actorCount = int16_t(ctx.r4.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 13264);
    constexpr uint32_t kSeatSize = 12, kSeatNumber = 4, kSeatBits = 8, kIsBoardingSeat = 11, kBitBytes = 40;
    constexpr uint32_t kUnit = 20, kTeam = 32, kPlace = 856;
    // In an actor: the vehicle it wants, the part of it with the seat, the seat, how far it has come: 1 begun, 2 near, 3 goes to its seat
    constexpr uint32_t kVehicle = 1360, kSeatOf = 1364, kSeat = 1374, kHowFar = 1376, kSince = 1380, kIsNear = 2, kGoesToSeat = 3;
    // On the stack: how many dangerous actors have no seat, how many got one, two lists of bits, and one such list for each actor
    const uint32_t dangerousAt = frame.Address(0), seatedAt = frame.Address(2), hasSeat = frame.Address(32), isClosed = frame.Address(80);
    const uint32_t usable = frame.Address(256), place = frame.Address(16);
    SetToZero(isClosed, kBitBytes);
    SetToZero(hasSeat, kBitBytes);
    Store8(home + 55, atOnce);
    Store16(dangerousAt, 0);
    Store16(seatedAt, 0);
    Call(ctx, base, memory_fill, usable, 0u, 12800u);
    Store32(frame.Address(4), uint32_t(seatCount));
    if (seatCount <= 0 || actorCount <= 0)
        return 0;
    const uint32_t team = SignedShort(Actor(ctx, Load32(actors)) + kTeam);
    Store32(frame.Address(12), team);
    if (team == kNone)
        return 0;
    const auto SeatAt = [&](uint32_t i) { return seats + i * kSeatSize; };
    const auto ActorAt = [&](uint32_t i) { return Load32(actors + i * 4); };
    const auto UsableBy = [&](uint32_t i) { return usable + i * kBitBytes; };
    const auto IsDangerous = [&](uint32_t unit) { return unit != kNone && True(Call(ctx, base, unit_current_weapon_is_scary, unit)); };
    const uint32_t seatEnd = uint32_t(seatCount), actorEnd = uint32_t(actorCount);

    // Somebody may be near a seat already: they go to it now
    for (uint32_t i = 0; i < seatEnd; ++i)
    {
        const uint32_t seat = SeatAt(i);
        if ((Load32(Load32(seat + kSeatBits)) >> kIsBoardingSeat & 1) != 0)
            continue;
        const uint32_t user = Call(ctx, base, vehicle_seat_get_next_user, Load32(seat), Signed16(Load16(seat + kSeatNumber)), team);
        if (user == kNone || Load16(Actor(ctx, user) + kHowFar) != kIsNear)
            continue;
        const uint32_t data = Actor(ctx, user);
        Call(ctx, base, actor_take_seat, user, Load32(data + kSeatOf), Load16(data + kSeat));
        Store16(data + kHowFar, kGoesToSeat);
        Store16(data + kSince, 0);
    }

    // Who goes to one of these vehicles already? Of the others, count those with dangerous weapons
    uint32_t withoutSeat = actorEnd, dangerous = 0;
    for (uint32_t i = 0; i < actorEnd; ++i)
    {
        const uint32_t data = Actor(ctx, ActorAt(i)), wanted = Load32(data + kVehicle);
        if (wanted != kNone && Load16(data + kHowFar) == kGoesToSeat)
            for (uint32_t k = 0; k < seatEnd; ++k)
                if (Load32(SeatAt(k)) == wanted)
                {
                    SetBit(hasSeat, i);
                    --withoutSeat;
                    break;
                }
        if (!HasBit(hasSeat, i) && IsDangerous(Load32(data + kUnit)))
            ++dangerous;
    }
    Store16(dangerousAt, dangerous);
    if (int32_t(withoutSeat) <= 0)
        return 0;

    // Close the seats that are taken, and those that are more than 15 units away from all actors
    Store32(frame.Address(8), kHundred);
    for (uint32_t i = 0; i < seatEnd; ++i)
    {
        const uint32_t vehicle = Load32(SeatAt(i));
        if (True(Call(ctx, base, vehicle_seat_is_taken, kNone, vehicle, Load16(SeatAt(i) + kSeatNumber), team)))
            SetBit(isClosed, i);
        else if (!True(atOnce))
        {
            double nearest = Real(kLargest);
            Call(ctx, base, object_get_origin, vehicle, place);
            const double x = Real(place), y = Real(place + 4), z = Real(place + 8);
            for (uint32_t k = 0; k < actorEnd; ++k)
            {
                if (HasBit(hasSeat, k))
                    continue;
                const uint32_t own = Actor(ctx, ActorAt(k)) + kPlace;
                const double toX = Single(x - Real(own)), toY = Single(y - Real(own + 4)), toZ = Single(z - Real(own + 8));
                const double squared = Single(toX * toX + Single(toZ * toZ + Single(toY * toY)));
                if (!(squared > nearest))
                    nearest = squared;
            }
            if (nearest > Real(kTooFarSquared))
                SetBit(isClosed, i);
        }
    }

    // Which seats can each actor use? That depends on its animations, so actors with the same ones share the answer
    uint32_t lastSet[3] = {kNone, kNone, kNone}, sameAs = kNone;
    for (uint32_t i = 0; i < actorEnd; ++i)
    {
        if (HasBit(hasSeat, i))
            continue;
        constexpr uint32_t kAnimationsAt = 336;
        const uint32_t data = Actor(ctx, ActorAt(i)), unitData = Data(ctx, Load32(data + kUnit));
        const uint32_t animations = SignedShort(unitData + kAnimationsAt) + unitData;
        const uint32_t set[3] = {Load32(animations + 124), Load32(animations + 136), Load32(animations + 140)};
        if (std::equal(set, set + 3, lastSet))
        {
            Copy(UsableBy(i), UsableBy(sameAs), kBitBytes);
            continue;
        }
        for (uint32_t k = 0; k < seatEnd; ++k)
        {
            if (HasBit(isClosed, k))
                continue;
            const uint32_t unit = Load32(data + kUnit), vehicle = Load32(SeatAt(k)), seat = Load16(SeatAt(k) + kSeatNumber);
            const uint32_t canUse = True(atOnce) ? Call(ctx, base, unit_may_use_seat_animations, unit, vehicle, seat)
                                     : Call(ctx, base, seat_has_boarding_animation, unit, vehicle, seat);
            if (True(canUse))
                SetBit(UsableBy(i), k);
            else
                ClearBit(UsableBy(i), k);
        }
        std::copy(set, set + 3, lastSet);
        sameAs = i;
    }

    // Now take the most useful seat, look for the best actor for it, and so on, until all actors have one
    do
    {
        uint32_t bestSeat = kNone, lastVehicle = kNone, driverIsThere = 0;
        double bestSeatScore = Real(kLowest);
        for (uint32_t i = 0; i < seatEnd; ++i)
        {
            if (HasBit(isClosed, i))
                continue;
            if (const uint32_t vehicle = Load32(SeatAt(i)); vehicle != lastVehicle)
            {
                // How good a seat is depends on whether somebody drives
                lastVehicle = vehicle;
                const uint32_t whole = Call(ctx, base, object_or_carrying_vehicle, vehicle), driverSeat = Call(ctx, base, unit_find_driver_seat,
                    whole);
                driverIsThere = Call(ctx, base, vehicle_seat_is_taken, kNone, whole, driverSeat, team);
            }
            const uint32_t severalAreLeft = int32_t(withoutSeat) > 1 ? 1u : 0u, someAreDangerous = int16_t(dangerous) > 0 ? 1u : 0u;
            Call(ctx, base, vehicle_seat_score_for_actor, Load32(SeatAt(i)), Load16(SeatAt(i) + kSeatNumber), driverIsThere, severalAreLeft,
                someAreDangerous);
            if (const double score = ctx.f1.f64; score > bestSeatScore)
            {
                bestSeat = i;
                bestSeatScore = score;
            }
        }
        if (bestSeat == kNone)
            break;

        // Who fits best? It depends on the weapon and the way to go. Whoever can't use another seat comes first: 100 more
        const uint32_t vehicle = Load32(SeatAt(bestSeat)), seat = Load16(SeatAt(bestSeat) + kSeatNumber);
        const uint32_t whole = Call(ctx, base, object_or_carrying_vehicle, vehicle);
        Call(ctx, base, object_get_origin, vehicle, place);
        const double x = Real(place), y = Real(place + 4), z = Real(place + 8), nothing = Real(kZero);
        double bestScore = nothing;
        uint32_t bestActor = kNone, bestIndex = kNone;
        for (uint32_t i = 0; i < actorEnd; ++i)
        {
            if (HasBit(hasSeat, i) || !HasBit(UsableBy(i), bestSeat) || !True(Call(ctx, base, actor_can_board_vehicle, ActorAt(i), whole, 0u, 0u)))
                continue;
            const uint32_t actor = ActorAt(i), own = Actor(ctx, actor) + kPlace;
            const double toX = Single(x - Real(own)), toY = Single(y - Real(own + 4)), toZ = Single(z - Real(own + 8));
            ctx.f1.f64 = Single(std::sqrt(Single(toX * toX + Single(toZ * toZ + Single(toY * toY)))));
            Call(ctx, base, actor_seat_score_get, actor, vehicle, seat, 0u, atOnce);
            double score = ctx.f1.f64;
            if (int16_t(Call(ctx, base, bits_count_set, UsableBy(i), 320u)) == 1 && score > nothing)
                score = Single(score + Real(kHundred));
            if (score > bestScore)
            {
                bestScore = score;
                bestActor = actor;
                bestIndex = i;
            }
        }

        if (bestActor != kNone && !True(Call(ctx, base, vehicle_seat_is_taken, bestActor, vehicle, seat, team)))
        {
            // Whoever sits somewhere else gets out first
            const uint32_t data = Actor(ctx, bestActor), before = Load32(data + kSeatOf);
            if (before != kNone && before != vehicle && SignedShort(data + kSeat) != Signed16(seat))
            {
                const uint32_t action = frame.Address(192), unit = Load32(data + kUnit);
                SetToZero(action, 52);
                Store32(action, True(atOnce) ? actions::kVehicleExitImmediate : actions::kVehicleExit);
                Call(ctx, base, object_submit_action, unit, action);
            }
            Call(ctx, base, actor_set_vehicle_to_enter, bestActor, whole, 1u);
            ctx.f1.f64 = nothing;
            Call(ctx, base, actor_set_vehicle_seat, bestActor, vehicle, seat, 0u, 1u);
            if (True(atOnce))
            {
                // They need no way to it: the action itself puts them into the seat
                const uint32_t action = frame.Address(128);
                SetToZero(action, 52);
                Store32(action, actions::kVehicleEnter);
                Store32(action + 4, vehicle);
                Store16(action + 8, seat);
                Store8(action + 10, 1);
                Store8(action + 11, 0);
                Call(ctx, base, object_submit_action, Load32(data + kUnit), action);
            }
            // One actor less, and nobody else can use this seat
            if (IsDangerous(Load32(Actor(ctx, bestActor) + kUnit)))
                Store16(dangerousAt, --dangerous);
            Store16(seatedAt, Load16(seatedAt) + 1);
            SetBit(hasSeat, bestIndex);
            for (uint32_t i = 0; i < actorEnd; ++i)
                ClearBit(UsableBy(i), bestSeat);
            --withoutSeat;
        }
        SetBit(isClosed, bestSeat);
    } while (int32_t(withoutSeat) > 0);
    return Load16(seatedAt);
})

// Switches the thinking of units off or on, and that of everybody who sits in them.
//   In:  r3 units: the list of units
//        r4 isOff: 1 = they don't think any more
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(825092F0, ai_braindead_by_unit, {
    const uint32_t units = ctx.r3.u32, isOff = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kActorOfUnit = 364, kThinks = 768, kUsually = 3, kFirstOnIt = 12, kNextOnIt = 8, kType = 154, kUnitTypes = 0x1003;
    // One unit. An actor that shall think again gets back its usual way of thinking, unless it has one
    const auto Switch = [&](uint32_t unitData) {
        const uint32_t actor = Load32(unitData + kActorOfUnit);
        if (actor == kNone)
            return;
        const uint32_t thinksAt = Actor(ctx, actor) + kThinks;
        if (True(isOff))
        {
            Store16(thinksAt, 0);
            Call(ctx, base, actor_stand_still, actor);
        }
        else if (Load16(thinksAt) == 0)
            Store16(thinksAt, kUsually);
    };
    // All units of the list that still exist
    ForEachObject(ctx, base, units, frame.Address(0), [&](uint32_t object) {
        const uint32_t unit = FindUnit(ctx, object);
        if (unit == 0)
            return;
        Switch(unit);
        // And all units that sit in it
        for (uint32_t other = Load32(unit + kFirstOnIt); other != kNone;)
        {
            const uint32_t data = Data(ctx, other);
            if ((ShiftBit(Signed8(Load8(data + kType))) & kUnitTypes) != 0)
                Switch(data);
            other = Load32(data + kNextOnIt);
        }
    });
    return ctx.r3.u32;
})

// Makes units targets that the actors like to shoot at more than at others, or no more.
//   In:  r3 units: the list of units
//        r4 isPreferred: whether they are
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82509680, ai_prefer_target, {
    const uint32_t units = ctx.r3.u32, isPreferred = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kBits = 372, kIsPreferred = 256;
    ForEachObject(ctx, base, units, frame.Address(0), [&](uint32_t object) {
        // Things that are no units, or no longer exist, are left out
        if (const uint32_t unit = FindUnit(ctx, object); unit != 0)
            Store32(unit + kBits, True(isPreferred) ? Load32(unit + kBits) | kIsPreferred : Load32(unit + kBits) & ~kIsPreferred);
    });
    return ctx.r3.u32;
})

// Moves all actors of a squad to a point at once. Their middle comes to the point, and they keep their places among each other.
//   In:  r3 squad: which actors
//        r4 the point
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82509C90, ai_teleport, {
    const uint32_t squad = ctx.r3.u32, point = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    constexpr uint32_t kUnit = 20, kSwarm = 24, kPlace = 856, kIsPartOf = 16;
    const uint32_t vector = frame.Address(0), target = frame.Address(16), newPlace = frame.Address(32), search = frame.Address(48);
    // The sum of all places begins with nothing. Is there such a point, and where?
    Copy(vector, kZeroVector, 12);
    if (!True(Call(ctx, base, cs_point_reference_valid, point)))
        return ctx.r3.u32;
    const uint32_t set = Load32(Load32(Load32(kScenario) + points::kSets) + 4) + (point >> 16) * points::kSetSize;
    Call(ctx, base, ai_point_get_world_position, Load32(set + points::kPoints) + uint16_t(point) * points::kPointSize + points::kPlace, target);
    // Where is the middle of all actors?
    double x = Real(vector), y = Real(vector + 4), z = Real(vector + 8);
    int16_t count = 0;
    ForEachActor(ctx, base, squad, search, [&](uint32_t actor) {
        x = Single(Real(actor + kPlace) + x);
        y = Single(Real(actor + kPlace + 4) + y);
        z = Single(Real(actor + kPlace + 8) + z);
        ++count;
    });
    if (count <= 0)
        return ctx.r3.u32;
    // So far they all move
    const double part = Single(Real(kOne) / Single(double(count)));
    const double moveX = Single(Real(target) - Single(x * part)), moveY = Single(Real(target + 4) - Single(y * part));
    const double moveZ = Single(Real(target + 8) - Single(z * part));
    // (These stay on the stack, as in the original)
    StoreFloat(vector, moveX);
    StoreFloat(vector + 4, moveY);
    StoreFloat(vector + 8, moveZ);
    // Moves one thing, and wakes its physics up
    const auto MoveTo = [&](uint32_t object, uint32_t place) {
        Call(ctx, base, object_move_and_tell, object, place, 0u, 0u, 0u, 0u);
        Call(ctx, base, object_restart_physics, object);
    };
    ForEachActor(ctx, base, squad, search, [&](uint32_t actor) {
        if (uint32_t object = Load32(actor + kUnit); object != kNone)
        {
            // An actor with a body of its own
            StoreFloat(newPlace, Single(Real(actor + kPlace) + moveX));
            StoreFloat(newPlace + 4, Single(Real(actor + kPlace + 4) + moveY));
            StoreFloat(newPlace + 8, Single(Real(actor + kPlace + 8) + moveZ));
            // Whoever sits in a vehicle is moved together with it
            for (uint32_t whole = object; whole != kNone; whole = Load32(Data(ctx, whole) + kIsPartOf))
                object = whole;
            MoveTo(object, newPlace);
            ForgetDestination(ctx, base, Actor(ctx, Load32(search)));
            return;
        }
        if (Load32(actor + kSwarm) == kNone)
            return;
        // A swarm: move each creature that doesn't sit on somebody
        StoreFloat(target, moveX);
        StoreFloat(target + 4, moveY);
        StoreFloat(target + 8, moveZ);
        for (uint32_t creature = FirstCreature(ctx, actor); creature != kNone;)
        {
            const uint32_t one = creature;
            creature = NextCreature(ctx, one);
            if (Load32(Data(ctx, one) + kIsPartOf) != kNone)
                continue;
            Call(ctx, base, object_get_origin, one, vector);
            StoreFloat(vector, Single(Real(vector) + moveX));
            StoreFloat(vector + 4, Single(moveY + Real(vector + 4)));
            StoreFloat(vector + 8, Single(Real(vector + 8) + Single(moveZ + Real(kAboveGround))));
            MoveTo(one, vector);
        }
    });
    return ctx.r3.u32;
})

// Lets an actor say a line of the story to a player, and look at them for two seconds. It takes the first actor of the squad, and the
// player whom this actor knows well and who is near.
//   In:  r3 squad: who
//        r4 line: which line
//   Out: r3 = how long the line is, in ticks of 30 per second
// (name unconfirmed)
H3_REPLACE_INT(8250A858, ai_play_line_at_player, {
    const uint32_t squad = ctx.r3.u32, line = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    constexpr uint32_t kIsPlayer = 45, kHowWell = 28;
    constexpr uint32_t kLookImportance = 2192, kLookFor = 2194, kLookAt = 2196, kLookObject = 2200, kAnObject = 7, kOfTheStory = 2;
    const uint32_t lengthAt = frame.Address(0), search = frame.Address(16);
    const double nothing = Real(kZero);
    double length = nothing;
    if (line != kNone)
    {
        // The first actor that is meant says it
        Call(ctx, base, ai_reference_search_begin, squad, search);
        if (Call(ctx, base, squad_actors_iterator_next, search) != 0)
        {
            const uint32_t handle = Load32(search);
            // How long does it take, in seconds? Without such a line it is 0
            StoreFloat(lengthAt, nothing);
            Call(ctx, base, actor_say_prepared_line, handle, kNone, 0u, line, lengthAt);
            if (Real(lengthAt) > nothing)
                length = Real(lengthAt);

            // Go through all that it knows about, and choose the best player
            const uint32_t actor = Actor(ctx, handle);
            uint32_t best = kNone;
            double bestValue = nothing;
            for (uint32_t one = Load32(actor + knowledge::kFirstKnown); one != kNone;
                one = Load32(knowledge::Known(ctx, one) + knowledge::kNextKnown))
            {
                const uint32_t known = knowledge::Known(ctx, one);
                if (Load8(knowledge::SharedOf(ctx, known) + kIsPlayer) == 0)
                    continue;
                // 1 or 2: it knows for certain where they are. Within 15 units a nearer one counts more
                const int32_t howWell = Byte(known + kHowWell);
                double value = Real(howWell >= 1 && howWell <= 2 ? kALot : kALittle);
                if (const double distance = Real(known + knowledge::kDistance); distance < Real(kFifteen))
                    value = Single(Single(Real(kFifteen) - distance) + value);
                if (value > bestValue)
                {
                    bestValue = value;
                    best = one;
                }
            }
            // Look at them, if it has nothing more important to look at
            if (best != kNone && Short(actor + kLookImportance) <= int32_t(kOfTheStory))
            {
                Store16(actor + kLookFor, TicksOnStack(ctx, lengthAt, lengthAt, Real(kTwo)));
                Store32(actor + kLookAt, kAnObject);
                Store32(actor + kLookObject, Load32(knowledge::Known(ctx, best) + knowledge::kObject));
                Store16(actor + kLookImportance, kOfTheStory);
            }
        }
    }
    // The script waits that long
    Store32(lengthAt, ToWhole(Single(length * Real(kThirty) + Real(kHalf))));
    return Signed16(Load32(lengthAt));
})

// Tells how far the nearest player is from a point of a set.
//   In:  r3 point: the point's description: {.., +32 its place, ..}
//   Out: r3 = the distance in quarters of a unit, or 32767 without players
// (name unconfirmed)
H3_REPLACE_INT(8250AB20, script_point_get_player_distance, {
    const uint32_t point = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kFarthest = 32767;
    const uint32_t place = frame.Address(8), playerPlace = frame.Address(24), search = frame.Address(52);
    // Where is the point now? It can belong to something that moves
    Call(ctx, base, ai_point_get_world_position, point + points::kPlace, place);
    const double x = Real(place), y = Real(place + 4), z = Real(place + 8);
    const auto NextPlayer = [&] {
        const uint32_t player = Call(ctx, base, data_iterator_next, search);
        Store32(frame.Address(48), player);
        return player;
    };
    uint32_t nearest = kFarthest;
    BeginTableSearch(search, TlsSlot(ctx, kPlayers));
    while (const uint32_t player = NextPlayer())
    {
        const uint32_t unit = UnitOfPlayer(player);
        if (unit == kNone)
            continue;
        // How far away is this player?
        Call(ctx, base, object_get_origin, unit, playerPlace);
        const double toX = Single(Real(playerPlace) - x), toY = Single(Real(playerPlace + 4) - y), toZ = Single(Real(playerPlace + 8) - z);
        const double distance = Single(std::sqrt(Single(toY * toY + Single(toX * toX + Single(toZ * toZ)))));
        const double quarters = Single(distance * Real(kFour));
        // Keep the smallest one
        if (quarters < Single(double(int16_t(nearest))))
        {
            Store64(place, uint64_t(int64_t(int32_t(ToWhole(quarters)))));
            nearest = uint16_t(ToWhole(quarters));
        }
    }
    return nearest;
})

// Compares two entries for sorting: {number, distance}, the shorter distance first.
//   In:  r3 first: the first entry
//        r4 second: the second entry
//   Out: r3 = 0 if the first one comes before the second
// (name unconfirmed)
H3_REPLACE_INT(8250AC38, distance_entries_compare, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    Store32(home + 20, first);
    Store32(home + 28, second);
    if (Short(home + 22) < Short(home + 30))
        return 0;
    return 1;
})

// Prepares the list of the moving things on which actors can walk, when another part of the level is loaded.
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8250CB50, reference_frames_begin_new_part, {
    GuestFrame frame(ctx, base, 272032);
    constexpr uint32_t kMost = 150, kPlaceSize = 68, kHandle = 12;
    const uint32_t objects = frame.Address(0), count = Call(ctx, base, object_places_collect, Load32(kScenario), 0u, objects);
    // Forget the old ones: {the object, +4 and +6 what belongs to it}
    for (uint32_t i = 0; i < kMost; ++i)
    {
        const uint32_t one = TlsSlot(ctx, tls::kReferenceFrames) + i * 8;
        Store32(one, kNone);
        Store16(one + 4, 0);
        Store16(one + 6, 0);
    }
    // Enter all machines, crates and Scarabs of the level that exist now
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
        if (const uint32_t object = Load32(objects + i * kPlaceSize + kHandle); object != kNone)
            Call(ctx, base, reference_frame_attach_object, object);
    return ctx.r3.u32;
})
