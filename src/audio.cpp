/* Sound effects mixer (mono 22050 Hz) and music through the platform's MP3 player. */
#include "engine.h"

enum { NVOICE = 12 };
struct Voice { AudioClip *c; int pos; int vol; bool loop; int id; };   /* pos in 1/256 samples, vol 0..256 */
static Voice g_v[NVOICE];
static int g_nextid = 1;
static AudioClip *g_music;
volatile int g_sndlock;

int snd_play(AudioClip *c, float vol, bool loop)
{
    if (!c) return -1;
    if (c->music) { music_play(c, vol, loop); return -1; }
    if (!c->pcm || c->nsamples <= 0) return -1;
    int best = -1;
    for (int i = 0; i < NVOICE; i++) if (!g_v[i].c) { best = i; break; }
    if (best < 0) {                       /* the oldest one that does not loop */
        int lo = 0x7fffffff;
        for (int i = 0; i < NVOICE; i++) if (!g_v[i].loop && g_v[i].id < lo) { lo = g_v[i].id; best = i; }
        if (best < 0) return -1;
    }
    Voice v; v.c = c; v.pos = 0; v.vol = (int)(Mathf::Clamp01(vol) * 256); v.loop = loop; v.id = g_nextid++;
    g_v[best] = v;
    return v.id;
}
static Voice *find(int id) { if (id <= 0) return 0; for (int i = 0; i < NVOICE; i++) if (g_v[i].c && g_v[i].id == id) return &g_v[i]; return 0; }
void snd_stop(int id) { Voice *v = find(id); if (v) v->c = 0; }
bool snd_playing(int id) { return find(id) != 0; }
void snd_volume(int id, float vol) { Voice *v = find(id); if (v) v->vol = (int)(Mathf::Clamp01(vol) * 256); }
void snd_stop_all(void) { for (int i = 0; i < NVOICE; i++) g_v[i].c = 0; }

void snd_mix(s16 *out, int n)
{
    static int acc[2048];
    while (n > 0) {
        int m = n > 2048 ? 2048 : n;
        memset(acc, 0, m * 4);
        for (int i = 0; i < NVOICE; i++) {
            Voice &v = g_v[i];
            AudioClip *c = v.c;
            if (!c) continue;
            int step = (c->freq << 8) / 22050;
            for (int k = 0; k < m; k++) {
                int s = v.pos >> 8;
                if (s >= c->nsamples) { if (v.loop) { v.pos = 0; s = 0; } else { v.c = 0; break; } }
                acc[k] += (c->pcm[s] * v.vol) >> 8;
                v.pos += step;
            }
        }
        for (int k = 0; k < m; k++) { int s = acc[k]; out[k] = (s16)(s > 32767 ? 32767 : s < -32768 ? -32768 : s); }
        out += m; n -= m;
    }
}

void music_play(AudioClip *c, float vol, bool loop)
{
    if (!c || !c->music) return;
    g_music = c;
    plat_music(c->file, loop ? 1 : 0, vol);
}
void music_stop(void) { g_music = 0; plat_music("", 0, 0); }

/* AudioSource */
void AudioSource::Play()
{
    Stop();
    if (!clip) return;
    if (clip->music) { music_play(clip, volume, loop); voice = -2; return; }
    voice = snd_play(clip, volume, loop);
}
void AudioSource::Stop()
{
    if (voice == -2) { if (clip && clip->music) music_stop(); }
    else if (voice >= 0) snd_stop(voice);
    voice = -1;
}
bool AudioSource::isPlaying() const { return voice == -2 || (voice >= 0 && snd_playing(voice)); }
void AudioSource::PlayOneShot(AudioClip *c, float vol) { snd_play(c, vol * volume, false); }
void AudioSource::setVolume(float v) { volume = v; if (voice == -2) plat_music_volume(v); else if (voice >= 0) snd_volume(voice, v); }
void AudioSource::PlayClipAtPoint(AudioClip *c, const Vector3 &pos, float vol) { (void)pos; snd_play(c, vol, false); }
