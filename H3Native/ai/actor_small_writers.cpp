// Small functions of actors (the AI's soldiers) and their squads: how fast to steer, whether to give up a search, which
// command script may run, and going through all squads and actors that belong to something.
//
// Actors have 2700 bytes each, squads 176. A squad knows its first actor, and each actor the next one; so do squads that
// have the same task.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kActorBytes = 2700;
    constexpr uint32_t kPropReferenceBytes = 60;
    constexpr uint32_t kCommandScriptBytes = 392;  // TLS 148

    constexpr uint32_t kRealThree = 0x820242D4;  // 3.0
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealTen = 0x82022850;  // 10.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealTenth = 0x82022DBC;  // 0.1
    constexpr uint32_t kRealFourFifths = 0x82022510;  // 0.8
    constexpr uint32_t kRealQuarter = 0x82033BC0;  // 0.25
    constexpr uint32_t kRealFifteenth = 0x8203AA44;  // 1 / 15
    constexpr uint32_t kRealFive = 0x82024264;  // 5.0
    constexpr uint32_t kRealFifteen = 0x82022BBC;  // 15.0
    constexpr uint32_t kRealTwoAndHalf = 0x82022C0C;  // 2.5
    constexpr uint32_t kRealSix = 0x820397E4;  // 6.0
    constexpr uint32_t kRealFifth = 0x8203385C;  // 0.2
    constexpr uint32_t kTargetNone = 0x8272D274;  // "none", as a place to shoot from
    constexpr uint32_t kSquadBytes = 176;       // TLS 132
    constexpr uint32_t kSquadGroupBytes = 36;   // TLS 324
    constexpr uint32_t kMaximumSteps = 1u << 16;

    // An element of one of the game's tables: which slot has the table, which element, and how large each one is
    uint32_t Element(const PPCContext& ctx, uint32_t slot, uint32_t index, uint32_t bytes)
    {
        // A data array's elements are at +68; the lower half of a handle is the number
        return objects::Load32(objects::TlsSlot(ctx, slot) + kDataOffset) + (index & 0xFFFF) * bytes;
    }
    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
}

// Prepares a record for looking for a place near a point.
//   In:  r3 record; r4 point; r6 and r7 passed on; f1 how far at most
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82505260, ranged_record_initialize, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t record = ctx.r3.u32, point = ctx.r4.u32;
    double range = ctx.f1.f64;
    StoreOverlay memory(stores);
    // The square too: comparing squares saves a square root
    double squared = Single(range * range);
    memory.Store32(record + 48, SingleBits(range));
    memory.Store32(record + 52, SingleBits(squared));
    // What the caller has given
    memory.Store16(record + 46, uint16_t(ctx.r6.u32));
    memory.Store16(record + 44, uint16_t(ctx.r7.u32));
    uint32_t tls = memory.Load32(ctx.r13.u32);
    // The place: x, y and z
    memory.Store32(record + 60, memory.Load32(point + 0));
    memory.Store32(record + 64, memory.Load32(point + 4));
    uint32_t z = memory.Load32(point + 8);
    // And no links to others yet
    memory.Store32(record + 56, 0xFFFFFFFF);
    memory.Store32(record + 72, 0xFFFFFFFF);
    memory.Store32(record + 68, z);
    // The AI is turned on: begin with the first clump (a group of actors who fight together)
    if (memory.Load8(memory.Load32(tls + 112) + 1) != 0)
    {
        uint32_t word = memory.Load32(tls + 160);
        memory.Store32(record + 28, 0xFFFFFFFF);
        memory.Store32(record + 24, 0xFFFFFFFF);
        memory.Store32(record + 20, word);
    }
    memory.Store32(record + 56, 0xFFFFFFFF);
    return record;
})

