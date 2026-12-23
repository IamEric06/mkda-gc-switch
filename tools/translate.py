#!/usr/bin/env python3
"""Second translation stage.

Reads the C code that DolRecomp generated from the user's own main.dol and writes a faster
version of it: one C function per game function, with the game's registers held in C locals.

usage: translate.py GENERATED_DIR MAIN_DOL SYMBOL_MAP NATIVE_C OUTPUT_DIR

Contains no game code. What it writes is a translation of the game's program: never publish it.
"""
import re,glob,struct,sys,os
if len(sys.argv)<6: sys.exit(__doc__)
GEN,DOL,MAP,NATC,OUT=sys.argv[1:6]
I={}
cm=re.compile(r'^\s*// (80[0-9A-F]{6}): (.*)$')
for fn in sorted(glob.glob(GEN+'/chunks/*.c')):
    cur=None;cyc=0;skip=False
    for ln in open(fn):
        ln=ln.rstrip('\n'); s=ln.strip()
        if s.startswith('return_dispatch_') : cur=None;skip=True
        if s.startswith('static void loop_') or s.startswith('void func_'): cur=None;skip=False;cyc=0;continue
        if skip: continue
        m=cm.match(ln)
        if m:
            a=int(m[1],16)
            if a in I: cur=[];cyc=0;continue
            cur=[]; I[a]=[m[2],cur,cyc]; cyc=0; continue
        m=re.match(r'\s*ctx->downcount -= (\d+);$',ln)
        if m: cyc=int(m[1]);continue
        if re.match(r'label_80[0-9A-F]{6}:$',s): cur=None;continue
        if not s or cur is None: continue
        if ln.startswith('    ctx->pc = 0x') : 
            continue
        if ln=='}' : cur=None; continue
        if ln=='    return;': continue
        if re.match(r'loop_80[0-9A-F]{6}\(ctx\);',s): cur=None;continue
        cur.append(ln)
A=sorted(I); lo,hi=A[0],A[-1]+4
miss=[a for a in range(lo,hi,4) if a not in I];print('instructions',len(I),hex(lo),hex(hi),'missing',len(miss),[hex(x) for x in miss[:3]+miss[-3:]])
# --- split points
starts={0x80005304,lo}
for l in open(MAP):
    p=l.split()
    try:a=int(p[0],16)
    except:continue
    if a in I: starts.add(a)
K={}
for a in A:
    d=I[a][0]; op=d.split()[0]
    k=None
    if op in('b','bl','ba','bla'): k=(op,int(d.split()[1],16))
    elif op=='bc': k=('bc',int(d.split(',')[-1],16))
    elif op in('blr','bclr','blrl','bctr','bctrl','bcctr','bclrl','bcctrl'): k=(op,0)
    if k:K[a]=k
    if k and k[0]=='bl' and k[1] in I: starts.add(k[1])
print('branch ops',{x[0] for x in K.values()})
dol=open(DOL,'rb').read(); words=set()
for i in range(18):
    o=struct.unpack('>I',dol[i*4:i*4+4])[0]; ad=struct.unpack('>I',dol[72+i*4:76+i*4])[0]; z=struct.unpack('>I',dol[144+i*4:148+i*4])[0]
    if not z: continue
    for j in range(0,z&~3,4):
        w=struct.unpack('>I',dol[o+j:o+j+4])[0]
        if lo<=w<hi and not w&3: words.add(w)
S=sorted(starts); 
from bisect import bisect_right
def owner(a): return S[bisect_right(S,a)-1]
# embedded holes
RG=re.compile(r'ctx->gpr\[(\d+)\]');FG=re.compile(r'ctx->fpr\[(\d+)\]');PG=re.compile(r'ctx->ps1\[(\d+)\]')
def N(x): return int(x.rstrip('u'))
def crb(mask):
    m=int(mask,16); return 31-m.bit_length()+1 if m and m&(m-1)==0 else None
