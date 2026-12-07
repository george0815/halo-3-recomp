// AI queries: actors, props and characters, combining the AI game state
// (guest memory) with definitions (host tag cache), decompiled
// (docs/ROADMAP.md 6.3 milestone A; replace.h for the mechanism).

#ifdef H3_HAVE_TAG_LAYOUTS

#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "tags/tag_cache.h"

#include <cmath>

namespace
{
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
    constexpr uint32_t kAiTypeName143 = 143;       // string id (name unknown)

    // The obje part of the definition in this slot, or nullptr.
    const host::object_struct_definition* ObjectPart(uint32_t definition)
    {
        return h3::native::tags::TagPartBySlot<host::object_struct_definition>(definition & 0xFFFF, kObjectGroup);
    }

    constexpr int kMaxChain = 256;  // longer object/character chains are loops
}

// actor_get_cover_destroyable_state(r3 actor) -> 3 if the actor has cover
// (+1196 not NONE) whose object (+1208) has AI properties with flag bit 0
// (destroyable cover, probably) and a real at +248 above 0 (its vitality,
// probably); else 0. (3 is presumably an enum value; name a guess.)
H3_REPLACE_INT(82542338, actor_get_cover_destroyable_state, {
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    if (objects::Load32(actor + kActorCover) == kNone)
        return 0u;
    uint32_t object = objects::Load32(actor + kActorCoverObject);
    if (object == kNone)
        return 0u;
    uint32_t data = objects::ObjectData(ctx, object);
    const host::object_struct_definition* part = ObjectPart(objects::Load32(data));
    if (!part)
        return std::nullopt;
    const auto& properties = part->ai_properties;
    if (properties.storedCount <= 0)
        return 0u;
    if (properties.count <= 0)
        return std::nullopt;
    if ((properties[0].ai_flags & 1) == 0)
        return 0u;
    return objects::LoadFloat(data + 248) > objects::LoadFloat(kRealZero) ? 3u : 0u;
})

// actor_unit_has_equipment_with_ai_type(r3 actor) -> bool: one of the
// actor's unit's children is equipment whose first AI properties element
// has AI Type Name string id 143.
H3_REPLACE_INT(820C21D8, actor_unit_has_equipment_with_ai_type, {
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t unit = objects::ObjectData(ctx, objects::Load32(actor + kActorUnit));
    uint32_t child = objects::Load32(unit + kObjectFirstChild);
    for (int i = 0; i < 65536 && child != kNone; i++)
    {
        uint32_t data = objects::ObjectData(ctx, child);
        if (objects::Load8(data + kObjectType) == 3)  // equipment (lbz, unsigned)
        {
            const host::object_struct_definition* part = ObjectPart(objects::Load32(data));
            if (!part)
                return std::nullopt;
            const auto& properties = part->ai_properties;
            if (properties.storedCount > 0)
            {
                if (properties.count <= 0)
                    return std::nullopt;
                if (properties[0].ai_type_name == kAiTypeName143)
                    return 1u;
            }
        }
        child = objects::Load32(data + kObjectNextSibling);
    }
    return child == kNone ? std::optional<uint32_t>(0u) : std::nullopt;
})

namespace
{
    // The datum of the style tag actor_get_style returns: its command
    // script's style if it sets one whose tag table entry isn't empty, else
    // its squad's; NONE when actor_get_style returns 0.
    uint32_t ActorStyleDatum(const PPCContext& ctx, uint32_t actorIndex)
    {
        uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
        uint32_t script = objects::Load32(actor + kActorCommandScript);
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
        uint32_t squad = objects::Load32(actor + kActorSquad);
        if (squad == kNone)
            return kNone;
        uint32_t style = objects::Load32(objects::DataArrayElement(ctx, tls::kSquads, squad, kSquadBytes) + kSquadStyle);
        if (style == kNone || objects::RawTagAddress(style) == 0)
            return kNone;
        return style;
    }
}

// actor_get_style(r3 actor) -> guest address of the actor's style tag
// ('styl'): its command script's style if it sets one, else its squad's;
// 0 if neither. Guest memory only (the tag table by slot, as the original).
H3_REPLACE_INT(820B4710, actor_get_style, {
    uint32_t style = ActorStyleDatum(ctx, ctx.r3.u32);
    return style == kNone ? 0u : objects::RawTagAddress(style);
})

// actor_can_guardian_surge(r3 actor) -> bool: true unless the actor's
// character (or the first parent character with guardian properties)
// has Guardian Properties and the actor surged (+760) no longer than
// Surge Delay Time ago. True with no guardian properties or no surge yet.
H3_REPLACE_INT(82571390, actor_can_guardian_surge, {
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t character = objects::Load32(actor + kActorCharacter);
    const host::character_guardian_block* guardian = nullptr;
    uint32_t guardianAddress = 0;
    for (int depth = 0; depth < kMaxChain && character != kNone; depth++)
    {
        const host::character_tag* tag = h3::native::tags::TagBySlotOf<host::character_tag>(character & 0xFFFF);
        if (!tag)
            return std::nullopt;
        const auto& properties = tag->character.guardian_properties;
        if (properties.storedCount > 0)
        {
            if (properties.count <= 0)
                return std::nullopt;
            guardian = &properties[0];
            guardianAddress = properties.address;
            break;
        }
        character = tag->character.parent_character.datum;
    }
    if (!guardian && character != kNone)
        return std::nullopt;  // a loop
    if (guardianAddress == 0)
        return 1u;
    int32_t lastSurge = int32_t(objects::Load32(actor + kActorLastGuardianSurge));
    if (lastSurge == -1)
        return 1u;
    uint32_t gameTime = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    int32_t ticks = int32_t(objects::Load32(gameTime + h3::native::game::game_time::kElapsedTicks) - uint32_t(lastSurge));
    float seconds = float(double(int64_t(ticks))) * objects::LoadFloat(gameTime + h3::native::game::game_time::kSecondsPerTick);
    return seconds > guardian->surge_delay_time ? 1u : 0u;
})

// character_get_grenade_properties(r3 character datum, r4 s16 grenade
// type) -> guest address of the first Grenades Properties element for
// that grenade type, looking through parent characters; 0 if none.
H3_REPLACE_INT(820BF010, character_get_grenade_properties, {
    constexpr uint32_t kGrenadeBytes = 0x3C;
    uint32_t character = ctx.r3.u32;
    int16_t type = int16_t(uint16_t(ctx.r4.u32));
    for (int depth = 0; depth < kMaxChain && character != kNone; depth++)
    {
        const host::character_tag* tag = h3::native::tags::TagBySlotOf<host::character_tag>(character & 0xFFFF);
        if (!tag)
            return std::nullopt;
        const auto& grenades = tag->character.grenades_properties;
        if (grenades.storedCount > grenades.count)
            return std::nullopt;
        // The original counts with a 16-bit index: fine for any real block.
        for (int32_t i = 0; i < grenades.count; i++)
            if (grenades[i].grenade_type == type)
                return grenades.address + uint32_t(i) * kGrenadeBytes;
        character = tag->character.parent_character.datum;
    }
    return character == kNone ? std::optional<uint32_t>(0u) : std::nullopt;
})

