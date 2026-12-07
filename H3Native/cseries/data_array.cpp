// Data array lookups, iterators and allocation (docs/ROADMAP.md 6.2,
// cseries), decompiled as H3_REPLACE_INT / H3_REPLACE_STORES (replace.h).
// Headers and elements are read and written in guest memory the way the
// originals do (cseries/data_array.h for the layout). Names follow
// ElDorito's Blam data array (DataArrayBase::Get, DataArray_GetNextIndex,
// DataIteratorBase::Next, DataArrayBase::Delete) where the code matches
// it; the others are guesses ("name unconfirmed").

#include "cseries/data_array.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace da = h3::native::cseries::data_array;
    using h3::native::GuestStores;
    using h3::native::Run;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;

    // Iterator (caller's stack, 12 bytes): +0 array, +4 the current
    // element's handle, +8 its index.
    constexpr uint32_t kIteratorArray = 0;
    constexpr uint32_t kIteratorHandle = 4;
    constexpr uint32_t kIteratorIndex = 8;

    // The largest element the allocation replacements record (bytes): the
    // game's biggest arrays are a few KB per element.
    constexpr uint32_t kMaxElementBytes = 0x10000;

    // The iterator's stores when nothing is left: handle NONE, index = the
    // array's maximum count.
    void IteratorEnd(GuestStores& stores, uint32_t iterator, uint32_t array)
    {
        stores.Store32(iterator + kIteratorHandle, h3::native::cseries::kNoneHandle);
        stores.Store32(iterator + kIteratorIndex, Load32(array + da::kMaximumCount));
    }

    // The iterator's stores for element index (index first, then the handle
    // from the element's salt, as the originals store them); returns the
    // element.
    uint32_t IteratorAt(GuestStores& stores, uint32_t iterator, uint32_t array, int32_t index)
    {
        uint32_t element = h3::native::cseries::DataElement(array, uint32_t(index));
        stores.Store32(iterator + kIteratorIndex, uint32_t(index));
        stores.Store32(iterator + kIteratorHandle, uint32_t(Load16(element)) << 16 | uint32_t(index));
        return element;
    }

    // Records the stores that leave size bytes at element zeroed but for
    // its first halfword = salt: words where aligned, bytes elsewhere, each
    // address once (Match compares a store only against later stores of
    // the same address and size).
    void StoreFreshElement(GuestStores& stores, uint32_t element, uint32_t size, uint16_t salt)
    {
        auto byteAt = [&](uint32_t offset) -> uint8_t { return offset == 0 ? uint8_t(salt >> 8) : offset == 1 ? uint8_t(salt) : 0; };
        uint32_t offset = 0;
        while (offset < size)
        {
            if (((element + offset) & 3) == 0 && offset + 4 <= size)
            {
                uint32_t word = 0;
                for (uint32_t i = 0; i < 4; i++)
                    word = word << 8 | byteAt(offset + i);
                stores.Store32(element + offset, word);
                offset += 4;
            }
            else
            {
                stores.Store8(element + offset, byteAt(offset));
                offset++;
            }
        }
    }

    // datum_initialize (sub_821EC740) as stores: element memset to 0, its
    // salt = the array's next salt (0xFFFF wraps to 0x8000 first), next
    // salt + 1. salt (when set) is what the element's first halfword ends
    // up as (the caller's own store after the call). Returns the salt
    // given to the element.
    uint16_t InitializeElement(GuestStores& stores, uint32_t array, uint32_t element, uint32_t size, std::optional<uint16_t> salt)
    {
        uint16_t next = Load16(array + da::kNextSalt);
        if (next == 0xFFFF)
        {
            next = 0x8000;
            stores.Store16(array + da::kNextSalt, next);
        }
        StoreFreshElement(stores, element, size, salt ? *salt : next);
        stores.Store16(array + da::kNextSalt, uint16_t(next + 1));
        return next;
    }
}

