// Data-array iterator and delete callers (docs/ROADMAP.md 6.4 simulation;
// addresses 820A7-821F7): iterator records stepped past flagged elements
// (behind the AI globals' enable byte, TLS 112 +1), a command-script
// reference sweep before a delete, a players scan, and reference-counted
// or linked elements deleted from their data arrays, decompiled as
// H3_REPLACE_STORES (replace.h). Each inlines its callee as that callee's
// native computes it: data_iterator_next (sub_82084740) and datum_delete
// (sub_82085528), both H3_REPLACE_STORES natives, through
// cseries::DataIteratorNextCall / DatumDeleteCall (data_array.h), which
// record the callees' frames as the originals write them (in check mode
// the nested natives run their originals). Our own frames (LR, saved
// registers, back chain) and stack stores are recorded. The only float
// is 821075A0's lfs / stfs copies (declines in flush mode). Reads that
// follow a store go through a StoreOverlay. Names are guesses ("name
// unconfirmed").

#include "cseries/data_array.h"
#include "cseries/guest_memset.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <initializer_list>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    using h3::native::cseries::StoreOverlay;

    constexpr uint32_t kAiGlobals = 112;       // TLS 112: byte +1 set while AI runs
    constexpr uint32_t kPlayers = 96;          // TLS 96: players data array (880 bytes)
    constexpr uint32_t kScriptArray = 108;     // TLS 108: data array (1316 bytes)
    constexpr uint32_t kCommandScripts = 148;  // TLS 148: command scripts data array (392 bytes)

    // lis -32130 (0x827E0000) + 13876 / + 13900 = 0x827E3634 / 0x827E364C:
    // words holding two data arrays (40- and 28-byte elements).
    constexpr uint32_t kLinkedArray = 0x827E3634;
    constexpr uint32_t kCountedArray = 0x827E364C;

    // An iterator walk taking more steps than this is stale (declined).
    constexpr uint32_t kMaxSteps = 0x100000;

    // __savegprlr_N at the stack pointer sp: rN .. r31 (64 bits, listed
    // from rN) at -8 x (33 - N) .. -16, LR at -8.
    void SaveGprLr(StoreOverlay& memory, uint32_t sp, uint32_t lr, std::initializer_list<uint64_t> registers)
    {
        uint32_t at = sp - 8 - 8 * uint32_t(registers.size());
        for (uint64_t value : registers)
        {
            cseries::StoreRegister(memory, at, value);
            at += 8;
        }
        memory.Store32(sp - 8, lr);
    }

    // A frame address as the 64-bit register addi r3,r1,N builds (stwu
    // keeps r1's high word).
    uint64_t FrameRegister(const PPCContext& ctx, uint32_t address)
    {
        return (ctx.r1.u64 & 0xFFFFFFFF00000000ull) | address;
    }

    // ai_iterator_next_marked's body (820A8BF0) called with the stack
    // pointer sp, return address lr and the caller's r29 .. r31.
    std::optional<uint32_t> AiIteratorNextMarkedCall(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr, uint64_t r29,
        uint64_t r30, uint64_t r31, uint64_t recordRegister)
    {
        uint32_t record = uint32_t(recordRegister), frame = sp - 112, nested = 0x820A8C28, result = 0;
        SaveGprLr(memory, sp, lr, { r29, r30, r31 });
        memory.Store32(frame, sp);
        if (memory.Load8(objects::TlsSlot(ctx, kAiGlobals) + 1) == 0)
            return 0u;
        for (uint32_t steps = 0; result == 0; steps++)
        {
            if (steps > kMaxSteps)
                return std::nullopt;
            std::optional<uint32_t> element =
                cseries::DataIteratorNextCall(memory, frame, nested, recordRegister + 4, recordRegister, recordRegister + 4);
            if (!element)
                return std::nullopt;
            memory.Store32(record, *element);
            if (*element == 0)
                break;
            if (memory.Load8(record + 16) == 0 || memory.Load8(*element + 9) != 0)
                result = *element;
            nested = 0x820A8C58;
        }
        memory.Store32(record + 20, memory.Load32(record + 8));
        return result;
    }
}

