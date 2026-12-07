// AI record writers (docs/ROADMAP.md 6.4 simulation, AI): per-tick actor
// timer and behavior-stamp updates, a point list append, a 84-byte record
// initializer, a squad candidate append and the sift up / down of the AI
// open-list heap, decompiled as H3_REPLACE_STORES (replace.h). The game
// state is read in guest memory the way the originals read it (by index,
// no salt check), every store is recorded and reads that follow a store go
// through a StoreOverlay. None of them calls anything. Stack writes the
// originals make are recorded too (red-zone saves, __savegprlr_N's saved
// registers and LR, an fctiwz spill), so plain mode leaves the bytes the
// originals leave (private/re/port_log.md 2026-12-02). Names are guesses
// ("name unconfirmed").

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::GuestStores;
    using h3::native::cseries::StoreOverlay;

    constexpr uint32_t kActorBytes = 2700;
    constexpr uint32_t kSquadBytes = 176;

    // Game time globals (TLS 188): +4 s16 ticks per second, +12 s32 ticks.
    constexpr uint32_t kTimeTicksPerSecond = 4;
    constexpr uint32_t kTimeTicks = 12;

    // lis -32254 (0x82020000) + 11712: 0.5.
    constexpr uint32_t kRealHalf = 0x82022DC0;
    // lis -32254 + 5780: FLT_MAX; + 2448 more: -FLT_MAX.
    constexpr uint32_t kRealMax = 0x82021694;
    constexpr uint32_t kRealMinusMax = 0x82022024;

    // lis -32141 (0x82730000) - 8264: a running stamp (s32); - 11432: the
    // AI behavior table (12-byte entries, +0 a guest pointer).
    constexpr uint32_t kBehaviorStamp = 0x8272DFB8;
    constexpr uint32_t kBehaviorTable = 0x8272D358;
    constexpr uint32_t kBehaviorEntryBytes = 12;
    constexpr int32_t kBehaviorCount = 197;

    // __savegprlr_N: rN .. r31 at -8 x (33 - N) .. -16 from the caller's
    // r1, LR (r12) at -8.
    void SaveGprLr(GuestStores& stores, const PPCContext& ctx, int first)
    {
        const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
            &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        for (int n = first; n <= 31; n++)
            stores.Store64(ctx.r1.u32 - 8 * uint32_t(33 - n), registers[n - 14]->u64);
        stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }

    int32_t S16(uint32_t value) { return int16_t(uint16_t(value)); }

    // The AI open-list heap (82551F78 / 82552058): 1-based, entry i at
    // +0x220B6 + 4i (u16 node) and +0x220B8 + 4i (s16 key); s16 +0x220B4
    // the end index; node n's heap position at +244 + 68n (s16).
    constexpr uint32_t kHeapNode = 0x220B6;       // lis 2 | 8374
    constexpr uint32_t kHeapKeyIndex = 34862;     // (i + 34862) x 4 = 0x220B8 + 4i
    constexpr uint32_t kHeapEnd = 0x220B4;        // addis 2 + 8372
    constexpr uint32_t kHeapNodeBytes = 68;
    constexpr uint32_t kHeapNodePosition = 244;

    // Longest sift walked; past it the original runs.
    constexpr uint32_t kMaxSiftSteps = 64;
}

// actor_stamp_behaviors(r3 actor) -> r3 as it came: the stamp at
// 0x8272DFB8 += 1 (stored); then, unless the actor's u16 +644 (a count) is
// 0x8000 or more, for i = 0 .. that count (s16, inclusive, re-read every
// step), i < 8: the behavior index u16 at actor + s16 (actor + 628 + 2i) +
// 116; one in 0..196 gets the new stamp at its table entry's pointer + 12
// (name unconfirmed).
H3_REPLACE_STORES(820AE6C8, actor_stamp_behaviors, {
    constexpr uint32_t kActorBehaviorCount = 644;
    constexpr uint32_t kActorBehaviorOffsets = 628;  // (i + 314) x 2
    constexpr uint32_t kBehaviorIndex = 116;
    constexpr uint32_t kBehaviorStampField = 12;
    StoreOverlay memory(stores);
    uint32_t stamp = memory.Load32(kBehaviorStamp) + 1;
    memory.Store32(kBehaviorStamp, stamp);
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    if (memory.Load16(actor + kActorBehaviorCount) >= 0x8000)
        return ctx.r3.u32;
    for (int32_t i = 0;; i = S16(uint32_t(i + 1)))
    {
        int32_t behavior = -1;
        if (i >= 0 && i < 8)
        {
            int32_t offset = S16(memory.Load16(actor + kActorBehaviorOffsets + uint32_t(i) * 2));
            behavior = S16(memory.Load16(actor + uint32_t(offset) + kBehaviorIndex));
        }
        if (behavior >= 0 && behavior < kBehaviorCount)
        {
            uint32_t entry = memory.Load32(kBehaviorTable + uint32_t(behavior) * kBehaviorEntryBytes);
            memory.Store32(entry + kBehaviorStampField, stamp);
        }
        if (!(S16(uint32_t(i + 1)) <= S16(memory.Load16(actor + kActorBehaviorCount))))
            break;
    }
    return ctx.r3.u32;
})

