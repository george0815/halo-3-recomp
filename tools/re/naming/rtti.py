#!/usr/bin/env python3
"""rtti.py: the retail image's C++ classes from MSVC RTTI (docs/ROADMAP.md 6.0, naming round 2).

The executable keeps RTTI for its polymorphic classes (Havok above all, some
game classes): each class has a type descriptor (vtable pointer, spare word,
then the mangled name ".?AV...@@"), complete object locators point at the
descriptor (+12), and each vtable is preceded by a pointer to its locator.
From those this writes private/re/rtti.csv: one row per vtable slot
(class, locator offset, vtable address, slot, function), which
build_symbols.py turns into Class::vf<slot> names.

    python3 tools/re/naming/rtti.py [--summary]
"""
import csv
import os
import re
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
DATA = os.path.join(ROOT, 'private/re')
IMAGE_BASE = 0x82000000
# Code: the recompiled functions' range (H3RecompLib/ppc); a vtable ends at its first word outside it.
CODE_START, CODE_END = 0x82080000, 0x82800000


def demangle(mangled):
    """'.?AVfoo@bar@@' -> 'bar::foo'; '.?AV?$hkSingleton@VhkError@@@@' -> 'hkSingleton<hkError>'.

    Enough of MSVC's scheme for these classes: names, nested scopes and class template arguments.
    """
    text = mangled[4:] if mangled.startswith(('.?AV', '.?AU')) else mangled

    def name(pos):
        # One name or template, then '@'.
        if text.startswith('?$', pos):
            end = text.index('@', pos + 2)
            base = text[pos + 2:end]
            pos = end + 1
            args = []
            while pos < len(text) and text[pos] != '@':
                if text[pos] in 'VU':
                    arg, pos = qualified(pos + 1)
                    args.append(arg)
                else:  # a non-class argument: keep its code
                    args.append(text[pos])
                    pos += 1
            return f'{base}<{", ".join(args)}>', pos + 1
        end = text.index('@', pos)
        return text[pos:end], end + 1

    def qualified(pos):
        parts = []
        while pos < len(text) and text[pos] != '@':
            part, pos = name(pos)
            parts.append(part)
        return '::'.join(reversed(parts)), pos + 1

    try:
        result, _ = qualified(0)
        return result
    except (ValueError, IndexError):
        return mangled


def main():
    image = open(os.path.join(ROOT, 'private/image.bin'), 'rb').read()
    words = {}
    # Every aligned big-endian word that points into the image, by value -> offsets (for the back references).
    for offset in range(0, len(image) - 3, 4):
        value = struct.unpack_from('>I', image, offset)[0]
        if IMAGE_BASE <= value < IMAGE_BASE + len(image):
            words.setdefault(value, []).append(offset)

    def word(address):
        return struct.unpack_from('>I', image, address - IMAGE_BASE)[0]

    rows, classes = [], 0
    for match in re.finditer(rb'\.\?A[VU][A-Za-z0-9_@?$]+@@', image):
        descriptor = IMAGE_BASE + match.start() - 8
        mangled = match.group(0).decode()
        class_name = demangle(mangled)
        classes += 1
        for reference in words.get(descriptor, []):
            locator = IMAGE_BASE + reference - 12
            if word(locator) != 0:  # signature 0 on 32-bit
                continue
            offset = word(locator + 4)
            for back in words.get(locator, []):
                vtable = IMAGE_BASE + back + 4
                slot = 0
                while vtable + slot * 4 < IMAGE_BASE + len(image):
                    target = word(vtable + slot * 4)
                    if not (CODE_START <= target < CODE_END):
                        break
                    rows.append(dict(cls=class_name, mangled=mangled, offset=offset, vtable=f'{vtable:08X}', slot=slot,
                                     function=f'{target:08X}'))
                    slot += 1
    out = os.path.join(DATA, 'rtti.csv')
    with open(out, 'w', newline='') as f:
        writer = csv.DictWriter(f, fieldnames=['cls', 'mangled', 'offset', 'vtable', 'slot', 'function'])
        writer.writeheader()
        writer.writerows(rows)
    vtables = len({r['vtable'] for r in rows})
    functions = len({r['function'] for r in rows})
    print(f'{classes} classes, {vtables} vtables, {len(rows)} slots, {functions} distinct functions -> {out}')
    if '--summary' in sys.argv:
        for name in sorted({r['cls'] for r in rows})[:40]:
            print(' ', name)


if __name__ == '__main__':
    main()
