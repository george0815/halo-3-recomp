// The news of a match, such as "Red has taken the flag": texts, voices and medals that tell the players what has happened. game_event_send sends
// one to all consoles, and each of them works out for its own players what it says to them (game_event_find_text).
//
// Send() below fills one in and sends it. A piece of news has 48 bytes:
//   +0   the kind of game that it belongs to, see Kind
//   +4   which of the news of this kind, see the lists below
//   +8   its number, 0 to 63 (game_event_send sets it)
//   +12  the only player who hears it, or NONE for everybody whom it concerns
//   +16  the player who has caused it, or NONE; +20 their team
//   +24  the player to whom it was done, or NONE; +28 their team
//   +32  0 in all news so far
//   +36  (2 bytes) which territory, or NONE
// What the words from +40 on are for isn't known.
//
// The names come from the game's own names for the texts that belong to the news (the tag "multiplayer globals").
#pragma once

#include "objects/call_helpers.h"

#include <cstdint>

PPC_EXTERN_FUNC(sub_8224FC40);  // game_event_send

namespace h3::native::game::match_news
{
    constexpr uint32_t kPlayer = 16, kTeam = 20, kOtherPlayer = 24, kOtherTeam = 28;  // offsets

    // The kinds of news. Most belong to one kind of match
    enum Kind : uint32_t
    {
        kAnyGame = 0,
        kMedals = 1,
        kSlayer = 2,
        kFlags = 3,
        kOddball = 4,
        kForge = 5,
        kKing = 6,
        kVip = 7,
        kJuggernaut = 8,
        kTerritories = 9,
        kAssault = 10,
        kInfection = 11
    };

    // kAnyGame
    namespace any
    {
        enum : uint32_t
        {
            kKilled = 0, kKilledThemselves = 1, kKilledFriend = 2, kPlayerWins = 3, kTeamWins = 4, kPlayerHasLeft = 11, kPlayerHasJoined = 12,
            kKilledSomehow = 13, k30MinutesLeft = 14, k15MinutesLeft = 15, k5MinutesLeft = 16, k1MinuteLeft = 17, kGameIsOver = 19,
            kComesBackSoon = 20, kComesBack = 21, kHasTeleported = 22, kTeleporterIsBlocked = 23, kHasChangedTeam = 24, kPlayerIsBack = 25, kPlayerLeads = 26, kTeamLeads = 27, kRoundIsOver = 32,
            k30SecondsLeft = 33, k10SecondsLeft = 34, kKilledByFalling = 35, kKilledByCollision = 36, kKilledByMelee = 37, kSuddenDeath = 38,
            kPlayerWasThrownOut = 39, kFlagCarrierKilled = 40, kBombCarrierKilled = 41, kKilledByStickyGrenade = 42, kKilledBySniper = 43,
            kKilledFromBehind = 44, kVehicleBoarded = 45, kTellsTeam = 46, kKilledByTeleporter = 47, kStoppedLeap = 50, kKilledByDeadPlayer = 51,
            kVehicleHijacked = 52, kAircraftHijacked = 53, kKilledBySpartanLaser = 54, kKilledByFire = 55, kHelpedAsDriver = 56
        };
    }

    // kMedals: what somebody gets a medal for. The last two aren't medals
    namespace medals
    {
        enum : uint32_t
        {
            kExtermination = 0, kPerfection = 1, kDoubleKill = 2, kTenKillsInARow = 10, kSpree5 = 11, kSpree30 = 16, kNoRoomInForge = 55,
            kOutOfObjectsInForge = 56
        };
    }

    // kSlayer
    namespace slayer
    {
        enum : uint32_t { kBegins = 0, kNewTarget = 1 };
    }

    // kFlags (Capture the Flag)
    namespace flags
    {
        enum : uint32_t
        {
            kBegins = 0, kTakenAgain = 1, kTaken = 2, kDropped = 3, kBroughtBack = 4, kIsBack = 5, kCaptured = 6, kNewDefenders = 7, kMayNotScore = 14
        };
    }

    // kOddball
    namespace oddball
    {
        enum : uint32_t
        {
            kBegins = 0, kNewBall = 1, kTaken = 2, kDropped = 3, kIsBack = 4, k10PointsToWin = 6, k25PointsToWin = 7, k50PointsToWin = 8
        };
    }

    // kKing (King of the Hill)
    namespace king
    {
        enum : uint32_t { kBegins = 0, kHillTaken = 1, kHillContested = 2, kHillHasMoved = 4, kHillTakenByTeam = 5, kHillContestedByTeams = 6 };
    }

    // kVip
    namespace vip
    {
        enum : uint32_t { kBegins = 0, kNewVip = 1, kVipKilled = 2, kVipDied = 3, kNewDefenders = 4, kHasArrived = 5, kGoalHasMoved = 6 };
    }

    // kJuggernaut
    namespace juggernaut
    {
        enum : uint32_t { kBegins = 0, kNewJuggernaut = 1, kGoalHasMoved = 2, kJuggernautKilled = 3 };
    }

    // kTerritories
    namespace territories
    {
        enum : uint32_t { kBegins = 0, kTaken = 1, kLost = 2, kIsClosed = 3, kNewDefenders = 4 };
    }

    // kAssault
    namespace assault
    {
        enum : uint32_t
        {
            kBegins = 0, kBombTaken = 1, kBombDropped = 2, kBombBroughtBack = 3, kBombIsBack = 4, kBombExploded = 5, kBombDisarmed = 12, kBombPlanted = 13,
            kNeutralBombIsBack = 17
        };
    }

    // kInfection
    namespace infection
    {
        enum : uint32_t { kBegins = 0, kInfected = 1, kNewZombie = 2, kFirstZombie = 3, kLastHuman = 4 };
    }

    // Everything that a piece of news can say. What isn't given is "nobody"
    struct News
    {
        uint32_t kind = kAnyGame, which = 0;
        uint32_t listener = objects::kNone;                       // only this player hears it
        uint32_t player = objects::kNone, team = objects::kNone;           // who has caused it
        uint32_t otherPlayer = objects::kNone, otherTeam = objects::kNone; // to whom it was done
        uint32_t territory = objects::kNone;
    };

    // Writes a piece of news to 48 bytes of the game's memory
    inline void Fill(uint32_t at, const News& news)
    {
        using namespace objects::call_helpers;
        Store32(at, news.kind);
        Store32(at + 4, news.which);
        Store32(at + 8, objects::kNone);
        Store32(at + 12, news.listener);
        Store32(at + kPlayer, news.player);
        Store32(at + kTeam, news.team);
        Store32(at + kOtherPlayer, news.otherPlayer);
        Store32(at + kOtherTeam, news.otherTeam);
        Store32(at + 32, 0);
        Store16(at + 36, news.territory);
    }

    // Fills in the 48 bytes at `at` (they have to be on the game's stack) and sends them
    inline uint32_t Send(PPCContext& ctx, uint8_t* base, uint32_t at, const News& news)
    {
        Fill(at, news);
        return Call(ctx, base, sub_8224FC40, at);
    }
}
