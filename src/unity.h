/* The part of UnityEngine (iPhone 1.x) that Samurai uses. */
#ifndef UNITY_H
#define UNITY_H
#include "umath.h"

enum ClassId {
    CID_GameObject = 1, CID_Transform = 4, CID_Camera = 20, CID_Material = 21, CID_MeshRenderer = 23, CID_Texture2D = 28,
    CID_MeshFilter = 33, CID_Mesh = 43, CID_BoxCollider = 65, CID_AnimationClip = 74, CID_AudioListener = 81,
    CID_AudioSource = 82, CID_AudioClip = 83, CID_Animation = 111, CID_MonoBehaviour = 114,
    CID_SkinnedMeshRenderer = 137, CID_CharacterController = 143
};

struct Pak; struct GameObject; struct Transform; struct Component; struct MonoBehaviour; struct Animation;
struct AudioSource; struct Renderer; struct Collider; struct Camera; struct Material; struct Texture2D;

struct Object {
    int cid;
    bool destroyed;
    bool dontDestroy;
    const char *name;
    Pak *pak; u32 pathID;                 /* where it was loaded from */
    Object() : cid(0), destroyed(false), dontDestroy(false), name(""), pak(0), pathID(0) {}
    virtual ~Object() {}
    static void Destroy(Object *o, float delay = 0);
    static void DestroyImmediate(Object *o) { Destroy(o); }
    static void DontDestroyOnLoad(Object *o);
    static Object *Instantiate(Object *o);
    static Object *Instantiate(Object *o, const Vector3 &pos, const Quaternion &rot);
};
inline bool alive(const Object *o) { return o && !o->destroyed; }

/* ---------------- assets ---------------- */
struct Texture2D : Object {
    int width, height, wbits, hbits, alpha;
    const u8 *pal;                        /* 256 x RGBA */
    const u8 *pix;                        /* width*height, row 0 = v 0 */
    u16 pal565[256];
    Texture2D() : width(0), height(0), wbits(0), hbits(0), alpha(0), pal(0), pix(0) {}
};

struct SubMesh { int ntri; const u16 *idx; };
struct BoneWeight { float w[4]; u8 b[4]; };
struct Mesh : Object {
    int nv; const float *pos; const float *uv;
    int nsub; SubMesh *sub;
    int nbind; const Matrix4x4 *bind;
    int nskin; const BoneWeight *skin;
    Vector3 center, extent;
    bool isVisible;
};

enum { MAT_OPAQUE = 0, MAT_CUTOUT = 1, MAT_PARTICLE = 2, MAT_TRANS = 3 };
struct Material : Object {
    int mode; Texture2D *mainTexture; Vector2 scale, offset; Color color; float cutoff;
    Material() : mode(0), mainTexture(0), scale(1, 1), cutoff(0.5f) {}
    Material(const Material &m) : Object(m), mode(m.mode), mainTexture(m.mainTexture), scale(m.scale), offset(m.offset), color(m.color), cutoff(m.cutoff) {}
};

struct ClipTrack { const char *path; int flags; const float *rot, *pos, *scl; };
struct AnimationClip : Object {
    float rate, length; int wrap, nframes, ntracks; ClipTrack *tracks;
};

struct AudioClip : Object {
    int music; int freq, nsamples; float length; const s16 *pcm; const char *file;
};

/* ---------------- scene objects ---------------- */
struct Component : Object {
    GameObject *gameObject;
    Component() : gameObject(0) {}
    Transform *transform() const;
    Component *GetComponent(const char *type) const;
    AudioSource *audio() const;
    Animation *animation() const;
    Renderer *renderer() const;
    Collider *collider() const;
    Camera *camera() const;
    const char *tag() const;
    void SendMessage(const char *msg, void *arg = 0) const;
};

