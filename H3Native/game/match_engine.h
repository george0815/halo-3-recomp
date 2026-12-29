// The kind of match that is played (Slayer, Oddball, Capture the Flag and so on), and its rules. Each of the ten kinds is an object with functions of its own.
// The game asks them for everything that differs between the kinds: who gets points, when a round is over, what the marks over the players look
// like.
#pragma once

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "types/variables_matches.h"

#include <cstdint>

namespace h3::native::game
{
    // The object of the kind that is played now, or 0 without a match
    inline uint32_t EngineOfMatch(const PPCContext& ctx)
    {
        constexpr uint32_t kKind = 81228, kKinds = 10;  // in the state of the match: which kind, 1 to 10
        const uint32_t kind = objects::Load32(objects::TlsSlot(ctx, tls::kGameEngineGlobals) + kKind);
        return kind >= 1 && kind <= kKinds ? objects::Load32(vars::kGameEngines + kind * 4) : 0;
    }

    // The rules of the match {+0 which kind, +4 an object with functions of its own, .., +262 teams, ..}, or 0 if this is no match
    inline uint32_t RulesOfMatch(const PPCContext& ctx)
    {
        constexpr uint32_t kKindOfGame = 16, kMatch = 2, kRules = 568;  // (1 is the campaign, 3 the main menu)
        const uint32_t game = objects::TlsSlot(ctx, tls::kGameGlobals);
        return objects::Load32(game + kKindOfGame) == kMatch ? game + kRules : 0;
    }
}
