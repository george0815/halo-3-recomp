// Data arrays and datum handles (docs/ROADMAP.md 6.2, cseries): the
// header layout the retail code reads and the lookups everything else
// builds on, for decompiled code working on the game state in guest
// memory. Handles are (salt << 16) | index; a free element's salt (its
// first halfword) is 0. Offsets are the 360 build's (ElDorito's
// DataArrayBase has the same fields; tools/re/data_arrays.py reads them
// from snapshots).

#pragma once

#include "objects/object_reads.h"

#include <cstdint>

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

    // datum_try_and_get (sub_820AC7C0): the element of handle, or 0 when
    // the handle is NONE, its index is at or past the first unallocated
    // one (signed compare) or its salt isn't the element's (a free element
    // has salt 0).
    inline uint32_t DatumTryAndGet(uint32_t array, uint32_t handle)
    {
        using objects::Load16;
        using objects::Load32;
        if (handle == kNoneHandle)
            return 0;
        int32_t index = int32_t(handle & 0xFFFF);
        if (index >= int32_t(Load32(array + data_array::kFirstUnallocated)))
            return 0;
        uint32_t element = DataElement(array, uint32_t(index));
        int32_t salt = int16_t(Load16(element));
        if (salt == 0 || salt != (int32_t(handle) >> 16))
            return 0;
        return element;
    }

    // data_next_index (sub_821EC7B0): the first active index at or after
    // index, -1 when there's none below the first unallocated one (or
    // index is negative).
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
}