struct GameObject : Object {
    List<Component *> comps;
    Transform *transform;
    int layer; const char *tag;
    bool activeSelf;
    bool isPrefab;                        /* template from a shared assets pack, never in the scene */
    GameObject() : transform(0), layer(0), tag("Untagged"), activeSelf(true), isPrefab(false) { cid = CID_GameObject; }
    explicit GameObject(const char *nm);  /* new GameObject("x") with a Transform, live in the scene */
    bool active() const { return activeSelf; }
    void setActive(bool a) { activeSelf = a; }
    void SetActiveRecursively(bool a);
    Component *GetComponent(const char *type) const;
    Component *GetComponentInChildren(const char *type) const;
    void GetComponentsInChildren(const char *type, List<Component *> &out) const;
    Component *AddComponent(const char *type);
    void SendMessage(const char *msg, void *arg = 0);
    AudioSource *audio() const { return (AudioSource *)GetComponent("AudioSource"); }
    Animation *animation() const { return (Animation *)GetComponent("Animation"); }
    Renderer *renderer() const { return (Renderer *)GetComponent("Renderer"); }
    Collider *collider() const { return (Collider *)GetComponent("Collider"); }
    static GameObject *Find(const char *name);
};

extern int g_lwStamp;                    /* not 0 while the renderer draws */
struct Transform : Component {
    Vector3 localPosition; Quaternion localRotation; Vector3 localScale;
    Transform *parent; List<Transform *> children;
    mutable Matrix4x4 lw; mutable int lwStamp;   /* localToWorldMatrix kept while g_lwStamp (drawing: nothing moves) */
    Transform() : localScale(1, 1, 1), parent(0), lwStamp(0) { cid = CID_Transform; }
    Matrix4x4 localToWorldMatrix() const;
    Matrix4x4 worldToLocalMatrix() const { return localToWorldMatrix().inverseAffine(); }
    Vector3 position() const;
    void setPosition(const Vector3 &p);
    Quaternion rotation() const;
    void setRotation(const Quaternion &q);
    Vector3 eulerAngles() const { return rotation().eulerAngles(); }
    void setEulerAngles(const Vector3 &e) { setRotation(Quaternion::Euler(e)); }
    Vector3 localEulerAngles() const { return localRotation.eulerAngles(); }
    void setLocalEulerAngles(const Vector3 &e) { localRotation = Quaternion::Euler(e); }
    Vector3 lossyScale() const;
    Vector3 forward() const { return rotation() * Vector3(0, 0, 1); }
    Vector3 right() const { return rotation() * Vector3(1, 0, 0); }
    Vector3 up() const { return rotation() * Vector3(0, 1, 0); }
    void setForward(const Vector3 &f) { setRotation(Quaternion::LookRotation(f)); }
    Vector3 TransformDirection(const Vector3 &d) const { return rotation() * d; }
    Vector3 InverseTransformDirection(const Vector3 &d) const { return rotation().inverse() * d; }
    Vector3 TransformPoint(const Vector3 &p) const { return localToWorldMatrix().MultiplyPoint3x4(p); }
    Vector3 InverseTransformPoint(const Vector3 &p) const { return worldToLocalMatrix().MultiplyPoint3x4(p); }
    void LookAt(const Vector3 &p) { Vector3 d = p - position(); if (d.sqrMagnitude() > 1e-10f) setRotation(Quaternion::LookRotation(d)); }
    void LookAt(const Transform *t) { LookAt(t->position()); }
    void Rotate(const Vector3 &euler) { localRotation = localRotation * Quaternion::Euler(euler); }
    void Rotate(float x, float y, float z) { Rotate(Vector3(x, y, z)); }
    void RotateWorld(const Vector3 &euler) { setRotation(Quaternion::Euler(euler) * rotation()); }
    void Translate(const Vector3 &d) { setPosition(position() + TransformDirection(d)); }
    void TranslateWorld(const Vector3 &d) { setPosition(position() + d); }
    void setParent(Transform *p);         /* keeps the world position, as Unity 2 does */
    Transform *Find(const char *path) const;
    Transform *FindChild(const char *path) const { return Find(path); }
    int childCount() const { return children.n; }
    Transform *GetChild(int i) const { return children.d[i]; }
    Transform *root() { Transform *t = this; while (t->parent) t = t->parent; return t; }
};

struct Behaviour : Component { bool enabled; Behaviour() : enabled(true) {} };

