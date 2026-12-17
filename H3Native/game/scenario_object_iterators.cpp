// Scenario object lists and other small state machines (docs/ROADMAP.md
// 6.4 simulation; addresses 820C-8222): the iterator over a scenario's
// placed objects by kind, two preallocated buffers, a game-won latch and a
// set of used codes, decompiled as H3_REPLACE_STORES (replace.h). Callees
// are inlined with their frames (cseries/call_frame.h). Reads that follow
// a store go through a StoreOverlay. Names are guesses ("name
// unconfirmed").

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

    // lis -31974 (0x831A0000) - 20500: an "initialized" bit; lis -32132
    // (0x827C0000) + 24464: a default placement; lis -32252 - 21816: the
    // identity matrix.
    constexpr uint32_t kDefaultsReady = 0x8319AFEC;
    constexpr uint32_t kDefaultPlacement = 0x827C5F90;
    constexpr uint32_t kIdentityMatrix = 0x8203AAC8;
    // lis -32116 (0x828C0000) + 18761 / + 19024; lis -32119 (0x82890000) +
    // 32256; lis -32092 (0x82A40000) + 12512.
    constexpr uint32_t kBuffersReady = 0x828C4949;
    constexpr uint32_t kBuffers = 0x82897E00;
    constexpr uint32_t kBufferMemory = 0x82A430E0;
    constexpr uint32_t kBufferBytes = 0x64000;
    constexpr uint32_t kRecentWins = 0x828C4A50;
    // lis -32252 (0x82040000) - 26652: 6.0; lis -32254 + 11712 0.5, + 25728
    // 8.0.
    constexpr uint32_t kRealSix = 0x820397E4;
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kRealEight = 0x82026480;

    // lis -32116 (0x828C0000) + 16436: the count; lis -32129 (0x827F0000) -
    // 29608: 128 location updates (56 bytes).
    constexpr uint32_t kLocationUpdateCount = 0x828C4034;
    constexpr uint32_t kLocationUpdates = 0x827E8C58;

    // 821C0CC8: the scenario's block of each kind and its element size.
    struct PlacementList
    {
        uint32_t offset, bytes;
    };
    constexpr PlacementList kPlacementLists[7] = { { 276, 120 }, { 348, 132 }, { 288, 148 }, { 372, 124 }, { 360, 120 }, { 384, 132 },
        { 64, 24 } };

    // 821C0D78 called with the stack pointer sp: r28 .. r31 and LR saved, a
    // 128-byte frame; location {s16 kind, s16 index} -> the element or 0.
    std::optional<uint32_t> PlacementGet(StoreOverlay& memory, uint32_t sp, uint32_t lr, const uint64_t saved[4], uint32_t scenario,
        uint32_t location)
    {
        uint32_t frame = sp - 128;
        for (uint32_t i = 0; i < 4; i++)
            Store64(memory, sp - 40 + i * 8, saved[i]);
        memory.Store32(sp - 8, lr);
        memory.Store32(frame, sp);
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
        int32_t kind = int16_t(memory.Load16(location)), index = int16_t(memory.Load16(location + 2));
        if (kind < 0 || kind > 6)
            return std::nullopt;
        uint32_t list = scenario + kPlacementLists[kind].offset;
        memory.Store32(frame + 80, kPlacementLists[kind].bytes);
        if (index >= int32_t(memory.Load32(list)))
            return 0;
        return kind == 6 ? kDefaultPlacement : uint32_t(index) * kPlacementLists[kind].bytes + memory.Load32(list + 4);
    }

    // The rest of 821C0BE8 / 821C0C58: from the location on, kind after
    // kind up to the last, the first element there is.
    std::optional<uint32_t> PlacementScan(StoreOverlay& memory, const PPCContext& ctx, uint32_t frame, const uint32_t lrs[2],
        uint64_t firstR29, int32_t last)
    {
        uint32_t iterator = ctx.r3.u32, location = iterator + 4;
        uint64_t saved[4] = { ctx.r28.u64, firstR29, ctx.r3.u64 + 4, ctx.r3.u64 };
        for (uint32_t i = 0; i < 8; i++)
        {
            std::optional<uint32_t> found = PlacementGet(memory, frame, lrs[i == 0 ? 0 : 1], saved, memory.Load32(iterator), location);
            saved[1] = 0;
            if (!found || *found != 0 || int16_t(memory.Load16(location)) >= last)
                return found;
            memory.Store16(location + 2, 0);
            memory.Store16(location, uint16_t(memory.Load16(location) + 1));
        }
        return std::nullopt;
    }

    // The code 8221CE40 and 8221E910 make of an index and a flag.
    uint32_t UsedCode(uint32_t index, uint32_t flag)
    {
        bool one = flag == 1;
        uint32_t high = ~uint32_t(int32_t(index) >> 16) & 0xFFFF;
        high = one ? high | 0x8000 : high & 0x7FFF;
        return high << 16 | (((index << 1) & 0x1FFFE) + (one ? 0 : 1));
    }
}

