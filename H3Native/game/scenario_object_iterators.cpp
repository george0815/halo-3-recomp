// Going through all objects that a level's builder placed, and a few other small functions: two large buffers, the end of
// a game, and notes about effects.
//
// The level's file has a list for each kind of object: scenery, vehicles, weapons and so on.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/call_frame.h"
#include "cseries/data_array.h"
#include "cseries/guest_memcpy.h"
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
    using cseries::PushFrame;
    using cseries::Store64;
    using cseries::StoreOverlay;
    using objects::Single;

    constexpr uint32_t kDefaultsReady = 0x8319AFEC;  // whether the usual place is made
    constexpr uint32_t kDefaultPlacement = 0x827C5F90;  // the usual place: not moved, not turned
    constexpr uint32_t kIdentityMatrix = 0x8203AAC8;  // a matrix that changes nothing: size 1, not turned, not moved
    constexpr uint32_t kBuffersReady = 0x828C4949;  // whether the buffers are set up
    constexpr uint32_t kBuffers = 0x82897E00;  // buffers, 12 bytes each; the first byte says whether it is free
    constexpr uint32_t kBufferMemory = 0x82A430E0;  // the memory for the buffers
    constexpr uint32_t kBufferBytes = 0x64000;
    constexpr uint32_t kRecentWins = 0x828C4A50;  // the last games that were won
    constexpr uint32_t kRealSix = 0x820397E4;  // 6.0
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealEight = 0x82026480;  // 8.0

    constexpr uint32_t kLocationUpdateCount = 0x828C4034;  // how many places of effects have changed
    constexpr uint32_t kLocationUpdates = 0x827E8C58;  // places of effects that have changed, 56 bytes each

    // The level has a list for each type of object: where it is in the level's definition, and how large an entry is
    struct PlacementList
    {
        uint32_t offset, bytes;
    };
    constexpr PlacementList kPlacementLists[7] = { { 276, 120 }, { 348, 132 }, { 288, 148 }, { 372, 124 }, { 360, 120 }, { 384, 132 },
        { 64, 24 } };

    // The entry in the level for a type and a number, or 0. The original calls a function for this, which leaves some
    // registers on the stack; so do we
    std::optional<uint32_t> PlacementGet(StoreOverlay& memory, uint32_t sp, uint32_t lr, const uint64_t saved[4], uint32_t scenario,
        uint32_t location)
    {
        // What the original function leaves on the stack
        uint32_t frame = sp - 128;
        for (uint32_t i = 0; i < 4; i++)
            Store64(memory, sp - 40 + i * 8, saved[i]);
        memory.Store32(sp - 8, lr);
        memory.Store32(frame, sp);
        // The first call makes a "usual place": not moved, not turned
        uint32_t ready = memory.Load32(kDefaultsReady);
        if ((ready & 1) == 0)
        {
            memory.Store32(kDefaultsReady, ready | 1);
            if (!cseries::Memcpy(memory, frame, kDefaultPlacement + 8, kIdentityMatrix, 52) ||
                !cseries::Memcpy(memory, frame, kDefaultPlacement + 60, kIdentityMatrix, 52))
                return std::nullopt;
            memory.Store16(kDefaultPlacement + 112, 0xFFFF);
            memory.Store16(kDefaultPlacement + 114, 0);
        }
        // Which list, and which one in it?
        int32_t kind = int16_t(memory.Load16(location)), index = int16_t(memory.Load16(location + 2));
        if (kind < 0 || kind > 6)
            return std::nullopt;
        uint32_t list = scenario + kPlacementLists[kind].offset;
        // Another function would give the list and the size of its elements; the original leaves the size on the
        // stack
        memory.Store32(frame + 80, kPlacementLists[kind].bytes);
        // Past the end
        if (index >= int32_t(memory.Load32(list)))
            return 0;
        return kind == 6 ? kDefaultPlacement : uint32_t(index) * kPlacementLists[kind].bytes + memory.Load32(list + 4);
    }

    // From a place on: goes through all types and all numbers until there is one
    std::optional<uint32_t> PlacementScan(StoreOverlay& memory, const PPCContext& ctx, uint32_t frame, const uint32_t lrs[2],
        uint64_t firstR29, int32_t last)
    {
        uint32_t iterator = ctx.r3.u32, location = iterator + 4;
        uint64_t saved[4] = { ctx.r28.u64, firstR29, ctx.r3.u64 + 4, ctx.r3.u64 };
        for (uint32_t i = 0; i < 8; i++)
        {
            // Is there one at this place?
            std::optional<uint32_t> found = PlacementGet(memory, frame, lrs[i == 0 ? 0 : 1], saved, memory.Load32(iterator), location);
            saved[1] = 0;
            if (!found || *found != 0 || int16_t(memory.Load16(location)) >= last)
                return found;
            // No: go on to the next kind of object, from its beginning
            memory.Store16(location + 2, 0);
            memory.Store16(location, uint16_t(memory.Load16(location) + 1));
        }
        return std::nullopt;
    }

    // One number for both, the index and the flag
    uint32_t UsedCode(uint32_t index, uint32_t flag)
    {
        // Two numbers in one word: the upper half says which 32 and the flag, the lower half the number
        bool one = flag == 1;
        uint32_t high = ~uint32_t(int32_t(index) >> 16) & 0xFFFF;
        high = one ? high | 0x8000 : high & 0x7FFF;
        return high << 16 | (((index << 1) & 0x1FFFE) + (one ? 0 : 1));
    }
}

