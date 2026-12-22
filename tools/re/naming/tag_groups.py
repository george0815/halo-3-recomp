#!/usr/bin/env python3
"""tag_groups.py: which tag groups each function uses (docs/ROADMAP.md 6.0, naming round 2).

Tag groups are 4-character constants ('bipd', 'weap', ...) the code builds
with lis + ori/addi. The group set is the tag group table of
H3Native/tags/generated/tag_layouts.h (with names), plus every constant
passed to tag_get (82087AF0) and the getters that take the same ones. Then
every function's group constants are listed: private/re/function_groups.tsv
(address, groups), which build_symbols.py adds to the names' notes. A
function that reads one group's tags is that group's code.

    python3 tools/re/naming/tag_groups.py
"""
import collections
import os
import struct

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
DATA = os.path.join(ROOT, 'private/re')
IMAGE_BASE = 0x82000000
TAG_GET = 0x82087AF0


def functions():
    """Function starts (functions.tsv) and their ends (the next start)."""
    starts = sorted(int(line.split('\t')[0], 16) for line in open(os.path.join(DATA, 'functions.tsv')) if line[:1].isalnum())
    return list(zip(starts, starts[1:] + [starts[-1] + 4]))


def constants(image, start, end):
    """(address, register, value) of each lis + ori / addi pair in [start, end)."""
    high = {}
    for address in range(start, end, 4):
        offset = address - IMAGE_BASE
        if offset + 4 > len(image):
            break
        word = struct.unpack_from('>I', image, offset)[0]
        opcode, rd, ra, imm = word >> 26, (word >> 21) & 31, (word >> 16) & 31, word & 0xFFFF
        if opcode == 15 and ra == 0:  # lis rd, imm
            high[rd] = imm << 16
        elif opcode == 24 and rd in high:  # ori: the first field is the source, the second the destination
            yield address, ra, high[rd] | imm
        elif opcode == 14 and ra in high:  # addi rd, ra, imm
            yield address, rd, (high[ra] + (imm - 0x10000 if imm & 0x8000 else imm)) & 0xFFFFFFFF
        elif opcode == 18 and (word & 1):  # bl: a call clobbers the volatile registers
            for r in list(high):
                if 3 <= r <= 12:
                    del high[r]


def printable(value):
    text = value.to_bytes(4, 'big')
    return all(32 <= b < 127 for b in text) and sum(chr(b).isalpha() for b in text) >= 2


def main():
    image = open(os.path.join(ROOT, 'private/image.bin'), 'rb').read()
    spans = functions()
    # Every call's printable constants in r3-r5 (set in the 8 instructions before it), per target.
    passed = collections.defaultdict(set)
    for start, end in spans:
        recent = list(constants(image, start, end))
        for address in range(start, end, 4):
            offset = address - IMAGE_BASE
            if offset + 4 > len(image):
                break
            word = struct.unpack_from('>I', image, offset)[0]
            if word >> 26 == 18 and word & 1:
                displacement = word & 0x03FFFFFC
                if displacement & 0x02000000:
                    displacement -= 0x04000000
                target = address + displacement
                for at, register, value in recent:
                    if 3 <= register <= 5 and address - 32 <= at < address and printable(value):
                        passed[target].add(value)
    # Groups: what tag_get receives; getters: targets that receive at least three of those; then
    # everything the getters receive.
    groups = set(passed[TAG_GET])
    names = {}
    import re
    for line in open(os.path.join(ROOT, 'H3Native/tags/generated/tag_layouts.h'), encoding='utf-8', errors='replace'):
        m = re.match(r"\s*// '(.{4})' (\w+):", line)
        if m:
            value = int.from_bytes(m[1].encode('latin-1'), 'big')
            groups.add(value)
            names[value] = m[2]
    getters = {target for target, values in passed.items() if len(values & groups) >= 3}
    for target in getters:
        groups |= passed[target]
    print(f'{len(getters)} tag getters: {", ".join(f"{g:08X}" for g in sorted(getters))}')
    uses = collections.defaultdict(set)
    for start, end in spans:
        for _, _, value in constants(image, start, end):
            if value in groups:
                tag = value.to_bytes(4, 'big').decode('latin-1')
                uses[start].add(f"{tag}({names[value]})" if value in names else tag)
    out = os.path.join(DATA, 'function_groups.tsv')
    with open(out, 'w') as f:
        f.write('address\tgroups\n')
        for start in sorted(uses):
            f.write(f'{start:08X}\t{",".join(sorted(uses[start]))}\n')
    single = sum(1 for g in uses.values() if len(g) == 1)
    print(f'{len(groups)} tag groups known; {len(uses)} functions use them ({single} exactly one) -> {out}')


if __name__ == '__main__':
    main()
