// Files that users have stored on the console (films, changed maps, rules, pictures ..). Each user has a catalogue with an entry for each file.
//
// The files are worked on by other threads, too. So whoever looks at the catalogues first takes their lock, and gives it back afterwards:
//     TakeCatalogues(ctx, base);
//     ..
//     ReleaseCatalogues(ctx, base);

#pragma once

#include "cseries/atomics.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "types/variables_program.h"

#include <cstdint>

PPC_EXTERN_FUNC(sub_820846A8);  // lock_take
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);  // the console's own

namespace h3::native::cache::stored_file
{
    // An entry (576 bytes) {(2 bytes) a number, .., +4 its marks, +8 its kind, +12 the catalogue it belongs to, +16 the head of the file
    // (248 bytes), .., +264 what the console says about the file (308 bytes): {.., +8 the name that users see}, .., +528 the name of the
    // file while it is open}
    constexpr uint32_t kEntrySize = 576, kMarks = 4, kKind = 8, kCatalogue = 12, kHead = 16;
    // A catalogue has one entry in itself, outside of its table: it stands for a file that is being taken away
    constexpr uint32_t kOwnEntry = 16;

    enum Mark : uint32_t { kIsUsed = 1 << 0, kIsBroken = 1 << 1, kIsOpen = 1 << 2, kIsBusy = 1 << 3, kIsChecked = 1 << 4 };
    // The same marks by their numbers, for atomic_set_bit
    constexpr uint32_t kIsUsedBit = 0, kIsBrokenBit = 1, kIsOpenBit = 2, kIsBusyBit = 3, kIsCheckedBit = 4, kIsNewBit = 6;

    // Other threads change the marks. What is read of the entry after this is at least as new as they are
    inline uint32_t MarksOf(uint32_t entry)
    {
        const uint32_t marks = objects::Load32(entry + kMarks);
        cseries::atomics::Barrier();
        return marks;
    }

    // Does the entry stand for a file?
    inline bool IsUsed(uint32_t entry)
    {
        if ((MarksOf(entry) & kIsUsed) == 0)
            return false;
        const uint32_t catalogue = objects::Load32(entry + kCatalogue);
        // Only the catalogue's own entry has the number 0
        return catalogue != 0 && (objects::Load16(entry) != 0 || catalogue + kOwnEntry == entry);
    }

    // No other thread may change the catalogues from now on
    inline uint32_t TakeCatalogues(PPCContext& ctx, uint8_t* base)
    {
        constexpr uint32_t kLockNumber = 21;
        return Call(ctx, base, sub_820846A8, kLockNumber);
    }

    // Now others may again
    inline uint32_t ReleaseCatalogues(PPCContext& ctx, uint8_t* base)
    {
        cseries::atomics::Add(base, vars::kCatalogueLockDepth, -1);
        return Call(ctx, base, __imp__RtlLeaveCriticalSection, vars::kCatalogueLock);
    }
}