// datum_try_and_get(r3 array, r4 handle) -> the element, 0 for NONE, an
// index at or past the first unallocated one, or a salt that doesn't match
// (ElDorito DataArrayBase::Get).
H3_REPLACE_INT(820AC7C0, datum_try_and_get, {
    return h3::native::cseries::DatumTryAndGet(ctx.r3.u32, ctx.r4.u32);
})

// data_next_index(r3 array, r4 index) -> the first active index >= r4,
// -1 for none (ElDorito DataArray_GetNextIndex).
H3_REPLACE_INT(821EC7B0, data_next_index, {
    return uint32_t(h3::native::cseries::DataNextIndex(ctx.r3.u32, ctx.r4.s32));
})

// object_try_and_get_and_verify_type(r3 handle, r4 type mask) -> the
// object's data (header +12) when the handle is valid in the objects data
// array (TLS 168) and its type (header byte 3) is in the mask, else 0.
// The object instance of datum_try_and_get (name unconfirmed).
H3_REPLACE_INT(820AC748, object_try_and_get_and_verify_type, {
    uint32_t array = objects::TlsSlot(ctx, objects::kTlsObjects);
    uint32_t header = h3::native::cseries::DatumTryAndGet(array, ctx.r3.u32);
    if (header == 0)
        return 0;
    if ((objects::ShiftBit(Load8(header + 3)) & ctx.r4.u32) == 0)
        return 0;
    return Load32(header + 12);
})

// data_iterator_next(r3 iterator) -> the next active element after the
// iterator's index (0 at the end); stores its index and handle into the
// iterator, or NONE and the maximum count at the end (ElDorito
// DataIteratorBase::Next).
H3_REPLACE_STORES(82084740, data_iterator_next, {
    uint32_t iterator = ctx.r3.u32;
    uint32_t array = Load32(iterator + kIteratorArray);
    if (run == Run::Check && iterator >= 0x10000)
        stores.Watch(iterator + kIteratorHandle, 8);
    int32_t index = h3::native::cseries::DataNextIndex(array, int32_t(Load32(iterator + kIteratorIndex)) + 1);
    if (index == -1)
    {
        IteratorEnd(stores, iterator, array);
        return 0;
    }
    return IteratorAt(stores, iterator, array, index);
})

// data_iterator_next_with_flags(r3 iterator, r4 offset, r5 mask, r6 value)
// -> the next active element after the iterator's index whose byte at
// offset, masked with r5's low byte, equals r6's low byte (0 at the end);
// iterator stores as data_iterator_next (name unconfirmed).
H3_REPLACE_STORES(820D61B0, data_iterator_next_with_flags, {
    uint32_t iterator = ctx.r3.u32, offset = ctx.r4.u32;
    uint8_t mask = uint8_t(ctx.r5.u32), value = uint8_t(ctx.r6.u32);
    uint32_t array = Load32(iterator + kIteratorArray);
    if (run == Run::Check && iterator >= 0x10000)
        stores.Watch(iterator + kIteratorHandle, 8);
    int32_t index = int32_t(Load32(iterator + kIteratorIndex)) + 1;
    int32_t end = int32_t(Load32(array + da::kFirstUnallocated));
    if (index >= 0)
        for (; index < end; index++)
            if (h3::native::cseries::DataIndexActive(array, index) &&
                (Load8(h3::native::cseries::DataElement(array, uint32_t(index)) + offset) & mask) == value)
                return IteratorAt(stores, iterator, array, index);
    IteratorEnd(stores, iterator, array);
    return 0;
})

