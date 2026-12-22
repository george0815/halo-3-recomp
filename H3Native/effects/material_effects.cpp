// What is to be heard and seen when something touches the ground: steps, bullets, tires, by what the ground is made of.
//
// A file for this has a list for each kind of touching (walking, jumping, sliding...), and in it for each material (metal,
// snow, water...) a sound or an effect. If a kind isn't there, a similar one is taken.
//
// These functions read the definitions ("tags") from the copy that this project has unpacked into C++ structures, not from
// the game's own memory. When our copy can't answer, they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "memory.h"
#include "replace.h"
#include "tags/tag_cache.h"

namespace
{
    namespace host = h3::native::tags::host;
    constexpr int32_t kNone = -1;

    // The type a type falls back to, or NONE.
    int32_t FallbackType(int32_t type)
    {
        switch (type)
        {
            // Which kind is similar? This table is in the original, too
            case 8: return 5;
            case 13: return 14;
            case 16:
            case 17: return 15;
            case 19: return 16;
            case 20: return 19;
            default: return kNone;
        }
    }
}

// Gives the kind of touching that has a sound or an effect: the one asked for, or a similar one.
//   In:  r3 file; r4 1 effects, 0 sounds; r5 kind
//   Out: r3 = kind, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8225E3B0, material_effects_find_type, {
    int32_t type = int32_t(ctx.r5.u32);
    if (type == kNone)
        return uint32_t(kNone);
    // Which definition has the effects? It must be a real one
    uint32_t datum = ctx.r3.u32;
    if (datum == 0xFFFFFFFFu)
        return std::nullopt;
    const host::material_effects_tag* tag = h3::native::tags::TagBySlotOf<host::material_effects_tag>(datum & 0xFFFF);
    if (!tag)
        return std::nullopt;
    const auto& effects = tag->material_effects.effects;
    // The caller wants either effects or sounds
    bool wantEffects = ctx.r4.u32 != 0;
    // Has this kind something? If not, try the more general kind that stands in for it
    while (type != kNone)
    {
        if (type < effects.storedCount)
        {
            if (type < 0 || type >= effects.count)
                return std::nullopt;
            const auto& entry = effects[type];
            // Is there anything for this kind?
            if ((wantEffects ? entry.effects.storedCount : entry.sounds.storedCount) > 0)
                return uint32_t(type);
        }
        // No: on to a similar one
        type = FallbackType(type);
    }
    return uint32_t(kNone);
})

// Gives the sound or effect for a kind of touching and a material. If there is none for just this material, the one
// for a more general material is taken: "metal" for "thin metal".
//   In:  r3 file; r4 kind; r5 1 effects, 0 sounds; r6 material
//   Out: r3 = address of the entry, or 0
// (name unconfirmed)
H3_REPLACE_INT(820F6900, material_effects_find_material, {
    constexpr uint32_t kMaterialBytes = 40;
    constexpr uint32_t kMaterialRuntimeIndex = 36;  // s16
    constexpr uint32_t kGlobalMaterialBytes = 368;
    constexpr uint32_t kGlobalMaterialParentIndex = 8;  // s16
    using h3::GuestRef;
    uint32_t datum = ctx.r3.u32;
    // The caller wants either effects or sounds
    bool wantEffects = ctx.r5.u32 != 0;
    int32_t requested = int32_t(ctx.r4.u32);
    int32_t material = int16_t(uint16_t(ctx.r6.u32));
    if (requested == kNone)
        return 0u;
    if (datum == 0xFFFFFFFFu)
        return std::nullopt;
    // The file with the table
    const host::material_effects_tag* tag = h3::native::tags::TagBySlotOf<host::material_effects_tag>(datum & 0xFFFF);
    if (!tag)
        return std::nullopt;
    const auto& effects = tag->material_effects.effects;
    // material_effects_find_type, as above.
    // First the kind, as above
    int32_t type = requested;
    while (type != kNone)
    {
        // Is there anything for this kind?
        if (type < effects.storedCount)
        {
            if (type < 0 || type >= effects.count)
                return std::nullopt;
            const auto& entry = effects[type];
            if ((wantEffects ? entry.effects.storedCount : entry.sounds.storedCount) > 0)
                break;
        }
        // No: on to a similar one
        type = FallbackType(type);
    }
    if (type == kNone)
        return 0u;
    // The kind is known. Its list has one entry for each material
    const auto& list = wantEffects ? effects[type].effects : effects[type].sounds;
    const host::globals_tag* globals = h3::native::tags::GlobalGameGlobals();
    if (!globals)
        return std::nullopt;
    const auto& materials = globals->globals.materials;
    // Then the material; if it isn't there, the next more general one
    for (int depth = 0; depth < 4096; depth++)
    {
        if (material == kNone || material < 0 || material >= materials.storedCount)
            return 0u;
        uint32_t global = materials.address + uint32_t(material) * kGlobalMaterialBytes;
        if (global == 0)
            return 0u;
        // Is there an entry for this material?
        for (int32_t i = 0; i < list.storedCount; i++)
        {
            uint32_t element = list.address + uint32_t(i) * kMaterialBytes;
            if (int16_t(uint16_t(GuestRef<uint16_t>(element + kMaterialRuntimeIndex))) == material)
                return element;
        }
        // No: go to the material that this one is a kind of
        material = int16_t(uint16_t(GuestRef<uint16_t>(global + kGlobalMaterialParentIndex)));
    }
    return std::nullopt;
})

#endif
