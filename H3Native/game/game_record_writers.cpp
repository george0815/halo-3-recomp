// Timers, a script cursor, and looking something up in lists of properties.
//
// The original functions call others that are ported already; here their code is written out.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_matches.h"

#include <cstdint>

H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820D63F8, game_time_timer_update);
H3_GAME_FUNCTION(820FE330, havok_body_get_object);
H3_GAME_FUNCTION(82104E40, havok_body_get_index);
H3_GAME_FUNCTION(8226D250, object_get_rules_player);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::TlsSlot;
    namespace tls = h3::native::game::tls;

    // Lists of values that belong to an object: where, and how many
}

// Moves a timer on by one tick; when it is done, sets it back.
//   In:  r3 record {+104 timer: +0 time, +4 goal, +10 flags: 1 counts up, 2 done}
//   Out: r3 = 1 while it runs, else 0
// (name unconfirmed)
H3_REPLACE_INT(820D63A0, timer_update_with_reset, {
    const uint32_t owner = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kIsDone = 2;
    const uint32_t timer = owner + 104, isRunning = Call(ctx, base, game_time_timer_update, timer);
    // Done: set it back, so that it can be used again
    if ((Load16(timer + 10) & kIsDone) != 0)
    {
        const double zero = Real(kZero);
        StoreFloat(timer, zero);
        Store16(timer + 10, 0);
        StoreFloat(timer + 4, zero);
    }
    return isRunning;
})

// Begins to go through all threads (running scripts) of the script language.
//   In:  r3 cursor {+0 this one, +4 and +5 what is wanted, +6 a flag}
//   Out: r3 = the first one, or NONE; as it came when no scripts run
// (name unconfirmed)
H3_REPLACE_INT(820D4560, hs_thread_cursor_reset, {
    const uint32_t cursor = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Scripts are off
    if (Load8(TlsSlot(ctx, tls::kScriptRuntime)) == 0)
        return cursor;
    // From the first one on: none is found yet
    Store8(cursor + 4, 1);
    Store8(cursor + 5, 1);
    Store32(cursor, kNone);
    const uint32_t threads = TlsSlot(ctx, tls::kScriptThreads);
    Store8(cursor + 6, 0);
    const uint32_t first = Call(ctx, base, data_next_handle, threads, kNone);
    Store32(cursor, first);
    return first;
})

// Gives the player to whom an object belongs, in one certain kind of multiplayer game.
//   In:  r3 object {+24 its team or player}; r4 where to put the player, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820A15C0, multiplayer_object_get_owner_player, {
    const uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    constexpr uint32_t kEngineKind = 0x13D4C, kMostKinds = 10, kGameMode = 16, kMultiplayer = 2, kGameOption = 568;
    GuestFrame frame(ctx, base, 16);
    // Is one of the ten kinds of games going on?
    const uint32_t kind = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + kEngineKind);
    if (int32_t(kind) < 1 || int32_t(kind) > int32_t(kMostKinds) || Load32(kGameEngines + kind * 4) == 0)
        return 0;
    // Only in multiplayer, and only with this setting (its meaning isn't known)
    const uint32_t game = TlsSlot(ctx, tls::kGameGlobals);
    if (Load32(game + kGameMode) != kMultiplayer || int16_t(Load32(game + kGameOption)) != 5)
        return 0;
    const uint32_t player = Call(ctx, base, object_get_rules_player, object);
    if (out != 0)
        Store32(out, player);
    return player != kNone;
})

// Gives two numbers of an entry: its first thing always has one, its second thing perhaps not. Both keep them in lists of {key, value}.
//   In:  r3 owner {+116 entries of 12 bytes}; r4 which; r5 and r6 where to put them
//   Out: r3 = the second, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82247E50, property_lists_get_pair, {
    const uint32_t owner = ctx.r3.u32, which = ctx.r4.u32, firstOut = ctx.r5.u32, secondOut = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t pair = Load32(Load32(owner + 116) + which * 12 + 8), first = Load32(pair + 20), second = Load32(pair + 24);
    Store32(firstOut, Call(ctx, base, havok_body_get_index, first));
    // The second one only when it belongs to something
    const uint32_t number = Call(ctx, base, havok_body_get_object, second) == kNone ? kNone : Call(ctx, base, havok_body_get_index, second);
    Store32(secondOut, number);
    return number;
})
