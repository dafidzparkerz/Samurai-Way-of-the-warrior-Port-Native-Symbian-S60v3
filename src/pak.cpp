#include "pak.h"
#include "render.h"
#include "engine.h"

static List<Pak *> g_paks;

static const char *rd_str(const u8 *&p)
{
    int n; memcpy(&n, p, 4); p += 4;
    char *s = (char *)xalloc(n + 1); memcpy(s, p, n); s[n] = 0;
    p += (n + 3) & ~3;
    return s;
}
static int rd_i(const u8 *&p) { int v; memcpy(&v, p, 4); p += 4; return v; }
static float rd_f(const u8 *&p) { float v; memcpy(&v, p, 4); p += 4; return v; }
static Vector3 rd_v3(const u8 *&p) { float a = rd_f(p), b = rd_f(p); return Vector3(a, b, rd_f(p)); }

const char *FieldReader::str() { return rd_str(p); }

Pak *pak_get(const char *name)
{
    for (int i = 0; i < g_paks.n; i++) if (str_eq(g_paks[i]->name, name)) return g_paks[i];
    char fn[32]; fmt(fn, sizeof fn, "%s.pak", name);
    int size = 0; u8 *d = (u8 *)plat_load(fn, &size);
    if (!d || size < 12 || memcmp(d, "SMP1", 4)) { plat_log("pak %s missing", fn); return 0; }
    Pak *p = new Pak; memset(p, 0, sizeof *p);
    strncpy(p->name, name, 15); p->data = d; p->size = size;
    const u8 *q = d + 4;
    p->nobj = rd_i(q); p->next = rd_i(q);
    p->extname = (const char **)xalloc(sizeof(char *) * (p->next + 1));
    p->ext = (Pak **)xalloc(sizeof(Pak *) * (p->next + 1));
    for (int i = 0; i < p->next; i++) p->extname[i + 1] = rd_str(q);
    p->ent = (PakEntry *)q;
    p->cache = (Object **)xalloc(sizeof(Object *) * p->nobj);
    g_paks.Add(p);
    return p;
}

int Pak::find(u32 pid) const
{
    int lo = 0, hi = nobj - 1;
    while (lo <= hi) { int m = (lo + hi) >> 1; if (ent[m].pathID == pid) return m; if (ent[m].pathID < pid) lo = m + 1; else hi = m - 1; }
    return -1;
}

/* ---------------- assets ---------------- */
static int lg2(int v) { int n = 0; while ((1 << n) < v) n++; return n; }

static Object *load_asset(Pak *pk, int i)
{
    const PakEntry &e = pk->ent[i]; const u8 *p = pk->blob(i);
    Object *o = 0;
    switch (e.cls) {
    case CID_Texture2D: {
        Texture2D *t = new Texture2D; t->name = rd_str(p);
        t->width = rd_i(p); t->height = rd_i(p); t->alpha = rd_i(p);
        t->wbits = lg2(t->width); t->hbits = lg2(t->height);
        t->pal = p; p += 1024; t->pix = p;
        for (int k = 0; k < 256; k++) { const u8 *c = t->pal + k * 4; t->pal565[k] = (u16)(((c[0] >> 3) << 11) | ((c[1] >> 2) << 5) | (c[2] >> 3)); }
        o = t; break; }
    case CID_Mesh: {
        Mesh *m = new Mesh; m->name = rd_str(p);
        m->nv = rd_i(p); m->pos = (const float *)p; p += m->nv * 12; m->uv = (const float *)p; p += m->nv * 8;
        m->nsub = rd_i(p); m->sub = (SubMesh *)xalloc(sizeof(SubMesh) * (m->nsub ? m->nsub : 1));
        for (int k = 0; k < m->nsub; k++) { int n = rd_i(p); m->sub[k].ntri = n / 3; m->sub[k].idx = (const u16 *)p; p += (n * 2 + 3) & ~3; }
        m->nbind = rd_i(p); m->bind = (const Matrix4x4 *)p; p += m->nbind * 64;
        m->nskin = rd_i(p); m->skin = (const BoneWeight *)p; p += m->nskin * 20;
        m->center = rd_v3(p); m->extent = rd_v3(p); m->isVisible = true;
        o = m; break; }
    case CID_Material: {
        Material *m = new Material;
        m->mode = rd_i(p); int f = rd_i(p), pid = rd_i(p);
        m->scale.x = rd_f(p); m->scale.y = rd_f(p); m->offset.x = rd_f(p); m->offset.y = rd_f(p);
        m->color.r = rd_f(p); m->color.g = rd_f(p); m->color.b = rd_f(p); m->color.a = rd_f(p);
        m->cutoff = rd_f(p); m->name = rd_str(p);
        m->mainTexture = f >= 0 ? (Texture2D *)pk->asset(f, pid) : 0;
        o = m; break; }
    case CID_AnimationClip: {
        AnimationClip *c = new AnimationClip; c->name = rd_str(p);
        c->rate = rd_f(p); c->length = rd_f(p); c->wrap = rd_i(p); c->nframes = rd_i(p); c->ntracks = rd_i(p);
        c->tracks = (ClipTrack *)xalloc(sizeof(ClipTrack) * (c->ntracks ? c->ntracks : 1));
        for (int k = 0; k < c->ntracks; k++) {
            ClipTrack &t = c->tracks[k]; t.path = rd_str(p); t.flags = rd_i(p);
            if (t.flags & 1) { t.rot = (const float *)p; p += c->nframes * 16; }
            if (t.flags & 2) { t.pos = (const float *)p; p += c->nframes * 12; }
            if (t.flags & 4) { t.scl = (const float *)p; p += c->nframes * 12; }
        }
        o = c; break; }
    case CID_AudioClip: {
        AudioClip *a = new AudioClip; a->name = rd_str(p);
        a->music = rd_i(p); a->freq = rd_i(p); a->nsamples = rd_i(p); a->length = rd_i(p) / 1000.0f;
        if (a->music) a->file = rd_str(p); else a->pcm = (const s16 *)p;
        o = a; break; }
    case CID_GameObject: {                /* prefab template */
        GameObject *g = new GameObject; g->isPrefab = true; g->activeSelf = false;
        int nc = rd_i(p); p += nc * 12; rd_i(p); rd_i(p); rd_i(p); g->name = rd_str(p);
        o = g; break; }
    default:
        return 0;
    }
    o->pak = pk; o->pathID = e.pathID; if (!o->cid) o->cid = e.cls;
    return o;
}

