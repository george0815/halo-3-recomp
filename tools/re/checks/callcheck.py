"""callcheck.py: compares which functions (sub_...) and which game state slots (TlsSlot numbers) a native uses with those the
original uses, itself or in the functions it calls. What the original never uses is probably a typing mistake.
Run it from the repository's root, after `H3RecompLib/ppc` was generated: `python3 tools/re/checks/callcheck.py`."""
import os,sys; sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),'../naming')); from call_addresses import with_addresses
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
def lis(a): return {int(m) for l in A.get(a,()) for m in re.findall(r'^li r\d+,(-?\d+)$',l)} | {int(m) for l in A.get(a,()) for m in re.findall(r'^lwz r\d+,(-?\d+)\(r\d+\)$',l)}
SL={}
for f in glob.glob('H3Native/types/game_state_slots.h'):
    for m in re.finditer(r'uint32_t (k\w+)\s*=\s*(\d+);',open(f).read()): SL[m[1]]=int(m[2])
n=k=0
for f in sorted(glob.glob('H3Native/**/*.cpp',recursive=True)):
    if 'generated' in f: continue
    t=with_addresses(open(f).read()); con={m[1]:int(m[2]) for m in re.finditer(r'uint32_t (k\w+)\s*=\s*(\d+)\s*[;,]',t)}
    parts=re.split(r'(?m)^(?=H3_REPLACE\w*\(8[0-9A-F]{7},)',t); pos=len(parts[0])
    for b in parts[1:]:
        m=re.match(r'H3_REPLACE\w*\((\w{8}),\s*(\w+)',b); e=b.find('\n})'); body=b[:e] if e>0 else b
        start=pos; pos+=len(b); a=m[1]
        if a not in A: continue
        n+=1; code='\n'.join(l.split('//')[0] for l in body.split('\n')); ln=lambda at:t.count(chr(10),0,start+at)+1
        ind=any(l.startswith('bctr') for l in A[a])
        seen=set()
        for x in re.finditer(r'\bsub_(8\w{7})\b',code):
            c=x[1]
            if c in seen: continue
            seen.add(c)
            if c in C.get(a,()): continue
            d=deep(a)
            k+=1; print('CALL',m[2],f'{f}:{ln(x.start())}',c,'called deeper' if c in d else 'NEVER by the original','(has indirect calls)' if ind else '')
        for x in re.finditer(r'TlsSlot\(ctx, *(?:\w+::)*(\w+)\)',code):
            v=x[1]; v=int(v) if v.isdigit() else con.get(v,SL.get(v))
            if v is None: continue
            if v in lis(a) or any(v in lis(c) for c in deep(a,2)): continue
            k+=1; print('SLOT',m[2],f'{f}:{ln(x.start())}',x[1],v)
print(n,'functions,',k,'to look at')
