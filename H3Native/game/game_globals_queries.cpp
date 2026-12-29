// Looks things up in the game's global definitions (globals.globals): difficulty, grenades, materials, skulls, the menus.
//
// Most of these functions read the definitions ("tags") from the copy that this project has unpacked into C++ structures,
// not from the game's own memory. When our copy can't answer, they let the original function handle it.
//
// Materials form a tree: "soft organic flesh" is a kind of "organic", and so on. When there is nothing for a material, the
// game asks for its parent.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "tags/tag_cache.h"
#include "types/string_names.h"
#include "types/variables_levels.h"

#include <cstdint>
#include <cstring>
#include <optional>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82081428, math_cosine);  // cosine
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820F6900, material_effects_find_material);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadFloat;
    using objects::LoadS16;
    using objects::TlsSlot;
    using objects::LoadS8;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace host = h3::native::tags::host;

    // A tag reference's tag data (guest address), 0 for NONE: the tag table entry, as the originals read it (no salt
    // check).
    uint32_t ReferencedTag(uint32_t datum)
    {
        return datum == host::kNone ? 0u : tags::TagSlotAddress(datum & 0xFFFF);
    }
}

// Gives the definition of what characters can say in general.
//   Out: r3 = its address, or 0
// (name unconfirmed)
H3_REPLACE_INT(820AD658, ai_globals_get_global_dialogue, {
    const host::globals_tag* globals = tags::GlobalGameGlobals();
    if (!globals)
        return std::nullopt;  // the original returns 0 with no globals loaded
    const auto& ai = globals->globals.ai_globals;
    // The game has none
    if (ai.storedCount <= 0)
        return 0u;
    // The game has one, but our copy doesn't
    if (ai.count <= 0)
        return std::nullopt;
    return ReferencedTag(ai[0].global_dialogue_tag.datum);
})

namespace
{
    // Which definition has the interface's globals, or NONE. No value when our copy can't say
    std::optional<uint32_t> InterfaceGlobalsDatum()
    {
        const host::scenario_tag* scenario = tags::GlobalScenario();
        const host::globals_tag* globals = tags::GlobalGameGlobals();
        if (!scenario || !globals)
            return std::nullopt;  // the original returns 0 with either missing
        // One element at most
        const auto& interface = globals->globals.interface_tags;
        if (interface.storedCount == 0 || interface.address == 0)
            return host::kNone;
        if (interface.count <= 0)
            return std::nullopt;
        const host::interface_tag_references& tags = interface[0];
        // Campaign, multiplayer and main menu have their own
        switch (uint32_t(int32_t(scenario->scenario.type)))
        {
        case 0: return tags.single_player_ui_globals.datum;
        case 1: return tags.multiplayer_ui_globals.datum;
        case 2: return tags.main_menu_ui_globals.datum;
        default: return host::kNone;
        }
    }

    // The host copy of the interface globals tag ('wgtz'), or nullptr: none when user_interface_globals_get returns
    // 0, unknown when the host copy can't say.
    const host::user_interface_globals_definition_tag* InterfaceGlobals(bool& none, bool& unknown)
    {
        none = unknown = false;
        std::optional<uint32_t> datum = InterfaceGlobalsDatum();
        if (!datum)
        {
            unknown = true;
            return nullptr;
        }
        // There really is none, which is not the same as "our copy doesn't know"
        if (ReferencedTag(*datum) == 0)
        {
            none = true;
            return nullptr;
        }
        const auto* tag = tags::TagBySlotOf<host::user_interface_globals_definition_tag>(*datum & 0xFFFF);
        unknown = tag == nullptr;
        return tag;
    }
}

// Gives the definition of the menus for this kind of level: campaign, multiplayer or main menu.
//   Out: r3 = its address, or 0
// (name unconfirmed)
H3_REPLACE_INT(820895B0, user_interface_globals_get, {
    std::optional<uint32_t> datum = InterfaceGlobalsDatum();
    if (!datum)
        return std::nullopt;
    return ReferencedTag(*datum);
})

