// Notes for finding out which rooms can be seen.
//
// A level is made of parts (BSPs), and those of rooms (clusters). The game goes from the room with the camera through the
// openings (portals) into the next ones, and notes for each room through which rectangle of the screen it can be seen.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cseries/ppc_float.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"

#include <bit>
#include <cstdint>

H3_GAME_FUNCTION(8209C078, structure_cluster_get_portal_neighbors);
H3_GAME_FUNCTION(8258E5C0, memory_fill);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Single;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;

    constexpr uint32_t kMinusOne = 0x82032938, kOneAndHalf = 0x82026484;

    // The definition of a part of the level {+108 how many openings between rooms, +180 how many rooms}. The level's file has a list
    // of them, 108 bytes each
    uint32_t LevelPart(uint32_t part)
    {
        return TagData(Load32(Load32(Load32(kScenario) + 24) + part * 108 + 12));
    }

    // A rectangle on the screen, and how large it is
    struct Rectangle
    {
        double left, right, top, bottom;
        double Area() const { return Single(Single(bottom - top) * Single(right - left)); }
    };
    Rectangle ReadRectangle(uint32_t from)
    {
        return {Real(from), Real(from + 4), Real(from + 8), Real(from + 12)};
    }
}

// Clears the notes about what can be seen: through which openings between rooms, and with which rectangles of the screen.
//   In:  r3 notes {+0 a number, +4 to +16 the usual plane, +20 bits: openings, 16 words for each part of the level, +17428 how many}; r4 the
//          number
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82154F20, visibility_bsp_buffers_new, {
    const uint32_t notes = ctx.r3.u32, number = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // The lists begin without anything in them. The usual plane is "x, y, z, how far away" = 0, 0, -1, 0
    Store32(notes, number);
    Store32(notes + 17428, 0);
    SetToZero(notes + 37920, 16);
    StoreFloat(notes + 4, Real(kZero));
    StoreFloat(notes + 8, Real(kZero));
    StoreFloat(notes + 12, Real(kMinusOne));
    StoreFloat(notes + 16, Real(kZero));
    // For each part that is loaded: nothing was seen through any opening yet. One bit for each, 32 in a word
    for (uint32_t parts = Load32(kActiveParts); parts != 0; parts &= parts - 1)
    {
        const uint32_t part = uint32_t(std::countr_zero(parts)), words = uint32_t(int32_t(Load32(LevelPart(part) + 108) + 31) >> 5);
        Call(ctx, base, memory_fill, notes + 20 + part * 64, 0u, words * 4);
    }
    return notes;
})

// A room can be seen through several rectangles. Puts two together where that saves drawing the room twice: when the rectangle around both
// isn't much larger than the two.
//   In:  r3 notes {bits: which rooms, 8 words for each part of the level; +512 for each room its first rectangle (2 bytes, 256 for each part),
//          +8704 for each rectangle the next one}; r4 rectangles {+4 the first, 44 bytes each: +12 left, right, top, bottom, +36 distance, +40 which
//          one it was put together with}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822B09E0, visibility_merge_cluster_rectangles, {
    const uint32_t notes = ctx.r3.u32, rectangles = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const auto Rect = [&](uint32_t number) { return rectangles + 4 + number * 44; };
    const auto Next = [&](uint32_t number) { return SignedShort(notes + 8704 + number * 2); };
    for (uint32_t parts = Load32(kActiveParts); parts != 0; parts &= parts - 1)
    {
        const uint32_t part = uint32_t(std::countr_zero(parts)), definition = LevelPart(part);
        for (uint32_t room = 0; int32_t(room) < int32_t(Load32(definition + 180)); room++)
        {
            // Can this room be seen? ">> 5" picks the word (32 bits in each), & 31 the bit
            if ((Load32(notes + part * 32 + (room >> 5) * 4) >> (room & 31) & 1) == 0)
                continue;
            // Compare each of its rectangles with all that follow
            for (uint32_t first = SignedShort(notes + 512 + (part * 256 + room) * 2); first != kNone; first = Next(first))
            {
                for (uint32_t second = Next(first); second != kNone; second = Next(second))
                {
                    const auto a = ReadRectangle(Rect(first) + 12), b = ReadRectangle(Rect(second) + 12);
                    // The rectangle around both: the smaller left and top, the larger right and bottom
                    const Rectangle both = {b.left > a.left ? a.left : b.left, b.right > a.right ? b.right : a.right, b.top > a.top ? a.top : b.top,
                        b.bottom > a.bottom ? b.bottom : a.bottom};
                    // Is it more than one and a half times as large as the two? Then leave them as they are, and try the next one
                    const double areas = Single(Single(a.bottom - a.top) * Single(a.right - a.left) + b.Area());
                    if (!(both.Area() < Single(areas * Real(kOneAndHalf))))
                        continue;
                    // The first one says that it belongs to the second, which gets the new size and the smaller distance
                    Store32(Rect(first) + 40, second);
                    const double distance = Real(Rect(first) + 36), other = Real(Rect(second) + 36);
                    StoreFloat(Rect(second) + 36, distance > other ? other : distance);
                    StoreFloat(Rect(second) + 12, both.left);
                    StoreFloat(Rect(second) + 16, both.right);
                    StoreFloat(Rect(second) + 20, both.top);
                    StoreFloat(Rect(second) + 24, both.bottom);
                    break;
                }
            }
        }
    }
    return notes;
})

// Makes a list of a room and those next to it.
//   In:  r3 where to put it {+0 how many, +4 two bytes for each: part of the level, room; +68 NONE}; r4 level; r5 where the room is
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82141130, cluster_list_new_with_neighbors, {
    const uint32_t list = ctx.r3.u32, level = ctx.r4.u32, room = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Store32(list + 68, kNone);
    Store32(list, 0);
    if (!True(Call(ctx, base, structure_cluster_get_portal_neighbors, level, Load16(room), 1u, list)))
        Store32(list, 0);
    return list;
})

#endif