// prop_get_object(r3 prop) -> the prop's object (+8) if it's a biped in a
// Boarding Seat of its parent unit, else the root of its parent chain
// (NONE for NONE). Name a guess.
H3_REPLACE_INT(820C00C0, prop_get_object, {
    uint32_t prop = objects::DataArrayElement(ctx, tls::kProps, ctx.r3.u32, kPropBytes);
    uint32_t object = objects::Load32(prop + kPropObject);
    uint32_t header = objects::ObjectHeader(ctx, object);
    uint32_t data = objects::Load32(header + objects::kObjectHeaderData);
    if (objects::Load8(data + kObjectType) == 0 && (objects::ShiftBit(objects::Load8(header + 3)) & 0x1003) != 0)
    {
        uint32_t parent = objects::Load32(data + kObjectParent);
        int32_t seat = objects::LoadS16(data + kUnitParentSeat);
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
    for (int depth = 0; depth < kMaxChain; depth++)
    {
        uint32_t parent = objects::Load32(objects::ObjectData(ctx, object) + kObjectParent);
        if (parent == kNone)
            return object;
        object = parent;
    }
    return std::nullopt;
})

// prop_reference_can_be_reanimated(r3 prop reference) -> bool: a prop
// reference in state 1 or 2 (+28) of kind 6 or 7 (+2) whose object is a
// biped with object flag +276 bit 2 (dead, probably), whose definition has
// a Reanimation Character, and whose +21 byte doesn't have both bits 0
// and 1. Name a guess (the flood reanimating bodies).
H3_REPLACE_INT(82570BE0, prop_reference_can_be_reanimated, {
    uint32_t reference = objects::DataArrayElement(ctx, kTlsPropReferences, ctx.r3.u32, kPropReferenceBytes);
    int32_t state = objects::LoadS8(reference + 28);
    if (state < 1 || state > 2)
        return 0u;
    int32_t kind = objects::LoadS8(reference + 2);
    if (kind != 7 && kind != 6)
        return 0u;
    uint32_t data = objects::ObjectData(ctx, objects::Load32(reference + 16));
    if (((objects::Load32(data + 276) >> 2) & 1) == 0)
        return 0u;
    if (objects::Load8(data + kObjectType) != 0)  // biped (lbz, unsigned)
        return 0u;
    const host::biped_tag* biped = h3::native::tags::TagBySlotOf<host::biped_tag>(objects::Load32(data) & 0xFFFF);
    if (!biped)
        return std::nullopt;
    if (biped->biped.reanimation_character.datum == kNone)
        return 0u;
    uint8_t flags = objects::Load8(data + 21);
    return ((flags & 1) && (flags & 2)) ? 0u : 1u;
})

// Actor property lookups: a character properties block (one element per
// mode or attitude) on the actor's character, or the first parent
// character that has elements.
PPC_EXTERN_FUNC(sub_820AE510);  // actor_get_weapon (guest memory only)

namespace
{
    // Guest address of element index of the first character up the actor's
    // character's parent chain whose block (member) has elements: that
    // block's first element when index is past its end (the index is
    // compared signed, as the originals do: a negative one gives an address
    // before the elements); 0 if no character in the chain has any.
    template <typename Element>
    std::optional<uint32_t> CharacterPropertiesElement(const PPCContext& ctx, uint32_t actorIndex,
        host::Block<Element> host::character_struct_definition::*member, uint32_t elementBytes, int32_t index)
    {
        uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
        uint32_t character = objects::Load32(actor + kActorCharacter);
        for (int depth = 0; depth < kMaxChain && character != kNone; depth++)
        {
            const host::character_tag* tag = h3::native::tags::TagBySlotOf<host::character_tag>(character & 0xFFFF);
            if (!tag)
                return std::nullopt;
            const host::Block<Element>& block = tag->character.*member;
            if (block.storedCount > 0)
            {
                if (index < block.storedCount)
                    return block.address + uint32_t(index * int32_t(elementBytes));
                return block.address;
            }
            character = tag->character.parent_character.datum;
        }
        return character == kNone ? std::optional<uint32_t>(0u) : std::nullopt;
    }

    // The attitude of the actor's style (actor_get_style; 0 without one),
    // the index of the attitude-dependent character properties.
    std::optional<int32_t> ActorStyleAttitude(const PPCContext& ctx, uint32_t actorIndex)
    {
        uint32_t style = ActorStyleDatum(ctx, actorIndex);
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

// actor_get_<kind>_properties(r3 actor) -> guest address of the character
// properties element for the actor's style attitude (the first element if
// the block has fewer), from its character or the first parent character
// with any; 0 if none has.
H3_REPLACE_INT(82518F20, actor_get_swarm_properties, {
    return ActorAttitudeProperties(ctx, &host::character_struct_definition::swarm_properties, 56);
})
H3_REPLACE_INT(820B4630, actor_get_charge_properties, {
    return ActorAttitudeProperties(ctx, &host::character_struct_definition::charge_properties, 124);
})
H3_REPLACE_INT(820C3490, actor_get_evasion_properties, {
    return ActorAttitudeProperties(ctx, &host::character_struct_definition::evasion_properties, 20);
})
H3_REPLACE_INT(820C3870, actor_get_cover_properties, {
    return ActorAttitudeProperties(ctx, &host::character_struct_definition::cover_properties, 84);
})
H3_REPLACE_INT(820C8F30, actor_get_retreat_properties, {
    return ActorAttitudeProperties(ctx, &host::character_struct_definition::retreat_properties, 88);
})
H3_REPLACE_INT(820D2588, actor_get_search_properties, {
    return ActorAttitudeProperties(ctx, &host::character_struct_definition::search_properties, 32);
})
H3_REPLACE_INT(820CB3C0, actor_get_presearch_properties, {
    return ActorAttitudeProperties(ctx, &host::character_struct_definition::pre_search_properties, 40);
})
H3_REPLACE_INT(825190E0, actor_get_combatform_properties, {
    return ActorAttitudeProperties(ctx, &host::character_struct_definition::combatform_properties, 8);
})
H3_REPLACE_INT(820BF098, actor_get_engage_properties, {
    return ActorAttitudeProperties(ctx, &host::character_struct_definition::engage_properties, 40);
})
H3_REPLACE_INT(820BBFF0, actor_get_idle_properties, {
    return ActorAttitudeProperties(ctx, &host::character_struct_definition::idle_properties, 12);
})

// actor_get_perception_properties(r3 actor) -> guest address of the
// Perception Properties element for the actor's perception mode
// (sub_820AFED8: 1 in a vehicle (+904 not NONE), else by the s16 at +770:
// up to 1 gives 3, 4 or more gives 2, 2-3 give 0), the first element if
// the block has fewer, from the character or the first parent character
// with any; 0 if none has.
H3_REPLACE_INT(820AFE20, actor_get_perception_properties, {
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    int32_t mode;
    if (objects::Load32(actor + 904) != kNone)
        mode = 1;
    else
    {
        int32_t state = objects::LoadS16(actor + 770);
        mode = state <= 1 ? 3 : (state >= 4 ? 2 : 0);  // bgelr with r3 = 2 for >= 4
    }
    return CharacterPropertiesElement(ctx, ctx.r3.u32, &host::character_struct_definition::perception_properties, 44, mode);
})

// actor_get_firing_pattern_properties(r3 actor) -> guest address of the
// Firing Pattern Properties element for the actor's weapon's definition,
// from its character or the first parent character that has one; 0 if
// none has or the actor has no weapon.
H3_REPLACE_INT(820C1CD0, actor_get_firing_pattern_properties, {
    constexpr uint32_t kFiringPatternBytes = 28;
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t weapon = h3::native::Call(ctx, base, sub_820AE510, actorIndex);
    if (weapon == kNone)
        return 0u;
    uint32_t weaponDefinition = objects::ObjectDefinition(ctx, weapon);
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    uint32_t character = objects::Load32(actor + kActorCharacter);
    for (int depth = 0; depth < kMaxChain && character != kNone; depth++)
    {
        const host::character_tag* tag = h3::native::tags::TagBySlotOf<host::character_tag>(character & 0xFFFF);
        if (!tag)
            return std::nullopt;
        const auto& patterns = tag->character.firing_pattern_properties;
        if (patterns.storedCount > patterns.count || patterns.storedCount > 0x7FFF)
            return std::nullopt;
        for (int32_t i = 0; i < patterns.count; i++)
            if (patterns[i].weapon.datum == weaponDefinition)
                return patterns.address + uint32_t(i) * kFiringPatternBytes;
        character = tag->character.parent_character.datum;
    }
    return character == kNone ? std::optional<uint32_t>(0u) : std::nullopt;
})

// actor_weapon_lacks_flag_24(r3 actor) -> bool: the actor has a weapon
// whose definition doesn't have weapon flag bit 24, and its unit (if any)
// doesn't have object flag +21 bit 1 (name unconfirmed).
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
    if (part->flags & (1u << 24))
        return 0u;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    uint32_t unit = objects::Load32(actor + kActorUnit);
    if (unit != kNone && (objects::Load8(objects::ObjectData(ctx, unit) + 21) & 2))
        return 0u;
    return 1u;
})

PPC_EXTERN_FUNC(sub_820ADCF0);  // character_get_general_properties
PPC_EXTERN_FUNC(sub_820AE150);  // character_get_movement_properties

namespace
{
    // The game globals' AI Globals element (guest address), or 0 when the
    // block is empty; nullopt without host globals.
    std::optional<uint32_t> AiGlobalsAddress()
    {
        const host::globals_tag* globals = h3::native::tags::GlobalGameGlobals();
        if (!globals)
            return std::nullopt;
        const auto& ai = globals->globals.ai_globals;
        return ai.storedCount > 0 ? ai.address : 0u;
    }
    constexpr uint32_t kAiGlobalsScaryTargetThreshold = 368;  // real
    constexpr uint32_t kAiGlobalsJumpDownHeights = 172;       // 6 reals: down .. tower
    constexpr uint32_t kGeneralPropertiesScariness = 20;      // real
    constexpr uint32_t kMovementPropertiesJumpHeight = 26;    // s16 enum
}

// actor_is_scary(r3 actor) -> bool: the actor's character has General
// Properties and their scariness (+20) is at least the AI Globals' Scary
// Target Threshold (false with no AI Globals) (name unconfirmed).
H3_REPLACE_INT(82564098, actor_is_scary, {
    std::optional<uint32_t> ai = AiGlobalsAddress();
    if (!ai)
        return std::nullopt;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t properties = h3::native::Call(ctx, base, sub_820ADCF0, objects::Load32(actor + kActorCharacter));
    if (properties == 0 || *ai == 0)
        return 0u;
    float scariness = objects::LoadFloat(properties + kGeneralPropertiesScariness);
    return scariness < objects::LoadFloat(*ai + kAiGlobalsScaryTargetThreshold) ? 0u : 1u;  // bge keeps 1: NaN is scary
})

// actor_get_jump_down_speed(r3 actor) -> real: for the character's
// Movement Properties jump height (+26; 7 gives the constant at
// 0x82024078, above 6 counts as 6) the AI Globals' Maximum Jump Down
// Height of that index - 1 (0 out of range or with no AI Globals) times
// two constants, square-rooted (name unconfirmed).
H3_REPLACE_FLOAT(825015F0, actor_get_jump_down_speed, {
    constexpr uint32_t kRealSeven = 0x82024078;    // lis -32254, +17112 -608
    constexpr uint32_t kRealScale1 = 0x820242D8;   // lis -32254, +17112
    constexpr uint32_t kRealScale2 = 0x82058750;   // lis -32250, -30896
    const host::globals_tag* globals = h3::native::tags::GlobalGameGlobals();
    if (!globals)
        return std::nullopt;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t properties = h3::native::Call(ctx, base, sub_820AE150, objects::Load32(actor + kActorCharacter));
    if (properties == 0)
        return std::nullopt;  // the original reads through null
    int32_t height = objects::LoadS16(properties + kMovementPropertiesJumpHeight);
    if (height == 7)
        return objects::LoadFloat(kRealSeven);
    if (height >= 6)
        height = 6;
    int32_t index = int16_t(uint16_t(uint32_t(height - 1)));
    float value = objects::LoadFloat(kRealZero);
    const auto& ai = globals->globals.ai_globals;
    if (index >= 0 && index < 6 && ai.storedCount > 0)
        value = objects::LoadFloat(ai.address + kAiGlobalsJumpDownHeights + uint32_t(index) * 4);
    value = float(double(value) * double(objects::LoadFloat(kRealScale1)));
    value = float(double(value) * double(objects::LoadFloat(kRealScale2)));
    return float(std::sqrt(double(value)));
})

// actor_get_current_grenade_properties(r3 actor) -> the character's
// grenade properties (character_get_grenade_properties) for the grenade
// type of the actor's unit (s8 +650); 0 without a unit or with type NONE
// (name unconfirmed).
H3_REPLACE_INT(820BEFB0, actor_get_current_grenade_properties, {
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t unit = objects::Load32(actor + kActorUnit);
    if (unit == kNone)
        return 0u;
    int32_t type = objects::LoadS8(objects::ObjectData(ctx, unit) + 650);
    if (type == -1)
        return 0u;
    return h3::native::Call(ctx, base, sub_820BF010, objects::Load32(actor + kActorCharacter), uint32_t(type));
})

// actor_get_general_properties_word_6(r3 actor) -> the u16 at +6 of the
// character's General Properties (character_get_general_properties), 0
// without any (name unconfirmed).
H3_REPLACE_INT(820CB8A8, actor_get_general_properties_word_6, {
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t properties = h3::native::Call(ctx, base, sub_820ADCF0, objects::Load32(actor + kActorCharacter));
    return properties == 0 ? 0u : uint32_t(objects::Load16(properties + 6));
})

// actor_object_get_hoist_type(r3 object, f1 height) -> 1 or 2 when the AI
// Globals' hoist bounds (+196, 3 pairs of reals) whose midpoint is
// nearest f1 are pair 1 or 2, else 0; for a biped, vehicle or giant with
// an actor only the pairs whose bit is set in the character's Movement
// Properties +28 >> 10 count (name unconfirmed).
H3_REPLACE_INT(82528F90, actor_object_get_hoist_type, {
    constexpr uint32_t kRealHalf = 0x82022DC0;     // lis -32254 (0x82020000) + 11712
    constexpr uint32_t kRealStart = 0x82021694;    // 0x82022DC0 - 5932
    uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    uint32_t types = 0xFFFF;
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
        double best = objects::LoadFloat(kRealStart);
        double half = objects::LoadFloat(kRealHalf);
        for (uint32_t i = 0; i < 3; i++)
        {
            if ((types & (1u << i)) == 0)
                continue;
            double sum = double(float(double(objects::LoadFloat(*ai + 200 + i * 8)) + double(objects::LoadFloat(*ai + 196 + i * 8))));
            double distance = std::fabs(double(float(sum * half - height)));
            if (!(distance < best))  // bge skip: NaN keeps the old best
                continue;
            best = distance;
            nearest = int32_t(i);
        }
    }
    return nearest == 1 ? 1u : (nearest == 2 ? 2u : 0u);
})