// Works out how expensive a move is for a search for a way: what is far, needs a turn or goes the wrong way costs
// more.
//   In:  r3 passed through; r6 state {+1 other side, +4 and +8 (the result), +12 and +16 direction}; f1 and f2
//        distances; on the stack: a wanted direction, or 0
//   Out: r3 as it came
// (name unconfirmed: what exactly it rates isn't known)
H3_REPLACE_STORES(8256AF20, movement_rate_compute, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t state = ctx.r6.u32;
    double a = ctx.f1.f64, speed = ctx.f2.f64;
    double slope = Real(state + 4);
    uint32_t pair = objects::Load32(ctx.r1.u32 + 84);
    if (!std::isfinite(a) || !std::isfinite(speed) || !std::isfinite(slope))
        return std::nullopt;
    double zero = Real(kRealZero), one = Real(kRealOne);
    // On which side is it, and does that fit?
    bool down = slope < zero;
    bool moving = speed > zero;
    uint8_t flag = objects::Load8(state + 1);
    // Begin with 10; each thing that speaks against it divides
    double rate = Real(kRealTen);
    if ((down || flag != 0) && moving)
    {
        // It goes down, or it is in a hurry: the faster, the harder
        double scaled = Single(speed * Real(kRealFifteenth));
        rate = Single(rate / Single(scaled * Real(kRealHalf) + one));
    }
    double tenth = Real(kRealTenth);
    if ((flag ^ uint8_t(down)) != 0)
        rate = Single(rate / Single(a * tenth + one));
    if (flag != 0)
        rate = Single(rate * Real(kRealFourFifths));
    // How steep it is counts as well
    rate = Single(rate / Single(ppc::Abs(slope) * tenth + one));
    // How well does the direction fit the wanted one? 1 for exactly (3 + 1 divided by 4), a half for the opposite
    if (pair != 0)
    {
        double x = Real(state + 12), y = Real(state + 16), px = Real(pair + 0), py = Real(pair + 4);
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(px) || !std::isfinite(py))
            return std::nullopt;
        // The dot product of the two directions: 1 for the same, -1 for the opposite
        double sum = Single(px * x);
        sum = Single(y * py + sum);
        sum = Single(sum + Real(kRealThree));
        sum = Single(sum * rate);
        rate = Single(sum * Real(kRealQuarter));
    }
    stores.Store32(state + 8, SingleBits(rate));
    return ctx.r3.u32;
})

// Gives the point an actor wants to look at after a while, if it is still of any use.
//   In:  r3 actor {+1720 flag 0x20: there is one, +2080 point, +2100 how often still}; r4 where to put it
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(82515AE8, actor_pending_point_consume, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t actor = Element(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t flags = objects::Load32(actor + 1720);
    if ((flags & 0x20) == 0)
        return 0;
    // How far before or behind a plane is it? The plane goes with the actor
    double d = Single(Real(actor + 2084) * Real(actor + 860));
    d = Single(Real(actor + 2088) * Real(actor + 864) + d);
    d = Single(Real(actor + 2080) * Real(actor + 856) + d);
    d = Single(d - Real(actor + 2092));
    bool ok = false;
    if (!(d > Real(actor + 2096)))
    {
        int32_t count = int16_t(objects::Load16(actor + 2100));
        // It may still be used, and the actor doesn't do anything else
        if (count != 0 && (flags & 0x8) == 0)
        {
            // Hand out the place, and count it as used
            uint32_t x = objects::Load32(actor + 2080), y = objects::Load32(actor + 2084), z = objects::Load32(actor + 2088);
            stores.Store32(ctx.r4.u32 + 0, x);
            stores.Store32(ctx.r4.u32 + 4, y);
            stores.Store32(ctx.r4.u32 + 8, z);
            if (count > 0)
                stores.Store16(actor + 2100, uint16_t(count - 1));
            ok = true;
        }
    }
    if (ok)
        return 1;
    // No use any more: forget it
    stores.Store32(actor + 1720, flags & ~0x20u);
    stores.Store16(actor + 2100, 0);
    return 0;
})

