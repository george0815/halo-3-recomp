// The walkable ground of a level, for the characters that the game itself moves: its pieces, the edges between them, and its links.
//
// The links are places where a character gets from one piece of it to another in a special way, such as by a jump. The
// makers of the level have marked them, or their tools have found them. In the tags they are the block "pathfinding hints" of a part of a
// level (+76 of what structure_bsp_get_pathfinding_data gives); the names of the kinds and of the heights are the official ones.
//
// A link has 20 bytes: {+0 its kind, +2 the next link of the same piece of ground, or -1, +4 what depends on the kind}:
//   intersection     +4 (4 bytes) the edge that was cut in two there
//   jump, wall jump  +4 and +6 two corners: the line from which to jump, +12 the piece of ground behind it, +14 bits
//   hoist            +4 the lower corner, +6 the piece of ground above, +8 the direction of the wall, +10 the upper corner, +14 bits
//   breakable floor  +4 and +8 which surface of the level: when it is broken, nobody can walk on that piece any more
//   rail             +4 a corner, +6 the piece of ground behind it
//   door             +8 which machine of the level it is

#pragma once

#include <cstdint>

namespace h3::native::way_links
{
    inline constexpr uint32_t kSize = 20, kNext = 2;

    // What kind of link it is (2 bytes)
    inline constexpr uint32_t kIntersection = 0;
    inline constexpr uint32_t kJump = 1;
    inline constexpr uint32_t kClimb = 2;           // along a wall or a ceiling (flood)
    inline constexpr uint32_t kVault = 3;           // over something low, with a hand on it
    inline constexpr uint32_t kMount = 4;
    inline constexpr uint32_t kHoist = 5;           // pulls itself up a wall
    inline constexpr uint32_t kWallJump = 6;        // from a wall
    inline constexpr uint32_t kBreakableFloor = 7;
    inline constexpr uint32_t kRail = 8;            // what it is for isn't known
    inline constexpr uint32_t kSeam = 9;            // into another part of the level
    inline constexpr uint32_t kDoor = 10;

    // Bits of a jump: the lower half of the four bytes at +12
    inline constexpr uint32_t kIsVault = 1 << 5;    // the way down begins with a hand on the edge
    inline constexpr uint32_t kHeightsShift = 8;    // from here on one bit for each height with which one gets there

    // How high (or deep) a jump goes
    inline constexpr uint32_t kHeightDown = 0, kHeightStep = 1, kHeightCrouch = 2, kHeightStand = 3, kHeightStorey = 4, kHeightTower = 5;
    inline constexpr uint32_t kHeightCount = 6;

    // What a character can do, bits ("movement hints" in its tag). A hoist link asks for one of the last three with its bits 1, 2 and 4.
    // The first of them has no name in the definitions of the tags
    inline constexpr uint32_t kCanVaultStep = 1 << 0, kCanVaultCrouch = 1 << 1;
    inline constexpr uint32_t kCanMountStep = 1 << 5, kCanMountCrouch = 1 << 6, kCanMountStand = 1 << 7;
    inline constexpr uint32_t kCanHoistStep = 1 << 10, kCanHoistCrouch = 1 << 11, kCanHoistStand = 1 << 12;
}

// The flags of a piece of ground ("sector" in the tags, which has these names): {+0 flags (2 bytes), +2 its first link, +4 its first edge}.
// Six of them say which way the piece looks
namespace h3::native::ground_flags
{
    inline constexpr uint32_t kWalkable = 1 << 0;
    inline constexpr uint32_t kBreakable = 1 << 1;    // it can be gone; see ground_is_broken
    inline constexpr uint32_t kMobile = 1 << 2;       // on something that moves
    inline constexpr uint32_t kFloor = 1 << 4;
    inline constexpr uint32_t kCeiling = 1 << 5;
    inline constexpr uint32_t kWallNorth = 1 << 6, kWallSouth = 1 << 7, kWallEast = 1 << 8, kWallWest = 1 << 9;
    inline constexpr uint32_t kEverySide = 0x3F0;     // all six of them
    inline constexpr uint32_t kCrouchable = 1 << 10;
    inline constexpr uint32_t kStep = 1 << 12;        // of stairs; for most questions the same as a floor
    inline constexpr uint32_t kInterior = 1 << 13;
    inline constexpr uint32_t kRail = 1 << 14;
    inline constexpr uint32_t kUser = 1 << 15;        // drawn by the makers of the level, such as walls and ceilings for those who climb
}

// The flags of an edge ("sector link"), 2 bytes at +4 of its 16: {two corners, the flags, a link, the next edge on both sides, the pieces
// on both sides}
namespace h3::native::ground_edge_flags
{
    inline constexpr uint32_t kThreshold = 1 << 5;    // such as in a door: too narrow for some
    inline constexpr uint32_t kCrouchable = 1 << 6;
    inline constexpr uint32_t kWallBase = 1 << 7;
    inline constexpr uint32_t kLedge = 1 << 8;
    inline constexpr uint32_t kLeanable = 1 << 9;
    inline constexpr uint32_t kStartCorner = 1 << 10, kEndCorner = 1 << 11;  // one can lean out at this end
}

// Things that stand in the way of a character, or lie there. The names of the sizes are the official ones (character_movement_block: obstacle
// ignore size, smashable size, leap min and max size); the others are guesses.
namespace h3::native::obstacles
{
    // What a character can do about them, one bit each: the second argument of actor_test_way_for_objects, and the answer of way_find_obstacle
    enum : uint32_t
    {
        kIgnoresSmall = 1 << 0,  // up to the ignore size
        kLeaps = 1 << 1,         // from the leap min size to the leap max size
        kSmashes = 1 << 2,       // runs right through it, up to the smashable size
        kVaults = 1 << 3,
        kMounts = 1 << 4,
        kHoists = 1 << 5,
        kDestroys = 1 << 6,
        kFollows = 1 << 7,        // stays behind somebody who goes the same way
        kIgnoresPeople = 1 << 8,
    };

    // What is noted about each of them in the list of circles (actor_point_list_append)
    enum : uint32_t
    {
        kMayBeSkipped = 1 << 0,  // left out when no way is found otherwise
        kHoldsGoal = 1 << 1,     // the goal is inside of it
        kCanDestroy = 1 << 3,
        kCanSmash = 1 << 4,
        kCanLeap = 1 << 5,
        kCanVault = 1 << 6,
        kCanHoist = 1 << 7,
        kCanMount = 1 << 8,
        kCanFollow = 1 << 9,
    };
}
