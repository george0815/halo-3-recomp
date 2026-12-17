// The game's memcpy (sub_8258E090, the CRT's) as recorded stores, for
// H3_REPLACE_STORES natives whose originals call it (docs/ROADMAP.md 6.2,
// cseries). What the original does: `std r3,-8(r1)` (the whole 64-bit
// dest register, below its caller's stack pointer: it has no frame), a
// forward copy in byte / word / doubleword pieces chosen by the two
// addresses' alignments, and r3 reloaded from -8 (the dest register as
// passed). The dcbt / dcbtst hints are no-ops when recompiled; there is
// no dcbz. When the ranges don't overlap the copy leaves exactly the
// source's bytes whatever the pieces; when they do, the pieces decide
// what it reads, so the helper declines.

#pragma once

#include "cseries/store_overlay.h"

#include <cstdint>

namespace h3::native::cseries
{
    // The largest copy recorded (a size read from memory past it is stale).
    constexpr uint32_t kMemcpyLimit = 0x10000;

    // Records memcpy(dest, source, size) called with the stack pointer
    // stack (the caller's r1 at the call, after its own frame) and the dest
    // register destRegister (all 64 bits: the std stores them): the red-zone
    // word pair at stack - 8, then the copy, through memory (so the source is
    // read as the caller's earlier stores left it, and later reads see the
    // copy). The copy is recorded as words at 4-aligned dest addresses and
    // bytes at the ends (GuestStores::Match compares a store with a later one
    // only at the same address and size: a caller that stores into the copy
    // afterwards must use the same pieces). Returns false, nothing recorded,
    // when the native must decline: size past kMemcpyLimit, a range past
    // 4 GB, dest overlapping the source or the red zone. memcpy returns
    // destRegister (r3).
    inline bool Memcpy(StoreOverlay& memory, uint32_t stack, uint64_t destRegister, uint32_t source, uint32_t size)
    {
        uint64_t dest = uint32_t(destRegister), from = source, red = uint64_t(stack) - 8;
        if (size > kMemcpyLimit || dest + size > 0x100000000ull || from + size > 0x100000000ull || stack < 8)
            return false;
        auto overlaps = [&](uint64_t a, uint64_t aSize, uint64_t b, uint64_t bSize) { return a < b + bSize && b < a + aSize; };
        if (size != 0 && (overlaps(dest, size, from, size) || overlaps(dest, size, red, 8)))
            return false;
        memory.Store32(uint32_t(red), uint32_t(destRegister >> 32));
        memory.Store32(uint32_t(red) + 4, uint32_t(destRegister));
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