// One of the last rules by which an AI character rates a place where it could stand and shoot: 15 points for the best grade, 5 for
// the second, and a worse one is out.
//   In:  r4 the choice {+20 keep places that are out, +1816 whether this rule counts, +1860 it matters less, +1920 the most points
//        possible}; r5 the place {+8 a grade, 0 = best, +48 how far the target is, squared, +76 it is possible, +77 a rule speaks
//        against it, +88 its points}, or 0: then add the most points that this rule can give to +1920
//   Out: r3 = 1 it stays possible, 0 it is out
// (name unconfirmed; it is in the list of last rules at 0x82022660)
H3_REPLACE_STORES(82561548, firing_position_rule_grade, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t choice = ctx.r4.u32, place = ctx.r5.u32;
    StoreOverlay memory(stores);
    if (memory.Load8(choice + 1816) != 0)
    {
        // The choice can say that this matters less: then there are fewer points, and no place is out
        bool mattersLess = memory.Load8(choice + 1860) != 0;
        // No place: what is the most that this rule can give?
        if (place == 0)
        {
            double points = Real(memory, mattersLess ? kRealSix : kRealFifteen);
            memory.Store32(choice + 1920, SingleBits(Single(Real(memory, choice + 1920) + points)));
            return 1;
        }
        // Points for a good grade
        uint32_t grade = uint32_t(int32_t(int16_t(memory.Load16(place + 8))));
        double points = Real(memory, kRealZero);
        if (grade < 1)
            points = Real(memory, mattersLess ? kRealSix : kRealFifteen);
        else if (grade == 1)
            points = Real(memory, mattersLess ? kRealTwoAndHalf : kRealFive);
        // A bad grade: the place is out, unless the choice wants to keep such places
        else if (!mattersLess)
        {
            memory.Store8(place + 77, 1);
            if (memory.Load8(choice + 20) == 0)
                memory.Store8(place + 76, 0);
        }
        memory.Store32(place + 88, SingleBits(Single(Real(memory, place + 88) + points)));
    }
    if (place == 0)
        return 1;
    return memory.Load8(place + 76);
})

// Begins to obey the level's script.
//   In:  r4 the behavior's state {+41 it is over, +42: both cleared}
//   Out: r3 = 1
// (name from the game's own list of behaviors: "obey")
H3_REPLACE_STORES(82537950, behavior_obey_begin, {
    stores.Store8(ctx.r4.u32 + 42, 0);
    stores.Store8(ctx.r4.u32 + 41, 0);
    return 1;
})

// Lets an actor give back its place among those who may do something at the same time.
//   In:  r4 state {+70 flag 1: it has one}; r5 who counts them {+148 how many}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82541F68, actor_flag_release_counted, {
    uint32_t owner = ctx.r4.u32, counter = ctx.r5.u32;
    StoreOverlay memory(stores);
    // It has no place to give back
    if ((memory.Load16(owner + 70) & 1) == 0)
        return ctx.r3.u32;
    // One less, and note that this actor no longer has one
    memory.Store16(counter + 148, uint16_t(memory.Load16(counter + 148) - 1));
    memory.Store16(owner + 70, uint16_t(memory.Load16(owner + 70) & 0xFFFE));
    return ctx.r3.u32;
})

