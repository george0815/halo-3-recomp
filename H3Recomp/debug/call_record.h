// Function-level call recording and replay (docs/ROADMAP.md 6.1): checks
// decompiled replacements against their recompiled originals in seconds,
// without running the game.
//
// Recording (a build with -DH3_RECORD_CALLS=ON, H3_ORIGINAL=*;
// tools/films/record_calls.sh):
//
//   H3_RECORD_CALLS=<dir>         where to write
//   H3_RECORD_TICKS=<t>[,<t>...]  level times (state_hash.h) to record at
//   H3_RECORD_WINDOW=<n>          ticks of calls per snapshot (default 1)
//   H3_RECORD_MAX_CALLS=<n>       how many different calls of each function to keep (default 64)
//   H3_LOG_SEED=<address>         without recording: each time the game's own version of that function runs, print the
//                                 last changes of the shared random numbers' seed and which function saw each. For two
//                                 runs that rolled different numbers where no state hash looks
//
// At each listed tick the whole guest memory is saved (<dir>/tick_<t>.mem,
// a sparse file: byte offset = guest address) and, for the next n ticks,
// the entry registers of every distinct call of every function
// (<dir>/tick_<t>.calls; up to kMaxCallsPerFunction per function). Calls
// from later ticks of a window replay on the snapshot from its start: both
// versions still see the same memory, but rarer functions get covered.
//
// Replay (any build; H3Recomp <xex> --replay-calls <dir> [<name|address>,...]):
// for each snapshot, loads the memory, rebuilds the host tag cache, and
// calls every registered replacement with each recorded call's registers
// under H3_CHECK_NATIVE (native body, then the original, compared). Both
// run on the same snapshot, so the original is the reference and nothing
// about what it reads needs recording. Each function runs in a child
// process (stores and hangs stay contained). Prints per replacement: calls
// checked, differences (the first ones described), or no recorded calls.
//
// Linux only (pagemap, fork); elsewhere recording is off and replay says so.

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace h3::debug
{
    // Called by OnGameStateCopy each tick with the level time: opens and
    // closes the recording windows (H3_RECORD_CALLS).
    void OnRecordTick(uint32_t levelTime);

    // H3Recomp <xex> --replay-calls: returns the process exit code (0 when
    // every replacement with calls matched, 1 otherwise). only is a comma
    // list of replacement names or hex addresses (empty: all).
    int ReplayCalls(const std::filesystem::path& directory, const std::string& only);

    // H3Recomp <xex> --fuzz-calls: the same with changed inputs. A recording only holds what happened in that
    // moment, so whole parts of a function may never have run. Here some of the values that the original reads are
    // changed (0, 1, one more...), again and again, going on from the inputs that brought it to a new place. Both versions
    // have to do the same each time. Needs a build with -DH3_LOG_LOADS=ON; H3_FUZZ_TRIES tries for each function
    // and snapshot (60), H3_FUZZ_SNAPSHOTS how many snapshots (all), H3_FUZZ_SEED other random changes.
    // Not every difference is a fault: the input may be one that can't happen in the game.
    // H3_FUZZ_BORROW=1: test the functions that have no recorded call, with the arguments of other functions' calls.
    // With H3_FUZZ_STACK=1 instead: lists functions of the original game that use stack memory before it is written.
    int FuzzCalls(const std::filesystem::path& directory, const std::string& only);
}
