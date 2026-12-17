// More data-array iterator, object iterator and delete callers (docs/
// ROADMAP.md 6.4 simulation; addresses 8208-8252): an element skip, unit
// and flag scans over the players, pooled-entry walks, a timed sound
// entry sweep, object placement resets, small lookups with object flags,
// decompiled as H3_REPLACE_STORES (replace.h). Callees are verified
// natives, inlined as they compute: data_iterator_next (82084740) and
// datum_delete (82085528) through cseries::DataIteratorNextCall /
// DatumDeleteCall (data_array.h), data_next_index (821EC7B0: std r31 -8),
// iterator_next_skipping_flag_2 (820A7970, its 112-byte frame), and the
// frameless object_iterator_next (82103118), object_try_and_get_and_
// verify_type (820AC748), game_globals_option_304_active (820807A0),
// system_milliseconds (82080608). Frames (LR, saved registers, back
// chain) and stack stores are recorded. Reads that follow a store go
// through a StoreOverlay. Names are guesses ("name unconfirmed").

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/countdown_bytes.h"
#include "game/game_state_layout.h"
#include "game/network_notify.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_82098818);  // more than one player in a campaign game

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::cseries::StoreOverlay;
    using objects::FloatRegisterBits;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kMaxSteps = 0x100000;
    constexpr uint32_t kOption304 = 320;  // game globals: the options' s16 +304

    // Pointers to data arrays: lis -32130 (0x827E0000) + 13900 (28-byte
    // counted elements), + 13904 (292-byte), + 13908 (20-byte).
    constexpr uint32_t kCountedArray = 0x827E364C;
    constexpr uint32_t kSoundArray = 0x827E3650;
    constexpr uint32_t kPendingArray = 0x827E3654;
    constexpr uint64_t kLis827E = 0xFFFFFFFF827E0000ull;  // lis rN,-32130 as a 64-bit register
    constexpr uint32_t kTimeStampBundleImport = 0x82000630;
    // lis -32254 (0x82020000) + 9500 / + 8700; lis -32252 - 21896.
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealThousandth = 0x8203AA78;
    // lis -31980 (0x83140000) - 6748: three counts 2408 apart, +7224 a
    // flag, +7228 its time. lis -31974 (0x831A0000) - 23576: a deadline.
    constexpr uint32_t kPendingCounts = 0x8313E5A4;
    constexpr uint32_t kDeadline = 0x8319A3E8;
    // lis -32136 (0x82780000) + 13020: the default placement value.
    constexpr uint32_t kDefaultPlacement = 0x827832DC;
    // lis -32107 (0x82950000) - 7248 + 0x10202 / + 0x10204.
    constexpr uint32_t kSessionStarted = 0x8295E5B2;
    constexpr uint32_t kSessionStartTime = 0x8295E5B4;
    constexpr uint32_t kSessionEndTick = 0x8295E5B8;   // + 0x10208
    constexpr uint32_t kSessionPaused = 0x8294E3F0;    // + 64
    constexpr uint32_t kSessionTick = 0x8294E3AC;      // lis -32107 - 7252

    // The prologue's stores: rN .. r31 at -8 x (33 - N), LR at -8, the back
    // chain (first = 32: LR only). Returns the frame.
    uint32_t PushFrame(StoreOverlay& memory, const PPCContext& ctx, int first, uint32_t bytes)
    {
        const PPCRegister* registers[] = { &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        uint32_t sp = ctx.r1.u32;
        for (int n = first; n <= 31; n++)
            cseries::StoreRegister(memory, sp - 8 * uint32_t(33 - n), registers[n - 23]->u64);
        memory.Store32(sp - 8, uint32_t(ctx.lr));
        memory.Store32(sp - bytes, sp);
        return sp - bytes;
    }

    // addi r3,r1,N as a 64-bit register.
    uint64_t FrameRegister(const PPCContext& ctx, uint32_t address) { return (ctx.r1.u64 & 0xFFFFFFFF00000000ull) | address; }

    // A {array, NONE, NONE} iterator in the frame, stored as the originals do.
    void StartIterator(StoreOverlay& memory, uint32_t iterator, uint32_t array)
    {
        memory.Store32(iterator + 8, kNone);
        memory.Store32(iterator + 4, kNone);
        memory.Store32(iterator + 0, array);
    }

    uint32_t ObjectData(const StoreOverlay& memory, const PPCContext& ctx, uint32_t object)
    {
        uint32_t headers = memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + kDataOffset);
        return memory.Load32(headers + ((object << 4) & 0x000FFFF0) + 12);
    }

    // 820AC748's body.
    uint32_t ObjectTryAndGet(const PPCContext& ctx, uint32_t object, uint32_t mask)
    {
        uint32_t header = cseries::DatumTryAndGet(objects::TlsSlot(ctx, tls::kObjects), object);
        if (header == 0 || (objects::ShiftBit(objects::Load8(header + 3)) & mask) == 0)
            return 0;
        return objects::Load32(header + 12);
    }

    // 820807A0's body.
    bool GameOption304Active(const PPCContext& ctx)
    {
        uint32_t globals = objects::TlsSlot(ctx, tls::kGameGlobals);
        if (globals == 0 || (objects::Load8(globals) == 0 && objects::Load8(globals + 1) == 0))
            return false;
        return objects::Load16(globals + kOption304) != 0;
    }

    uint32_t Milliseconds() { return objects::Load32(objects::Load32(kTimeStampBundleImport) + 16); }

    // iterator_next_skipping_flag_2 (820A7970) called with the stack
    // pointer sp: its 112-byte frame, then the data iterator's below it;
    // the element (record +0), 0 at the end.
    std::optional<uint32_t> NextSkippingFlag2Call(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr, uint64_t r30,
        uint64_t r31, uint32_t record)
    {
        uint64_t recordRegister = FrameRegister(ctx, record);
        memory.Store32(sp - 8, lr);
        cseries::StoreRegister(memory, sp - 24, r30);
        cseries::StoreRegister(memory, sp - 16, r31);
        memory.Store32(sp - 112, sp);
        uint32_t nested = 0x820A7994;
        for (uint32_t steps = 0; steps < kMaxSteps; steps++)
        {
            std::optional<uint32_t> next =
                cseries::DataIteratorNextCall(memory, sp - 112, nested, recordRegister + 4, recordRegister, recordRegister + 4);
            if (!next)
                return std::nullopt;
            memory.Store32(record, *next);
            if (*next == 0 || (memory.Load32(*next + 4) & 2) == 0)
                return next;
            nested = 0x820A79BC;
        }
        return std::nullopt;
    }

    // object_iterator_next (82103118) through the overlay: +0 data, +4
    // type mask, +8 header flags, +16 next index, +20 handle.
    bool ObjectIteratorNext(StoreOverlay& memory, const PPCContext& ctx, uint32_t iterator)
    {
        uint32_t array = objects::TlsSlot(ctx, tls::kObjects);
        int32_t index = int32_t(memory.Load32(iterator + 16)), end = int32_t(memory.Load32(array + 56));
        uint32_t header = memory.Load32(array + kDataOffset) + (uint32_t(index) << 4), found = 0;
        for (; index < end && found == 0; header += 16)
        {
            int32_t salt = int16_t(memory.Load16(header));
            uint32_t handle = (uint32_t(salt) << 16) | uint32_t(index);
            index++;
            uint32_t flags = memory.Load32(iterator + 8);
            if (salt == 0 || (memory.Load8(header + 2) & flags) != flags ||
                (objects::ShiftBit(memory.Load8(header + 3)) & memory.Load32(iterator + 4)) == 0)
                continue;
            found = memory.Load32(header + 12);
            memory.Store32(iterator + 20, handle);
            break;
        }
        memory.Store32(iterator + 16, uint32_t(index));
        memory.Store32(iterator, found);
        return found != 0;
    }

    // The object iterator's fields as its callers set them up (+24 a
    // 0x86868686 guard).
    void StartObjectIterator(StoreOverlay& memory, uint32_t iterator, uint32_t mask, uint32_t flags)
    {
        memory.Store32(iterator + 0, 0);
        memory.Store32(iterator + 24, 0x86868686);
        memory.Store32(iterator + 8, flags);
        memory.Store32(iterator + 12, 0);
        memory.Store32(iterator + 16, 0);
        memory.Store32(iterator + 20, kNone);
        memory.Store32(iterator + 4, mask);
    }
}

