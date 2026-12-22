// Data arrays: the tables the game keeps almost everything in (docs/ROADMAP.md 6.2).
//
// Actors, objects, effects, sounds: each kind has one table with a fixed number of places. An element is found by its
// handle: the low 16 bits are its place, the high 16 its "salt", a number that is different every time the place is
// used again. When an element is deleted, old handles to it have the wrong salt, so using one gives "not found"
// instead of some other object that took its place.
//
// The array's header (cseries/data_array.h) also has one bit per place that says whether it is in use, the first
// place that might be free, and how many are in use. Names marked "ElDorito" follow that project's research into Halo
// Online, where the code is the same; the others are guesses. H3Native/README.md explains how to read these
// functions.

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

    // Iterator (caller's stack, 12 bytes): +0 array, +4 the current element's handle, +8 its index.
    constexpr uint32_t kIteratorArray = 0;
    constexpr uint32_t kIteratorHandle = 4;
    constexpr uint32_t kIteratorIndex = 8;

    // The largest element the allocation replacements record (bytes): the game's biggest arrays are a few KB per
    // element.
    constexpr uint32_t kMaxElementBytes = 0x10000;

    // The iterator's stores when nothing is left: handle NONE, index = the array's maximum count.
    void IteratorEnd(GuestStores& stores, uint32_t iterator, uint32_t array)
    {
        // No current element any more, and an index past the last place, so calling again stays at the end
        stores.Store32(iterator + kIteratorHandle, h3::native::cseries::kNoneHandle);
        stores.Store32(iterator + kIteratorIndex, Load32(array + da::kMaximumCount));
    }

    // The iterator's stores for element index (index first, then the handle from the element's salt, as the originals
    // store them); returns the element.
    uint32_t IteratorAt(GuestStores& stores, uint32_t iterator, uint32_t array, int32_t index)
    {
        uint32_t element = h3::native::cseries::DataElement(array, uint32_t(index));
        // Remember where we are
        stores.Store32(iterator + kIteratorIndex, uint32_t(index));
        // Build the element's handle: the salt (its first two bytes) on top, the index below
        stores.Store32(iterator + kIteratorHandle, uint32_t(Load16(element)) << 16 | uint32_t(index));
        return element;
    }

    // Records the stores that leave size bytes at element zeroed but for its first halfword = salt: words where
    // aligned, bytes elsewhere, each address once (Match compares a store only against later stores of the same
    // address and size).
    void StoreFreshElement(GuestStores& stores, uint32_t element, uint32_t size, uint16_t salt)
    {
        // What each byte should become: the two halves of the salt first, then zeros
        auto byteAt = [&](uint32_t offset) -> uint8_t { return offset == 0 ? uint8_t(salt >> 8) : offset == 1 ? uint8_t(salt) : 0; };
        uint32_t offset = 0;
        while (offset < size)
        {
            // On a multiple of 4 with 4 bytes to go: write four bytes at once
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
                // Otherwise (an odd start, or the last few bytes) write one byte
                stores.Store8(element + offset, byteAt(offset));
                offset++;
            }
        }
    }

    // datum_initialize (sub_821EC740) as stores: element memset to 0, its salt = the array's next salt (0xFFFF wraps
    // to 0x8000 first), next salt + 1. salt (when set) is what the element's first halfword ends up as (the caller's
    // own store after the call). Returns the salt given to the element.
    uint16_t InitializeElement(GuestStores& stores, uint32_t array, uint32_t element, uint32_t size, std::optional<uint16_t> salt)
    {
        // Every new element gets a different salt: the array counts them up
        uint16_t next = Load16(array + da::kNextSalt);
        // 65535 is the end. Start again at 32768 and not at 0, because salt 0 means "this place is empty"
        if (next == 0xFFFF)
        {
            next = 0x8000;
            stores.Store16(array + da::kNextSalt, next);
        }
        // Clear the whole element, except for the salt in its first two bytes
        StoreFreshElement(stores, element, size, salt ? *salt : next);
        // Count up for the next one
        stores.Store16(array + da::kNextSalt, uint16_t(next + 1));
        return next;
    }
}

// Finds the element a handle stands for, if it still exists.
//   In:  r3 data array; r4 handle
//   Out: r3 = the element's address; 0 for NONE, or when the element was deleted (another may be there now)
// (ElDorito: DataArrayBase::Get)
H3_REPLACE_INT(820AC7C0, datum_try_and_get, {
    // All the work is in DatumTryAndGet (cseries/data_array.h)
    return h3::native::cseries::DatumTryAndGet(ctx.r3.u32, ctx.r4.u32);
})

