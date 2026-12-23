# MonoBehaviour field parsing using decomp/fields.txt (Unity 2.x serialization rules)
import re, struct, os
FT=os.path.join(os.path.dirname(__file__),'..','decomp','fields.txt')
classes={}
cur=None
for l in open(FT):
    l=l.rstrip('\n')
    if l.startswith('class '):
        m=re.match(r'class (\S+) : (\S*) ?(\[Serializable\])?',l)
        cur={'name':m.group(1),'base':m.group(2),'ser':bool(m.group(3)),'fields':[]}; classes[cur['name']]=cur
    elif l.strip():
        parts=l.split(); name=parts[-1]; typ=parts[-2]; mods=parts[:-2]
        cur['fields'].append((mods,typ,name))
UNITY_OBJ={'GameObject','Transform','AudioClip','Texture2D','Texture','Material','Mesh','AnimationClip','AudioSource','Camera','Light','Component','Object','Renderer','MonoBehaviour','Animation','Font','Shader','Rigidbody','Collider','SkinnedMeshRenderer','MeshRenderer','GUIText','GUITexture','Behaviour','Cubemap','ParticleEmitter','CharacterController','BoxCollider'}
STRUCTS={'Vector3':'3f','Vector2':'2f','Vector4':'4f','Quaternion':'4f','Color':'4f','Rect':'4f','LayerMask':'I'}
def is_enum(t): c=classes.get(t); return c and c['base']=='System.Enum'
def is_uobj(t):
    if t.startswith('UnityEngine.'): return t[12:] in UNITY_OBJ
    c=classes.get(t)
    while c:
        b=c['base']
        if b in ('UnityEngine.MonoBehaviour','UnityEngine.ScriptableObject','UnityEngine.Component'): return True
        c=classes.get(b)
    return False
def serfields(cn):
    c=classes.get(cn); out=[]
    if not c: return out
    if c['base'] in classes: out+=serfields(c['base'])
    for mods,typ,name in c['fields']:
        if '[NonSerialized]' in mods or 'readonly' in mods: continue
        if 'public' not in mods and '[SerializeField]' not in mods: continue
        if serializable(typ): out.append((typ,name))
    return out
def serializable(t):
    if t.endswith('[]'): t=t[:-2]
    if t in ('Int32','Single','Boolean','String','Byte','Int16','UInt32','Double','Char','Int64'): return True
    if t.startswith('UnityEngine.') and (t[12:] in STRUCTS or t[12:] in UNITY_OBJ or t[12:]=='AnimationCurve'): return True
    if is_enum(t) or is_uobj(t): return True
    c=classes.get(t)
    return bool(c and c['ser'] and c['base']!='System.Enum')
class R:
    def __init__(s,b,p=0): s.b=b; s.p=p
    def u(s,f): v=struct.unpack_from('<'+f,s.b,s.p); s.p+=struct.calcsize(f); return v if len(v)>1 else v[0]
    def al(s): s.p=(s.p+3)&~3
def readval(r,t,top=True):
    if t.endswith('[]'):
        n=r.u('i'); assert 0<=n<100000,(t,n,r.p); v=[readval(r,t[:-2],False) for i in range(n)]; r.al(); return v
    if t=='Int32' or is_enum(t): return r.u('i')
    if t=='UInt32': return r.u('I')
    if t=='Single': return r.u('f')
    if t=='Boolean': v=r.u('?'); r.al(); return v
    if t=='Byte': v=r.u('B'); r.al(); return v
    if t=='String': n=r.u('i'); assert 0<=n<100000; v=r.b[r.p:r.p+n].decode('latin1'); r.p+=n; r.al(); return v
    if t.startswith('UnityEngine.') and t[12:] in STRUCTS: return r.u(STRUCTS[t[12:]])
    if is_uobj(t): return ('ptr',)+r.u('ii')
    c=classes.get(t)
    if c and c['ser']: return {n:readval(r,ft,False) for ft,n in serfields(t)}
    raise Exception('type '+t)
def parse_mb(b,script):
    r=R(b); go=r.u('ii'); en=r.u('?'); r.al(); sc=r.u('ii'); n=r.u('i'); name=b[r.p:r.p+n].decode('latin1'); r.p+=n; r.al()
    f={}
    for t,nm in serfields(script): f[nm]=readval(r,t)
    return {'go':go,'enabled':en,'script':sc,'name':name,'fields':f,'left':len(b)-r.p}