Object *Pak::asset(int file, u32 pid)
{
    if (file < 0) return 0;
    Pak *pk = this;
    if (file > 0) {
        if (file > next) return 0;
        if (!ext[file]) ext[file] = pak_get(extname[file]);
        pk = ext[file];
        if (!pk) return 0;
    }
    int i = pk->find(pid);
    if (i < 0) return 0;
    if (!pk->cache[i]) pk->cache[i] = load_asset(pk, i);
    return pk->cache[i];
}

Object *Remap::get(u32 p) const
{
    for (int i = 0; i < pid.n; i++) if (pid.d[i] == p) return obj.d[i];   /* sets are small */
    return 0;
}

Object *FieldReader::obj()
{
    int f = i32(); u32 pid = (u32)i32();
    if (f < 0) return 0;
    if (f == 0 && rm) { Object *o = rm->get(pid); if (o) return o; }
    return pak->asset(f, pid);
}

static Object *ptr(const u8 *&p, Pak *pk, const Remap *rm)
{
    FieldReader r; r.p = p; r.pak = pk; r.rm = rm;
    Object *o = r.obj(); p = r.p; return o;
}

/* ---------------- scene objects ---------------- */
static Object *make(Pak *pk, int i)
{
    const PakEntry &e = pk->ent[i]; const u8 *p = pk->blob(i);
    Object *o = 0;
    switch (e.cls) {
    case CID_GameObject: o = new GameObject; break;
    case CID_Transform: o = new Transform; break;
    case CID_MeshFilter: o = new MeshFilter; break;
    case CID_MeshRenderer: o = new MeshRenderer; break;
    case CID_SkinnedMeshRenderer: o = new SkinnedMeshRenderer; break;
    case CID_Animation: o = new Animation; break;
    case CID_AudioSource: o = new AudioSource; break;
    case CID_AudioListener: o = new AudioListener; break;
    case CID_BoxCollider: o = new BoxCollider; break;
    case CID_CharacterController: o = new CharacterController; break;
    case CID_Camera: o = new Camera; break;
    case CID_MonoBehaviour: {
        p += 12; const char *sn = rd_str(p);
        MonoBehaviour *m = create_script(sn);
        if (!m) { m = new MonoBehaviour; m->script = sn; }
        o = m; break; }
    default: return 0;
    }
    o->pak = pk; o->pathID = e.pathID;
    return o;
}