PPC_EXTERN_FUNC(sub_820C0430);  // character_get_weapon_properties (native)

// actor_get_current_weapon_properties(r3 actor) -> guest address of the
// character's weapon properties for the actor's weapon's definition
// (character_get_weapon_properties), or 0 with no weapon (name
// unconfirmed).
H3_REPLACE_INT(820AFB40, actor_get_current_weapon_properties, {
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t weapon = h3::native::Call(ctx, base, sub_820AE510, actorIndex);
    if (weapon == kNone)
        return 0u;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    uint32_t definition = objects::ObjectDefinition(ctx, weapon);
    return h3::native::Call(ctx, base, sub_820C0430, objects::Load32(actor + kActorCharacter), definition);
})

PPC_EXTERN_FUNC(sub_820B6668);  // actor_get_vehicle_properties (native)

// actor_get_destination_radius(r3 actor) -> real: the actor's own radius
// (+1760) when it isn't 0, else the AI Destination Radius of the
// character's vehicle properties for the vehicle it's in (+904 object,
// else its unit when the byte at +825 is set) or, without one, the
// Movement Properties' Destination Radius; one of those that isn't above
// 0 gives 0.5 (vehicle at +904) or 0.3. The radius found is at least 0.2
// (name unconfirmed).
H3_REPLACE_FLOAT(820B7EB8, actor_get_destination_radius, {
    constexpr uint32_t kRealPoint3 = 0x82022518;   // lis -32254 (0x82020000) + 9496
    constexpr uint32_t kRealHalf = 0x82022DC0;     // kRealPoint3 + 2216
    constexpr uint32_t kRealPoint2 = 0x8203385C;   // lis -32253 (0x82030000) + 14428
    constexpr uint32_t kActorRadius = 1760;        // real
    constexpr uint32_t kActorVehicle = 904;        // object datum
    constexpr uint32_t kActorUseUnitVehicle = 825; // u8
    constexpr uint32_t kVehicleDestinationRadius = 40;   // character vehicle properties: AI Destination Radius
    constexpr uint32_t kMovementDestinationRadius = 8;   // movement properties: Destination Radius
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    float radius = objects::LoadFloat(actor + kActorRadius);
    float zero = objects::LoadFloat(kRealZero);
    auto atLeast = [&](float value) -> float {
        float minimum = objects::LoadFloat(kRealPoint2);
        return value > minimum ? value : minimum;  // ble: NaN gives the minimum
    };
    if (radius != zero)  // bne (NaN too)
        return atLeast(radius);
    uint32_t vehicle = objects::Load32(actor + kActorVehicle);
    if (vehicle != kNone)
    {
        uint32_t properties = h3::native::Call(ctx, base, sub_820B6668, actorIndex, objects::ObjectDefinition(ctx, vehicle));
        float value = properties ? objects::LoadFloat(properties + kVehicleDestinationRadius) : radius;
        return value > zero ? atLeast(value) : objects::LoadFloat(kRealHalf);
    }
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
    uint32_t movement = h3::native::Call(ctx, base, sub_820AE150, objects::Load32(actor + kActorCharacter));
    float value = movement ? objects::LoadFloat(movement + kMovementDestinationRadius) : radius;
    return value > zero ? atLeast(value) : objects::LoadFloat(kRealPoint3);
})

