// The game's fast way to copy memory, and writing a text with values into memory.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

PPC_EXTERN_FUNC(sub_8258EE78);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::Call;
    using h3::native::objects::Load8;
}

// Copies memory. The original looks for the fastest way, 128 bytes at a time where that is possible; what comes out is the same.
//   In:  r3 to where; r4 from where; r5 how many bytes. Both pieces must not share memory
//   Out: r3 = to where
// (name unconfirmed)
H3_REPLACE_INT(820817B0, memory_copy_fast, {
    const uint32_t to = ctx.r3.u32, from = ctx.r4.u32, count = ctx.r5.u32;
    uint32_t i = 0;
    // 8 bytes at a time, and then the rest
    for (; count - i >= 8; i += 8)
        Store64(to + i, Load64(from + i));
    for (; i < count; ++i)
        Store8(to + i, Load8(from + i));
    return to;
})

// Writes a text with values into memory of a certain size, with the usual language settings.
//   In:  r3 to where; r4 how many letters fit; r5 the pattern (such as "%d points"); r6 the values
//   Out: r3 = how many letters, or -1 if it didn't fit
// (name unconfirmed)
H3_REPLACE_INT(82082370, text_format_values, {
    constexpr uint32_t kUsualLanguage = 0;
    return Call(ctx, base, sub_8258EE78, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, kUsualLanguage, ctx.r6.u32);
})
