// Object attachment and physics entry writers (docs/ROADMAP.md 6.4
// simulation, objects): an antenna's location getter (antennas TLS 508,
// 100 bytes) that ends in object_get_root_location (sub_820A94D0, native,
// inlined here as its native walks it) and a physics entry's position
// getter, decompiled as H3_REPLACE_STORES (replace.h). Every store is
// recorded; reads that follow a store go through a StoreOverlay. Names
// are guesses ("name unconfirmed").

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

    // Longest parent chain followed; past it the original runs (a stale
    // snapshot can hold a cycle: 820A94D0's original hangs there).
    constexpr uint32_t kMaxChain = 4096;
}

// antenna_get_location(r3 antenna, r4 out position, r5 out location, r6
// out object) -> r5: *r4 = the antenna's 3 words at +16 (copied as
// words), *r6 = its object (+12), then (tail call) object_get_root_location
// of that object (re-read after the stores) into r5: the two u16s at +28
// of the last parent up the objects' +16 chain (name unconfirmed).
H3_REPLACE_STORES(823676F0, antenna_get_location, {
    uint32_t antenna = objects::DataArrayElement(ctx, tls::kAntennas, ctx.r3.u32, kAntennaBytes);
    uint32_t position = ctx.r4.u32, out = ctx.r5.u32;
    StoreOverlay memory(stores);
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(position + 4 * i, memory.Load32(antenna + kAntennaPosition + 4 * i));
    memory.Store32(ctx.r6.u32, memory.Load32(antenna + kAntennaObject));
    uint32_t object = memory.Load32(antenna + kAntennaObject);
    // sub_820A94D0 (object_get_root_location), as its native walks it.
    uint32_t root = kNone;
    for (uint32_t steps = 0; object != kNone; steps++)
    {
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

// physics_entry_get_position(r3 owner, r4 index, r5 out) -> r3 as it
// came: the entry's +64 record (owner +32: 72-byte entries): *r5 = its
// reals at +400 / +404 / +408 (stored x, z, y), or the zero vector at
// 0x8203AA90 (copied as words) when its byte +168 is 7 (name
// unconfirmed: 8209CE30 / 820EB010 were the "node getters on a
// non-object struct" of earlier batches).
H3_REPLACE_STORES(820EB010, physics_entry_get_position, {
    constexpr uint32_t kZeroVector = 0x8203AA90;  // lis -32252 (0x82040000) - 21872
    uint32_t out = ctx.r5.u32;
    uint32_t entry = Load32(Load32(ctx.r3.u32 + 32) + ctx.r4.u32 * 72 + 64);
    StoreOverlay memory(stores);
    if (Load8(entry + 168) == 7)
    {
        for (uint32_t i = 0; i < 3; i++)
            memory.Store32(out + 4 * i, memory.Load32(kZeroVector + 4 * i));
        return ctx.r3.u32;
    }
    uint32_t z = objects::FloatRegisterBits(Load32(entry + 408));
    uint32_t y = objects::FloatRegisterBits(Load32(entry + 404));
    uint32_t x = objects::FloatRegisterBits(Load32(entry + 400));
    memory.Store32(out, x);
    memory.Store32(out + 8, z);
    memory.Store32(out + 4, y);
    return ctx.r3.u32;
})
