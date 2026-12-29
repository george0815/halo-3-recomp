// Angles and directions, and a few functions for sounds.
//
// A direction or a rotation can be written down in several ways: as a matrix (where do forward, left and up point?), as
// three angles, as an axis with one angle, or as a quaternion (four numbers). These functions go from one to another.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/vectors.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_sound.h"

#include <algorithm>
#include <cstdint>

H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(82081358, math_sine);  // sine (hooked: hooks/object_lighting_log.cpp)
H3_GAME_FUNCTION(82081428, math_cosine);  // cosine (hooked: hooks/player_effects.cpp)
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820F8C88, sound_find_nearest_listener);
H3_GAME_FUNCTION(820FA6F0, sound_permutation_bits_store);
H3_GAME_FUNCTION(82129AA8, sound_set_class_byte);
H3_GAME_FUNCTION(8213AAB8, sound_get_playing_tag);
H3_GAME_FUNCTION(82144000, game_asin);  // asin: arcsine
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::vectors;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;

    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kLeastSine = 0x82032938;  // -1.0
    constexpr uint32_t kLeastCosine = 0x82001F70;  // 0.0001 (a double)
    constexpr uint32_t kHalfTurn = 0x8274B814;  // half a turn, pi
    constexpr uint32_t kFullTurn = 0x8274B810;  // a full turn, 2 pi
    constexpr uint32_t kDirections = 0x820361A8;  // 1026 directions, evenly spread, of 12 bytes each

    // Calls one of the library's mathematical functions with one or two numbers
    double Calculate(PPCContext& ctx, uint8_t* base, PPCFunc& function, double number)
    {
        ctx.f1.f64 = number;
        Call(ctx, base, function);
        return Single(ctx.f1.f64);
    }
    double Calculate(PPCContext& ctx, uint8_t* base, PPCFunc& function, double number, double second)
    {
        ctx.f2.f64 = second;
        return Calculate(ctx, base, function, number);
    }
}

// Gives the three angles of a rotation: to the left or right (yaw), up or down (pitch), and tilted (roll).
//   In:  r3 matrix {size, +4 forward, +16 left, +28 up, position}; r4 where to put the three angles
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(821ECAC8, matrix_get_angles, {
    const uint32_t matrix = ctx.r3.u32, angles = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // How far does forward point up? That is the sine of the pitch. Rounding could have made it a bit more than 1
    const double sine = std::max(Real(kLeastSine), std::min(Real(matrix + 28), Real(kOne)));
    const double pitch = -Calculate(ctx, base, game_asin, sine);
    StoreFloat(angles + 4, pitch);
    const double cosine = Calculate(ctx, base, math_cosine, pitch);
    double sideways, forward;
    if (cosine > ppc::LoadDouble(kLeastCosine))
    {
        // The other two from how forward, left and up lie. atan2 gives an angle from the two sides of a triangle
        const double scale = Single(Real(kOne) / cosine);
        const double roll = Calculate(ctx, base, game_atan2, -Single(Real(matrix + 32) * scale), Single(Real(matrix + 36) * scale));
        sideways = -Single(Real(matrix + 16) * scale);
        forward = Single(Real(matrix + 4) * scale);
        StoreFloat(angles + 8, roll);
    }
    else
    {
        // Straight up or down, yaw and roll are the same thing; so take all as yaw
        sideways = Real(matrix + 8);
        forward = Real(matrix + 20);
        StoreFloat(angles + 8, Real(kZero));
    }
    StoreFloat(angles, Calculate(ctx, base, game_atan2, sideways, forward));
    return ctx.r3.u32;
})