// ai_iterator_next_marked(r3 record) -> the element found or 0:
// __savegprlr_29 and the 112-byte frame recorded. AI off (TLS 112 byte +1
// clear) -> 0. Else data_iterator_next(record +4) (its frame below ours)
// to +0; while one is found and byte +16 is set and its byte +9 is clear,
// the next one; found -> r3 = it; +20 = the iterator's handle (+8) either
// way (name unconfirmed).
H3_REPLACE_STORES(820A8BF0, ai_iterator_next_marked, {
    StoreOverlay memory(stores);
    return AiIteratorNextMarkedCall(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), ctx.r29.u64, ctx.r30.u64, ctx.r31.u64, ctx.r3.u64);
})

// squad_actor_bits_get(r3 squad, r4 bits, r5 count) -> whether the AI
// runs: the count's words zeroed; for every active actor (TLS 92) of the
// squad (s8 +880) its byte +881 below the count sets a bit.
// __savegprlr_28 and the 144-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(820D5C88, squad_actor_bits_get, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, frame = sp - 144, record = frame + 80, bits = ctx.r4.u32;
    SaveGprLr(memory, sp, uint32_t(ctx.lr), { ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 });
    memory.Store32(frame, sp);
    if (!cseries::MemsetZero(memory, bits, uint32_t(int32_t(ctx.r5.u32 + 31) >> 5) << 2))
        return std::nullopt;
    if (memory.Load8(objects::TlsSlot(ctx, kAiGlobals) + 1) == 0)
        return 0;
    memory.Store32(record + 12, 0xFFFFFFFF);
    memory.Store32(record + 8, 0xFFFFFFFF);
    memory.Store8(record + 16, 1);
    memory.Store32(record + 4, objects::TlsSlot(ctx, 92));
    uint32_t lr = 0x820D5CFC;
    for (uint32_t steps = 0; steps < kMaxSteps; steps++)
    {
        std::optional<uint32_t> actor =
            AiIteratorNextMarkedCall(memory, ctx, frame, lr, ctx.r5.u64, 1, ctx.r4.u64, FrameRegister(ctx, record));
        if (!actor)
            return std::nullopt;
        if (*actor == 0)
            return 1;
        int32_t squad = int8_t(memory.Load8(*actor + 880)), index = memory.Load8(*actor + 881);
        if (squad != -1 && squad == ctx.r3.s32 && index < ctx.r5.s32)
        {
            uint32_t word = bits + uint32_t(index >> 5) * 4;
            memory.Store32(word, memory.Load32(word) | (1u << (index & 31)));
        }
        lr = 0x820D5D4C;
    }
    return std::nullopt;
})

// ai_iterator_next(r3 record) -> the element found or 0: LR, r30 / r31
// at -24 / -16 and the 112-byte frame recorded. AI off -> 0. Else +0 =
// data_iterator_next(record +4), +16 = the iterator's handle (+8) (name
// unconfirmed).
H3_REPLACE_STORES(820A9460, ai_iterator_next, {
    uint32_t record = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    if (memory.Load8(objects::TlsSlot(ctx, kAiGlobals) + 1) == 0)
        return 0u;
    std::optional<uint32_t> element = cseries::DataIteratorNextCall(memory, frame, 0x820A949C, 0, ctx.r3.u64, ctx.r3.u64 + 4);
    if (!element)
        return std::nullopt;
    memory.Store32(record, *element);
    memory.Store32(record + 16, memory.Load32(record + 8));
    return *element;
})

