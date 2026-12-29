// match_statistics_layout.h: how the statistics of a match lie in memory, and how the changes to them do that one console sends to another.
#pragma once

#include <cstdint>

namespace h3::native::game::statistics
{
    // Numbers that are kept. Each has 2 bytes: bit 0 = it has changed, the bits above = the number.
    inline constexpr uint32_t kGeneralNumbers = 51;  // "games-played", "kills", "seconds-alive", "king-time-on-hill" ..
    inline constexpr uint32_t kMedalNumbers = 58, kAchievementNumbers = 49;
    inline constexpr uint32_t kDamageNumbers = 5;   // for each kind of weapon: "damage-kills", -deaths, -betrayals, -suicides, -headshots
    inline constexpr uint32_t kAgainstNumbers = 2;  // for each pair of players: "player-vs-player-kills", "player-vs-player-deaths"
    inline constexpr uint32_t kDamageKinds = 61, kDamageSize = 12;
    inline constexpr uint32_t kMost = 16;  // players, teams and consoles in a match

    // The general numbers, with the game's own names (from its table at 0x827450E0). The ones that are missing are called "unused" there
    namespace number
    {
        enum : uint32_t
        {
            kGamesPlayed = 0, kGamesCompleted = 1, kGamesWon = 2, kGamesTied = 3, kRoundsCompleted = 4, kRoundsWon = 5, kInRoundScore = 6,
            kInGameTotalScore = 7, kKills = 8, kAssists = 9, kDeaths = 10, kBetrayals = 11, kSuicides = 12, kMostKillsInARow = 13,
            kSecondsAlive = 14, kCtfFlagScores = 15, kCtfFlagGrabs = 16, kCtfFlagCarrierKills = 17, kCtfFlagReturns = 18,
            kAssaultBombArms = 19, kAssaultBombGrabs = 20, kAssaultBombDisarms = 21, kAssaultBombDetonations = 22,
            kOddballTimeWithBall = 23, kOddballKillsAsCarrier = 25, kOddballBallCarrierKills = 26, kKingTimeOnHill = 27,
            kKingTotalControlTime = 28, kVipTakedowns = 34, kVipKillsAsVip = 35, kVipGuardTime = 36, kVipTimeAsVip = 37,
            kVipLivesAsVip = 38, kJuggernautKills = 39, kJuggernautKillsAsJuggernaut = 40, kJuggernautTotalControlTime = 41,
            kTerritoriesOwned = 44, kTerritoriesCaptures = 45, kTerritoriesOusts = 46, kTerritoriesTimeInTerritory = 47,
            kInfectionZombieKills = 48, kInfectionInfections = 49, kInfectionTimeAsHuman = 50,
        };
    }

    // With one kind of weapon, and of one player against another
    enum DamageNumber : uint32_t { kDamageKills = 0, kDamageDeaths = 1, kDamageBetrayals = 2, kDamageSuicides = 3, kDamageHeadshots = 4 };
    enum AgainstNumber : uint32_t { kAgainstKills = 0, kAgainstDeaths = 1 };

    // The points of a match that is played now are kept elsewhere, 26 numbers for each player. From 8 on they depend on the kind of game
    enum PlayerPoints : uint32_t { kPoints = 0, kPointsOfMatch = 1, kKills = 2, kDeaths = 3, kSuicides = 4, kBetrayals = 5, kAssists = 6 };

    // The statistics themselves, 24,720 bytes. A console keeps its own from kMatchStatistics + 1052 on, and a copy of what each other console knows
    namespace kept
    {
        // {(byte) the match is over, (byte) the next is known, +4 when it began, +8 (byte) the next is known, +12 a number from its end, ..}
        inline constexpr uint32_t kPlayersAt = 16, kPlayerSize = 304;  // who they are; +288 (byte) their place
        inline constexpr uint32_t kTeamsAt = 4880, kTeamSize = 4;      // {(byte) is there, (byte) place, (2 bytes) points}
        // What each player has done: the general numbers, the medals, the achievements, then for each kind of weapon {2 bytes, 5 numbers}
        inline constexpr uint32_t kPlayerNumbersAt = 4944, kPlayerNumbersSize = 1048;
        inline constexpr uint32_t kOwnMedals = 102, kOwnAchievements = 218, kOwnDamage = 316;
        inline constexpr uint32_t kPairsAt = 21712, kPairSize = 4;              // who has killed whom how often: 16 rows with 16 pairs
        inline constexpr uint32_t kTeamNumbersAt = 22736, kTeamNumbersSize = 102;  // the general numbers of each team
        inline constexpr uint32_t kConsolesAt = 24368, kConsoleSize = 22;          // the consoles that take part
    }

    // The changes (match_statistics_make_changes fills them). "hasChanged" is always a byte: 0 = nothing follows.
    //   +0      hasChanged, +4 when the match began
    //   +8      hasChanged, +12 what kind of match it is
    //   +16     (byte) it is over
    //   +24     16 players, 312 bytes each
    //   +5016   16 teams, 6 bytes each
    //   +5112   the numbers of 16 players, 1054 bytes each
    //   +21976  the numbers of each player against each other player, 6 bytes for each pair
    //   +23512  the numbers of 16 teams, 104 bytes each
    //   +25176  16 consoles, 24 bytes each
    namespace changes
    {
        inline constexpr uint32_t kChangesSize = 25560;
        inline constexpr uint32_t kIsOver = 16, kPlayersAt = 24, kTeamsAt = 5016, kPlayerNumbersAt = 5112, kPairsAt = 21976, kTeamNumbersAt = 23512,
            kConsolesAt = 25176;
        inline constexpr uint32_t kPlayerSize = 312, kTeamSize = 6, kPlayerNumbersSize = 1054, kPairSize = 6, kTeamNumbersSize = 104,
            kConsoleSize = 24;
        // A player and a team: hasChanged, +1 (byte) everything about them follows, not only the first and the last field, then the record.
        // That of a player: {(byte) is there, +1 (byte) which controller, +2 their number, 8 bytes, +16 what is known about them, +216 what they
        // have chosen, +288 (byte) .., +300 two bytes}
        inline constexpr uint32_t kRecord = 8, kTeamRecord = 2, kConsoleRecord = 2;
        // The numbers of a player: hasChanged, then the groups, each with a hasChanged of its own in front of it. Pairs and teams have only the one
        inline constexpr uint32_t kOwnGeneral = 1, kOwnMedals = 104, kOwnAchievements = 222, kOwnDamage = 322;
    }
}
