// Functions that fill in a record before it is used (first all 0, then what isn't 0), take memory for scripts, sort numbers,
// and work out the vector between two points of the AI.
//
// A point of the AI can belong to something that moves (a ship): +12 says to what, and the point is then as seen from it.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/string_names.h"

#include <cstdint>
#include <initializer_list>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820CEBD8, reference_frame_vector_to_world);
H3_GAME_FUNCTION(820F6D30, effect_new_data_initialize);
H3_GAME_FUNCTION(82104C08, words_quicksort);
H3_GAME_FUNCTION(821CE2E8, map_placement_initialize);
H3_GAME_FUNCTION(8258E5C0, memory_fill);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::ShiftBit;
    namespace ppc = cseries::ppc;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kForward = 0x8203AACC;  // (1, 0, 0): forward
    constexpr uint32_t kUp = 0x8203AAE4;  // (0, 0, 1): up

    constexpr uint32_t kDefaultVector = 0x82029720;  // what these three words are when there is nothing
    constexpr uint32_t kDefaultPlacement = 0x827832DC;  // what is taken when there is none
    constexpr uint32_t kOrderSlots = 0x8272FC9C;  // which place in a script each kind of order uses, 12 bytes for each

    // out = to - from, one number after the other: out may be one of the two
    void WriteDifference(uint32_t out, uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(out + i, Single(Real(to + i) - Real(from + i)));
    }
}

// Takes memory on a script's own stack, for a function's values.
//   In:  r3 the script's thread {+16 where its last frame is, +29 flags, +36 its stack}; r4 how many bytes; r5 how it has to be aligned (2
//          means to 4 bytes); r6 where to put its place, counted from the thread's stack, or 0
//   Out: r3 = its address, or 0 when there isn't enough left
// (name unconfirmed)
H3_REPLACE_INT(8224D840, script_thread_stack_allocate, {
    const uint32_t threadId = ctx.r3.u32, bytes = ctx.r4.u32, alignment = ctx.r5.u32, placeAt = ctx.r6.u32;
    constexpr uint32_t kThreadBytes = 1316, kStackBytes = 1280, kFrameBytes = 20, kStackFull = 0x40;
    GuestFrame frame(ctx, base, 48);
    const uint32_t thread = TlsElement(ctx, tls::kScriptThreads, threadId, kThreadBytes), stack = thread + 36, mask = ShiftBit(alignment) - 1;
    // The last frame on the stack, and how much of it is used
    const uint32_t frameAt = SignedShort(thread + 16), last = stack + frameAt, used = SignedShort(last + 16);
    // Skip some bytes so that the address can be divided by the alignment
    const uint32_t top = stack + frameAt + kFrameBytes + used, skipped = ((top + mask) & ~mask) - top;
    uint32_t place = frameAt + kFrameBytes + used + skipped, result = 0;
    if (place + bytes > kStackBytes)
    {
        // Not enough: the thread remembers that
        place = kNone;
        Store8(thread + 29, Load8(thread + 29) | kStackFull);
    }
    else
    {
        // Now that much more is used. What was skipped becomes 0, and so does the rest of the last word
        result = stack + place;
        Store16(last + 16, used + skipped + bytes);
        if (int32_t(skipped) > 0)
            Call(ctx, base, memory_fill, top, 0, skipped);
        if ((place & 3) == 0 && bytes < 4)
            Call(ctx, base, memory_fill, result + bytes, 0, 4 - bytes);
    }
    if (placeAt != 0)
        Store16(placeAt, place);
    return result;
})

// Changes over to the other one of two blocks of memory: each frame uses one while the graphics chip still reads the one before.
//   In:  r3 {+0 two blocks {size in KB, address}, +20 which one is in use, +24 the last, +28 the present one}
//   Out: r3 = the memory of the new one
// (name unconfirmed)
H3_REPLACE_INT(822F8BC0, frame_block_ring_advance, {
    const uint32_t ring = ctx.r3.u32;
    constexpr uint32_t kEntryBytes = 8, kBytesPerKilobyte = 1024;
    GuestFrame frame(ctx, base, 32);
    // 0 becomes 1, and 1 becomes 0
    const uint32_t index = Load32(ring + 20), next = uint32_t(int32_t(index + 1) % 2), entry = ring + next * kEntryBytes;
    Store32(ring + 24, ring + index * kEntryBytes);
    Store32(ring + 28, entry);
    // All of it becomes 0
    Call(ctx, base, memory_fill, Load32(entry + 4), 0, Load32(entry) * kBytesPerKilobyte);
    Store32(ring + 20, next);
    return ctx.r3.u32;
})

