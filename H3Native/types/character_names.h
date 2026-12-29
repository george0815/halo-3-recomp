// The kinds of characters and the teams of the campaign, with the game's own names. The lists are in the executable, at 8272FB00 and 82745CF0
// (tools/re/name_tables.py reads them).
#pragma once

#include <cstdint>

namespace h3::native::characters
{
    // The kind of an actor: 2 bytes at +4 of its record
    enum : uint32_t
    {
        kElite = 0,
        kJackal = 1,
        kGrunt = 2,
        kHunter = 3,
        kEngineer = 4,
        kAssassin = 5,
        kPlayer = 6,
        kMarine = 7,
        kCrew = 8,
        kCombatForm = 9,
        kInfectionForm = 10,
        kCarrierForm = 11,
        kMonitor = 12,
        kSentinel = 13,
        kNone = 14,
        kMountedWeapon = 15,
        kBrute = 16,
        kProphet = 17,
        kBugger = 18,
        kJuggernaut = 19,
        kPureFormStealth = 20,
        kPureFormTank = 21,
        kPureFormRanged = 22,
        kScarab = 23,
        kGuardian = 24,
    };
}  // namespace h3::native::characters

namespace h3::native::campaign_teams
{
    // The team of a squad (1 byte at +122) or of an actor (2 bytes at +32). In matches the teams are only numbers, 0 to 7
    enum : uint32_t
    {
        kDefault = 0,
        kPlayer = 1,
        kHuman = 2,
        kCovenant = 3,
        kFlood = 4,
        kSentinel = 5,
        kHeretic = 6,
        kProphet = 7,
        kGuilty = 8,
    };
}  // namespace h3::native::campaign_teams