// Gives the definition of what all menus have in common.
//   Out: r3 = its address, or 0
// (name unconfirmed)
H3_REPLACE_INT(82089550, user_interface_shared_globals_get, {
    bool none, unknown;
    // The settings of the menus. "none": the game has none; no value: our copy can't say
    const host::user_interface_globals_definition_tag* tag = InterfaceGlobals(none, unknown);
    if (none)
        return 0u;
    if (!tag)
        return std::nullopt;
    // They name the definition that we want
    return ReferencedTag(tag->user_interface_globals_definition.shared_globals.datum);
})

// Finds a screen of the menus by its name.
//   In:  r3 name
//   Out: r3 = the screen's tag, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8247F640, user_interface_find_screen, {
    bool none, unknown;
    const host::user_interface_globals_definition_tag* tag = InterfaceGlobals(none, unknown);
    // No settings of the menus: no screen. Settings we don't have a copy of: the original has to look
    if (none)
        return host::kNone;
    if (!tag)
        return std::nullopt;
    const auto& widgets = tag->user_interface_globals_definition.halox_screen_widgets;
    if (widgets.storedCount <= 0)
        return host::kNone;
    if (widgets.storedCount > widgets.count)
        return std::nullopt;
    // Compare the screens one after another; an entry may be empty
    for (const auto& widget : widgets)
    {
        const uint32_t datum = widget.widget_tag.datum;
        if (datum == host::kNone)
            continue;
        // The name is in the screen's own definition
        const auto* screen = tags::TagBySlotOf<host::gui_screen_widget_definition_tag>(datum & 0xFFFF);
        if (!screen)
            return std::nullopt;  // the original reads the word at +4 of whatever is there
        if (screen->gui_screen_widget_definition.name == ctx.r3.u32)
            return datum;
    }
    return host::kNone;
})

namespace
{
    namespace objects = h3::native::objects;
    static_assert(sizeof(host::difficulty_block) == 0x284, "difficulty_block: 161 four-byte fields");
}

// Gives a number that depends on the difficulty, such as how much damage enemies do.
//   In:  r3 which number; r4 difficulty, 0 easy to 3 legendary
//   Out: f1 = the number, 1 without a definition
// (name unconfirmed)
H3_REPLACE_FLOAT(8221A048, game_difficulty_get_real_value, {
    const host::globals_tag* globals = tags::GlobalGameGlobals();
    if (!globals)
        return std::nullopt;
    const auto& difficulty = globals->globals.difficulty;
    if (difficulty.storedCount == 0 || difficulty.address == 0)
        return LoadFloat(kOne);
    // Keep it between 0 and 3
    int32_t level = int16_t(uint16_t(ctx.r4.u32));
    level = level <= 0 ? 0 : level >= 3 ? 3 : level;
    // Each number is there four times, once for each difficulty
    const int32_t index = int32_t(int16_t(uint16_t(ctx.r3.u32))) * 4 + level;
    constexpr int32_t kReals = int32_t(sizeof(host::difficulty_block) / 4);
    if (difficulty.count <= 0 || index < 0 || index >= kReals)
        return std::nullopt;
    float value;
    std::memcpy(&value, reinterpret_cast<const uint8_t*>(&difficulty[0]) + index * 4, sizeof(value));
    return value;
})

// Which kind of grenade is this? Lying on the ground, grenades are equipment.
//   In:  r3 equipment's tag
//   Out: r3 = 0 frag, 1 plasma, 2 spike, 3 fire; NONE when it isn't a grenade
// (name unconfirmed)
H3_REPLACE_INT(8221A0C0, globals_get_grenade_type_from_equipment, {
    const host::globals_tag* globals = tags::GlobalGameGlobals();
    if (!globals)
        return std::nullopt;
    // The game's globals have a list of all kinds of grenades
    const auto& grenades = globals->globals.grenades;
    if (grenades.storedCount <= 0)
        return 0xFFFFFFFFu;
    // Our copy doesn't have all of them: let the original function handle it
    if (grenades.count != grenades.storedCount)
        return std::nullopt;
    // Each says which equipment it is when it lies on the ground
    for (int32_t i = 0; i < grenades.count; i++)
        if (grenades[i].equipment.datum == ctx.r3.u32)
            return uint32_t(i);
    return 0xFFFFFFFFu;
})