// Fills in a record that says how an actor or unit is to move, with the usual directions.
//   In:  r3 record {+0 and +4 names of what it does, +24 forward, +36 up}
//   Out: r3 = record
// (name unconfirmed)
H3_REPLACE_INT(820D3650, movement_order_initialize, {
    const uint32_t record = ctx.r3.u32;
    constexpr uint32_t kRecordBytes = 48;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_fill, record, 0, kRecordBytes);
    // At first it stands ("idle") in the way for fights ("combat")
    Store32(record, names::kCombat);
    Store32(record + 4, names::kIdle);
    Copy(record + 24, kForward, 12);
    Copy(record + 36, kUp, 12);
    return record;
})

// Gives the vector from a plain position to a point of the AI.
//   In:  r3 from; r4 to {position, +12 what it moves along with, or NONE (16 bits)}; r5 where to put it
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820B8188, point_to_marker_point_vector, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t from = ctx.r3.u32, point = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    if (Load16(point + 12) == 0xFFFF)
    {
        WriteDifference(out, point, from);
        return point;
    }
    // It moves along with something: work out where it is now
    const uint32_t world = frame.Address(0);
    Call(ctx, base, ai_point_get_world_position, point, world);
    WriteDifference(out, world, from);
    return ctx.r3.u32;
})

// Gives the vector between two points of the AI.
//   In:  r3 from, r4 to {position, +12 what it moves along with, or NONE (16 bits)}; r5 where to put it
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820C4E80, marker_points_vector, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t from = ctx.r3.u32, to = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    if (Load16(from + 12) == Load16(to + 12))
    {
        // Both move along with the same thing: take the difference as seen from it, and turn it into the world
        WriteDifference(out, to, from);
        const uint32_t mover = Load16(from + 12);
        return mover == 0xFFFF ? mover : Call(ctx, base, reference_frame_vector_to_world, mover, out, out);
    }
    // Otherwise work out where both are now
    const uint32_t fromWorld = frame.Address(0), toWorld = frame.Address(16);
    Call(ctx, base, ai_point_get_world_position, from, fromWorld);
    Call(ctx, base, ai_point_get_world_position, to, toWorld);
    WriteDifference(out, toWorld, fromWorld);
    return ctx.r3.u32;
})

// Gives where an actor wants to go: the end of its way while it has one, otherwise where it is itself.
//   In:  r3 actor {+856 its head, +1828 kind of path, +1836 whether it has one, +1856 where that ends}; r4 where to put it
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8211E1F8, actor_look_point_get, {
    const uint32_t actorId = ctx.r3.u32, out = ctx.r4.u32;
    constexpr uint32_t kOnTheWay = 1;
    const uint32_t actor = Actor(ctx, actorId);
    // The end of a way may be on something that moves, so work out where it is now
    if (Load8(actor + 1836) != 0 && Load16(actor + 1828) == kOnTheWay)
        return Call(ctx, base, ai_point_get_world_position, actor + 1856, out);
    Copy(out, actor + 856, 12);
    return actorId;
})

