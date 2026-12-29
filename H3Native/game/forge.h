// Forge: what the state of the match knows about the level that is changed, and what a player who builds can ask the host for.

#pragma once

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"

namespace h3::native::game::forge
{
    // ---- in the state of the match ----
    constexpr uint32_t kMap = 120;  // the changed level itself. What follows is in it, but counted from the beginning of the match's state

    constexpr uint32_t kObjectCount = 372;  // (2 bytes) how many objects the list has
    constexpr uint32_t kMapSetting = 404;
    constexpr uint32_t kMoney = 408, kSpent = 412;
    // The objects, 84 bytes each. The same entry is what map_variant_get_object copies
    constexpr uint32_t kObjects = 424, kObjectSize = 84;
    namespace object
    {
        constexpr uint32_t kBits = 0;       // (2 bytes)
        constexpr uint32_t kHandle = 4;     // the object in the game, or kNone
        constexpr uint32_t kQuota = 12;     // which entry of the quotas is for this kind
        constexpr uint32_t kHangsOn = 52;   // the thing that it hangs on: 4 bytes, 2 bytes, and two times one byte
        constexpr uint32_t kSettings = 60;  // for matches, 24 bytes
    }
    // How many objects of each kind there may be, 12 bytes each
    constexpr uint32_t kQuotas = 54212, kQuotaSize = 12;
    namespace quota
    {
        constexpr uint32_t kTag = 0, kLeast = 4, kMost = 5, kPlaced = 6, kAllowed = 7, kCost = 8;  // (kLeast to kAllowed: a byte each)
    }
    // Other consoles learn about the objects in parts of eight. For each part: how they know it, or kNone if it was never sent
    constexpr uint32_t kSharedParts = 57284, kPartCount = 80;
    constexpr uint32_t kPlayerCount = 16;
    constexpr uint32_t kBuilders = 57748;  // (2 bytes) one bit for each player who builds at the moment
    constexpr uint32_t kHeld = 57752;   // for each of the 16 players: the number of the object that they hold, or kNone
    constexpr uint32_t kReach = 57816;  // for each player: how far away they hold it
    constexpr uint32_t kMiddle = 57880;  // for each player, 12 bytes: where the held object is
    constexpr uint32_t kLookedAt = 58456;  // for each player: the object that they look at, or kNone
    constexpr uint32_t kShownArea = 59576;  // the object whose area is drawn at the moment, or kNone
    constexpr uint32_t kPlacedLast = 59568;  // the tag of the object that was placed last

    // Which part of the state of the match has changed, for engine_state_note_change
    constexpr uint32_t kBuildersHaveChanged = 64, kHeldHasChanged = 128, kMoneyHasChanged = 256, kObjectCountHasChanged = 512,
                       kMapSettingHasChanged = 1024;
    // What has changed about an object, for network_note_map_place_change
    constexpr uint32_t kPlaceHasChanged = 2, kSettingsHaveChanged = 4, kObjectHasChanged = 8;

    inline uint32_t Match(PPCContext& ctx) { return objects::TlsSlot(ctx, tls::kGameEngineGlobals); }

    // Is this a multiplayer match (2) with the rules of Forge (5)?
    inline bool IsRunning(PPCContext& ctx)
    {
        const uint32_t game = objects::TlsSlot(ctx, objects::call_helpers::kGame);
        return objects::Load32(game + 16) == 2 && int16_t(objects::Load32(game + 568)) == 5;
    }

    // The handle of a player by their number, 0 to 15: the mark of the entry in the table above, the number below
    inline uint32_t PlayerHandle(PPCContext& ctx, uint32_t number)
    {
        const uint32_t players = objects::TlsSlot(ctx, objects::call_helpers::kPlayers);
        return uint32_t(objects::Load16(objects::Load32(players + 68) + number * objects::Load32(players + 36))) << 16 | number;
    }

    // Where the number of the object is that a player holds
    inline uint32_t HeldAt(PPCContext& ctx, uint32_t player) { return Match(ctx) + kHeld + (player & 0xFFFF) * 4; }

    // Where it is noted how far away they hold it
    inline uint32_t ReachAt(PPCContext& ctx, uint32_t player) { return Match(ctx) + kReach + (player & 0xFFFF) * 4; }

    // The handle of an object by its number in the list
    inline uint32_t ObjectOf(PPCContext& ctx, uint32_t number)
    {
        return objects::Load32(Match(ctx) + kObjects + number * kObjectSize + object::kHandle);
    }

    // ---- what a player asks the host for: 120 bytes, given to player_ask_host_for_change ----
    namespace request
    {
        constexpr uint32_t kSize = 120;
        enum Kind : uint32_t
        {
            kChangeMode = 0,  // to build or to play
            kHold = 1,
            kLetGo = 2,
            kDelete = 3,
            kSetMapSetting = 4,
            kPlace = 5,
            kSetObject = 6,
            kSetQuota = 7,
        };
        // Its parts. Each kind uses only some of them, the others are 0
        constexpr uint32_t kKind = 0, kPlayer = 4 /* 2 bytes */, kNumber = 8 /* of an object, or a tag */;
        constexpr uint32_t kUnitPlace = 12, kUnitForward = 24, kUnitUp = 36;
        constexpr uint32_t kObjectPlace = 48, kObjectForward = 60, kObjectUp = 72, kSpeed = 84;
        constexpr uint32_t kMapSetting = 88, kLeast = 92, kMost = 93, kBuilds = 94 /* a byte each */, kSettings = 96;

        // Begins a request
        inline void Begin(uint32_t request, Kind kind, uint32_t player)
        {
            objects::call_helpers::SetToZero(request, kSize);
            objects::call_helpers::Store32(request + kKind, kind);
            objects::call_helpers::Store16(request + kPlayer, player);
        }
    }
}
