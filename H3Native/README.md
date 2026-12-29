# H3Native: the game, rewritten by hand

This folder holds hand-written C++ versions of Halo 3's functions: the
native port (phase 6 of the [roadmap](../docs/ROADMAP.md)). Read this page
first; it explains what a "native" is, how to read one, why some of the code
looks unusual, and how to add your own.

## The big picture in four sentences

1. Halo 3 shipped as an Xbox 360 program: PowerPC machine code, no source.
2. XenonRecomp translated every one of its ~22,400 functions into C++ that
   imitates the processor instruction by instruction (`H3RecompLib/ppc/`,
   generated, unreadable: `ctx.r11.u64 = ctx.r3.u64 + 12;` line after line).
3. Each file here replaces some of those generated functions with readable
   C++ that does the same thing. Such a replacement is called a **native**.
4. Every native is checked against the generated original (the *oracle*)
   by replaying thousands of recorded calls through both and comparing every
   result and every byte written ([Checking a native](#checking-a-native)).

The game still runs on the console's memory layout while this happens:
natives read and write the same guest memory the original would, in the
same big-endian format, through small helpers (`Load32`, `Store16`, ...).
Moving the data itself to normal C++ structures comes later, subsystem by
subsystem ([roadmap](../docs/ROADMAP.md) 6, "Native").

## Where things are

| Folder | What is in it |
|---|---|
| `ai/` | Actors (AI characters), squads, clumps, props (what an actor knows about), paths, behaviours |
| `cache/` | Reading the game's map files (cache files) |
| `cinematics/` | Cutscene support |
| `cseries/` | Basics shared by everything: math, strings, bit vectors, random numbers, the processor's float rules (`ppc_float.h`) |
| `effects/` | Particle effects, decals, lights spawned by effects |
| `game/` | Game rules, game time, players, saved films, sessions, and the simulation's small helpers (`simulation_*.cpp`) |
| `interface/` | HUD and menus |
| `items/`, `units/`, `vehicles/`, `weapons/` | Those object types |
| `objects/` | Objects in general (anything placed in the world): positions, parts, animation, attachments; the largest folder |
| `render/` | The rasterizer's device state (what the GPU is told to do) |
| `scenario/`, `structures/` | The level: its scenario tag and its BSP (geometry, clusters, portals) |
| `sound/` | Sound playback state |
| `tags/` | Tags: the game's data files (`tags.h`, generated layouts in `tags/generated/`) |
| `types/` | The type database: game state slots and fields (see its README) |

Core headers in this folder:

| File | What it gives you |
|---|---|
| `replace.h` | `H3_REPLACE_INT` and friends: declaring a native |
| `native_helpers.h` | The everyday helpers (`Real`, `Store32`, `True`, `ObjectOf`, `NextRandom`...), each explained; new files include this |
| `guest_call.h` | `Call(...)`: calling a function that is still generated; `GuestFrame`: stack space for buffers |
| `native.h` | The switches every native honours (`H3_ORIGINAL`, `H3_CHECK_NATIVE`) |
| `missed_stores.h` | The checker that catches writes a native forgot |
| `objects/object_reads.h` | `Load8/16/32`, `LoadFloat`, `Single`, `TlsSlot`, `RawTagAddress` |
| `cseries/ppc_float.h` | The PowerPC's float rules: `Fctiwz`, `FlushModeOff`, `LoadDouble`, `Srd` |

Helpers for one part of the game each. Look here before you write something yourself; every header begins with an
explanation of what it is about, which also makes them a good introduction to that part:

| File | What it is for |
|---|---|
| `objects/call_helpers.h` | The everyday helpers for natives that call others: `Real`, `StoreFloat`, `TlsElement`, `Data`, `CallMethod`, `NextRandomUnit`, ... |
| `game/game_state_layout.h` | Names for places in memory that many files need |
| `cseries/vectors.h`, `cseries/four_numbers.h` | Places and directions (x, y, z); calculating with four numbers at once |
| `cseries/whole_numbers.h` | Dividing and shifting as the console does it (dividing by 0 gives 0 there) |
| `cseries/random_seeds.h` | The two kinds of random numbers, and why only one of them must be the same everywhere |
| `cseries/bit_streams.h`, `game/change_writer.h`, `game/shared_values.h` | Messages to other consoles: packed bit by bit, only what has changed |
| `game/state_pieces.h` | How a part of the game gets its memory when the program starts |
| `game/screen_marks.h`, `game/next_goal.h`, `game/forge.h`, `game/match_statistics_layout.h` | Multiplayer: marks on the screen, the next hill, Forge, the statistics |
| `ai/what_actors_know.h`, `ai/actor_wishes.h` | AI: what characters know about others; how a behavior says where its character should go and look |
| `interface/widget_kinds.h`, `interface/menu_events.h`, `interface/page_parts.h` | Menus: what a page consists of, what happens when a button is pressed |

And the game's own names for its numbers, so that nobody has to read `42` in the code:

| File | Names for |
|---|---|
| `types/string_names.h`, `types/menu_names.h` | Numbers that stand for texts ("string ids") |
| `types/behavior_names.h`, `types/motor_names.h`, `types/speech_names.h` | What AI characters do, what bodies can do, what characters talk about |
| `types/network_names.h`, `types/simulation_kinds.h`, `types/shared_things_names.h` | Sessions, how consoles work together, what they tell each other |
| `types/character_names.h`, `types/weapon_names.h`, `types/graphics_names.h` | Kinds of characters and weapons; pictures and shaders |
| `types/variables_*.h` | The game's single variables, by subject |

## Anatomy of a native

A real one (`cseries/geometry_math_calls.cpp`), with every line explained:

```cpp
// Grows a rectangle until it contains every point.
//   In:  r3 rectangle {least x, most x, least y, most y}; r4 how many points; r5 points {x, y}
//   Out: the rectangle, changed in place; r3 unchanged
// (name unconfirmed)
H3_REPLACE_INT(82156290, bounds2d_add_points, {
    uint32_t bounds = ctx.r3.u32, points = ctx.r5.u32;
    int32_t count = int32_t(ctx.r4.u32);
    for (int32_t i = 0; i < count; ++i)
    {
        uint32_t point = points + uint32_t(i) * 8;
        if (Real(bounds) > Real(point))
            Store32(bounds, Load32(point));
        ...
    }
    return bounds;
})
```

- **`H3_REPLACE_INT(82156290, bounds2d_add_points, { ... })`** replaces the
  generated function at address `0x82156290` (its name there is
  `sub_82156290`). The name is ours: the game kept no names, so most are
  descriptions of what the code does, marked *(name unconfirmed)*.
  `INT` means the result goes back in register r3; `H3_REPLACE_FLOAT` /
  `H3_REPLACE_DOUBLE` return in f1.
- **`ctx.r3.u32`, `ctx.r4.u32`, `ctx.r5.u32`** are the arguments. The
  PowerPC passes the first eight integer arguments in registers r3 to r10
  and floating-point ones in f1 to f13; `ctx` holds them all.
- **`bounds`, `points`, `point`** are *guest addresses*: 32-bit numbers that
  point into the console's memory, not C++ pointers. You read and write
  through helpers: `Load32(address)`, `Store32(address, value)`,
  `Real(address)` (a float), `Load16`, `Load8`, and so on. They handle the
  big-endian byte order for you.
- **`return bounds;`** puts the result in r3. A native may also
  `return std::nullopt;` to say "I can't handle this case": the original
  then runs instead. That is how a native leaves odd inputs to the oracle.

### Calling other functions

```cpp
H3_GAME_FUNCTION(8209B308, vector3d_normalize);   // at the top of the file
...
Call(ctx, base, vector3d_normalize, direction);   // in the body
```

- **`H3_GAME_FUNCTION(address, name);`** says which function of the game a
  name stands for. It doesn't matter whether that function is a native
  already: the call goes to the native if there is one, and else to the
  generated original.
- **`Call(ctx, base, name, arg1, arg2, ...)`** puts the arguments in r3, r4,
  and so on, calls the function and returns its r3 (a float result is in
  `ctx.f1.f64` afterwards). `CallIndirect(ctx, base, address, ...)` does the
  same for a function whose address the game has in memory.
- A few functions have no name yet: `Call(ctx, base, sub_XXXXXXXX, ...)`.

You don't have to look up names or write the lines at the top yourself.
Write the call with the address, `sub_8209B308`, and then run
`python3 tools/re/naming/call_names.py H3Native/<your file>.cpp`: it puts the
names in and adds the lines. (Names of library functions, such as
`memory_copy`, are in `tools/re/naming/library_names.txt`.)

## Reading the comments

The comment above a native starts with one plain sentence saying what it does, then lists what goes in and
what comes out:

```text
// Picks how long the actor waits before it reacts.
//   In:  r3 actor handle; r5 range {+40 shortest, +44 longest, in seconds}
//   Out: actor +2316 = the delay in ticks
// (name unconfirmed)
```

When nobody knows yet what something is for, the comment says so. Write new comments this way: first what
it does for the game, in words a newcomer understands, then the registers and offsets.

Inside the function, comment every step, and say why as well as what: what a mask keeps, why a number is
multiplied by 16, what a strange constant stands for, why something is rounded twice. For example:

```cpp
// Bits are kept 32 to a word. i >> 5 (divided by 32) is which word the bit is in, and << 2 (times 4) turns
// that into bytes
uint32_t word = objects::Load32(owner + ((uint32_t(i >> 5) + baseWord) << 2));
```

`H3Native/game/game_time.cpp` is a good file to copy the style from.

Older files use a denser form on one line, `name(r3 actor, r4 out) -> bool: what it does`. They are being
rewritten file by file. In both forms:

| You see | It means |
|---|---|
| `(r3 actor, r4 out)` | The arguments: register and what it holds |
| `-> bool`, `-> r3`, `-> f1` | What it returns (`-> r3`: whatever r3 holds at the end, often an argument passed back) |
| `+1196` | Offset 1196 bytes into the thing being described: `actor + 1196` |
| `s16`, `u8`, `f32` | Signed 16-bit, unsigned 8-bit, 32-bit float field |
| `{+4 time, +8 count}` | A structure's fields by offset |
| `TLS 92` | Game state slot 92: a pointer the game keeps per thread to one of its big tables. Slot names and sizes: `types/game_state_slots.h` (92 = actors, 2700 bytes each; 96 = players; 168 = objects) |
| `names::kHead`, `string id` | The game compares numbers in place of short texts. `types/string_names.h` has the original names; `tools/re/string_ids.py` looks up others |
| `behaviors::kCover` | What an AI character does, by the game's own number and name: `types/behavior_names.h`, which also explains what the functions `behavior_<name>_wants`, `_begin`, `_check`... are for |
| `surfaces::kAlbedo`, `shaders::kCopy` | A picture that the game draws into, or one of its own shaders: `types/graphics_names.h` |
| handle, datum | A reference into such a table: index in the low 16 bits, a "salt" in the high 16 that catches stale references |
| `NONE` | `0xFFFFFFFF` (-1): no handle / not found |
| `0x8202251C  // lis -32254 + 9500` | An address in the game's image; the comment shows how the original code builds it (two 16-bit halves), so you can find it in the listing |
| `sub_820C9B58` | A function of the game by its address; it has no name yet |
| `H3_GAME_FUNCTION(8209B308, vector3d_normalize);` | From here on `vector3d_normalize` stands for the game's function at 0x8209B308 |
| `(name unconfirmed)` | The name describes the behaviour; it may not be what Bungie called it |
| `(name from the game's own list of behaviors: "cover")` | The game has a list of these names with their functions, so this one is certain |
| `(name from the game's own list ...)` | The real name: the game has a table of all functions that level scripts can call, and this is one of them (or the one it calls to do the work) |

Fields named by offset (`actor + 1196`) are the code's honest state: the
structures are still being worked out. `types/game_state_fields.h` lists
every field the natives use; names come as they are confirmed.

## Why some code looks strange: exactness

A native must produce **bit-for-bit** the same results and writes as the
original, or saved films (recorded games replayed from inputs) drift. That
forces a few habits that look odd at first:

- **`Single(x)`** rounds a double to float precision. The PowerPC computes
  in double and rounds to float after each single-precision instruction;
  so does the native, at the same points.
- **`Single(a * b + c)`, never `std::fma`.** The generated code does
  multiply-add as a plain `a * b + c` in double (not fused), so natives do
  too.
- **`if (!(x <= y))` instead of `if (x > y)`.** They differ when a value is
  NaN (not a number): the comparison is written so NaN takes the same branch
  the PowerPC's does.
- **`ppc::FlushModeOff flushModeOff(ctx);`** makes the host's float unit
  treat tiny (denormal) numbers like the console does, for the block it is
  in.
  A game function that uses vector code can leave the other mode switched
  on when it returns; `Call(...)` puts the mode back, so a native doesn't
  have to think about it.
- **`ppc::Fctiwz(x)`**: float to int conversion with the PowerPC's rules for
  overflow and NaN.
- **`int16_t(Load16(...))`, `int8_t(Load8(...))`**: sign extension exactly
  where the original sign-extends.
- **Writes in the original's order**, even reads that look redundant: the
  checker compares every byte, and another thread could see the order.
- **`GuestFrame frame(ctx, base, N)`** reserves stack space where the
  original had its local buffers, at the same addresses, for callees that
  write through pointers into them.
  `N` is the size of the original's stack frame minus 80. The same frame
  holds a call's ninth and later values, which don't fit in registers.
- **`Whole{value}`** passes all 64 bits of a register to a callee. `Call`
  normally passes 32, which is right for addresses, handles and numbers, but
  cuts a pair of flags or a 64-bit key in half.
- **`KeptRegister keep(ctx.r26, value);`** puts a value in a register that
  callees save on the stack (r14 to r31, f14 to f31). Few functions need it:
  those where the game later reads what such a save left behind.
- **`ctx.r4.u32` passed on unchanged, or `ctx.r8.u64` left alone** where the
  original relied on a register keeping whatever an earlier call left in
  it. The comment says so when it happens.

## Changing a native

Every function of Halo 3's own code has a native now, so the work is to make them clearer and to correct them.

1. **Read the original** if you change what the code does, not only names and comments. `python3 tools/re/port.py asm ADDR`
   shows its PowerPC listing, `port.py fn ADDR` the generated C++, `port.py const lis,offset` a constant.
2. **Change it** in the file of its subsystem, and keep the comment above it true. Include `native_helpers.h` for the usual
   helpers.
3. **Build**: `cmake --build build/dev`.
4. **Check it** (next section).

`tools/re/README.md` describes every tool; `docs/NATIVE_PORT_STATUS.md`
says where the port stands.

## Checking a native

- **Made-up inputs (every native):** `tools/twin/compare.sh <name, address or file>` gives the native and its original the same
  thousands of made-up inputs, and compares the calls, everything they write, and the result. It takes seconds and needs no
  recording ([twin test](../tools/twin/README.md)).
- **Replay check:** recordings of real play
  (`tools/films/record_calls.sh`) capture thousands of calls with the
  memory around them. `tools/films/replay_calls.sh <recording> <names>`
  runs each recorded call through the native and the original and reports
  any different result or write (`MISSED STORE`: the original wrote a byte
  the native did not; `CALLEE STORE`: a function both call wrote something
  different). Zero differences on every recording is the bar.
- **Changed inputs (after the replay check):**
  `tools/films/fuzz_calls.sh <recording> <names>` takes the same recorded
  calls, but changes some of the values the function reads, again and
  again. So it also tests the branches that the recorded moment didn't
  need, where most of the bugs that films found had been hiding. Read
  what it reports: some inputs can't happen in the game.
- **During the game (Linux):** `H3_LIVE_CHECK` compares the native with the
  original each time the running game calls it
  ([how](../docs/debugging.md#comparing-all-native-functions-while-the-game-runs)).
  It sees the values that a function really gets, so it finds what changed
  inputs miss. The first bug it found was one wrong digit in an address:
  the larger of two numbers is used there, and the wrong one of them rarely
  was the larger.
- **Read the jumps twice.** Most mistakes that were found late had the same
  cause: an `if` in the original that skips only one step, where the native
  returned early or put the following steps inside the `if` as well. Look up
  the exact address each branch jumps to, and ask what still runs there. This
  matters most for functions that no recording calls, where only reading
  protects us.
- **Switches:** `H3_ORIGINAL=name1,name2` (or `*`) runs the originals
  instead of those natives, to bisect a problem; `H3_CHECK_NATIVE=1` runs
  both on every call in a live game.
- **Films (after a whole subsystem):** the saved-film library replays
  complete games and compares every tick's state hash
  ([testing](../docs/testing.md)).

## Words you will meet

| Word | Meaning |
|---|---|
| object | Anything placed in the world (a crate, a weapon, a vehicle, a character's body) |
| unit | An object that can be controlled: biped (on foot) or vehicle |
| actor | The AI controlling a unit |
| squad / clump / prop | AI groups; a clump is actors fighting together; a prop is what an actor knows about another object |
| tag | One of the game's data files (a weapon's stats, a model, a sound); `'bipd'`, `'weap'` are tag group codes |
| data array | One of the game's fixed-size tables (actors, objects, effects), reached through a TLS slot |
| game state | Everything the simulation keeps between ticks; saved films replay it |
| tick | One simulation step (30 per second in campaign) |
| BSP | The level's geometry |
