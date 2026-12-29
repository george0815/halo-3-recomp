// What an actor (a character the computer plays) is like and what it can do: how well it sees and hears, how scary others
// are to it, how far it dares to jump down, how it changes its form (the flood), how long its way is.
//
// Much of it comes from the definition of its character. That is a chain: a "grunt major" can leave things out, and then its
// parent, the plain grunt, says them. Some values exist several times, one for each attitude (careful, daring, ...); the
// actor's style says which attitude it has.
//
// Some of these functions read the definitions ("tags") from the copy that this project has unpacked into C++ structures.
// When our copy can't answer, they let the original function handle it.
//
// What the numbers in the names "kActor..." mean: how many bytes from the actor's start a value is. "Cover" was an early
// guess for +1196: it is the actor's target.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/trig.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "tags/tag_cache.h"
#include "types/behavior_names.h"
#include "types/string_names.h"
#include "types/variables_levels.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <optional>

H3_GAME_FUNCTION(82081428, math_cosine);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AFE20, actor_get_perception_properties);
H3_GAME_FUNCTION(820B6668, actor_get_vehicle_properties);
H3_GAME_FUNCTION(820BF010, character_get_grenade_properties);
H3_GAME_FUNCTION(820C8898, actor_get_morph_form);
H3_GAME_FUNCTION(820CB3C0, actor_get_presearch_properties);
H3_GAME_FUNCTION(820CB738, actor_get_squad_leader_relation);
H3_GAME_FUNCTION(8250B5C8, character_get_morph_form);
H3_GAME_FUNCTION(82518F20, actor_get_swarm_properties);

namespace names = h3::native::names;  // the game's own names for parts, animations and values

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::LoadFloat;
    using h3::native::objects::LoadS16;
    using h3::native::objects::LoadS8;
    using h3::native::objects::ObjectHeader;
    using h3::native::objects::RawTagAddress;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;
    using h3::native::objects::TruncateToInt32;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
    namespace host = h3::native::tags::host;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    constexpr uint32_t kObjectGroup = 0x6F626A65;  // 'obje'
    constexpr uint32_t kUnitGroup = 0x756E6974;    // 'unit'

    // Data array elements.
    constexpr uint32_t kActorBytes = 2700;
    constexpr uint32_t kActorUnit = 20;            // object datum
    constexpr uint32_t kActorSquad = 48;           // squad datum
    constexpr uint32_t kActorCharacter = 92;       // 'char' datum
    constexpr uint32_t kActorLastGuardianSurge = 760;  // s32 game time, -1 never
    constexpr uint32_t kActorCover = 1196;         // must not be NONE (82542338)
    constexpr uint32_t kActorCoverObject = 1208;   // object datum
    constexpr uint32_t kActorCommandScript = 2688; // command script datum
    constexpr uint32_t kCommandScriptBytes = 392;
    constexpr uint32_t kCommandScriptHasStyle = 337;  // u8
    constexpr uint32_t kCommandScriptStyle = 340;     // 'styl' datum
    constexpr uint32_t kSquadBytes = 176;
    constexpr uint32_t kSquadStyle = 164;          // 'styl' datum
    constexpr uint32_t kTlsPropReferences = 104;
    constexpr uint32_t kPropReferenceBytes = 60;
    constexpr uint32_t kPropBytes = 196;
    constexpr uint32_t kPropObject = 8;            // object datum

    // Object data fields.
    constexpr uint32_t kObjectNextSibling = 8;
    constexpr uint32_t kObjectFirstChild = 12;
    constexpr uint32_t kObjectParent = 16;
    constexpr uint32_t kObjectType = 154;          // s8
    constexpr uint32_t kUnitParentSeat = 582;      // s16
    constexpr uint32_t kSeatBoarding = 1u << 11;   // unit seat Flags: Boarding Seat
    constexpr uint32_t kBubbleShieldName = names::kBubbleshield;

    // The obje part of the definition in this slot, or nullptr.
    const host::object_struct_definition* ObjectPart(uint32_t definition)
    {
        return tags::TagPartBySlot<host::object_struct_definition>(definition & 0xFFFF, kObjectGroup);
    }

    constexpr int kMaxChain = 256;  // longer object/character chains are loops
}

// Whether the actor's target is a thing that can be shot to pieces, and still has some health.
//   In:  r3 actor {+1196 its target, +1208 the target's object}
//   Out: r3 = 3 (yes) or 0
// (name from the game's own list of behaviors: "destroy_cover")
H3_REPLACE_INT(82542338, behavior_destroy_cover_wants, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    if (Load32(actor + kActorCover) == kNone)
        return 0u;
    // What does it hide behind?
    const uint32_t object = Load32(actor + kActorCoverObject);
    if (object == kNone)
        return 0u;
    // Can that be destroyed? Its definition knows
    const uint32_t data = objects::ObjectData(ctx, object);
    const host::object_struct_definition* part = ObjectPart(Load32(data));
    if (!part)
        return std::nullopt;
    // The definition can say how the AI should treat such an object
    const auto& properties = part->ai_properties;
    if (properties.storedCount <= 0)
        return 0u;
    // Our copy doesn't have them
    if (properties.count <= 0)
        return std::nullopt;
    if ((properties[0].ai_flags & 1) == 0)
        return 0u;
    // +248 is its health
    return LoadFloat(data + 248) > LoadFloat(kZero) ? 3u : 0u;
})

// Whether an actor carries a certain kind of equipment.
//   In:  r3 actor
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820C21D8, actor_unit_has_equipment_with_ai_type, {
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    const uint32_t unit = objects::ObjectData(ctx, Load32(actor + kActorUnit));
    uint32_t child = Load32(unit + kObjectFirstChild);
    // Go through all that is attached to its body; each knows the next one
    for (int i = 0; i < 65536 && child != kNone; i++)
    {
        const uint32_t data = objects::ObjectData(ctx, child);
        if (Load8(data + kObjectType) == 3)  // equipment
        {
            const host::object_struct_definition* part = ObjectPart(Load32(data));
            if (!part)
                return std::nullopt;
            // The definition can say how the AI should treat it
            const auto& properties = part->ai_properties;
            if (properties.storedCount > 0)
            {
                if (properties.count <= 0)
                    return std::nullopt;
                if (properties[0].ai_type_name == kBubbleShieldName)
                    return 1u;
            }
        }
        child = Load32(data + kObjectNextSibling);
    }
    // Looked at all of them, or there are too many: they must be going round in a circle
    return child == kNone ? std::optional<uint32_t>(0u) : std::nullopt;
})

namespace
{
    // The datum of the style tag actor_get_style returns: its command script's style if it sets one whose tag table
    // entry isn't empty, else its squad's; NONE when actor_get_style returns 0.
    uint32_t ActorStyleDatum(const PPCContext& ctx, uint32_t actorIndex)
    {
        uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
        uint32_t script = Load32(actor + kActorCommandScript);
        // A script that commands the actor can give it a style
        if (script != kNone)
        {
            uint32_t element = objects::DataArrayElement(ctx, tls::kCommandScripts, script, kCommandScriptBytes);
            if (Load8(element + kCommandScriptHasStyle) != 0)
            {
                uint32_t style = Load32(element + kCommandScriptStyle);
                if (RawTagAddress(style) != 0)
                    return style;
            }
        }
        // Otherwise its squad has one
        uint32_t squad = Load32(actor + kActorSquad);
        if (squad == kNone)
            return kNone;
        uint32_t style = Load32(objects::DataArrayElement(ctx, tls::kSquads, squad, kSquadBytes) + kSquadStyle);
        if (style == kNone || RawTagAddress(style) == 0)
            return kNone;
        return style;
    }
}

// Gives an actor's style: which behaviors it may use, and how daring it is.
//   In:  r3 actor
//   Out: r3 = the style's address, or 0
// (name unconfirmed)
H3_REPLACE_INT(820B4710, actor_get_style, {
    const uint32_t style = ActorStyleDatum(ctx, ctx.r3.u32);
    return style == kNone ? 0u : RawTagAddress(style);
})

