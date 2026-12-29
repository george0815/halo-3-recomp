// AI props and clumps (docs/ROADMAP.md 6.4).
//
// A prop is what an actor knows about another object; a clump is a group of actors fighting together.
// These count, update and release them.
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
#include "types/behavior_names.h"
#include "types/variables_levels.h"

#include <climits>
#include <cmath>
#include <cstdint>

PPC_EXTERN_FUNC(sub_82084740);  // data_iterator_next
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8211AB20, squad_actor_iterator_new);
H3_GAME_FUNCTION(8211AB80, squad_actor_iterator_next);
H3_GAME_FUNCTION(8222F760, decal_system_delete);  // decal_system_delete
H3_GAME_FUNCTION(82555490, actor_remove_from_group);
H3_GAME_FUNCTION(82557400, actor_clump_delete_prop);

namespace
{
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
    using namespace h3::native::helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::GuestFunction;
}

// Counts one more actor on an AI task and on every task above it.
// Mission designers group AI tasks into objectives; a task's parent is at +146.
//   In:  r3 objective index (scenario +1824); r4 task index; r5 actor handle (skipped when its +7 is set)
//   Out: +4 of each task's record one higher, up to the top of the chain; r3 unchanged
// (name unconfirmed)
H3_REPLACE_INT(8250D160, ai_task_chain_add_actor, {
    uint32_t prop = ctx.r3.u32, entry = ctx.r4.u32;
    // Swarms (+7) don't count
    uint32_t actor = Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (ctx.r5.u32 & 0xFFFF) * 2700;
    if (Load8(actor + 7) != 0)
        return prop;
    // The map's own tag, where the objectives are; make sure that this one exists
    uint32_t scenario = Load32(kScenario);  // the level's definition (the "scenario")
    int32_t index = int16_t(prop);
    if (index >= int32_t(Load32(scenario + 1820)))
        return prop;
    // An objective is 20 bytes, with its tasks at +12 and how many at +8
    uint32_t offset = uint32_t(index) * 20, props = Load32(scenario + 1824) + offset;
    int32_t current = int16_t(entry);
    uint32_t raw = entry;
    // Go up from task to task until there is no parent
    while (current != -1 && current < int32_t(Load32(props + 8)))
    {
        // The task in the map's tag (204 bytes)
        uint32_t item = Load32(Load32(scenario + 1824) + offset + 12) + uint32_t(current) * 204;
        // All tasks of all objectives have their counts in one list; the objective knows where its own begin
        uint32_t first = Load16(Load32(objects::TlsSlot(ctx, tls::kObjectives) + 68) + (prop & 0xFFFF) * 10 + 2);
        uint32_t counter = objects::TlsSlot(ctx, tls::kTaskRecords) + uint32_t(int32_t(int16_t(first + raw))) * 56;
        // One more actor
        Store16(counter + 4, Load16(counter + 4) + 1);
        // On to the parent
        raw = Load16(item + 146);
        current = int16_t(raw);
    }
    return prop;
})

// What a surprised actor does next: it hits the enemy who came so near, or goes on being surprised.
//   In:  r3 actor {+1178 how it fights, +1196 target}; r4 the behavior's state {+48 who surprised it, +52 above 0 while it lasts}
//   Out: r3 = 27 (melee_charge) when the enemy is nearer than 0.8; -2 (go on) when the enemy is slow, and not too far away;
//        else -1 (over). Unless it goes on, it notes in what it remembers of the target that this has happened (+64 = 1)
// (name from the game's own list of behaviors: "surprise")
H3_REPLACE_INT(8253D600, behavior_surprise_check, {
    uint32_t vehicle = ctx.r4.u32;
    uint32_t result = behaviors::kIsOver;
    // The surprise is over
    if (int32_t(Load32(vehicle + 52)) <= 0)
        return result;
    uint32_t actor = Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (ctx.r3.u32 & 0xFFFF) * 2700;
    // It has to be about the actor's own target, and the actor not too busy
    uint32_t propRefHandle = Load32(actor + 1196);
    if (propRefHandle != Load32(vehicle + 48) || int16_t(Load16(actor + 1178)) >= 9)
        return result;
    GuestFrame frame(ctx, base, 64);
    uint32_t propRef = Load32(objects::TlsSlot(ctx, tls::kPropReferences) + 68) + (propRefHandle & 0xFFFF) * 60, seat = 0;
    // What the actor itself remembers about the target (256 bytes each; what we need starts at +116)
    uint32_t seatHandle = Load32(propRef + 20);
    if (seatHandle != kNone)
    {
        uint32_t entry = Load32(objects::TlsSlot(ctx, tls::kTrackings) + 68) + ((seatHandle << 8) & 0x00FFFF00);
        if (entry != 0)
            seat = entry + 116;
    }
    // +52 is how far away the target is
    double one = Real(kOne);
    if (Real(propRef + 52) < Real(0x82022510))  // - 1708: 0.8
        result = behaviors::kMeleeCharge;
    else
    {
        // Get three numbers about the target's outermost object, and with Pythagoras how large they are together
        uint32_t offset = frame.Address(0);
        Call(ctx, base, object_get_velocities, Load32(propRef + 16), offset, 0u);
        if (seat == 0)
            return result;
        ppc::FlushModeOff flushModeOff(ctx);
        double x = Real(offset), y = Real(offset + 4), z = Real(offset + 8);
        double sum = Single(z * z + Single(y * y + Single(x * x)));
        double distance = Single(std::sqrt(sum));
        // All three have to be small enough for -2
        if (distance < one && Real(seat + 64) < Real(0x820008CC) && !(Real(propRef + 52) > Real(0x82022BBC)))
            result = behaviors::kGoOn;
    }
    // Nothing is remembered: nothing to note
    if (seat == 0)
        return result;
    if (int16_t(result) == -2)
        return result;
    // Note it, so that the next answer is different
    StoreFloat(seat + 64, one);
    return result;
})

