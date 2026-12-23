/* Software renderer: 320x240 rgb565, 16 bit 1/z buffer, 8 bit textures with rgb565 palettes. */
#include "engine.h"
#include "render.h"

u16 *g_fb;
static u16 *g_zb, *g_fb3;                 /* depth, and the smaller picture of the 3D cameras when the 3D resolution is lowered */
int g_r3w = SCREEN_W, g_r3h = SCREEN_H;   /* 3D resolution (perspective cameras); menus and comics always use the whole screen */
static List<Renderer *> g_renderers;
void (*g_draw2d)(void);
void (*g_draw3d)(Camera *);
int g_rstat_tris, g_rstat_px;
#ifdef RSTATS
int g_st_verts, g_st_blocks, g_st_arows, g_st_prows, g_st_chunks;
#define ST(x) x
#else
#define ST(x)
#endif
double g_tVtx;                           /* seconds in the vertex loops (skinning, transform, projection) */
float g_fovScale = 0.7f;                  /* landscape screen: narrower vertical view than the portrait original */
int g_orthoZoom;                          /* orthographic (menu, comics): 0 fits the portrait page, 1 shows it at full width */
float g_orthoPan;                         /* with zoom: -1 top .. 1 bottom */
u16 *g_sideArt;                           /* 320 x 240 picture shown beside a portrait page (else black) */
static bool g_ortho; static float g_orthoK, g_orthoY;
static float g_rcp[65];                   /* 1/n */
#ifdef ENG_FIXED
static void mfx_free(void); static void rtab_init(void); static int g_rcp16[65];   /* integer path, below */
#endif
#define ORTHO_D 100.0f

void render_track(Renderer *r) { g_renderers.Add(r); }
void render_untrack(Renderer *r) { g_renderers.Remove(r); }

void render_init(void)
{
    if (!g_fb) g_fb = (u16 *)xalloc(SCREEN_W * SCREEN_H * 2);
    if (!g_zb) g_zb = (u16 *)xalloc(SCREEN_W * SCREEN_H * 2);
    if (!g_rcp[1]) for (int i = 1; i <= 64; i++) g_rcp[i] = 1.0f / i;
#ifdef ENG_FIXED
    if (!g_rcp16[1]) { rtab_init(); for (int i = 1; i <= 64; i++) g_rcp16[i] = 65536 / i; }
#endif
}
void render_set_3d(int w, int h)
{
    if (w < 64 || w > SCREEN_W || h < 48 || h > SCREEN_H) { w = SCREEN_W; h = SCREEN_H; }
    g_r3w = w & ~1; g_r3h = h;
    if (g_r3w < SCREEN_W && !g_fb3) g_fb3 = (u16 *)xalloc(SCREEN_W * SCREEN_H * 2);
}

/* ---------------- materials ---------------- */
struct MatCache { Material *m; Texture2D *t; Color c; int mode; u16 pal[256]; u8 a[256]; };
static List<MatCache *> g_mc;
static MatCache *matcache(Material *m)
{
    for (int i = 0; i < g_mc.n; i++) if (g_mc[i]->m == m) {
        MatCache *c = g_mc[i];
        if (c->t == m->mainTexture && c->c.r == m->color.r && c->c.g == m->color.g && c->c.b == m->color.b && c->c.a == m->color.a && c->mode == m->mode) return c;
        g_mc.RemoveAt(i); xfree(c); break;
    }
    MatCache *c = (MatCache *)xalloc(sizeof(MatCache));
    c->m = m; c->t = m->mainTexture; c->c = m->color; c->mode = m->mode;
    Texture2D *t = m->mainTexture;
    /* TextureSimple ignores the colour; the others multiply by it */
    float cr = m->color.r, cg = m->color.g, cb = m->color.b, ca = m->color.a;
    if (m->mode == MAT_OPAQUE) { cr = cg = cb = ca = 1; }
    if (m->mode == MAT_CUTOUT) { cr = cg = cb = 1; ca = 1; }
    for (int k = 0; k < 256; k++) {
        const u8 *p = t ? t->pal + k * 4 : 0;
        int r = p ? (int)(p[0] * cr) : 255, g = p ? (int)(p[1] * cg) : 255, b = p ? (int)(p[2] * cb) : 255, a = p ? (int)(p[3] * ca) : 255;
        if (r > 255) r = 255; if (g > 255) g = 255; if (b > 255) b = 255; if (a > 255) a = 255;
        c->pal[k] = (u16)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
        c->a[k] = (u8)a;
    }
    g_mc.Add(c);
    return c;
}

static void chunks_free(void);
static void half_free(void);
#ifdef ENG_FIXED
static void mfx_free(void);
#endif
void render_flush(void)
{
    for (int i = 0; i < g_mc.n; i++) xfree(g_mc[i]);
    g_mc.Clear(); chunks_free(); half_free();
#ifdef ENG_FIXED
    mfx_free();
#endif
}

/* ---------------- triangles ---------------- */
struct V { float x, y, z, u, v; };          /* view space position, texel coordinates */
struct S { float sx, sy, iz, u, v; };         /* screen position, 1/z, texel coordinates */

/* pixel loop of one run of a row: texel position U V and depth Z step linearly (the perspective is in the callers).
   For the square textures of 16..1024 texels a version per size: U and V carry the texel in their top bits, so the
   wrap needs no mask and nothing has to stay on the stack. */
typedef void (*PxFn)(u16 *f, u16 *zz, int n, u32 U, u32 V, u32 dU, u32 dV, int Z, int dZ);

static struct {
    const u8 *tex; int wmask, hmask, wbits; const u16 *pal; const u8 *alpha; int mode;
    float fx, fy, cx, cy, znear; int cull;
    u16 *fb; int w, h;                    /* the picture drawn into: the screen, or the smaller 3D one (row length w) */
    PxFn px; int tsh;                     /* pixel loop, and the shift that puts the 16.16 texel position into its form */
    float zk;                             /* 1/z to depth buffer value << 8 */
} R;

float g_affine = 2.0f;                    /* triangles whose perspective would move a texel less than about this many pixels are mapped without it */

static inline u16 blend565(u16 s, u16 d, int a)       /* a 0..32 */
{
    u32 S2 = (s | ((u32)s << 16)) & 0x07E0F81F, D2 = (d | ((u32)d << 16)) & 0x07E0F81F;
    u32 r = ((S2 * a + D2 * (32 - a)) >> 5) & 0x07E0F81F;
    return (u16)(r | (r >> 16));
}

#define ZSCALE 65000.0f                                  /* z buffer value = ZSCALE * znear / z */

#define TEXEL(U, V) (WB ? (((V) >> (32 - WB)) << WB) + ((U) >> (32 - WB)) : ((((V) >> 16) & hm) << wb) | (((U) >> 16) & wm))
template <int MODE, int WB>
static void px(u16 *f, u16 *zz, int n, u32 U, u32 V, u32 dU, u32 dV, int Z, int dZ)
{
    const u8 *tex = R.tex; const u16 *pal = R.pal;
    const int wb = R.wbits, wm = R.wmask, hm = R.hmask;
    u16 *fe = f + n;
    if (MODE == MAT_OPAQUE) {
        do {
            int zv = Z >> 8;
            if (zv > *zz) { *zz = (u16)zv; *f = pal[tex[TEXEL(U, V)]]; }
            f++; zz++; U += dU; V += dV; Z += dZ;
        } while (f != fe);
    } else if (MODE == MAT_CUTOUT) {
        const u8 *al = R.alpha;
        do {
            int zv = Z >> 8;
            if (zv > *zz) { int t = tex[TEXEL(U, V)]; if (al[t] & 0x80) { *zz = (u16)zv; *f = pal[t]; } }
            f++; zz++; U += dU; V += dV; Z += dZ;
        } while (f != fe);
    } else {
        const u8 *al = R.alpha;
        do {
            int zv = Z >> 8;
            if (zv > *zz) {
                int t = tex[TEXEL(U, V)]; int a = al[t];
                if (a > 3) { *f = a >= 250 ? pal[t] : blend565(pal[t], *f, (a + 4) >> 3); if (MODE == MAT_PARTICLE) *zz = (u16)zv; }
            }
            f++; zz++; U += dU; V += dV; Z += dZ;
        } while (f != fe);
    }
}
#undef TEXEL
#define PXSET(m) { px<m, 0>, px<m, 4>, px<m, 5>, px<m, 6>, px<m, 7>, px<m, 8>, px<m, 9>, px<m, 10> }
static const PxFn g_pxfn[4][8] = { PXSET(MAT_OPAQUE), PXSET(MAT_CUTOUT), PXSET(MAT_PARTICLE), PXSET(MAT_TRANS) };

/* g_rcp: 1/n, declared at the top */

static inline int fx16(float t) { if (t > 16000.0f) t = 16000.0f; else if (t < -16000.0f) t = -16000.0f; return (int)(t * 65536.0f); }   /* texel position to 16.16, kept in range near the edges */

