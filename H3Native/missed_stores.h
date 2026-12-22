// Finds out whether a version of ours has forgotten to store something.
//
// The check in replace.h compares the stores that we have noted. But it can't see what we haven't noted. So here
// the whole memory of the game is watched, with a copy of every page (piece of memory) that is changed:
//
//   1. Our version runs. What the functions that it calls have stored is noted, and taken back.
//   2. The original runs on the same memory. Every byte that it has changed has to be one that we have noted, or that the
//      called functions have stored, and the other way round.
// Meanwhile all other functions run as originals: otherwise each check would start others, without end.
//
// It doesn't see: when a value is stored that was there already, and what goes on the original's own part of the
// stack.

#pragma once

#include <cstdint>

namespace h3::native
{
    // Turns it on. Only for playing back recorded calls (on Linux, and with one thread)
    void EnableMissedStores();

    // Around our version: Begin returns false when a check is going on already, or when checks are off; End
    // undoes what the called functions have stored
    bool BeginBody();
    void EndBody(uint32_t stackPointer);

    // Around the original, afterwards: End returns whether both have stored the same. The first difference is
    // printed with the name. "covered" says whether one of our stores is for this address
    bool BeginOriginal();
    bool EndOriginal(const char* name, uint32_t stackPointer, bool (*covered)(const void* stores, uint32_t address),
        const void* stores);
}