PPC_EXTERN_FUNC(sub_82518ED8);  // character_get_morph_properties (native)

// character_get_morph_form(r3 character) -> which of its own Morph
// Properties' ranged (0), tank (1) or stealth (2) character references
// names the character itself, or NONE (also without morph properties)
// (name unconfirmed).
H3_REPLACE_INT(8250B5C8, character_get_morph_form, {
    uint32_t character = ctx.r3.u32;
    uint32_t morph = h3::native::Call(ctx, base, sub_82518ED8, character);
    if (morph == 0)
        return kNone;
    for (uint32_t form = 0; form < 3; form++)
        if (objects::Load32(morph + form * 16 + 12) == character)  // tag reference datum
            return form;
    return kNone;
})

PPC_EXTERN_FUNC(sub_820CB800);  // squad_get_task_state_word (native, scenario_queries.cpp)
PPC_EXTERN_FUNC(sub_820CB8A8);  // actor_get_general_properties_word_6 (native, above)

// actor_get_squad_leader_relation(r3 actor) -> 0 without a squad or a
// task leader (squad_get_task_state_word NONE), 3 if the actor is that
// actor, 2 if both have the same General Properties word 6
// (actor_get_general_properties_word_6, compared as s16), else 1 (name
// unconfirmed).
H3_REPLACE_INT(820CB738, actor_get_squad_leader_relation, {
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    uint32_t squad = objects::Load32(actor + kActorSquad);
    if (squad == kNone)
        return 0u;
    uint32_t leader = h3::native::Call(ctx, base, sub_820CB800, uint32_t(int32_t(int16_t(uint16_t(squad)))));
    if (leader == kNone)
        return 0u;
    if (actorIndex == leader)
        return 3u;
    int16_t theirs = int16_t(uint16_t(h3::native::Call(ctx, base, sub_820CB8A8, leader)));
    int16_t ours = int16_t(uint16_t(h3::native::Call(ctx, base, sub_820CB8A8, actorIndex)));
    return theirs == ours ? 2u : 1u;
})

// actor_get_squad_role_value(r3 actor) -> 4 when
// actor_get_squad_leader_relation is 2 or more (as an unsigned s16), else
// 7 if the actor's byte +1445 is set or its character's Movement
// Properties have flag bit 12, else 5 (name unconfirmed).
H3_REPLACE_INT(820CB690, actor_get_squad_role_value, {
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    uint32_t relation = uint32_t(int32_t(int16_t(uint16_t(h3::native::Call(ctx, base, sub_820CB738, actorIndex)))));
    if (relation >= 2)
        return 4u;
    if (objects::Load8(actor + 1445) != 0)
        return 7u;
    uint32_t movement = h3::native::Call(ctx, base, sub_820AE150, objects::Load32(actor + kActorCharacter));
    if (movement != 0 && (objects::Load32(movement) & 0x1000) != 0)
        return 7u;
    return 5u;
})

namespace
{
    // Actor types (s16 at +4) 20-22 (slw mask 0x00700000): the morphing
    // ones (flood).
    bool ActorCanMorph(uint32_t actor)
    {
        return (objects::ShiftBit(uint32_t(int32_t(objects::LoadS16(actor + 4)))) & 0x00700000) != 0;
    }
}

// actor_get_morph_form(r3 actor) -> character_get_morph_form of the
// actor's character for actor types 20-22, else NONE (name unconfirmed).
H3_REPLACE_INT(820C8898, actor_get_morph_form, {
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    if (!ActorCanMorph(actor))
        return kNone;
    return h3::native::Call(ctx, base, sub_8250B5C8, objects::Load32(actor + kActorCharacter));
})

// actor_get_target_morph_form(r3 actor) -> for actor types 20-22: the s16
// form at +1168 if it isn't NONE (NONE unless the byte at +1165 is set),
// else the current form (actor_get_morph_form) if the byte at +1164 is
// set, else NONE; NONE for other types (name unconfirmed).
H3_REPLACE_INT(820CB910, actor_get_target_morph_form, {
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    if (!ActorCanMorph(actor))
        return kNone;
    int32_t form = objects::LoadS16(actor + 1168);
    if (form != -1)
        return objects::Load8(actor + 1165) != 0 ? uint32_t(form) : kNone;
    if (objects::Load8(actor + 1164) == 0)
        return kNone;
    return h3::native::Call(ctx, base, sub_820C8898, actorIndex);
})

// actor_get_stealth_morph_state(r3 actor) -> -2 for a morphing actor
// (types 20-22) whose character is its stealth form
// (character_get_morph_form 2) and that has a target form (+1168 not
// NONE), else NONE (name unconfirmed).
H3_REPLACE_INT(82571C08, actor_get_stealth_morph_state, {
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    if (!ActorCanMorph(actor))
        return kNone;
    if (h3::native::Call(ctx, base, sub_8250B5C8, objects::Load32(actor + kActorCharacter)) != 2)
        return kNone;
    return objects::Load16(actor + 1168) == 0xFFFF ? kNone : 0xFFFFFFFEu;
})

// actor_swarm_threshold_reached(r3 actor) -> 3 when the actor has Swarm
// Properties (actor_get_swarm_properties) and either the s16 at +28 of
// its +24 entry in the TLS 292 data array (52 bytes) is above their
// first s16, or the actor's +816 bit 20 is set; else 0 (name
// unconfirmed).
H3_REPLACE_INT(82570680, actor_swarm_threshold_reached, {
    constexpr uint32_t kTlsSwarms = 292;
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t swarm = h3::native::Call(ctx, base, sub_82518F20, actorIndex);
    if (swarm == 0)
        return 0u;
    int32_t threshold = objects::LoadS16(swarm);
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    uint32_t entry = objects::DataArrayElement(ctx, kTlsSwarms, objects::Load32(actor + 24), 52);
    if (objects::LoadS16(entry + 28) > threshold)
        return 3u;
    return ((objects::Load32(actor + 816) >> 20) & 1) ? 3u : 0u;
})

PPC_EXTERN_FUNC(sub_823463C0);  // biped_get_gravity_scale (native, unit_queries.cpp)

// actor_get_gravity_scale(r3 actor) -> real: biped_get_gravity_scale of
// the actor's unit when it's a biped (header byte 3 type 0), else 1
// (lis -32254 + 8700 = 0x820221FC) (name unconfirmed).
H3_REPLACE_FLOAT(825016D0, actor_get_gravity_scale, {
    constexpr uint32_t kRealOne = 0x820221FC;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t unit = objects::Load32(actor + kActorUnit);
    if (unit == kNone)
        return objects::LoadFloat(kRealOne);
    if ((objects::ShiftBit(objects::Load8(objects::ObjectHeader(ctx, unit) + 3)) & 1) == 0)
        return objects::LoadFloat(kRealOne);
    h3::native::Call(ctx, base, sub_823463C0, unit);
    return float(ctx.f1.f64);
})