// Begins to leave cover, to see an enemy that is hidden. Only if the actor doesn't see that one well.
//   In:  r3 actor; r4 the behavior's state
//   Out: r3 = 1, or 0 when it can't begin
// (name from the game's own list of behaviors: "uncover")
H3_REPLACE_STORES(8253D9B8, behavior_uncover_begin, {
    uint32_t actor = Element(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t reference = objects::Load32(actor + 1196);
    // Without a target there is nothing to come out for
    if (reference == 0xFFFFFFFF)
        return 0;
    uint32_t prop = Element(ctx, tls::kPropReferences, reference, kPropReferenceBytes);
    // The upper four bits say how well it sees the target
    uint32_t nibble = (uint32_t(objects::Load8(prop + 30)) << 24) & 0xF0000000u;
    // 2 and more: it sees that one well enough from here
    if (!(int32_t(nibble) < 0x20000000))
        return 0;
    // Begin with an empty state
    stores.Store8(ctx.r4.u32 + 36, 0);
    stores.Store8(ctx.r4.u32 + 37, 0);
    stores.Store16(ctx.r4.u32 + 38, 0);
    return 1;
})

// Whether an actor may run a new command script: not if it runs already, or if a more important one does.
//   In:  r3 actor; r4 script; r5 how important; r6 where to put whether another one runs, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(824FBFF8, actor_command_scripts_allow, {
    StoreOverlay memory(stores);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    uint32_t actors = memory.Load32(tls + tls::kActors);
    uint32_t actor = memory.Load32(actors + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * kActorBytes;
    uint32_t handle = memory.Load32(actor + 2688);
    int32_t limit = int16_t(ctx.r5.u32);
    uint32_t out = ctx.r6.u32;
    // Go through the scripts it has; they form a list
    for (uint32_t steps = 0; int32_t(handle) != -1; steps++)
    {
        uint32_t scripts = memory.Load32(tls + tls::kCommandScripts);
        if (steps > uint32_t(int32_t(memory.Load32(scripts + 32))) || steps > 0x10000)
            return std::nullopt;
        uint32_t script = memory.Load32(scripts + kDataOffset) + (handle & 0xFFFF) * kCommandScriptBytes;
        // The one we were asked about, or one that is at least as important: no
        if (memory.Load32(script + 12) == ctx.r4.u32)
            return 0;
        if (int32_t(int16_t(memory.Load16(script + 32))) >= limit)
            return 0;
        if (out != 0)
            memory.Store8(out, 1);
        // On to the next script in the list
        handle = memory.Load32(script + 16);
    }
    return 1;
})

// Whether a player needs a vehicle, as the AI sees it: the script functions ai_player_needs_vehicle and
// ai_player_any_needs_vehicle ask
// this. A change only counts after 5 seconds; until then the answer is still the old one.
//   In:  r3 which player: an entry of the "ai player state globals" {+0 player or NONE, +26 needs one, +28 in which tick that
//        changed}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(824FADB8, ai_player_state_needs_vehicle, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t tls = objects::Load32(ctx.r13.u32);
    // Find the entry (44 bytes each); it may be empty
    uint32_t entry = objects::Load32(tls + 388) + uint32_t(int32_t(int16_t(ctx.r3.u32)) * 44);
    if (int32_t(objects::Load32(entry + 0)) == -1)
        return 0;
    uint32_t start = objects::Load32(entry + 28);
    uint8_t flag = objects::Load8(entry + 26);
    uint32_t time = objects::Load32(tls + tls::kGameTimeGlobals);
    // How many ticks a second has, and how many have gone by since the start
    int64_t tps = int16_t(objects::Load16(time + 4));
    int32_t ticks = int32_t(objects::Load32(time + 12) - start);
    // The original leaves its numbers on the stack; so do we
    stores.Store64(ctx.r1.u32 - 16, uint64_t(tps));
    // Seconds times ticks per second, plus a half to round to the nearest
    double scaled = Single(Single(double(tps)) * Real(kRealFive) + Real(kRealHalf));
    int32_t limit = ppc::Fctiwz(scaled);
    stores.Store32(ctx.r1.u32 - 16, uint32_t(limit));
    if (ticks < limit)
        return flag == 0 ? 1 : 0;
    return flag;
})

