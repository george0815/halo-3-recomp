// AI targets: picking and checking what to shoot at (docs/ROADMAP.md 6.4).
//
// Which target an actor or player picks, whether a line of fire or a view reaches it, and what the AI remembers about
// targets it saw.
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
#include "types/string_names.h"
#include "types/variables_ai.h"

#include <climits>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209CA90, teams_are_allied);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(820AC230, marker_volume_contains_point);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820ADCF0, character_get_general_properties);
H3_GAME_FUNCTION(820ADF48, object_get_aim_target_position);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820C16F8, actor_get_weapon_ranges);
H3_GAME_FUNCTION(820C9B58, ai_sector_path_test);
H3_GAME_FUNCTION(820CB738, actor_get_squad_leader_relation);
H3_GAME_FUNCTION(820D7C60, object_pair_get_fitness);
H3_GAME_FUNCTION(820FCF30, object_markers_get);

namespace
{
    using namespace h3::native::helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::GuestFunction;
}

// Adds one actor to a running summary of a group of actors: how far their weapons reach. An actor whose relation to
// its squad leader is 3 (actor_get_squad_leader_relation) is only remembered (+76). Others count when their character isn't flagged
// 0x100 and sub_820C16F8 gives their weapon's two ranges.
//   In:  r3 summary; r4 actor handle
//   Out: summary +62 one more, +64 the largest character value (+12), +68 the smallest first range, +72 the
//        largest second range
// (name unconfirmed)
H3_REPLACE_INT(8211DA18, actor_note_target_bounds, {
    uint32_t bounds = ctx.r3.u32, handle = ctx.r4.u32;
    // A place on the stack for the two ranges
    GuestFrame frame(ctx, base, 48);
    uint32_t box = frame.Address(0);
    // What the character's tag says about it in general, or 0
    uint32_t definition = Call(ctx, base, character_get_general_properties, Load32(ActorOf(ctx, handle) + 92));
    uint32_t state = Call(ctx, base, actor_get_squad_leader_relation, handle);
    // The squad's leader: only remember who it is
    if (int16_t(state) == 3)
    {
        Store32(bounds + 76, handle);
        return state;
    }
    // Characters with flag 0x100 don't count
    if (definition != 0 && (Load32(definition) & 0x100) != 0)
        return state;
    // No weapon with a range: nothing to add
    uint32_t found = Call(ctx, base, actor_get_weapon_ranges, handle, 0u, box, box + 4, 0u);
    if (!True(found))
        return found;
    // A default from the game's data, unless the tag has a value above 0
    double radius = Real(kZero + 31880);
    if (definition != 0)
    {
        double own = Real(definition + 12);
        if (own > Real(kZero))
            radius = own;
    }
    // Keep the larger of what the summary has and this actor's value
    double value = Real(bounds + 64);
    StoreFloat(bounds + 64, value > radius ? value : radius);
    // The first range: keep the smaller one
    value = Real(bounds + 68);
    double least = Real(box);
    StoreFloat(bounds + 68, value > least ? least : value);
    // The second range: keep the larger one
    value = Real(bounds + 72);
    double most = Real(box + 4);
    StoreFloat(bounds + 72, value > most ? value : most);
    // One more actor counted
    Store16(bounds + 62, Load16(bounds + 62) + 1);
    return found;
})