def xf(a):
    """returns (lines, uses, defs, flags)"""
    d,b,c=I[a]; fl=set(); L=[]; t='\n'.join(b)
    if 'ppc_fallback_instruction' in t: 
        m=re.search(r'ppc_fallback_instruction\(ctx, (\w+), (\w+)\)',t); return ['FB:%s:%s'%(m[1],m[2])],None
    if 'ppc_rfi' in t: return ['RFI'],None
    if 'ppc_system_call_exception' in t: return ['SC'],None
    if 'ppc_trap_condition' in t: return ['TWI:'+re.search(r'ppc_trap_condition\((.*)\)\) \{',t)[1]],None
    if 'ppc_fp_available_inline' in t: fl.add('fp')
    t='\n'.join(x for x in b if 'ppc_fp_available_inline' not in x and x.strip()!='if (ctx->exception) return;' and '// embedded' not in x)
    if 'cr_bits' in t:
        va,vb=('val_a','val_b') if 'val_a' in t else ('cr_value','0')
        out=[]
        for x in t.split('\n'):
            if 'cr_bits' in x:
                m=re.search(r'\| \(cr_bits << (\d+)',x)
                if m:
                    f=(28-int(m[1]))//4; out.append('        c%d = %s < %s; c%d = %s > %s; c%d = %s == %s; c%d = 0;'%(f*4,va,vb,f*4+1,va,vb,f*4+2,va,vb,f*4+3))
            else: out.append(x)
        t='\n'.join(out)
    def rg(m): return 'r%s'%m[1]
    # register helpers
    t=re.sub(r'for \(u32 r = (\d+)u?; r < (\d+)u?; r\+\+, ea \+= 4\) mem_write32\(ctx, ea, ctx->gpr\[r\]\);',lambda m:' '.join('mem_write32(ctx, ea + %d, ctx->gpr[%d]);'%(4*(i-int(m[1])),i) for i in range(int(m[1]),int(m[2]))),t)
    t=re.sub(r'for \(u32 r = (\d+)u?; r < (\d+)u?; r\+\+, ea \+= 4\) ctx->gpr\[r\] = mem_read32\(ctx, ea\);',lambda m:' '.join('ctx->gpr[%d] = mem_read32(ctx, ea + %d);'%(i,4*(i-int(m[1]))) for i in range(int(m[1]),int(m[2]))),t)
    A3=r'\(ctx, (\d+)u?, (\d+)u?, (\d+)u?\);'
    for n,e in(('fmuls','*'),('fadds','+'),('fsubs','-'),('fdivs','/')):
        t=re.sub('ppc_'+n+A3,lambda m:'f%s = p%s = SG(f%s %s f%s);'%(m[1],m[1],m[2],e,m[3]),t)
    for n,e in(('fmul','*'),('fadd','+'),('fsub','-'),('fdiv','/')):
        t=re.sub('ppc_'+n+A3,lambda m:'f%s = f%s %s f%s;'%(m[1],m[2],e,m[3]),t)
    t=re.sub(r'ppc_frsp\(ctx, (\d+)u?, (\d+)u?\);',r'f\1 = p\1 = SG(f\2);',t)
    A4=r'\(ctx, (\d+)u?, (\d+)u?, (\d+)u?, (\d+)u?\);'
    P=lambda d,x,y:'{ f64 x_ = %s, y_ = %s; f%s = SG(x_); p%s = SG(y_); }'%(x,y,d,d)
    t=re.sub('ppc_ps_madds0'+A4,lambda m:P(m[1],'fma(f%s, f%s, f%s)'%(m[2],m[3],m[4]),'fma(p%s, f%s, p%s)'%(m[2],m[3],m[4])),t)
    t=re.sub('ppc_ps_madds1'+A4,lambda m:P(m[1],'fma(f%s, p%s, f%s)'%(m[2],m[3],m[4]),'fma(p%s, p%s, p%s)'%(m[2],m[3],m[4])),t)
    t=re.sub('ppc_ps_muls0'+A3,lambda m:P(m[1],'f%s * f%s'%(m[2],m[3]),'p%s * f%s'%(m[2],m[3])),t)
    t=re.sub('ppc_ps_muls1'+A3,lambda m:P(m[1],'f%s * p%s'%(m[2],m[3]),'p%s * p%s'%(m[2],m[3])),t)
    for n,e in(('mul','*'),('add','+'),('sub','-')):
        t=re.sub('ppc_ps_'+n+'_op'+A3,lambda m:P(m[1],'f%s %s f%s'%(m[2],e,m[3]),'p%s %s p%s'%(m[2],e,m[3])),t)
    t=re.sub('ppc_ps_sum0'+A4,lambda m:P(m[1],'f%s + p%s'%(m[2],m[4]),'p%s'%m[3]),t)
    t=re.sub('ppc_ps_sum1'+A4,lambda m:P(m[1],'f%s'%m[3],'f%s + p%s'%(m[2],m[4])),t)
    def pm(m):
        sb='-' if m[5]=='true' else ''; ng='-' if m[6]=='true' else ''
        return P(m[1],'%sSG(fma(f%s, f%s, %sf%s))'%(ng,m[2],m[3],sb,m[4]),'%sSG(fma(p%s, p%s, %sp%s))'%(ng,m[2],m[3],sb,m[4]))
    t=re.sub(r'ppc_ps_madd_op\(ctx, (\d+)u?, (\d+)u?, (\d+)u?, (\d+)u?, (\w+), (\w+)\);',pm,t)
    t=re.sub(r'ppc_psq_load_inline\(ctx, (\d+)u?, ea, (\w+), (\d+)u?, (\w+), (\w+)\);',r'PSQL(\1, f\1, p\1, ea, \2, \3, \4, \5);',t)
    t=re.sub(r'ppc_psq_store_inline\(ctx, (\d+)u?, ea, (\w+), (\d+)u?, (\w+), (\w+)\);',r'PSQS(\1, f\1, p\1, ea, \2, \3, \4, \5);',t)
    def fc(m):
        f=int(m[1])*4; return 'c%d = %s < %s; c%d = %s > %s; c%d = %s == %s; c%d = !(c%d | c%d | c%d);'%(f,m[2],m[3],f+1,m[2],m[3],f+2,m[2],m[3],f+3,f,f+1,f+2)
    t=re.sub(r'ppc_fcmp\(ctx, (\d+)u?, ([^,]+), ([^,]+), \w+\);',fc,t)
    t=re.sub(r'ppc_fma\(','VFMA(',t); t=re.sub(r'ppc_fctiw\(ctx, ([^,]+), true, &result\)',r'VFCTIW(\1, &result)',t)
    t=t.replace('dolrecomp_f32_from_bits(','B2F(').replace('dolrecomp_f32_to_bits(','F2B(').replace('dolrecomp_f64_from_bits(','B2D(').replace('dolrecomp_f64_to_bits(','D2B(').replace('dolrecomp_ps_from_bits(','B2F(').replace('dolrecomp_ps_to_bits(','F2B(').replace('dolrecomp_rotl32(','ROL(')
    t=re.sub(r'mem_read(\d+)\(ctx, ',r'R\1(',t); t=re.sub(r'mem_write(\d+)\(ctx, ',r'W\1(',t)
    t=RG.sub(r'r\1',t);t=FG.sub(r'f\1',t);t=PG.sub(r'p\1',t)
    t=re.sub(r'\(\(ctx->cr & 0x([0-9A-F]+)u\) != 0\)',lambda m:'(c%d != 0)'%crb(m[1]),t)
    m=re.search(r'u32 mask = 0x80000000u >> (\d+)',t)
    if m:
        t=re.sub(r'\(ctx->cr >> \(31u - (\d+)u\)\) & 1u',r'c\1',t); t=re.sub(r'ctx->cr = .*;','c%s = value;'%m[1],t); t=re.sub(r'\s*u32 mask = .*;','',t,count=1)
    if 'ctx->cr' in t:
        allc=['c%d'%i for i in range(32)]
        if re.search(r'ctx->cr = ',t): t='{ PACKALL; '+t.strip()+' UNPACKALL; }'; fl.add('crrw')
        else: t='{ PACKALL; '+t.strip()+' }'; fl.add('crr')
    t=t.replace('ctx->lr','lr').replace('ctx->ctr','ctr').replace('ctx->xer','xer').replace('ctx->ctr--','ctr--')
    return t.split('\n') if t else [],fl