// Gives by how much points are multiplied for the difficulty when scoring is on in the campaign.
//   Out: f1 = the number, 1 when there is none
// (name unconfirmed)
H3_REPLACE_FLOAT(82218B28, campaign_metagame_get_difficulty_multiplier, {
    constexpr uint32_t kGameGlobalsMode = 16;
    constexpr uint32_t kGameGlobalsDifficulty = 332;
    // Our own copy of the game's settings. Without it the original decides
    const host::globals_tag* globals = tags::GlobalGameGlobals();
    if (!globals)
        return std::nullopt;
    const float one = LoadFloat(kOne);
    // Without these settings nothing is changed: times 1
    const auto& metagame = globals->globals.campaign_metagame_globals;
    if (metagame.storedCount != 1)
        return one;
    if (metagame.count != 1)
        return std::nullopt;
    const uint32_t game = TlsSlot(ctx, game::tls::kGameGlobals);
    // Outside the campaign it counts as normal
    int32_t difficulty = 1;
    if (int32_t(Load32(game + kGameGlobalsMode)) == 1)
        difficulty = LoadS16(game + kGameGlobalsDifficulty);
    const auto& scales = metagame[0].difficulty;
    // No number for this difficulty
    if (difficulty < 0 || difficulty >= scales.storedCount)
        return one;
    if (difficulty >= scales.count)
        return std::nullopt;
    return scales[difficulty].difficulty_multiplier;
})

// Finds what a definition says for a material, or for its parent, and so on.
//   In:  r3 definition; r4 material
//   Out: r3 = address; the one for "anything else" when there is none
// (name unconfirmed)
H3_REPLACE_INT(82344468, object_definition_find_global_material, {
    constexpr uint32_t kEntries = 624;
    constexpr uint32_t kEntryBytes = 64;
    constexpr uint32_t kEntryMaterial = 8;           // s16
    constexpr uint32_t kGlobalMaterialBytes = 368;
    constexpr uint32_t kGlobalMaterialParent = 8;    // s16 runtime index of the parent
    constexpr uint32_t kDefaultEntry = 0x828C4960;  // an empty entry, for when there is none
    const host::globals_tag* globals = tags::GlobalGameGlobals();
    if (!globals)
        return std::nullopt;
    const auto& materials = globals->globals.materials;
    const int32_t count = int32_t(Load32(ctx.r3.u32 + kEntries));
    const uint32_t entries = Load32(ctx.r3.u32 + kEntries + 4);
    int32_t material = int16_t(uint16_t(ctx.r4.u32));
    // Go up the tree
    for (int depth = 0; depth < 65536; depth++)
    {
        if (material < 0 || material >= materials.storedCount || materials.address == 0)
            return kDefaultEntry;
        // Is there something for this material? Else try its parent
        for (int32_t i = 0; i < count; i++)
            if (LoadS16(entries + uint32_t(i) * kEntryBytes + kEntryMaterial) == material)
                return entries + uint32_t(i) * kEntryBytes;
        material = LoadS16(materials.address + uint32_t(material) * kGlobalMaterialBytes + kGlobalMaterialParent);
    }
    return std::nullopt;  // a parent loop: the original never returns
})

namespace
{
    constexpr uint32_t kGlobalMaterialBytes = 368;
    constexpr uint32_t kGlobalMaterialParent = 8;  // s16 runtime index of the parent ('!': guest memory)
}

// Finds which effect or sound belongs to a material: a bullet makes dust in sand and sparks on metal.
//   In:  r3 the kind of hit; r4 1 effect, 0 sound; r5 material
//   Out: r3 = address, or 0
// (name unconfirmed)
H3_REPLACE_INT(8225E2D8, material_effects_type_find_material, {
    constexpr uint32_t kElementBytes = 40;
    constexpr uint32_t kElementMaterial = 36;
    const host::globals_tag* globals = tags::GlobalGameGlobals();
    if (!globals)
        return std::nullopt;
    // Each type has two lists of materials, one after another; the caller says which it wants
    const uint32_t type = ctx.r3.u32;
    const uint32_t block = type + (ctx.r4.u32 == 0 ? 12 : 24);
    const int32_t count = int32_t(Load32(block));
    const uint32_t elements = Load32(block + 4);
    if (count > 0 && elements == 0)
        return std::nullopt;
    // The caller gives the number of a material of the game
    const auto& materials = globals->globals.materials;
    int32_t material = int16_t(uint16_t(ctx.r5.u32));
    // Go up the tree
    for (int depth = 0; depth < 65536; depth++)
    {
        if (material < 0 || material >= materials.storedCount)
            return 0u;
        const uint32_t entry = materials.address + uint32_t(material) * kGlobalMaterialBytes;
        if (entry == 0)
            return 0u;
        // Is there something for this material? Else try its parent
        for (int32_t i = 0; i < count; i++)
            if (LoadS16(elements + uint32_t(i) * kElementBytes + kElementMaterial) == material)
                return elements + uint32_t(i) * kElementBytes;
        material = LoadS16(entry + kGlobalMaterialParent);
    }
    return std::nullopt;  // a parent loop: the original never returns
})

