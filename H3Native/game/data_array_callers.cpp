// Functions that go through the game's lists, and that delete elements from them.
//
// Elements often belong together in chains: each one holds the handle of the next. Some are shared: they count by how many
// they are used, and are only deleted when that is 0. And before something is deleted, all who point to it have to forget
// it.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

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

    constexpr uint32_t kLinkedArray = 0x827E3634;  // an array of things that are linked, 40 bytes each
    constexpr uint32_t kCountedArray = 0x827E364C;  // an array of what is counted, 28 bytes each

    // More steps than this can't be right: then the original function handles it
    constexpr uint32_t kMaxSteps = 0x100000;

    // What a function leaves on the stack: the registers in the list, and the return address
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

    // The address of something on the console's stack, the way a console register holds it: registers have 64 bits,
    // and the upper half stays what it is in the stack register
    uint64_t FrameRegister(const PPCContext& ctx, uint32_t address)
    {
        return (ctx.r1.u64 & 0xFFFFFFFF00000000ull) | address;
    }

    // On to the next one that is marked. The original calls a function for this (ai_iterator_next_marked), which
    // leaves some registers on the stack; so do we
    std::optional<uint32_t> AiIteratorNextMarkedCall(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr, uint64_t r29,
        uint64_t r30, uint64_t r31, uint64_t recordRegister)
    {
        uint32_t record = uint32_t(recordRegister), frame = sp - 112, nested = 0x820A8C28, result = 0;
        // The original leaves its registers on the stack; so do we
        SaveGprLr(memory, sp, lr, { r29, r30, r31 });
        memory.Store32(frame, sp);
        // The AI is turned off
        if (memory.Load8(objects::TlsSlot(ctx, kAiGlobals) + 1) == 0)
            return 0u;
        // Go on until one fits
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
            // Only active ones, if that is wanted
            if (memory.Load8(record + 16) == 0 || memory.Load8(*element + 9) != 0)
                result = *element;
            nested = 0x820A8C58;
        }
        memory.Store32(record + 20, memory.Load32(record + 8));
        return result;
    }
}

// Goes on to the next actor, or to the next one that is active.
//   In:  r3 cursor {+0 actor, +4 iterator, +16 1 for active ones only, +20 handle}
//   Out: r3 = actor's address, 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(820A8BF0, ai_iterator_next_marked, {
    StoreOverlay memory(stores);
    return AiIteratorNextMarkedCall(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), ctx.r29.u64, ctx.r30.u64, ctx.r31.u64, ctx.r3.u64);
})

// Notes which members of a flock or a group are there: one bit each.
//   In:  r3 which group; r4 where to put the bits; r5 how many there can be
//   Out: r3 = 1, or 0 when the AI is off
// (name unconfirmed)
H3_REPLACE_STORES(820D5C88, squad_actor_bits_get, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, frame = sp - 144, record = frame + 80, bits = ctx.r4.u32;
    SaveGprLr(memory, sp, uint32_t(ctx.lr), { ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 });
    memory.Store32(frame, sp);
    // 32 bits in each word, rounded up
    if (!cseries::MemsetZero(memory, bits, uint32_t(int32_t(ctx.r5.u32 + 31) >> 5) << 2))
        return std::nullopt;
    if (memory.Load8(objects::TlsSlot(ctx, kAiGlobals) + 1) == 0)
        return 0;
    // Set up a cursor over all active actors on the stack
    memory.Store32(record + 12, 0xFFFFFFFF);
    memory.Store32(record + 8, 0xFFFFFFFF);
    memory.Store8(record + 16, 1);
    memory.Store32(record + 4, objects::TlsSlot(ctx, 92));
    // Go from actor to actor. The return address is stored on the stack too, because the original does it and later
    // code can see it
    uint32_t lr = 0x820D5CFC;
    for (uint32_t steps = 0; steps < kMaxSteps; steps++)
    {
        std::optional<uint32_t> actor =
            AiIteratorNextMarkedCall(memory, ctx, frame, lr, ctx.r5.u64, 1, ctx.r4.u64, FrameRegister(ctx, record));
        if (!actor)
            return std::nullopt;
        if (*actor == 0)
            return 1;
        // Count only the actors of the squad we were asked about, and only the members below the limit
        int32_t squad = int8_t(memory.Load8(*actor + 880)), index = memory.Load8(*actor + 881);
        if (squad != -1 && squad == ctx.r3.s32 && index < ctx.r5.s32)
        {
            // >> 5 picks the word (32 bits in each), & 31 the bit
            uint32_t word = bits + uint32_t(index >> 5) * 4;
            memory.Store32(word, memory.Load32(word) | (1u << (index & 31)));
        }
        lr = 0x820D5D4C;
    }
    return std::nullopt;
})