/* a row with perspective: exact texel position every 2^lb pixels (16..64), straight lines between */
static void span_p(u16 *f, u16 *zz, int n, float iz, float uz, float vz, float dizx, float duzx, float dvzx, int Z, int dZ, int lb)
{
    PxFn fn = R.px; int sh = R.tsh;
    float z = 1 / iz;
    int U = fx16(uz * z), Vv = fx16(vz * z);
    int L = 1 << lb; float fl = (float)L;
    float dizL = dizx * fl, duzL = duzx * fl, dvzL = dvzx * fl;
    while (n > 0) {
        int k = n > L ? L : n;
        float iz2, uz2, vz2;
        if (k == L) { iz2 = iz + dizL; uz2 = uz + duzL; vz2 = vz + dvzL; }
        else { float kf = (float)k; iz2 = iz + dizx * kf; uz2 = uz + duzx * kf; vz2 = vz + dvzx * kf; }
        float z2 = 1 / iz2; ST(g_st_blocks++);
        int U2 = fx16(uz2 * z2), V2 = fx16(vz2 * z2);
        int dU, dV;
        if (k == L) { dU = (U2 - U) >> lb; dV = (V2 - Vv) >> lb; }
        else { float r = g_rcp[k]; dU = (int)((float)(U2 - U) * r); dV = (int)((float)(V2 - Vv) * r); }
        fn(f, zz, k, (u32)U << sh, (u32)Vv << sh, (u32)dU << sh, (u32)dV << sh, Z, dZ);
        f += k; zz += k; Z += dZ * k; n -= k;
        U = U2; Vv = V2; iz = iz2; uz = uz2; vz = vz2;
    }
}

static inline int ceil_i(float x) { int i = (int)x; return i + (i < x); }      /* ceil for the range of screen coordinates */
static inline float floor_f(float x) { int i = (int)x; return (float)(i - (x < i)); }

static void raster(const S *a, const S *b, const S *c)
{
    /* sort by y */
    if (a->sy > b->sy) { const S *t = a; a = b; b = t; }
    if (b->sy > c->sy) { const S *t = b; b = c; c = t; }
    if (a->sy > b->sy) { const S *t = a; a = b; b = t; }
    float d1y = b->sy - a->sy, d2y = c->sy - a->sy, d1x = b->sx - a->sx, d2x = c->sx - a->sx;
    float det = d1x * d2y - d2x * d1y;
    if (det > -0.01f && det < 0.01f) return;
    int H = R.h, W = R.w;
    int y0 = ceil_i(a->sy - 0.5f), y1 = ceil_i(b->sy - 0.5f), y2 = ceil_i(c->sy - 0.5f);
    if (y0 < 0) y0 = 0; if (y2 > H) y2 = H;
    if (y1 < y0) y1 = y0; if (y1 > y2) y1 = y2;
    if (y0 >= y2) return;
    float id = 1 / det;
    /* texel positions moved by whole textures near 0, so that 16.16 holds them */
    float au = a->u, bu = b->u, cu = c->u, av = a->v, bv = b->v, cv = c->v;
    {
        float tw = (float)(R.wmask + 1), th = (float)(R.hmask + 1);
        float mu = au < bu ? au : bu; if (cu < mu) mu = cu;
        float mv = av < bv ? av : bv; if (cv < mv) mv = cv;
        float ou = floor_f(mu / tw) * tw, ov = floor_f(mv / th) * th;
        au -= ou; bu -= ou; cu -= ou; av -= ov; bv -= ov; cv -= ov;
    }
    /* without perspective when it would hardly show: small, or nearly the same depth at the three corners */
    float izmn = a->iz, izmx = a->iz;
    if (b->iz < izmn) izmn = b->iz; if (b->iz > izmx) izmx = b->iz; if (c->iz < izmn) izmn = c->iz; if (c->iz > izmx) izmx = c->iz;
    float mnx = a->sx, mxx = a->sx;
    if (b->sx < mnx) mnx = b->sx; if (b->sx > mxx) mxx = b->sx; if (c->sx < mnx) mnx = c->sx; if (c->sx > mxx) mxx = c->sx;
    float dim = mxx - mnx > d2y ? mxx - mnx : d2y;
    /* about how far (pixels) straight interpolation over L pixels strays: L * L * q, q = relative change of depth per pixel */
    float q = (izmx - izmn) / (izmn * (dim + 1)), g = g_affine;
    bool aff = dim * dim * q <= g;
    int lb = 4096 * q <= g ? 6 : 1024 * q <= g ? 5 : 4;
    /* values to interpolate: 1/z always; u, v as they are (no perspective) or u/z, v/z */
    float pa1, pb1, pc1, pa2, pb2, pc2;
    if (aff) { pa1 = au; pb1 = bu; pc1 = cu; pa2 = av; pb2 = bv; pc2 = cv; }
    else { pa1 = au * a->iz; pb1 = bu * b->iz; pc1 = cu * c->iz; pa2 = av * a->iz; pb2 = bv * b->iz; pc2 = cv * c->iz; }
    float dizx = ((b->iz - a->iz) * d2y - (c->iz - a->iz) * d1y) * id, dizy = ((c->iz - a->iz) * d1x - (b->iz - a->iz) * d2x) * id;
    float d1x_ = ((pb1 - pa1) * d2y - (pc1 - pa1) * d1y) * id, d1y_ = ((pc1 - pa1) * d1x - (pb1 - pa1) * d2x) * id;
    float d2x_ = ((pb2 - pa2) * d2y - (pc2 - pa2) * d1y) * id, d2y_ = ((pc2 - pa2) * d1x - (pb2 - pa2) * d2x) * id;
    float sl = d2x / (d2y + 1e-9f);                                   /* long edge a -> c */
    float s1 = d1x / (d1y + 1e-9f), s2 = (c->sx - b->sx) / (c->sy - b->sy + 1e-9f);
    bool longLeft = det > 0;                                         /* b lies right of a -> c */
    /* values at pixel centre (x, y) = a + (x + 0.5 - a.sx) * dx + (y + 0.5 - a.sy) * dy */
    float ax = a->sx - 0.5f, ay = a->sy - 0.5f;
    float iz0 = a->iz - ax * dizx - ay * dizy;
    float p10 = pa1 - ax * d1x_ - ay * d1y_;
    float p20 = pa2 - ax * d2x_ - ay * d2y_;
    float zk = R.zk;
    int dZ = (int)(dizx * zk);
    int sh = R.tsh; PxFn fn = R.px;
    u32 dU = 0, dV = 0;
    if (aff) { dU = (u32)(int)(d1x_ * 65536.0f) << sh; dV = (u32)(int)(d2x_ * 65536.0f) << sh; }
    u16 *fbr = R.fb + y0 * W, *zbr = g_zb + y0 * W;
    for (int y = y0; y < y2; y++, fbr += W, zbr += W) {
        float fy = y + 0.5f;
        float xl = a->sx + (fy - a->sy) * sl;
        float xs = y < y1 ? a->sx + (fy - a->sy) * s1 : b->sx + (fy - b->sy) * s2;
        float L = longLeft ? xl : xs, Rr = longLeft ? xs : xl;
        int x0 = ceil_i(L - 0.5f), x1 = ceil_i(Rr - 0.5f);
        if (x0 < 0) x0 = 0; if (x1 > W) x1 = W;
        if (x0 >= x1) continue;
        float fx = (float)x0, yy = (float)y;
        float iz = iz0 + fx * dizx + yy * dizy;
        int Z = (int)(iz * zk);
        g_rstat_px += x1 - x0;
        ST(if (aff) g_st_arows++; else g_st_prows++);
        if (aff) {
            int U = (int)((p10 + fx * d1x_ + yy * d1y_) * 65536.0f), Vv = (int)((p20 + fx * d2x_ + yy * d2y_) * 65536.0f);
            fn(fbr + x0, zbr + x0, x1 - x0, (u32)U << sh, (u32)Vv << sh, dU, dV, Z, dZ);
        } else span_p(fbr + x0, zbr + x0, x1 - x0, iz, p10 + fx * d1x_ + yy * d1y_, p20 + fx * d2x_ + yy * d2y_, dizx, d1x_, d2x_, Z, dZ, lb);
    }
}

static inline void proj(const V &v, S &s)
{
    float iz = 1 / v.z;
    s.sx = R.cx + v.x * R.fx * iz; s.sy = R.cy - v.y * R.fy * iz;
    s.iz = iz; s.u = v.u; s.v = v.v;
}

static void tri(const V &a, const V &b, const V &c)
{
    float zn = R.znear;
    int in = (a.z >= zn) + (b.z >= zn) + (c.z >= zn);
    if (!in) return;
    V p[4]; int n = 0;
    if (in == 3) { p[0] = a; p[1] = b; p[2] = c; n = 3; }
    else {
        const V *q[3] = { &a, &b, &c };
        for (int i = 0; i < 3; i++) {
            const V &u = *q[i], &w = *q[(i + 1) % 3];
            bool ui = u.z >= zn, wi = w.z >= zn;
            if (ui) p[n++] = u;
            if (ui != wi) {
                float t = (zn - u.z) / (w.z - u.z);
                V m; m.x = u.x + (w.x - u.x) * t; m.y = u.y + (w.y - u.y) * t; m.z = zn; m.u = u.u + (w.u - u.u) * t; m.v = u.v + (w.v - u.v) * t;
                p[n++] = m;
            }
        }
    }
    S s[4];
    for (int i = 0; i < n; i++) proj(p[i], s[i]);
    /* back faces: Unity's front faces are clockwise on screen (y down) */
    float cr = (s[1].sx - s[0].sx) * (s[2].sy - s[0].sy) - (s[2].sx - s[0].sx) * (s[1].sy - s[0].sy);
    if (R.cull && cr * R.cull < 0) return;
    /* off screen */
    float mnx = s[0].sx, mxx = s[0].sx, mny = s[0].sy, mxy = s[0].sy;
    for (int i = 1; i < n; i++) { if (s[i].sx < mnx) mnx = s[i].sx; if (s[i].sx > mxx) mxx = s[i].sx; if (s[i].sy < mny) mny = s[i].sy; if (s[i].sy > mxy) mxy = s[i].sy; }
    if (mxx < 0 || mnx > R.w || mxy < 0 || mny > R.h) return;
    g_rstat_tris++;
    raster(&s[0], &s[1], &s[2]);
    if (n == 4) raster(&s[0], &s[2], &s[3]);
}

