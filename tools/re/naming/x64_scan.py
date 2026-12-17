# x64_scan.py: scans an x64 PE (H3EK halo3_tag_test.exe or MCC halo3.dll) for
# thread-local game state accesses (gs:[0x58] -> [tls array + index*8] ->
# [block + offset]) and string references, per function (.pdata bounds).
# Output (pickle): {func_entry: [(addr, kind, value, extra), ...]} where kind is
#   'str'  value = string VA, extra = text
#   'tls'  value = TLS block offset, extra = 'r'/'w'/'lea' (+ ':'+reg written)
#   'call' value = target VA
#   'mem'  value = displacement, extra = base register (for field scans)
# Usage: python3 -I x64_scan.py <pe> <out.pkl>
import sys, struct, pickle, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pe import PE
import capstone
from capstone import x86

N = {}
for a in 'abcd':
    for f in (a + 'l', a + 'h', a + 'x', 'e' + a + 'x'): N[f] = 'r' + a + 'x'
for a in ('si', 'di', 'bp', 'sp'):
    for f in (a + 'l', a, 'e' + a): N[f] = 'r' + a
for i in range(8, 16):
    for f in ('b', 'w', 'd'): N['r%d%s' % (i, f)] = 'r%d' % i
def norm(r): return N.get(r, r)

def main():
    pe = PE(sys.argv[1]); d = pe.data
    sec = {s[0]: s for s in pe.sections}
    rd_lo = sec['.rdata'][1]; rd_hi = rd_lo + sec['.rdata'][2]
    dt_lo = sec['.data'][1]; dt_hi = dt_lo + sec['.data'][2]
    _, pva, psz, praw, _ = sec['.pdata']
    funcs = []
    for i in range(0, psz, 12):
        b, e, u = struct.unpack_from('<III', d, praw + i)
        if b == 0: break
        funcs.append((pe.base + b, pe.base + e))
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64); md.detail = True
    def s_at(va):
        o = pe.va_to_off(va)
        if o is None: return None
        raw = d[o:o + 200].split(b'\0')[0]
        if len(raw) < 3 or any(c < 0x20 or c > 0x7e for c in raw): return None
        return raw.decode()
    out = {}
    for (b, e) in funcs:
        o = pe.va_to_off(b)
        code = d[o:o + (e - b)]
        ev = []
        gsreg = set(); blk = set(); const = {}; sv = {}; newsv = None
        for ins in md.disasm(code, b):
            ops = ins.operands
            # writes
            dst = None
            if ops and ops[0].type == x86.X86_OP_REG and ins.mnemonic in ('mov', 'lea', 'movzx', 'movsx', 'movsxd', 'xor', 'add', 'sub', 'and', 'or', 'pop', 'imul', 'shl', 'shr'):
                dst = norm(md.reg_name(ops[0].reg))
            if ins.mnemonic == 'call':
                if ops and ops[0].type == x86.X86_OP_IMM:
                    ev.append((ins.address, 'call', ops[0].imm, ''))
                gsreg.discard('rax'); blk.discard('rax')
                for r in ('rax', 'rcx', 'rdx', 'r8', 'r9', 'r10', 'r11'):
                    gsreg.discard(r); blk.discard(r); const.pop(r, None); sv.pop(r, None)
                continue
            newgs = newblk = False; newsv = None
            for op in ops:
                if op.type != x86.X86_OP_MEM: continue
                m = op.mem
                base = norm(md.reg_name(m.base)) if m.base else None
                idx = md.reg_name(m.index) if m.index else None
                if m.segment == x86.X86_REG_GS and m.disp == 0x58 and not base:
                    newgs = True; continue
                if base == 'rip':
                    tgt = ins.address + ins.size + m.disp
                    if rd_lo <= tgt < rd_hi:
                        s = s_at(tgt)
                        if s: ev.append((ins.address, 'str', tgt, s))
                    elif dt_lo <= tgt < dt_hi:
                        ev.append((ins.address, 'glob', tgt, ins.mnemonic))
                    continue
                if base in gsreg and idx and m.scale == 8:
                    newblk = True; continue
                if base in gsreg and not idx and m.disp == 0:
                    newblk = True; continue
                if idx and m.scale == 1 and ((base in blk and norm(idx) in const) or (norm(idx) in blk and base in const)):
                    off = const[norm(idx)] if base in blk else const[base]
                    kind = 'lea' if ins.mnemonic == 'lea' else ('w' if op is ops[0] and len(ops) > 1 else 'r')
                    ev.append((ins.address, 'tls', off + m.disp, kind + (':' + dst if dst and kind != 'w' else '')))
                    if kind == 'r' and ins.mnemonic == 'mov': newsv = off + m.disp
                    continue
                if base in blk and not idx:
                    kind = 'lea' if ins.mnemonic == 'lea' else ('w' if op is ops[0] and len(ops) > 1 else 'r')
                    ev.append((ins.address, 'tls', m.disp, kind + (':' + dst if dst and kind != 'w' else '')))
                    if kind == 'r' and ins.mnemonic == 'mov': newsv = m.disp
                    continue
                if base in sv and not idx:
                    ev.append((ins.address, 'fld', sv[base], (m.disp, ins.mnemonic, op.size, op is ops[0] and len(ops) > 1)))
                    continue
                if base:
                    ev.append((ins.address, 'mem', m.disp, base))
            if dst:
                full = dst
                gsreg.discard(full); blk.discard(full); const.pop(full, None); sv.pop(full, None)
                if newsv is not None: sv[full] = newsv
                if ins.mnemonic == 'mov' and len(ops) == 2 and ops[1].type == x86.X86_OP_IMM:
                    const[full] = ops[1].imm
                if newgs: gsreg.add(full)
                if newblk: blk.add(full)
        out[b] = ev
    pickle.dump(out, open(sys.argv[2], 'wb'))
    print(len(out), 'functions')

if __name__ == "__main__":
    main()
