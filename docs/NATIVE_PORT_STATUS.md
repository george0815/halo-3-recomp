---
title: Native port
nav_order: 9
---

# Native port: where things stand (2026-12-29)

The recompiled game consists of about 22,400 functions that a program translated
from the Xbox 360's machine code. The native port replaces them, one at a time, with
C++ that people can read ([roadmap](ROADMAP.html), phase 6). This page says how far that
is, how we know that it works, and what comes next.

New to the code? Start with
[H3Native/README.md](https://github.com/george0815/halo-3-recomp/blob/main/H3Native/README.md):
what a "native" function is, how to read one, and how to change one. The files under
`private/` that this page mentions are local data (the game's files, films, recordings).
They aren't in the repository.

## In short

- **Every function of Halo 3's own code is rewritten**: 15,628 of 22,400 functions, 75.5 % of
  the code bytes. That is the AI, the physics glue, weapons and vehicles, scripts, menus, the
  display, sound, drawing, saved films, and the network code.
- What still runs as recompiled code are **libraries that Bungie didn't write**: Havok (physics),
  the console's C library and system library, Direct3D 9, Bink (videos) and XMA (sound decoding).
  They go in other ways: [below](#what-comes-next).
- The rewritten functions still work on **the console's memory layout**: big-endian numbers at
  the same addresses as on the Xbox 360. That is what allows it to switch any function back to the
  original at any time and compare. It also means that 4K, ultrawide and more than 60 frames a second
  aren't there yet: they need the next steps.

Charts and the numbers for each subsystem: [Port progress](progress.html).

## How we know that it works

A function that is rewritten has to do exactly what the original does, down to the last bit. There
are four checks, from small to large:

1. **Made-up inputs, for each function.** A test program gives a rewritten function and its
   original the same thousands of made-up inputs, and compares every answer, every byte that they
   write, and every call to other functions. It also watches which ways through the original's code
   were taken, and looks for inputs that lead into the others. Nearly every
   function has a result. Most give exactly the same; about 600 still show a difference, which was read by hand
   and has a reason, for example a value that nobody reads. The newest changes still wait for this test
   (`tools/twin/`).
2. **Recorded calls.** Recordings of real play hold thousands of calls with the memory around
   them; both versions are run on them (`tools/films/replay_calls.sh`).
3. **While the game runs** (Linux): `H3_LIVE_CHECK` compares a function with its original each time the
   running game calls it.
4. **Whole films.** Halo 3's Theater mode saves the inputs of a game, and playing a film works
   out the whole game again. Each film is played once with only the original functions and once
   with all of ours. Then the game state must be the same on every tick, and so must the pictures.
   On 2026-12-29 that was so for four of the nine missions: Tsavo Highway, Floodgate, Cortana and Sierra 117.
   The other five and the multiplayer film are compared next.

More about the films: [Testing](testing.html).

The comparison also found bugs of the original game. We keep them, and the comment above the
function says so: a film that was recorded with a bug only plays the same with it.

## What comes next

| Step | What it brings |
|---|---|
| **Milestone B**: the game's data in the PC's own layout | The state of the game becomes normal C++ structures. Until then every read and write turns the bytes around |
| **Milestone C**: a renderer of our own | Today a stand-in for the Xbox 360's graphics chip draws the picture. Rewritten drawing code that talks to Vulkan directly allows 4K, ultrawide and high frame rates |
| **The platform**: files, threads, network, sound, video | The parts that imitate the console's system go away one after the other |
| **Milestone D**: no recompiled code but Havok | Havok comes last: [6.8](ROADMAP.html) says why |

Milestone A (the game's tags, its data files, as C++ structures) was reached in October 2026.

The films cover the nine missions of the campaign and one multiplayer match (Oddball). For the
rest of multiplayer, Forge and the menus, the port relies on the first three checks so far. Films of
those are next.

## What exists

| Piece | Where |
|---|---|
| The rewritten functions | `H3Native/`, one folder for each part of the game; [its README](https://github.com/george0815/halo-3-recomp/blob/main/H3Native/README.md) lists them |
| How a function is replaced | `H3Native/replace.h`: `H3_REPLACE_INT(address, name, { body })`. `H3_ORIGINAL=<name,..>` (or `*`) runs the originals instead |
| The game's own names | `H3Native/types/`: texts, menus, behaviors of the AI, what bodies can do, network states, pictures, shaders. The game has lists of them, and tools in `tools/re/` read those |
| Descriptions of whole systems | `H3Native/types/game_systems.md` (what the game consists of), `object_parts.md`, `animation_codecs.md` |
| Tags as C++ structures | `tools/tagdefs/` makes them from the definitions of Halo 3's editing kit; `H3Native/tags/tag_cache.h` turns a whole map into them when it is loaded |
| Film tests | `tools/films/` ([README](https://github.com/george0815/halo-3-recomp/blob/main/tools/films/README.md)) |
| Tools for reading the original | `tools/re/` ([README](https://github.com/george0815/halo-3-recomp/blob/main/tools/re/README.md)): listings, constants, callers, names, progress |

All `.cpp` files in `H3Native/` are built into the game (`H3Recomp/CMakeLists.txt`), except
`cache/cache_file.cpp` (a library of its own) and `tags/generated/` (only if it was generated).

## Known limits

- Functions that nothing in the recordings and films calls (mostly the network code for Xbox Live,
  which no longer exists) are only checked with made-up inputs.
- Many names are ours. The game's executable holds no names of functions, only some lists (scripts,
  behaviors, menus). A name that describes what we saw carries the note *(name unconfirmed)*.
- The XenonRecomp submodule has local changes: never run `git submodule update`.
