/* Object lists, the frame loop, transforms, physics queries, invokes and level changes. */
#include "engine.h"
#include "pak.h"
#include "render.h"
#include <stdarg.h>

List<GameObject *> g_objects;
static List<Object *> g_all;              /* every live object (game objects and components) */
static List<MonoBehaviour *> g_scripts;
static List<Animation *> g_anims;
static List<Collider *> g_colliders;
List<Camera *> Camera::all;
static List<AudioSource *> g_sources;
static List<Object *> g_zombies;          /* destroyed, freed at the next level change */
u32 g_keys, g_keysPrev;

float Time::deltaTime = 0.033f, Time::time = 0, Time::timeSinceLevelLoad = 0, Time::timeScale = 1, Time::fixedDeltaTime = 0.02f, Time::realtimeSinceStartup = 0;
int Time::frameCount = 0;
int Application::loadedLevel = -1, Application::pendingLevel = -1;
static float g_levelStart;

bool script_is(const char *script, const char *type);   /* game/gen_load.cpp */

/* ---------------- strings ---------------- */
int str_eq(const char *a, const char *b) { return a && b && !strcmp(a, b); }
int str_ieq(const char *a, const char *b)
{
    if (!a || !b) return 0;
    for (;; a++, b++) { int x = *a, y = *b; if (x >= 'A' && x <= 'Z') x += 32; if (y >= 'A' && y <= 'Z') y += 32; if (x != y) return 0; if (!x) return 1; }
}
char *str_dup(const char *s) { int n = (int)strlen(s); char *d = (char *)xalloc(n + 1); memcpy(d, s, n); return d; }
/* printf subset (no C library needed): %s %c %d %i %u %x %p %f with width, '0', '-' and precision */
static char *put_num(char *d, char *e, unsigned long v, int base, int width, char pad, bool left, bool neg)
{
    char t[24]; int n = 0;
    do { int c = (int)(v % base); t[n++] = (char)(c < 10 ? '0' + c : 'a' + c - 10); v /= base; } while (v);
    if (neg) t[n++] = '-';
    if (!left) while (width-- > n && d < e) *d++ = pad;
    while (n && d < e) *d++ = t[--n];
    if (left) { int w = (int)(width - 0); (void)w; }
    return d;
}
int vfmt(char *out, int size, const char *f, va_list a)
{
    if (size <= 0) return 0;
    char *d = out, *e = out + size - 1;
    for (; *f && d < e; f++) {
        if (*f != '%') { *d++ = *f; continue; }
        f++;
        bool left = false; char pad = ' '; int w = 0, pr = -1;
        if (*f == '-') { left = true; f++; }
        if (*f == '0') { pad = '0'; f++; }
        while (*f >= '0' && *f <= '9') w = w * 10 + *f++ - '0';
        if (*f == '.') { pr = 0; f++; while (*f >= '0' && *f <= '9') pr = pr * 10 + *f++ - '0'; }
        while (*f == 'l' || *f == 'h') f++;
        char *start = d;
        switch (*f) {
        case 's': { const char *s = va_arg(a, const char *); if (!s) s = "(null)"; int n = (int)strlen(s); if (pr >= 0 && n > pr) n = pr; if (!left) while (w-- > n && d < e) *d++ = ' '; while (n-- > 0 && d < e) *d++ = *s++; break; }
        case 'c': *d++ = (char)va_arg(a, int); break;
        case 'd': case 'i': { int v = va_arg(a, int); d = put_num(d, e, v < 0 ? (unsigned long)(-(long)v) : (unsigned long)v, 10, w, pad, left, v < 0); break; }
        case 'u': d = put_num(d, e, va_arg(a, unsigned), 10, w, pad, left, false); break;
        case 'x': case 'X': d = put_num(d, e, va_arg(a, unsigned), 16, w, pad, left, false); break;
        case 'p': d = put_num(d, e, (unsigned long)va_arg(a, void *), 16, 0, ' ', false, false); break;
        case 'f': case 'g': {
            double v = va_arg(a, double); if (pr < 0) pr = 6; if (pr > 6) pr = 6;
            bool neg = v < 0; if (neg) v = -v;
            unsigned long k = 1; for (int i = 0; i < pr; i++) k *= 10;
            if (v > 2e9) v = 2e9;
            unsigned long whole = (unsigned long)v, frac = (unsigned long)((v - whole) * k + 0.5);
            if (frac >= k) { whole++; frac -= k; }
            d = put_num(d, e, whole, 10, w > pr + 1 ? w - pr - 1 : 0, pad, false, neg);
            if (pr && d < e) { *d++ = '.'; d = put_num(d, e, frac, 10, pr, '0', false, false); }
            break; }
        case '%': *d++ = '%'; break;
        default: *d++ = *f; break;
        }
        if (left) while (d - start < w && d < e) *d++ = ' ';
    }
    *d = 0;
    return (int)(d - out);
}
int fmt(char *out, int n, const char *f, ...) { va_list a; va_start(a, f); int r = vfmt(out, n, f, a); va_end(a); return r; }