V=re.compile(r'\b([rfpc](?:3[01]|[12]?\d)|lr|ctr|xer)\b')
ALLC=set('c%d'%i for i in range(32))
def ud(t,fl):
    """uses before defs, defs (defs only when surely written)"""
    u=set();d=set();md=set()
    if fl and ('crr' in fl or 'crrw' in fl): u|=ALLC
    cond=0
    for st in re.split(r'[;{}]|\n',t):
        st=st.strip()
        if not st: continue
        if st.startswith('ctr--'): 
            if 'ctr' not in d:u.add('ctr')
            d.add('ctr');continue
        isc=st.startswith('if') or st.startswith('else') or st.startswith('for')
        m=re.match(r'^((?:(?:r\d+|f\d+|p\d+|c\d+|lr|ctr|xer) = )+)(.*)$',st)
        if m and not isc:
            for x in V.findall(m[2]):
                if x not in d:u.add(x)
            for x in V.findall(m[1]): md.add(x); d.add(x)
            continue
        if st.startswith('PSQL('):
            q=st[5:].split(','); 
            for x in V.findall(','.join(q[3:])):
                if x not in d:u.add(x)
            d|={q[1].strip(),q[2].strip()};md|=d;continue
        defs=set(re.findall(r'\b(r\d+|f\d+|p\d+|c\d+|lr|ctr|xer) = ',st))
        for x in V.findall(st):
            if x not in d: u.add(x)
        md|=defs
    if fl and 'crrw' in fl: d|=ALLC;md|=ALLC
    # conditional sections ("if"/"else" bodies split over statements): treat as maybe-defined
    if re.search(r'\bif \(|\belse\b',t):
        u|=(d-set()) if False else set()
        body=re.sub(r'\s+',' ',t)
        # anything assigned inside an if/else counts as used too
        for m in re.finditer(r'(?:if \([^{;]*\)|else) \{?([^}]*)',body):
            for x in re.findall(r'\b(r\d+|f\d+|p\d+|c\d+|lr|ctr|xer) = ',m[1]): u.add(x); d.discard(x)
    return u,d,md|d
