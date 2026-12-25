// What an actor (a character the computer plays) is like and what it can do: how well it sees and hears, how scary others
// are to it, how far it dares to jump down, how it changes its form (the flood), how long its way is.
//
// Much of it comes from the definition of its character. That is a chain: a "grunt major" can leave things out, and then its
// parent, the plain grunt, says them. Some values exist several times, one for each attitude (careful, daring, ...); the
// actor's style says which attitude it has.
//
// Some of these functions read the definitions (“tags”) from the copy that this project has unpacked into C++ structures.
// When our copy can't answer, they let the original function handle it.
//
// What the numbers in the names "kActor..." mean: how many bytes from the actor's start a value is. "Cover" was an early
// guess for +1196: it is the actor's target.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "tags/tag_cache.h"
#include "types/behavior_names.h"
#include "types/string_names.h"

#include <cmath>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

namespace
{
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
    namespace host = h3::native::tags::host;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;
    constexpr uint32_t kObjectGroup = 0x6F626A65;  // 'obje'
    constexpr uint32_t kUnitGroup = 0x756E6974;    // 'unit'
    constexpr uint32_t kNone = objects::kNone;
    constexpr uint32_t kRealZero = 0x8202251C;     // read-only real the originals load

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
        return h3::native::tags::TagPartBySlot<host::object_struct_definition>(definition & 0xFFFF, kObjectGroup);
    }

    constexpr int kMaxChain = 256;  // longer object/character chains are loops
}

// Whether the actor's target is a thing that can be shot to pieces, and still has some health.
//   In:  r3 actor {+1196 its target, +1208 the target's object}
//   Out: r3 = 3 (yes) or 0
// (name from the game's own list of behaviors: "destroy_cover")
H3_REPLACE_INT(82542338, behavior_destroy_cover_wants, {
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    if (objects::Load32(actor + kActorCover) == kNone)
        return 0u;
    // What does it hide behind?
    uint32_t object = objects::Load32(actor + kActorCoverObject);
    if (object == kNone)
        return 0u;
    // Can that be destroyed? Its definition knows
    uint32_t data = objects::ObjectData(ctx, object);
    const host::object_struct_definition* part = ObjectPart(objects::Load32(data));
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
    return objects::LoadFloat(data + 248) > objects::LoadFloat(kRealZero) ? 3u : 0u;
})

// Whether an actor carries a certain kind of equipment.
//   In:  r3 actor
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820C21D8, actor_unit_has_equipment_with_ai_type, {
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t unit = objects::ObjectData(ctx, objects::Load32(actor + kActorUnit));
    uint32_t child = objects::Load32(unit + kObjectFirstChild);
    // Go through all that is attached to its body; each knows the next one
    for (int i = 0; i < 65536 && child != kNone; i++)
    {
        uint32_t data = objects::ObjectData(ctx, child);
        if (objects::Load8(data + kObjectType) == 3)  // equipment
        {
            const host::object_struct_definition* part = ObjectPart(objects::Load32(data));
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
        child = objects::Load32(data + kObjectNextSibling);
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
        uint32_t script = objects::Load32(actor + kActorCommandScript);
        // A script that commands the actor can give it a style
        if (script != kNone)
        {
            uint32_t element = objects::DataArrayElement(ctx, tls::kCommandScripts, script, kCommandScriptBytes);
            if (objects::Load8(element + kCommandScriptHasStyle) != 0)
            {
                uint32_t style = objects::Load32(element + kCommandScriptStyle);
                if (objects::RawTagAddress(style) != 0)
                    return style;
            }
        }
        // Otherwise its squad has one
        uint32_t squad = objects::Load32(actor + kActorSquad);
        if (squad == kNone)
            return kNone;
        uint32_t style = objects::Load32(objects::DataArrayElement(ctx, tls::kSquads, squad, kSquadBytes) + kSquadStyle);
        if (style == kNone || objects::RawTagAddress(style) == 0)
            return kNone;
        return style;
    }
}

// Gives an actor's style: which behaviors it may use, and how daring it is.
//   In:  r3 actor
//   Out: r3 = the style's address, or 0
// (name unconfirmed)
H3_REPLACE_INT(820B4710, actor_get_style, {
    uint32_t style = ActorStyleDatum(ctx, ctx.r3.u32);
    return style == kNone ? 0u : objects::RawTagAddress(style);
})

// Whether an actor may dash forward again (a "surge"). It has to rest between two of them.
//   In:  r3 actor {+92 character, +760 when it last did it, or -1}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82571390, actor_can_guardian_surge, {
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t character = objects::Load32(actor + kActorCharacter);
    const host::character_guardian_block* guardian = nullptr;
    uint32_t guardianAddress = 0;
    // Look for the values in its character, then in the parent, and so on
    for (int depth = 0; depth < kMaxChain && character != kNone; depth++)
    {
        const host::character_tag* tag = h3::native::tags::TagBySlotOf<host::character_tag>(character & 0xFFFF);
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
    int32_t lastSurge = int32_t(objects::Load32(actor + kActorLastGuardianSurge));
    if (lastSurge == -1)
        return 1u;
    uint32_t gameTime = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    // How long ago was it? Ticks times seconds per tick
    int32_t ticks = int32_t(objects::Load32(gameTime + h3::native::game::game_time::kElapsedTicks) - uint32_t(lastSurge));
    float seconds = float(double(int64_t(ticks))) * objects::LoadFloat(gameTime + h3::native::game::game_time::kSecondsPerTick);
    return seconds > guardian->surge_delay_time ? 1u : 0u;
})

