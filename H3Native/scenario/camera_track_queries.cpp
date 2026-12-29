// The camera behind a vehicle or behind a player who carries something heavy, and a way through the level's file.
//
// Such a camera moves on a "track": a curve from "looking up" to "looking down", given by a few points, each with the
// direction there.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cseries/ppc_float.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"

#include <algorithm>
#include <cstdint>

H3_GAME_FUNCTION(8219D018, quaternion_transform_vector);
H3_GAME_FUNCTION(822962D0, points_interpolate_cubic);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using h3::native::objects::Load32;
    using h3::native::objects::Single;
    using h3::native::objects::TruncateToInt32;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    using h3::native::Call;
    using h3::native::GuestFrame;

    constexpr uint32_t kDefaultForward = 0x8203AACC;  // (1, 0, 0): forward
}

// Gives where a camera is on its track, and in which direction it looks.
//   In:  r3 definition of the camera {+24 how many tracks, +28 those}; f1 where on the track, 0 to 1; r5 and r6 where to put the direction and
//          the place, or 0; r7 1 the second track (for a special case)
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82295D08, camera_track_evaluate, {
    const uint32_t camera = ctx.r3.u32, directionOut = ctx.r5.u32, placeOut = ctx.r6.u32, isSecond = ctx.r7.u32;
    const double where = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    // Which track is it? If there is only one, take that; if the camera has none, the one that is for all units
    constexpr uint32_t kPointBytes = 28;
    const int32_t tracks = int32_t(Load32(camera + 24));
    uint32_t trackTag = kNone;
    if (tracks != 0)
    {
        const uint32_t named = Load32(camera + 28) + uint32_t(std::min((isSecond & 0xFF) != 0 ? 1 : 0, tracks - 1)) * 16;
        trackTag = named != 0 ? Load32(named + 12) : kNone;
    }
    if (trackTag == kNone)
        trackTag = Load32(Load32(Load32(kGameGlobalsTag) + 252) + 12);
    // {+4 how many points, +8 those: 28 bytes each: place, and which way it is turned as a quaternion}
    const uint32_t track = TagData(trackTag);
    const int32_t count = track != 0 ? int32_t(Load32(track + 4)) : 0;
    if (count < 4)
    {
        // A curve needs four points. Else: straight ahead, no distance
        if (directionOut != 0)
            Copy(directionOut, kDefaultForward, 12);
        if (placeOut != 0)
            Copy(placeOut, kZeroVector, 12);
        return ctx.r3.u32;
    }
    // Between which points is it? The curve goes from the second to the third of four, so begin one before; near the end go back a bit more
    const double spaces = Single(double(count - 1)), space = Single(Real(kOne) / spaces);
    const int32_t before = int16_t(TruncateToInt32(Single(spaces * where))), first = before > 0 ? std::min(before - 1, count - 4) : before;
    const auto Point = [&](uint32_t i) { return Load32(track + 8) + (uint32_t(first) + i) * kPointBytes; };
    // Puts the curve through four values. It wants to know: when is the first, how long from one to the next, and which moment is wanted
    const auto Between = [&](uint32_t out, uint32_t one, uint32_t two, uint32_t three, uint32_t four) {
        ctx.f1.f64 = Single(Single(double(first)) * space);
        ctx.f2.f64 = space;
        ctx.f3.f64 = where;
        Call(ctx, base, points_interpolate_cubic, out, one, two, three, four);
    };
    if (directionOut != 0)
    {
        // The directions: "forward" (1, 0, 0), turned by what each of the four points says
        const uint32_t forward = frame.Address(0), turn = frame.Address(16), directions = frame.Address(32);
        StoreFloat(forward, Real(kOne));
        StoreFloat(forward + 4, Real(kZero));
        StoreFloat(forward + 8, Real(kZero));
        for (uint32_t i = 0; i < 4; i++)
        {
            Copy(turn, Point(i) + 12, 16);
            Call(ctx, base, quaternion_transform_vector, turn, forward, directions + i * 12);
        }
        Between(directionOut, directions, directions + 12, directions + 24, directions + 36);
    }
    if (placeOut != 0)
        Between(placeOut, Point(0), Point(1), Point(2), Point(3));
    return ctx.r3.u32;
})

// Gives the character that a level's builder wants at a starting place. The place can say it itself, or its group.
//   In:  r3 squad; r4 its part (cell); r5 starting place; r6 where to put the character, NONE when there is none
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8254D098, scenario_lookup_nested_datum, {
    const uint32_t squad = ctx.r3.u32, cell = Signed16(ctx.r4.u32), place = Signed16(ctx.r5.u32), characterOut = ctx.r6.u32;
    constexpr uint32_t kSquadBytes = 64, kCellBytes = 96, kPlaceBytes = 136;
    Store32(characterOut, kNone);
    if (Signed16(squad) == kNone || cell == kNone || place == kNone)
        return squad;
    // From one to the next: each has a list of the smaller ones
    const uint32_t level = Load32(kScenario), itsSquad = Load32(level + 912) + (squad & 0xFFFF) * kSquadBytes;
    const uint32_t itsCell = Load32(itsSquad + 52) + cell * kCellBytes, itsPlace = Load32(itsCell + 88) + place * kPlaceBytes;
    // The place doesn't say: ask the group
    int32_t character = Short(itsPlace + 40);
    if (character == -1)
        character = Short(itsCell + 8);
    if (character >= 0 && character < int32_t(Load32(level + 944)))
        Store32(characterOut, Load32(Load32(level + 948) + uint32_t(character) * 16 + 12));
    return squad;
})

#endif
