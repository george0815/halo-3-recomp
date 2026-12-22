"""offcheck.py: compares the offsets (address + 123) a native loads from or stores to with the numbers in the original's
instructions (and in those of the functions it calls); sums of two of them count too.
Run it from the repository's root, after `H3RecompLib/ppc` was generated: `python3 tools/re/checks/offcheck.py`."""
import re,glob,bisect,sys
A={}  # address -> [asm lines]
for p in glob.glob('H3RecompLib/ppc/ppc_recomp.*.cpp'):
    cur=None
    for l in open(p):
        m=re.match(r'PPC_FUNC_IMPL\(__imp__sub_(\w{8})\)',l)
        if m: cur=A.setdefault(m[1],[]); continue
        if cur is not None and l.startswith('\t// '): cur.append(l[4:].strip())
        elif l.startswith('}'): cur=None
M=0xFFFFFFFF
def made(lines):
    r={};out=set()
    def put(d,v):
        r.setdefault(d,set()); r[d]={v} if len(r[d])>6 else r[d]|{v}; out.add(v)
    for l in lines:
        op,_,a=l.partition(' '); a=[x.strip() for x in a.split(',')]
        try:
            if op=='lis': r[a[0]]=set(); put(a[0],(int(a[1])<<16)&M)
            elif op in('addi','addis','ori','oris'):
                k=int(a[2],0)
                src=set(r.get(a[1],()))
                if op in('addi','ori') or src:
                    vs=[((v+k) if op=='addi' else (v+(k<<16)) if op=='addis' else (v|k) if op=='ori' else (v|(k<<16)))&M for v in src]
                    r[a[0]]=set()
                    for v in vs: put(a[0],v)
            elif op=='mr' : r[a[0]]=set(r.get(a[1],()))
            elif op=='add' or (op.endswith('x') and op[0] in 'ls' and len(a)==3):
                vs=[(x+y)&M for x in r.get(a[1],()) for y in r.get(a[2],())]
                for v in vs: out.add(v)
                if op=='add':
                    keep=set(vs) or set(r.get(a[1],()))|set(r.get(a[2],()))
                    r[a[0]]=keep
            else:
                m=re.match(r'(-?\d+)\((r\d+)\)',a[-1]) if len(a)>1 else None
                if m:
                    for v in r.get(m[2],()): out.add((v+int(m[1]))&M)
                    if op.startswith('l'): r.pop(a[0],None)
        except (ValueError,IndexError): pass
    return sorted(v for v in out if 0x82000000<=v<0x84000000)
ret=set(); C={}
for a,ls in A.items():
    at=int(a,16)
    for i,l in enumerate(ls):
        if l.startswith(('bl ','bctrl')): ret.add(at+4*i+4)
        m=re.match(r'(?:bl|b) 0x(\w+)',l)
        if m: C.setdefault(a,set()).add(m[1].upper())
W={}
def wide(a,depth=2):
    # what the function makes itself, and what the functions it calls make (our version may do their work itself)
    s=set(made(A[a])) if a in A else set()
    if depth:
        for c in C.get(a,()): s|=W.setdefault((c,depth-1),wide(c,depth-1) if (c,depth-1) not in W else W[(c,depth-1)])
    return s
lit=re.compile(r'\b0x(8[23][0-9A-Fa-f]{6})u?\b')

D={}
def deep(a,d=3):
    k=(a,d)
    if k in D: return D[k]
    D[k]=set(); s=set(C.get(a,()))
    if d:
        for c in list(s): s|=deep(c,d-1)
    D[k]=s; return s

I={}
def imm(a):
    if a in I: return I[a]
    s=set()
    for l in A.get(a,()):
        for x in re.findall(r'(?<![\w])(-?(?:0x)?[0-9a-fA-F]+)(?=\(|,|$)',l):
            try: s.add(int(x,0))
            except ValueError: pass
        m=re.match(r'(?:rlwinm|rldicr)\.? \w+,\w+,(\d+),',l)
        if m: s.add(1<<int(m[1]))
    I[a]=s; return s
n=k=0
for f in sorted(glob.glob('H3Native/**/*.cpp',recursive=True)):
    if 'generated' in f: continue
    t=open(f).read(); con={m[1]:int(m[2]) for m in re.finditer(r'(k\w+)\s*=\s*(\d+)\s*[;,]',t)}
    parts=re.split(r'(?m)^(?=H3_REPLACE\w*\(8[0-9A-F]{7},)',t); pos=len(parts[0])
    for b in parts[1:]:
        m=re.match(r'H3_REPLACE\w*\((\w{8}),\s*(\w+)',b); e=b.find('\n})'); body=b[:e] if e>0 else b
        start=pos; pos+=len(b); a=m[1]
        if a not in A: continue
        n+=1; code='\n'.join(l.split('//')[0] for l in body.split('\n'))
        own=imm(a); s=set(own)
        for c in deep(a,2): s|=imm(c)
        sums=None; seen=set()
        for x in re.finditer(r'(?:Load\w*|Store\w*|Real|LoadFloat|GuestRef<\w+>)\(([^;]*?)[,);]',code):
            for y in re.finditer(r'\+ (\d+|0x[0-9A-Fa-f]+|k\w+)\b(?! \*)',x[1]):
                v=con.get(y[1]) if y[1][0]=='k' else int(y[1],0)
                if v is None or v<16 or v in seen or v>=0x80000000: continue
                seen.add(v)
                if v in s: continue
                if sums is None:
                    sums={p+q for p in own for q in own}|{p+q*65536 for p in own for q in own if 0<q<200}
                    sums|={p+q for p in sums for q in own if abs(q)<70000} if len(own)<40 else set()
                if v in sums: continue
                k+=1; print(m[2],f'{f}:{t.count(chr(10),0,start+x.start())+1}',v)
print(n,'functions,',k,'to look at')
