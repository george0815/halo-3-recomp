// Which player hears a sound, and how strongly something is there by how far away it is.
//
// With a split screen several players sit at one console, and each has their own ears and eyes in the world.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_sound.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(820F8E38, sound_get_distance);  // sound_source_listener_distance_squared (r3 listener, r4 source; f1)
H3_GAME_FUNCTION(820F9050, sound_source_audible_from_listener);
H3_GAME_FUNCTION(82165860, structure_cluster_get_sound_environment);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::FloatRegisterBits;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadFloat;
    using objects::RawTagAddress;
    using objects::Single;
    using objects::SingleBits;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are

    constexpr uint32_t kRealThousandth = 0x8203AA78;  // 0.001

    // The first player at this console, or -1
    uint32_t FirstOutputUser(const PPCContext& ctx)
    {
        // Which of the four places has a player?
        uint32_t players = TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184;
        for (uint32_t i = 0; i < 4; i++)
            if (Load32(players + i * 4) != kNone)
                return i;
        return kNone;
    }

    // How loud a sound is by its distance: from +52 to +56 it gets louder, up to +64 it is full, and at +68 it is
    // gone. Outside of that it is 0
    double SourceDistanceGain(uint32_t element, double distance)
    {
        double zero = Real(kZero);
        // From the definition to its part, and to the entry in it
        uint32_t tag = RawTagAddress(Load32(element + 12));
        uint32_t range = Load32(tag + 48) + uint32_t(Load8(element + 16)) * 68;
        uint32_t entry = Load32(range + 60) + uint32_t(Load16(element + 10)) * 92;
        uint32_t flags = Load16(entry + 34);
        // It is always fully there
        if ((flags >> 2) & 1)
            return Real(kOne);
        if (((flags >> 3) & 1) == 0)
            distance = Single(Real(kParticleDistanceScale) * distance);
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
            return Real(kOne);
        // ... and goes again
        return Single(Single(end - distance) * Real(entry + 72));
    }

    // How far a sound is from a listener, in the listener's scale. The two callers add up the squares in another
    // order, which matters for the rounding
    double ListenerDistance(const PPCContext& ctx, uint32_t source, uint32_t listener, bool yFirst)
    {
        // Where the camera of this player is. By Pythagoras
        uint32_t entry = TlsSlot(ctx, tls::kObservers) + listener * 968;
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
H3_REPLACE_INT(820F8C88, sound_find_nearest_listener, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t sound = ctx.r3.u32, out = ctx.r6.u32;
    const double maximum = ctx.f1.f64, range = ctx.f2.f64;
    // Unless one is found: very far away
    const uint32_t farBits = FloatRegisterBits(Load32(kLargest));
    uint32_t distanceBits = farBits;
    uint32_t listener = kNone;
    auto finish = [&] {
        if (out != 0)
            Store32(out, distanceBits);
        return listener;
    };
    // It doesn't come from a place in the world: the first player hears it
    if ((Load8(sound + 3) & 0xF0) != 16)
    {
        if (maximum > Real(kRealThousandth))
            return finish();
        listener = FirstOutputUser(ctx);
        distanceBits = FloatRegisterBits(Load32(kZero));
        return finish();
    }
    // Compare the squares: that saves a square root
    double nearest = Real(kLargest);
    const double minimum = Single(maximum * maximum);
    for (uint32_t i = 0; i < 4; i++)
    {
        if (Load8(Load32(kSoundSystem) + 182 + i * 80) == 0)
            continue;
        // How far is it?
        Call(ctx, base, sound_get_distance, i, sound);
        const double squared = ctx.f1.f64;
        if (!(squared < minimum) && squared < nearest)
        {
            listener = i;
            nearest = squared;
        }
    }
    const double distance = double(float(std::sqrt(nearest)));
    distanceBits = SingleBits(distance);
    // Can they hear it at all, or is there a wall in between?
    ctx.f1.f64 = Single(distance / range);
    if (Call(ctx, base, sound_source_audible_from_listener, listener, sound) & 0xFF)
        listener = kNone;
    const uint32_t flags = Load16(sound);
    // Some sounds can always be heard
    if (((flags >> 8) & 1) || ((flags >> 11) & 1))
    {
        if (listener == kNone)
            listener = FirstOutputUser(ctx);
        return finish();
    }
    // Too far away
    if (nearest > Single(range * range))
    {
        listener = kNone;
        distanceBits = farBits;
    }
    return finish();
})

// Gives how strongly particles (smoke, sparks) are drawn by how far away the camera is: they come and go softly.
//   In:  r3 record {+4 flags, +20 particle system, +64 point}; r4 player, or NONE for the best of all
//   Out: f1 = 0 to 1
// (name unconfirmed)
H3_REPLACE_FLOAT(8214A218, particle_get_distance_fade, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t source = ctx.r3.u32, listener = ctx.r4.u32;
    uint32_t entry = TlsSlot(ctx, tls::kParticleSystems) + 68;
    entry = Load32(entry) + (Load32(source + 20) & 0xFFFF) * 88;
    // By the room it is in, not by the distance
    if (Load8(entry + 8) & 1)
    {
        // As large as the original's: the function that is called stores something in there
        GuestFrame frame(ctx, base, 144 - 80);
        const uint32_t environment = Call(ctx, base, structure_cluster_get_sound_environment, Load16(entry + 32), 0);
        if (environment != 0)
            return LoadFloat(environment + 160);
        return LoadFloat(kZero);
    }
    // Always fully there
    if (Load32(source + 4) & 1)
        return LoadFloat(kOne);
    if (listener != kNone)
        return float(SourceDistanceGain(entry, ListenerDistance(ctx, source, listener, true)));
    // The greatest of all players at this console
    double best = Real(kZero);
    uint32_t user = FirstOutputUser(ctx);
    for (int i = 0; i < 8 && user != kNone; i++)
    {
        const double gain = SourceDistanceGain(entry, ListenerDistance(ctx, source, user, false));
        if (!(best > gain))
            best = gain;
        // sub_820FC278: the next output user with a player.
        // On to the next one
        uint32_t next = kNone;
        const uint32_t players = TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184;
        for (uint32_t j = user + 1; j < 4 && next == kNone; j++)
            if (Load32(players + j * 4) != kNone)
                next = j;
        user = next;
    }
    return float(best);
})

#endif