// Collects the places of an object behind which AI characters can take cover, 32 at most: a left corner, a right corner, or a
// wall to look over ("hint_corner_left", "hint_corner_right", "hint_bunker").
//   In:  r3 object handle; r4 list of 112-byte entries; r5 list of kinds (u16), or 0
//   Out: the entries, and beside each its kind (2, 1 and 3 in that order); r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(8255A350, object_get_cover_markers, {
    uint32_t source = ctx.r3.u32, entries = ctx.r4.u32, kinds = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Write the same kind beside entries `from` to `to`
    auto Fill = [&](int32_t from, int32_t to, uint32_t kind) {
        for (int32_t i = from; i < to; i = int16_t(i + 1))
            Store16(kinds + uint32_t(i) * 2, kind);
    };
    // First the left corners, up to 32 of them, as kind 2
    uint32_t found = Call(ctx, base, object_markers_get, source, names::kHintCornerLeft, entries, 32u, 0u);
    if (kinds != 0 && int16_t(found) > 0)
        Fill(0, int16_t(found), 2);
    // The lower 16 bits are the count
    int32_t count = int16_t(found);
    uint32_t result = found;  // the first early return gives the callee's r3 as it is
    // Then the other two names, with the kind each one gets
    const uint32_t kNext[][2] = { { names::kHintCornerRight, 1u }, { names::kHintBunker, 3u } };
    for (const auto& next : kNext)
    {
        // The list is full
        if (count >= 32)
            return result;
        // Go on after the last entry (112 bytes each), and take no more than there is room for
        found = Call(ctx, base, object_markers_get, source, next[0], uint32_t(count) * 112 + entries,
            uint32_t(int32_t(int16_t(32 - count))), 0u);
        int32_t end = int16_t(found) + count;
        if (kinds != 0 && count < end)
            Fill(count, end, next[1]);
        // Add them to the count
        count = int16_t(found + uint32_t(count));
        result = uint32_t(count);
    }
    return result;
})

// Tests whether a shot from one point along a direction is clear.
// Casts a ray (sub_820C9B58). Hitting a surface whose flags have 0x100 set still counts as clear.
//   In:  r3 unused; r4 start; r5 direction; r6 collision flags; r7 where to put the distance, or 0
//   Out: r3 = 1 when clear; the distance: how far the ray got, or 1.5 when it went through such a surface
// (name unconfirmed)
H3_REPLACE_INT(8256FEA8, actor_test_firing_line, {
    uint32_t out = ctx.r7.u32;
    // Where the ray writes what it hits
    GuestFrame frame(ctx, base, 64);
    uint32_t hit = frame.Address(0);
    // 1.5, the answer for a surface that shots go through
    double distance = Real(0x82026484);  // 1.5
    // Set the registers by hand, because the original passes its own on in another order
    ctx.r3.u64 = ctx.r4.u64;
    uint64_t sixth = ctx.r6.u64;
    ctx.r6.u64 = ctx.r5.u64;
    ctx.r4.u64 = sixth;
    ctx.r5.u64 = Load32(kUsualPathSettings);
    ctx.r8.u64 = 0;
    ctx.r9.u64 = hit;
    ctx.f1.f64 = distance;
    Call(ctx, base, ai_sector_path_test);
    // Did it hit anything?
    uint32_t blocked = Load8(hit);
    bool keep = false;
    if (blocked != 0)
    {
        // Which surface of the map; both NONE and 65535 mean "not a surface"
        uint32_t surface = Load32(hit + 20);
        if (surface != 0xFFFFFFFF && surface != 65535)
        {
            // Look the surface up in the data of its part of the map
            uint32_t table = Call(ctx, base, structure_bsp_get_pathfinding_data, Load16(hit + 16));
            // Flag 0x100: shots go through this surface, so it counts as clear
            if ((Load16(Load32(table + 16) + surface * 16 + 4) & 0x100) != 0)
            {
                blocked = 0;
                keep = true;
            }
        }
    }
    // Otherwise tell how far the ray really got
    if (!keep)
        distance = Real(hit + 24);
    if (out != 0)
        StoreFloat(out, distance);
    return (blocked & 0xFF) == 0 ? 1u : 0u;
})

// Clears the actor's own entry in the table its target object keeps. The target (object handle at actor +1364) has 64
// entries for allies (from word 326) and 64 for enemies (from word 390); actor +1374 is the index. teams_are_allied
// picks the table.
//   In:  r3 actor handle
//   Out: the entry = NONE; r3 = 1, or 0 when the actor has no slot
// (name unconfirmed)
H3_REPLACE_INT(8251AE28, actor_forget_target_slot, {
    uint32_t actor = Element(objects::TlsSlot(ctx, tls::kActors), ctx.r3.u32, 2700);
    // The actor's place in the target's table; there are 64
    int32_t slot = int16_t(Load16(actor + 1374));
    if (slot < 0 || slot >= 64)
        return 0;
    GuestFrame frame(ctx, base, 32);
    // Which side is the actor on? Team 1 is the players
    uint32_t team = uint32_t(int32_t(int16_t(Load16(actor + 32))));
    // The data of the target object
    uint32_t squad = Load32(Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((Load32(actor + 1364) & 0xFFFF) << 4) + 12);
    // Allies of the players use the first 64 entries, everybody else the 64 after them
    bool allied = team == 1 || True(Call(ctx, base, teams_are_allied, team, 1u));
    Store32(squad + ((allied ? 0u : 64u) + uint32_t(slot) + 326) * 4, 0xFFFFFFFF);
    return 1;
})