static void fill(Object *o, Pak *pk, int i, const Remap *rm)
{
    const u8 *p = pk->blob(i);
    if (o->cid == CID_GameObject) {
        GameObject *g = (GameObject *)o;
        int nc = rd_i(p);
        for (int k = 0; k < nc; k++) {
            rd_i(p); Component *c = (Component *)ptr(p, pk, rm);
            if (c) { g->comps.Add(c); if (c->cid == CID_Transform) g->transform = (Transform *)c; }
        }
        g->layer = rd_i(p); int tag = rd_i(p); g->activeSelf = rd_i(p) != 0; g->name = rd_str(p);
        static const char *const user[] = { "cache_free", "cache_inuse", "", "Enemy", "" };
        g->tag = tag == 0 ? "Untagged" : tag == 5 ? "MainCamera" : tag == 6 ? "Player" : tag >= 20000 && tag < 20005 ? user[tag - 20000] : "?";
        return;
    }
    Component *c = (Component *)o;
    c->gameObject = (GameObject *)ptr(p, pk, rm);
    if (c->gameObject) c->name = c->gameObject->name;
    switch (o->cid) {
    case CID_Transform: {
        Transform *t = (Transform *)o;
        t->localRotation.x = rd_f(p); t->localRotation.y = rd_f(p); t->localRotation.z = rd_f(p); t->localRotation.w = rd_f(p);
        t->localPosition = rd_v3(p); t->localScale = rd_v3(p);
        int n = rd_i(p);
        for (int k = 0; k < n; k++) { Transform *ch = (Transform *)ptr(p, pk, rm); if (ch) t->children.Add(ch); }
        t->parent = (Transform *)ptr(p, pk, rm);
        break; }
    case CID_MeshFilter: ((MeshFilter *)o)->mesh = (Mesh *)ptr(p, pk, rm); break;
    case CID_MeshRenderer: case CID_SkinnedMeshRenderer: {
        Renderer *r = (Renderer *)o;
        r->enabled = (rd_i(p) & 0xff) != 0;
        int n = rd_i(p);
        for (int k = 0; k < n; k++) r->materials.Add((Material *)ptr(p, pk, rm));
        if (o->cid == CID_SkinnedMeshRenderer) {
            SkinnedMeshRenderer *s = (SkinnedMeshRenderer *)o;
            s->anim = (Animation *)ptr(p, pk, rm); s->sharedMesh = (Mesh *)ptr(p, pk, rm);
            int nb = rd_i(p); s->bones.alloc(nb);
            for (int k = 0; k < nb; k++) s->bones[k] = (Transform *)ptr(p, pk, rm);
        }
        break; }
    case CID_Animation: {
        Animation *a = (Animation *)o;
        a->enabled = rd_i(p) != 0; a->clip = (AnimationClip *)ptr(p, pk, rm);
        int n = rd_i(p);
        for (int k = 0; k < n; k++) { AnimationClip *c = (AnimationClip *)ptr(p, pk, rm); if (c && !a->state(c->name)) a->AddClip(c, c->name); }
        a->wrapMode = rd_i(p); a->playAutomatically = rd_i(p) != 0;
        break; }
    case CID_AudioSource: {
        AudioSource *a = (AudioSource *)o;
        a->enabled = rd_i(p) != 0; a->clip = (AudioClip *)ptr(p, pk, rm); a->playOnAwake = rd_i(p) != 0;
        a->volume = rd_f(p); a->pitch = rd_f(p); a->minVolume = rd_f(p); a->maxVolume = rd_f(p); a->rolloff = rd_f(p); a->loop = rd_i(p) != 0;
        break; }
    case CID_AudioListener: break;
    case CID_BoxCollider: {
        BoxCollider *b = (BoxCollider *)o;
        b->isTrigger = rd_i(p) != 0; b->size = rd_v3(p); b->center = rd_v3(p);
        break; }
    case CID_CharacterController: {
        CharacterController *c2 = (CharacterController *)o;
        c2->height = rd_f(p); c2->radius = rd_f(p); c2->slopeLimit = rd_f(p); c2->stepOffset = rd_f(p); rd_f(p); rd_f(p); c2->center = rd_v3(p);
        break; }
    case CID_Camera: {
        Camera *c3 = (Camera *)o;
        c3->enabled = rd_i(p) != 0; c3->clearFlags = rd_i(p);
        c3->backgroundColor.r = rd_f(p); c3->backgroundColor.g = rd_f(p); c3->backgroundColor.b = rd_f(p); c3->backgroundColor.a = rd_f(p);
        c3->rect.x = rd_f(p); c3->rect.y = rd_f(p); c3->rect.width = rd_f(p); c3->rect.height = rd_f(p);
        c3->nearClipPlane = rd_f(p); c3->farClipPlane = rd_f(p); c3->fieldOfView = rd_f(p);
        c3->orthographic = rd_i(p) != 0; c3->orthographicSize = rd_f(p); c3->depth = rd_f(p); c3->cullingMask = (u32)rd_i(p);
        break; }
    case CID_MonoBehaviour: {
        MonoBehaviour *m = (MonoBehaviour *)o;
        m->enabled = rd_i(p) != 0; rd_str(p); rd_str(p); int n = rd_i(p);
        FieldReader r; r.p = p; r.pak = pk; r.rm = rm;
        m->LoadFields(r);
        if (r.p != p + n) plat_log("fields of %s: read %d of %d bytes", m->script, (int)(r.p - p), n);
        break; }
    }
}

