# Reverse engineering tools

Tools for the decompilation and native port ([roadmap](../../docs/ROADMAP.md)
phase 6). They read the recompiled sources (`H3RecompLib/ppc`), the
replacements (`H3Native`) and local data under `private/` (the retail
image `private/image.bin`, call recordings, generated tables): nothing
from the game is in the repository, and what these tools write goes to
`private/re/`.

## Porting kit

Day-to-day porting: what a function does, what to port next, which paths
the recorded calls ran.

| Tool | What it does |
|---|---|
| `port.py index` | Builds the cache in `private/re/port/`: every function's PowerPC listing, the replaced and hooked addresses, recorded calls per address in each call set. Run after a batch adds replacements or a recording changes |
| `port.py fn ADDR [--asm]` | The recompiled C++ of `sub_ADDR`, or only its PowerPC listing |
| `port.py asm ADDR` | The listing with each instruction's address |
| `port.py const lis,offset[,...]` | A constant in the image, from the `lis` / `addi` values the code uses: address, word, float |
| `port.py lrs ADDR` | Each call's return address and target (the LR an inlined callee's frame records) |
| `port.py callers ADDR` | Who calls it |
| `port.py info ADDR` | Recorded calls per set, size, own stores, each callee's status (replaced, hooked, pure, other) |
| `port.py scan [--nodep]` | Candidates to port next: recorded, not replaced, with stores of their own; `--nodep` keeps those whose callees are all replaced or pure |
| `port.py summary FILE` | Per-replacement totals from a `tools/films/replay_calls.sh` output, and every line that isn't a plain match |
| `markers.py apply PLAN.py` / `restore` / `count SET...` | Temporary `PATH` markers in replacements, to see which branches the recorded calls reach (a branch no recording reaches is unverified, however many calls match) |
| `tag_readers.py`, `layout_query.py`, `data_arrays.py` | Tag-reading functions and their fields, tag layouts, the game's data arrays |
| `progress.py`, `publish_progress.sh` | Functions and bytes replaced overall and per subsystem (`subsystems.md`); the progress page |

## Naming pipeline (`naming/`)

The retail executable has no symbols. Names come from matching it against
H3EK's `halo3_tag_test.exe` (a PC build that keeps names, asserts and
source paths) and from the HaloScript tables both carry. Set `H3EK_DIR` to
the Halo 3 Editing Kit's folder for the steps that read it.

1. `hs_tables.py`: the HaloScript function tables of the retail image
   (1,470 entries: return type, parameter types, handler) and of
   `halo3_tag_test.exe` (1,379 entries, with names).
2. `hs_align.py` with `align.py`: aligns the two tables on signatures
   (longest common subsequence, gaps both ways); pairs both tie-breaks
   agree on are high confidence (`hs_names.csv`).
3. `hs_globals.py`: the same for HaloScript external globals
   (`hs_globals.csv`).
4. `callgraph.py`: the call graph from the recompiled sources (cached in
   `private/re/callgraph.txt`); `derive_engine_names.py`: a script
   handler's single non-helper callee is the engine function it wraps
   (`hs_X` -> `X`, `derived.csv`).
5. `private/re/curated.csv`: functions identified by hand.
6. `build_symbols.py` merges everything into `private/re/symbols.csv`
   (address, name, kind, source, confidence, note); low confidence names
   start with `maybe_`.
7. `strings_xref.py`: the strings each recompiled function references
   (from the recompiler's `lis` / `addi` comments), `function_strings.tsv`.
8. `ppc_scan.py`: per-function game state accesses (TLS slots, fields read
   or written through them, strings, calls), for finding who touches what.
9. `pe.py`, `x64_scan.py`, `x64_calls.py`: reading the PC executables
   (`halo3_tag_test.exe`, MCC's `halo3.dll`): call sites with argument
   values, memory displacements, for matching functions by shape.

## Ghidra scripts (`ghidra/`)

`ApplySymbols.java` applies `symbols.csv` to a Ghidra project of the
retail image; the others list callers and references, decompile by string
or by caller, export functions, and find MCC's tick-rate fixes. Headless:

    $GHIDRA/support/analyzeHeadless <project dir> <project> -process -noanalysis \
        -scriptPath tools/re/ghidra -postScript ApplySymbols.java $PWD/private/re/symbols.csv

(Ghidra needs a JDK of the version it asks for; set `JAVA_HOME`.) Ghidra
misses most `lis` / `addi` pairs on PowerPC, so prefer `strings_xref.py`
for string references.