/* ---------------- meshes ---------------- */
struct Item { Renderer *r; float z; };
struct Item2 { int i; float z; };
static V *g_vb; static int g_vbcap;
struct PV { float sx, sy, iz; int oc; };     /* projected vertex; oc: 1 before the near plane, 2 4 8 16 left right above below the picture */
static PV *g_pv;
static Matrix4x4 g_view;
int g_cullSign = 1;
static int g_nbone = 1;                    /* bone matrices given to draw_mesh */

static bool visible(const Matrix4x4 &mv, const Vector3 &c, float r)
{
    if (g_ortho) return true;
    Vector3 p = mv.MultiplyPoint3x4(c);
    if (p.z + r < R.znear) return false;
    /* side planes */
    float tx = (R.w * 0.5f) / R.fx, ty = (R.h * 0.5f) / R.fy;
    float lx = sqrtf(1 + tx * tx), ly = sqrtf(1 + ty * ty);
    if (p.x - p.z * tx > r * lx) return false;
    if (-p.x - p.z * tx > r * lx) return false;
    if (p.y - p.z * ty > r * ly) return false;
    if (-p.y - p.z * ty > r * ly) return false;
    return true;
}

/* 3D views may use textures halved (g_texMax): fewer slow memory reads; menus, comics and the HUD keep the originals */
int g_texMax = 1024;
struct HalfTex { Texture2D *t; u8 *pix; int w, h, wb; };
static List<HalfTex> g_half;
static const HalfTex *tex_half(Texture2D *t)
{
    for (int i = 0; i < g_half.n; i++) if (g_half[i].t == t) return &g_half[i];
    HalfTex h; h.t = t; h.w = t->width; h.h = t->height; h.wb = t->wbits; h.pix = 0;
    const u8 *s = t->pix, *pal = t->pal;
    plat_log("texture %s %dx%d halved for 3D", t->name, t->width, t->height);
    while (h.w > g_texMax && h.h > g_texMax && h.w >= 16 && h.h >= 16) {
        /* half size: of each 2 x 2 texels the one closest to their average colour */
        int w = h.w / 2, hh = h.h / 2;
        u8 *d = (u8 *)xalloc(w * hh);
        for (int y = 0; y < hh; y++) for (int x = 0; x < w; x++) {
            const u8 *r0 = s + (2 * y) * h.w + 2 * x, *r1 = r0 + h.w;
            int k[4] = { r0[0], r0[1], r1[0], r1[1] }, av[4] = { 0, 0, 0, 0 };
            for (int i = 0; i < 4; i++) for (int c = 0; c < 4; c++) av[c] += pal[k[i] * 4 + c];
            int best = k[0], bd = 1 << 30;
            for (int i = 0; i < 4; i++) {
                int dd = 0; for (int c = 0; c < 4; c++) { int e = pal[k[i] * 4 + c] * 4 - av[c]; dd += e * e; }
                if (dd < bd) { bd = dd; best = k[i]; }
            }
            d[y * w + x] = (u8)best;
        }
        xfree(h.pix); h.pix = d; s = d; h.w = w; h.h = hh; h.wb--;
    }
    g_half.Add(h);
    return &g_half[g_half.n - 1];
}
static void half_free(void) { for (int i = 0; i < g_half.n; i++) xfree(g_half[i].pix); g_half.Clear(); }

static void set_material(Material *m, int cull)
{
    Texture2D *t = m ? m->mainTexture : 0;
    static u8 white = 0;
    if (!m || !t) { static Texture2D dummy; static const u8 wp[4] = { 255, 255, 255, 255 }; dummy.pal = wp; dummy.pix = &white; dummy.width = dummy.height = 1; t = &dummy; }
    MatCache *c = matcache(m ? m : 0);
    const u8 *pix = t->pix; int w = t->width, h = t->height, wb = t->wbits;
    if (!g_ortho && (w > g_texMax || h > g_texMax)) { const HalfTex *ht = tex_half(t); if (ht->pix) { pix = ht->pix; w = ht->w; h = ht->h; wb = ht->wb; } }
    R.tex = pix; R.wmask = w - 1; R.hmask = h - 1; R.wbits = wb;
    R.pal = c->pal; R.alpha = c->a; R.mode = m ? m->mode : 0; R.cull = cull;
    int k = w == h && wb >= 4 && wb <= 10 ? wb - 3 : 0;
    R.px = g_pxfn[R.mode & 3][k]; R.tsh = k ? 16 - wb : 0;
}

/* Big still meshes (the level pieces) are cut into chunks of nearby triangles with their own bounding sphere,
   so that only the vertices of chunks in view are transformed. Made the first time a mesh is drawn. */
struct Chunk { Vector3 c; float r; int nv; u16 *vmap; int *ntri; u16 **idx; };
struct Chunks { Mesh *mesh; int n; Chunk *ch; };
static List<Chunks *> g_chunks;
#define CHUNK_TRIS 96
#define CHUNK_MIN_VERTS 400

struct CTri { float c[3]; int s; const u16 *ix; };
static void chunk_split(CTri *t, int n, List<int> &cuts, int base)
{
    if (n <= CHUNK_TRIS) { cuts.Add(base + n); return; }
    float mn[3], mx[3];
    for (int k = 0; k < 3; k++) mn[k] = mx[k] = t[0].c[k];
    for (int i = 1; i < n; i++) for (int k = 0; k < 3; k++) { if (t[i].c[k] < mn[k]) mn[k] = t[i].c[k]; if (t[i].c[k] > mx[k]) mx[k] = t[i].c[k]; }
    int ax = 0; for (int k = 1; k < 3; k++) if (mx[k] - mn[k] > mx[ax] - mn[ax]) ax = k;
    /* median along the longest side (nth element) */
    int lo = 0, hi = n - 1, m = n / 2;
    while (lo < hi) {
        float p = t[(lo + hi) / 2].c[ax]; int i = lo, j = hi;
        while (i <= j) { while (t[i].c[ax] < p) i++; while (t[j].c[ax] > p) j--; if (i <= j) { CTri x = t[i]; t[i] = t[j]; t[j] = x; i++; j--; } }
        if (m <= j) hi = j; else if (m >= i) lo = i; else break;
    }
    chunk_split(t, m, cuts, base); chunk_split(t + m, n - m, cuts, base + m);
}

static Chunks *chunks_of(Mesh *mesh)
{
    for (int i = 0; i < g_chunks.n; i++) if (g_chunks[i]->mesh == mesh) return g_chunks[i];
    Chunks *cs = (Chunks *)xalloc(sizeof(Chunks)); cs->mesh = mesh; cs->n = 0; cs->ch = 0;
    g_chunks.Add(cs);
    int nt = 0; for (int s = 0; s < mesh->nsub; s++) nt += mesh->sub[s].ntri;
    if (!nt) return cs;
    CTri *t = (CTri *)xalloc(sizeof(CTri) * nt); int k = 0;
    for (int s = 0; s < mesh->nsub; s++) {
        const u16 *ix = mesh->sub[s].idx;
        for (int i = 0; i < mesh->sub[s].ntri; i++, ix += 3, k++) {
            t[k].s = s; t[k].ix = ix;
            for (int a = 0; a < 3; a++) t[k].c[a] = (mesh->pos[ix[0] * 3 + a] + mesh->pos[ix[1] * 3 + a] + mesh->pos[ix[2] * 3 + a]) * (1.0f / 3);
        }
    }
    List<int> cuts; chunk_split(t, nt, cuts, 0);
    cs->n = cuts.n; cs->ch = (Chunk *)xalloc(sizeof(Chunk) * cuts.n);
    int *stamp = (int *)xalloc(sizeof(int) * mesh->nv * 2), *loc = stamp + mesh->nv; for (int i = 0; i < mesh->nv; i++) stamp[i] = -1;
    u16 *vm = (u16 *)xalloc(sizeof(u16) * (CHUNK_TRIS * 3));
    int from = 0;
    for (int c = 0; c < cuts.n; c++) {
        Chunk &ch = cs->ch[c]; int to = cuts[c];
        ch.ntri = (int *)xalloc(sizeof(int) * mesh->nsub); ch.idx = (u16 **)xalloc(sizeof(u16 *) * mesh->nsub);
        int nv = 0;
        for (int s = 0; s < mesh->nsub; s++) {
            int cnt = 0; for (int i = from; i < to; i++) if (t[i].s == s) cnt++;
            ch.ntri[s] = cnt; ch.idx[s] = cnt ? (u16 *)xalloc(sizeof(u16) * 3 * cnt) : 0;
            u16 *o = ch.idx[s];
            for (int i = from; i < to; i++) if (t[i].s == s)
                for (int a = 0; a < 3; a++) {
                    int v = t[i].ix[a];
                    if (stamp[v] != c) { stamp[v] = c; loc[v] = nv; vm[nv++] = (u16)v; }
                    *o = (u16)loc[v];
                    o++;
                }
        }
        ch.nv = nv; ch.vmap = (u16 *)xalloc(sizeof(u16) * nv); memcpy(ch.vmap, vm, sizeof(u16) * nv);
        /* bounding sphere: box centre, farthest corner */
        float mn[3], mx[3];
        for (int a = 0; a < 3; a++) mn[a] = mx[a] = mesh->pos[vm[0] * 3 + a];
        for (int i = 1; i < nv; i++) for (int a = 0; a < 3; a++) { float p = mesh->pos[vm[i] * 3 + a]; if (p < mn[a]) mn[a] = p; if (p > mx[a]) mx[a] = p; }
        ch.c = Vector3((mn[0] + mx[0]) * 0.5f, (mn[1] + mx[1]) * 0.5f, (mn[2] + mx[2]) * 0.5f);
        float r2 = 0;
        for (int i = 0; i < nv; i++) { const float *p = mesh->pos + vm[i] * 3; float dx = p[0] - ch.c.x, dy = p[1] - ch.c.y, dz = p[2] - ch.c.z, d = dx * dx + dy * dy + dz * dz; if (d > r2) r2 = d; }
        ch.r = sqrtf(r2);
        from = to;
    }
    xfree(vm); xfree(stamp); xfree(t);
    return cs;
}
static void chunks_free(void)
{
    for (int i = 0; i < g_chunks.n; i++) {
        Chunks *cs = g_chunks[i];
        for (int c = 0; c < cs->n; c++) { Chunk &ch = cs->ch[c]; for (int s = 0; s < cs->mesh->nsub; s++) xfree(ch.idx[s]); xfree(ch.idx); xfree(ch.ntri); xfree(ch.vmap); }
        xfree(cs->ch); xfree(cs);
    }
    g_chunks.Clear();
}