// iterator_next_skipping_unowned(r3 record {element, iterator}) -> bool:
// the next element whose +40 isn't NONE (name unconfirmed).
H3_REPLACE_STORES(821DAD90, iterator_next_skipping_unowned, {
    StoreOverlay memory(stores);
    uint32_t record = ctx.r3.u32, frame = PushFrame(memory, ctx, 30, 112), lr = 0x821DADB4;
    uint64_t r31 = ctx.r3.u64, r30 = ctx.r3.u64 + 4;
    for (uint32_t steps = 0; steps < kMaxSteps; steps++)
    {
        std::optional<uint32_t> element = cseries::DataIteratorNextCall(memory, frame, lr, r30, r31, r30);
        if (!element)
            return std::nullopt;
        memory.Store32(record, *element);
        if (*element == 0)
            return 0;
        if (memory.Load32(memory.Load32(record) + 40) != kNone)
            return 1;
        lr = 0x821DADD8;
    }
    return std::nullopt;
})

// players_find_flagged_unit(r3 out) -> bool: unless the campaign's game
// globals +340 has bit 1, the last player (TLS 96) whose unit (+40) has
// bit 3 of its +276; out = that unit (name unconfirmed).
H3_REPLACE_STORES(821D9DF8, players_find_flagged_unit, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 29, 128), iterator = frame + 84;
    uint32_t globals = objects::TlsSlot(ctx, tls::kGameGlobals);
    uint32_t options = memory.Load32(globals + 16) == 1 ? memory.Load32(globals + 340) : 0;
    if (((options >> 1) & 1) != 0)
        return 0;
    StartIterator(memory, iterator, objects::TlsSlot(ctx, tls::kPlayers));
    uint64_t found = 0, r31 = objects::Load32(ctx.r13.u32);
    uint32_t lr = 0x821D9E5C;
    for (uint32_t steps = 0; steps < kMaxSteps; steps++)
    {
        std::optional<uint32_t> player = cseries::DataIteratorNextCall(memory, frame, lr, found, r31, FrameRegister(ctx, iterator));
        if (!player)
            return std::nullopt;
        memory.Store32(frame + 80, *player);
        if (*player == 0)
            return uint32_t(found);
        uint32_t unit = memory.Load32(*player + 40);
        if (unit != kNone && ((memory.Load32(ObjectData(memory, ctx, unit) + 276) >> 3) & 1) != 0)
        {
            found = 1;
            memory.Store32(ctx.r3.u32, unit);
        }
        lr = 0x821D9EAC;
    }
    return std::nullopt;
})

