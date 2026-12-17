# hs_align.py: names the retail HaloScript handlers by aligning the retail
# table with tag_test's (which has names) on signatures (return type +
# parameter types). Writes hs_names.csv: index, handler, name, confidence.
import os as _os
ROOT = _os.path.dirname(_os.path.dirname(_os.path.dirname(_os.path.dirname(_os.path.abspath(__file__)))))
DATA = _os.path.join(ROOT, 'private/re')  # inputs and outputs: local data, not in the repository
import sys
from hs_tables import x360_functions, pc_functions

def sig(e):
    return (e['ret'], e['params'])

def align(x, pc):
    n, m = len(x), len(pc)
    # LCS over signatures (gaps free), recovering one optimal alignment.
    dp = [[0] * (m + 1) for _ in range(n + 1)]
    for i in range(n - 1, -1, -1):
        for j in range(m - 1, -1, -1):
            if sig(x[i]) == sig(pc[j]):
                dp[i][j] = dp[i + 1][j + 1] + 1
            else:
                dp[i][j] = max(dp[i + 1][j], dp[i][j + 1])
    pairs, i, j = [], 0, 0
    while i < n and j < m:
        if sig(x[i]) == sig(pc[j]) and dp[i][j] == dp[i + 1][j + 1] + 1:
            pairs.append((i, j)); i += 1; j += 1
        elif dp[i + 1][j] >= dp[i][j + 1]:
            i += 1
        else:
            j += 1
    return pairs

if __name__ == '__main__':
    x, pc = x360_functions(), pc_functions()
    pairs = align(x, pc)
    matched = dict(pairs)
    # Confidence: a pair whose neighbours on both sides also pair up
    # one-to-one (no gap right next to it) is "high"; pairs next to a gap
    # in a run of identical signatures could be shifted.
    out = []
    for k, (i, j) in enumerate(pairs):
        prev_ok = k > 0 and pairs[k - 1] == (i - 1, j - 1)
        next_ok = k + 1 < len(pairs) and pairs[k + 1] == (i + 1, j + 1)
        ambiguous = False
        if not (prev_ok and next_ok):
            # a gap next to it: shifted alternatives exist if a neighbour
            # has the same signature
            for di in (-1, 1):
                if 0 <= i + di < len(x) and sig(x[i + di]) == sig(x[i]):
                    ambiguous = True
                if 0 <= j + di < len(pc) and sig(pc[j + di]) == sig(pc[j]):
                    ambiguous = True
        out.append((i, x[i]['handler'], pc[j]['name'], 'low' if ambiguous else 'high'))
    with open(_os.path.join(DATA, 'hs_names.csv'), 'w') as f:
        f.write('index,handler,name,confidence\n')
        for i, h, name, conf in out:
            f.write(f'{i},{h:08X},{name},{conf}\n')
    print(len(x), 'retail,', len(pc), 'tag_test,', len(pairs), 'matched,',
          sum(1 for o in out if o[3] == 'high'), 'high confidence')
