"""Decode the data objects in media/scripts.obsp (string table + typed object fields) into a text dump.

Usage: python tools/obspdump.py out.txt     (reads the game's scripts.obsp read-only; ~1 s)

Format notes (reverse engineered, see docs/development.md, How the item panel explanations work): the file is a list of packages. Each package
is a string table (entries: 8-byte hash, u32 length, chars; hash 0 + length 0 = empty) followed by
hash8 u32 hash8 hash8, a u32 member count and members (hash8 name, kind 0x0A + type + typed value, or kind 0x02 +
u8 flag), then a u32 count of overrides (hash8 name, typed value). Field records inside objects are
u8 0, u32 name index, u8 type, value. Types: 02 int32, 03 float, 04 bool, 05 inline string (ff, u16 len),
07 object (u32 id, u8, u8, u32 class index, u32 field count, fields), 09 array (u32 n, u8 0, typed elements),
0A map (u32 n, u8 1, typed key/value pairs), 0B vector (u32 n, typed elements), 0F string (u8 0, u32 index),
FC reference to another package (u32, hash8), FE null. Script classes (bytecode) don't parse and are listed as
UNPARSED; their strings can still be read around the package offset.
"""
import os,struct,sys,re
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gamedir import game_dir  # noqa: E402  (DS2_GAME, else the Steam libraries)
P=os.path.join(game_dir(),"media","scripts.obsp")
d=open(P,'rb').read()
N=len(d)
def entry(p):
    if p+12>N: return None
    L=struct.unpack_from('<I',d,p+8)[0]
    if L==0: return p+12 if d[p:p+8]==b'\0'*8 else None
    if L>=600 or p+12+L>N: return None
    s=d[p+12:p+12+L]
    if not all(32<=c<127 for c in s): return None
    return p+12+L
class Bad(Exception): pass
def parse_pkg(tstart):
    T=[];H={};p=tstart
    while True:
        q=entry(p)
        if q is None: break
        s=d[p+12:q].decode(); T.append(s); H[d[p:p+8]]=s; p=q
    return T,H,p
RUN_LINES=[];RUN_ST=[];GH={}
out=open(sys.argv[1],'w',encoding='utf-8')
def run(T,H,start,limit):
    st={'p':start}
    lines=[]; RUN_LINES.append(lines); RUN_ST.append(st)
    def u32():
        v=struct.unpack_from('<I',d,st['p'])[0]; st['p']+=4; return v
    def u8():
        v=d[st['p']]; st['p']+=1; return v
    def nm(i):
        if i>=len(T): raise Bad('idx')
        return T[i]
    def value(t,ind):
        if t==2: v=struct.unpack_from('<i',d,st['p'])[0]; st['p']+=4; return v
        if t==3: v=struct.unpack_from('<f',d,st['p'])[0]; st['p']+=4; return round(v,4)
        if t==4:
            v=u8()
            if v>1: raise Bad('bool')
            return bool(v)
        if t==0x0f:
            f=u8()
            if f!=0: raise Bad('strflag')
            return repr(nm(u32()))
        if t==0x09:
            n=u32(); f=u8()
            if n>5000 or f!=0: raise Bad('arr')
            lines.append(ind+f'[{n}]')
            for k in range(n):
                et=u8(); r=value(et,ind+'  ')
                if et not in (7,9,10): lines.append(ind+'  - '+str(r))
            return None
        if t==0x07:
            oid=u32(); a=u8(); b=u8(); cls=u32(); n=u32()
            if a>1 or b>1 or n>2000: raise Bad('obj')
            lines.append(ind+f'<{nm(cls)}>')
            fields(n,ind+'  ')
            return None
        if t==0xfe: return 'null'
        if t==0x0b:
            n=u32()
            if n>64: raise Bad('vec')
            return '('+', '.join(str(value(u8(),ind)) for _ in range(n))+')'
        if t==0x0a:
            n=u32(); f=u8()
            if n>5000 or f!=1: raise Bad('map')
            lines.append(ind+f'{{map {n}}}')
            for k in range(n):
                kt=u8(); kv=value(kt,ind+'  ')
                vt=u8()
                if vt in (7,9,0x0a): lines.append(ind+f'  [{kv}]:'); value(vt,ind+'    ')
                else: lines.append(ind+f'  [{kv}] = {value(vt,ind)}')
            return None
        if t==5:
            f=u8(); L=struct.unpack_from('<H',d,st['p'])[0]; st['p']+=2
            v=d[st['p']:st['p']+L]; st['p']+=L
            if f!=0xff or not all(32<=c<127 or c in (9,10,13) for c in v): raise Bad('istr')
            return repr(v.decode())
        if t==0xfc:
            k=u32(); h=d[st['p']:st['p']+8]; st['p']+=8; return 'REF:'+GH.get(h,h.hex())
        raise Bad(f'type {t:#x}')
    def fields(n,ind):
        for k in range(n):
            z=u8(); ni=u32(); t=u8()
            if z!=0: raise Bad('z')
            name=nm(ni)
            if t in (7,9,10): lines.append(ind+name+':'); value(t,ind+'  ')
            else: lines.append(ind+f'{name} = {value(t,ind)}')
    nm_=u32()
    if nm_==0 or nm_>50: raise Bad('nmem')
    for k in range(nm_):
        h=d[st['p']:st['p']+8]; st['p']+=8
        kind=u8()
        if kind==2:
            lines.append(f'{H.get(h,"?"+h.hex())}: (flag {u8()})'); continue
        if kind!=0x0a: raise Bad('mem0a')
        t=u8()
        lines.append(f'{H.get(h,"?"+h.hex())}:')
        if u8()!=t: raise Bad('memt')
        r=value(t,'  ')
        if r is not None: lines[-1]+=' '+str(r)
    # hash override section
    n=u32()
    if n>3000: raise Bad('hn')
    if n: lines.append('  -- overrides:')
    for k in range(n):
        h=d[st['p']:st['p']+8]; st['p']+=8; t=u8()
        name=H.get(h,'?'+h.hex())
        if t in (7,9,10): lines.append('  '+name+':'); value(t,'    ')
        else: lines.append(f'  {name} = {value(t,"")}')
    return lines,st['p']