namespace
{
    // On to the next group of squads. (The code of squad_group_iterator_next)
    std::optional<uint32_t> SquadGroupIteratorNext(StoreOverlay& memory, const PPCContext& ctx, uint32_t iterator)
    {
        uint32_t tlsBase = memory.Load32(ctx.r13.u32);
        auto element = [&](uint32_t slot, uint32_t index, uint32_t bytes) {
            return memory.Load32(memory.Load32(tlsBase + slot) + kDataOffset) + (index & 0xFFFF) * bytes;
        };
        for (uint32_t steps = 0;; steps++)
        {
            if (steps > kMaximumSteps)
                return std::nullopt;
            // It was at the end already
            if (memory.Load32(iterator + 0) == 0)
                return 0;
            // There is another squad in this group: give it, and note the one after it
            if (int32_t(memory.Load32(iterator + 12)) != -1)
            {
                uint32_t index = memory.Load32(iterator + 12), previous = memory.Load32(iterator + 8);
                uint32_t squad = element(tls::kSquads, index, kSquadBytes);
                memory.Store32(iterator + 8, index);
                memory.Store32(iterator + 16, previous);
                memory.Store32(iterator + 12, uint32_t(int32_t(int16_t(memory.Load16(squad + 120)))));
                return squad;
            }
            uint32_t group = memory.Load32(iterator + 0);
            // That was the group where it began: the end
            if (group == memory.Load32(iterator + 4))
            {
                memory.Store32(iterator + 0, 0);
                return 0;
            }
            // Groups can be in groups. Those within come first
            uint32_t child = memory.Load32(group + 12);
            // None: on to the group it is in
            if (int32_t(child) == -1)
            {
                // The group that this one belongs to
                uint32_t next = memory.Load32(memory.Load32(iterator + 0) + 16);
                memory.Store32(iterator + 0, element(tls::kSquadGroups, next, kSquadGroupBytes));
            }
            else
            {
                // It has groups in it: go down to the deepest first one
                do
                {
                    if (++steps > kMaximumSteps)
                        return std::nullopt;
                    uint32_t at = element(tls::kSquadGroups, child, kSquadGroupBytes);
                    memory.Store32(iterator + 0, at);
                    child = memory.Load32(at + 4);
                } while (int32_t(child) != -1);
            }
            // And begin with that group's first squad
            memory.Store32(iterator + 12, memory.Load32(memory.Load32(iterator + 0) + 8));
        }
    }
}

// Goes on to the next squad of a group of squads, and of the groups within it.
//   In:  r3 cursor {+0 group, +4 the group where it began, +8 squad, +12 next squad, +16 squad before}
//   Out: r3 = squad's address, 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(8254E888, squad_group_iterator_next, {
    StoreOverlay memory(stores);
    return SquadGroupIteratorNext(memory, ctx, ctx.r3.u32);
})

