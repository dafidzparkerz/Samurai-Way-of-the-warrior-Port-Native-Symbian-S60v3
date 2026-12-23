# export all Texture2D to PNG: work/tex/<file>_<pid>_<name>.png
import sys,os,glob,subprocess,struct,tempfile
sys.path.insert(0,os.path.dirname(__file__)); import uasset
from PIL import Image
D=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','orig/Payload/Samurai.app/Data'); T=uasset.load_trees(D+'/unity default resources')
os.makedirs(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','work/tex'),exist_ok=True)
def decode(v):
    w,h,fmt,img=v['m_Width'],v['m_Height'],v['m_TextureFormat'],v['image data']
    if fmt in (30,31,32,33):
        bpp=2 if fmt in (30,31) else 4
        tmp=tempfile.mktemp(); open(tmp,'wb').write(img)
        subprocess.check_call([os.path.join(os.path.dirname(os.path.abspath(__file__)),'c','pvrtc'),str(bpp),str(w),str(h),tmp,tmp+'.o'])
        im=Image.frombytes('RGBA',(w,h),open(tmp+'.o','rb').read()); os.remove(tmp); os.remove(tmp+'.o')
    elif fmt==2:  # ARGB4444 little endian ushort
        px=struct.unpack('<%dH'%(w*h),img[:w*h*2]); out=bytearray()
        for p in px: out+=bytes([((p>>8)&15)*17,((p>>4)&15)*17,(p&15)*17,((p>>12)&15)*17])
        im=Image.frombytes('RGBA',(w,h),bytes(out))
    elif fmt==3: im=Image.frombytes('RGB',(w,h),img[:w*h*3])
    elif fmt==4: im=Image.frombytes('RGBA',(w,h),img[:w*h*4])
    elif fmt==5: im=Image.frombytes('RGBA',(w,h),img[:w*h*4],'raw','ARGB')
    elif fmt==7: im=Image.frombytes('RGB',(w,h),img[:w*h*2],'raw','BGR;16')
    elif fmt==1: im=Image.frombytes('L',(w,h),img[:w*h])
    else: raise Exception('fmt %d'%fmt)
    return im.transpose(Image.FLIP_TOP_BOTTOM)
if __name__=='__main__':
    files=sys.argv[1:] or ['mainData']+sorted(glob.glob(D+'/sharedassets*'))
    for fn in files:
        p=fn if '/' in fn else D+'/'+fn; f=uasset.SF(p)
        for pid,(o,sz,t,c) in f.objs.items():
            if c!=28: continue
            v=uasset.Reader(f.data(pid)).read(T[28])
            try: im=decode(v)
            except Exception as e: print('skip',fn,pid,v['m_Name'],e); continue
            im.save(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','work/tex','%s_%d_%s.png'%(os.path.basename(p).replace('.assets',''),pid,v['m_Name'])))
            print(os.path.basename(p),pid,v['m_Name'],v['m_Width'],v['m_Height'],v['m_TextureFormat'])