// scenario_placement_get(r3 scenario, r4 location) -> the placed object's
// element or 0; kind 6 the default placement, filled in once (name
// unconfirmed).
H3_REPLACE_STORES(821C0D78, scenario_placement_get, {
    StoreOverlay memory(stores);
    const uint64_t saved[4] = { ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 };
    return PlacementGet(memory, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u32, ctx.r4.u32);
})

// scenario_placement_list_get(r3 scenario, r4 s16 kind, r5 out bytes) ->
// the block (name unconfirmed).
H3_REPLACE_STORES(821C0CC8, scenario_placement_list_get, {
    int32_t kind = objects::LoadS16(ctx.r4.u32);
    if (kind < 0 || kind > 6)
        return std::nullopt;
    stores.Store32(ctx.r5.u32, kPlacementLists[kind].bytes);
    return ctx.r3.u32 + kPlacementLists[kind].offset;
})

// scenario_placement_iterator_first / _next(r3 iterator {scenario, s16
// kind, s16 index}) -> the element or 0 at the end. Saves r29-r31, a
// 112-byte frame (names unconfirmed).
H3_REPLACE_STORES(821C0BE8, scenario_placement_iterator_first, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 29, 112);
    memory.Store16(ctx.r3.u32 + 4, 0);
    memory.Store16(ctx.r3.u32 + 6, 0);
    const uint32_t lrs[2] = { 0x821C0C14, 0x821C0C44 };
    return PlacementScan(memory, ctx, frame, lrs, 0, 6);
})
H3_REPLACE_STORES(821C0C58, scenario_placement_iterator_next, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 29, 112);
    memory.Store16(ctx.r3.u32 + 6, uint16_t(memory.Load16(ctx.r3.u32 + 6) + 1));
    const uint32_t lrs[2] = { 0x821C0C84, 0x821C0CB8 };
    return PlacementScan(memory, ctx, frame, lrs, ctx.r29.u64, 5);
})

// shared_buffer_take() -> the first free of two 400 KB buffers (12-byte
// records {u8 used, address, bytes} at 0x82897E00), 0 when both are used.
// The first call sets them up; with an object to release there the
// original runs. Saves r28-r31, a 128-byte frame (name unconfirmed).
H3_REPLACE_STORES(820CC3B8, shared_buffer_take, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 28, 128);
    if (memory.Load8(kBuffersReady + 1) == 0)
    {
        if (memory.Load32(kBufferMemory + 0x3AB9A0) != 0)
            return std::nullopt;
        memory.Store8(kBuffersReady, 0);
        for (uint32_t i = 0; i < 2; i++)
        {
            memory.Store8(kBuffers + i * 12, 0);
            memory.Store32(kBuffers + i * 12 + 8, kBufferBytes);
            memory.Store32(kBuffers + i * 12 + 4, kBufferMemory + 0x3B0000 - 18000 + i * kBufferBytes);
        }
        memory.Store8(kBuffersReady + 1, 1);
    }
    for (uint32_t i = 0; i < 2; i++)
        if (memory.Load8(kBuffers + i * 12) == 0)
        {
            memory.Store8(kBuffers + i * 12, 1);
            return memory.Load32(kBuffers + i * 12 + 4);
        }
    return 0;
})

// game_over_latch_set(r3 bool over) -> r3 as it came: game globals byte
// +63521 follows; when it goes up, +63524 = 6.0 seconds of ticks and (as
// 8219B440, inlined) the recent wins record (0x828C4A50, with bytes +2 and
// +3) counts one within 8.0 seconds of its time +0x1F340: at five of them
// its next slot (+8 modulo +4) starts; else the count +0x1F344 is 0. LR
// and the 96-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(821194D8, game_over_latch_set, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 32, 96), globals = objects::TlsSlot(ctx, tls::kGameGlobals), latch = globals + 63521;
    bool over = (ctx.r3.u32 & 0xFF) != 0, before = memory.Load8(latch) != 0;
    if (!over)
    {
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
    int32_t rate = int16_t(memory.Load16(time + 4));
    memory.Store8(latch, 1);
    Store64(memory, frame + 80, uint64_t(int64_t(rate)));
    memory.Store32(globals + 65536 - 2012,
        uint32_t(objects::TruncateToInt32(Single(Single(double(rate)) * real(kRealSix) + real(kRealHalf)))));
    uint32_t count = kRecentWins + 0x1F344;
    if (memory.Load8(kRecentWins + 2) != 0 && memory.Load8(kRecentWins + 3) != 0)
    {
        uint32_t ticks = memory.Load32(time + 12) - memory.Load32(kRecentWins + 0x1F340);
        Store64(memory, frame - 16, ticks);
        double seconds = Single(Single(double(ticks)) * real(time + 8));
        if (std::isnan(seconds))
            return std::nullopt;
        if (seconds < real(kRealEight))
        {
            int16_t wins = int16_t(memory.Load16(count) + 1);
            memory.Store16(count, uint16_t(wins));
            if (wins < 5)
                return ctx.r3.u32;
            int32_t next = int32_t(memory.Load32(kRecentWins + 8) + 1), slots = int32_t(memory.Load32(kRecentWins + 4));
            if (slots == 0 || slots == -1)
                return std::nullopt;
            memory.Store8(kRecentWins + 2, 1);
            memory.Store8(kRecentWins + 3, 0);
            memory.Store32(kRecentWins + 8, uint32_t(next % slots));
            return ctx.r3.u32;
        }
    }
    memory.Store16(count, 0);
    return ctx.r3.u32;
})

