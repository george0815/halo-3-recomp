#!/usr/bin/env python3
"""Lists the names of the tags in a map file, such as "rasterizer\\shaders\\water_ripple".

A tag is one piece of the game's data: a weapon, a sound, a picture. In memory, tags are only numbers; the lower 16 bits of such a
number are the place in this list. The numbers are different in every map.

  tag_names.py <file.map>               print all: place, name
  tag_names.py <file.map> 0x4096        print the name in this place
  tag_names.py <file.map> --find water  print all that contain a word
"""
import struct
import sys

PAGE = 0x1000
SOME_NAME = b"rasterizer\\shaders\\chud_simple\0"  # every map has this one


def read_tag_names(path):
    with open(path, "rb") as file:
        header = file.read(0x1000000)
    count, _, size = struct.unpack_from(">3I", header, 0x2B4)
    found = header.find(SOME_NAME)
    if header[:4] != b"head" or found < 0:
        sys.exit("not a map file with names of tags: " + path)
    # The offsets in the header are relative to a section. The names begin at a page, after a stretch of zeros, and the table that
    # says where each one is follows on the next free page
    begin = header.rfind(b"\0\0", 0, found) & ~(PAGE - 1)
    table = (begin + size + PAGE - 1) & ~(PAGE - 1)
    names = []
    for offset in struct.unpack_from(">%dI" % count, header, table):
        if offset == 0xFFFFFFFF:
            names.append(None)  # nothing in this place
        else:
            names.append(header[begin + offset:header.index(b"\0", begin + offset)].decode("latin1"))
    return names


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    names = read_tag_names(sys.argv[1])
    rest = sys.argv[2:]
    if rest[:1] == ["--find"]:
        for place, name in enumerate(names):
            if name and rest[1] in name:
                print(place, name)
    elif rest:
        for number in (int(text, 0) & 0xFFFF for text in rest):
            print(number, names[number] if number < len(names) else "(no such place)")
    else:
        for place, name in enumerate(names):
            if name:
                print(place, name)


if __name__ == "__main__":
    main()