// actor_update_timers(r3 actor) -> r3 as it came: byte +1316 = 0; when
// the word +1348 (a start tick) isn't NONE and the game time's ticks minus
// it exceed fctiwz(single(ticks per second) + 0.5), +1344 = +1348 = NONE;
// then each of the five 8-byte entries at +776 whose word isn't NONE
// counts its s16 +4 down, and at or below 0 clears its bit (word as a
// shift) in +816 and becomes NONE. The tick conversion goes through
// -16(r1) (std of the s16, then stfiwx): recorded (name unconfirmed).
H3_REPLACE_STORES(820BF420, actor_update_timers, {
    constexpr uint32_t kActorFlag1316 = 1316;
    constexpr uint32_t kActorTimer1344 = 1344;
    constexpr uint32_t kActorStartTick = 1348;
    constexpr uint32_t kActorEntries = 776;  // (97 + j) x 8
    constexpr uint32_t kActorEntryBits = 816;
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t start = memory.Load32(actor + kActorStartTick);
    memory.Store8(actor + kActorFlag1316, 0);
    if (start != objects::kNone)
    {
        uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
        int32_t perSecond = S16(memory.Load16(time + kTimeTicksPerSecond));
        int32_t elapsed = int32_t(memory.Load32(time + kTimeTicks) - start);
        stores.Store64(ctx.r1.u32 - 16, uint64_t(int64_t(perSecond)));  // std r11,-16(r1)
        double rate = objects::Single(double(perSecond));                // fcfid; frsp
        double rounded = objects::Single(rate + double(objects::LoadFloat(kRealHalf)));  // fadds
        int32_t limit = objects::TruncateToInt32(rounded);              // fctiwz
        stores.Store32(ctx.r1.u32 - 16, uint32_t(limit));               // stfiwx
        if (elapsed > limit)
        {
            memory.Store32(actor + kActorTimer1344, objects::kNone);
            memory.Store32(actor + kActorStartTick, objects::kNone);
        }
    }
    for (uint32_t j = 0; j < 5; j++)
    {
        uint32_t entry = actor + kActorEntries + j * 8;
        uint32_t bit = memory.Load32(entry);
        if (bit == objects::kNone)
            continue;
        int32_t count = S16(uint32_t(memory.Load16(entry + 4)) - 1);
        memory.Store16(entry + 4, uint16_t(count));
        if (count > 0)
            continue;
        memory.Store32(actor + kActorEntryBits, memory.Load32(actor + kActorEntryBits) & ~objects::ShiftBit(bit));
        memory.Store32(entry, objects::kNone);
    }
    return ctx.r3.u32;
})

// actor_point_list_append(r3 list, r4 word, r5 flags, r6 point (two
// reals), f1 real) -> r3 0 when the list's s16 +2 count is exactly 256;
// else 1 after count += 1, +4 += 1 when r5 bit 0, +6 += 1 when r5 bit 3,
// and the 20-byte entry at +12 + 20 x count: +0 r5 (u16), +4 r4, +2 -1,
// +8 / +12 the point's +0 / +4, +16 f1 (name unconfirmed).
H3_REPLACE_STORES(820C9240, actor_point_list_append, {
    constexpr uint32_t kListCount = 2;
    constexpr uint32_t kListBit0Count = 4;
    constexpr uint32_t kListBit3Count = 6;
    constexpr uint32_t kListEntries = 12;
    constexpr uint32_t kEntryBytes = 20;
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t list = ctx.r3.u32, flags = ctx.r5.u32, point = ctx.r6.u32;
    StoreOverlay memory(stores);
    int32_t count = S16(memory.Load16(list + kListCount));
    if (count == 256)
        return 0;
    uint32_t entry = list + uint32_t(count) * kEntryBytes + kListEntries;
    memory.Store16(list + kListCount, uint16_t(count + 1));
    if (flags & 1)
        memory.Store16(list + kListBit0Count, uint16_t(memory.Load16(list + kListBit0Count) + 1));
    if (flags & 8)
        memory.Store16(list + kListBit3Count, uint16_t(memory.Load16(list + kListBit3Count) + 1));
    memory.Store16(entry + 0, uint16_t(flags));
    memory.Store32(entry + 4, ctx.r4.u32);
    memory.Store16(entry + 2, 0xFFFF);
    uint32_t y = memory.Load32(point + 4);  // lfs f0,4(r6)
    uint32_t x = memory.Load32(point + 0);  // lfs f13,0(r6)
    memory.Store32(entry + 8, objects::FloatRegisterBits(x));
    memory.Store32(entry + 12, objects::FloatRegisterBits(y));
    memory.Store32(entry + 16, objects::SingleBits(ctx.f1.f64));
    return 1;
})

