#!/usr/bin/env python3
"""In short: says which of the game's tables were first different between two runs of a film, and in which tick.

Usage: python3 -I tools/films/compare_tables.py <run A's file> <run B's file> [--all]

The files come from H3_STATE_HASH_TABLES=<file> (H3Recomp/debug/state_hash.cpp): for every tick a short checksum of each
table in front of the game state (the AI's actors, props, squads, .., the scripts' variables, particles) and of the
memory between them. Both runs are compared from the last start of the level on, because the menu before it takes a
different number of ticks each time.

Prints one line for each table that differs, the earliest first:

    tick 4711 (game tick 4720)  A563FD40 flocks: 312 of 9000 ticks differ, 0 of the last 100

"--all" also names the tables that are the same. Exits with 1 when something differs.
"""

import sys

LEVEL_START_TICKS = 100  # the same as in state_hash.cpp: when the clock falls below this, a level has started


def read(path):
    """The names of the tables, and (game tick, checksums) for each tick of the last level in the file."""
    names, ticks, before = [], [], 0
    with open(path, encoding="latin-1") as file:
        for line in file:
            if line.startswith("#"):
                names = [name.strip() for name in line[1:].split(";") if name.strip()]
                continue
            parts = line.split()
            if len(parts) != 3 or len(parts[2]) != len(names) * 4:
                continue  # the last line of a run that was stopped
            tick = int(parts[1])
            if tick < before and tick < LEVEL_START_TICKS:
                ticks = []  # a new level: forget what came before it
            if not ticks or tick != before:  # the clock stands still: nothing has happened
                ticks.append((tick, parts[2]))
            before = tick
    return names, ticks


def main():
    paths = [argument for argument in sys.argv[1:] if not argument.startswith("--")]
    if len(paths) != 2:
        sys.exit(__doc__)
    names_a, a = read(paths[0])
    names_b, b = read(paths[1])
    if names_a != names_b:
        only = sorted(set(names_a) ^ set(names_b))
        sys.exit(f"the two runs don't have the same tables: {', '.join(only[:10])}")

    count = min(len(a), len(b))
    differs = {}  # number of the table -> the ticks in which it differs
    for index in range(count):
        if a[index][1] == b[index][1]:
            continue
        for table in range(len(names_a)):
            at = table * 4
            if a[index][1][at:at + 4] != b[index][1][at:at + 4]:
                differs.setdefault(table, []).append(index)

    print(f"{count} ticks compared ({len(a)} and {len(b)}), {len(names_a)} tables and pieces between them")
    for table, ticks in sorted(differs.items(), key=lambda item: item[1][0]):
        last = sum(1 for index in ticks if index >= count - 100)
        print(f"tick {ticks[0]} (game tick {a[ticks[0]][0]})  {names_a[table]}: {len(ticks)} of {count} ticks differ, "
              f"{last} of the last 100")
    if "--all" in sys.argv:
        for table, name in enumerate(names_a):
            if table not in differs:
                print(f"same  {name}")
    sys.exit(1 if differs else 0)


if __name__ == "__main__":
    main()