static void vb_reserve(int n)
{
    if (n <= g_vbcap) return;
    xfree(g_vb); xfree(g_pv); g_vbcap = n + 256; g_vb = (V *)xalloc(sizeof(V) * g_vbcap); g_pv = (PV *)xalloc(sizeof(PV) * g_vbcap);
}

/* vertices vmap[0..n) (or 0..n) to view space and the screen: with a matrix (mv) or skinned (bone matrices that include the view) */
static void xform(Mesh *mesh, const Matrix4x4 *mv, const Matrix4x4 *bonem, const u16 *vmap, int n)
{
    double tv = plat_seconds(); ST(g_st_verts += n);
    const float znear = R.znear, cx = R.cx, cy = R.cy, fx = R.fx, fy = R.fy, W = (float)R.w, H = (float)R.h;
    const float *m = mv ? &mv->m[0][0] : 0;
    for (int j = 0; j < n; j++) {
        int i = vmap ? vmap[j] : j;
        const float *p = mesh->pos + i * 3; float px = p[0], py = p[1], pz = p[2], x, y, z;
        if (bonem) {
            const BoneWeight &bw = mesh->skin[i];
            const float *b = &bonem[bw.b[0]].m[0][0];
            if (bw.w[0] >= 0.999f) {
                x = b[0] * px + b[1] * py + b[2] * pz + b[3]; y = b[4] * px + b[5] * py + b[6] * pz + b[7]; z = b[8] * px + b[9] * py + b[10] * pz + b[11];
            } else {
                x = y = z = 0;
                for (int k = 0; k < 4; k++) {
                    float w = bw.w[k]; if (w <= 0) continue;
                    b = &bonem[bw.b[k]].m[0][0];
                    x += (b[0] * px + b[1] * py + b[2] * pz + b[3]) * w; y += (b[4] * px + b[5] * py + b[6] * pz + b[7]) * w; z += (b[8] * px + b[9] * py + b[10] * pz + b[11]) * w;
                }
            }
        } else {
            x = m[0] * px + m[1] * py + m[2] * pz + m[3]; y = m[4] * px + m[5] * py + m[6] * pz + m[7]; z = m[8] * px + m[9] * py + m[10] * pz + m[11];
        }
        V &o = g_vb[j];
        if (g_ortho) { float zz = z + ORTHO_D; x = x * g_orthoK * zz / fx; y = (y - g_orthoY) * g_orthoK * zz / fy; z = zz; }
        o.x = x; o.y = y; o.z = z; o.u = mesh->uv[i * 2]; o.v = mesh->uv[i * 2 + 1];
        PV &q = g_pv[j];
        if (z < znear) { q.oc = 1; continue; }
        float iz = 1 / z, sx = cx + x * fx * iz, sy = cy - y * fy * iz;
        q.iz = iz; q.sx = sx; q.sy = sy;
        q.oc = (sx < 0 ? 2 : 0) | (sx > W ? 4 : 0) | (sy < 0 ? 8 : 0) | (sy > H ? 16 : 0);
    }
    g_tVtx += plat_seconds() - tv;
}

/* the triangles of one submesh, with indices into g_vb / g_pv */
static void tris(Material *m, const u16 *ix, int ntri)
{
    set_material(m, m && m->mode == MAT_PARTICLE ? 0 : g_cullSign);
    float tw = (float)(R.wmask + 1), th = (float)(R.hmask + 1);          /* the size drawn with (perhaps halved) */
    float su = m ? m->scale.x * tw : tw, sv = m ? m->scale.y * th : th, ou = m ? m->offset.x * tw : 0, ov = m ? m->offset.y * th : 0;
    int cull = R.cull;
    for (int k = 0; k < ntri; k++, ix += 3) {
        const PV &pa = g_pv[ix[0]], &pb = g_pv[ix[1]], &pc = g_pv[ix[2]];
        if (pa.oc & pb.oc & pc.oc) continue;                       /* wholly outside one edge of the picture */
        if (!((pa.oc | pb.oc | pc.oc) & 1)) {                      /* in front of the near plane: projected already */
            float cr = (pb.sx - pa.sx) * (pc.sy - pa.sy) - (pc.sx - pa.sx) * (pb.sy - pa.sy);
            if (cull && cr * cull < 0) continue;
            const V &va = g_vb[ix[0]], &vb = g_vb[ix[1]], &vc = g_vb[ix[2]];
            S sa, sb, sc;
            sa.sx = pa.sx; sa.sy = pa.sy; sa.iz = pa.iz; sa.u = va.u * su + ou; sa.v = va.v * sv + ov;
            sb.sx = pb.sx; sb.sy = pb.sy; sb.iz = pb.iz; sb.u = vb.u * su + ou; sb.v = vb.v * sv + ov;
            sc.sx = pc.sx; sc.sy = pc.sy; sc.iz = pc.iz; sc.u = vc.u * su + ou; sc.v = vc.v * sv + ov;
            g_rstat_tris++;
            raster(&sa, &sb, &sc);
            continue;
        }
        V a = g_vb[ix[0]], b = g_vb[ix[1]], c = g_vb[ix[2]];
        a.u = a.u * su + ou; a.v = a.v * sv + ov; b.u = b.u * su + ou; b.v = b.v * sv + ov; c.u = c.u * su + ou; c.v = c.v * sv + ov;
        tri(a, b, c);
    }
}

#ifdef ENG_FIXED
/* ---------------- integer path (ENG_FIXED: the engine copy for phones without a VFP unit) ----------------
   There every float operation is a call into dfpaeabi.dll (~45 cycles, a divide ~140), so the per vertex,
   per triangle, per row and per block work is done here in integers. Formats: screen x, y 24.8; z the depth
   buffer value (as the float path: ZSCALE * znear / z, << 8); u, v texels 16.16, wrapping (only taken modulo
   the texture size). Clipped triangles and sprites still take the float path (tri, raster). */
typedef long long s64x; typedef unsigned long long u64x;
/* 64-bit shifts by a variable amount in 32-bit pieces: GCCE would call __aeabi_lasr / llsl, in a DLL on Symbian */
static inline s64x sar64(s64x v, int s)
{
    if (s <= 0) return v; if (s > 62) return v < 0 ? -1 : 0;
    int hi = (int)(v >> 32); u32 lo = (u32)v;
    if (s >= 32) return (s64x)(hi >> (s - 32));
    return (s64x)(((u64x)(u32)(hi >> s) << 32) | (u64x)((lo >> s) | ((u32)hi << (32 - s))));
}
static inline u64x shr64u(u64x v, int s)
{
    if (s <= 0) return v; if (s > 63) return 0;
    u32 hi = (u32)(v >> 32), lo = (u32)v;
    if (s >= 32) return hi >> (s - 32);
    return ((u64x)(hi >> s) << 32) | (lo >> s) | (hi << (32 - s));
}
static inline s64x shl64(s64x v, int s)
{
    if (s <= 0) return v; if (s > 62) s = 62;
    u32 hi = (u32)(v >> 32), lo = (u32)v;
    if (s >= 32) return (s64x)((u64x)(lo << (s - 32)) << 32);
    return (s64x)(((u64x)((hi << s) | (lo >> (32 - s))) << 32) | (u64x)(lo << s));
}
static u32 g_rtab[256];
static void rtab_init(void)
{
    for (int i = 0; i < 256; i++) {         /* 2^40 / (513 + 2i), by long division (no 64-bit divide helper) */
        u32 d = 513 + 2 * i, q = 0; u64x r = 0;
        for (int b = 40; b >= 0; b--) { r = (r << 1) | (b == 40 ? 1 : 0); q <<= 1; if (r >= d) { r -= d; q |= 1; } }
        g_rtab[i] = q;
    }
}
static inline int clz32(u32 x) { return __builtin_clz(x); }
/* 1/d = Y / 2^sh, Y in (2^30, 2^31], about 20 bits right; d > 0 */
static inline u32 recip(u32 d, int &sh)
{
    int n = clz32(d); u32 m = d << n;
    u32 y = g_rtab[(m >> 23) & 255];
    u32 p = (u32)(((u64x)m * y) >> 32);
    y = (u32)(((u64x)y * (0x80000000u - p)) >> 30);
    sh = 62 - n; return y;
}
/* (a * y) >> s, a reduced to 31 bits first; the result clamped to int */
static inline int mshr(s64x a, u32 y, int s)
{
    u64x u = (u64x)(a < 0 ? -a : a);
    u32 hi = (u32)(u >> 32);
    if (hi) { int k = 33 - clz32(hi); a = sar64(a, k); s -= k; }
    else if ((u32)u >> 31) { a >>= 1; s -= 1; }
    s64x r = (s64x)(int)a * y;
    if (s >= 0) r = sar64(r, s);
    else { int l = -s; if (l > 30) l = 30; r = shl64(r, l); }
    if (r > 0x7fffffff) return 0x7fffffff; if (r < -0x7fffffff) return -0x7fffffff;
    return (int)r;
}
static inline int clamp31(s64x v) { return v > 0x7fffffff ? 0x7fffffff : v < -0x7fffffff ? -0x7fffffff : (int)v; }
static inline int bitlen(u32 x) { return x ? 32 - clz32(x) : 0; }
/* g_rcp16 (65536 / k) is declared at the top */