// Gives an object that the level's builder placed.
//   In:  r3 level; r4 {kind, number}
//   Out: r3 = address, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_STORES(821C0D78, scenario_placement_get, {
    StoreOverlay memory(stores);
    const uint64_t saved[4] = { ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 };
    return PlacementGet(memory, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u32, ctx.r4.u32);
})

// Gives the list for a kind of object in the level's file.
//   In:  r3 level; r4 where the kind is; r5 where to put how large each element is
//   Out: r3 = address of the list
// (name unconfirmed)
H3_REPLACE_STORES(821C0CC8, scenario_placement_list_get, {
    int32_t kind = objects::LoadS16(ctx.r4.u32);
    if (kind < 0 || kind > 6)
        return std::nullopt;
    stores.Store32(ctx.r5.u32, kPlacementLists[kind].bytes);
    return ctx.r3.u32 + kPlacementLists[kind].offset;
})

// Begins to go through all objects that the level's builder placed.
//   In:  r3 cursor {+0 level, +4 kind, +6 number}
//   Out: r3 = address of the first one, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_STORES(821C0BE8, scenario_placement_iterator_first, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 29, 112);
    // The first of the first kind
    memory.Store16(ctx.r3.u32 + 4, 0);
    memory.Store16(ctx.r3.u32 + 6, 0);
    const uint32_t lrs[2] = { 0x821C0C14, 0x821C0C44 };
    return PlacementScan(memory, ctx, frame, lrs, 0, 6);
})

// Goes on to the next object that the level's builder placed.
//   In:  r3 cursor {+0 level, +4 kind, +6 number}
//   Out: r3 = address, or 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(821C0C58, scenario_placement_iterator_next, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 29, 112);
    // The next number; when there is none, the next kind
    memory.Store16(ctx.r3.u32 + 6, uint16_t(memory.Load16(ctx.r3.u32 + 6) + 1));
    const uint32_t lrs[2] = { 0x821C0C84, 0x821C0CB8 };
    return PlacementScan(memory, ctx, frame, lrs, ctx.r29.u64, 5);
})

