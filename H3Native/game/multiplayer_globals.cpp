// The definitions that all multiplayer games share: which weapons a map can be told to have ("no weapons", "random"...), the
// sets of weapons and vehicles, the bodies one can choose, and how much a weapon lying about attracts or scares away places
// where players start again.
//
// These functions read the definitions (“tags”) from the copy that this project has unpacked into C++ structures, not from
// the game's own memory. When our copy can't answer, they let the original function handle it.
//
// The way is always the same: the game's globals name the tag with the multiplayer globals; that has two parts, "universal"
// and "runtime", each a list with one entry.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "objects/object_access.h"
#include "replace.h"
#include "tags/tag_cache.h"
#include "types/string_names.h"

namespace names = h3::native::names;  // the game's own names for parts, animations and values

namespace
{
    namespace host = h3::native::tags::host;
    constexpr uint32_t kNone = 0xFFFFFFFF;

    // Names of the weapon selections that aren't entries (string ids).
    constexpr int32_t kSelectionDefault = -1, kSelectionNone = -2, kSelectionRandom = -3;
    constexpr uint32_t kDefaultName = 1;
    constexpr uint32_t kNoneName = 0x00010387;
    constexpr uint32_t kRandomName = 0x00040003;
}

// Gives the name of a choice for a weapon.
//   In:  r3 choice; -1 as the map says, -2 none, -3 random
//   Out: r3 = the name (a string id), or NONE
// (name unconfirmed)
H3_REPLACE_INT(8224FDD8, multiplayer_weapon_selection_get_name, {
    int32_t index = int16_t(ctx.r3.u32);
    // Three choices aren't in the list
    if (index == kSelectionRandom)
        return kRandomName;
    if (index == kSelectionDefault)
        return kDefaultName;
    if (index == kSelectionNone)
        return kNoneName;
    // The way to the settings of multiplayer: the game's globals name another definition, "multiplayer globals", and
    // that has a "universal" part, for all kinds of games. The same steps come back in most functions of this file
    const host::globals_tag* globals = h3::native::tags::GlobalGameGlobals();
    if (!globals)
        return kNone;
    uint32_t datum = globals->globals.multiplayer_globals.datum;
    // No multiplayer here
    if (datum == kNone)
        return kNone;
    const auto* multiplayer = h3::native::tags::TagBySlotOf<host::multiplayer_globals_tag>(datum & 0xFFFF);
    // The game has it, but we have no copy of it: let the original function handle it
    if (!multiplayer)
        return std::nullopt;
    const auto& universal = multiplayer->multiplayer_globals.universal;
    // "storedCount" is how many entries the game says there are, "count" is how many our copy has
    if (universal.storedCount <= 0)
        return kNone;
    if (universal.count <= 0)
        return std::nullopt;
    const auto& selections = universal[0].weapon_selections;
    // No such choice
    if (index < 0 || index >= selections.storedCount)
        return kNone;
    // Our copy doesn't have them all
    if (index >= selections.count)
        return std::nullopt;
    return selections[index].name;
})

// Gives the constants for multiplayer games (many numbers about where players start again).
//   In:  nothing
//   Out: r3 = their address, or 0
// (name unconfirmed)
H3_REPLACE_INT(8227DD60, multiplayer_globals_get_constants, {
    const host::globals_tag* globals = h3::native::tags::GlobalGameGlobals();
    if (!globals)
        return 0u;
    // The game's settings say which file has those for multiplayer
    uint32_t datum = globals->globals.multiplayer_globals.datum;
    if (datum == kNone)
        return 0u;
    const auto* multiplayer = h3::native::tags::TagBySlotOf<host::multiplayer_globals_tag>(datum & 0xFFFF);
    if (!multiplayer)
        return std::nullopt;
    const auto& runtime = multiplayer->multiplayer_globals.runtime;
    // The map has none: a campaign level
    if (runtime.storedCount <= 0 || !runtime.address)
        return 0u;
    if (runtime.count <= 0)
        return std::nullopt;
    return runtime[0].multiplayer_constants.address;  // no count check, as in the original
})

// Gives the part "universal" of the multiplayer globals.
//   In:  nothing
//   Out: r3 = its address, or 0
// (name unconfirmed)
H3_REPLACE_INT(822E08B8, multiplayer_globals_get_universal, {
    const host::globals_tag* globals = h3::native::tags::GlobalGameGlobals();
    if (!globals)
        return 0u;
    uint32_t datum = globals->globals.multiplayer_globals.datum;
    // The original doesn't check this; let it do what it does
    if (datum == kNone)
        return std::nullopt;
    const auto* multiplayer = h3::native::tags::TagBySlotOf<host::multiplayer_globals_tag>(datum & 0xFFFF);
    if (!multiplayer)
        return std::nullopt;
    const auto& universal = multiplayer->multiplayer_globals.universal;
    return universal.storedCount > 0 ? universal.address : 0u;  // signed, like the original
})