// Gives how a character throws one kind of grenade.
//   In:  r3 character; r4 kind of grenade
//   Out: r3 = the address of its values, or 0
// (name unconfirmed)
H3_REPLACE_INT(820BF010, character_get_grenade_properties, {
    constexpr uint32_t kGrenadeBytes = 0x3C;
    uint32_t character = ctx.r3.u32;
    int16_t type = int16_t(uint16_t(ctx.r4.u32));
    // Look in the character, then in its parent, and so on
    for (int depth = 0; depth < kMaxChain && character != kNone; depth++)
    {
        const host::character_tag* tag = h3::native::tags::TagBySlotOf<host::character_tag>(character & 0xFFFF);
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
    uint32_t prop = objects::DataArrayElement(ctx, tls::kProps, ctx.r3.u32, kPropBytes);
    uint32_t object = objects::Load32(prop + kPropObject);
    uint32_t header = objects::ObjectHeader(ctx, object);
    uint32_t data = objects::Load32(header + objects::kObjectHeaderData);
    // A biped (type 0)
    if (objects::Load8(data + kObjectType) == 0 && (objects::ShiftBit(objects::Load8(header + 3)) & 0x1003) != 0)
    {
        uint32_t parent = objects::Load32(data + kObjectParent);
        int32_t seat = objects::LoadS16(data + kUnitParentSeat);
        // In a seat of something: is it one for boarding?
        if (parent != kNone && seat != -1)
        {
            uint32_t definition = objects::ObjectDefinition(ctx, parent);
            const host::unit_struct_definition* unit =
                h3::native::tags::TagPartBySlot<host::unit_struct_definition>(definition & 0xFFFF, kUnitGroup);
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
        uint32_t parent = objects::Load32(objects::ObjectData(ctx, object) + kObjectParent);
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
    uint32_t reference = objects::DataArrayElement(ctx, kTlsPropReferences, ctx.r3.u32, kPropReferenceBytes);
    int32_t state = objects::LoadS8(reference + 28);
    if (state < 1 || state > 2)
        return 0u;
    int32_t kind = objects::LoadS8(reference + 2);
    if (kind != 7 && kind != 6)
        return 0u;
    // Dead?
    uint32_t data = objects::ObjectData(ctx, objects::Load32(reference + 16));
    if (((objects::Load32(data + 276) >> 2) & 1) == 0)
        return 0u;
    if (objects::Load8(data + kObjectType) != 0)  // not a biped
        return 0u;
    const host::biped_tag* biped = h3::native::tags::TagBySlotOf<host::biped_tag>(objects::Load32(data) & 0xFFFF);
    if (!biped)
        return std::nullopt;
    // The definition has to say what it will become
    if (biped->biped.reanimation_character.datum == kNone)
        return 0u;
    // Both flags together mean that it can't be used
    uint8_t flags = objects::Load8(data + 21);
    return ((flags & 1) && (flags & 2)) ? 0u : 1u;
})

// Actor property lookups: a character properties block (one element per mode or attitude) on the actor's character,
// or the first parent character that has elements.
PPC_EXTERN_FUNC(sub_820AE510);  // actor_get_current_weapon: actor_get_weapon (guest memory only)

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
        uint32_t character = objects::Load32(actor + kActorCharacter);
        // Look in the character, then in its parent, and so on
        for (int depth = 0; depth < kMaxChain && character != kNone; depth++)
        {
            const host::character_tag* tag = h3::native::tags::TagBySlotOf<host::character_tag>(character & 0xFFFF);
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
        const host::style_tag* tag = h3::native::tags::TagBySlotOf<host::style_tag>(style & 0xFFFF);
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
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    int32_t mode;
    // In a vehicle: set 1
    if (objects::Load32(actor + 904) != kNone)
        mode = 1;
    else
    {
        // Otherwise by how alert it is: 0 and 1 give set 3, 2 and 3 set 0, more set 2
        int32_t state = objects::LoadS16(actor + 770);
        mode = state <= 1 ? 3 : (state >= 4 ? 2 : 0);
    }
    return CharacterPropertiesElement(ctx, ctx.r3.u32, &host::character_struct_definition::perception_properties, 44, mode);
})

// Gives how an actor shoots with the weapon it holds: long or short bursts, for example.
//   In:  r3 actor
//   Out: r3 = the address of the values, or 0
// (name unconfirmed)
H3_REPLACE_INT(820C1CD0, actor_get_firing_pattern_properties, {
    constexpr uint32_t kFiringPatternBytes = 28;
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t weapon = h3::native::Call(ctx, base, sub_820AE510, actorIndex);
    if (weapon == kNone)
        return 0u;
    uint32_t weaponDefinition = objects::ObjectDefinition(ctx, weapon);
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    uint32_t character = objects::Load32(actor + kActorCharacter);
    // Look in the character, then in its parent, and so on
    for (int depth = 0; depth < kMaxChain && character != kNone; depth++)
    {
        const host::character_tag* tag = h3::native::tags::TagBySlotOf<host::character_tag>(character & 0xFFFF);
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

// Whether an actor holds a weapon without a certain flag.
//   In:  r3 actor
//   Out: r3 = 1 or 0
// (name unconfirmed; we don't know yet what the flag means)
H3_REPLACE_INT(820B4560, actor_weapon_lacks_flag_24, {
    constexpr uint32_t kWeaponGroup = 0x77656170;  // 'weap'
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t weapon = h3::native::Call(ctx, base, sub_820AE510, actorIndex);
    if (weapon == kNone)
        return 0u;
    uint32_t definition = objects::ObjectDefinition(ctx, weapon);
    const host::weapon* part = h3::native::tags::TagPartBySlot<host::weapon>(definition & 0xFFFF, kWeaponGroup);
    if (!part)
        return std::nullopt;
    // It has it
    if (part->flags & (1u << 24))
        return 0u;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    uint32_t unit = objects::Load32(actor + kActorUnit);
    // Its body has flag 2 of +21
    if (unit != kNone && (objects::Load8(objects::ObjectData(ctx, unit) + 21) & 2))
        return 0u;
    return 1u;
})

PPC_EXTERN_FUNC(sub_820ADCF0);  // character_get_general_properties
PPC_EXTERN_FUNC(sub_820AE150);  // character_get_movement_properties

namespace
{
    // The game's values for the AI, or 0 when there are none; no value when our copy of the game's globals isn't
    // there
    std::optional<uint32_t> AiGlobalsAddress()
    {
        const host::globals_tag* globals = h3::native::tags::GlobalGameGlobals();
        if (!globals)
            return std::nullopt;
        const auto& ai = globals->globals.ai_globals;
        // One set for the whole game
        return ai.storedCount > 0 ? ai.address : 0u;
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
    std::optional<uint32_t> ai = AiGlobalsAddress();
    if (!ai)
        return std::nullopt;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t properties = h3::native::Call(ctx, base, sub_820ADCF0, objects::Load32(actor + kActorCharacter));
    if (properties == 0 || *ai == 0)
        return 0u;
    // Its character says how scary it is, the game's globals from where on that counts
    float scariness = objects::LoadFloat(properties + kGeneralPropertiesScariness);
    return scariness < objects::LoadFloat(*ai + kAiGlobalsScaryTargetThreshold) ? 0u : 1u;  // "Not a number" (NaN) has to go the same way here as on the console
})

// Gives how fast an actor may fall when it jumps down: from the height it dares.
//   In:  r3 actor
//   Out: f1 = speed
// (name unconfirmed)
H3_REPLACE_FLOAT(825015F0, actor_get_jump_down_speed, {
    constexpr uint32_t kRealAnyHeight = 0x82024078;  // 100000.0
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kRealGravity = 0x82058750;  // 6.417323
    const host::globals_tag* globals = h3::native::tags::GlobalGameGlobals();
    if (!globals)
        return std::nullopt;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t properties = h3::native::Call(ctx, base, sub_820AE150, objects::Load32(actor + kActorCharacter));
    if (properties == 0)
        return std::nullopt;  // the original reads through null
    // The character says it as one of eight words, from "none" to "any height"
    int32_t height = objects::LoadS16(properties + kMovementPropertiesJumpHeight);
    // Any height
    if (height == 7)
        return objects::LoadFloat(kRealAnyHeight);
    if (height >= 6)
        height = 6;
    int32_t index = int16_t(uint16_t(uint32_t(height - 1)));
    float value = objects::LoadFloat(kRealZero);
    const auto& ai = globals->globals.ai_globals;
    // The game's globals say how high each one is
    if (index >= 0 && index < 6 && ai.storedCount > 0)
        value = objects::LoadFloat(ai.address + kAiGlobalsJumpDownHeights + uint32_t(index) * 4);
    // Physics: falling from a height gives a speed of the square root of 2 * gravity * height
    value = float(double(value) * double(objects::LoadFloat(kRealTwo)));
    value = float(double(value) * double(objects::LoadFloat(kRealGravity)));
    return float(std::sqrt(double(value)));
})

// Gives how an actor throws the kind of grenade it has now.
//   In:  r3 actor
//   Out: r3 = the address of the values, or 0 when it has none
// (name unconfirmed)
H3_REPLACE_INT(820BEFB0, actor_get_current_grenade_properties, {
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t unit = objects::Load32(actor + kActorUnit);
    if (unit == kNone)
        return 0u;
    // +650 is the kind of grenade
    int32_t type = objects::LoadS8(objects::ObjectData(ctx, unit) + 650);
    if (type == -1)
        return 0u;
    return h3::native::Call(ctx, base, sub_820BF010, objects::Load32(actor + kActorCharacter), uint32_t(type));
})

// Gives a number of an actor's character: probably its rank. See actor_get_squad_leader_relation.
//   In:  r3 actor
//   Out: r3 = the number, or 0
// (name unconfirmed)
H3_REPLACE_INT(820CB8A8, actor_get_general_properties_word_6, {
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t properties = h3::native::Call(ctx, base, sub_820ADCF0, objects::Load32(actor + kActorCharacter));
    return properties == 0 ? 0u : uint32_t(objects::Load16(properties + 6));
})

// Gives which way of climbing up an edge fits a height best.
//   In:  r3 object that climbs; f1 height
//   Out: r3 = 0, 1 or 2
// (name unconfirmed)
H3_REPLACE_INT(82528F90, actor_object_get_hoist_type, {
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealStart = 0x82021694;    // 0x82022DC0 - 5932
    uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    // Which ones can it do? All, unless its character says something else
    uint32_t types = 0xFFFF;
    // 4099 is the bits of all unit types; only they have an actor
    if ((objects::ShiftBit(uint32_t(int32_t(objects::LoadS8(data + kObjectType)))) & 4099) != 0)
    {
        uint32_t actorIndex = objects::Load32(data + 364);
        if (actorIndex != kNone)
        {
            uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
            uint32_t movement = h3::native::Call(ctx, base, sub_820AE150, objects::Load32(actor + kActorCharacter));
            if (movement != 0)
                types = uint32_t(int32_t(objects::Load32(movement + 28)) >> 10);  // srawi
        }
    }
    std::optional<uint32_t> ai = AiGlobalsAddress();
    if (!ai)
        return std::nullopt;
    int32_t nearest = -1;
    if (*ai != 0)
    {
        double height = ctx.f1.f64;
        // A very large number, so that the first one fits better
        double best = objects::LoadFloat(kRealStart);
        double half = objects::LoadFloat(kRealHalf);
        for (uint32_t i = 0; i < 3; i++)
        {
            if ((types & (1u << i)) == 0)
                continue;
            // Each has a least and a most height. The middle of the two is what counts
            double sum = double(float(double(objects::LoadFloat(*ai + 200 + i * 8)) + double(objects::LoadFloat(*ai + 196 + i * 8))));
            double distance = std::fabs(double(float(sum * half - height)));
            // Not nearer than the best so far
            if (!(distance < best))  // "Not a number" (NaN) has to go the same way here as on the console
                continue;
            best = distance;
            nearest = int32_t(i);
        }
    }
    return nearest == 1 ? 1u : (nearest == 2 ? 2u : 0u);
})

PPC_EXTERN_FUNC(sub_820C0430);  // character_get_weapon_properties

// Gives how an actor uses the weapon it holds: from how far away, how exactly, and so on.
//   In:  r3 actor
//   Out: r3 = the address of the values, or 0
// (name unconfirmed)
H3_REPLACE_INT(820AFB40, actor_get_current_weapon_properties, {
    uint32_t actorIndex = ctx.r3.u32;
    // Which weapon does it hold? (sub_820AE510 finds that out)
    uint32_t weapon = h3::native::Call(ctx, base, sub_820AE510, actorIndex);
    if (weapon == kNone)
        return 0u;
    // A character's definition has such values for each kind of weapon: look for this one's
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    uint32_t definition = objects::ObjectDefinition(ctx, weapon);
    return h3::native::Call(ctx, base, sub_820C0430, objects::Load32(actor + kActorCharacter), definition);
})

PPC_EXTERN_FUNC(sub_820B6668);  // actor_get_vehicle_properties

// Gives how near an actor has to come to a place to have reached it. Vehicles need more room.
//   In:  r3 actor {+825 whether its own body is a vehicle, +904 vehicle, +1760 its own value, or 0}
//   Out: f1 = distance, at least 0.2
// (name unconfirmed)
H3_REPLACE_FLOAT(820B7EB8, actor_get_destination_radius, {
    constexpr uint32_t kRealPoint3 = 0x82022518;  // 0.3
    constexpr uint32_t kRealHalf = 0x82022DC0;     // kRealPoint3 + 2216
    constexpr uint32_t kRealPoint2 = 0x8203385C;  // 0.2
    constexpr uint32_t kActorRadius = 1760;        // real
    constexpr uint32_t kActorVehicle = 904;        // object datum
    constexpr uint32_t kActorUseUnitVehicle = 825; // u8
    constexpr uint32_t kVehicleDestinationRadius = 40;   // character vehicle properties: AI Destination Radius
    constexpr uint32_t kMovementDestinationRadius = 8;   // movement properties: Destination Radius
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    float radius = objects::LoadFloat(actor + kActorRadius);
    float zero = objects::LoadFloat(kRealZero);
    // Never less than 0.2, or it would never get there
    auto atLeast = [&](float value) -> float {
        float minimum = objects::LoadFloat(kRealPoint2);
        return value > minimum ? value : minimum;  // "Not a number" (NaN) has to go the same way here as on the console
    };
    // Somebody has set it for this actor
    if (radius != zero)  // "Not a number" (NaN) has to go the same way here as on the console
        return atLeast(radius);
    uint32_t vehicle = objects::Load32(actor + kActorVehicle);
    // It drives: by the vehicle, or 0.5
    if (vehicle != kNone)
    {
        uint32_t properties = h3::native::Call(ctx, base, sub_820B6668, actorIndex, objects::ObjectDefinition(ctx, vehicle));
        float value = properties ? objects::LoadFloat(properties + kVehicleDestinationRadius) : radius;
        return value > zero ? atLeast(value) : objects::LoadFloat(kRealHalf);
    }
    // It is a vehicle itself: by that, or 0.3
    if (objects::Load8(actor + kActorUseUnitVehicle) != 0)
    {
        uint32_t unit = objects::Load32(actor + kActorUnit);
        uint32_t properties = h3::native::Call(ctx, base, sub_820B6668, actorIndex, objects::ObjectDefinition(ctx, unit));
        if (properties)
        {
            float value = objects::LoadFloat(properties + kVehicleDestinationRadius);
            return value > zero ? atLeast(value) : objects::LoadFloat(kRealPoint3);
        }
    }
    // On foot: by its character, or 0.3
    uint32_t movement = h3::native::Call(ctx, base, sub_820AE150, objects::Load32(actor + kActorCharacter));
    float value = movement ? objects::LoadFloat(movement + kMovementDestinationRadius) : radius;
    return value > zero ? atLeast(value) : objects::LoadFloat(kRealPoint3);
})

PPC_EXTERN_FUNC(sub_82518ED8);  // character_get_morph_properties

// Gives which of the three forms of a changing flood creature a character is.
//   In:  r3 character
//   Out: r3 = 0 (shoots), 1 (tank), 2 (sneaks), or NONE
// (name unconfirmed)
H3_REPLACE_INT(8250B5C8, character_get_morph_form, {
    uint32_t character = ctx.r3.u32;
    uint32_t morph = h3::native::Call(ctx, base, sub_82518ED8, character);
    // It can't change
    if (morph == 0)
        return kNone;
    // Its values name the character for each form: which one is itself?
    for (uint32_t form = 0; form < 3; form++)
        if (objects::Load32(morph + form * 16 + 12) == character)  // tag reference datum
            return form;
    return kNone;
})

PPC_EXTERN_FUNC(sub_820CB800);  // squad_get_task_state_word
PPC_EXTERN_FUNC(sub_820CB8A8);  // actor_get_general_properties_word_6

// Compares an actor with the one who leads its squad.
//   In:  r3 actor
//   Out: r3 = 0 (no leader), 1 (another rank), 2 (the same rank), 3 (it is the leader)
// (name unconfirmed)
H3_REPLACE_INT(820CB738, actor_get_squad_leader_relation, {
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    uint32_t squad = objects::Load32(actor + kActorSquad);
    if (squad == kNone)
        return 0u;
    // Who leads?
    uint32_t leader = h3::native::Call(ctx, base, sub_820CB800, uint32_t(int32_t(int16_t(uint16_t(squad)))));
    if (leader == kNone)
        return 0u;
    if (actorIndex == leader)
        return 3u;
    // Compare the two ranks
    int16_t theirs = int16_t(uint16_t(h3::native::Call(ctx, base, sub_820CB8A8, leader)));
    int16_t ours = int16_t(uint16_t(h3::native::Call(ctx, base, sub_820CB8A8, actorIndex)));
    return theirs == ours ? 2u : 1u;
})

// Gives how an actor follows its squad's leader.
//   In:  r3 actor {+1445 whether it can't}
//   Out: r3 = 4 (leads itself, or has the leader's rank), 5 (follows) or 7 (doesn't follow)
// (name unconfirmed; the meanings are guesses)
H3_REPLACE_INT(820CB690, actor_get_squad_role_value, {
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    // 2 = it has the same rank as the leader, 3 = it is the leader
    uint32_t relation = uint32_t(int32_t(int16_t(uint16_t(h3::native::Call(ctx, base, sub_820CB738, actorIndex)))));
    if (relation >= 2)
        return 4u;
    if (objects::Load8(actor + 1445) != 0)
        return 7u;
    // Flag 0x1000: its character never does
    uint32_t movement = h3::native::Call(ctx, base, sub_820AE150, objects::Load32(actor + kActorCharacter));
    if (movement != 0 && (objects::Load32(movement) & 0x1000) != 0)
        return 7u;
    return 5u;
})

namespace
{
    // Actor types (s16 at +4) 20-22 (slw mask 0x00700000): the morphing ones (flood).
    bool ActorCanMorph(uint32_t actor)
    {
        // 0x00700000 is the bits 20, 21 and 22
        return (objects::ShiftBit(uint32_t(int32_t(objects::LoadS16(actor + 4)))) & 0x00700000) != 0;
    }
}

// Gives which form a changing flood creature has now.
//   In:  r3 actor
//   Out: r3 = 0 (shoots), 1 (tank), 2 (sneaks), or NONE for all others
// (name unconfirmed)
H3_REPLACE_INT(820C8898, actor_get_morph_form, {
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    if (!ActorCanMorph(actor))
        return kNone;
    return h3::native::Call(ctx, base, sub_8250B5C8, objects::Load32(actor + kActorCharacter));
})

// Gives into which form a flood creature is changing.
//   In:  r3 actor {+1164, +1165 whether it changes, +1168 into what, or -1}
//   Out: r3 = 0 to 2, or NONE
// (name unconfirmed)
H3_REPLACE_INT(820CB910, actor_get_target_morph_form, {
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    if (!ActorCanMorph(actor))
        return kNone;
    int32_t form = objects::LoadS16(actor + 1168);
    // It is known, but counts only while the flag is set
    if (form != -1)
        return objects::Load8(actor + 1165) != 0 ? uint32_t(form) : kNone;
    // Otherwise the form it has, while the other flag is set
    if (objects::Load8(actor + 1164) == 0)
        return kNone;
    return h3::native::Call(ctx, base, sub_820C8898, actorIndex);
})

// Whether a flood creature that sneaks goes on with becoming something else.
//   In:  r3 actor {+1168 into what, or -1}
//   Out: r3 = -2 (go on) or -1 (over: another behavior is chosen)
// (name from the game's own list of behaviors: "stealth_morph")
H3_REPLACE_INT(82571C08, behavior_stealth_morph_check, {
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    if (!ActorCanMorph(actor))
        return kNone;
    if (h3::native::Call(ctx, base, sub_8250B5C8, objects::Load32(actor + kActorCharacter)) != 2)
        return kNone;
    return objects::Load16(actor + 1168) == 0xFFFF ? kNone : 0xFFFFFFFEu;
})

// Whether a swarm (many small creatures that one actor leads) wants to scatter: it does if it is large enough.
//   In:  r3 actor {+24 its swarm, +816 bit 20 it has to}
//   Out: r3 = 3 or 0
// (name from the game's own list of behaviors: "scatter")
H3_REPLACE_INT(82570680, behavior_scatter_wants, {
    constexpr uint32_t kTlsSwarms = 292;
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t swarm = h3::native::Call(ctx, base, sub_82518F20, actorIndex);
    if (swarm == 0)
        return 0u;
    // Its character says how many it needs
    int32_t threshold = objects::LoadS16(swarm);
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    uint32_t entry = objects::DataArrayElement(ctx, kTlsSwarms, objects::Load32(actor + 24), 52);
    // How many are there?
    if (objects::LoadS16(entry + 28) > threshold)
        return 3u;
    // Or it has been told to anyway (bit 20)
    return ((objects::Load32(actor + 816) >> 20) & 1) ? 3u : 0u;
})

PPC_EXTERN_FUNC(sub_823463C0);  // biped_get_gravity_scale

// Gives how strongly gravity pulls an actor's body.
//   In:  r3 actor
//   Out: f1 = 1 for normal
// (name unconfirmed)
H3_REPLACE_FLOAT(825016D0, actor_get_gravity_scale, {
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t unit = objects::Load32(actor + kActorUnit);
    if (unit == kNone)
        return objects::LoadFloat(kRealOne);
    // Only bipeds (type 0) can differ
    if ((objects::ShiftBit(objects::Load8(objects::ObjectHeader(ctx, unit) + 3)) & 1) == 0)
        return objects::LoadFloat(kRealOne);
    h3::native::Call(ctx, base, sub_823463C0, unit);
    // The other function leaves its answer in f1
    return float(ctx.f1.f64);
})

PPC_EXTERN_FUNC(sub_820E8BF0);  // object_animation_graph_has_mode
PPC_EXTERN_FUNC(sub_820B36B8);  // pathfinding_sector_reference_valid

// Gives which set of animations a character uses: "armored" while its shield is up and it has that set, else "combat".
//   In:  r3 object {+252 its shield}
//   Out: r3 = the set's name, a string id
// (name unconfirmed)
H3_REPLACE_INT(82356178, unit_get_combat_or_armored_mode, {
    uint32_t object = ctx.r3.u32;
    if ((h3::native::Call(ctx, base, sub_820E8BF0, object, names::kArmored) & 0xFF) == 0)
        return names::kCombat;
    return objects::LoadFloat(objects::ObjectData(ctx, object) + 252) > objects::LoadFloat(kRealZero) ? names::kArmored : names::kCombat;
})

// Whether a scarab that got stuck wants to get out of there, and has a place on the walkable ground for that.
//   In:  r3 actor {+1120 which sector of the walkable ground, +1140 whether it has one}
//   Out: r3 = 3 or 0
// (name from the game's own list of behaviors: "scarab_cure_isolation")
H3_REPLACE_INT(825740A8, behavior_scarab_cure_isolation_wants, {
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    if (objects::Load8(actor + 1140) == 0)
        return 0u;
    return (h3::native::Call(ctx, base, sub_820B36B8, actor + 1120) & 0xFF) != 0 ? 3u : 0u;
})

PPC_EXTERN_FUNC(sub_820AE5E0);  // actor_find_behavior_depth: actor_find_?(r3 actor, r4 s16 value) -> s16 slot or NONE; reads only
PPC_EXTERN_FUNC(sub_820EBA28);  // object_get_timer_fraction_remaining

// Works out how scary somebody is: by who they are, in what they sit, what they carry, and what they do. An actor
// flees when an enemy is much scarier than itself.
//   In:  r3 object
//   Out: f1 = how scary, 0 for things and the dead
// (name unconfirmed)
H3_REPLACE_FLOAT(820AE250, object_get_scariness, {
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealZero2 = 0x8202251C;  // 0.0
    uint32_t objectIndex = ctx.r3.u32;
    // Adds as the Xbox does: with the exactness of a float
    auto sum = [](double a, double b) { return double(float(a + b)); };
    double zero = objects::LoadFloat(kRealZero2);
    double scariness = zero;
    // Nothing there: nothing to be afraid of
    if (objectIndex == kNone)
        return float(scariness);
    std::optional<uint32_t> aiAddress = AiGlobalsAddress();
    if (!aiAddress)
        return std::nullopt;
    uint32_t ai = *aiAddress;
    // The object's data, and what the AI's settings say
    uint32_t object = objects::ObjectData(ctx, objectIndex);
    // Dead
    if ((objects::Load32(object + 276) >> 2) & 1)
        return float(zero);
    // 4099 is the bits of all unit types
    if ((objects::ShiftBit(uint32_t(int32_t(objects::LoadS8(object + 154)))) & 4099) == 0)
        return float(zero);
    uint32_t actorIndex = objects::Load32(object + 364);
    uint32_t actor = 0;
    if (actorIndex != kNone)
        actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    uint32_t weapon;
    // An actor: its character says it
    if (actor != 0)
    {
        uint32_t properties = h3::native::Call(ctx, base, sub_820ADCF0, objects::Load32(actor + kActorCharacter));
        if (properties == 0)
            return std::nullopt;  // the original reads through null
        scariness = objects::LoadFloat(properties + kGeneralPropertiesScariness);
        weapon = h3::native::Call(ctx, base, sub_820AE510, actorIndex);
    }
    else
    {
        // A player: which weapon is in the hand? (+608 is where the four weapons are, that is 152 words)
        int32_t slot = objects::LoadS8(object + 602);
        weapon = slot == -1 ? kNone : objects::Load32(object + uint32_t(slot + 152) * 4);
        // All players are equally scary
        if (objects::Load32(object + 380) != kNone && ai != 0)
            scariness = objects::LoadFloat(ai + 376);
    }
    // The weapon in the left hand
    int32_t slot2 = objects::LoadS8(object + 603);
    uint32_t weapon2 = slot2 == -1 ? kNone : objects::Load32(object + uint32_t(slot2 + 152) * 4);
    uint32_t parent = objects::Load32(object + 16);
    // In a vehicle (type 1): the seat adds something, since some have a gun
    if (parent != kNone)
    {
        uint32_t vehicle = objects::ObjectData(ctx, parent);
        int32_t seat = objects::LoadS16(object + 582);
        if (objects::Load8(vehicle + 154) == 1 && seat != -1)
        {
            uint32_t definition = objects::RawTagAddress(objects::Load32(vehicle));
            uint32_t entry = objects::Load32(definition + 676) + uint32_t(seat) * 228;
            scariness = sum(objects::LoadFloat(entry + 60), scariness);
        }
    }
    // Each weapon adds something
    if (weapon != kNone)
        scariness = sum(objects::LoadFloat(objects::RawTagAddress(objects::ObjectDefinition(ctx, weapon)) + 900), scariness);
    if (weapon2 != kNone)
        scariness = sum(objects::LoadFloat(objects::RawTagAddress(objects::ObjectDefinition(ctx, weapon2)) + 900), scariness);
    if (actor != 0)
    {
        if (ai == 0)
            return float(scariness);
        // It is raging
        if (objects::Load8(actor + 834) != 0)
            scariness = sum(objects::LoadFloat(ai + 380), scariness);
        // Or it is doing behavior 18
        if (int16_t(uint16_t(h3::native::Call(ctx, base, sub_820AE5E0, actorIndex, behaviors::kKamikazeBehavior))) != -1)
            scariness = sum(objects::LoadFloat(ai + 384), scariness);
    }
    if (ai == 0 || objects::Load32(object + 380) == kNone)
        return float(scariness);
    // A player with a piece of equipment at work, perhaps
    uint32_t target = objects::Load32(object + 640);
    if (target == kNone)
        return float(scariness);
    h3::native::Call(ctx, base, sub_820EBA28, target);
    double value = ctx.f1.f64;
    uint32_t definition = objects::RawTagAddress(objects::ObjectDefinition(ctx, target));
    // Its time is over
    if (!(value > zero))  // "Not a number" (NaN) has to go the same way here as on the console
        return float(scariness);
    // How long has it been at work, in seconds? Long enough?
    double scaled = double(float(double(objects::LoadFloat(kRealOne)) - value));
    scaled = double(float(scaled * double(objects::LoadFloat(definition + 428))));
    if (!(scaled > double(objects::LoadFloat(definition + 448))))  // "Not a number" (NaN) has to go the same way here as on the console
        return float(scariness);
    if (objects::Load32(definition + 536) == 0)
        return float(scariness);
    return float(sum(objects::LoadFloat(ai + 388), scariness));
})

// Whether a flood creature that shoots wants to pull itself together, so that shots hurt it less ("turtle").
//   In:  r3 actor {+816 bit 19 it has to, +1012 how much it is under fire, +1172 ticks to wait, +1196 its target}
//   Out: r3 = 3 (yes) or 0
// (name from the game's own list of behaviors: "ranged_turtle")
H3_REPLACE_INT(825733E0, behavior_ranged_turtle_wants, {
    constexpr uint32_t kRealPoint2 = 0x8203385C;  // 0.2
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealOne = 0x820221FC;     // kRealHalf - 3012
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t morph = h3::native::Call(ctx, base, sub_82518ED8, objects::Load32(actor + kActorCharacter));
    // From how much fire on, and how far away the enemy has to be; the character can say something else
    float threshold = objects::LoadFloat(kRealPoint2);
    float coverThreshold = objects::LoadFloat(kRealOne);
    float zero = objects::LoadFloat(kRealZero);
    if (morph != 0)
    {
        // Only numbers above 0 count: 0 means "not said"
        float value = objects::LoadFloat(morph + 204);
        if (value > zero)
            threshold = value;
        value = objects::LoadFloat(morph + 220);
        if (value > zero)
            coverThreshold = value;
    }
    uint32_t state = 0;
    // Not so soon after the last time
    if (objects::LoadS16(actor + 1172) <= 0)
    {
        if (((objects::Load32(actor + 816) >> 19) & 1) != 0 || objects::LoadFloat(actor + 1012) > threshold)
            state = 3;
    }
    if (state == 0)
        return 0u;
    // The enemy is too near: it couldn't defend itself then
    uint32_t cover = objects::Load32(actor + kActorCover);
    if (cover == kNone)
        return state;
    uint32_t reference = objects::DataArrayElement(ctx, kTlsPropReferences, cover, kPropReferenceBytes);
    float limit = float(double(coverThreshold) + double(objects::LoadFloat(kRealHalf)));
    return objects::LoadFloat(reference + 52) < limit ? 0u : state;
})

PPC_EXTERN_FUNC(sub_820C82C0);  // actor_slot_iterator_next: actor's tracked-prop iterator: next (writes its iterator only); entry or 0

// Whether an actor that has lost sight of its enemy should wait and shoot at the place, before it searches there
// (behavior 46, presearch).
//   In:  r3 actor {+832, +834 it does something else, +1196 its target}
//   Out: r3 = 3 (yes) or 0
// (name unconfirmed)
H3_REPLACE_INT(820CB250, actor_cover_prop_search_state, {
    constexpr uint32_t kTls360 = 360;
    constexpr uint32_t kTls180 = 180;
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    // Two reasons why there is nothing to look for
    if (objects::Load8(actor + 834) != 0 || objects::Load8(actor + 832) != 0)
        return 0u;
    // Whom does it fight? Without a target there is nobody to wait for
    uint32_t cover = objects::Load32(actor + kActorCover);
    if (cover == kNone)
        return 0u;
    uint32_t reference = objects::DataArrayElement(ctx, kTlsPropReferences, cover, kPropReferenceBytes);
    uint32_t index = objects::Load32(reference + 20);
    if (index == kNone)
        return 0u;
    // What is known about where the enemy went (TLS 360). << 8 multiplies by 256, the size of an entry
    uint32_t entry = objects::Load32(objects::TlsSlot(ctx, kTls360) + 68) + ((index & 0xFFFF) << 8);
    if (entry == 0 || entry + 116 == 0)
        return 0u;
    uint32_t state = entry + 116;
    if (objects::Load16(state) & 8)
        return 0u;
    // Its character has to know how
    if (h3::native::Call(ctx, base, sub_820CB3C0, actorIndex) == 0)
        return 0u;
    if (objects::Load16(state + 2) == 6)
        return 3u;
    // Or has it joined others who already do that, for the same enemy? Go through the orders that it shares with others,
    // for behavior 46
    uint32_t target = objects::Load32(reference + 16);
    h3::native::GuestFrame frame(ctx, base, 16);
    uint32_t iterator = frame.Address(0);
    h3::GuestRef<uint32_t>(iterator) = actorIndex;
    h3::GuestRef<uint16_t>(iterator + 4) = uint16_t(0xFFFF);
    h3::GuestRef<uint16_t>(iterator + 6) = uint16_t(behaviors::kPresearch);
    h3::GuestRef<uint8_t>(iterator + 8) = uint8_t(0);
    // Go from one to the next, until one is about the same target
    for (int step = 0; step < 65536; step++)
    {
        uint32_t found = h3::native::Call(ctx, base, sub_820C82C0, iterator);
        if (found == 0)
            return 0u;
        uint32_t element = objects::DataArrayElement(ctx, kTls180, objects::Load32(found + 8), 204);
        uint32_t prop = objects::Load32(element + 152);
        if (prop == kNone)
            continue;
        // The same enemy
        if (objects::Load32(objects::DataArrayElement(ctx, kTlsPropReferences, prop, kPropReferenceBytes) + 16) == target)
            return 3u;
    }
    return std::nullopt;
})

PPC_EXTERN_FUNC(sub_820A1AD0);  // object_is_upended
PPC_EXTERN_FUNC(sub_8209A080);  // object_get_origin (r3 object, r4 point out)

// Whether an actor can use an object, a vehicle say: it doesn't lie upside down, is near, and almost stands still.
//   In:  r3 actor; r4 object; r6 0 to leave out the last two; f1 how near
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820B5870, actor_object_reachable, {
    constexpr uint32_t kRealMaximumSpeedSquared = 0x82033BC0;  // 0.25
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t object = ctx.r4.u32;
    double radius = ctx.f1.f64;
    uint32_t check = ctx.r6.u32;
    if ((h3::native::Call(ctx, base, sub_820A1AD0, object) & 0xFF) != 0)
        return 0u;
    // That was all that is wanted
    if ((check & 0xFF) == 0)
        return 1u;
    h3::native::GuestFrame frame(ctx, base, 16);
    uint32_t point = frame.Address(0);
    h3::native::Call(ctx, base, sub_8209A080, object, point);
    auto real = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    // By Pythagoras. Compare the squares: that saves a square root
    double dx = double(float(real(point) - real(actor + 856)));
    double dz = double(float(real(point + 8) - real(actor + 864)));
    double dy = double(float(real(point + 4) - real(actor + 860)));
    double limit = double(float(radius * radius));
    double d = double(float(dx * dx));
    d = double(float(dz * dz + d));
    d = double(float(dy * dy + d));
    if (d > limit)
        return 0u;
    // It is near enough. Now look at the object itself
    uint32_t data = objects::ObjectData(ctx, object);
    // The same for its speed
    double v = double(float(real(data + 124) * real(data + 124)));
    v = double(float(real(data + 120) * real(data + 120) + v));
    v = double(float(real(data + 128) * real(data + 128) + v));
    return v > real(kRealMaximumSpeedSquared) ? 0u : 1u;
})

PPC_EXTERN_FUNC(sub_820FBA48);  // cluster_has_weather: cluster reference flag test
PPC_EXTERN_FUNC(sub_820FB3F8);  // game_audibility_lookup_new: sound propagation lookup: fills r3 (132 bytes), stores r4 in its parameter area
PPC_EXTERN_FUNC(sub_820FB4D0);  // game_audibility_rooms_door_bit: (lookup, cluster ref, cluster ref) -> bool; pure but for its parameter area
PPC_EXTERN_FUNC(sub_820FB5B0);  // game_audibility_get_room_distance: (lookup, cluster ref, cluster ref) -> real distance; the same

// Whether an actor hears a sound: by how loud it is, how far away, and whether there are walls between.
//   In:  r3 actor; r4 the actor's ears {+0 where, +24 where it looks, +36 in which area}; r5 where the sound is; r6
//        in which area; r7 how loud, 0 to 4; r9 kind of sound
//   Out: r3 = 0 (no), 2 (yes) or 3 (yes, and it is loud)
// (name unconfirmed)
H3_REPLACE_INT(820B17B8, actor_can_hear_sound, {
    constexpr uint32_t kRealBehind = 0x82022510;  // 0.8
    constexpr uint32_t kRealSeventy = 0x820226CC;  // 0.7
    constexpr uint32_t kRealForty = 0x82022DB8;  // 0.4
    constexpr uint32_t kRealFortyFive = 0x820271B8;  // 0.45
    constexpr uint32_t kRealTwenty = 0x8203385C;  // 0.2
    constexpr uint32_t kRealQuarter = 0x82033BC0;  // 0.25
    constexpr uint32_t kRealFourThirds = 0x82025888;  // 1.333333
    constexpr uint32_t kPropagationTag = 0x8274B794;  // number of the level's file in the tag table
    constexpr uint32_t kPropagationIndex = 0x8274B79C;  // which set of the level's parts is loaded
    constexpr uint32_t kActorMode768 = 768;  // s16 (meaning unknown)
    auto f = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    auto mul = [](double a, double b) { return double(float(a * b)); };

    uint32_t actorIndex = ctx.r3.u32, listener = ctx.r4.u32, sound = ctx.r5.u32, soundCluster = ctx.r6.u32;
    int32_t volume = int16_t(uint16_t(ctx.r7.u32));
    int32_t r9 = int16_t(uint16_t(ctx.r9.u32));
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    // How well does this character hear? One that can't, or a sound without volume: no
    uint32_t properties = h3::native::Call(ctx, base, sub_820AFE20, actorIndex);
    if (properties == 0 || volume == 0)
        return 0u;
    uint32_t listenerCluster = listener + 36;
    // One of them is outside of the level
    if (objects::Load8(listenerCluster) == 255 || objects::Load8(soundCluster) == 255)
        return 0u;
    // From the ears to the sound
    double dy = double(float(f(sound + 4) - f(listener + 4)));
    double dz = double(float(f(sound + 8) - f(listener + 8)));
    double dx = double(float(f(sound + 0) - f(listener + 0)));
    // How much do the two directions agree? Below 0 it is behind
    double t = mul(f(listener + 28), dy);
    double zz = mul(dz, dz);
    double dot = double(float(f(listener + 32) * dz + t));
    double xx = double(float(dx * dx + zz));
    dot = double(float(f(listener + 24) * dx + dot));
    // By Pythagoras, without the root
    double distanceSquared = double(float(dy * dy + xx));
    // Begin with the distance its character says, and make it smaller for each reason
    double range = f(properties + 24);
    // Behind: 0.8
    if (dot < f(kRealZero))
        range = mul(range, f(kRealBehind));
    int32_t mode = objects::LoadS16(actor + kActorMode768);
    // It isn't paying attention
    if (mode == 3)
        range = mul(range, f(kRealSeventy));
    else if (mode == 1)
        range = mul(range, f(kRealForty));
    // By how loud it is
    if (volume == 4)
        range = mul(range, f(kRealTwenty));
    else if (volume == 1)
        range = mul(range, f(kRealFortyFive));
    else if (volume == 3)
        range = mul(range, f(kRealSeventy));
    // In a storm one hears only a quarter as far
    if (h3::native::Call(ctx, base, sub_820FBA48, listenerCluster) & 0xFF ||
        h3::native::Call(ctx, base, sub_820FBA48, soundCluster) & 0xFF)
        range = mul(range, f(kRealQuarter));
    if (r9 != 0 && r9 != 1)
        range = mul(range, f(kRealSeventy));
    // Compare the squares: too far even without walls
    if (!(distanceSquared < mul(range, range)))
        return 0u;
    uint32_t a = objects::Load16(listenerCluster), b = objects::Load16(soundCluster);
    double propagation;
    {
        h3::native::GuestFrame frame(ctx, base, 144);
        // How far is it along the rooms and corridors? A table that was made with the level knows
        uint32_t lookup = frame.Address(0);
        h3::native::Call(ctx, base, sub_820FB3F8, lookup, objects::Load32(kPropagationTag), objects::Load32(kPropagationIndex));
        // A closed door is between
        if (h3::native::Call(ctx, base, sub_820FB4D0, lookup, a, b) & 0xFF)
            return 0u;
        h3::native::Call(ctx, base, sub_820FB5B0, lookup, a, b);
        propagation = ctx.f1.f64;
    }
    // Sound that goes around corners counts 4/3 of that way
    double distance = double(float(std::sqrt(distanceSquared)));
    double heard = mul(propagation, f(kRealFourThirds));
    if (!(heard > distance))
        heard = double(float(std::sqrt(distanceSquared)));
    if (!(heard < range))
        return 0u;
    return volume >= 3 ? 3u : 2u;
})

// Says how an actor may walk: which ground it can use, how high it can jump and climb. Finding a way starts with
// this.
//   In:  r3 actor; r4 where to put it (28 bytes)
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_STORES(820C7AA0, actor_get_pathfinding_settings, {
    uint32_t actorIndex = ctx.r3.u32, out = ctx.r4.u32;
    uint32_t actor = objects::Load32(objects::TlsSlot(ctx, tls::kActors) + objects::kDataArrayElements) +
        (actorIndex & 0xFFFF) * kActorBytes;
    // The first word of a list in a definition, moved up by one bit
    auto firstWordTimesTwo = [](uint32_t tag) { return objects::Load32(objects::Load32(tag + 72)) << 1; };
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 28);
    uint32_t mask;
    // Its character's style says what it may do; without one, everything (2047 is 11 bits, all set)
    uint32_t movementDatum = objects::Load32(objects::RawTagAddress(objects::Load32(actor + kActorCharacter)) + 64);
    uint32_t movementTag = movementDatum == kNone ? 0 : objects::RawTagAddress(movementDatum);
    if (movementTag == 0)
        mask = 2047;
    else if (int32_t(objects::Load32(movementTag + 68)) <= 0)
        mask = 0;
    else
        mask = firstWordTimesTwo(movementTag);
    stores.Store32(out, mask);
    // A script that commands it can forbid more
    uint32_t script = objects::Load32(actor + kActorCommandScript);
    if (script != kNone)
    {
        uint32_t entry = objects::Load32(objects::TlsSlot(ctx, tls::kCommandScripts) + objects::kDataArrayElements) +
            (script & 0xFFFF) * kCommandScriptBytes;
        if (objects::Load8(entry + kCommandScriptHasStyle) != 0)
        {
            uint32_t style = objects::RawTagAddress(objects::Load32(entry + kCommandScriptStyle));
            if (int32_t(objects::Load32(style + 68)) > 0)
            {
                mask &= firstWordTimesTwo(style);
                stores.Store32(out, mask);
            }
        }
    }
    // These three are always allowed (bits 0, 8 and 9)
    stores.Store32(out, mask | 769);
    uint32_t movement = h3::native::Call(ctx, base, sub_820AE150, objects::Load32(actor + kActorCharacter));
    // Begin with nothing
    stores.Store8(out + 12, 0);
    stores.Store32(out + 8, 0);
    stores.Store32(out + 4, 0);
    for (uint32_t offset : { 14u, 16u, 18u, 20u })
        stores.Store16(out + offset, 0);
    uint32_t vehicle = objects::Load32(actor + 904);
    // It drives a vehicle: that can't climb, and needs its own width
    if (objects::Load8(actor + 899) != 0 && objects::Load32(actor + kActorUnit) != vehicle)
    {
        uint32_t properties = h3::native::Call(ctx, base, sub_820B6668, actorIndex, objects::ObjectDefinition(ctx, vehicle));
        if (properties != 0)
            stores.Store16(out + 14, objects::Load16(properties + 200));
        stores.Store32(out + 8, 1);
    }
    // On foot: by its character
    else if (movement != 0)
    {
        if (objects::Load32(movement) & 0x20)
            stores.Store8(out + 12, 1);
        else
        {
            // It can do all up to this height. (1 << count) - 1 sets so many bits. 7 is "any height"
            int32_t count = objects::LoadS16(movement + 26);
            if (count > 0)
            {
                stores.Store32(out + 8, objects::ShiftBit(uint32_t(count > 6 ? 6 : count)) - 1);
                if (count >= 7)
                    stores.Store8(out + 12, 1);
            }
        }
        // And the rest, just as the character says it
        stores.Store32(out + 4, objects::Load32(movement + 28));
        stores.Store16(out + 14, objects::Load16(movement + 20));
        stores.Store16(out + 16, objects::Load16(movement + 22));
        stores.Store16(out + 18, objects::Load16(movement + 16));
        stores.Store16(out + 20, objects::Load16(movement + 18));
    }
    stores.Store32(out + 24, actor + 1028);
    return 1u;
})

PPC_EXTERN_FUNC(sub_820C51D0);  // ai_point_get_world_position (r3 point, r4 out)

namespace
{
    // Works out where a point for the AI is in the level. It can be stored relative to something that moves (a
    // lift, a Scarab)
    struct WorldPosition
    {
        double x, y, z;
    };
    WorldPosition AiPointWorldPosition(PPCContext& ctx, uint8_t* base, uint32_t point)
    {
        h3::native::GuestFrame frame(ctx, base, 16);
        // A point can belong to something that moves (a ship); this gives where it is now
        h3::native::Call(ctx, base, sub_820C51D0, point, frame.Address(0));
        return { double(objects::LoadFloat(frame.Address(0))), double(objects::LoadFloat(frame.Address(4))),
            double(objects::LoadFloat(frame.Address(8))) };
    }
}

// Gives how far two points of the AI are apart, as a square: that is enough for comparing, and saves a square root.
//   In:  r3 and r4 points {position, +12 what they move along with, or NONE}
//   Out: f1
// (name unconfirmed)
H3_REPLACE_FLOAT(820CD828, ai_point_distance_squared, {
    using objects::Single;
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    double f0, f12, f13;
    // Both move along with the same thing: compare them directly
    if (objects::Load16(a + 12) == objects::Load16(b + 12))
    {
        auto real = [](uint32_t address) { return double(objects::LoadFloat(address)); };
        f0 = Single(real(b) - real(a));
        f13 = Single(real(b + 8) - real(a + 8));
        f12 = Single(real(b + 4) - real(a + 4));
    }
    else
    {
        // Else both have to be turned into places in the world first
        WorldPosition pa = AiPointWorldPosition(ctx, base, a);
        WorldPosition pb = AiPointWorldPosition(ctx, base, b);
        f0 = Single(pb.z - pa.z);
        f13 = Single(pb.x - pa.x);
        f12 = Single(pb.y - pa.y);
    }
    // By Pythagoras: the sum of the three squares
    f13 = Single(f13 * f13);
    f0 = Single(f0 * f0 + f13);
    return float(Single(f12 * f12 + f0));
})

// The same for a point of the AI and a plain position.
//   In:  r3 point {position, +12 what it moves along with, or NONE}; r4 position
//   Out: f1 = the distance as a square
// (name unconfirmed)
H3_REPLACE_FLOAT(820B7FD8, ai_point_distance_squared_to_position, {
    using objects::Single;
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    auto real = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    double f0, f11;
    // It doesn't move
    if (objects::Load16(a + 12) == 0xFFFF)
    {
        double dx = Single(real(b) - real(a));
        double dz = Single(real(b + 8) - real(a + 8));
        f11 = real(a + 4);
        f0 = Single(dx * dx + Single(dz * dz));
    }
    else
    {
        // It moves with something: where is that point in the world now?
        WorldPosition pa = AiPointWorldPosition(ctx, base, a);
        double dx = Single(real(b) - pa.x);
        double dz = Single(real(b + 8) - pa.z);
        f11 = pa.y;
        f0 = Single(dz * dz + Single(dx * dx));
    }
    // The sums are done in the original's order: another order could change the last digit
    double dy = Single(real(b + 4) - f11);
    return float(Single(dy * dy + f0));
})

// Gives how long the rest of an actor's way is, up to one of its points.
//   In:  r3 actor {+856 where it is, +1836 whether it has a path}; r4 which point, or -1 for the last
//   Out: f1 = length, 0 without a path
// (name unconfirmed)
H3_REPLACE_FLOAT(82518400, actor_path_get_length, {
    using objects::Single;
    uint32_t actor = objects::Load32(objects::TlsSlot(ctx, tls::kActors) + objects::kDataArrayElements) +
        (ctx.r3.u32 & 0xFFFF) * kActorBytes;
    double length = double(objects::LoadFloat(kRealZero));
    // It has no way, or that isn't ready: 0
    if (objects::Load8(actor + 1836) == 0 || objects::Load16(actor + 1828) != 1)
        return float(length);
    uint32_t path = actor + 1836;
    // Up to which point? -1 is "to the end"
    int32_t last = int16_t(uint16_t(ctx.r4.u32));
    if (last == -1)
        last = objects::LoadS8(path + 62);
    // Begin where the actor is
    WorldPosition previous = { double(objects::LoadFloat(actor + 856)), double(objects::LoadFloat(actor + 860)),
        double(objects::LoadFloat(actor + 864)) };
    for (int32_t i = objects::LoadS8(path + 63); i < last; i = int16_t(uint16_t(i + 1)))
    {
        WorldPosition point = AiPointWorldPosition(ctx, base, path + uint32_t(i) * 28 + 76);
        // Add the distance from point to point, by Pythagoras
        double dx = Single(previous.x - point.x);
        double dz = Single(previous.z - point.z);
        double dy = Single(previous.y - point.y);
        previous = point;
        double sum = Single(dx * dx + Single(dz * dz));
        sum = Single(dy * dy + sum);
        length = Single(Single(std::sqrt(sum)) + length);
    }
    return float(length);
})

PPC_EXTERN_FUNC(sub_82081428);  // cosine

// Gives how wide an actor's field of view is, as cosines: so one can compare directions without knowing the angles.
//   In:  r3 actor; r4 to r7 where to put the four numbers
//   Out: r3 = 1, or 0 when its character has no such values
// (name unconfirmed)
H3_REPLACE_STORES(820BCF00, actor_get_vision_cosines, {
    using objects::Single;
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t outs[4] = { ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32 };
    uint32_t actor = objects::Load32(objects::TlsSlot(ctx, tls::kActors) + objects::kDataArrayElements) +
        (actorIndex & 0xFFFF) * kActorBytes;
    uint32_t datum = objects::Load32(actor + kActorCharacter);
    uint32_t properties = 0;
    // Look in the character, then in its parent, and so on
    for (int chain = 0; datum != kNone; chain++)
    {
        if (chain == kMaxChain)
            return std::nullopt;  // a parent loop (stale state): the original hangs too
        uint32_t tag = objects::RawTagAddress(datum);
        // Does this character say it itself?
        if (int32_t(objects::Load32(tag + 156)) > 0)
        {
            properties = objects::Load32(tag + 160);
            if (properties == 0)
                return 0u;
            break;
        }
        // No: look at the character that this one is built on
        datum = objects::Load32(tag + 16);
    }
    if (properties == 0)
        return 0u;
    // Only for the tests: say which memory may change
    if (run == h3::native::Run::Check)
        for (uint32_t out : outs)
            if (out >= 0x10000)
                stores.Watch(out, 4);
    // Another function of the game; it leaves the answer in f1
    auto cosine = [&](double angle) {
        ctx.f1.f64 = angle;
        h3::native::Call(ctx, base, sub_82081428);
        return objects::SingleBits(ctx.f1.f64);
    };
    auto real = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    stores.Store32(outs[1], objects::FloatRegisterBits(objects::Load32(properties + 16)));
    // It drives: by the vehicle
    if (objects::Load8(actor + 899) != 0)
    {
        uint32_t vehicle = h3::native::Call(ctx, base, sub_820B6668, actorIndex,
            objects::ObjectDefinition(ctx, objects::Load32(actor + 904)));
        if (vehicle != 0)
            stores.Store32(outs[1], cosine(real(vehicle + 136)));
    }
    // It sits in a seat: as far as it can turn there
    else if (objects::Load8(actor + 900) != 0)
    {
        uint32_t unitData = objects::ObjectData(ctx, objects::Load32(actor + kActorUnit));
        int32_t seat = objects::LoadS16(unitData + kUnitParentSeat);
        if (seat != -1)
        {
            uint32_t parentTag = objects::RawTagAddress(objects::ObjectDefinition(ctx, objects::Load32(unitData + kObjectParent)));
            uint32_t entry = objects::Load32(parentTag + 676) + uint32_t(seat) * 228;
            double low = -real(entry + 180), high = real(entry + 184);
            stores.Store32(outs[1], cosine(low > high ? low : high));
        }
    }
    stores.Store32(outs[0], objects::FloatRegisterBits(objects::Load32(properties + 24)));
    // When it fights, it sees more than otherwise
    bool mode4 = objects::Load16(actor + 768) == 4;
    uint32_t first = mode4 ? 40 : 32;
    double second = real(properties + first + 4);
    stores.Store32(outs[2], cosine(real(properties + first)));
    stores.Store32(outs[3], cosine(second));
    return 1u;
})

// Gives how long an actor waits because of an object: longer for a player than for a thing.
//   In:  r3 actor {+770 how alert it is}; r4 object
//   Out: r3 = ticks
// (name unconfirmed)
H3_REPLACE_INT(820D1370, actor_object_delay_ticks, {
    constexpr uint32_t kHalf = 0x82022DC0, kOne = 0x820221FC, kTwo = 0x820242D8, kFour = 0x8202A1A4;
    constexpr uint32_t kThree = 0x820242D4, kOneAndHalf = 0x82026484;
    constexpr uint32_t kTlsActors = 92, kActorBytes = 2700, kTlsGameTime = 188;
    uint32_t actor = objects::Load32(objects::TlsSlot(ctx, kTlsActors) + 68) + (ctx.r3.u32 & 0xFFFF) * kActorBytes;
    uint32_t header = objects::Load32(objects::TlsSlot(ctx, objects::kTlsObjects) + 68) + (ctx.r4.u32 & 0xFFFF) * 16;
    // The object's type as a bit
    uint32_t shift = objects::Load8(header + 3) & 63u;  // slw: 32-63 give 0
    uint32_t bit = shift < 32 ? 1u << shift : 0u;
    uint32_t seconds = kOne;
    // A unit: 2 seconds when an actor controls it, 4 for a player, else 1
    if (bit & 4099)
    {
        uint32_t data = objects::Load32(header + 12);
        if (objects::Load32(data + 364) != objects::kNone)
            seconds = kTwo;
        else if (objects::Load32(data + 380) != objects::kNone)
            seconds = kFour;
    }
    // A projectile (type 5): 3 seconds; a machine such as a door (type 10): 1.5
    else if (bit & 0x20)
        seconds = kThree;
    else if (bit & 0x400)
        seconds = kOneAndHalf;
    double value = double(objects::LoadFloat(seconds));
    double half = double(objects::LoadFloat(kHalf));
    // It is alert: half of that
    if (objects::LoadS16(actor + 770) >= 3)
        value = objects::Single(value * half);
    // Seconds times ticks per second, plus a half to round to the nearest
    double ticks = objects::Single(double(objects::LoadS16(objects::TlsSlot(ctx, kTlsGameTime) + 4)));
    return uint32_t(objects::TruncateToInt32(objects::Single(ticks * value + half)));
})

#endif