// iterator_next_skipping_flag_2(r3 record) -> bool: LR, r30 / r31 at -24
// / -16 and the 112-byte frame recorded. +0 = data_iterator_next(record
// +4), again while the element's +4 word has bit 1 set; r3 = +0 != 0
// (name unconfirmed).
H3_REPLACE_STORES(820A7970, iterator_next_skipping_flag_2, {
    uint32_t record = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    uint64_t r30 = ctx.r3.u64 + 4, r31 = ctx.r3.u64;
    std::optional<uint32_t> element = cseries::DataIteratorNextCall(memory, frame, 0x820A7994, r30, r31, r30);
    if (!element)
        return std::nullopt;
    memory.Store32(record, *element);
    for (uint32_t steps = 0; *element != 0; steps++)
    {
        if (steps > kMaxSteps)
            return std::nullopt;
        if ((memory.Load32(memory.Load32(record) + 4) & 2) == 0)
            break;
        element = cseries::DataIteratorNextCall(memory, frame, 0x820A79BC, r30, r31, r30);
        if (!element)
            return std::nullopt;
        memory.Store32(record, *element);
    }
    return memory.Load32(record) != 0 ? 1u : 0u;
})

// script_datum_delete_clearing_references(r3 handle) -> the TLS 108
// array: __savegprlr_29 and the 128-byte frame recorded. AI on -> an
// iterator over the command scripts (TLS 148) at frame +84 (+92 / +88 =
// NONE, +84 = the array; each element to frame +80): every script whose
// +12 is the handle gets +12 = NONE. Then datum_delete(TLS 108, handle)
// (name unconfirmed).
H3_REPLACE_STORES(820ABB28, script_datum_delete_clearing_references, {
    uint32_t sp = ctx.r1.u32, frame = sp - 128;
    StoreOverlay memory(stores);
    SaveGprLr(memory, sp, uint32_t(ctx.lr), { ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 });
    memory.Store32(frame, sp);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    uint64_t r29 = tls, r30 = ctx.r3.u64, r31 = ctx.r31.u64;
    if (memory.Load8(memory.Load32(tls + kAiGlobals) + 1) != 0)
    {
        r31 = ~0ull;
        uint32_t iterator = frame + 84;
        memory.Store32(frame + 92, 0xFFFFFFFF);
        memory.Store32(frame + 88, 0xFFFFFFFF);
        memory.Store32(frame + 84, memory.Load32(tls + kCommandScripts));
        std::optional<uint32_t> element =
            cseries::DataIteratorNextCall(memory, frame, 0x820ABB70, r30, r31, FrameRegister(ctx, iterator));
        if (!element)
            return std::nullopt;
        memory.Store32(frame + 80, *element);
        for (uint32_t steps = 0; *element != 0; steps++)
        {
            if (steps > kMaxSteps)
                return std::nullopt;
            if (memory.Load32(*element + 12) == ctx.r3.u32)
                memory.Store32(*element + 12, 0xFFFFFFFF);
            element = cseries::DataIteratorNextCall(memory, frame, 0x820ABB94, r30, r31, FrameRegister(ctx, iterator));
            if (!element)
                return std::nullopt;
            memory.Store32(frame + 80, *element);
        }
    }
    uint32_t array = memory.Load32(tls + kScriptArray);
    if (!cseries::DatumDeleteCall(memory, frame, 0x820ABBB0, r29, r30, r31, array, ctx.r3.u32))
        return std::nullopt;
    return array;
})

