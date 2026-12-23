/* Small base library: no STL, C++98, works with GCCE 3.4 on Symbian and gcc on the PC. */
#ifndef CORE_H
#define CORE_H
#include <stddef.h>
#include <string.h>
#include <stdarg.h>
typedef unsigned char u8; typedef signed char s8; typedef unsigned short u16; typedef short s16;
typedef unsigned int u32; typedef int s32; typedef long long s64; typedef unsigned long long u64;

/* ---- platform (pc/plat_pc.cpp or symbian/src/sam_s60.cpp) ----
   On the phone the engine is built twice into one program (with and without the VFP float unit), each copy inside
   its own namespace ENG_NS (symbian/src/eng_*.cpp); the platform's functions stay outside it. */
#ifdef ENG_NS
}
#endif
void  plat_log(const char *fmt, ...);
void *plat_load(const char *name, int *size);           /* whole file from the data folder, or 0 */
bool  plat_write(const char *name, const void *d, int n);/* small files (prefs) in the data folder */
double plat_seconds(void);
void  plat_music(const char *file, int loop, float vol);/* "" stops */
void  plat_music_volume(float vol);
void  plat_clock(int *hour, int *minute);               /* local time of day */
/* breadcrumbs: what the game is doing right now (a stage number and the object being worked on), read by the
   phone's crash watcher when the game thread dies */
extern volatile int g_crumb; extern const char *volatile g_crumbObj;
void *xalloc(size_t n);                                  /* zeroed */
void  xfree(void *p);
#ifdef ENG_NS
namespace ENG_NS {
#define ENG_GLOBAL ::ENG_NS::                            /* the engine's outermost scope */
#else
#define ENG_GLOBAL ::
#endif

int str_eq(const char *a, const char *b);
int str_ieq(const char *a, const char *b);
char *str_dup(const char *s);
int fmt(char *out, int n, const char *f, ...);
int vfmt(char *out, int n, const char *f, va_list a);

/* growable list, the C# List / ArrayList */
template <class T> struct List {
    T *d; int n, cap;
    List() : d(0), n(0), cap(0) {}
    ~List() { xfree(d); }
    void grow(int m) { if (m <= cap) return; int c = cap ? cap * 2 : 8; while (c < m) c *= 2; T *p = (T *)xalloc(sizeof(T) * c); if (n) memcpy(p, d, sizeof(T) * n); xfree(d); d = p; cap = c; }
    void Add(const T &v) { grow(n + 1); d[n++] = v; }
    void Insert(int i, const T &v) { grow(n + 1); memmove(d + i + 1, d + i, sizeof(T) * (n - i)); d[i] = v; n++; }
    void RemoveAt(int i) { memmove(d + i, d + i + 1, sizeof(T) * (n - i - 1)); n--; }
    int IndexOf(const T &v) const { for (int i = 0; i < n; i++) if (d[i] == v) return i; return -1; }
    bool Remove(const T &v) { int i = IndexOf(v); if (i < 0) return false; RemoveAt(i); return true; }
    bool Contains(const T &v) const { return IndexOf(v) >= 0; }
    void Clear() { n = 0; }
    int Count() const { return n; }
    T &operator[](int i) { return d[i]; }
    const T &operator[](int i) const { return d[i]; }
private:
    List(const List &); List &operator=(const List &);
};

/* fixed array, the C# T[] (shares storage when copied, like a reference) */
template <class T> struct Arr {
    T *d; int n;
    Arr() : d(0), n(0) {}
    void alloc(int m) { d = m ? (T *)xalloc(sizeof(T) * m) : 0; n = m; }
    int Length() const { return n; }
    T &operator[](int i) { return d[i]; }
    const T &operator[](int i) const { return d[i]; }
};
#endif
