// "This changed" notices to the network simulation (names unconfirmed),
// as functions for the natives whose originals call them: 820A8988
// (objects) and 823A9FD8 (players). Only game globals s8 +20 == 5 (a
// network game this machine runs) outside films gets past the checks; the
// notice itself (823D1FB0) isn't ported, so the caller then declines.

#pragma once

#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"

#include <cstdint>
#include <optional>

namespace h3::native::game
{
    // Whether a network game runs here; option = 820807A0's result (asked
    // for only then: the r3 the originals leave).
    inline bool NetworkGame(const PPCContext& ctx, uint32_t& option)
    {
        uint32_t globals = objects::TlsSlot(ctx, tls::kGameGlobals);
        if (objects::LoadS8(globals + 20) != 5)
            return false;
        bool running = objects::Load8(globals) != 0 || objects::Load8(globals + 1) != 0;
        option = running && objects::Load16(globals + 320) != 0 ? 1 : 0;
        return true;
    }

    // object_changed (820A8988) called with the stack pointer sp and return
    // address lr: LR and a 96-byte back chain. Returns the r3 it leaves.
    inline std::optional<uint32_t> ObjectChanged(cseries::StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr,
        uint32_t object)
    {
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 96, sp);
        uint32_t option = 0;
        if (!NetworkGame(ctx, option))
            return object;
        if (option != 0)
            return option;
        uint32_t headers = memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + 68);
        uint32_t entity = memory.Load32(memory.Load32(headers + ((object << 4) & 0x000FFFF0) + 12) + 208);
        if (entity == 0xFFFFFFFF)
            return 0;
        uint32_t entry = memory.Load32(objects::TlsSlot(ctx, 384) + 68) + ((entity << 4) & 0x000FFFF0);
        if (memory.Load32(entry + 4) == 0xFFFFFFFF)
            return 0xFFFFFFFF;
        return std::nullopt;
    }

    // player_changed (823A9FD8), the same for a player: declines in any
    // network game that isn't a film.
    inline std::optional<uint32_t> PlayerChanged(cseries::StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr,
        uint32_t player)
    {
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 96, sp);
        uint32_t option = 0;
        if (!NetworkGame(ctx, option))
            return player;
        if (option != 0)
            return option;
        return std::nullopt;
    }
}
