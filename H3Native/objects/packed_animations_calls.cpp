// Reading packed animations: how each bone (node) of a model is turned, where it is and how large, for one frame. And how the places of the
// bones are handed to the graphics chip.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses. types/animation_codecs.md lists the ways of packing.

#include "cseries/four_numbers.h"
#include "objects/call_helpers.h"
#include "objects/packed_animations.h"
#include "replace.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::packed_animations;
    using objects::Load32;
    using objects::LoadFloat;
    namespace ppc = cseries::ppc;

    // Reads one picture of an animation whose numbers are just there. Gives what the original leaves in r3 (see ReadPose)
    uint32_t ReadStoredPose(PPCContext& ctx, uint8_t* base, const StoredPose& stored, const PoseRequest& request, uint32_t& lastWithSizes)
    {
        return ReadPose(ctx, base, request, lastWithSizes,
            [&](uint32_t to, uint32_t which) {
                const FourMode fourMode(ctx);
                StoreTurn(to, LoadTurn(stored.turns + which * stored.turnStep));
            },
            [&](uint32_t to, uint32_t which) { Copy(to, stored.places + which * stored.placeStep, 12); },
            [&](uint32_t to, uint32_t which) { Store32(to, Load32(stored.sizes + which * stored.sizeStep)); });
    }
}

// Reads the pose of an animation that holds only one: for nodes that don't move while it plays.
//   In:  r3 the animation's data {.., +12 and +16 where the places and sizes begin, .., +32 the turns}; r4 how many nodes the model has; r9
//        1: only the first node may be moved, all others only turned; r10 for which nodes there are turns, places and sizes (three times
//        256 bits); stack +84 which nodes are wanted (256 bits), +92 where to note what was read (three times 256 bits), +100 the pose: for
//        each node {turn, +16 place, +28 size}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82309058, animation_codec_static_get_pose, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t data = ctx.r3.u32;
    const PoseRequest request = RequestOf(ctx);
    if (!HasAnyBit(request.wanted))
        return data;
    GuestFrame frame(ctx, base, 176);
    const StoredPose stored = { data + 32, 8, data + Load32(data + 12), 12, data + Load32(data + 16), 4 };
    uint32_t lastWithSizes = kNone;
    const uint32_t result = ReadStoredPose(ctx, base, stored, request, lastWithSizes);
    return lastWithSizes == kNone ? result : 0;  // the original counts nodes down in r3
})

// Reads one frame of an animation that keeps each turn in 8 bytes. Places and sizes aren't packed.
//   In:  r3 the animation's data {.., +12 and +16 where the places and sizes begin, +20, +24 and +28 how many bytes each node takes of the
//        turns, places and sizes, +32 the turns}; r4 how many nodes the model has; r5 which frame; r9, r10 and the stack: as for
//        animation_codec_static_get_pose
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8230A8F8, animation_codec_8byte_rotation_get_pose, {
    const uint32_t data = ctx.r3.u32, picture = ctx.r5.u32;
    const PoseRequest request = RequestOf(ctx);
    Store32(ctx.r1.u32 + 28, request.nodeCount);  // the original keeps it in its caller's memory
    if (!HasAnyBit(request.wanted))
        return data;
    GuestFrame frame(ctx, base, 192);
    const StoredPose stored = PoseOfPicture(data, picture, 8);
    uint32_t lastWithSizes = kNone;
    return ReadStoredPose(ctx, base, stored, request, lastWithSizes);
})

// Puts two places and turns together, one inside the other (a bone's place in the world, and how its skin was modelled), and stores
// them the way the graphics chip wants: three rows of four numbers.
//   In:  r3 the outer one, r4 the inner one: {size, +4 forward, +16 left, +28 up, +40 place}; r5 where to put the rows: 48 bytes
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82313C18, model_bone_make_rows, {
    const uint32_t outer = ctx.r3.u32, inner = ctx.r4.u32, rows = ctx.r5.u32;
    ctx.fpscr.enableFlushMode();  // as the console's vector unit does: numbers that are nearly 0 become 0
    const auto Read = [](uint32_t matrix, uint32_t at, uint32_t axis) { return LoadFloat(matrix + at + axis * 4); };
    const float outerSize = LoadFloat(outer), size = outerSize * LoadFloat(inner);
    float result[3][4];
    for (uint32_t axis = 0; axis < 3; ++axis)
    {
        // One number of an inner direction, seen from outside
        const auto Turned = [&](uint32_t at) {
            const float forward = Read(outer, 4, axis) * Read(inner, at, 0);
            const float left = Read(outer, 16, axis) * Read(inner, at, 1) + forward;
            return Read(outer, 28, axis) * Read(inner, at, 2) + left;
        };
        for (uint32_t column = 0; column < 3; ++column)
            result[axis][column] = Turned(4 + column * 12) * size;
        result[axis][3] = Turned(40) * outerSize + Read(outer, 40, axis);
    }
    for (uint32_t axis = 0; axis < 3; ++axis)
        for (uint32_t column = 0; column < 4; ++column)
            StoreFloat(rows + axis * 16 + column * 4, result[axis][column]);
    return outer;
})