// players_scan_flags(r3 any out, r4 all out): __savegprlr_28 and the
// 144-byte frame recorded. *r4 = 1, *r3 = 0, then for every player (TLS
// 96; iterator at frame +84, each element to frame +80): +40 not NONE or
// +4 bit 3 set -> *r4 = 0, else *r3 = 1. r3 = 0 (the iterator's last
// result) (name unconfirmed).
H3_REPLACE_STORES(821DEE60, players_scan_flags, {
    uint32_t anyOut = ctx.r3.u32, allOut = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 144;
    StoreOverlay memory(stores);
    SaveGprLr(memory, sp, uint32_t(ctx.lr), { ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 });
    memory.Store32(frame, sp);
    uint32_t iterator = frame + 84;
    memory.Store32(frame + 92, 0xFFFFFFFF);
    memory.Store32(frame + 88, 0xFFFFFFFF);
    memory.Store8(allOut, 1);
    memory.Store8(anyOut, 0);
    memory.Store32(frame + 84, memory.Load32(memory.Load32(ctx.r13.u32) + kPlayers));
    uint64_t r30 = 0, r31 = ctx.r4.u64;
    std::optional<uint32_t> element = cseries::DataIteratorNextCall(memory, frame, 0x821DEEA8, r30, r31, FrameRegister(ctx, iterator));
    if (!element)
        return std::nullopt;
    memory.Store32(frame + 80, *element);
    for (uint32_t steps = 0; *element != 0; steps++)
    {
        if (steps > kMaxSteps)
            return std::nullopt;
        if (memory.Load32(*element + 40) != 0xFFFFFFFF || (memory.Load32(*element + 4) & 8) != 0)
            memory.Store8(allOut, 0);
        else
            memory.Store8(anyOut, 1);
        element = cseries::DataIteratorNextCall(memory, frame, 0x821DEEEC, r30, r31, FrameRegister(ctx, iterator));
        if (!element)
            return std::nullopt;
        memory.Store32(frame + 80, *element);
    }
    return 0u;
})

// linked_datum_delete(r4 handle) -> the array (datum_delete's r3): the
// element (0x827E3634's array, 40 bytes) +36 pointer's +8 = NONE, then
// datum_delete(array re-read, r4) as a tail call (its frame at our r1)
// (name unconfirmed).
H3_REPLACE_STORES(821F6298, linked_datum_delete, {
    uint32_t handle = ctx.r4.u32;
    StoreOverlay memory(stores);
    uint32_t array = memory.Load32(kLinkedArray);
    uint32_t element = (handle & 0xFFFF) * 40 + memory.Load32(array + 68);
    memory.Store32(memory.Load32(element + 36) + 8, 0xFFFFFFFF);
    array = memory.Load32(kLinkedArray);
    if (!cseries::DatumDeleteCall(memory, ctx.r1.u32, uint32_t(ctx.lr), ctx.r29.u64, ctx.r30.u64, ctx.r31.u64, array, handle))
        return std::nullopt;
    return array;
})

// counted_datum_release(r3 handle) -> r3, or the array when deleted:
// NONE -> nothing. Else the element's (0x827E364C's array, 28 bytes) byte
// +2 count (bits 2..7) - 1 (rlwimi); at 0, byte +3 &= ~2; the count
// (re-read) 0 -> datum_delete(array re-read, handle) as a tail call (its
// frame at our r1) (name unconfirmed).
H3_REPLACE_STORES(821F7BB0, counted_datum_release, {
    uint32_t handle = ctx.r3.u32;
    if (handle == 0xFFFFFFFF)
        return handle;
    StoreOverlay memory(stores);
    uint32_t element = (handle & 0xFFFF) * 28 + memory.Load32(memory.Load32(kCountedArray) + 68);
    uint32_t byte = memory.Load8(element + 2);
    uint32_t count = (byte >> 2) - 1;
    byte = (byte & ~0xFCu) | ((count << 2) & 0xFC);
    memory.Store8(element + 2, uint8_t(byte));
    if ((byte & 0xFC) == 0)
        memory.Store8(element + 3, uint8_t(memory.Load8(element + 3) & 0xFD));
    if ((memory.Load8(element + 2) & 0xFC) != 0)
        return handle;
    uint32_t array = memory.Load32(kCountedArray);
    if (!cseries::DatumDeleteCall(memory, ctx.r1.u32, uint32_t(ctx.lr), ctx.r29.u64, ctx.r30.u64, ctx.r31.u64, array, handle))
        return std::nullopt;
    return array;
})

