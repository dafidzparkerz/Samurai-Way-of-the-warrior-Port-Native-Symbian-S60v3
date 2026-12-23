/* One program, two copies of the engine: eng_vfp (VFP float unit: E72 and other FP2 phones) and eng_soft (float
   in software: E63, E71). The launcher picks one when the game starts; this table is all it uses of the engine. */
#ifndef ENG_API_H
#define ENG_API_H
struct EngApi {
    const char *name;
    void (*init)(void);
    void (*frame)(float dt, int draw);
    int (*level)(void);
    int (*frames)(void);
    int (*can_continue)(void);
    void (*render_init)(void);
    void (*render_set_3d)(int w, int h);
    void (*snd_mix)(short *out, int n);
    unsigned short **fb; unsigned *keys; int *texMax, *tris, *px;
    double *tUpd, *tRen, *tVtx;
    int *st_verts, *st_blocks, *st_arows, *st_prows, *st_chunks;
};
EngApi *eng_vfp_api(void);
EngApi *eng_soft_api(void);
#endif
