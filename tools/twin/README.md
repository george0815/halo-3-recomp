# The twin test

Does a native (our version of one of the game's functions, `H3Native/`) do exactly what the original function does? This
test runs both with the same made-up registers and the same made-up memory, some hundred times, and compares what they
do: the functions that they call, all arguments, everything that they write to memory, and the result. It doesn't need the
running game, and it only takes a few seconds for each native. It also looks at which ways the original goes at each `if`,
and searches for inputs that lead into the other ones.

(These scripts are new here. They work, but nobody has tried a first build from an empty folder yet, so the time and the size
below are estimates.)

It finds most mistakes long before a film does ([film tests](../films/README.md)), and it says where they are. But it
doesn't replace the films: read [what it can't see](#what-it-cant-see).

## How to use it

The game's code must have been recompiled (`tools/recompile.sh`, see [building](../../docs/building.md)); it needs
`clang++`, `make` and `python3`. Everything that it makes goes to `build/twin` (set `TWIN_BUILD` for another folder, about
1 GB).

```sh
tools/twin/compare.sh device_set_position_immediate            # one native, by its name ..
tools/twin/compare.sh 82358AE8 8209B308                        # .. or by its address
tools/twin/compare.sh objects/motion_limit_writers.cpp         # all natives of a file
tools/twin/compare.sh list.txt                                 # all that are named in a text file, one in each line
tools/twin/compare.sh all                                      # everything (many hours)
```

The first time it compiles all of the original functions, which takes about half an hour. After that only the source files
that you want to test, and only if they have changed.

| Option | What it does |
|---|---|
| `-n N` | Random inputs for each native (100) |
| `-t N` | Seconds to search for inputs that reach the rest of the function (2) |
| `--tame` | Only inputs as the game could have them, see [below](#ordinary-and-tame) |
| `--wide` | Called functions may write anywhere behind an address that they get. Normally they only write where the real ones do, as far as that is known. Reaches more ways, but some of them can't come up in the game |
| `--fill` | Filling memory (`memset`) fills in a wrong number. Shows natives that leave out a store because "it is 0 already" |
| `--long` | Everything may take 16 times as long. For large functions that say `NOTHING` |
| `-v ADDRESS SEED` | Shows both runs of one input |
| `--loads` | With `-v`: also every number that the original loads |
| `-j N` | So many compilers and tests at the same time |

## What it prints

A native that does the same as its original:

```
82358AE8 device_set_position_immediate same inputs 100 stopped 0 fell 0 ways 4/4
```

* `same`: no difference that counts.
* `inputs`: so many inputs were compared.
* `stopped`: with so many the original itself didn't come to its end, so there was nothing to compare. That is normal: a
  made-up number used as an address, a loop that goes through all of the memory.
* `fell`: so many times the native gave no value (`std::nullopt`), which means "run the original instead".
* `ways 4/4`: each `if` has two ways (it jumps, or it goes on), a `switch` has one for each case. All of them were gone.

**The ways matter as much as `same`.** If only 10 of 50 were gone, nobody has looked at the other 40. The next line then
names some that are missing: `not gone: 82358B04+ 82358B2C-`. The number is the address of the branch in the original
(`tools/re/port.py asm 82358AE8` shows it), `+` means it never jumped, `-` it always did, `#3` is case 3 of a switch. Try
`-t 20`, then `--wide`, and compare what is left with the original by eye.

Instead of `same` there can be:

| Word | What it means |
|---|---|
| `DIFFERS` | There is an input with which the native does something else |
| `REREADS` | It only differs if a called function changes a number in memory that was read before. Mostly the native keeps a number that the original reads again after the call (or the other way around) |
| `NOTHING` | With no input could both be compared: the original never came to its end, or the native always gave no value |
| `NO ORIGINAL`, `NOT TESTED` | There is no such function; there is no such native, or its file doesn't compile |

### A difference

Here somebody has written `if (positionGroup != 0)`, but in this game "none" is mostly -1 and not 0:

```
82358AE8 device_set_position_immediate DIFFERS inputs 100 stopped 0 fell 0 ways 4/4 C7 ~14
    C seed 42910043635412 call 0: native calls 820E2C20, original 82358BA8
    ~ seed 42690666918001/p0.4=1 call 0: native calls 82358BA8, original 820E2C20
```

`C7` means that 7 inputs show a difference of the kind `C`; the next line has one of them. Already the first call (they are
counted from 0) goes to another function than in the original. The big number is the input, and `-v` shows both runs of it:

```
$ tools/twin/compare.sh -v 82358AE8 42910043635412
  original call 0: 82358BA8 (r3=00000000 f1=30 )
  original call 1: 820E2C20 (r3=A507B420 )
  ways of the original (+ jumps, - doesn't): 82358B04- 82358B2C-
  native   call 0: 820E2C20 (r3=A507B420 )
```

The original calls 82358BA8 with the group 0, and the native leaves that out.

And here the native reads a number before a call, and stores it after it:

```
82358AE8 device_set_position_immediate REREADS inputs 101 stopped 0 fell 0 ways 4/4 M1
    M with changes, seed 3051898875162/cAF750162.4=FFFEBFFF:0 memory AF750160 native 00000001, original 0000FFFE, before 00000001
```

The called function could change that number, and then the native would undo the change. The test has done just that:
`/cAF750162.4=FFFEBFFF:0` puts another number there during call 0.

The kinds:

| Letter | What differs |
|---|---|
| `C` | A **c**all: another function, one too many, one too few |
| `A` | An **a**rgument of a call |
| `U` | The **u**pper half of an argument with 8 bytes |
| `B` | What a called function finds **b**ehind an argument: the native has filled in something else there |
| `S` | An address on the native's own **s**tack. Mostly it hands over an address of its own where the original hands on one that it was given |
| `M` | **M**emory after the end |
| `R` | The **r**esult in `r3` |
| `F` | The result, if it is a **f**raction (`f1`) |
| `L` | The result is a fraction, but the native gives a whole number, so it gets **l**ost: use `H3_REPLACE_FLOAT` or `H3_REPLACE_DOUBLE` |
| `H` | The native doesn't come to its end (it **h**angs), but the original does |
| `N` | Only the native looks at an address near 0, so it uses something that isn't there. Perhaps it has forgotten to ask for that |
| `T` | It only differs if there is another number in one of the game's **t**ables, which never change. Doesn't count |
| `~` | It says little: the original itself uses addresses near 0 here, or nobody looks at this result. Doesn't count, but see below |

### The text of an input

`33369138943964` is the seed: all numbers of this input are made from it. Behind it there can be `/` and changes, which the
search has put in: `/a2=FFFFFFFF` the answer of call 2, `/r0.4=7` the first argument (`r3`), `/mA5003A54.4=1` four bytes in
memory at A5003A54, `/s..` a number that a called function writes to the stack, `/c..` one that it changes somewhere else. A
`t` behind the seed stands for `--tame`. Always copy the whole text for `-v`.

### Ordinary and tame

Ordinary inputs are wild: half of the numbers that a function uses as addresses lead to nowhere. In the test every address
can be read, so that is no problem, but such an input sometimes shows a difference that can't come up in the game. With
`--tame` the test puts in an address wherever the original needs one. It takes longer, and shows far fewer differences.

Start without it. If something differs, or if there is only `~`, run the native once with `--tame`: a real mistake mostly
shows there, too, and then with an input that is easier to understand. A `~` can hide a real mistake!

## What it can't see

* **`same` means little if few of the ways were gone.**
* **Called functions don't really run.** They get a stand-in that notes the call, gives a made-up answer and writes made-up
  numbers to where the real function writes. So the test shows whether each function is right by itself, not whether the
  game works.
* **Our own additions.** Behind a hook (`H3_REPLACE_BEHIND_HOOK_`) only the native itself is compared. Some originals have a
  hook in their middle that calls something of our program; they end with `NOTHING`. So do natives that read our own copies of
  the level's definitions (`tags/tag_cache.h`): here no level is loaded, and they always leave it to the original (`fell`).
* **Time and other threads.** Functions that measure time differ each time (`rdtsc`). Whether two threads get in each
  other's way doesn't show.
* **What stands on the stack by accident.** The game has functions that read a number which they never set. The test only
  compares what a called function finds in places that somebody has filled.
* **Numbers that never come up in the game.** A difference with an index of 40,000 for 16 players isn't always worth a
  change. But think twice: where the original does something odd, let the native do the same. It costs nothing.

## What is usually behind a difference

Read the original at the place of the difference (`tools/re/port.py asm ADDRESS`). Mostly it was one of these:

1. **A number is read at another time.** The original reads it again after a call, or keeps the one from before (`REREADS`).
   The same goes for stores: one that comes before a call must stay before it.
2. **"None" is -1, or 0.** `cmpwi r3,-1` is `== kNone`, `cmplwi r3,0` is `== 0`. A test that is missing altogether shows as
   `N` or `H`.
3. **With or without a sign.** `lha`, `extsh` and `extsb` keep the sign, `lhz` and `lbz` don't. `cmpw` compares with
   sign, `cmplw` without. A short number that is counted up can wrap around.
4. **An argument is missing.** The original often leaves an argument in its register for the next function (`r4` was never
   touched, so the called function gets it, too). The native has to hand it on.
5. **A structure on the stack isn't complete** (`B`). The original stores a number there that looks useless, but the called
   function reads it.
6. **Comparing fractions.** If one of them is "not a number" (0 / 0), then neither `a < b` nor `a >= b` is true. `blt` is
   `a < b`, but `bge` is `!(a < b)` and `ble` is `!(a > b)`.
7. **Rounding.** `fmadds` rounds once, so it is `Single(a * b + c)`. `fmuls` and then `fadds` round twice:
   `Single(Single(a * b) + c)`. The last bit of a position is enough to let a whole film go another way.
8. **A random number too many, too few or too late** (`C`). Nothing looks wrong at first, but from then on everybody gets
   other random numbers.
9. **All 8 bytes count.** Sets of up to 64 bits, sums of handles: `Load64`, `H3_REPLACE_INT64`.
10. **The result.** Functions "without a result" leave something in `r3`. If a caller hands it on, it counts:
    `return ctx.r3.u32;`.
11. **The stack pointer.** `ctx.r1` must be read before a `GuestFrame` moves it, if a place of the caller is meant.

Not a mistake of the native, for example: two places that lie on top of each other only in the test, or a table's address
that changes during a call.

## How it works inside

`src/main.cpp` begins with a short description; read it first. `src/twin.h` names what is in each file.

| File | What it does |
|---|---|
| `compare.sh` | Builds what is missing, and starts the test |
| `prepare.py` | Writes the notes, the stand-ins, the facts and the Makefile into the build folder |
| `listing.py` | Reads the recompiled functions back as PowerPC instructions |
| `facts.py`, `upper_halves.py` | Find out about each function: which arguments it reads, where it writes to, whether anybody reads its result, .. |
| `add_notes.py` | Puts notes into the originals: at each load, comparison and branch |
| `src/main.cpp`, `src/test_native.cpp` | Options, processes; the inputs for one native, and the line about it |
| `src/run.cpp`, `src/memory.cpp`, `src/inputs.cpp` | One run: registers, memory and the made-up numbers for them |
| `src/calls.cpp`, `src/compare.cpp` | Notes and compares the calls; memory and results |
| `src/ways.cpp`, `src/sources.cpp`, `src/search.cpp` | Which ways the original goes, which numbers decided that, and other numbers for them |
