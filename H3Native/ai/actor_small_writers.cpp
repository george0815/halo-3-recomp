// Small functions of actors (the AI's soldiers) and their squads: how fast to steer, whether to give up a search, which
// command script may run, and going through all squads and actors that belong to something.
//
// Actors have 2700 bytes each, squads 176. A squad knows its first actor, and each actor the next one; so do squads that
// have the same task.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

H3_GAME_FUNCTION(8211AB20, squad_actor_iterator_new);
H3_GAME_FUNCTION(8211AB80, squad_actor_iterator_next);
H3_GAME_FUNCTION(825063C0, squad_iterator_next_filtered);
H3_GAME_FUNCTION(825286C8, actor_pending_pair_set);
H3_GAME_FUNCTION(8254E888, squad_group_iterator_next);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    using objects::ShiftBit;
    namespace ppc = cseries::ppc;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kRealThree = 0x820242D4;  // 3.0
    constexpr uint32_t kRealTen = 0x82022850;  // 10.0
    constexpr uint32_t kRealTenth = 0x82022DBC;  // 0.1
    constexpr uint32_t kRealFourFifths = 0x82022510;  // 0.8
    constexpr uint32_t kRealQuarter = 0x82033BC0;  // 0.25
    constexpr uint32_t kRealFifteenth = 0x8203AA44;  // 1 / 15
    constexpr uint32_t kRealFive = 0x82024264;  // 5.0
    constexpr uint32_t kRealFifteen = 0x82022BBC;  // 15.0
    constexpr uint32_t kRealTwoAndHalf = 0x82022C0C;  // 2.5
    constexpr uint32_t kRealSix = 0x820397E4;  // 6.0
    constexpr uint32_t kRealFifth = 0x8203385C;  // 0.2
    constexpr uint32_t kNoFiringPosition = 0x8272D274;  // "none", as a place to shoot from
}

// Prepares a record for looking for a place near a point.
//   In:  r3 record {+20 a walk through the clumps, +44 and +46 passed on, +48 how far at most and +52 its square, +56 NONE, +60 the point, +72
//          NONE}; r4 point; r6 and r7 passed on; f1 how far at most
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82505260, ranged_record_initialize, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t record = ctx.r3.u32, point = ctx.r4.u32, second = ctx.r6.u32, first = ctx.r7.u32;
    const double range = ctx.f1.f64;
    // The square too: comparing squares saves a square root
    StoreFloat(record + 48, range);
    StoreFloat(record + 52, Single(range * range));
    Store16(record + 46, second);
    Store16(record + 44, first);
    Copy(record + 60, point, 12);
    Store32(record + 56, kNone);
    Store32(record + 72, kNone);
    // The AI is turned on: begin with the first clump (a group of actors who fight together)
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
        BeginTableSearch(record + 20, TlsSlot(ctx, tls::kClumps));
    return record;
})

// Works out how expensive a move is for a search for a way: what is far, needs a turn or goes the wrong way costs more.
//   In:  r6 state {+1 other side, +4 slope, +8 the result, +12 and +16 direction}; f1 and f2 distances; on the stack: +84 a wanted direction,
//          or 0
//   Out: r3 as it came
// (name unconfirmed: what exactly it rates isn't known)
H3_REPLACE_INT(8256AF20, movement_rate_compute, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t state = ctx.r6.u32, wanted = Load32(ctx.r1.u32 + 84);
    const double far = ctx.f1.f64, speed = ctx.f2.f64, slope = Real(state + 4), one = Real(kOne), tenth = Real(kRealTenth);
    const bool isDown = slope < Real(kZero), isOther = Load8(state + 1) != 0;
    // Begin with 10; each thing that speaks against the move divides that by 1 or more
    double rate = Real(kRealTen);
    if ((isDown || isOther) && speed > Real(kZero))
        rate = Single(rate / Single(Single(speed * Real(kRealFifteenth)) * Real(kHalf) + one));
    // Down although it should go up, or the other way round: how far it is counts
    if (Load8(state + 1) != (isDown ? 1u : 0u))
        rate = Single(rate / Single(far * tenth + one));
    if (isOther)
        rate = Single(rate * Real(kRealFourFifths));
    // How steep it is counts as well
    rate = Single(rate / Single(ppc::Abs(slope) * tenth + one));
    // How well does the direction fit the wanted one? The product of both is 1 for the same direction and -1 for the opposite.
    // (3 + 1) / 4 leaves the rate as it is, (3 - 1) / 4 halves it
    if (wanted != 0)
    {
        const double fit = Single(Real(state + 16) * Real(wanted + 4) + Single(Real(wanted) * Real(state + 12)));
        rate = Single(Single(Single(fit + Real(kRealThree)) * rate) * Real(kRealQuarter));
    }
    StoreFloat(state + 8, rate);
    return ctx.r3.u32;
})