// Finds which effect or sound happens when something touches a material, by what the material itself says.
//   In:  r3 material; r4 kind of hit; r5 1 effect, 0 sound; r6 passed on
//   Out: r3 = address, or 0
// (name unconfirmed)
H3_REPLACE_INT(8225E4C0, global_material_find_effect, {
    const host::globals_tag* globals = tags::GlobalGameGlobals();
    if (!globals)
        return std::nullopt;
    // All materials of the game are a tree: "grass" is a kind of "soft", which is a kind of "default"
    const auto& materials = globals->globals.materials;
    const uint32_t type = ctx.r4.u32, kind = ctx.r5.u32, extra = ctx.r6.u32;
    int32_t material = int16_t(uint16_t(ctx.r3.u32));
    // Go up the tree
    for (int depth = 0; depth < 65536; depth++)
    {
        // Above the last one there is nothing
        if (material < 0 || material >= materials.storedCount)
            return 0u;
        const uint32_t entry = materials.address + uint32_t(material) * kGlobalMaterialBytes;
        if (entry == 0)
            return 0u;
        if (material >= materials.count)
            return std::nullopt;
        // Has this material its own effects? Else try its parent
        const uint32_t effects = materials[material].material_effects.datum;
        if (effects != host::kNone)
        {
            const uint32_t found = Call(ctx, base, material_effects_find_material, effects, type, kind, extra);
            if (found != 0)
                return found;
        }
        material = LoadS16(entry + kGlobalMaterialParent);
    }
    return std::nullopt;
})

// Gives by how much points are multiplied for all skulls that are turned on.
//   Out: f1 = the sum
// (name unconfirmed)
H3_REPLACE_FLOAT(82218BB0, campaign_metagame_get_skull_bonus, {
    constexpr uint32_t kGameGlobalsMode = 16;
    constexpr uint32_t kGameGlobalsPrimarySkulls = 340;
    constexpr uint32_t kGameGlobalsSecondarySkulls = 344;
    const host::globals_tag* globals = tags::GlobalGameGlobals();
    if (!globals)
        return std::nullopt;
    // The settings about points; there is only one such entry
    const auto& metagame = globals->globals.campaign_metagame_globals;
    const host::campaign_metagame_globals_block* element = nullptr;
    if (metagame.storedCount == 1)
    {
        if (metagame.count != 1)
            return std::nullopt;
        element = &metagame[0];
    }
    const uint32_t game = TlsSlot(ctx, game::tls::kGameGlobals);
    // Skulls only count in the campaign. One bit for each
    const bool campaign = int32_t(Load32(game + kGameGlobalsMode)) == 1;
    const uint32_t primary = campaign ? Load32(game + kGameGlobalsPrimarySkulls) : 0;
    const uint32_t secondary = campaign ? Load32(game + kGameGlobalsSecondarySkulls) : 0;
    float sum = LoadFloat(kZero);
    // The nine that make the game harder
    for (int32_t i = 0; i < 9; i++)
    {
        if ((primary & (1u << i)) == 0)
            continue;
        if (!element)
            return std::nullopt;  // the original reads through null
        const auto& skulls = element->primary_skulls;
        if (i >= skulls.storedCount)
            continue;
        if (i >= skulls.count)
            return std::nullopt;
        sum = float(double(skulls[i].difficulty_multiplier) + double(sum));
    }
    // The five that are only for fun
    for (int32_t i = 0; i < 5; i++)
    {
        // Is this skull on? Then add what it is worth
        if ((secondary & (1u << i)) == 0)
            continue;
        if (!element)
            return std::nullopt;
        // The list may be shorter than the number of skulls: then this one is worth nothing
        const auto& skulls = element->secondary_skulls;
        if (i >= skulls.storedCount)
            continue;
        if (i >= skulls.count)
            return std::nullopt;
        sum = float(double(skulls[i].difficulty_multiplier) + double(sum));
    }
    return sum;
})

