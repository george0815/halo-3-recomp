#!/usr/bin/env python3
"""Prints what the characters of the AI say, and when: the game's number for each occasion, then the names of the lines that fit it, each
with an example. Then the numbers and names of the cries, which come out of somebody without thinking.

  speech_names.py <file.map>

It reads the tag "adlg", which all maps with characters have. Constants for the native code are in H3Native/types/speech_names.h.
"""
import collections
import sys

from string_ids import place_of, read_names
from tag_values import Map

LINES, LINE_SIZE, LINE_EXAMPLE = 16, 92, 76    # the list of lines: {name, .., +76 example}
CASES, CASE_SIZE, CASE_LINE = 28, 52, 2        # what fits when: {(2 bytes) occasion, (2 bytes) which line, ..}
CRIES, CRY_SIZE = 64, 4                        # which line each cry is: {(2 bytes) which line, ..}


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    game, names = Map(sys.argv[1]), read_names(sys.argv[1])

    def name(address):
        place = place_of(game.read(address, "u"))
        return names[place] if place < len(names) else "?"

    occasions, cries = collections.defaultdict(list), []
    for kind, _, tag in game.tags:
        if kind < 0 or game.kinds[kind] != "adlg":
            continue
        lines, cases = game.read(tag + LINES + 4, "u"), game.read(tag + CASES + 4, "u")
        for i in range(game.read(tag + CASES, "u")):
            case = cases + i * CASE_SIZE
            line = lines + game.read(case + CASE_LINE, "s") * LINE_SIZE
            occasions[game.read(case, "s")].append('%s "%s"' % (name(line), name(line + LINE_EXAMPLE).replace("_", " ")))
        table = game.read(tag + CRIES + 4, "u")
        for i in range(game.read(tag + CRIES, "u")):
            cries.append(name(lines + game.read(table + i * CRY_SIZE, "s") * LINE_SIZE))
    for occasion in sorted(occasions):
        print(occasion, "; ".join(occasions[occasion]))
    print("cries:", "; ".join("%d %s" % cry for cry in enumerate(cries)))


if __name__ == "__main__":
    main()
