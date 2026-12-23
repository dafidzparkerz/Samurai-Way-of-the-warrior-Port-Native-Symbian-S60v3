/* the table of engine copy eng_vfp */
#include "eng_pre.h"
#define ENG_NS eng_vfp
namespace eng_vfp {
#include "plat_api.h"
#ifdef RSTATS
extern int g_st_verts, g_st_blocks, g_st_arows, g_st_prows, g_st_chunks;
#endif
static void frame(float dt, int draw) { engine_frame(dt, draw); }
static void mix(short *o, int n) { snd_mix(o, n); }
}
EngApi *eng_vfp_api(void)
{
    using namespace eng_vfp;
    static EngApi a = { "vfp", engine_init, frame, engine_level, engine_frames, engine_can_continue, render_init, render_set_3d, mix,
                        &g_fb, &g_keys, &g_texMax, &g_rstat_tris, &g_rstat_px, &g_tUpd, &g_tRen, &g_tVtx,
#ifdef RSTATS
                        &g_st_verts, &g_st_blocks, &g_st_arows, &g_st_prows, &g_st_chunks
#else
                        0, 0, 0, 0, 0
#endif
    };
    return &a;
}
