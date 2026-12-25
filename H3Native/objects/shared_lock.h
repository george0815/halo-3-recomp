// The lock that protects what the game and the physics' threads share. A thread that has it already may take it again.
//
//   const uint32_t result = TakeSharedLock(ctx, base);   ...work...   GiveSharedLockBack(ctx, base, result);
//
// While a thread has it, the console doesn't let another one run on the same processor.

#pragma once

#include "objects/call_helpers.h"

#include <cstdint>

// The console's
PPC_EXTERN_FUNC(__imp__KeRaiseIrqlToDpcLevel);
PPC_EXTERN_FUNC(__imp__KeAcquireSpinLockAtRaisedIrql);
PPC_EXTERN_FUNC(__imp__KeReleaseSpinLockFromRaisedIrql);
PPC_EXTERN_FUNC(__imp__KfLowerIrql);

namespace h3::native::objects::call_helpers
{
    // The lock of the game and the physics. Other locks of this kind lie in what they protect
    inline constexpr uint32_t kSharedLock = 0x827CEBD8;
    // What a lock consists of, behind the lock itself: how often it was taken, by which thread, what to go back to afterwards
    inline constexpr uint32_t kLockCount = 4, kLockOwner = 8, kLockLevel = 12;

    // Gives what the last called function leaves in r3
    inline uint32_t TakeSharedLock(PPCContext& ctx, uint8_t* base, uint32_t lock = kSharedLock)
    {
        const uint32_t thread = ctx.r13.u32, level = Call(ctx, base, __imp__KeRaiseIrqlToDpcLevel);
        uint32_t result = level;
        if (Load32(lock + kLockCount) == 0 || Load32(lock + kLockOwner) != thread)
        {
            result = Call(ctx, base, __imp__KeAcquireSpinLockAtRaisedIrql, lock);
            Store32(lock + kLockOwner, thread);
            Store8(lock + kLockLevel, level);
        }
        Store32(lock + kLockCount, Load32(lock + kLockCount) + 1);
        return result;
    }

    // Gives what the last called function leaves in r3, or `result` when none was called
    inline uint32_t GiveSharedLockBack(PPCContext& ctx, uint8_t* base, uint32_t result, uint32_t lock = kSharedLock)
    {
        if (Load32(lock + kLockCount) == 0 || Load32(lock + kLockOwner) != ctx.r13.u32)
            return result;
        const uint32_t count = Load32(lock + kLockCount) - 1;
        Store32(lock + kLockCount, count);
        if (count != 0)
            return result;  // it was taken more than once
        const uint32_t level = Load8(lock + kLockLevel);
        Store8(lock + kLockLevel, 0);
        Store32(lock + kLockOwner, 0);
        Call(ctx, base, __imp__KeReleaseSpinLockFromRaisedIrql, lock);
        return Call(ctx, base, __imp__KfLowerIrql, level);
    }
}
