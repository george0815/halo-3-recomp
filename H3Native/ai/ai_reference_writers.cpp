// Going through squads that a script names.
//
// In a script the word "ai" can mean different things: a squad, a whole group of squads, one part of an objective. The
// upper three bits of such a number say which; the rest says which one.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"

#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using namespace h3::native::vars;

    constexpr uint32_t kDataOffset = 68;   // data array: the elements
    constexpr uint32_t kAiGlobals = 112;   // TLS 112: byte +1 = AI enabled
    constexpr uint32_t kGroups = 324;      // TLS 324: 36-byte squad groups (+4 child, +8 the squad index)
    constexpr uint32_t kCells = 368;       // TLS 368: 10-byte elements (s16 +4)

    constexpr uint32_t kNoSpawn = 8191;            // the 13-bit field's "none"
}

// Begins to go through all squads that are meant.
//   In:  r3 what is meant (an "ai" number); r4 cursor {+0 to +16 where we are in the groups, +20 group, +28 squad,
//        +32 and
//        +34 task and objective}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_INT(825061D8, ai_reference_iterator_new, {
    const uint32_t reference = ctx.r3.u32, iterator = ctx.r4.u32;
    // The original leaves this on the stack too
    Store32(ctx.r1.u32 - 16, uint32_t(ctx.r30.u64 >> 32));
    Store32(ctx.r1.u32 - 12, ctx.r30.u32);
    Store32(ctx.r1.u32 - 8, uint32_t(ctx.r31.u64 >> 32));
    Store32(ctx.r1.u32 - 4, ctx.r31.u32);
    const uint32_t tls = Load32(ctx.r13.u32);
    const uint32_t ai = Load32(tls + kAiGlobals);
    // Unless something is found
    Store16(iterator + 34, 0xFFFF);
    Store16(iterator + 32, 0xFFFF);
    Store8(iterator + 36, 0);
    Store32(iterator + 20, 0xFFFFFFFF);
    Store32(iterator + 28, 0xFFFFFFFF);
    // The AI is off
    if (Load8(ai + 1) == 0)
        return reference;
    const uint32_t kind = reference >> 29;
    // 1: one squad
    if (kind == 1)
    {
        int32_t index = int16_t(reference);
        if (index < 0 || index >= int32_t(Load32(Load32(kScenario) + 908)))
            return reference;
        Store32(iterator + 20, 0xFFFFFFFF);
        Store32(iterator + 28, uint32_t(index));
        return reference;
    }
    // 2: a group of squads. A group can have others in it: go down to the first one that has none
    if (kind == 2)
    {
        // The number of the group must be one that the level has
        uint32_t index = reference & 0xFFFF;
        if (int32_t(index) >= int32_t(Load32(Load32(kScenario) + 896)))
            return reference;
        Store32(iterator + 20, index);
        uint32_t group = Load32(Load32(tls + kGroups) + kDataOffset) + index * 36;
        // Nothing is chosen in the group yet
        Store32(iterator + 16, 0xFFFFFFFF);
        Store32(iterator + 8, 0xFFFFFFFF);
        Store32(iterator + 0, group);
        Store32(iterator + 4, group);
        // A group can have groups in it: go down to the deepest first one
        uint32_t child = Load32(group + 4);
        while (child != 0xFFFFFFFF)
        {
            group = Load32(Load32(tls + kGroups) + kDataOffset) + (child & 0xFFFF) * 36;
            Store32(iterator + 0, group);
            child = Load32(group + 4);
        }
        // And begin with its first squad
        Store32(iterator + 12, Load32(Load32(iterator + 0) + 8));
        return reference;
    }
    if (kind != 5)
        return reference;
    // 5: an objective, and maybe one of its tasks
    const int32_t cell = int16_t(reference);
    const uint32_t spawn = (uint32_t(int32_t(reference) >> 16)) & 0x1FFF;
    if (cell < 0)
        return reference;
    const uint32_t scenario = Load32(kScenario);
    if (cell >= int32_t(Load32(scenario + 1820)))
        return scenario;
    // The objective knows its first squad
    const uint32_t element = Load32(Load32(tls + kCells) + kDataOffset) + ((uint32_t(cell) & 0xFFFF) * 5) * 2;
    // Is a task named, too? Then the objective must have it
    if (spawn != kNoSpawn)
    {
        const uint32_t block = Load32(scenario + 1824) + uint32_t(cell) * 20;
        if (int32_t(spawn) >= int32_t(Load32(block + 8)))
            return scenario;
    }
    // Begin with the first squad, and remember which task and which objective are wanted
    Store32(iterator + 20, 0xFFFFFFFF);
    Store32(iterator + 28, uint32_t(int32_t(int16_t(Load16(element + 4)))));
    Store16(iterator + 32, spawn == kNoSpawn ? 0xFFFF : uint16_t(spawn));
    Store16(iterator + 34, uint16_t(cell));
    Store8(iterator + 36, 0);
    return scenario;
})