// Whether an actor may dash forward again (a "surge"). It has to rest between two of them.
//   In:  r3 actor {+92 character, +760 when it last did it, or -1}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82571390, actor_can_guardian_surge, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t character = Load32(actor + kActorCharacter);
    const host::character_guardian_block* guardian = nullptr;
    uint32_t guardianAddress = 0;
    // Look for the values in its character, then in the parent, and so on
    for (int depth = 0; depth < kMaxChain && character != kNone; depth++)
    {
        const host::character_tag* tag = tags::TagBySlotOf<host::character_tag>(character & 0xFFFF);
        if (!tag)
            return std::nullopt;
        const auto& properties = tag->character.guardian_properties;
        if (properties.storedCount > 0)
        {
            // (Our copy of the level doesn't have this list: let the original function handle it)
            if (properties.count <= 0)
                return std::nullopt;
            guardian = &properties[0];
            guardianAddress = properties.address;
            break;
        }
        // No values here: go on with the parent
        character = tag->character.parent_character.datum;
    }
    // Too many parents: they must be going round in a circle
    if (!guardian && character != kNone)
        return std::nullopt;  // a loop
    // Nothing says how long it has to rest
    if (guardianAddress == 0)
        return 1u;
    const int32_t lastSurge = int32_t(Load32(actor + kActorLastGuardianSurge));
    if (lastSurge == -1)
        return 1u;
    const uint32_t gameTime = TlsSlot(ctx, tls::kGameTimeGlobals);
    // How long ago was it? Ticks times seconds per tick
    const int32_t ticks = int32_t(Load32(gameTime + game::game_time::kElapsedTicks) - uint32_t(lastSurge));
    const float seconds = float(double(int64_t(ticks))) * LoadFloat(gameTime + game::game_time::kSecondsPerTick);
    return seconds > guardian->surge_delay_time ? 1u : 0u;
})

// Gives how a character throws one kind of grenade.
//   In:  r3 character; r4 kind of grenade
//   Out: r3 = the address of its values, or 0
// (name unconfirmed)
H3_REPLACE_INT(820BF010, character_get_grenade_properties, {
    constexpr uint32_t kGrenadeBytes = 0x3C;
    uint32_t character = ctx.r3.u32;
    const int16_t type = int16_t(uint16_t(ctx.r4.u32));
    // Look in the character, then in its parent, and so on
    for (int depth = 0; depth < kMaxChain && character != kNone; depth++)
    {
        const host::character_tag* tag = tags::TagBySlotOf<host::character_tag>(character & 0xFFFF);
        if (!tag)
            return std::nullopt;
        const auto& grenades = tag->character.grenades_properties;
        if (grenades.storedCount > grenades.count)
            return std::nullopt;
        // The original counts with a 16-bit index: fine for any real block.
        // One entry for each kind it knows
        for (int32_t i = 0; i < grenades.count; i++)
            if (grenades[i].grenade_type == type)
                return grenades.address + uint32_t(i) * kGrenadeBytes;
        character = tag->character.parent_character.datum;
    }
    return character == kNone ? std::optional<uint32_t>(0u) : std::nullopt;
})

// Gives the object to look at for something an actor knows. For the driver of a vehicle that is the vehicle; but
// somebody who hangs on to it to board it counts for themselves.
//   In:  r3 what it knows (a "prop"; +8 the object)
//   Out: r3 = object, or NONE
// (name unconfirmed)
H3_REPLACE_INT(820C00C0, prop_get_object, {
    const uint32_t prop = objects::DataArrayElement(ctx, tls::kProps, ctx.r3.u32, kPropBytes);
    uint32_t object = Load32(prop + kPropObject);
    const uint32_t header = ObjectHeader(ctx, object);
    const uint32_t data = Load32(header + objects::kObjectHeaderData);
    // A biped (type 0)
    if (Load8(data + kObjectType) == 0 && (ShiftBit(Load8(header + 3)) & 0x1003) != 0)
    {
        uint32_t parent = Load32(data + kObjectParent);
        const int32_t seat = LoadS16(data + kUnitParentSeat);
        // In a seat of something: is it one for boarding?
        if (parent != kNone && seat != -1)
        {
            const uint32_t definition = objects::ObjectDefinition(ctx, parent);
            const host::unit_struct_definition* unit =
                tags::TagPartBySlot<host::unit_struct_definition>(definition & 0xFFFF, kUnitGroup);
            if (!unit)
                return std::nullopt;
            if (seat < 0 || seat >= unit->seats.count)
                return std::nullopt;  // the original reads outside the block
            if (unit->seats[seat].flags & kSeatBoarding)
                return object;
        }
    }
    if (object == kNone)
        return kNone;
    // Otherwise go up to the object that is attached to nothing
    for (int depth = 0; depth < kMaxChain; depth++)
    {
        uint32_t parent = Load32(objects::ObjectData(ctx, object) + kObjectParent);
        if (parent == kNone)
            return object;
        object = parent;
    }
    return std::nullopt;
})

// Whether something an actor knows is a dead body that the flood can bring back to life.
//   In:  r3 prop reference {+2 kind, +16 object, +28 state}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82570BE0, prop_reference_can_be_reanimated, {
    const uint32_t reference = objects::DataArrayElement(ctx, kTlsPropReferences, ctx.r3.u32, kPropReferenceBytes);
    const int32_t state = LoadS8(reference + 28);
    if (state < 1 || state > 2)
        return 0u;
    const int32_t kind = LoadS8(reference + 2);
    if (kind != 7 && kind != 6)
        return 0u;
    // Dead?
    const uint32_t data = objects::ObjectData(ctx, Load32(reference + 16));
    if (((Load32(data + 276) >> 2) & 1) == 0)
        return 0u;
    if (Load8(data + kObjectType) != 0)  // not a biped
        return 0u;
    const host::biped_tag* biped = tags::TagBySlotOf<host::biped_tag>(Load32(data) & 0xFFFF);
    if (!biped)
        return std::nullopt;
    // The definition has to say what it will become
    if (biped->biped.reanimation_character.datum == kNone)
        return 0u;
    // Both flags together mean that it can't be used
    const uint8_t flags = Load8(data + 21);
    return ((flags & 1) && (flags & 2)) ? 0u : 1u;
})

// Actor property lookups: a character properties block (one element per mode or attitude) on the actor's character,
// or the first parent character that has elements.
H3_GAME_FUNCTION(820AE510, actor_get_current_weapon);

namespace
{
    // Guest address of element index of the first character up the actor's character's parent chain whose block
    // (member) has elements: that block's first element when index is past its end (the index is compared signed, as
    // the originals do: a negative one gives an address before the elements); 0 if no character in the chain has any.
    template <typename Element>
    std::optional<uint32_t> CharacterPropertiesElement(const PPCContext& ctx, uint32_t actorIndex,
        host::Block<Element> host::character_struct_definition::*member, uint32_t elementBytes, int32_t index)
    {
        uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
        uint32_t character = Load32(actor + kActorCharacter);
        // Look in the character, then in its parent, and so on
        for (int depth = 0; depth < kMaxChain && character != kNone; depth++)
        {
            const host::character_tag* tag = tags::TagBySlotOf<host::character_tag>(character & 0xFFFF);
            if (!tag)
                return std::nullopt;
            const host::Block<Element>& block = tag->character.*member;
            // It has some: take the wanted one, or the first when there aren't so many
            if (block.storedCount > 0)
            {
                if (index < block.storedCount)
                    return block.address + uint32_t(index * int32_t(elementBytes));
                return block.address;
            }
            character = tag->character.parent_character.datum;
        }
        // No one in the chain has any; or too many parents, so they must be going round in a circle
        return character == kNone ? std::optional<uint32_t>(0u) : std::nullopt;
    }

    // The attitude of the actor's style (actor_get_style; 0 without one), the index of the attitude-dependent
    // character properties.
    std::optional<int32_t> ActorStyleAttitude(const PPCContext& ctx, uint32_t actorIndex)
    {
        uint32_t style = ActorStyleDatum(ctx, actorIndex);
        // Without a style, the first
        if (style == kNone)
            return 0;
        const host::style_tag* tag = tags::TagBySlotOf<host::style_tag>(style & 0xFFFF);
        if (!tag)
            return std::nullopt;
        return int32_t(tag->style.attitude);
    }

    // The character properties element for the actor's style attitude.
    template <typename Element>
    std::optional<uint32_t> ActorAttitudeProperties(const PPCContext& ctx,
        host::Block<Element> host::character_struct_definition::*member, uint32_t elementBytes)
    {
        std::optional<int32_t> attitude = ActorStyleAttitude(ctx, ctx.r3.u32);
        if (!attitude)
            return std::nullopt;
        return CharacterPropertiesElement(ctx, ctx.r3.u32, member, elementBytes, *attitude);
    }
}

// Gives how this actor behaves in a swarm.
//   In:  r3 actor
//   Out: r3 = the address of its character's values for the attitude it has, or 0 when it has none
// (name unconfirmed)
H3_REPLACE_INT(82518F20, actor_get_swarm_properties, {
    return ActorAttitudeProperties(ctx, &host::character_struct_definition::swarm_properties, 56);
})

// Gives how this actor runs at an enemy to hit it (a "charge").
//   In:  r3 actor
//   Out: r3 = the address of its character's values for the attitude it has, or 0 when it has none
// (name unconfirmed)
H3_REPLACE_INT(820B4630, actor_get_charge_properties, {
    return ActorAttitudeProperties(ctx, &host::character_struct_definition::charge_properties, 124);
})

