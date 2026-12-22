// Data arrays and datum handles (docs/ROADMAP.md 6.2, cseries): the header layout the retail code reads and the
// lookups everything else builds on, for decompiled code working on the game state in guest memory. Handles are (salt
// << 16) | index; a free element's salt (its first halfword) is 0. Offsets are the 360 build's (ElDorito's
// DataArrayBase has the same fields; tools/re/data_arrays.py reads them from snapshots).

#pragma once

#include "cseries/store_overlay.h"
#include "objects/object_reads.h"

#include <cstdint>
#include <optional>

namespace h3::native::cseries
{
    namespace data_array
    {
        constexpr uint32_t kMaximumCount = 32;       // s32
        constexpr uint32_t kElementBytes = 36;       // s32
        constexpr uint32_t kFlags = 42;              // u16; bit 3: fill freed elements with 0xBA
        constexpr uint32_t kNextIndex = 52;          // s32, where allocation searches from
        constexpr uint32_t kFirstUnallocated = 56;   // s32
        constexpr uint32_t kActualCount = 60;        // s32
        constexpr uint32_t kNextSalt = 64;           // u16
        constexpr uint32_t kElements = 68;           // guest address
        constexpr uint32_t kActiveBits = 72;         // guest address of one bit per element
        constexpr uint32_t kElementsOffset = 76;     // elements relative to the header (0: none)
        constexpr uint32_t kActiveBitsOffset = 80;   // active bits relative to the header (0: none)
    }

    constexpr uint32_t kNoneHandle = 0xFFFFFFFF;

    // Guest address of element index (no checks; mullw: 32-bit product).
    inline uint32_t DataElement(uint32_t array, uint32_t index)
    {
        using objects::Load32;
        return Load32(array + data_array::kElements) + Load32(array + data_array::kElementBytes) * index;
    }

    // Whether element index's bit is set in the active bits (index >= 0).
    inline bool DataIndexActive(uint32_t array, int32_t index)
    {
        using objects::Load32;
        uint32_t word = Load32(Load32(array + data_array::kActiveBits) + uint32_t(index >> 5) * 4);
        return (word >> (uint32_t(index) & 31)) & 1;
    }

    // datum_try_and_get (sub_820AC7C0): the element of handle, or 0 when the handle is NONE, its index is at or past
    // the first unallocated one (signed compare) or its salt isn't the element's (a free element has salt 0).
    inline uint32_t DatumTryAndGet(uint32_t array, uint32_t handle)
    {
        using objects::Load16;
        using objects::Load32;
        if (handle == kNoneHandle)
            return 0;
        // The lower half of the handle is the element's number. Behind the last one that was ever used there is
        // nothing
        int32_t index = int32_t(handle & 0xFFFF);
        if (index >= int32_t(Load32(array + data_array::kFirstUnallocated)))
            return 0;
        uint32_t element = DataElement(array, uint32_t(index));
        // The upper half is the "salt": a number that changes each time the place is used again. If it isn't the
        // same, the handle means an element that is gone
        int32_t salt = int16_t(Load16(element));
        if (salt == 0 || salt != (int32_t(handle) >> 16))
            return 0;
        return element;
    }

    // data_next_index (sub_821EC7B0): the first active index at or after index, -1 when there's none below the first
    // unallocated one (or index is negative).
    inline int32_t DataNextIndex(uint32_t array, int32_t index)
    {
        using objects::Load32;
        int32_t end = int32_t(Load32(array + data_array::kFirstUnallocated));
        if (index < 0 || index >= end)
            return -1;
        for (; index < end; index++)
            if (DataIndexActive(array, index))
                return index;
        return -1;
    }

    // data_next_handle (sub_820D04C8): the handle of the first active element after handle's index (index + 1 taken
    // as 16 bits), -1 for none.
    inline uint32_t DataNextHandle(uint32_t array, uint32_t handle)
    {
        using objects::Load16;
        int32_t index = DataNextIndex(array, int32_t((handle + 1) & 0xFFFF));
        if (index == -1)
            return kNoneHandle;
        return uint32_t(Load16(DataElement(array, uint32_t(index)))) << 16 | uint32_t(index);
    }

    // Deletes an element from a data array (like the game's datum_delete), for functions that delete several, or that
    // read again what a delete has stored: it clears the element's bit and salt, notes the first free place, and
    // counts one less. False when the array is of the kind that fills deleted elements with 0xBA, or when it can't be
    // right: then the caller has to let the original function handle it
    inline bool DatumDelete(StoreOverlay& memory, uint32_t array, uint32_t handle)
    {
        int32_t index = int32_t(handle & 0xFFFF);
        // With this flag the array may not lose elements now
        if ((memory.Load16(array + data_array::kFlags) >> 3) & 1)
            return false;
        uint32_t size = memory.Load32(array + data_array::kElementBytes);
        uint32_t element = memory.Load32(array + data_array::kElements) + size * uint32_t(index);
        // Each element has a bit that says whether it is in use: take it away, and the salt too
        uint32_t bitsWord = memory.Load32(array + data_array::kActiveBits) + uint32_t(index >> 5) * 4;
        memory.Store32(bitsWord, memory.Load32(bitsWord) & ~(1u << (uint32_t(index) & 31)));
        memory.Store16(element, 0);
        // Search from here the next time that somebody needs a free place
        if (index < int32_t(memory.Load32(array + data_array::kNextIndex)))
            memory.Store32(array + data_array::kNextIndex, uint32_t(index));
        // It was the last one: then the end of the array comes nearer, up to the last element that is still in use
        int32_t first = int32_t(memory.Load32(array + data_array::kFirstUnallocated));
        if (index + 1 == first)
        {
            size = memory.Load32(array + data_array::kElementBytes);
            uint32_t at = element;
            for (uint32_t steps = 0;; steps++)
            {
                if (steps > 0x10000)
                    return false;
                // One step back. Go on as long as that element is free, too
                first--;
                at -= size;
                memory.Store32(array + data_array::kFirstUnallocated, uint32_t(first));
                if (first <= 0 || memory.Load16(at) != 0)
                    break;
            }
        }
        // One element less
        memory.Store32(array + data_array::kActualCount, memory.Load32(array + data_array::kActualCount) - 1);
        return true;
    }