// Lets an actor remember which firing positions it has had lately; four at most.
//   In:  r3 actor {+1462 the last place, +1464 four places of 6 bytes}; r4 firing position; r5 whether it was good,
//        or so
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(82562330, actor_recent_value_add, {
    int32_t value = ctx.r4.s32;
    uint8_t flag = uint8_t(ctx.r5.u32);
    StoreOverlay memory(stores);
    // None
    if (value == int32_t(memory.Load32(kTargetNone)))
        return ctx.r3.u32;
    uint32_t actor = Element(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t slots = actor + 1464;
    bool found = false;
    uint32_t result = 0;
    // Does it know it already?
    for (uint32_t i = 0; i < 4; i++)
    {
        uint32_t slot = slots + 6 * i;
        uint32_t word = memory.Load32(slot + 2);
        result = word;
        // Is it the one we look for?
        if (int32_t(word) != value)
            continue;
        found = true;
        result = flag;
        // It wasn't a good place this time: note that
        if (flag == 0)
            memory.Store8(slot + 0, 0);
    }
    if (found)
        return result;
    int32_t next = int32_t(int16_t(memory.Load16(actor + 1462))) + 1;
    // No: overwrite the oldest; after the last place comes the first
    next = int32_t(int16_t(next % 4));
    memory.Store16(actor + 1462, uint16_t(next));
    memory.Store8(slots + uint32_t(next) * 6, flag);
    int32_t index = int32_t(int16_t(memory.Load16(actor + 1462)));
    memory.Store32(slots + uint32_t(index) * 6 + 2, ctx.r4.u32);
    return result;
})

namespace
{
    // Notes two values that an actor will use later. (The code of actor_pending_pair_set)
    void PendingPairSet(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t index, uint32_t pair, bool force)
    {
        uint32_t actor = Element(ctx, tls::kActors, index, kActorBytes);
        // The original leaves it on the stack; so do we
        memory.Store32(sp + 28, pair);
        if (force)
        {
            memory.Store32(actor + 1052, pair);
            memory.Store8(actor + 1056, 0);
            return;
        }
        // Only when it is still the same one: forget it. The original writes 0 first and then the real value; so do
        // we
        if (memory.Load8(actor + 1056) != 0 || memory.Load32(actor + 1052) != pair)
            return;
        memory.Store32(actor + 1052, 0);
        memory.Store32(actor + 1056, 0);
        memory.Store8(actor + 1056, 0);
        memory.Store32(actor + 1052, 0xFFFF);
    }
}

// Notes for an actor which animation it plays by order, or forgets it when it is over.
//   In:  r3 actor; r4 which one (two halves); r5 1 note it, 0 forget it
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_STORES(825286C8, actor_pending_pair_set, {
    StoreOverlay memory(stores);
    PendingPairSet(memory, ctx, ctx.r1.u32, ctx.r3.u32, ctx.r4.u32, uint8_t(ctx.r5.u32) != 0);
    return 0;
})

// A character has climbed over something (vault) or onto it (hoist): its AI forgets what it had noted about that.
//   In:  r3 unit
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(8237BF38, action_vault_or_hoist_ended, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, result = ctx.r3.u32;
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 96, sp);
    uint32_t header = memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + kDataOffset) + ((ctx.r3.u32 << 4) & 0x000FFFF0);
    uint32_t data = memory.Load32(header + 12);
    // Where the unit's record about it is
    uint32_t block = data + uint32_t(int32_t(int16_t(memory.Load16(data + 362))));
    // 0x1003 is the bits of all unit types
    if ((objects::ShiftBit(memory.Load8(header + 3)) & 0x1003) != 0)
    {
        result = memory.Load32(data + 364);
        if (result != 0xFFFFFFFF && memory.Load8(block + 96) == 0)
        {
            PendingPairSet(memory, ctx, sp - 96, result, memory.Load32(block + 92), false);
            result = 0;
        }
    }
    // None. The original writes 0 first and then the real value; so do we
    memory.Store32(block + 92, 0);
    memory.Store32(block + 96, 0);
    memory.Store8(block + 96, 0);
    memory.Store32(block + 92, 0xFFFF);
    return result;
})

// Decides where an actor looks and shoots, by its present order.
//   In:  r3 actor; r4 state {+70 flags}; r5 order {+128 there is a goal, +144 object, +152 direction}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82541E80, actor_firing_mode_select, {
    uint32_t unit = ctx.r4.u32, source = ctx.r5.u32;
    uint32_t actor = Element(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    StoreOverlay memory(stores);
    // Without a goal: where its target is; in a fight it shoots
    if (memory.Load8(source + 128) == 0)
    {
        int32_t state = int32_t(int16_t(memory.Load16(actor + 770)));
        memory.Store16(actor + 1512, 2);
        memory.Store32(actor + 1516, 2);
        // Not in a fight: only look there
        if (state < 7)
            return ctx.r3.u32;
        memory.Store32(actor + 1516, 2);
        memory.Store8(actor + 1636, 1);
        memory.Store16(actor + 1512, 4);
        return ctx.r3.u32;
    }
    // Into a certain direction. The flags say which kind of goal it is
    uint32_t flags = uint32_t(int32_t(int16_t(memory.Load16(unit + 70))));
    if ((flags & 2) != 0 && (flags & 4) != 0)
    {
        uint32_t fifth = objects::FloatRegisterBits(memory.Load32(kRealFifth));
        memory.Store16(actor + 1512, 4);
        memory.Store32(actor + 1516, 5);
        for (uint32_t o = 0; o < 12; o += 4)
            memory.Store32(actor + 1520 + o, memory.Load32(source + 152 + o));
        // For a fifth of a second
        memory.Store32(actor + 1760, fifth);
        memory.Store8(actor + 1567, 1);
        return ctx.r3.u32;
    }
    // Or it looks at an object
    memory.Store16(actor + 1536, 2);
    uint32_t value = memory.Load32(source + 144);
    memory.Store32(actor + 1540, 7);
    memory.Store32(actor + 1544, value);
    return ctx.r3.u32;
})