/* ---------------- object lists ---------------- */
static bool is_builtin(const char *type, const Component *c)
{
    switch (c->cid) {
    case CID_Transform: return str_eq(type, "Transform");
    case CID_Animation: return str_eq(type, "Animation") || str_eq(type, "Behaviour");
    case CID_AudioSource: return str_eq(type, "AudioSource") || str_eq(type, "Behaviour");
    case CID_AudioListener: return str_eq(type, "AudioListener");
    case CID_Camera: return str_eq(type, "Camera") || str_eq(type, "Behaviour");
    case CID_MeshFilter: return str_eq(type, "MeshFilter");
    case CID_MeshRenderer: return str_eq(type, "MeshRenderer") || str_eq(type, "Renderer");
    case CID_SkinnedMeshRenderer: return str_eq(type, "SkinnedMeshRenderer") || str_eq(type, "Renderer");
    case CID_BoxCollider: return str_eq(type, "BoxCollider") || str_eq(type, "Collider");
    case CID_CharacterController: return str_eq(type, "CharacterController") || str_eq(type, "Collider");
    case CID_MonoBehaviour: return str_eq(type, "MonoBehaviour") || str_eq(type, "Behaviour") || script_is(((MonoBehaviour *)c)->script, type);
    }
    return false;
}

static void track(Object *o)
{
    g_all.Add(o);
    switch (o->cid) {
    case CID_GameObject: g_objects.Add((GameObject *)o); break;
    case CID_MonoBehaviour: g_scripts.Add((MonoBehaviour *)o); break;
    case CID_Animation: g_anims.Add((Animation *)o); break;
    case CID_BoxCollider: case CID_CharacterController: g_colliders.Add((Collider *)o); break;
    case CID_Camera: Camera::all.Add((Camera *)o); break;
    case CID_AudioSource: g_sources.Add((AudioSource *)o); break;
    case CID_MeshRenderer: case CID_SkinnedMeshRenderer: render_track((Renderer *)o); break;
    }
}

void anim_forget(Animation *a);
static void untrack(Object *o)
{
    g_all.Remove(o);
    switch (o->cid) {
    case CID_GameObject: g_objects.Remove((GameObject *)o); break;
    case CID_MonoBehaviour: g_scripts.Remove((MonoBehaviour *)o); break;
    case CID_Animation: g_anims.Remove((Animation *)o); anim_forget((Animation *)o); break;
    case CID_BoxCollider: case CID_CharacterController: g_colliders.Remove((Collider *)o); break;
    case CID_Camera: Camera::all.Remove((Camera *)o); break;
    case CID_AudioSource: { AudioSource *a = (AudioSource *)o; a->Stop(); g_sources.Remove(a); } break;
    case CID_MeshRenderer: case CID_SkinnedMeshRenderer: render_untrack((Renderer *)o); break;
    }
}

static List<MonoBehaviour *> g_toAwake;

void engine_add_objects(List<Object *> &objs)
{
    for (int i = 0; i < objs.n; i++) track(objs[i]);
    for (int i = 0; i < objs.n; i++) {
        Object *o = objs[i];
        if (o->cid == CID_MonoBehaviour) g_toAwake.Add((MonoBehaviour *)o);
    }
    /* Awake of everything made together comes before anything else runs */
    for (int i = 0; i < objs.n; i++) {
        Object *o = objs[i];
        if (o->cid == CID_MonoBehaviour) {
            MonoBehaviour *m = (MonoBehaviour *)o;
            if (!m->awoken && m->gameObject && m->gameObject->activeSelf && !m->destroyed) { m->awoken = true; g_toAwake.Remove(m); m->Awake(); }
        }
    }
    for (int i = 0; i < objs.n; i++) {
        Object *o = objs[i];
        if (o->destroyed || o->cid == CID_GameObject || !((Component *)o)->gameObject) continue;
        GameObject *g = ((Component *)o)->gameObject;
        if (!g->activeSelf) continue;
        if (o->cid == CID_AudioSource) { AudioSource *a = (AudioSource *)o; if (a->playOnAwake && a->clip && a->enabled) a->Play(); }
        if (o->cid == CID_Animation) { Animation *a = (Animation *)o; if (a->playAutomatically && a->clip) a->Play(); }
    }
}

