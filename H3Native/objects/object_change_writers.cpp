// Changes to objects that the network has to know about: velocities, aiming, camouflage.
//
// In a network game the host tells the other consoles about every change. object_changed does that, and the functions
// here end with it.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"

#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(823D1FB0, shared_object_note_change);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kLeastFade = 0x82022838;  // 0.05
    constexpr uint32_t kRealFour = 0x8202A1A4;  // 4.0
    constexpr uint32_t kRealMinusOne = 0x82032938;  // -1.0
    constexpr uint32_t kVisibilityRate = 0x820008D8;  // 0.3333333

    constexpr uint32_t kCamouflageHasChanged = 0x8000000;  // what happened to an object, for object_changed: one bit for each

    // How long a tick is, in seconds
    double TickLength(const PPCContext& ctx)
    {
        return Real(TlsSlot(ctx, tls::kGameTimeGlobals) + 8);
    }
}

// Tells the other consoles of a network game that something about an object has changed. Without such a game, or in a film, it does nothing.
//   In:  r3 object {+208 its place in the network's list, or NONE}; r4 what, one bit for each kind of change
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820A8988, object_changed, {
    const uint32_t object = ctx.r3.u32, what = ctx.r4.u32;
    constexpr uint32_t kDecides = 5, kSharedBytes = 16;  // the kind of game in which this console decides, and others watch
    GuestFrame frame(ctx, base, 16);
    if (Load8(TlsSlot(ctx, tls::kGameGlobals) + 20) != kDecides)
        return object;
    const uint32_t isFilm = Call(ctx, base, game_is_playback);
    if (True(isFilm))
        return isFilm;
    // Does the network know this object {.., +4 its number there}?
    const uint32_t place = Load32(Data(ctx, object) + 208);
    if (place == kNone)
        return isFilm;
    const uint32_t shared = Load32(TlsElement(ctx, tls::kNetworkEntities, place, kSharedBytes) + 4);
    return shared != kNone ? Call(ctx, base, shared_object_note_change, shared, object, what) : kNone;
})

// Sets how fast an object moves and turns.
//   In:  r3 object {+120, +132}; r4 velocity, or 0; r5 how it turns, or 0; r6 1 to not tell the network
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82318C60, object_set_velocities, {
    const uint32_t object = ctx.r3.u32, velocity = ctx.r4.u32, turning = ctx.r5.u32, isQuiet = ctx.r6.u32;
    constexpr uint32_t kVelocityHasChanged = 0x10, kTurningHasChanged = 0x20;
    const uint32_t data = Data(ctx, object);
    if (velocity != 0)
        Copy(data + 120, velocity, 12);
    if (turning != 0)
        Copy(data + 132, turning, 12);
    // Tell the others in a network game what has changed, if anything has
    const uint32_t what = (velocity != 0 ? kVelocityHasChanged : 0) | (turning != 0 ? kTurningHasChanged : 0);
    return True(isQuiet) || what == 0 ? object : Call(ctx, base, object_changed, object, what);
})

// Sets the vector at +192 of an object. What it stands for isn't certain.
//   In:  r3 object {+154 type}; r4 vector; r5 1 to do it in any case, without telling the network
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820F53B0, object_set_vector_192, {
    const uint32_t object = ctx.r3.u32, vector = ctx.r4.u32, isForced = ctx.r5.u32;
    constexpr uint32_t kProjectiles = 1u << 5, kKeepsIt = 4, kVectorHasChanged = 0x400;
    const uint32_t data = Data(ctx, object);
    // Not for a projectile, or when the definition {+2 flags} forbids it
    const bool may = (ShiftBit(Load8(data + 154)) & kProjectiles) == 0 && (Load16(TagData(Load32(data)) + 2) & kKeepsIt) == 0;
    if (!True(isForced) && !may)
        return object;
    Copy(data + 192, vector, 12);
    return True(isForced) ? object : Call(ctx, base, object_changed, object, kVectorHasChanged);
})

// Sets a unit's two directions at +412 and +448 (where it wants to aim and look).
//   In:  r3 unit; r4 the first; r5 the second
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820D8058, unit_set_aiming_and_looking, {
    const uint32_t unit = ctx.r3.u32, aiming = ctx.r4.u32, looking = ctx.r5.u32;
    constexpr uint32_t kDirectionsHaveChanged = 0x10000;
    const uint32_t data = Data(ctx, unit);
    Copy(data + 412, aiming, 12);
    Copy(data + 448, looking, 12);
    return Call(ctx, base, object_changed, unit, kDirectionsHaveChanged);
})

