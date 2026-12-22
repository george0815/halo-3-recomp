// memset (8258E5C0, and the larger 820800C8) as H3_REPLACE_STORES bodies record it: words at 4-aligned addresses,
// bytes at the ends (as guest_memcpy.h). The original stores nothing on the stack.

#pragma once

#include "cseries/store_overlay.h"

#include <cstdint>

namespace h3::native::cseries
{
    // False, and nothing is stored, when the size can't be right: then the caller has to let the original
    // function handle it
    inline bool Memset(StoreOverlay& memory, uint32_t dest, uint8_t value, uint32_t size, uint32_t limit = 0x10000)
    {
        if (size > limit || uint64_t(dest) + size > 0x100000000ull)
            return false;
        // Single bytes up to an address that can be divided by 4, then whole words, then what is left
        uint32_t i = 0;
        for (; i < size && ((dest + i) & 3) != 0; i++)
            memory.Store8(dest + i, value);
        for (; i + 4 <= size; i += 4)
            memory.Store32(dest + i, value * 0x01010101u);
        for (; i < size; i++)
            memory.Store8(dest + i, value);
        return true;
    }

    // Fills a piece of memory with zeros
    inline bool MemsetZero(StoreOverlay& memory, uint32_t dest, uint32_t size, uint32_t limit = 0x10000)
    {
        return Memset(memory, dest, 0, size, limit);
    }
}