// Gives the point an actor wants to look at after a while, if it is still of any use.
//   In:  r3 actor {+856 a plane's direction, +1720 flags: 0x20 there is a point, +2080 the point, +2092 and +2096 how far along that direction
//          it may be, +2100 how often it can still be used, or a negative number for always}; r4 where to put it
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82515AE8, actor_pending_point_consume, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actorId = ctx.r3.u32, out = ctx.r4.u32;
    constexpr uint32_t kHasPoint = 0x20, kIsBusy = 8;
    const uint32_t actor = Actor(ctx, actorId), flags = Load32(actor + 1720), point = actor + 2080;
    if ((flags & kHasPoint) == 0)
        return 0;
    // How far is it before or behind the plane, which goes with the actor?
    double far = Single(Real(point + 4) * Real(actor + 860));
    far = Single(Real(point + 8) * Real(actor + 864) + far);
    far = Single(Single(Real(point) * Real(actor + 856) + far) - Real(actor + 2092));
    // It may still be used, and the actor doesn't do anything else: hand it out, and count that
    const uint32_t uses = SignedShort(actor + 2100);
    if (!(far > Real(actor + 2096)) && uses != 0 && (flags & kIsBusy) == 0)
    {
        Copy(out, point, 12);
        if (int32_t(uses) > 0)
            Store16(actor + 2100, uses - 1);
        return 1;
    }
    // No use any more: forget it
    Store32(actor + 1720, flags & ~kHasPoint);
    Store16(actor + 2100, 0);
    return 0;
})

// One of the last rules by which an AI character rates a place where it could stand and shoot: 15 points for the best grade, 5 for the second, and a
// worse one is out.
//   In:  r4 the choice {+20 keep places that are out, +1816 whether this rule counts, +1860 it matters less, +1920 the most points possible};
//          r5 the place {+8 a grade, 0 = best, +76 it is possible, +77 a rule speaks against it, +88 its points}, or 0: then add the most points that
//          this rule can give to +1920
//   Out: r3 = 1 it stays possible, 0 it is out
// (name unconfirmed; it is in the list of last rules at 0x82022660)
H3_REPLACE_INT(82561548, firing_position_rule_grade, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t choice = ctx.r4.u32, place = ctx.r5.u32;
    // When this rule matters less there are fewer points, and no place is out
    const bool counts = Load8(choice + 1816) != 0, mattersLess = Load8(choice + 1860) != 0;
    const double most = Real(mattersLess ? kRealSix : kRealFifteen);
    if (place == 0)
    {
        // No place: what is the most that this rule can give?
        if (counts)
            StoreFloat(choice + 1920, Single(Real(choice + 1920) + most));
        return 1;
    }
    if (counts)
    {
        // Points for a good grade. (Compared without a sign: a grade below 0 counts as a bad one)
        const uint32_t grade = SignedShort(place + 8);
        double points = Real(kZero);
        if (grade < 1)
            points = most;
        else if (grade == 1)
            points = Real(mattersLess ? kRealTwoAndHalf : kRealFive);
        else if (!mattersLess)
        {
            // A bad grade: the place is out, unless the choice wants to keep such places
            Store8(place + 77, 1);
            if (Load8(choice + 20) == 0)
                Store8(place + 76, 0);
        }
        StoreFloat(place + 88, Single(Real(place + 88) + points));
    }
    return Load8(place + 76);
})

// Begins to obey the level's script.
//   In:  r4 the behavior's state {+41 it is over, +42: both cleared}
//   Out: r3 = 1
// (name from the game's own list of behaviors: "obey")
H3_REPLACE_INT(82537950, behavior_obey_begin, {
    const uint32_t state = ctx.r4.u32;
    Store8(state + 42, 0);
    Store8(state + 41, 0);
    return 1;
})

// Lets an actor give back its place among those who may do something at the same time.
//   In:  r4 state {+70 flag 1: it has one}; r5 who counts them {+148 how many}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82541F68, actor_flag_release_counted, {
    const uint32_t state = ctx.r4.u32, counter = ctx.r5.u32;
    constexpr uint32_t kHasPlace = 1;
    if ((Load16(state + 70) & kHasPlace) != 0)
    {
        // One less, and note that this actor no longer has one
        Store16(counter + 148, Load16(counter + 148) - 1);
        Store16(state + 70, Load16(state + 70) & ~kHasPlace);
    }
    return ctx.r3.u32;
})

