// All about one part of the level at once, and going through the places where an effect plays.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"

#include <cstdint>

H3_GAME_FUNCTION(82088C60, tag_resource_data_get);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(8223AEB0, effect_location_next);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using h3::native::objects::Load32;
    using h3::native::objects::TlsSlot;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using h3::native::Call;
    using h3::native::GuestFrame;
}

// Gives all about one part of the level (BSP): its definition, its shape for bumping into, and its map of ways.
//   In:  r3 part of the level; r4 where to put it {+0 number, +4 definition, +8 and +12 shape, +16 map of ways}
//   Out: r3 = address of the map of ways, or 0
// (name unconfirmed)
H3_REPLACE_INT(82122D90, structure_summary_get, {
    const uint32_t part = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kPartBytes = 108;
    // A list in the definition {+4 address, +12 where to find it, +20 set: it is only loaded when it is needed}
    const auto First = [&](uint32_t list) { return Load32(list + 20) != 0 ? Call(ctx, base, tag_resource_data_get, list + 12) : Load32(list + 4); };
    Store32(out, part);
    Store32(out + 4, TagData(Load32(Load32(Load32(kScenario) + 24) + part * kPartBytes + 12)));
    // The shape: the first of its list, and what that one points to
    Store32(out + 8, First(Load32(out + 4) + 880));
    Store32(out + 12, Load32(First(Load32(out + 4) + 880) + 4));
    const uint32_t ways = Call(ctx, base, structure_bsp_get_pathfinding_data, Signed16(part));
    Store32(out + 16, ways);
    return ways;
})

// Goes on to the next place where an effect plays. For what a player holds there are two sets: one as they see it themselves, and one as
// the others see it.
//   In:  r4 where the handle of the next one is; r5 1 only the player's own view, 3 all, else only the others'
//   Out: r3 = the place (64 bytes), or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(8223AF38, chain_cursor_next, {
    const uint32_t cursor = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t place = Call(ctx, base, effect_location_next, ctx.r3.u32, Load32(cursor));
    Store32(cursor, place);
    if (place == kNone)
        return 0u;
    // Note the one after it for the next time
    const uint32_t data = Load32(TlsSlot(ctx, tls::kEffectLocations) + objects::kDataArrayElements) + (place & 0xFFFF) * 64;
    Store32(cursor, Load32(data + 8));
    return data;
})
