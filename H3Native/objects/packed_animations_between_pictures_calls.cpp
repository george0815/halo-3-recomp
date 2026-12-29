// Reading packed animations between two of their pictures, so that a movement is smooth. types/animation_codecs.md lists the ways of
// packing.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/four_numbers.h"
#include "objects/call_helpers.h"
#include "objects/packed_animations.h"
#include "replace.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(820817B0, memory_copy_fast);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::packed_animations;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load32;
    using objects::Single;
    using h3::native::AllOf;
    using h3::native::Four;
    using h3::native::FourMode;
    using h3::native::LoadFour;
    using h3::native::LoadFourAnywhere;
    using h3::native::StoreFour;

    // The originals that read a whole pose keep some of what they get in the caller's part of the stack. They never look at it again, but
    // another function could find it there in memory that it hasn't set
    void KeepArguments(const PPCContext& ctx, const PoseRequest& request)
    {
        Store32(ctx.r1.u32 + 28, request.nodeCount);
        Store32(ctx.r1.u32 + 76, request.has);
    }

    // Between two numbers: `share` of the way from the first to the second
    double Between(double from, double to, double share) { return Single(Single(to - from) * share + from); }
    // The same for a place, three numbers
    void StorePlaceBetween(uint32_t to, uint32_t one, uint32_t next, double share)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(to + i, Between(Real(one + i), Real(next + i), share));
    }

    // A moment of an animation with keys: how far it is from the key before to the one behind it
    struct Moment
    {
        uint32_t picture;
        double now;  // the picture, and how far it is on the way to the next one

        double Since(uint32_t time) const { return Single(now - ToReal(time)); }
        double Until(uint32_t time) const { return Single(ToReal(time) - now); }
        // The numbers of the key before, and those of the next one; the same twice behind the last key
        double Share(const Keys& keys, uint32_t key) const
        {
            const uint32_t time = keys.Time(key);
            return Single(Single(1.0 / double(int32_t(keys.Time(key + 1) - time))) * Since(time));
        }
    };
    // The turn of a node at a moment. Both keys count by how near they are
    void StoreTurnAt(PPCContext& ctx, uint32_t to, const Keys& keys, const Moment& moment)
    {
        const uint32_t key = FindKey(keys, moment.picture), at = keys.values + key * 8;
        if (int32_t(key + 1) >= int32_t(keys.count))
        {
            const FourMode fourMode(ctx);
            StoreTurn(to, LoadTurn(at));
            return;
        }
        const float until = float(moment.Until(keys.Time(key + 1))), since = float(moment.Since(keys.Time(key)));
        const FourMode fourMode(ctx);
        StoreTurn(to, LoadTurn(at + 8) * AllOf(since) + LoadTurn(at) * AllOf(until));
    }
    // One or three numbers of a node at a moment
    void StoreNumbersAt(uint32_t to, const Keys& keys, const Moment& moment, uint32_t size)
    {
        const uint32_t key = FindKey(keys, moment.picture), at = keys.values + key * size;
        Copy(to, at, size);
        if (int32_t(key + 1) >= int32_t(keys.count))
            return;
        const double share = moment.Share(keys, key);
        for (uint32_t i = 0; i < size; i += 4)
            StoreFloat(to + i, Between(Real(to + i), Real(at + size + i), share));
    }

    // Reads the pose at a moment of an animation with keys. Each node looks for its own keys around that moment
    //   timeSize: how many bytes the number of a picture has
    uint32_t ReadPoseBetweenKeys(PPCContext& ctx, uint8_t* base, uint32_t timeSize)
    {
        const uint32_t data = ctx.r3.u32, picture = ctx.r5.u32;
        const double part = ctx.f1.f64;
        const PoseRequest request = RequestOf(ctx);
        KeepArguments(ctx, request);
        // (no node is wanted)
        if (!HasAnyBit(request.wanted))
            return data;
        GuestFrame frame(ctx, base, 416 - 80);
        ppc::FlushModeOff flushModeOff(ctx);
        const KeyedAnimation keyed = {data, timeSize};
        // The moment is a picture and a part of the way to the next one
        const Moment moment = {picture, Single(ToReal(picture) + part)};
        uint32_t lastWithSizes = kNone;
        return ReadPose(ctx, base, request, lastWithSizes,
            [&](uint32_t to, uint32_t which) { StoreTurnAt(ctx, to, keyed.Turns(which), moment); },
            [&](uint32_t to, uint32_t which) { StoreNumbersAt(to, keyed.Places(which), moment, 12); },
            [&](uint32_t to, uint32_t which) { StoreNumbersAt(to, keyed.Sizes(which), moment, 4); });
    }
}

