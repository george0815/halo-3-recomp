// Compares our versions of the game's functions with the originals while the game runs. See live_check.cpp.

#pragma once

#include <cstdint>

namespace h3::native::live
{
    // Whether H3_LIVE_CHECK is set
    bool On();

    // The four steps of a comparison (missed_stores.h says what each is for; there they are for recorded calls)
    bool BeginBody();
    void EndBody(uint32_t stackPointer);
    bool BeginOriginal();
    bool EndOriginal(const char* name, uint32_t stackPointer, bool (*covered)(const void* stores, uint32_t address),
        const void* stores);
}
