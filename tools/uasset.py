# Unity 1.x (serialized format v6, no type trees) reader - object table
import struct, sys, collections
CLS={1:'GameObject',4:'Transform',20:'Camera',21:'Material',23:'MeshRenderer',28:'Texture2D',33:'MeshFilter',43:'Mesh',48:'Shader',54:'Rigidbody',64:'MeshCollider',65:'BoxCollider',74:'AnimationClip',83:'AudioClip',95:'Animator',104:'RenderSettings',108:'Light',111:'Animation',114:'MonoBehaviour',115:'MonoScript',135:'SphereCollider',136:'CapsuleCollider',137:'SkinnedMeshRenderer',150:'PreloadData',157:'LightmapSettings',82:'AudioSource',81:'AudioListener',92:'GUILayer',124:'Behaviour',143:'CharacterController',196:'NavMeshSettings'}
class SF:
    def __init__(s,fn):
        d=open(fn,'rb').read(); s.d=d; s.fn=fn
        ms,fs,ver,off=struct.unpack('>IIII',d[:16])
        m=d[fs-ms:fs]; p=0
        s.endian=m[0]; p=1
        nt,=struct.unpack_from('<I',m,p); p+=4
        s.types=nt
        def cs():
            nonlocal p
            e=m.index(b'\0',p); p=e+1
        def node():
            nonlocal p
            cs(); cs(); nc=struct.unpack_from('<i',m,p+20)[0]; p+=24
            for i in range(nc): node()
        for i in range(nt): p+=4; node()
        n,=struct.unpack_from('<I',m,p); p+=4
        s.objs=collections.OrderedDict()
        for i in range(n):
            pid,o,sz,t,c=struct.unpack_from('<IIIiI',m,p); p+=20
            s.objs[pid]=(o,sz,t,c)
        # externals
        ne,=struct.unpack_from('<I',m,p); p+=4
        s.ext=[]
        for i in range(ne):
            e=m.index(b'\0',p); a=m[p:e].decode(); p=e+1
            guid=m[p:p+16]; p+=16; ty,=struct.unpack_from('<i',m,p); p+=4
            e=m.index(b'\0',p); s.ext.append((m[p:e].decode(),ty,a)); p=e+1
        s.rest=m[p:]
    def data(s,pid):
        o,sz,t,c=s.objs[pid]; return s.d[o:o+sz]
if __name__=='__main__':
    for fn in sys.argv[1:]:
        f=SF(fn); cnt=collections.Counter(CLS.get(v[3],v[3]) for v in f.objs.values())
        print(fn,len(f.objs),dict(cnt)); print('  ext',f.ext[:8],len(f.ext),'rest',len(f.rest))

# ---- type tree reader (trees taken from 'unity default resources') ----
class Node:
    def __init__(s,t,n,sz,arr,fl): s.t,s.n,s.sz,s.arr,s.fl,s.ch=t,n,sz,arr,fl,[]
def load_trees(fn):
    d=open(fn,'rb').read(); ms,fs,ver,off=struct.unpack('>IIII',d[:16]); m=d[fs-ms:fs]; P=[1]
    def cs():
        e=m.index(b'\0',P[0]); s=m[P[0]:e].decode(); P[0]=e+1; return s
    def node():
        t=cs(); n=cs(); sz,idx,arr,v,fl,nc=struct.unpack_from('<iiiiii',m,P[0]); P[0]+=24
        x=Node(t,n,sz,arr,fl)
        for i in range(nc): x.ch.append(node())
        return x
    nt,=struct.unpack_from('<I',m,1); P[0]=5; T={}
    for i in range(nt):
        c,=struct.unpack_from('<i',m,P[0]); P[0]+=4; T[c]=node()
    return T
PRIM={'SInt32':'i','int':'i','UInt32':'I','float':'f','bool':'?','UInt8':'B','char':'c','SInt16':'h','UInt16':'H','SInt8':'b','double':'d','unsigned int':'I'}
class Reader:
    def __init__(s,b): s.b=b; s.p=0
    def u(s,f):
        v=struct.unpack_from('<'+f,s.b,s.p); s.p+=struct.calcsize(f); return v[0]
    def align(s): s.p=(s.p+3)&~3
    def read(s,nd):
        if nd.t in PRIM and not nd.ch:
            v=s.u(PRIM[nd.t])
        elif nd.t=='string':
            n=s.u('i'); v=s.b[s.p:s.p+n].decode('latin1'); s.p+=n
            if nd.ch[0].fl&0x4000: s.align()
        elif nd.t=='TypelessData':
            n=s.u('i'); v=s.b[s.p:s.p+n]; s.p+=n
        elif len(nd.ch)==1 and nd.ch[0].arr:
            v=s.readarr(nd.ch[0])
        elif nd.arr:
            v=s.readarr(nd)
        else:
            v={c.n:s.read(c) for c in nd.ch}
        if nd.fl&0x4000: s.align()
        return v
    def readarr(s,a):
        n=s.u('i'); el=a.ch[1]
        if el.t in ('UInt8','char') and not el.ch: v=s.b[s.p:s.p+n]; s.p+=n
        elif el.t in PRIM and not el.ch:
            f=PRIM[el.t]; v=list(struct.unpack_from('<%d%s'%(n,f),s.b,s.p)); s.p+=n*struct.calcsize(f)
        else: v=[s.read(el) for i in range(n)]
        if a.fl&0x4000: s.align()
        return v