// Sorts numbers, the smallest first (quicksort): it takes one of them, puts the smaller ones before it and the larger ones behind it, and then does
// the same with both parts.
//   In:  r3 numbers (32 bits each); r4 the first one to sort; r5 the last one
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82104C08, words_quicksort, {
    const uint32_t values = ctx.r3.u32;
    int32_t low = ctx.r4.s32;
    const int32_t high = ctx.r5.s32;
    const auto At = [&](int32_t index) { return values + uint32_t(index) * 4; };
    GuestFrame frame(ctx, base, 48);
    while (true)
    {
        int32_t left = low, right = high;
        // Take the one in the middle
        const uint32_t middle = Load32(At(int32_t(uint32_t(low) + uint32_t(high)) >> 1));
        do
        {
            // From both ends, look for two that are on the wrong side, and let them change places
            while (Load32(At(left)) < middle)
                left++;
            while (middle < Load32(At(right)))
                right--;
            // They have met: this part is done
            if (right < left)
                break;
            if (right != left)
            {
                const uint32_t larger = Load32(At(left)), smaller = Load32(At(right));
                Store32(At(right), larger);
                Store32(At(left), smaller);
            }
            right--;
            left++;
        } while (left <= right);
        // The first part is sorted by another call of this function, the second one right here
        if (low < right)
            Call(ctx, base, words_quicksort, values, uint32_t(low), uint32_t(right));
        if (left >= high)
            return values;
        low = left;
    }
})

// Fills in a record that says how to start an effect.
//   In:  r3 record (112 bytes) {+12 a vector, +76 and +80 two scales}
//   Out: r3 = record
// (name unconfirmed)
H3_REPLACE_INT(820F6D30, effect_new_data_initialize, {
    const uint32_t record = ctx.r3.u32;
    constexpr uint32_t kRecordBytes = 112;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_fill, record, 0, kRecordBytes);
    // NONE for the objects and other things that it names, and 1 for both scales
    for (uint32_t offset : {4u, 8u, 28u, 32u, 96u, 100u})
        Store32(record + offset, kNone);
    StoreFloat(record + 76, Real(kOne));
    StoreFloat(record + 80, Real(kOne));
    Copy(record + 12, kDefaultVector, 12);
    return record;
})

// Fills in a record that says how to start an effect with what the caller knows.
//   In:  r3 record; r4 to r7 values for +4, +44, +40 and +108; r8 a pair of numbers with 16 bits for +100, or 0; r9 kind
//   Out: r3 = record
// (name unconfirmed)
H3_REPLACE_INT(82234120, record_112_set, {
    const uint32_t record = ctx.r3.u32, belongsTo = ctx.r4.u32, second = ctx.r5.u32, third = ctx.r6.u32, fourth = ctx.r7.u32, pair = ctx.r8.u32,
                   kind = ctx.r9.u32;
    constexpr uint32_t kKindWithFlag = 1, kFlag = 4;
    GuestFrame frame(ctx, base, 64);
    // Start with an empty record, then fill in what the caller has given. (What these values are isn't known)
    Call(ctx, base, effect_new_data_initialize, record);
    Store32(record + 4, belongsTo);
    Store32(record + 44, second);
    Store32(record + 40, third);
    Store32(record + 108, fourth);
    Store32(record, kind == kKindWithFlag ? kFlag : 0);
    if (pair != 0)
    {
        Store16(record + 100, Load16(pair));
        Store16(record + 102, Load16(pair + 2));
    }
    return record;
})

// Begins the description of a hit: this kind of damage, with its full strength, and nobody who did it.
//   In:  r3 damage: 148 bytes {its tag, +4 bits, +8 the player who did it, +12 the unit, +16 (byte) the team, .., +84 how much of the full
//        amount, +88 and +92 how hard, .., +128 (2 bytes) the material, ..}; r4 the tag of the damage
//   Out: r3 = damage
// (name unconfirmed)
H3_REPLACE_INT(820F4318, object_placement_data_initialize, {
    const uint32_t damage = ctx.r3.u32, tag = ctx.r4.u32;
    constexpr uint32_t kDamageBytes = 148;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, memory_fill, damage, 0, kDamageBytes);
    Store32(damage, tag);
    // No places and things are known yet
    for (uint32_t offset : { 20u, 24u, 32u, 120u, 144u })
        Store32(damage + offset, kNone);
    // All of its strength: 1 for all three
    for (uint32_t offset : { 84u, 88u, 92u })
        StoreFloat(damage + offset, Real(kOne));
    // Nobody did it {player, +4 unit, +8 team}, and the material isn't known
    Copy(damage + 8, kDefaultVector, 12);
    Store16(damage + 128, Load16(kDefaultPlacement));
    Store16(damage + 130, 0xFFFF);
    return damage;
})

