// Getting ready to look for a way: what the search has to know about the actor.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/way_links.h"

#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kCosineOf18 = 0x8202215C;  // 0.95: the cosine of 18 degrees
    constexpr uint32_t kCosineOf30 = 0x82022160;  // 0.866: the cosine of 30 degrees
}

// Fills in the part of a search for a way that is about the actor.
//   In:  r3 actor; r4 goal, or 0; r5 direction in which it looks, or 0; r6 which axis is up; r7 1 it points up; r8 search {+0 from, +16 the
//        settings of the search, +20 what it can do about obstacles (see types/way_links.h), +40 the way's direction}
//   Out: r3 = 168 (a leftover)
// (name unconfirmed)
H3_REPLACE_INT(820C7D90, actor_path_request_set_actor, {
    const uint32_t actor = ctx.r3.u32, goal = ctx.r4.u32, looks = ctx.r5.u32, up = ctx.r6.u32, pointsUp = ctx.r7.u32, search = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t mind = Actor(ctx, actor), unit = Data(ctx, Load32(mind + 20));
    if (Load8(unit + 154) == 0)
    {
        // It is a biped: note it. On its own feet and on ordinary ground (z is up) it matters between which heights the way goes
        Store32(search + 24, unit);
        if (Load32(unit + 16) == kNone && Signed16(up) == 2 && True(pointsUp) && goal != 0)
        {
            // From the lower of both ends to the higher one, plus how high its body can jump
            const double own = Real(search + 8), itsGoal = Real(goal + 8), jump = Real(TagData(Load32(unit)) + 912);
            StoreFloat(search + 76, own > itsGoal ? itsGoal : own);
            StoreFloat(search + 80, Single(jump + (own > itsGoal ? own : itsGoal)));
        }
    }
    if (looks != 0)
    {
        // Does it look nearly in the direction of the way? The cosine of the angle tells: less than 18 degrees, and less than 30
        double cosine = Single(Real(search + 44) * Real(looks + 4));
        cosine = Single(Real(search + 48) * Real(looks + 8) + cosine);
        cosine = Single(Real(search + 40) * Real(looks) + cosine);
        Copy(search + 52, looks, 12);
        // Without this flag of the actor it counts as such in any case
        const bool isAny = (Load32(mind + 1720) & 2) == 0;
        Store8(search + 36, isAny || cosine > Real(kCosineOf18) ? 1 : 0);
        Store8(search + 37, isAny || cosine > Real(kCosineOf30) ? 1 : 0);
    }
    // Is it in a vehicle?
    Store8(search + 64, Load32(mind + 904) != kNone ? 1 : 0);
    // The sizes of the obstacles that it ignores, runs through or leaps over, but only for what it can do
    const uint32_t settings = Load32(search + 16), abilities = Load32(search + 20);
    if (settings != 0)
    {
        if ((abilities & obstacles::kIgnoresSmall) != 0)
            Store16(search + 28, Load16(settings + 14));
        if ((abilities & obstacles::kSmashes) != 0)
            Store16(search + 30, Load16(settings + 16));
        if ((abilities & obstacles::kLeaps) != 0)
        {
            Store16(search + 32, Load16(settings + 18));
            Store16(search + 34, Load16(settings + 20));
        }
    }
    return 168u;
})

#endif