struct SF { int x, y, z, u, v; };
struct PVF { int x, y, z, oc; };          /* projected vertex: 24.8 screen, depth value, outcodes as PV */
struct VI { int x, y, z; };               /* view space 16.16 */
static PVF *g_pvf; static VI *g_vbi; static int g_vbfcap;
static int g_affI = 2;

/* a row with perspective: exact texel position every 2^lb pixels. Z4: depth << 4; P, Q: (u - ua) * z >> zs */
static void span_pf(u16 *f, u16 *zz, int n, int Z4, int P, int Q, int dZ4, int dP, int dQ, int ua, int va, int zs, int lb)
{
    PxFn fn = R.px; int sh = R.tsh;
    int s; u32 y = recip(Z4 > 0 ? Z4 : 1, s); s -= zs + 4;
    int U = (int)((u32)ua + (u32)mshr(P, y, s)), Vv = (int)((u32)va + (u32)mshr(Q, y, s));
    int dZ = dZ4 >> 4;
    int L = 1 << lb;
    while (n > 0) {
        int k = n > L ? L : n;
        int Z42 = clamp31((s64x)Z4 + (s64x)dZ4 * k), P2 = clamp31((s64x)P + (s64x)dP * k), Q2 = clamp31((s64x)Q + (s64x)dQ * k);
        y = recip(Z42 > 0 ? Z42 : 1, s); s -= zs + 4; ST(g_st_blocks++);
        int U2 = (int)((u32)ua + (u32)mshr(P2, y, s)), V2 = (int)((u32)va + (u32)mshr(Q2, y, s));
        int dU, dV;
        int eu = (int)((u32)U2 - (u32)U), ev = (int)((u32)V2 - (u32)Vv);
        if (k == L) { dU = eu >> lb; dV = ev >> lb; }
        else { dU = (int)(((s64x)eu * g_rcp16[k]) >> 16); dV = (int)(((s64x)ev * g_rcp16[k]) >> 16); }
        fn(f, zz, k, (u32)U << sh, (u32)Vv << sh, (u32)dU << sh, (u32)dV << sh, Z4 >> 4, dZ);
        f += k; zz += k; n -= k;
        U = U2; Vv = V2; Z4 = Z42; P = P2; Q = Q2;
    }
}

static void rasterf(const SF *a, const SF *b, const SF *c)
{
    if (a->y > b->y) { const SF *t = a; a = b; b = t; }
    if (b->y > c->y) { const SF *t = b; b = c; c = t; }
    if (a->y > b->y) { const SF *t = a; a = b; b = t; }
    int d1x = b->x - a->x, d1y = b->y - a->y, d2x = c->x - a->x, d2y = c->y - a->y;
    s64x det = (s64x)d1x * d2y - (s64x)d2x * d1y;          /* 16 fraction bits */
    if (det > -655 && det < 655) return;
    int H = R.h, W = R.w;
    int y0 = (a->y + 127) >> 8, y1 = (b->y + 127) >> 8, y2 = (c->y + 127) >> 8;
    if (y0 < 0) y0 = 0; if (y2 > H) y2 = H;
    if (y1 < y0) y1 = y0; if (y1 > y2) y1 = y2;
    if (y0 >= y2) return;
    /* 1/|det| */
    u64x ad = (u64x)(det < 0 ? -det : det); int k = 0;
    if (ad >> 32) { k = 32 - clz32((u32)(ad >> 32)); ad = shr64u(ad, k); }
    int dsh; u32 dy = recip((u32)ad, dsh); dsh += k;
    bool neg = det < 0;
#define GRAD(e1, e2, p, q, s) (neg ? -mshr((s64x)(e1) * (p) - (s64x)(e2) * (q), dy, (s)) : mshr((s64x)(e1) * (p) - (s64x)(e2) * (q), dy, (s)))
    /* perspective or not, as the float path */
    int zmn = a->z, zmx = a->z;
    if (b->z < zmn) zmn = b->z; if (b->z > zmx) zmx = b->z; if (c->z < zmn) zmn = c->z; if (c->z > zmx) zmx = c->z;
    if (zmn < 1) zmn = 1;
    int mnx = a->x, mxx = a->x;
    if (b->x < mnx) mnx = b->x; if (b->x > mxx) mxx = b->x; if (c->x < mnx) mnx = c->x; if (c->x > mxx) mxx = c->x;
    int dim = (mxx - mnx) >> 8; if ((d2y >> 8) > dim) dim = d2y >> 8;
    s64x dz = zmx - zmn, lim = (s64x)g_affI * zmn * (dim + 1);
    bool aff = (s64x)dim * dim * dz <= lim;
    int lb = 4096 * dz <= lim ? 6 : 1024 * dz <= lim ? 5 : 4;
    /* depth with 4 more bits */
    int e1 = (b->z - a->z) << 4, e2 = (c->z - a->z) << 4;
    int dZx = GRAD(e1, e2, d2y, d1y, dsh - 8), dZy = GRAD(e2, e1, d1x, d2x, dsh - 8);
    int dUx, dUy, dVx, dVy, ua = a->u, va = a->v, zs = 0;
    if (aff) {
        int u1 = (int)((u32)b->u - (u32)a->u), u2 = (int)((u32)c->u - (u32)a->u), v1 = (int)((u32)b->v - (u32)a->v), v2 = (int)((u32)c->v - (u32)a->v);
        dUx = GRAD(u1, u2, d2y, d1y, dsh - 8); dUy = GRAD(u2, u1, d1x, d2x, dsh - 8);
        dVx = GRAD(v1, v2, d2y, d1y, dsh - 8); dVy = GRAD(v2, v1, d1x, d2x, dsh - 8);
    } else {
        int u1 = (int)((u32)b->u - (u32)a->u), u2 = (int)((u32)c->u - (u32)a->u), v1 = (int)((u32)b->v - (u32)a->v), v2 = (int)((u32)c->v - (u32)a->v);
        u32 m = 0; int t;
        t = u1 < 0 ? -u1 : u1; if ((u32)t > m) m = t; t = u2 < 0 ? -u2 : u2; if ((u32)t > m) m = t;
        t = v1 < 0 ? -v1 : v1; if ((u32)t > m) m = t; t = v2 < 0 ? -v2 : v2; if ((u32)t > m) m = t;
        zs = bitlen(m) + bitlen((u32)zmx) - 29; if (zs < 0) zs = 0;
        int pb = (int)sar64((s64x)u1 * b->z, zs), pc = (int)sar64((s64x)u2 * c->z, zs);
        int qb = (int)sar64((s64x)v1 * b->z, zs), qc = (int)sar64((s64x)v2 * c->z, zs);
        dUx = GRAD(pb, pc, d2y, d1y, dsh - 8); dUy = GRAD(pc, pb, d1x, d2x, dsh - 8);
        dVx = GRAD(qb, qc, d2y, d1y, dsh - 8); dVy = GRAD(qc, qb, d1x, d2x, dsh - 8);
    }
#undef GRAD
    /* edges: x 16.16 per pixel row */
    int sl = 0, s1 = 0, s2 = 0, sh;
    if (d2y > 0) { u32 r = recip((u32)d2y, sh); sl = mshr((s64x)d2x << 16, r, sh); }
    if (d1y > 0) { u32 r = recip((u32)d1y, sh); s1 = mshr((s64x)d1x << 16, r, sh); }
    if (c->y - b->y > 0) { u32 r = recip((u32)(c->y - b->y), sh); s2 = mshr((s64x)(c->x - b->x) << 16, r, sh); }
    bool longLeft = det > 0;
    int psh = R.tsh; PxFn fn = R.px;
    u32 dU = (u32)dUx << psh, dV = (u32)dVx << psh;
    int dZ = dZx >> 4;
    u16 *fbr = R.fb + y0 * W, *zbr = g_zb + y0 * W;
    for (int y = y0; y < y2; y++, fbr += W, zbr += W) {
        int yc = y * 256 + 128;
        s64x xl = ((s64x)a->x << 8) + (((s64x)sl * (yc - a->y)) >> 8);
        s64x xs = y < y1 ? ((s64x)a->x << 8) + (((s64x)s1 * (yc - a->y)) >> 8) : ((s64x)b->x << 8) + (((s64x)s2 * (yc - b->y)) >> 8);
        s64x L = longLeft ? xl : xs, Rr = longLeft ? xs : xl;
        s64x X0 = (L + 32767) >> 16, X1 = (Rr + 32767) >> 16;
        if (X0 < 0) X0 = 0; if (X1 > W) X1 = W;
        if (X0 >= X1) continue;
        int x0 = (int)X0, x1 = (int)X1;
        int ex = x0 * 256 + 128 - a->x, ey = yc - a->y;
        int Z4 = (a->z << 4) + (int)(((s64x)dZx * ex + (s64x)dZy * ey) >> 8);
        g_rstat_px += x1 - x0;
        ST(if (aff) g_st_arows++; else g_st_prows++);
        if (aff) {
            int U = (int)((u32)ua + (u32)(((s64x)dUx * ex + (s64x)dUy * ey) >> 8)), Vv = (int)((u32)va + (u32)(((s64x)dVx * ex + (s64x)dVy * ey) >> 8));
            fn(fbr + x0, zbr + x0, x1 - x0, (u32)U << psh, (u32)Vv << psh, dU, dV, Z4 >> 4, dZ);
        } else {
            int P = (int)(((s64x)dUx * ex + (s64x)dUy * ey) >> 8), Q = (int)(((s64x)dVx * ex + (s64x)dVy * ey) >> 8);
            span_pf(fbr + x0, zbr + x0, x1 - x0, Z4, P, Q, dZx, dUx, dVx, ua, va, zs, lb);
        }
    }
}

