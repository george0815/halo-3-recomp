// Linked lists threaded through data array elements (docs/ROADMAP.md 6.2,
// data structures: linked lists), decompiled as H3_REPLACE_STORES
// (replace.h). A list is a head word holding the first element's handle;
// each element holds a key at +4 and the next element's handle at +8 (-1
// ends the list). Deleting goes through datum_delete (cseries/data_array.h
// DatumDelete), recorded through a StoreOverlay because a later step reads
// what an earlier one stored (array headers, salts, the links). The users
// seen so far are the cluster partition reference lists (820E3AF0 builds
// them next to structure_bsps_collect_marked_clusters); the names are
// guesses ("name unconfirmed").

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

    // Watches what a datum_delete on array may store in its header (next
    // index, first unallocated, count).
    void WatchHeader(GuestStores& stores, uint32_t array)
    {
        if (array >= 0x10000)
            stores.Watch(array + da::kNextIndex, 12);
    }

    // data_list_remove_by_key (sub_820E3468) through memory: walks the list
    // whose head word is at head, and deletes the first element whose key
    // is key from array, linking its successor in its place. Returns false
    // when the walk or the delete has to decline.
    bool ListRemoveByKey(StoreOverlay& memory, uint32_t array, uint32_t head, uint32_t key)
    {
        uint32_t at = head;
        if (memory.Load32(at) == kNone)
            return true;
        uint32_t size = memory.Load32(array + da::kElementBytes);
        uint32_t elements = memory.Load32(array + da::kElements);
        for (uint32_t links = 0;; links++)
        {
            if (links > kMaxLinks)
                return false;
            uint32_t element = (memory.Load32(at) & 0xFFFF) * size + elements;
            if (memory.Load32(element + kElementKey) == key)
            {
                uint32_t next = memory.Load32(element + kElementNext);
                if (!h3::native::cseries::DatumDelete(memory, array, memory.Load32(at)))
                    return false;
                memory.Store32(at, next);
                return true;
            }
            at = element + kElementNext;
            if (memory.Load32(at) == kNone)
                return true;
        }
    }
}

// data_list_remove_by_key(r3 array, r4 head, r5 key) -> r3: unlinks and
// deletes (datum_delete) the first element of the list at *r4 whose +4
// word is r5; the list is unchanged when there's none (name unconfirmed).
H3_REPLACE_STORES(820E3468, data_list_remove_by_key, {
    uint32_t array = ctx.r3.u32, head = ctx.r4.u32, key = ctx.r5.u32;
    if (run == Run::Check)
        WatchHeader(stores, array);
    StoreOverlay memory(stores);
    if (!ListRemoveByKey(memory, array, head, key))
        return std::nullopt;
    return array;
})

// data_list_delete_with_references(r3 owner, r4 key, r5 head) -> owner +0
// (r3 when the list is empty): deletes every element of the list at *r5
// from the owner's +4 array; for each, also removes the element keyed r4
// from the list in the owner's +0 array whose head is the owner's +8
// table entry indexed by the deleted element's +4 word (as an s16); then
// *r5 = -1 (name unconfirmed).
H3_REPLACE_STORES(820E33D0, data_list_delete_with_references, {
    uint32_t owner = ctx.r3.u32, key = ctx.r4.u32, head = ctx.r5.u32;
    StoreOverlay memory(stores);
    uint32_t result = owner;
    uint32_t handle = memory.Load32(head);
    if (run == Run::Check && head >= 0x10000)
        stores.Watch(head, 4);
    for (uint32_t links = 0; handle != kNone; links++)
    {
        if (links > kMaxLinks)
            return std::nullopt;
        uint32_t array = memory.Load32(owner + 4);
        if (run == Run::Check && links == 0)
            WatchHeader(stores, array);
        uint32_t element = memory.Load32(array + da::kElementBytes) * (handle & 0xFFFF) + memory.Load32(array + da::kElements);
        uint32_t reference = memory.Load32(element + kElementKey);
        uint32_t next = memory.Load32(element + kElementNext);
        if (!h3::native::cseries::DatumDelete(memory, array, handle))
            return std::nullopt;
        // sth of the +4 word, then its two bytes reread: the low half as an s16.
        int32_t slot = int32_t(int8_t(reference >> 8)) * 256 + int32_t(reference & 0xFF);
        uint32_t references = memory.Load32(owner + 0);
        if (run == Run::Check && links == 0)
            WatchHeader(stores, references);
        if (!ListRemoveByKey(memory, references, uint32_t(slot) * 4 + memory.Load32(owner + 8), key))
            return std::nullopt;
        result = references;
        handle = next;
    }
    memory.Store32(head, kNone);
    return result;
})
