// Animation-state natives as functions, for natives whose originals call
// them (docs/ROADMAP.md 6.4, objects): each records what its original
// stores, through the caller's StoreOverlay (so the callee reads what the
// caller stored before the call, and the caller what the callee stored).
// Those taking a PPCContext get the registers as they are at the bl (r1,
// LR, the arguments and the saved registers, all 64 bits) and record the
// callee's frame from them; nullopt means the caller declines.

#pragma once

#include "cseries/store_overlay.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace h3::native::objects::animation_calls
{
    // 820DB4C8 animation_state_record_clear(record): frameless, no float
    // but the 0.0 / 1.0 copies at the end (820DB528).
    void StateRecordClear(cseries::StoreOverlay& memory, uint32_t record);

    // 820DD038 animation_state_compare_16(out, a, b): frameless.
    void StateCompare16(cseries::StoreOverlay& memory, uint32_t out, uint32_t a, uint32_t b);

    // 820DD0D0 animation_state_compare(r3 out, r4 a, r5 b) -> r3 as it
    // came: __savegprlr_29 (r29 .. r31) and its 112-byte frame. nullopt in
    // flush mode.
    std::optional<uint32_t> StateCompare(cseries::StoreOverlay& memory, const PPCContext& ctx);

    // 820DCDF0 animation_state_export(r3 state, r4 out) -> its result: LR,
    // r30 / r31 and its 112-byte frame. nullopt in flush mode.
    std::optional<uint32_t> StateExport(cseries::StoreOverlay& memory, const PPCContext& ctx);
}