// Frees a clump (a group of actors fighting together).
// Takes its props and its actors out first, so nothing still points at it.
//   In:  r3 clump handle (+28 first prop, +32 first actor, +104 ten 16-byte slots)
//   Out: every slot in use cleared, with the matching entry in what actors do together set to NONE; the clump freed
// (name unconfirmed)
H3_REPLACE_INT(82554FE0, actor_clump_release, {
    uint32_t handle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    // Clumps are 264 bytes each
    uint32_t offset = (handle & 0xFFFF) * 264, clump = Load32(objects::TlsSlot(ctx, tls::kClumps) + 68) + offset;
    const uint32_t first = clump;
    // Take out each prop. Read which one comes next first, because taking it out clears that
    for (uint32_t prop = Load32(clump + 28); prop != kNone;)
    {
        uint32_t next = Load32(Load32(objects::TlsSlot(ctx, tls::kProps) + 68) + (prop & 0xFFFF) * 196 + 28);
        Call(ctx, base, actor_clump_delete_prop, clump, prop);
        prop = next;
    }
    clump = Load32(objects::TlsSlot(ctx, tls::kClumps) + 68) + offset;
    // The same for each actor
    for (uint32_t actor = Load32(clump + 32); actor != kNone;)
    {
        uint32_t next = Load32(Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (actor & 0xFFFF) * 2700 + 112);
        Call(ctx, base, actor_remove_from_group, handle, actor);
        actor = next;
    }
    // Then its ten slots
    for (int32_t i = 0; i < 10; i = int16_t(i + 1))
    {
        uint32_t slot = first + uint32_t(i) * 16;
        // Not in use
        if (Load16(slot + 104) == 65535 || Load32(slot + 112) == kNone)
            continue;
        // The other side also points at this slot: clear that too
        uint32_t point = Load32(objects::TlsSlot(ctx, tls::kJointStates) + 68) + (Load32(slot + 112) & 0xFFFF) * 204;
        Store32(point + 136, kNone);
        // Make the slot empty
        Store16(slot + 104, 0xFFFF);
        Store32(slot + 116, 0);
        Store32(slot + 112, kNone);
        Store16(slot + 106, 0xFFFF);
        Store32(slot + 108, 0);
    }
    // Now nothing points at the clump any more, and it can go
    return Call(ctx, base, datum_delete, objects::TlsSlot(ctx, tls::kClumps), handle);
})

// Lets all actors of a squad know about an object as if they saw it ("magically"): every group that already knows it
// remembers it for at least 5 more seconds.
//   In:  r3 a reference whose top three bits say "kind 1" (others are ignored); r4 object the prop is about
//   Out: that prop's +52 is at least 5 seconds in ticks, in each clump (visited once each)
// (name from the script function ai_magically_see_object, which calls it)
H3_REPLACE_INT(82507B18, ai_magically_see_object, {
    uint32_t handle = ctx.r3.u32, prop = ctx.r4.u32;
    // The top three bits of the reference are its kind; the rest is for other functions
    if ((handle & 0xE0000000) != 0x20000000)
        return handle;
    // `seen` has a bit for each clump, so that each is done only once
    GuestFrame frame(ctx, base, 80);
    uint32_t seen = frame.Address(0), ticks = frame.Address(4), current = frame.Address(8), walk = frame.Address(32);
    Store32(seen, 0);
    // Go through the actors of the squad
    Call(ctx, base, squad_actor_iterator_new, walk, handle & 0xFFFF, 1u);
    uint32_t clump = Call(ctx, base, squad_actor_iterator_next, walk);
    while (clump != 0)
    {
        double five = Real(0x82024264), half = Real(kHalf);  // 5.0
        // Which clump is this actor in?
        uint32_t index = Load32(clump + 108);
        if (index != kNone)
        {
            index &= 0xFFFF;
            // >> 5 finds the word with the clump's bit (32 in each), & 31 the bit in it
            uint32_t word = seen + (index >> 5) * 4;
            if ((Load32(word) & (1u << (index & 31))) == 0)
            {
                uint32_t entry = Load32(objects::TlsSlot(ctx, tls::kClumps) + 68) + index * 264;
                uint32_t next = Load32(entry + 28);
                Store32(word, (1u << (index & 31)) | Load32(word));
                // Go through the clump's props until the one about this object
                while (next != kNone)
                {
                    uint32_t link = Load32(objects::TlsSlot(ctx, tls::kProps) + 68) + (next & 0xFFFF) * 196;
                    if (Load32(link + 8) == prop)
                    {
                        // Its timer, and 5 seconds in ticks, rounded to the nearest
                        int32_t now = int16_t(Load16(link + 52));
                        Store32(current, uint32_t(now));
                        int32_t wanted;
                        {
                            ppc::FlushModeOff flushModeOff(ctx);
                            double count = Single(double(int16_t(Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4))));
                            wanted = ppc::Fctiwz(Single(count * five + half));
                        }
                        Store32(ticks, uint32_t(wanted));
                        // Keep the longer one
                        Store16(link + 52, Load32(now > wanted ? current : ticks));
                        break;
                    }
                    next = Load32(link + 28);
                }
            }
        }
        clump = Call(ctx, base, squad_actor_iterator_next, walk);
    }
    return clump;
})
