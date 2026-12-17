# hs_globals.py: names retail HaloScript external globals (type, address)
# from tag_test's table (name, type, address) by aligning type sequences.
import os as _os
ROOT = _os.path.dirname(_os.path.dirname(_os.path.dirname(_os.path.dirname(_os.path.abspath(__file__)))))
DATA = _os.path.join(ROOT, 'private/re')  # inputs and outputs: local data, not in the repository
import struct
from align import align

d = open(_os.path.join(ROOT, 'private/image.bin'), 'rb').read()
B = 0x82000000
u32 = lambda a: struct.unpack_from('>I', d, a - B)[0]
TABLE, COUNT = 0x82742678, 1268
retail = [(u32(u32(TABLE + 4 * i)), u32(u32(TABLE + 4 * i) + 4)) for i in range(COUNT)]
pc = [l.split(',') for l in open(_os.path.join(DATA, 'pc_globals.txt')).read().splitlines()]
pairs, sure = align([t for t, _ in retail], [int(t) for _, t, _ in pc])
named = [(i, retail[i][1], pc[j][0], 'high' if (i, j) in sure else 'low') for i, j in pairs if retail[i][1]]
with open(_os.path.join(DATA, 'hs_globals.csv'), 'w') as f:
    f.write('index,address,name,type,confidence\n')
    for i, addr, name, conf in named:
        f.write(f'{i},{addr:08X},{name},{retail[i][0]},{conf}\n')
print(len(retail), 'retail,', len(pc), 'tag_test,', len(pairs), 'aligned,', len(named), 'with addresses,',
      sum(1 for n in named if n[3] == 'high'), 'unambiguous')