// actor_record_84_initialize(r3 record, r4 point, r5 -, r6, r7, r8 point,
// r9, r10, f1) -> r3 as it came: +0..+8 = *r4, +12 = f1, +16 = r7, +20 =
// r6, +24 = 0, s16 +28..+34 = 0, bytes +36 / +37 = 1, +64 = 0, +40..+48 and
// +52..+60 = *r8, +68 = r9, +72 = r10, +76 = -FLT_MAX, +80 = FLT_MAX. Both
// points are read before any store. Saves r22-r31 and LR
// (__savegprlr_22): recorded (name unconfirmed).
H3_REPLACE_STORES(820C7CE0, actor_record_84_initialize, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t record = ctx.r3.u32;
    SaveGprLr(stores, ctx, 22);
    uint32_t second[3], first[3];
    for (uint32_t i = 0; i < 3; i++)
    {
        second[i] = objects::Load32(ctx.r8.u32 + 4 * i);
        first[i] = objects::Load32(ctx.r4.u32 + 4 * i);
    }
    stores.Store32(record + 12, objects::SingleBits(ctx.f1.f64));
    stores.Store32(record + 20, ctx.r6.u32);
    stores.Store32(record + 0, first[0]);
    stores.Store32(record + 4, first[1]);
    stores.Store32(record + 8, first[2]);
    stores.Store32(record + 76, objects::FloatRegisterBits(objects::Load32(kRealMinusMax)));
    stores.Store32(record + 16, ctx.r7.u32);
    stores.Store32(record + 80, objects::FloatRegisterBits(objects::Load32(kRealMax)));
    stores.Store32(record + 24, 0);
    stores.Store16(record + 28, 0);
    stores.Store16(record + 30, 0);
    stores.Store16(record + 32, 0);
    stores.Store16(record + 34, 0);
    stores.Store8(record + 36, 1);
    stores.Store8(record + 37, 1);
    stores.Store8(record + 64, 0);
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(record + 40 + 4 * i, second[i]);
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(record + 52 + 4 * i, second[i]);
    stores.Store32(record + 68, ctx.r9.u32);
    stores.Store32(record + 72, ctx.r10.u32);
    return ctx.r3.u32;
})

// squad_candidate_append(r3 squad, r4 word, r5 table (8-byte entries), r6
// out (16-byte entries), r7 s16 count) -> r3 0 when the squad's s16 +20 is
// 0 or less, or its s16 +98 isn't NONE and the table entry it indexes has
// byte +6 set; else 1 after out[count] = { u16 squad, -1, u16 +98, u16
// +172, r4 } and count += 1. Saves r31 in its red zone (std r31,-8(r1)):
// recorded (name unconfirmed).
H3_REPLACE_STORES(8250DF90, squad_candidate_append, {
    constexpr uint32_t kSquad20 = 20;
    constexpr uint32_t kSquad98 = 98;
    constexpr uint32_t kSquad172 = 172;
    stores.Store64(ctx.r1.u32 - 8, ctx.r31.u64);
    StoreOverlay memory(stores);
    uint32_t squadHandle = ctx.r3.u32, counter = ctx.r7.u32;
    int32_t count = S16(memory.Load16(counter));
    uint32_t squad = objects::DataArrayElement(ctx, tls::kSquads, squadHandle, kSquadBytes);
    uint32_t out = ctx.r6.u32 + uint32_t(count) * 16;
    if (S16(memory.Load16(squad + kSquad20)) <= 0)
        return 0;
    int32_t index = S16(memory.Load16(squad + kSquad98));
    if (index != -1 && memory.Load8(ctx.r5.u32 + uint32_t(index) * 8 + 6) != 0)
        return 0;
    memory.Store16(out + 0, uint16_t(squadHandle));
    memory.Store16(out + 2, 0xFFFF);
    uint16_t value98 = memory.Load16(squad + kSquad98);
    memory.Store32(out + 8, ctx.r4.u32);
    memory.Store16(counter, uint16_t(count + 1));
    memory.Store16(out + 4, value98);
    memory.Store16(out + 6, memory.Load16(squad + kSquad172));
    return 1;
})

