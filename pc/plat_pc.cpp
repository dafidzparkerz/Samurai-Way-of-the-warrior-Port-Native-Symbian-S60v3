/* PC test platform: no window; frames go to .ppm files, keys come from a script.
   run <frames> [-level n] [-keys "f:KEYS f:KEYS ..."] [-shot every] [-out dir] */
#include "../src/engine.h"
#include "../src/render.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <time.h>

volatile int g_crumb; const char *volatile g_crumbObj;
static const char *g_data = "data";
static const char *g_out = "pc/out";
static FILE *g_logf;
void plat_log(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); printf("\n"); fflush(stdout); }
void *plat_load(const char *name, int *size)
{
    char p[512]; snprintf(p, sizeof p, "%s/%s", strcmp(name, "prefs.txt") ? g_data : g_out, name);   /* written files live in the output folder */
    FILE *f = fopen(p, "rb"); if (!f) return 0;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    void *d = xalloc(n + 1); if (fread(d, 1, n, f) != (size_t)n) { fclose(f); xfree(d); return 0; }
    fclose(f); if (size) *size = (int)n; return d;
}
bool plat_write(const char *name, const void *d, int n)
{
    char p[512]; snprintf(p, sizeof p, "%s/%s", g_out, name);
    FILE *f = fopen(p, "wb"); if (!f) return false; fwrite(d, 1, n, f); fclose(f); return true;
}
double plat_seconds(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
void plat_music(const char *file, int loop, float vol) { if (file[0]) plat_log("music %s loop %d vol %.2f", file, loop, vol); else plat_log("music stop"); }
void plat_music_volume(float v) { (void)v; }
void plat_clock(int *h, int *m) { time_t t = time(0); struct tm *l = localtime(&t); *h = l ? l->tm_hour : 0; *m = l ? l->tm_min : 0; }
static size_t g_mem;
void *xalloc(size_t n) { g_mem += n; return calloc(1, n ? n : 1); }
void xfree(void *p) { free(p); }

static void shot(int frame)
{
    char p[512]; snprintf(p, sizeof p, "%s/f%05d.ppm", g_out, frame);
    FILE *f = fopen(p, "wb"); if (!f) return;
    fprintf(f, "P6 %d %d 255\n", SCREEN_W, SCREEN_H);
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++) { u16 c = g_fb[i]; u8 rgb[3] = { (u8)((c >> 11) << 3), (u8)(((c >> 5) & 63) << 2), (u8)((c & 31) << 3) }; fwrite(rgb, 1, 3, f); }
    fclose(f);
}

static u32 parse_keys(const char *s)
{
    u32 k = 0;
    for (; *s && *s != ' '; s++) switch (*s) {
        case 'U': k |= K_UP; break; case 'D': k |= K_DOWN; break; case 'L': k |= K_LEFT; break; case 'R': k |= K_RIGHT; break;
        case 'F': k |= K_FIRE; break; case 'a': k |= K_A; break; case 'b': k |= K_B; break; case 'c': k |= K_C; break; case 'd': k |= K_D; break;
        case 'M': k |= K_MENU; break; case 'B': k |= K_BACK; break; case 'P': k |= K_PAUSE; break;
    }
    return k;
}

static float g_dt = 1.0f / 30; static int r3w = 320;
/* stack depth: the phone's stack is 80 KB, the PC's 8 MB, so a deep call chain only fails there. A 1 MB area below
   main is painted; after each frame the deepest word changed tells how much was used. */
enum { PAINT = 1 << 20 };
static unsigned char *g_paintLo, *g_paintHi;
__attribute__((noinline)) static void paint_stack()
{
    volatile unsigned char b[PAINT]; for (int i = 0; i < PAINT; i++) b[i] = 0xA5;
    g_paintLo = (unsigned char *)b; g_paintHi = (unsigned char *)b + PAINT;
}
static int stack_used(unsigned char *top)
{
    unsigned char *p = g_paintLo; while (p < g_paintHi && *p == 0xA5) p++;
    return (int)(top - p);
}
int main(int argc, char **argv)
{
    int frames = 100, level = -1, every = 0; const char *keys = "";
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-level")) level = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-keys")) keys = argv[++i];
        else if (!strcmp(argv[i], "-shot")) every = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-r3")) { int w = atoi(argv[++i]); r3w = w; }
        else if (!strcmp(argv[i], "-tex")) g_texMax = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-dt")) g_dt = atoi(argv[++i]) / 1000.0f;
        else if (!strcmp(argv[i], "-out")) g_out = argv[++i];
        else if (!strcmp(argv[i], "-data")) g_data = argv[++i];
        else if (!strcmp(argv[i], "-rand")) i++;
        else frames = atoi(argv[i]);
    }
    (void)g_logf;
    int rnd = 0; unsigned rs = 1;
    for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "-rand")) rs = atoi(argv[i + 1]), rnd = 1;
    unsigned char top; paint_stack(); int smax = 0;
    render_init();
    engine_init(); render_set_3d(r3w, r3w * 3 / 4);
    if (level >= 0) engine_load_level(level);
    /* key script: "start:keys" pairs; keys held from that frame on */
    double t0 = plat_seconds(), busy = 0;
    for (int f = 0; f < frames; f++) {
        const char *p = keys; u32 k = 0;
        while (*p) {
            int at = atoi(p); const char *c = strchr(p, ':'); if (!c) break;
            if (f >= at) k = parse_keys(c + 1);
            p = strchr(c, ' '); if (!p) break; p++;
        }
        if (rnd && f % 6 == 0) { static const u32 m[] = { K_UP, K_DOWN, K_LEFT, K_RIGHT, K_FIRE, K_A, K_B, K_C, K_D };
            k = 0; for (int j = 0; j < 9; j++) { rs = rs * 1103515245u + 12345u; if ((rs >> 16) % 4 == 0) k |= m[j]; } g_keys = k; }
        else if (!rnd) g_keys = k;
        double a = plat_seconds();
        engine_frame(g_dt);
        { static s16 snd[4096]; int n = (int)(22050 * g_dt); if (n > 4096) n = 4096; snd_mix(snd, n); }   /* as the phone: the mixer runs too */
        busy += plat_seconds() - a;
        { int u = stack_used(&top); if (u > smax) { smax = u; plat_log("stack: %d bytes at frame %d (level %d)", u, f, engine_level()); } }
        if ((every && f % every == 0) || f == frames - 1) shot(f);
    }
#ifdef RSTATS
    { extern int g_st_verts, g_st_blocks, g_st_arows, g_st_prows, g_st_chunks; plat_log("last frame: verts %d, chunks %d, affine rows %d, perspective rows %d, blocks %d", g_st_verts, g_st_chunks, g_st_arows, g_st_prows, g_st_blocks); }
#endif
    plat_log("per frame: game %.2f ms, 3D %.2f ms (vertices %.2f)", g_tUpd * 1000 / frames, g_tRen * 1000 / frames, g_tVtx * 1000 / frames);
    plat_log("%d frames, %.2f ms per frame, last frame %d tris %d px, mem %d KB", frames, busy * 1000 / frames, g_rstat_tris, g_rstat_px, (int)(g_mem >> 10));
    (void)t0;
    return 0;
}