// Goes on to the next element of a list of the AI.
//   In:  r3 cursor {+0 element, +4 iterator, +16 handle}
//   Out: r3 = element's address, 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(820A9460, ai_iterator_next, {
    uint32_t record = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 112;
    // The overlay lets us read back what we have just stored. The next lines are what the original leaves on the
    // stack
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    // Without any AI in this level there is nothing to go through
    if (memory.Load8(objects::TlsSlot(ctx, kAiGlobals) + 1) == 0)
        return 0u;
    // The iterator finds the next element that is in use. No value: let the original function handle it
    std::optional<uint32_t> element = cseries::DataIteratorNextCall(memory, frame, 0x820A949C, 0, ctx.r3.u64, ctx.r3.u64 + 4);
    if (!element)
        return std::nullopt;
    // Note its address and its handle for the caller
    memory.Store32(record, *element);
    memory.Store32(record + 16, memory.Load32(record + 8));
    return *element;
})

// Goes on to the next player who is still in the game.
//   In:  r3 cursor {+0 player, +4 iterator}
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(820A7970, iterator_next_skipping_flag_2, {
    uint32_t record = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    // Ask for the next element, until there is none left
    uint64_t r30 = ctx.r3.u64 + 4, r31 = ctx.r3.u64;
    std::optional<uint32_t> element = cseries::DataIteratorNextCall(memory, frame, 0x820A7994, r30, r31, r30);
    if (!element)
        return std::nullopt;
    memory.Store32(record, *element);
    // Skip every element that has the flag
    for (uint32_t steps = 0; *element != 0; steps++)
    {
        if (steps > kMaxSteps)
            return std::nullopt;
        // Flag 2: has left the game
        if ((memory.Load32(memory.Load32(record) + 4) & 2) == 0)
            break;
        element = cseries::DataIteratorNextCall(memory, frame, 0x820A79BC, r30, r31, r30);
        if (!element)
            return std::nullopt;
        memory.Store32(record, *element);
    }
    return memory.Load32(record) != 0 ? 1u : 0u;
})

// Deletes a thread of a script. Command scripts that run in it have to forget it first.
//   In:  r3 thread
//   Out: r3 is what the original leaves there
// (name unconfirmed)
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
        // Set up a cursor over all command scripts on the stack
        uint32_t iterator = frame + 84;
        memory.Store32(frame + 92, 0xFFFFFFFF);
        memory.Store32(frame + 88, 0xFFFFFFFF);
        memory.Store32(frame + 84, memory.Load32(tls + kCommandScripts));
        std::optional<uint32_t> element =
            cseries::DataIteratorNextCall(memory, frame, 0x820ABB70, r30, r31, FrameRegister(ctx, iterator));
        if (!element)
            return std::nullopt;
        // The original keeps the present one on the stack; so do we
        memory.Store32(frame + 80, *element);
        // Go through all of them
        for (uint32_t steps = 0; *element != 0; steps++)
        {
            // This many can't be right: let the original function handle it
            if (steps > kMaxSteps)
                return std::nullopt;
            // This one belongs to what is deleted: let it go
            if (memory.Load32(*element + 12) == ctx.r3.u32)
                memory.Store32(*element + 12, 0xFFFFFFFF);
            element = cseries::DataIteratorNextCall(memory, frame, 0x820ABB94, r30, r31, FrameRegister(ctx, iterator));
            if (!element)
                return std::nullopt;
            memory.Store32(frame + 80, *element);
        }
    }
    // Now delete the thing itself
    uint32_t array = memory.Load32(tls + kScriptArray);
    if (!cseries::DatumDeleteCall(memory, frame, 0x820ABBB0, r29, r30, r31, array, ctx.r3.u32))
        return std::nullopt;
    return array;
})