// Begins to leave cover, to see an enemy that is hidden. Only if the actor doesn't see that one well.
//   In:  r3 actor {+1196 its target, a prop reference}; r4 the behavior's state {+36, +37 and +38 all cleared}
//   Out: r3 = 1, or 0 when it can't begin
// (name from the game's own list of behaviors: "uncover")
H3_REPLACE_INT(8253D9B8, behavior_uncover_begin, {
    const uint32_t actorId = ctx.r3.u32, state = ctx.r4.u32;
    constexpr int32_t kSeesWell = 2;
    // Without a target there is nothing to come out for
    const uint32_t target = Load32(Actor(ctx, actorId) + 1196);
    if (target == kNone)
        return 0;
    // The upper four bits (with a sign) say how well it sees the target
    const int32_t sight = int32_t(Signed8(Load8(TlsElement(ctx, tls::kPropReferences, target, 60) + 30))) >> 4;
    if (sight >= kSeesWell)
        return 0;
    // Begin with an empty state
    Store8(state + 36, 0);
    Store8(state + 37, 0);
    Store16(state + 38, 0);
    return 1;
})

// Whether an actor may run a new command script: not if it runs already, or if a more important one does.
//   In:  r3 actor {+2688 its first command script}; r4 script; r5 how important; r6 where to put whether another one runs, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(824FBFF8, actor_command_scripts_allow, {
    const uint32_t actorId = ctx.r3.u32, script = ctx.r4.u32, importance = ctx.r5.u32, runsAnother = ctx.r6.u32;
    // Go through the scripts it has; they form a list {+12 which script, +16 the next one, +32 how important}
    for (uint32_t running = Load32(Actor(ctx, actorId) + 2688); running != kNone;)
    {
        const uint32_t data = TlsElement(ctx, tls::kCommandScripts, running, 392);
        // The one we were asked about, or one that is at least as important: no
        if (Load32(data + 12) == script || Short(data + 32) >= int32_t(Signed16(importance)))
            return 0;
        if (runsAnother != 0)
            Store8(runsAnother, 1);
        running = Load32(data + 16);
    }
    return 1;
})

// Whether a player needs a vehicle, as the AI sees it: the script functions ai_player_needs_vehicle and ai_player_any_needs_vehicle ask this. A
// change only counts after 5 seconds; until then the answer is still the old one.
//   In:  r3 which player: an entry of the "ai player state globals" {+0 player or NONE, +26 needs one, +28 in which tick that changed}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(824FADB8, ai_player_state_needs_vehicle, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t number = ctx.r3.u32;
    const uint32_t player = TlsSlot(ctx, tls::kAiPlayerStates) + Signed16(number) * 44;
    // Nobody there
    if (Load32(player) == kNone)
        return 0;
    const uint32_t needsOne = Load8(player + 26), clock = TlsSlot(ctx, tls::kGameTimeGlobals), ticks = Load32(clock + 12) - Load32(player + 28);
    // 5 seconds in ticks, plus a half to round to the nearest. Both numbers go over the stack
    const uint32_t scratch = ctx.r1.u32 - 16, perSecond = SignedShort(clock + 4);
    Store64(scratch, uint64_t(int64_t(int32_t(perSecond))));
    const uint32_t wait = ToWhole(Single(Single(double(int32_t(perSecond))) * Real(kRealFive) + Real(kHalf)));
    Store32(scratch, wait);
    if (int32_t(ticks) >= int32_t(wait))
        return needsOne;
    return needsOne == 0 ? 1 : 0;
})

// Goes on to the next squad of a group of squads, and of the groups within it.
//   In:  r3 cursor {+0 group (0 at the end), +4 the group where it began, +8 squad, +12 next squad, +16 squad before}
//   Out: r3 = squad's address, 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(8254E888, squad_group_iterator_next, {
    const uint32_t cursor = ctx.r3.u32;
    const auto Group = [&](uint32_t number) { return TlsElement(ctx, tls::kSquadGroups, number, 36); };
    while (Load32(cursor) != 0)
    {
        // There is another squad in this group: give it, and note the one after it
        const uint32_t number = Load32(cursor + 12);
        if (number != kNone)
        {
            const uint32_t squad = TlsElement(ctx, tls::kSquads, number, 176), before = Load32(cursor + 8);
            Store32(cursor + 8, number);
            Store32(cursor + 16, before);
            Store32(cursor + 12, SignedShort(squad + 120));
            return squad;
        }
        // That was the group where it began: the end. (Groups can be in groups, and those within come first)
        const uint32_t group = Load32(cursor);
        if (group == Load32(cursor + 4))
        {
            Store32(cursor, 0);
            return 0;
        }
        // Is there another group beside this one? Go down to the deepest first one in it. Else up to the one that has them
        uint32_t next = Load32(group + 12);
        if (next == kNone)
            Store32(cursor, Group(Load32(group + 16)));
        while (next != kNone)
        {
            Store32(cursor, Group(next));
            next = Load32(Load32(cursor) + 4);
        }
        // And begin with that group's first squad
        Store32(cursor + 12, Load32(Load32(cursor) + 8));
    }
    return 0;
})

