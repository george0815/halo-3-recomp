"""addrcheck.py: compares every guest address (0x82..., 0x83...) that a native uses with the addresses the original's
instructions make. An address the original never makes (nor any near it) is probably a typing mistake: replays can't see those in
branches that no recording reaches. Prints: function, file:line, address, the nearest one the original makes.
Run it from the repository's root, after `H3RecompLib/ppc` was generated: `python3 tools/re/checks/addrcheck.py`."""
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
n=k=0;far=int(sys.argv[1],0) if len(sys.argv)>1 else 0
for f in sorted(glob.glob('H3Native/**/*.cpp',recursive=True)):
    t=open(f).read()
    if 'generated' in f: continue
    parts=re.split(r'(?m)^(?=H3_REPLACE\w*\(8[0-9A-F]{7},)',t)
    glob_c={}
    for m in re.finditer(r'(\w+)\s*(?:=|\{)\s*0x(8[23][0-9A-Fa-f]{6})u?\s*[;,}]',t): glob_c.setdefault(m[1],set()).add(int(m[2],16))
    pos=len(parts[0])
    for b in parts[1:]:
        m=re.match(r'H3_REPLACE\w*\((\w{8}),\s*(\w+)',b); e=b.find('\n})'); body=b[:e] if e>0 else b
        start=pos; pos+=len(b)
        if m[1] not in A: continue
        s=sorted(made(A[m[1]])); w=None; n+=1
        code='\n'.join(l.split('//')[0] for l in body.split('\n'))
        use={}
        for x in lit.finditer(code):
            v=int(x[1],16); 
            if x.start()<20 : continue
            use.setdefault(v,x.start())
        for name,vs in glob_c.items():
            if len(vs)==1:
                y=re.search(r'\b'+name+r'\b',code)
                if y: use.setdefault(next(iter(vs)),y.start())
        for v,at in use.items():
            if v in s or v in ret: continue
            if w is None: w=wide(m[1])
            if v in w: continue
            i=bisect.bisect(s,v); near=min((s[j] for j in (i-1,i) if 0<=j<len(s)),key=lambda q:abs(q-v),default=None)
            d=None if near is None else near-v
            if d is not None and abs(d)<=far: continue
            k+=1; print(f"{m[2]:50s} {f}:{t.count(chr(10),0,start+at)+1} {v:08X} nearest {'none' if near is None else '%08X (%+d)'%(near,d)}")
print(n,'functions,',k,'addresses to look at')