// Gives one of two large buffers (400 KB) to somebody who needs a lot of memory for a short time.
//   Out: r3 = address, or 0 when both are in use
// (name unconfirmed)
H3_REPLACE_STORES(820CC3B8, shared_buffer_take, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 28, 128);
    // The first call sets them up
    if (memory.Load8(kBuffersReady + 1) == 0)
    {
        if (memory.Load32(kBufferMemory + 0x3AB9A0) != 0)
            return std::nullopt;
        memory.Store8(kBuffersReady, 0);
        // Two buffers, one behind the other; both are empty
        for (uint32_t i = 0; i < 2; i++)
        {
            memory.Store8(kBuffers + i * 12, 0);
            memory.Store32(kBuffers + i * 12 + 8, kBufferBytes);
            memory.Store32(kBuffers + i * 12 + 4, kBufferMemory + 0x3B0000 - 18000 + i * kBufferBytes);
        }
        memory.Store8(kBuffersReady + 1, 1);
    }
    for (uint32_t i = 0; i < 2; i++)
        // Not in use: take it
        if (memory.Load8(kBuffers + i * 12) == 0)
        {
            memory.Store8(kBuffers + i * 12, 1);
            return memory.Load32(kBuffers + i * 12 + 4);
        }
    return 0;
})

// Notes that a game is won or over (or not any more). Six seconds later it ends.
//   In:  r3 1 over, 0 not
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(821194D8, game_over_latch_set, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 32, 96), globals = objects::TlsSlot(ctx, tls::kGameGlobals), latch = globals + 63521;
    bool over = (ctx.r3.u32 & 0xFF) != 0, before = memory.Load8(latch) != 0;
    // Not any more
    if (!over)
    {
        // It was noted already
        if (before)
            memory.Store8(latch, 0);
        return ctx.r3.u32;
    }
    if (before)
        return ctx.r3.u32;
    if (ppc::FlushModeOn())
        return std::nullopt;
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    // Seconds times ticks per second, plus a half to round to the nearest
    int32_t rate = int16_t(memory.Load16(time + 4));
    memory.Store8(latch, 1);
    Store64(memory, frame + 80, uint64_t(int64_t(rate)));
    memory.Store32(globals + 65536 - 2012,
        uint32_t(objects::TruncateToInt32(Single(Single(double(rate)) * real(kRealSix) + real(kRealHalf)))));
    // If games end quickly one after the other, something is wrong with the map: after the fifth within 8 seconds of
    // the last one, go on to the next map in the list
    uint32_t count = kRecentWins + 0x1F344;
    // Has something been won just before? How many seconds ago is that?
    if (memory.Load8(kRecentWins + 2) != 0 && memory.Load8(kRecentWins + 3) != 0)
    {
        uint32_t ticks = memory.Load32(time + 12) - memory.Load32(kRecentWins + 0x1F340);
        Store64(memory, frame - 16, ticks);
        double seconds = Single(Single(double(ticks)) * real(time + 8));
        if (std::isnan(seconds))
            return std::nullopt;
        // Less than 8 seconds: count it. It takes five of them
        if (seconds < real(kRealEight))
        {
            int16_t wins = int16_t(memory.Load16(count) + 1);
            memory.Store16(count, uint16_t(wins));
            if (wins < 5)
                return ctx.r3.u32;
            // The fifth one: on to the next map, and after the last one back to the first (that is what the % is for)
            int32_t next = int32_t(memory.Load32(kRecentWins + 8) + 1), slots = int32_t(memory.Load32(kRecentWins + 4));
            if (slots == 0 || slots == -1)
                return std::nullopt;
            memory.Store8(kRecentWins + 2, 1);
            memory.Store8(kRecentWins + 3, 0);
            memory.Store32(kRecentWins + 8, uint32_t(next % slots));
            return ctx.r3.u32;
        }
    }
    // It took longer: begin to count anew
    memory.Store16(count, 0);
    return ctx.r3.u32;
})

