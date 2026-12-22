// Reads the definitions of characters (brute, marine...), which tell the AI how to behave.
//
// A character's definition consists of many groups of properties (how it moves, how much it can take, how it fights with
// each weapon...). It can leave a group out: then its parent's group counts, that is a more general character's, and so on.
// The game has one small function for each group that goes up from parent to parent until it finds one. Each gives the
// address of the group in the game's memory, or 0 when nobody has it.
//
// These functions read the definitions (“tags”) from the copy that this project has unpacked into C++ structures, not from
// the game's own memory. When our copy can't answer, they let the original function handle it. With H3_CHECK_NATIVE=1 both
// run, and their answers are compared (native.h).
// H3Native/README.md explains how to read these functions; names are guesses.

#include "native.h"
#include "replace.h"
#include "tags/tag_cache.h"

#include <ppc_recomp_shared.h>

#include <optional>
#include <string>

#ifdef H3_HAVE_TAG_LAYOUTS

namespace h3::native::ai
{
    namespace
    {
        namespace host = tags::host;

        // Longer parent chains than this are a loop (the original would spin forever; none exist in the shipped
        // maps).
        constexpr int kMaxParents = 64;

        // The first character in datum's parent chain whose block (selected by member) has elements: its guest
        // address; 0 if none. Nothing if a link isn't in the host cache.
        template <typename Block>
        std::optional<uint32_t> FirstInParentChain(uint32_t datum, Block host::character_struct_definition::*member)
        {
            for (int depth = 0; depth < kMaxParents && datum != host::kNone; depth++)
            {
                const host::character_tag* tag = tags::TagBySlotOf<host::character_tag>(datum & 0xFFFF);
                if (!tag)
                    return std::nullopt;
                const Block& block = tag->character.*member;
                if (block.storedCount > 0)  // the original tests the stored count, signed
                    return block.address;
                datum = tag->character.parent_character.datum;
            }
            return datum == host::kNone ? std::optional<uint32_t>(0) : std::nullopt;
        }

        // The common shape of both replacements.
        template <typename Block>
        void Replace(PPCContext& ctx, uint8_t* base, void (*original)(PPCContext&, uint8_t*), const char* name,
            NativeCheck& checker, Block host::character_struct_definition::*member)
        {
            static_cast<void>(base);
            // A setting can turn our version off
            if (UseOriginal(name))
            {
                original(ctx, base);
                return;
            }
            uint32_t datum = ctx.r3.u32;
            // Look in the character's own definition, and then in the one it is based on, and so on
            std::optional<uint32_t> result = FirstInParentChain(datum, member);
            if (!result)
            {
                // We can't say: the original function does it
                original(ctx, base);
                return;
            }
            if (CheckNative())
            {
                // For testing: run the original too, on a copy of the registers, and compare. Its answer is the one
                // that counts
                PPCContext copy = ctx;
                original(copy, base);
                checker.Compare(copy.r3.u32 == *result, [&] {
                    char text[96];
                    snprintf(text, sizeof(text), "%08X: native %08X, original %08X", datum, *result, copy.r3.u32);
                    return std::string(text);
                });
                result = copy.r3.u32;
            }
            ctx.r3.u64 = *result;
        }
    }
}

// Gives the general things about a character (its rank, for example), from the character itself or the nearest parent that has it.
//   In:  r3 character, or NONE
//   Out: r3 = address, or 0
PPC_FUNC_IMPL(__imp__sub_820ADCF0);
static h3::native::Registration h3_registration_820ADCF0(0x820ADCF0, "character_get_general_properties");
PPC_FUNC(sub_820ADCF0)
{
    static h3::native::NativeCheck checker("character_get_general_properties");
    h3::native::ai::Replace(ctx, base, __imp__sub_820ADCF0, "character_get_general_properties", checker,
        &h3::native::tags::host::character_struct_definition::general_properties);
}

// Gives how a character moves, from the character itself or the nearest parent that has it.
//   In:  r3 character, or NONE
//   Out: r3 = address, or 0
PPC_FUNC_IMPL(__imp__sub_820AE150);
static h3::native::Registration h3_registration_820AE150(0x820AE150, "character_get_movement_properties");
PPC_FUNC(sub_820AE150)
{
    static h3::native::NativeCheck checker("character_get_movement_properties");
    h3::native::ai::Replace(ctx, base, __imp__sub_820AE150, "character_get_movement_properties", checker,
        &h3::native::tags::host::character_struct_definition::movement_properties);
}

#endif

