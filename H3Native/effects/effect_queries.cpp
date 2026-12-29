// Effects as a whole: explosions, sparks, smoke from an engine. An effect (156 bytes) goes through one or more steps
// ("events", 20 bytes each) and ends by itself, or goes on until somebody stops it.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"

#include <cstdint>

H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820F8140, effect_mark_stopping);
H3_GAME_FUNCTION(82142B10, effect_get_part);
H3_GAME_FUNCTION(82232C40, contrail_try_and_get);
H3_GAME_FUNCTION(82234B98, effect_detach_from_object);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;

    // Tells a sound that goes on to end, and forgets it
    void EndSound(const PPCContext& ctx, uint32_t place)
    {
        constexpr uint32_t kEnds = 2;
        if (Load32(place) == kNone)
            return;
        const uint32_t sound = TlsElement(ctx, tls::kLoopingSounds, Load32(place), 28);
        Store16(sound + 4, Load16(sound + 4) | kEnds);
        Store32(place, kNone);
    }
}

// Gives how far one part of an effect is.
//   In:  r3 effect, or NONE; r4 which part; r5 its number (2 bytes); r6 where to put how far it is, from 0 to 1
//   Out: r3 = 0 it goes on, 1 it waits, 2 it is over
// (name unconfirmed)
H3_REPLACE_INT(82146870, effect_get_location_progress, {
    const uint32_t handle = ctx.r3.u32, part = ctx.r4.u32, number = ctx.r5.u32, out = ctx.r6.u32;
    constexpr uint32_t kGoesOn = 0, kWaits = 1, kIsOver = 2;
    constexpr uint32_t kHasBegun = 1, kIsHeld = 2;
    constexpr uint32_t kEnds = 0x22, kIsAlwaysActive = 0x1000, kEndsAfterParts = 0x400000;
    GuestFrame frame(ctx, base, 48);
    ppc::FlushModeOff flushModeOff(ctx);
    const auto Over = [&] {
        StoreFloat(out, Real(kOne));
        return kIsOver;
    };
    if (handle == kNone)
        return Over();
    const uint32_t effect = TlsElement(ctx, tls::kEffects, handle, 156), bits = Load32(effect + 4), contrail = Load32(effect + 68);
    // An effect goes on as long as nobody ends it and its trail (if it has one) is there
    const bool isActive =
        ((bits & kEnds) == 0 && (contrail == kNone || Call(ctx, base, contrail_try_and_get, contrail) != 0)) || (bits & kIsAlwaysActive) != 0;
    // {.., +2 (byte) bits, +3 (byte) which part, +4 (2 bytes) its number, .., +12 since when, +16 how long it takes}
    const uint32_t running = Call(ctx, base, effect_get_part, effect, part);
    if (Load8(running + 3) != part || Load16(running + 4) != (number & 0xFFFF))
        return Over();
    // Since when, as a part of how long it takes
    const uint32_t state = Load8(running + 2);
    StoreFloat(out, (state & kHasBegun) != 0 ? Single(Real(running + 12) / Real(running + 16)) : Real(kZero));
    if (isActive && (state & (kHasBegun | kIsHeld)) == kHasBegun)
        return kGoesOn;
    return (bits & kEndsAfterParts) != 0 ? kIsOver : kWaits;
})

// Takes an effect off the object that it hangs on: the object's list of what hangs on it forgets the effect.
//   In:  r3 effect
//   Out: r3 = the object's data, 0 when there is no object, or r3 as it came when there is no such effect
// (name unconfirmed)
H3_REPLACE_INT(82234B98, effect_detach_from_object, {
    const uint32_t handle = ctx.r3.u32;
    constexpr uint32_t kIsEffect = 2;
    GuestFrame frame(ctx, base, 16);
    const uint32_t effect = cseries::DatumTryAndGet(TlsSlot(ctx, tls::kEffects), handle);
    if (effect == 0)
        return handle;
    // +48 which object it hangs on, of any kind
    const uint32_t object = Call(ctx, base, object_try_and_get_and_verify_type, Load32(effect + 48), kNone);
    if (object == 0)
        return 0;
    // The list: {(byte) what kind of thing, .., +4 which one}. +322 how many bytes it has, +324 where it begins
    const uint32_t count = SignedShort(object + 322) / 8;
    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t entry = object + SignedShort(object + 324) + i * 8;
        if (Load32(entry + 4) == handle && Load8(entry) == kIsEffect)
        {
            Store32(entry + 4, kNone);
            break;
        }
    }
    return object;
})

