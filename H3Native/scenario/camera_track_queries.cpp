// Camera track evaluation (a 'trak' tag's control points interpolated into
// a forward vector and a position) and a scenario lookup through three
// nested blocks, decompiled as H3_REPLACE_STORES (docs/ROADMAP.md 6.3
// milestone A; replace.h for the mechanism). Tags are read in guest memory
// the way the originals read them (RawTagAddress, no checks). Names are
// guesses ("name unconfirmed").

#ifdef H3_HAVE_TAG_LAYOUTS

#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_8219D018);  // quaternion_rotate_vector (r3 quaternion, r4 vector, r5 out) (recompiled leaf; writes r5 only)
PPC_EXTERN_FUNC(sub_822962D0);  // spline_interpolate (r3 out, r4-r7 points, f1-f3) (recompiled leaf; writes r3 only)

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::Run;
    using objects::Single;

    // lis -32131 = 0x827D0000 - 2556: the game globals ('matg') tag
    // address; - 248: the global scenario.
    constexpr uint32_t kGlobalGameGlobals = 0x827CF604;
    constexpr uint32_t kGlobalScenario = 0x827CFF08;
    // lis -32254 = 0x82020000 + 9500 (0.0); - 800 from it = 0x820221FC (1.0).
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    // lis -32252 = 0x82040000 - 21872: the default position (3 reals);
    // + 60: the default forward vector (1, 0, 0).
    constexpr uint32_t kDefaultPosition = 0x8203AA90;
    constexpr uint32_t kDefaultForward = 0x8203AACC;
    constexpr uint32_t kControlPointBytes = 28;  // camera_track_control_point_block: point, quaternion

    // The track the original picks: the r3 tag's +24 block of tag
    // references (16 bytes, datum +12), element 1 when r7's byte is set
    // (clamped to the last), else matg Camera[0] +12 (default unit camera
    // track).
    uint32_t TrackDatum(uint32_t self, uint32_t select)
    {
        int32_t count = int32_t(objects::Load32(self + 24));
        if (count != 0)
        {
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
        return objects::Load32(objects::Load32(objects::Load32(kGlobalGameGlobals) + 252) + 12);
    }

    void StoreWords(GuestStores& stores, uint32_t out, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            stores.Store32(out + i, objects::Load32(from + i));
    }
}

// camera_track_evaluate(r3 tag with a track reference block, r5 out
// forward or null, r6 out position or null, r7 byte (second track), f1
// t in 0..1) -> r3 as the original leaves it (r6, else r5, else entry
// r3). With fewer than 4 control points (or no track tag) the defaults
// at 0x8203AACC / 0x8203AA90. Else segment s = int(t * (n - 1)) (s16),
// lowered until s + 4 <= n (and at least once when positive); forward =
// the spline through (1, 0, 0) rotated by control points s..s+3's
// quaternions, position = the spline through their points, both at u =
// s / (n - 1) with step 1 / (n - 1) (sub_822962D0) (name unconfirmed).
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
    uint32_t tag = objects::RawTagAddress(TrackDatum(self, ctx.r7.u32));
    int32_t count = tag != 0 ? int32_t(objects::Load32(tag + 4)) : 0;
    if (tag == 0 || count < 4)
    {
        if (outForward != 0)
            StoreWords(stores, outForward, kDefaultForward);
        if (outPosition != 0)
            StoreWords(stores, outPosition, kDefaultPosition);
        return self;
    }
    double span = Single(double(int64_t(count - 1)));
    double step = Single(double(objects::LoadFloat(kRealOne)) / span);
    int32_t first = int16_t(uint16_t(objects::TruncateToInt32(Single(span * t))));
    int32_t segment = first;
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
    auto inPoints = [&](uint32_t out) {
        return out != 0 && out + 12 > point && out < point + 4 * kControlPointBytes;
    };
    if (inPoints(outForward))
        return std::nullopt;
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
        // The original's stack: (1, 0, 0), a quaternion copy, 4 rotated
        // vectors; the spline's output kept here and recorded.
        h3::native::GuestFrame frame(ctx, base, 112);
        uint32_t axis = frame.Address(0), quaternion = frame.Address(16), rotated = frame.Address(32),
                 out = frame.Address(80);
        uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
        h3::GuestRef<uint32_t>(axis) = objects::FloatRegisterBits(objects::Load32(kRealOne));
        h3::GuestRef<uint32_t>(axis + 4) = zero;
        h3::GuestRef<uint32_t>(axis + 8) = zero;
        for (uint32_t k = 0; k < 4; k++)
        {
            uint32_t from = point + k * kControlPointBytes + 12;
            for (uint32_t i = 0; i < 16; i += 4)
                h3::GuestRef<uint32_t>(quaternion + i) = objects::Load32(from + i);
            h3::native::Call(ctx, base, sub_8219D018, quaternion, axis, rotated + k * 12);
        }
        interpolate(out, rotated, rotated + 12, rotated + 24, rotated + 36);
        StoreWords(stores, outForward, out);
        result = outForward;
    }
    if (outPosition != 0)
    {
        h3::native::GuestFrame frame(ctx, base, 16);
        uint32_t out = frame.Address(0);
        interpolate(out, point, point + kControlPointBytes, point + 2 * kControlPointBytes,
            point + 3 * kControlPointBytes);
        StoreWords(stores, outPosition, out);
        result = outPosition;
    }
    return result;
})

// scenario_lookup_nested_datum(r3 s16 a, r4 s16 b, r5 s16 c, r6 out) ->
// entry r3; out = NONE, then (none of a, b, c NONE) the scenario's +912
// block (64 bytes) [a] +52 block (96) [b] +88 block (136) [c] s16 +40
// (its +8 s16 when that is NONE) as an index into the +944 block (16
// bytes): its +12 datum, when in range (name unconfirmed).
H3_REPLACE_STORES(8254D098, scenario_lookup_nested_datum, {
    uint32_t out = ctx.r6.u32;
    if (run == Run::Check && out >= 0x10000)
        stores.Watch(out, 4);
    stores.Store32(out, objects::kNone);
    int32_t a = int16_t(uint16_t(ctx.r3.u32)), b = int16_t(uint16_t(ctx.r4.u32)), c = int16_t(uint16_t(ctx.r5.u32));
    if (a == -1 || b == -1 || c == -1)
        return ctx.r3.u32;
    uint32_t scenario = objects::Load32(kGlobalScenario);
    uint32_t first = objects::Load32(scenario + 912) + ((ctx.r3.u32 << 6) & 0x003FFFC0);
    uint32_t second = objects::Load32(first + 52) + uint32_t(b * 96);
    uint32_t third = objects::Load32(second + 88) + uint32_t(c * 136);
    int32_t index = objects::LoadS16(third + 40);
    if (index == -1)
        index = objects::LoadS16(second + 8);
    if (index < 0 || index >= int32_t(objects::Load32(scenario + 944)))
        return ctx.r3.u32;
    stores.Store32(out, objects::Load32(objects::Load32(scenario + 948) + uint32_t(index) * 16 + 12));
    return ctx.r3.u32;
})

#endif
