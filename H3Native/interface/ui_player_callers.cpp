// UI-range callers of pure natives (docs/ROADMAP.md 6.4; addresses
// 82475-82489): a per-user widget's "keyframes enabled" flag kept in step
// with its animation state (inlining 820DC770
// animation_state_keyframes_enabled, an H3_REPLACE_INT native) and a
// player value read by a list slot (inlining 820AC7C0 datum_try_and_get,
// cseries::DatumTryAndGet), decompiled as H3_REPLACE_STORES (replace.h).
// Both callees are frameless and stack-free; our frames (LR, saved r31,
// back chain) are recorded. No float. Names are guesses ("name
// unconfirmed").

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

    // 820DC770 animation_state_keyframes_enabled(state): +124 not NONE,
    // u16 +128 bit 6, byte +17 set, +0 not NONE and u16 +10 below 0x8000.
    bool KeyframesEnabled(const StoreOverlay& memory, uint32_t state)
    {
        if (memory.Load32(state + 124) == 0xFFFFFFFF || ((memory.Load16(state + 128) >> 6) & 1) == 0)
            return false;
        return memory.Load8(state + 17) != 0 && memory.Load32(state + 0) != 0xFFFFFFFF && memory.Load16(state + 10) < 0x8000;
    }
}

// ui_widget_update_keyframes_flag(r3 user, r4 widget) -> bool: LR, r31 at
// -16 and the 96-byte frame recorded. The widget word (TLS 728 + 9264 r3
// + 4540 r4 + 48) bit 0 set, the user's TLS 268 +1412 word 0 and
// 820DC770(widget +44) -> 1, else 0; bit 1 of the word set / cleared when
// it differs (name unconfirmed).
H3_REPLACE_STORES(82475C10, ui_widget_update_keyframes_flag, {
    uint32_t user = ctx.r3.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 16, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(sp - 12, ctx.r31.u32);
    memory.Store32(sp - 96, sp);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    uint32_t widget = memory.Load32(tls + kUserWidgets) + user * 9264 + ctx.r4.u32 * 4540 + 48;
    uint32_t enabled = 0;
    if ((memory.Load32(widget) & 1) != 0 && memory.Load32(memory.Load32(tls + kUserLock) + user * 12 + 1412) == 0)
        enabled = KeyframesEnabled(memory, widget + 44) ? 1u : 0u;
    uint32_t word = memory.Load32(widget);
    if (enabled != ((word >> 1) & 1))
        memory.Store32(widget, enabled != 0 ? (word | 2) : (word & 0xFFFFFFFD));
    return enabled;
})

// ui_list_slot_get_player_value(r3 list, r4 slot, r5 id, r6 out) -> bool:
// LR and the 96-byte frame recorded. Slot in [0, +268) (signed), the
// slot's +276 + 8 r4 word 2, its player handle (+272 + 8 r4) not NONE and
// alive (datum_try_and_get, TLS 96): id 0x10013 -> *out = the player's
// +312 word; id 0x10127 -> *out = its s8 +113; r3 1. Else 0 (name
// unconfirmed).
H3_REPLACE_STORES(82489338, ui_list_slot_get_player_value, {
    uint32_t list = ctx.r3.u32, sp = ctx.r1.u32;
    int32_t slot = int32_t(ctx.r4.u32);
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 96, sp);
    if (slot < 0 || !(slot < int32_t(memory.Load32(list + 268))))
        return 0u;
    uint32_t id = ctx.r5.u32 - 0x10013;
    if (id != 0 && id != 276)
        return 0u;
    if (memory.Load32(list + ((uint32_t(slot) << 3) & 0xFFFFFFF8) + 276) != 2)
        return 0u;
    uint32_t handle = memory.Load32(list + (((uint32_t(slot) + 34) << 3) & 0xFFFFFFF8));
    if (handle == 0xFFFFFFFF)
        return 0u;
    uint32_t player = h3::native::cseries::DatumTryAndGet(memory.Load32(memory.Load32(ctx.r13.u32) + kPlayers), handle);
    if (player == 0)
        return 0u;
    uint32_t value = id == 0 ? memory.Load32(player + 312) : uint32_t(int32_t(int8_t(memory.Load8(player + 113))));
    memory.Store32(ctx.r6.u32, value);
    return 1u;
})
