// Scenes that are played like a film (cinematics): their music, and where they are.
//
// The level's file has a list of its films. Each has scenes, each scene has shots (from one cut to the next), and each
// shot has a list of music that begins in it.
//
// These functions read the definitions ("tags") from the copy that this project has unpacked into C++ structures, not from
// the game's own memory. When our copy can't answer, they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "replace.h"
#include "tags/tag_cache.h"

namespace
{
    namespace host = h3::native::tags::host;
    constexpr uint32_t kNone = 0xFFFFFFFF;
}

// Gives a piece of music that begins in a shot.
//   In:  r3 film; r4 scene; r5 shot; r6 which one
//   Out: r3 = sound, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82240F28, cinematic_get_shot_music, {
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    const auto& cinematics = scenario->scenario.cinematics;
    // The film
    uint32_t cinematicIndex = ctx.r3.u32;
    if (cinematicIndex >= uint32_t(cinematics.count))
        return std::nullopt;
    uint32_t cinematicDatum = cinematics[cinematicIndex].name.datum;
    if (cinematicDatum == kNone)
        return kNone;
    const host::cinematic_tag* cinematic = h3::native::tags::TagBySlotOf<host::cinematic_tag>(cinematicDatum & 0xFFFF);
    if (!cinematic)
        return std::nullopt;

    // The scene
    int32_t sceneIndex = int32_t(ctx.r4.u32);
    const auto& scenes = cinematic->cinematic.scenes;
    if (sceneIndex < 0 || sceneIndex >= scenes.storedCount)
        return kNone;
    if (sceneIndex >= scenes.count)
        return std::nullopt;
    // The entry only names the scene; the scene itself is a definition of its own, and may be missing
    uint32_t sceneDatum = scenes[sceneIndex].scene.datum;
    if (sceneDatum == kNone)
        return kNone;
    const host::cinematic_scene_tag* scene = h3::native::tags::TagBySlotOf<host::cinematic_scene_tag>(sceneDatum & 0xFFFF);
    if (!scene)
        return std::nullopt;

    // The shot
    int32_t shotIndex = int32_t(ctx.r5.u32);
    const auto& shots = scene->cinematic_scene.shots;
    if (shotIndex < 0 || shotIndex >= shots.storedCount)
        return kNone;
    if (shotIndex >= shots.count)
        return std::nullopt;
    // The music
    int32_t cueIndex = int32_t(ctx.r6.u32);
    const auto& music = shots[shotIndex].music;
    if (cueIndex < 0 || cueIndex >= music.storedCount)
        return kNone;
    if (cueIndex >= music.count)
        return std::nullopt;
    return music[cueIndex].music_foley.datum;
})

#endif

#ifdef H3_HAVE_TAG_LAYOUTS

// Gives a scene of a film. Cortana's or the Gravemind's visions are also such scenes, but stand alone.
//   In:  r3 number of the film, or the vision itself; r4 which scene
//   Out: r3 = address of the scene, or 0
// (name unconfirmed)
H3_REPLACE_INT(82301180, cinematic_get_scene, {
    constexpr uint32_t kCortanaEffectGroup = host::cortana_effect_definition_tag::kGroup;
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    int32_t index = int32_t(ctx.r3.u32);
    const auto& cinematics = scenario->scenario.cinematics;
    uint32_t scene = kNone;
    bool fromCinematic = false;
    // Is it the number of a film?
    if (index >= 0 && index < cinematics.storedCount)
    {
        if (index >= cinematics.count)
            return std::nullopt;
        uint32_t datum = cinematics[index].name.datum;
        if (datum != kNone)
        {
            if (!h3::native::tags::TagSlotAddress(datum & 0xFFFF))
                return std::nullopt;  // (0 would take the fallback; can't tell an empty slot from one past the table)
            const host::cinematic_tag* cinematic = h3::native::tags::TagBySlotOf<host::cinematic_tag>(datum & 0xFFFF);
            if (!cinematic)
                return std::nullopt;
            int32_t sceneIndex = int32_t(ctx.r4.u32);
            // The scene has to be one that the cinematic has
            const auto& scenes = cinematic->cinematic.scenes;
            if (sceneIndex < 0 || sceneIndex >= scenes.storedCount)
                return 0u;
            if (sceneIndex >= scenes.count)
                return std::nullopt;
            scene = scenes[sceneIndex].scene.datum;
            fromCinematic = true;
        }
    }
    // No: then it must be a vision ("cortana effect"). Is that what this number means?
    if (!fromCinematic)
    {
        if (index == -1 || (index >= 0 && index <= 1000))
            return 0u;
        if (ctx.r3.u32 & 0x8000)
            return std::nullopt;  // the original indexes the tag table with a negative short
        uint32_t slot = ctx.r3.u32 & 0xFFFF;
        uint32_t group = h3::native::tags::SlotGroupTag(slot);
        if (group == 0)
            return std::nullopt;  // empty slot: the original reads the group table at -1
        if (group != kCortanaEffectGroup)
            return 0u;
        const auto* effect = h3::native::tags::TagBySlotOf<host::cortana_effect_definition_tag>(slot);
        if (!effect)
            return std::nullopt;
        scene = effect->cortana_effect_definition.cinematic_scene.datum;
    }
    if (scene == kNone)
        return 0u;
    // And where is that definition in memory?
    uint32_t address = h3::native::tags::TagSlotAddress(scene & 0xFFFF);
    return address ? std::optional<uint32_t>(address) : std::nullopt;
})
#endif
