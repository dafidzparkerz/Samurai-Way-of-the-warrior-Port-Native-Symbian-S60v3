#ifndef RENDER_H
#define RENDER_H
#include "unity.h"
void render_track(Renderer *r);
void render_untrack(Renderer *r);
void render_frame(void);                  /* all cameras, then the 2D layer (hud.cpp) */
void render_init(void);
void render_flush(void);
void render_set_3d(int w, int h);           /* 3D resolution, at most the screen */                  /* forget material caches (assets freed) */

/* 2D drawing on the 320x240 screen, used by the HUD and menus */
void draw_image(Texture2D *t, int sx, int sy, int sw, int sh, int dx, int dy, int dw, int dh, float alpha = 1, u32 tint = 0xffffff);
void draw_fill(int x, int y, int w, int h, u16 c565, float alpha = 1);
extern void (*g_draw2d)(void);
extern void (*g_draw3d)(Camera *);         /* per camera after the scene: world sprites */
void render_quad(const Vector3 *p, const Vector2 *uv, Material *m);
bool render_world_to_screen(Camera *cam, const Vector3 &p, float &sx, float &sy);
extern float g_fovScale, g_orthoPan; extern int g_orthoZoom; extern u16 *g_sideArt;            /* set by the game: HUD drawn after the 3D picture */
extern int g_rstat_tris, g_rstat_px;
#endif
