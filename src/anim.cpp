/* Unity's legacy Animation component: states with weights, layers, fades and mixing transforms. */
#include "engine.h"

struct AnimBones {                        /* per Animation: every transform some clip moves */
    List<Transform *> t;
    float *rem, *wsum, *lsum; Quaternion *q; Vector3 *p, *s; u8 *hasp, *hass; int cap;
    Vector3 *rp, *rs;                     /* rest position and scale (as found when first animated): what a clip without such a curve stands for */
};
static AnimBones *bones_of(Animation *a);

struct StateX {                           /* what a state needs besides the public fields */
    int *bone;                            /* bone index per clip track, -1 = none */
    u8 *on;                               /* track allowed by the mixing transforms */
    bool dirty;
};

static List<Animation *> g_bonesOwner; static List<AnimBones *> g_bonesList;
static AnimBones *bones_of(Animation *a)
{
    int i = g_bonesOwner.IndexOf(a);
    if (i >= 0) return g_bonesList[i];
    AnimBones *b = new AnimBones; memset(b, 0, sizeof *b);
    g_bonesOwner.Add(a); g_bonesList.Add(b);
    return b;
}

/* an Animation is going away: its bone list must not be found again by a new one at the same address */
void anim_forget(Animation *a)
{
    int i = g_bonesOwner.IndexOf(a);
    if (i < 0) return;
    AnimBones *b = g_bonesList[i];
    xfree(b->rem); xfree(b->wsum); xfree(b->lsum); xfree(b->q); xfree(b->p); xfree(b->s); xfree(b->hasp); xfree(b->hass); xfree(b->rp); xfree(b->rs);
    delete b;
    g_bonesOwner.RemoveAt(i); g_bonesList.RemoveAt(i);
}

static int bone_index(Animation *a, Transform *t)
{
    AnimBones *b = bones_of(a);
    int i = b->t.IndexOf(t);
    if (i >= 0) return i;
    b->t.Add(t);
    if (b->t.n > b->cap) {
        int c = b->t.n + 16;
        xfree(b->rem); xfree(b->wsum); xfree(b->lsum); xfree(b->q); xfree(b->p); xfree(b->s); xfree(b->hasp); xfree(b->hass);
        b->rem = (float *)xalloc(c * 4); b->wsum = (float *)xalloc(c * 4); b->lsum = (float *)xalloc(c * 4);
        b->q = (Quaternion *)xalloc(c * sizeof(Quaternion)); b->p = (Vector3 *)xalloc(c * sizeof(Vector3)); b->s = (Vector3 *)xalloc(c * sizeof(Vector3));
        b->hasp = (u8 *)xalloc(c); b->hass = (u8 *)xalloc(c);
        Vector3 *rp = (Vector3 *)xalloc(c * sizeof(Vector3)), *rs = (Vector3 *)xalloc(c * sizeof(Vector3));
        if (b->rp) { memcpy(rp, b->rp, b->cap * sizeof(Vector3)); memcpy(rs, b->rs, b->cap * sizeof(Vector3)); xfree(b->rp); xfree(b->rs); }
        b->rp = rp; b->rs = rs; b->cap = c;
    }
    b->rp[b->t.n - 1] = t->localPosition; b->rs[b->t.n - 1] = t->localScale;
    return b->t.n - 1;
}

static StateX *sx(AnimationState *s) { return (StateX *)s->bound; }

static void bind(AnimationState *s)
{
    if (s->bound) return;
    StateX *x = new StateX; memset(x, 0, sizeof *x);
    int n = s->clip ? s->clip->ntracks : 0;
    x->bone = (int *)xalloc(sizeof(int) * (n ? n : 1)); x->on = (u8 *)xalloc(n ? n : 1); x->dirty = true;
    Transform *root = s->owner->transform();
    for (int k = 0; k < n; k++) {
        const char *path = s->clip->tracks[k].path;
        Transform *t = path[0] ? root->Find(path) : root;
        x->bone[k] = t ? bone_index(s->owner, t) : -1;
    }
    s->bound = (Transform **)x;
}

static bool under(Transform *t, Transform *top)
{
    for (; t; t = t->parent) if (t == top) return true;
    return false;
}

static void mixmask(AnimationState *s)
{
    StateX *x = sx(s);
    if (!x->dirty) return;
    x->dirty = false;
    int n = s->clip ? s->clip->ntracks : 0;
    AnimBones *b = bones_of(s->owner);
    for (int k = 0; k < n; k++) {
        if (!s->mixing.n) { x->on[k] = 1; continue; }
        x->on[k] = 0;
        if (x->bone[k] < 0) continue;
        Transform *t = b->t[x->bone[k]];
        for (int m = 0; m < s->mixing.n; m++)
            if (s->mixing[m] == t || (s->mixRec[m] && under(t, s->mixing[m]))) { x->on[k] = 1; break; }
    }
}

void AnimationState::AddMixingTransform(Transform *t, bool recursive)
{
    if (!t) return;
    mixing.Add(t); mixRec.Add(recursive ? 1 : 0);
    if (bound) sx(this)->dirty = true;
}

