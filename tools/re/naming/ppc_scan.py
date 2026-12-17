# ppc_scan.py: per-function game state accesses in the recompiled retail code
# (H3RecompLib/ppc): TLS slot reads/writes (lwz rX,0(r13); li rY,slot;
# lwzx/stwx), fields read/written through a slot's value (disp(rD)), string
# references (lis/addi, resolved against a snapshot), and calls.
# Output (pickle): {func: [(kind, value, extra), ...]} with kinds
#   'tls' (slot, 'r'/'w'), 'fld' (slot, (disp, op)), 'str' (addr, text),
#   'call' (target)
# Usage: python3 -I ppc_scan.py <snapshot.mem> <out.pkl>
import os as _os
ROOT = _os.path.dirname(_os.path.dirname(_os.path.dirname(_os.path.dirname(_os.path.abspath(__file__)))))
DATA = _os.path.join(ROOT, 'private/re')  # inputs and outputs: local data, not in the repository
import glob, os, pickle, re, struct, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

class Memory:
    def __init__(self, path):
        self.f = open(path, 'rb'); self.size = os.fstat(self.f.fileno()).st_size
    def string(self, a, n=80):
        if a < 0x10000 or a + n > self.size: return None
        self.f.seek(a); t = self.f.read(n).split(b'\0')[0]
        return t.decode() if len(t) > 2 and all(32 <= c < 127 for c in t) else None

LOADS = {'lwz', 'lhz', 'lha', 'lbz', 'lfs', 'lfd', 'ld', 'stw', 'sth', 'stb', 'stfs', 'stfd', 'std', 'lwzu', 'stwu'}

def main():
    mem = Memory(sys.argv[1])
    fl = re.compile(r'PPC_FUNC_IMPL\(__imp__sub_([0-9A-F]+)\)')
    ins = re.compile(r'\s*// (\w+)\.? (.*)')
    out = {}
    for path in sorted(glob.glob(os.path.join(ROOT, 'H3RecompLib/ppc/ppc_recomp.*.cpp'))):
        cur = None
        for line in open(path):
            m = fl.match(line)
            if m:
                cur = out.setdefault(int(m.group(1), 16), [])
                tlsb, imm, high, sv = set(), {}, {}, {}
                continue
            if cur is None: continue
            m = ins.match(line)
            if not m: continue
            op, a = m.group(1), [x.strip() for x in m.group(2).split(',')]
            d = a[0] if a else None
            new_sv = None
            if op == 'lwz' and len(a) == 2 and a[1] == '0(r13)':
                for t in (imm, high, sv): t.pop(d, None)
                tlsb.add(d); continue
            if op in ('lwzx', 'stwx') and len(a) == 3:
                for sr, br in ((a[1], a[2]), (a[2], a[1])):
                    if sr in imm and br in tlsb:
                        cur.append(('tls', imm[sr], 'r' if op == 'lwzx' else 'w'))
                        if op == 'lwzx': new_sv = imm[sr]
                        break
            elif op == 'bl':
                cur.append(('call', int(a[0], 16), ''))
                for r in ['r%d' % i for i in range(0, 13)]:
                    tlsb.discard(r); imm.pop(r, None); high.pop(r, None); sv.pop(r, None)
                continue
            elif op == 'lis' and len(a) == 2:
                high[d] = (int(a[1], 0) & 0xFFFF) << 16
            elif op == 'addi' and len(a) == 3 and a[1] in high:
                v = (high[a[1]] + int(a[2], 0)) & 0xFFFFFFFF
                s = mem.string(v)
                if s: cur.append(('str', v, s))
                elif 0x82080000 <= v < 0x82700000: cur.append(('ptr', v, ''))
            elif op in LOADS and len(a) == 2:
                mm = re.match(r'(-?\d+)\((r\d+)\)', a[1])
                if mm and mm.group(2) in sv:
                    cur.append(('fld', sv[mm.group(2)], (int(mm.group(1)), op)))
                if op.startswith('st'):
                    continue
            if d and re.match(r'r\d+$', d):
                tlsb.discard(d); imm.pop(d, None); sv.pop(d, None)
                if op != 'lis': high.pop(d, None)
                if op == 'li' and len(a) == 2: imm[d] = int(a[1], 0)
                if new_sv is not None: sv[d] = new_sv
                if op == 'mr' and len(a) == 2 and a[1] in sv: sv[d] = sv[a[1]]
    pickle.dump(out, open(sys.argv[2], 'wb'))
    print(len(out), 'functions')

main()
