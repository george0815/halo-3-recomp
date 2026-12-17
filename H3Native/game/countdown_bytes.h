// countdown_bytes_update (8212CD58) as a function, for the native itself
// (game/game_options_writers.cpp) and its caller (data_iterator_callers.cpp).

#pragma once

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"

#include <cstdint>

namespace h3::native::game
{
    // Called with the stack pointer sp (it converts at sp - 16). false: the
    // caller declines (flush mode).
    inline bool CountdownBytesUpdate(cseries::StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t record)
    {
        constexpr uint32_t kRealHalf = 0x82022DC0;  // lis -32254 (0x82020000) + 11712
        uint8_t count = memory.Load8(record + 21);
        if (count == 0)
            return true;
        memory.Store8(record + 21, uint8_t(count - 1));
        if (uint8_t(count - 1) != 0)
            return true;
        uint8_t pending = memory.Load8(record + 22);
        memory.Store8(record + 20, pending);
        if (pending == 0)
        {
            memory.Store8(record + 21, 0);
            return true;
        }
        if (cseries::ppc::FlushModeOn())
            return false;
        int32_t rate = objects::LoadS16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4);
        memory.Store8(record + 22, 0);
        memory.Store32(sp - 12, uint32_t(rate));
        double half = double(memory.LoadFloat(kRealHalf));
        uint32_t ticks = uint32_t(objects::TruncateToInt32(objects::Single(objects::Single(double(rate)) * half + half)));
        memory.Store32(sp - 16, ticks);
        memory.Store8(record + 21, uint8_t(ticks));
        return true;
    }
}