// Gives how this actor dodges.
//   In:  r3 actor
//   Out: r3 = the address of its character's values for the attitude it has, or 0 when it has none
// (name unconfirmed)
H3_REPLACE_INT(820C3490, actor_get_evasion_properties, {
    return ActorAttitudeProperties(ctx, &host::character_struct_definition::evasion_properties, 20);
})

// Gives how this actor takes cover.
//   In:  r3 actor
//   Out: r3 = the address of its character's values for the attitude it has, or 0 when it has none
// (name unconfirmed)
H3_REPLACE_INT(820C3870, actor_get_cover_properties, {
    return ActorAttitudeProperties(ctx, &host::character_struct_definition::cover_properties, 84);
})

// Gives how this actor flees.
//   In:  r3 actor
//   Out: r3 = the address of its character's values for the attitude it has, or 0 when it has none
// (name unconfirmed)
H3_REPLACE_INT(820C8F30, actor_get_retreat_properties, {
    return ActorAttitudeProperties(ctx, &host::character_struct_definition::retreat_properties, 88);
})

// Gives how this actor searches for an enemy it has lost.
//   In:  r3 actor
//   Out: r3 = the address of its character's values for the attitude it has, or 0 when it has none
// (name unconfirmed)
H3_REPLACE_INT(820D2588, actor_get_search_properties, {
    return ActorAttitudeProperties(ctx, &host::character_struct_definition::search_properties, 32);
})

// Gives how this actor waits, and shoots at where the enemy was, before it begins to search.
//   In:  r3 actor
//   Out: r3 = the address of its character's values for the attitude it has, or 0 when it has none
// (name unconfirmed)
H3_REPLACE_INT(820CB3C0, actor_get_presearch_properties, {
    return ActorAttitudeProperties(ctx, &host::character_struct_definition::pre_search_properties, 40);
})

// Gives the values that only the flood's combat forms have.
//   In:  r3 actor
//   Out: r3 = the address of its character's values for the attitude it has, or 0 when it has none
// (name unconfirmed)
H3_REPLACE_INT(825190E0, actor_get_combatform_properties, {
    return ActorAttitudeProperties(ctx, &host::character_struct_definition::combatform_properties, 8);
})

// Gives how this actor fights.
//   In:  r3 actor
//   Out: r3 = the address of its character's values for the attitude it has, or 0 when it has none
// (name unconfirmed)
H3_REPLACE_INT(820BF098, actor_get_engage_properties, {
    return ActorAttitudeProperties(ctx, &host::character_struct_definition::engage_properties, 40);
})

// Gives what this actor does when nothing happens.
//   In:  r3 actor
//   Out: r3 = the address of its character's values for the attitude it has, or 0 when it has none
// (name unconfirmed)
H3_REPLACE_INT(820BBFF0, actor_get_idle_properties, {
    return ActorAttitudeProperties(ctx, &host::character_struct_definition::idle_properties, 12);
})

// Gives how well an actor sees and hears. That depends on what it is doing: there are four sets.
//   In:  r3 actor {+92 character, +770 how alert it is, +904 vehicle}
//   Out: r3 = address of the set, or 0
// (name unconfirmed)
H3_REPLACE_INT(820AFE20, actor_get_perception_properties, {
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    int32_t mode;
    // In a vehicle: set 1
    if (Load32(actor + 904) == kNone)
    {
        // Otherwise by how alert it is: 0 and 1 give set 3, 2 and 3 set 0, more set 2
        const int32_t state = LoadS16(actor + 770);
        mode = state <= 1 ? 3 : (state >= 4 ? 2 : 0);
    }
    else
        mode = 1;
    return CharacterPropertiesElement(ctx, ctx.r3.u32, &host::character_struct_definition::perception_properties, 44, mode);
})

// Gives how an actor shoots with the weapon it holds: long or short bursts, for example.
//   In:  r3 actor
//   Out: r3 = the address of the values, or 0
// (name unconfirmed)
H3_REPLACE_INT(820C1CD0, actor_get_firing_pattern_properties, {
    constexpr uint32_t kFiringPatternBytes = 28;
    const uint32_t actorIndex = ctx.r3.u32;
    const uint32_t weapon = Call(ctx, base, actor_get_current_weapon, actorIndex);
    if (weapon == kNone)
        return 0u;
    const uint32_t weaponDefinition = objects::ObjectDefinition(ctx, weapon);
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    uint32_t character = Load32(actor + kActorCharacter);
    // Look in the character, then in its parent, and so on
    for (int depth = 0; depth < kMaxChain && character != kNone; depth++)
    {
        const host::character_tag* tag = tags::TagBySlotOf<host::character_tag>(character & 0xFFFF);
        if (!tag)
            return std::nullopt;
        const auto& patterns = tag->character.firing_pattern_properties;
        if (patterns.storedCount > patterns.count || patterns.storedCount > 0x7FFF)
            return std::nullopt;
        for (int32_t i = 0; i < patterns.count; i++)
            // One entry for each weapon it knows
            if (patterns[i].weapon.datum == weaponDefinition)
                return patterns.address + uint32_t(i) * kFiringPatternBytes;
        character = tag->character.parent_character.datum;
    }
    return character == kNone ? std::optional<uint32_t>(0u) : std::nullopt;
})

// Whether an actor holds a weapon that can shoot, and not one that is only for hitting.
//   In:  r3 actor
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820B4560, actor_has_weapon_that_shoots, {
    constexpr uint32_t kWeaponGroup = 0x77656170;  // 'weap'
    const uint32_t actorIndex = ctx.r3.u32;
    const uint32_t weapon = Call(ctx, base, actor_get_current_weapon, actorIndex);
    if (weapon == kNone)
        return 0u;
    const uint32_t definition = objects::ObjectDefinition(ctx, weapon);
    const host::weapon* part = tags::TagPartBySlot<host::weapon>(definition & 0xFFFF, kWeaponGroup);
    if (!part)
        return std::nullopt;
    // Bit 24: it is only for hitting
    if (part->flags & (1u << 24))
        return 0u;
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    const uint32_t unit = Load32(actor + kActorUnit);
    // Its body has flag 2 of +21
    if (unit != kNone && (Load8(objects::ObjectData(ctx, unit) + 21) & 2))
        return 0u;
    return 1u;
})

H3_GAME_FUNCTION(820ADCF0, character_get_general_properties);

namespace
{
    // The numbers for the AI that are the same in the whole game, or 0 when there are none. The game's globals have a list of them
    // {+200 how many, +204 where}, which has one entry at most
    uint32_t AiGlobals()
    {
        const uint32_t globals = Load32(kGameGlobalsTag);
        return globals != 0 && int32_t(Load32(globals + 200)) > 0 ? Load32(globals + 204) : 0;
    }
    constexpr uint32_t kAiGlobalsScaryTargetThreshold = 368;  // real
    constexpr uint32_t kAiGlobalsJumpDownHeights = 172;       // 6 reals: down .. tower
    constexpr uint32_t kGeneralPropertiesScariness = 20;      // real
    constexpr uint32_t kMovementPropertiesJumpHeight = 26;    // s16 enum
}

// Whether an actor is one that others are afraid of.
//   In:  r3 actor
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82564098, actor_is_scary, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    const uint32_t properties = Call(ctx, base, character_get_general_properties, Load32(actor + kActorCharacter));
    const uint32_t ai = AiGlobals();
    if (properties == 0 || ai == 0)
        return 0u;
    // Its character says how scary it is, the game's globals from where on that counts
    const float scariness = LoadFloat(properties + kGeneralPropertiesScariness);
    // "Not a number" (NaN) has to go the same way here as on the console
    return scariness < LoadFloat(ai + kAiGlobalsScaryTargetThreshold) ? 0u : 1u;
})

// Gives how fast an actor may fall when it jumps down: from the height it dares.
//   In:  r3 actor
//   Out: f1 = speed
// (name unconfirmed)
H3_REPLACE_FLOAT(825015F0, actor_get_jump_down_speed, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kRealAnyHeight = 0x82024078;  // 100000.0
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kRealGravity = 0x82058750;  // 6.417323
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    const uint32_t properties = Call(ctx, base, character_get_movement_properties, Load32(actor + kActorCharacter));
    // The character says it as one of eight words, from "none" to "any height"
    int32_t height = LoadS16(properties + kMovementPropertiesJumpHeight);
    // Any height
    if (height == 7)
        return LoadFloat(kRealAnyHeight);
    if (height >= 6)
        height = 6;
    const int32_t index = int16_t(uint16_t(uint32_t(height - 1)));
    float value = LoadFloat(kZero);
    // The game's globals say how high each one is
    if (const uint32_t ai = AiGlobals(); index >= 0 && index < 6 && ai != 0)
        value = LoadFloat(ai + kAiGlobalsJumpDownHeights + uint32_t(index) * 4);
    // Physics: falling from a height gives a speed of the square root of 2 * gravity * height
    value = float(double(value) * Real(kRealTwo));
    value = float(double(value) * Real(kRealGravity));
    return float(std::sqrt(double(value)));
})

