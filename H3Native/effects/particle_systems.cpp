// Particle systems: smoke, sparks, dust. Which picture they use, and how strongly they show by distance.
//
// A particle system belongs to a step ("event") of an effect. Its record says which effect, which step and which of its
// systems; everything else is in the effect's definition.
//
// These functions read the definitions ("tags") from the copy that this project has unpacked into C++ structures, not from
// the game's own memory. When our copy can't answer, they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "memory.h"
#include "replace.h"
#include "tags/tag_cache.h"
#include "types/variables_drawing.h"

#include <cstring>

namespace
{
    using namespace h3::native::vars;
    namespace host = h3::native::tags::host;
    using h3::GuestRef;
    constexpr uint32_t kNone = 0xFFFFFFFF;

    constexpr uint32_t kSystemIndex = 10;  // u16
    constexpr uint32_t kSystemEffect = 12; // effect datum
    constexpr uint32_t kSystemEvent = 16;  // u8

    // The definition (the effect event's particle systems entry) of the particle system at this guest address, or
    // nullptr if the host copy can't say (the originals check none of the indexes).
    const host::particle_system_definition_block_new* SystemDefinition(uint32_t system)
    {
        // From the effect to the step, and from there to the system
        uint32_t effectDatum = GuestRef<uint32_t>(system + kSystemEffect);
        if (effectDatum == kNone)
            return nullptr;
        const auto* effect = h3::native::tags::TagBySlotOf<host::effect_tag>(effectDatum & 0xFFFF);
        if (!effect)
            return nullptr;
        // Each step of the effect has its own list of particle systems; the record says which step, and which system
        int32_t eventIndex = uint8_t(GuestRef<uint8_t>(system + kSystemEvent));
        const auto& events = effect->effect.events;
        if (eventIndex >= events.count)
            return nullptr;
        int32_t systemIndex = uint16_t(GuestRef<uint16_t>(system + kSystemIndex));
        const auto& systems = events[eventIndex].particle_systems;
        if (systemIndex >= systems.count)
            return nullptr;
        return &systems[systemIndex];
    }

    // A float in read-only (or game) data.
    float LoadFloat(uint32_t address)
    {
        uint32_t bits = GuestRef<uint32_t>(address);
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }
}

// Gives the kind of particle that a system throws out.
//   In:  r3 particle system
//   Out: r3 = address of the definition, or 0
// (name unconfirmed)
H3_REPLACE_INT(82145528, particle_system_get_particle, {
    // The system's part of its effect's definition, from our copy
    const host::particle_system_definition_block_new* definition = SystemDefinition(ctx.r3.u32);
    if (!definition)
        return std::nullopt;
    // It names the definition of a particle
    uint32_t particle = definition->particle.datum;
    if (particle == kNone)
        return 0u;
    // Where that is in the game's memory
    uint32_t address = h3::native::tags::TagSlotAddress(particle & 0xFFFF);
    return address ? std::optional<uint32_t>(address) : std::nullopt;
})

// Gives how strongly particles are drawn by how far away the camera is: they come and go softly.
//   In:  r3 particle system; f1 distance
//   Out: f1 = 0 not at all, to 1 fully
// (name unconfirmed)
H3_REPLACE_FLOAT(822B63D0, particle_system_get_lod_fade, {
    constexpr uint32_t kOne = 0x820221FC;            // read-only real: 1.0
    constexpr uint32_t kZero = 0x8202251C;           // read-only real: 0.0
    constexpr uint16_t kLodAlwaysOne = 1u << 2;
    constexpr uint16_t kLodSameInSplitscreen = 1u << 3;
    const host::particle_system_definition_block_new* definition = SystemDefinition(ctx.r3.u32);
    if (!definition)
        return std::nullopt;
    double one = LoadFloat(kOne);
    double zero = LoadFloat(kZero);
    uint16_t flags = definition->flags;
    // Always fully
    if (flags & kLodAlwaysOne)
        return float(one);
    double distance = ctx.f1.f64;
    // With a split screen there is more to draw: let them go sooner
    if (!(flags & kLodSameInSplitscreen))
        distance = double(float(double(LoadFloat(kParticleDistanceScale)) * distance));
    // Too near
    double in = definition->lod_in_distance;
    if (!(distance > in))
        return float(zero);
    // Too far away
    double out = definition->lod_out_distance;
    if (!(distance < out))
        return float(zero);
    // It comes...
    double fadedIn = double(float(double(definition->lod_feather_in_delta) + in));
    if (distance < fadedIn)
        return float(double(float(distance - in)) * double(definition->inverse_lod_feather_in));
    // ... is fully there...
    double fadingOut = double(float(out - double(definition->lod_feather_out_delta)));
    if (!(distance > fadingOut))
        return float(one);
    // ... and goes again
    return float(double(float(out - distance)) * double(definition->inverse_lod_feather_out));
})

#endif
