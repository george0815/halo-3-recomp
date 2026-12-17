// AI-range reference iterators (docs/ROADMAP.md 6.4; address 825061D8):
// an AI reference (kind in the top three bits: 1 a squad index, 2 a squad
// group descended to its last child, 5 a squad cell / spawn point pair)
// unpacked into an iterator, decompiled as H3_REPLACE_STORES (replace.h).
// No float, no calls; the original saves r30 / r31 to the red zone
// (recorded). Reads that follow a store go through a StoreOverlay. Names
// are guesses ("name unconfirmed").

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

    // lis -32131 (0x827D0000) - 248 = 0x827CFF08: the scenario pointer
    // (+896 group count, +908 squad count, +1820 / +1824 a 20-byte block
    // with its count +8).
    constexpr uint32_t kScenario = 0x827CFF08;

    constexpr uint32_t kNoSpawn = 8191;            // the 13-bit field's "none"
    constexpr uint32_t kMaxChainSteps = 0x10000;   // a longer child chain is stale (declined)
}

// ai_reference_iterator_new(r3 reference, r4 iterator) -> r3 as it came,
// or the scenario pointer on the kind-5 path once it has read it (the
// original loads it into r3): std r30 / r31 at -16 / -8 (recorded);
// iterator u16 +34 / +32 = NONE, byte +36 = 0, +20 / +28 = NONE; AI off
// (TLS 112 byte +1) -> done. Kind 1: s16 index in [0, +908) -> +20 =
// NONE, +28 = index. Kind 2: index = low half below +896 -> +20 = index,
// +16 / +8 = NONE, +0 / +4 = the group, +0 descends each +4 child to the
// last; +12 = (+0) +8. Kind 5: s16 cell in [0, +1820), spawn = bits
// 16..28 (8191 = none, else below block (+1824 + 20 cell) +8) -> +20 =
// NONE, +28 = s16 (cell element +4), u16 +32 = spawn (8191 -> NONE), +34 =
// cell, byte +36 = 0 (name unconfirmed).
H3_REPLACE_STORES(825061D8, ai_reference_iterator_new, {
    uint32_t reference = ctx.r3.u32, iterator = ctx.r4.u32;
    StoreOverlay memory(stores);
    memory.Store32(ctx.r1.u32 - 16, uint32_t(ctx.r30.u64 >> 32));
    memory.Store32(ctx.r1.u32 - 12, ctx.r30.u32);
    memory.Store32(ctx.r1.u32 - 8, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(ctx.r1.u32 - 4, ctx.r31.u32);
    uint32_t tls = objects::Load32(ctx.r13.u32);
    uint32_t ai = memory.Load32(tls + kAiGlobals);
    memory.Store16(iterator + 34, 0xFFFF);
    memory.Store16(iterator + 32, 0xFFFF);
    memory.Store8(iterator + 36, 0);
    memory.Store32(iterator + 20, 0xFFFFFFFF);
    memory.Store32(iterator + 28, 0xFFFFFFFF);
    if (memory.Load8(ai + 1) == 0)
        return reference;
    uint32_t kind = reference >> 29;
    if (kind == 1)
    {
        int32_t index = int16_t(reference);
        if (index < 0 || index >= int32_t(memory.Load32(memory.Load32(kScenario) + 908)))
            return reference;
        memory.Store32(iterator + 20, 0xFFFFFFFF);
        memory.Store32(iterator + 28, uint32_t(index));
        return reference;
    }
    if (kind == 2)
    {
        uint32_t index = reference & 0xFFFF;
        if (int32_t(index) >= int32_t(memory.Load32(memory.Load32(kScenario) + 896)))
            return reference;
        memory.Store32(iterator + 20, index);
        uint32_t group = memory.Load32(memory.Load32(tls + kGroups) + kDataOffset) + index * 36;
        memory.Store32(iterator + 16, 0xFFFFFFFF);
        memory.Store32(iterator + 8, 0xFFFFFFFF);
        memory.Store32(iterator + 0, group);
        memory.Store32(iterator + 4, group);
        uint32_t child = memory.Load32(group + 4);
        for (uint32_t steps = 0; child != 0xFFFFFFFF; steps++)
        {
            if (steps >= kMaxChainSteps)
                return std::nullopt;
            group = memory.Load32(memory.Load32(tls + kGroups) + kDataOffset) + (child & 0xFFFF) * 36;
            memory.Store32(iterator + 0, group);
            child = memory.Load32(group + 4);
        }
        memory.Store32(iterator + 12, memory.Load32(memory.Load32(iterator + 0) + 8));
        return reference;
    }
    if (kind != 5)
        return reference;
    int32_t cell = int16_t(reference);
    uint32_t spawn = (uint32_t(int32_t(reference) >> 16)) & 0x1FFF;
    if (cell < 0)
        return reference;
    uint32_t scenario = memory.Load32(kScenario);
    if (cell >= int32_t(memory.Load32(scenario + 1820)))
        return scenario;
    uint32_t element = memory.Load32(memory.Load32(tls + kCells) + kDataOffset) + ((uint32_t(cell) & 0xFFFF) * 5) * 2;
    if (spawn != kNoSpawn)
    {
        uint32_t block = memory.Load32(scenario + 1824) + uint32_t(cell) * 20;
        if (int32_t(spawn) >= int32_t(memory.Load32(block + 8)))
            return scenario;
    }
    memory.Store32(iterator + 20, 0xFFFFFFFF);
    memory.Store32(iterator + 28, uint32_t(int32_t(int16_t(memory.Load16(element + 4)))));
    memory.Store16(iterator + 32, spawn == kNoSpawn ? 0xFFFF : uint16_t(spawn));
    memory.Store16(iterator + 34, uint16_t(cell));
    memory.Store8(iterator + 36, 0);
    return scenario;
})