// datum_delete(r3 array, r4 handle): clears the element's active bit and
// salt, moves the next index down to it, the first unallocated index down
// past trailing free elements, and decrements the count (ElDorito
// DataArrayBase::Delete). The 0xBA debug fill (flags bit 3) isn't
// modelled: the original runs.
H3_REPLACE_STORES(82085528, datum_delete, {
    uint32_t array = ctx.r3.u32;
    int32_t index = int32_t(ctx.r4.u32 & 0xFFFF);
    if ((Load16(array + da::kFlags) >> 3) & 1)
        return std::nullopt;
    uint32_t size = Load32(array + da::kElementBytes);
    uint32_t element = h3::native::cseries::DataElement(array, uint32_t(index));
    uint32_t bitsWord = Load32(array + da::kActiveBits) + uint32_t(index >> 5) * 4;
    if (run == Run::Check && array >= 0x10000)
        stores.Watch(array + da::kNextIndex, 12);
    stores.Store32(bitsWord, Load32(bitsWord) & ~(1u << (uint32_t(index) & 31)));
    stores.Store16(element, 0);
    if (index < int32_t(Load32(array + da::kNextIndex)))
        stores.Store32(array + da::kNextIndex, uint32_t(index));
    int32_t first = int32_t(Load32(array + da::kFirstUnallocated));
    if (index + 1 == first)
    {
        uint32_t at = element;
        for (uint32_t steps = 0;; steps++)
        {
            if (steps > 0x10000)
                return std::nullopt;
            first--;
            at -= size;
            stores.Store32(array + da::kFirstUnallocated, uint32_t(first));
            if (first <= 0 || Load16(at) != 0)
                break;
        }
    }
    stores.Store32(array + da::kActualCount, Load32(array + da::kActualCount) - 1);
    return array;
})

// datum_initialize(r3 array, r4 element) -> r4: the element zeroed, its
// salt the array's next salt (0xFFFF wraps to 0x8000), next salt + 1
// (name unconfirmed).
H3_REPLACE_STORES(821EC740, datum_initialize, {
    uint32_t array = ctx.r3.u32, element = ctx.r4.u32;
    uint32_t size = Load32(array + da::kElementBytes);
    if (size > kMaxElementBytes)
        return std::nullopt;
    if (run == Run::Check && element >= 0x10000)
        stores.Watch(element, size);
    InitializeElement(stores, array, element, size, std::nullopt);
    return element;
})

// datum_new_at_index(r3 array, r4 handle) -> the handle, or -1 when its
// index is past the maximum count or the element is in use: marks it
// active, bumps the count and the first unallocated index, initializes it
// (datum_initialize) and gives it the handle's salt (name unconfirmed).
H3_REPLACE_STORES(821018A0, datum_new_at_index, {
    uint32_t array = ctx.r3.u32, handle = ctx.r4.u32;
    int32_t index = int32_t(handle & 0xFFFF);
    if (index >= int32_t(Load32(array + da::kMaximumCount)))
        return 0xFFFFFFFFu;
    uint32_t element = h3::native::cseries::DataElement(array, uint32_t(index));
    if (Load16(element) != 0)
        return 0xFFFFFFFFu;
    uint32_t size = Load32(array + da::kElementBytes);
    if (size > kMaxElementBytes)
        return std::nullopt;
    if (run == Run::Check && element >= 0x10000)
        stores.Watch(element, size);
    uint32_t bitsWord = Load32(array + da::kActiveBits) + uint32_t(index >> 5) * 4;
    stores.Store32(bitsWord, Load32(bitsWord) | 1u << (uint32_t(index) & 31));
    stores.Store32(array + da::kActualCount, Load32(array + da::kActualCount) + 1);
    if (index >= int32_t(Load32(array + da::kFirstUnallocated)))
        stores.Store32(array + da::kFirstUnallocated, uint32_t(index + 1));
    uint16_t salt = uint16_t(handle >> 16);
    InitializeElement(stores, array, element, size, salt);
    return (handle & 0xFFFF0000u) | uint32_t(index);
})

