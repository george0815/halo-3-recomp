// The game's own variables: the rules of the multiplayer games, points and statistics.
// One name for each variable, used by all natives. The value is the variable's address in the game's memory: Load32(kName) reads it.
//
// Comments: "+4" is the place of something in the variable (4 bytes behind its beginning), {a, b, .., +8 c} what lies there one after the
// other. "In it" means: a part of the variable above, with a name of its own because functions use its address directly.
// "(name unconfirmed)": we aren't sure what it is.

#pragma once

#include <cstdint>

namespace h3::native::vars
{
    inline constexpr uint32_t kGameEngines = 0x827C5F00;  // for each kind of multiplayer game, 1 to 10, its object with functions

    // when a friend was last killed at this console; later: when the count of that last went down by one
    inline constexpr uint32_t kLastBetrayal = 0x827E86CC;
    inline constexpr uint32_t kLastBooting = 0x827E86D0;  // when somebody was last thrown out; later: when the count of that last went down by one
    inline constexpr uint32_t kBetrayalCountdown = 0x827E86D4;  // when those two counts were looked at last
    // when the question was closed without throwing anybody out; forgotten after 10 seconds
    inline constexpr uint32_t kBootQuestionTime = 0x827E86D8;
    inline constexpr uint32_t kBootIsAsked = 0x827E86DC;  // (bytes) for each user: the question is open
    // the points of the whole campaign: {the time in ticks, .., +28 those of each player, 24 bytes each}
    inline constexpr uint32_t kCampaignTotalPoints = 0x827E8720;
    inline constexpr uint32_t kCampaignHasPoints = 0x827E8724;  // (byte) 1 while a level with points runs

    inline constexpr uint32_t kResultsToSort = 0x827EA8E4;  // the results that are being sorted

    inline constexpr uint32_t kAchievementTask = 0x82808684;  // the console's work of getting the list of achievements, or 0
    inline constexpr uint32_t kAchievementsAreNew = 0x8280868C;  // (bytes) for each user: their list has just come
    inline constexpr uint32_t kAchievementPoints = 0x828086B8;  // how many points each achievement is worth

    inline constexpr uint32_t kUserMedals = 0x8281BCA0;  // for each user what is noted about them (profile, medals)

    // (byte) 1 while the numbers of a match are kept; +4 how many events, +8 the time, +12 ..
    inline constexpr uint32_t kKeepsStatistics = 0x828C4044;
    inline constexpr uint32_t kStatisticsAreFixed = 0x828C4045;  // (byte) 1 when they don't change any more

    inline constexpr uint32_t kForgeRules = 0x828C426C;  // the rules for building while such a game runs, or 0
    inline constexpr uint32_t kBombRules = 0x828C429C;  // the rules of Assault, or 0 if another kind of match runs
    inline constexpr uint32_t kFlagRules = 0x828C43BC;  // the settings of capture the flag while such a match runs, or 0
    inline constexpr uint32_t kOddballRules = 0x828C43C4;  // the same of oddball
    inline constexpr uint32_t kKingRules = 0x828C43C8;  // the same of king of the hill
    inline constexpr uint32_t kJuggernautRules = 0x828C43D0;  // the same of juggernaut
    inline constexpr uint32_t kTerritoryRules = 0x828C43D4;  // the same of territories

    // the levels that couldn't be copied to the hard disk: 8 entries of 264 bytes, each begins with the name
    inline constexpr uint32_t kLevelsNotCopied = 0x829DB9C0;

    // for each user 16 bytes, what they have been told about their rank: {the milestone, the rank, its grade, (byte) that is known}; then the
    // messages about new ones
    inline constexpr uint32_t kUserRanks = 0x829E7E60;

    // the statistics of the match: (byte) 1 when there are any; {.., +96 (byte) who won is known, +112 the rules, 612 bytes, .., +1072 the 16
    // players, 304 bytes each, ..}
    inline constexpr uint32_t kMatchStatistics = 0x82A33F80;
    inline constexpr uint32_t kStatisticsAreDone = 0x82A33F81;  // in it (byte): 1 when they are complete
    inline constexpr uint32_t kStatisticsAreBroken = 0x82A33F82;  // in it (byte): 1 if they can't be used
    inline constexpr uint32_t kStatisticsRules = 0x82A33FF0;  // in it: the rules of the match, 612 bytes

    inline constexpr uint32_t kStatisticsHasPlaces = 0x82A3439C;  // in it (byte): 1 when the places are known
    inline constexpr uint32_t kStatisticsStart = 0x82A343A0;  // in it: when the match began
    inline constexpr uint32_t kStatisticsAreValid = 0x82A343A4;  // in it (byte): 1 if they can be shown
    inline constexpr uint32_t kStatisticsEnd = 0x82A343A8;  // in it: a number that is written when the match ends (name unconfirmed)
    // in it: the 16 players, 304 bytes each: {(byte) is there, +1 (byte) which console, +2 their number, +16 name and armor, ..,
    // +288 (byte) their place}
    inline constexpr uint32_t kStatisticsPlayers = 0x82A343B0;
    inline constexpr uint32_t kStatisticsPlayerConsole = 0x82A343B1;  // in it (byte): which console they are at
    inline constexpr uint32_t kStatisticsPlayerNumber = 0x82A343B2;  // in it: their number
    inline constexpr uint32_t kStatisticsPlayerLook = 0x82A343C0;  // in it: their name and armor
    inline constexpr uint32_t kStatisticsPlayerPlace = 0x82A344D0;  // in it (byte): their place

    inline constexpr uint32_t kStatisticsTeams = 0x82A356B0;  // in it: the 16 teams, 4 bytes each: {(byte) is there, (byte) place, (2 bytes) points}
    inline constexpr uint32_t kStatisticsTeamPlace = 0x82A356B1;  // in it (byte): a team's place
    inline constexpr uint32_t kStatisticsTeamPoints = 0x82A356B2;  // in it (2 bytes): its points
    // in it: what each player has done, 1,048 bytes each: 2 bytes for each kind of number, bit 0 = it has changed
    inline constexpr uint32_t kStatisticsCounts = 0x82A356F0;
    inline constexpr uint32_t kStatisticsBestSpree = 0x82A3570A;  // in it (2 bytes): number 13, the most kills without dying
    inline constexpr uint32_t kStatisticsMedals = 0x82A35756;  // in it (2 bytes): how often they got each medal

    inline constexpr uint32_t kStatisticsKillTable = 0x82A39870;  // in it: who has killed whom how often, 4 bytes for each pair

    inline constexpr uint32_t kStatisticsTeamCounts = 0x82A39C70;  // in it: the same numbers for each team, 102 bytes each

    // in it: the 16 consoles that took part, 22 bytes each: {the address, .., +8 (byte) .., +9 (byte) it was there}
    inline constexpr uint32_t kStatisticsConsoles = 0x82A42F70;

    inline constexpr uint32_t kLeadersNoted = 0x82F03BE0;  // who leads: four texts of 128 bytes about it, each with the time it was made at
}
