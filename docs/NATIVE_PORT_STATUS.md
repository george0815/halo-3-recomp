---
title: Native port
nav_order: 9
---

# Native port: where things stand (2026-12-26)

Working notes on the decompilation and native port ([roadmap](ROADMAP.html)
phase 6): read this first, then the roadmap. New to the code? Start with
[H3Native/README.md](https://github.com/george0815/halo-3-recomp/blob/main/H3Native/README.md):
what a native is, how to read one, and how to add one. The files under `private/`
mentioned here are local data (game files, films, generated layouts) that
aren't in the repository.

## Progress

As of 2026-12-26: **3,843 of the game's 22,400 functions rewritten** (17.2%;
15.2% of the code bytes). 3,656 of them are verified by replaying recorded
calls through both versions (5.3 million calls from 22 recordings). Most of the
rest have no recorded calls yet; 15 are left out because some stored bytes
differ (nearly always old values from the stack in unused places, or the bits
of an invalid number). Charts, history and the numbers per
subsystem: [Port progress](progress.html). To update the site:
`tools/re/publish_progress.sh` (replays the recordings, regenerates
`docs/_data/progress.json` with `tools/re/progress.py`, commits only that
file to main and pushes; `--no-replay`, `--no-push`, `--page`). Run it
between porting batches: work in progress counts as rewritten.

## Next steps

1. **Film library (6.1): done.** Ten films (the nine playable campaign
   missions, Sierra 117 to Halo, and an Oddball match recorded with the
   60 Hz fixes), each with a learned mask and reference hashes in
   `private/films/`; `tools/films/run_library.sh` replays them all
   (`--native` adds `check_native.sh`), and does before every release and
   after any change that could touch the simulation ([Testing](testing.html)).
   Since 2026-12-18 the films replay deterministically: compared unmasked
   against raw-hash references (`<film>.rawhash.txt`). Film tests
   wait for sounds that are still being read and for textures that are
   still being unpacked (`H3_RESOURCE_WAIT=1`), and
   hold the sound groups' fades until the level has started, so the
   host's speed doesn't matter. Since 2026-12-25 all nine campaign films
   play the same with the replacements on and off (683,259 ticks, no
   mask, 0 differ). The checksum covers the 4 MB game state; the AI's own
   tables, and those of particles and trails, are checked separately
   (`H3_STATE_HASH_TABLES`): checked on Tsavo and Oddball so far, where
   what differs are values that also change from run to run without the
   replacements, and old values from the stack. On 2026-12-28 all ten
   films were played again with pictures: the game state is the same on
   every tick, and so are 1,190 of 1,192 pictures (the other two differ by
   at most 3 of 255 in a few pixels). Those runs are the references now, and
   `run_library.sh` compares both.