// Picks which player to go after, thinking again at most once a second.
// Every player with a unit is scored by sub_820D7C60, and a new best must beat the last by 10%.
// When nobody qualifies, the old target is kept for two seconds as long as it is still in the volume at
// +32 (sub_820AC230).
//   In:  r3 choice {+0 target, +4 time chosen, +12 time it was lost, +32 volume}; r4 passed to the scoring
//   Out: choice +0; when it changes, +4 = now and +8 / +12 = NONE
// (name unconfirmed)
H3_REPLACE_INT(820D7A80, ai_target_pick, {
    uint32_t choice = ctx.r3.u32, other = ctx.r4.u32, r3 = choice;
    double half = Real(kHalf);
    GuestFrame frame(ctx, base, 80);
    uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    // When was the last choice made? NONE means never
    uint32_t since = Load32(choice + 4);
    if (since != 0xFFFFFFFF)
    {
        // How many ticks ago that was, and how many ticks a second has. Adding a half rounds to the nearest
        int32_t elapsed = int32_t(Load32(time + 12) - since), second;
        {
            ppc::FlushModeOff flushModeOff(ctx);
            second = ppc::Fctiwz(Single(Single(double(int16_t(Load16(time + 4)))) + half));
        }
        // The original leaves this number on the stack too
        Store32(frame.Address(0), uint32_t(second));
        // Not a second yet: keep the choice
        if (elapsed <= second)
            return r3;
    }
    // Set up a cursor over all players on the stack
    uint32_t current = frame.Address(0), iterator = frame.Address(4), best = 0xFFFFFFFF;
    double score = Real(kZero), margin = Real(0x820224F4);  // - 40: 1.1
    Store32(iterator + 8, 0xFFFFFFFF);
    Store32(iterator + 4, 0xFFFFFFFF);
    Store32(iterator, objects::TlsSlot(ctx, tls::kPlayers));
    uint32_t unit = Call(ctx, base, data_iterator_next, iterator);
    r3 = unit;
    Store32(current, unit);
    // Go through all players
    while (unit != 0)
    {
        // +40 is the unit the player controls; NONE while waiting to come back
        uint32_t target = Load32(unit + 40);
        if (target != 0xFFFFFFFF)
        {
            // Set the registers by hand: sub_820D7C60 takes floats as well. The score comes back in f1
            ctx.f2.f64 = half;
            ctx.f3.f64 = margin;
            ctx.f4.f64 = score;
            Call(ctx, base, object_pair_get_fitness, choice, other, target);
            double value = ctx.f1.f64, needed;
            {
                ppc::FlushModeOff flushModeOff(ctx);
                // To replace the best so far, it has to be 1.1 times as good
                needed = Single(score * margin);
            }
            if (value > needed)
            {
                best = Load32(unit + 40);
                score = value;
            }
        }
        unit = Call(ctx, base, data_iterator_next, iterator);
        r3 = unit;
        Store32(current, unit);
    }
    // There was a target, but now nobody qualifies
    uint32_t old = Load32(choice);
    if (old != 0xFFFFFFFF && best == 0xFFFFFFFF)
    {
        // Note when that began
        if (Load32(choice + 12) == 0xFFFFFFFF)
            Store32(choice + 12, Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
        // How long has it been like this, and is that less than two seconds?
        uint32_t kept = Load32(choice + 12);
        time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
        int32_t elapsed = int32_t(Load32(time + 12) - kept), limit;
        {
            ppc::FlushModeOff flushModeOff(ctx);
            limit = ppc::Fctiwz(Single((Single(double(int16_t(Load16(time + 4))))) * Real(0x820242D8) + half));  // + 7612: 2
        }
        Store32(frame.Address(0), uint32_t(limit));
        if (elapsed < limit)
        {
            // Without a volume, the old one stays. With one, only while it is inside (an object's position is at
            // +32)
            uint32_t seer = Load32(choice + 32), object = ObjectOf(ctx, old);
            if (seer == 0xFFFFFFFF)
                best = Load32(choice);
            else
            {
                r3 = Call(ctx, base, marker_volume_contains_point, seer, object + 32);
                if (True(r3))
                    best = Load32(choice);
            }
        }
    }
    // The choice has changed: store it, with the time, and forget the rest
    if (Load32(choice) == best)
        return r3;
    Store32(choice, best);
    uint32_t now = Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12);
    Store32(choice + 8, 0xFFFFFFFF);
    Store32(choice + 12, 0xFFFFFFFF);
    Store32(choice + 4, now);
    return r3;
})

