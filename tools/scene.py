# Full object decoder for Unity 1.x serialized files used by Samurai
import sys,os,struct,glob,json
sys.path.insert(0,os.path.dirname(__file__)); import uasset,mono
from mono import R
D=os.path.join(os.path.dirname(__file__),'..','orig/Payload/Samurai.app/Data')
T=uasset.load_trees(D+'/unity default resources')
def s(r): n=r.u('i'); v=r.b[r.p:r.p+n].decode('latin1'); r.p+=n; r.al(); return v
def ptr(r): return tuple(r.u('ii'))
def ptrs(r): return [ptr(r) for i in range(r.u('i'))]
def b4(r): v=r.u('?'); r.al(); return v
_scripts=None
def scripts():
    global _scripts
    if _scripts is None:
        f=uasset.SF(D+'/sharedassets0.assets'); _scripts={}
        for pid,(o,sz,t,c) in f.objs.items():
            if c==115:
                r=R(f.data(pid)); _scripts[pid]=s(r)
    return _scripts
def curve(r,nf):
    n=r.u('i'); keys=[r.u('%df'%(1+3*nf)) for i in range(n)]; r.u('ii'); return keys
def dec(f,pid):
    o,sz,t,c=f.objs[pid]; b=f.data(pid); r=R(b); v={'cls':c}
    if c in (28,43,21,48): v.update(uasset.Reader(b).read(T[c])); r.p=len(b)
    elif c==1:
        v['comps']=[(r.u('i'),ptr(r)) for i in range(r.u('i'))]; v['layer']=r.u('I'); v['name']=s(r); v['tag']=r.u('H'); v['active']=r.u('?'); r.p=len(b)
    elif c==4:
        v['go']=ptr(r); v['rot']=r.u('4f'); v['pos']=r.u('3f'); v['scale']=r.u('3f'); v['children']=ptrs(r); v['father']=ptr(r)
    elif c in (23,137):
        v['go']=ptr(r); v['flags']=r.u('4B'); v['mats']=ptrs(r); v['lm']=r.u('4f')
        if c==137: v['quality']=r.u('i'); v['upd']=b4(r); v['anim']=ptr(r); v['mesh']=ptr(r); v['bones']=ptrs(r); v['tail']=r.u('i')
    elif c==33: v['go']=ptr(r); v['mesh']=ptr(r)
    elif c==111: v['go']=ptr(r); v['enabled']=b4(r); v['clip']=ptr(r); v['clips']=ptrs(r); v['wrap']=r.u('i'); v['play']=r.u('?'); v['phys']=r.u('?')
    elif c==74:
        v['name']=s(r)
        for kind,nf in (('rot',4),('pos',3),('scl',3)):
            v[kind]=[]
            for i in range(r.u('i')): k=curve(r,nf); v[kind].append((s(r),k))
        v['float']=r.u('i'); v['rate']=r.u('f'); v['wrap']=r.u('i')
    elif c==83: v['name']=s(r); v['format'],v['length'],v['freq'],v['size']=r.u('ifii'); v['rest']=b[r.p:r.p+8].hex(); v['data']=b[r.p+8:]; r.p=len(b)
    elif c==65: v['go']=ptr(r); v['mat']=ptr(r); v['trigger']=b4(r); v['size']=r.u('3f'); v['center']=r.u('3f')
    elif c==143: v['go']=ptr(r); v['height'],v['radius'],v['slope'],v['step'],v['skin'],v['minmove']=r.u('6f'); v['center']=r.u('3f')
    elif c==20: v['go']=ptr(r); v['enabled']=b4(r); v['clear']=r.u('i'); v['bg']=r.u('4f'); v['rect']=r.u('4f'); v['near'],v['far'],v['fov']=r.u('3f'); v['ortho']=b4(r); v['osize'],v['depth']=r.u('2f'); v['mask']=r.u('I'); v['rest']=b[r.p:].hex(); r.p=len(b)
    elif c==114:
        sc=struct.unpack_from('<ii',b,12); fid=sc[0]
        sn=scripts().get(sc[1],'?') if (fid==0 and 'sharedassets0' in f.fn) or (fid and 'sharedassets0' in f.ext[fid-1][0]) else '?'
        m=mono.parse_mb(b,sn); v.update(m); v['scriptname']=sn; r.p=len(b)-m['left']
    elif c==82: v['go']=(struct.unpack_from('<ii',b,0)); v['raw']=b[8:].hex(); r.p=len(b)
    else: v['raw']=b.hex() if len(b)<512 else '%d bytes'%len(b); r.p=len(b)
    v['left']=len(b)-r.p
    return v
_cache={}
def load(name):
    if name not in _cache:
        f=uasset.SF(D+'/'+name); _cache[name]=(f,{pid:dec(f,pid) for pid in f.objs})
    return _cache[name]
if __name__=='__main__':
    f,objs=load(sys.argv[1]); bad=[(p,o['cls']) for p,o in objs.items() if o['left']]
    print('objects',len(objs),'bad',bad[:10])
