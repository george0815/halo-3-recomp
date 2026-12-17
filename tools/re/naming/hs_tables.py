# hs_tables.py: the HaloScript function tables of the retail 360 executable
# (private/image.bin) and of H3EK's halo3_tag_test.exe (which keeps names).
import os as _os
ROOT = _os.path.dirname(_os.path.dirname(_os.path.dirname(_os.path.dirname(_os.path.abspath(__file__)))))
DATA = _os.path.join(ROOT, 'private/re')  # inputs and outputs: local data, not in the repository
import struct, sys
from pe import PE

X360_IMAGE = _os.path.join(ROOT, 'private/image.bin')
X360_BASE = 0x82000000
X360_TABLE, X360_END = 0x8273E758, 0x8273FE50
TAG_TEST = _os.path.join(_os.environ.get('H3EK_DIR', ''), 'halo3_tag_test.exe')  # H3EK_DIR: the Halo 3 Editing Kit's folder
PC_TABLE = 0x14174B410

def x360_functions():
    d = open(X360_IMAGE, 'rb').read()
    u32 = lambda a: struct.unpack_from('>I', d, a - X360_BASE)[0]
    u16 = lambda a: struct.unpack_from('>H', d, a - X360_BASE)[0]
    out = []
    for slot in range(X360_TABLE, X360_END, 4):
        e = u32(slot)
        count = u16(e + 12)
        out.append({'ret': u16(e), 'flags': u16(e + 2), 'handler': u32(e + 4), 'usage': u32(e + 8),
                    'params': tuple(u16(e + 14 + 2 * i) for i in range(count))})
    return out

def pc_functions():
    p = PE(TAG_TEST)
    out = []
    slot = PC_TABLE
    while True:
        e = p.u64(slot)
        if not (p.base <= e < p.base + 0x5000000):
            break
        o = p.va_to_off(e)
        if o is None:
            break
        ret = struct.unpack_from('<H', p.data, o)[0]
        name = p.cstr(p.u64(e + 8))
        if not name or not name.isprintable():
            break
        count = struct.unpack_from('<H', p.data, o + 0x38)[0]
        params = tuple(struct.unpack_from('<H', p.data, o + 0x3A + 2 * i)[0] for i in range(count))
        out.append({'name': name, 'ret': ret, 'flags': struct.unpack_from('<I', p.data, o + 0x10)[0],
                    'evaluate': p.u64(e + 0x20), 'params': params})
        slot += 8
    return out

if __name__ == '__main__':
    x, pc = x360_functions(), pc_functions()
    print(len(x), 'retail entries,', len(pc), 'tag_test entries')
    for i in range(int(sys.argv[1]), int(sys.argv[2])):
        a = x[i] if i < len(x) else None
        b = pc[i] if i < len(pc) else None
        print(i, a and (a['ret'], a['params'], hex(a['handler'])), '|', b and (b['name'], b['ret'], b['params']))