// Returns the next actor within range of a point; call it again to continue the search. It walks the clumps (groups
// of actors) that are near enough and on the wanted side, and inside each clump its actors.
//   In:  r3 search {+16 clump iterator, +36 this actor, +40 next actor, +44 which side: 0 allies, 1 enemies,
//        2 everyone, +46 team, +48 extra reach, +52 range squared, +56 this clump, +60 the point}
//   Out: r3 = the actor's data, or 0 when done; search +72 its handle, +76 its squared distance
// (name unconfirmed)
H3_REPLACE_INT(825052D0, ai_find_nearby_actor, {
    uint32_t search = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    // Everything the search needs to go on is kept in the record, so each call goes on where the last one stopped
    for (;;)
    {
        // There is no clump at the moment: look for the next one that fits
        if (Load32(search + 56) == 0xFFFFFFFF)
        {
            uint32_t wanted = 0;
            for (;;)
            {
                uint32_t clump = 0;
                // The AI is switched off
                if (Load8(objects::TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
                    break;
                // The next clump that exists
                uint32_t next = Call(ctx, base, data_iterator_next, search + 20);
                Store32(search + 16, next);
                if (next != 0)
                    clump = next;
                Store32(search + 32, Load32(search + 24));
                // No more clumps: the search is over
                if (clump == 0)
                    break;
                // Which side do we want? 0 is allies, 1 enemies, 2 everyone
                uint32_t mode = uint32_t(int32_t(int16_t(Load16(search + 44))));
                switch (mode)
                {
                case 0:
                case 1:
                {
                    // Compare the clump's team with ours. For 0 the answer is turned around
                    uint32_t enemies = Call(ctx, base, teams_are_enemies, uint32_t(int32_t(int16_t(Load16(clump + 18)))),
                        uint32_t(int32_t(int16_t(Load16(search + 46)))));
                    wanted = mode == 1 ? enemies : ((enemies & 0xFF) == 0 ? 1u : 0u);
                    break;
                }
                case 2:
                    wanted = 1;
                    break;
                }
                // The wrong side
                if (!True(wanted))
                    continue;
                // Is the clump near enough? It is a ball, with its middle at +4 and its radius at +24
                double distance, reach;
                {
                    ppc::FlushModeOff flushModeOff(ctx);
                    reach = Single(Real(clump + 24) + Real(search + 48));
                    double dx = Single(Real(clump + 8) - Real(search + 64)), dy = Single(Real(clump + 12) - Real(search + 68));
                    double dz = Single(Real(clump + 4) - Real(search + 60));
                    distance = Single(std::sqrt(Single(dz * dz + Single(dy * dy + Single(dx * dx)))));
                }
                // Written this way round because a distance that isn't a number (NaN) has to count as too far
                if (!(distance < reach))
                    continue;
                // Take this clump, and begin with its first actor (+32)
                uint32_t found = Load32(search + 32);
                Store32(search + 56, found);
                Store32(search + 40, Load32(Load32(objects::TlsSlot(ctx, tls::kClumps) + 68) + (found & 0xFFFF) * 264 + 32));
                break;
            }
            // None was found
            if (Load32(search + 56) == 0xFFFFFFFF)
                return 0;
        }
        for (;;)
        {
            // The next actor of the clump; remember which one comes after it (+112)
            uint32_t handle = Load32(search + 40), actor = 0;
            if (handle != 0xFFFFFFFF)
            {
                actor = Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (handle & 0xFFFF) * 2700;
                Store32(search + 36, handle);
                Store32(search + 40, Load32(actor + 112));
            }
            // The clump has no more: back to looking for the next one
            if (actor == 0)
            {
                Store32(search + 56, 0xFFFFFFFF);
                break;
            }
            // How far is the actor from the point? The squares are compared, which saves a square root
            double squared;
            {
                ppc::FlushModeOff flushModeOff(ctx);
                double dx = Single(Real(search + 60) - Real(actor + 856)), dz = Single(Real(search + 68) - Real(actor + 864));
                double dy = Single(Real(search + 64) - Real(actor + 860));
                squared = Single(dy * dy + Single(dz * dz + Single(dx * dx)));
            }
            // Again so that NaN is too far
            if (!(squared < Real(search + 52)))
                continue;
            // Near enough: this is the answer
            uint32_t found = Load32(search + 36);
            StoreFloat(search + 76, squared);
            Store32(search + 72, found);
            return actor;
        }
    }
})

// Tells whether a point is behind or beside a unit, more than about 105 degrees off where it faces. Units that are
// dead (+154) or whose tag opts out (+248 bit 0) always answer no. One whose actor is in a special state (+768 is 1,
// or +838 is under 0.2 seconds) always answers yes.
//   In:  r3 unit handle; r4 point
//   Out: r3 = 1 when the point is outside the view, seen from above
// (name unconfirmed)
H3_REPLACE_INT(82327440, unit_target_outside_view, {
    uint32_t handle = ctx.r3.u32, point = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    // 4099 has the bits of all unit types: get the object's data only if it is a unit
    uint32_t unit = Call(ctx, base, object_try_and_get_and_verify_type, handle, 4099u);
    // Not a unit, or one that doesn't take part
    if (unit == 0 || Load8(unit + 154) != 0 || (Load16(objects::RawTagAddress(Load32(unit)) + 248) & 1) != 0)
        return 0;
    // +364 is the actor that controls it, if any
    uint32_t actorHandle = Load32(unit + 364);
    if (actorHandle != 0xFFFFFFFF)
    {
        uint32_t actor = Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (actorHandle & 0xFFFF) * 2700;
        // Is the actor in one of the two special states?
        bool busy = Load16(actor + 768) == 1;
        if (!busy)
        {
            // +838 counts down; below 0 it isn't used
            int32_t left = int8_t(Load8(actor + 838));
            if (left >= 0)
            {
                int32_t ticks;
                {
                    ppc::FlushModeOff flushModeOff(ctx);
                    // 0.2 seconds in ticks: ticks a second * 0.2, plus a half to round to the nearest
                    double count = Single(double(int16_t(Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4))));
                    ticks = ppc::Fctiwz(Single(count * Real(0x8203385C) + Real(kHalf)));  // 0.2
                }
                Store32(frame.Address(0), uint32_t(ticks));
                busy = left < ticks;
            }
        }
        // Then every point counts as outside
        if (busy)
            return 1;
    }
    // From the unit's eyes to the point, seen from above: x and y only
    uint32_t offset = frame.Address(0), facing = frame.Address(8), position = frame.Address(16);
    Call(ctx, base, object_get_aim_target_position, handle, position);
    {
        ppc::FlushModeOff flushModeOff(ctx);
        StoreFloat(offset, Single(Real(point) - Real(position)));
        StoreFloat(offset + 4, Single(Real(point + 4) - Real(position + 4)));
    }
    // Which way it faces (+460); x and y are copied at once
    Store64(facing, Load64(unit + 460));
    // Make both directions' length 1. A direction without a length has no angle
    Call(ctx, base, vector2d_normalize, offset);
    double zero = Real(kZero);
    if (ctx.f1.f64 == zero)
        return 0;
    Call(ctx, base, vector2d_normalize, facing);
    if (ctx.f1.f64 == zero)
        return 0;
    // The dot product of two directions of length 1 is the cosine of the angle between them
    double dot;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        dot = Single(Real(facing + 4) * Real(offset + 4) + Single(Real(offset) * Real(facing)));
    }
    // Compare it with the cosine of the limit, turned around because "behind" is negative
    ctx.f1.f64 = Real(0x8279DAD0);
    Call(ctx, base, math_cosine);
    return dot < -Single(ctx.f1.f64) ? 1u : 0u;
})