/* integer copies of a mesh's positions (2^ps), uv (16.16) and weights (1.15) */
struct MeshFx { Mesh *mesh; int ps; int *pos; int *uv; s16 *w; };
static List<MeshFx *> g_mfx;
static MeshFx *mesh_fx(Mesh *mesh)
{
    static MeshFx *last;
    if (last && last->mesh == mesh) return last;
    for (int i = 0; i < g_mfx.n; i++) if (g_mfx[i]->mesh == mesh) return last = g_mfx[i];
    MeshFx *f = (MeshFx *)xalloc(sizeof(MeshFx)); f->mesh = mesh; g_mfx.Add(f);
    float mx = 1e-6f; for (int i = 0; i < mesh->nv * 3; i++) { float a = fabsf(mesh->pos[i]); if (a > mx) mx = a; }
    int ps = 20; while (ps > 0 && mx * (float)(1 << ps) > 1048576.0f) ps--;
    f->ps = ps; float k = (float)(1 << ps);
    f->pos = (int *)xalloc(sizeof(int) * mesh->nv * 3);
    for (int i = 0; i < mesh->nv * 3; i++) f->pos[i] = (int)floorf(mesh->pos[i] * k + 0.5f);
    f->uv = (int *)xalloc(sizeof(int) * mesh->nv * 2);
    for (int i = 0; i < mesh->nv * 2; i++) { float u = mesh->uv[i]; if (u > 30000.0f) u = 30000.0f; if (u < -30000.0f) u = -30000.0f; f->uv[i] = (int)floorf(u * 65536.0f + 0.5f); }
    if (mesh->nskin) {
        f->w = (s16 *)xalloc(sizeof(s16) * mesh->nv * 4);
        for (int i = 0; i < mesh->nv && i < mesh->nskin; i++) for (int j = 0; j < 4; j++) f->w[i * 4 + j] = (s16)(int)floorf(mesh->skin[i].w[j] * 32767.0f + 0.5f);
    }
    return last = f;
}
static void mfx_free(void) { for (int i = 0; i < g_mfx.n; i++) { xfree(g_mfx[i]->pos); xfree(g_mfx[i]->uv); xfree(g_mfx[i]->w); xfree(g_mfx[i]); } g_mfx.Clear(); mesh_fx(0); }

/* a matrix 3x4 in integers: rotation part 2^ms, translation 16.16; applied to positions 2^ps gives 16.16 */
struct MFx { int m[9]; s64x t[3]; int s; };
static void mat_fx(const float *m, int ps, MFx &o)
{
    float mx = 1e-6f; for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) { float a = fabsf(m[r * 4 + c]); if (a > mx) mx = a; }
    int ms = 24; while (ms > 0 && mx * (float)(1 << ms) > 1048576.0f) ms--;
    float k = (float)(1 << ms);
    for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) o.m[r * 3 + c] = (int)(m[r * 4 + c] * k);
    o.s = ms + ps - 16;                     /* sum >> s = 16.16 */
    for (int r = 0; r < 3; r++) {
        float t = m[r * 4 + 3]; if (t > 30000.0f) t = 30000.0f; if (t < -30000.0f) t = -30000.0f;
        s64x t16 = (int)(t * 65536.0f);
        o.t[r] = o.s >= 0 ? shl64(t16, o.s) : sar64(t16, -o.s);
    }
}
static inline int mfx_sh(s64x v, int s) { return (int)(s >= 0 ? sar64(v, s) : shl64(v, -s)); }

static void vb_reserve_fx(int n)
{
    if (n <= g_vbfcap) return;
    xfree(g_pvf); xfree(g_vbi); g_vbfcap = n + 256; g_pvf = (PVF *)xalloc(sizeof(PVF) * g_vbfcap); g_vbi = (VI *)xalloc(sizeof(VI) * g_vbfcap);
}

static void xform_fx(Mesh *mesh, const Matrix4x4 *mv, const Matrix4x4 *bonem, int nbone, const u16 *vmap, int n)
{
    double tv = plat_seconds(); ST(g_st_verts += n);
    vb_reserve_fx(n);
    MeshFx *mf = mesh_fx(mesh);
    static MFx bm[64]; MFx one;
    if (bonem) for (int k = 0; k < nbone; k++) mat_fx(&bonem[k].m[0][0], mf->ps, bm[k]);
    else mat_fx(&mv->m[0][0], mf->ps, one);
    int zn = (int)(R.znear * 65536.0f);
    u32 zk = (u32)R.zk;                    /* < 2^31 while znear < 129 */
    int fx8 = (int)(R.fx * 256.0f), fy8 = (int)(R.fy * 256.0f), cx8 = (int)(R.cx * 256.0f), cy8 = (int)(R.cy * 256.0f), W8 = R.w << 8, H8 = R.h << 8;
    for (int j = 0; j < n; j++) {
        int i = vmap ? vmap[j] : j;
        const int *p = mf->pos + i * 3; int px = p[0], py = p[1], pz = p[2], x, y, z;
        if (bonem) {
            const BoneWeight &bw = mesh->skin[i]; const s16 *w = mf->w + i * 4;
            const MFx *b = &bm[bw.b[0] < nbone ? bw.b[0] : 0];
            if (w[0] >= 32735) {
                x = mfx_sh((s64x)b->m[0] * px + (s64x)b->m[1] * py + (s64x)b->m[2] * pz + b->t[0], b->s);
                y = mfx_sh((s64x)b->m[3] * px + (s64x)b->m[4] * py + (s64x)b->m[5] * pz + b->t[1], b->s);
                z = mfx_sh((s64x)b->m[6] * px + (s64x)b->m[7] * py + (s64x)b->m[8] * pz + b->t[2], b->s);
            } else {
                s64x sx = 0, sy = 0, sz = 0;
                for (int k = 0; k < 4; k++) {
                    int ww = w[k]; if (ww <= 0) continue;
                    b = &bm[bw.b[k] < nbone ? bw.b[k] : 0];
                    sx += (s64x)mfx_sh((s64x)b->m[0] * px + (s64x)b->m[1] * py + (s64x)b->m[2] * pz + b->t[0], b->s) * ww;
                    sy += (s64x)mfx_sh((s64x)b->m[3] * px + (s64x)b->m[4] * py + (s64x)b->m[5] * pz + b->t[1], b->s) * ww;
                    sz += (s64x)mfx_sh((s64x)b->m[6] * px + (s64x)b->m[7] * py + (s64x)b->m[8] * pz + b->t[2], b->s) * ww;
                }
                x = (int)(sx >> 15); y = (int)(sy >> 15); z = (int)(sz >> 15);
            }
        } else {
            const MFx *b = &one;
            x = mfx_sh((s64x)b->m[0] * px + (s64x)b->m[1] * py + (s64x)b->m[2] * pz + b->t[0], b->s);
            y = mfx_sh((s64x)b->m[3] * px + (s64x)b->m[4] * py + (s64x)b->m[5] * pz + b->t[1], b->s);
            z = mfx_sh((s64x)b->m[6] * px + (s64x)b->m[7] * py + (s64x)b->m[8] * pz + b->t[2], b->s);
        }
        VI &o = g_vbi[j]; o.x = x; o.y = y; o.z = z;
        PVF &q = g_pvf[j];
        if (z < zn) { q.oc = 1; continue; }
        int sh; u32 r = recip((u32)z, sh);             /* 1/z16 = r / 2^sh */
        q.z = (int)shr64u((u64x)zk * r, sh - 16);      /* zk / z */
        int tx = (int)(((s64x)x * fx8) >> 16), ty = (int)(((s64x)y * fy8) >> 16);   /* x * fx, 24.8 */
        s64x sx = cx8 + sar64((s64x)tx * r, sh - 16), sy = cy8 - sar64((s64x)ty * r, sh - 16);
        if (sx > (1 << 29)) sx = 1 << 29; if (sx < -(1 << 29)) sx = -(1 << 29);
        if (sy > (1 << 29)) sy = 1 << 29; if (sy < -(1 << 29)) sy = -(1 << 29);
        q.x = (int)sx; q.y = (int)sy;
        q.oc = (sx < 0 ? 2 : 0) | (sx > W8 ? 4 : 0) | (sy < 0 ? 8 : 0) | (sy > H8 ? 16 : 0);
    }
    g_tVtx += plat_seconds() - tv;
}