// Notes whether players are still waiting to come into the game.
//   In:  r3 where to put "somebody is out"; r4 where to put "nobody is in"
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_STORES(821DEE60, players_scan_flags, {
    uint32_t anyOut = ctx.r3.u32, allOut = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 144;
    StoreOverlay memory(stores);
    SaveGprLr(memory, sp, uint32_t(ctx.lr), { ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 });
    memory.Store32(frame, sp);
    uint32_t iterator = frame + 84;
    // Set up a cursor over all players on the stack
    memory.Store32(frame + 92, 0xFFFFFFFF);
    memory.Store32(frame + 88, 0xFFFFFFFF);
    // "All" is true until one says no, and "any" is false until one says yes
    memory.Store8(allOut, 1);
    memory.Store8(anyOut, 0);
    memory.Store32(frame + 84, memory.Load32(memory.Load32(ctx.r13.u32) + kPlayers));
    uint64_t r30 = 0, r31 = ctx.r4.u64;
    std::optional<uint32_t> element = cseries::DataIteratorNextCall(memory, frame, 0x821DEEA8, r30, r31, FrameRegister(ctx, iterator));
    if (!element)
        return std::nullopt;
    memory.Store32(frame + 80, *element);
    // Go over all players
    for (uint32_t steps = 0; *element != 0; steps++)
    {
        if (steps > kMaxSteps)
            return std::nullopt;
        // This one has a body, or is about to get one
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

// Deletes a record about a sound's place in the world; the sound forgets it first.
//   In:  r4 record
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(821F6298, linked_datum_delete, {
    uint32_t handle = ctx.r4.u32;
    StoreOverlay memory(stores);
    uint32_t array = memory.Load32(kLinkedArray);
    // Where the record is: 40 bytes for each
    uint32_t element = (handle & 0xFFFF) * 40 + memory.Load32(array + 68);
    // At +36 it says to which sound it belongs. That one now has none
    memory.Store32(memory.Load32(element + 36) + 8, 0xFFFFFFFF);
    array = memory.Load32(kLinkedArray);
    // Then the record is free again
    if (!cseries::DatumDeleteCall(memory, ctx.r1.u32, uint32_t(ctx.lr), ctx.r29.u64, ctx.r30.u64, ctx.r31.u64, array, handle))
        return std::nullopt;
    return array;
})

// Lets go of a sound that several can share: it is deleted when nobody needs it any more.
//   In:  r3 sound's record, or NONE
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(821F7BB0, counted_datum_release, {
    uint32_t handle = ctx.r3.u32;
    if (handle == 0xFFFFFFFF)
        return handle;
    StoreOverlay memory(stores);
    uint32_t element = (handle & 0xFFFF) * 28 + memory.Load32(memory.Load32(kCountedArray) + 68);
    // The upper six bits count how many need it
    uint32_t byte = memory.Load8(element + 2);
    uint32_t count = (byte >> 2) - 1;
    byte = (byte & ~0xFCu) | ((count << 2) & 0xFC);
    memory.Store8(element + 2, uint8_t(byte));
    // Nobody needs it now: take its flag away
    if ((byte & 0xFC) == 0)
        memory.Store8(element + 3, uint8_t(memory.Load8(element + 3) & 0xFD));
    if ((memory.Load8(element + 2) & 0xFC) != 0)
        return handle;
    uint32_t array = memory.Load32(kCountedArray);
    // Then delete it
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
    constexpr uint32_t kTagTable = 0x827CFF0C;  // the tag table: 8 bytes for each definition, +4 where it is

    // More than this can't be right: then the original function handles it
    constexpr int32_t kMaxCount = 0x10000;

    // The element that a handle names, if it still exists, or else 0. The upper half of the handle has to be the
    // element's salt
    uint32_t LiveElement(const StoreOverlay& memory, uint32_t array, uint32_t handle)
    {
        if (handle == 0xFFFFFFFF)
            return 0;
        uint32_t index = handle & 0xFFFF;
        if (!(int32_t(index) < int32_t(memory.Load32(array + 56))))
            return 0;
        uint32_t element = memory.Load32(array + 36) * index + memory.Load32(array + 68);
        // The upper half of a handle has to be the element's salt, or it is an old handle
        int32_t salt = int16_t(memory.Load16(element));
        if (salt == 0 || salt != (int32_t(handle) >> 16))
            return 0;
        return element;
    }
}

// Lets an actor stop following somebody closely ("tracking").
//   In:  r4 prop reference (what the actor knows about somebody)
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(82120020, prop_reference_release_target, {
    uint32_t sp = ctx.r1.u32, frame = sp - 96;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    uint32_t array = memory.Load32(tls + kPropTargets);
    // Find the prop reference, and delete the note about its target
    uint64_t reference = uint64_t(memory.Load32(memory.Load32(tls + kPropReferences) + 68)) + (ctx.r4.u32 & 0xFFFF) * 60;
    uint32_t element = uint32_t(reference);
    if (!cseries::DatumDeleteCall(memory, frame, 0x8212005C, ctx.r29.u64, ctx.r30.u64, reference, array,
            memory.Load32(element + 20)))
        return std::nullopt;
    // It doesn't see them any more, unless it still really does
    int32_t state = int8_t(memory.Load8(element + 28));
    memory.Store32(element + 20, 0xFFFFFFFF);
    if (state < 1 || state > 2)
        memory.Store8(element + 28, 0);
    return array;
})

// Takes a number out of a list that belongs to something. An empty list is deleted.
//   In:  r3 owner {+16 its list}; r4 number
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(82247ED0, value_list_remove_and_release, {
    uint32_t owner = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 96;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    // Which list belongs to this owner? No list: there is nothing to do
    uint32_t handle = memory.Load32(owner + 16);
    if (handle == 0xFFFFFFFF)
        return owner;
    uint32_t tls = memory.Load32(ctx.r13.u32);
    uint32_t list = (handle & 0xFFFF) * 136 + memory.Load32(memory.Load32(tls + kValueLists) + 68);
    int32_t count = int16_t(memory.Load16(list + 2));
    // Look for the owner's value in the list
    if (count > 0)
    {
        for (int32_t i = 1;; i++)
        {
            if (i > kMaxCount)
                return std::nullopt;
            // Found: the last one takes its place, so there is no gap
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
    // Not empty yet
    if (memory.Load16(list + 2) != 0)
        return array;
    if (!cseries::DatumDeleteCall(memory, frame, 0x82247F90, ctx.r29.u64, ctx.r30.u64, ctx.r3.u64, array, handle))
        return std::nullopt;
    memory.Store32(owner + 16, 0xFFFFFFFF);
    return array;
})

// Deletes all places in the world where an effect happens.
//   In:  r3 effect
//   Out: r3 is what the original leaves there
// (name unconfirmed)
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
    // Of which kind is it? They are counted apart
    uint32_t bit = (memory.Load32(effect + 4) >> 14) & 1;
    uint32_t datum = memory.Load32(effect + 8);
    uint32_t definition = memory.Load32(memory.Load32(kTagTable) + ((datum << 3) & 0x7FFF8) + 4);
    if (!(int32_t(memory.Load32(definition + 32)) > 0))
        return handle;
    uint32_t result = handle;
    // Each place of the definition has a chain of places in the world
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
            // Is the attachment still there? A stale handle ends the chain
            uint32_t element = LiveElement(memory, array, attachment);
            if (element == 0)
                break;
            // Remember what comes next before this one is deleted
            uint32_t next = memory.Load32(element + 8);
            if (!cseries::DatumDeleteCall(memory, frame, 0x82234964, bit, tls, next, array, attachment))
                return std::nullopt;
            // One less
            uint32_t counter = memory.Load32(tls + kAttachmentCounts) + bit * 12 + 8;
            memory.Store32(counter, memory.Load32(counter) - 1);
            attachment = next;
        }
        memory.Store32(head, 0xFFFFFFFF);
    }
    return result;
})

// ---------------------------------------------------------------------------

namespace
{
    namespace ppc = h3::native::cseries::ppc;

    constexpr uint32_t kTransformRecords = 416;  // TLS 416: data array (+4 a source pointer)
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
}

// Copies where the bodies are that the physics library moves, for those who need it: position and turning.
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_STORES(821075A0, transform_records_refresh, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    uint32_t iterator = frame + 84;
    // Set up a cursor over all records on the stack
    memory.Store32(frame + 92, 0xFFFFFFFF);
    memory.Store32(frame + 88, 0xFFFFFFFF);
    memory.Store32(frame + 84, memory.Load32(memory.Load32(ctx.r13.u32) + kTransformRecords));
    uint64_t r30 = ctx.r30.u64, r31 = ctx.r31.u64;
    uint32_t one = objects::FloatRegisterBits(memory.Load32(kRealOne));
    // Go over the records, one after another
    std::optional<uint32_t> element = cseries::DataIteratorNextCall(memory, frame, 0x821075D0, r30, r31, FrameRegister(ctx, iterator));
    if (!element)
        return std::nullopt;
    memory.Store32(frame + 80, *element);
    for (uint32_t steps = 0; *element != 0; steps++)
    {
        if (steps > kMaxSteps)
            return std::nullopt;
        // Only a record with something to follow is changed
        uint32_t source = memory.Load32(*element + 4);
        if (source != 0)
        {
            source += 176;
            memory.Store32(*element + 8, one);
            // The library keeps four numbers in each row, we only need three
            for (uint32_t row = 0; row < 4; row++)
            {
                uint32_t from = source + 16 * row, to = *element + 12 + 12 * row;
                uint32_t z = memory.Load32(from + 8), y = memory.Load32(from + 4), x = memory.Load32(from + 0);
                memory.Store32(to + 0, objects::FloatRegisterBits(x));
                memory.Store32(to + 8, objects::FloatRegisterBits(z));
                memory.Store32(to + 4, objects::FloatRegisterBits(y));
            }
        }
        // On to the next one
        element = cseries::DataIteratorNextCall(memory, frame, 0x82107668, r30, r31, FrameRegister(ctx, iterator));
        if (!element)
            return std::nullopt;
        memory.Store32(frame + 80, *element);
    }
    return 0u;
})

namespace
{
    constexpr uint32_t kTlsReferenceOwner = 36;  // TLS block +36 / +40 / +44: the references owner (array, array, table)
    constexpr uint32_t kTlsReferenceRecords = 232;  // TLS 232: data array (228 bytes; u16 +2 flags, +12 list head)
    constexpr uint32_t kMaxLinks = 1u << 20;

    // Deletes the first element of a list with this key; the one before then points to the one after. The
    // original calls a function for this (data_list_remove_by_key), which leaves some registers on the stack;
    // so do we. False: let the original function handle it
    bool ListRemoveByKeyCall(StoreOverlay& memory, uint32_t sp, uint32_t lr, uint64_t r29, uint64_t r30, uint64_t r31,
        uint32_t array, uint64_t head, uint32_t key)
    {
        // What the original function leaves on the stack
        memory.Store32(sp - 8, lr);
        cseries::StoreRegister(memory, sp - 24, r30);
        cseries::StoreRegister(memory, sp - 16, r31);
        uint32_t frame = sp - 112;
        memory.Store32(frame, sp);
        uint64_t at = head;
        if (memory.Load32(uint32_t(at)) == 0xFFFFFFFF)
            return true;
        int64_t size = int32_t(memory.Load32(array + cseries::data_array::kElementBytes));
        // Go along the chain until the wanted one comes
        uint64_t elements = memory.Load32(array + cseries::data_array::kElements);
        for (uint32_t links = 0;; links++)
        {
            if (links > kMaxLinks)
                return false;
            uint64_t element = uint64_t(int64_t(int32_t(memory.Load32(uint32_t(at)) & 0xFFFF)) * size) + elements;
            if (memory.Load32(uint32_t(element) + 4) == key)
            {
                // Who pointed to it points to the next one now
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

// Takes a light out of all areas of the level it shines into.
//   In:  r3 light
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(8210DC58, reference_record_release_list, {
    uint32_t handle = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 96;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    uint32_t record = memory.Load32(memory.Load32(tls + kTlsReferenceRecords) + 68) + (handle & 0xFFFF) * 228;
    // It isn't in any
    if ((memory.Load16(record + 2) & 2) == 0)
        return handle;
    // Take it off the list that begins at "head"
    uint32_t sp1 = frame, frame1 = sp1 - 128, head = record + 12;
    uint64_t owner = uint64_t(tls) + kTlsReferenceOwner, key = ctx.r3.u64;
    SaveGprLr(memory, sp1, 0x8210DCA8, { ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, record });
    memory.Store32(frame1, sp1);
    uint32_t result = uint32_t(owner);
    // Go along the chain; each link belongs to one area
    uint32_t link = memory.Load32(head);
    for (uint32_t links = 0; link != 0xFFFFFFFF; links++)
    {
        if (links > kMaxLinks)
            return std::nullopt;
        uint32_t array = memory.Load32(uint32_t(owner) + 4);
        uint64_t element = uint64_t(int64_t(int32_t(memory.Load32(array + cseries::data_array::kElementBytes))) *
                               int64_t(int32_t(link & 0xFFFF))) + memory.Load32(array + cseries::data_array::kElements);
        // Two lists belong together: "in which areas is this light" and "which lights are in this area". Delete the
        // entry of the first...
        uint32_t reference = memory.Load32(uint32_t(element) + 4);
        uint32_t next = memory.Load32(uint32_t(element) + 8);
        memory.Store16(frame1 + 80, uint16_t(reference));
        if (!cseries::DatumDeleteCall(memory, frame1, 0x820E3420, key, next, owner, array, link))
            return std::nullopt;
        // ... then find the area's list, and delete the entry of the second
        uint32_t offset = uint32_t(int32_t(int8_t(memory.Load8(frame1 + 80)))) << 8;
        offset = ((offset + memory.Load8(frame1 + 81)) << 2) & 0xFFFFFFFC;
        uint64_t listHead = uint64_t(offset) + memory.Load32(uint32_t(owner) + 8);
        uint32_t references = memory.Load32(uint32_t(owner) + 0);
        if (!ListRemoveByKeyCall(memory, frame1, 0x820E344C, key, next, owner, references, listHead, uint32_t(key)))
            return std::nullopt;
        result = references;
        link = next;
    }
    // The object is in no area any more
    memory.Store32(head, 0xFFFFFFFF);
    memory.Store16(record + 2, uint16_t(memory.Load16(record + 2) & 0xFFF7));
    return result;
})