// pool_walk_next_unloaded(r3 walk {pool, .., +68 element, +72 iterator,
// +84 done, +96 mode}) -> the last element (r3 as it came when done
// already): steps to the next 20-byte entry with a state (+3) below 2 and
// s16 +6 of 2, or of 0 with flag 0x8 (skipped while mode is 0); the end
// sets the done byte (name unconfirmed).
H3_REPLACE_STORES(822ABF40, pool_walk_next_unloaded, {
    StoreOverlay memory(stores);
    uint32_t walk = ctx.r3.u32, frame = PushFrame(memory, ctx, 28, 128), element = walk;
    if (memory.Load8(walk + 84) != 0)
        return walk;
    for (uint32_t steps = 0; steps < kMaxSteps; steps++)
    {
        std::optional<uint32_t> next =
            cseries::DataIteratorNextCall(memory, frame, 0x822ABF70, ctx.r3.u64 + 68, ctx.r3.u64, ctx.r3.u64 + 72);
        if (!next)
            return std::nullopt;
        element = *next;
        memory.Store32(walk + 68, element);
        if (element == 0)
            memory.Store8(walk + 84, 1);
        else
        {
            uint32_t entry = memory.Load32(memory.Load32(walk) + kDataOffset) + (memory.Load32(walk + 76) & 0xFFFF) * 20;
            bool idle = memory.Load16(entry + 6) == 0 && (memory.Load8(entry + 2) & 8) != 0;
            if (!(memory.Load8(walk + 96) == 0 && idle) && memory.Load8(entry + 3) < 2 && (memory.Load16(entry + 6) == 2 || idle))
                return element;
        }
        if (memory.Load8(walk + 84) != 0)
            return element;
    }
    return std::nullopt;
})

// cache_elements_mark_used(r3 cache) -> 0: every 8-byte element of its
// data array (+8) with flag 0x2, or 0x8 and a handle without the sign bit,
// gets state byte +3 = 1 when it was 0 (name unconfirmed).
H3_REPLACE_STORES(822AE030, cache_elements_mark_used, {
    StoreOverlay memory(stores);
    uint32_t cache = ctx.r3.u32, frame = PushFrame(memory, ctx, 30, 128), iterator = frame + 84;
    memory.Store32(iterator, memory.Load32(cache + 8));
    memory.Store32(iterator + 8, kNone);
    memory.Store32(iterator + 4, kNone);
    uint32_t lr = 0x822AE064;
    uint64_t r30 = ctx.r30.u64;
    for (uint32_t steps = 0; steps < kMaxSteps; steps++)
    {
        std::optional<uint32_t> next = cseries::DataIteratorNextCall(memory, frame, lr, r30, ctx.r3.u64, FrameRegister(ctx, iterator));
        if (!next)
            return std::nullopt;
        memory.Store32(frame + 80, *next);
        if (*next == 0)
            return 0;
        uint32_t handle = memory.Load32(iterator + 4);
        uint32_t element = ((handle << 3) & 0x0007FFF8) + memory.Load32(memory.Load32(cache + 8) + kDataOffset);
        uint8_t flags = memory.Load8(element + 2);
        if (((flags & 2) != 0 || (int32_t(handle) >= 0 && (flags & 8) != 0)) && memory.Load8(element + 3) == 0)
            memory.Store8(element + 3, 1);
        lr = 0x822AE0E8;
        r30 = 1;
    }
    return std::nullopt;
})