namespace
{
    // On to the next squad that is wanted. The original calls a function for this (squad_iterator_next_filtered),
    // which leaves some registers on the stack; so do we. No value: let the original function handle it
    std::optional<uint32_t> SquadIteratorNextFiltered(StoreOverlay& memory, const PPCContext& ctx, uint32_t iterator, uint32_t sp,
        uint32_t lr, uint64_t r30, uint64_t r31)
    {
        constexpr uint32_t kTlsSquadEntries = 368;
        // What the original function leaves on the stack
        memory.Store32(sp - 8, lr);
        cseries::StoreRegister(memory, sp - 24, r30);
        cseries::StoreRegister(memory, sp - 16, r31);
        memory.Store32(sp - 112, sp);
        memory.Store32(iterator + 24, 0xFFFFFFFF);
        // By group
        if (memory.Load32(iterator + 20) != 0xFFFFFFFF)
        {
            std::optional<uint32_t> squad = SquadGroupIteratorNext(memory, ctx, iterator);
            if (!squad)
                return std::nullopt;
            memory.Store32(iterator + 24, memory.Load32(iterator + 8));
            return *squad;
        }
        // By objective: none left
        if (memory.Load32(iterator + 28) == 0xFFFFFFFF)
            return 0u;
        uint32_t tlsBase = memory.Load32(ctx.r13.u32);
        uint32_t entryIndex = memory.Load16(iterator + 34);
        int32_t entry = int16_t(uint16_t(entryIndex));
        for (uint32_t steps = 0;; steps++)
        {
            if (steps > kMaximumSteps)
                return std::nullopt;
            // The present squad, and the next one of the same objective
            uint32_t current = memory.Load32(iterator + 28);
            memory.Store32(iterator + 24, current);
            uint32_t squad = memory.Load32(memory.Load32(tlsBase + tls::kSquads) + kDataOffset) + (current & 0xFFFF) * kSquadBytes;
            if (entry == -1)
                memory.Store32(iterator + 28, 0xFFFFFFFF);
            else
            {
                int32_t next = int16_t(memory.Load16(squad + 168));
                memory.Store32(iterator + 28, uint32_t(next));
                // At the end of those with a task: go on with those without one
                if (next == -1 && memory.Load8(iterator + 36) == 0)
                {
                    uint32_t element = memory.Load32(memory.Load32(tlsBase + kTlsSquadEntries) + kDataOffset) + entryIndex * 10;
                    int32_t first = int16_t(memory.Load16(element + 6));
                    memory.Store8(iterator + 36, 1);
                    memory.Store32(iterator + 28, uint32_t(first));
                }
            }
            if (squad != 0)
            {
                // Has it the task that is wanted? -1 is any
                int32_t filter = int16_t(memory.Load16(iterator + 32));
                if (filter == -1)
                    return squad;
                // The squad may have a new task already; then that one counts
                uint8_t flag = memory.Load8(squad + 170);
                if (flag != 0)
                {
                    if (int16_t(memory.Load16(squad + 102)) == filter)
                        return squad;
                }
                else if (int16_t(memory.Load16(squad + 98)) == filter)
                    return squad;
            }
            // The end of this list. Is there another one to go through?
            memory.Store32(iterator + 24, 0xFFFFFFFF);
            if (memory.Load32(iterator + 28) == 0xFFFFFFFF)
                return 0u;
        }
    }
}

// Goes on to the next squad of a group, or of an objective: all of them, or those with a certain task.
//   In:  r3 cursor {+0 to +16 for a group, +20 group, +24 squad, +28 next squad, +32 task or -1, +34 objective,
//        +36}
//   Out: r3 = squad's address, 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(825063C0, squad_iterator_next_filtered, {
    StoreOverlay memory(stores);
    return SquadIteratorNextFiltered(memory, ctx, ctx.r3.u32, ctx.r1.u32, uint32_t(ctx.lr), ctx.r30.u64, ctx.r31.u64);
})

