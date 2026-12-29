#!/usr/bin/env python3
# call_names.py [--out <folder>] <file.cpp> ..: the native files call the game's functions by name instead of by address:
#   PPC_EXTERN_FUNC(sub_8209B308);  // vector3d_normalize       becomes   H3_GAME_FUNCTION(8209B308, vector3d_normalize);
#   Call(ctx, base, sub_8209B308, direction)                    becomes   Call(ctx, base, vector3d_normalize, direction)
# The names come from the natives themselves (H3_REPLACE_..(address, name, ..) and "PPC_FUNC(sub_..)  // name") and from
# library_names.txt beside this script (functions of the libraries: "address name"). Run it again whenever names have changed: it reads the
# old names from the H3_GAME_FUNCTION lines and puts the new ones in. The compiled code stays the same. Without a name, or when the name
# already means something else in the file, a call keeps its address. --out writes the result to another folder, for a look at it.
import glob, os, re, sys
W = os.path.realpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../..')) + '/'
LIMIT = 140
args = sys.argv[1:]; out = None
if '--out' in args: i = args.index('--out'); out = args[i + 1]; del args[i:i + 2]
N = {}
lib = W + 'tools/re/naming/library_names.txt'
if os.path.exists(lib):
    for l in open(lib):
        m = re.match(r'(8[0-9A-F]{7}) (\w+)', l)
        if m: N[m[1]] = m[2]
for f in glob.glob(W + 'H3Native/**/*.cpp', recursive=True):
    t = open(f).read()
    for m in re.finditer(r'^PPC_FUNC\(sub_(8[0-9A-F]{7})\)\s*//\s*(\w+)\s*$', t, re.M): N.setdefault(m[1], m[2])
    for m in re.finditer(r'^H3_REPLACE\w*\((8[0-9A-F]{7}),\s*(\w+)', t, re.M): N[m[1]] = m[2]
# The game's own copies of C's functions: "ceil" would mean the C++ library's function, so they are called game_ceil etc.
C = set('''acos asin atan atan2 ceil cos exp fabs floor fmod frexp iswalpha iswctype iswdigit iswspace ldexp log log10 memchr memcmp memcpy memmove
memset modf pow sin sqrt sprintf strcat strchr strcmp strcpy strcspn strlen strncat strncmp strncpy strpbrk strrchr strspn strstr strtok strtol
tan tolower toupper towlower towupper wcscat wcschr wcscmp wcscpy wcslen wcsncmp wcsncpy wcsrchr wcsstr'''.split())
for a, n in N.items():
    if n in C: N[a] = 'game_' + n
TOKEN = re.compile(r'"(?:[^"\\]|\\.)*"|\'(?:[^\'\\]|\\.)*\'|//.*|[A-Za-z_]\w*')
def put(path, text):
    """Write a file under another name first: a compiler may have the old one open."""
    with open(path + ".new", "w") as f:
        f.write(text)
    os.replace(path + ".new", path)


def words(code, use):  # calls use(word) for every word outside of texts and comments; gives the new line
    return TOKEN.sub(lambda m: m[0] if m[0][0] in '"\'' or m[0].startswith('//') else use(m[0]), code)
def cut(l):  # (code, comment)
    for m in TOKEN.finditer(l):
        if m[0].startswith('//'): return l[:m.start()], l[m.start():]
    return l, ''
def places(s):  # where a statement may go on in the next line: (depth of brackets, place)
    P = []; d = 0; i = 0; n = len(s); q = None
    while i < n:
        c = s[i]
        if q:
            if c == '\\': i += 1
            elif c == q: q = None
        elif c == '"' or (c == "'" and not (i and s[i - 1].isalnum())): q = c
        elif c in '([{': d += 1
        elif c in ')]}': d -= 1
        elif c == ',' and s[i + 1:i + 2] == ' ': P.append((d, i + 1))
        elif c == ' ' and re.match(r' (&&|\|\||\?|:|\+|-|\*|\||&|=) ', s[i:i + 4]):
            P.append((d + (0.2 if s[i + 1:i + 3] in ('&&', '||') else 0.1 if s[i + 1] in '?:' else 1.5), i))
        i += 1
    return P
def wrap(s):  # a whole statement in one line -> lines that are short enough
    ind = len(s) - len(s.lstrip()); L = []; first = True
    while len(s) > LIMIT:
        lead = len(s) - len(s.lstrip()); P = [(d, p) for d, p in places(s) if lead + 24 < p <= LIMIT]
        if not P: break
        best = min(P, key=lambda x: (x[0] + (0 if x[1] > LIMIT * 0.55 else 1.2), -x[1]))[1]
        L.append(s[:best].rstrip()); s = ' ' * (ind + 4) + s[best:].strip()
    return L + [s]
def join(L, i):  # the statement that begins in line i: (how many lines, as one line); None if it can't be joined
    ind = len(L[i]) - len(L[i].lstrip()); j = i + 1; s = L[i].rstrip()
    while j < len(L) and L[j].strip() and len(L[j]) - len(L[j].lstrip()) >= ind + 4 and not re.search(r'([;{}]|^\s*else)$', cut(L[j - 1])[0].rstrip()) and not L[j].lstrip().startswith('//'):
        if cut(L[j - 1])[1]: return None
        s += ' ' + L[j].strip(); j += 1
    return j - i, s
