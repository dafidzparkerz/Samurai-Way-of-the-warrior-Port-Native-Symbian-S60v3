/* ARM profiling harness: the engine as the E63 runs it (ARMv5, float in software), without Symbian, for tools/armprof/prof.py
   (an ARM emulator). The platform calls go to the emulator through svc. */
#include <stddef.h>
#include <string.h>
#include "../../src/plat_api.h"
#include "../../src/engine.h"

static int sys(int n, int a = 0, int b = 0)
{
    register int r0 asm("r0") = a; register int r1 asm("r1") = b; register int r7 asm("r7") = n;
    asm volatile("swi 0" : "+r"(r0) : "r"(r1), "r"(r7) : "memory");
    return r0;
}
enum { S_LOG = 1, S_SIZE, S_READ, S_FRAME, S_EXIT, S_KEYS, S_ARG };

/* heap: first fit over a block list, enough for the engine */
/* heap bounds come from prof.py (S_ARG 4, 5) */
struct Blk { size_t size; Blk *next; };            /* size of a free block, including this header */
static Blk *g_free; static size_t g_used, g_peak;
static void heap_init(void) { g_free = (Blk *)(size_t)sys(S_ARG, 4); g_free->size = (size_t)sys(S_ARG, 5) - (size_t)g_free; g_free->next = 0; }
void *xalloc(size_t n)
{
    size_t need = (n + sizeof(size_t) + 15) & ~(size_t)15;
    for (Blk **pp = &g_free; *pp; pp = &(*pp)->next) {
        Blk *b = *pp;
        if (b->size < need) continue;
        if (b->size - need >= 32) { Blk *r = (Blk *)((char *)b + need); r->size = b->size - need; r->next = b->next; *pp = r; b->size = need; }
        else *pp = b->next;
        g_used += b->size; if (g_used > g_peak) g_peak = g_used;
        void *p = (char *)b + sizeof(size_t); memset(p, 0, b->size - sizeof(size_t)); return p;
    }
    sys(S_LOG, (int)"out of memory"); sys(S_EXIT, 1); return 0;
}
void xfree(void *p)
{
    if (!p) return;
    Blk *b = (Blk *)((char *)p - sizeof(size_t)); g_used -= b->size;
    /* keep the list sorted by address and merge neighbours */
    Blk **pp = &g_free; while (*pp && *pp < b) pp = &(*pp)->next;
    b->next = *pp; *pp = b;
    if (b->next && (char *)b + b->size == (char *)b->next) { b->size += b->next->size; b->next = b->next->next; }
    if (pp != &g_free) { Blk *prev = (Blk *)((char *)pp - offsetof(Blk, next)); if ((char *)prev + prev->size == (char *)b) { prev->size += b->size; prev->next = b->next; } }
}
void *operator new(size_t n) { return xalloc(n); }
void *operator new[](size_t n) { return xalloc(n); }
void operator delete(void *p) { xfree(p); }
void operator delete[](void *p) { xfree(p); }

void plat_log(const char *f, ...) { char b[512]; va_list a; va_start(a, f); vfmt(b, sizeof b, f, a); va_end(a); sys(S_LOG, (int)b); }
void *plat_load(const char *name, int *size) { int n = sys(S_SIZE, (int)name); if (n < 0) return 0; char *p = (char *)xalloc(n + 1); sys(S_READ, (int)name, (int)p); if (size) *size = n; return p; }
bool plat_write(const char *, const void *, int) { return true; }
volatile int g_crumb; const char *volatile g_crumbObj;
static double g_now;
double plat_seconds(void) { return g_now; }
void plat_music(const char *, int, float) {}
void plat_music_volume(float) {}
void plat_clock(int *h, int *m) { *h = 12; *m = 0; }

extern "C" {
void *memcpy(void *d, const void *s, size_t n) { char *a = (char *)d; const char *b = (const char *)s; if (!(((size_t)a | (size_t)b | n) & 3)) { int *x = (int *)a; const int *y = (const int *)b; for (n >>= 2; n--; ) *x++ = *y++; return d; } while (n--) *a++ = *b++; return d; }
void *memmove(void *d, const void *s, size_t n) { char *a = (char *)d; const char *b = (const char *)s; if (a < b) while (n--) *a++ = *b++; else while (n--) a[n] = b[n]; return d; }
void *memset(void *d, int c, size_t n) { char *a = (char *)d; if (!(((size_t)a | n) & 3)) { unsigned v = (c & 255) * 0x01010101u; unsigned *x = (unsigned *)a; for (n >>= 2; n--; ) *x++ = v; return d; } while (n--) *a++ = (char)c; return d; }
int __cxa_guard_acquire(int *g) { return !*g; }
void __cxa_guard_release(int *g) { *g = 1; }
void __cxa_guard_abort(int *) {}
void __cxa_pure_virtual(void) { sys(S_LOG, (int)"pure virtual"); sys(S_EXIT, 2); }
int __aeabi_atexit(void *, void (*)(void *), void *) { return 0; }
int __cxa_atexit(void (*)(void *), void *, void *) { return 0; }
void *__dso_handle;
void abort(void) { sys(S_EXIT, 3); for (;;) ; }
}

extern int g_st_verts, g_st_blocks;
typedef void (*Ctor)(void);
extern Ctor __init_array_start[], __init_array_end[];
extern "C" void hmain(void)
{
    heap_init();
    for (Ctor *c = __init_array_start; c < __init_array_end; c++) (*c)();
    int level = sys(S_ARG, 0), frames = sys(S_ARG, 1), r3w = sys(S_ARG, 2); g_texMax = sys(S_ARG, 3);
    render_init(); engine_init(); render_set_3d(r3w, r3w * 3 / 4);
    if (level >= 0) engine_load_level(level);
    float dt = sys(S_ARG, 6) / 1000.0f; if (dt <= 0) dt = 1.0f / 15;
    static s16 snd[4096];
    for (int f = 0; f < frames; f++) {
        g_keys = (u32)sys(S_KEYS, f);
        sys(S_FRAME, f);
        engine_frame(dt); g_now += dt;
        { int n = (int)(22050 * dt); if (n > 4096) n = 4096; snd_mix(snd, n); }
    }
    sys(S_FRAME, frames);
    plat_log("heap peak %d KB, tris %d px %d, verts %d blocks %d", (int)(g_peak >> 10), g_rstat_tris, g_rstat_px, g_st_verts, g_st_blocks);
    sys(S_EXIT, 0);
}
