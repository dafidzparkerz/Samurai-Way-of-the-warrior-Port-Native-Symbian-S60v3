/* Loading the packed Unity files (tools/pack.py) and making objects from them. */
#ifndef PAK_H
#define PAK_H
#include "unity.h"

struct PakEntry { u32 pathID, cls, off, size; };
struct Pak {
    char name[16];
    u8 *data; int size;
    int nobj; PakEntry *ent;
    int next; const char **extname; Pak **ext;
    Object **cache;                       /* assets and prefab templates, by entry index */
    bool keep;                            /* survives level changes */
    int find(u32 pid) const;
    const u8 *blob(int i) const { return data + ent[i].off; }
    Object *asset(int file, u32 pid);     /* asset or prefab template */
};
Pak *pak_get(const char *name);           /* loads once */
void pak_drop_unused(Pak *scene);         /* at a level change: frees the packs neither the new scene nor kept objects use */

/* a set of objects being made together; pointers inside the set point to the new objects */
struct Remap { List<u32> pid; List<Object *> obj; Pak *pak; Object *get(u32 p) const; };

struct FieldReader {
    const u8 *p; Pak *pak; const Remap *rm;
    int i32() { int v; memcpy(&v, p, 4); p += 4; return v; }
    float f32() { float v; memcpy(&v, p, 4); p += 4; return v; }
    bool b() { int v = i32(); return (v & 0xff) != 0; }
    void align() {}
    const char *str();
    ENG_GLOBAL Vector2 v_Vector2() { float a = f32(); return ENG_GLOBAL Vector2(a, f32()); }
    ENG_GLOBAL Vector3 v_Vector3() { float a = f32(), c = f32(); return ENG_GLOBAL Vector3(a, c, f32()); }
    ENG_GLOBAL Color v_Color() { float a = f32(), c = f32(), d = f32(); return ENG_GLOBAL Color(a, c, d, f32()); }
    ENG_GLOBAL Quaternion v_Quaternion() { float a = f32(), c = f32(), d = f32(); return ENG_GLOBAL Quaternion(a, c, d, f32()); }
    ENG_GLOBAL Rect v_Rect() { float a = f32(), c = f32(), d = f32(); return ENG_GLOBAL Rect(a, c, d, f32()); }
    Object *obj();
};

/* makes the live objects of a whole scene pack; returns the root game objects */
void pak_load_scene(Pak *p, List<GameObject *> &made);
/* makes a copy of a prefab (or of a scene object as it was loaded) */
GameObject *pak_instantiate(GameObject *src);
#endif
