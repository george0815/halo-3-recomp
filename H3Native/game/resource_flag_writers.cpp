// Flags of table entries set by comparing them with others (docs/ROADMAP.md
// 6.4; address 8257), decompiled as H3_REPLACE_STORES (replace.h). Reads
// that follow a store go through a StoreOverlay. Names are guesses ("name
// unconfirmed").

#include "cseries/call_frame.h"
#include "cseries/store_overlay.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace cseries = h3::native::cseries;
    using cseries::StoreOverlay;

    // lis -32138 (0x82760000) + 5464: u16 +2 groups of 16 bytes (+4: u16
    // flags, +8 first item, u16 +12 items), 88-byte items at +12296, u16
    // +103438 single entries of 16 bytes at +103440; lis -32140 + 23864 the
    // level of 18-byte marks at lis -32129 - 30536.
    constexpr uint32_t kTables = 0x82761558;
    constexpr uint32_t kLevel = 0x82745D38;
    constexpr uint32_t kMarks = 0x827E88B8;
    constexpr uint32_t kSingleCount = kTables + 103438;
    constexpr uint32_t kSingles = kTables + 103440;
}

// table_shared_flags_update() -> how many groups the last search passed,
// or r3 as it came: each group added since the current level's mark has
// flag bit 0 when its first item's word +76 is also an item's of a group
// with the bit, of the first level's; single entries lose theirs unless
// their u16 +2 is one of the first level's. r24-r31 and LR recorded, no
// frame (name unconfirmed).
H3_REPLACE_STORES(8257F340, table_shared_flags_update, {
    StoreOverlay memory(stores);
    cseries::SaveRegisters(memory, ctx, 24);
    uint32_t level = memory.Load32(kLevel), result = ctx.r3.u32, marks = kMarks + level * 18;
    uint32_t end = memory.Load16(kTables + 2), known = level != 0 ? memory.Load16(kMarks + 18) : end;
    for (uint32_t i = memory.Load16(marks); i < end; i++)
    {
        uint32_t group = kTables + 4 + i * 16;
        bool found = false;
        bool flagged = false;
        if (memory.Load16(group + 8) != 0)
        {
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
        uint16_t flags = memory.Load16(group);
        memory.Store16(group, uint16_t(found && flagged ? flags | 1 : flags & ~1));
    }
    uint32_t singles = memory.Load16(kSingleCount), knownSingles = level != 0 ? memory.Load16(kMarks + 24) : singles;
    for (uint32_t i = memory.Load16(marks + 6); i < singles; i++)
    {
        uint32_t entry = kSingles + i * 16;
        bool found = false;
        for (uint32_t j = 0; j < knownSingles && !found; j++)
            found = memory.Load16(kSingles + j * 16 + 2) == memory.Load16(entry + 2);
        if (!found)
            memory.Store16(entry, uint16_t(memory.Load16(entry) & ~1));
    }
    return result;
})
