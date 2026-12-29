// Dividing and shifting whole numbers as the game's processor does it.
//
// On a PC, dividing a whole number by zero stops the program. The Xbox 360's processor goes on, and the recompiled game gives 0 as the answer,
// so our functions have to do the same. Use these wherever the divisor comes from the game's memory and nothing has checked it before.

#pragma once

#include <cstdint>

namespace h3::native::cseries::whole_numbers
{
    // one / two for numbers that can be below 0 (divw)
    inline uint32_t Divide(uint32_t one, uint32_t two)
    {
        const int32_t divisor = int32_t(two);
        if (divisor == 0 || (int32_t(one) == INT32_MIN && divisor == -1))
            return 0;
        return uint32_t(int32_t(one) / divisor);
    }

    // What is left over: Remainder(7, 3) is 1. With 0 as the divisor, all of it is left over
    inline uint32_t Remainder(uint32_t one, uint32_t two) { return one - Divide(one, two) * two; }

    // one / two for numbers that are never below 0 (divwu)
    inline uint32_t DivideUnsigned(uint32_t one, uint32_t two) { return two == 0 ? 0 : one / two; }
    inline uint32_t RemainderUnsigned(uint32_t one, uint32_t two) { return two == 0 ? one : one % two; }

    // Shifts to the left (slw): by 32 or more, nothing is left. On a PC, a shift by 32 would change nothing at all.
    // To the right: ShiftRight in objects/call_helpers.h
    inline uint32_t ShiftLeft(uint32_t value, uint32_t by) { return (by & 63) > 31 ? 0 : value << (by & 63); }
}