PPC_EXTERN_FUNC(sub_820E8BF0);  // object_animation_graph_has_mode (native, animation_graph_definitions.cpp)
PPC_EXTERN_FUNC(sub_820B36B8);  // pathfinding_sector_reference_valid (native, structure_bsp_queries.cpp)

// object_get_animation_mode_139_or_138(r3 object) -> 139 when the
// object's animation graph has mode 139 (string id) and its real at +252
// is above 0 (lis -32254 + 9500 = 0x8202251C), else 138 (name
// unconfirmed).
H3_REPLACE_INT(82356178, object_get_animation_mode_139_or_138, {
    uint32_t object = ctx.r3.u32;
    if ((h3::native::Call(ctx, base, sub_820E8BF0, object, 139u) & 0xFF) == 0)
        return 138u;
    return objects::LoadFloat(objects::ObjectData(ctx, object) + 252) > objects::LoadFloat(kRealZero) ? 139u : 138u;
})

// actor_get_sector_state(r3 actor) -> 3 when the actor's byte +1140 is set
// and its pathfinding sector reference at +1120 is valid
// (pathfinding_sector_reference_valid), else 0 (name unconfirmed).
H3_REPLACE_INT(825740A8, actor_get_sector_state, {
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    if (objects::Load8(actor + 1140) == 0)
        return 0u;
    return (h3::native::Call(ctx, base, sub_820B36B8, actor + 1120) & 0xFF) != 0 ? 3u : 0u;
})


PPC_EXTERN_FUNC(sub_820AE5E0);  // actor_find_?(r3 actor, r4 s16 value) -> s16 slot or NONE; reads only
PPC_EXTERN_FUNC(sub_820EBA28);  // object_get_timer_fraction_remaining (native, object_queries.cpp)

// object_get_scariness(r3 object) -> real: 0 for NONE, a flagged object
// (+276 bit 2) or one that isn't a biped, vehicle or giant; else the
// actor's character scariness (General Properties +20) or, without an
// actor, the AI Globals' player scariness (+376, for a player object:
// +380 not NONE), plus the parent vehicle seat's (+676 block of 228-byte
// entries, +60) and both weapons' (+900 of their definitions) scariness
// and, from the AI Globals, the berserking (+380, actor +834) and actor
// state 18 (+384) bonuses and, when the player's +640 object is past the
// definition's thresholds (+428, +448, +536), +388 (name unconfirmed;
// object definitions are read from guest memory).
H3_REPLACE_FLOAT(820AE250, object_get_scariness, {
    constexpr uint32_t kRealOne = 0x820221FC;   // lis -32254, +8700
    constexpr uint32_t kRealZero2 = 0x8202251C; // +8700 +800
    uint32_t objectIndex = ctx.r3.u32;
    auto sum = [](double a, double b) { return double(float(a + b)); };
    double zero = objects::LoadFloat(kRealZero2);
    double scariness = zero;
    if (objectIndex == kNone)
        return float(scariness);
    std::optional<uint32_t> aiAddress = AiGlobalsAddress();
    if (!aiAddress)
        return std::nullopt;
    uint32_t ai = *aiAddress;
    uint32_t object = objects::ObjectData(ctx, objectIndex);
    if ((objects::Load32(object + 276) >> 2) & 1)
        return float(zero);
    if ((objects::ShiftBit(uint32_t(int32_t(objects::LoadS8(object + 154)))) & 4099) == 0)
        return float(zero);
    uint32_t actorIndex = objects::Load32(object + 364);
    uint32_t actor = 0;
    if (actorIndex != kNone)
        actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    uint32_t weapon;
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
        int32_t slot = objects::LoadS8(object + 602);
        weapon = slot == -1 ? kNone : objects::Load32(object + uint32_t(slot + 152) * 4);
        if (objects::Load32(object + 380) != kNone && ai != 0)
            scariness = objects::LoadFloat(ai + 376);
    }
    int32_t slot2 = objects::LoadS8(object + 603);
    uint32_t weapon2 = slot2 == -1 ? kNone : objects::Load32(object + uint32_t(slot2 + 152) * 4);
    uint32_t parent = objects::Load32(object + 16);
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
    if (weapon != kNone)
        scariness = sum(objects::LoadFloat(objects::RawTagAddress(objects::ObjectDefinition(ctx, weapon)) + 900), scariness);
    if (weapon2 != kNone)
        scariness = sum(objects::LoadFloat(objects::RawTagAddress(objects::ObjectDefinition(ctx, weapon2)) + 900), scariness);
    if (actor != 0)
    {
        if (ai == 0)
            return float(scariness);
        if (objects::Load8(actor + 834) != 0)
            scariness = sum(objects::LoadFloat(ai + 380), scariness);
        if (int16_t(uint16_t(h3::native::Call(ctx, base, sub_820AE5E0, actorIndex, 18u))) != -1)
            scariness = sum(objects::LoadFloat(ai + 384), scariness);
    }
    if (ai == 0 || objects::Load32(object + 380) == kNone)
        return float(scariness);
    uint32_t target = objects::Load32(object + 640);
    if (target == kNone)
        return float(scariness);
    h3::native::Call(ctx, base, sub_820EBA28, target);
    double value = ctx.f1.f64;
    uint32_t definition = objects::RawTagAddress(objects::ObjectDefinition(ctx, target));
    if (!(value > zero))  // ble: NaN returns here
        return float(scariness);
    double scaled = double(float(double(objects::LoadFloat(kRealOne)) - value));
    scaled = double(float(scaled * double(objects::LoadFloat(definition + 428))));
    if (!(scaled > double(objects::LoadFloat(definition + 448))))  // ble: NaN returns here
        return float(scariness);
    if (objects::Load32(definition + 536) == 0)
        return float(scariness);
    return float(sum(objects::LoadFloat(ai + 388), scariness));
})

// actor_morph_trigger_state(r3 actor) -> 3 when the actor's s16 +1172
// isn't above 0 and either its +816 bit 19 is set or its real +1012 is
// above the morph threshold (Morph Properties +204 when above 0, else 0.2
// at 0x8203385C), unless its cover prop reference (+1196, TLS 104) has a
// real +52 below the other threshold (+220 when above 0, else 1 at
// 0x820221FC) plus 0.5 (0x82022DC0); else 0. Comparisons as the
// original's branches: a NaN value is not "above" (keeps the default
// threshold, no state 3) and not "below" the cover threshold (keeps the
// state) (name unconfirmed).
H3_REPLACE_INT(825733E0, actor_morph_trigger_state, {
    constexpr uint32_t kRealPoint2 = 0x8203385C;  // lis -32253 (0x82030000) + 14428
    constexpr uint32_t kRealHalf = 0x82022DC0;    // lis -32254 (0x82020000) + 11712
    constexpr uint32_t kRealOne = 0x820221FC;     // kRealHalf - 3012
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t morph = h3::native::Call(ctx, base, sub_82518ED8, objects::Load32(actor + kActorCharacter));
    float threshold = objects::LoadFloat(kRealPoint2);
    float coverThreshold = objects::LoadFloat(kRealOne);
    float zero = objects::LoadFloat(kRealZero);
    if (morph != 0)
    {
        float value = objects::LoadFloat(morph + 204);
        if (value > zero)
            threshold = value;
        value = objects::LoadFloat(morph + 220);
        if (value > zero)
            coverThreshold = value;
    }
    uint32_t state = 0;
    if (objects::LoadS16(actor + 1172) <= 0)
    {
        if (((objects::Load32(actor + 816) >> 19) & 1) != 0 || objects::LoadFloat(actor + 1012) > threshold)
            state = 3;
    }
    if (state == 0)
        return 0u;
    uint32_t cover = objects::Load32(actor + kActorCover);
    if (cover == kNone)
        return state;
    uint32_t reference = objects::DataArrayElement(ctx, kTlsPropReferences, cover, kPropReferenceBytes);
    float limit = float(double(coverThreshold) + double(objects::LoadFloat(kRealHalf)));
    return objects::LoadFloat(reference + 52) < limit ? 0u : state;
})

