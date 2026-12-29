// Reading from the physics engine's records, and going through the parts of a model.
//
// A model is made of regions (head, arm...), each region has several looks (permutations: whole, damaged), and each look
// has one or more shapes.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::FloatRegisterBits;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadS16;

    constexpr uint32_t kStaticKind = 7;  // 8209CE30: byte +168
}

// Gives how fast a part of a physics body moves.
//   In:  r3 body {+32 parts, 72 bytes each}; r4 which part; r5 where to put it (x, y, z)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8209CE30, physics_body_part_get_velocity, {
    const uint32_t out = ctx.r5.u32;
    // 72 = 9 * 8
    const uint32_t nine = ((ctx.r4.u32 << 3) & 0xFFFFFFF8) + ctx.r4.u32;
    const uint32_t body = ((nine << 3) & 0xFFFFFFF8) + Load32(ctx.r3.u32 + 32);
    const uint32_t record = Load32(body + 64);
    // This kind never moves
    if (Load8(record + 168) == kStaticKind)
    {
        for (uint32_t i = 0; i < 3; i++)
            Store32(out + 4 * i, Load32(kZeroVector + 4 * i));
        return ctx.r3.u32;
    }
    // Else hand out what the physics says: x, y and z
    const uint32_t z = FloatRegisterBits(Load32(record + 392));
    const uint32_t y = FloatRegisterBits(Load32(record + 388));
    const uint32_t x = FloatRegisterBits(Load32(record + 384));
    Store32(out + 0, x);
    Store32(out + 8, z);
    Store32(out + 4, y);
    return ctx.r3.u32;
})

// Goes on to the next shape of a model, for the looks that an object has now.
//   In:  r3 cursor {+0 model, +4 the look of each region (one byte each), +20 where we are, +24 the shape}
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(8209F9D0, model_section_iterator_next, {
    const uint32_t iterator = ctx.r3.u32;
    const uint32_t model = Load32(iterator + 0);
    int32_t region = -1;
    uint32_t permutationByte = 0, permutation = 0, section = 0;
    bool found = false;
    // Is there another shape of the same look?
    if (Load32(iterator + 20) != 0xFFFFFFFF)
    {
        // Where we are: region (part of the body), look, shape
        region = Load8(iterator + 20);
        permutationByte = Load8(iterator + 21);
        const uint32_t current = Load8(iterator + 22);
        const uint32_t regions = Load32(model + 36) + (uint32_t(region) << 4);
        uint32_t entry = Load32(regions + 8) + (((permutationByte * 5) << 3) & 0xFFFFFFF8);
        // There is one more
        if (entry != 0 && int32_t(current + 1) < int32_t(Load32(entry + 4)))
        {
            permutation = entry;
            section = current + 1;
            found = true;
        }
    }
    // Else on to the next region
    if (!found)
    {
        const int32_t count = int32_t(Load32(model + 32));
        for (;;)
        {
            region = region == -1 ? 0 : region + 1;
            if (region >= count)
                break;
            const uint32_t regionEntry = Load32(model + 36) + ((uint32_t(region) << 4) & 0xFFFFFFF0);
            // Which look does it have now?
            const int32_t index = int8_t(Load8(iterator + 4 + uint32_t(region)));
            if (index < 0 || index >= int32_t(Load32(regionEntry + 4)))
                continue;
            uint32_t entry = Load32(regionEntry + 8) + (((uint32_t(index) * 5) << 3) & 0xFFFFFFF8);
            // This look has no shape
            if (int32_t(Load32(entry + 4)) <= 0)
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
        Store32(iterator + 20, 0xFFFFFFFF);
        Store32(iterator + 24, 0);
        return 0u;
    }
    // Note where we are: region, look and shape, one byte each, and which material
    const uint32_t address = section * 100 + Load32(permutation + 8);
    uint32_t key = (uint32_t(region) << 8) | (permutationByte & 0xFF);
    key = (key << 8) | (section & 0xFF);
    key = (key << 8) | (uint32_t(int32_t(LoadS16(address))) & 0xFF);
    Store32(iterator + 24, address + 4);
    Store32(iterator + 20, key);
    return address + 4 != 0 ? 1u : 0u;
})

// Copies from the physics engine where a part of a body is, how fast it moves and how fast it turns.
//   In:  r3 body {+32 parts, 72 bytes each: +28 place, +40 velocity, +52 how it turns, +64 the engine's record}; r4
//        which
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_INT(820E9AD8, body_store_positions, {
    const uint32_t sp = ctx.r1.u32, frame = sp - 144;
    // The original leaves this on the stack too
    Store32(sp - 8, uint32_t(ctx.lr));
    Store32(frame, sp);
    const uint32_t nine = ((ctx.r4.u32 << 3) & 0xFFFFFFF8) + ctx.r4.u32;
    const uint32_t body = ((nine << 3) & 0xFFFFFFF8) + Load32(ctx.r3.u32 + 32);
    const uint32_t record = Load32(body + 64);
    for (uint32_t i = 0; i < 3; i++)
        StoreFloat(frame + 80 + 4 * i, Real(record + 224 + 4 * i));
    // Kind 7 never moves: then 0
    auto position = [&](uint32_t out, uint32_t first) {
        const uint32_t at = Load32(body + 64);
        if (Load8(at + 168) == kStaticKind)
        {
            for (uint32_t i = 0; i < 3; i++)
                Store32(out + 4 * i, Load32(kZeroVector + 4 * i));
            return;
        }
        // Else the three numbers are in the body, one after another
        const uint32_t z = FloatRegisterBits(Load32(at + first + 8));
        const uint32_t y = FloatRegisterBits(Load32(at + first + 4));
        const uint32_t x = FloatRegisterBits(Load32(at + first + 0));
        Store32(out + 0, x);
        Store32(out + 8, z);
        Store32(out + 4, y);
    };
    position(frame + 96, 384);
    position(frame + 112, 400);
    // And into the game's own record
    uint32_t words[9];
    for (uint32_t i = 0; i < 9; i++)
        words[i] = Load32(frame + 80 + 4 * i + (i >= 3 ? 4 : 0) + (i >= 6 ? 4 : 0));
    for (uint32_t i = 0; i < 9; i++)
        Store32(body + 28 + 4 * i, words[i]);
    return words[5];
})
