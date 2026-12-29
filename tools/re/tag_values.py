#!/usr/bin/env python3
"""Prints one value from all tags of a kind in a map file, for example the kind of every weapon:

  tag_values.py <file.map> weap 1030 s
  tag_values.py <file.map> weap 1108/28 f     the value at +28 of the first entry of the list whose address stands at +1108

The kind is written as in the game ("weap", "vehi", "proj", "bipd", ..). What to read: s = 2 bytes, u = 4 bytes, b = 1 byte, f = a real
number. This helps to find out what a number in a tag means: "1" says little, "all shotguns have 1" says a lot.
"""
import mmap
import struct
import sys

from tag_names import read_tag_names

SIZES = {"b": ">b", "s": ">h", "u": ">I", "f": ">f"}


class Map:
    """The part of a map file that holds the tags. Addresses are those that the game uses."""

    def __init__(self, path):
        self.file = open(path, "rb")
        self.data = mmap.mmap(self.file.fileno(), 0, access=mmap.ACCESS_READ)
        index = struct.unpack_from(">I", self.data, 0x10)[0]
        # The index ends with the letters "tags" (+36). Its place in the file gives the distance between addresses and places
        at = self.data.find(b"tags")
        while at >= 0:
            kinds, kinds_at, count, tags_at = struct.unpack_from(">4I", self.data, at - 36)
            if 0 < kinds < 1000 and 0 < count < 0x10000 and tags_at < kinds_at + 0x10000000 and kinds_at > 0x80000000:
                break
            at = self.data.find(b"tags", at + 1)
        if at < 0:
            sys.exit("no index of tags found")
        self.distance = index - (at - 36)
        self.kinds = [self.data[self.place(kinds_at + i * 16):][:4].decode("latin1") for i in range(0)]
        self.kinds = [bytes(self.data[self.place(kinds_at + i * 16):self.place(kinds_at + i * 16) + 4]).decode("latin1") for i in range(kinds)]
        self.tags = [struct.unpack_from(">hHI", self.data, self.place(tags_at + i * 8)) for i in range(count)]

    def place(self, address):
        return address - self.distance

    def read(self, address, form):
        return struct.unpack_from(SIZES[form], self.data, self.place(address))[0]


def main():
    if len(sys.argv) != 5 or sys.argv[4] not in SIZES:
        sys.exit(__doc__)
    path, kind, way, form = sys.argv[1:]
    steps = [int(text, 0) for text in way.split("/")]
    names = read_tag_names(path)
    game = Map(path)
    for number, (kind_number, _, address) in enumerate(game.tags):
        if kind_number < 0 or game.kinds[kind_number] != kind:
            continue
        for step in steps[:-1]:
            address = game.read(address + step, "u")
            if address == 0:
                break
        if address != 0:
            print(game.read(address + steps[-1], form), names[number])


if __name__ == "__main__":
    main()