namespace
{
    constexpr uint32_t kPropReferences = 104;  // TLS 104: prop_ref data array (60 bytes)
    constexpr uint32_t kPropTargets = 360;     // TLS 360: data array (256-byte elements)
    constexpr uint32_t kValueLists = 492;      // TLS 492: data array (136 bytes: s16 +2 count, words from +4)
    constexpr uint32_t kEffects = 136;         // TLS 136: effect data array (156 bytes)
    constexpr uint32_t kAttachments = 236;     // TLS 236: data array (+8 next handle)
    constexpr uint32_t kAttachmentCounts = 304;// TLS 304: 12-byte entries, +8 a count
    constexpr uint32_t kTagTable = 0x827CFF0C; // lis -32131 (0x827D0000) - 244: 8-byte entries, address at +4

    // A list or count read from memory past this is stale (declined).
    constexpr int32_t kMaxCount = 0x10000;

    // Element of handle in array when the handle is live (index below the
    // first unallocated one, salt nonzero and matching), else 0 (the
    // checks 82234870 makes inline).
    uint32_t LiveElement(const StoreOverlay& memory, uint32_t array, uint32_t handle)
    {
        if (handle == 0xFFFFFFFF)
            return 0;
        uint32_t index = handle & 0xFFFF;
        if (!(int32_t(index) < int32_t(memory.Load32(array + 56))))
            return 0;
        uint32_t element = memory.Load32(array + 36) * index + memory.Load32(array + 68);
        int32_t salt = int16_t(memory.Load16(element));
        if (salt == 0 || salt != (int32_t(handle) >> 16))
            return 0;
        return element;
    }
}

// prop_reference_release_target(r4 prop reference) -> the TLS 360 array
// (datum_delete's r3): LR, r31 at -16 and the 96-byte frame recorded.
// datum_delete(TLS 360, the reference's (TLS 104, 60 bytes) +20) (its
// frame below ours, r31 = the reference), then +20 = NONE and byte +28
// (s8) outside [1, 2] -> 0 (name unconfirmed).
H3_REPLACE_STORES(82120020, prop_reference_release_target, {
    uint32_t sp = ctx.r1.u32, frame = sp - 96;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    uint32_t array = memory.Load32(tls + kPropTargets);
    uint64_t reference = uint64_t(memory.Load32(memory.Load32(tls + kPropReferences) + 68)) + (ctx.r4.u32 & 0xFFFF) * 60;
    uint32_t element = uint32_t(reference);
    if (!cseries::DatumDeleteCall(memory, frame, 0x8212005C, ctx.r29.u64, ctx.r30.u64, reference, array,
            memory.Load32(element + 20)))
        return std::nullopt;
    int32_t state = int8_t(memory.Load8(element + 28));
    memory.Store32(element + 20, 0xFFFFFFFF);
    if (state < 1 || state > 2)
        memory.Store8(element + 28, 0);
    return array;
})

// value_list_remove_and_release(r3 owner, r4 value) -> the TLS 492 array,
// or r3 as it came when the owner's +16 is NONE: LR, r31 at -16 and the
// 96-byte frame recorded. The list (TLS 492, 136 bytes; s16 +2 count,
// words from +4): the first word equal to r4 (the count re-read each
// step) is replaced by the last one (index count - 1, the count read
// first) and u16 +2 decremented. A list left empty (u16 +2 re-read 0) ->
// datum_delete(TLS 492, +16) (its frame below ours) and +16 = NONE (name
// unconfirmed).
H3_REPLACE_STORES(82247ED0, value_list_remove_and_release, {
    uint32_t owner = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 96;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    uint32_t handle = memory.Load32(owner + 16);
    if (handle == 0xFFFFFFFF)
        return owner;
    uint32_t tls = memory.Load32(ctx.r13.u32);
    uint32_t list = (handle & 0xFFFF) * 136 + memory.Load32(memory.Load32(tls + kValueLists) + 68);
    int32_t count = int16_t(memory.Load16(list + 2));
    if (count > 0)
    {
        for (int32_t i = 1;; i++)
        {
            if (i > kMaxCount)
                return std::nullopt;
            if (memory.Load32(list + 4 * uint32_t(i)) == ctx.r4.u32)
            {
                memory.Store32(list + 4 * uint32_t(i), memory.Load32(list + ((uint32_t(count) << 2) & 0xFFFFFFFC)));
                memory.Store16(list + 2, uint16_t(memory.Load16(list + 2) - 1));
                break;
            }
            if (!(i < int32_t(int16_t(memory.Load16(list + 2)))))
                break;
        }
    }
    handle = memory.Load32(owner + 16);
    uint32_t array = memory.Load32(tls + kValueLists);
    list = (handle & 0xFFFF) * 136 + memory.Load32(array + 68);
    if (memory.Load16(list + 2) != 0)
        return array;
    if (!cseries::DatumDeleteCall(memory, frame, 0x82247F90, ctx.r29.u64, ctx.r30.u64, ctx.r3.u64, array, handle))
        return std::nullopt;
    memory.Store32(owner + 16, 0xFFFFFFFF);
    return array;
})

