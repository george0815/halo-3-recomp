// How this console works together with others in the current game: the byte at +20 of the game's own state (slot kGame, 128). The names are
// the game's own (table at 8274B578). In the "synchronous" way (campaign, films of it) every console works out the whole game by itself from
// the same key presses. In the "distributed" way (matches) only the host decides what happens; the others show it.
#pragma once
#include <cstdint>

namespace h3::native::simulation
{
    inline constexpr uint32_t kNone = 0;
    inline constexpr uint32_t kLocal = 1;               // alone
    inline constexpr uint32_t kSynchronousClient = 2;
    inline constexpr uint32_t kSynchronousServer = 3;
    inline constexpr uint32_t kClient = 4;              // "dist-client": the host decides, not this console
    inline constexpr uint32_t kHost = 5;                // "dist-server": this console decides for the others too
}

// The same, but more exact: what kind of "world" the network game keeps (+8 of the world, 0x830C98AC points to it). A film has kinds of its own,
// because nobody decides anything there: it only repeats what was recorded.
namespace h3::native::simulation_world
{
    inline constexpr uint32_t kNone = 0;
    inline constexpr uint32_t kLocal = 1;               // alone
    inline constexpr uint32_t kLocalFilm = 2;
    inline constexpr uint32_t kSynchronousHost = 3;
    inline constexpr uint32_t kSynchronousClient = 4;
    inline constexpr uint32_t kFilmHost = 5;
    inline constexpr uint32_t kFilmClient = 6;
    inline constexpr uint32_t kDistributedHost = 7;     // decides for the others, too
    inline constexpr uint32_t kDistributedClient = 8;   // the host decides

    // Does another console lead? (Whatever the way in which they work together)
    inline constexpr bool IsClient(uint32_t kind) { return kind == kSynchronousClient || kind == kFilmClient || kind == kDistributedClient; }
    // Does the host decide everything, and tell the others about each thing?
    inline constexpr bool IsDistributed(uint32_t kind) { return kind == kDistributedHost || kind == kDistributedClient; }
    // Do all consoles calculate the same steps, from the same controls? So it is in the campaign, and in a film that several players watch
    inline constexpr bool IsSynchronous(uint32_t kind) { return kind >= kSynchronousHost && kind <= kFilmClient; }
    inline constexpr bool IsFilm(uint32_t kind) { return kind == kLocalFilm || kind == kFilmHost || kind == kFilmClient; }
    // Does this console only repeat steps that somebody else has decided? So it is in a film, and beside a host in the "synchronous" way
    inline constexpr bool RepeatsSteps(uint32_t kind) { return kind == kLocalFilm || kind - kSynchronousClient <= 2; }
}

// What simulation_queue_add_game_event tells all consoles (simulation_handle_step does it, on each of them at the same moment)
namespace h3::native::game_events
{
    inline constexpr uint32_t kMatchGoesOn = 0;    // after another console has become the host
    inline constexpr uint32_t kBecomeHost = 1;
    inline constexpr uint32_t kGameIsWon = 2;      // the match ends
    inline constexpr uint32_t kRevert = 3;         // back to the last stored place
    inline constexpr uint32_t kRestart = 4;        // the level begins again
    inline constexpr uint32_t kLeave = 5;          // everybody goes home
    inline constexpr uint32_t kWorldIsReady = 6;   // the shared things were counted anew; whoever waits gets the whole state now
    inline constexpr uint32_t kWorldIsEnding = 7;
    inline constexpr uint32_t kNobodyIsNew = 8;  // all players have everything about the game
}
