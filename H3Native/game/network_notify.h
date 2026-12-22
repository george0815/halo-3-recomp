// Telling a network game that something has changed.
//
// In a network game one console works out what happens, and tells the others. So whenever something about an object
// or a player changes, the game calls one of two functions. Outside of network games, and in films, they do
// nothing. The part that really sends something isn't ported yet: then the original function has to do the work.
// (names unconfirmed)

#pragma once

#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"

#include <cstdint>
#include <optional>

namespace h3::native::game
{
    // Whether a network game runs here that has to be told. "option" gets the kind of game, but only when it is
    // asked for
    inline bool NetworkGame(const PPCContext& ctx, uint32_t& option)
    {
        uint32_t globals = objects::TlsSlot(ctx, tls::kGameGlobals);
        if (objects::LoadS8(globals + 20) != 5)
            return false;
        bool running = objects::Load8(globals) != 0 || objects::Load8(globals + 1) != 0;
        option = running && objects::Load16(globals + 320) != 0 ? 1 : 0;
        return true;
    }

    // Tells the network game that something about an object has changed. The original calls a function for this
    // (object_changed), which leaves some registers on the stack; so do we
    inline std::optional<uint32_t> ObjectChanged(cseries::StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr,
        uint32_t object)
    {
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 96, sp);
        // No network game: nobody has to be told
        uint32_t option = 0;
        if (!NetworkGame(ctx, option))
            return object;
        // A film plays: nobody has to be told either
        if (option != 0)
            return option;
        // +208 in the object's data is its number in the network
        uint32_t headers = memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + 68);
        uint32_t entity = memory.Load32(memory.Load32(headers + ((object << 4) & 0x000FFFF0) + 12) + 208);
        if (entity == 0xFFFFFFFF)
            return 0;
        // The network doesn't know it yet
        uint32_t entry = memory.Load32(objects::TlsSlot(ctx, 384) + 68) + ((entity << 4) & 0x000FFFF0);
        if (memory.Load32(entry + 4) == 0xFFFFFFFF)
            return 0xFFFFFFFF;
        // Here somebody has to be told. That isn't ported: the original does it
        return std::nullopt;
    }

    // The same for a player. In a network game that isn't a film, the original function has to do it
    inline std::optional<uint32_t> PlayerChanged(cseries::StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr,
        uint32_t player)
    {
        // What the original function leaves on the stack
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