// data_array_connect(r3 slot, r4 array) -> r3: recomputes the array's
// elements / active bits pointers from their header-relative offsets (+76
// / +80; 0 when the offset is 0), storing only changed ones, then stores
// the array into the slot (a TLS slot for the game state arrays) (name
// unconfirmed).
H3_REPLACE_STORES(821EC830, data_array_connect, {
    uint32_t slot = ctx.r3.u32, array = ctx.r4.u32;
    if (run == Run::Check && slot >= 0x10000)
        stores.Watch(slot, 4);
    h3::native::cseries::DataArrayConnect(stores, slot, array);
    return slot;
})

// datum_new(r3 array) -> the new element's handle, or -1 when the array is
// full: takes the first free index from the next index on (below the
// first unallocated one), else the first unallocated index (below the
// maximum count); marks it active, sets the next index past it, bumps the
// count and the first unallocated index, zeroes the element (memset) and
// gives it the next salt (ElDorito Datum_New: name from there).
H3_REPLACE_STORES(820AAE70, datum_new, {
    uint32_t array = ctx.r3.u32;
    int32_t first = int32_t(Load32(array + da::kFirstUnallocated));
    int32_t index = int32_t(Load32(array + da::kNextIndex));
    bool found = false;
    for (uint32_t steps = 0; index < first; index++)
    {
        if (++steps > 0x100000)
            return std::nullopt;
        if (!h3::native::cseries::DataIndexActive(array, index))
        {
            found = index != -1;
            break;
        }
    }
    if (!found)
    {
        if (first >= int32_t(Load32(array + da::kMaximumCount)) || first == -1)
            return 0xFFFFFFFFu;
        index = first;
    }
    uint32_t size = Load32(array + da::kElementBytes);
    if (size > kMaxElementBytes || size < 2)  // the salt store goes past a smaller element
        return std::nullopt;
    uint32_t element = h3::native::cseries::DataElement(array, uint32_t(index));
    if (run == Run::Check)
    {
        if (array >= 0x10000)
            stores.Watch(array + da::kNextIndex, 16);
        if (element >= 0x10000 && size != 0)
            stores.Watch(element, size);
    }
    uint32_t bitsWord = Load32(array + da::kActiveBits) + uint32_t(index >> 5) * 4;
    stores.Store32(bitsWord, Load32(bitsWord) | 1u << (uint32_t(index) & 31));
    stores.Store32(array + da::kNextIndex, uint32_t(index + 1));
    stores.Store32(array + da::kActualCount, Load32(array + da::kActualCount) + 1);
    if (!(first > index))
        stores.Store32(array + da::kFirstUnallocated, uint32_t(index + 1));
    uint16_t salt = InitializeElement(stores, array, element, size, std::nullopt);
    return uint32_t(salt) << 16 | uint32_t(index);
})

// data_next_handle(r3 array, r4 index) -> the handle of the first active
// element after index (the index taken as 16 bits), -1 for none (name
// unconfirmed).
H3_REPLACE_INT(820D04C8, data_next_handle, {
    return h3::native::cseries::DataNextHandle(ctx.r3.u32, ctx.r4.u32);
})

// ---------------------------------------------------------------------------
// Batch 17: a handle cursor over one game state array.

// tls108_array_cursor_next(r3 cursor) -> the cursor's handle, -1 when it
// is -1 or TLS 336's +0 byte is clear; advances *r3 to the next active
// handle of the TLS 108 data array (data_next_handle) (name unconfirmed).
H3_REPLACE_STORES(820D45D0, tls108_array_cursor_next, {
    constexpr uint32_t kTlsGate = 336;
    constexpr uint32_t kTlsArray = 108;
    uint32_t cursor = ctx.r3.u32;
    if (Load8(objects::TlsSlot(ctx, kTlsGate)) == 0)
        return 0xFFFFFFFFu;
    uint32_t handle = Load32(cursor);
    if (handle == 0xFFFFFFFFu)
        return 0xFFFFFFFFu;
    if (run == Run::Check && cursor >= 0x10000)
        stores.Watch(cursor, 4);
    stores.Store32(cursor, h3::native::cseries::DataNextHandle(objects::TlsSlot(ctx, kTlsArray), handle));
    return handle;
})