// Gives around which axis a quaternion turns, and how far.
//   In:  r3 quaternion {x, y, z, w}; r4 where to put the angle; r5 where to put the axis
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820F26B0, quaternion_get_axis_angle, {
    const uint32_t quaternion = ctx.r3.u32, angleAt = ctx.r4.u32, axis = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // The axis is in x, y and z; make it 1 long
    Copy(axis, quaternion, 12);
    const double w = Real(quaternion + 12);
    Call(ctx, base, vector3d_normalize, axis);
    // Its length was the sine of half the angle, and w is the cosine
    const double angle = Single(Calculate(ctx, base, game_atan2, ctx.f1.f64, w) * Real(kRealTwo));
    StoreFloat(angleAt, angle);
    // More than half a turn: the other way round is shorter
    if (angle > Real(kHalfTurn))
    {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(axis + i, -Real(axis + i));
        StoreFloat(angleAt, Single(Real(kFullTurn) - angle));
    }
    return ctx.r3.u32;
})

// Fills in a cone, such as that of a spotlight: inside the inner angle all light, up to the outer one less and less.
//   In:  r3 cone {matrix, +52 inner angle, +56 its cosine, +60 outer angle, +64 its cosine, +68 flags}; r4 matrix: where it is and where it
//          points; r7 a flag; f1 inner and f2 outer angle
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8222DFF0, cone_initialize, {
    const uint32_t cone = ctx.r3.u32, matrix = ctx.r4.u32, flag = ctx.r7.u32;
    constexpr uint32_t kMatrixBytes = 52, kKinds = 3, kCone = 1, kGiven = 8, kIsReady = 0x10;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const double inner = ctx.f1.f64, outer = ctx.f2.f64;
    Call(ctx, base, memory_copy, cone, matrix, kMatrixBytes);
    // Comparing cosines is quicker than comparing angles, so keep them, too
    StoreFloat(cone + 52, inner);
    StoreFloat(cone + 56, Calculate(ctx, base, math_cosine, inner));
    StoreFloat(cone + 60, outer);
    StoreFloat(cone + 64, Calculate(ctx, base, math_cosine, outer));
    Store32(cone + 68, (Load32(cone + 68) & ~(kKinds | kGiven)) | kCone | (True(flag) ? kGiven : 0) | kIsReady);
    return ctx.r3.u32;
})

namespace
{
    // Whether sounds of this class may always use all their versions. The global definitions name the file with the classes
    bool UsesAllVersions(uint32_t sound)
    {
        constexpr uint32_t kClassBytes = 152, kAllVersions = 0x20;
        const uint32_t globals = Load32(kGameGlobalsTag), list = Load32(globals + 188) != 0 ? Load32(globals + 192) : 0;
        const uint32_t classes = Load32(TagData(Load32(list + 12)) + 4);
        return (Load16(classes + Signed8(Load8(sound + 2)) * kClassBytes + 10) & kAllVersions) != 0;
    }
}

// Notes which versions of a sound were played already, so that they all come once before any is repeated.
//   In:  r3 sound; r4 pitch range (12 bytes) {+6 where its bits are, +8 how many versions, in 6 bits}; r5 bits: one for each version
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820FA6F0, sound_permutation_bits_store, {
    const uint32_t sound = ctx.r3.u32, range = ctx.r4.u32, bits = ctx.r5.u32;
    const uint32_t word = ctx.r1.u32 + 36;  // where our caller has room for our third value
    GuestFrame frame(ctx, base, 16);
    if (UsesAllVersions(sound))
        return sound;
    // How many versions does the sound have? With one there is nothing to choose
    const uint32_t packed = Load32(range + 8), versions = Load8(kSoundTags + 4) != 0 ? packed >> 26 : packed >> 20 & 0x3F;
    if (versions <= 1)
        return sound;
    // The bits are written in the other order of bytes. One byte for 8 versions
    Store32(word, __builtin_bswap32(bits));
    return Call(ctx, base, memory_copy, Load32(Load32(kSoundTags) + 112) + Load16(range + 6) / 8, word, (versions + 7) / 8);
})