// effect_release_attachments(r3 effect handle) -> r3 as it came, or the
// TLS 236 array once a list was walked: __savegprlr_24 and the 160-byte
// frame recorded. A live effect (TLS 136: index below the first
// unallocated one, salt matching): for each of its definition's (+8 tag
// datum; tag +32 count, re-read) list heads at +92 + 4i: while the head
// chain's handle is live in TLS 236, datum_delete it (its frame below
// ours; r29 = effect +4 bit 14, r30 the TLS block, r31 the next handle
// +8) and decrement the TLS 304 entry (12 x that bit) +8; then the head =
// NONE (name unconfirmed).
H3_REPLACE_STORES(82234870, effect_release_attachments, {
    uint32_t handle = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 160;
    StoreOverlay memory(stores);
    SaveGprLr(memory, sp, uint32_t(ctx.lr),
        { ctx.r24.u64, ctx.r25.u64, ctx.r26.u64, ctx.r27.u64, ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 });
    memory.Store32(frame, sp);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    uint32_t effect = LiveElement(memory, memory.Load32(tls + kEffects), handle);
    if (effect == 0)
        return handle;
    uint32_t bit = (memory.Load32(effect + 4) >> 14) & 1;
    uint32_t datum = memory.Load32(effect + 8);
    uint32_t definition = memory.Load32(memory.Load32(kTagTable) + ((datum << 3) & 0x7FFF8) + 4);
    if (!(int32_t(memory.Load32(definition + 32)) > 0))
        return handle;
    uint32_t result = handle;
    for (int32_t i = 0; i < int32_t(memory.Load32(definition + 32)); i++)
    {
        if (i >= kMaxCount)
            return std::nullopt;
        uint32_t head = effect + 92 + 4 * uint32_t(i);
        uint32_t attachment = memory.Load32(head);
        for (uint32_t steps = 0; attachment != 0xFFFFFFFF; steps++)
        {
            if (steps > kMaxSteps)
                return std::nullopt;
            uint32_t array = memory.Load32(tls + kAttachments);
            result = array;
            uint32_t element = LiveElement(memory, array, attachment);
            if (element == 0)
                break;
            uint32_t next = memory.Load32(element + 8);
            if (!cseries::DatumDeleteCall(memory, frame, 0x82234964, bit, tls, next, array, attachment))
                return std::nullopt;
            uint32_t counter = memory.Load32(tls + kAttachmentCounts) + bit * 12 + 8;
            memory.Store32(counter, memory.Load32(counter) - 1);
            attachment = next;
        }
        memory.Store32(head, 0xFFFFFFFF);
    }
    return result;
})

// ---------------------------------------------------------------------------
// Batch 35: a data_iterator_next caller.

namespace
{
    namespace ppc = h3::native::cseries::ppc;

    constexpr uint32_t kTransformRecords = 416;  // TLS 416: data array (+4 a source pointer)
    // lis -32254 (0x82020000) + 8700 = 0x820221FC (1.0).
    constexpr uint32_t kRealOne = 0x820221FC;
}