// Goes on to the next actor of all that an AI handle means: one, a squad, a group, or all with a certain task.
//   In:  r3 cursor {+0 actor, +4 only one, +5 at the end, +8 cursor for the squads, +48 cursor for the actors}
//   Out: r3 = actor's address, 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(820D5040, squad_actors_iterator_next, {
    constexpr uint32_t kAiGlobalsEnabled = 1;
    constexpr uint32_t kAiGlobalsFirstActor = 20;
    constexpr uint32_t kMaxChain = 4096;
    constexpr uint32_t kMaxSquads = 0x10000;
    uint32_t iterator = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    cseries::StoreRegister(memory, sp - 32, ctx.r29.u64);
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    if (memory.Load8(iterator + 5) != 0)
    {
        memory.Store32(iterator + 0, 0xFFFFFFFF);
        return 0u;
    }
    uint32_t tlsBase = memory.Load32(ctx.r13.u32);
    // Only one: give it, and that was all
    if (memory.Load8(iterator + 4) != 0)
    {
        uint32_t actor = memory.Load32(iterator + 0);
        memory.Store8(iterator + 5, 1);
        // Is it there at all?
        if (actor == 0xFFFFFFFF)
            return 0u;
        return (actor & 0xFFFF) * kActorBytes + memory.Load32(memory.Load32(tlsBase + tls::kActors) + kDataOffset);
    }
    uint32_t actors = iterator + 48;
    uint32_t globals = memory.Load32(tlsBase + tls::kAiGlobals);
    for (uint32_t squads = 0;; squads++)
    {
        if (squads > kMaxSquads)
            return std::nullopt;
        // squad_actor_iterator_next(+48).
        // The next actor of this squad
        if (memory.Load8(globals + kAiGlobalsEnabled) != 0 && memory.Load32(actors + 8) != 0xFFFFFFFF)
        {
            uint8_t filter = memory.Load8(actors + 12);
            for (uint32_t steps = 0;; steps++)
            {
                if (steps > kMaxChain)
                    return std::nullopt;
                uint32_t next = memory.Load32(actors + 8);
                memory.Store32(actors + 4, next);
                uint32_t actor = (next & 0xFFFF) * kActorBytes + memory.Load32(memory.Load32(tlsBase + tls::kActors) + kDataOffset);
                memory.Store32(actors + 8, memory.Load32(actor + 28));
                // Only active ones, if that is wanted
                if (filter == 0 || memory.Load8(actor + 9) != 0)
                {
                    if (actor != 0)
                    {
                        memory.Store32(iterator + 0, memory.Load32(iterator + 52));
                        return actor;
                    }
                    break;
                }
                memory.Store32(actors + 4, 0xFFFFFFFF);
                if (memory.Load32(actors + 8) == 0xFFFFFFFF)
                    break;
            }
        }
        // No more: on to the next squad
        std::optional<uint32_t> squad = SquadIteratorNextFiltered(memory, ctx, iterator + 8, frame, 0x820D50F4, 0, ctx.r3.u64);
        if (!squad)
            return std::nullopt;
        if (*squad == 0)
        {
            memory.Store32(iterator + 0, 0xFFFFFFFF);
            memory.Store8(iterator + 5, 1);
            return 0u;
        }
        // squad_actor_iterator_new(+48, +32, 0).
        if (memory.Load8(globals + kAiGlobalsEnabled) != 0)
        {
            uint32_t handle = memory.Load32(iterator + 32);
            memory.Store32(actors + 0, handle);
            memory.Store8(actors + 12, 0);
            memory.Store32(actors + 4, 0xFFFFFFFF);
            // Begin with that squad's first actor
            uint32_t first = handle == 0xFFFFFFFF
                ? globals + kAiGlobalsFirstActor
                : (handle & 0xFFFF) * kSquadBytes + memory.Load32(memory.Load32(tlsBase + tls::kSquads) + kDataOffset) + 108;
            memory.Store32(actors + 8, memory.Load32(first));
        }
    }
})
