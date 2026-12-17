# derive_engine_names.py: names engine functions one level below the
# HaloScript handlers. A handler unpacks its arguments, calls the engine
# function, and stores the result; helpers (argument fetch, return value)
# are shared by many handlers. A handler whose calls, minus helpers, come
# to exactly one function names that function after the script function.
import os as _os
ROOT = _os.path.dirname(_os.path.dirname(_os.path.dirname(_os.path.dirname(_os.path.abspath(__file__)))))
DATA = _os.path.join(ROOT, 'private/re')  # inputs and outputs: local data, not in the repository
import csv, collections
from callgraph import load, callers

calls = load()
rev = callers(calls)
symbols = {int(r['address'], 16): r for r in csv.DictReader(open(_os.path.join(DATA, 'symbols.csv')))}
handlers = {a: r for a, r in symbols.items() if r['source'] == 'hs_table' and r['confidence'] == 'high'
            and not r['name'].endswith('_etc') and r['name'] != 'hs_unimplemented_debug_function'}
# Helpers: called by many handlers.
use = collections.Counter(c for h in handlers for c in set(calls.get(h, [])))
helpers = {c for c, n in use.items() if n >= 15}
print(len(calls), 'functions in the call graph;', len(helpers), 'helpers:', ' '.join(f'{h:08X}' for h in sorted(helpers)))
# The script functions' own names (overloads share one), by handler.
script_names = collections.defaultdict(set)
for r in csv.DictReader(open(_os.path.join(DATA, 'hs_names.csv'))):
    script_names[int(r['handler'], 16)].add(r['name'])
derived = collections.defaultdict(set)
for h, r in handlers.items():
    rest = {c for c in calls.get(h, []) if c not in helpers}
    if len(rest) == 1 and len(script_names[h]) == 1:
        derived[rest.pop()].update(script_names[h])
out = []
for fn, names in derived.items():
    if fn in symbols or len(names) != 1:
        continue
    out.append((fn, names.pop()))
with open(_os.path.join(DATA, 'derived.csv'), 'w') as f:
    f.write('address,name,handlers_calling\n')
    for fn, name in sorted(out):
        f.write(f'{fn:08X},{name},{len(rev[fn])}\n')
print(len(out), 'engine functions named')