struct Collider : Component {
    bool enabled, isTrigger; int shape;   /* 0 box, 1 character controller */
    Collider() : enabled(true), isTrigger(false), shape(0) {}
};
struct BoxCollider : Collider { Vector3 size, center; BoxCollider() { cid = CID_BoxCollider; } };
struct CharacterController : Collider {
    float height, radius, slopeLimit, stepOffset; Vector3 center;
    CharacterController() : height(2), radius(0.5f), slopeLimit(45), stepOffset(0.3f) { cid = CID_CharacterController; shape = 1; }
    int Move(const Vector3 &motion) { transform()->setPosition(transform()->position() + motion); return 0; }
};

struct Renderer : Component {
    bool enabled; List<Material *> materials; bool isVisible; bool ownMaterial;
    Renderer() : enabled(true), isVisible(true), ownMaterial(false) {}
    Material *sharedMaterial() const { return materials.n ? materials.d[0] : 0; }
    Material *material();                 /* own copy, made on first use */
};
struct MeshFilter : Component { Mesh *mesh; MeshFilter() : mesh(0) { cid = CID_MeshFilter; } };
struct MeshRenderer : Renderer { MeshRenderer() { cid = CID_MeshRenderer; } };
struct SkinnedMeshRenderer : Renderer {
    Mesh *sharedMesh; Arr<Transform *> bones; Animation *anim;
    SkinnedMeshRenderer() : sharedMesh(0), anim(0) { cid = CID_SkinnedMeshRenderer; }
};

struct Camera : Behaviour {
    int clearFlags; Color backgroundColor; Rect rect; float nearClipPlane, farClipPlane, fieldOfView;
    bool orthographic; float orthographicSize, depth; u32 cullingMask;
    Camera() : clearFlags(1), nearClipPlane(0.3f), farClipPlane(1000), fieldOfView(60), orthographic(false), orthographicSize(5), depth(0), cullingMask(~0u) { cid = CID_Camera; }
    static Camera *main();
    static List<Camera *> all;
    Ray ScreenPointToRay(const Vector2 &p) const;     /* original 320x480 screen points, y up */
    Vector3 WorldToScreenPoint(const Vector3 &p) const;
};

struct AudioListener : Behaviour { AudioListener() { cid = CID_AudioListener; } };

struct AudioSource : Behaviour {
    AudioClip *clip; bool playOnAwake, loop; float volume, pitch, minVolume, maxVolume, rolloff;
    int voice;                            /* mixer voice of Play() */
    AudioSource() : clip(0), playOnAwake(true), loop(false), volume(1), pitch(1), minVolume(0), maxVolume(1), rolloff(0.1f), voice(-1) { cid = CID_AudioSource; }
    void Play();
    void Stop();
    void Pause() { Stop(); }
    bool isPlaying() const;
    void PlayOneShot(AudioClip *c, float vol = 1);
    void setVolume(float v);
    static void PlayClipAtPoint(AudioClip *c, const Vector3 &pos, float vol = 1);
};

enum { WrapMode_Default = 0, WrapMode_Once = 1, WrapMode_Loop = 2, WrapMode_PingPong = 4, WrapMode_ClampForever = 8 };
enum { PlayMode_StopSameLayer = 0, PlayMode_StopAll = 4 };
enum { AnimationBlendMode_Blend = 0, AnimationBlendMode_Additive = 1 };

struct AnimationState {
    const char *name; AnimationClip *clip; Animation *owner;
    float time, speed, weight, fadeTarget, fadeSpeed; bool enabled, stopAfterFade;
    int layer, wrapMode, blendMode;
    List<Transform *> mixing; List<u8> mixRec;
    Transform **bound;                    /* per clip track */
    float length() const { return clip ? clip->length : 0; }
    float normalizedTime() const { return length() > 0 ? time / length() : 0; }
    void setNormalizedTime(float t) { time = t * length(); }
    void AddMixingTransform(Transform *t, bool recursive = true);
};