bool engine_pak_in_use(Pak *p)
{
    for (int i = 0; i < g_all.n; i++) if (g_all[i]->pak == p) return true;
    return false;
}

static List<Coroutine *> g_coros, g_corosDead;
void (*g_frameEnd)(void);
void MonoBehaviour::StartCoroutine(Coroutine *c)
{
    c->owner = this;
    if (!c->MoveNext()) { delete c; return; }
    g_coros.Add(c);
}
void MonoBehaviour::StopAllCoroutines()
{
    /* the running one may be among them: freed after the pass */
    for (int i = 0; i < g_coros.n; i++) if (g_coros[i] && g_coros[i]->owner == this) { g_corosDead.Add(g_coros[i]); g_coros[i] = 0; }
}
static void run_coroutines(void)
{
    int n = g_coros.n;                    /* ones started now wait for the next frame */
    for (int i = 0; i < n; i++) {
        Coroutine *c = g_coros[i];
        if (!c) continue;
        MonoBehaviour *m = c->owner;
        if (m->destroyed || !m->gameObject || !m->gameObject->activeSelf) { delete c; g_coros[i] = 0; continue; }
        if (Time::time < c->waitUntil) continue;
        if (!c->MoveNext()) { if (g_coros[i] == c) { delete c; g_coros[i] = 0; } }
    }
    int k = 0;
    for (int i = 0; i < g_coros.n; i++) if (g_coros[i]) g_coros[k++] = g_coros[i];
    g_coros.n = k;
    for (int i = 0; i < g_corosDead.n; i++) delete g_corosDead[i];
    g_corosDead.Clear();
}

static void kill(Object *o)
{
    if (o->destroyed) return;
    if (o->cid == CID_MonoBehaviour) ((MonoBehaviour *)o)->OnDestroy();
    o->destroyed = true;
    untrack(o);
    g_zombies.Add(o);
}

void engine_destroy_now(Object *o)
{
    if (!o || o->destroyed) return;
    if (o->cid == CID_GameObject) {
        GameObject *g = (GameObject *)o;
        if (g->transform) for (int i = g->transform->children.n - 1; i >= 0; i--) engine_destroy_now(g->transform->children[i]->gameObject);
        if (g->transform && g->transform->parent && !g->transform->parent->destroyed) g->transform->parent->children.Remove(g->transform);
        for (int i = 0; i < g->comps.n; i++) kill(g->comps[i]);
        kill(g);
    } else if (o->cid == CID_Transform) {
        engine_destroy_now(((Component *)o)->gameObject);
    } else {
        Component *c = (Component *)o;
        if (c->gameObject) c->gameObject->comps.Remove(c);
        kill(c);
    }
}

struct Delayed { Object *o; float at; };
static List<Delayed> g_delayed;
void Object::Destroy(Object *o, float delay)
{
    if (!o || o->destroyed) return;
    if (o->cid == CID_Texture2D || o->cid == CID_Mesh || o->cid == CID_Material || o->cid == CID_AnimationClip || o->cid == CID_AudioClip) return;   /* assets are kept */
    if (o->cid == CID_GameObject && ((GameObject *)o)->isPrefab) return;
    Delayed d; d.o = o; d.at = Time::time + delay; g_delayed.Add(d);
}
void Object::DontDestroyOnLoad(Object *o)
{
    if (!o) return;
    GameObject *g = o->cid == CID_GameObject ? (GameObject *)o : ((Component *)o)->gameObject;
    if (!g) return;
    g->dontDestroy = true;
    for (int i = 0; i < g->comps.n; i++) g->comps[i]->dontDestroy = true;
    if (g->transform) for (int i = 0; i < g->transform->children.n; i++) DontDestroyOnLoad(g->transform->children[i]->gameObject);
}
Object *Object::Instantiate(Object *o)
{
    if (!o) return 0;
    GameObject *g = o->cid == CID_GameObject ? (GameObject *)o : ((Component *)o)->gameObject;
    GameObject *n = pak_instantiate(g);
    if (!n || o->cid == CID_GameObject) return n;
    for (int i = 0; i < n->comps.n; i++) if (n->comps[i]->pathID == o->pathID) return n->comps[i];
    return n;
}
Object *Object::Instantiate(Object *o, const Vector3 &pos, const Quaternion &rot)
{
    Object *r = Instantiate(o);
    if (!r) return 0;
    Transform *t = r->cid == CID_GameObject ? ((GameObject *)r)->transform : ((Component *)r)->transform();
    if (t) { t->setPosition(pos); t->setRotation(rot); }
    return r;
}

