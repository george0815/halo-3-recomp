# strings_xref.py: strings each recompiled function references, found by
# tracking "lis rX,hi" + "addi/ori rY,rX,lo" pairs in XenonRecomp's
# instruction comments (Ghidra's PowerPC analysis misses most of them).
# Writes function_strings.tsv: function<TAB>string|string...
import os as _os
ROOT = _os.path.dirname(_os.path.dirname(_os.path.dirname(_os.path.dirname(_os.path.abspath(__file__)))))
DATA = _os.path.join(ROOT, 'private/re')  # inputs and outputs: local data, not in the repository
import glob, re, struct, collections

IMAGE = _os.path.join(ROOT, 'private/image.bin')
BASE = 0x82000000
data = open(IMAGE, 'rb').read()

def string_at(address):
    """A printable NUL-terminated ASCII string of 4+ chars at address, or None."""
    o = address - BASE
    if not (0 < o < len(data)) or data[o - 1] != 0:  # must start a string, not land inside one
        return None
    end = data.find(b'\0', o, o + 300)
    if end - o < 4:
        return None
    s = data[o:end]
    if all(32 <= c < 127 for c in s):
        return s.decode()
    return None

impl = re.compile(r'^PPC_FUNC_IMPL\(__imp__sub_([0-9A-F]{8})\)')
lis = re.compile(r'^\t// lis r(\d+),(-?\d+)')
add = re.compile(r'^\t// (?:addi|ori|la) r(\d+),r(\d+),(-?\d+)')
result = collections.defaultdict(list)
for path in glob.glob(_os.path.join(ROOT, 'H3RecompLib/ppc/ppc_recomp.*.cpp')):
    current, high = None, {}
    for line in open(path):
        m = impl.match(line)
        if m:
            current, high = int(m.group(1), 16), {}
            continue
        m = lis.match(line)
        if m:
            high[int(m.group(1))] = (int(m.group(2)) << 16) & 0xFFFFFFFF
            continue
        m = add.match(line)
        if m and int(m.group(2)) in high and current is not None:
            address = (high[int(m.group(2))] + int(m.group(3))) & 0xFFFFFFFF
            s = string_at(address)
            if s and s not in result[current]:
                result[current].append(s.replace('\t', ' ').replace('|', '/')[:120])
with open(_os.path.join(DATA, 'function_strings.tsv'), 'w') as f:
    for fn in sorted(result):
        f.write(f'{fn:08X}\t' + '|'.join(result[fn]) + '\n')
print(len(result), 'functions reference strings')
