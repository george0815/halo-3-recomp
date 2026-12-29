// In short: When a film is played twice, the game's memory should be the same both times. Messages
// about effects have some bytes that the game never fills in; whatever was there before stays. In
// film tests this sets them to 0 first.
//
// Effect messages' unfilled bytes (film determinism).
//
// Each effect message (sub_8223CB78 adds it to the effect messaging queue,
// TLS 612, in the game state) is copied whole, 92 bytes, from a buffer on
// its builder's stack that the builder fills only partly: some write just
// the first 24 bytes. The rest is what earlier calls left there. Nothing
// reads it, but it differed between two replays of Crow's Nest for a tick
// at a time (2026-12-16).
//
// The main loop zeroes the main thread's unused stack once per iteration
// (hooks/tick_rate.cpp sub_820983E0); calls later in that iteration can
// still leave values there that vary from run to run. So in film
// determinism (H3_LOCKSTEP + H3_AUDIO_LOCKSTEP) each builder starts with
// the stack its frame will take zeroed.

#include <ppc_recomp_shared.h>

#include "hooks/tick_rate.h"

#include <cstdint>
#include <cstring>

namespace
{
    // The largest builder's frame is 640 bytes (sub_82236260), its saved
    // registers included.
    constexpr uint32_t kFrameBytes = 1024;

    // Sets the piece of the stack to 0 that the next function is going to use
    void ZeroFrame(PPCContext& ctx, uint8_t* base)
    {
        static const bool film = h3::hooks::FilmDeterminism();
        if (film)
            std::memset(base + ctx.r1.u32 - kFrameBytes, 0, kFrameBytes);
    }
}

// Each of the functions that make such a message gets the same small addition. h3_game_sub_.. is our own version of the function
// (H3Native/effects/effect_messages_finished_picture_and_changed_maps_calls.cpp)
#define H3_MESSAGE_BUILDER(name)         \
    PPC_EXTERN_FUNC(h3_game_##name);     \
    PPC_FUNC(name)                       \
    {                                    \
        ZeroFrame(ctx, base);            \
        h3_game_##name(ctx, base);       \
    }

// Through sub_8223C4E0 (adds the message if the detail limit allows it).
H3_MESSAGE_BUILDER(sub_82236C78)
H3_MESSAGE_BUILDER(sub_82236D90)
H3_MESSAGE_BUILDER(sub_822373F0)
H3_MESSAGE_BUILDER(sub_822374E8)
H3_MESSAGE_BUILDER(sub_82237768)
H3_MESSAGE_BUILDER(sub_82237860)
H3_MESSAGE_BUILDER(sub_82239DB0)
// Directly.
H3_MESSAGE_BUILDER(sub_82236260)
H3_MESSAGE_BUILDER(sub_82237F70)
H3_MESSAGE_BUILDER(sub_82238100)
H3_MESSAGE_BUILDER(sub_82238408)
H3_MESSAGE_BUILDER(sub_82238510)
H3_MESSAGE_BUILDER(sub_82238618)
