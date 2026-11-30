// Sound queries against the listeners (the nearest listener that can hear
// a source, and a source's distance gain), decompiled (docs/ROADMAP.md
// 6.3 milestone A; replace.h for the mechanism). Game state and tags are
// read in guest memory. Names are guesses ("name unconfirmed").

#ifdef H3_HAVE_TAG_LAYOUTS

#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820F8E38);  // sound_source_listener_distance_squared (r3 listener, r4 source; f1) (recompiled, pure)
PPC_EXTERN_FUNC(sub_820F9050);  // sound_source_audible_from_listener (native)
PPC_EXTERN_FUNC(sub_82165860);  // structure_cluster_get_sound_environment (native STORES: sth r3,22(r1))

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::Run;
    using objects::Single;

    // Reals (python: lis -32254 = 0x82020000 + 9500 = 0x8202251C; - 3720;
    // + 8700 - 800; lis -32252 = 0x82040000 - 21896; lis -32140 =
    // 0x82740000 + 17540).
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealMaximum = 0x82021694;     // FLT_MAX
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealThousandth = 0x8203AA78;
    constexpr uint32_t kDistanceScale = 0x82744484;   // a writable global real (1 in the image)
    // lis -32131 = 0x827D0000 + 7952: the sound listeners (4 x 80 bytes, +182 active byte).
    constexpr uint32_t kListeners = 0x827D1F10;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

    // The first output user with a player (player mapping globals, TLS 216,
    // +184), or -1.
    uint32_t FirstOutputUser(const PPCContext& ctx)
    {
        uint32_t players = objects::TlsSlot(ctx, 216) + 184;
        for (uint32_t i = 0; i < 4; i++)
            if (objects::Load32(players + i * 4) != objects::kNone)
                return i;
        return objects::kNone;
    }

    // sub_822B63D0 (r3 sound source element, TLS 340, f1 distance): its distance
    // gain from its sound tag (+12 datum; +48 pitch ranges, 68 bytes, by
    // the s8 +16; their +60 permutations, 92 bytes, by u16 +10): 1 when
    // the permutation's u16 +34 has bit 2; the distance (scaled by
    // kDistanceScale without bit 3) ramps up from +52 over +56 by +60 and
    // down to +64 over +68 by +72, 0 outside (+52, +64).
    double SourceDistanceGain(uint32_t element, double distance)
    {
        double zero = Real(kRealZero);
        uint32_t tag = objects::RawTagAddress(objects::Load32(element + 12));
        uint32_t range = objects::Load32(tag + 48) + uint32_t(objects::Load8(element + 16)) * 68;
        uint32_t entry = objects::Load32(range + 60) + uint32_t(objects::Load16(element + 10)) * 92;
        uint32_t flags = objects::Load16(entry + 34);
        if ((flags >> 2) & 1)
            return Real(kRealOne);
        if (((flags >> 3) & 1) == 0)
            distance = Single(Real(kDistanceScale) * distance);
        double start = Real(entry + 52);
        if (!(distance > start))
            return zero;
        double end = Real(entry + 64);
        if (!(distance < end))
            return zero;
        if (distance < Single(Real(entry + 56) + start))
            return Single(Single(distance - start) * Real(entry + 60));
        if (!(distance > Single(end - Real(entry + 68))))
            return Real(kRealOne);
        return Single(Single(end - distance) * Real(entry + 72));
    }

    // A listener's (TLS 716, 968 bytes: +272 position, +380 scale) distance
    // to the point at source +64, scaled. The two callers sum the squares
    // in different orders: y, z, x for one listener (yFirst), else z, x, y.
    double ListenerDistance(const PPCContext& ctx, uint32_t source, uint32_t listener, bool yFirst)
    {
        uint32_t entry = objects::TlsSlot(ctx, 716) + listener * 968;
        double dy = Single(Real(source + 68) - Real(entry + 276));
        double dz = Single(Real(source + 72) - Real(entry + 280));
        double dx = Single(Real(source + 64) - Real(entry + 272));
        double squared;
        if (yFirst)
        {
            squared = Single(dy * dy);
            squared = Single(dz * dz + squared);
            squared = Single(dx * dx + squared);
        }
        else
        {
            squared = Single(dz * dz);
            squared = Single(dx * dx + squared);
            squared = Single(dy * dy + squared);
        }
        return Single(double(float(std::sqrt(squared))) * Real(entry + 380));
    }
}

