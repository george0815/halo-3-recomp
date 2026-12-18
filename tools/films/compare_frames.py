#!/usr/bin/env python3
"""Compares the frames two film runs saved at the same level times.

    compare_frames.py <dir a> <dir b> [--diff <out dir>] [--tolerance N]

Both directories hold level_<time>.png (run_film.sh with
H3_SNAPSHOT_LEVEL=<first>-<last>/<every>: the frame presented after those
level times). For every time both have, prints whether the pictures are
identical; for one that differs, how many pixels (and their share), the
largest difference of a channel and the box around them. --diff writes,
for each differing frame, an image with the differing pixels in red over a
darkened copy of a. --tolerance N counts a pixel as equal when no channel
differs by more than N (default 0: exact). Exits 1 if any frame differs or
a time is missing from either side.
"""
import argparse
import os
import re
import sys

import numpy as np
from PIL import Image


def frames(path):
    out = {}
    for name in os.listdir(path):
        m = re.fullmatch(r'level_(\d+)\.png', name)
        if m:
            out[int(m.group(1))] = os.path.join(path, name)
    return out


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('a')
    parser.add_argument('b')
    parser.add_argument('--diff')
    parser.add_argument('--tolerance', type=int, default=0)
    args = parser.parse_args()
    a, b = frames(args.a), frames(args.b)
    times = sorted(set(a) | set(b))
    if not times:
        print('no level_<time>.png frames')
        return 1
    if args.diff:
        os.makedirs(args.diff, exist_ok=True)
    same = differ = missing = 0
    for t in times:
        if t not in a or t not in b:
            print(f'{t:7d}  only in {"b" if t not in a else "a"}')
            missing += 1
            continue
        x = np.asarray(Image.open(a[t]).convert('RGB'), dtype=np.int16)
        y = np.asarray(Image.open(b[t]).convert('RGB'), dtype=np.int16)
        if x.shape != y.shape:
            print(f'{t:7d}  sizes differ: {x.shape[1]}x{x.shape[0]} and {y.shape[1]}x{y.shape[0]}')
            differ += 1
            continue
        delta = np.abs(x - y).max(axis=2)
        bad = delta > args.tolerance
        count = int(bad.sum())
        if count == 0:
            same += 1
            continue
        differ += 1
        rows, cols = np.nonzero(bad)
        print(f'{t:7d}  {count} pixels differ ({100.0 * count / bad.size:.3f}%), largest {int(delta.max())}, '
              f'in x {cols.min()}-{cols.max()}, y {rows.min()}-{rows.max()}')
        if args.diff:
            picture = (x * 0.35).astype(np.uint8)
            picture[bad] = (255, 0, 0)
            Image.fromarray(picture).save(os.path.join(args.diff, f'diff_{t}.png'))
    print(f'{same} frames identical, {differ} differ, {missing} missing (of {len(times)})')
    return 1 if differ or missing else 0


if __name__ == '__main__':
    sys.exit(main())
