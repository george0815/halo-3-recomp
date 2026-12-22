// Flags in a table of things that a level needs. What was needed before already doesn't have to be done again.
//
// The table has groups, and each group a number of items. The table grows in steps; for each step a mark says where it
// began.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/call_frame.h"
#include "cseries/store_overlay.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace cseries = h3::native::cseries;
    using cseries::StoreOverlay;

    constexpr uint32_t kTables = 0x82761558;  // what a level needs: groups of 16 bytes, and their items
    constexpr uint32_t kLevel = 0x82745D38;  // how many steps the level was loaded in so far
    constexpr uint32_t kMarks = 0x827E88B8;  // how far the table went at the end of each step, 18 bytes for each
    constexpr uint32_t kSingleCount = kTables + 103438;
    constexpr uint32_t kSingles = kTables + 103440;
}

// Goes through all groups that were added in this step, and sets or clears their flag by whether the first step had
// the same.
//   Out: r3 is what the original leaves there
// (name unconfirmed: which table it is isn't known)
H3_REPLACE_STORES(8257F340, table_shared_flags_update, {
    StoreOverlay memory(stores);
    // What the original function leaves on the stack
    cseries::SaveRegisters(memory, ctx, 24);
    // How far did the first step go?
    uint32_t level = memory.Load32(kLevel), result = ctx.r3.u32, marks = kMarks + level * 18;
    uint32_t end = memory.Load16(kTables + 2), known = level != 0 ? memory.Load16(kMarks + 18) : end;
    for (uint32_t i = memory.Load16(marks); i < end; i++)
    {
        uint32_t group = kTables + 4 + i * 16;
        bool found = false;
        bool flagged = false;
        if (memory.Load16(group + 8) != 0)
        {
            // Look for the first item in all groups of the first step
            uint32_t wanted = memory.Load32(kTables + 12296 + memory.Load32(group + 4) * 88 + 76);
            for (result = 0; result < known && !found; result++)
            {
                uint32_t other = kTables + 4 + result * 16, count = memory.Load16(other + 8), first = memory.Load32(other + 4);
                if (int32_t(first) >= int32_t(first + count))
                    continue;
                for (uint32_t k = 0; k < count && !found; k++)
                {
                    found = memory.Load32(kTables + 12372 + (first + k) * 88) == wanted;
                    flagged = (memory.Load16(other) & 1) != 0;
                }
            }
        }
        // Found, and that group has the flag: then this one, too
        uint16_t flags = memory.Load16(group);
        memory.Store16(group, uint16_t(found && flagged ? flags | 1 : flags & ~1));
    }
    // The same for those that aren't in groups; here the flag is only cleared
    uint32_t singles = memory.Load16(kSingleCount), knownSingles = level != 0 ? memory.Load16(kMarks + 24) : singles;
    for (uint32_t i = memory.Load16(marks + 6); i < singles; i++)
    {
        uint32_t entry = kSingles + i * 16;
        // Is it one of those that were known before? (+2 is its number)
        bool found = false;
        for (uint32_t j = 0; j < knownSingles && !found; j++)
            found = memory.Load16(kSingles + j * 16 + 2) == memory.Load16(entry + 2);
        if (!found)
            memory.Store16(entry, uint16_t(memory.Load16(entry) & ~1));
    }
    return result;
})
