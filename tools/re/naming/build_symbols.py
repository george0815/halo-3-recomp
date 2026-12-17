# build_symbols.py: merges every naming source into symbols.csv
# (address,name,kind,source,confidence,note), one name per address.
import os as _os
ROOT = _os.path.dirname(_os.path.dirname(_os.path.dirname(_os.path.dirname(_os.path.abspath(__file__)))))
DATA = _os.path.join(ROOT, 'private/re')  # inputs and outputs: local data, not in the repository
import csv, collections

rows = {}
def add(addr, name, kind, source, conf, note=''):
    if addr in rows and rows[addr]['confidence'] == 'high' and conf != 'high':
        return
    rows[addr] = dict(address=addr, name=name, kind=kind, source=source, confidence=conf, note=note)

# 1. Hand-identified (sessions' notes): trusted.
for r in csv.DictReader(open(_os.path.join(DATA, 'curated.csv'))):
    add(r['address'].upper(), r['name'], r['kind'], 'curated', 'high', r['note'])

# 2. HaloScript handlers. One name per handler: unique handlers take the
# function's name; handlers shared by several functions get the first
# name plus a note listing them.
by_handler = collections.defaultdict(list)
for r in csv.DictReader(open(_os.path.join(DATA, 'hs_names.csv'))):
    if int(r['handler'], 16) == 0:
        continue
    by_handler[r['handler']].append(r)
for handler, entries in by_handler.items():
    names = [e['name'] for e in entries]
    conf = 'high' if all(e['confidence'] == 'high' for e in entries) else 'low'
    if handler == '822D78B0':
        name, note = 'hs_unimplemented_debug_function', f'{len(names)} debug script functions compiled out of retail'
    elif len(entries) == 1:
        name, note = 'hs_' + names[0], f"script function #{entries[0]['index']}"
    else:
        name, note = 'hs_' + names[0] + '_etc', 'shared by script functions: ' + ' '.join(names[:12])
    if conf != 'high':
        name = 'maybe_' + name
    if handler not in rows:
        add(handler, name.replace('!', 'not').replace('=', 'eq').replace('<', 'lt').replace('>', 'gt')
            .replace('+', 'add').replace('-', 'sub').replace('*', 'mul').replace('/', 'div'), 'func', 'hs_table', conf, note)

# 3. HaloScript external globals with addresses.
for r in csv.DictReader(open(_os.path.join(DATA, 'hs_globals.csv'))):
    name = 'g_' + r['name'] if r['confidence'] == 'high' else 'maybe_g_' + r['name']
    add(r['address'], name, 'data', 'hs_globals', r['confidence'], f"script global, type {r['type']}")

# 4. Engine functions a single script handler calls (derive_engine_names.py).
import os
if os.path.exists(_os.path.join(DATA, 'derived.csv')):
    for r in csv.DictReader(open(_os.path.join(DATA, 'derived.csv'))):
        add(r['address'], r['name'], 'func', 'hs_callee', 'medium',
            f"the only non-helper call of script handler hs_{r['name']}; called from {r['handlers_calling']} places")

# Overloaded script functions share a name (ai_place with one or two
# parameters): later ones get _2, _3... in address order.
seen = collections.Counter()
for addr in sorted(rows):
    name = rows[addr]['name']
    seen[name] += 1
    if seen[name] > 1:
        rows[addr]['name'] = f'{name}_{seen[name]}'

with open(_os.path.join(DATA, 'symbols.csv'), 'w', newline='') as f:
    w = csv.DictWriter(f, fieldnames=['address', 'name', 'kind', 'source', 'confidence', 'note'])
    w.writeheader()
    for addr in sorted(rows):
        w.writerow(rows[addr])
c = collections.Counter((r['source'], r['confidence']) for r in rows.values())
print(len(rows), 'symbols', dict(c))