// transform_records_refresh() -> 0: LR and the 112-byte frame recorded;
// an iterator over TLS 416's array at frame +84 (+92 / +88 = NONE first;
// each element to frame +80): an element whose +4 source is set gets +8 =
// 1.0 and +12.. = the source's +176.. four 3-word rows (each row's x, z,
// y stored in that order; lfs / stfs copies) (name unconfirmed).
H3_REPLACE_STORES(821075A0, transform_records_refresh, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    uint32_t iterator = frame + 84;
    memory.Store32(frame + 92, 0xFFFFFFFF);
    memory.Store32(frame + 88, 0xFFFFFFFF);
    memory.Store32(frame + 84, memory.Load32(memory.Load32(ctx.r13.u32) + kTransformRecords));
    uint64_t r30 = ctx.r30.u64, r31 = ctx.r31.u64;
    uint32_t one = objects::FloatRegisterBits(memory.Load32(kRealOne));
    std::optional<uint32_t> element = cseries::DataIteratorNextCall(memory, frame, 0x821075D0, r30, r31, FrameRegister(ctx, iterator));
    if (!element)
        return std::nullopt;
    memory.Store32(frame + 80, *element);
    for (uint32_t steps = 0; *element != 0; steps++)
    {
        if (steps > kMaxSteps)
            return std::nullopt;
        uint32_t source = memory.Load32(*element + 4);
        if (source != 0)
        {
            source += 176;
            memory.Store32(*element + 8, one);
            for (uint32_t row = 0; row < 4; row++)
            {
                uint32_t from = source + 16 * row, to = *element + 12 + 12 * row;
                uint32_t z = memory.Load32(from + 8), y = memory.Load32(from + 4), x = memory.Load32(from + 0);
                memory.Store32(to + 0, objects::FloatRegisterBits(x));
                memory.Store32(to + 8, objects::FloatRegisterBits(z));
                memory.Store32(to + 4, objects::FloatRegisterBits(y));
            }
        }
        element = cseries::DataIteratorNextCall(memory, frame, 0x82107668, r30, r31, FrameRegister(ctx, iterator));
        if (!element)
            return std::nullopt;
        memory.Store32(frame + 80, *element);
    }
    return 0u;
})

// ---------------------------------------------------------------------------
// Batch 35: a caller of data_list_delete_with_references (820E33D0, an
// H3_REPLACE_STORES native, cseries/linked_lists.cpp), inlined with the
// frames its original and its callees write: its __savegprlr_28 and
// 128-byte frame, the sth of each deleted element's +4 low half at its
// frame +80 (read back as two bytes), datum_delete's (DatumDeleteCall)
// and data_list_remove_by_key's (820E3468: LR, r30 / r31, the 112-byte
// frame, and its own datum_delete) below it. The registers those frames
// save are the 64-bit values the originals compute (the head register is
// a 32-bit offset plus a 32-bit table address, carried into bit 32 when
// the offset is negative).

namespace
{
    constexpr uint32_t kTlsReferenceOwner = 36;  // TLS block +36 / +40 / +44: the references owner (array, array, table)
    constexpr uint32_t kTlsReferenceRecords = 232;  // TLS 232: data array (228 bytes; u16 +2 flags, +12 list head)
    constexpr uint32_t kMaxLinks = 1u << 20;