// ai_heap_sift_up(r3 heap, r4 position) -> r3 as it came: the entry at r4
// moves toward the root while its key is below its parent's (s16
// compares; parent = position >> 1, arithmetic), each parent moved down
// with its node's position updated; then the entry lands with its node's
// position = where it stopped. Saves r27-r31 and LR (__savegprlr_27):
// recorded (name unconfirmed).
H3_REPLACE_STORES(82551F78, ai_heap_sift_up, {
    uint32_t heap = ctx.r3.u32;
    SaveGprLr(stores, ctx, 27);
    StoreOverlay memory(stores);
    auto nodeAt = [&](int32_t i) { return heap + kHeapNode + uint32_t(i) * 4; };
    auto keyAt = [&](int32_t i) { return heap + (uint32_t(i) + kHeapKeyIndex) * 4; };
    uint32_t position = ctx.r4.u32;  // r4: the full register; stored as its low half
    int32_t start = S16(position);
    uint16_t node = memory.Load16(nodeAt(start));
    uint16_t key = memory.Load16(keyAt(start));
    if (start > 1)
    {
        int32_t ownKey = S16(key);
        for (uint32_t steps = 0;; steps++)
        {
            if (steps > kMaxSiftSteps)
                return std::nullopt;
            int32_t here = S16(position);
            int32_t parent = S16(uint32_t(here >> 1));
            uint16_t parentKey = memory.Load16(keyAt(parent));
            uint16_t parentNode = memory.Load16(nodeAt(parent));
            if (!(ownKey < S16(parentKey)))
                break;
            memory.Store16(nodeAt(here), parentNode);
            memory.Store16(keyAt(here), parentKey);
            memory.Store16(heap + uint32_t(S16(parentNode)) * kHeapNodeBytes + kHeapNodePosition, uint16_t(position));
            position = uint32_t(here >> 1);  // r6: srawi of the s16
            if (!(parent > 1))
                break;
        }
    }
    int32_t at = S16(position);
    memory.Store16(nodeAt(at), node);
    memory.Store16(keyAt(at), key);
    memory.Store16(heap + uint32_t(S16(node)) * kHeapNodeBytes + kHeapNodePosition, uint16_t(position));
    return ctx.r3.u32;
})

// ai_heap_sift_down(r3 heap, r4 -) -> r3 as it came: the root entry (1)
// moves down: of the children 2p and 2p + 1 below the s16 end index
// (re-read every step; the first one at or past it ends the scan), the
// one with the smallest key below the moving key (strict, the first on a
// tie) moves up with its node's position updated; then the root's entry
// lands where it stopped. r4 is only stored, in the caller's parameter
// area (sth r4,30(r1)); saves r22-r31 and LR (__savegprlr_22): both
// recorded (name unconfirmed).
H3_REPLACE_STORES(82552058, ai_heap_sift_down, {
    uint32_t heap = ctx.r3.u32;
    SaveGprLr(stores, ctx, 22);
    stores.Store16(ctx.r1.u32 + 30, uint16_t(ctx.r4.u32));
    StoreOverlay memory(stores);
    auto nodeAt = [&](int32_t i) { return heap + kHeapNode + uint32_t(i) * 4; };
    auto keyAt = [&](int32_t i) { return heap + (uint32_t(i) + kHeapKeyIndex) * 4; };
    uint16_t rootNode = memory.Load16(nodeAt(1));  // r26
    uint16_t rootKey = memory.Load16(keyAt(1));    // r25
    uint32_t position = 1;                         // r4
    for (uint32_t steps = 0;; steps++)
    {
        if (steps > kMaxSiftSteps)
            return std::nullopt;
        int32_t end = S16(memory.Load16(heap + kHeapEnd));
        int32_t here = S16(position);
        int32_t best = here;          // r5
        uint16_t bestNode = rootNode;  // r6
        uint16_t bestKey = rootKey;    // r9
        for (int32_t j = 0; j < 2; j++)
        {
            int32_t child = S16(uint32_t(here * 2 + j));
            if (child >= end)
                break;
            uint16_t childKey = memory.Load16(keyAt(child));
            if (S16(childKey) < S16(bestKey))
            {
                best = child;
                bestKey = childKey;
                bestNode = memory.Load16(nodeAt(child));
            }
        }
        if (best == here)
            break;
        memory.Store16(nodeAt(here), bestNode);
        memory.Store16(keyAt(here), bestKey);
        memory.Store16(heap + uint32_t(S16(bestNode)) * kHeapNodeBytes + kHeapNodePosition, uint16_t(position));
        position = uint32_t(best);
    }
    int32_t at = S16(position);
    memory.Store16(nodeAt(at), rootNode);
    memory.Store16(keyAt(at), rootKey);
    memory.Store16(heap + uint32_t(S16(rootNode)) * kHeapNodeBytes + kHeapNodePosition, uint16_t(position));
    return ctx.r3.u32;
})
