#!/usr/bin/env python3
"""Lists the game's own names for its numbers ("string ids").

The game uses numbers in place of short texts: names of markers on models, animations, values for effects, texts in menus. Every map
file contains the whole list, right after its header. A name's number is its place in the list, with one exception: names of "set 1"
(the menus) have bit 16 set and are counted from place 1207 on.

  string_ids.py <file.map>                  print all: number, name
  string_ids.py <file.map> 226 0x103C2      print the names of these numbers
  string_ids.py <file.map> --find stunned   print all that contain a word

Names that the native code uses are in H3Native/types/string_names.h.
"""
import struct
import sys

SET_1_BEGINS = 1207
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
    return SET_1_BEGINS + (number & 0xFFFF) if number >> 16 == 1 else number


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    names = read_names(sys.argv[1])
    rest = sys.argv[2:]
    if rest[:1] == ["--find"]:
        for place, name in enumerate(names):
            if rest[1] in name:
                print(place, name)
    elif rest:
        for number in (int(text, 0) for text in rest):
            place = place_of(number)
            print(number, names[place] if place < len(names) else "(unknown set)")
    else:
        for place, name in enumerate(names):
            print(place, name)


if __name__ == "__main__":
    main()