2. **Checking ports (6.1).** While porting, check against recorded calls:
   `tools/films/replay_calls.sh private/calls` (all replacements, about
   an hour per film, or much less for a few functions by name; recordings from
   `tools/films/record_calls.sh`, see
   [tools/films/README.md](https://github.com/george0815/halo-3-recomp/blob/main/tools/films/README.md)).
   The full film library with `--native` is the final check once a
   subsystem is done, and before merging into main.
3. **Tag readers (6.3).** 368 of ~1,590 ported (`H3_REPLACE` readers plus
   the decompiled tag system); 330 checked by call replay (10 films +
   2 wide-window recordings), 0 differed. Continue with the leaf,
   result-only ones: `tools/re/tag_readers.py <defs> --list
   --leaf-pure`, most-called first. Workflow below. The pool of readers
   with recorded calls ran out after batch 12 (the rest write game
   state: 6.4); the leftover no-call readers need new recordings.
4. **Foundations (6.2): done 2026-12-01** (batches 13-18, 284
   functions, all checked by call replay). `H3Native/cseries/` (data
   arrays, strings/CRT, real math, vectors, conversions, function
   evaluators, the CRT math library bit for bit: sin, cos, exp, log,
   fmod, pow, atan2, ...; random, bit vectors, CRC, bitstreams, hash
   tables, linked lists, heap queries) and `H3Native/game/` (game time,
   engine core, records, game-state connect thunks). sin / cos are called
   from their hooks (`cseries/trig.h`). Left on purpose: memcpy/memset,
   atomics and locks, vsnprintf; left for new recordings: bitstream
   encoders and ~50 thunks with no recorded calls.
5. **Simulation (6.4)** started 2026-12-01, subsystem by subsystem, with
   the remaining tag readers ported as part of each. Objects first:
   batch 19 ported 36 (state writers in `objects/object_state_writers.cpp`,
   iterators in `objects/object_iterators.cpp`); batches 20-42 (2026-12-02
   to 12-09) added 471 more across objects, AI, animation, sound state,
   resources, effects and UI records, all verified by call replay, with Halo and Cortana matching
   their film references with every replacement on. Rule for game-state
   writers: a native body has no effect beyond its recorded stores (no
   recompiled callee with side effects), since `H3_CHECK_NATIVE` runs the
   original as well.

## What exists

| Piece | Where | Notes |
|---|---|---|
| Film determinism | `hooks/random_seed.cpp`, `hooks/tick_rate.cpp` (`H3_LOCKSTEP`), `debug/state_hash.cpp` | `H3_RANDOM_SEED` + `H3_LOCKSTEP` + a learned mask: Sierra 117 replays match on all 3,274 ticks |
| Film tools | `tools/films/` | `run_film.sh`, `compare_hashes.py`, `learn_mask.py`, `check_native.sh`, `record_calls.sh` / `replay_calls.sh` (call replay, `H3Recomp/debug/call_record.cpp`), README |
| Cache file reader | `H3Native/cache/cache_file.h`, `tools/h3tags` | header, sections, string ids (all sets), tag names, index |
| Tag layouts | `tools/tagdefs/` -> `H3Native/tags/generated/` (git-ignored, regenerate) | H3EK (via Wine + gdb) merged with Assembly 360 plugins; README has the 5-command pipeline |
| Host tags | `tag_host.h`, `tag_convert.cpp` (generated), `H3Native/tags/tag_host_types.h` | Block<T> keeps host pointer, guest address, storedCount; per-group `<name>_tag` structs and part offsets (`TagPart`) |
| Tag cache | `H3Native/tags/tag_cache.{h,cpp}` | whole map converted at load, lock-free published snapshot, `TagBySlotOf<T>`, `TagPartBySlot<Part>`, `GlobalScenario()`, `GlobalGameGlobals()`; `H3_CHECK_TAGS` reports |
| Decompiled tag system | `H3Native/tags/tags.cpp` (`tag_get` 82087AF0), `H3Native/cache/cache_file_tags.cpp` (load 821A11D0 / unload 821A17E8) | `H3_ORIGINAL=tag_get`, `=cache_file_tags` |
| Calling recompiled code | `H3Native/guest_call.h` | `Call`, `CallIndirect`, `GuestFrame` |
| Replacements | `H3Native/replace.h`, `H3Native/native.h` | `H3_REPLACE_INT/FLOAT(address, name, { body })`, `H3_REPLACE_DOUBLE` / `H3_REPLACE_INT64` for full-width results, `H3_REPLACE_STORES` / `H3_REPLACE_STORES_FLOAT` / `H3_REPLACE_STORES_DOUBLE` for functions that store: body returns optional (nullopt = run the original) |
| Readers | `H3Native/{ai,cinematics,effects,game,interface,items,objects,render,scenario,sound,structures,units,vehicles,weapons}/` (`objects/object_access.h`, `objects/object_reads.h`: shared guest reads) | 368 functions |
| RE tools | `tools/re/tag_readers.py` (annotates a function's tag reads), `tools/re/layout_query.py` (which groups have a field at an offset); `tools/re/progress.py` (progress per subsystem, the [progress page](progress.html)'s data) | |

All of `H3Native/*.cpp` is globbed into the game (H3Recomp/CMakeLists.txt),
except `cache/cache_file.cpp` (H3NativeCache library) and
`tags/generated/` (H3NativeTags library, only if generated).

## Workflow for a reader

1. `python3 -I tools/re/tag_readers.py private/tagdefs/halo3_360.json <addr>`
   and read the listing (`H3RecompLib/ppc`). The annotator is one-pass: it
   loses values across branch merges; confirm groups with
   `layout_query.py`.
2. Write it with `H3_REPLACE_INT`: read host tags; game state (objects,
   players, globals) stays in guest memory (`GuestRef`). Where the original
   reads past a block's end or through null, return `std::nullopt` (the
   original runs). Mind signed/unsigned compares, `slw` shifts >= 32, and
   no-salt slot lookups (`TagBySlotOf`).
3. **Never write guest memory from a reader**, and convert `GuestRef` to a
   plain integer before `&`/`|` (XenonUtils `be<T>` operators used to store
   their result; they're deleted now, so it no longer compiles).
4. Build, then `tools/films/replay_calls.sh private/calls <name>`: every
   recorded call checked, 0 differed. "original hangs on N snapshot(s)"
   isn't a failure: a wide recording window replays later ticks' calls on
   its first tick's memory, and the original itself can loop on that stale
   state (call_record.cpp reruns a hung replacement with only originals). "no recorded calls" means no
   recorded film reaches it: record one that does (or check it with
   `tools/films/check_native.sh` on a film that calls it).

## Known issues

- One intermittent crash: a null indirect call in a GPU interrupt callback
  (sub_821951F8 via DeliverInterrupt), 1 in ~7 check-mode runs, not
  reproduced since. Recompiled indirect calls now abort with
  `[recomp] indirect call to ... lookup entry is null; entries ... are zero`
  if the function table was overwritten: that message tells which.
- Unverified readers: 39 have no calls in the 10 recorded films (all
  `multiplayer_*` globals readers among them: oddball_lr's snapshots are
  mid-game; the readers probably run at map load). Record a point at map load, or
  check them with `tools/films/check_native.sh`. List:
  `tools/films/replay_calls.sh private/calls | grep 'no recorded'`.
- Runtime-change check (game writing tag memory) only ran on mainmenu and
  Sierra 117; run `H3_CHECK_TAGS=1` on the new films.
- XenonRecomp submodule has local patches (incl. the `be<T>` change):
  backup `private/xenonrecomp-halo3.patch`; never `git submodule update`.

## Test assets (private/, not in git)

- `private/films_test/mask4.txt`: Sierra 117 recent-film-0 mask;
  `private/films_test/run_h/hash.txt`: its reference hashes (masked).
- `private/films/sierra117_recent0.mask`: the same mask, kept.
- `private/tagdefs/halo3.json` (H3EK raw), `halo3_360.json` (merged; the
  one to generate from); `private/assembly_ref/plugins` (Assembly plugins).
- Regenerating layouts needs the H3EK tool.exe dump (scratch Wine prefix,
  deleted): `tools/tagdefs/dump_tool_memory.sh "<H3EK>" <work dir>`.
