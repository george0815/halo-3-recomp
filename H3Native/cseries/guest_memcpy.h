// Copying a piece of memory, for versions of ours whose originals call the game's memcpy.
//
// The original first puts the address that it was given on the stack, just below its caller's part; so do we. Then
// it copies from the front to the back, in pieces as large as possible. If both places don't overlap, it doesn't
// matter how large the pieces are. If they do, it does; then this helper refuses, and the original function has to
// do the work.

#pragma once

#include "cseries/store_overlay.h"

#include <cstdint>

namespace h3::native::cseries
{
    // The largest copy that we do; more can't be right
    constexpr uint32_t kMemcpyLimit = 0x10000;

    // Copies a piece of memory, as the original's memcpy does it: it leaves two words on the stack (just below
    // "stack"), and returns the address it was given. The copy goes into the stores in whole words where possible,
    // and in single bytes at the ends. The check against the original compares stores by address and size, so whoever
    // changes a part of the copy afterwards has to use the same pieces. False, and nothing is copied, when it can't
    // be right: too large, or the two pieces of memory overlap. Then the caller has to let the original function
    // handle it
    inline bool Memcpy(StoreOverlay& memory, uint32_t stack, uint64_t destRegister, uint32_t source, uint32_t size)
    {
        // Where to, where from, and the 8 bytes on the stack that the original uses for itself
        uint64_t dest = uint32_t(destRegister), from = source, red = uint64_t(stack) - 8;
        if (size > kMemcpyLimit || dest + size > 0x100000000ull || from + size > 0x100000000ull || stack < 8)
            return false;
        auto overlaps = [&](uint64_t a, uint64_t aSize, uint64_t b, uint64_t bSize) { return a < b + bSize && b < a + aSize; };
        // The pieces may not overlap
        if (size != 0 && (overlaps(dest, size, from, size) || overlaps(dest, size, red, 8)))
            return false;
        // The original keeps the address there
        memory.Store32(uint32_t(red), uint32_t(destRegister >> 32));
        memory.Store32(uint32_t(red) + 4, uint32_t(destRegister));
        // Single bytes up to an address that can be divided by 4, then whole words, then what is left
        uint32_t i = 0;
        for (; i < size && ((dest + i) & 3) != 0; i++)
            memory.Store8(uint32_t(dest + i), memory.Load8(uint32_t(from + i)));
        for (; i + 4 <= size; i += 4)
            memory.Store32(uint32_t(dest + i), memory.Load32(uint32_t(from + i)));
        for (; i < size; i++)
            memory.Store8(uint32_t(dest + i), memory.Load8(uint32_t(from + i)));
        return true;
    }
}