AnimationState *Animation::state(const char *name) const
{
    for (int i = 0; i < states.n; i++) if (str_eq(states.d[i]->name, name)) return states.d[i];
    return 0;
}

AnimationState *Animation::AddClip(AnimationClip *c, const char *name)
{
    AnimationState *s = (AnimationState *)xalloc(sizeof(AnimationState));
    s->name = name; s->clip = c; s->owner = this; s->speed = 1; s->wrapMode = 0;
    states.Add(s);
    return s;
}

static void stop_state(AnimationState *s) { s->enabled = false; s->time = 0; s->weight = 0; s->fadeSpeed = 0; s->stopAfterFade = false; }

static void stop_others(Animation *a, AnimationState *keep, int mode)
{
    for (int i = 0; i < a->states.n; i++) {
        AnimationState *s = a->states[i];
        if (s == keep) continue;
        if (mode == PlayMode_StopAll || s->layer == keep->layer) stop_state(s);
    }
}

bool Animation::Play(int mode)
{
    if (!clip) return false;
    AnimationState *s = state(clip->name);
    if (!s) s = AddClip(clip, clip->name);
    return Play(s->name, mode);
}

bool Animation::Play(const char *name, int mode)
{
    AnimationState *s = state(name);
    if (!s) return false;
    stop_others(this, s, mode);
    if (!s->enabled) s->time = 0;
    s->enabled = true; s->weight = 1; s->fadeSpeed = 0; s->stopAfterFade = false;
    return true;
}

void Animation::CrossFade(const char *name, float fade, int mode)
{
    AnimationState *s = state(name);
    if (!s) { plat_log("anim %s missing on %s", name, gameObject ? gameObject->name : "?"); return; }
    if (fade <= 0.001f) { Play(name, mode); return; }
    for (int i = 0; i < states.n; i++) {
        AnimationState *o = states[i];
        if (o == s || !o->enabled) continue;
        if (mode == PlayMode_StopAll || o->layer == s->layer) { o->fadeTarget = 0; o->fadeSpeed = 1 / fade; o->stopAfterFade = true; }
    }
    if (!s->enabled) { s->time = 0; s->weight = 0; }
    s->enabled = true; s->fadeTarget = 1; s->fadeSpeed = 1 / fade; s->stopAfterFade = false;
}

void Animation::Blend(const char *name, float target, float fade)
{
    AnimationState *s = state(name);
    if (!s) return;
    if (!s->enabled) { s->time = 0; s->weight = 0; }
    s->enabled = true; s->fadeTarget = target; s->stopAfterFade = target <= 0;
    if (fade <= 0.001f) { s->weight = target; s->fadeSpeed = 0; if (target <= 0) stop_state(s); }
    else s->fadeSpeed = 1 / fade;
}

void Animation::Stop() { for (int i = 0; i < states.n; i++) stop_state(states[i]); }
void Animation::Stop(const char *name) { AnimationState *s = state(name); if (s) stop_state(s); }
bool Animation::IsPlaying(const char *name) const { AnimationState *s = state(name); return s && s->enabled; }
bool Animation::isPlaying() const { for (int i = 0; i < states.n; i++) if (states.d[i]->enabled) return true; return false; }

static int wrap_of(const AnimationState *s)
{
    if (s->wrapMode) return s->wrapMode;
    if (s->owner->wrapMode) return s->owner->wrapMode;
    return s->clip && s->clip->wrap ? s->clip->wrap : WrapMode_Once;
}

void Animation::Tick(float dt)
{
    for (int i = 0; i < states.n; i++) {
        AnimationState *s = states[i];
        if (!s->enabled) continue;
        if (s->fadeSpeed > 0) {
            float d = s->fadeSpeed * dt;
            if (s->weight < s->fadeTarget) { s->weight += d; if (s->weight >= s->fadeTarget) { s->weight = s->fadeTarget; s->fadeSpeed = 0; } }
            else { s->weight -= d; if (s->weight <= s->fadeTarget) { s->weight = s->fadeTarget; s->fadeSpeed = 0; } }
            if (s->fadeSpeed == 0 && s->stopAfterFade && s->weight <= 0) { stop_state(s); continue; }
        }
        s->time += dt * s->speed;
        float len = s->length();
        int w = wrap_of(s);
        if (w == WrapMode_Once && (s->speed >= 0 ? s->time >= len : s->time <= 0) && len >= 0) {
            /* the last picture is shown once more in this frame, the state stops afterwards */
            s->time = len; s->stopAfterFade = true; s->fadeTarget = -1;
        }
    }
}