// sound_find_nearest_listener(r3 sound, f1 maximum, f2 range, r6 out real
// or null) -> a listener index or -1, out = the distance to it (0 or
// FLT_MAX when there is none). Sounds whose +3 byte's high nibble isn't 1
// use the first output user (none above 0.001 maximum). Else the nearest
// active listener (kListeners +182) at least maximum away
// (sub_820F8E38 gives squared distances), unless it can't hear the sound
// (sub_820F9050 with the distance / range); u16 +0 bits 8 / 11 fall back
// to the first output user, else a nearest beyond range gives -1 and
// FLT_MAX (name unconfirmed).
H3_REPLACE_STORES(820F8C88, sound_find_nearest_listener, {
    uint32_t sound = ctx.r3.u32, out = ctx.r6.u32;
    double maximum = ctx.f1.f64, range = ctx.f2.f64;
    if (run == Run::Check && out >= 0x10000)
        stores.Watch(out, 4);
    uint32_t farBits = objects::FloatRegisterBits(objects::Load32(kRealMaximum));
    uint32_t distanceBits = farBits;
    uint32_t listener = objects::kNone;
    auto finish = [&] {
        if (out != 0)
            stores.Store32(out, distanceBits);
        return listener;
    };
    if ((objects::Load8(sound + 3) & 0xF0) != 16)
    {
        if (maximum > Real(kRealThousandth))
            return finish();
        listener = FirstOutputUser(ctx);
        distanceBits = objects::FloatRegisterBits(objects::Load32(kRealZero));
        return finish();
    }
    double nearest = double(objects::LoadFloat(kRealMaximum));
    double minimum = Single(maximum * maximum);
    for (uint32_t i = 0; i < 4; i++)
    {
        if (objects::Load8(objects::Load32(kListeners) + 182 + i * 80) == 0)
            continue;
        h3::native::Call(ctx, base, sub_820F8E38, i, sound);
        double squared = ctx.f1.f64;
        if (!(squared < minimum) && squared < nearest)
        {
            listener = i;
            nearest = squared;
        }
    }
    double distance = double(float(std::sqrt(nearest)));
    distanceBits = objects::SingleBits(distance);
    ctx.f1.f64 = Single(distance / range);
    if (h3::native::Call(ctx, base, sub_820F9050, listener, sound) & 0xFF)
        listener = objects::kNone;
    uint32_t flags = objects::Load16(sound);
    if (((flags >> 8) & 1) || ((flags >> 11) & 1))
    {
        if (listener == objects::kNone)
            listener = FirstOutputUser(ctx);
        return finish();
    }
    if (nearest > Single(range * range))
    {
        listener = objects::kNone;
        distanceBits = farBits;
    }
    return finish();
})

// sound_source_get_listener_gain(r3 sound source, r4 listener or -1) ->
// the source's gain: with +8 bit 0, the +160 real of its cluster's sound
// environment (structure_cluster_get_sound_environment of u16 +32, 0
// without one); 1 with +4 bit 0; else the distance gain (sub_822B63D0)
// at the listener, or the largest over the output users' listeners
// (name unconfirmed).
H3_REPLACE_FLOAT(8214A218, sound_source_get_listener_gain, {
    uint32_t source = ctx.r3.u32, listener = ctx.r4.u32;
    uint32_t entry = objects::TlsSlot(ctx, 340) + 68;
    entry = objects::Load32(entry) + (objects::Load32(source + 20) & 0xFFFF) * 88;
    if (objects::Load8(entry + 8) & 1)
    {
        // Its frame (144 bytes) holds the sth r3,22(r1) of the callee.
        h3::native::GuestFrame frame(ctx, base, 144 - 80);
        uint32_t environment = h3::native::Call(ctx, base, sub_82165860, objects::Load16(entry + 32), 0);
        if (environment != 0)
            return objects::LoadFloat(environment + 160);
        return objects::LoadFloat(kRealZero);
    }
    if (objects::Load32(source + 4) & 1)
        return objects::LoadFloat(kRealOne);
    if (listener != objects::kNone)
        return float(SourceDistanceGain(entry, ListenerDistance(ctx, source, listener, true)));
    double best = double(objects::LoadFloat(kRealZero));
    uint32_t user = FirstOutputUser(ctx);
    for (int i = 0; i < 8 && user != objects::kNone; i++)
    {
        double gain = SourceDistanceGain(entry, ListenerDistance(ctx, source, user, false));
        if (!(best > gain))
            best = gain;
        // sub_820FC278: the next output user with a player.
        uint32_t next = objects::kNone;
        uint32_t players = objects::TlsSlot(ctx, 216) + 184;
        for (uint32_t j = user + 1; j < 4 && next == objects::kNone; j++)
            if (objects::Load32(players + j * 4) != objects::kNone)
                next = j;
        user = next;
    }
    return float(best);
})

#endif
