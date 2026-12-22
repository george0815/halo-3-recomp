// Reading from the physics engine's records, and going through the parts of a model.
//
// A model is made of regions (head, arm...), each region has several looks (permutations: whole, damaged), and each look
// has one or more shapes.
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
    using objects::FloatRegisterBits;
    using h3::native::cseries::StoreOverlay;

    constexpr uint32_t kVectorZero = 0x8203AA90;  // (0, 0, 0)

    constexpr uint32_t kStaticKind = 7;  // 8209CE30: byte +168

    // More than this can't be right: then the original function handles it
    constexpr int32_t kMaxRegions = 0x10000;
}

// Gives how fast a part of a physics body moves.
//   In:  r3 body {+32 parts, 72 bytes each}; r4 which part; r5 where to put it (x, y, z)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8209CE30, physics_body_part_get_velocity, {
    uint32_t out = ctx.r5.u32;
    // 72 = 9 * 8
    uint32_t nine = ((ctx.r4.u32 << 3) & 0xFFFFFFF8) + ctx.r4.u32;
    uint32_t body = ((nine << 3) & 0xFFFFFFF8) + objects::Load32(ctx.r3.u32 + 32);
    uint32_t record = objects::Load32(body + 64);
    // This kind never moves
    if (objects::Load8(record + 168) == kStaticKind)
    {
        for (uint32_t i = 0; i < 3; i++)
            stores.Store32(out + 4 * i, objects::Load32(kVectorZero + 4 * i));
        return ctx.r3.u32;
    }
    // Else hand out what the physics says: x, y and z
    uint32_t z = FloatRegisterBits(objects::Load32(record + 392));
    uint32_t y = FloatRegisterBits(objects::Load32(record + 388));
    uint32_t x = FloatRegisterBits(objects::Load32(record + 384));
    stores.Store32(out + 0, x);
    stores.Store32(out + 8, z);
    stores.Store32(out + 4, y);
    return ctx.r3.u32;
})

// Goes on to the next shape of a model, for the looks that an object has now.
//   In:  r3 cursor {+0 model, +4 the look of each region (one byte each), +20 where we are, +24 the shape}
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(8209F9D0, model_section_iterator_next, {
    uint32_t iterator = ctx.r3.u32;
    uint32_t model = objects::Load32(iterator + 0);
    int32_t region = -1;
    uint32_t permutationByte = 0, permutation = 0, section = 0;
    bool found = false;
    // Is there another shape of the same look?
    if (objects::Load32(iterator + 20) != 0xFFFFFFFF)
    {
        // Where we are: region (part of the body), look, shape
        region = objects::Load8(iterator + 20);
        permutationByte = objects::Load8(iterator + 21);
        uint32_t current = objects::Load8(iterator + 22);
        uint32_t regions = objects::Load32(model + 36) + (uint32_t(region) << 4);
        uint32_t entry = objects::Load32(regions + 8) + (((permutationByte * 5) << 3) & 0xFFFFFFF8);
        // There is one more
        if (entry != 0 && int32_t(current + 1) < int32_t(objects::Load32(entry + 4)))
        {
            permutation = entry;
            section = current + 1;
            found = true;
        }
    }
    // Else on to the next region
    if (!found)
    {
        int32_t count = int32_t(objects::Load32(model + 32));
        if (count > kMaxRegions)
            return std::nullopt;
        for (;;)
        {
            region = region == -1 ? 0 : region + 1;
            if (region >= count)
                break;
            uint32_t regionEntry = objects::Load32(model + 36) + ((uint32_t(region) << 4) & 0xFFFFFFF0);
            // Which look does it have now?
            int32_t index = int8_t(objects::Load8(iterator + 4 + uint32_t(region)));
            if (index < 0 || index >= int32_t(objects::Load32(regionEntry + 4)))
                continue;
            uint32_t entry = objects::Load32(regionEntry + 8) + (((uint32_t(index) * 5) << 3) & 0xFFFFFFF8);
            // This look has no shape
            if (int32_t(objects::Load32(entry + 4)) <= 0)
                continue;
            permutationByte = uint32_t(index);
            permutation = entry;
            section = 0;
            found = true;
            break;
        }
    }
    // At the end: note that, so that the next call finds nothing either
    if (!found)
    {
        stores.Store32(iterator + 20, 0xFFFFFFFF);
        stores.Store32(iterator + 24, 0);
        return 0u;
    }
    // Note where we are: region, look and shape, one byte each, and which material
    uint32_t address = section * 100 + objects::Load32(permutation + 8);
    uint32_t key = (uint32_t(region) << 8) | (permutationByte & 0xFF);
    key = (key << 8) | (section & 0xFF);
    key = (key << 8) | (uint32_t(int32_t(objects::LoadS16(address))) & 0xFF);
    stores.Store32(iterator + 24, address + 4);
    stores.Store32(iterator + 20, key);
    return address + 4 != 0 ? 1u : 0u;
})

// Copies from the physics engine where a part of a body is, how fast it moves and how fast it turns.
//   In:  r3 body {+32 parts, 72 bytes each: +28 place, +40 velocity, +52 how it turns, +64 the engine's record}; r4
//        which
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(820E9AD8, body_store_positions, {
    uint32_t sp = ctx.r1.u32, frame = sp - 144;
    StoreOverlay memory(stores);
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    uint32_t nine = ((ctx.r4.u32 << 3) & 0xFFFFFFF8) + ctx.r4.u32;
    uint32_t body = ((nine << 3) & 0xFFFFFFF8) + memory.Load32(ctx.r3.u32 + 32);
    uint32_t record = memory.Load32(body + 64);
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(frame + 80 + 4 * i, FloatRegisterBits(memory.Load32(record + 224 + 4 * i)));
    // Kind 7 never moves: then 0
    auto position = [&](uint32_t out, uint32_t first) {
        uint32_t at = memory.Load32(body + 64);
        if (memory.Load8(at + 168) == kStaticKind)
        {
            for (uint32_t i = 0; i < 3; i++)
                memory.Store32(out + 4 * i, memory.Load32(kVectorZero + 4 * i));
            return;
        }
        // Else the three numbers are in the body, one after another
        uint32_t z = FloatRegisterBits(memory.Load32(at + first + 8));
        uint32_t y = FloatRegisterBits(memory.Load32(at + first + 4));
        uint32_t x = FloatRegisterBits(memory.Load32(at + first + 0));
        memory.Store32(out + 0, x);
        memory.Store32(out + 8, z);
        memory.Store32(out + 4, y);
    };
    position(frame + 96, 384);
    position(frame + 112, 400);
    // And into the game's own record
    uint32_t words[9];
    for (uint32_t i = 0; i < 9; i++)
        words[i] = memory.Load32(frame + 80 + 4 * i + (i >= 3 ? 4 : 0) + (i >= 6 ? 4 : 0));
    for (uint32_t i = 0; i < 9; i++)
        memory.Store32(body + 28 + 4 * i, words[i]);
    return words[5];
})
