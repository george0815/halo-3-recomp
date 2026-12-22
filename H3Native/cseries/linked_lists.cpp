// Linked lists whose elements live in a data array (docs/ROADMAP.md 6.2).
//
// A list is kept as the handle of its first element. Each element has a key at +4 and the handle of the next one at
// +8; NONE ends the list. The lists seen so far record which clusters (small areas of the level) an object is in. The
// functions read back what they just wrote, so they work through a StoreOverlay, which remembers the writes.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace da = h3::native::cseries::data_array;
    using h3::native::GuestStores;
    using h3::native::Run;
    using h3::native::cseries::StoreOverlay;

    constexpr uint32_t kNone = 0xFFFFFFFFu;
    constexpr uint32_t kElementKey = 4;
    constexpr uint32_t kElementNext = 8;

    // Longest list the replacements walk; past it the original runs.
    constexpr uint32_t kMaxLinks = 1u << 20;

    // Watches what a datum_delete on array may store in its header (next index, first unallocated, count).
    void WatchHeader(GuestStores& stores, uint32_t array)
    {
        if (array >= 0x10000)
            stores.Watch(array + da::kNextIndex, 12);
    }

    // Goes along a list and deletes the first element with this key; the one before then points to the one after.
    // (The code of data_list_remove_by_key.) False: let the original function handle it
    bool ListRemoveByKey(StoreOverlay& memory, uint32_t array, uint32_t head, uint32_t key)
    {
        // `at` is the address of the handle that leads to the element we look at. It starts at the list's first handle,
        // and later is the "next" field of the element before
        uint32_t at = head;
        // An empty list: nothing to remove
        if (memory.Load32(at) == kNone)
            return true;
        // Where the data array keeps its elements, and how big each one is
        uint32_t size = memory.Load32(array + da::kElementBytes);
        uint32_t elements = memory.Load32(array + da::kElements);
        for (uint32_t links = 0;; links++)
        {
            // A list this long must go around in a circle: let the original function handle it
            if (links > kMaxLinks)
                return false;
            // The low 16 bits of a handle are the element's place, so this is its address
            uint32_t element = (memory.Load32(at) & 0xFFFF) * size + elements;
            // This is the one. Remember what comes after it, delete it, then point the one before past it
            if (memory.Load32(element + kElementKey) == key)
            {
                uint32_t next = memory.Load32(element + kElementNext);
                if (!h3::native::cseries::DatumDelete(memory, array, memory.Load32(at)))
                    return false;
                memory.Store32(at, next);
                return true;
            }
            // Not this one: go on to its "next" field
            at = element + kElementNext;
            if (memory.Load32(at) == kNone)
                return true;
        }
    }
}

// Takes one element out of a linked list and deletes it.
//   In:  r3 data array the elements are in; r4 address of the list's first handle; r5 the key to look for (+4)
//   Out: the first element with that key is gone, and the one before it now points to the one after; nothing
//        changes when there is none; r3 unchanged
// (name unconfirmed)
H3_REPLACE_STORES(820E3468, data_list_remove_by_key, {
    uint32_t array = ctx.r3.u32, head = ctx.r4.u32, key = ctx.r5.u32;
    // Only for the replay check: also compare the array's counters with what the original leaves there
    if (run == Run::Check)
        WatchHeader(stores, array);
    // The overlay lets us read back what we have just stored
    StoreOverlay memory(stores);
    // All the work is in ListRemoveByKey above; it says no when the original should do it
    if (!ListRemoveByKey(memory, array, head, key))
        return std::nullopt;
    return array;
})

// Deletes a whole linked list, and everything that pointed back to its owner.
// Each element names, in its key (+4), another list that has an entry for the owner; that entry goes too.
//   In:  r3 owner {+0 data array of the other lists, +4 data array of this list, +8 table of the other lists'
//        first handles}; r4 the key of the owner's entries; r5 address of this list's first handle
//   Out: the list is empty (NONE); r3 = the data array at +0, or unchanged when the list was empty already
// (name unconfirmed)
H3_REPLACE_STORES(820E33D0, data_list_delete_with_references, {
    uint32_t owner = ctx.r3.u32, key = ctx.r4.u32, head = ctx.r5.u32;
    // The overlay lets us read back what we have just stored
    StoreOverlay memory(stores);
    uint32_t result = owner;
    // The first element of the list
    uint32_t handle = memory.Load32(head);
    if (run == Run::Check && head >= 0x10000)
        stores.Watch(head, 4);
    // Go through the whole list
    for (uint32_t links = 0; handle != kNone; links++)
    {
        if (links > kMaxLinks)
            return std::nullopt;
        uint32_t array = memory.Load32(owner + 4);
        if (run == Run::Check && links == 0)
            WatchHeader(stores, array);
        // The element's address: the low 16 bits of its handle are its place in the array
        uint32_t element = memory.Load32(array + da::kElementBytes) * (handle & 0xFFFF) + memory.Load32(array + da::kElements);
        // Read everything we need from the element first, because deleting it clears it
        uint32_t reference = memory.Load32(element + kElementKey);
        uint32_t next = memory.Load32(element + kElementNext);
        if (!h3::native::cseries::DatumDelete(memory, array, handle))
            return std::nullopt;
        // sth of the +4 word, then its two bytes reread: the low half as an s16.
        int32_t slot = int32_t(int8_t(reference >> 8)) * 256 + int32_t(reference & 0xFF);
        // Now find the other list this element named, and take our entry (`key`) out of it
        uint32_t references = memory.Load32(owner + 0);
        if (run == Run::Check && links == 0)
            WatchHeader(stores, references);
        if (!ListRemoveByKey(memory, references, uint32_t(slot) * 4 + memory.Load32(owner + 8), key))
            return std::nullopt;
        // The original happens to leave this in r3. Then on to the next element
        result = references;
        handle = next;
    }
    // Everything is gone: mark the list as empty
    memory.Store32(head, kNone);
    return result;
})