// pending_sounds_release_all() -> 0: every element of the array at
// 0x827E3654 is deleted after its counted element (+8, array 0x827E364C)
// loses a use (byte +2 bits 2-7): at none left its byte +3 bit 1 clears
// and it is deleted too (name unconfirmed).
H3_REPLACE_STORES(821F9F28, pending_sounds_release_all, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 27, 144), iterator = frame + 84, lr = 0x821F9F54;
    StartIterator(memory, iterator, memory.Load32(kPendingArray));
    uint64_t r31 = ctx.r31.u64;
    for (uint32_t steps = 0; steps < kMaxSteps; steps++)
    {
        std::optional<uint32_t> next = cseries::DataIteratorNextCall(memory, frame, lr, kLis827E, r31, FrameRegister(ctx, iterator));
        if (!next)
            return std::nullopt;
        memory.Store32(frame + 80, *next);
        if (*next == 0)
            return 0;
        uint32_t handle = memory.Load32(iterator + 4);
        uint32_t element = memory.Load32(memory.Load32(kPendingArray) + kDataOffset) + (handle & 0xFFFF) * 20;
        r31 = element;
        uint32_t counted = memory.Load32(element + 8);
        if (counted != kNone)
        {
            uint32_t entry = memory.Load32(memory.Load32(kCountedArray) + kDataOffset) + (counted & 0xFFFF) * 28;
            uint8_t uses = memory.Load8(entry + 2);
            uses = uint8_t((((uses >> 2) - 1) << 2) | (uses & 3));
            memory.Store8(entry + 2, uses);
            if ((uses & 0xFC) == 0)
                memory.Store8(entry + 3, uint8_t(memory.Load8(entry + 3) & 0xFD));
            if ((memory.Load8(entry + 2) & 0xFC) == 0 &&
                !cseries::DatumDeleteCall(memory, frame, 0x821F9FEC, kLis827E, kLis827E, r31, memory.Load32(kCountedArray), counted))
                return std::nullopt;
            memory.Store32(element + 8, kNone);
        }
        if (!cseries::DatumDeleteCall(memory, frame, 0x821F9FFC, kLis827E, kLis827E, r31, memory.Load32(kPendingArray), handle))
            return std::nullopt;
        lr = 0x821FA004;
    }
    return std::nullopt;
})

// vocalization_delete(r3 handle) -> the TLS 252 array: the element's
// (+4, 92 bytes) object forgets it (the word +20 of the block at its s16
// +1022 == the handle -> NONE), then datum_delete, a tail call (name
// unconfirmed).
H3_REPLACE_STORES(82523D68, vocalization_delete, {
    StoreOverlay memory(stores);
    uint32_t handle = ctx.r3.u32, array = objects::TlsSlot(ctx, 252);
    uint32_t object = memory.Load32(memory.Load32(array + kDataOffset) + (handle & 0xFFFF) * 92 + 4);
    if (object != kNone)
    {
        uint32_t data = ObjectData(memory, ctx, object);
        uint32_t block = data + uint32_t(int32_t(int16_t(memory.Load16(data + 1022))));
        if (memory.Load32(block + 20) == handle)
            memory.Store32(block + 20, kNone);
    }
    if (!cseries::DatumDeleteCall(memory, ctx.r1.u32, uint32_t(ctx.lr), ctx.r29.u64, ctx.r30.u64, ctx.r31.u64, array, handle))
        return std::nullopt;
    return array;
})

// pending_count_timed_out() -> whether any of three counts has been
// nonzero for more than 500 ms; the flag +7224 and its start time +7228
// follow (name unconfirmed).
H3_REPLACE_STORES(8208DB10, pending_count_timed_out, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 29, 112);
    bool any = memory.Load32(kPendingCounts) != 0 || memory.Load32(kPendingCounts + 2408) != 0 ||
        memory.Load32(kPendingCounts + 4816) != 0;
    if (!any)
    {
        memory.Store8(kPendingCounts + 7224, 0);
        return 0;
    }
    if (memory.Load8(kPendingCounts + 7224) == 0)
        memory.Store32(kPendingCounts + 7228, Milliseconds());
    uint32_t start = memory.Load32(kPendingCounts + 7228);
    memory.Store8(kPendingCounts + 7224, 1);
    return Milliseconds() > start + 500 ? 1 : 0;
})

// object_byte_282_flag_0_set(r3 object, r4 bool) -> the object's data, 0
// for a stale handle, NONE for NONE (name unconfirmed).
H3_REPLACE_STORES(820FC7C8, object_byte_282_flag_0_set, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 32, 96);
    if (ctx.r3.u32 == kNone)
        return kNone;
    uint32_t data = ObjectTryAndGet(ctx, ctx.r3.u32, kNone);
    if (data == 0)
        return 0;
    uint8_t flags = memory.Load8(data + 282);
    memory.Store8(data + 282, (ctx.r4.u32 & 0xFF) != 0 ? uint8_t(flags | 1) : uint8_t(flags & ~1));
    return data;
})

// keyed_handler_find(r3 u16 key, r4 table of {u16 key, +4, +8, +12}
// ending with key 0xFFFF, r5 out found, r6 / r7 optional outs) -> the
// entry's +4, the first entry's for a missing key (which, when it isn't 0,
// also moves a deadline to a minute from now once that passed) (name
// unconfirmed).
H3_REPLACE_STORES(821AC628, keyed_handler_find, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 25, 144);
    uint32_t table = ctx.r4.u32, key = ctx.r3.u32 & 0xFFFF, entry = 0;
    for (uint32_t i = 0; memory.Load16(table + i * 16) != 0xFFFF; i++)
    {
        if (i == 0x10000)
            return std::nullopt;
        if (memory.Load16(table + i * 16) == key)
        {
            entry = table + i * 16;
            break;
        }
    }
    uint32_t result = memory.Load32((entry != 0 ? entry : table) + 4);
    uint32_t second = entry != 0 ? memory.Load32(entry + 8) : 0, third = entry != 0 ? memory.Load32(entry + 12) : 0;
    if (entry == 0 && key != 0 && Milliseconds() > memory.Load32(kDeadline))
        memory.Store32(kDeadline, Milliseconds() + 60000);
    memory.Store8(ctx.r5.u32, entry != 0 ? 1 : 0);
    if (ctx.r6.u32 != 0)
        memory.Store32(ctx.r6.u32, second);
    if (ctx.r7.u32 != 0)
        memory.Store32(ctx.r7.u32, third);
    return result;
})