// Notes that a version of a sound was played.
//   In:  r3 sound's definition {+2 class, +6 its first pitch range}; r4 flags; r5 the sound that plays {+96 .., +152 a word for each part, 36
//          bytes apart}; r6 which part of it; r7 pitch range; r8 version; r9 bits: one for each version already played
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(821F9618, sound_permutation_played, {
    const uint32_t sound = ctx.r3.u32, flags = ctx.r4.u32, playing = ctx.r5.u32, part = ctx.r6.u32, whichRange = ctx.r7.u32, version = ctx.r8.u32,
                   bits = ctx.r9.u32;
    constexpr uint32_t kIsLoop = 0x30, kPartBytes = 36, kRangeBytes = 12;
    GuestFrame frame(ctx, base, 32);
    // A looping sound notes it for itself
    if ((Load32(flags) & kIsLoop) != 0 && Load32(playing + 96) != kNone)
    {
        Store32(playing + part * kPartBytes + 152, bits);
        return sound;
    }
    // Others note it for all sounds of the same kind; also which one was the last
    const uint32_t range = Load32(Load32(kSoundTags) + 64) + (SignedShort(sound + 6) + Signed16(whichRange)) * kRangeBytes;
    Call(ctx, base, sound_permutation_bits_store, sound, range, bits);
    return Call(ctx, base, sound_set_class_byte, range, sound, version);
})

// Marks those sounds of a kind that are farther away from everybody than a distance.
//   In:  r3 first sound {+16 position, +92 flags}; r4 definition; f1 distance
//   Out: r3 = NONE
// (name unconfirmed)
H3_REPLACE_INT(82129770, sounds_mark_out_of_reach, {
    const uint32_t first = ctx.r3.u32, definition = ctx.r4.u32;
    constexpr uint32_t kSoundBytes = 292, kIsOutOfReach = 0x10;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const double most = ctx.f1.f64;
    // Go along the sounds, from one to the next
    for (uint32_t sound = first; sound != kNone; sound = cseries::DataNextHandle(Load32(kLoopingSoundTable), sound))
    {
        const uint32_t data = Element(Load32(kLoopingSoundTable), sound, kSoundBytes);
        if (Call(ctx, base, sound_get_playing_tag, sound) != definition)
            continue;
        // How far away is the nearest one who listens? It looks from 0 up to any distance, and notes it in our frame
        const uint32_t nearest = frame.Address(0);
        ctx.f1.f64 = Real(kZero);
        ctx.f2.f64 = Real(kLargest);
        ctx.r6.u64 = nearest;
        Call(ctx, base, sound_find_nearest_listener, data + 16);
        if (!(Real(nearest) < most))
            Store8(data + 92, Load8(data + 92) | kIsOutOfReach);
    }
    return kNone;
})

// Turns a direction to a random side by a random angle: shots or splinters don't all go the same way.
//   In:  r3 the number from which the next random one is made; r7 direction; r10 where to put the new one; f1 least and f2 greatest angle
//   Out: r3 = where it was put
// (name unconfirmed)
H3_REPLACE_INT(821F6CA8, direction_randomize, {
    const uint32_t seed = ctx.r3.u32, direction = ctx.r7.u32, out = ctx.r10.u32;
    constexpr uint32_t kHowMany = 1026;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const double least = ctx.f1.f64, greatest = ctx.f2.f64;
    Copy(out, direction, 12);
    // Take one of the directions in a table at random. At right angles to that one and the given one is the axis
    const uint32_t chosen = frame.Address(0), axis = frame.Address(16);
    Copy(chosen, kDirections + NextRandomBelow(seed, kHowMany) * 12, 12);
    WriteVector(axis, Cross(ReadVector(direction), ReadVector(chosen)));
    // Make it 1 long. If it had no length, both directions were the same: leave it
    Call(ctx, base, vector3d_normalize, axis);
    if (!(ctx.f1.f64 > Real(kZero)))
        return out;
    // A second random number says how far to turn
    const double part = NextRandomUnit(seed), angle = Single(part * Single(greatest - least) + least);
    Store64(chosen, Load32(seed) >> 16);  // the original leaves it here; so do we
    const double cosine = Calculate(ctx, base, math_cosine, angle);
    ctx.f1.f64 = Calculate(ctx, base, math_sine, angle);
    ctx.f2.f64 = cosine;
    Call(ctx, base, vector3d_rotate_about_axis, out, axis);
    return out;
})