PPC_EXTERN_FUNC(sub_820C82C0);  // actor's tracked-prop iterator: next (writes its iterator only); entry or 0

// actor_cover_prop_search_state(r3 actor) -> 3 when the actor (bytes +834
// and +832 clear) has a cover prop reference (+1196, TLS 104) whose +20
// names an entry of the TLS 360 array (256 bytes) whose +116 u16 lacks
// bit 3, the actor has Pre-search Properties, and either that entry's u16
// +118 is 6 or one of the actor's props (iterator sub_820C82C0 from
// {actor, -1, 46, 0}; each entry's +8 into the TLS 180 array (204 bytes),
// +152 a prop reference) has the cover reference's +16; else 0 (name
// unconfirmed).
H3_REPLACE_INT(820CB250, actor_cover_prop_search_state, {
    constexpr uint32_t kTls360 = 360;
    constexpr uint32_t kTls180 = 180;
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    if (objects::Load8(actor + 834) != 0 || objects::Load8(actor + 832) != 0)
        return 0u;
    uint32_t cover = objects::Load32(actor + kActorCover);
    if (cover == kNone)
        return 0u;
    uint32_t reference = objects::DataArrayElement(ctx, kTlsPropReferences, cover, kPropReferenceBytes);
    uint32_t index = objects::Load32(reference + 20);
    if (index == kNone)
        return 0u;
    uint32_t entry = objects::Load32(objects::TlsSlot(ctx, kTls360) + 68) + ((index & 0xFFFF) << 8);
    if (entry == 0 || entry + 116 == 0)
        return 0u;
    uint32_t state = entry + 116;
    if (objects::Load16(state) & 8)
        return 0u;
    if (h3::native::Call(ctx, base, sub_820CB3C0, actorIndex) == 0)
        return 0u;
    if (objects::Load16(state + 2) == 6)
        return 3u;
    uint32_t target = objects::Load32(reference + 16);
    h3::native::GuestFrame frame(ctx, base, 16);
    uint32_t iterator = frame.Address(0);
    h3::GuestRef<uint32_t>(iterator) = actorIndex;
    h3::GuestRef<uint16_t>(iterator + 4) = uint16_t(0xFFFF);
    h3::GuestRef<uint16_t>(iterator + 6) = uint16_t(46);
    h3::GuestRef<uint8_t>(iterator + 8) = uint8_t(0);
    for (int step = 0; step < 65536; step++)
    {
        uint32_t found = h3::native::Call(ctx, base, sub_820C82C0, iterator);
        if (found == 0)
            return 0u;
        uint32_t element = objects::DataArrayElement(ctx, kTls180, objects::Load32(found + 8), 204);
        uint32_t prop = objects::Load32(element + 152);
        if (prop == kNone)
            continue;
        if (objects::Load32(objects::DataArrayElement(ctx, kTlsPropReferences, prop, kPropReferenceBytes) + 16) == target)
            return 3u;
    }
    return std::nullopt;
})

PPC_EXTERN_FUNC(sub_820A1AD0);  // object_is_upended (native, game/game_globals_queries.cpp)
PPC_EXTERN_FUNC(sub_8209A080);  // object_get_origin (r3 object, r4 point out) (recompiled; writes the point only)

// actor_object_reachable(r3 actor, r4 object, f1 radius, r6 check) ->
// bool: false when the object is upended (object_is_upended); true when
// r6's low byte is clear; else whether the object's origin
// (sub_8209A080, into a stack buffer) is within f1 of the actor's
// position (+856) and its velocity (object data +120) squared is at most
// the constant at 0x82033BC0 (lis -32253 = 0x82030000, + 15296). Float
// ops as the recompiled code's; NaN passes the distance test (name
// unconfirmed).
H3_REPLACE_INT(820B5870, actor_object_reachable, {
    constexpr uint32_t kRealMaximumSpeedSquared = 0x82033BC0;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t object = ctx.r4.u32;
    double radius = ctx.f1.f64;
    uint32_t check = ctx.r6.u32;
    if ((h3::native::Call(ctx, base, sub_820A1AD0, object) & 0xFF) != 0)
        return 0u;
    if ((check & 0xFF) == 0)
        return 1u;
    h3::native::GuestFrame frame(ctx, base, 16);
    uint32_t point = frame.Address(0);
    h3::native::Call(ctx, base, sub_8209A080, object, point);
    auto real = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    double dx = double(float(real(point) - real(actor + 856)));
    double dz = double(float(real(point + 8) - real(actor + 864)));
    double dy = double(float(real(point + 4) - real(actor + 860)));
    double limit = double(float(radius * radius));
    double d = double(float(dx * dx));
    d = double(float(dz * dz + d));
    d = double(float(dy * dy + d));
    if (d > limit)
        return 0u;
    uint32_t data = objects::ObjectData(ctx, object);
    double v = double(float(real(data + 124) * real(data + 124)));
    v = double(float(real(data + 120) * real(data + 120) + v));
    v = double(float(real(data + 128) * real(data + 128) + v));
    return v > real(kRealMaximumSpeedSquared) ? 0u : 1u;
})

PPC_EXTERN_FUNC(sub_820FBA48);  // cluster reference flag test (pure leaf)
PPC_EXTERN_FUNC(sub_820FB3F8);  // sound propagation lookup: fills r3 (132 bytes), stores r4 in its parameter area
PPC_EXTERN_FUNC(sub_820FB4D0);  // (lookup, cluster ref, cluster ref) -> bool; pure but for its parameter area
PPC_EXTERN_FUNC(sub_820FB5B0);  // (lookup, cluster ref, cluster ref) -> real distance; the same

