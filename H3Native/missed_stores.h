// Compares ALL guest stores of an original with its replacement's
// (H3_CHECK_NATIVE in --replay-calls). GuestStores::Match compares the
// recorded stores, but a store the replacement never recorded shows nowhere
// unless the body asked to Watch its address, and what the body's callees
// store happens twice (in the body, then in the original). So here guest
// memory is write-protected, with a copy of each page that is written to:
//   1. the body runs; what its callees stored is noted and undone;
//   2. the original runs on the same memory; every byte it changed must be a
//      recorded store's or the same byte the callees stored, and the other
//      way around.
// Replacements called meanwhile run their originals (ForceOriginal): nested
// checks double the work at every level, so recursive ones never ended.
//
// Not seen: stores of the value already there, and those to the original's
// own stack frame or its arguments' home area (sp + 16 to + 80).

#pragma once

#include <cstdint>

namespace h3::native
{
    // Turns it on (the replay's child process; Linux only, and only with one
    // guest thread running).
    void EnableMissedStores();

    // Around the body: Begin returns false if a check is under way already or
    // they are off; End undoes the callees' stores.
    bool BeginBody();
    void EndBody(uint32_t stackPointer);

    // Around the original (after its body): End returns whether the stores
    // agree; the first that doesn't goes to stderr as name's. covered:
    // whether a recorded store writes the address.
    bool BeginOriginal();
    bool EndOriginal(const char* name, uint32_t stackPointer, bool (*covered)(const void* stores, uint32_t address),
        const void* stores);
}