# ---------------- per function
FN={}
vecs=set()
class F:pass
def build(s,e):
    f=F();f.s=s;f.e=e;f.X={};f.lead={s};f.ent=set();f.calls={}
    ad=[a for a in range(s,e,4) if a in I]; f.ad=ad
    hasj=any(K.get(a,('',))[0] in('bctr','bcctr') for a in ad)
    f.jt=sorted(w for w in words if s<=w<e) if hasj else []
    for w in f.jt:f.lead.add(w)
    for a in ad:
        L,fl=xf(a); k=K.get(a); f.X[a]=(L,fl,k)
        nx=a+4
        if fl is None:
            f.lead.add(nx)
            if L[0]!='RFI':f.ent.add(nx)
        if k:
            f.lead.add(nx)
            t='\n'.join(L); lk='lr = ' in t
            if lk: f.ent.add(nx)
            if k[0] in('b','bc') and s<=k[1]<e:
                f.lead.add(k[1])
                if k[1]<=a:f.ent.add(k[1])
    f.lead={x for x in f.lead if s<=x<e}; f.ent={x for x in f.ent if s<=x<e and x!=s}
    return f
for i,s in enumerate(S):
    e=S[i+1] if i+1<len(S) else hi
    FN[s]=build(s,e)
print('functions',len(FN),'with jump tables',sum(1 for f in FN.values() if f.jt))
# ---------------- liveness (whole program)
NV={'r%d'%i for i in range(13,32)}|{'r1','r2'}|{'f%d'%i for i in range(14,32)}|{'p%d'%i for i in range(14,32)}|{'c%d'%i for i in range(8,20)}
EVERY={'%s%d'%(k,i) for k in 'rfpc' for i in range(32)}|{'lr','ctr','xer'}
for f in FN.values():
    f.B=[] # blocks: (start,[addrs])
    cur=None
    for a in f.ad:
        if a in f.lead or cur is None: cur=[a,[]];f.B.append(cur)
        cur[1].append(a)
    f.ud={};
    for a in f.ad:
        L,fl,k=f.X[a]; f.ud[a]=ud('\n'.join(L),fl) if fl is not None else (set(),set(),set())
    f.livein={};
    for b in f.B:f.livein[b[0]]=set()
    f.after={}
RET=set()
RTB={'r3','r4','f1','p1'}
RF_={}
def RT(f): return RF_.get(f.s,RTB)
# volatile registers some caller reads after a call
VOL=EVERY-NV
ARGS=NV|{'r%d'%i for i in range(3,13)}|{'f%d'%i for i in range(1,9)}|{'p%d'%i for i in range(1,9)}|{'c6','ctr'}
RF=set(NV)
# registers each function may write, with everything it calls
MD={}
for s_,f in FN.items():
    m=set()
    for a in f.ad:
        m|=f.ud[a][2]
        if f.X[a][1] is None: 
            w=f.X[a][0][0]
            if w.startswith('FB'):m|={'r%d'%(int(w.split(':')[1].rstrip('u'),16)>>21&31)}
            else:m|=EVERY
        k=f.X[a][2]
        if k and k[0] in('bctrl','blrl','bctr'):m|=VOL
    MD[s_]=m