// object_placement_kind_get(r3 out u16, r4 object) -> out: the default
// (0x827832DC), a biped's definition +936 (+938 with bit 2 of its +276);
// while still the default, the definition's +64 tag's first +136 entry's
// +222 (name unconfirmed).
H3_REPLACE_STORES(8225E1F8, object_placement_kind_get, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 29, 112);
    uint32_t out = ctx.r3.u32, object = ctx.r4.u32;
    uint16_t standard = memory.Load16(kDefaultPlacement);
    memory.Store16(out, standard);
    uint32_t data = ObjectData(memory, ctx, object);
    uint32_t definition = objects::RawTagAddress(memory.Load32(data));
    if (ObjectTryAndGet(ctx, object, 1) != 0)
        memory.Store16(out, memory.Load16(definition + ((memory.Load32(data + 276) & 4) != 0 ? 938 : 936)));
    if (memory.Load16(out) != standard)
        return out;
    uint32_t index = memory.Load32(definition + 64);
    if (index == kNone)
        return out;
    uint32_t tag = objects::RawTagAddress(index);
    if (memory.Load32(tag + 136) != 0)
        memory.Store16(out, memory.Load16(memory.Load32(tag + 140) + 222));
    return out;
})

// ai_unit_slot_add(r3 actor, r4 value) -> the unit's data (0 stale, NONE
// without a unit), or the actors array when all eight AI globals slots
// (+1020, 16 bytes) are taken: the first free one gets the actor's unit
// (+20), the value, 0, 0.0 and 0, and the unit byte +282 bit 0 (name
// unconfirmed).
H3_REPLACE_STORES(824FF158, ai_unit_slot_add, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 32, 96);
    uint32_t actors = objects::TlsSlot(ctx, tls::kActors), globals = objects::TlsSlot(ctx, tls::kAiGlobals);
    uint32_t actor = memory.Load32(actors + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * 2700;
    uint32_t slot = 0;
    while (slot < 8 && memory.Load32(globals + slot * 16 + 1020) != kNone)
        slot++;
    if (slot == 8)
        return actors;
    uint32_t at = globals + slot * 16;
    memory.Store16(at + 1028, 0);
    memory.Store32(at + 1020, memory.Load32(actor + 20));
    memory.Store32(at + 1024, ctx.r4.u32);
    memory.Store32(at + 1032, FloatRegisterBits(memory.Load32(kRealZero)));
    memory.Store16(at + 1030, 0);
    uint32_t unit = memory.Load32(actor + 20);
    if (unit == kNone)
        return kNone;
    uint32_t data = ObjectTryAndGet(ctx, unit, kNone);
    if (data != 0)
        memory.Store8(data + 282, uint8_t(memory.Load8(data + 282) | 1));
    return data;
})

// engine_player_marker_set(r3 player index, r4 handle) -> 1 while
// recording or playing (nothing stored), else 0: with a state (TLS 268,
// 12 bytes, +1412) of 0 or 1 and a handle, the engine globals' real
// (+63888 + 4 x index) = 1.0 and the player's bit in byte +63904 (name
// unconfirmed).
H3_REPLACE_STORES(82277890, engine_player_marker_set, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 32, 96);
    if (GameOption304Active(ctx))
        return 1;
    uint32_t player = ctx.r3.u32;
    if ((objects::ShiftBit(memory.Load32(objects::TlsSlot(ctx, 268) + player * 12 + 1412)) & 3) == 0 || ctx.r4.u32 == kNone)
        return 0;
    uint32_t engine = objects::TlsSlot(ctx, tls::kGameEngineGlobals), mask = engine + 65536 - 1632;
    memory.Store32((player + 15972) * 4 + engine, FloatRegisterBits(memory.Load32(kRealOne)));
    memory.Store8(mask, uint8_t(objects::ShiftBit(player) | memory.Load8(mask)));
    return 0;
})

// sound_iterator_next_marked(r3 handle cursor, r4 out {+0, s8 +4, +8
// real, +12, byte +16}) -> bool: the next element of the array at
// 0x827E3650 (292 bytes) whose byte +92 has 0x20 (name unconfirmed).
H3_REPLACE_STORES(821F7F60, sound_iterator_next_marked, {
    StoreOverlay memory(stores);
    uint32_t cursor = ctx.r3.u32, out = ctx.r4.u32, frame = PushFrame(memory, ctx, 27, 128);
    for (uint32_t steps = 0; steps < kMaxSteps; steps++)
    {
        uint32_t array = memory.Load32(kSoundArray);
        cseries::StoreRegister(memory, frame - 8, array);
        uint32_t handle = cseries::DataNextHandle(array, memory.Load32(cursor));
        memory.Store32(cursor, handle);
        if (handle == kNone)
            return 0;
        uint32_t element = memory.Load32(array + kDataOffset) + (handle & 0xFFFF) * 292;
        if ((memory.Load8(element + 92) & 0x20) == 0)
            continue;
        int8_t kind = int8_t(memory.Load8(element + 94));
        uint8_t flag = memory.Load8(element + 92) & 1;
        memory.Store32(out + 8, FloatRegisterBits(memory.Load32(element + 20)));
        uint32_t first = memory.Load32(element + 4), third = memory.Load32(element + 8);
        memory.Store32(out + 0, first);
        memory.Store32(out + 4, uint32_t(int32_t(kind)));
        memory.Store32(out + 12, third);
        memory.Store8(out + 16, flag);
        return 1;
    }
    return std::nullopt;
})

