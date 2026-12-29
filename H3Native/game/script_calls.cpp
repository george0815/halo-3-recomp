// Script functions and small globals (docs/ROADMAP.md 6.4).
//
// What some of the mission scripts' functions do in the engine. Most change one setting, then give the script a
// result with sub_820AB8A0 (hs_thread_return_value).
//
// Natives: each H3_REPLACE_* below replaces the recompiled function at its address, checked against it by replaying
// recorded calls (H3Native/README.md explains how to read them). Names are ours, not the original symbols ("name
// unconfirmed"). Each stores in the original's order (missed_stores.h).
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "native_helpers.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <atomic>
#include <climits>
#include <cmath>
#include <cstdint>
#include <optional>

H3_GAME_FUNCTION(820AB8A0, hs_thread_return);
H3_GAME_FUNCTION(82286FB0, hash_table_relocate);

namespace
{
    using namespace h3::native::helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
}

// Script function: from now on a player can't skip the cutscene any more ("cinematic globals", +6).
//   In:  r4 the script thread
// (name from the game's own list of script functions: cinematic_skip_stop_internal)
H3_REPLACE_INT(822D55B0, script_cinematic_skip_stop, {
    Store8(objects::TlsSlot(ctx, tls::kCinematics) + 6, 0);
    // Every script function ends like this: it gives the thread its answer (0) so that the script can go on
    return Call(ctx, base, hs_thread_return, ctx.r4.u32, 0u);
})

// Script function: forgets which buttons the players have pressed. Lessons for new players use it ("press A to jump"):
// reset first, then ask again and again whether the button was pressed.
//   In:  r4 the script thread
// (name from the game's own list of script functions)
H3_REPLACE_INT(822D46C0, script_player_action_test_reset, {
    uint32_t slot = objects::TlsSlot(ctx, tls::kPlayerControlGlobals);
    Store32(slot, 0);
    Store32(slot + 4, 0);
    return Call(ctx, base, hs_thread_return, ctx.r4.u32, 0u);
})

// Script function: goes back to the last saved checkpoint. It only asks for it, by switching three settings on; the main
// loop does it later.
//   In:  r4 the script thread
// (name from the game's own list of script functions)
H3_REPLACE_INT(822D7220, script_game_revert, {
    Store8(kMainRequests + 73, 1);
    Store8(kMainRequests + 80, 1);
    Store8(kMainRequests + 79, 1);
    return Call(ctx, base, hs_thread_return, ctx.r4.u32, 0u);
})

// Script function: asks for the game to be saved, unless a save is already waiting.
//   In:  r4 the script thread
//   Out: TLS 280 ("game save globals"): waiting, since now
// (name from the game's own list of script functions)
H3_REPLACE_INT(822D7A50, script_game_save, {
    uint32_t timer = objects::TlsSlot(ctx, tls::kGameSave);
    // Is a save waiting already?
    if (int32_t(Load32(timer)) < 1)
    {
        // Note that one is waiting, and since which tick
        uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
        Store32(timer, 1);
        Store32(timer + 4, 0);
        Store32(timer + 8, Load32(time + 12));
        Store32(timer + 12, 0);
    }
    return Call(ctx, base, hs_thread_return, ctx.r4.u32, 0u);
})

// Stores where the campaign's objectives are kept (game state slot 572).
// (name unconfirmed)
H3_REPLACE_INT(82495878, campaign_objectives_set, {
    // r13 is the start of the thread's own memory; the slots are found from there
    Store32(Load32(ctx.r13.u32) + tls::kCampaignObjectives, ctx.r3.u32);
    return ctx.r3.u32;
})

// Stores where a hash table of the game state is kept (slot 576), and fixes its pointers.
//   In:  r3 the table, or 0
// (name unconfirmed)
H3_REPLACE_INT(824FD728, tls_set_576, {
    uint32_t value = ctx.r3.u32;
    // r13 is the start of the thread's own memory; the slots are found from there
    Store32(Load32(ctx.r13.u32) + tls::kActorFiringPositions, value);
    // Taken away: nothing to fix
    if (value == 0)
        return 0;
    return Call(ctx, base, hash_table_relocate, value);
})

// Notes for the simulation that the game is over: from now on nothing more is sent to the other consoles about the players.
// (name unconfirmed)
H3_REPLACE_INT(8239F790, simulation_note_game_ended, {
    Store8(kSimulationIsStopped, 1);
    return ctx.r3.u32;
})
