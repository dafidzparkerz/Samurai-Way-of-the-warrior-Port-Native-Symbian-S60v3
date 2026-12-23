#ifndef ENGINE_H
#define ENGINE_H
#include "unity.h"
#include "plat_api.h"
struct Pak;

void engine_add_objects(List<Object *> &objs);   /* newly made objects: Awake, then Start before their first Update */
bool engine_pak_in_use(Pak *p);
void engine_destroy_now(Object *o);

/* sound (audio.cpp) */
int  snd_play(AudioClip *c, float vol, bool loop);   /* voice or -1 */
void snd_stop(int voice);
bool snd_playing(int voice);
void snd_volume(int voice, float vol);
void snd_stop_all(void);
void music_play(AudioClip *c, float vol, bool loop);
void music_stop(void);
#endif
