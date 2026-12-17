# callgraph.py: the recompiled game's call graph, from H3RecompLib/ppc/
# ppc_recomp.*.cpp (XenonRecomp output: one PPC_FUNC_IMPL per function,
# direct calls as "sub_X(ctx, base);"). Cached in callgraph.txt.
import os as _os
ROOT = _os.path.dirname(_os.path.dirname(_os.path.dirname(_os.path.dirname(_os.path.abspath(__file__)))))
DATA = _os.path.join(ROOT, 'private/re')  # inputs and outputs: local data, not in the repository
import glob, os, re, collections

SOURCES = _os.path.join(ROOT, 'H3RecompLib/ppc/ppc_recomp.*.cpp')
CACHE = _os.path.join(DATA, 'callgraph.txt')

def load():
    calls = collections.defaultdict(list)
    if os.path.exists(CACHE):
        for line in open(CACHE):
            f = line.split()
            calls[int(f[0], 16)] = [int(x, 16) for x in f[1:]]
        return calls
    impl = re.compile(r'^PPC_FUNC_IMPL\(__imp__sub_([0-9A-F]{8})\)')
    call = re.compile(r'^\t+sub_([0-9A-F]{8})\(ctx, base\);')
    for path in glob.glob(SOURCES):
        current = None
        for line in open(path):
            m = impl.match(line)
            if m:
                current = int(m.group(1), 16)
                calls[current]  # every function, even without calls
                continue
            m = call.match(line)
            if m and current is not None:
                calls[current].append(int(m.group(1), 16))
    with open(CACHE, 'w') as f:
        for fn, callees in calls.items():
            f.write(' '.join(f'{x:08X}' for x in [fn] + callees) + '\n')
    return calls

def callers(calls):
    out = collections.defaultdict(set)
    for fn, callees in calls.items():
        for c in callees:
            out[c].add(fn)
    return out
