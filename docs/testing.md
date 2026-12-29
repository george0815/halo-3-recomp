---
title: Testing
nav_order: 5
---

# How changes are tested

Halo 3 is a deterministic simulation: given the same inputs, it computes the
same game state, tick after tick. Its Theater mode saves exactly those
inputs as films. That makes every saved film a test.

## Film hashes

1. **Replay a film** (`tools/films/run_film.sh`): the game starts, the
   script navigates to Theater and plays the film; `H3_STATE_HASH` writes a
   checksum of the 4 MB game state for every tick (one line per tick).
2. **Take away what depends on the PC's speed.** In a film test the clock, the
   sound and the loading of files all follow the game's own time. So two
   replays of a film are the same in every byte of the game state, however
   fast the PC is, and nothing has to be left out of the checksum.
3. **Compare with the reference** (`compare_hashes.py`): the first differing
   tick, and the stretches that differ, point at what changed.
4. **The library** (`tools/films/run_library.sh`) replays every film (one per
   campaign mission, plus multiplayer) against its reference. It runs before
   every release, on both platforms, and after any change that could touch
   the simulation (60 Hz fixes, decompiled functions, the ISO tool's builds).

## The native port

Films say that something is wrong, and when it began. They don't say which of
15,000 rewritten functions it was, and they only see what happens in them. So
each function is also compared with its original on its own:

- **with made-up inputs:** a test program calls both with the same thousands of
  inputs and compares the answers, everything they write, and every call they
  make to other functions. It notes which ways through the original were
  taken, and looks for inputs that lead into the others;
- **with recorded calls:** the same on calls that were recorded in real games
  (`tools/films/record_calls.sh`, `replay_calls.sh`);
- **in the running game:** `H3_LIVE_CHECK` compares them on the calls that
  the game makes at that moment ([how](debugging.html#comparing-all-native-functions-while-the-game-runs)).

Then each film is played twice, once with only the original functions
(`H3_ORIGINAL=*`) and once with all rewritten ones. Both must give the same game
state on every tick, and the same pictures.
On 2026-12-29 four of the nine missions did so from beginning to end: Tsavo Highway,
Floodgate, Cortana and Sierra 117. The other five and the multiplayer film come next.

When a film differs, half of the functions run as originals, and the film shows in
which half the bug is. That half is halved again, and after 14 rounds one
function is left.

## Finding where it diverged

- `H3_STATE_DUMP=<tick>` saves the raw state at a tick; comparing two dumps
  shows which fields differ.
- `H3_STATE_RECORD` records every tick compactly, for the stretch around a
  difference.
- `H3_SNAPSHOT_LEVEL` saves screenshots at chosen moments of the film, so
  two builds can be compared at exactly the same moment.

## Pictures

Rendering isn't in the game state, so the library also saves pictures at
fixed moments of each film and compares them with the reference pictures
(`tools/films/compare_frames.py`). That finds a change, not whether the
picture was right to begin with. For that there are GPU captures (F9/F10, per draw)
and comparisons with the same frame in [Xenia](https://github.com/xenia-project/xenia).

The details are in `tools/films/README.md` in the repository.
