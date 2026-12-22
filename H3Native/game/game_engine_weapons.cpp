// Multiplayer: things that count as weapons, because one carries them in the hands: the flag, the ball, the bomb.
//
// These functions read the definitions ("tags") from the copy that this project has unpacked into C++ structures, not from
// the game's own memory. When our copy can't answer, they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "memory.h"
#include "objects/object_access.h"
#include "replace.h"
#include "tags/tag_cache.h"

namespace
{
    namespace host = h3::native::tags::host;
    using h3::native::objects::Load32;
    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kWeaponGroup = host::weapon_tag::kGroup;

    // Weapon definition Multiplayer Weapon Type values.
    constexpr int32_t kMultiplayerWeaponCtfFlag = 1;
    constexpr int32_t kMultiplayerWeaponOddballBall = 2;

    // What an object counts as in multiplayer games (flag, ball, bomb...), or nothing when it isn't a weapon
    std::optional<int32_t> MultiplayerWeaponType(const PPCContext& ctx, uint32_t object)
    {
        // The definition says whether it is one of these
        uint32_t definition = h3::native::objects::ObjectDefinition(ctx, object);
        const auto* weapon = h3::native::tags::TagPartBySlot<host::weapon>(definition & 0xFFFF, kWeaponGroup);
        if (!weapon)
            return std::nullopt;
        return int32_t(weapon->multiplayer_weapon_type);
    }
}

// Whether an object is the bomb of the game "Assault".
//   In:  r3 object, or NONE
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8220C620, game_engine_object_is_assault_bomb, {
    constexpr uint32_t kTlsGameGlobals = 128;
    constexpr uint32_t kGameMode = 16;       // s32
    constexpr uint32_t kGameEngine = 568;    // s32 (game options +552)
    constexpr int32_t kModeMultiplayer = 2;
    constexpr int32_t kEngineAssault = 9;
    uint32_t globals = Load32(Load32(ctx.r13.u32) + kTlsGameGlobals);
    // Is this game played now?
    uint32_t engine = int32_t(Load32(globals + kGameMode)) == kModeMultiplayer ? globals + kGameEngine : 0;
    if (int32_t(Load32(engine)) != kEngineAssault)
        return 0u;
    if (ctx.r3.u32 == kNone)
        return 0u;
    std::optional<int32_t> type = MultiplayerWeaponType(ctx, ctx.r3.u32);
    if (!type)
        return std::nullopt;
    // The bomb is marked as a flag
    return uint16_t(*type) == kMultiplayerWeaponCtfFlag ? 1u : 0u;
})

// Whether an object is the ball (skull) of the game "Oddball".
//   In:  r5 object, or NONE
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822E7AD0, game_engine_oddball_object_is_ball, {
    constexpr uint32_t kOddballGlobals = 0x828C43C4;  // the settings of the game "Oddball"
    constexpr uint32_t kFlags = 432;
    // A flag in the game's data
    if (!(Load32(Load32(kOddballGlobals) + kFlags) & 1))
        return 0u;
    if (ctx.r5.u32 == kNone)
        return 0u;
    std::optional<int32_t> type = MultiplayerWeaponType(ctx, ctx.r5.u32);
    if (!type)
        return std::nullopt;
    return *type == kMultiplayerWeaponOddballBall ? 1u : 0u;
})

#endif
