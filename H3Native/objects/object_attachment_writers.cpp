// Where an antenna is, and how fast a part of a physics body turns.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::FloatRegisterBits;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kAntennaBytes = 100;
    constexpr uint32_t kAntennaObject = 12;    // object datum
    constexpr uint32_t kAntennaPosition = 16;  // 3 reals
    constexpr uint32_t kObjectParent = 16;     // object data: parent object datum
    constexpr uint32_t kObjectLocation = 28;   // object data: two u16s (cluster reference?)
}

// Gives where an antenna (of a Warthog, for example) is, and to which object it belongs.
//   In:  r3 antenna; r4 where to put the point; r5 where to put the room; r6 where to put the object
//   Out: r3 = r5
// (name unconfirmed)
H3_REPLACE_INT(823676F0, antenna_get_location, {
    const uint32_t antenna = objects::DataArrayElement(ctx, tls::kAntennas, ctx.r3.u32, kAntennaBytes);
    const uint32_t position = ctx.r4.u32, out = ctx.r5.u32;
    for (uint32_t i = 0; i < 3; i++)
        Store32(position + 4 * i, Load32(antenna + kAntennaPosition + 4 * i));
    Store32(ctx.r6.u32, Load32(antenna + kAntennaObject));
    uint32_t object = Load32(antenna + kAntennaObject);
    // An object that is on another is where that one is: go up to the outermost
    uint32_t root = kNone;
    while (object != kNone)
    {
        // A chain this long would be a ring, and the original wouldn't come back from it
        root = object;
        object = Load32(objects::ObjectData(ctx, object) + kObjectParent);
    }
    const uint32_t at = objects::ObjectData(ctx, root) + kObjectLocation;
    Store16(out, Load16(at));
    Store16(out + 2, Load16(at + 2));
    return out;
})

// Gives how fast a part of a physics body turns.
//   In:  r3 body {+32 parts, 72 bytes each}; r4 which part; r5 where to put it (x, y, z)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820EB010, physics_body_part_get_angular_velocity, {
    const uint32_t out = ctx.r5.u32;
    const uint32_t entry = Load32(Load32(ctx.r3.u32 + 32) + ctx.r4.u32 * 72 + 64);
    // This kind never moves
    if (Load8(entry + 168) == 7)
    {
        for (uint32_t i = 0; i < 3; i++)
            Store32(out + 4 * i, Load32(kZeroVector + 4 * i));
        return ctx.r3.u32;
    }
    // Else hand out what the physics says: x, y and z
    const uint32_t z = FloatRegisterBits(Load32(entry + 408));
    const uint32_t y = FloatRegisterBits(Load32(entry + 404));
    const uint32_t x = FloatRegisterBits(Load32(entry + 400));
    Store32(out, x);
    Store32(out + 8, z);
    Store32(out + 4, y);
    return ctx.r3.u32;
})