// Notes that something is used, so that it is loaded in time later. Each one is only noted once.
//   In:  r3 notes; r4 number, or NONE; r5 1 or 0: which of two kinds
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(8221CE40, used_code_add, {
    StoreOverlay memory(stores);
    uint32_t uses = ctx.r3.u32, index = ctx.r4.u32;
    if (index == 0xFFFFFFFF)
        return uses;
    // How often, all in all?
    memory.Store32(uses + 8, memory.Load32(uses + 8) + 1);
    uint32_t group = memory.Load32(uses + 24592), code = UsedCode(index, ctx.r5.u32);
    // No group is being noted: one bit for each. ">> 5" picks the word (32 bits in each), & 31 the bit
    if (group == 0xFFFFFFFF)
    {
        uint32_t low = code & 0xFFFF, word = uses + 16 + (low >> 5) * 4, bit = 1u << (low & 31);
        if ((memory.Load32(word) & bit) == 0)
            memory.Store32(uses + 12, memory.Load32(uses + 12) + 1);
        memory.Store32(word, memory.Load32(word) | bit);
        return uses;
    }
    // Else into the list of the group. The lists of all groups are one after the other
    uint32_t store = memory.Load32(memory.Load32(uses + 4) + 4);
    if (store == 0)
        return 0;
    uint32_t codes = store + 0x30000 + 8240, countAt = codes + 0x10000, count = memory.Load32(countAt);
    uint32_t entry = store + group * 8 + 0xB0000 - 8132;
    // A number that can't be right is left to the original
    if (count > 16384)
        return std::nullopt;
    // The first entry of this group: the group's list begins here
    if (memory.Load16(entry + 6) == 0xFFFF)
        memory.Store16(entry + 6, uint16_t(count));
    int32_t first = int16_t(memory.Load16(entry + 6));
    if (first < 0 || uint32_t(first) > count)
        return std::nullopt;
    // Is it in already?
    for (uint32_t i = uint32_t(first); i < count; i++)
        if (memory.Load32(codes + i * 4) == code)
            return store;
    // The list is full: set a warning
    if (count == 16384)
    {
        memory.Store8(store + 0xBE044, 1);
        if (memory.Load8(store + 0xC0000 - 8128) == 0)
            memory.Store8(store + 0xC0000 - 8128, 1);
        return store;
    }
    // Put it at the end, and count it
    memory.Store32(countAt, count + 1);
    memory.Store32(codes + count * 4, code);
    memory.Store16(entry + 4, uint16_t(memory.Load16(entry + 4) + 1));
    return store;
})

// Notes that a place where an effect plays has moved. It is put right later, all in one go; 128 at most.
//   In:  r3 message {+20 flags, +24 place, +28 matrix}
//   Out: r3 = where the copy is, or as it came when it isn't noted
// (name unconfirmed)
H3_REPLACE_STORES(822382E8, effect_location_update_queue, {
    StoreOverlay memory(stores);
    uint32_t message = ctx.r3.u32, frame = PushFrame(memory, ctx, 30, 112);
    // Does the place still exist, and is there room?
    uint32_t location = cseries::DatumTryAndGet(objects::TlsSlot(ctx, 236), memory.Load32(message + 24));
    uint32_t index = memory.Load32(kLocationUpdateCount);
    if (location == 0 || index >= 128)
        return message;
    bool flag = ((memory.Load32(message + 20) >> 4) & 1) != 0;
    uint32_t last = memory.Load32(location + 4), entry = kLocationUpdates + index * 56;
    memory.Store32(kLocationUpdateCount, index + 1);
    // All changes of the same place form a list. The first...
    if (last == 0xFFFFFFFF)
        memory.Store32(location + 4, index);
    else
    {
        // ... or behind the last
        for (uint32_t steps = 0;; steps++)
        {
            if (steps == 256)
                return std::nullopt;
            int32_t next = int16_t(memory.Load16(kLocationUpdates + last * 56));
            if (next == -1)
                break;
            last = uint32_t(next);
        }
        memory.Store16(kLocationUpdates + last * 56, uint16_t(index));
    }
    // A matrix has 13 numbers with 4 bytes each
    if (!cseries::Memcpy(memory, frame, entry + 4, message + 28, 52))
        return std::nullopt;
    memory.Store16(entry, 0xFFFF);
    memory.Store16(entry + 2, flag ? uint16_t(memory.Load16(entry + 2) | 1) : uint16_t(memory.Load16(entry + 2) & ~1));
    return entry + 4;
})