/* make the objects of 'set' (entry indexes of pk) */
static void build(Pak *pk, const List<int> &set, Remap &rm, List<GameObject *> *gos)
{
    rm.pak = pk;
    for (int k = 0; k < set.n; k++) {
        Object *o = make(pk, set.d[k]);
        if (o) { rm.pid.Add(pk->ent[set.d[k]].pathID); rm.obj.Add(o); }
    }
    for (int k = 0; k < rm.pid.n; k++) {
        int i = pk->find(rm.pid.d[k]);
        fill(rm.obj.d[k], pk, i, &rm);
    }
    for (int k = 0; k < rm.obj.n; k++) {
        Object *o = rm.obj.d[k];
        if (o->cid == CID_GameObject) { if (gos) gos->Add((GameObject *)o); }
        else if (o->cid == CID_SkinnedMeshRenderer && !((SkinnedMeshRenderer *)o)->anim)
            ;
    }
}

void pak_load_scene(Pak *pk, List<GameObject *> &made)
{
    List<int> set;
    for (int i = 0; i < pk->nobj; i++) {
        u32 c = pk->ent[i].cls;
        if (c == CID_GameObject || c == CID_Transform || c == CID_MeshFilter || c == CID_MeshRenderer || c == CID_SkinnedMeshRenderer ||
            c == CID_Animation || c == CID_AudioSource || c == CID_AudioListener || c == CID_BoxCollider || c == CID_CharacterController ||
            c == CID_Camera || c == CID_MonoBehaviour)
            set.Add(i);
    }
    Remap rm;
    build(pk, set, rm, &made);
}

/* entry indexes of a game object and everything below it */
static void collect(Pak *pk, u32 gopid, List<int> &set)
{
    int i = pk->find(gopid);
    if (i < 0 || set.Contains(i)) return;
    set.Add(i);
    const u8 *p = pk->blob(i);
    int nc = rd_i(p);
    for (int k = 0; k < nc; k++) {
        int cls = rd_i(p), f = rd_i(p); u32 pid = (u32)rd_i(p);
        if (f != 0) continue;
        int ci = pk->find(pid);
        if (ci < 0) continue;
        set.Add(ci);
        if (cls == CID_Transform) {
            const u8 *t = pk->blob(ci); t += 8 + 16 + 12 + 12;
            int nch = rd_i(t);
            for (int c = 0; c < nch; c++) {
                rd_i(t); u32 chp = (u32)rd_i(t);
                int chi = pk->find(chp);
                if (chi >= 0) { const u8 *ct = pk->blob(chi); rd_i(ct); u32 cgo = (u32)rd_i(ct); collect(pk, cgo, set); }
            }
        }
    }
}

GameObject *pak_instantiate(GameObject *src)
{
    if (!src || !src->pak) return 0;
    Pak *pk = src->pak;
    List<int> set; collect(pk, src->pathID, set);
    Remap rm; List<GameObject *> gos;
    build(pk, set, rm, &gos);
    GameObject *root = (GameObject *)rm.get(src->pathID);
    if (!root) return 0;
    /* the copy has no parent */
    if (root->transform && root->transform->parent) {
        if (!rm.obj.Contains(root->transform->parent)) root->transform->parent = 0;
    }
    root->activeSelf = true;
    engine_add_objects(rm.obj);
    return root;
}

static void mark(Pak *p, List<Pak *> &used)
{
    if (!p || used.Contains(p)) return;
    used.Add(p);
    for (int i = 1; i <= p->next; i++) mark(p->ext[i], used);
}
void pak_drop_unused(Pak *scene)
{
    List<Pak *> used;
    mark(scene, used);
    for (int i = 0; i < g_paks.n; i++) if (g_paks[i]->keep || engine_pak_in_use(g_paks[i])) mark(g_paks[i], used);
    bool any = false;
    for (int i = g_paks.n - 1; i >= 0; i--) {
        Pak *p = g_paks[i];
        if (used.Contains(p)) continue;
        for (int k = 0; k < p->nobj; k++) {
            Object *o = p->cache[k];
            if (!o) continue;
            if (o->cid == CID_Mesh) xfree(((Mesh *)o)->sub);
            else if (o->cid == CID_AnimationClip) xfree(((AnimationClip *)o)->tracks);
            delete o;
        }
        for (int j = 0; j < g_paks.n; j++) for (int k = 1; k <= g_paks[j]->next; k++) if (g_paks[j]->ext[k] == p) g_paks[j]->ext[k] = 0;
        plat_log("pak %s freed (%d KB)", p->name, p->size >> 10);
        xfree(p->cache); xfree(p->ext); xfree(p->extname); xfree(p->data);
        g_paks.RemoveAt(i);
        delete p;
        any = true;
    }
    if (any) render_flush();
}