def convert(t):
    L = t.split('\n'); old = {}
    for l in L:
        m = re.match(r'\s*H3_GAME_FUNCTION\((8[0-9A-F]{7}), (\w+)\);', l)
        if m: old[m[2]] = m[1]
    # What the words of the file mean already
    seen = {}; used = set(); first = {}; line = 0
    for line, l in enumerate(L):
        if re.match(r'\s*(H3_GAME_FUNCTION|PPC_EXTERN_FUNC|PPC_FUNC|PPC_WEAK_FUNC|#)', l): continue
        c = re.sub(r'^(H3_REPLACE\w*\(8[0-9A-F]{7}, )\w+', r'\1', l)
        def note(w):
            m = re.match(r'sub_(8[0-9A-F]{7})$', w)
            if m or w in old: a = m[1] if m else old[w]; used.add(a); first.setdefault(a, line)
            else: seen[w] = 1
            return w
        words(c, note)
    declared = {m[1] for l in L for m in [re.match(r'PPC_EXTERN_FUNC\(sub_(8[0-9A-F]{7})\);', l)] if m} | set(old.values())
    new = {}; taken = set()
    for a in sorted(used):
        n = N.get(a)
        if not n or n in seen or n in taken or a not in declared: continue
        new[a] = n; taken.add(n)
    def use(w):
        m = re.match(r'sub_(8[0-9A-F]{7})$', w); a = m[1] if m else old.get(w)
        return w if a is None else new.get(a, 'sub_' + a)
    # A function that is used above the line that declares it: its line goes to the first ones, or below the #includes
    DECLARED = r'(?:PPC_EXTERN_FUNC\(sub_(8[0-9A-F]{7})\);|H3_GAME_FUNCTION\((8[0-9A-F]{7}), \w+\);)(.*)$'
    at = {}
    for i, l in enumerate(L):
        m = re.match(DECLARED, l)
        if m: at.setdefault(m[1] or m[2], i)
    top = min(at.values(), default=0); include = max((i for i, l in enumerate(L) if l.startswith('#include')), default=0)
    late = [a for a in at if a in new and first[a] < at[a]]
    if late:
        lines = [L[at[a]] for a in late]
        for a in late: L[at[a]] = None
        if top < min(first[a] for a in late) and L[top] is not None: L[top:top] = lines
        else: L[include + 1:include + 1] = [''] + lines
        L = [l for l in L if l is not None]
    R = []; i = 0; done = set()
    while i < len(L):
        l = L[i]; m = re.match(DECLARED, l)
        if m:
            a = m[1] or m[2]; note = re.sub(r'^\s*//\s*\w+(?=$|\s*\()', '', m[3]).strip(); note = '' if note in ('(below)', '(above)', '//') else m[3].strip()
            i += 1
            if a in done: continue
            done.add(a)
            if a in new: R.append(f'H3_GAME_FUNCTION({a}, {new[a]});' + ('  ' + note if note and N.get(a, '') not in note else ''))
            else: R.append(f'PPC_EXTERN_FUNC(sub_{a});' + ('  ' + m[3].strip() if m[3].strip() else f'  // {N[a]}' if a in N else ''))
            continue
        if l.lstrip().startswith(('//', '#', 'PPC_FUNC', 'PPC_WEAK')) or not re.search(r'\bsub_8[0-9A-F]{7}\b', l) and not any(w in old for w in re.findall(r'\w+', l)):
            R.append(l); i += 1; continue
        c, k = cut(l); x = words(c, use) + k
        if len(x) <= LIMIT or x == l: R.append(x); i += 1; continue
        j = join(L, i)
        if j is None or k:  # a comment behind the code: goes above it
            if k and j is None or k and j[0] == 1: R += [' ' * (len(l) - len(l.lstrip())) + k] + wrap(words(c, use).rstrip()); i += 1; continue
            R.append(x); i += 1; continue
        R += wrap(words(j[1], use)); i += j[0]
    # H3_GAME_FUNCTION is known through replace.h; the few files without it need the header itself
    if any(l.startswith('H3_GAME_FUNCTION(') for l in R) and not any(re.match(r'#include "(replace|game_function)\.h"', l) for l in R):
        own = [i for i, l in enumerate(R) if l.startswith('#include "')]
        if own: R.insert(next((i for i in own if R[i] > '#include "game_function.h"'), own[-1] + 1), '#include "game_function.h"')
        else: R.insert(next(i for i, l in enumerate(R) if l.startswith('#include')), '#include "game_function.h"')
    return '\n'.join(R), len(new), len(used)
total = 0
for f in args:
    t = open(f).read(); r, n, u = convert(t); total += n
    p = os.path.join(out, os.path.basename(f)) if out else f
    if r != t or out: put(p, r)
print(len(args), 'files,', total, 'names of functions')
