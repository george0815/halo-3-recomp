// Changes to a number in the game's memory that no other thread can come in between of. The original does each with a loop: read the number and
// reserve its place (lwarx), and write the new one only if nobody else wrote there meanwhile (stwcx), else begin again.
//
// The game's numbers are stored with their bytes the other way around (big endian), so they are turned around here, too.

#pragma once

#include <atomic>
#include <cstdint>

namespace h3::native::cseries::atomics
{
    // The word at an address of the game, as other threads see it. `base` is where the game's memory begins
    inline uint32_t* Word(uint8_t* base, uint32_t address) { return reinterpret_cast<uint32_t*>(base + address); }

    // Writes a number. Gives the one that was there
    inline uint32_t Exchange(uint8_t* base, uint32_t address, uint32_t value)
    {
        return __builtin_bswap32(__atomic_exchange_n(Word(base, address), __builtin_bswap32(value), __ATOMIC_SEQ_CST));
    }

    // Writes a number, but only if `expected` is there now. Gives the one that was there
    inline uint32_t ExchangeIf(uint8_t* base, uint32_t address, uint32_t expected, uint32_t value)
    {
        uint32_t found = __builtin_bswap32(expected);
        __atomic_compare_exchange_n(Word(base, address), &found, __builtin_bswap32(value), false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
        return __builtin_bswap32(found);
    }

    // Changes a number with a function. Gives the new one
    template <class Function>
    uint32_t Change(uint8_t* base, uint32_t address, Function function)
    {
        uint32_t found = __atomic_load_n(Word(base, address), __ATOMIC_SEQ_CST);
        for (;;)
        {
            const uint32_t next = function(__builtin_bswap32(found));
            if (__atomic_compare_exchange_n(Word(base, address), &found, __builtin_bswap32(next), false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
                return next;
        }
    }

    // Adds to a number (or takes away, with a number below zero). Gives the new one
    inline uint32_t Add(uint8_t* base, uint32_t address, int32_t amount)
    {
        return Change(base, address, [amount](uint32_t value) { return value + uint32_t(amount); });
    }

    // What was written before this is seen by other threads before what is written after it (the original's lwsync)
    inline void Barrier() { std::atomic_thread_fence(std::memory_order_acq_rel); }
}
