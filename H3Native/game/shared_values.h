// The values that all consoles of a session share: the map, the rules, the players, how far the search for others is, ... The host sets
// them, and the others get them over the network. If another console wants something else, it asks the host for it.
//
// Every shared value is an object in the memory:
//   +0   its functions; the first one hears of changes
//   +24  (16 bytes) which consoles have the newest value
//   +40  bits: 1 = it is set, 2 = this console has asked the host for something else (see kIsSet, kIsAskedFor)
//   +44  the value itself (some begin at +48), and behind it what this console would like to have
#pragma once

#include "game_function.h"
#include "objects/call_helpers.h"

#include <cstdint>

H3_GAME_FUNCTION(8258E090, memory_copy);

namespace h3::native::shared_values
{
    constexpr uint32_t kWhoHasIt = 24, kWhoHasItBytes = 16, kBits = 40;
    constexpr uint32_t kIsSet = 1, kIsAskedFor = 2;

    // Is this another value than the one that is set? `at` says where in the object the value lies.
    inline bool IsNew(uint32_t shared, uint32_t at, uint32_t newValue, uint32_t bytes)
    {
        return objects::call_helpers::CompareBytes(newValue, shared + at, bytes) != 0
            || (objects::Load32(shared + kBits) & kIsSet) == 0;
    }

    // Notes that a new value is set and that no console has it yet.
    inline void NoteNewValue(uint32_t shared)
    {
        objects::call_helpers::Store32(shared + kBits, objects::Load32(shared + kBits) | kIsSet);
        objects::call_helpers::SetToZero(shared + kWhoHasIt, kWhoHasItBytes);
    }

    // What the host does to set a value: nothing if it is the old one; else it keeps the new one, and all others will get it. Always
    // gives back 1.
    inline uint32_t Set(PPCContext& ctx, uint8_t* base, uint32_t shared, uint32_t at, uint32_t newValue, uint32_t bytes)
    {
        if (!IsNew(shared, at, newValue, bytes))
            return 1;
        Call(ctx, base, memory_copy, shared + at, newValue, bytes);
        NoteNewValue(shared);
        // The value's first function hears of the change
        objects::call_helpers::CallMethod(ctx, base, shared, 0);
        return 1;
    }
}