// Makes an invisible unit show a little: when it shoots or is hit.
//   In:  r3 unit {+372 flags, +856 how invisible it is, +868 how fast that changes}; f1 by how much; f2 seconds, 0 for the standard
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8232DBB8, unit_fade_reduce, {
    const uint32_t unit = ctx.r3.u32;
    constexpr uint32_t kIsOn = 8;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t data = Data(ctx, unit);
    // The standard is 4 seconds; at least one tick
    const double wanted = ctx.f2.f64 == Real(kZero) ? Real(kRealFour) : ctx.f2.f64, seconds = wanted > TickLength(ctx) ? wanted : TickLength(ctx);
    // How much of it comes back in one second. It doesn't get faster than it is already
    const double perSecond = Single(Real(kOne) / seconds), before = Real(data + 868);
    StoreFloat(data + 868, perSecond > before ? before : perSecond);
    // While the camouflage is on, a little of it stays
    double level = Single(Real(data + 856) - ctx.f1.f64);
    if ((Load32(data + 372) & kIsOn) != 0 && level < Real(kLeastFade))
        level = Real(kLeastFade);
    StoreFloat(data + 856, level);
    return Call(ctx, base, object_changed, unit, kCamouflageHasChanged);
})

// Ends a unit's camouflage: it becomes visible in some seconds.
//   In:  r3 unit {+372 flags, +868 how much changes in a second}; f1 seconds
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8232DB50, unit_fade_restart, {
    const uint32_t unit = ctx.r3.u32;
    constexpr uint32_t kIsOn = 8, kIsShown = 0x10;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t data = Data(ctx, unit);
    Store32(data + 372, Load32(data + 372) & ~(kIsOn | kIsShown));
    // At least one tick
    const double seconds = ctx.f1.f64 > TickLength(ctx) ? ctx.f1.f64 : TickLength(ctx);
    StoreFloat(data + 868, Single(Real(kOne) / seconds));
    return Call(ctx, base, object_changed, unit, kCamouflageHasChanged);
})

// Counts something a unit does (0 to 15, then from the start), so that the other consoles see that it has happened again.
//   In:  r3 unit {+600 and +604 the number}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8232A6B0, unit_action_counter_advance, {
    const uint32_t unit = ctx.r3.u32;
    constexpr uint32_t kCounterHasChanged = 0x20000;
    // Not when another console decides that
    if (Load8(TlsSlot(ctx, tls::kGameGlobals) + 20) == simulation::kClient)
        return unit;
    const uint32_t data = Data(ctx, unit), next = (Load16(data + 600) + 1u) & 15;
    Store16(data + 600, next);
    Store16(data + 604, next);
    return Call(ctx, base, object_changed, unit, kCounterHasChanged);
})

// Lets a unit's camouflage come and go, a little each tick.
//   In:  r3 unit {+372 flags: 8 it is on, 0x10 the effect is shown, +856 how invisible it is, +860 how invisible it shall be, +864 how much of
//          the effect is shown, +868 how much +856 changes in a second}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82323BC8, unit_fade_update, {
    const uint32_t unit = ctx.r3.u32;
    constexpr uint32_t kIsOn = 8, kIsShown = 0x10;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t data = Data(ctx, unit);
    const double level = Real(data + 856), change = Real(data + 868);
    double wanted = Real(kZero), next;
    bool isThere;
    if ((Load32(data + 372) & kIsOn) != 0)
    {
        // It is on: go toward the wanted number, up or down
        wanted = Real(data + 860);
        const bool isUp = level < wanted;
        next = Single(Single(TickLength(ctx) * change) * Real(isUp ? kOne : kRealMinusOne) + level);
        isThere = isUp ? next > wanted : next < wanted;
    }
    else
    {
        // It is off: go down to 0
        next = Single(-(TickLength(ctx) * change - level));
        isThere = next < wanted;
    }
    // Don't go past it. The other consoles have to know that it is there
    StoreFloat(data + 856, isThere ? wanted : next);
    const uint32_t left = isThere ? Call(ctx, base, object_changed, unit, kCamouflageHasChanged) : unit;
    // The effect that is shown follows in the same way, up to 1 or down to 0
    double shown = Real(data + 864);
    if ((Load32(data + 372) & kIsShown) != 0)
    {
        shown = Single(TickLength(ctx) * Real(kVisibilityRate) + shown);
        shown = shown > Real(kOne) ? Real(kOne) : shown;
    }
    else
    {
        shown = Single(-(TickLength(ctx) * Real(kVisibilityRate) - shown));
        shown = shown < Real(kZero) ? Real(kZero) : shown;
    }
    StoreFloat(data + 864, shown);
    return left;
})