/* ---------------- components ---------------- */
Transform *Component::transform() const { return gameObject ? gameObject->transform : 0; }
Component *Component::GetComponent(const char *type) const { return gameObject ? gameObject->GetComponent(type) : 0; }
AudioSource *Component::audio() const { return gameObject ? gameObject->audio() : 0; }
Animation *Component::animation() const { return gameObject ? gameObject->animation() : 0; }
Renderer *Component::renderer() const { return gameObject ? gameObject->renderer() : 0; }
Collider *Component::collider() const { return gameObject ? gameObject->collider() : 0; }
Camera *Component::camera() const { return gameObject ? (Camera *)gameObject->GetComponent("Camera") : 0; }
const char *Component::tag() const { return gameObject ? gameObject->tag : ""; }
void Component::SendMessage(const char *msg, void *arg) const { if (gameObject) gameObject->SendMessage(msg, arg); }

GameObject::GameObject(const char *nm) : transform(0), layer(0), tag("Untagged"), activeSelf(true), isPrefab(false)
{
    cid = CID_GameObject; name = str_dup(nm);
    Transform *t = new Transform; t->gameObject = this; t->name = name;
    transform = t; comps.Add(t);
    List<Object *> l; l.Add(this); l.Add(t);
    engine_add_objects(l);
}

Component *GameObject::GetComponent(const char *type) const
{
    for (int i = 0; i < comps.n; i++) if (!comps.d[i]->destroyed && is_builtin(type, comps.d[i])) return comps.d[i];
    return 0;
}
Component *GameObject::GetComponentInChildren(const char *type) const
{
    if (activeSelf) { Component *c = GetComponent(type); if (c) return c; }
    if (transform) for (int i = 0; i < transform->children.n; i++) {
        Component *c = transform->children[i]->gameObject->GetComponentInChildren(type);
        if (c) return c;
    }
    return 0;
}
void GameObject::GetComponentsInChildren(const char *type, List<Component *> &out) const
{
    for (int i = 0; i < comps.n; i++) if (!comps.d[i]->destroyed && is_builtin(type, comps.d[i])) out.Add(comps.d[i]);
    if (transform) for (int i = 0; i < transform->children.n; i++) transform->children[i]->gameObject->GetComponentsInChildren(type, out);
}
Component *GameObject::AddComponent(const char *type)
{
    Component *c = 0;
    if (str_eq(type, "AudioSource")) { AudioSource *a = new AudioSource; a->playOnAwake = false; c = a; }
    else if (str_eq(type, "Animation")) c = new Animation;
    else if (str_eq(type, "MeshFilter")) c = new MeshFilter;
    else if (str_eq(type, "MeshRenderer")) c = new MeshRenderer;
    else if (str_eq(type, "BoxCollider")) c = new BoxCollider;
    else { MonoBehaviour *m = create_script(type); if (!m) { plat_log("AddComponent %s?", type); return 0; } c = m; }
    c->gameObject = this; c->name = name; comps.Add(c);
    List<Object *> l; l.Add(c);
    engine_add_objects(l);
    return c;
}
void GameObject::SetActiveRecursively(bool a)
{
    activeSelf = a;
    if (transform) for (int i = 0; i < transform->children.n; i++) transform->children[i]->gameObject->SetActiveRecursively(a);
}
void GameObject::SendMessage(const char *msg, void *arg)
{
    for (int i = 0; i < comps.n; i++) {
        Component *c = comps.d[i];
        if (c->cid == CID_MonoBehaviour && !c->destroyed) ((MonoBehaviour *)c)->Message(msg, arg);
    }
}
GameObject *GameObject::Find(const char *name)
{
    /* a path "a/b" looks below the root a */
    const char *sl = strchr(name, '/');
    if (sl) {
        char root[64]; int n = (int)(sl - name); if (n > 63) n = 63; memcpy(root, name, n); root[n] = 0;
        GameObject *r = Find(root);
        if (!r) return 0;
        Transform *t = r->transform->Find(sl + 1);
        return t ? t->gameObject : 0;
    }
    for (int i = 0; i < g_objects.n; i++) { GameObject *g = g_objects[i]; if (g->activeSelf && str_eq(g->name, name)) return g; }
    return 0;
}

