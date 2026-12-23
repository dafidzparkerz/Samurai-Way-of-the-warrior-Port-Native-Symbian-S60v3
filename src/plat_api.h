/* What the platform layer (pc/plat_pc.cpp, symbian/src/sam_s60.cpp) sees of the engine: no Unity types here,
   so it can be included next to the system headers (Symbian has its own class Time). */
#ifndef PLAT_API_H
#define PLAT_API_H
#include "core.h"

/* input given by the platform each frame */
enum {
    K_UP = 1, K_DOWN = 2, K_LEFT = 4, K_RIGHT = 8, K_FIRE = 16,     /* navigation key */
    K_A = 32, K_B = 64, K_C = 128, K_D = 256,                     /* attack left / forward / right / back (4 5 6 8) */
    K_MENU = 512, K_BACK = 1024, K_PAUSE = 2048, K_ANY = 4096
};
extern u32 g_keys, g_keysPrev;
inline bool key_down(u32 k) { return (g_keys & k) != 0; }
inline bool key_hit(u32 k) { return (g_keys & k) && !(g_keysPrev & k); }

/* screen */
enum { SCREEN_W = 320, SCREEN_H = 240 };
extern u16 *g_fb;                         /* SCREEN_W x SCREEN_H, rgb565 */

/* engine */
void engine_init(void);
void engine_frame(float dt, int draw = 1); /* one game step, then (draw) the picture into g_fb */
int engine_level(void);                   /* the scene shown */
int engine_frames(void);
int engine_can_continue(void);
extern int g_texMax;                     /* textures bigger than this are halved when loaded (set before engine_init) */            /* the hero is dead and a key would restart at the last check point */
void render_init(void);
void render_set_3d(int w, int h);         /* resolution of the 3D picture (stretched to the screen) */
extern int g_rstat_tris, g_rstat_px;
extern double g_tUpd, g_tRen, g_tVtx;    /* time sums for the log */
void snd_mix(s16 *out, int n);           /* mono 22050 Hz, called by the platform */
#endif