static void tris_fx(Mesh *mesh, const u16 *vmap, Material *m, const u16 *ix, int ntri)
{
    set_material(m, m && m->mode == MAT_PARTICLE ? 0 : g_cullSign);
    MeshFx *mf = mesh_fx(mesh);
    float tw = (float)(R.wmask + 1), th = (float)(R.hmask + 1);
    float su = m ? m->scale.x * tw : tw, sv = m ? m->scale.y * th : th, ou = m ? m->offset.x * tw : 0, ov = m ? m->offset.y * th : 0;
    /* u16 = uv16 * su + ou16: su as 2^ss */
    int ss = 14; float mxs = fabsf(su) > fabsf(sv) ? fabsf(su) : fabsf(sv); while (ss > 0 && mxs * (float)(1 << ss) > 1073741824.0f) ss--;
    int SU = (int)(su * (float)(1 << ss)), SV = (int)(sv * (float)(1 << ss));
    int OU = (int)(fmodf(ou, tw) * 65536.0f), OV = (int)(fmodf(ov, th) * 65536.0f);
    int cull = R.cull;
    for (int k = 0; k < ntri; k++, ix += 3) {
        const PVF &pa = g_pvf[ix[0]], &pb = g_pvf[ix[1]], &pc = g_pvf[ix[2]];
        if (pa.oc & pb.oc & pc.oc) continue;
        int ia = vmap ? vmap[ix[0]] : ix[0], ib = vmap ? vmap[ix[1]] : ix[1], ic = vmap ? vmap[ix[2]] : ix[2];
        if (!((pa.oc | pb.oc | pc.oc) & 1)) {
            s64x cr = (s64x)(pb.x - pa.x) * (pc.y - pa.y) - (s64x)(pc.x - pa.x) * (pb.y - pa.y);
            if (cull && (cull > 0 ? cr < 0 : cr > 0)) continue;
            SF s[3]; const PVF *pp[3] = { &pa, &pb, &pc }; int ii[3] = { ia, ib, ic };
            for (int q = 0; q < 3; q++) {
                s[q].x = pp[q]->x; s[q].y = pp[q]->y; s[q].z = pp[q]->z;
                s[q].u = (int)((u32)sar64((s64x)mf->uv[ii[q] * 2] * SU, ss) + (u32)OU);
                s[q].v = (int)((u32)sar64((s64x)mf->uv[ii[q] * 2 + 1] * SV, ss) + (u32)OV);
            }
            g_rstat_tris++;
            rasterf(&s[0], &s[1], &s[2]);
            continue;
        }
        /* across the near plane: the float path */
        V vv[3]; const u16 *jj = ix; int ii[3] = { ia, ib, ic };
        for (int q = 0; q < 3; q++) {
            const VI &w = g_vbi[jj[q]];
            vv[q].x = w.x * (1.0f / 65536); vv[q].y = w.y * (1.0f / 65536); vv[q].z = w.z * (1.0f / 65536);
            vv[q].u = mesh->uv[ii[q] * 2] * su + ou; vv[q].v = mesh->uv[ii[q] * 2 + 1] * sv + ov;
        }
        tri(vv[0], vv[1], vv[2]);
    }
}
#endif

static inline Material *sub_mat(List<Material *> &mats, int s) { return mats.n ? mats[s < mats.n ? s : mats.n - 1] : 0; }
static inline int mat_pass(Material *m) { return m ? (m->mode >= MAT_PARTICLE ? 1 : 0) : 0; }

static void draw_mesh(Mesh *mesh, const Matrix4x4 *mv, const Matrix4x4 *bonem, List<Material *> &mats, int pass, float scale)
{
    bool any = false;
    for (int s = 0; s < mesh->nsub; s++) if (mat_pass(sub_mat(mats, s)) == pass) any = true;
    if (!any) return;
    if (!bonem && !g_ortho && mesh->nv >= CHUNK_MIN_VERTS) {
        Chunks *cs = chunks_of(mesh);
        /* chunks in view, near to far */
        static List<Item2> order; order.Clear();
        for (int c = 0; c < cs->n; c++) {
            Chunk &ch = cs->ch[c];
            if (!visible(*mv, ch.c, ch.r * scale)) continue;
            Item2 it; it.i = c; it.z = mv->MultiplyPoint3x4(ch.c).z;
            int k = order.n; order.Add(it);
            if (pass == 0) while (k > 0 && order[k - 1].z > it.z) { order[k] = order[k - 1]; k--; }
            else while (k > 0 && order[k - 1].z < it.z) { order[k] = order[k - 1]; k--; }
            order[k] = it;
        }
        for (int o = 0; o < order.n; o++) {
            Chunk &ch = cs->ch[order[o].i]; ST(g_st_chunks++);
#ifdef ENG_FIXED
            xform_fx(mesh, mv, 0, 0, ch.vmap, ch.nv);
            for (int s = 0; s < mesh->nsub; s++) {
                Material *m = sub_mat(mats, s);
                if (mat_pass(m) == pass && ch.ntri[s]) tris_fx(mesh, ch.vmap, m, ch.idx[s], ch.ntri[s]);
            }
            continue;
#endif
            vb_reserve(ch.nv);
            xform(mesh, mv, 0, ch.vmap, ch.nv);
            for (int s = 0; s < mesh->nsub; s++) {
                Material *m = sub_mat(mats, s);
                if (mat_pass(m) == pass && ch.ntri[s]) tris(m, ch.idx[s], ch.ntri[s]);
            }
        }
        return;
    }
#ifdef ENG_FIXED
    if (!g_ortho) {
        xform_fx(mesh, mv, bonem, g_nbone, 0, mesh->nv);
        for (int s = 0; s < mesh->nsub; s++) {
            Material *m = sub_mat(mats, s);
            if (mat_pass(m) == pass) tris_fx(mesh, 0, m, mesh->sub[s].idx, mesh->sub[s].ntri);
        }
        return;
    }
#endif
    vb_reserve(mesh->nv);
    xform(mesh, mv, bonem, 0, mesh->nv);
    for (int s = 0; s < mesh->nsub; s++) {
        Material *m = sub_mat(mats, s);
        if (mat_pass(m) == pass) tris(m, mesh->sub[s].idx, mesh->sub[s].ntri);
    }
}

static List<Item> g_trans, g_opaque;

static void draw_renderer(Renderer *r, int pass)
{
    g_crumb = 30 + pass; g_crumbObj = r->gameObject ? r->gameObject->name : 0;
    if (r->cid == CID_MeshRenderer) {
        MeshFilter *mf = (MeshFilter *)r->gameObject->GetComponent("MeshFilter");
        if (!mf || !mf->mesh) return;
        Mesh *mesh = mf->mesh;
        Matrix4x4 w = r->transform()->localToWorldMatrix();
        Matrix4x4 mv = g_view * w;
        Vector3 sc = r->transform()->lossyScale();
        float smax = Mathf::Max(Mathf::Abs(sc.x), Mathf::Max(Mathf::Abs(sc.y), Mathf::Abs(sc.z)));
        r->isVisible = visible(mv, mesh->center, mesh->extent.magnitude() * smax);
        if (!r->isVisible) return;
        draw_mesh(mesh, &mv, 0, r->materials, pass, smax);
    } else {
        SkinnedMeshRenderer *s = (SkinnedMeshRenderer *)r;
        Mesh *mesh = s->sharedMesh;
        if (!mesh || !mesh->nskin) return;
        static Matrix4x4 bm[64];
        int nb = s->bones.n < 64 ? s->bones.n : 64;
        if (nb > mesh->nbind) nb = mesh->nbind;
        if (nb > 0) {
            Vector3 mid = s->bones[0] ? s->bones[0]->position() : Vector3();
            r->isVisible = visible(g_view, mid, 3.0f);
            if (!r->isVisible) return;
        }
        for (int k = 0; k < nb; k++) {
            Transform *t = s->bones[k];
            bm[k] = g_view * ((t ? t->localToWorldMatrix() : Matrix4x4::identity()) * mesh->bind[k]);
        }
        g_nbone = nb > 0 ? nb : 1;
        draw_mesh(mesh, 0, bm, r->materials, pass, 1);
    }
}

static void clear(Camera *cam)
{
    if (cam->clearFlags == 1 || cam->clearFlags == 2) {
        Color c = cam->backgroundColor;
        u16 v = (u16)((((int)(c.r * 255) >> 3) << 11) | (((int)(c.g * 255) >> 2) << 5) | ((int)(c.b * 255) >> 3));
        u32 vv = v | ((u32)v << 16); u32 *p = (u32 *)R.fb;
        for (int i = 0, n = R.w * R.h / 2; i < n; i++) p[i] = vv;
    }
    if (cam->clearFlags != 4) memset(g_zb, 0, R.w * R.h * 2);
}

/* the smaller 3D picture stretched to the screen (nearest pixel), and back for a camera that draws over an earlier one */
static void scale_up(void)
{
    static int xmap[SCREEN_W]; static int mw;
    if (mw != g_r3w) { mw = g_r3w; for (int x = 0; x < SCREEN_W; x++) xmap[x] = (x * g_r3w + g_r3w / 2) / SCREEN_W; }
    int last = -1;
    for (int y = 0; y < SCREEN_H; y++) {
        int sy = (y * g_r3h + g_r3h / 2) / SCREEN_H; u16 *d = g_fb + y * SCREEN_W;
        if (sy == last) { memcpy(d, d - SCREEN_W, SCREEN_W * 2); continue; }
        last = sy; const u16 *s = g_fb3 + sy * g_r3w;
        for (int x = 0; x < SCREEN_W; x += 4) { d[x] = s[xmap[x]]; d[x + 1] = s[xmap[x + 1]]; d[x + 2] = s[xmap[x + 2]]; d[x + 3] = s[xmap[x + 3]]; }
    }
}
static void scale_down(void)
{
    for (int y = 0; y < g_r3h; y++) { const u16 *s = g_fb + (y * SCREEN_H / g_r3h) * SCREEN_W; u16 *d = g_fb3 + y * g_r3w; for (int x = 0; x < g_r3w; x++) d[x] = s[x * SCREEN_W / g_r3w]; }
}