// objects_zone_entries_reset() -> 0: every object of type 7's s16 +562
// and +566 = NONE, +564 = 0 (name unconfirmed).
H3_REPLACE_STORES(821BE940, objects_zone_entries_reset, {
    StoreOverlay memory(stores);
    uint32_t iterator = PushFrame(memory, ctx, 28, 160) + 80;
    StartObjectIterator(memory, iterator, 128, 0);
    for (uint32_t steps = 0; steps < kMaxSteps; steps++)
    {
        if (!ObjectIteratorNext(memory, ctx, iterator))
            return 0;
        uint32_t data = ObjectData(memory, ctx, memory.Load32(iterator + 20));
        memory.Store16(data + 562, 0xFFFF);
        memory.Store16(data + 564, 0);
        memory.Store16(data + 566, 0xFFFF);
    }
    return std::nullopt;
})

// object_find_with_count_354(r3 out handle) -> bool: the first active
// (header flag 0x1) object of types 2 / 3 with an s16 +354 above 0 (name
// unconfirmed).
H3_REPLACE_STORES(8235C388, object_find_with_count_354, {
    StoreOverlay memory(stores);
    uint32_t iterator = PushFrame(memory, ctx, 30, 144) + 80;
    StartObjectIterator(memory, iterator, 12, 1);
    for (uint32_t steps = 0; steps < kMaxSteps; steps++)
    {
        if (!ObjectIteratorNext(memory, ctx, iterator))
            return 0;
        if (int16_t(memory.Load16(memory.Load32(iterator) + 354)) <= 0)
            continue;
        memory.Store32(ctx.r3.u32, memory.Load32(iterator + 20));
        return 1;
    }
    return std::nullopt;
})

// players_flag_13_clear() -> 0: flag 0x2000 of +4 of every player that
// iterator_next_skipping_flag_2 (820A7970) returns (name unconfirmed).
H3_REPLACE_STORES(820A86B0, players_flag_13_clear, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 32, 112), record = frame + 80;
    StartIterator(memory, record + 4, objects::TlsSlot(ctx, tls::kPlayers));
    uint32_t lr = 0x820A86E0;
    for (uint32_t steps = 0; steps < kMaxSteps; steps++)
    {
        std::optional<uint32_t> element = NextSkippingFlag2Call(memory, ctx, frame, lr, ctx.r30.u64, ctx.r31.u64, record);
        if (!element)
            return std::nullopt;
        if (*element == 0)
            return 0;
        uint32_t flags = memory.Load32(*element + 4);
        if ((flags & 0x2000) != 0)
            memory.Store32(*element + 4, flags & ~0x2000u);
        lr = 0x820A8710;
    }
    return std::nullopt;
})

// session_seconds_get(r3 optional out seconds) -> bool: only in a loaded
// game that allows flashlights, records or plays a film and has started
// (byte 0x8295E5B2): the time since 0x8295E5B4 in seconds (name
// unconfirmed).
H3_REPLACE_STORES(821E15F0, session_seconds_get, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 29, 128);
    uint32_t globals = objects::TlsSlot(ctx, tls::kGameGlobals);
    if (globals == 0 || memory.Load8(globals + 63520) == 0 || memory.Load8(globals) != 0 || memory.Load8(globals + 1) == 0)
        return 0;
    if (!GameOption304Active(ctx) || memory.Load8(kSessionStarted) == 0)
        return 0;
    if (ctx.r3.u32 == 0)
        return 1;
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t elapsed = Milliseconds() - memory.Load32(kSessionStartTime);
    cseries::StoreRegister(memory, frame + 80, elapsed);
    memory.Store32(ctx.r3.u32, SingleBits(Single(Single(double(elapsed)) * double(memory.LoadFloat(kRealThousandth)))));
    return 1;
})

// session_ticks_left(r3 out) -> bool: in a loaded game that allows
// flashlights, records or plays a film and isn't held (+64): the end tick
// (0x8295E5B8, not NONE) less the current one, when it isn't past it. LR
// and the 96-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(821E1D88, session_ticks_left, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 32, 96);
    uint32_t globals = objects::TlsSlot(ctx, tls::kGameGlobals);
    if (globals == 0 || memory.Load8(globals + 63520) == 0 || memory.Load8(globals) != 0 || memory.Load8(globals + 1) == 0)
        return 0;
    if (!GameOption304Active(ctx) || memory.Load32(kSessionPaused) != 0)
        return 0;
    uint32_t end = memory.Load32(kSessionEndTick), now = memory.Load32(kSessionTick);
    if (end == kNone || int32_t(end) < int32_t(now))
        return 0;
    memory.Store32(ctx.r3.u32, end - now);
    return 1;
})