// Gives how a node is turned between two pictures of an animation that doesn't pack its turns. Such animations are mixed by where a
// character aims or looks.
//   In:  r3 data: the animation's data {.., +20 how many bytes a node takes, .., +32 the turns, 16 bytes each}
//        r4 the node
//        r5 picture: the one picture
//        r6 other: the other one
//        r9 to: gets the turn
//        f1 share: how much the other one counts
//        f2 rest: how much the first one counts
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(82307BE0, animation_codec_blend_screen_get_rotation_between, {
    const uint32_t data = ctx.r3.u32, node = ctx.r4.u32, picture = ctx.r5.u32, other = ctx.r6.u32, to = ctx.r9.u32;
    const double share = ctx.f1.f64;
    const double rest = ctx.f2.f64;
    // All turns of this node, one for each picture
    const uint32_t turns = data + 32 + Load32(data + 20) * node;
    const Four one = LoadFourAnywhere(turns + picture * 16), next = LoadFourAnywhere(turns + other * 16);
    FourMode fourMode(ctx);
    // Add both, each as much as it counts, and make the result a proper turn again
    StoreTurn(to, next * AllOf(float(share)) + one * AllOf(float(rest)));
    return Load32(turns + other * 16);
})

// Gives how a node is turned in a picture of an animation that keeps each turn in 8 bytes.
//   In:  r3 data: the animation's data {.., +20 how many bytes a node takes, .., +32 the turns, 8 bytes each}
//        r4 the node
//        r5 the picture
//        r9 to: gets the turn
//   Out: r3 = the same as r3
H3_REPLACE_INT(82307F08, animation_codec_8byte_rotation_get_rotation, {
    const uint32_t data = ctx.r3.u32, node = ctx.r4.u32, picture = ctx.r5.u32, to = ctx.r9.u32;
    FourMode fourMode(ctx);
    // (four numbers of 2 bytes each)
    StoreTurn(to, LoadTurn(data + 32 + Load32(data + 20) * node + picture * 8));
    return data;
})

// The same between two pictures.
//   In:  r3 data: the animation's data {.., +20 how many bytes a node takes, .., +32 the turns, 8 bytes each}
//        r4 the node
//        r5 picture: the one picture
//        r6 other: the other one
//        r9 to: gets the turn
//        f1 share: how much the other one counts
//        f2 rest: how much the first one counts
//   Out: r3 = the same as r3
H3_REPLACE_INT(82307E48, animation_codec_8byte_rotation_get_rotation_between, {
    const uint32_t data = ctx.r3.u32, node = ctx.r4.u32, picture = ctx.r5.u32, other = ctx.r6.u32, to = ctx.r9.u32;
    const float share = float(ctx.f1.f64), rest = float(ctx.f2.f64);
    // The original keeps both in the caller's part of the stack
    StoreFloat(ctx.r1.u32 + 52, share);
    StoreFloat(ctx.r1.u32 + 60, rest);
    const uint32_t turns = data + 32 + Load32(data + 20) * node;
    FourMode fourMode(ctx);
    const Four one = LoadTurn(turns + picture * 8), next = LoadTurn(turns + other * 8);
    // Add both, each as much as it counts, and make the result a proper turn again
    StoreTurn(to, next * AllOf(share) + one * AllOf(rest));
    return data;
})

// Puts the numbers of a pose into the pose of another model that has its nodes in another order.
//   In:  r3 unused: isn't used
//        r4 map: {.., +20 for each node of the pose which node it is in the other model (2 bytes each), kNone if it isn't there}
//        r7 marks: which turns, places and sizes to copy (three times 256 bits)
//        r8 the pose: {turn, +16 place, +28 size} for each node
//        r10 to: gets it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823052D0, pose_copy_to_other_model, {
    const uint32_t unused = ctx.r3.u32, map = ctx.r4.u32, marks = ctx.r7.u32, pose = ctx.r8.u32, to = ctx.r10.u32;
    const auto Copied = [&](uint32_t mask, uint32_t at, auto copy) {
        ForEachNode(mask, [&](uint32_t node) {
            if (const uint32_t other = SignedShort(Load32(map + 20) + node * 2); other != kNone)
                copy(to + other * kPoseSize + at, pose + node * kPoseSize + at);
        });
    };
    // The turns, then the places, then the sizes, each only where the marks say so
    Copied(marks, 0, [](uint32_t place, uint32_t from) { StoreFour(place, LoadFour(from)); });
    Copied(marks + kMaskSize, kPlaceInPose, [&](uint32_t place, uint32_t from) { Call(ctx, base, memory_copy_fast, place, from, 12u); });
    // (The original would wait forever at a size whose node isn't in the other model)
    Copied(marks + kMaskSize * 2, kSizeInPose, [](uint32_t place, uint32_t from) { Store32(place, Load32(from)); });
    return unused;
})

