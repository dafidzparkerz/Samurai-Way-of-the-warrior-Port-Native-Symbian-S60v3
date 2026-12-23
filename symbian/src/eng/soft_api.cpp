/* the table of engine copy eng_soft */
#include "eng_pre.h"
#define ENG_NS eng_soft
namespace eng_soft {
#include "plat_api.h"
#ifdef RSTATS
extern int g_st_verts, g_st_blocks, g_st_arows, g_st_prows, g_st_chunks;
#endif
static void frame(float dt, int draw) { engine_frame(dt, draw); }
static void mix(short *o, int n) { snd_mix(o, n); }
}
EngApi *eng_soft_api(void)
{
    using namespace eng_soft;
    static EngApi a = { "soft", engine_init, frame, engine_level, engine_frames, engine_can_continue, render_init, render_set_3d, mix,
                        &g_fb, &g_keys, &g_texMax, &g_rstat_tris, &g_rstat_px, &g_tUpd, &g_tRen, &g_tVtx,
#ifdef RSTATS
                        &g_st_verts, &g_st_blocks, &g_st_arows, &g_st_prows, &g_st_chunks
#else
                        0, 0, 0, 0, 0
#endif
    };
    return &a;
}

/* the launcher's own text formatting uses the soft copy's (it works on every phone) */
int vfmt(char *out, int n, const char *f, va_list a) { return eng_soft::vfmt(out, n, f, a); }
int fmt(char *out, int n, const char *f, ...) { va_list a; va_start(a, f); int r = eng_soft::vfmt(out, n, f, a); va_end(a); return r; }
