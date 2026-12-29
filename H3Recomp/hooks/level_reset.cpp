// In short: Some traces of the main menu stayed in the game's memory when a level began, and could
// change what a film showed. In film tests each level begins with the memory as it was right after
// starting the game.
//
// Film determinism (hooks/tick_rate.h): every level starts from the game
// state as it was after booting, so nothing the main menu did there can
// reach a film.
//
// The game keeps its state in one block (4 MB), allocated once by the 92
// game systems' one-time initialize functions (table at 0x820397F0, run by
// sub_821B7098). A level load runs their dispose_from_old_map (sub_821B7258)
// and initialize_for_new_map functions (sub_821B7160), and those only reset
// what they're about to use: free array elements, camera and effect
// leftovers and the like kept what the menu left, which depends on how long
// it ran. Each one found cost a film library pass (tick_rate.cpp's
// ClearMenuLeftovers and ClearFreeElements).
//
// So the first sub_821B7160 (the menu's map) keeps a copy of the block, and
// every later one starts by putting it back: between the old map's dispose
// and the new map's initialize, the state is what the boot left. The game
// itself swaps the whole block like this for a checkpoint revert.
//
// State outside the block (random seeds, the sound clock and serial
// numbers, the plants' wind) isn't covered: random_seed.cpp, tick_rate.cpp,
// decorator_wind.cpp.
//
// H3_NO_STATE_RESET=1 (testing): off.

#include <ppc_recomp_shared.h>

#include "config/env.h"
#include "hooks/tick_rate.h"
#include "memory.h"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace
{
    // The per-tick state copy's control structure (sub_821A9558 passes it
    // to sub_821D5888): *(+88) +12 the block's address, +100 its size.
    constexpr uint32_t kStateControl = 0x8294CA9C;
    constexpr uint32_t kStateSource = 88, kSourceAddress = 12, kStateBytes = 100;
    constexpr uint32_t kMostBytes = 64u << 20;

    // Counted up by each map load (LevelLoads)
    std::atomic<uint32_t> g_levelLoads{ 0 };
}

uint32_t h3::hooks::LevelLoads()
{
    return g_levelLoads.load(std::memory_order_relaxed);
}

// initialize_for_new_map of every game system (r3 = the game options).
PPC_EXTERN_FUNC(h3_game_sub_821B7160);  // the native behind this hook
PPC_FUNC(sub_821B7160)
{
    static const bool off = h3::EnvFlag("H3_NO_STATE_RESET");
    static std::vector<uint8_t> boot;
    g_levelLoads.fetch_add(1, std::memory_order_relaxed);
    if (h3::hooks::FilmDeterminism() && !off)
    {
        // Where the game's state is, and how large
        uint32_t source = h3::GuestRef<uint32_t>(kStateControl + kStateSource);
        uint32_t address = source ? uint32_t(h3::GuestRef<uint32_t>(source + kSourceAddress)) : 0;
        uint32_t bytes = h3::GuestRef<uint32_t>(kStateControl + kStateBytes);
        // Would the options for the new level be overwritten, too? Then we can't do it
        bool options = ctx.r3.u32 - address < bytes;
        if (!address || !bytes || bytes > kMostBytes || options)
            fprintf(stderr, "[level reset] NOT done: state %08X, %u bytes, options %08X\n", address, bytes, ctx.r3.u32);
        // The first time (the main menu): keep a copy
        else if (boot.empty())
        {
            const uint8_t* state = h3::GuestPtr<uint8_t>(address);
            boot.assign(state, state + bytes);
            fprintf(stderr, "[level reset] kept the boot state: %08X, %u bytes\n", address, bytes);
        }
        // Every other time: put the copy back, and say how much was different
        else if (boot.size() == bytes)
        {
            uint8_t* state = h3::GuestPtr<uint8_t>(address);
            uint32_t changed = 0;
            for (uint32_t i = 0; i < bytes; i += 4)
                changed += std::memcmp(state + i, boot.data() + i, 4) != 0;
            std::memcpy(state, boot.data(), bytes);
            fprintf(stderr, "[level reset] boot state put back: %u words had changed\n", changed);
        }
    }
    h3_game_sub_821B7160(ctx, base);
}
