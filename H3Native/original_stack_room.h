// Keeps the stack of the game as deep as the original functions make it.
//
// Every function of the game takes some room on the stack for itself, by moving the stack register r1 down. Our versions
// mostly don't need that. But some of the functions they call use what others have left there before (a mistake of the
// original that nobody noticed: they read a number that they never set). With another depth they would find something else
// there, and the game would go on differently than with the original.
//
// So we look into the original's own code, which is in the game's memory: how much room does it take? Before our version
// calls another function, r1 moves down by just as much:
//
//   OriginalStackRoom   finds the number in the original's code
//   ReserveStackRoom    notes it for the function that begins now
//   Call, GuestFrame    (guest_call.h) use it
//
// It is noted in the upper half of r1. The console's addresses have 32 bits, so the upper half of the register is never used.

#pragma once

#include "memory.h"  // H3Recomp's: GuestRef

#include <ppc_recomp_shared.h>

#include <cstdint>

namespace h3::native
{
    // How much room on the stack does the function at this address take? 0 = none
    inline uint32_t OriginalStackRoom(uint32_t address)
    {
        constexpr uint32_t kReturn = 0x4E800020;     // blr
        constexpr uint32_t kMoveFixed = 0x94210000;  // stwu r1,-size(r1): by a number that is in the instruction
        constexpr uint32_t kMoveBig = 0x7C21616E;    // stwux r1,r1,r12: by a larger one, which is in r12
        constexpr uint32_t kFirstInstructions = 40;  // it always happens at the beginning
        uint32_t r12 = 0;
        for (uint32_t i = 0; i < kFirstInstructions; ++i)
        {
            const uint32_t instruction = GuestRef<uint32_t>(address + i * 4), number = instruction & 0xFFFF;
            const uint32_t withSign = uint32_t(int32_t(int16_t(number)));
            switch (instruction & 0xFFFF0000)
            {
            case kMoveFixed:
                return 0u - withSign;
            case 0x39800000:  // li r12,number
                r12 = withSign;
                break;
            case 0x3D800000:  // lis r12,number
                r12 = number << 16;
                break;
            case 0x618C0000:  // ori r12,r12,number
                r12 |= number;
                break;
            }
            if (instruction == kMoveBig)
                return 0u - r12;
            // The end, or a jump that doesn't come back: the function takes none
            if (instruction == kReturn || (instruction & 0xFC000003) == 0x48000000)
                return 0;
        }
        return 0;
    }

    // Notes for the function that gets these registers how much room it has to leave
    inline void ReserveStackRoom(PPCContext& ctx, uint32_t room) { ctx.r1.u64 = uint64_t(room) << 32 | ctx.r1.u32; }
    // How much is noted, and not taken yet?
    inline uint32_t ReservedStackRoom(const PPCContext& ctx) { return uint32_t(ctx.r1.u64 >> 32); }
}
