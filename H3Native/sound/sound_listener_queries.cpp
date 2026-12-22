// Which player hears a sound, and how strongly something is there by how far away it is.
//
// With a split screen several players sit at one console, and each has their own ears and eyes in the world.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820F8E38);  // sound_source_listener_distance_squared (r3 listener, r4 source; f1)
PPC_EXTERN_FUNC(sub_820F9050);  // sound_source_audible_from_listener
PPC_EXTERN_FUNC(sub_82165860);  // structure_cluster_get_sound_environment

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::Run;
    using objects::Single;

    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealMaximum = 0x82021694;     // FLT_MAX
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealThousandth = 0x8203AA78;  // 0.001
    constexpr uint32_t kDistanceScale = 0x82744484;   // a writable global real (1 in the image)
    constexpr uint32_t kListeners = 0x827D1F10;  // the sound system: the listeners (80 bytes each) and its time

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

    // The first player at this console, or -1
    uint32_t FirstOutputUser(const PPCContext& ctx)
    {
        // Which of the four places has a player?
        uint32_t players = objects::TlsSlot(ctx, 216) + 184;
        for (uint32_t i = 0; i < 4; i++)
            if (objects::Load32(players + i * 4) != objects::kNone)
                return i;
        return objects::kNone;
    }

    // How loud a sound is by its distance: from +52 to +56 it gets louder, up to +64 it is full, and at +68 it is
    // gone. Outside of that it is 0
    double SourceDistanceGain(uint32_t element, double distance)
    {
        double zero = Real(kRealZero);
        // From the definition to its part, and to the entry in it
        uint32_t tag = objects::RawTagAddress(objects::Load32(element + 12));
        uint32_t range = objects::Load32(tag + 48) + uint32_t(objects::Load8(element + 16)) * 68;
        uint32_t entry = objects::Load32(range + 60) + uint32_t(objects::Load16(element + 10)) * 92;
        uint32_t flags = objects::Load16(entry + 34);
        // It is always fully there
        if ((flags >> 2) & 1)
            return Real(kRealOne);
        if (((flags >> 3) & 1) == 0)
            distance = Single(Real(kDistanceScale) * distance);
        // Too near
        double start = Real(entry + 52);
        if (!(distance > start))
            return zero;
        // Too far away
        double end = Real(entry + 64);
        if (!(distance < end))
            return zero;
        // It comes...
        if (distance < Single(Real(entry + 56) + start))
            return Single(Single(distance - start) * Real(entry + 60));
        // ... is fully there...
        if (!(distance > Single(end - Real(entry + 68))))
            return Real(kRealOne);
        // ... and goes again
        return Single(Single(end - distance) * Real(entry + 72));
    }

    // How far a sound is from a listener, in the listener's scale. The two callers add up the squares in another
    // order, which matters for the rounding
    double ListenerDistance(const PPCContext& ctx, uint32_t source, uint32_t listener, bool yFirst)
    {
        // Where the camera of this player is. By Pythagoras
        uint32_t entry = objects::TlsSlot(ctx, 716) + listener * 968;
        double dy = Single(Real(source + 68) - Real(entry + 276));
        double dz = Single(Real(source + 72) - Real(entry + 280));
        double dx = Single(Real(source + 64) - Real(entry + 272));
        // The original adds in one of two orders, and that matters for the last digit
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
        // When one looks through a scope, all is nearer
        return Single(double(float(std::sqrt(squared))) * Real(entry + 380));
    }
}

// Gives the player who hears a sound best: the nearest one.
//   In:  r3 sound {+0 flags, +3 kind}; f1 least and f2 greatest distance; r6 where to put how far, or 0
//   Out: r3 = player at this console, or NONE
// (name unconfirmed)
H3_REPLACE_STORES(820F8C88, sound_find_nearest_listener, {
    uint32_t sound = ctx.r3.u32, out = ctx.r6.u32;
    double maximum = ctx.f1.f64, range = ctx.f2.f64;
    if (run == Run::Check && out >= 0x10000)
        stores.Watch(out, 4);
    // Unless one is found: very far away
    uint32_t farBits = objects::FloatRegisterBits(objects::Load32(kRealMaximum));
    uint32_t distanceBits = farBits;
    uint32_t listener = objects::kNone;
    auto finish = [&] {
        if (out != 0)
            stores.Store32(out, distanceBits);
        return listener;
    };
    // It doesn't come from a place in the world: the first player hears it
    if ((objects::Load8(sound + 3) & 0xF0) != 16)
    {
        if (maximum > Real(kRealThousandth))
            return finish();
        listener = FirstOutputUser(ctx);
        distanceBits = objects::FloatRegisterBits(objects::Load32(kRealZero));
        return finish();
    }
    // Compare the squares: that saves a square root
    double nearest = double(objects::LoadFloat(kRealMaximum));
    double minimum = Single(maximum * maximum);
    for (uint32_t i = 0; i < 4; i++)
    {
        if (objects::Load8(objects::Load32(kListeners) + 182 + i * 80) == 0)
            continue;
        // How far is it?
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
    // Can they hear it at all, or is there a wall in between?
    ctx.f1.f64 = Single(distance / range);
    if (h3::native::Call(ctx, base, sub_820F9050, listener, sound) & 0xFF)
        listener = objects::kNone;
    uint32_t flags = objects::Load16(sound);
    // Some sounds can always be heard
    if (((flags >> 8) & 1) || ((flags >> 11) & 1))
    {
        if (listener == objects::kNone)
            listener = FirstOutputUser(ctx);
        return finish();
    }
    // Too far away
    if (nearest > Single(range * range))
    {
        listener = objects::kNone;
        distanceBits = farBits;
    }
    return finish();
})

// Gives how strongly particles (smoke, sparks) are drawn by how far away the camera is: they come and go softly.
//   In:  r3 record {+4 flags, +20 particle system, +64 point}; r4 player, or NONE for the best of all
//   Out: f1 = 0 to 1
// (name unconfirmed)
H3_REPLACE_FLOAT(8214A218, particle_get_distance_fade, {
    uint32_t source = ctx.r3.u32, listener = ctx.r4.u32;
    uint32_t entry = objects::TlsSlot(ctx, 340) + 68;
    entry = objects::Load32(entry) + (objects::Load32(source + 20) & 0xFFFF) * 88;
    // By the room it is in, not by the distance
    if (objects::Load8(entry + 8) & 1)
    {
        // As large as the original's: the function that is called stores something in there
        h3::native::GuestFrame frame(ctx, base, 144 - 80);
        uint32_t environment = h3::native::Call(ctx, base, sub_82165860, objects::Load16(entry + 32), 0);
        if (environment != 0)
            return objects::LoadFloat(environment + 160);
        return objects::LoadFloat(kRealZero);
    }
    // Always fully there
    if (objects::Load32(source + 4) & 1)
        return objects::LoadFloat(kRealOne);
    if (listener != objects::kNone)
        return float(SourceDistanceGain(entry, ListenerDistance(ctx, source, listener, true)));
    // The greatest of all players at this console
    double best = double(objects::LoadFloat(kRealZero));
    uint32_t user = FirstOutputUser(ctx);
    for (int i = 0; i < 8 && user != objects::kNone; i++)
    {
        double gain = SourceDistanceGain(entry, ListenerDistance(ctx, source, user, false));
        if (!(best > gain))
            best = gain;
        // sub_820FC278: the next output user with a player.
        // On to the next one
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