struct Animation : Behaviour {
    List<AnimationState *> states; AnimationClip *clip; int wrapMode; bool playAutomatically;
    Animation() : clip(0), wrapMode(0), playAutomatically(true) { cid = CID_Animation; }
    AnimationState *operator[](const char *name) const { return state(name); }
    AnimationState *state(const char *name) const;
    AnimationState *AddClip(AnimationClip *c, const char *name);
    bool Play(int mode = PlayMode_StopSameLayer);
    bool Play(const char *name, int mode = PlayMode_StopSameLayer);
    void CrossFade(const char *name, float fade = 0.3f, int mode = PlayMode_StopSameLayer);
    void Blend(const char *name, float target = 1, float fade = 0.3f);
    void Stop();
    void Stop(const char *name);
    bool IsPlaying(const char *name) const;
    bool isPlaying() const;
    void Rewind(const char *name) { AnimationState *s = state(name); if (s) s->time = 0; }
    void Sample();                        /* apply the states to the bones */
    void Tick(float dt);
};

/* ---------------- scripts ---------------- */
struct FieldReader;
/* a C# iterator coroutine as a state machine: locals are members, CO_* macros make the switch */
struct Coroutine {
    MonoBehaviour *owner; int pc; float waitUntil;
    Coroutine() : owner(0), pc(0), waitUntil(0) {}
    virtual ~Coroutine() {}
    virtual bool MoveNext() = 0;          /* false when finished */
};
#define CO_BEGIN switch (pc) { case 0:
#define CO_WAIT(s) do { pc = __LINE__; waitUntil = Time::time + (s); return true; case __LINE__:; } while (0)
#define CO_FRAME() do { pc = __LINE__; waitUntil = 0; return true; case __LINE__:; } while (0)
#define CO_END } pc = -1; return false;

struct MonoBehaviour : Behaviour {
    const char *script;
    bool awoken, started;
    MonoBehaviour() : script(""), awoken(false), started(false) { cid = CID_MonoBehaviour; }
    virtual void LoadFields(FieldReader &) {}
    virtual void Awake() {}
    virtual void Start() {}
    virtual void Update() {}
    virtual void LateUpdate() {}
    virtual void FixedUpdate() {}
    virtual void OnTriggerEnter(Collider *) {}
    virtual void OnTriggerExit(Collider *) {}
    virtual void OnLevelWasLoaded(int) {}
    virtual void OnDestroy() {}
    virtual bool Message(const char *name, void *arg) { (void)name; (void)arg; return false; }   /* SendMessage / Invoke by name */
    void Invoke(const char *method, float delay);
    void InvokeRepeating(const char *method, float delay, float rate);
    void CancelInvoke();
    void CancelInvoke(const char *method);
    bool IsInvoking(const char *method) const;
    void StartCoroutine(Coroutine *c);
    void StopCoroutine(const char *) {}   /* Unity stops only coroutines started by name: none here */
    void StopAllCoroutines();
};
MonoBehaviour *create_script(const char *name);       /* game/registry.cpp */

/* ---------------- statics ---------------- */
struct Time { static float deltaTime, time, timeSinceLevelLoad, timeScale, fixedDeltaTime, realtimeSinceStartup; static int frameCount; };
struct Application { static int loadedLevel, pendingLevel; static void LoadLevel(int n) { pendingLevel = n; } static void GarbageCollectUnusedAssets() {} static void Quit(); };
struct PlayerPrefs {
    static int GetInt(const char *key, int def = 0);
    static void SetInt(const char *key, int v);
    static float GetFloat(const char *key, float def = 0);
    static void SetFloat(const char *key, float v);
    static bool HasKey(const char *key);
    static void Save();
};
struct RaycastHit { Vector3 point, normal; float distance; Collider *collider; Transform *transform() const; };
struct Physics {
    static bool Raycast(const Vector3 &o, const Vector3 &dir, float dist = INFINITY_F, u32 mask = ~0u);
    static bool Raycast(const Vector3 &o, const Vector3 &dir, RaycastHit &hit, float dist = INFINITY_F, u32 mask = ~0u);
    static bool Raycast(const Ray &r, RaycastHit &hit, float dist = INFINITY_F, u32 mask = ~0u) { return Raycast(r.origin, r.direction, hit, dist, mask); }
};
#define DEBUG_LOG(...) plat_log(__VA_ARGS__)

/* engine (engine.cpp) */
void engine_init(void);
void engine_load_level(int n);
extern List<GameObject *> g_objects;      /* live scene objects */
extern void (*g_frameEnd)(void);          /* game hook after each frame */
#endif