# find chains of string entries
pos=0x1c; npk=0; nok=0
rx=re.compile(rb'[\x20-\x7e]{3,}')
cand=set()
for m in rx.finditer(d):
    for s in range(m.start(), min(m.start()+20, m.end()-1)):
        p=s-12
        if p>=0 and 3<=struct.unpack_from('<I',d,p+8)[0]<=m.end()-s:
            cand.add(p)
starts=[]
cs=sorted(cand); done=set()
for p in cs:
    if p in done: continue
    # chain forward
    q=p; cnt=0
    while True:
        r=entry(q)
        if r is None: break
        done.add(q); q=r; cnt+=1
    if cnt>=4:
        b=p
        while True:
            if b>=12 and d[b-12:b-4]==bytes(8) and d[b-4:b]==bytes(4): b-=12; cnt+=1; continue
            for L in (1,2):
                c=b-12-L
                if c>=0 and struct.unpack_from('<I',d,c+8)[0]==L and all(32<=x<127 for x in d[c+12:b]): b=c; cnt+=1; break
            else: break
        starts.append((b,q,cnt))
for (ts,te,cnt) in starts:
    GH.update(parse_pkg(ts)[1])
for (ts,te,cnt) in starts:
    T,H,_=parse_pkg(ts)
    npk+=1
    ok=False; best=None
    for o in [te+28]:
        if True:
            try:
                lines,end=run(T,H,o,None)
            except (Bad,struct.error,IndexError) as e:
                L=RUN_LINES[-1]
                if best is None or len(L)>best[0]: best=(len(L),str(e),RUN_ST[-1]['p'],L[-3:])
                continue
            if len(lines)<2: continue
            out.write(f'===== pkg @{ts:#x} obj @{o:#x}..{end:#x} {T[0]}\n'); out.write('\n'.join(lines)+'\n'); ok=True; nok+=1; break
    if not ok:
        out.write(f'===== pkg @{ts:#x} UNPARSED {T[0] if T else ""} ({cnt} strings)\n')
        if best: out.write(f'   ERR {best[1]} at {best[2]:#x} after {best[0]} lines; {d[best[2]-8:best[2]+24].hex(" ")} last={best[3]}\n')
print('packages',npk,'parsed',nok)