// Lets an actor remember which firing positions it has had lately; four at most.
//   In:  r3 actor {+1462 the last place, +1464 four places of 6 bytes: whether it was good, +2 which one}; r4 firing position; r5 whether it
//          was good, or so
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82562330, actor_recent_value_add, {
    const uint32_t actorId = ctx.r3.u32, position = ctx.r4.u32, isGood = ctx.r5.u32;
    constexpr uint32_t kPlaces = 4;
    if (position == Load32(kNoFiringPosition))
        return actorId;
    // Does it know it already?
    const uint32_t actor = Actor(ctx, actorId);
    const auto Place = [&](uint32_t number) { return actor + 1464 + number * 6; };
    bool isKnown = false;
    uint32_t last = 0;
    for (uint32_t i = 0; i < kPlaces; i++)
    {
        last = Load32(Place(i) + 2);
        if (last != position)
            continue;
        // Yes. If it wasn't a good place this time, note that
        isKnown = true;
        last = isGood & 0xFF;
        if (last == 0)
            Store8(Place(i), 0);
    }
    // No: overwrite the oldest; after the last place comes the first
    if (!isKnown)
    {
        Store16(actor + 1462, uint32_t(int32_t(SignedShort(actor + 1462) + 1) % int32_t(kPlaces)));
        Store8(Place(SignedShort(actor + 1462)), isGood);
        Store32(Place(SignedShort(actor + 1462)) + 2, position);
    }
    return last;
})

// Notes for an actor which animation it plays by order, or forgets it when it is over.
//   In:  r3 actor {+1052 the animation, +1056 1 once it is over, probably}; r4 which one (two halves); r5 1 note it, 0 forget it
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(825286C8, actor_pending_pair_set, {
    const uint32_t actorId = ctx.r3.u32, animation = ctx.r4.u32, isNew = ctx.r5.u32;
    const uint32_t actor = Actor(ctx, actorId);
    Store32(ctx.r1.u32 + 28, animation);
    if ((isNew & 0xFF) != 0)
    {
        Store32(actor + 1052, animation);
        Store8(actor + 1056, 0);
    }
    // Forget it, but only when it is still the same one. 0xFFFF is "none" here: graph 0, animation NONE
    else if (Load8(actor + 1056) == 0 && Load32(actor + 1052) == animation)
    {
        Store32(actor + 1056, 0);
        Store32(actor + 1052, 0xFFFF);
    }
    return 0;
})

// A character has climbed over something (vault) or onto it (hoist): its AI forgets what it had noted about that.
//   In:  r3 unit {+362 where in its data its motor's state begins, +364 its actor}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8237BF38, action_vault_or_hoist_ended, {
    const uint32_t unit = ctx.r3.u32;
    constexpr uint32_t kUnitTypes = 0x1003;  // bipeds, vehicles, giants: a bit for each type
    GuestFrame frame(ctx, base, 16);
    const uint32_t entry = ObjectEntry(ctx, unit), data = Load32(entry + 12), state = data + SignedShort(data + 362);
    // Does an AI control it, and does the actor still wait for this animation?
    uint32_t leftover = unit;
    if ((ShiftBit(Load8(entry + 3)) & kUnitTypes) != 0)
    {
        leftover = Load32(data + 364);
        if (leftover != kNone && Load8(state + 96) == 0)
            leftover = Call(ctx, base, actor_pending_pair_set, leftover, Load32(state + 92), 0);
    }
    // The motor forgets it too. 0xFFFF is "none": graph 0, animation NONE
    Store32(state + 96, 0);
    Store32(state + 92, 0xFFFF);
    return leftover;
})