// effects_player_mask_set(r3 object, r4 player, r5 bool) -> NONE: every
// effect (TLS 136, 156 bytes) of the object (+48): byte +65 gets the
// player's bit (effects with bit 7 of +4 only) or loses it. Callees:
// data_next_handle (820D04C8, its 96-byte frame), data_next_index (std r31
// -8). Saves r25-r31 (name unconfirmed).
H3_REPLACE_STORES(82234D78, effects_player_mask_set, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 25, 144), array = objects::TlsSlot(ctx, tls::kEffects);
    memory.Store32(frame - 8, 0x82234DA4);
    cseries::StoreRegister(memory, frame - 16, ctx.r5.u64);
    memory.Store32(frame - 96, frame);
    cseries::StoreRegister(memory, frame - 104, array);
    uint32_t bit = objects::ShiftBit(ctx.r4.u32);
    bool set = (ctx.r5.u32 & 0xFF) != 0;
    uint32_t handle = cseries::DataNextHandle(array, kNone);
    for (uint32_t steps = 0; handle != kNone; steps++)
    {
        if (steps == kMaxSteps)
            return std::nullopt;
        uint32_t effect = memory.Load32(array + kDataOffset) + (handle & 0xFFFF) * 156;
        uint32_t mask = memory.Load8(effect + 65);
        if (memory.Load32(effect + 48) == ctx.r3.u32)
        {
            if (set && ((memory.Load32(effect + 4) >> 7) & 1) != 0)
                memory.Store8(effect + 65, uint8_t(mask | bit));
            else if (!set && (uint32_t(int32_t(int8_t(mask))) & bit) != 0)
                memory.Store8(effect + 65, uint8_t(mask & ~bit));
        }
        cseries::StoreRegister(memory, frame - 8, array);
        handle = cseries::DataNextHandle(array, handle);
    }
    return kNone;
})

// players_screen_bytes_update(r3 eight 40-byte records) -> r3 as it came,
// or 0 in a campaign: a record with byte +1 clear loses byte +0; in a
// campaign with more than one player (sub_82098818, which only reads),
// countdown_bytes_update on one 24-byte record (TLS 348 +336) per player.
// LR, r31 and the 112-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(8212CC30, players_screen_bytes_update, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 31, 112), record = frame + 80, records = ctx.r3.u32;
    for (uint32_t i = 0; i < 8; i++)
        if (memory.Load8(records + i * 40 + 1) == 0)
            memory.Store8(records + i * 40, 0);
    if (memory.Load32(objects::TlsSlot(ctx, tls::kGameGlobals) + 16) != 1)
        return records;
    uint64_t r30 = ctx.r30.u64, r31 = objects::Load32(ctx.r13.u32);
    if ((h3::native::Call(ctx, base, sub_82098818) & 0xFF) == 0)
        return 0;
    StartIterator(memory, record + 4, objects::TlsSlot(ctx, tls::kPlayers));
    uint32_t bytes = objects::TlsSlot(ctx, tls::kChudGlobalData) + 336, lr = 0x8212CD0C;
    for (uint32_t steps = 0; steps < kMaxSteps; steps++)
    {
        std::optional<uint32_t> player = NextSkippingFlag2Call(memory, ctx, frame, lr, r30, r31, record);
        if (!player)
            return std::nullopt;
        if (*player == 0)
            return 0;
        if (!h3::native::game::CountdownBytesUpdate(memory, ctx, frame, bytes))
            return std::nullopt;
        bytes += 24;
        r31 = bytes;
        lr = 0x8212CD38;
    }
    return std::nullopt;
})

// players_flag_12_clear() -> r3 as it came while game globals byte +20 is
// 4, else 0: flag 0x1000 of +4 of every player that
// iterator_next_skipping_flag_2 returns, each with a player_changed notice
// (823A9FD8). LR and the 112-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(820A7888, players_flag_12_clear, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 32, 112), record = frame + 80, lr = 0x820A78E0;
    if (memory.Load8(objects::TlsSlot(ctx, tls::kGameGlobals) + 20) == 4)
        return ctx.r3.u32;
    StartIterator(memory, record + 4, objects::TlsSlot(ctx, tls::kPlayers));
    for (uint32_t steps = 0; steps < kMaxSteps; steps++)
    {
        std::optional<uint32_t> player = NextSkippingFlag2Call(memory, ctx, frame, lr, ctx.r30.u64, ctx.r31.u64, record);
        if (!player)
            return std::nullopt;
        if (*player == 0)
            return 0;
        uint32_t flags = memory.Load32(*player + 4);
        if ((flags & 0x1000) != 0)
        {
            memory.Store32(*player + 4, flags & ~0x1000u);
            if (!h3::native::game::PlayerChanged(memory, ctx, frame, 0x820A7918, memory.Load32(record + 8)))
                return std::nullopt;
        }
        lr = 0x820A7920;
    }
    return std::nullopt;
})

