// The camera behind a vehicle or behind a player who carries something heavy, and a way through the level's file.
//
// Such a camera moves on a "track": a curve from "looking up" to "looking down", given by a few points, each with the
// direction there.
//
// These versions keep what they want to change in "stores", and it is written at the end. "stores.Watch" is for the check
// against the original function: it compares these bytes as well.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_8219D018);  // quaternion_transform_vector: quaternion_rotate_vector (r3 quaternion, r4 vector, r5 out)
PPC_EXTERN_FUNC(sub_822962D0);  // points_interpolate_cubic: spline_interpolate (r3 out, r4-r7 points, f1-f3)

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::Run;
    using objects::Single;

    constexpr uint32_t kGlobalGameGlobals = 0x827CF604;  // the game's globals: values that count for the whole game
    constexpr uint32_t kGlobalScenario = 0x827CFF08;  // the level's definition (the "scenario")
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kDefaultPosition = 0x8203AA90;  // (0, 0, 0)
    constexpr uint32_t kDefaultForward = 0x8203AACC;  // (1, 0, 0): forward
    constexpr uint32_t kControlPointBytes = 28;  // camera_track_control_point_block: point, quaternion

    // The track the original picks: the r3 tag's +24 block of tag references (16 bytes, datum +12), element 1 when
    // r7's byte is set (clamped to the last), else matg Camera[0] +12 (default unit camera track).
    uint32_t TrackDatum(uint32_t self, uint32_t select)
    {
        int32_t count = int32_t(objects::Load32(self + 24));
        if (count != 0)
        {
            // The second track is for a special case; if there is only one, take that
            int32_t index = (select & 0xFF) != 0 ? 1 : 0;
            if (index > count - 1)
                index = count - 1;
            uint32_t element = objects::Load32(self + 28) + uint32_t(index) * 16;
            if (element != 0)
            {
                uint32_t datum = objects::Load32(element + 12);
                if (datum != objects::kNone)
                    return datum;
            }
        }
        // It has none of its own: the one that is for all units
        return objects::Load32(objects::Load32(objects::Load32(kGlobalGameGlobals) + 252) + 12);
    }

    void StoreWords(GuestStores& stores, uint32_t out, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            stores.Store32(out + i, objects::Load32(from + i));
    }
}