// Gives the ready-made kinds of games (Slayer, Oddball, ...) that come with Halo 3.
//   In:  nothing
//   Out: r3 = the tag's address, or 0
// (name unconfirmed)
H3_REPLACE_INT(822BC0E8, multiplayer_globals_get_game_engine_settings, {
    const host::globals_tag* globals = h3::native::tags::GlobalGameGlobals();
    if (!globals)
        return 0u;
    uint32_t datum = globals->globals.multiplayer_globals.datum;
    if (datum == kNone)
        return 0u;
    const auto* multiplayer = h3::native::tags::TagBySlotOf<host::multiplayer_globals_tag>(datum & 0xFFFF);
    if (!multiplayer)
        return std::nullopt;
    // The part that counts for all kinds of games
    const auto& universal = multiplayer->multiplayer_globals.universal;
    // The original wants exactly one
    if (universal.storedCount != 1)
        return 0u;
    if (universal.count != 1)
        return std::nullopt;
    uint32_t settings = universal[0].game_engine_settings.datum;
    if (settings == kNone)
        return 0u;
    uint32_t address = h3::native::tags::TagSlotAddress(settings & 0xFFFF);
    return address ? std::optional<uint32_t>(address) : std::nullopt;
})

// Gives what a player can change about their body: the lists of armour parts.
//   In:  r3 0 for a Spartan, else an Elite
//   Out: r3 = the entry's address, or 0
// (name unconfirmed)
H3_REPLACE_INT(82354D48, multiplayer_universal_get_customized_character, {
    constexpr uint32_t kSpartanName = names::kMasterchief, kEliteName = names::kDervish;  // string ids
    constexpr uint32_t kCustomizedCharacterBytes = 16;
    // The entries have names: "spartan" and "elite"
    uint32_t name = ctx.r3.u32 >= 1 ? kEliteName : kSpartanName;
    // The way to the settings of multiplayer, as above
    const host::globals_tag* globals = h3::native::tags::GlobalGameGlobals();
    if (!globals)
        return 0u;
    // The general settings name the definition with the settings of multiplayer; it may name none
    uint32_t datum = globals->globals.multiplayer_globals.datum;
    if (datum == kNone)
        return 0u;
    const auto* multiplayer = h3::native::tags::TagBySlotOf<host::multiplayer_globals_tag>(datum & 0xFFFF);
    if (!multiplayer)
        return std::nullopt;
    // Its first part holds what is the same for all kinds of games
    const auto& universal = multiplayer->multiplayer_globals.universal;
    if (universal.storedCount <= 0)
        return 0u;
    if (universal.count <= 0)
        return std::nullopt;
    // The list of characters that players can dress up
    const auto& characters = universal[0].customized_characters;
    if (characters.storedCount <= 0)
        return 0u;
    if (characters.storedCount > characters.count)
        return std::nullopt;
    // Look for the name
    for (int32_t i = 0; i < characters.count; i++)
        if (characters[i].character_name == name)
            return characters.address + uint32_t(i) * kCustomizedCharacterBytes;
    return 0u;
})

// Gives the values for objects placed in Forge.
//   In:  nothing
//   Out: r3 = the tag's address, or 0
// (name unconfirmed)
H3_REPLACE_INT(824F41F8, multiplayer_globals_get_sandbox_object_properties, {
    // From one definition to the next: first the game's globals...
    const host::globals_tag* globals = h3::native::tags::GlobalGameGlobals();
    if (!globals)
        return 0u;
    // ...they name the globals for multiplayer...
    uint32_t datum = globals->globals.multiplayer_globals.datum;
    if (datum == kNone)
        return 0u;
    const auto* multiplayer = h3::native::tags::TagBySlotOf<host::multiplayer_globals_tag>(datum & 0xFFFF);
    if (!multiplayer)
        return std::nullopt;
    // ...in there is a part for all kinds of games...
    const auto& universal = multiplayer->multiplayer_globals.universal;
    if (universal.storedCount <= 0 || !universal.address)
        return 0u;
    if (universal.count <= 0)
        return std::nullopt;
    // ...and that names what we are looking for
    uint32_t properties = universal[0].sandbox_object_properties_values.datum;
    uint32_t address = properties == kNone ? 0 : h3::native::tags::TagSlotAddress(properties & 0xFFFF);
    return address ? std::optional<uint32_t>(address) : std::nullopt;  // NONE: the original reads slot 0xFFFF
})

