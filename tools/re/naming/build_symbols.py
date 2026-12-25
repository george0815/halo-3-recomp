# build_symbols.py: merges every naming source into symbols.csv
# (address,name,kind,source,confidence,note), one name per address.
import os as _os
ROOT = _os.path.dirname(_os.path.dirname(_os.path.dirname(_os.path.dirname(_os.path.abspath(__file__)))))
DATA = _os.path.join(ROOT, 'private/re')  # inputs and outputs: local data, not in the repository
import csv, collections
import os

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

# Naming round 2 (docs/ROADMAP.md 6.0). These sources only fill gaps: an address that already has a
# name keeps it and gets theirs as a note.
import re
def fill(addr, name, kind, source, conf, note=''):
    if addr in rows:
        if rows[addr]['name'] != name:
            rows[addr]['note'] = (rows[addr]['note'] + '; ' if rows[addr]['note'] else '') + f'{source}: {name}'
        return
    add(addr, name, kind, source, conf, note)

# 4b. The functions of the AI's behaviors, a unit's motor and the kinds of objects (tools/re/name_tables.py --symbols, --motor-symbols,
# --object-symbols): the game has
# lists with their names.
for source in ('behaviors', 'motor', 'object_parts', 'game_systems', 'network_messages'):
    if os.path.exists(_os.path.join(DATA, source + '.csv')):
        for r in csv.DictReader(open(_os.path.join(DATA, source + '.csv'))):
            fill(r['address'], r['name'], 'func', source, 'high', r['note'])

# 5. The native port's replacements (H3_REPLACE_*(ADDR, name, ...) in H3Native and H3Recomp/hooks):
# each name describes the behaviour its replay checks verified. Files that say their names are guesses
# give 'descriptive' names (not the original symbol); the others 'medium'.
for base in ('H3Native', 'H3Recomp/hooks'):
    for folder, _, files in os.walk(_os.path.join(ROOT, base)):
        for file in files:
            if not file.endswith(('.cpp', '.h')):
                continue
            path = _os.path.join(folder, file)
            text = open(path, encoding='utf-8', errors='replace').read()
            guessed = re.search(r'name unconfirmed|names are guesses', text, re.I) is not None
            for m in re.finditer(r'^H3_REPLACE\w*\((8[0-9A-F]{7}),\s*(\w+)', text, re.M):
                fill(m[1], m[2], 'func', 'native', 'descriptive' if guessed else 'medium',
                    'native replacement: ' + _os.path.relpath(path, ROOT))

# 6. RTTI vtables (rtti.py): a function in one class's vtables is Class::vf<slot>; one shared by many
# classes (stubs, pure calls) only gets a note.
rtti = _os.path.join(DATA, 'rtti.csv')
if os.path.exists(rtti):
    slots = collections.defaultdict(set)
    for r in csv.DictReader(open(rtti)):
        slots[r['function']].add((r['cls'], int(r['slot']), int(r['offset'])))
    for function, uses in slots.items():
        classes = {c for c, _, _ in uses}
        if len(classes) == 1:
            cls, slot, offset = min(uses)
            clean = re.sub(r'[<>, ]+', '_', cls).replace('::', '__').strip('_')
            name = f'{clean}__vf{slot}' if offset == 0 else f'{clean}__vf{slot}_at{offset}'
            fill(function, name, 'func', 'rtti', 'medium', f'vtable slot {slot} of {cls}')
        else:
            fill(function, f'maybe_virtual_shared_{function}', 'func', 'rtti', 'low',
                f'in the vtables of {len(classes)} classes, e.g. ' + ', '.join(sorted(classes)[:4]))

# 7. Callees of named functions: an unnamed function with a single caller, which is named, is its helper.
graph = _os.path.join(DATA, 'callgraph.txt')
if os.path.exists(graph):
    callers = collections.defaultdict(set)
    for line in open(graph):
        parts = line.split()
        if len(parts) == 2:
            callers[parts[1].upper()].add(parts[0].upper())
    for callee, who in sorted(callers.items()):
        if callee in rows or len(who) != 1:
            continue
        caller = next(iter(who))
        if caller in rows and rows[caller]['kind'] == 'func':
            base_name = rows[caller]['name'].removeprefix('maybe_')
            fill(callee, f'maybe_{base_name}_helper', 'func', 'callee', 'low', f'only called by {rows[caller]["name"]}')

# 8. Notes: the tag groups a function's code names (tag_groups.py) and the source files its strings
# name (strings_xref.py).
def note(addr, text):
    if addr in rows:
        rows[addr]['note'] = (rows[addr]['note'] + '; ' if rows[addr]['note'] else '') + text
groups_tsv = _os.path.join(DATA, 'function_groups.tsv')
if os.path.exists(groups_tsv):
    for line in list(open(groups_tsv))[1:]:
        addr, groups = line.rstrip('\n').split('\t')
        note(addr, 'tag groups ' + groups)
strings_tsv = _os.path.join(DATA, 'function_strings.tsv')
if os.path.exists(strings_tsv):
    for line in open(strings_tsv):
        parts = line.rstrip('\n').split('\t')
        if len(parts) == 2:
            files = sorted({s.replace('\\', '/').split('/')[-1] for s in parts[1].split('|') if re.search(r'\.(cpp|h|c)$', s)})
            if files:
                note(parts[0].upper(), 'source ' + ' '.join(files[:3]))

# Overloaded script functions share a name (ai_place with one or two
# parameters): later ones get _2, _3... in address order.
# The most trusted source keeps the plain name (a native's descriptive name that happens to match an
# identified one gets the suffix).
rank = {'high': 0, 'medium': 1, 'descriptive': 2, 'low': 3}
seen = collections.Counter()
for addr in sorted(rows, key=lambda a: (rank.get(rows[a]['confidence'], 4), a)):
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