// Finds the next element in use.
//   In:  r3 data array; r4 where to start looking (that index counts too)
//   Out: r3 = its index, or -1 when there are no more
// (ElDorito: DataArray_GetNextIndex)
H3_REPLACE_INT(821EC7B0, data_next_index, {
    return uint32_t(h3::native::cseries::DataNextIndex(ctx.r3.u32, ctx.r4.s32));
})

// Finds an object by its handle, if it still exists and is one of the kinds wanted.
//   In:  r3 object handle; r4 the kinds, one bit per object type (4099 is every unit, for example)
//   Out: r3 = the object's data, or 0
// (name unconfirmed)
H3_REPLACE_INT(820AC748, object_try_and_get_and_verify_type, {
    // Look the handle up in the table of all objects. That gives the object's small header, or 0
    uint32_t array = objects::TlsSlot(ctx, objects::kTlsObjects);
    uint32_t header = h3::native::cseries::DatumTryAndGet(array, ctx.r3.u32);
    if (header == 0)
        return 0;
    // The header's byte 3 is the object's type. Turn it into a single bit and see if the caller wants that kind
    if ((objects::ShiftBit(Load8(header + 3)) & ctx.r4.u32) == 0)
        return 0;
    // The header knows where the object's real data is
    return Load32(header + 12);
})

// Moves on to the next element in use. Loops over a whole data array call this until it gives 0.
//   In:  r3 iterator {+0 data array, +4 handle, +8 index}; starts with -1 in both
//   Out: r3 = the element's address, or 0 at the end; the iterator now has its handle and index
// (ElDorito: DataIteratorBase::Next)
H3_REPLACE_STORES(82084740, data_iterator_next, {
    // The iterator remembers which array it goes through
    uint32_t iterator = ctx.r3.u32;
    uint32_t array = Load32(iterator + kIteratorArray);
    // Only for the replay check: also compare the handle and index with what the original leaves there
    if (run == Run::Check && iterator >= 0x10000)
        stores.Watch(iterator + kIteratorHandle, 8);
    // Look for the next place in use, starting one past the last one
    int32_t index = h3::native::cseries::DataNextIndex(array, int32_t(Load32(iterator + kIteratorIndex)) + 1);
    // None left: mark the iterator as finished
    if (index == -1)
    {
        IteratorEnd(stores, iterator, array);
        return 0;
    }
    // Found one: move the iterator there
    return IteratorAt(stores, iterator, array, index);
})

// Like data_iterator_next, but skips elements whose flags aren't the ones wanted.
//   In:  r3 iterator; r4 where in the element the flags are; r5 which flags matter; r6 what they must be
//   Out: as data_iterator_next
// (name unconfirmed)
H3_REPLACE_STORES(820D61B0, data_iterator_next_with_flags, {
    uint32_t iterator = ctx.r3.u32, offset = ctx.r4.u32;
    // Only the lowest byte of each counts
    uint8_t mask = uint8_t(ctx.r5.u32), value = uint8_t(ctx.r6.u32);
    uint32_t array = Load32(iterator + kIteratorArray);
    // Only for the replay check: also compare the handle and index with what the original leaves there
    if (run == Run::Check && iterator >= 0x10000)
        stores.Watch(iterator + kIteratorHandle, 8);
    // Start one past the last one, and stop at the first place that was never used
    int32_t index = int32_t(Load32(iterator + kIteratorIndex)) + 1;
    int32_t end = int32_t(Load32(array + da::kFirstUnallocated));
    if (index >= 0)
        for (; index < end; index++)
            // The place has to be in use, and its flags (keeping only the bits in the mask) have to be the wanted ones
            if (h3::native::cseries::DataIndexActive(array, index) &&
                (Load8(h3::native::cseries::DataElement(array, uint32_t(index)) + offset) & mask) == value)
                return IteratorAt(stores, iterator, array, index);
    // Nothing left that fits: mark the iterator as finished
    IteratorEnd(stores, iterator, array);
    return 0;
})