namespace
{
    // One entry of a list in the settings for all games: its address, or 0 when there is none. No value when our copy
    // can't say
    template <typename Sets>
    std::optional<uint32_t> UniversalSet(int32_t index, Sets host::multiplayer_universal_block::*sets)
    {
        constexpr uint32_t kSetBytes = 16;
        // The way to the settings of multiplayer, as above
        const host::globals_tag* globals = h3::native::tags::GlobalGameGlobals();
        if (!globals)
            return 0u;
        // The general settings name the definition with the settings of multiplayer; it may name none
        uint32_t datum = globals->globals.multiplayer_globals.datum;
        if (datum == kNone)
            return std::nullopt;
        const auto* multiplayer = h3::native::tags::TagBySlotOf<host::multiplayer_globals_tag>(datum & 0xFFFF);
        if (!multiplayer)
            return std::nullopt;
        // Its first part holds what is the same for all kinds of games
        const auto& universal = multiplayer->multiplayer_globals.universal;
        if (universal.storedCount <= 0 || !universal.address)
            return 0u;
        if (universal.count <= 0)
            return std::nullopt;
        // "sets" says which of the lists in there is wanted
        const auto& block = universal[0].*sets;
        // No such set
        if (index < 0 || index >= block.storedCount)
            return 0u;
        return block.address + uint32_t(index) * kSetBytes;
    }
}

// Gives a set of weapons ("Assault Rifles", "Snipers"...): it says what each weapon of a map becomes.
//   In:  r3 which one
//   Out: r3 = its address, or 0
// (name unconfirmed)
H3_REPLACE_INT(822E0CA0, multiplayer_universal_get_weapon_set, {
    return UniversalSet(int16_t(ctx.r3.u32), &host::multiplayer_universal_block::weapon_sets);
})

// Gives a set of vehicles: it says what each vehicle of a map becomes.
//   In:  r3 which one
//   Out: r3 = its address, or 0
// (name unconfirmed)
H3_REPLACE_INT(822E0DA0, multiplayer_universal_get_vehicle_set, {
    return UniversalSet(int16_t(ctx.r3.u32), &host::multiplayer_universal_block::vehicle_sets);
})

// Finds a choice for a weapon by its name: the reverse of multiplayer_weapon_selection_get_name.
//   In:  r3 name (a string id)
//   Out: r3 = the choice; -2 none, -3 random, -1 when there is none with this name
// (name unconfirmed)
H3_REPLACE_INT(8224FCE0, multiplayer_weapon_selection_find, {
    int32_t name = int32_t(ctx.r3.u32);
    // Two choices aren't in the list
    if (name == int32_t(kNoneName))
        return uint32_t(kSelectionNone);
    if (name == int32_t(kRandomName))
        return uint32_t(kSelectionRandom);
    // No name at all
    if (name == -1 || name == 0)
        return kNone;
    // The way to the settings of multiplayer, as above
    const host::globals_tag* globals = h3::native::tags::GlobalGameGlobals();
    if (!globals)
        return kNone;
    // The general settings name the definition with the settings of multiplayer; it may name none
    uint32_t datum = globals->globals.multiplayer_globals.datum;
    if (datum == kNone)
        return kNone;
    const auto* multiplayer = h3::native::tags::TagBySlotOf<host::multiplayer_globals_tag>(datum & 0xFFFF);
    if (!multiplayer)
        return std::nullopt;
    // Its first part holds what is the same for all kinds of games
    const auto& universal = multiplayer->multiplayer_globals.universal;
    if (universal.storedCount <= 0)
        return kNone;
    if (universal.count <= 0)
        return std::nullopt;
    // Now look for the name among the choices
    const auto& selections = universal[0].weapon_selections;
    if (selections.storedCount <= 0)
        return kNone;
    // Our copy doesn't have them all
    if (selections.storedCount > selections.count || selections.storedCount > 0x7FFF)
        return std::nullopt;  // (the original's index is a short)
    // A choice without a weapon doesn't count
    for (int32_t i = 0; i < selections.count; i++)
        if (int32_t(selections[i].name) == name && selections[i].weapon_tag.datum != kNone)
            return uint32_t(i);
    return kNone;
})