// Decides where an actor looks and shoots, by its present order.
//   In:  r3 actor {+770 what it is busy with, +1512 how it looks and +1516 at what, +1536 and +1540 the same for the second way, +1567, +1636
//          it shoots, +1760 how long}; r4 state {+70 flags}; r5 order {+128 there is a goal, +144 object, +152 direction}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82541E80, actor_firing_mode_select, {
    const uint32_t actorId = ctx.r3.u32, state = ctx.r4.u32, order = ctx.r5.u32;
    constexpr uint32_t kFights = 7, kGoalFlags = 2 | 4;
    constexpr uint32_t kAtTarget = 2, kInDirection = 5, kAtObject = 7;
    const uint32_t actor = Actor(ctx, actorId);
    if (Load8(order + 128) == 0)
    {
        // Without a goal: where its target is. In a fight it also shoots
        const bool fights = int32_t(SignedShort(actor + 770)) >= int32_t(kFights);
        Store16(actor + 1512, fights ? 4 : 2);
        Store32(actor + 1516, kAtTarget);
        if (fights)
            Store8(actor + 1636, 1);
    }
    else if ((Load16(state + 70) & kGoalFlags) == kGoalFlags)
    {
        // Both flags: into a certain direction, for a fifth of a second
        Store16(actor + 1512, 4);
        Store32(actor + 1516, kInDirection);
        Copy(actor + 1520, order + 152, 12);
        Store32(actor + 1760, Load32(kRealFifth));
        Store8(actor + 1567, 1);
    }
    else
    {
        // Or it looks at an object
        Store16(actor + 1536, 2);
        Store32(actor + 1540, kAtObject);
        Store32(actor + 1544, Load32(order + 144));
    }
    return ctx.r3.u32;
})

// Goes on to the next squad of a group, or of an objective: all of them, or those with a certain task.
//   In:  r3 cursor {+0 to +16 for a group, +20 group, +24 squad, +28 next squad, +32 task or -1, +34 objective, +36 it goes through the squads
//          without a task}
//   Out: r3 = squad's address, 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(825063C0, squad_iterator_next_filtered, {
    const uint32_t cursor = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(cursor + 24, kNone);
    if (Load32(cursor + 20) != kNone)
    {
        // By group: that has a cursor of its own
        const uint32_t squad = Call(ctx, base, squad_group_iterator_next, cursor);
        Store32(cursor + 24, Load32(cursor + 8));
        return squad;
    }
    const uint32_t objective = SignedShort(cursor + 34);
    while (Load32(cursor + 28) != kNone)
    {
        // The present squad, and the next one of the same objective. At the end of those with a task go on with those without one
        const uint32_t number = Load32(cursor + 28), squad = TlsElement(ctx, tls::kSquads, number, 176);
        Store32(cursor + 24, number);
        Store32(cursor + 28, objective != kNone ? SignedShort(squad + 168) : kNone);
        if (objective != kNone && Load32(cursor + 28) == kNone && Load8(cursor + 36) == 0)
        {
            Store8(cursor + 36, 1);
            Store32(cursor + 28, SignedShort(TlsElement(ctx, tls::kObjectives, objective, 10) + 6));
        }
        // Has it the task that is wanted? -1 is any. The squad may have a new task already (+170); then that one counts
        const uint32_t wanted = SignedShort(cursor + 32), task = SignedShort(squad + (Load8(squad + 170) != 0 ? 102 : 98));
        if (squad != 0 && (wanted == kNone || task == wanted))
            return squad;
        Store32(cursor + 24, kNone);
    }
    return 0;
})

// Goes on to the next actor of all that an AI handle means: one, a squad, a group, or all with a certain task.
//   In:  r3 cursor {+0 actor, +4 only one, +5 at the end, +8 cursor for the squads (+32 the squad), +48 cursor for the actors (+52 the actor)}
//   Out: r3 = actor's address, 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(820D5040, squad_actors_iterator_next, {
    const uint32_t cursor = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (Load8(cursor + 5) != 0)
    {
        Store32(cursor, kNone);
        return 0;
    }
    if (Load8(cursor + 4) != 0)
    {
        // Only one: give it, and that was all
        Store8(cursor + 5, 1);
        return Load32(cursor) != kNone ? Actor(ctx, Load32(cursor)) : 0;
    }
    for (;;)
    {
        // The next actor of this squad
        const uint32_t actor = Call(ctx, base, squad_actor_iterator_next, cursor + 48);
        if (actor != 0)
        {
            Store32(cursor, Load32(cursor + 52));
            return actor;
        }
        // There is none: on to the next squad, and there to the first actor
        if (Call(ctx, base, squad_iterator_next_filtered, cursor + 8) == 0)
            break;
        Call(ctx, base, squad_actor_iterator_new, cursor + 48, Load32(cursor + 32), 0);
    }
    Store32(cursor, kNone);
    Store8(cursor + 5, 1);
    return 0;
})
