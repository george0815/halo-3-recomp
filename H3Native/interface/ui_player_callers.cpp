// Two small functions: about the weapon in the player's own view, and about a list of players in a menu.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;

    constexpr uint32_t kUserLock = 268;     // TLS 268: 12 bytes per user, +1412 nonzero = locked
    constexpr uint32_t kUserWidgets = 728;  // TLS 728: 9264 bytes per user, 4540 per widget

    // Whether the state has an animation, may call events, and plays
    bool KeyframesEnabled(uint32_t state)
    {
        // Is there an animation, is it allowed, and does it play?
        if (Load32(state + 124) == 0xFFFFFFFF || ((Load16(state + 128) >> 6) & 1) == 0)
            return false;
        return Load8(state + 17) != 0 && Load32(state + 0) != 0xFFFFFFFF && Load16(state + 10) < 0x8000;
    }
}

// Notes whether the weapon that a player sees in their hands plays an animation with events (a step, a sound).
//   In:  r3 player at this console; r4 which hand
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82475C10, player_weapon_note_animation_events, {
    const uint32_t user = ctx.r3.u32, sp = ctx.r1.u32;
    // The original leaves this on the stack too
    Store32(sp - 8, uint32_t(ctx.lr));
    Store32(sp - 16, uint32_t(ctx.r31.u64 >> 32));
    Store32(sp - 12, ctx.r31.u32);
    Store32(sp - 96, sp);
    const uint32_t tls = Load32(ctx.r13.u32);
    const uint32_t widget = Load32(tls + kUserWidgets) + user * 9264 + ctx.r4.u32 * 4540 + 48;
    // Only if there is a weapon, and the player looks through their own eyes
    uint32_t enabled = 0;
    if ((Load32(widget) & 1) != 0 && Load32(Load32(tls + kUserLock) + user * 12 + 1412) == 0)
        enabled = KeyframesEnabled(widget + 44) ? 1u : 0u;
    // Set or clear the flag, if it isn't right already
    const uint32_t word = Load32(widget);
    if (enabled != ((word >> 1) & 1))
        Store32(widget, enabled != 0 ? (word | 2) : (word & 0xFFFFFFFD));
    return enabled;
})

// Gives a value about a player in a list of the menu.
//   In:  r3 list {+268 how many, +272 for each {player, kind}}; r4 which one; r5 which value; r6 where to put it
//   Out: r3 = 1, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_INT(82489338, ui_list_slot_get_player_value, {
    const uint32_t list = ctx.r3.u32, sp = ctx.r1.u32;
    const int32_t slot = int32_t(ctx.r4.u32);
    // The original leaves this on the stack too
    Store32(sp - 8, uint32_t(ctx.lr));
    Store32(sp - 96, sp);
    if (slot < 0 || !(slot < int32_t(Load32(list + 268))))
        return 0u;
    // There are only these two values
    const uint32_t id = ctx.r5.u32 - 0x10013;
    if (id != 0 && id != 276)
        return 0u;
    // 2: this line of the list is a player
    if (Load32(list + ((uint32_t(slot) << 3) & 0xFFFFFFF8) + 276) != 2)
        return 0u;
    const uint32_t handle = Load32(list + (((uint32_t(slot) + 34) << 3) & 0xFFFFFFF8));
    if (handle == 0xFFFFFFFF)
        return 0u;
    // Do they still exist?
    const uint32_t player = cseries::DatumTryAndGet(Load32(Load32(ctx.r13.u32) + tls::kPlayers), handle);
    if (player == 0)
        return 0u;
    const uint32_t value = id == 0 ? Load32(player + 312) : uint32_t(int32_t(int8_t(Load8(player + 113))));
    Store32(ctx.r6.u32, value);
    return 1u;
})