// Gives how much a kind of weapon matters when the game looks for a place where a player can start again: nobody
// wants to appear in front of a sniper.
//   In:  r3 the weapon
//   Out: r3 = address of the values, or 0
// (name unconfirmed)
H3_REPLACE_INT(8227DDC0, multiplayer_get_weapon_spawn_influence, {
    constexpr uint32_t kInfluenceBytes = 0x20;
    uint32_t object = ctx.r3.u32;
    if (object == kNone)
        return std::nullopt;
    uint32_t definition = h3::native::objects::ObjectDefinition(ctx, object);
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    // The map can have its own values
    const auto& own = scenario->scenario.weapon_spawn_influencers;
    if (own.storedCount > own.count)
        return std::nullopt;
    for (int32_t i = 0; i < own.count; i++)
        if (own[i].weapon.datum == definition)
            return own.address + uint32_t(i) * kInfluenceBytes;

    // Otherwise those of all maps The way to the settings of multiplayer, as above. "runtime" is the part that counts
    // while a game runs
    const host::globals_tag* globals = h3::native::tags::GlobalGameGlobals();
    if (!globals)
        return 0u;
    // The general settings name the definition with the settings of multiplayer; it may name none
    uint32_t datum = globals->globals.multiplayer_globals.datum;
    if (datum == kNone)
        return 0u;
    const auto* multiplayer = h3::native::tags::TagBySlotOf<host::multiplayer_globals_tag>(datum & 0xFFFF);
    if (!multiplayer)
        return std::nullopt;
    // Its second part holds what is needed while a game runs
    const auto& runtime = multiplayer->multiplayer_globals.runtime;
    if (runtime.storedCount <= 0 || !runtime.address)
        return 0u;
    if (runtime.count <= 0)
        return std::nullopt;
    // The constants: numbers such as how long to wait before a player comes back
    const auto& constants = runtime[0].multiplayer_constants;
    if (!constants.address)
        return 0u;
    if (constants.count <= 0)
        return std::nullopt;  // the original reads the first element regardless
    const auto& influencers = constants[0].weapon_influencers;
    if (influencers.storedCount > influencers.count)
        return std::nullopt;
    for (int32_t i = 0; i < influencers.count; i++)
        if (influencers[i].weapon.datum == definition)
            return influencers.address + uint32_t(i) * kInfluenceBytes;
    return 0u;
})

// The same for a piece of equipment.
//   In:  r3 the equipment
//   Out: r3 = address of the values, or 0
// (name unconfirmed)
H3_REPLACE_INT(8227E148, multiplayer_get_equipment_spawn_influence, {
    constexpr uint32_t kInfluenceBytes = 0x14;
    uint32_t object = ctx.r3.u32;
    if (object == kNone)
        return std::nullopt;
    uint32_t definition = h3::native::objects::ObjectDefinition(ctx, object);
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    // The map can have its own values
    const auto& own = scenario->scenario.equipment_spawn_influencers;
    if (own.storedCount > own.count)
        return std::nullopt;
    for (int32_t i = 0; i < own.count; i++)
        if (own[i].equipment.datum == definition)
            return own.address + uint32_t(i) * kInfluenceBytes;

    // Otherwise those of all maps
    const host::globals_tag* globals = h3::native::tags::GlobalGameGlobals();
    if (!globals)
        return 0u;
    uint32_t datum = globals->globals.multiplayer_globals.datum;
    if (datum == kNone)
        return 0u;
    if (!h3::native::tags::TagSlotAddress(datum & 0xFFFF))
        return std::nullopt;  // the original returns 0 for an empty slot; past the table it reads garbage
    const auto* multiplayer = h3::native::tags::TagBySlotOf<host::multiplayer_globals_tag>(datum & 0xFFFF);
    if (!multiplayer)
        return std::nullopt;
    // The part of the settings that is needed while a game runs, and in it the list of fixed numbers
    const auto& runtime = multiplayer->multiplayer_globals.runtime;
    if (runtime.storedCount <= 0 || !runtime.address)
        return 0u;
    if (runtime.count <= 0)
        return std::nullopt;
    const auto& constants = runtime[0].multiplayer_constants;
    if (!constants.address)
        return 0u;
    if (constants.count <= 0)
        return std::nullopt;  // the original reads the first element regardless
    const auto& influencers = constants[0].equipment_influencers;
    if (influencers.storedCount > influencers.count)
        return std::nullopt;
    for (int32_t i = 0; i < influencers.count; i++)
        if (influencers[i].equipment.datum == definition)
            return influencers.address + uint32_t(i) * kInfluenceBytes;
    return 0u;
})

#endif