// actor_can_hear_sound(r3 actor, r4 listener {+0 position, +24 facing,
// +36 u16 cluster reference}, r5 sound position, r6 sound cluster
// reference (u16), r7 s16 volume, r9 s16) -> 0, or 2 / 3 (volume below /
// at least 3): the sound is heard when its squared distance is below the
// square of the perception properties' hearing distance (+24) scaled
// down (behind the listener 0.8; actor +768 s16 3: 0.7, 1: 0.4; volume 4:
// 0.2, 1: 0.45, 3: 0.7; either cluster flagged by sub_820FBA48 0.25; r9
// other than 0 and 1: 0.7), the clusters are connected (sub_820FB4D0
// false) and the propagation distance (sub_820FB5B0 times 4/3, or the
// straight distance when not greater) is below it (name unconfirmed).
// Constants: lis -32254 = 0x82020000 + 29112 = 0x820271B8 (0.45); - 19612
// = 0x8202251C (0), - 19624 = 0x82022510 (0.8), - 19180 = 0x820226CC
// (0.7), - 17408 = 0x82022DB8 (0.4); lis -32253 = 0x82030000 + 15296 =
// 0x82033BC0 (0.25), - 868 = 0x8203385C (0.2); 0x82020000 + 22664 =
// 0x82025888 (4/3); lis -32139 = 0x82750000 - 18540 = 0x8274B794, - 18532
// = 0x8274B79C (the lookup's arguments).
H3_REPLACE_INT(820B17B8, actor_can_hear_sound, {
    constexpr uint32_t kRealBehind = 0x82022510;
    constexpr uint32_t kRealSeventy = 0x820226CC;
    constexpr uint32_t kRealForty = 0x82022DB8;
    constexpr uint32_t kRealFortyFive = 0x820271B8;
    constexpr uint32_t kRealTwenty = 0x8203385C;
    constexpr uint32_t kRealQuarter = 0x82033BC0;
    constexpr uint32_t kRealFourThirds = 0x82025888;
    constexpr uint32_t kPropagationTag = 0x8274B794;
    constexpr uint32_t kPropagationIndex = 0x8274B79C;
    constexpr uint32_t kActorMode768 = 768;  // s16 (meaning unknown)
    auto f = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    auto mul = [](double a, double b) { return double(float(a * b)); };

    uint32_t actorIndex = ctx.r3.u32, listener = ctx.r4.u32, sound = ctx.r5.u32, soundCluster = ctx.r6.u32;
    int32_t volume = int16_t(uint16_t(ctx.r7.u32));
    int32_t r9 = int16_t(uint16_t(ctx.r9.u32));
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, kActorBytes);
    uint32_t properties = h3::native::Call(ctx, base, sub_820AFE20, actorIndex);
    if (properties == 0 || volume == 0)
        return 0u;
    uint32_t listenerCluster = listener + 36;
    if (objects::Load8(listenerCluster) == 255 || objects::Load8(soundCluster) == 255)
        return 0u;
    double dy = double(float(f(sound + 4) - f(listener + 4)));
    double dz = double(float(f(sound + 8) - f(listener + 8)));
    double dx = double(float(f(sound + 0) - f(listener + 0)));
    double t = mul(f(listener + 28), dy);
    double zz = mul(dz, dz);
    double dot = double(float(f(listener + 32) * dz + t));
    double xx = double(float(dx * dx + zz));
    dot = double(float(f(listener + 24) * dx + dot));
    double distanceSquared = double(float(dy * dy + xx));
    double range = f(properties + 24);
    if (dot < f(kRealZero))
        range = mul(range, f(kRealBehind));
    int32_t mode = objects::LoadS16(actor + kActorMode768);
    if (mode == 3)
        range = mul(range, f(kRealSeventy));
    else if (mode == 1)
        range = mul(range, f(kRealForty));
    if (volume == 4)
        range = mul(range, f(kRealTwenty));
    else if (volume == 1)
        range = mul(range, f(kRealFortyFive));
    else if (volume == 3)
        range = mul(range, f(kRealSeventy));
    if (h3::native::Call(ctx, base, sub_820FBA48, listenerCluster) & 0xFF ||
        h3::native::Call(ctx, base, sub_820FBA48, soundCluster) & 0xFF)
        range = mul(range, f(kRealQuarter));
    if (r9 != 0 && r9 != 1)
        range = mul(range, f(kRealSeventy));
    if (!(distanceSquared < mul(range, range)))
        return 0u;
    uint32_t a = objects::Load16(listenerCluster), b = objects::Load16(soundCluster);
    double propagation;
    {
        h3::native::GuestFrame frame(ctx, base, 144);
        uint32_t lookup = frame.Address(0);
        h3::native::Call(ctx, base, sub_820FB3F8, lookup, objects::Load32(kPropagationTag), objects::Load32(kPropagationIndex));
        if (h3::native::Call(ctx, base, sub_820FB4D0, lookup, a, b) & 0xFF)
            return 0u;
        h3::native::Call(ctx, base, sub_820FB5B0, lookup, a, b);
        propagation = ctx.f1.f64;
    }
    double distance = double(float(std::sqrt(distanceSquared)));
    double heard = mul(propagation, f(kRealFourThirds));
    if (!(heard > distance))
        heard = double(float(std::sqrt(distanceSquared)));
    if (!(heard < range))
        return 0u;
    return volume >= 3 ? 3u : 2u;
})

// actor_get_pathfinding_settings(r3 actor, r4 out 28 bytes) -> 1: out +0
// = a mask (the character's +64 tag's first +68/+72 element << 1, 2047
// without that tag, 0 with an empty block; anded with a command script's
// style the same way) | 0x301; +4..+20 from the character's movement
// properties (sub_820AE150: +28 word, u16 +20, +22, +16, +18; +8 = (1 <<
// min(s16 +26, 6)) - 1, +12 set with flags bit 5 or s16 +26 >= 7), or,
// while the actor's +899 is set and its +904 object isn't its unit, +8 =
// 1 and +14 the vehicle properties' (sub_820B6668) u16 +200; +24 = actor
// + 1028 (name unconfirmed).
H3_REPLACE_STORES(820C7AA0, actor_get_pathfinding_settings, {
    uint32_t actorIndex = ctx.r3.u32, out = ctx.r4.u32;
    uint32_t actor = objects::Load32(objects::TlsSlot(ctx, tls::kActors) + objects::kDataArrayElements) +
        (actorIndex & 0xFFFF) * kActorBytes;
    auto firstWordTimesTwo = [](uint32_t tag) { return objects::Load32(objects::Load32(tag + 72)) << 1; };
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 28);
    uint32_t mask;
    uint32_t movementDatum = objects::Load32(objects::RawTagAddress(objects::Load32(actor + kActorCharacter)) + 64);
    uint32_t movementTag = movementDatum == kNone ? 0 : objects::RawTagAddress(movementDatum);
    if (movementTag == 0)
        mask = 2047;
    else if (int32_t(objects::Load32(movementTag + 68)) <= 0)
        mask = 0;
    else
        mask = firstWordTimesTwo(movementTag);
    stores.Store32(out, mask);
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
    stores.Store32(out, mask | 769);
    uint32_t movement = h3::native::Call(ctx, base, sub_820AE150, objects::Load32(actor + kActorCharacter));
    stores.Store8(out + 12, 0);
    stores.Store32(out + 8, 0);
    stores.Store32(out + 4, 0);
    for (uint32_t offset : { 14u, 16u, 18u, 20u })
        stores.Store16(out + offset, 0);
    uint32_t vehicle = objects::Load32(actor + 904);
    if (objects::Load8(actor + 899) != 0 && objects::Load32(actor + kActorUnit) != vehicle)
    {
        uint32_t properties = h3::native::Call(ctx, base, sub_820B6668, actorIndex, objects::ObjectDefinition(ctx, vehicle));
        if (properties != 0)
            stores.Store16(out + 14, objects::Load16(properties + 200));
        stores.Store32(out + 8, 1);
    }
    else if (movement != 0)
    {
        if (objects::Load32(movement) & 0x20)
            stores.Store8(out + 12, 1);
        else
        {
            int32_t count = objects::LoadS16(movement + 26);
            if (count > 0)
            {
                stores.Store32(out + 8, objects::ShiftBit(uint32_t(count > 6 ? 6 : count)) - 1);
                if (count >= 7)
                    stores.Store8(out + 12, 1);
            }
        }
        stores.Store32(out + 4, objects::Load32(movement + 28));
        stores.Store16(out + 14, objects::Load16(movement + 20));
        stores.Store16(out + 16, objects::Load16(movement + 22));
        stores.Store16(out + 18, objects::Load16(movement + 16));
        stores.Store16(out + 20, objects::Load16(movement + 18));
    }
    stores.Store32(out + 24, actor + 1028);
    return 1u;
})

PPC_EXTERN_FUNC(sub_820C51D0);  // ai_point_get_world_position (r3 point, r4 out) (recompiled; writes the out only)

namespace
{
    // sub_820C51D0 into a stack buffer: an AI point's (12 bytes + u16 +12
    // reference frame) world position, as three reals.
    struct WorldPosition
    {
        double x, y, z;
    };
    WorldPosition AiPointWorldPosition(PPCContext& ctx, uint8_t* base, uint32_t point)
    {
        h3::native::GuestFrame frame(ctx, base, 16);
        h3::native::Call(ctx, base, sub_820C51D0, point, frame.Address(0));
        return { double(objects::LoadFloat(frame.Address(0))), double(objects::LoadFloat(frame.Address(4))),
            double(objects::LoadFloat(frame.Address(8))) };
    }
}

// ai_point_distance_squared(r3 point, r4 point) -> the squared distance
// between two AI points (positions + u16 +12 reference frame), in their
// own frame when both have the same one, else between their world
// positions (sub_820C51D0) (name unconfirmed).
H3_REPLACE_FLOAT(820CD828, ai_point_distance_squared, {
    using objects::Single;
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    double f0, f12, f13;
    if (objects::Load16(a + 12) == objects::Load16(b + 12))
    {
        auto real = [](uint32_t address) { return double(objects::LoadFloat(address)); };
        f0 = Single(real(b) - real(a));
        f13 = Single(real(b + 8) - real(a + 8));
        f12 = Single(real(b + 4) - real(a + 4));
    }
    else
    {
        WorldPosition pa = AiPointWorldPosition(ctx, base, a);
        WorldPosition pb = AiPointWorldPosition(ctx, base, b);
        f0 = Single(pb.z - pa.z);
        f13 = Single(pb.x - pa.x);
        f12 = Single(pb.y - pa.y);
    }
    f13 = Single(f13 * f13);
    f0 = Single(f0 * f0 + f13);
    return float(Single(f12 * f12 + f0));
})