CG={s_:{k[1] for a in f.ad for k in[f.X[a][2]] if k and k[1] in FN and not(f.s<k[1]<f.e)}|({f.e} if f.e in FN else set()) for s_,f in FN.items()}
c3=True
while c3:
    c3=False
    for s_ in FN:
        n=MD[s_].union(*[MD[t] for t in CG[s_]])
        if len(n)!=len(MD[s_]):MD[s_]=n;c3=True
def gpfb(w):
    raw=int(w.split(':')[1].rstrip('u'),16);return {'r%d'%(raw>>x&31) for x in(21,16,11)}
PARM=NV|{'r%d'%i for i in range(3,11)}|{'f%d'%i for i in range(1,9)}|{'p%d'%i for i in range(1,9)}|{'c6'}
LL=None;HARD=False
def TL(T):
    if LL is None: return NONE
    if T not in FN: return ARGS
    if HARD and 'r10' in LL[T] and 'f8' in LL[T]: return LL[T]&NV
    return (FN[T].livein[T]&PARM)|LL[T]
NONE=set()
FIX=False
def succ_live(f,a):
    """live set just after the straight-line part of instruction a (control part)"""
    L,fl,k=f.X[a]; nx=a+4; fall=f.livein.get(nx) if nx<f.e else (FN[nx].livein[nx] if nx in FN else NONE)
    if fall is None: fall=NONE
    if fl is None: return (fall|gpfb(L[0])) if L[0].startswith('FB') else RF if L[0]!='SC' else fall|RF
    if not k: return None
    op,T=k; t='\n'.join(L); lk='lr = ' in t; cond='bool cr_ok = true' not in t or 'bool ctr_ok = true' not in t
    if op in('b','bl','bla','bc'):
        cond=cond if op=='bc' else False
        if lk:
            md=MD[T] if T in FN else VOL
            tl=TL(T)
            f.after[nx]=fall&md-NV; r=tl|((fall-{'lr'})-(md-NV))
        elif f.s<=T<f.e: r=f.livein.get(T,NONE)
        else: r=TL(T)
    elif op in('blr','bclr'): r=NV|RT(f)
    elif op in('bctr','bcctr'):
        r=ARGS
        if f.jt:
            r=set().union(*[f.livein.get(x,NONE) for x in f.jt])
    else: f.after[nx]=fall-NV; r=ARGS|{'lr'}
    if cond: r=r|fall
    return r
order=[f for s,f in sorted(FN.items(),reverse=True)]
def solve():
    global RET
    it=0
    while 1:
        ch=False;it+=1
        for f in order:
            while 1:
                c2=False
                for b,ads in reversed(f.B):
                    last=ads[-1]; lv=succ_live(f,last)
                    if lv is None:
                        nx=last+4; lv=f.livein[nx] if nx in f.livein else (FN[nx].livein[nx] if nx in FN else NONE)
                    lv=set(lv)
                    for a in reversed(ads):
                        if f.X[a][1] is None: lv=set(succ_live(f,a)); continue
                        if a!=last and f.X[a][2]: raise Exception(hex(a))
                        u,d,md=f.ud[a]; lv=(lv-d)|u
                    if lv!=f.livein[b]: f.livein[b]=lv;c2=True
                if not c2:break
                ch=True
        if not FIX:
            for f in FN.values():
                for a in f.ad:
                    k=f.X[a][2]
                    if not k: continue
                    if a+4 in f.after and k[1] in FN: add=f.after[a+4]-NV; T=k[1]
                    elif k[1] in FN and not f.s<=k[1]<f.e: add=RT(f);T=k[1]
                    else: continue
                    o=RF_.get(T,RTB)
                    if not add<=o: RF_[T]=o|add;ch=True
                if f.e in FN and f.X.get(f.e-4,(0,0,('b',)))[2] is None:
                    o=RF_.get(f.e,RTB);add=RT(f)
                    if not add<=o: RF_[f.e]=o|add;ch=True
        if not ch:break
    print('liveness passes',it,'read after calls:',sum(1 for x in RF_.values() if len(x)>4))
