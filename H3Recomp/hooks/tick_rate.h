// Frame rate unlock: the game tick rate in effect (hooks/tick_rate.cpp).

#pragma once

#include <cstdint>

namespace h3::hooks
{
    // Game ticks per second the game runs at: settings.ini frame_rate, or
    // H3_TICK_RATE (30 = the original rate).
    int GameTickRate();

    // Game ticks per original (30 Hz) tick: 1 at 30, 2 at 60. Content tuned
    // per tick runs at most once per this many ticks to keep its 30 Hz pace.
    int TicksPerOriginalTick();

    // Whether the 60 Hz content fixes are on: the game runs above 30 ticks
    // per second and H3_NO_60HZ_FIXES is unset. They are MCC's own fixes for
    // content tuned per tick (weapon fire rates: H3Native/weapons/
    // weapon_barrels.cpp; camera shake and impulses: hooks/player_effects.cpp;
    // first-person put-away and movement blend: hooks/first_person_weapons.cpp;
    // AI burst minimum: hooks/ai_combat.cpp; Havok world step settings:
    // hooks/havok_world.cpp; auto exposure rate:
    // hooks/exposure.cpp), plus cutscene cameras between 30 fps track frames
    // (hooks/cinematic_camera.cpp; not one of MCC's: MCC interpolates frames
    // instead). Saved films replay a
    // run's inputs only, so a film recorded without them must be replayed
    // without them (tools/films/run_film.sh sets H3_NO_60HZ_FIXES).
    bool ContentFixes();

    // Film determinism mode (H3_LOCKSTEP + H3_AUDIO_LOCKSTEP, both set by
    // tools/films/run_film.sh): replays of a film match word for word.
    bool FilmDeterminism();

    // How many maps have been loaded since the program started, the main menu
    // included (hooks/level_reset.cpp); readable from any thread.
    uint32_t LevelLoads();

    // The main thread's game tick as of its last frame (0 before game time
    // exists), readable from any thread; for logs (H3_LOG_READS).
    uint32_t CurrentGameTick();

    // Film determinism: waits until the render side has finished the last
    // frame's leaf update (hooks/leaf_systems.cpp).
    void WaitForLeafUpdate();
}