// ai_point_distance_squared_to_position(r3 point, r4 position) -> the
// squared distance from the AI point (its world position unless its u16
// +12 reference frame is NONE) to the position (name unconfirmed).
H3_REPLACE_FLOAT(820B7FD8, ai_point_distance_squared_to_position, {
    using objects::Single;
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    auto real = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    double f0, f11;
    if (objects::Load16(a + 12) == 0xFFFF)
    {
        double dx = Single(real(b) - real(a));
        double dz = Single(real(b + 8) - real(a + 8));
        f11 = real(a + 4);
        f0 = Single(dx * dx + Single(dz * dz));
    }
    else
    {
        WorldPosition pa = AiPointWorldPosition(ctx, base, a);
        double dx = Single(real(b) - pa.x);
        double dz = Single(real(b + 8) - pa.z);
        f11 = pa.y;
        f0 = Single(dz * dz + Single(dx * dx));
    }
    double dy = Single(real(b + 4) - f11);
    return float(Single(dy * dy + f0));
})

// actor_path_get_length(r3 actor, r4 s16 last point or -1) -> the length
// of the actor's path (+1836, valid with that byte set and u16 +1828 = 1)
// from its position (+856) through points s8 +63 (current) up to r4 (s8
// +62 for -1), 28-byte points at +76 (AI points, sub_820C51D0); 0 without
// one (name unconfirmed).
H3_REPLACE_FLOAT(82518400, actor_path_get_length, {
    using objects::Single;
    uint32_t actor = objects::Load32(objects::TlsSlot(ctx, tls::kActors) + objects::kDataArrayElements) +
        (ctx.r3.u32 & 0xFFFF) * kActorBytes;
    double length = double(objects::LoadFloat(kRealZero));
    if (objects::Load8(actor + 1836) == 0 || objects::Load16(actor + 1828) != 1)
        return float(length);
    uint32_t path = actor + 1836;
    int32_t last = int16_t(uint16_t(ctx.r4.u32));
    if (last == -1)
        last = objects::LoadS8(path + 62);
    WorldPosition previous = { double(objects::LoadFloat(actor + 856)), double(objects::LoadFloat(actor + 860)),
        double(objects::LoadFloat(actor + 864)) };
    for (int32_t i = objects::LoadS8(path + 63); i < last; i = int16_t(uint16_t(i + 1)))
    {
        WorldPosition point = AiPointWorldPosition(ctx, base, path + uint32_t(i) * 28 + 76);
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

PPC_EXTERN_FUNC(sub_82081428);  // cosine (f1 -> f1, pure)

// actor_get_vision_cosines(r3 actor, r4, r5, r6, r7 out reals) -> 1 for
// an actor whose character (or a parent, +16) has a +156/+160 block (its
// first element p): r5 = p +16, or the cosine of the vehicle properties'
// +136 (riding, +899) or of max(-seat +180, seat +184) for the unit's
// seat (+900); r4 = p +24; r6 / r7 = cosines of p +40 / +44 in mode
// (u16 +768) 4, else +32 / +36. 0 (nothing stored) without one (name
// unconfirmed; perception angles probably).
H3_REPLACE_STORES(820BCF00, actor_get_vision_cosines, {
    using objects::Single;
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t outs[4] = { ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32 };
    uint32_t actor = objects::Load32(objects::TlsSlot(ctx, tls::kActors) + objects::kDataArrayElements) +
        (actorIndex & 0xFFFF) * kActorBytes;
    uint32_t datum = objects::Load32(actor + kActorCharacter);
    uint32_t properties = 0;
    for (int chain = 0; datum != kNone; chain++)
    {
        if (chain == kMaxChain)
            return std::nullopt;  // a parent loop (stale state): the original hangs too
        uint32_t tag = objects::RawTagAddress(datum);
        if (int32_t(objects::Load32(tag + 156)) > 0)
        {
            properties = objects::Load32(tag + 160);
            if (properties == 0)
                return 0u;
            break;
        }
        datum = objects::Load32(tag + 16);
    }
    if (properties == 0)
        return 0u;
    if (run == h3::native::Run::Check)
        for (uint32_t out : outs)
            if (out >= 0x10000)
                stores.Watch(out, 4);
    auto cosine = [&](double angle) {
        ctx.f1.f64 = angle;
        h3::native::Call(ctx, base, sub_82081428);
        return objects::SingleBits(ctx.f1.f64);
    };
    auto real = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    stores.Store32(outs[1], objects::FloatRegisterBits(objects::Load32(properties + 16)));
    if (objects::Load8(actor + 899) != 0)
    {
        uint32_t vehicle = h3::native::Call(ctx, base, sub_820B6668, actorIndex,
            objects::ObjectDefinition(ctx, objects::Load32(actor + 904)));
        if (vehicle != 0)
            stores.Store32(outs[1], cosine(real(vehicle + 136)));
    }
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
    bool mode4 = objects::Load16(actor + 768) == 4;
    uint32_t first = mode4 ? 40 : 32;
    double second = real(properties + first + 4);
    stores.Store32(outs[2], cosine(real(properties + first)));
    stores.Store32(outs[3], cosine(second));
    return 1u;
})

// actor_object_delay_ticks(r3 actor, r4 object) -> ticks: game ticks per
// second (TLS 188 s16 +4) x seconds + 0.5, truncated (fctiwz). Seconds:
// units 2 when AI-controlled (+364 actor set), else 4 with +380 set, else
// 1; type 5 3; type 10 1.5; else 1; halved when the actor's (TLS 92,
// 2700 bytes) s16 +770 is 3 or more (constants 0x82022DC0 0.5,
// 0x820221FC 1, 0x820242D8 2, 0x8202A1A4 4, 0x820242D4 3, 0x82026484
// 1.5). Neither handle is checked (name unconfirmed).
H3_REPLACE_INT(820D1370, actor_object_delay_ticks, {
    constexpr uint32_t kHalf = 0x82022DC0, kOne = 0x820221FC, kTwo = 0x820242D8, kFour = 0x8202A1A4;
    constexpr uint32_t kThree = 0x820242D4, kOneAndHalf = 0x82026484;
    constexpr uint32_t kTlsActors = 92, kActorBytes = 2700, kTlsGameTime = 188;
    uint32_t actor = objects::Load32(objects::TlsSlot(ctx, kTlsActors) + 68) + (ctx.r3.u32 & 0xFFFF) * kActorBytes;
    uint32_t header = objects::Load32(objects::TlsSlot(ctx, objects::kTlsObjects) + 68) + (ctx.r4.u32 & 0xFFFF) * 16;
    uint32_t shift = objects::Load8(header + 3) & 63u;  // slw: 32-63 give 0
    uint32_t bit = shift < 32 ? 1u << shift : 0u;
    uint32_t seconds = kOne;
    if (bit & 4099)
    {
        uint32_t data = objects::Load32(header + 12);
        if (objects::Load32(data + 364) != objects::kNone)
            seconds = kTwo;
        else if (objects::Load32(data + 380) != objects::kNone)
            seconds = kFour;
    }
    else if (bit & 0x20)
        seconds = kThree;
    else if (bit & 0x400)
        seconds = kOneAndHalf;
    double value = double(objects::LoadFloat(seconds));
    double half = double(objects::LoadFloat(kHalf));
    if (objects::LoadS16(actor + 770) >= 3)
        value = objects::Single(value * half);
    double ticks = objects::Single(double(objects::LoadS16(objects::TlsSlot(ctx, kTlsGameTime) + 4)));
    return uint32_t(objects::TruncateToInt32(objects::Single(ticks * value + half)));
})

#endif