// Tells an effect to come to its end: there are no new particles, and its sound stops.
//   In:  r3 effect; r4 1 to take it off its object as well
//   Out: r3 = what effect_detach_from_object has given, else r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820F8140, effect_mark_stopping, {
    const uint32_t handle = ctx.r3.u32, isTakenOff = ctx.r4.u32;
    constexpr uint32_t kEnds = 32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t effect = cseries::DatumTryAndGet(TlsSlot(ctx, tls::kEffects), handle);
    if (effect == 0)
        return handle;
    // First off its object, then its sound (+12), and then the effect itself
    const uint32_t definition = TagData(Load32(effect + 8));
    const uint32_t result = True(isTakenOff) ? Call(ctx, base, effect_detach_from_object, handle) : handle;
    EndSound(ctx, effect + 12);
    Store32(effect + 4, Load32(effect + 4) | kEnds);
    // How long it may still take. On an object that is another number
    StoreFloat(effect + 128, Real(Load32(effect + 48) == kNone ? definition + 16 : definition + 88));
    return result;
})

// Stops all effects that a thing has, and its sounds.
//   In:  r3 the thing's list {.., +56 and +64 sounds, +72, +76 and +80 effects}; r5 1 for the sounds as well
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82249EE0, effect_links_stop, {
    const uint32_t list = ctx.r3.u32, withSounds = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Two places for sounds, 8 bytes each: {+0 the sound, +4 a number that is forgotten with it (its meaning isn't known)}
    if (True(withSounds))
        for (uint32_t place = list + 56; place < list + 72; place += 8)
            if (Load32(place) != kNone)
            {
                EndSound(ctx, place);
                Store32(place + 4, kNone);
            }
    // The effects end by themselves; the list only forgets them
    uint32_t result = 0;
    for (uint32_t place = list + 72; place < list + 84; place += 4)
    {
        result = Load32(place);
        if (result == kNone)
            continue;
        result = Call(ctx, base, effect_mark_stopping, result, 1u);
        Store32(place, kNone);
    }
    return result;
})

// Hides an effect that nobody can see, or shows it again. One that ends by itself is stopped when nobody sees it: it would be over before anybody
// comes.
//   In:  r3 effect
//   Out: r3 = 1 when it was stopped, else 0
// (name unconfirmed)
H3_REPLACE_INT(82239350, effect_hidden_update, {
    const uint32_t handle = ctx.r3.u32;
    constexpr uint32_t kIsHidden = 4, kGoesOn = 0x201, kIsInOwnView = 0x10000;  // bits of the effect
    constexpr uint32_t kIsAlwaysSeen = 0x20, kNearIsEnough = 0x200;  // bits of its definition
    GuestFrame frame(ctx, base, 16);
    const uint32_t effect = TlsElement(ctx, tls::kEffects, handle, 156), definition = TagData(Load32(effect + 8)), bits = Load32(effect + 4);
    const auto IsSeen = [&] {
        // Something in a player's own view, such as the fire of their gun
        if ((bits & kIsInOwnView) != 0)
            return Load8(TlsSlot(ctx, tls::kRasterizerGameStates) + 3) != 0;
        // A cinematic shows everything
        if (const uint32_t cinematics = TlsSlot(ctx, tls::kCinematics); cinematics != 0 && Load8(cinematics + 5) != 0)
            return true;
        if ((Load32(definition) & kIsAlwaysSeen) != 0)
            return true;
        // Is its room (cluster) seen by somebody, or near enough? +32 (byte) which part of the level, 255 none; +33 (byte) which room. The game has
        // two lists for that, of 32 bytes for each part of the level: one bit for each room
        const uint32_t levelPart = Load8(effect + 32), room = Load8(effect + 33);
        if (levelPart == 255)
            return false;
        constexpr uint32_t kNearRooms = 63544, kSeenRooms = 64056;
        const uint32_t rooms = TlsSlot(ctx, tls::kGameGlobals) + ((Load32(definition) & kNearIsEnough) != 0 ? kNearRooms : kSeenRooms);
        return (Load32(rooms + Signed8(levelPart) * 32 + room / 32 * 4) & objects::ShiftBit(room % 32)) != 0;
    };
    const bool isSeen = IsSeen();
    if (isSeen == ((bits & kIsHidden) == 0))
        return 0;
    const uint32_t newBits = isSeen ? bits & ~kIsHidden : bits | kIsHidden;
    Store32(effect + 4, newBits);
    // One that goes on without end is still there when somebody comes
    if (isSeen || (newBits & kGoesOn) != 0)
        return 0;
    Call(ctx, base, effect_mark_stopping, handle, 1u);
    return 1;
})