void render_frame(void)
{
    g_crumb = 29; g_crumbObj = 0;
    render_init();
    g_rstat_tris = g_rstat_px = 0; ST(g_st_verts = g_st_blocks = g_st_arows = g_st_prows = g_st_chunks = 0);
    /* cameras by depth */
    List<Camera *> cams;
    for (int i = 0; i < Camera::all.n; i++) {
        Camera *c = Camera::all[i];
        if (!c->enabled || !c->gameObject->activeSelf) continue;
        int k = 0; while (k < cams.n && cams[k]->depth <= c->depth) k++;
        cams.Insert(k, c);
    }
    if (!cams.n) memset(g_fb, 0, SCREEN_W * SCREEN_H * 2);
    bool small = false;                   /* g_fb3 holds a picture not yet on the screen */
    for (int ci = 0; ci < cams.n; ci++) {
        Camera *cam = cams[ci];
        bool low = !cam->orthographic && g_r3w < SCREEN_W && g_fb3;
        if (low) {
            R.fb = g_fb3; R.w = g_r3w; R.h = g_r3h;
            if (!small && cam->clearFlags != 1 && cam->clearFlags != 2) scale_down();
            small = true;
        } else {
            if (small) { scale_up(); small = false; }
            R.fb = g_fb; R.w = SCREEN_W; R.h = SCREEN_H;
        }
        clear(cam);
        Transform *ct = cam->transform();
        g_view = ct->localToWorldMatrix().inverseAffine();
        /* no scale in the view */
        g_view = Matrix4x4::TRS(Vector3(), ct->rotation(), Vector3(1, 1, 1)).inverseAffine() * Matrix4x4::TRS(-ct->position(), Quaternion(), Vector3(1, 1, 1));
        g_ortho = cam->orthographic;
        if (g_ortho) {
            /* the page is 2 * orthographicSize high and 2/3 of that wide (320 x 480) */
            R.fy = R.fx = 1; R.znear = ORTHO_D + cam->nearClipPlane;
            float os = cam->orthographicSize;
            if (g_orthoZoom) { g_orthoK = (SCREEN_W * 0.5f) / (os * 2.0f / 3.0f); g_orthoY = -g_orthoPan * (os - (SCREEN_H * 0.5f) / g_orthoK); }
            else { g_orthoK = (SCREEN_H * 0.5f) / os; g_orthoY = 0; }
        } else {
            R.fy = (R.h * 0.5f) / (tanf(cam->fieldOfView * 0.5f * DEG2RAD) * g_fovScale); R.fx = R.fy * (R.w * (float)SCREEN_H) / (R.h * (float)SCREEN_W);
            R.znear = cam->nearClipPlane;
        }
        R.cx = R.w * 0.5f; R.cy = R.h * 0.5f; R.zk = ZSCALE * R.znear * 256.0f;
        g_trans.Clear(); g_opaque.Clear();
        for (int i = 0; i < g_renderers.n; i++) {
            Renderer *r = g_renderers[i];
            if (!r->enabled || !r->gameObject->activeSelf || !(cam->cullingMask & (1u << r->gameObject->layer))) continue;
            bool tr = false, op = false;
            for (int m = 0; m < r->materials.n; m++) { if (r->materials[m] && r->materials[m]->mode >= MAT_PARTICLE) tr = true; else op = true; }
            if (!r->materials.n) op = true;
            Item it; it.r = r; it.z = g_view.MultiplyPoint3x4(r->transform()->position()).z;
            if (op) g_opaque.Add(it);
            if (tr) g_trans.Add(it);
        }
        static int stamp; if (++stamp <= 0) stamp = 1; g_lwStamp = stamp;   /* world matrices kept until the drawing ends */
        /* opaque ones near to far: what is hidden costs only the depth test */
        for (int i = 1; i < g_opaque.n; i++) { Item it = g_opaque[i]; int k = i - 1; while (k >= 0 && g_opaque[k].z > it.z) { g_opaque[k + 1] = g_opaque[k]; k--; } g_opaque[k + 1] = it; }
        for (int i = 0; i < g_opaque.n; i++) draw_renderer(g_opaque[i].r, 0);
        /* transparent ones back to front */
        for (int i = 1; i < g_trans.n; i++) { Item it = g_trans[i]; int k = i - 1; while (k >= 0 && g_trans[k].z < it.z) { g_trans[k + 1] = g_trans[k]; k--; } g_trans[k + 1] = it; }
        for (int i = 0; i < g_trans.n; i++) draw_renderer(g_trans[i].r, 1);
        g_lwStamp = 0;
        g_crumb = 33; g_crumbObj = 0;
        if (g_draw3d) g_draw3d(cam);
        if (g_ortho && !g_orthoZoom) {
            /* outside the portrait page */
            int w = (int)(cam->orthographicSize * 2.0f / 3.0f * g_orthoK + 0.5f);
            int l = SCREEN_W / 2 - w, r = SCREEN_W / 2 + w;
            if (l > 0 && g_sideArt) for (int y = 0; y < SCREEN_H; y++) { memcpy(g_fb + y * SCREEN_W, g_sideArt + y * SCREEN_W, l * 2); memcpy(g_fb + y * SCREEN_W + r, g_sideArt + y * SCREEN_W + r, (SCREEN_W - r) * 2); }
            else if (l > 0) { draw_fill(0, 0, l, SCREEN_H, 0); draw_fill(r, 0, SCREEN_W - r, SCREEN_H, 0); }
        }
    }
    g_crumb = 34; if (small) scale_up();
    R.fb = g_fb; R.w = SCREEN_W; R.h = SCREEN_H;
    g_ortho = false;
    g_crumb = 35; if (g_draw2d) g_draw2d();
}

/* a textured quad in world space, during g_draw3d (sprites of SpriteManager) */
void render_quad(const Vector3 *p, const Vector2 *uv, Material *m)
{
    V v[4];
    set_material(m, 0);
    float tw = (float)(R.wmask + 1), th = (float)(R.hmask + 1);
    for (int i = 0; i < 4; i++) {
        Vector3 w = g_view.MultiplyPoint3x4(p[i]);
        if (g_ortho) { float zz = w.z + ORTHO_D; v[i].x = w.x * g_orthoK * zz / R.fx; v[i].y = (w.y - g_orthoY) * g_orthoK * zz / R.fy; v[i].z = zz; }
        else { v[i].x = w.x; v[i].y = w.y; v[i].z = w.z; }
        v[i].u = uv[i].x * tw; v[i].v = uv[i].y * th;
    }
    tri(v[0], v[1], v[3]); tri(v[3], v[1], v[2]);
}

/* screen position (320x240, y down) of a world point seen by a camera; false if behind */
bool render_world_to_screen(Camera *cam, const Vector3 &p, float &sx, float &sy)
{
    Transform *ct = cam->transform();
    Vector3 l = ct->rotation().inverse() * (p - ct->position());
    if (cam->orthographic) {
        float os = cam->orthographicSize, k, oy = 0;
        if (g_orthoZoom) { k = (SCREEN_W * 0.5f) / (os * 2.0f / 3.0f); oy = -g_orthoPan * (os - (SCREEN_H * 0.5f) / k); }
        else k = (SCREEN_H * 0.5f) / os;
        sx = SCREEN_W * 0.5f + l.x * k; sy = SCREEN_H * 0.5f - (l.y - oy) * k;
        return true;
    }
    if (l.z < 0.01f) return false;
    float f = (SCREEN_H * 0.5f) / (tanf(cam->fieldOfView * 0.5f * DEG2RAD) * g_fovScale);
    sx = SCREEN_W * 0.5f + l.x * f / l.z; sy = SCREEN_H * 0.5f - l.y * f / l.z;
    return true;
}

/* ---------------- 2D ---------------- */
void draw_fill(int x, int y, int w, int h, u16 c, float alpha)
{
    int a = (int)(alpha * 32 + 0.5f);
    if (a <= 0) return;
    for (int j = y < 0 ? 0 : y; j < y + h && j < SCREEN_H; j++)
        for (int i = x < 0 ? 0 : x; i < x + w && i < SCREEN_W; i++) {
            u16 *p = g_fb + j * SCREEN_W + i;
            *p = a >= 32 ? c : blend565(c, *p, a);
        }
}

/* source rect in texels with y down from the top of the image (as the original sprite sheets are laid out) */
void draw_image(Texture2D *t, int sx, int sy, int sw, int sh, int dx, int dy, int dw, int dh, float alpha, u32 tint)
{
    if (!t || dw <= 0 || dh <= 0 || sw == 0 || sh == 0) return;
    int ga = (int)(alpha * 256); if (ga <= 0) return; if (ga > 256) ga = 256;
    int tr = (tint >> 16) & 255, tg = (tint >> 8) & 255, tb = tint & 255;
    bool tinted = (tint & 0xffffff) != 0xffffff;
    int x0 = dx < 0 ? 0 : dx, x1 = dx + dw > SCREEN_W ? SCREEN_W : dx + dw;
    int y0 = dy < 0 ? 0 : dy, y1 = dy + dh > SCREEN_H ? SCREEN_H : dy + dh;
    if (x0 >= x1 || y0 >= y1) return;
    int stepx = (sw << 16) / dw, stepy = (sh << 16) / dh;
    for (int y = y0; y < y1; y++) {
        int ty = sy + (((y - dy) * stepy + stepy / 2) >> 16);
        int row = t->height - 1 - ty;         /* textures are stored bottom row first */
        if (row < 0 || row >= t->height) continue;
        const u8 *src = t->pix + (row << t->wbits);
        u16 *d = g_fb + y * SCREEN_W;
        int fx = (x0 - dx) * stepx + stepx / 2;
        for (int x = x0; x < x1; x++, fx += stepx) {
            int tx = sx + (fx >> 16);
            if (tx < 0 || tx >= t->width) continue;
            int k = src[tx]; const u8 *c = t->pal + k * 4;
            int a = (c[3] * ga) >> 8;
            if (a < 8) continue;
            u16 col;
            if (tinted) col = (u16)((((c[0] * tr) >> 11) << 11) | (((c[1] * tg) >> 10) << 5) | ((c[2] * tb) >> 11));
            else col = t->pal565[k];
            d[x] = a >= 248 ? col : blend565(col, d[x], (a + 4) >> 3);
        }
    }
}