// Deletes an element, so that its place can be used again.
//   In:  r3 data array; r4 handle
//   Out: its salt becomes 0, so old handles to it no longer work; r3 unchanged
// Arrays with flag 3 fill the place with 0xBA bytes to show mistakes: the original does those.
// (ElDorito: DataArrayBase::Delete)
H3_REPLACE_STORES(82085528, datum_delete, {
    uint32_t array = ctx.r3.u32;
    // The low 16 bits of the handle are the element's place
    int32_t index = int32_t(ctx.r4.u32 & 0xFFFF);
    // This array wants deleted elements filled with 0xBA: let the original function do it
    if ((Load16(array + da::kFlags) >> 3) & 1)
        return std::nullopt;
    // Where the element is
    uint32_t size = Load32(array + da::kElementBytes);
    uint32_t element = h3::native::cseries::DataElement(array, uint32_t(index));
    // Every place has one bit that says "in use", 32 to a word: index >> 5 (divided by 32) is the word
    uint32_t bitsWord = Load32(array + da::kActiveBits) + uint32_t(index >> 5) * 4;
    // Only for the replay check: also compare the array's counters with what the original leaves there
    if (run == Run::Check && array >= 0x10000)
        stores.Watch(array + da::kNextIndex, 12);
    // Turn this place's bit off (index & 31 is its place in the word), and clear the salt
    stores.Store32(bitsWord, Load32(bitsWord) & ~(1u << (uint32_t(index) & 31)));
    stores.Store16(element, 0);
    // datum_new starts looking at "next index", so move that down if this free place comes earlier
    if (index < int32_t(Load32(array + da::kNextIndex)))
        stores.Store32(array + da::kNextIndex, uint32_t(index));
    // "First unallocated" is one past the last place in use. If we deleted the last one, it has to move down
    int32_t first = int32_t(Load32(array + da::kFirstUnallocated));
    if (index + 1 == first)
    {
        // Go down over every empty place (salt 0) until one is in use, or the start is reached
        uint32_t at = element;
        for (uint32_t steps = 0;; steps++)
        {
            // More steps than places can't be right: let the original function handle it
            if (steps > 0x10000)
                return std::nullopt;
            first--;
            at -= size;
            stores.Store32(array + da::kFirstUnallocated, uint32_t(first));
            if (first <= 0 || Load16(at) != 0)
                break;
        }
    }
    // One element less
    stores.Store32(array + da::kActualCount, Load32(array + da::kActualCount) - 1);
    return array;
})

// Makes an element ready for use: all zero, with a new salt.
//   In:  r3 data array; r4 the element's address
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_STORES(821EC740, datum_initialize, {
    uint32_t array = ctx.r3.u32, element = ctx.r4.u32;
    // An element this big can't be real: let the original function handle it
    uint32_t size = Load32(array + da::kElementBytes);
    if (size > kMaxElementBytes)
        return std::nullopt;
    // Only for the replay check: also compare the whole element with what the original leaves there
    if (run == Run::Check && element >= 0x10000)
        stores.Watch(element, size);
    // All the work is in InitializeElement above
    InitializeElement(stores, array, element, size, std::nullopt);
    return element;
})

// Creates an element at a chosen place, with a chosen handle.
// Lets every console in a network game use the same handle for the same thing.
//   In:  r3 data array; r4 the handle to give it
//   Out: r3 = the handle, or NONE when the place is taken or doesn't exist
// (name unconfirmed)
H3_REPLACE_STORES(821018A0, datum_new_at_index, {
    uint32_t array = ctx.r3.u32, handle = ctx.r4.u32;
    // The low 16 bits of the handle are the place it wants. Does the array have that many?
    int32_t index = int32_t(handle & 0xFFFF);
    if (index >= int32_t(Load32(array + da::kMaximumCount)))
        return 0xFFFFFFFFu;
    // A salt that isn't 0 means the place is taken
    uint32_t element = h3::native::cseries::DataElement(array, uint32_t(index));
    if (Load16(element) != 0)
        return 0xFFFFFFFFu;
    // An element this big can't be real: let the original function handle it
    uint32_t size = Load32(array + da::kElementBytes);
    if (size > kMaxElementBytes)
        return std::nullopt;
    // Only for the replay check: also compare the whole element with what the original leaves there
    if (run == Run::Check && element >= 0x10000)
        stores.Watch(element, size);
    // Turn on this place's "in use" bit (32 to a word), and count one element more
    uint32_t bitsWord = Load32(array + da::kActiveBits) + uint32_t(index >> 5) * 4;
    stores.Store32(bitsWord, Load32(bitsWord) | 1u << (uint32_t(index) & 31));
    stores.Store32(array + da::kActualCount, Load32(array + da::kActualCount) + 1);
    // "First unallocated" has to stay one past the last place in use
    if (index >= int32_t(Load32(array + da::kFirstUnallocated)))
        stores.Store32(array + da::kFirstUnallocated, uint32_t(index + 1));
    // Clear the element and give it the salt from the handle, so the handle works
    uint16_t salt = uint16_t(handle >> 16);
    InitializeElement(stores, array, element, size, salt);
    return (handle & 0xFFFF0000u) | uint32_t(index);
})

