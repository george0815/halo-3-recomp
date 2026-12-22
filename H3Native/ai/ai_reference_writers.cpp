// Going through squads that a script names.
//
// In a script the word "ai" can mean different things: a squad, a whole group of squads, one part of an objective. The
// upper three bits of such a number say which; the rest says which one.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::cseries::StoreOverlay;

    constexpr uint32_t kDataOffset = 68;   // data array: the elements
    constexpr uint32_t kAiGlobals = 112;   // TLS 112: byte +1 = AI enabled
    constexpr uint32_t kGroups = 324;      // TLS 324: 36-byte squad groups (+4 child, +8 the squad index)
    constexpr uint32_t kCells = 368;       // TLS 368: 10-byte elements (s16 +4)

    constexpr uint32_t kScenario = 0x827CFF08;  // the level's definition (the "scenario")

    constexpr uint32_t kNoSpawn = 8191;            // the 13-bit field's "none"
    constexpr uint32_t kMaxChainSteps = 0x10000;   // a longer child chain is stale (declined)
}

// Begins to go through all squads that are meant.
//   In:  r3 what is meant (an "ai" number); r4 cursor {+0 to +16 where we are in the groups, +20 group, +28 squad,
//        +32 and
//        +34 task and objective}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(825061D8, ai_reference_iterator_new, {
    uint32_t reference = ctx.r3.u32, iterator = ctx.r4.u32;
    StoreOverlay memory(stores);
    // What the original function leaves on the stack
    memory.Store32(ctx.r1.u32 - 16, uint32_t(ctx.r30.u64 >> 32));
    memory.Store32(ctx.r1.u32 - 12, ctx.r30.u32);
    memory.Store32(ctx.r1.u32 - 8, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(ctx.r1.u32 - 4, ctx.r31.u32);
    uint32_t tls = objects::Load32(ctx.r13.u32);
    uint32_t ai = memory.Load32(tls + kAiGlobals);
    // Unless something is found
    memory.Store16(iterator + 34, 0xFFFF);
    memory.Store16(iterator + 32, 0xFFFF);
    memory.Store8(iterator + 36, 0);
    memory.Store32(iterator + 20, 0xFFFFFFFF);
    memory.Store32(iterator + 28, 0xFFFFFFFF);
    // The AI is off
    if (memory.Load8(ai + 1) == 0)
        return reference;
    uint32_t kind = reference >> 29;
    // 1: one squad
    if (kind == 1)
    {
        int32_t index = int16_t(reference);
        if (index < 0 || index >= int32_t(memory.Load32(memory.Load32(kScenario) + 908)))
            return reference;
        memory.Store32(iterator + 20, 0xFFFFFFFF);
        memory.Store32(iterator + 28, uint32_t(index));
        return reference;
    }
    // 2: a group of squads. A group can have others in it: go down to the first one that has none
    if (kind == 2)
    {
        // The number of the group must be one that the level has
        uint32_t index = reference & 0xFFFF;
        if (int32_t(index) >= int32_t(memory.Load32(memory.Load32(kScenario) + 896)))
            return reference;
        memory.Store32(iterator + 20, index);
        uint32_t group = memory.Load32(memory.Load32(tls + kGroups) + kDataOffset) + index * 36;
        // Nothing is chosen in the group yet
        memory.Store32(iterator + 16, 0xFFFFFFFF);
        memory.Store32(iterator + 8, 0xFFFFFFFF);
        memory.Store32(iterator + 0, group);
        memory.Store32(iterator + 4, group);
        // A group can have groups in it: go down to the deepest first one
        uint32_t child = memory.Load32(group + 4);
        for (uint32_t steps = 0; child != 0xFFFFFFFF; steps++)
        {
            if (steps >= kMaxChainSteps)
                return std::nullopt;
            group = memory.Load32(memory.Load32(tls + kGroups) + kDataOffset) + (child & 0xFFFF) * 36;
            memory.Store32(iterator + 0, group);
            child = memory.Load32(group + 4);
        }
        // And begin with its first squad
        memory.Store32(iterator + 12, memory.Load32(memory.Load32(iterator + 0) + 8));
        return reference;
    }
    if (kind != 5)
        return reference;
    // 5: an objective, and maybe one of its tasks
    int32_t cell = int16_t(reference);
    uint32_t spawn = (uint32_t(int32_t(reference) >> 16)) & 0x1FFF;
    if (cell < 0)
        return reference;
    uint32_t scenario = memory.Load32(kScenario);
    if (cell >= int32_t(memory.Load32(scenario + 1820)))
        return scenario;
    // The objective knows its first squad
    uint32_t element = memory.Load32(memory.Load32(tls + kCells) + kDataOffset) + ((uint32_t(cell) & 0xFFFF) * 5) * 2;
    // Is a task named, too? Then the objective must have it
    if (spawn != kNoSpawn)
    {
        uint32_t block = memory.Load32(scenario + 1824) + uint32_t(cell) * 20;
        if (int32_t(spawn) >= int32_t(memory.Load32(block + 8)))
            return scenario;
    }
    // Begin with the first squad, and remember which task and which objective are wanted
    memory.Store32(iterator + 20, 0xFFFFFFFF);
    memory.Store32(iterator + 28, uint32_t(int32_t(int16_t(memory.Load16(element + 4)))));
    memory.Store16(iterator + 32, spawn == kNoSpawn ? 0xFFFF : uint16_t(spawn));
    memory.Store16(iterator + 34, uint16_t(cell));
    memory.Store8(iterator + 36, 0);
    return scenario;
})
