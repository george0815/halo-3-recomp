// Reading a picture of an animation that has only some pictures of each node, its "keys"; what is between them is calculated.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/four_numbers.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "objects/packed_animations.h"

#include <bit>
#include <cmath>
#include <cstdint>


namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::GuestFrame;
    using objects::Single;
    using h3::native::AllOf;
    using h3::native::FourMode;

    using namespace h3::native::packed_animations;
    using h3::native::AllOf;
    using h3::native::FourMode;

    double FromWhole(uint32_t value) { return Single(double(int32_t(value))); }

    // The turn of a node in a picture. If the picture is no key, the keys before and behind it count by how near they are
    void StoreTurnOf(PPCContext& ctx, uint32_t to, const Keys& keys, uint32_t picture)
    {
        const uint32_t key = FindKey(keys, picture), time = keys.Time(key), at = keys.values + key * 8;
        if (time == picture)
        {
            const FourMode fourMode(ctx);
            StoreTurn(to, LoadTurn(at));
            return;
        }
        const float since = float(FromWhole(picture - time)), until = float(FromWhole(keys.Time(key + 1) - picture));
        const FourMode fourMode(ctx);
        StoreTurn(to, LoadTurn(at + 8) * AllOf(since) + LoadTurn(at) * AllOf(until));
    }
    // A place (three numbers) or a size (one number) in a picture. After the last key nothing changes any more
    void StoreNumbersOf(uint32_t to, const Keys& keys, uint32_t picture, uint32_t size)
    {
        const uint32_t key = FindKey(keys, picture), time = keys.Time(key), at = keys.values + key * size;
        Copy(to, at, size);
        if (int32_t(key + 1) >= int32_t(keys.count) || time == picture)
            return;
        const double oneOverTime = Single(1.0 / double(int32_t(keys.Time(key + 1) - time)));
        const double share = Single(oneOverTime * Single(FromWhole(picture) - FromWhole(time)));
        for (uint32_t i = 0; i < size; i += 4)
            StoreFloat(to + i, Single(std::fma(Single(Real(at + size + i) - Real(to + i)), share, Real(to + i))));
    }

    // timeSize: how many bytes the number of a picture has
    uint32_t ReadPoseWithKeys(PPCContext& ctx, uint8_t* base, uint32_t timeSize)
    {
        const uint32_t data = ctx.r3.u32, picture = ctx.r5.u32;
        const PoseRequest request = RequestOf(ctx);
        if (!HasAnyBit(request.wanted))
            return data;
        GuestFrame frame(ctx, base, 400 - 80);
        const KeyedAnimation keyed = {data, timeSize};
        uint32_t lastWithSizes = kNone;
        return ReadPose(ctx, base, request, lastWithSizes,
            [&](uint32_t to, uint32_t which) { StoreTurnOf(ctx, to, keyed.Turns(which), picture); },
            [&](uint32_t to, uint32_t which) { StoreNumbersOf(to, keyed.Places(which), picture, 12); },
            [&](uint32_t to, uint32_t which) { StoreNumbersOf(to, keyed.Sizes(which), picture, 4); });
    }
}

// Reads the pose of one picture of an animation that has only some pictures of each node, its "keys". The number of a picture has 8
// bits. types/animation_codecs.md lists the ways of packing.
//   In:  r3 data: the animation's data (see KeyedAnimation in packed_animations.h)
//        r4 nodeCount: how many nodes the model has
//        r5 the picture
//        r9 onlyFirst: (byte) 1: only the first node may be moved, all others only turned
//        r10 has: for which nodes there are turns, places and sizes (three times 256 bits). On the stack: +84 which nodes to read (256
//          bits), +92 gets what was read (three times 256 bits), +100 gets the pose: {turn, +16 place, +28 size} for each node
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(8230CA68, animation_codec_byte_keyframe_get_pose, {
    ppc::FlushModeOff flushModeOff(ctx);
    return ReadPoseWithKeys(ctx, base, 1);
})

// The same for an animation in which the number of a picture has 16 bits.
//   In:  r3 data: the animation's data (see KeyedAnimation in packed_animations.h)
//        r4 nodeCount: how many nodes the model has
//        r5 the picture
//        r9 onlyFirst: (byte) 1: only the first node may be moved, all others only turned
//        r10 has: for which nodes there are turns, places and sizes (three times 256 bits). On the stack: +84 which nodes to read (256
//          bits), +92 gets what was read (three times 256 bits), +100 gets the pose: {turn, +16 place, +28 size} for each node
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(8230F238, animation_codec_word_keyframe_get_pose, {
    ppc::FlushModeOff flushModeOff(ctx);
    return ReadPoseWithKeys(ctx, base, 2);
})
