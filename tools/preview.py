# quick software preview of a scene's static meshes (validation only)
import sys,os,math,struct
sys.path.insert(0,'tools'); import scene,uasset
import numpy as np
from PIL import Image
def qm(q):
    x,y,z,w=q; return np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)],[2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)],[2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)]])
def trs(t):
    m=np.eye(4); m[:3,:3]=qm(t['rot'])*np.array(t['scale']); m[:3,3]=t['pos']; return m
class Files:
    def __init__(s,main): s.cache={}; s.main=main
    def get(s,fn):
        if fn not in s.cache: s.cache[fn]=scene.load(fn)
        return s.cache[fn]
    def res(s,fn,p):
        f,objs=s.get(fn)
        if p[0]==0: return fn,objs.get(p[1])
        e=f.ext[p[0]-1][0]; e=os.path.basename(e)
        if 'default resources' in e: return None,None
        return e,s.get(e)[1].get(p[1])
def strip2tris(idx):
    t=[]
    for i in range(len(idx)-2):
        a,b,c=idx[i],idx[i+1],idx[i+2]
        if a==b or b==c or a==c: continue
        t.append((a,b,c) if i%2==0 else (b,a,c))
    return t
def world(objs,tpid):
    m=np.eye(4); t=objs[tpid]
    while True:
        m=trs(t)@m
        if t['father'][1]==0: break
        t=objs[t['father'][1]]
    return m
def main(lvl,out,W=480,H=320):
    F=Files(lvl); f,objs=F.get(lvl); texcache={}
    cam=[o for o in objs.values() if o['cls']==20][0]
    go=objs[cam['go'][1]]; ct=[p for c,p in go['comps'] if c==4][0][1]
    cm=world(objs,ct)
    cb=[o for o in objs.values() if o['cls']==114 and o['scriptname']=='CameraBehaviour']
    if cb:
        tg=objs[cb[0]['fields']['Target'][2]]; tt=[p for c,p in tg['comps'] if c==4][0][1]; tp=world(objs,tt)[:3,3]
        ta=[objs[p[1]] for c,p in tg['comps'] if c==114 and objs[p[1]]['scriptname']=='CameraTargetAttributes']
        h=ta[0]['fields']['HeightOffset'][0] if ta else 5; print(ta[0]['fields'] if ta else '')
        eye=tp+np.array([0,h,-cb[0]['fields']['Distance']]); at=tp+np.array([0,0,2])
        fz=at-eye; fz/=np.linalg.norm(fz); fx_=np.cross([0,1,0],fz); fx_/=np.linalg.norm(fx_); fy_=np.cross(fz,fx_)
        cm=np.eye(4); cm[:3,0]=fx_; cm[:3,1]=fy_; cm[:3,2]=fz; cm[:3,3]=eye
        print('player',tp,'eye',eye,'h',h)
    view=np.linalg.inv(cm)
    fov=cam['fov']; near=cam['near']; far=cam['far']
    zb=np.full((H,W),1e9); img=np.zeros((H,W,3),np.uint8); img[:]=(60,60,90)
    fy=1/math.tan(math.radians(fov)/2); fx=fy*H/W
    ntri=0
    for pid,o in objs.items():
        if o['cls']!=33: continue
        g=objs[o['go'][1]]
        if not g['active']: continue
        tp=[p for c,p in g['comps'] if c==4][0][1]
        rnd=[p for c,p in g['comps'] if c==23]
        mfn,mesh=F.res(lvl,o['mesh'])
        if not mesh or not rnd: continue
        mr=objs[rnd[0][1]]; tex=None
        if mr['mats']:
            mfn2,mat=F.res(lvl,mr['mats'][0])
            if mat:
                tp2=mat['m_SavedProperties']['m_TexEnvs'][0]['second']['m_Texture']
                tfn,t=F.res(mfn2,(tp2['m_FileID'],tp2['m_PathID']))
                if t:
                    k=(tfn,t['m_Name'])
                    if k not in texcache:
                        import textures; texcache[k]=np.array(textures.decode(t).convert('RGB').transpose(Image.FLIP_TOP_BOTTOM))
                    tex=texcache[k]
        M=view@world(objs,tp)
        V=np.array([(q['x'],q['y'],q['z']) for q in mesh['m_Vertices']]); V=np.c_[V,np.ones(len(V))]@M.T
        UV=np.array([(q['x'],q['y']) for q in mesh['m_UV']]) if mesh['m_UV'] else np.zeros((len(V),2))
        ib=struct.unpack('<%dH'%(len(mesh['m_IndexBuffer'])//2),mesh['m_IndexBuffer'])
        for sm in mesh['m_SubMeshes']:
            idx=ib[sm['firstByte']//2:sm['firstByte']//2+sm['indexCount']]
            tris=strip2tris(idx) if sm['isTriStrip'] else [idx[i:i+3] for i in range(0,len(idx),3)]
            for a,b,c in tris:
                P=V[[a,b,c]]; z=P[:,2]
                if (z<near).any(): continue
                sx=(P[:,0]*fx/z*0.5+0.5)*W; sy=(0.5-P[:,1]*fy/z*0.5)*H
                x0,x1=int(max(0,sx.min())),int(min(W-1,sx.max())); y0,y1=int(max(0,sy.min())),int(min(H-1,sy.max()))
                if x0>x1 or y0>y1: continue
                d=(sx[1]-sx[0])*(sy[2]-sy[0])-(sx[2]-sx[0])*(sy[1]-sy[0])
                if abs(d)<1e-9: continue
                ys,xs=np.mgrid[y0:y1+1,x0:x1+1]+0.5
                w1=((xs-sx[0])*(sy[2]-sy[0])-(sx[2]-sx[0])*(ys-sy[0]))/d
                w2=((sx[1]-sx[0])*(ys-sy[0])-(xs-sx[0])*(sy[1]-sy[0]))/d
                w0=1-w1-w2; ins=(w0>=0)&(w1>=0)&(w2>=0)
                if not ins.any(): continue
                iz=w0/z[0]+w1/z[1]+w2/z[2]; zz=1/iz
                zz=np.where(ins,zz,1e9); sub=zb[y0:y1+1,x0:x1+1]; ok=zz<sub
                if not ok.any(): continue
                sub[ok]=zz[ok]
                if tex is not None:
                    u=(w0*UV[a,0]/z[0]+w1*UV[b,0]/z[1]+w2*UV[c,0]/z[2])*zz; v=(w0*UV[a,1]/z[0]+w1*UV[b,1]/z[1]+w2*UV[c,1]/z[2])*zz
                    th,tw=tex.shape[:2]; tx=(u*tw).astype(int)%tw; ty=(v*th).astype(int)%th
                    img[y0:y1+1,x0:x1+1][ok]=tex[ty[ok],tx[ok]]
                else: img[y0:y1+1,x0:x1+1][ok]=(200,200,200)
                ntri+=1
    Image.fromarray(img).save(out); print('tris',ntri)
if __name__=='__main__': main(sys.argv[1],sys.argv[2])