static void sample_track(const AnimationClip *c, const ClipTrack &tr, float t, int w, Quaternion *q, Vector3 *p, Vector3 *sc)
{
    float len = c->length;
    if (len > 0) {
        if (w == WrapMode_Loop) t = Mathf::Repeat(t, len);
        else if (w == WrapMode_PingPong) { t = Mathf::Repeat(t, len * 2); if (t > len) t = len * 2 - t; }
        else t = Mathf::Clamp(t, 0.0f, len);
    } else t = 0;
    float f = t * c->rate; int i0 = (int)f; float a = f - i0;
    if (i0 >= c->nframes - 1) { i0 = c->nframes - 1; a = 0; }
    if (i0 < 0) { i0 = 0; a = 0; }
    int i1 = i0 + 1 < c->nframes ? i0 + 1 : i0;
    if (tr.rot && q) {
        const float *r0 = tr.rot + i0 * 4, *r1 = tr.rot + i1 * 4;
        Quaternion r(r0[0] + (r1[0] - r0[0]) * a, r0[1] + (r1[1] - r0[1]) * a, r0[2] + (r1[2] - r0[2]) * a, r0[3] + (r1[3] - r0[3]) * a);
        r.normalize(); *q = r;
    }
    if (tr.pos && p) { const float *v0 = tr.pos + i0 * 3, *v1 = tr.pos + i1 * 3; *p = Vector3(v0[0] + (v1[0] - v0[0]) * a, v0[1] + (v1[1] - v0[1]) * a, v0[2] + (v1[2] - v0[2]) * a); }
    if (tr.scl && sc) { const float *v0 = tr.scl + i0 * 3, *v1 = tr.scl + i1 * 3; *sc = Vector3(v0[0] + (v1[0] - v0[0]) * a, v0[1] + (v1[1] - v0[1]) * a, v0[2] + (v1[2] - v0[2]) * a); }
}

void Animation::Sample()
{
    int nen = 0;
    for (int i = 0; i < states.n; i++) if (states[i]->enabled && states[i]->clip && states[i]->weight > 0) { bind(states[i]); mixmask(states[i]); nen++; }
    if (!nen) goto finish;
    {
        AnimBones *b = bones_of(this);
        int nb = b->t.n;
        for (int k = 0; k < nb; k++) { b->rem[k] = 1; b->wsum[k] = 0; b->q[k] = Quaternion(0, 0, 0, 0); b->p[k] = Vector3(); b->s[k] = Vector3(); b->hasp[k] = b->hass[k] = 0; }
        int top = -1000000;
        for (int i = 0; i < states.n; i++) if (states[i]->enabled && states[i]->weight > 0 && states[i]->layer > top) top = states[i]->layer;
        for (int layer = top; ; ) {
            for (int k = 0; k < nb; k++) b->lsum[k] = 0;
            int next = -1000000;
            for (int i = 0; i < states.n; i++) {
                AnimationState *s = states[i];
                if (!s->enabled || s->weight <= 0 || !s->clip) continue;
                if (s->layer < layer && s->layer > next) next = s->layer;
                if (s->layer != layer) continue;
                StateX *x = sx(s);
                for (int t = 0; t < s->clip->ntracks; t++) if (x->bone[t] >= 0 && x->on[t]) b->lsum[x->bone[t]] += s->weight;
            }
            for (int i = 0; i < states.n; i++) {
                AnimationState *s = states[i];
                if (!s->enabled || s->weight <= 0 || !s->clip || s->layer != layer) continue;
                StateX *x = sx(s); int w = wrap_of(s);
                for (int t = 0; t < s->clip->ntracks; t++) {
                    int k = x->bone[t];
                    if (k < 0 || !x->on[t] || b->rem[k] <= 0) continue;
                    float ww = s->weight * b->rem[k] / (b->lsum[k] > 1 ? b->lsum[k] : 1);
                    Quaternion q; Vector3 p, sc(1, 1, 1);
                    const ClipTrack &tr = s->clip->tracks[t];
                    sample_track(s->clip, tr, s->time, w, &q, &p, &sc);
                    if (tr.rot) {
                        Quaternion &a = b->q[k];
                        float sg = (a.x * q.x + a.y * q.y + a.z * q.z + a.w * q.w) < 0 ? -ww : ww;
                        a.x += q.x * sg; a.y += q.y * sg; a.z += q.z * sg; a.w += q.w * sg;
                    }
                    /* a clip without position or scale curves holds the rest value (not 0) in the blend */
                    if (tr.pos) { b->p[k] += p * ww; b->hasp[k] = 1; } else b->p[k] += b->rp[k] * ww;
                    if (tr.scl) { b->s[k] += sc * ww; b->hass[k] = 1; } else b->s[k] += b->rs[k] * ww;
                    b->wsum[k] += ww;
                }
            }
            for (int k = 0; k < nb; k++) { float l = b->lsum[k] > 1 ? 1 : b->lsum[k]; b->rem[k] *= 1 - l; }
            if (next == -1000000) break;
            layer = next;
        }
        for (int k = 0; k < nb; k++) {
            if (b->wsum[k] <= 0) continue;
            Transform *t = b->t[k];
            float iw = 1 / b->wsum[k];
            Quaternion q = b->q[k];
            if (q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w > 1e-12f) { q.normalize(); t->localRotation = q; }
            if (b->hasp[k]) t->localPosition = b->p[k] * iw;
            if (b->hass[k]) t->localScale = b->s[k] * iw;
        }
    }
finish:
    /* Once states that reached their end stop now */
    for (int i = 0; i < states.n; i++) { AnimationState *s = states[i]; if (s->enabled && s->stopAfterFade && s->fadeTarget < 0) stop_state(s); }
}
