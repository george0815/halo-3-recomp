// Places and directions: three floats in the game's memory, x, y and z.

#pragma once

#include "objects/call_helpers.h"

#include <cstdint>

namespace h3::native::cseries::vectors
{
    struct Vector
    {
        double x, y, z;
    };

    inline Vector ReadVector(uint32_t from)
    {
        using objects::call_helpers::Real;
        return { Real(from), Real(from + 4), Real(from + 8) };
    }

    inline void WriteVector(uint32_t to, const Vector& value)
    {
        using objects::call_helpers::StoreFloat;
        StoreFloat(to, value.x);
        StoreFloat(to + 4, value.y);
        StoreFloat(to + 8, value.z);
    }

    // The direction at right angles to two others. The second product of each number is rounded alone, as the console did it
    inline Vector Cross(const Vector& a, const Vector& b)
    {
        using objects::Single;
        return { Single(a.y * b.z - Single(a.z * b.y)), Single(a.z * b.x - Single(a.x * b.z)), Single(a.x * b.y - Single(a.y * b.x)) };
    }
}