FULLARGS=ARGS;ARGS=set(NV);FIX=True;solve()
LL={s_:set(f.livein[s_]) for s_,f in FN.items()}
FIX=False;RET=set();HARD=True
for f in FN.values():
    for b in f.livein:f.livein[b]=set()
solve()

HARD=False;ARGS=FULLARGS
for f in FN.values():
    for b in f.livein:f.livein[b]=set()
_s=succ_live
FIX=True
solve()
# ---------------- emit
FULL='-full' in sys.argv
def key(x): 
    m=re.match(r'([a-z]+)(\d*)',x); return (m[1],int(m[2] or 0))
def spill(regs):
    o=[];cr=[]
    for x in sorted(regs,key=key):
        k,n=key(x)
        if x in('lr','ctr','xer'): o.append('ctx->%s = %s;'%(x,x))
        elif k=='r':o.append('ctx->gpr[%d] = r%d;'%(n,n))
        elif k=='f':o.append('ctx->fpr[%d] = f%d;'%(n,n))
        elif k=='p':o.append('ctx->ps1[%d] = p%d;'%(n,n))
        elif k=='c':cr.append(n)
    if cr:
        m=0
        for n in cr:m|=1<<(31-n)
        o.append('ctx->cr = (ctx->cr & 0x%08Xu)%s;'%(~m&0xffffffff,''.join(' | (u32)c%d << %d'%(n,31-n) for n in cr)))
    return ' '.join(o)
def reload(regs):
    o=[]
    for x in sorted(regs,key=key):
        k,n=key(x)
        if x in('lr','ctr','xer'): o.append('%s = ctx->%s;'%(x,x))
        elif k=='r':o.append('r%d = ctx->gpr[%d];'%(n,n))
        elif k=='f':o.append('f%d = ctx->fpr[%d];'%(n,n))
        elif k=='p':o.append('p%d = ctx->ps1[%d];'%(n,n))
        else:o.append('c%d = ctx->cr >> %d & 1;'%(n,31-n))
    return ' '.join(o)
