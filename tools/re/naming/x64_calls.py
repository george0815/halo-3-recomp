# x64_calls.py: call sites with their argument values (rcx, rdx, r8, r9 and
# the stack slots [rsp+0x20..0x58]) in an x64 PE: immediates, string
# literals, code addresses (function pointers) and data addresses, plus the
# TLS game state offset the result (rax) is stored into right after the call.
# Usage: python3 x64_calls.py <pe> <scan.pkl from x64_scan.py> <out.pkl>
# Output: list of (site, caller, callee, {arg: value}, tls_store_offset|None)
import sys, struct, pickle, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pe import PE
import capstone
from capstone import x86
from x64_scan import norm  # noqa: E402  (x64_scan runs main() only as a script)

def main():
    pe = PE(sys.argv[1]); d = pe.data
    scan = pickle.load(open(sys.argv[2], 'rb'))
    sec = {s[0]: s for s in pe.sections}
    tx_lo = sec['.text'][1]; tx_hi = tx_lo + sec['.text'][2]
    rd_lo = sec['.rdata'][1]; rd_hi = rd_lo + sec['.rdata'][2]
    def s_at(va):
        o = pe.va_to_off(va)
        if o is None: return None
        raw = d[o:o + 200].split(b'\0')[0]
        if len(raw) < 2 or any(c < 0x20 or c > 0x7e for c in raw): return None
        return raw.decode()
    _, pva, psz, praw, _ = sec['.pdata']
    funcs = []
    for i in range(0, psz, 12):
        b, e, u = struct.unpack_from('<III', d, praw + i)
        if b == 0: break
        funcs.append((pe.base + b, pe.base + e))
    tlsw = {}
    for fn, ev in scan.items():
        for e in ev:
            if e[1] == 'tls' and e[3] == 'w': tlsw[e[0]] = e[2]
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64); md.detail = True
    out = []
    for (b, e) in funcs:
        o = pe.va_to_off(b)
        regs = {}; stack = {}; pending = None
        for ins in md.disasm(d[o:o + (e - b)], b):
            ops = ins.operands
            if pending is not None:
                if ins.address in tlsw and 'rax' in ins.op_str.split(',')[-1]:
                    pending[4] = tlsw[ins.address]
                if ins.mnemonic in ('call', 'ret', 'jmp') or ins.address - pending[0] > 40:
                    out.append(tuple(pending)); pending = None
            if ins.mnemonic == 'call':
                if ops and ops[0].type == x86.X86_OP_IMM:
                    args = {k: v for k, v in regs.items() if k in ('rcx', 'rdx', 'r8', 'r9')}
                    args.update(stack)
                    pending = [ins.address, b, ops[0].imm, args, None]
                for r in ('rax', 'rcx', 'rdx', 'r8', 'r9', 'r10', 'r11'): regs.pop(r, None)
                stack = {}
                continue
            if len(ops) != 2:
                if ops and ops[0].type == x86.X86_OP_REG: regs.pop(norm(md.reg_name(ops[0].reg)), None)
                continue
            src = ops[1]; val = None
            if src.type == x86.X86_OP_IMM: val = ('imm', src.imm)
            elif src.type == x86.X86_OP_MEM and ins.mnemonic == 'lea':
                m = src.mem
                if m.base == x86.X86_REG_RIP:
                    t = ins.address + ins.size + m.disp
                    if tx_lo <= t < tx_hi: val = ('code', t)
                    elif rd_lo <= t < rd_hi and s_at(t): val = ('str', s_at(t))
                    else: val = ('addr', t)
                elif m.base and not m.index and norm(md.reg_name(m.base)) in regs and regs[norm(md.reg_name(m.base))][0] == 'imm':
                    val = ('imm', regs[norm(md.reg_name(m.base))][1] + m.disp)
            elif src.type == x86.X86_OP_REG:
                val = regs.get(norm(md.reg_name(src.reg)))
            dst = ops[0]
            if dst.type == x86.X86_OP_REG:
                r = norm(md.reg_name(dst.reg))
                if ins.mnemonic in ('mov', 'lea') and val is not None: regs[r] = val
                elif ins.mnemonic == 'xor' and src.type == x86.X86_OP_REG and src.reg == dst.reg: regs[r] = ('imm', 0)
                else: regs.pop(r, None)
            elif dst.type == x86.X86_OP_MEM and dst.mem.base == x86.X86_REG_RSP and not dst.mem.index and ins.mnemonic == 'mov':
                if val is not None: stack['sp%x' % dst.mem.disp] = val
                else: stack.pop('sp%x' % dst.mem.disp, None)
        if pending is not None: out.append(tuple(pending))
    pickle.dump(out, open(sys.argv[3], 'wb'))
    print(len(out), 'call sites')

if __name__ == '__main__':
    main()