    // data_list_remove_by_key (820E3468) called at sp with return address
    // lr and the caller's r29 / r30 / r31: the list at the head register
    // (64 bits) in array; the first element keyed key is deleted and its
    // successor linked in its place. false: decline.
    bool ListRemoveByKeyCall(StoreOverlay& memory, uint32_t sp, uint32_t lr, uint64_t r29, uint64_t r30, uint64_t r31,
        uint32_t array, uint64_t head, uint32_t key)
    {
        memory.Store32(sp - 8, lr);
        cseries::StoreRegister(memory, sp - 24, r30);
        cseries::StoreRegister(memory, sp - 16, r31);
        uint32_t frame = sp - 112;
        memory.Store32(frame, sp);
        uint64_t at = head;
        if (memory.Load32(uint32_t(at)) == 0xFFFFFFFF)
            return true;
        int64_t size = int32_t(memory.Load32(array + cseries::data_array::kElementBytes));
        uint64_t elements = memory.Load32(array + cseries::data_array::kElements);
        for (uint32_t links = 0;; links++)
        {
            if (links > kMaxLinks)
                return false;
            uint64_t element = uint64_t(int64_t(int32_t(memory.Load32(uint32_t(at)) & 0xFFFF)) * size) + elements;
            if (memory.Load32(uint32_t(element) + 4) == key)
            {
                uint32_t next = memory.Load32(uint32_t(element) + 8);
                uint32_t handle = memory.Load32(uint32_t(at));
                if (!cseries::DatumDeleteCall(memory, frame, 0x820E34D0, r29, next, at, array, handle))
                    return false;
                memory.Store32(uint32_t(at), next);
                return true;
            }
            at = element + 8;
            if (memory.Load32(uint32_t(at)) == 0xFFFFFFFF)
                return true;
        }
    }
}

// reference_record_release_list(r3 handle) -> r3 as it came, or
// data_list_delete_with_references' result: the TLS 232 record (228
// bytes) with u16 +2 bit 1 set -> 820E33D0(TLS block +36, handle, record
// +12): every element of the list at +12 is deleted from the owner's +4
// array (its +4 low half spilled to the frame +80), and the element keyed
// by the handle is removed from the owner's +0 array's list at table
// (+8) entry s16 (that low half); *head = NONE; r3 = the +0 array (the
// owner when the list was empty). Then u16 +2 &= 0xFFF7 (re-read). LR,
// r31 and the 96-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(8210DC58, reference_record_release_list, {
    uint32_t handle = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 96;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    uint32_t record = memory.Load32(memory.Load32(tls + kTlsReferenceRecords) + 68) + (handle & 0xFFFF) * 228;
    if ((memory.Load16(record + 2) & 2) == 0)
        return handle;
    // 820E33D0(owner, key, head) at our frame.
    uint32_t sp1 = frame, frame1 = sp1 - 128, head = record + 12;
    uint64_t owner = uint64_t(tls) + kTlsReferenceOwner, key = ctx.r3.u64;
    SaveGprLr(memory, sp1, 0x8210DCA8, { ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, record });
    memory.Store32(frame1, sp1);
    uint32_t result = uint32_t(owner);
    uint32_t link = memory.Load32(head);
    for (uint32_t links = 0; link != 0xFFFFFFFF; links++)
    {
        if (links > kMaxLinks)
            return std::nullopt;
        uint32_t array = memory.Load32(uint32_t(owner) + 4);
        uint64_t element = uint64_t(int64_t(int32_t(memory.Load32(array + cseries::data_array::kElementBytes))) *
                               int64_t(int32_t(link & 0xFFFF))) + memory.Load32(array + cseries::data_array::kElements);
        uint32_t reference = memory.Load32(uint32_t(element) + 4);
        uint32_t next = memory.Load32(uint32_t(element) + 8);
        memory.Store16(frame1 + 80, uint16_t(reference));
        if (!cseries::DatumDeleteCall(memory, frame1, 0x820E3420, key, next, owner, array, link))
            return std::nullopt;
        uint32_t offset = uint32_t(int32_t(int8_t(memory.Load8(frame1 + 80)))) << 8;
        offset = ((offset + memory.Load8(frame1 + 81)) << 2) & 0xFFFFFFFC;
        uint64_t listHead = uint64_t(offset) + memory.Load32(uint32_t(owner) + 8);
        uint32_t references = memory.Load32(uint32_t(owner) + 0);
        if (!ListRemoveByKeyCall(memory, frame1, 0x820E344C, key, next, owner, references, listHead, uint32_t(key)))
            return std::nullopt;
        result = references;
        link = next;
    }
    memory.Store32(head, 0xFFFFFFFF);
    memory.Store16(record + 2, uint16_t(memory.Load16(record + 2) & 0xFFF7));
    return result;
})
