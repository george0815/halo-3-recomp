#!/usr/bin/env python3
"""Temporary path markers in replacements (docs/ROADMAP.md 6.1): which
branches of a decompiled function the recorded calls actually run.

  markers.py apply PLAN.py     insert the plan's markers (backs up every
                               file it touches first)
  markers.py restore           put the backed-up files back
  markers.py count SET...      after tools/films/replay_calls.sh on those
                               sets with the marked build: "PATH" counts
                               per set, from private/SET/*/replay.log

A plan is a Python file defining PLAN, a list of
(file under H3Native, text that starts the function, anchor, code):
the code goes on its own line before the anchor line, at the anchor's
indentation, after the first occurrence of the anchor that follows the
function's start. When the line before is a braceless if / else / for
(it doesn't end in ";", "{" or "}"), the code and the anchor line are
wrapped in braces together, so the marker doesn't become the statement
the if guards. Helpers for the code (import them: from markers import ...):

  M(name)               always: fprintf(stderr, "PATH name\\n");
  C(cond, a, b)         a when cond holds, else b
  I(cond, a)            a only when cond holds

Markers print to stderr, which the replay's children write to each
film's replay.log; build only build/dev with markers in, and restore before
the final replay (a marked function counts the same, but the build must
match what is committed). Backups go to private/re/port/marker_backup/.
"""
import collections, glob, os, re, runpy, shutil, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
NATIVE = os.path.join(ROOT, 'H3Native')
BACKUP = os.path.join(ROOT, 'private/re/port/marker_backup')


def M(name):
    return 'fprintf(stderr, "PATH %s\\n");' % name


def C(cond, a, b):
    return 'fprintf(stderr, (%s) ? "PATH %s\\n" : "PATH %s\\n");' % (cond, a, b)


def I(cond, a):
    return 'if (%s) fprintf(stderr, "PATH %s\\n");' % (cond, a)


def apply(plan_path):
    plan = runpy.run_path(plan_path)['PLAN']
    if os.path.isdir(BACKUP) and os.listdir(BACKUP):
        sys.exit(f'{BACKUP} holds an earlier backup: "markers.py restore" first')
    files = {}
    for name, function, anchor, code in plan:
        text = files.get(name) or open(os.path.join(NATIVE, name)).read()
        i = text.index(function)
        j = text.index(anchor, i)
        k = text.rfind('\n', 0, j) + 1
        indent = anchor[:len(anchor) - len(anchor.lstrip())]
        before = text[:k].rstrip().rsplit('\n', 1)[-1].strip()
        if before and before[-1] not in ';{}':
            end = text.index('\n', j)
            line = text[j:end].strip()
            if not line.endswith(';'):
                sys.exit(f'{name}: anchor {anchor!r} follows a braceless statement but isn\'t one line')
            text = text[:k] + indent + '{ ' + code + ' ' + line + ' }' + text[end:]
        else:
            text = text[:k] + indent + code + '\n' + text[k:]
        files[name] = text
    os.makedirs(BACKUP, exist_ok=True)
    for name, text in files.items():
        target = os.path.join(BACKUP, name)
        os.makedirs(os.path.dirname(target), exist_ok=True)
        shutil.copy2(os.path.join(NATIVE, name), target)
        if '#include <cstdio>' not in text:
            text = text.replace('#include', '#include <cstdio>\n#include', 1)
        open(os.path.join(NATIVE, name), 'w').write(text)
    print(f'{len(plan)} markers in {len(files)} files')


def restore():
    count = 0
    for path in glob.glob(os.path.join(BACKUP, '**/*.cpp'), recursive=True):
        shutil.copy2(path, os.path.join(NATIVE, os.path.relpath(path, BACKUP)))
        count += 1
    shutil.rmtree(BACKUP, ignore_errors=True)
    print(f'{count} files restored')


def count(sets):
    counts = collections.defaultdict(lambda: [0] * len(sets))
    for i, name in enumerate(sets):
        for log in glob.glob(os.path.join(ROOT, 'private', name, '*/replay.log')):
            for line in open(log, errors='replace'):
                m = re.match(r'PATH (\S+)', line)
                if m:
                    counts[m.group(1)][i] += 1
    print(f'{"":28s}', *(f'{s:>10s}' for s in sets))
    for name in sorted(counts):
        print(f'{name:28s}', *(f'{v:10d}' for v in counts[name]))


def main():
    args = sys.argv[1:]
    if len(args) == 2 and args[0] == 'apply':
        apply(args[1])
    elif args == ['restore']:
        restore()
    elif len(args) >= 2 and args[0] == 'count':
        count(args[1:])
    else:
        sys.exit(__doc__)


if __name__ == '__main__':
    main()
