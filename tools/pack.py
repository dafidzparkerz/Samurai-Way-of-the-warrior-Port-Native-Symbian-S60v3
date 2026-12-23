# Packs the Unity 1.x data of Samurai into small files the runtime reads directly.
#   python tools/pack.py [outdir]      (default: data/)
# One .pak per Unity file:  main (mainData), L<n> (level<n>), S<n> (sharedassets<n>).
# Format (little endian, everything 4-byte aligned):
#   'SMP1' u32 nobj u32 next
#   next x { u32 len, bytes name, pad }             external pack names (index 1..)
#   nobj x { u32 pathID, u32 cls, u32 off, u32 size }   sorted by pathID
#   blobs
# Pointers are { i32 file, i32 pathID }: file 0 = this pack, k = external k, -1 = none.
import sys, os, struct, math, io
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import scene, uasset, textures
from PIL import Image

D = scene.D
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'data')
SAMPLE_RATE = 30.0

def packname(fn):
    b = os.path.basename(fn)
    if b == 'mainData': return 'main'
    if b.startswith('level'): return 'L' + b[5:]
    if b.startswith('sharedassets'): return 'S' + b[12:].replace('.assets', '')
    return None

class W:
    def __init__(s): s.b = io.BytesIO()
    def i(s, *v): s.b.write(struct.pack('<%di' % len(v), *v))
    def I(s, *v): s.b.write(struct.pack('<%dI' % len(v), *v))
    def f(s, *v): s.b.write(struct.pack('<%df' % len(v), *v))
    def raw(s, d): s.b.write(d); s.al()
    def al(s):
        n = (-s.b.tell()) & 3
        if n: s.b.write(b'\0' * n)
    def s(s, t):
        d = t.encode('latin1') if isinstance(t, str) else t
        s.i(len(d)); s.b.write(d); s.al()
    def get(s): return s.b.getvalue()

SHADER_MODE = {'TextureSimple': 0, 'Normal-Diffuse': 0, 'AlphaTest-Diffuse': 1,
               'Particle Alpha Blend-Z': 2, 'SimplestTransShader': 3}
DEFAULT_SHADERS = {7: 'Normal-Diffuse', 51: 'AlphaTest-Diffuse'}