NATIVE={int(x,16) for x in re.findall(r'(?:fn_|CACHE\()(80[0-9A-F]{6})',open(NATC).read())}
def emit(f):
    if f.s in NATIVE: return ''
    used=set()
    for a in f.ad:
        L,fl,k=f.X[a]; u,d,md=f.ud[a]; used|=u|md
    s=f.s;out=[]
    # maybe-dirty analysis
    din={b[0]:None for b in f.B}; din[s]=set()
    for x in f.ent: 
        if din.get(x) is None: din[x]=set()
    ch=True
    def flow(b,ads,cur,rec=None):
        for a in ads:
            if rec is not None: rec[a]=set(cur)
            L,fl,k=f.X[a]
            if fl is None: cur=set(); continue
            cur=cur|f.ud[a][2]
            if rec is not None: rec[(a,1)]=set(cur)
            if k and 'lr = ' in '\n'.join(L):
                cond=k[0] in('bc','bclr','bcctr'); 
                if not cond: cur=set()
        return cur
    def succs(b,ads):
        a=ads[-1];L,fl,k=f.X[a];r=[a+4]
        if k:
            if k[0] in('b','bc') and f.s<=k[1]<f.e:r.append(k[1])
            if k[0]=='b' and 'lr = ' not in '\n'.join(L): r=r[1:]
            if k[0] in('bctr','bcctr'):r+=f.jt
        return [x for x in r if x in din]
    while ch:
        ch=False
        for b,ads in f.B:
            if din[b] is None: continue
            o=flow(b,ads,din[b])
            for x in succs(b,ads):
                if din[x] is None: din[x]=set(o);ch=True
                elif not o<=din[x]: din[x]|=o;ch=True
    w=out.append
    w('void fn_%08X(CPUState* restrict ctx, u32 en) {'%s)
    dc=[x for x in sorted(used,key=key)]
    if dc:
        g={}
        for x in dc:g.setdefault('u32' if x[0] in 'rlx' or x=='ctr' else 'f64' if x[0] in 'fp' else 'u32',[]).append(x+' = 0')
        for ty,v in g.items(): w('    %s %s;'%(ty,', '.join(v)))
    w('    u8* const ram = ctx->ram; s64 dc = ctx->downcount;')
    ents=sorted(f.ent|set(f.jt)-{s})
    if ents:
        w('    if (__builtin_expect(en != 0x%08Xu, 0)) { switch (en) {'%s)
        for x in ents:w('    case 0x%08Xu: goto E_%08X;'%(x,x))
        w('    default: slow_entry(ctx, en); return; } }')
    else: w('    if (__builtin_expect(en != 0x%08Xu, 0)) { slow_entry(ctx, en); return; }'%s)
    lab=set()
    for a in f.ad:
        k=f.X[a][2]
        if k and k[0] in('b','bc') and f.s<=k[1]<f.e:lab.add(k[1])
        if k and k[0] in('bctr','bcctr'):lab|=set(f.jt)
    lab|=set(ents)
    # where is the floating point unit already known to be on?
    fin={b[0]:True for b in f.B}; fin[s]=False
    for x in ents: fin[x]=False
    def fpf(ads,v):
        for a in ads:
            L,fl,k=f.X[a]; t='\n'.join(L)
            if fl is None or 'ctx->msr = ' in t or (k and 'lr = ' in t): v=False
            elif 'fp' in fl: v=True
        return v
    ch=True
    while ch:
        ch=False
        for b,ads in f.B:
            v=fpf(ads,fin[b]); q=ads[-1]; k=f.X[q][2]
            for x in succs(b,ads):
                if x in fin and fin[x] and not v and not(k and x==q+4 and 0): fin[x]=False;ch=True
    w('    '+reload(f.livein[s]&used))
    if s in lab: w('L_%08X:;'%s)
    for bi,(b,ads) in enumerate(f.B):
        if din[b] is None: continue # never reached
        if b in lab and b!=s: w('L_%08X:;'%b)
        rec={};flow(b,ads,din[b],rec);fpd=fin[b]
        # live sets inside the block
        last=ads[-1]
        def lvafter(a):
            lv=succ_live(f,ads[-1])
            if lv is None:
                nx=ads[-1]+4; lv=f.livein[nx] if nx in f.livein else (FN[nx].livein[nx] if nx in FN else NONE)
            lv=set(lv)
            for q in reversed(ads):
                if q==a:return lv
                if f.X[q][1] is None: lv=set(succ_live(f,q));continue
                u,d,md=f.ud[q];lv=(lv-d)|u
        for a in ads:
            L,fl,k=f.X[a]; dis,_,cyc=I[a]
            if cyc: w('    dc -= %d;'%cyc)
            w('    // %08X: %s'%(a,dis))
            dr=rec[a]
            if fl is None:
                sp=spill(dr)+' ctx->downcount = dc;'
                c=L[0]
                if c.startswith('FB:'):
                    _,raw,cia=c.split(':');w('    %s ppc_fallback_instruction(ctx, %s, %s); return;'%(sp,raw,cia))
                elif c=='RFI':w('    %s ppc_rfi(ctx, 0x%08Xu); return;'%(sp,a))
                elif c=='SC':w('    %s ppc_system_call_exception(ctx, 0x%08Xu); return;'%(sp,a))
                else:
                    w('    %s ctx->pc = 0x%08Xu; slow_entry(ctx, 0x%08Xu); return;'%(sp,a,a))
                fpd=False;continue
            t='\n'.join(L)
            if 'fp' in fl and not fpd:
                fpd=True
                w('    if (__builtin_expect(!(ctx->msr & 0x2000u), 0)) { %s ctx->downcount = dc; ppc_fp_available(ctx, 0x%08Xu); return; }'%(spill(dr&((lvafter(a)-f.ud[a][1])|f.ud[a][0])),a))
            if 'ctx->msr = ' in t or (k and 'lr = ' in t): fpd=False
            if not k:
                if t.strip():w(t)
                continue
            # control flow
            op,T=k; lk='lr = ' in t; d1=rec[(a,1)]
            pre=[x for x in L if re.match(r'\s*(ctr--;|bool c)',x)]
            w('    {'); 
            for x in pre: w(x)
            cond=op in('bc','bclr','bcctr') and not('bool ctr_ok = true' in t and 'bool cr_ok = true' in t)
            w('        if (ctr_ok && cr_ok) {' if cond else '        {')
            nxl=f.livein.get(a+4,NONE) if a+4<f.e else (FN[a+4].livein[a+4] if a+4 in FN else NONE)
            FS=lambda lv: spill(d1 if FULL else d1&lv)+' ctx->downcount = dc;'
            after='        if (ctx->pc != 0x%08Xu || ctx->downcount <= -256) return;'%(a+4)
            rl='        '+reload(nxl&used)+' dc = ctx->downcount;'
            if op in('b','bl','bla','bc'):
                if lk:
                    w('        lr = 0x%08Xu;'%(a+4))
                    if T in FN and T!=a+4:
                        lv=TL(T)|(nxl-(MD[T]-NV))
                        w('        %s if (STK) { ctx->pc = 0x%08Xu; return; }'%(FS(lv|{'lr'}),T)); w('        fn_%08X(ctx, 0x%08Xu);'%(T,T)); w(after); 
                        w(rl) if a+4<f.e else w('        fn_%08X(ctx, 0x%08Xu); return;'%(a+4,a+4))
                    else: w('        %s ctx->pc = 0x%08Xu; return;'%(FS(EVERY),T))
                elif f.s<=T<f.e:
                    if T<=a: w('        if (dc <= -256) { %s ctx->pc = 0x%08Xu; return; }'%(FS(f.livein[T]),T))
                    w('        goto L_%08X;'%T)
                elif T in FN: w('        %s if (dc <= -256 || STK) { ctx->pc = 0x%08Xu; return; } fn_%08X(ctx, 0x%08Xu); return;'%(FS(TL(T)),T,T,T))
                else: w('        %s ctx->pc = 0x%08Xu; return;'%(FS(EVERY),T))
            else:
                w('        u32 tg = %s & ~3u;'%('ctr' if 'ct' in op else 'lr'))
                if lk:
                    w('        lr = 0x%08Xu;'%(a+4)); w('        %s if (STK) { ctx->pc = tg; return; }'%FS(ARGS|{'lr'})); w('        call_ind(ctx, tg);');w(after)
                    w(rl) if a+4<f.e else w('        fn_%08X(ctx, 0x%08Xu); return;'%(a+4,a+4))
                elif op in('blr','bclr'): w('        %s ctx->pc = tg; return;'%FS(NV|RT(f)))
                else:
                    if f.jt:
                        w('        switch (tg) {')
                        for x in f.jt:w('        case 0x%08Xu: goto L_%08X;'%(x,x))
                        w('        default: break; }')
                    w('        %s ctx->pc = tg; return;'%FS(EVERY if f.jt else ARGS|{'lr'}))
            w('        }'); w('    }')
        # fall out of the function
        nx=last+4
        kk=f.X[last][2]
        if nx not in f.X and not(kk and kk[0] in('b','blr','bctr') and 'lr = ' not in '\n'.join(f.X[last][0])) and f.X[last][1] is not None:
            w('    ctx->downcount = dc; %s'%spill(rec.get((last,1),EVERY&used)))
            if nx in FN: w('    if (dc <= -256 || STK) { ctx->pc = 0x%08Xu; return; } fn_%08X(ctx, 0x%08Xu); return;'%(nx,nx,nx))
            else: w('    ctx->pc = 0x%08Xu; return;'%nx)
    w('    return;')
    for x in ents:
        if din.get(x) is None: w('E_%08X: slow_entry(ctx, en); return;'%x)
        else: w('E_%08X: %s goto L_%08X;'%(x,reload(f.livein[x]&used),x))
    w('}')
    return '\n'.join(out)
os.makedirs(OUT,exist_ok=True)
G={}
for s in S: G.setdefault(0 if s<0x80005ac0 else 1+((s-0x80005ac0)>>14),[]).append(s)
for g,l in G.items():
    with open('%s/g%03d.c'%(OUT,g),'w') as o:
        o.write('#include "fast2.h"\n'); 
        for s in l:
            T=set(k[1] for a in FN[s].ad for k in [K.get(a)] if k and k[1] in FN)|{FN[s].e}
        o.write('\n'.join(emit(FN[s]) for s in l)); o.write('\n')
with open(OUT+'/fns.h','w') as o:
    for s in S:o.write('void fn_%08X(CPUState* restrict, u32);\n'%s)
with open(OUT+'/ftab.c','w') as o:
    o.write('#include "fast2.h"\nconst unsigned fn_count = %d;\nconst u32 fn_addr[] = {%s,0x%08Xu};\nFn2 const fn_ptr[] = {%s};\n'%(len(S),','.join('0x%08Xu'%s for s in S),hi,','.join('fn_%08X'%s for s in S)))