int g_lwStamp;
Matrix4x4 Transform::localToWorldMatrix() const
{
    if (g_lwStamp && lwStamp == g_lwStamp) return lw;
    Matrix4x4 m = Matrix4x4::TRS(localPosition, localRotation, localScale);
    if (parent) m = parent->localToWorldMatrix() * m;
    if (g_lwStamp) { lw = m; lwStamp = g_lwStamp; }
    return m;
}
Vector3 Transform::position() const { return parent ? parent->localToWorldMatrix().MultiplyPoint3x4(localPosition) : localPosition; }
void Transform::setPosition(const Vector3 &p) { localPosition = parent ? parent->worldToLocalMatrix().MultiplyPoint3x4(p) : p; }
Quaternion Transform::rotation() const { return parent ? parent->rotation() * localRotation : localRotation; }
void Transform::setRotation(const Quaternion &q) { localRotation = parent ? parent->rotation().inverse() * q : q; localRotation.normalize(); }
Vector3 Transform::lossyScale() const { return parent ? Vector3::Scale(parent->lossyScale(), localScale) : localScale; }
void Transform::setParent(Transform *p)
{
    if (p == parent) return;
    Vector3 wp = position(); Quaternion wr = rotation();
    if (parent) parent->children.Remove(this);
    parent = p;
    if (p) p->children.Add(this);
    setPosition(wp); setRotation(wr);
}
Transform *Transform::Find(const char *path) const
{
    const char *sl = strchr(path, '/');
    int n = sl ? (int)(sl - path) : (int)strlen(path);
    for (int i = 0; i < children.n; i++) {
        Transform *c = children.d[i];
        const char *nm = c->gameObject ? c->gameObject->name : "";
        if ((int)strlen(nm) == n && !memcmp(nm, path, n)) return sl ? c->Find(sl + 1) : c;
    }
    return 0;
}

Material *Renderer::material()
{
    if (!materials.n || !materials[0]) return 0;
    if (!ownMaterial) { materials[0] = new Material(*materials[0]); ownMaterial = true; }
    return materials[0];
}

Camera *Camera::main()
{
    for (int i = 0; i < all.n; i++) { Camera *c = all[i]; if (c->gameObject && c->gameObject->activeSelf && str_eq(c->gameObject->tag, "MainCamera")) return c; }
    return all.n ? all[0] : 0;
}

/* the scripts think in the original 320 x 480 portrait screen, y up */
Ray Camera::ScreenPointToRay(const Vector2 &p) const
{
    float aspect = (float)SCREEN_W / SCREEN_H;
    float ty = tanf(fieldOfView * 0.5f * DEG2RAD);
    float nx = (p.x / 320.0f) * 2 - 1, ny = (p.y / 480.0f) * 2 - 1;
    Vector3 d(nx * ty * aspect, ny * ty, 1);
    Transform *t = transform();
    return Ray(t->position(), t->rotation() * d);
}
Vector3 Camera::WorldToScreenPoint(const Vector3 &p) const
{
    Transform *t = transform();
    Vector3 l = t->rotation().inverse() * (p - t->position());
    float aspect = (float)SCREEN_W / SCREEN_H, ty = tanf(fieldOfView * 0.5f * DEG2RAD);
    if (l.z < 1e-4f) l.z = 1e-4f;
    return Vector3((l.x / (l.z * ty * aspect) + 1) * 0.5f * 320, (l.y / (l.z * ty) + 1) * 0.5f * 480, l.z);
}

/* ---------------- physics ---------------- */
Transform *RaycastHit::transform() const { return collider ? collider->transform() : 0; }

static bool ray_box(const BoxCollider *b, const Vector3 &o, const Vector3 &d, float maxd, float &t, Vector3 &n)
{
    Transform *tr = b->transform();
    Matrix4x4 w = tr->localToWorldMatrix(), inv = w.inverseAffine();
    Vector3 lo = inv.MultiplyPoint3x4(o), ld = inv.MultiplyVector(d);
    Vector3 mn = b->center - b->size * 0.5f, mx = b->center + b->size * 0.5f;
    float t0 = -1e30f, t1 = 1e30f; int axis = 0; float sgn = 1;
    for (int k = 0; k < 3; k++) {
        float oo = lo[k], dd = ld[k], a = mn[k], c = mx[k];
        if (fabsf(dd) < 1e-9f) { if (oo < a || oo > c) return false; continue; }
        float ta = (a - oo) / dd, tb = (c - oo) / dd; float s = -1;
        if (ta > tb) { float x = ta; ta = tb; tb = x; s = 1; }
        if (ta > t0) { t0 = ta; axis = k; sgn = s; }
        if (tb < t1) t1 = tb;
        if (t0 > t1) return false;
    }
    float th = t0 >= 0 ? t0 : t1;
    if (th < 0) return false;
    /* distances are in local units; convert by the length of the local direction */
    float scale = ld.magnitude(); if (scale < 1e-9f) return false;
    float dist = th * 1.0f; (void)scale;
    if (dist > maxd) return false;
    t = dist;
    Vector3 ln(axis == 0 ? sgn : 0, axis == 1 ? sgn : 0, axis == 2 ? sgn : 0);
    n = w.MultiplyVector(ln).normalized();
    return true;
}