namespace
{
    // Finds a sound effect by its name in a collection: its number, or NONE. No value when our copy can't say
    std::optional<uint32_t> SoundEffectIndex(uint32_t datum, uint32_t name)
    {
        if (datum == host::kNone)
            return host::kNone;
        const auto* tag = tags::TagBySlotOf<host::sound_effect_collection_tag>(datum & 0xFFFF);
        if (!tag)
            return std::nullopt;
        const auto& effects = tag->sound_effect_collection.sound_effects;
        if (effects.storedCount <= 0)
            return host::kNone;
        // Our copy isn't complete: let the original function handle it
        if (effects.count != effects.storedCount)
            return std::nullopt;
        for (int32_t i = 0; i < effects.count; i++)
            if (effects[i].name == name)
                return uint32_t(i);
        return host::kNone;
    }
}

// Finds a filter for sounds by its name: muffled under water, for example. First in the level, then in the globals.
//   In:  r3 name
//   Out: r3 = number; the two highest bits say from where it is (2 level, 1 globals, 3 a special one); NONE when
//        there is none
// (name unconfirmed)
H3_REPLACE_INT(822879A8, sound_effect_find, {
    const uint32_t name = ctx.r3.u32;
    if (name == 0 || name == host::kNone)
        return host::kNone;
    // The special one
    if (name == names::kDry)
        return 0xC0000000u;
    // Look in the level's own sound effects first
    const host::scenario_tag* scenario = tags::GlobalScenario();
    const host::globals_tag* globals = tags::GlobalGameGlobals();
    if (!scenario || !globals)
        return std::nullopt;
    std::optional<uint32_t> index = SoundEffectIndex(scenario->scenario.sound_effect_collection.datum, name);
    if (!index)
        return std::nullopt;
    // The upper two bits of the answer say which list it is from: 0x80000000 is the level's
    if (*index != host::kNone)
        return (*index & 0x3FFFFFFF) | 0x80000000;
    // Then look in those that all levels share: 0x40000000
    const auto& sound = globals->globals.sound_globals;
    if (sound.storedCount == 0 || sound.address == 0)
        return host::kNone;
    if (sound.count <= 0)
        return std::nullopt;
    index = SoundEffectIndex(sound[0].sound_effects.datum, name);
    if (!index)
        return std::nullopt;
    // In neither of them
    if (*index == host::kNone)
        return host::kNone;
    return (*index & 0x3FFFFFFF) | 0x40000000;
})

// Whether a vehicle lies on its side or roof, so that a player can turn it over.
//   In:  r3 vehicle
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820A1AD0, object_is_upended, {
    constexpr uint32_t kRealRightAngle = 0x82000A90;  // 1.5707964: pi / 2, a quarter of a turn
    constexpr uint32_t kMinimumFlipAngle = 112;
    const host::globals_tag* globals = tags::GlobalGameGlobals();
    if (!globals)
        return std::nullopt;
    const uint32_t control = globals->globals.player_control.address;
    if (control == 0)
        return std::nullopt;  // the original reads through null
    const uint32_t object = ctx.r3.u32;
    // From which angle on? It is given from the ground, and we need it from straight up; and of that the cosine
    const float angle = LoadFloat(control + kMinimumFlipAngle);
    ctx.f1.f64 = double(float(Real(kRealRightAngle) - double(angle)));
    Call(ctx, base, math_cosine);
    const float limit = float(ctx.f1.f64);
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, object_get_orientation, object, 0u, frame.Address(0));
    // The height of its "up": 1 when it stands, 0 on its side, -1 on its roof
    return LoadFloat(frame.Address(8)) < limit ? 1u : 0u;
})

