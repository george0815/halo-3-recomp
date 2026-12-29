#!/usr/bin/env python3
"""Finds natives that a hook can't recognize.

A few hooks in H3Recomp/hooks/ only work when the call comes from one certain place in the game: they compare the return address (ctx.lr)
with a constant. If the function around that place has been rewritten in H3Native/, the native must set this address itself, with
ComesFrom (H3Native/comes_from.h). Otherwise the hook does nothing, and no comparison of the function with its original shows it.

  callers_in_hooks.py        lists each such place, and MISSING where the native doesn't name the address
"""
import bisect
import glob
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
FIRST_CODE, LAST_CODE = 0x82080000, 0x827B0000


def read(path):
    with open(path) as file:
        return file.read()


def main():
    mapping = read(os.path.join(ROOT, "H3RecompLib/ppc/ppc_func_mapping.cpp"))
    functions = sorted(int(address, 16) for address in set(re.findall(r"sub_(8[0-9A-F]{7})", mapping)))
    # Every native: the address of the original -> its name and its text
    natives = {}
    for path in glob.glob(os.path.join(ROOT, "H3Native/**/*.cpp"), recursive=True):
        text = read(path)
        for match in re.finditer(r"^H3_REPLACE\w*\((\w{8}),\s*(\w+).*?^\}\)", text, re.S | re.M):
            natives[int(match.group(1), 16)] = (match.group(2), match.group(0))
    missing = 0
    for path in sorted(glob.glob(os.path.join(ROOT, "H3Recomp/**/*.cpp"), recursive=True)):
        text = read(path)
        for name, number in re.findall(r"\b(k\w+)\s*=\s*0x(82[0-9A-F]{6})\b", text):
            address = int(number, 16)
            # Only those that are compared with a return address
            if not FIRST_CODE <= address < LAST_CODE or not re.search(r"\blr\)?\s*==\s*%s\b" % name, text):
                continue
            function = functions[bisect.bisect_right(functions, address) - 1]
            place = "%s: %s 0x%08X, in sub_%08X" % (os.path.relpath(path, ROOT), name, address, function)
            if function not in natives:
                print(place, "(not rewritten)")
            elif number in natives[function][1]:
                print(place, natives[function][0], "ok")
            else:
                missing += 1
                print(place, natives[function][0], "MISSING")
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())