// Gives how an actor throws the kind of grenade it has now.
//   In:  r3 actor
//   Out: r3 = the address of the values, or 0 when it has none
// (name unconfirmed)
H3_REPLACE_INT(820BEFB0, actor_get_current_grenade_properties, {
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    const uint32_t unit = Load32(actor + kActorUnit);
    if (unit == kNone)
        return 0u;
    // +650 is the kind of grenade
    const int32_t type = LoadS8(objects::ObjectData(ctx, unit) + 650);
    if (type == -1)
        return 0u;
    return Call(ctx, base, character_get_grenade_properties, Load32(actor + kActorCharacter), uint32_t(type));
})

// Gives a number of an actor's character: probably its rank. See actor_get_squad_leader_relation.
//   In:  r3 actor
//   Out: r3 = the number, or 0
// (name unconfirmed)
H3_REPLACE_INT(820CB8A8, actor_get_general_properties_word_6, {
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    const uint32_t properties = Call(ctx, base, character_get_general_properties, Load32(actor + kActorCharacter));
    return properties == 0 ? 0u : uint32_t(Load16(properties + 6));
})

// Gives which way of climbing up an edge fits a height best.
//   In:  r3 object that climbs; f1 height
//   Out: r3 = 0, 1 or 2
// (name unconfirmed)
H3_REPLACE_INT(82528F90, actor_object_get_hoist_type, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    // Which ones can it do? All, unless its character says something else
    uint32_t types = 0xFFFF;
    // 4099 is the bits of all unit types; only they have an actor
    if ((ShiftBit(uint32_t(int32_t(LoadS8(data + kObjectType)))) & 4099) != 0)
    {
        const uint32_t actorIndex = Load32(data + 364);
        if (actorIndex != kNone)
        {
            const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
            const uint32_t movement = Call(ctx, base, character_get_movement_properties, Load32(actor + kActorCharacter));
            if (movement != 0)
                types = uint32_t(int32_t(Load32(movement + 28)) >> 10);  // srawi
        }
    }
    int32_t nearest = -1;
    if (const uint32_t ai = AiGlobals(); ai != 0)
    {
        const double height = ctx.f1.f64;
        // A very large number, so that the first one fits better
        double best = LoadFloat(kLargest);
        const double half = LoadFloat(kHalf);
        for (uint32_t i = 0; i < 3; i++)
        {
            if ((types & (1u << i)) == 0)
                continue;
            // Each has a least and a most height. The middle of the two is what counts
            const double sum = Single(Real(ai + 200 + i * 8) + Real(ai + 196 + i * 8));
            const double distance = std::fabs(Single(sum * half - height));
            // Not nearer than the best so far
            if (!(distance < best))  // "Not a number" (NaN) has to go the same way here as on the console
                continue;
            best = distance;
            nearest = int32_t(i);
        }
    }
    return nearest == 1 ? 1u : (nearest == 2 ? 2u : 0u);
})

H3_GAME_FUNCTION(820C0430, character_get_weapon_properties);

// Gives how an actor uses the weapon it holds: from how far away, how exactly, and so on.
//   In:  r3 actor
//   Out: r3 = the address of the values, or 0
// (name unconfirmed)
H3_REPLACE_INT(820AFB40, actor_get_current_weapon_properties, {
    const uint32_t actorIndex = ctx.r3.u32;
    // Which weapon does it hold? (sub_820AE510 finds that out)
    const uint32_t weapon = Call(ctx, base, actor_get_current_weapon, actorIndex);
    if (weapon == kNone)
        return 0u;
    // A character's definition has such values for each kind of weapon: look for this one's
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    const uint32_t definition = objects::ObjectDefinition(ctx, weapon);
    return Call(ctx, base, character_get_weapon_properties, Load32(actor + kActorCharacter), definition);
})

// Gives how near an actor has to come to a place to have reached it. Vehicles need more room.
//   In:  r3 actor {+825 whether its own body is a vehicle, +904 vehicle, +1760 its own value, or 0}
//   Out: f1 = distance, at least 0.2
// (name unconfirmed)
H3_REPLACE_FLOAT(820B7EB8, actor_get_destination_radius, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kRealPoint3 = 0x82022518;  // 0.3
    constexpr uint32_t kHalf = 0x82022DC0;     // kRealPoint3 + 2216
    constexpr uint32_t kRealPoint2 = 0x8203385C;  // 0.2
    constexpr uint32_t kActorRadius = 1760;        // real
    constexpr uint32_t kActorVehicle = 904;        // object datum
    constexpr uint32_t kActorUseUnitVehicle = 825; // u8
    constexpr uint32_t kVehicleDestinationRadius = 40;   // character vehicle properties: AI Destination Radius
    constexpr uint32_t kMovementDestinationRadius = 8;   // movement properties: Destination Radius
    const uint32_t actorIndex = ctx.r3.u32;
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    const float radius = LoadFloat(actor + kActorRadius);
    const float zero = LoadFloat(kZero);
    // Never less than 0.2, or it would never get there
    auto atLeast = [&](float value) -> float {
        const float minimum = LoadFloat(kRealPoint2);
        return value > minimum ? value : minimum;  // "Not a number" (NaN) has to go the same way here as on the console
    };
    // Somebody has set it for this actor
    if (radius != zero)  // "Not a number" (NaN) has to go the same way here as on the console
        return atLeast(radius);
    const uint32_t vehicle = Load32(actor + kActorVehicle);
    // It drives: by the vehicle, or 0.5
    if (vehicle != kNone)
    {
        uint32_t properties = Call(ctx, base, actor_get_vehicle_properties, actorIndex,
            objects::ObjectDefinition(ctx, vehicle));
        float value = properties ? LoadFloat(properties + kVehicleDestinationRadius) : radius;
        return value > zero ? atLeast(value) : LoadFloat(kHalf);
    }
    // It is a vehicle itself: by that, or 0.3
    if (Load8(actor + kActorUseUnitVehicle) != 0)
    {
        const uint32_t unit = Load32(actor + kActorUnit);
        uint32_t properties = Call(ctx, base, actor_get_vehicle_properties, actorIndex, objects::ObjectDefinition(ctx, unit));
        if (properties)
        {
            float value = LoadFloat(properties + kVehicleDestinationRadius);
            return value > zero ? atLeast(value) : LoadFloat(kRealPoint3);
        }
    }
    // On foot: by its character, or 0.3
    const uint32_t movement = Call(ctx, base, character_get_movement_properties, Load32(actor + kActorCharacter));
    float value = movement ? LoadFloat(movement + kMovementDestinationRadius) : radius;
    return value > zero ? atLeast(value) : LoadFloat(kRealPoint3);
})

H3_GAME_FUNCTION(82518ED8, character_get_morph_properties);

// Gives which of the three forms of a changing flood creature a character is.
//   In:  r3 character
//   Out: r3 = 0 (shoots), 1 (tank), 2 (sneaks), or NONE
// (name unconfirmed)
H3_REPLACE_INT(8250B5C8, character_get_morph_form, {
    const uint32_t character = ctx.r3.u32;
    const uint32_t morph = Call(ctx, base, character_get_morph_properties, character);
    // It can't change
    if (morph == 0)
        return kNone;
    // Its values name the character for each form: which one is itself?
    for (uint32_t form = 0; form < 3; form++)
        if (Load32(morph + form * 16 + 12) == character)  // tag reference datum
            return form;
    return kNone;
})

H3_GAME_FUNCTION(820CB800, squad_get_task_state_word);
H3_GAME_FUNCTION(820CB8A8, actor_get_general_properties_word_6);

// Compares an actor with the one who leads its squad.
//   In:  r3 actor
//   Out: r3 = 0 (no leader), 1 (another rank), 2 (the same rank), 3 (it is the leader)
// (name unconfirmed)
H3_REPLACE_INT(820CB738, actor_get_squad_leader_relation, {
    const uint32_t actorIndex = ctx.r3.u32;
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    const uint32_t squad = Load32(actor + kActorSquad);
    if (squad == kNone)
        return 0u;
    // Who leads?
    const uint32_t leader = Call(ctx, base, squad_get_task_state_word, uint32_t(int32_t(int16_t(uint16_t(squad)))));
    if (leader == kNone)
        return 0u;
    if (actorIndex == leader)
        return 3u;
    // Compare the two ranks
    const int16_t theirs = int16_t(uint16_t(Call(ctx, base, actor_get_general_properties_word_6, leader)));
    const int16_t ours = int16_t(uint16_t(Call(ctx, base, actor_get_general_properties_word_6, actorIndex)));
    return theirs == ours ? 2u : 1u;
})