// Gives where a camera is on its track, and in which direction it looks.
//   In:  r3 definition of the camera {+24 tracks}; f1 where on the track, 0 to 1; r5 and r6 where to put direction
//        and place, or 0; r7 1 the second track
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(82295D08, camera_track_evaluate, {
    uint32_t self = ctx.r3.u32, outForward = ctx.r5.u32, outPosition = ctx.r6.u32;
    double t = ctx.f1.f64;
    if (run == Run::Check)
    {
        if (outForward >= 0x10000)
            stores.Watch(outForward, 12);
        if (outPosition >= 0x10000)
            stores.Watch(outPosition, 12);
    }
    // Which track is it, and how many points does it have?
    uint32_t tag = objects::RawTagAddress(TrackDatum(self, ctx.r7.u32));
    int32_t count = tag != 0 ? int32_t(objects::Load32(tag + 4)) : 0;
    // A curve needs four points. Else: straight ahead, no distance
    if (tag == 0 || count < 4)
    {
        if (outForward != 0)
            StoreWords(stores, outForward, kDefaultForward);
        if (outPosition != 0)
            StoreWords(stores, outPosition, kDefaultPosition);
        return self;
    }
    // Between which points is it?
    double span = Single(double(int64_t(count - 1)));
    double step = Single(double(objects::LoadFloat(kRealOne)) / span);
    int32_t first = int16_t(uint16_t(objects::TruncateToInt32(Single(span * t))));
    int32_t segment = first;
    // We need this one and the three after it; near the end go back a bit
    if (first > 0)
    {
        int32_t i = first;
        do
        {
            if (i + 4 <= count && i <= first - 1)
                break;
            i--;
        } while (i > 0);
        segment = int16_t(uint16_t(i));
    }
    uint32_t points = objects::Load32(tag + 8);
    uint32_t point = points + uint32_t(segment * int32_t(kControlPointBytes));
    // The outputs must not be control points the second spline reads.
    // If they lie on each other, the order matters: let the original function handle it
    auto inPoints = [&](uint32_t out) {
        return out != 0 && out + 12 > point && out < point + 4 * kControlPointBytes;
    };
    if (inPoints(outForward))
        return std::nullopt;
    // The curve needs three times: of the first point, between two points, and the moment that is wanted
    double u = Single(double(float(double(int64_t(segment)))) * step);
    auto interpolate = [&](uint32_t out, uint32_t p0, uint32_t p1, uint32_t p2, uint32_t p3) {
        ctx.f1.f64 = u;
        ctx.f2.f64 = step;
        ctx.f3.f64 = t;
        h3::native::Call(ctx, base, sub_822962D0, out, p0, p1, p2, p3);
    };
    uint32_t result = self;
    if (outForward != 0)
    {
        // Room for a direction, a quaternion, and what the function that is called gives us
        h3::native::GuestFrame frame(ctx, base, 112);
        // The direction: turn "forward" by what each of the four points says, and put the curve through these
        uint32_t axis = frame.Address(0), quaternion = frame.Address(16), rotated = frame.Address(32),
                 out = frame.Address(80);
        uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
        // "Forward" is the x axis: (1, 0, 0)
        h3::GuestRef<uint32_t>(axis) = objects::FloatRegisterBits(objects::Load32(kRealOne));
        h3::GuestRef<uint32_t>(axis + 4) = zero;
        h3::GuestRef<uint32_t>(axis + 8) = zero;
        for (uint32_t k = 0; k < 4; k++)
        {
            // The turn at this point: four numbers (a quaternion)
            uint32_t from = point + k * kControlPointBytes + 12;
            for (uint32_t i = 0; i < 16; i += 4)
                h3::GuestRef<uint32_t>(quaternion + i) = objects::Load32(from + i);
            h3::native::Call(ctx, base, sub_8219D018, quaternion, axis, rotated + k * 12);
        }
        // Now the curve through all four
        interpolate(out, rotated, rotated + 12, rotated + 24, rotated + 36);
        StoreWords(stores, outForward, out);
        result = outForward;
    }
    if (outPosition != 0)
    {
        h3::native::GuestFrame frame(ctx, base, 16);
        // The place: a curve through the four points
        uint32_t out = frame.Address(0);
        interpolate(out, point, point + kControlPointBytes, point + 2 * kControlPointBytes,
            point + 3 * kControlPointBytes);
        StoreWords(stores, outPosition, out);
        result = outPosition;
    }
    return result;
})

// Gives the character that a level's builder wants at a starting place. The place can say it itself, or its group.
//   In:  r3 squad; r4 its part (cell); r5 starting place; r6 where to put the character, NONE when there is none
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8254D098, scenario_lookup_nested_datum, {
    uint32_t out = ctx.r6.u32;
    if (run == Run::Check && out >= 0x10000)
        stores.Watch(out, 4);
    stores.Store32(out, objects::kNone);
    int32_t a = int16_t(uint16_t(ctx.r3.u32)), b = int16_t(uint16_t(ctx.r4.u32)), c = int16_t(uint16_t(ctx.r5.u32));
    // One of them is missing
    if (a == -1 || b == -1 || c == -1)
        return ctx.r3.u32;
    uint32_t scenario = objects::Load32(kGlobalScenario);
    // From one to the next
    uint32_t first = objects::Load32(scenario + 912) + ((ctx.r3.u32 << 6) & 0x003FFFC0);
    uint32_t second = objects::Load32(first + 52) + uint32_t(b * 96);
    uint32_t third = objects::Load32(second + 88) + uint32_t(c * 136);
    int32_t index = objects::LoadS16(third + 40);
    // The place doesn't say: ask the group
    if (index == -1)
        index = objects::LoadS16(second + 8);
    if (index < 0 || index >= int32_t(objects::Load32(scenario + 944)))
        return ctx.r3.u32;
    stores.Store32(out, objects::Load32(objects::Load32(scenario + 948) + uint32_t(index) * 16 + 12));
    return ctx.r3.u32;
})

#endif
