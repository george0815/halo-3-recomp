// How fast projectiles fly. Those shot by the AI are slower in the easier difficulties, so that one can dodge them.
//
// These functions read the definitions (“tags”) from the copy that this project has unpacked into C++ structures.
// When our copy can't answer, they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "tags/tag_cache.h"

H3_GAME_FUNCTION(820C0AA8, projectile_get_ai_velocity_scale);

namespace
{
    namespace host = h3::native::tags::host;
    namespace objects = h3::native::objects;
    // Read-only reals the original loads (0, 1 and the heroic blend, 0.5 presumably).
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealHeroicBlend = 0x82022DC0;  // 0.5
    // The game's globals: +16 is 1 in the campaign, +332 how difficult it is
    constexpr uint32_t kGameGlobalsMode = 16;
    constexpr uint32_t kGameGlobalsDifficulty = 332;
}

// Gives the factor for the speed of a projectile that is shot by the AI.
//   In:  r3 definition
//   Out: f1 = 1 for full speed
// (name unconfirmed)
H3_REPLACE_FLOAT(820C0AA8, projectile_get_ai_velocity_scale, {
    const host::projectile_tag* tag = h3::native::tags::TagBySlotOf<host::projectile_tag>(ctx.r3.u32 & 0xFFFF);
    if (!tag)
        return std::nullopt;
    float zero = objects::LoadFloat(kRealZero);
    float one = objects::LoadFloat(kRealOne);
    float normal = tag->projectile.ai_velocity_scale_normal;
    float legendary = tag->projectile.ai_velocity_scale_legendary;
    // The definition doesn't say anything
    if (!(normal > zero) && !(legendary > zero))
        return one;
    if (!(normal > zero))
        normal = one;
    if (!(legendary > zero))
        legendary = one;
    uint32_t globals = objects::TlsSlot(ctx, h3::native::game::tls::kGameGlobals);
    // Only the campaign has difficulties: 0 easy, 1 normal, 2 heroic, 3 legendary
    int32_t difficulty = 1;
    if (int32_t(objects::Load32(globals + kGameGlobalsMode)) == 1)
        difficulty = objects::LoadS16(globals + kGameGlobalsDifficulty);
    if (difficulty <= 1)
        return normal;
    if (difficulty >= 3)
        return legendary;
    // Heroic is halfway between normal and legendary
    float step = float(double(int64_t(difficulty - 1)));
    float range = (legendary - normal) * step;
    return float(double(range) * double(objects::LoadFloat(kRealHeroicBlend)) + double(normal));
})

// Gives how long a projectile shot by the AI needs for a way: the AI aims at where its target will be by then.
//   In:  r3 definition; f1 how far
//   Out: f1 = seconds, or 0 when it doesn't move
// (name unconfirmed)
H3_REPLACE_FLOAT(82340AB8, projectile_get_travel_time, {
    const host::projectile_tag* tag = h3::native::tags::TagBySlotOf<host::projectile_tag>(ctx.r3.u32 & 0xFFFF);
    if (!tag)
        return std::nullopt;
    float distance = float(ctx.f1.f64);
    h3::native::Call(ctx, base, projectile_get_ai_velocity_scale, ctx.r3.u32);
    float speed = float(ctx.f1.f64) * tag->projectile.initial_velocity;
    float zero = objects::LoadFloat(kRealZero);
    // Dividing by 0 isn't possible
    if (!(speed > zero))
        return zero;
    return distance / speed;
})

#endif