// Gives how an actor follows its squad's leader.
//   In:  r3 actor {+1445 whether it can't}
//   Out: r3 = 4 (leads itself, or has the leader's rank), 5 (follows) or 7 (doesn't follow)
// (name unconfirmed; the meanings are guesses)
H3_REPLACE_INT(820CB690, actor_get_squad_role_value, {
    const uint32_t actorIndex = ctx.r3.u32;
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    // 2 = it has the same rank as the leader, 3 = it is the leader
    const uint32_t relation = uint32_t(int32_t(int16_t(uint16_t(Call(ctx, base, actor_get_squad_leader_relation, actorIndex)))));
    if (relation >= 2)
        return 4u;
    if (Load8(actor + 1445) != 0)
        return 7u;
    // Flag 0x1000: its character never does
    const uint32_t movement = Call(ctx, base, character_get_movement_properties, Load32(actor + kActorCharacter));
    if (movement != 0 && (Load32(movement) & 0x1000) != 0)
        return 7u;
    return 5u;
})

namespace
{
    // Actor types (s16 at +4) 20-22 (slw mask 0x00700000): the morphing ones (flood).
    bool ActorCanMorph(uint32_t actor)
    {
        // 0x00700000 is the bits 20, 21 and 22
        return (ShiftBit(uint32_t(int32_t(LoadS16(actor + 4)))) & 0x00700000) != 0;
    }
}

// Gives which form a changing flood creature has now.
//   In:  r3 actor
//   Out: r3 = 0 (shoots), 1 (tank), 2 (sneaks), or NONE for all others
// (name unconfirmed)
H3_REPLACE_INT(820C8898, actor_get_morph_form, {
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    if (!ActorCanMorph(actor))
        return kNone;
    return Call(ctx, base, character_get_morph_form, Load32(actor + kActorCharacter));
})

// Gives into which form a flood creature is changing.
//   In:  r3 actor {+1164, +1165 whether it changes, +1168 into what, or -1}
//   Out: r3 = 0 to 2, or NONE
// (name unconfirmed)
H3_REPLACE_INT(820CB910, actor_get_target_morph_form, {
    const uint32_t actorIndex = ctx.r3.u32;
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    if (!ActorCanMorph(actor))
        return kNone;
    const int32_t form = LoadS16(actor + 1168);
    // It is known, but counts only while the flag is set
    if (form != -1)
        return Load8(actor + 1165) != 0 ? uint32_t(form) : kNone;
    // Otherwise the form it has, while the other flag is set
    if (Load8(actor + 1164) == 0)
        return kNone;
    return Call(ctx, base, actor_get_morph_form, actorIndex);
})

// Whether a flood creature that sneaks goes on with becoming something else.
//   In:  r3 actor {+1168 into what, or -1}
//   Out: r3 = -2 (go on) or -1 (over: another behavior is chosen)
// (name from the game's own list of behaviors: "stealth_morph")
H3_REPLACE_INT(82571C08, behavior_stealth_morph_check, {
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    if (!ActorCanMorph(actor))
        return behaviors::kIsOver;
    if (Call(ctx, base, character_get_morph_form, Load32(actor + kActorCharacter)) != 2)
        return behaviors::kIsOver;
    return Load16(actor + 1168) == 0xFFFF ? kNone : 0xFFFFFFFEu;
})

// Whether a swarm (many small creatures that one actor leads) wants to scatter: it does if it is large enough.
//   In:  r3 actor {+24 its swarm, +816 bit 20 it has to}
//   Out: r3 = 3 or 0
// (name from the game's own list of behaviors: "scatter")
H3_REPLACE_INT(82570680, behavior_scatter_wants, {
    constexpr uint32_t kTlsSwarms = 292;
    const uint32_t actorIndex = ctx.r3.u32;
    const uint32_t swarm = Call(ctx, base, actor_get_swarm_properties, actorIndex);
    if (swarm == 0)
        return 0u;
    // Its character says how many it needs
    const int32_t threshold = LoadS16(swarm);
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    const uint32_t entry = objects::DataArrayElement(ctx, kTlsSwarms, Load32(actor + 24), 52);
    // How many are there?
    if (LoadS16(entry + 28) > threshold)
        return 3u;
    // Or it has been told to anyway (bit 20)
    return ((Load32(actor + 816) >> 20) & 1) ? 3u : 0u;
})

H3_GAME_FUNCTION(823463C0, biped_get_gravity_scale);

// Gives how strongly gravity pulls an actor's body.
//   In:  r3 actor
//   Out: f1 = 1 for normal
// (name unconfirmed)
H3_REPLACE_FLOAT(825016D0, actor_get_gravity_scale, {
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    const uint32_t unit = Load32(actor + kActorUnit);
    if (unit == kNone)
        return LoadFloat(kOne);
    // Only bipeds (type 0) can differ
    if ((ShiftBit(Load8(ObjectHeader(ctx, unit) + 3)) & 1) == 0)
        return LoadFloat(kOne);
    Call(ctx, base, biped_get_gravity_scale, unit);
    // The other function leaves its answer in f1
    return float(ctx.f1.f64);
})

H3_GAME_FUNCTION(820E8BF0, object_animation_graph_has_mode);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);

// Gives which set of animations a character uses: "armored" while its shield is up and it has that set, else "combat".
//   In:  r3 object {+252 its shield}
//   Out: r3 = the set's name, a string id
// (name unconfirmed)
H3_REPLACE_INT(82356178, unit_get_combat_or_armored_mode, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t object = ctx.r3.u32;
    if ((Call(ctx, base, object_animation_graph_has_mode, object, names::kArmored) & 0xFF) == 0)
        return names::kCombat;
    return LoadFloat(objects::ObjectData(ctx, object) + 252) > LoadFloat(kZero) ? names::kArmored : names::kCombat;
})

// Whether a scarab that got stuck wants to get out of there, and has a place on the walkable ground for that.
//   In:  r3 actor {+1120 which sector of the walkable ground, +1140 whether it has one}
//   Out: r3 = 3 or 0
// (name from the game's own list of behaviors: "scarab_cure_isolation")
H3_REPLACE_INT(825740A8, behavior_scarab_cure_isolation_wants, {
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    if (Load8(actor + 1140) == 0)
        return 0u;
    return (Call(ctx, base, pathfinding_sector_reference_valid, actor + 1120) & 0xFF) != 0 ? 3u : 0u;
})

H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820EBA28, object_get_timer_fraction_remaining);

// Works out how scary somebody is: by who they are, in what they sit, what they carry, and what they do. An actor
// flees when an enemy is much scarier than itself.
//   In:  r3 object
//   Out: f1 = how scary, 0 for things and the dead
// (name unconfirmed)
H3_REPLACE_FLOAT(820AE250, object_get_scariness, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kOne = 0x820221FC;  // 1.0
    const uint32_t objectIndex = ctx.r3.u32;
    // Adds as the Xbox does: with the exactness of a float
    auto sum = [](double a, double b) { return double(float(a + b)); };
    const double zero = LoadFloat(kZero);
    double scariness = zero;
    // Nothing there: nothing to be afraid of
    if (objectIndex == kNone)
        return float(scariness);
    // The object's data, and what the AI's settings say
    const uint32_t ai = AiGlobals(), object = objects::ObjectData(ctx, objectIndex);
    // Dead
    if ((Load32(object + 276) >> 2) & 1)
        return float(zero);
    // 4099 is the bits of all unit types
    if ((ShiftBit(uint32_t(int32_t(LoadS8(object + 154)))) & 4099) == 0)
        return float(zero);
    const uint32_t actorIndex = Load32(object + 364);
    uint32_t actor = 0;
    if (actorIndex != kNone)
        actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    uint32_t weapon;
    // An actor: its character says it
    if (actor != 0)
    {
        const uint32_t properties = Call(ctx, base, character_get_general_properties, Load32(actor + kActorCharacter));
        scariness = LoadFloat(properties + kGeneralPropertiesScariness);
        weapon = Call(ctx, base, actor_get_current_weapon, actorIndex);
    }
    else
    {
        // A player: which weapon is in the hand? (+608 is where the four weapons are, that is 152 words)
        const int32_t slot = LoadS8(object + 602);
        weapon = slot == -1 ? kNone : Load32(object + uint32_t(slot + 152) * 4);
        // All players are equally scary
        if (Load32(object + 380) != kNone && ai != 0)
            scariness = LoadFloat(ai + 376);
    }
    // The weapon in the left hand
    const int32_t slot2 = LoadS8(object + 603);
    const uint32_t weapon2 = slot2 == -1 ? kNone : Load32(object + uint32_t(slot2 + 152) * 4);
    const uint32_t parent = Load32(object + 16);
    // In a vehicle (type 1): the seat adds something, since some have a gun
    if (parent != kNone)
    {
        const uint32_t vehicle = objects::ObjectData(ctx, parent);
        const int32_t seat = LoadS16(object + 582);
        if (Load8(vehicle + 154) == 1 && seat != -1)
        {
            uint32_t definition = RawTagAddress(Load32(vehicle));
            const uint32_t entry = Load32(definition + 676) + uint32_t(seat) * 228;
            scariness = sum(LoadFloat(entry + 60), scariness);
        }
    }
    // Each weapon adds something
    if (weapon != kNone)
        scariness = sum(LoadFloat(RawTagAddress(objects::ObjectDefinition(ctx, weapon)) + 900), scariness);
    if (weapon2 != kNone)
        scariness = sum(LoadFloat(RawTagAddress(objects::ObjectDefinition(ctx, weapon2)) + 900), scariness);
    if (actor != 0)
    {
        if (ai == 0)
            return float(scariness);
        // It is raging
        if (Load8(actor + 834) != 0)
            scariness = sum(LoadFloat(ai + 380), scariness);
        // Or it is doing behavior 18
        if (int16_t(uint16_t(Call(ctx, base, actor_find_behavior_depth, actorIndex, behaviors::kKamikazeBehavior))) != -1)
            scariness = sum(LoadFloat(ai + 384), scariness);
    }
    if (ai == 0 || Load32(object + 380) == kNone)
        return float(scariness);
    // A player with a piece of equipment at work, perhaps
    const uint32_t target = Load32(object + 640);
    if (target == kNone)
        return float(scariness);
    Call(ctx, base, object_get_timer_fraction_remaining, target);
    const double timerFractionRemaining = ctx.f1.f64;
    uint32_t definition = RawTagAddress(objects::ObjectDefinition(ctx, target));
    // Its time is over
    if (!(timerFractionRemaining > zero))  // "Not a number" (NaN) has to go the same way here as on the console
        return float(scariness);
    // How long has it been at work, in seconds? Long enough?
    double scaled = double(float(Real(kOne) - timerFractionRemaining));
    scaled = double(float(scaled * Real(definition + 428)));
    if (!(scaled > Real(definition + 448)))  // "Not a number" (NaN) has to go the same way here as on the console
        return float(scariness);
    if (Load32(definition + 536) == 0)
        return float(scariness);
    return float(sum(LoadFloat(ai + 388), scariness));
})