class Packer:
    def __init__(s, fn):
        s.fn = fn
        s.f, s.objs = scene.load(os.path.basename(fn))
        s.ext = []           # pack names
        s.extmap = {}        # unity external index -> our index (or -1)
        for k, (path, ty, a) in enumerate(s.f.ext):
            pn = packname(path)
            if pn is None: s.extmap[k + 1] = -1
            else:
                s.ext.append(pn); s.extmap[k + 1] = len(s.ext)
    def ptr(s, w, p):
        if isinstance(p, dict): p = (p['m_FileID'], p['m_PathID'])
        if p[0] == 0 and p[1] == 0: w.i(-1, 0); return
        if p[0] == 0: w.i(0, p[1]); return
        w.i(s.extmap.get(p[0], -1), p[1])
    def shader_name(s, p):
        fid, pid = p['m_FileID'], p['m_PathID']
        if fid == 0: return s.objs[pid]['m_Name']
        path = s.f.ext[fid - 1][0]
        if 'default resources' in path: return DEFAULT_SHADERS.get(pid, '?')
        _, o = scene.load(os.path.basename(path))
        return o[pid]['m_Name']

    def obj(s, pid, o):
        c = o['cls']; w = W()
        if c == 1:      # GameObject
            w.i(len(o['comps']))
            for cc, p in o['comps']: w.i(cc); s.ptr(w, p)
            w.I(o['layer'], o['tag'], 1 if o['active'] else 0); w.s(o['name'])
        elif c == 4:    # Transform
            s.ptr(w, o['go']); w.f(*o['rot']); w.f(*o['pos']); w.f(*o['scale'])
            w.i(len(o['children']))
            for p in o['children']: s.ptr(w, p)
            s.ptr(w, o['father'])
        elif c == 33:   # MeshFilter
            s.ptr(w, o['go']); s.ptr(w, o['mesh'])
        elif c in (23, 137):
            s.ptr(w, o['go']); w.i(o['flags'][0]); w.i(len(o['mats']))
            for p in o['mats']: s.ptr(w, p)
            if c == 137:
                s.ptr(w, o['anim']); s.ptr(w, o['mesh']); w.i(len(o['bones']))
                for p in o['bones']: s.ptr(w, p)
        elif c == 43: s.mesh(w, o)
        elif c == 28: s.texture(w, o)
        elif c == 21:
            sp = o['m_SavedProperties']
            w.i(SHADER_MODE.get(s.shader_name(o['m_Shader']), 0))
            tex = sp['m_TexEnvs'][0]['second'] if sp['m_TexEnvs'] else None
            if tex:
                s.ptr(w, tex['m_Texture']); w.f(tex['m_Scale']['x'], tex['m_Scale']['y'], tex['m_Offset']['x'], tex['m_Offset']['y'])
            else: w.i(-1, 0); w.f(1, 1, 0, 0)
            col = (1.0, 1.0, 1.0, 1.0)
            for e in sp['m_Colors']:
                if e['first']['name'] in ('_Color', '_TintColor'):
                    cc = e['second']; col = (cc['r'], cc['g'], cc['b'], cc['a'])
                    if e['first']['name'] == '_TintColor': col = tuple(min(1.0, x * 2) for x in col)
            w.f(*col)
            cut = 0.5
            for e in sp['m_Floats']:
                if e['first']['name'] == '_Cutoff': cut = e['second']
            w.f(cut); w.s(o['m_Name'])
        elif c == 74: s.clip(w, o)
        elif c == 111:
            s.ptr(w, o['go']); w.i(1 if o['enabled'] else 0); s.ptr(w, o['clip']); w.i(len(o['clips']))
            for p in o['clips']: s.ptr(w, p)
            w.i(o['wrap'], 1 if o['play'] else 0)
        elif c == 83: s.audio(w, pid, o)
        elif c == 82:
            b = s.f.data(pid)
            go = struct.unpack_from('<ii', b, 0); en, = struct.unpack_from('<i', b, 8)
            clip = struct.unpack_from('<ii', b, 12); poa, = struct.unpack_from('<i', b, 20)
            vol, pitch, minv, maxv, roll = struct.unpack_from('<5f', b, 24); loop = b[44]
            s.ptr(w, go); w.i(en); s.ptr(w, clip); w.i(poa); w.f(vol, pitch, minv, maxv, roll); w.i(loop)
        elif c == 65:
            s.ptr(w, o['go']); w.i(1 if o['trigger'] else 0); w.f(*o['size']); w.f(*o['center'])
        elif c == 143:
            s.ptr(w, o['go']); w.f(o['height'], o['radius'], o['slope'], o['step'], o['skin'], o['minmove']); w.f(*o['center'])
        elif c == 20:
            s.ptr(w, o['go']); w.i(1 if o['enabled'] else 0, o['clear']); w.f(*o['bg']); w.f(*o['rect'])
            w.f(o['near'], o['far'], o['fov']); w.i(1 if o['ortho'] else 0); w.f(o['osize'], o['depth']); w.I(o['mask'])
        elif c == 81:
            s.ptr(w, struct.unpack_from('<ii', s.f.data(pid), 0))
        elif c == 114:
            b = s.f.data(pid)
            s.ptr(w, o['go']); w.i(1 if o['enabled'] else 0); w.s(o['scriptname']); w.s(o['name'])
            # field bytes, same layout as Unity's (every value 4-byte aligned); pointers re-mapped
            fields = s.remap_fields(b[s.mb_hdr(b):], o['scriptname'])
            w.i(len(fields)); w.raw(fields)
        else:
            return None
        return w.get()

    def mb_hdr(s, b):
        n, = struct.unpack_from('<i', b, 20)
        return 24 + ((n + 3) & ~3)

    def remap_fields(s, b, script):
        # walk the fields like mono.parse_mb and rewrite every pointer's file index
        import mono
        out = bytearray(b); r = mono.R(b)
        def walk(t):
            if t.endswith('[]'):
                n = r.u('i')
                for i in range(n): walk(t[:-2])
                r.al(); return
            if t in ('Int32', 'UInt32', 'Single') or mono.is_enum(t): r.p += 4; return
            if t in ('Boolean', 'Byte'): r.p += 1; r.al(); return
            if t == 'String': n = r.u('i'); r.p += n; r.al(); return
            if t.startswith('UnityEngine.') and t[12:] in mono.STRUCTS: r.p += struct.calcsize(mono.STRUCTS[t[12:]]); return
            if mono.is_uobj(t):
                fid, pid = struct.unpack_from('<ii', b, r.p)
                if fid == 0 and pid == 0: nf = -1
                elif fid == 0: nf = 0
                else: nf = s.extmap.get(fid, -1)
                struct.pack_into('<i', out, r.p, nf); r.p += 8; return
            c = mono.classes.get(t)
            if c and c['ser']:
                for ft, nm in mono.serfields(t): walk(ft)
                return
            raise Exception('type ' + t)
        for ft, nm in mono.serfields(script): walk(ft)
        assert r.p == len(b), (script, r.p, len(b))
        return bytes(out)

    def mesh(s, w, o):
        V = [(q['x'], q['y'], q['z']) for q in o['m_Vertices']]
        UV = [(q['x'], q['y']) for q in o['m_UV']] or [(0.0, 0.0)] * len(V)
        ib = struct.unpack('<%dH' % (len(o['m_IndexBuffer']) // 2), o['m_IndexBuffer'])
        w.s(o['m_Name']); w.i(len(V))
        for v in V: w.f(*v)
        for t in UV: w.f(*t)
        w.i(len(o['m_SubMeshes']))
        for sm in o['m_SubMeshes']:
            idx = ib[sm['firstByte'] // 2: sm['firstByte'] // 2 + sm['indexCount']]
            tris = []
            if sm['isTriStrip']:
                for i in range(len(idx) - 2):
                    a, b, c = idx[i], idx[i + 1], idx[i + 2]
                    if a == b or b == c or a == c: continue
                    tris += (a, b, c) if i % 2 == 0 else (b, a, c)
            else: tris = list(idx)
            w.i(len(tris)); w.b.write(struct.pack('<%dH' % len(tris), *tris)); w.al()
        bp = o['m_BindPose']; w.i(len(bp))
        for m in bp: w.f(*[m['e%d%d' % (i, j)] for i in range(4) for j in range(4)])
        sk = o['m_Skin']; w.i(len(sk))
        for e in sk:
            ws = [e['weight[%d]' % k] for k in range(4)]; ix = [e['boneIndex[%d]' % k] for k in range(4)]
            w.f(*ws); w.b.write(bytes(ix))
        a = o['m_LocalAABB']; w.f(a['m_Center']['x'], a['m_Center']['y'], a['m_Center']['z'], a['m_Extent']['x'], a['m_Extent']['y'], a['m_Extent']['z'])

    def texture(s, w, o):
        im = textures.decode(o).convert('RGBA')          # top row first
        im = im.transpose(Image.FLIP_TOP_BOTTOM)         # row 0 = v 0, as Unity's UVs
        W_, H_ = im.size
        alpha = im.getchannel('A').getextrema()[0] < 250
        if alpha:
            q = im.quantize(256, method=Image.Quantize.FASTOCTREE)
            pal = q.getpalette('RGBA')[:1024]
        else:
            q = im.convert('RGB').quantize(256, method=Image.Quantize.MEDIANCUT)
            p3 = q.getpalette()[:768]; pal = []
            for i in range(256):
                pal += (p3[i * 3:i * 3 + 3] if i * 3 + 2 < len(p3) else [0, 0, 0]) + [255]
        pal += [0] * (1024 - len(pal))
        w.s(o['m_Name']); w.i(W_, H_, 1 if alpha else 0)
        w.raw(bytes(pal)); w.raw(q.tobytes())

    def clip(s, w, o):
        length = 0.0
        for kind in ('rot', 'pos', 'scl'):
            for path, keys in o[kind]:
                if keys: length = max(length, keys[-1][0])
        nfr = int(math.floor(length * SAMPLE_RATE + 0.5)) + 1
        tracks = {}
        for kind, nf in (('rot', 4), ('pos', 3), ('scl', 3)):
            for path, keys in o[kind]:
                if not keys: continue
                vals = [evalcurve(keys, nf, min(i / SAMPLE_RATE, length)) for i in range(nfr)]
                if kind == 'rot':
                    vals = [norm4(v) for v in vals]
                    for i in range(1, len(vals)):   # keep neighbouring quaternions on the same side
                        if sum(a * b for a, b in zip(vals[i], vals[i - 1])) < 0: vals[i] = tuple(-x for x in vals[i])
                if kind == 'scl' and all(abs(x - 1) < 1e-3 for v in vals for x in v): continue
                tracks.setdefault(path, {})[kind] = vals
        w.s(o['name']); w.f(SAMPLE_RATE, length); w.i(o['wrap'], nfr, len(tracks))
        for path, t in tracks.items():
            fl = (1 if 'rot' in t else 0) | (2 if 'pos' in t else 0) | (4 if 'scl' in t else 0)
            w.s(path); w.i(fl)
            for kind in ('rot', 'pos', 'scl'):
                if kind in t:
                    for v in t[kind]: w.f(*v)

    def audio(s, w, pid, o):
        w.s(o['name'])
        if o['format'] == 5:          # Apple-wrapped MP3: the stream starts at the first frame sync
            d = o['data']; npk, = struct.unpack_from('<I', d, 0x34)
            st = 0x38 + npk * 16
            while st < len(d) - 1 and not (d[st] == 0xff and (d[st + 1] & 0xe0) == 0xe0): st += 1
            name = 'm_%s_%d.mp3' % (packname(s.fn), pid)
            open(os.path.join(OUT, name), 'wb').write(d[st:])
            w.i(1, 44100, 0, int(o['length'] * 1000)); w.s(name)
        else:
            n = struct.unpack_from('<I', bytes.fromhex(o['rest']), 4)[0]
            pcm = o['data'][:n]
            w.i(0, o['freq'], len(pcm) // 2, int(o['length'] * 1000)); w.raw(pcm)

    def run(s):
        blobs = []
        for pid, o in s.objs.items():
            if o['cls'] in (150, 115, 48, 129, 141, 147, 149, 155, 116, 94, 78, 13, 5, 11, 47, 55): continue
            b = s.obj(pid, o)
            if b is None: continue
            blobs.append((pid, o['cls'], b))
        blobs.sort()
        w = W(); w.raw(b'SMP1'); w.I(len(blobs), len(s.ext))
        for e in s.ext: w.s(e)
        off = len(w.get()) + 16 * len(blobs)
        for pid, c, b in blobs:
            w.I(pid, c, off, len(b)); off += len(b)
        for pid, c, b in blobs: w.raw(b)
        open(os.path.join(OUT, packname(s.fn) + '.pak'), 'wb').write(w.get())
        return len(blobs)

def norm4(v):
    l = math.sqrt(sum(x * x for x in v)) or 1.0
    return tuple(x / l for x in v)

def evalcurve(keys, nf, t):
    if len(keys) == 1 or t <= keys[0][0]: return keys[0][1:1 + nf]
    if t >= keys[-1][0]: return keys[-1][1:1 + nf]
    for i in range(len(keys) - 1):
        k0, k1 = keys[i], keys[i + 1]
        if k0[0] <= t <= k1[0]: break
    dt = k1[0] - k0[0]
    if dt <= 0: return k1[1:1 + nf]
    u = (t - k0[0]) / dt; u2 = u * u; u3 = u2 * u
    h00 = 2 * u3 - 3 * u2 + 1; h10 = u3 - 2 * u2 + u; h01 = -2 * u3 + 3 * u2; h11 = u3 - u2
    out = []
    for j in range(nf):
        p0 = k0[1 + j]; p1 = k1[1 + j]; m0 = k0[1 + 2 * nf + j]; m1 = k1[1 + nf + j]   # out slope of k0, in slope of k1
        if math.isinf(m0) or math.isinf(m1): out.append(p0); continue
        out.append(h00 * p0 + h10 * dt * m0 + h01 * p1 + h11 * dt * m1)
    return tuple(out)

if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    import glob
    names = ['mainData'] + sorted(glob.glob(D + '/level*')) + sorted(glob.glob(D + '/sharedassets*'))
    only = os.environ.get('ONLY')
    for n in names:
        if only and packname(n) not in only.split(','): continue
        p = Packer(n if '/' in n else D + '/' + n); k = p.run()
        print(packname(n), k, os.path.getsize(os.path.join(OUT, packname(n) + '.pak')))
