#!/usr/bin/env python3
"""Lists the game's own names for its numbers ("string ids").

The game uses numbers in place of short texts: names of markers on models, animations, values for effects, texts in menus. Every map
file contains the whole list, right after its header. A name's number is its place in the list, except for a few sets, whose number is
in the upper half and which are counted from their own place on: set 1 (the menus) from 1207, set 2 (messages such as "you can't join")
from 2685, set 3 (questions with an answer) from 2831, set 4 (texts in a match) from 2991, set 5 (what a lobby does, and why the match
can't begin) from 2915, set 6 (switches in shaders) from 3076, set 7 (names for stored files) from 3056. Set 0 has 1,207 names at the
beginning of the list; its other ones, among them all that only this map has, go on behind the sets, from 3089.

  string_ids.py <file.map>                  print all: number, name
  string_ids.py <file.map> 226 0x103C2      print the names of these numbers
  string_ids.py <file.map> --find stunned   print all that contain a word

Names that the native code uses are in H3Native/types/string_names.h.
"""
import struct
import sys

SETS_BEGIN = {0: 0, 1: 1207, 2: 2685, 3: 2831, 4: 2991, 5: 2915, 6: 3076, 7: 3056}
FIRST_PART, SECOND_PART_BEGINS = 1207, 3089  # set 0 is in two parts
FIRST_NAMES = b"\0default\0reload_1\0"


def read_names(path):
    with open(path, "rb") as file:
        header = file.read(0x200000)
    count, size = struct.unpack_from(">2I", header, 0x158)
    # The offsets in the header are relative to a section, so look for the first names instead
    begin = header.find(FIRST_NAMES)
    if header[:4] != b"head" or begin < 0:
        sys.exit("not a map file with a list of names: " + path)
    return [name.decode("latin1") for name in header[begin:begin + size].split(b"\0")][:count]


def place_of(number):
    if FIRST_PART <= number < 0x10000:
        return number - FIRST_PART + SECOND_PART_BEGINS
    return SETS_BEGIN[number >> 16] + (number & 0xFFFF) if number >> 16 in SETS_BEGIN else number


def number_of(place):
    """The number that the game uses for the name at this place in the list."""
    if place >= SECOND_PART_BEGINS:
        return place - SECOND_PART_BEGINS + FIRST_PART
    which = max((s for s in SETS_BEGIN if SETS_BEGIN[s] <= place), key=lambda s: SETS_BEGIN[s])
    return which << 16 | place - SETS_BEGIN[which]


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    names = read_names(sys.argv[1])
    rest = sys.argv[2:]
    if rest[:1] == ["--find"]:
        for place, name in enumerate(names):
            if rest[1] in name:
                print(number_of(place), name)
    elif rest:
        for number in (int(text, 0) for text in rest):
            place = place_of(number)
            print(number, names[place] if place < len(names) else "(unknown set)")
    else:
        for place, name in enumerate(names):
            print(number_of(place), name)


if __name__ == "__main__":
    main()