    // The search for the next element stops after this many: more can't be right
    constexpr int32_t kMaxIteratorScan = 0x100000;

    // Stores a register: 64 bits, the upper half first
    inline void StoreRegister(StoreOverlay& memory, uint32_t address, uint64_t value)
    {
        memory.Store32(address, uint32_t(value >> 32));
        memory.Store32(address + 4, uint32_t(value));
    }

    // On to the next element of a data array, as when the original calls data_iterator_next: it leaves the same
    // registers on the stack. The cursor gets the element's number (+8) and handle (+4). Returns the address of
    // the element, or 0 at the end; no value when the array can't be right
    inline std::optional<uint32_t> DataIteratorNextCall(StoreOverlay& memory, uint32_t sp, uint32_t lr, uint64_t r30, uint64_t r31,
        uint64_t iteratorRegister)
    {
        uint32_t iterator = uint32_t(iteratorRegister);
        // What the original function leaves on the stack
        memory.Store32(sp - 8, lr);
        StoreRegister(memory, sp - 24, r30);
        StoreRegister(memory, sp - 16, r31);
        memory.Store32(sp - 112, sp);
        StoreRegister(memory, sp - 120, iteratorRegister);
        // Begin behind the element that the cursor is at
        uint32_t array = memory.Load32(iterator + 0);
        int32_t index = int32_t(memory.Load32(iterator + 8) + 1);
        int32_t end = int32_t(memory.Load32(array + data_array::kFirstUnallocated));
        if (index >= 0 && index < end)
        {
            if (end - index > kMaxIteratorScan)
                return std::nullopt;
            // Look at the bits: which is the next element in use?
            uint32_t bits = memory.Load32(array + data_array::kActiveBits);
            for (; index < end; index++)
            {
                uint32_t word = memory.Load32(bits + uint32_t(index >> 5) * 4);
                if (((word >> (uint32_t(index) & 31)) & 1) == 0)
                    continue;
                // Found it: note its number, and its handle (salt and number)
                uint32_t element = memory.Load32(array + data_array::kElementBytes) * uint32_t(index) +
                    memory.Load32(array + data_array::kElements);
                memory.Store32(iterator + 8, uint32_t(index));
                memory.Store32(iterator + 4, uint32_t(memory.Load16(element)) << 16 | uint32_t(index));
                return element;
            }
        }
        // There is none any more: put the cursor to the end
        memory.Store32(iterator + 4, kNoneHandle);
        memory.Store32(iterator + 8, memory.Load32(array + data_array::kMaximumCount));
        return 0u;
    }

    // The same as DatumDelete, as when the original calls datum_delete: it leaves the same registers on the stack
    inline bool DatumDeleteCall(StoreOverlay& memory, uint32_t sp, uint32_t lr, uint64_t r29, uint64_t r30, uint64_t r31,
        uint32_t array, uint32_t handle)
    {
        StoreRegister(memory, sp - 32, r29);
        StoreRegister(memory, sp - 24, r30);
        StoreRegister(memory, sp - 16, r31);
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 112, sp);
        return DatumDelete(memory, array, handle);
    }

    // data_array_connect (sub_821EC830): recomputes the array's elements / active bits pointers from their
    // header-relative offsets (+76 / +80;
    // 0 when the offset is 0), storing only changed ones, then stores the array into the slot. Shared with the game
    // state connect thunks (game/game_state_connect.cpp), which tail-call it.
    inline void DataArrayConnect(GuestStores& stores, uint32_t slot, uint32_t array)
    {
        using objects::Load32;
        if (array != 0)
        {
            // Where the elements are is also kept as a distance from the array's own beginning. That is still right
            // after the array was loaded to another address, so make the address from it again
            uint32_t offset = Load32(array + data_array::kElementsOffset);
            if (offset == 0)
                stores.Store32(array + data_array::kElements, 0);
            else if (Load32(array + data_array::kElements) != array + offset)
                stores.Store32(array + data_array::kElements, array + offset);
            // The same for the bits
            offset = Load32(array + data_array::kActiveBitsOffset);
            if (offset == 0)
                stores.Store32(array + data_array::kActiveBits, 0);
            else if (Load32(array + data_array::kActiveBits) != array + offset)
                stores.Store32(array + data_array::kActiveBits, array + offset);
        }
        stores.Store32(slot, array);
    }
}