// Reads the pose between two pictures of an animation that keeps each turn in 8 bytes. Places and sizes aren't packed.
//   In:  r3 data: the animation's data {.., +12 and +16 where the places and sizes begin, +20, +24 and +28 how many bytes each node
//          takes of the turns, places and sizes, +32 the turns}
//        r4 nodeCount: how many nodes the model has
//        r5 picture: the one picture
//        r6 other: the other one
//        r9 onlyFirst: 1: only the first node may be moved, all others only turned
//        r10 has: for which nodes there are turns, places and sizes (three times 256 bits)
//        r1 + 84 wanted: which nodes to read (256 bits)
//        r1 + 92 done: gets what was read (three times 256 bits)
//        r1 + 100 pose: gets the pose: {turn, +16 place, +28 size} for each node
//        f1 share: how much the other one counts
//        f2 rest: how much the first one counts, for the turns
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(8230B3F0, animation_codec_8byte_rotation_get_pose_between, {
    const uint32_t data = ctx.r3.u32, picture = ctx.r5.u32, other = ctx.r6.u32;
    const double share = ctx.f1.f64;
    const double rest = ctx.f2.f64;
    const PoseRequest request = RequestOf(ctx);
    // (no node is wanted)
    if (!HasAnyBit(request.wanted))
        return data;
    GuestFrame frame(ctx, base, 288);
    ppc::FlushModeOff flushModeOff(ctx);
    // Where do the two pictures lie?
    const StoredPose one = PoseOfPicture(data, picture, 8), next = PoseOfPicture(data, other, 8);
    uint32_t lastWithSizes = kNone;
    return ReadPose(ctx, base, request, lastWithSizes,
        // A turn: both added, each as much as it counts
        [&](uint32_t to, uint32_t which) {
            const uint32_t at = which * one.turnStep;
            const FourMode fourMode(ctx);
            StoreTurn(to, LoadTurn(next.turns + at) * AllOf(float(share)) + LoadTurn(one.turns + at) * AllOf(float(rest)));
        },
        [&](uint32_t to, uint32_t which) { StorePlaceBetween(to, one.places + which * one.placeStep, next.places + which * one.placeStep,
            share); },
        [&](uint32_t to, uint32_t which) {
            const uint32_t at = which * one.sizeStep;
            StoreFloat(to, Between(Real(one.sizes + at), Real(next.sizes + at), share));
        });
})

// Reads the pose between two pictures of an animation that has only some pictures of each node, its "keys". The number of a picture has
// 16 bits.
//   In:  r3 data: the animation's data (see KeyedAnimation in packed_animations.h)
//        r4 nodeCount: how many nodes the model has
//        r5 picture: the picture before
//        r9 onlyFirst: 1: only the first node may be moved, all others only turned
//        r10 has: for which nodes there are turns, places and sizes (three times 256 bits)
//        r1 + 84 wanted: which nodes to read (256 bits)
//        r1 + 92 done: gets what was read (three times 256 bits)
//        r1 + 100 pose: gets the pose: {turn, +16 place, +28 size} for each node
//        f1 part: how far it is to the next picture, 0 to 1
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(82310668, animation_codec_word_keyframe_get_pose_between, {
    Store32(ctx.r1.u32 + 36, ctx.r5.u32);  // (this one keeps the number of the picture, too)
    return ReadPoseBetweenKeys(ctx, base, 2);
})

// The same for an animation in which the number of a picture has 8 bits.
H3_REPLACE_INT(8230DE38, animation_codec_byte_keyframe_get_pose_between, {
    return ReadPoseBetweenKeys(ctx, base, 1);
})

// Reads the pose between two pictures of an animation that isn't packed at all. Such animations are mixed by where a character aims or
// looks.
//   In:  as for animation_codec_8byte_rotation_get_pose_between; the turns have 16 bytes each
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(82312590, animation_codec_blend_screen_get_pose_between, {
    const uint32_t data = ctx.r3.u32, picture = ctx.r5.u32, other = ctx.r6.u32;
    const double share = ctx.f1.f64;
    const double rest = ctx.f2.f64;
    const PoseRequest request = RequestOf(ctx);
    KeepArguments(ctx, request);
    Store8(ctx.r1.u32 + 71, ctx.r9.u32);
    StoreFloat(ctx.r1.u32 + 52, share);
    StoreFloat(ctx.r1.u32 + 60, rest);
    // (no node is wanted)
    if (!HasAnyBit(request.wanted))
        return data;
    GuestFrame frame(ctx, base, 336 - 80);
    ppc::FlushModeOff flushModeOff(ctx);
    // Where do the two pictures lie?
    const StoredPose one = PoseOfPicture(data, picture, 16), next = PoseOfPicture(data, other, 16);
    uint32_t lastWithSizes = kNone;
    return ReadPose(ctx, base, request, lastWithSizes,
        // A turn: both added, each as much as it counts
        [&](uint32_t to, uint32_t which) {
            const uint32_t at = which * one.turnStep;
            const Four turn = LoadFourAnywhere(one.turns + at), nextTurn = LoadFourAnywhere(next.turns + at);
            const FourMode fourMode(ctx);
            StoreTurn(to, nextTurn * AllOf(float(share)) + turn * AllOf(float(rest)));
        },
        [&](uint32_t to, uint32_t which) {
            const uint32_t at = which * one.placeStep;
            StorePlaceBetween(to, one.places + at, next.places + at, share);
        },
        [&](uint32_t to, uint32_t which) {
            const uint32_t at = which * one.sizeStep;
            StoreFloat(to, Between(Real(one.sizes + at), Real(next.sizes + at), share));
        });
})