bool Physics::Raycast(const Vector3 &o, const Vector3 &dir, RaycastHit &hit, float dist, u32 mask)
{
    Vector3 d = dir.normalized();
    if (mask == ~0u) mask = ~(1u << 2);
    bool any = false; float best = dist;
    for (int i = 0; i < g_colliders.n; i++) {
        Collider *c = g_colliders[i];
        if (c->shape != 0 || !c->gameObject->activeSelf || !(mask & (1u << c->gameObject->layer))) continue;
        float t; Vector3 n;
        if (ray_box((BoxCollider *)c, o, d, best, t, n)) { best = t; any = true; hit.point = o + d * t; hit.normal = n; hit.distance = t; hit.collider = c; }
    }
    return any;
}
bool Physics::Raycast(const Vector3 &o, const Vector3 &dir, float dist, u32 mask) { RaycastHit h; return Raycast(o, dir, h, dist, mask); }

/* triggers: character controllers inside trigger boxes */
struct Inside { Collider *trig, *cc; };
static List<Inside> g_inside;
static bool point_in_box(const BoxCollider *b, const Vector3 &p)
{
    Vector3 l = b->transform()->InverseTransformPoint(p) - b->center;
    return fabsf(l.x) <= b->size.x * 0.5f && fabsf(l.y) <= b->size.y * 0.5f && fabsf(l.z) <= b->size.z * 0.5f;
}
static void notify(GameObject *g, Collider *other, bool enter)
{
    for (int i = 0; i < g->comps.n; i++) {
        Component *c = g->comps[i];
        if (c->cid == CID_MonoBehaviour && !c->destroyed && ((MonoBehaviour *)c)->enabled) {
            if (enter) ((MonoBehaviour *)c)->OnTriggerEnter(other); else ((MonoBehaviour *)c)->OnTriggerExit(other);
        }
    }
}
static void triggers(void)
{
    for (int i = 0; i < g_colliders.n; i++) {
        Collider *t = g_colliders[i];
        if (!t->isTrigger || t->shape != 0) continue;
        for (int j = 0; j < g_colliders.n; j++) {
            Collider *c = g_colliders[j];
            if (c->shape != 1) continue;
            bool act = t->gameObject->activeSelf && c->gameObject->activeSelf;
            CharacterController *cc = (CharacterController *)c;
            Vector3 p = cc->transform()->TransformPoint(cc->center);
            bool in = act && point_in_box((BoxCollider *)t, p);
            int k; for (k = 0; k < g_inside.n; k++) if (g_inside[k].trig == t && g_inside[k].cc == c) break;
            bool was = k < g_inside.n;
            if (in && !was) { Inside x; x.trig = t; x.cc = c; g_inside.Add(x); notify(t->gameObject, c, true); if (!c->destroyed) notify(c->gameObject, t, true); }
            else if (!in && was) { g_inside.RemoveAt(k); notify(t->gameObject, c, false); if (!c->destroyed) notify(c->gameObject, t, false); }
        }
    }
    for (int k = g_inside.n - 1; k >= 0; k--) if (g_inside[k].trig->destroyed || g_inside[k].cc->destroyed) g_inside.RemoveAt(k);
}

/* ---------------- invoke ---------------- */
struct Inv { MonoBehaviour *m; const char *name; float at, rate; };
static List<Inv> g_inv;
void MonoBehaviour::Invoke(const char *method, float delay) { Inv v; v.m = this; v.name = method; v.at = Time::time + delay; v.rate = 0; g_inv.Add(v); }
void MonoBehaviour::InvokeRepeating(const char *method, float delay, float rate) { Inv v; v.m = this; v.name = method; v.at = Time::time + delay; v.rate = rate; g_inv.Add(v); }
void MonoBehaviour::CancelInvoke() { for (int i = g_inv.n - 1; i >= 0; i--) if (g_inv[i].m == this) g_inv.RemoveAt(i); }
void MonoBehaviour::CancelInvoke(const char *method) { for (int i = g_inv.n - 1; i >= 0; i--) if (g_inv[i].m == this && str_eq(g_inv[i].name, method)) g_inv.RemoveAt(i); }
bool MonoBehaviour::IsInvoking(const char *method) const { for (int i = 0; i < g_inv.n; i++) if (g_inv[i].m == this && str_eq(g_inv[i].name, method)) return true; return false; }
static void run_invokes(void)
{
    for (int i = 0; i < g_inv.n; i++) {
        Inv v = g_inv[i];
        if (v.m->destroyed) { g_inv.RemoveAt(i--); continue; }
        if (Time::time < v.at) continue;
        if (v.rate > 0) g_inv[i].at += v.rate; else g_inv.RemoveAt(i--);
        if (v.m->gameObject && v.m->gameObject->activeSelf) v.m->Message(v.name, 0);
    }
}

