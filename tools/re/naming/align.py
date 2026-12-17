# align.py: LCS alignment of two sequences of comparable keys, done twice
# (preferring the earliest and the latest match among equal choices). Pairs
# both alignments agree on are unambiguous; the others could be shifted
# within a run of equal keys.
def _lcs_table(a, b):
    n, m = len(a), len(b)
    dp = [[0] * (m + 1) for _ in range(n + 1)]
    for i in range(n - 1, -1, -1):
        row, nxt = dp[i], dp[i + 1]
        for j in range(m - 1, -1, -1):
            row[j] = nxt[j + 1] + 1 if a[i] == b[j] else (nxt[j] if nxt[j] >= row[j + 1] else row[j + 1])
    return dp

def _walk(a, b, dp, prefer_skip_a):
    pairs, i, j = [], 0, 0
    while i < len(a) and j < len(b):
        if a[i] == b[j] and dp[i][j] == dp[i + 1][j + 1] + 1 and not (
                prefer_skip_a and dp[i + 1][j] == dp[i][j]) and not (not prefer_skip_a and dp[i][j + 1] == dp[i][j]):
            pairs.append((i, j)); i += 1; j += 1
        elif dp[i + 1][j] == dp[i][j] and (prefer_skip_a or dp[i][j + 1] != dp[i][j]):
            i += 1
        elif dp[i][j + 1] == dp[i][j]:
            j += 1
        else:
            pairs.append((i, j)); i += 1; j += 1
    return pairs

def align(a, b):
    """Returns (pairs, sure): an optimal alignment and the set of pairs
    every tie-break agrees on."""
    dp = _lcs_table(a, b)
    first = _walk(a, b, dp, False)
    second = _walk(a, b, dp, True)
    return first, set(first) & set(second)