// Whether a flood creature that shoots wants to pull itself together, so that shots hurt it less ("turtle").
//   In:  r3 actor {+816 bit 19 it has to, +1012 how much it is under fire, +1172 ticks to wait, +1196 its target}
//   Out: r3 = 3 (yes) or 0
// (name from the game's own list of behaviors: "ranged_turtle")
H3_REPLACE_INT(825733E0, behavior_ranged_turtle_wants, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kRealPoint2 = 0x8203385C;  // 0.2
    constexpr uint32_t kHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kOne = 0x820221FC;     // kHalf - 3012
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    const uint32_t morph = Call(ctx, base, character_get_morph_properties, Load32(actor + kActorCharacter));
    // From how much fire on, and how far away the enemy has to be; the character can say something else
    float threshold = LoadFloat(kRealPoint2);
    float coverThreshold = LoadFloat(kOne);
    const float zero = LoadFloat(kZero);
    if (morph != 0)
    {
        // Only numbers above 0 count: 0 means "not said"
        float value = LoadFloat(morph + 204);
        if (value > zero)
            threshold = value;
        value = LoadFloat(morph + 220);
        if (value > zero)
            coverThreshold = value;
    }
    uint32_t state = 0;
    // Not so soon after the last time
    if (LoadS16(actor + 1172) <= 0)
    {
        if (((Load32(actor + 816) >> 19) & 1) != 0 || LoadFloat(actor + 1012) > threshold)
            state = 3;
    }
    if (state == 0)
        return 0u;
    // The enemy is too near: it couldn't defend itself then
    const uint32_t cover = Load32(actor + kActorCover);
    if (cover == kNone)
        return state;
    const uint32_t reference = objects::DataArrayElement(ctx, kTlsPropReferences, cover, kPropReferenceBytes);
    const float limit = float(double(coverThreshold) + Real(kHalf));
    return LoadFloat(reference + 52) < limit ? 0u : state;
})

H3_GAME_FUNCTION(820C82C0, actor_slot_iterator_next);

// Whether an actor that has lost sight of its enemy should wait and shoot at the place, before it searches there
// (behavior 46, presearch).
//   In:  r3 actor {+832, +834 it does something else, +1196 its target}
//   Out: r3 = 3 (yes) or 0
// (name unconfirmed)
H3_REPLACE_INT(820CB250, actor_cover_prop_search_state, {
    constexpr uint32_t kTls180 = 180;
    const uint32_t actorIndex = ctx.r3.u32;
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    // Two reasons why there is nothing to look for
    if (Load8(actor + 834) != 0 || Load8(actor + 832) != 0)
        return 0u;
    // Whom does it fight? Without a target there is nobody to wait for
    const uint32_t cover = Load32(actor + kActorCover);
    if (cover == kNone)
        return 0u;
    const uint32_t reference = objects::DataArrayElement(ctx, kTlsPropReferences, cover, kPropReferenceBytes);
    const uint32_t index = Load32(reference + 20);
    if (index == kNone)
        return 0u;
    // What is known about where the enemy went (TLS 360). << 8 multiplies by 256, the size of an entry
    const uint32_t entry = Load32(TlsSlot(ctx, tls::kTrackings) + 68) + ((index & 0xFFFF) << 8);
    if (entry == 0 || entry + 116 == 0)
        return 0u;
    const uint32_t state = entry + 116;
    if (Load16(state) & 8)
        return 0u;
    // Its character has to know how
    if (Call(ctx, base, actor_get_presearch_properties, actorIndex) == 0)
        return 0u;
    if (Load16(state + 2) == 6)
        return 3u;
    // Or has it joined others who already do that, for the same enemy? Go through the orders that it shares with others,
    // for behavior 46
    const uint32_t target = Load32(reference + 16);
    GuestFrame frame(ctx, base, 16);
    const uint32_t iterator = frame.Address(0);
    h3::GuestRef<uint32_t>(iterator) = actorIndex;
    h3::GuestRef<uint16_t>(iterator + 4) = uint16_t(0xFFFF);
    h3::GuestRef<uint16_t>(iterator + 6) = uint16_t(behaviors::kPresearch);
    h3::GuestRef<uint8_t>(iterator + 8) = uint8_t(0);
    // Go from one to the next, until one is about the same target
    while (const uint32_t found = Call(ctx, base, actor_slot_iterator_next, iterator))
    {
        const uint32_t element = objects::DataArrayElement(ctx, kTls180, Load32(found + 8), 204);
        const uint32_t prop = Load32(element + 152);
        if (prop == kNone)
            continue;
        // The same enemy
        if (Load32(objects::DataArrayElement(ctx, kTlsPropReferences, prop, kPropReferenceBytes) + 16) == target)
            return 3u;
    }
    return 0u;
})

H3_GAME_FUNCTION(820A1AD0, object_is_upended);
H3_GAME_FUNCTION(8209A080, object_get_origin);

// Whether an actor can use an object, a vehicle say: it doesn't lie upside down, is near, and almost stands still.
//   In:  r3 actor; r4 object; r6 0 to leave out the last two; f1 how near
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820B5870, actor_object_reachable, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kRealMaximumSpeedSquared = 0x82033BC0;  // 0.25
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    const uint32_t object = ctx.r4.u32;
    const double radius = ctx.f1.f64;
    const uint32_t check = ctx.r6.u32;
    if ((Call(ctx, base, object_is_upended, object) & 0xFF) != 0)
        return 0u;
    // That was all that is wanted
    if ((check & 0xFF) == 0)
        return 1u;
    GuestFrame frame(ctx, base, 16);
    const uint32_t point = frame.Address(0);
    Call(ctx, base, object_get_origin, object, point);
    // By Pythagoras. Compare the squares: that saves a square root
    const double dx = double(float(Real(point) - Real(actor + 856)));
    const double dz = double(float(Real(point + 8) - Real(actor + 864)));
    const double dy = double(float(Real(point + 4) - Real(actor + 860)));
    const double limit = double(float(radius * radius));
    double d = double(float(dx * dx));
    d = double(float(dz * dz + d));
    d = double(float(dy * dy + d));
    if (d > limit)
        return 0u;
    // It is near enough. Now look at the object itself
    const uint32_t data = objects::ObjectData(ctx, object);
    // The same for its speed
    double v = double(float(Real(data + 124) * Real(data + 124)));
    v = double(float(Real(data + 120) * Real(data + 120) + v));
    v = double(float(Real(data + 128) * Real(data + 128) + v));
    return v > Real(kRealMaximumSpeedSquared) ? 0u : 1u;
})