/* ---------------- prefs ---------------- */
struct Pref { char key[40]; int i; float f; int isf; };
static List<Pref> g_prefs; static bool g_prefsLoaded;
static void prefs_load(void)
{
    if (g_prefsLoaded) return;
    g_prefsLoaded = true;
    int n; char *d = (char *)plat_load("prefs.txt", &n);
    if (!d) return;
    char *p = d, *e = d + n;
    while (p < e) {
        char *l = p; while (p < e && *p != '\n') p++;
        if (p < e) *p++ = 0; else break;
        Pref r; memset(&r, 0, sizeof r);
        /* "key isfloat int float" */
        const char *q = l; int k = 0;
        while (*q && *q != ' ' && k < 39) r.key[k++] = *q++;
        if (!k || *q != ' ') continue;
        float v[3]; int got = 0;
        for (; got < 3; got++) {
            while (*q == ' ') q++;
            if (!*q) break;
            bool neg = *q == '-'; if (neg || *q == '+') q++;
            float x = 0, div = 1; bool frac = false, any = false;
            for (; (*q >= '0' && *q <= '9') || *q == '.'; q++) {
                if (*q == '.') { frac = true; continue; }
                any = true; x = x * 10 + (*q - '0'); if (frac) div *= 10;
            }
            if (!any) break;
            v[got] = (neg ? -x : x) / div;
        }
        if (got == 3) { r.isf = (int)v[0]; r.i = (int)v[1]; r.f = v[2]; g_prefs.Add(r); }
    }
    xfree(d);
}
static Pref *pref(const char *key, bool make)
{
    prefs_load();
    for (int i = 0; i < g_prefs.n; i++) if (str_eq(g_prefs[i].key, key)) return &g_prefs[i];
    if (!make) return 0;
    Pref r; memset(&r, 0, sizeof r); strncpy(r.key, key, 39); g_prefs.Add(r);
    return &g_prefs[g_prefs.n - 1];
}
int PlayerPrefs::GetInt(const char *key, int def) { Pref *p = pref(key, false); return p ? p->i : def; }
float PlayerPrefs::GetFloat(const char *key, float def) { Pref *p = pref(key, false); return p ? p->f : def; }
bool PlayerPrefs::HasKey(const char *key) { return pref(key, false) != 0; }
void PlayerPrefs::SetInt(const char *key, int v) { Pref *p = pref(key, true); p->i = v; p->isf = 0; Save(); }
void PlayerPrefs::SetFloat(const char *key, float v) { Pref *p = pref(key, true); p->f = v; p->isf = 1; Save(); }
void PlayerPrefs::Save()
{
    char *buf = (char *)xalloc(g_prefs.n * 80 + 1); int n = 0;
    for (int i = 0; i < g_prefs.n; i++) n += fmt(buf + n, 80, "%s %d %d %f\n", g_prefs[i].key, g_prefs[i].isf, g_prefs[i].i, g_prefs[i].f);
    plat_write("prefs.txt", buf, n);
    xfree(buf);
}

/* ---------------- level changes ---------------- */
static const char *scene_pak(int n, char *buf)
{
    if (n == 0) return "main";
    fmt(buf, 16, "L%d", n - 1);
    return buf;
}

void engine_load_level(int n)
{
    /* everything not kept goes */
    snd_stop_all();
    for (int i = g_objects.n - 1; i >= 0; i--) {
        GameObject *g = g_objects[i];
        if (!g->dontDestroy && !(g->transform && g->transform->parent)) engine_destroy_now(g);
    }
    for (int i = g_objects.n - 1; i >= 0; i--) if (!g_objects[i]->dontDestroy) engine_destroy_now(g_objects[i]);
    g_inv.Clear(); g_delayed.Clear(); g_inside.Clear(); g_toAwake.Clear();
    for (int i = 0; i < g_coros.n; i++) if (g_coros[i] && g_coros[i]->owner->destroyed) { delete g_coros[i]; g_coros[i] = 0; }
    { int k = 0; for (int i = 0; i < g_coros.n; i++) if (g_coros[i]) g_coros[k++] = g_coros[i]; g_coros.n = k; }
    for (int i = 0; i < g_zombies.n; i++) delete g_zombies[i];
    g_zombies.Clear();
    char buf[16];
    Pak *p = pak_get(scene_pak(n, buf));
    pak_drop_unused(p);
    Application::loadedLevel = n;
    g_levelStart = Time::time; Time::timeSinceLevelLoad = 0;
    if (!p) return;
    List<GameObject *> made;
    pak_load_scene(p, made);
    List<Object *> objs;
    for (int i = 0; i < made.n; i++) { objs.Add(made[i]); for (int k = 0; k < made[i]->comps.n; k++) objs.Add(made[i]->comps[k]); }
    engine_add_objects(objs);
    for (int i = 0; i < g_scripts.n; i++) if (g_scripts[i]->dontDestroy) g_scripts[i]->OnLevelWasLoaded(n);
    plat_log("level %d: %d objects", n, made.n);
}