// used_code_add(r3 uses, r4 index, r5 flag) -> r3 as it came (the store
// when there is one): counts the use (+8); its code goes into the record's
// own bits (+16, new ones counted at +12) or, with a current group (+24592),
// into the store's (+4 -> +4) list of codes behind that group's first one,
// once (8221E910, inlined); a full list (16384) sets two warning bytes
// (name unconfirmed).
H3_REPLACE_STORES(8221CE40, used_code_add, {
    StoreOverlay memory(stores);
    uint32_t uses = ctx.r3.u32, index = ctx.r4.u32;
    if (index == 0xFFFFFFFF)
        return uses;
    memory.Store32(uses + 8, memory.Load32(uses + 8) + 1);
    uint32_t group = memory.Load32(uses + 24592), code = UsedCode(index, ctx.r5.u32);
    if (group == 0xFFFFFFFF)
    {
        uint32_t low = code & 0xFFFF, word = uses + 16 + (low >> 5) * 4, bit = 1u << (low & 31);
        if ((memory.Load32(word) & bit) == 0)
            memory.Store32(uses + 12, memory.Load32(uses + 12) + 1);
        memory.Store32(word, memory.Load32(word) | bit);
        return uses;
    }
    uint32_t store = memory.Load32(memory.Load32(uses + 4) + 4);
    if (store == 0)
        return 0;
    uint32_t codes = store + 0x30000 + 8240, countAt = codes + 0x10000, count = memory.Load32(countAt);
    uint32_t entry = store + group * 8 + 0xB0000 - 8132;
    if (count > 16384)
        return std::nullopt;
    if (memory.Load16(entry + 6) == 0xFFFF)
        memory.Store16(entry + 6, uint16_t(count));
    int32_t first = int16_t(memory.Load16(entry + 6));
    if (first < 0 || uint32_t(first) > count)
        return std::nullopt;
    for (uint32_t i = uint32_t(first); i < count; i++)
        if (memory.Load32(codes + i * 4) == code)
            return store;
    if (count == 16384)
    {
        memory.Store8(store + 0xBE044, 1);
        if (memory.Load8(store + 0xC0000 - 8128) == 0)
            memory.Store8(store + 0xC0000 - 8128, 1);
        return store;
    }
    memory.Store32(countAt, count + 1);
    memory.Store32(codes + count * 4, code);
    memory.Store16(entry + 4, uint16_t(memory.Load16(entry + 4) + 1));
    return store;
})

// effect_location_update_queue(r3 message {+20 flags, +24 location handle,
// +28 a matrix}) -> the copy (the queue entry +4), or r3 as it came: a
// live location (TLS 236) and fewer than 128 updates: the next entry goes
// at the end of the location's chain (+4, then each entry's s16 +0), gets
// the matrix, and bit 0 of u16 +2 from flag bit 4. LR, r30 / r31 and the
// 112-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(822382E8, effect_location_update_queue, {
    StoreOverlay memory(stores);
    uint32_t message = ctx.r3.u32, frame = PushFrame(memory, ctx, 30, 112);
    uint32_t location = cseries::DatumTryAndGet(objects::TlsSlot(ctx, 236), memory.Load32(message + 24));
    uint32_t index = memory.Load32(kLocationUpdateCount);
    if (location == 0 || index >= 128)
        return message;
    bool flag = ((memory.Load32(message + 20) >> 4) & 1) != 0;
    uint32_t last = memory.Load32(location + 4), entry = kLocationUpdates + index * 56;
    memory.Store32(kLocationUpdateCount, index + 1);
    if (last == 0xFFFFFFFF)
        memory.Store32(location + 4, index);
    else
    {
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
    if (!cseries::Memcpy(memory, frame, entry + 4, message + 28, 52))
        return std::nullopt;
    memory.Store16(entry, 0xFFFF);
    memory.Store16(entry + 2, flag ? uint16_t(memory.Load16(entry + 2) | 1) : uint16_t(memory.Load16(entry + 2) & ~1));
    return entry + 4;
})
