// Where an antenna is, and how fast a part of a physics body turns.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;
    using h3::native::cseries::StoreOverlay;
    using objects::kNone;
    using objects::Load32;
    using objects::Load8;

    constexpr uint32_t kAntennaBytes = 100;
    constexpr uint32_t kAntennaObject = 12;    // object datum
    constexpr uint32_t kAntennaPosition = 16;  // 3 reals
    constexpr uint32_t kObjectParent = 16;     // object data: parent object datum
    constexpr uint32_t kObjectLocation = 28;   // object data: two u16s (cluster reference?)

    // A longer list can't be right (it may go round in a circle): then the original function handles it
    constexpr uint32_t kMaxChain = 4096;
}

// Gives where an antenna (of a Warthog, for example) is, and to which object it belongs.
//   In:  r3 antenna; r4 where to put the point; r5 where to put the room; r6 where to put the object
//   Out: r3 = r5
// (name unconfirmed)
H3_REPLACE_STORES(823676F0, antenna_get_location, {
    uint32_t antenna = objects::DataArrayElement(ctx, tls::kAntennas, ctx.r3.u32, kAntennaBytes);
    uint32_t position = ctx.r4.u32, out = ctx.r5.u32;
    StoreOverlay memory(stores);
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(position + 4 * i, memory.Load32(antenna + kAntennaPosition + 4 * i));
    memory.Store32(ctx.r6.u32, memory.Load32(antenna + kAntennaObject));
    uint32_t object = memory.Load32(antenna + kAntennaObject);
    // An object that is on another is where that one is: go up to the outermost
    uint32_t root = kNone;
    for (uint32_t steps = 0; object != kNone; steps++)
    {
        // A chain this long would be a ring, and the original wouldn't come back from it
        if (steps > kMaxChain)
            return std::nullopt;
        root = object;
        object = memory.Load32(objects::ObjectData(ctx, object) + kObjectParent);
    }
    uint32_t at = objects::ObjectData(ctx, root) + kObjectLocation;
    memory.Store16(out, memory.Load16(at));
    memory.Store16(out + 2, memory.Load16(at + 2));
    return out;
})

// Gives how fast a part of a physics body turns.
//   In:  r3 body {+32 parts, 72 bytes each}; r4 which part; r5 where to put it (x, y, z)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820EB010, physics_body_part_get_angular_velocity, {
    constexpr uint32_t kZeroVector = 0x8203AA90;  // (0, 0, 0)
    uint32_t out = ctx.r5.u32;
    uint32_t entry = Load32(Load32(ctx.r3.u32 + 32) + ctx.r4.u32 * 72 + 64);
    StoreOverlay memory(stores);
    // This kind never moves
    if (Load8(entry + 168) == 7)
    {
        for (uint32_t i = 0; i < 3; i++)
            memory.Store32(out + 4 * i, memory.Load32(kZeroVector + 4 * i));
        return ctx.r3.u32;
    }
    // Else hand out what the physics says: x, y and z
    uint32_t z = objects::FloatRegisterBits(Load32(entry + 408));
    uint32_t y = objects::FloatRegisterBits(Load32(entry + 404));
    uint32_t x = objects::FloatRegisterBits(Load32(entry + 400));
    memory.Store32(out, x);
    memory.Store32(out + 8, z);
    memory.Store32(out + 4, y);
    return ctx.r3.u32;
})
