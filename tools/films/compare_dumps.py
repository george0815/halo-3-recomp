#!/usr/bin/env python3
"""Compares two replays of a film word for word, with no mask.

    compare_dumps.py <run dir> <run dir> [--words] [--logs]

For each level time both run dirs have a raw state of (run_film.sh --dump:
state_<level time>.bin), counts the words that differ by the rule that
would mask them (learn_mask.py's: data array, object field, free object
memory, the gap after an array, a global word). A word in a gap between
data arrays is also named by the game state allocation it falls in (the
retail allocation registry in H3Native/types/game_state_slots.h: a dump
starts at the game state heap, so its offsets are that heap's offsets):
"after effect geometry sample" turned out to be the effect messaging
queue, "after breakable surface set broken ev" the scripted camera and
observer globals.

    --words   every differing word: guest address, offset, both values
              (and as floats), its rule and allocation
    --logs    also where the runs' logs first differ (game/h3recomp.log):
              the cosmetic seed per tick ([localseed], H3_LOG_LOCAL_SEED)
              and XMA kicks per tick ([xmakick], H3_LOG_XMA_KICKS; the
              order within a tick and the pipeline thread ignored), each
              over the film's level (from the last tick counter reset)

Film determinism work (docs/debugging.md, H3_AUDIO_LOCKSTEP): two replays
should come out identical; this shows what still differs and where.
"""
import bisect
import collections
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import learn_mask  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SLOTS = os.path.join(ROOT, 'H3Native', 'types', 'game_state_slots.h')
# The registry heap the dumped game state is (offsets match: main_timing at
# 0x21C, the effect messaging queue at 0x2D9ED4).
STATE_HEAP = 2


def allocations():
    """(offset, bytes, name) of the dumped heap's registered allocations,
    by offset (the TLS slot as the name when the game passed none)."""
    out = []
    if not os.path.exists(SLOTS):
        return out
    pattern = re.compile(r'\{ (\d+), "([^"]*)", \w+, -?\d+, -?\d+, (-?\d+), (0x[0-9A-F]+), (0x[0-9A-F]+) \}')
    for line in open(SLOTS):
        m = pattern.search(line)
        if m and int(m.group(3)) == STATE_HEAP:
            out.append((int(m.group(4), 16), int(m.group(5), 16), m.group(2) or f'TLS slot {m.group(1)}'))
    return sorted(out)


def allocation(allocs, starts, offset):
    """The registered allocation an offset falls in, as 'name +offset'."""
    k = bisect.bisect_right(starts, offset) - 1
    if k >= 0 and offset < allocs[k][0] + allocs[k][1]:
        return f'{allocs[k][2]} +0x{offset - allocs[k][0]:X}'
    return ''


def state_base(state):
    """Guest address of a dump's first byte (from the object array's
    element pointer), or None."""
    arrays = learn_mask.find_arrays(state)
    pool = [a for a in arrays if a[2] == 'object']
    if not pool:
        return None
    elements = struct.unpack_from('>I', state, pool[0][0] + learn_mask.ARRAY_ELEMENTS)[0]
    return elements - (pool[0][0] + learn_mask.ARRAY_HEADER_BYTES)


def compare_dumps(a_dir, b_dir, words):
    pattern = re.compile(r'state_(\d+)\.bin$')
    times = sorted(int(m.group(1)) for name in os.listdir(a_dir) if (m := pattern.match(name))
                   and os.path.exists(os.path.join(b_dir, name)))
    if not times:
        print('no level time has a dump in both run dirs')
        return
    allocs = allocations()
    starts = [a[0] for a in allocs]
    for time in times:
        a = open(os.path.join(a_dir, f'state_{time}.bin'), 'rb').read()
        b = open(os.path.join(b_dir, f'state_{time}.bin'), 'rb').read()
        if len(a) != len(b):
            print(f'level time {time}: sizes differ ({len(a)} / {len(b)} bytes)')
            continue
        differ = [i for c in range(0, len(a), 4096) if a[c:c + 4096] != b[c:c + 4096]
                  for i in range(c, min(c + 4096, len(a)), 4) if a[i:i + 4] != b[i:i + 4]]
        print(f'level time {time}: {len(differ)} words differ' + ('' if differ else ' (identical)'))
        if not differ:
            continue
        layout = learn_mask.dump_layout(a)
        base = state_base(a) or 0
        groups = collections.Counter()
        for i in differ:
            rule = layout.rule(i)
            name = learn_mask.format_rule(rule)
            if rule[0] in ('after', 'word'):
                where = allocation(allocs, starts, i)
                if where:
                    name += f'  [{where.rsplit(" +", 1)[0]}]'
            groups[name] += 1
            if words:
                fa, fb = struct.unpack('>f', a[i:i + 4])[0], struct.unpack('>f', b[i:i + 4])[0]
                print(f'    {base + i:08X} +{i:06X} {a[i:i + 4].hex()} {b[i:i + 4].hex()} '
                      f'({fa:.6g} / {fb:.6g})  {name}  {allocation(allocs, starts, i)}')
        for name, count in groups.most_common():
            print(f'  {count:6} {name}')


def level_lines(path, tag):
    """The [tag] lines of a log from the film's level on (the last time the
    tick counter went down), as (tick, rest)."""
    out = []
    for line in open(path, errors='replace'):
        m = re.search(r'\[' + tag + r'\] tick (\d+) (.*)', line)
        if m:
            out.append((int(m.group(1)), m.group(2)))
    start = 0
    for k in range(1, len(out)):
        if out[k][0] < out[k - 1][0]:
            start = k
    return out[start:]


def compare_logs(a_dir, b_dir):
    logs = [os.path.join(d, 'game', 'h3recomp.log') for d in (a_dir, b_dir)]
    if not all(os.path.exists(p) for p in logs):
        print('logs: no game/h3recomp.log in both run dirs')
        return
    for tag, key in (('localseed', lambda rest: rest),
                     ('xmakick', lambda rest: re.sub(r'thread \S+ ', '', rest))):
        per = []
        for path in logs:
            ticks = collections.defaultdict(list)
            for tick, rest in level_lines(path, tag):
                ticks[tick].append(key(rest))
            per.append(ticks)
        if not per[0] or not per[1]:
            print(f'{tag}: not logged')
            continue
        last = min(max(per[0]), max(per[1]))
        first = next((t for t in range(last + 1) if sorted(per[0].get(t, [])) != sorted(per[1].get(t, []))), None)
        if first is None:
            print(f'{tag}: identical through level tick {last}')
        else:
            print(f'{tag}: first differs at level tick {first} (of {last})')
            print(f'    a: {sorted(per[0].get(first, []))[:3]}')
            print(f'    b: {sorted(per[1].get(first, []))[:3]}')


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    if len(args) != 2:
        sys.exit(__doc__)
    if '--logs' in sys.argv:
        compare_logs(*args)
    compare_dumps(*args, '--words' in sys.argv)


if __name__ == '__main__':
    main()
