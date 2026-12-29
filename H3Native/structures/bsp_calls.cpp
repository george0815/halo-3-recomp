// BSP: the level's geometry (docs/ROADMAP.md 6.4).
//
// A level is built from pieces called BSPs. These find what is across the seam between two of them, and unpack the
// light probes (how light falls at a spot in the level) stored with them.
//
// Natives: each H3_REPLACE_* below replaces the recompiled function at its address, checked against it by replaying
// recorded calls (H3Native/README.md explains how to read them). Names are ours, not the original symbols ("name
// unconfirmed"). Each stores in the original's order (missed_stores.h).
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "native_helpers.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/variables_levels.h"

#include <climits>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82088C60, tag_resource_data_get);
H3_GAME_FUNCTION(8216B908, real_from_half);

namespace
{
    using namespace h3::native::helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::GuestFunction;
}

// Finds what is on the other side of a seam, where two pieces of the level (BSPs) meet.
//   In:  r3 this BSP; r4 which portal in it; r5 out BSP; r6 out cluster
//   Out: r3 = 1 when the portal is on a seam whose two sides are both loaded, else 0
// (name unconfirmed)
H3_REPLACE_INT(821B6C40, bsp_seam_get_other_cluster, {
    uint32_t bsp = ctx.r3.u32, portal = ctx.r4.u32, outBsp = ctx.r5.u32, outCluster = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    // Each BSP of the map has 108 bytes, with its tag at +12
    uint32_t bsps = Load32(Load32(kScenario) + 24);  // the level's definition (the "scenario")
    uint32_t tag = objects::RawTagAddress(Load32(bsps + bsp * 108 + 12)), structure = tag + 880;
    // The tag's data is loaded only when needed; take the copy that is there
    uint32_t data = Load32(structure + 20) != 0 ? Call(ctx, base, tag_resource_data_get, structure + 12) : Load32(structure + 4);
    // A portal (12 bytes) needs a cluster on both sides (65535 is the 16-bit "none")
    uint32_t ends = Load32(Load32(data + 4) + 76) + portal * 12;
    if (Load16(ends + 8) == 65535 || Load16(ends + 10) == 65535)
        return 0;
    // Which seam is it on? -1 means none
    uint32_t link = Load32(tag + 28) + portal * 4;
    int32_t connection = int16_t(Load16(link));
    if (connection == -1)
        return 0;
    // The seam's record says which two BSPs meet there; -1 means that it isn't loaded
    uint32_t pair = objects::TlsSlot(ctx, tls::kStructureSeams) + uint32_t(connection) * 516;
    int32_t a = int8_t(Load8(pair + 1024)), b = int8_t(Load8(pair + 1025));
    if (a == -1 || b == -1)
        return 0;
    // The other one is the one that isn't ours
    int32_t other = a == int32_t(bsp) ? b : a;
    Store32(outBsp, uint32_t(other));
    // In the other BSP, the same place of the seam has a cluster
    uint32_t index = uint32_t(int32_t(int16_t(Load16(link + 2)))) * 4;
    uint32_t otherTag = objects::RawTagAddress(Load32(bsps + uint32_t(other) * 108 + 12));
    uint32_t cluster = Load32(Load32(Load32(otherTag + 16) + uint32_t(connection) * 40 + 20) + index);
    Store32(outCluster, cluster);
    return cluster != kNone ? 1u : 0u;
})

// Unpacks one light probe (how light falls on something at a spot in the level) for drawing.
// The tag stores it in half-size floats; this gives normal ones.
//   In:  r3 position; r4 which probe
//   Out: r5 {+0 position, +12, +156 and +300 nine numbers for each of red, green and blue (see sh_basis_weights),
//        +468 and +480 its main light's direction and colour}; r3 = 0, or 1 without one
// (name unconfirmed)
H3_REPLACE_INT(8215EFC8, lightprobe_unpack, {
    uint32_t direction = ctx.r3.u32, out = ctx.r5.u32;
    int32_t index = int32_t(ctx.r4.u32);
    // The light probes are in a tag of the map, which may be missing
    uint32_t sky = Load32(Load32(kScenario) + 1788);  // the level's definition (the "scenario")
    if (sky == kNone)
        return 1;
    uint32_t tag = objects::RawTagAddress(sky);
    // No such probe
    if (index >= int32_t(Load32(tag + 40)) || index < 0)
        return 1;
    GuestFrame frame(ctx, base, 32);
    // Parts that are the same for every probe
    uint32_t zero = Load32(kZero), ten = Load32(0x82022850);  // 10.0
    Store32(out + 444, zero);
    Store32(out + 448, zero);
    Store32(out + 452, zero);
    Store32(out + 456, Load32(0x8203AAE4));  // (0, 0, 1): up
    Store32(out + 460, Load32(0x8203AAE8));
    uint32_t last = Load32(0x8203AAEC);
    Store8(out + 496, 1);
    Store32(out + 464, last);
    // The position
    Store32(out, Load32(direction));
    Store32(out + 4, Load32(direction + 4));
    last = Load32(direction + 8);
    Store32(out + 492, ten);
    Store32(out + 8, last);
    // The probe itself: 92 bytes
    uint32_t entry = Load32(tag + 44) + uint32_t(index) * 92;
    // Turn one half-size float (16 bits) into a normal one (32 bits)
    auto Half = [&](uint32_t at, uint32_t to) {
        Call(ctx, base, real_from_half, Load16(at));
        StoreFloat(to, ctx.f1.f64);
    };
    // The main light: its direction, then its colour
    Half(entry + 20, out + 468);
    Half(entry + 22, out + 472);
    Half(entry + 24, out + 476);
    Half(entry + 28, out + 480);
    Half(entry + 30, out + 484);
    Half(entry + 32, out + 488);
    // Nine numbers each for red, green and blue
    for (uint32_t i = 0; i < 9; ++i)
    {
        Half(entry + 36 + i * 2, out + 12 + i * 4);
        Half(entry + 54 + i * 2, out + 156 + i * 4);
        Half(entry + 72 + i * 2, out + 300 + i * 4);
    }
    return 0;
})