H3_GAME_FUNCTION(820FBA48, cluster_has_weather);
H3_GAME_FUNCTION(820FB3F8, game_audibility_lookup_new);
H3_GAME_FUNCTION(820FB4D0, game_audibility_rooms_door_bit);
H3_GAME_FUNCTION(820FB5B0, game_audibility_get_room_distance);

// Whether an actor hears a sound: by how loud it is, how far away, and whether there are walls between.
//   In:  r3 actor; r4 the actor's ears {+0 where, +24 where it looks, +36 in which area}; r5 where the sound is; r6
//        in which area; r7 how loud, 0 to 4; r9 kind of sound
//   Out: r3 = 0 (no), 2 (yes) or 3 (yes, and it is loud)
// (name unconfirmed)
H3_REPLACE_INT(820B17B8, actor_can_hear_sound, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kRealBehind = 0x82022510;  // 0.8
    constexpr uint32_t kRealSeventy = 0x820226CC;  // 0.7
    constexpr uint32_t kRealForty = 0x82022DB8;  // 0.4
    constexpr uint32_t kRealFortyFiveHundredths = 0x820271B8;  // 0.45
    constexpr uint32_t kRealOneFifth = 0x8203385C;  // 0.2
    constexpr uint32_t kRealQuarter = 0x82033BC0;  // 0.25
    constexpr uint32_t kRealFourThirds = 0x82025888;  // 1.333333
    constexpr uint32_t kActorMode768 = 768;  // s16 (meaning unknown)
    auto mul = [](double a, double b) { return double(float(a * b)); };

    const uint32_t actorIndex = ctx.r3.u32, listener = ctx.r4.u32, sound = ctx.r5.u32, soundCluster = ctx.r6.u32;
    const int32_t volume = int16_t(uint16_t(ctx.r7.u32));
    const int32_t r9 = int16_t(uint16_t(ctx.r9.u32));
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    // How well does this character hear? One that can't, or a sound without volume: no
    const uint32_t properties = Call(ctx, base, actor_get_perception_properties, actorIndex);
    if (properties == 0 || volume == 0)
        return 0u;
    const uint32_t listenerCluster = listener + 36;
    // One of them is outside of the level
    if (Load8(listenerCluster) == 255 || Load8(soundCluster) == 255)
        return 0u;
    // From the ears to the sound
    const double dy = double(float(Real(sound + 4) - Real(listener + 4)));
    const double dz = double(float(Real(sound + 8) - Real(listener + 8)));
    const double dx = double(float(Real(sound + 0) - Real(listener + 0)));
    // How much do the two directions agree? Below 0 it is behind
    const double t = mul(Real(listener + 28), dy);
    const double zz = mul(dz, dz);
    double dot = double(float(Real(listener + 32) * dz + t));
    const double xx = double(float(dx * dx + zz));
    dot = double(float(Real(listener + 24) * dx + dot));
    // By Pythagoras, without the root
    const double distanceSquared = double(float(dy * dy + xx));
    // Begin with the distance its character says, and make it smaller for each reason
    double range = Real(properties + 24);
    // Behind: 0.8
    if (dot < Real(kZero))
        range = mul(range, Real(kRealBehind));
    const int32_t mode = LoadS16(actor + kActorMode768);
    // It isn't paying attention
    if (mode == 3)
        range = mul(range, Real(kRealSeventy));
    else if (mode == 1)
        range = mul(range, Real(kRealForty));
    // By how loud it is
    switch (volume)
    {
    case 4:
        range = mul(range, Real(kRealOneFifth));
        break;
    case 1:
        range = mul(range, Real(kRealFortyFiveHundredths));
        break;
    case 3:
        range = mul(range, Real(kRealSeventy));
        break;
    }
    // In a storm one hears only a quarter as far
    if (Call(ctx, base, cluster_has_weather, listenerCluster) & 0xFF ||
        Call(ctx, base, cluster_has_weather, soundCluster) & 0xFF)
        range = mul(range, Real(kRealQuarter));
    if (r9 != 0 && r9 != 1)
        range = mul(range, Real(kRealSeventy));
    // Compare the squares: too far even without walls
    if (!(distanceSquared < mul(range, range)))
        return 0u;
    const uint32_t a = Load16(listenerCluster), b = Load16(soundCluster);
    double propagation;
    {
        GuestFrame frame(ctx, base, 144);
        // How far is it along the rooms and corridors? A table that was made with the level knows
        const uint32_t lookup = frame.Address(0);
        Call(ctx, base, game_audibility_lookup_new, lookup, Load32(kScenarioTagNumber), Load32(kZoneSet));
        // A closed door is between
        if (Call(ctx, base, game_audibility_rooms_door_bit, lookup, a, b) & 0xFF)
            return 0u;
        Call(ctx, base, game_audibility_get_room_distance, lookup, a, b);
        propagation = ctx.f1.f64;
    }
    // Sound that goes around corners counts 4/3 of that way
    const double distance = double(float(std::sqrt(distanceSquared)));
    double heard = mul(propagation, Real(kRealFourThirds));
    if (!(heard > distance))
        heard = double(float(std::sqrt(distanceSquared)));
    if (!(heard < range))
        return 0u;
    return volume >= 3 ? 3u : 2u;
})

// Says how an actor may walk: which ground it can use, how high it can jump and climb. Finding a way starts with this.
//   In:  r3 actor; r4 where to put it {+0 what is allowed, one bit each, +4 a number of its character, +8 the heights that it may jump, one
//          bit each, +12 (byte) any height, +14 to +20 four numbers of 2 bytes, the first is how wide it is, +24 where the actor keeps more}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(820C7AA0, actor_get_pathfinding_settings, {
    const uint32_t actor = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = Load32(TlsSlot(ctx, tls::kActors) + objects::kDataArrayElements) + (actor & 0xFFFF) * kActorBytes;
    const uint32_t character = Load32(data + kActorCharacter), script = Load32(data + kActorCommandScript);
    // A style says what is allowed: the first word of its list {+68 how many, +72 the list}, moved up by one bit
    const auto Allows = [](uint32_t style) { return int32_t(Load32(style + 68)) > 0 ? Load32(Load32(style + 72)) << 1 : 0; };
    // The style of its character. Without one, everything (2047 is 11 bits, all set)
    const uint32_t styleTag = Load32(TagData(character) + 64), style = styleTag != kNone ? TagData(styleTag) : 0;
    uint32_t allowed = style != 0 ? Allows(style) : 2047;
    // A script that commands the actor can have a style, too, and forbid more
    if (script != kNone)
    {
        const uint32_t entry = Load32(TlsSlot(ctx, tls::kCommandScripts) + objects::kDataArrayElements) + (script & 0xFFFF) * kCommandScriptBytes;
        const uint32_t itsStyle = Load8(entry + kCommandScriptHasStyle) != 0 ? TagData(Load32(entry + kCommandScriptStyle)) : 0;
        if (itsStyle != 0 && int32_t(Load32(itsStyle + 68)) > 0)
            allowed &= Allows(itsStyle);
    }
    // These three are always allowed (bits 0, 8 and 9)
    Store32(out, allowed | 769);
    const uint32_t movement = Call(ctx, base, character_get_movement_properties, character);
    Store8(out + 12, 0);
    Store32(out + 8, 0);
    Store32(out + 4, 0);
    for (const uint32_t number : {14u, 16u, 18u, 20u})
        Store16(out + number, 0);

    if (const uint32_t vehicle = Load32(data + 904); Load8(data + 899) != 0 && Load32(data + kActorUnit) != vehicle)
    {
        // It drives a vehicle: that can't climb, and needs its own width
        const uint32_t properties = Call(ctx, base, actor_get_vehicle_properties, actor, Load32(Data(ctx, vehicle)));
        if (properties != 0)
            Store16(out + 14, Load16(properties + 200));
        Store32(out + 8, 1);
    }
    else if (movement != 0)
    {
        // On foot: by its character. A flag says that no height is too much for it. Else it can do all up to a certain one: (1 << count) - 1
        // sets so many bits, and 7 is "any height"
        constexpr uint32_t kAnyHeight = 0x20;
        const int32_t heights = int16_t(Load16(movement + 26));
        const bool hasFlag = (Load32(movement) & kAnyHeight) != 0;
        if (!hasFlag && heights > 0)
            Store32(out + 8, (1u << std::min(heights, 6)) - 1);
        if (hasFlag || heights >= 7)
            Store8(out + 12, 1);
        // And the rest, just as the character says it
        Store32(out + 4, Load32(movement + 28));
        Store16(out + 14, Load16(movement + 20));
        Store16(out + 16, Load16(movement + 22));
        Store16(out + 18, Load16(movement + 16));
        Store16(out + 20, Load16(movement + 18));
    }
    Store32(out + 24, data + 1028);
    return 1u;
})

H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);

