// Two small functions: about the weapon in the player's own view, and about a list of players in a menu.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::cseries::StoreOverlay;

    constexpr uint32_t kPlayers = 96;       // TLS 96: players data array
    constexpr uint32_t kUserLock = 268;     // TLS 268: 12 bytes per user, +1412 nonzero = locked
    constexpr uint32_t kUserWidgets = 728;  // TLS 728: 9264 bytes per user, 4540 per widget

    // Whether the state has an animation, may call events, and plays
    bool KeyframesEnabled(const StoreOverlay& memory, uint32_t state)
    {
        // Is there an animation, is it allowed, and does it play?
        if (memory.Load32(state + 124) == 0xFFFFFFFF || ((memory.Load16(state + 128) >> 6) & 1) == 0)
            return false;
        return memory.Load8(state + 17) != 0 && memory.Load32(state + 0) != 0xFFFFFFFF && memory.Load16(state + 10) < 0x8000;
    }
}

// Notes whether the weapon that a player sees in their hands plays an animation with events (a step, a sound).
//   In:  r3 player at this console; r4 which hand
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(82475C10, player_weapon_note_animation_events, {
    uint32_t user = ctx.r3.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 16, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(sp - 12, ctx.r31.u32);
    memory.Store32(sp - 96, sp);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    uint32_t widget = memory.Load32(tls + kUserWidgets) + user * 9264 + ctx.r4.u32 * 4540 + 48;
    // Only if there is a weapon, and the player looks through their own eyes
    uint32_t enabled = 0;
    if ((memory.Load32(widget) & 1) != 0 && memory.Load32(memory.Load32(tls + kUserLock) + user * 12 + 1412) == 0)
        enabled = KeyframesEnabled(memory, widget + 44) ? 1u : 0u;
    // Set or clear the flag, if it isn't right already
    uint32_t word = memory.Load32(widget);
    if (enabled != ((word >> 1) & 1))
        memory.Store32(widget, enabled != 0 ? (word | 2) : (word & 0xFFFFFFFD));
    return enabled;
})

// Gives a value about a player in a list of the menu.
//   In:  r3 list {+268 how many, +272 for each {player, kind}}; r4 which one; r5 which value; r6 where to put it
//   Out: r3 = 1, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_STORES(82489338, ui_list_slot_get_player_value, {
    uint32_t list = ctx.r3.u32, sp = ctx.r1.u32;
    int32_t slot = int32_t(ctx.r4.u32);
    StoreOverlay memory(stores);
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 96, sp);
    if (slot < 0 || !(slot < int32_t(memory.Load32(list + 268))))
        return 0u;
    // There are only these two values
    uint32_t id = ctx.r5.u32 - 0x10013;
    if (id != 0 && id != 276)
        return 0u;
    // 2: this line of the list is a player
    if (memory.Load32(list + ((uint32_t(slot) << 3) & 0xFFFFFFF8) + 276) != 2)
        return 0u;
    uint32_t handle = memory.Load32(list + (((uint32_t(slot) + 34) << 3) & 0xFFFFFFF8));
    if (handle == 0xFFFFFFFF)
        return 0u;
    // Do they still exist?
    uint32_t player = h3::native::cseries::DatumTryAndGet(memory.Load32(memory.Load32(ctx.r13.u32) + kPlayers), handle);
    if (player == 0)
        return 0u;
    uint32_t value = id == 0 ? memory.Load32(player + 312) : uint32_t(int32_t(int8_t(memory.Load8(player + 113))));
    memory.Store32(ctx.r6.u32, value);
    return 1u;
})