namespace
{
    // 822355C0 called with the stack pointer sp: r28 .. r31 and LR saved, a
    // 128-byte frame.
    std::optional<uint32_t> DeleteChain(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr, const uint64_t saved[4],
        uint32_t handle, uint64_t slot, uint32_t depth)
    {
        if (depth == 64)
            return std::nullopt;
        uint32_t frame = sp - 128, tlsBlock = objects::Load32(ctx.r13.u32);
        for (uint32_t i = 0; i < 4; i++)
            cseries::StoreRegister(memory, sp - 40 + i * 8, saved[i]);
        memory.Store32(sp - 8, lr);
        memory.Store32(frame, sp);
        if (handle == kNone)
            return kNone;
        uint32_t array = objects::TlsSlot(ctx, 200);
        uint32_t next = memory.Load32(memory.Load32(array + kDataOffset) + (handle & 0xFFFF) * 20 + 8);
        const uint64_t inner[4] = { slot, handle, 200, tlsBlock };
        if (next != kNone && !DeleteChain(memory, ctx, frame, 0x82235610, inner, next, slot, depth + 1))
            return std::nullopt;
        if (!cseries::DatumDeleteCall(memory, frame, 0x8223561C, handle, 200, tlsBlock, array, handle))
            return std::nullopt;
        uint32_t count = objects::TlsSlot(ctx, 304) + (uint32_t(slot) & 0xFF) * 12 + 4;
        memory.Store32(count, memory.Load32(count) - 1);
        return array;
    }
}

// tls200_chain_delete(r3 element, r4 byte slot) -> the array, NONE for
// NONE: the elements (20 bytes) behind it (+8) first, then it; the slot's
// count (TLS 304, 12 bytes, +4) goes down for each (name unconfirmed).
H3_REPLACE_STORES(822355C0, tls200_chain_delete, {
    StoreOverlay memory(stores);
    const uint64_t saved[4] = { ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 };
    return DeleteChain(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u32, ctx.r4.u64, 0);
})

// object_vocalizations_delete(r3 object) -> the TLS 252 array after a
// delete, else r3 as it came: for a unit-like object (types 0, 1, 5, 11,
// 12): in both lists of TLS 600 (2012 bytes, first +2000, count u16 +2004)
// each vocalization (92 bytes, next +88) it speaks (+4), or is spoken to
// by (+44) without byte +72, leaves its list, its speaker's record and the
// array; others just forget it (+44, or +56 for kind 3). Saves r23-r31, a
// 160-byte frame (name unconfirmed).
H3_REPLACE_STORES(82524418, object_vocalizations_delete, {
    StoreOverlay memory(stores);
    uint32_t object = ctx.r3.u32, frame = PushFrame(memory, ctx, 23, 160), result = object, tlsBlock = objects::Load32(ctx.r13.u32);
    uint32_t headers = memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + kDataOffset);
    if ((objects::ShiftBit(memory.Load8(headers + ((object << 4) & 0x000FFFF0) + 3)) & 6179) == 0)
        return result;
    uint32_t array = objects::TlsSlot(ctx, 252);
    auto elementOf = [&](uint32_t handle) { return memory.Load32(array + kDataOffset) + (handle & 0xFFFF) * 92; };
    for (uint32_t i = 0; i < 2; i++)
    {
        uint32_t list = objects::TlsSlot(ctx, 600) + i * 2012, steps = 0;
        for (uint32_t handle = memory.Load32(list + 2000), next; handle != kNone; handle = next)
        {
            if (++steps > 0x1000)
                return std::nullopt;
            uint32_t element = elementOf(handle);
            next = memory.Load32(element + 88);
            bool remove = memory.Load32(element + 4) == object;
            if (!remove && memory.Load32(element + 44) == object)
            {
                remove = memory.Load8(element + 72) == 0;
                if (!remove)
                    memory.Store32(element + 44, kNone);
            }
            if (!remove)
            {
                if (memory.Load32(element + 48) == 3 && memory.Load32(element + 56) == object)
                    memory.Store32(element + 56, kNone);
                continue;
            }
            // vocalization_unlink (82523CE8).
            uint32_t link = list + 2000;
            for (uint32_t at = memory.Load32(link), hops = 0; at != kNone && at != handle; at = memory.Load32(link))
            {
                if (++hops > 0x1000)
                    return std::nullopt;
                link = elementOf(at) + 88;
            }
            if (memory.Load32(link) != kNone)
            {
                memory.Store32(link, memory.Load32(element + 88));
                memory.Store16(list + 2004, uint16_t(memory.Load16(list + 2004) - 1));
            }
            uint32_t speaker = memory.Load32(element + 4);
            if (speaker != kNone)
            {
                uint32_t data = ObjectData(memory, ctx, speaker);
                uint32_t block = data + uint32_t(int32_t(int16_t(memory.Load16(data + 1022))));
                if (memory.Load32(block + 20) == handle)
                    memory.Store32(block + 20, kNone);
            }
            if (!cseries::DatumDeleteCall(memory, frame, 0x82524538, next, 252, tlsBlock, array, handle))
                return std::nullopt;
            result = array;
        }
    }
    return result;
})
