// How slippery and how bouncy an object is, for the physics engine.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <cstdint>

H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;

    constexpr uint32_t kReal128 = 0x82033558;  // 128.0
    constexpr uint32_t kReal256 = 0x820332B0;  // 256.0
}

// Tells the physics engine how much a shape brakes when it slides (friction), and how much it bounces off (restitution).
//   In:  r3 shape {+52 friction, +56 restitution, +64 flags}; r4 where to put it {+12 friction, 256 is 1, +14 (byte) restitution, 128 is 1};
//          r5 physics body
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(821051B8, object_entry_pack_scaled, {
    const uint32_t shape = ctx.r3.u32, out = ctx.r4.u32, body = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kVehicles = 2, kIsSlipperyWhenDriven = 1, kIsAlwaysSlippery = 0x40, kMantis = 6;
    const uint32_t object = Load32(Element(Load32(kPhysicsBodies), body, 144) + 8);
    bool isSlippery = false;
    ctx.r3.u64 = object;
    if ((ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & kVehicles) != 0)
    {
        // Some vehicles brake with their tires, so the vehicle itself is slippery while somebody drives it {+372 bit 1, +664 a handle: what they
        // say exactly isn't known}
        const uint32_t data = Data(ctx, object);
        if ((Load32(TagData(Load32(data)) + 780) & kIsSlipperyWhenDriven) != 0)
            isSlippery = Load32(data + 664) != kNone || (Load32(data + 372) & 2) != 0;
        // A walking one never is
        if (Call(ctx, base, vehicle_get_physics_type, object) == kMantis)
            isSlippery = false;
    }
    if ((Load8(shape + 64) & kIsAlwaysSlippery) != 0)
        isSlippery = true;
    const double friction = Real(isSlippery ? kZero : shape + 52);
    Store16(out + 12, ToWhole(Single(friction * Real(kReal256))));
    Store8(out + 14, ToWhole(Single(Real(shape + 56) * Real(kReal128))));
    return ctx.r3.u32;
})
