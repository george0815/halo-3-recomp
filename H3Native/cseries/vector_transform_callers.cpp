// Two places where vectors are moved from one system of axes to another.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"

#include <cstdint>

H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820D93F8, vector3d_normalize_with_fallback);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::TlsSlot;
    namespace ppc = cseries::ppc;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using h3::native::Call;
    using h3::native::GuestFrame;

    constexpr uint32_t kDownwards = 0x8203AB18;  // (0, 0, -1): down
    constexpr uint32_t kAxisOrders = 0x8203AB54;  // which axis comes after which (6 bytes for each way)
}

// Fills in a record: from here, in this direction, to there.
//   In:  r3 record {+0 from, +12 direction, +24 to, +36 value}; r4 from; r5 direction; r6 to; r7 value
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82314810, point_pair_record_build, {
    const uint32_t record = ctx.r3.u32, from = ctx.r4.u32, direction = ctx.r5.u32, to = ctx.r6.u32, value = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    // The direction, 1 long. If it was nearly 0 long: straight down
    Copy(frame.Address(0), direction, 12);
    Call(ctx, base, vector3d_normalize_with_fallback, frame.Address(0), kDownwards);
    // The original's order, because the places may overlap
    Store16(record + 36, value);
    Store32(record, Load32(from));
    const uint32_t fromY = Load32(from + 4);
    Store32(record + 4, fromY);
    const uint32_t fromZ = Load32(from + 8);
    Copy(record + 12, frame.Address(0), 12);
    Store32(record + 8, fromZ);
    Copy(record + 24, to, 12);
    return fromY;
})

// Gives where a point is that belongs to a moving system of axes: one that is fixed to an object, like a ship on which actors walk.
//   In:  r3 which system (from the level's file), or NONE; r4 point; r5 where to put it
//   Out: r3 = 1, or 0 when the object isn't there (then it is the same point)
// (name unconfirmed)
H3_REPLACE_INT(8250CCC8, object_marker_point_get, {
    const uint32_t point = ctx.r4.u32, out = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // No such system: the world's own
    const int32_t which = int16_t(ctx.r3.u32);
    const uint32_t level = Load32(kScenario);
    if (which < 0 || which >= int32_t(Load32(level + 1808)))
    {
        Copy(out, point, 12);
        return 1u;
    }
    // The level's file says to which node of an object it is fixed: 16 bytes {+8 node, +10 axis, +12 bit 0: the other way round}
    constexpr uint32_t kNodeBytes = 52;
    const uint32_t entry = Load32(level + 1812) + uint32_t(which) * 16, object = Load32(TlsSlot(ctx, tls::kReferenceFrames) + uint32_t(which) * 8);
    const int32_t node = Short(entry + 8);
    const uint32_t data = object != kNone ? Data(ctx, object) : 0;
    if (data == 0 || node < 0 || node >= int32_t(SignedShort(data + 314) / kNodeBytes))
    {
        Copy(out, point, 12);
        return 0u;
    }
    // The axes are named in another order there: a table has three numbers of 2 bytes for each of the six ways
    const uint32_t order = kAxisOrders + (SignedShort(entry + 10) * 2 + (Load16(entry + 12) & 1)) * 6;
    for (uint32_t i = 0; i < 3; i++)
        StoreFloat(frame.Address(0) + i * 4, Real(point + SignedShort(order + i * 2) * 4));
    // And move it to where the node is now
    Call(ctx, base, matrix4x3_transform_point, data + SignedShort(data + 316) + uint32_t(node) * kNodeBytes, frame.Address(0), out);
    return 1u;
})