#ifdef H3_HAVE_TAG_LAYOUTS
// Gives how much a character can take: its health and shield, from the character itself or the nearest parent that has it.
//   In:  r3 character, or NONE
//   Out: r3 = address, or 0
PPC_FUNC_IMPL(__imp__sub_820E9A90);
static h3::native::Registration h3_registration_820E9A90(0x820E9A90, "character_get_vitality_properties");
PPC_FUNC(sub_820E9A90)
{
    static h3::native::NativeCheck checker("character_get_vitality_properties");
    h3::native::ai::Replace(ctx, base, __imp__sub_820E9A90, "character_get_vitality_properties", checker,
        &h3::native::tags::host::character_struct_definition::vitality_properties);
}

// Gives into what a character can change (the forms of the Flood), from the character itself or the nearest parent that has it.
//   In:  r3 character, or NONE
//   Out: r3 = address, or 0
PPC_FUNC_IMPL(__imp__sub_82518ED8);
static h3::native::Registration h3_registration_82518ED8(0x82518ED8, "character_get_morph_properties");
PPC_FUNC(sub_82518ED8)
{
    static h3::native::NativeCheck checker("character_get_morph_properties");
    h3::native::ai::Replace(ctx, base, __imp__sub_82518ED8, "character_get_morph_properties", checker,
        &h3::native::tags::host::character_struct_definition::morph_properties);
}
#endif

#ifdef H3_HAVE_TAG_LAYOUTS
namespace
{
    namespace host = h3::native::tags::host;
    constexpr uint32_t kCharacterWeaponBytes = 0xE0;
}

// Gives how a character uses a certain weapon.
//   In:  r3 character; r4 weapon definition
//   Out: r3 = address (224 bytes), or 0
// (name unconfirmed)
H3_REPLACE_INT(820C0430, character_get_weapon_properties, {
    uint32_t datum = ctx.r3.u32;
    uint32_t weapon = ctx.r4.u32;
    // From parent to parent
    for (int depth = 0; depth < 64 && datum != host::kNone; depth++)
    {
        const host::character_tag* tag = h3::native::tags::TagBySlotOf<host::character_tag>(datum & 0xFFFF);
        if (!tag)
            return std::nullopt;
        const auto& weapons = tag->character.weapons_properties;
        if (weapons.storedCount > weapons.count)
            return std::nullopt;
        // Does this one say something about the weapon?
        for (int32_t i = 0; i < weapons.count; i++)
            if (weapons[i].weapon.datum == weapon)
                return weapons.address + uint32_t(i) * kCharacterWeaponBytes;
        datum = tag->character.parent_character.datum;
    }
    return datum == host::kNone ? std::optional<uint32_t>(0u) : std::nullopt;
})
#endif

#ifdef H3_HAVE_TAG_LAYOUTS
#include "objects/object_access.h"

namespace
{
    // The actors, 2700 bytes each; +92 which character (definition) it is
    constexpr uint32_t kTlsActors = 92;
    constexpr uint32_t kActorBytes = 2700;
    constexpr uint32_t kActorCharacter = 92;
    constexpr uint32_t kCharacterVehicleBytes = 0xD0;
}

// Gives how an actor uses a certain vehicle.
//   In:  r3 actor {+92 character}; r4 vehicle definition
//   Out: r3 = address (208 bytes), or 0
// (name unconfirmed)
H3_REPLACE_INT(820B6668, actor_get_vehicle_properties, {
    uint32_t actor = h3::native::objects::DataArrayElement(ctx, kTlsActors, ctx.r3.u32, kActorBytes);
    uint32_t datum = h3::native::objects::Load32(actor + kActorCharacter);
    uint32_t vehicle = ctx.r4.u32;
    // From parent to parent
    for (int depth = 0; depth < 64 && datum != host::kNone; depth++)
    {
        const host::character_tag* tag = h3::native::tags::TagBySlotOf<host::character_tag>(datum & 0xFFFF);
        if (!tag)
            return std::nullopt;
        const auto& vehicles = tag->character.vehicle_properties;
        if (vehicles.storedCount > vehicles.count)
            return std::nullopt;
        // The original counts with a 16-bit index: fine for any real block.
        // Does this one say something about the vehicle?
        for (int32_t i = 0; i < vehicles.count; i++)
            if (vehicles[i].unit.datum == vehicle)
                return vehicles.address + uint32_t(i) * kCharacterVehicleBytes;
        datum = tag->character.parent_character.datum;
    }
    return datum == host::kNone ? std::optional<uint32_t>(0u) : std::nullopt;
})
#endif