int engine_level(void) { return Application::loadedLevel; }
int engine_frames(void) { return Time::frameCount; }

void game_init(void);
void engine_init(void)
{
    game_init();
    Application::pendingLevel = -1;
    engine_load_level(0);
}

static bool runs(MonoBehaviour *m) { return !m->destroyed && m->enabled && m->gameObject && m->gameObject->activeSelf; }

double g_tUpd, g_tRen;                     /* seconds spent, summed: game step and picture (read and cleared by the platform) */
void engine_frame(float realdt, int draw)
{
    double t0 = plat_seconds();
    if (realdt > 0.1f) realdt = 0.1f;
    float dt = realdt * Time::timeScale;
    Time::deltaTime = dt; Time::time += dt; Time::realtimeSinceStartup += realdt;
    Time::timeSinceLevelLoad = Time::time - g_levelStart; Time::frameCount++;

    /* late Awake (objects switched on) and Start */
    for (int i = 0; i < g_scripts.n; i++) {
        MonoBehaviour *m = g_scripts[i];
        if (!m->awoken && m->gameObject && m->gameObject->activeSelf && !m->destroyed) { g_crumb = 10; g_crumbObj = m->gameObject->name; m->awoken = true; m->Awake(); }
    }
    for (int i = 0; i < g_scripts.n; i++) {
        MonoBehaviour *m = g_scripts[i];
        if (m->awoken && !m->started && runs(m)) { g_crumb = 11; g_crumbObj = m->gameObject ? m->gameObject->name : 0; m->started = true; m->Start(); }
    }
    /* fixed steps at 50 Hz of game time */
    static float acc;
    acc += dt;
    if (acc > 0.1f) acc = 0.1f;
    while (acc >= Time::fixedDeltaTime) {
        acc -= Time::fixedDeltaTime;
        Time::deltaTime = Time::fixedDeltaTime;
        for (int i = 0; i < g_scripts.n; i++) { MonoBehaviour *m = g_scripts[i]; if (m->started && runs(m)) { g_crumb = 12; g_crumbObj = m->gameObject ? m->gameObject->name : 0; m->FixedUpdate(); } }
        Time::deltaTime = dt;
    }
    g_crumb = 13; g_crumbObj = 0; triggers();
    for (int i = 0; i < g_scripts.n; i++) { MonoBehaviour *m = g_scripts[i]; if (m->started && runs(m)) { g_crumb = 14; g_crumbObj = m->gameObject ? m->gameObject->name : 0; m->Update(); } }
    g_crumb = 15; g_crumbObj = 0; run_invokes();
    g_crumb = 16; run_coroutines();
    for (int i = 0; i < g_anims.n; i++) {
        Animation *a = g_anims[i];
        if (a->destroyed || !a->gameObject->activeSelf) continue;
        g_crumb = 17; g_crumbObj = a->gameObject->name; a->Tick(dt); a->Sample();
    }
    for (int i = 0; i < g_scripts.n; i++) { MonoBehaviour *m = g_scripts[i]; if (m->started && runs(m)) { g_crumb = 18; g_crumbObj = m->gameObject ? m->gameObject->name : 0; m->LateUpdate(); } }
    g_crumb = 19; g_crumbObj = 0;
    for (int i = 0; i < g_delayed.n; i++) if (Time::time >= g_delayed[i].at) { Object *o = g_delayed[i].o; g_delayed.RemoveAt(i--); engine_destroy_now(o); }
    g_crumb = 20; if (g_frameEnd) g_frameEnd();
    double t1 = plat_seconds(); g_tUpd += t1 - t0;
    if (draw) { g_crumb = 21; render_frame(); g_tRen += plat_seconds() - t1; }
    g_keysPrev = g_keys;
    if (Application::pendingLevel >= 0) { int n = Application::pendingLevel; Application::pendingLevel = -1; g_crumb = 22; engine_load_level(n); }
    g_crumb = 0; g_crumbObj = 0;
}
