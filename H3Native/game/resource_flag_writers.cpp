// Marks on the list of what is drawn in this picture.
//
// The list has parts, and each part some entries. It grows in steps; for each step the game notes how far the list went.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"

#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
}

// While more things are put on the list of what is drawn in this picture, goes through those of the last step, and lets those that were on the list
// from the beginning keep their mark (bit 1); all others lose it.
//   In:  nothing. The list has parts (16 bytes: {(2 bytes) bits, .., +4 their first entry, +8 (2 bytes) how many}), entries (88 bytes: {.., +76
//          which thing}) and single things (16 bytes: {(2 bytes) bits, (2 bytes) which one})
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed: what the mark is for isn't known)
H3_REPLACE_INT(8257F340, render_list_marks_update, {
    constexpr uint32_t kParts = kRenderObjects + 4, kEntries = kRenderObjects + 12296, kSingles = kRenderObjects + 103440, kPartBytes = 16,
                       kEntryBytes = 88, kIsMarked = 1;
    // How far the list went at the end of each step (18 bytes each): +0 the parts, +6 the single things
    const uint32_t level = Load32(kRenderListLevel), begins = kRenderListBegins + level * 18, first = kRenderListBegins + 18;
    const uint32_t parts = Load16(kRenderObjects + 2), oldParts = level != 0 ? Load16(first) : parts;
    for (uint32_t i = Load16(begins); i < parts; ++i)
    {
        const uint32_t part = kParts + i * kPartBytes;
        bool isFound = false, isMarked = false;
        if (Load16(part + 8) != 0)
        {
            // Was its first thing there in the first step, too?
            const uint32_t thingAt = kEntries + Load32(part + 4) * kEntryBytes + 76;
            for (uint32_t j = 0; j < oldParts && !isFound; ++j)
            {
                const uint32_t old = kParts + j * kPartBytes, entry = Load32(old + 4), end = entry + Load16(old + 8);
                for (uint32_t k = entry; int32_t(k) < int32_t(end) && !isFound; ++k)
                {
                    isFound = Load32(kEntries + k * kEntryBytes + 76) == Load32(thingAt);
                    isMarked = (Load16(old) & kIsMarked) != 0;
                }
            }
        }
        const uint32_t bits = Load16(part);
        Store16(part, isFound && isMarked ? bits | kIsMarked : bits & ~kIsMarked);
    }
    // Single things only lose it
    const uint32_t singles = Load16(kRenderObjects + 103438), oldSingles = level != 0 ? Load16(first + 6) : singles;
    for (uint32_t i = Load16(begins + 6); i < singles; ++i)
    {
        const uint32_t single = kSingles + i * kPartBytes;
        bool isFound = false;
        for (uint32_t j = 0; j < oldSingles && !isFound; ++j)
            isFound = Load16(kSingles + j * kPartBytes + 2) == Load16(single + 2);
        if (!isFound)
            Store16(single, Load16(single) & ~kIsMarked);
    }
    return ctx.r3.u32;
})