// Whether a stick has been held long enough in the menus to go on to the next entry.
//   In:  r4 1 don't wait; r5 how long, in milliseconds
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820894E8, user_interface_navigation_delay_elapsed, {
    bool none, unknown;
    // The settings of the menus. "none": the game has none; no value: our copy can't say
    const host::user_interface_globals_definition_tag* tag = InterfaceGlobals(none, unknown);
    if (none)
        return 0u;
    if (!tag)
        return std::nullopt;
    // They name another definition, which has the time that we need
    const uint32_t datum = tag->user_interface_globals_definition.shared_globals.datum;
    if (ReferencedTag(datum) == 0)
        return 0u;
    const auto* shared = tags::TagBySlotOf<host::user_interface_shared_globals_definition_tag>(datum & 0xFFFF);
    if (!shared)
        return std::nullopt;
    // The caller doesn't want to wait
    if ((ctx.r4.u32 & 0xFF) == 1)
        return 1u;
    // Has the stick been held long enough?
    const int32_t elapsed = int32_t(ctx.r5.u32 & 0xFFFF);
    return elapsed >= shared->user_interface_shared_globals_definition.navigation_tab_delay_ms ? 1u : 0u;
})

// Gives a color of the global definitions, by its number (a player's armor, for example).
//   In:  r3 where to put it; r4 number
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82131C80, game_globals_get_color, {
    constexpr uint32_t kDefault = 0x8203AC94;  // white: the color when there is none
    const uint32_t out = ctx.r3.u32;
    const int32_t index = int32_t(ctx.r4.u32);
    for (uint32_t i = 0; i < 3; i++)
        // Unless there is one: the usual color
        Store32(out + i * 4, Load32(kDefault + i * 4));
    // No map is loaded, or the number is wrong: leave it like that
    if (Load32(kScenario) == 0)
        return out;
    const uint32_t globals = Load32(kGameGlobalsTag);
    if (index < 0 || index >= int32_t(Load32(globals + 392)))
        return out;
    // The color from the game's settings: red, green and blue, 4 bytes each
    const uint32_t element = Load32(globals + 396) + uint32_t(index) * 12;
    for (uint32_t i = 0; i < 3; i++)
        Store32(out + i * 4, Load32(element + i * 4));
    return out;
})

// Turns a flag of a sound on or off, unless its class doesn't allow it.
//   In:  r3 sound; r4 definition; r5 flag
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82129AA8, sound_set_class_byte, {
    const uint32_t sound = ctx.r3.u32, definition = ctx.r4.u32, flag = ctx.r5.u32;
    // Find the class: 152 bytes each. (Without a list the original reads from the address 12)
    const uint32_t globals = Load32(kGameGlobalsTag), list = Load32(globals + 188) == 0 ? 0 : Load32(globals + 192);
    const uint32_t soundClass = Load32(TagData(Load32(list + 12)) + 4) + Signed8(Load8(definition + 2)) * 152;
    constexpr uint32_t kNeverChanges = 32;
    if ((Load16(soundClass + 10) & kNeverChanges) == 0)
        Store8(sound + 4, flag);
    return sound;
})

// Which material does something count as when it is under water? Sand in water makes other effects than dry sand.
//   In:  r3 where to put it; r4 material; r5 the liquid
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8225E100, global_material_get_underwater_proxy, {
    const uint32_t out = ctx.r3.u32, material = ctx.r4.u32, liquid = ctx.r5.u32;
    constexpr uint32_t kMaterialBytes = 368;
    const uint32_t globals = Load32(kGameGlobalsTag);
    const auto Material = [&](int32_t index) -> uint32_t {
        if (index < 0 || index >= int32_t(Load32(globals + 380)))
            return 0;
        return Load32(globals + 384) + uint32_t(index) * kMaterialBytes;
    };
    // Unless something better is found, it stays the same
    const uint32_t definition = Material(int16_t(material));
    Store16(out, material);
    if (definition == 0)
        return out;
    // Go through the liquids it knows
    const uint32_t count = Load32(definition + 356), list = Load32(definition + 360);
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        // Is it this liquid, or one that it belongs to? Each material names a more general one (+8)
        const uint32_t proxy = list + i * 12;
        const int32_t wanted = Short(proxy + 8);
        int32_t index = int16_t(liquid);
        uint32_t parent = Material(index);
        while (index != wanted && parent != 0)
        {
            index = Short(parent + 8);
            parent = Material(index);
        }
        if (index != wanted)
            continue;
        Store16(out, Load16(proxy + 10));
        return out;
    }
    return out;
})

#endif