// Gets a data array ready after the game state was loaded, and puts its address in its game state slot.
// The array stores where its two parts are as distances from its start; this turns them into addresses.
//   In:  r3 the slot's address; r4 data array
//   Out: r3 unchanged
// (name unconfirmed)
H3_REPLACE_STORES(821EC830, data_array_connect, {
    uint32_t slot = ctx.r3.u32, array = ctx.r4.u32;
    // Only for the replay check: also compare the slot with what the original leaves there
    if (run == Run::Check && slot >= 0x10000)
        stores.Watch(slot, 4);
    // All the work is in DataArrayConnect (cseries/data_array.h)
    h3::native::cseries::DataArrayConnect(stores, slot, array);
    return slot;
})

// Creates an element in the first free place.
//   In:  r3 data array
//   Out: r3 = its handle, or NONE when the array is full. The element is all zero except for its salt
// (ElDorito: Datum_New)
H3_REPLACE_STORES(820AAE70, datum_new, {
    uint32_t array = ctx.r3.u32;
    // Where to look: from "next index" (no free place comes before it) up to the last place ever used
    int32_t first = int32_t(Load32(array + da::kFirstUnallocated));
    int32_t index = int32_t(Load32(array + da::kNextIndex));
    bool found = false;
    for (uint32_t steps = 0; index < first; index++)
    {
        // More steps than any array has places: let the original function handle it
        if (++steps > 0x100000)
            return std::nullopt;
        // A place in the middle that isn't in use (something was deleted there): take it
        if (!h3::native::cseries::DataIndexActive(array, index))
        {
            found = index != -1;
            break;
        }
    }
    // No holes: use the place after the last one, if the array has room for it
    if (!found)
    {
        if (first >= int32_t(Load32(array + da::kMaximumCount)) || first == -1)
            return 0xFFFFFFFFu;
        index = first;
    }
    // An element's size that can't be real: let the original function handle it
    uint32_t size = Load32(array + da::kElementBytes);
    if (size > kMaxElementBytes || size < 2)  // the salt store goes past a smaller element
        return std::nullopt;
    uint32_t element = h3::native::cseries::DataElement(array, uint32_t(index));
    // Only for the replay check: also compare the counters and the element with what the original leaves there
    if (run == Run::Check)
    {
        if (array >= 0x10000)
            stores.Watch(array + da::kNextIndex, 16);
        if (element >= 0x10000 && size != 0)
            stores.Watch(element, size);
    }
    // Turn on this place's "in use" bit: 32 to a word, so index >> 5 is the word and index & 31 the bit
    uint32_t bitsWord = Load32(array + da::kActiveBits) + uint32_t(index >> 5) * 4;
    stores.Store32(bitsWord, Load32(bitsWord) | 1u << (uint32_t(index) & 31));
    // The next search can start after this place, and there is one element more
    stores.Store32(array + da::kNextIndex, uint32_t(index + 1));
    stores.Store32(array + da::kActualCount, Load32(array + da::kActualCount) + 1);
    // We used the place after the last one, so the last one moved up
    if (!(first > index))
        stores.Store32(array + da::kFirstUnallocated, uint32_t(index + 1));
    // Clear the element and give it a new salt. Salt and place together are its handle
    uint16_t salt = InitializeElement(stores, array, element, size, std::nullopt);
    return uint32_t(salt) << 16 | uint32_t(index);
})

// Gives the handle of the next element in use.
//   In:  r3 data array; r4 where to start: a handle or index, which doesn't count itself (NONE to begin)
//   Out: r3 = the handle, or NONE when there are no more
// (name unconfirmed)
H3_REPLACE_INT(820D04C8, data_next_handle, {
    return h3::native::cseries::DataNextHandle(ctx.r3.u32, ctx.r4.u32);
})

// Goes through the script threads, one each call.
//   In:  r3 where the next thread's handle is kept
//   Out: r3 = that handle, or NONE at the end or while scripts are off; the place now has the one after it
// (name unconfirmed)
H3_REPLACE_STORES(820D45D0, hs_thread_array_cursor_next, {
    constexpr uint32_t kTlsGate = 336;
    constexpr uint32_t kTlsArray = 108;
    uint32_t cursor = ctx.r3.u32;
    // Scripts are switched off
    if (Load8(objects::TlsSlot(ctx, kTlsGate)) == 0)
        return 0xFFFFFFFFu;
    // What the caller gets this time. NONE means the last call gave the last thread
    uint32_t handle = Load32(cursor);
    if (handle == 0xFFFFFFFFu)
        return 0xFFFFFFFFu;
    // Only for the replay check: also compare the word with what the original leaves there
    if (run == Run::Check && cursor >= 0x10000)
        stores.Watch(cursor, 4);
    // Already look up the next one. That way the caller may delete the thread it gets now
    stores.Store32(cursor, h3::native::cseries::DataNextHandle(objects::TlsSlot(ctx, kTlsArray), handle));
    return handle;
})
