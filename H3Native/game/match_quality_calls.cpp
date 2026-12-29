// How good a match would be: how well the teams fit each other, from the skills of their players.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_network.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(820B5108, game_exp);  // exp
H3_GAME_FUNCTION(823CAC90, bit_vector16_first_set_4524);
H3_GAME_FUNCTION(823CACE0, bit_vector16_next_set_4524);

namespace
{
using namespace h3::native::objects::call_helpers;
using namespace h3::native::vars;
namespace ppc = h3::native::cseries::ppc;
using ppc::LoadDouble;
using h3::native::Call;
using h3::native::GuestFrame;
using h3::native::objects::Load32;
using h3::native::objects::Single;
}  // namespace

// Works out how even a match would be, with Microsoft's TrueSkill. The skill of a player is not one number but a guess ("about 25") and how
// unsure that guess is ("give or take 8"). The quality of a match is the chance of a draw, compared with the best possible chance; it is
// large when the teams are about equally good and their skills are well known.
//   In:  r3 members {.., +4524 (short) one bit for each member that is there, .., +4736 the first member; 312 bytes each: {the skill (float),
//        how unsure it is (float), .., +56 the team}}
//   Out: r3 = 1 to 100, for those two teams that fit worst; 100 if there is only one team
// (name unconfirmed)
H3_REPLACE_INT(8257BEA0, match_get_quality, {
    constexpr uint32_t kSkillWidth = 484;  // how much luck there is in one player's game
    constexpr uint32_t kTwice = 0x82058820, kMinusHalf = 0x82058818, kHundred = 0x82022BA4;
    constexpr uint32_t kMembers = 4736, kMemberSize = 312, kSkill = 0, kUnsure = 4, kTeam = 56;
    constexpr uint32_t kMostTeams = 16;
    const uint32_t members = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 416);
    const double width = Real(Load32(kOnlineSettings) + kSkillWidth), luck = Single(Single(width * width) * Real(kTwice));

    // Add up for each team: how many players, their skills, and the squares of how unsure those are
    struct Team
    {
        uint32_t name;
        double players, skill, unsure;
    };
    Team teams[kMostTeams] = {};
    uint32_t teamCount = 0;
    for (uint32_t i = Call(ctx, base, bit_vector16_first_set_4524, members); i != kNone; i = Call(ctx, base, bit_vector16_next_set_4524,
        members, i))
    {
        const uint32_t member = members + kMembers + i * kMemberSize;
        uint32_t t = 0;
        while (t < teamCount && teams[t].name != Load32(member + kTeam))
            ++t;
        if (t == kMostTeams)
            break;  // can't happen: a match has 16 players at most
        if (t == teamCount)
            teams[teamCount++].name = Load32(member + kTeam);
        Team& team = teams[t];
        const double unsure = Real(member + kUnsure);
        team.players = Single(team.players + Real(kOne));
        team.skill = Single(team.skill + Real(member + kSkill));
        team.unsure = Single(unsure * unsure + team.unsure);
    }

    int32_t worst = 100;
    for (uint32_t a = 0; a + 1 < teamCount; ++a)
        for (uint32_t b = a + 1; b < teamCount; ++b)
        {
            // TrueSkill: sqrt(luck / all) * e to the power of (-1/2 * difference squared / all)
            const double difference = Single(teams[a].skill - teams[b].skill);
            const double luckOfAll = Single(Single(teams[b].players + teams[a].players) * luck);
            const double all = Single(Single(teams[b].unsure + teams[a].unsure) + luckOfAll);
            ctx.f1.f64 = Single(difference * difference) * LoadDouble(kMinusHalf) / all;
            Call(ctx, base, game_exp);
            const double quality = Single(ctx.f1.f64 * Single(std::sqrt(Single(luckOfAll / all))));
            worst = std::min(worst, int32_t(ppc::Fctiwz(Single(quality * Real(kHundred)))));
        }
    return uint32_t(std::max(worst, 1));
})
