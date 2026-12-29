// Questions about the parts of a level (BSPs): where the shape of something is, which rooms are marked, and where one gets
// from one part to another.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"

#include <bit>
#include <cstdint>

H3_GAME_FUNCTION(82088C60, tag_resource_data_get);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::ShiftBit;
    using objects::TlsSlot;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are

    constexpr uint32_t kUsualPlace = 0x8203AAC8;  // a matrix that changes nothing: size 1, not turned, not moved

    // The definition of a part of the level. The level's file has a list of them, 108 bytes each
    uint32_t LevelPart(uint32_t part)
    {
        return TagData(Load32(Load32(Load32(kScenario) + 24) + part * 108 + 12));
    }
}

// Gives the shape for bumping into: of a part of the level, or of something that stands in it (an instance).
//   In:  r3 part of the level; r4 instance, or NONE; r5 where to put its place and turn, or 0
//   Out: r3 = address of the shape
// (name unconfirmed)
H3_REPLACE_INT(8222CC80, structure_bsp_get_instance_geometry, {
    const uint32_t part = ctx.r3.u32, instance = ctx.r4.u32, placeOut = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t definition = LevelPart(part);
    if (instance == kNone)
    {
        // The part of the level itself: not moved, not turned. Its shape is in a resource {+892}, or in the definition {+884}
        if (placeOut != 0)
            Store32(placeOut, kUsualPlace);
        if (Load32(definition + 900) != 0)
            return Load32(Call(ctx, base, tag_resource_data_get, definition + 892) + 4);
        return Load32(Load32(definition + 884) + 4);
    }
    // The level's file says where the instance is and which kind it is {+52}. The shape of each kind is in a table (184 bytes for each), and
    // each thread has its own list of these tables: 12 bytes for each part of the level
    const uint32_t entry = Load32(definition + 436) + instance * 120;
    const uint32_t shapes = Load32(kStructurePieces + TlsSlot(ctx, tls::kThreadIndex) * 256 + part * 12);
    if (placeOut != 0)
        Store32(placeOut, entry);
    return shapes + SignedShort(entry + 52) * 184 + 20;
})

// Makes a list of all rooms that are marked with a bit.
//   In:  r3 bits (8 words for each part of the level); r5 where to put them (two bytes each: part, room; 256 at most); r6 where to put how
//          many there are
//   Out: r3 = how many are in the list
// (name unconfirmed)
H3_REPLACE_INT(822299D0, structure_bsps_collect_marked_clusters, {
    const uint32_t bits = ctx.r3.u32, list = ctx.r5.u32, countOut = ctx.r6.u32;
    constexpr uint32_t kMostRooms = 256;
    uint32_t listed = 0;
    Store32(countOut, 0);
    // Go through the parts of the level that are loaded: one bit for each
    for (uint32_t parts = Load32(kActiveParts); parts != 0; parts &= parts - 1)
    {
        const uint32_t part = uint32_t(std::countr_zero(parts)), definition = LevelPart(part);
        for (uint32_t room = 0; int32_t(room) < int32_t(Load32(definition + 180)); room++)
        {
            // ">> 5" picks the word (32 bits in each), & 31 the bit
            if ((Load32(bits + part * 32 + (room >> 5) * 4) >> (room & 31) & 1) == 0)
                continue;
            // The list may be full, but count on
            if (listed < kMostRooms)
            {
                Store8(list + listed * 2, part);
                Store8(list + listed * 2 + 1, room);
                listed++;
            }
            Store32(countOut, Load32(countOut) + 1);
        }
    }
    return listed;
})

// Finds where a way goes on that leads from one part of the level to another. Both parts have a note with the same numbers.
//   In:  r3 part of the level; r4 note (hint); r5, r6 and r7 where to put the other part, its area, and a number of the note there
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82528858, structure_bsp_find_connected_portal, {
    const uint32_t part = ctx.r3.u32, number = ctx.r4.u32, partOut = ctx.r5.u32, areaOut = ctx.r6.u32, numberOut = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kNoteBytes = 20, kLeadsToOtherPart = 9;
    const uint32_t note = Load32(Call(ctx, base, structure_bsp_get_pathfinding_data, part) + 76) + number * kNoteBytes;
    // Unless one is found
    Store16(partOut, 0xFFFF);
    Store32(areaOut, kNone);
    Store32(numberOut, kNone);
    if (Load16(note) != kLeadsToOtherPart)
        return 0u;
    // Look through all other parts that are loaded
    const uint32_t loaded = Signed16(Load32(kActiveParts));
    const int32_t count = int32_t(Load32(Load32(kScenario) + 20));
    for (uint32_t other = 0; int32_t(other) < count; other++)
    {
        if (other == Signed16(part) || (ShiftBit(other) & loaded) == 0)
            continue;
        // Its map of ways {+16 areas, +76 notes, +124 how many lists of areas, +128 those}
        const uint32_t ways = Call(ctx, base, structure_bsp_get_pathfinding_data, other);
        if (ways == 0)
            continue;
        // Does this one know the same numbers? The first {+4} says which list {+0 how many, +4 those}, the second {+8} which one in it
        const uint32_t list = Load32(note + 4), index = Load32(note + 8), entry = Load32(ways + 128) + list * 12;
        if (int32_t(list) < 0 || int32_t(list) >= int32_t(Load32(ways + 124)) || int32_t(index) < 0 || int32_t(index) >= int32_t(Load32(entry)))
            continue;
        const uint32_t area = Load32(Load32(entry + 4) + index * 4);
        if (area == kNone || area == 0xFFFF)
            continue;
        // Yes: give out which part of the level, and what is there
        Store16(partOut, other);
        Store32(areaOut, area);
        // Does the area there have a note as well, that leads back?
        const uint32_t back = SignedShort(Load32(ways + 16) + area * 16 + 6), itsNote = Load32(ways + 76) + back * kNoteBytes;
        if (back != kNone && Load16(itsNote) == kLeadsToOtherPart)
            Store32(numberOut, Load32(itsNote + 12));
        return 1u;
    }
    return 0u;
})

#endif
