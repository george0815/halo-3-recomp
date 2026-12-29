// Where a named place on a moving model is, and joining two movements into one.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"

#include <bit>
#include <cstdint>

H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
}

// Gives where one of the named places ("markers") on an object's model is in the world, for example the hand or the end of a weapon.
//   In:  r3 object, or -1; r4 (number of) the marker's name; r5 which of the markers with this name, or -1; r6 where to put the place
//   Out: r3 (bool) there is one
// (name unconfirmed)
H3_REPLACE_INT(8209CE98, object_get_marker_place, {
    constexpr uint32_t kGroupSize = 16, kMarkerSize = 36, kBoneSize = 52;
    const uint32_t object = ctx.r3.u32, name = ctx.r4.u32, which = ctx.r5.u32, out = ctx.r6.u32;
    if (object == kNone || which == kNone || out == 0)
        return 0;
    const uint32_t data = Data(ctx, object), kind = Load32(data);
    if (kind == kNone)
        return 0;
    const uint32_t model = Load32(TagData(kind) + 64);
    if (model == kNone)
        return 0;
    const uint32_t shape = Load32(TagData(model) + 12);
    if (shape == kNone)
        return 0;
    const uint32_t shapeData = TagData(shape), groups = Load32(shapeData + 64);  // {name, how many, the markers, ..}
    const int32_t count = int32_t(Load32(shapeData + 60));
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t group = groups + uint32_t(i) * kGroupSize;
        if (Load32(group) != name || int32_t(which) < 0 || int32_t(which) >= int32_t(Load32(group + 4)))
            continue;
        // {.., +2 (byte) the bone it is fixed to, .., +4 where, seen from that bone, ..}
        const uint32_t marker = Load32(group + 8) + which * kMarkerSize;
        const uint32_t bone = data + uint32_t(Short(data + 316)) + Load8(marker + 2) * kBoneSize;
        GuestFrame frame(ctx, base, 16);
        Call(ctx, base, matrix4x3_transform_point, bone, marker + 4, out);
        return 1;
    }
    return 0;
})

// Joins two movements into one: first the second, then the first. For example a hand on an arm, and the arm on a body.
//   In:  r3 and r4: the first and the second: {size, +4 forward, +16 left, +28 up, +40 place}, 52 bytes each
//        r5 out: where to put the result (it may be one of them)
//   Out: r3 = the same as r3
H3_REPLACE_INT(8209D1A0, matrix4x3_multiply, {
    constexpr uint32_t kForward = 1, kLeft = 4, kUp = 7, kPlace = 10, kNumbers = 13;
    ctx.fpscr.enableFlushMode();  // as the console's vector unit does: numbers that are nearly 0 become 0
    const uint32_t out = ctx.r5.u32;
    float first[kNumbers];
    float second[kNumbers];
    float result[kNumbers];
    for (uint32_t i = 0; i < kNumbers; ++i)
    {
        first[i] = objects::LoadFloat(ctx.r3.u32 + i * 4);
        second[i] = objects::LoadFloat(ctx.r4.u32 + i * 4);
    }
    // Turns one direction (or place) of the second by the first
    const auto Turn = [&](uint32_t from) {
        for (uint32_t i = 0; i < 3; ++i)
        {
            const float alongForward = first[kForward + i] * second[from];
            const float andLeft = first[kLeft + i] * second[from + 1] + alongForward;
            result[from + i] = first[kUp + i] * second[from + 2] + andLeft;
        }
    };
    // The sizes are multiplied, the directions and the place are turned. Then the place moves along with the first
    result[0] = first[0] * second[0];
    Turn(kForward);
    Turn(kLeft);
    Turn(kUp);
    Turn(kPlace);
    for (uint32_t i = 0; i < 3; ++i)
        result[kPlace + i] = result[kPlace + i] * first[0] + first[kPlace + i];
    for (uint32_t i = 0; i < kNumbers; ++i)
        Store32(out + i * 4, std::bit_cast<uint32_t>(result[i]));
    return ctx.r3.u32;
})