// Makes an empty entry for one thing of a changed map (Forge).
//   In:  r3 entry (84 bytes) {+0 bits (1 used, 2 changed by a player, 8 came with the level, 0x20 taken away, 0x40 not in this kind of game),
//          +2 ticks until it comes back, +4 the object, +8 its marker, +12 which kind of thing, +16 the place, +28 forward, +40 up,
//          +52 what it stands on, +60 its settings for matches: +62 for which games, +63 the team, +68 to +80 how large its area is}
//   Out: r3 = entry
H3_REPLACE_INT(821CE2E8, map_placement_initialize, {
    const uint32_t entry = ctx.r3.u32;
    constexpr uint32_t kEntryBytes = 84, kNobody = 9;
    // For games with an attacker and a defender, and for games in which both teams do the same
    constexpr uint32_t kWithSides = 4, kWithoutSides = 8;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_fill, entry, 0, kEntryBytes);
    // NONE: no object yet
    for (uint32_t offset : {4u, 8u, 12u, 52u, 56u})
        Store32(entry + offset, kNone);
    // It is there in all games, and belongs to no team
    Store8(entry + 62, kWithSides | kWithoutSides);
    Store8(entry + 63, kNobody);
    for (uint32_t offset : {68u, 72u, 76u, 80u})
        StoreFloat(entry + offset, Real(kZero));
    return entry;
})

// Makes an empty entry for one thing of a changed map (Forge), as the C++ constructor of the entry.
//   In:  r3 entry (84 bytes, see map_placement_initialize)
//   Out: r3 = entry
// (name unconfirmed)
H3_REPLACE_INT(821CE398, map_placement_construct, {
    const uint32_t entry = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // The original sets the entry's properties first, but the function that it calls then writes all 84 bytes again
    Call(ctx, base, map_placement_initialize, entry);
    return entry;
})

// Fills in the record that says what does damage, how much, and to whom.
//   In:  r3 record (140 bytes) {+16, +20, +56, +60, +124 handles, +64 and +68 real numbers, +108 a vector}
//   Out: r3 = record
// (name unconfirmed)
H3_REPLACE_INT(820C8040, damage_data_initialize, {
    const uint32_t record = ctx.r3.u32;
    constexpr uint32_t kRecordBytes = 140;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_fill, record, 0, kRecordBytes);
    // Nobody yet, and no damage
    for (uint32_t offset : {16u, 20u, 56u, 60u, 124u})
        Store32(record + offset, kNone);
    StoreFloat(record + 64, Real(kZero));
    StoreFloat(record + 68, Real(kZero));
    Copy(record + 108, kZeroVector, 12);
    // (What the 4 and the 6 mean isn't known)
    Store16(record + 8, 4);
    Store16(record + 102, 4);
    Store16(record, 6);
    return record;
})

// Prepares the place for an order in a script that commands an actor ("go there", "shoot at that").
//   In:  r3 script {+36 its places for orders, 44 bytes each}; r4 which kind of order, 0 to 28; r5 1 for one that has to be finished before
//          the next
//   Out: r3 = its address, or 0 when there is no such order
// (name unconfirmed)
H3_REPLACE_INT(824FBA58, command_script_order_begin, {
    const uint32_t scriptId = ctx.r3.u32, order = ctx.r4.u32, hasToFinish = ctx.r5.u32;
    constexpr uint32_t kScriptBytes = 392, kPlaceBytes = 44, kIsUsed = 1, kHasToFinish = 2;
    constexpr int32_t kOrders = 29;
    GuestFrame frame(ctx, base, 32);
    // No such kind of order?
    const int32_t kind = int16_t(order);
    if (kind < 0 || kind >= kOrders)
        return 0;
    // A table says which of the script's places this kind of order uses
    const uint32_t script = TlsElement(ctx, tls::kCommandScripts, scriptId, kScriptBytes),
                   place = script + 36 + Load32(kOrderSlots + uint32_t(kind) * 12) * kPlaceBytes;
    Call(ctx, base, memory_fill, place, 0, kPlaceBytes);
    Store8(place, order);
    Store8(place + 1, True(hasToFinish) ? kIsUsed | kHasToFinish : kIsUsed);
    Store16(place + 2, 0xFFFF);
    return place;
})