// Gives how far two points of the AI are apart, as a square: that is enough for comparing, and saves a square root.
//   In:  r3 and r4 points {position, +12 what they move along with, or NONE}
//   Out: f1
// (name unconfirmed)
H3_REPLACE_FLOAT(820CD828, ai_point_distance_squared, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    // How far they are apart on one axis (0 x, 4 y, 8 z)
    const auto Apart = [](uint32_t from, uint32_t to, uint32_t axis) { return Single(Real(to + axis) - Real(from + axis)); };
    // Both move along with the same thing: compare them directly. By Pythagoras: the sum of the three squares
    if (Load16(a + 12) == Load16(b + 12))
    {
        const double x = Apart(a, b, 0), z = Apart(a, b, 8), y = Apart(a, b, 4);
        return float(Single(y * y + Single(x * x + Single(z * z))));
    }
    // Else both have to be turned into places in the world first. (The sum begins at the other end here, which can change the last digit)
    const uint32_t placeA = frame.Address(0), placeB = frame.Address(16);
    Call(ctx, base, ai_point_get_world_position, a, placeA);
    Call(ctx, base, ai_point_get_world_position, b, placeB);
    const double z = Apart(placeA, placeB, 8), x = Apart(placeA, placeB, 0), y = Apart(placeA, placeB, 4);
    return float(Single(y * y + Single(z * z + Single(x * x))));
})

// The same for a point of the AI and a plain position.
//   In:  r3 point {position, +12 what it moves along with, or NONE}; r4 position
//   Out: f1 = the distance as a square
// (name unconfirmed)
H3_REPLACE_FLOAT(820B7FD8, ai_point_distance_squared_to_position, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t point = ctx.r3.u32, position = ctx.r4.u32, place = frame.Address(0);
    const auto Apart = [&](uint32_t from, uint32_t axis) { return Single(Real(position + axis) - Real(from + axis)); };
    // It doesn't move. The sums are done in the original's order: another order could change the last digit
    if (Load16(point + 12) == 0xFFFF)
    {
        const double x = Apart(point, 0), z = Apart(point, 8), y = Apart(point, 4);
        return float(Single(y * y + Single(x * x + Single(z * z))));
    }
    // It moves with something: where is that point in the world now?
    Call(ctx, base, ai_point_get_world_position, point, place);
    const double x = Apart(place, 0), z = Apart(place, 8), y = Apart(place, 4);
    return float(Single(y * y + Single(z * z + Single(x * x))));
})

// Gives how long the rest of an actor's way is, up to one of its points.
//   In:  r3 actor {+856 where it is, +1836 whether it has a path}; r4 which point, or -1 for the last
//   Out: f1 = length, 0 without a path
// (name unconfirmed)
H3_REPLACE_FLOAT(82518400, actor_path_get_length, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t actor = Load32(TlsSlot(ctx, tls::kActors) + objects::kDataArrayElements) +
        (ctx.r3.u32 & 0xFFFF) * kActorBytes;
    double length = Real(kZero);
    // It has no way, or that isn't ready: 0
    if (Load8(actor + 1836) == 0 || Load16(actor + 1828) != 1)
        return float(length);
    const uint32_t path = actor + 1836;
    // Up to which point? -1 is "to the end"
    int32_t last = int16_t(uint16_t(ctx.r4.u32));
    if (last == -1)
        last = LoadS8(path + 62);
    // Begin where the actor is
    const uint32_t previous = frame.Address(0), point = frame.Address(16);
    Copy(previous, actor + 856, 12);
    for (int32_t i = LoadS8(path + 63); i < last; i = int16_t(uint16_t(i + 1)))
    {
        Call(ctx, base, ai_point_get_world_position, path + uint32_t(i) * 28 + 76, point);
        // Add the distance from point to point, by Pythagoras
        const double dx = Single(Real(previous) - Real(point));
        const double dz = Single(Real(previous + 8) - Real(point + 8));
        const double dy = Single(Real(previous + 4) - Real(point + 4));
        Copy(previous, point, 12);
        double sum = Single(dx * dx + Single(dz * dz));
        sum = Single(dy * dy + sum);
        length = Single(Single(std::sqrt(sum)) + length);
    }
    return float(length);
})

// Gives how wide an actor's field of view is, as cosines: so one can compare directions without knowing the angles.
//   In:  r3 actor; r4 and r5 where to put two numbers of its character {+24 and +16}, the second a cosine if a vehicle or a seat says it
//          instead; r6 and r7 where to put the cosines of the two angles in which it sees
//   Out: r3 = 1, or 0 when its character has no such values
// (name unconfirmed)
H3_REPLACE_INT(820BCF00, actor_get_vision_cosines, {
    const uint32_t actor = ctx.r3.u32, firstOut = ctx.r4.u32, seatOut = ctx.r5.u32, innerOut = ctx.r6.u32, outerOut = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kSeatBytes = 228;
    const uint32_t data = Load32(TlsSlot(ctx, tls::kActors) + objects::kDataArrayElements) + (actor & 0xFFFF) * kActorBytes;
    // Look for a character that has such values {+156 how many, +160 those}: its own, or else the one that this one is built on {+16}
    uint32_t character = Load32(data + kActorCharacter);
    while (character != kNone && int32_t(Load32(TagData(character) + 156)) <= 0)
        character = Load32(TagData(character) + 16);
    const uint32_t vision = character != kNone ? Load32(TagData(character) + 160) : 0;
    if (vision == 0)
        return 0u;
    const auto Cosine = [&](double angle) {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        return Single(ctx.f1.f64);
    };

    StoreFloat(seatOut, Real(vision + 16));
    if (Load8(data + 899) != 0)
    {
        // It drives: by the vehicle
        const uint32_t properties = Call(ctx, base, actor_get_vehicle_properties, actor, Load32(Data(ctx, Load32(data + 904))));
        if (properties != 0)
            StoreFloat(seatOut, Cosine(Real(properties + 136)));
    }
    else if (Load8(data + 900) != 0)
    {
        // It sits in a seat: as far as it can turn there, to the side where that is more
        const uint32_t unit = Data(ctx, Load32(data + kActorUnit)), seat = SignedShort(unit + kUnitParentSeat);
        if (seat != kNone)
        {
            const uint32_t entry = Load32(TagData(Load32(Data(ctx, Load32(unit + kObjectParent)))) + 676) + seat * kSeatBytes;
            const double toOneSide = -Real(entry + 180), toTheOther = Real(entry + 184);
            StoreFloat(seatOut, Cosine(toOneSide > toTheOther ? toOneSide : toTheOther));
        }
    }
    StoreFloat(firstOut, Real(vision + 24));
    // When it fights (4), it sees more than otherwise
    const uint32_t angles = vision + (Load16(data + 768) == 4 ? 40 : 32);
    StoreFloat(innerOut, Cosine(Real(angles)));
    StoreFloat(outerOut, Cosine(Real(angles + 4)));
    return 1u;
})

// Gives how long an actor waits because of an object: longer for a player than for a thing.
//   In:  r3 actor {+770 how alert it is}; r4 object
//   Out: r3 = ticks
// (name unconfirmed)
H3_REPLACE_INT(820D1370, actor_object_delay_ticks, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kHalf = 0x82022DC0, kOne = 0x820221FC, kTwo = 0x820242D8, kFour = 0x8202A1A4;
    constexpr uint32_t kThree = 0x820242D4, kOneAndHalf = 0x82026484;
    constexpr uint32_t kActorBytes = 2700;
    const uint32_t actor = Actor(ctx, ctx.r3.u32);
    const uint32_t header = TlsElement(ctx, objects::kTlsObjects, ctx.r4.u32, 16);
    // The object's type as a bit
    const uint32_t shift = Load8(header + 3) & 63u;  // slw: 32-63 give 0
    const uint32_t bit = shift < 32 ? 1u << shift : 0u;
    uint32_t seconds = kOne;
    // A unit: 2 seconds when an actor controls it, 4 for a player, else 1
    if (bit & 4099)
    {
        const uint32_t data = Load32(header + 12);
        if (Load32(data + 364) == kNone)
        {
            if (Load32(data + 380) != kNone)
                seconds = kFour;
        }
        else
            seconds = kTwo;
    }
    // A projectile (type 5): 3 seconds; a machine such as a door (type 10): 1.5
    else if (bit & 0x20)
        seconds = kThree;
    else if (bit & 0x400)
        seconds = kOneAndHalf;
    double value = Real(seconds);
    const double half = Real(kHalf);
    // It is alert: half of that
    if (LoadS16(actor + 770) >= 3)
        value = Single(value * half);
    // Seconds times ticks per second, plus a half to round to the nearest
    const double ticks = Single(double(LoadS16(TlsSlot(ctx, tls::kGameTimeGlobals) + 4)));
    return uint32_t(TruncateToInt32(Single(ticks * value + half)));
})

#endif
