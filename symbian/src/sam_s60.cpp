/* Samurai: Way of the Warrior on S60 3rd Edition FP2 (Nokia E72, 320 x 240 landscape).
   One thread: a high resolution timer runs a game frame (engine_frame), the picture (RGB565) goes to the screen
   by direct screen access; sound effects are mixed into a 22050 Hz PCM stream, the music is MP3 played by the phone. */
#include <eikstart.h>
#include <eikenv.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <aknutils.h>
#include <bitstd.h>
#include <bitdev.h>
#include <coecntrl.h>
#include <fbs.h>
#include <e32keys.h>
#include <e32math.h>
#include <hal.h>
#include <f32file.h>
#include <e32std.h>
#include <w32std.h>
#include <mdaaudiooutputstream.h>
#include <mdaaudiosampleplayer.h>
#include <mda/common/audio.h>
#include "plat_api.h"
#include "eng/eng_api.h"
/* the engine copy in use (eng_vfp on phones with a VFP float unit, eng_soft on the others): everything below goes through it */
static EngApi *gEng;
#define engine_init() gEng->init()
#define engine_frame(a, b) gEng->frame(a, b)
#define engine_level() (gEng ? gEng->level() : -1)
#define engine_frames() (gEng ? gEng->frames() : -1)
#define engine_can_continue() gEng->can_continue()
#define render_init() gEng->render_init()
#define render_set_3d(w, h) gEng->render_set_3d(w, h)
#define snd_mix(o, n) gEng->snd_mix(o, n)
#define g_fb (*gEng->fb)
#define g_keys (*gEng->keys)
#define g_texMax (*gEng->texMax)
#define g_rstat_tris (*gEng->tris)
#define g_rstat_px (*gEng->px)
#define g_tUpd (*gEng->tUpd)
#define g_tRen (*gEng->tRen)
#define g_tVtx (*gEng->tVtx)
#define g_st_verts (*gEng->st_verts)
#define g_st_blocks (*gEng->st_blocks)
#define g_st_arows (*gEng->st_arows)
#define g_st_prows (*gEng->st_prows)
#define g_st_chunks (*gEng->st_chunks)

const TUid KUidSam = { 0xE0A7B00B };
#ifdef E6                                 /* E6: the build for the Nokia E6 (Symbian^3, 640 x 480, touch, no soft keys) */
#define SAM_VERSION "Samurai WotW S60v3 port 1.0 E6"
#define SAM_V L"v1.0 E6"
#include "e6gl.h"
enum { KZ = 2 };                          /* the launcher is drawn at twice the size */
#else
#define SAM_VERSION "Samurai WotW S60v3 port 1.0"
#define SAM_V L"v1.0"
enum { KZ = 1 };
#endif
static TInt gFpErr;                       /* User::SetFloatingPointMode: not KErrNone on phones without a VFP unit (E63, E71) */

/* ---------------------------------------------------------------- log: kept in RAM, written between levels */
static RFs gFs; static RFile gLog; static TBool gLogOpen; static char gLogBuf[16384]; static TInt gLogLen;
static char gDir[32];                     /* "e:\data\samurai\" */
static void LogFlush()
{
    if (!gLogOpen || !gLogLen) return;
    gLog.Write(TPtrC8((const TUint8 *)gLogBuf, gLogLen)); gLog.Flush(); gLogLen = 0;
}
void plat_log(const char *f, ...)
{
    char b[300]; va_list a; va_start(a, f); TInt n = vfmt(b, sizeof b, f, a); va_end(a);
    if (gLogLen + n + 2 > (TInt)sizeof gLogBuf) LogFlush();
    if (gLogLen + n + 2 > (TInt)sizeof gLogBuf) return;
    Mem::Copy(gLogBuf + gLogLen, b, n); gLogLen += n; gLogBuf[gLogLen++] = '\r'; gLogBuf[gLogLen++] = '\n';
}
volatile int g_crumb; const char *volatile g_crumbObj;
static void ExcHandler(TExcType t)
{
    plat_log("*** EXCEPTION %d at level %d frame %d", (int)t, engine_level(), engine_frames());
    LogFlush(); User::Panic(_L("SAMURAI"), (TInt)t);
}

/* ---------------------------------------------------------------- services for the engine */
void *xalloc(size_t n) { void *p = User::AllocZ(n ? n : 1); if (!p) { plat_log("out of memory: %d bytes", (int)n); LogFlush(); User::Panic(_L("SAMURAI-MEM"), (TInt)n); } return p; }
void xfree(void *p) { User::Free(p); }
static TInt FileName(const char *name, TDes &o)
{
    o.Zero();
    for (const char *s = gDir; *s; s++) o.Append(*s);
    for (; *name; name++) { if (o.Length() >= o.MaxLength()) return KErrBadName; o.Append(*name == '/' ? '\\' : *name); }
    return KErrNone;
}
void *plat_load(const char *name, int *size)
{
    TFileName n; RFile f; TInt len = 0; void *d = 0;
    if (FileName(name, n) || f.Open(gFs, n, EFileRead | EFileShareReadersOnly)) return 0;
    if (f.Size(len) == KErrNone && (d = User::Alloc(len + 1)) != 0) {
        TPtr8 p((TUint8 *)d, len);
        if (f.Read(p, len) != KErrNone || p.Length() != len) { User::Free(d); d = 0; } else ((char *)d)[len] = 0;
    }
    f.Close();
    if (!d) { plat_log("cannot read %s (%d bytes)", name, (int)len); return 0; }
    if (size) *size = len;
    return d;
}
bool plat_write(const char *name, const void *d, int n)
{
    TFileName fn; RFile f;
    if (FileName(name, fn) || f.Replace(gFs, fn, EFileWrite)) return false;
    TInt r = f.Write(TPtrC8((const TUint8 *)d, n)); f.Close(); return r == KErrNone;
}
double plat_seconds(void)
{
    static TInt freq; if (!freq && (HAL::Get(HALData::EFastCounterFrequency, freq) || freq <= 0)) freq = 1000;
    static TUint32 last; static TUint64 sum; TUint32 now = User::FastCounter();
    sum += now - last; last = now;
    return (double)sum / (double)freq;
}
void plat_clock(int *h, int *m)
{
    TTime t; t.HomeTime(); TDateTime d = t.DateTime(); *h = d.Hour(); *m = d.Minute();
}

/* music: the game asks, the view applies it once per frame (never from inside the game's own call) */
static char gMusWant[40], gMusHave[40]; static TInt gMusLoop; static float gMusVol = 1; static TBool gMusDirty;
void plat_music(const char *file, int loop, float vol)
{
    TInt i = 0; for (; file[i] && i < 39; i++) gMusWant[i] = file[i]; gMusWant[i] = 0;
    gMusLoop = loop; gMusVol = vol; gMusDirty = ETrue;
}
void plat_music_volume(float vol) { gMusVol = vol; }

/* ---------------------------------------------------------------- sound effects: mono 22050 Hz stream
   The stream is never reused after a stop or an error (a phone tone or note takes the sound away): it is deleted
   and made again from Poll, outside its own callbacks. */
static void LogNow(const char *s, TInt e) { plat_log("%s %d", s, (int)e); LogFlush(); }
class CSamAudio : public CBase, public MMdaAudioOutputStreamCallback
{
public:
    enum { KBufs = 3, KLen = 1024 };
    ~CSamAudio() { Drop(); }
    void Start()
    {
        if (iStream) return;
        TRAPD(e, iStream = CMdaAudioOutputStream::NewL(*this, EMdaPriorityNormal, EMdaPriorityPreferenceTime));
        if (e) { iStream = 0; LogNow("audio NewL", e); iRetry = 300; return; }
        iSet.Query();
        iSet.iSampleRate = TMdaAudioDataSettings::ESampleRate22050Hz; iSet.iChannels = TMdaAudioDataSettings::EChannelsMono; iSet.iFlags = TMdaAudioDataSettings::ENoNetworkRouting;
        iState = EOpening; iStream->Open(&iSet);
    }
    void Stop() { iRetry = 0; Drop(); }                                   /* to the background */
    void Resume() { iRetry = 1; }
    void Poll()
    {
        if (iDead) { Drop(); iRetry = 60; }                                /* taken away: a new stream in 2 s */
        if (!iStream && iRetry > 0 && --iRetry == 0) Start();
    }
    void MaoscOpenComplete(TInt e)
    {
        if (e) { LogNow("audio open", e); iDead = ETrue; return; }
        TRAP(e, iStream->SetAudioPropertiesL(TMdaAudioDataSettings::ESampleRate22050Hz, TMdaAudioDataSettings::EChannelsMono));
        iStream->SetVolume(iStream->MaxVolume() * 3 / 4);
        iState = EPlaying;
        for (TInt i = 0; i < KBufs; i++) Feed(i);
    }
    void MaoscBufferCopied(TInt e, const TDesC8 &b)
    {
        if (e || iState != EPlaying || iDead) return;
        for (TInt i = 0; i < KBufs; i++) if (b.Ptr() == (const TUint8 *)iBuf[i]) { Feed(i); return; }
    }
    void MaoscPlayComplete(TInt e) { if (iState == EPlaying) { LogNow("audio stopped", e); iDead = ETrue; } iState = EIdle; }
private:
    void Drop()
    {
        if (!iStream) { iDead = EFalse; return; }
        iState = EStopping; iStream->Stop();
        delete iStream; iStream = 0; iState = EIdle; iDead = EFalse;
    }
    void Feed(TInt i) { g_crumb = 6; snd_mix(iBuf[i], KLen); iDes[i].Set((const TUint8 *)iBuf[i], KLen * 2); TRAPD(e, iStream->WriteL(iDes[i])); if (e) iDead = ETrue; }
    enum { EIdle, EOpening, EPlaying, EStopping };
    CMdaAudioOutputStream *iStream; TMdaAudioDataSettings iSet; TInt16 iBuf[KBufs][KLen]; TPtrC8 iDes[KBufs]; TInt iState, iRetry; TBool iDead;
};

/* ---------------------------------------------------------------- music: MP3 files through the phone's player
   Same rule: closed when the game goes to the background or the player reports an error, opened again from Poll. */
class CSamMusic : public CBase, public MMdaAudioPlayerCallback
{
public:
    ~CSamMusic() { Close(); }
    void Poll(TBool fg)
    {
        if (!fg) return;
        if (iFailed) { iFailed = EFalse; Close(); iWait = 60; }
        if (iWait > 0 && --iWait == 0 && gMusWant[0]) gMusDirty = ETrue;
        if (gMusDirty && !iWait) {
            gMusDirty = EFalse;
            TBool same = !Mem::Compare((const TUint8 *)gMusWant, User::StringLength((const TUint8 *)gMusWant), (const TUint8 *)gMusHave, User::StringLength((const TUint8 *)gMusHave));
            if (!gMusWant[0]) { Close(); gMusHave[0] = 0; }
            else if (!same || !iPlayer) { Close(); Open(); }
            else if (iReady && !iPlaying) { iPlayer->SetPosition(TTimeIntervalMicroSeconds(0)); iPlayer->Play(); iPlaying = ETrue; }
        }
        if (iReady && iPlayer) {
            TInt v = (TInt)(iMax * (gMusVol < 0 ? 0 : gMusVol > 1 ? 1 : gMusVol) * 0.8f);
            if (v != iVol) { iVol = v; iPlayer->SetVolume(v); }
        }
    }
    void Pause() { Close(); iWait = 0; }                                   /* to the background: let go of the player */
    void Resume() { if (gMusWant[0] && iLoop) gMusDirty = ETrue; }         /* a looping song starts again; a one-shot one stays over */
    void MapcInitComplete(TInt e, const TTimeIntervalMicroSeconds &)
    {
        g_crumb = 7;
        if (e) { plat_log("music %s: error %d", gMusHave, e); LogFlush(); iFailed = ETrue; return; }
        iReady = ETrue; iMax = iPlayer->MaxVolume(); iVol = -1;
        if (iLoop) iPlayer->SetRepeats(KMdaRepeatForever, TTimeIntervalMicroSeconds(0));
        iPlayer->SetVolume(0); iPlayer->Play(); iPlaying = ETrue;
    }
    void MapcPlayComplete(TInt e)
    {
        iPlaying = EFalse;
        if (e != KErrNone) { LogNow("music stopped", e); if (iLoop) iFailed = ETrue; }
    }
private:
    void Open()
    {
        TInt i = 0; for (; gMusWant[i]; i++) gMusHave[i] = gMusWant[i]; gMusHave[i] = 0;
        TFileName n; if (FileName(gMusHave, n)) return;
        iLoop = gMusLoop; iReady = iPlaying = EFalse;
        TRAPD(e, iPlayer = CMdaAudioPlayerUtility::NewFilePlayerL(n, *this, EMdaPriorityNormal, EMdaPriorityPreferenceTime));
        if (e) { LogNow("music player", e); iPlayer = 0; }
    }
    void Close() { if (iPlayer) { if (iPlaying) iPlayer->Stop(); iPlayer->Close(); delete iPlayer; iPlayer = 0; } iReady = iPlaying = EFalse; }
    CMdaAudioPlayerUtility *iPlayer; TBool iReady, iPlaying, iFailed; TInt iMax, iVol, iLoop, iWait;
};

/* ---------------------------------------------------------------- frame clock */
class CSamClock : public CActive
{
public:
    CSamClock(TCallBack cb) : CActive(EPriorityIdle), iCb(cb) { CActiveScheduler::Add(this); }
    ~CSamClock() { Cancel(); iT.Close(); }
    void StartL() { if (IsActive()) { iRun = ETrue; return; } if (!iT.Handle()) User::LeaveIfError(iT.CreateLocal()); HAL::Get(HALData::ENanoTickPeriod, iUs); if (iUs <= 0) iUs = 1000; iNext = User::NTickCount(); iRun = ETrue; Arm(); }
    void Halt() { iRun = EFalse; Cancel(); }
private:
    void Arm()
    {
        TInt frame = 30000 / iUs, wait; TUint now = User::NTickCount();         /* at most 33 pictures a second */
        iNext += frame; wait = (TInt)(iNext - now);
        if (wait < 1) { wait = 1; iNext = now; }
        if (wait > frame) { wait = frame; iNext = now + frame; }
        iT.HighRes(iStatus, wait * iUs); SetActive();
    }
    void RunL() { iCb.CallBack(); if (iRun && !IsActive()) Arm(); }
    void DoCancel() { iT.Cancel(); }
    RTimer iT; TCallBack iCb; TUint iNext; TInt iUs; TBool iRun;
};

/* ---------------------------------------------------------------- launcher settings */
enum { KKeys = 11 };
struct SAction { const char *iName; TInt iBit, iKey, iAlt, iAlt2; };              /* iAlt: other keys that do the same while the action keeps its default key */
static const SAction KAct[KKeys] = {
    { "Walk up", K_UP, EStdKeyUpArrow, '2', 'T' }, { "Walk down", K_DOWN, EStdKeyDownArrow, 0, 0 },
    { "Walk left", K_LEFT, EStdKeyLeftArrow, 0, 0 }, { "Walk right", K_RIGHT, EStdKeyRightArrow, 0, 0 },
    { "OK / Select", K_FIRE, EStdKeyDevice3, EStdKeyEnter, 0 },
    { "Slash right to left", K_A, 'F', '4', 'D' }, { "Slash forward", K_B, 'G', '5', EStdKeySpace },
    { "Slash left to right", K_C, 'H', '6', 'J' }, { "Slash forward (2)", K_D, 'B', '8', 0 },
#ifdef E6
    { "Game menu", K_MENU, 'P', EStdKeyDevice0, 0 }, { "Combo list", K_BACK, EStdKeyBackspace, 'Q', EStdKeyDevice1 } };
#else
    { "Game menu", K_MENU, EStdKeyDevice0, 0, 0 }, { "Combo list", K_BACK, EStdKeyDevice1, EStdKeyBackspace, 0 } };
#endif
enum { KRes = 5, KSkips = 4 };
static const TInt KResW[KRes] = { 320, 288, 256, 224, 160 };
static const char *const KResName[KRes] = { "320x240", "288x216", "256x192", "224x168", "160x120" };
static const char *const KSkipName[KSkips] = { "AUTO", "OFF", "1", "2" };
const TInt KMagic = 0x53414d31;                                                       /* "SAM1" */
#ifdef E6
struct SCfg { TInt iMagic, iKey[KKeys], iRes, iSkip, iHud, iTex, iWay; };          /* iWay 10 not tried, 11 graphics chip being tried, 12 chip good, 13 chip not good */
#else
struct SCfg { TInt iMagic, iKey[KKeys], iRes, iSkip, iHud, iTex; };
#endif                  /* iTex 0 fast (textures at most 512), 1 sharp */                /* iSkip 0 auto, 1 never, 2 3 always 1 or 2 */
static SCfg gCfg;
static void DefaultKeys() { for (TInt i = 0; i < KKeys; i++) gCfg.iKey[i] = KAct[i].iKey; }
static void KeyName(TInt k, TDes &o)
{
    static const struct { TInt iK; const char *iN; } n[] = { { 0, "-" }, { EStdKeyUpArrow, "Up" }, { EStdKeyDownArrow, "Down" }, { EStdKeyLeftArrow, "Left" }, { EStdKeyRightArrow, "Right" },
        { EStdKeyDevice3, "OK" }, { EStdKeyDevice0, "Left soft" }, { EStdKeyDevice1, "Right soft" }, { EStdKeyYes, "Call" }, { EStdKeyBackspace, "Backspace" }, { EStdKeyEnter, "Enter" },
        { EStdKeySpace, "Space" }, { EStdKeyHash, "#" }, { EStdKeyNkpAsterisk, "*" }, { EStdKeyLeftShift, "Shift" }, { EStdKeyRightShift, "R. shift" }, { EStdKeyLeftFunc, "Fn" },
        { EStdKeyRightFunc, "R. fn" }, { EStdKeyLeftCtrl, "Ctrl" }, { EStdKeyRightCtrl, "R. ctrl" }, { EStdKeyLeftAlt, "Alt" }, { EStdKeyTab, "Tab" }, { EStdKeyComma, "," },
        { EStdKeyFullStop, "." }, { EStdKeyIncVolume, "Vol +" }, { EStdKeyDecVolume, "Vol -" }, { EStdKeyApplication0, "Menu" } };
    for (TUint i = 0; i < sizeof n / sizeof *n; i++) if (n[i].iK == k) { o.Copy(TPtrC8((const TUint8 *)n[i].iN)); return; }
    if ((k >= '0' && k <= '9') || (k >= 'A' && k <= 'Z')) { o.Zero(); o.Append(k); } else o.Format(_L("Key %d"), k);
}
static void LoadCfg()
{
    Mem::FillZ(&gCfg, sizeof gCfg); DefaultKeys(); gCfg.iMagic = KMagic; gCfg.iRes = 2; gCfg.iSkip = 0; gCfg.iHud = 0;
    TFileName n; RFile f;
    if (!gDir[0] || FileName("launcher.cfg", n) || f.Open(gFs, n, EFileRead)) return;
    SCfg c; TPckg<SCfg> p(c);
    if (f.Read(p) == KErrNone && p.Length() == sizeof c && c.iMagic == KMagic) gCfg = c;
    f.Close();
    if (gCfg.iRes < 0 || gCfg.iRes >= KRes) gCfg.iRes = 0;
    if (gCfg.iSkip < 0 || gCfg.iSkip >= KSkips) gCfg.iSkip = 0;
    gCfg.iTex = gCfg.iTex ? 1 : 0;
#ifdef E6
    if (gCfg.iWay == 11) gCfg.iWay = 13; else if (gCfg.iWay != 12 && gCfg.iWay != 13) gCfg.iWay = 10;   /* 11: the last game did not live to tell */
#endif
}
static void SaveCfg()
{
    TFileName n; RFile f;
    if (!gDir[0] || FileName("launcher.cfg", n) || f.Replace(gFs, n, EFileWrite)) return;
    f.Write(TPckgC<SCfg>(gCfg)); f.Close();
}

/* ---------------------------------------------------------------- the view: launcher, then the game */

/* a few timings of this phone, once per start (in log.txt) */
static void Bench()
{
    volatile TUint32 sink; volatile float fsink;
    double t0 = plat_seconds();
    TUint32 a = 1, b = 3;
    for (TInt i = 0; i < 2000000; i++) { a = a * 1664525 + b; b ^= a >> 7; }
    double t1 = plat_seconds(); sink = a + b;
    float x = 1.0f, y = 0.999f, z = 0.5f;
    for (TInt i = 0; i < 1000000; i++) x = x * y + z;
    double t2 = plat_seconds(); fsink = x;
    float q = 1;
    for (TInt i = 0; i < 200000; i++) q = 1.0f / (q + 1.0f);
    double t3 = plat_seconds(); fsink = q;
    TUint8 *m = (TUint8 *)User::Alloc(1 << 20);
    if (!m) return;
    Mem::FillZ(m, 1 << 20);
    double t4 = plat_seconds();
    TUint32 r = 12345, sum = 0;
    for (TInt i = 0; i < 200000; i++) { r = r * 1103515245 + 12345; sum += m[(r >> 8) & 0xFFFFF]; }
    double t5 = plat_seconds();
    for (TInt k = 0; k < 10; k++) Mem::Fill(m, 300 * 1024, k);
    double t6 = plat_seconds();
    for (TInt k = 0; k < 10; k++) Mem::Copy(m + 512 * 1024, m, 300 * 1024);
    double t7 = plat_seconds();
    sink = sum; User::Free(m);
    TInt freq = 0; HAL::Get(HALData::EFastCounterFrequency, freq);
    plat_log("bench: int step %d ns, float mul-add %d ns, float divide %d ns, random read %d ns, fill %d MB/s, copy %d MB/s, counter %d Hz",
             (int)((t1 - t0) * 1e9 / 2000000), (int)((t2 - t1) * 1e9 / 1000000), (int)((t3 - t2) * 1e9 / 200000), (int)((t5 - t4) * 1e9 / 200000),
             (int)(3.0 / (t6 - t5 + 1e-9)), (int)(3.0 / (t7 - t6 + 1e-9)), freq);
    (void)sink; (void)fsink;
}


/* ---------------------------------------------------------------- crash watcher
   The phone never runs our exception handler, so a thread of its own watches the game's (main) thread. The main
   thread is made non-critical, so when it dies the process lives on long enough to write crash.txt: how it ended,
   its registers at that moment, and the words on its stack that point into our code (map them with samurai.exe.map;
   "E32Main at" gives the shift). Every 20 ms it also notes where the main thread was ("last seen"). */
int fmt(char *out, int n, const char *f, ...);
void E32Main_addr_probe();
struct TArmRegs { TUint32 iR[18]; };
static RHeap *gMainHeap; static TThreadId gMainId; static TUint8 *gStackTop, *gStackLow; static volatile TBool gWatchStop;
static TUint32 gSeen[8][4]; static TInt gSeenN;
/* copy of the top of the main thread's stack, taken every 20 ms: when the thread dies its stack is freed at once,
   so it can not be read afterwards */
enum { KStkWords = 384 };
static TUint32 gStk[KStkWords]; static TUint32 gStkSp; static TInt gStkN;
/* the report is put together in memory first, then written to crash.txt and also added to the end of log.txt
   (the main thread's own log handle died with it, so the file is opened again here) */
static char gRep[6144]; static TInt gRepN;
static void RLine(const char *s) { TInt n = 0; while (s[n]) n++; if (gRepN + n + 2 > (TInt)sizeof gRep) return; Mem::Copy(gRep + gRepN, s, n); gRepN += n; gRep[gRepN++] = '\r'; gRep[gRepN++] = '\n'; }
static void RPart(const char *s) { TInt n = 0; while (s[n]) n++; if (gRepN + n > (TInt)sizeof gRep) return; Mem::Copy(gRep + gRepN, s, n); gRepN += n; }
static void CrashReport(RThread &m)
{
    char b[200]; gRepN = 0;
    TBuf8<64> c; c.Copy(m.ExitCategory()); c.ZeroTerminate();
    RLine("*** CRASH");
    fmt(b, sizeof b, "%s", SAM_VERSION); RLine(b);
    fmt(b, sizeof b, "main thread ended: type %d, %s %d; level %d, frame %d", (int)m.ExitType(), (const char *)c.Ptr(), (int)m.ExitReason(), engine_level(), engine_frames()); RLine(b);
    TUint32 code = (TUint32)&E32Main_addr_probe;
    fmt(b, sizeof b, "E32Main at %x", code); RLine(b);
    {   /* what the game was doing (see g_crumb in the sources: 1-9 the phone shell, 10-22 game step, 29-35 drawing) */
        char o[48]; TInt i = 0; const char *q = g_crumbObj; TUint32 a = (TUint32)q;
        TUint32 hl = gMainHeap ? (TUint32)gMainHeap->Base() : 0, hh = gMainHeap ? hl + gMainHeap->Size() : 0;
        if (!(a >= hl && a + 48 <= hh) && !(a - (code - 0x200000) < 0x400000)) q = 0;   /* only memory that is surely there */
        if (q) for (; i < 47 && q[i] >= 32 && q[i] < 127; i++) o[i] = q[i];
        o[i] = 0;
        fmt(b, sizeof b, "doing: stage %d, object '%s'", (int)g_crumb, o); RLine(b);
    }
    TArmRegs r; Mem::FillZ(&r, sizeof r); TPckg<TArmRegs> p(r); m.Context(p);
    fmt(b, sizeof b, "r0 %x r1 %x r2 %x r3 %x r4 %x r5 %x r6 %x r7 %x", r.iR[0], r.iR[1], r.iR[2], r.iR[3], r.iR[4], r.iR[5], r.iR[6], r.iR[7]); RLine(b);
    fmt(b, sizeof b, "r8 %x r9 %x r10 %x r11 %x r12 %x sp %x lr %x pc %x cpsr %x", r.iR[8], r.iR[9], r.iR[10], r.iR[11], r.iR[12], r.iR[13], r.iR[14], r.iR[15], r.iR[16]); RLine(b);
    TUint32 lo = code - 0x200000, hi = code + 0x200000; TInt k = 0;
    fmt(b, sizeof b, "stack copy from the last sample (sp %x, stack %x..%x), code addresses:", gStkSp, (TUint32)gStackLow, (TUint32)gStackTop); RLine(b);
    for (TInt q = 0; q < gStkN && k < 64; q++) if (gStk[q] - lo < hi - lo) { fmt(b, sizeof b, " [%d] %x", q, gStk[q]); RPart(b); k++; }
    RLine("");
    RLine("last seen every 20 ms (pc lr sp stage), oldest first:");
    for (TInt i = 0; i < 8; i++) { TUint32 *e = gSeen[(gSeenN + i) & 7]; if (e[0]) { fmt(b, sizeof b, " %x %x %x %d", e[0], e[1], e[2], (int)e[3]); RLine(b); } }
    RFs fs; if (fs.Connect()) return;
    TFileName n; RFile f;
    if (!FileName("crash.txt", n) && !f.Replace(fs, n, EFileWrite)) {
        f.Write(TPtrC8((const TUint8 *)gRep, gRepN));
        f.Write(_L8("log not yet written:\r\n"));
        if (gLogLen > 0 && gLogLen <= (TInt)sizeof gLogBuf) f.Write(TPtrC8((const TUint8 *)gLogBuf, gLogLen));
        f.Flush(); f.Close();
    }
    if (!FileName("log.txt", n) && !f.Open(fs, n, EFileWrite | EFileShareAny)) {
        TInt pos = 0; f.Seek(ESeekEnd, pos);
        if (gLogLen > 0 && gLogLen <= (TInt)sizeof gLogBuf) f.Write(TPtrC8((const TUint8 *)gLogBuf, gLogLen));
        f.Write(TPtrC8((const TUint8 *)gRep, gRepN));
        f.Flush(); f.Close();
    }
    fs.Close();
}
static TInt WatchThread(TAny *)
{
    RThread m; if (m.Open(gMainId)) return 0;
    RTimer t; if (t.CreateLocal()) { m.Close(); return 0; }
    TRequestStatus dead; m.Logon(dead);
    while (!gWatchStop) {
        TRequestStatus tick; t.After(tick, 20000);
        User::WaitForRequest(tick, dead);
        if (dead != KRequestPending) {
            if (tick == KRequestPending) { t.Cancel(); User::WaitForRequest(tick); }
            if (m.ExitType() == EExitPanic || m.ExitType() == EExitKill && m.ExitReason() != KErrNone) CrashReport(m);
            m.Close(); t.Close();
            RProcess().Kill(KErrNone);
            return 0;
        }
        TArmRegs r; Mem::FillZ(&r, sizeof r); TPckg<TArmRegs> p(r); m.Context(p);
        if (r.iR[15]) { TUint32 *e = gSeen[gSeenN & 7]; e[0] = r.iR[15]; e[1] = r.iR[14]; e[2] = r.iR[13]; e[3] = g_crumb; gSeenN++; }
        /* the main thread is alive here, so its stack is mapped */
        TUint8 *sp = (TUint8 *)r.iR[13];
        if (gStackTop && sp && !((TUint32)sp & 3) && sp >= gStackLow && sp < gStackTop) {
            TInt n = (gStackTop - sp) / 4; if (n > KStkWords) n = KStkWords;
            Mem::Copy(gStk, sp, n * 4); gStkN = n; gStkSp = (TUint32)sp;
        }
    }
    m.LogonCancel(dead); User::WaitForRequest(dead);
    m.Close(); t.Close();
    return 0;
}
static void StartWatch()
{
    TThreadStackInfo si; gStackTop = 0; gStackLow = 0;
    if (RThread().StackInfo(si) == KErrNone) { gStackTop = (TUint8 *)si.iBase; gStackLow = (TUint8 *)si.iLimit; }
    gMainId = RThread().Id(); gMainHeap = &User::Heap();
    User::SetCritical(User::ENotCritical);
    RThread w;
    if (w.Create(_L("SamWatch"), WatchThread, 0x6000, 0x1000, 0x40000, 0) == KErrNone) { w.SetPriority(EPriorityMore); w.Resume(); w.Close(); plat_log("watcher on"); }
}

class CSamView : public CCoeControl, public MDirectScreenAccess
{
    enum TPage { EMain, EKeys, EGame };
public:
    void ConstructL()
    {
        CreateWindowL(); SetExtentToWholeScreen();
        iBmp = new (ELeave) CFbsBitmap; User::LeaveIfError(iBmp->Create(TSize(SCREEN_W * KZ, SCREEN_H * KZ), EColor64K));
        iDev = CFbsBitmapDevice::NewL(iBmp); User::LeaveIfError(iDev->CreateContext(iGc));
        User::LeaveIfError(gFs.Connect());
        iFg = ETrue;
        if (!FindData()) iError = 1;
        else {
            TFileName n; FileName("log.txt", n);
            gLogOpen = gLog.Replace(gFs, n, EFileWrite | EFileShareAny) == KErrNone;
            TInt fr = 0, mem = 0; HAL::Get(HALData::EMemoryRAMFree, fr); HAL::Get(HALData::EMemoryRAM, mem);
            plat_log(SAM_VERSION);
            plat_log("data %s, RAM %d KB free of %d KB, screen mode %d", gDir, fr >> 10, mem >> 10, (int)iCoeEnv->ScreenDevice()->DisplayMode());
            LogFlush();
        }
        LoadCfg(); LoadArt();
        iClock = new (ELeave) CSamClock(TCallBack(Tick, this));
        Paint(); ActivateL();
    }
    ~CSamView()
    {
        if (iClock) iClock->Halt();
        if (iPage == EGame) plat_log("end");
        LogFlush();
#ifdef E6
        Leave6();
#endif
        if (iDsa) { iDsa->Cancel(); delete iDsa; }
        delete iMusic; delete iAudio; delete iClock; delete iGc; delete iDev; delete iBmp; delete iShowDev; delete iShow; delete iArt[0]; delete iArt[1];
        if (gLogOpen) gLog.Close();
        gFs.Close();
    }
    TKeyResponse OfferKeyEventL(const TKeyEvent &k, TEventCode t)
    {
        TInt c = k.iScanCode;
        if (c == EStdKeyNo) return EKeyWasNotConsumed;
        if (iPage == EGame) {
            TInt b = 0, i;
            for (i = 0; i < KKeys; i++) if (gCfg.iKey[i] == c) b |= KAct[i].iBit;
            if (!b) for (i = 0; i < KKeys; i++) if (gCfg.iKey[i] == KAct[i].iKey && (KAct[i].iAlt == c || KAct[i].iAlt2 == c)) b |= KAct[i].iBit;
            if (!b && t == EEventKeyDown && (c == EStdKeyHash || c == EStdKeyNkpAsterisk)) { gCfg.iHud = !gCfg.iHud; SaveCfg(); return EKeyWasConsumed; }
            if (!b) return EKeyWasNotConsumed;
            if (t == EEventKeyDown) { iKeys |= b; iTap |= b; } else if (t == EEventKeyUp) iKeys &= ~b;
            return EKeyWasConsumed;
        }
        if (t != EEventKeyDown) return EKeyWasConsumed;
        if (iError) { if (c == EStdKeyDevice3 || c == EStdKeyDevice1 || c == EStdKeyDevice0) ExitL(); return EKeyWasConsumed; }
        TBool ok = c == EStdKeyDevice3 || c == EStdKeyEnter || c == EStdKeyDevice0, back = c == EStdKeyDevice1 || c == EStdKeyBackspace;
        TInt rows = iPage == EMain ? 7 : KKeys + 2, d = c == EStdKeyLeftArrow ? -1 : c == EStdKeyRightArrow ? 1 : 0;
        if (iGrab) {                                        /* the next key belongs to this action; an action that had it gets the old one */
            TInt old = gCfg.iKey[iSel];
            for (TInt i = 0; i < KKeys; i++) if (gCfg.iKey[i] == c) gCfg.iKey[i] = old;
            gCfg.iKey[iSel] = c; iGrab = EFalse; SaveCfg();
        } else if (c == EStdKeyUpArrow) iSel = (iSel + rows - 1) % rows;
        else if (c == EStdKeyDownArrow) iSel = (iSel + 1) % rows;
        else if (iPage == EMain && iSel >= 1 && iSel <= 4 && (d || ok)) {
            if (!d) d = 1;
            if (iSel == 1) gCfg.iRes = (gCfg.iRes + KRes + d) % KRes;
            else if (iSel == 2) gCfg.iTex = !gCfg.iTex;
            else if (iSel == 3) gCfg.iSkip = (gCfg.iSkip + KSkips + d) % KSkips;
            else gCfg.iHud = !gCfg.iHud;
            SaveCfg();
        } else if (back) { if (iPage == EMain) { ExitL(); return EKeyWasConsumed; } iPage = EMain; iSel = 5; }
        else if (ok) {
            if (iPage == EMain) {
                if (iSel == 0) { PlayL(); return EKeyWasConsumed; }
                if (iSel == 6) { ExitL(); return EKeyWasConsumed; }
                iPage = EKeys; iSel = iTop = 0;
            } else if (iSel < KKeys) iGrab = ETrue;
            else if (iSel == KKeys) { DefaultKeys(); SaveCfg(); }
            else { iPage = EMain; iSel = 5; }
        }
        Paint(); DrawNow(); return EKeyWasConsumed;
    }
    void SetForeground(TBool fg)
    {
        if (iPage == EGame) LogNow(fg ? "to the foreground, level" : "to the background, level", engine_level());
        iFg = fg;
        if (iPage != EGame) { if (fg) DrawNow(); return; }
        if (!fg) { iKeys = iTap = 0; iClock->Halt(); if (iAudio) iAudio->Stop(); if (iMusic) iMusic->Pause(); LogFlush(); }
        else { iLast = 0; TRAPD(e, iClock->StartL()); if (iAudio) iAudio->Resume(); if (iMusic) iMusic->Resume(); DrawNow(); }
    }
private:
    TBool FindData()
    {
        static const char drives[] = "efgcd";
        TFileName n; RFile f;
        for (TInt i = 0; drives[i]; i++) {
            fmt(gDir, sizeof gDir, "%c:\\data\\samurai\\", drives[i]);
            if (FileName("main.pak", n)) continue;
            if (f.Open(gFs, n, EFileRead | EFileShareReadersOnly) == KErrNone) { f.Close(); return ETrue; }
        }
        gDir[0] = 0; return EFalse;
    }
    void ExitL() { static_cast<CAknAppUi *>(iCoeEnv->AppUi())->ProcessCommandL(EEikCmdExit); }

    /* ---- the game ---- */
    void PlayL()
    {
        iPage = EGame; Paint(); DrawNow(); iCoeEnv->WsSession().Flush();
        User::SetExceptionHandler(ExcHandler, KExceptionFault | KExceptionInteger | KExceptionFpe | KExceptionAbort);
        /* the VFP copy only when the kernel accepts the float mode and the hardware says it has the unit */
        TInt hw = -1; TInt hwErr = HAL::Get(HALData::EHardwareFloatingPoint, hw);
        TBool vfp = gFpErr == KErrNone && (hwErr != KErrNone || hw != EFpTypeNone);
        gEng = vfp ? eng_vfp_api() : eng_soft_api();
        plat_log("engine: %s (float mode %d, hal %d/%d)", gEng->name, gFpErr, hwErr, hw);
        plat_log("play: 3D %s, textures %s, frame skip %s, hud %d", KResName[gCfg.iRes], gCfg.iTex ? "sharp" : "fast", KSkipName[gCfg.iSkip], gCfg.iHud);
        g_texMax = gCfg.iTex ? 1024 : 512;
        StartWatch();
        Bench();
        render_init(); render_set_3d(KResW[gCfg.iRes], KResW[gCfg.iRes] * 3 / 4);
        engine_init();
        LogFlush();
        TRAPD(e1, iAudio = new (ELeave) CSamAudio); if (iAudio) iAudio->Start();
        TRAPD(e2, iMusic = new (ELeave) CSamMusic);
#ifdef E6
        /* the 320 x 240 picture is made larger on the way to the screen (see Present); Hint writes into it */
        TDisplayMode m = iCoeEnv->ScreenDevice()->DisplayMode();
        iShow = new CFbsBitmap; if (iShow && iShow->Create(TSize(SCREEN_W, SCREEN_H), EColor64K)) { delete iShow; iShow = 0; }
        if (iShow) { TRAPD(e3, iShowDev = CFbsBitmapDevice::NewL(iShow)); if (e3) iShowDev = 0; }
        TSize ss = Rect().Size(); plat_log("screen mode %d, %dx%d, picture bitmap %s", (int)m, ss.iWidth, ss.iHeight, iShow ? "ok" : "MISSING");
        iWay = -1;
#else
        TRAPD(e, iDsa = CDirectScreenAccess::NewL(iCoeEnv->WsSession(), *iCoeEnv->ScreenDevice(), Window(), *this));
        if (!e) Restart(RDirectScreenAccess::ETerminateRegion); else iDsa = 0;
        /* the picture goes through a bitmap in the screen's own format (32 bit on the E72), so the copy to the screen needs no conversion */
        TDisplayMode m = iCoeEnv->ScreenDevice()->DisplayMode();
        if (m == EColor16MU || m == EColor16MA) { iShow = new CFbsBitmap; if (iShow && iShow->Create(TSize(SCREEN_W, SCREEN_H), EColor16MU)) { delete iShow; iShow = 0; } }
        if (iShow) { TRAPD(e3, iShowDev = CFbsBitmapDevice::NewL(iShow)); if (e3) iShowDev = 0; }
        plat_log("screen mode %d, %s bitmap", (int)m, iShow ? "32 bit" : "16 bit");
#endif
        iClock->StartL();
    }
    void AbortNow(RDirectScreenAccess::TTerminationReasons r) { g_crumb = 8; iDsaOn = EFalse; LogNow("screen taken", r); }
    void Restart(RDirectScreenAccess::TTerminationReasons) { g_crumb = 8; if (!iDsa) return; TRAPD(e, iDsa->StartL()); iDsaOn = e == KErrNone; LogNow("screen back", e); }
    TPoint Place() const { TSize s = Rect().Size(); return TPoint((s.iWidth - SCREEN_W * KZ) / 2, (s.iHeight - SCREEN_H * KZ) / 2); }
    TBool Whole()
    {
        if (!iDsaOn || !iDsa) return EFalse;
        RRegion *g = iDsa->DrawingRegion(); TRect r(Place(), TSize(SCREEN_W, SCREEN_H));
        return g && g->Count() == 1 && (*g)[0].Contains(r.iTl) && (*g)[0].Contains(r.iBr - TPoint(1, 1));
    }
    static void To32(TUint32 *d, TInt pitch, const u16 *s)
    {
        for (TInt y = 0; y < SCREEN_H; y++, d = (TUint32 *)((TUint8 *)d + pitch), s += SCREEN_W)
            for (TInt x = 0; x < SCREEN_W; x += 2) {
                TUint32 a = s[x], b = s[x + 1];
                d[x] = 0xff000000 | (a & 0xf800) << 8 | (a & 0x07e0) << 5 | (a & 0x001f) << 3;
                d[x + 1] = 0xff000000 | (b & 0xf800) << 8 | (b & 0x07e0) << 5 | (b & 0x001f) << 3;
            }
    }
    static void To16(TUint8 *d, TInt pitch, const u16 *s)
    {
        if (pitch == SCREEN_W * 2) { Mem::Copy(d, s, SCREEN_W * SCREEN_H * 2); return; }
        for (TInt y = 0; y < SCREEN_H; y++) Mem::Copy(d + y * pitch, s + y * SCREEN_W, SCREEN_W * 2);
    }
    void Digits(TInt x, TInt y, TInt v, u16 c)                 /* small number with a dark box, into the picture */
    {
        static const TUint16 f[10] = { 0x7b6f, 0x2492, 0x73e7, 0x79e7, 0x49ed, 0x79cf, 0x7bcf, 0x4927, 0x7bef, 0x79ef };
        if (v > 999) v = 999; if (v < 0) v = 0;
        TInt k[3] = { v / 100, v / 10 % 10, v % 10 }, z = 2;
        for (TInt j = 0; j < 9 * z; j++) for (TInt i = 0; i < 14 * z; i++) g_fb[(y + j) * SCREEN_W + x + i] = 0;
        for (TInt n = v > 99 ? 0 : v > 9 ? 1 : 2; n < 3; n++)
            for (TInt j = 0; j < 5 * z; j++) for (TInt i = 0; i < 3 * z; i++)
                if (f[k[n]] >> (j / z * 3 + i / z) & 1) g_fb[(y + 2 * z + j) * SCREEN_W + x + (1 + n * 4) * z + i] = c;
    }
    void Hint(CFbsBitmap *b)                                  /* after death: which key goes on (the original waited for a tap) */
    {
        CFbsBitmapDevice *d = b == iShow ? iShowDev : iDev;
        if (!d) return;
        TBuf<24> k; KeyName(gCfg.iKey[4], k);
        TBuf<64> s; s.Copy(_L("Press ")); s.Append(k); s.Append(_L(" to continue"));
        if (b == iShow) iGc->Activate(iShowDev);
        const CFont *f = Fit(s, SCREEN_W - 40);
#ifdef E6
        TInt h = f->HeightInPixels() + 8, y = SCREEN_H - h - 8;  /* the E6's fonts are taller */
#else
        TInt h = f->HeightInPixels() + 8, y = SCREEN_H - 46;
#endif
        iGc->SetPenStyle(CGraphicsContext::ENullPen); iGc->SetBrushStyle(CGraphicsContext::ESolidBrush); iGc->SetBrushColor(TRgb(0, 0, 0));
        iGc->SetDrawMode(CGraphicsContext::EDrawModePEN);
        TInt w = f->TextWidthInPixels(s) + 24;
        iGc->DrawRect(TRect((SCREEN_W - w) / 2, y, (SCREEN_W + w) / 2, y + h));
        TRect tr(0, y, SCREEN_W, y + h);                  /* pixels of the game picture, not launcher places */
        TextPx(s, f, TRgb(0, 0, 0), TRect(tr.iTl + TPoint(1, 1), tr.Size()), CGraphicsContext::ECenter);
        TextPx(s, f, (engine_frames() / 10) & 1 ? TRgb(255, 230, 160) : TRgb(255, 255, 255), tr, CGraphicsContext::ECenter);
        if (b == iShow) iGc->Activate(iDev);
    }
#ifdef E6
    void Show()
    {
        g_crumb = 2; double t = plat_seconds();
        if (!iShow) return;
        iShow->LockHeap(); To16((TUint8 *)iShow->DataAddress(), CFbsBitmap::ScanLineLength(SCREEN_W, EColor64K), g_fb); iShow->UnlockHeap();
        if (engine_can_continue()) { g_crumb = 9; Hint(iShow); }
        iConv += plat_seconds() - t;
        g_crumb = 2; Present();
        iBlit += plat_seconds() - t;
    }
    /* Three ways to make the picture full screen, the first that needs at most 25 ms stays (as in the CTR port):
       1 the graphics chip (OpenGL ES texture), 2 the window server enlarges the bitmap, 0 the bitmap drawn larger by direct screen access */
    void Present()
    {
        if (iWay < 0) SetWay(gCfg.iWay == 13 ? 2 : 1);
        double t = plat_seconds();
        if (iWay == 1) {
            iShow->LockHeap();
            const TUint8 *sp = (const TUint8 *)iShow->DataAddress(); TInt sl = CFbsBitmap::ScanLineLength(SCREEN_W, EColor64K);
            for (TInt y = 0; y < SCREEN_H; y++) Mem::Copy(iGl->iPix + y * CGl::KTexW, sp + y * sl, SCREEN_W * 2);
            iShow->UnlockHeap();
            iGl->Upload(SCREEN_W, SCREEN_H);
            if (!iGl->Show(SCREEN_W, SCREEN_H)) {           /* the chip was taken away: once more from the start, then without it */
                plat_log("graphics chip lost (step %d, error %d)", iGl->iStep, iGl->iErr);
                delete iGl; iGl = 0; if (iLost++) Settle(2); else SetWay(1); return;
            }
        } else if (iWay == 2) {
            DrawNow(); iCoeEnv->WsSession().Flush(); iCoeEnv->ScreenDevice()->DisplayMode();   /* a question to the window server: the answer comes after the drawing */
        } else {
            if (iDsaOn && iDsa) { iDsa->Gc()->DrawBitmap(Rect(), iShow); iDsa->ScreenDevice()->Update(); } else DrawNow();
        }
        if (!iFixed && ++iTried > 6) {
            iTime += plat_seconds() - t;
            if (iTried == 46) {
                TInt us = (TInt)(iTime * 1e6 / 40); if (iWay == 1) iUsGl = us; else iUsWs = us;
                if (us <= 25000) Settle(iWay);
                else if (iWay == 1) SetWay(2);
                else if (iUsGl && iUsGl <= us && iUsGl < 36000) Settle(1);
                else Settle(us < 36000 ? 2 : 0);
            }
        }
    }
    void SetWay(TInt w)
    {
        iTried = 0; iTime = 0; if (w != 1) { delete iGl; iGl = 0; }
        if (w == 1 && !iGl) {
            gCfg.iWay = 11; SaveCfg(); LogFlush();
            iGl = new CGl; TInt e = iGl ? iGl->Open() : 1;
            plat_log("graphics chip: %s (step %d, error %d)", e ? "failed" : "open", e, iGl ? iGl->iErr : KErrNoMemory);
            if (e) { delete iGl; iGl = 0; gCfg.iWay = 13; SaveCfg(); w = 2; }
        }
        iWay = w;
        if (!w && !iDsa) { TRAPD(e, iDsa = CDirectScreenAccess::NewL(iCoeEnv->WsSession(), *iCoeEnv->ScreenDevice(), Window(), *this)); if (!e) Restart(RDirectScreenAccess::ETerminateRegion); else iDsa = 0; }
        DrawNow();
    }
    void Settle(TInt w)
    {
        if (w != iWay) SetWay(w);
        iFixed = ETrue; gCfg.iWay = iWay == 1 ? 12 : 13; SaveCfg();
        plat_log("screen: graphics chip %d us, window server %d us -> %s", iUsGl, iUsWs, iWay == 1 ? "graphics chip" : iWay == 2 ? "window server" : "direct screen access"); LogFlush();
    }
    void Leave6() { delete iGl; iGl = 0; if (gCfg.iWay == 11) { gCfg.iWay = 10; SaveCfg(); } }   /* left before the test was over: no verdict */
    void HandlePointerEventL(const TPointerEvent &e)        /* launcher by touch: a touched line is chosen and pressed; on a value the left half goes down, the right half up */
    {
        if (e.iType != TPointerEvent::EButton1Down || iPage == EGame) return;
        TKeyEvent k; Mem::FillZ(&k, sizeof k); k.iScanCode = EStdKeyDevice3;
        if (iError) { OfferKeyEventL(k, EEventKeyDown); return; }
        if (iGrab) { iGrab = EFalse; Paint(); DrawNow(); return; }
        TPoint p = e.iPosition - Place(); TInt x = p.iX / KZ, y = p.iY / KZ, i = -1;
        if (iPage == EMain) {
            if (x >= 164 && y >= 54 && y < 54 + 7 * 22) i = (y - 54) / 22;
            if (i >= 1 && i <= 4) k.iScanCode = x < 240 ? EStdKeyLeftArrow : EStdKeyRightArrow;
        } else {
            const TInt rows = KKeys + 2;
            if (y < 40) { iSel = iTop > 3 ? iTop - 4 : 0; Paint(); DrawNow(); return; }
            if (y >= 208) { iSel = iTop + 10 < rows - 1 ? iTop + 10 : rows - 1; Paint(); DrawNow(); return; }
            i = iTop + (y - 40) / 24; if (i >= rows || i > iTop + 6) i = -1;
        }
        if (i >= 0) { iSel = i; OfferKeyEventL(k, EEventKeyDown); }
    }
#else
    void Show()
    {
        g_crumb = 2; double t = plat_seconds();
        CFbsBitmap *b = iShow ? iShow : iBmp;
        b->LockHeap();
        if (iShow) To32((TUint32 *)b->DataAddress(), CFbsBitmap::ScanLineLength(SCREEN_W, EColor16MU), g_fb);
        else To16((TUint8 *)b->DataAddress(), CFbsBitmap::ScanLineLength(SCREEN_W, EColor64K), g_fb);
        b->UnlockHeap();
        if (engine_can_continue()) { g_crumb = 9; Hint(b); }
        iConv += plat_seconds() - t;
        if (Whole()) { iDsa->Gc()->BitBlt(Place(), b); iDsa->ScreenDevice()->Update(); } else DrawNow();
        iBlit += plat_seconds() - t;
    }
#endif
    static TInt Tick(TAny *s) { ((CSamView *)s)->Frame(); return 1; }
    void Frame()
    {
        double now = plat_seconds();
        float dt = iLast > 0 ? (float)(now - iLast) : 0.033f;
        iLast = now;
        if (dt > 0.1f) dt = 0.1f;
        g_keys = iKeys | iTap; iTap = 0; g_crumb = 1;
        /* frame skip: the game step always runs, the picture is left out */
        TBool draw;
        if (gCfg.iSkip == 1) draw = ETrue;
        else if (gCfg.iSkip >= 2) draw = iSkipped >= gCfg.iSkip - 1;
        else draw = !(iLate && iSkipped < 2);
        int level = engine_level();
        engine_frame(dt, draw);
        double t1 = plat_seconds();
        if (engine_level() != level) { LogFlush(); iLast = 0; draw = ETrue; iFresh = 150; }
#ifdef E6
        if (iFresh > 0 && --iFresh % 30 == 0) LogFlush();
#else
        if (iFresh > 0) { iFresh--; LogFlush(); }
#endif                 /* the first seconds of a level: nothing stays unwritten */
        if (draw) {
            iSkipped = 0; iShown++;
            if (gCfg.iHud) { Digits(2, SCREEN_H - 20, iFps, 0x07e0); Digits(34, SCREEN_H - 20, iMs, 0xffe0); }
            Show();
        } else { iSkipped++; iSkips++; }
        g_crumb = 3; if (iAudio) iAudio->Poll();
        g_crumb = 4; if (iMusic) iMusic->Poll(iFg);
        g_crumb = 5;
        double t2 = plat_seconds();
        iLate = t2 - now > 0.036;                                /* this step took longer than one tick: the next picture may be left out */
        iGame += t1 - now; iFrames++;
        if (now - iFpsT >= 1) { iFps = (TInt)(iShown / (now - iFpsT) + 0.5); iMs = (TInt)(iGameS * 1000 / (iFramesS ? iFramesS : 1)); iShown = 0; iFpsT = now; iGameS = 0; iFramesS = 0; }
        iGameS += t1 - now; iFramesS++;
        if (now - iStatT > 5) {                                  /* one line every 5 seconds */
            TInt heap = 0; User::AllocSize(heap);
            TInt shown = iFrames - iSkips > 0 ? iFrames - iSkips : 1;
            {
              plat_log("  last picture: %d px, %d vertices, %d chunks, rows %d straight + %d perspective, %d blocks; blit = convert %d + copy %d ms", g_rstat_px, g_st_verts, g_st_chunks, g_st_arows, g_st_prows, g_st_blocks, (int)(iConv * 1000 / shown), (int)((iBlit - iConv) * 1000 / shown)); }
            plat_log("level %d: %d fps, %d steps/s, step %d ms = game %d + 3D %d (vertices %d), blit %d ms, %d skipped, %d tris, heap %d KB", engine_level(), iFps, (int)(iFrames / (now - iStatT) + 0.5),
                     (int)(iGame * 1000 / iFrames), (int)(g_tUpd * 1000 / iFrames), (int)(g_tRen * 1000 / shown), (int)(g_tVtx * 1000 / shown), (int)(iBlit * 1000 / shown), iSkips, g_rstat_tris, heap >> 10);
            iStatT = now; iFrames = iSkips = 0; iGame = iBlit = iConv = 0; g_tUpd = g_tRen = g_tVtx = 0;
        }
        if ((engine_frames() & 63) == 0) User::ResetInactivityTime();
        g_crumb = 0;
    }

    /* ---- launcher ---- */
    void LoadArt()                                          /* backgrounds made by tools/launcher_art.py from the game's title picture */
    {
        for (TInt k = 0; k < 2; k++) {
            char nm[8] = "ui0.bin"; nm[2] = (char)('0' + k);
            TFileName n; RFile f; TInt e = KErrNotFound;
            if (gDir[0] && !FileName(nm, n)) e = f.Open(gFs, n, EFileRead | EFileShareReadersOnly);
            if (e) continue;
            iArt[k] = new CFbsBitmap;
            if (iArt[k] && iArt[k]->Create(TSize(SCREEN_W, SCREEN_H), EColor64K) == KErrNone) {
                HBufC8 *h = HBufC8::New(SCREEN_W * SCREEN_H * 2);
                if (h) { TPtr8 q(h->Des()); e = f.Read(q); if (!e && q.Length() == SCREEN_W * SCREEN_H * 2) { iArt[k]->LockHeap(); To16((TUint8 *)iArt[k]->DataAddress(), CFbsBitmap::ScanLineLength(SCREEN_W, EColor64K), (const u16 *)q.Ptr()); iArt[k]->UnlockHeap(); } else e = KErrCorrupt; delete h; }
                else e = KErrNoMemory;
            } else e = KErrNoMemory;
            f.Close();
            if (e) { delete iArt[k]; iArt[k] = 0; }
        }
    }
    static TRect Z(const TRect &r) { return KZ == 1 ? r : TRect(r.iTl.iX * KZ, r.iTl.iY * KZ, r.iBr.iX * KZ, r.iBr.iY * KZ); }
    /* the launcher's own drawing: places in 320 x 240, the bitmap is KZ times that */
    void Text(const TDesC &s, const CFont *f, TRgb c, const TRect &r0, CGraphicsContext::TTextAlign a) { TextPx(s, f, c, Z(r0), a); }
    void TextPx(const TDesC &s, const CFont *f, TRgb c, const TRect &r, CGraphicsContext::TTextAlign a)
    {
        iGc->UseFont(f); iGc->SetPenStyle(CGraphicsContext::ESolidPen); iGc->SetPenColor(c); iGc->SetBrushStyle(CGraphicsContext::ENullBrush);
        iGc->DrawText(s, r, (r.Height() + f->AscentInPixels() - f->DescentInPixels()) / 2, a, 0); iGc->DiscardFont();
    }
    void Shadow(const TDesC &s, const CFont *f, TRgb c, const TRect &r, CGraphicsContext::TTextAlign a) { Text(s, f, TRgb(0, 0, 0), TRect(r.iTl + TPoint(1, 1), r.Size()), a); Text(s, f, c, r, a); }
    void Box(const TRect &r, TRgb c) { iGc->SetPenStyle(CGraphicsContext::ENullPen); iGc->SetBrushStyle(CGraphicsContext::ESolidBrush); iGc->SetBrushColor(c); iGc->DrawRect(Z(r)); }
    void Back(TInt k) { if (!iArt[k]) Box(TRect(0, 0, SCREEN_W, SCREEN_H), TRgb(30, 6, 6)); else if (KZ == 1) iGc->BitBlt(TPoint(0, 0), iArt[k]); else iGc->DrawBitmap(TRect(0, 0, SCREEN_W * KZ, SCREEN_H * KZ), iArt[k]); }
    void Glow(const TRect &r0)                               /* the chosen line: blood red light fading to the right, with a gold edge */
    {
        TRect r = Z(r0); iBmp->LockHeap();
        TUint16 *d = (TUint16 *)iBmp->DataAddress(); TInt p = CFbsBitmap::ScanLineLength(SCREEN_W * KZ, EColor64K) / 2, w = r.Width();
        for (TInt y = r.iTl.iY; y < r.iBr.iY; y++) {
            TBool up = y * 2 < r.iTl.iY + r.iBr.iY; TInt cr = up ? 22 : 16, cg = up ? 3 : 1, cb = up ? 2 : 1; TUint16 *o = d + y * p + r.iTl.iX;
            for (TInt x = 0; x < w; x++) {
                if (x < 3 * KZ) { o[x] = 0xF62C; continue; }
                TInt a = 40 + (w - x) * 216 / w, c = o[x], R = c >> 11, G = c >> 5 & 63, B = c & 31;
                R += (cr - R) * a >> 8; G += (cg - G) * a >> 8; B += (cb - B) * a >> 8; o[x] = (TUint16)(R << 11 | G << 5 | B);
            }
        }
        iBmp->UnlockHeap();
    }
    /* the largest of the phone's fonts in which the text fits the width */
    static const CFont *Fit(const TDesC &t, TInt w, TBool big = EFalse)
    {
        static const TAknLogicalFontId ids[4] = { EAknLogicalFontTitleFont, EAknLogicalFontPrimaryFont, EAknLogicalFontSecondaryFont, EAknLogicalFontPrimarySmallFont };
        const CFont *f = 0;
        for (TInt i = big ? 0 : 2; i < 4; i++) { f = AknLayoutUtils::FontFromId(ids[i]); if (f->TextWidthInPixels(t) <= w) return f; }
        return f;
    }
    static const CFont *FitZ(const TDesC &t, TInt w, TBool big = EFalse) { return Fit(t, w * KZ, big); }    /* w in launcher places */
    void Row(TInt x0, TInt y, TInt x1, const char *l, const TDesC &v, TBool sel, TRgb vc)
    {
        TRect r(x0, y, x1, y + 22); if (sel) Glow(r);
        TBuf<60> t; t.Copy(TPtrC8((const TUint8 *)l));
        TRect q(r.iTl.iX + 10, r.iTl.iY, r.iBr.iX - 8, r.iBr.iY);
        TBuf<100> both(t); both.Append(_L("    ")); both.Append(v);
        const CFont *f = FitZ(both, q.Width());
        Shadow(t, f, sel ? TRgb(255, 246, 226) : TRgb(196, 182, 170), q, CGraphicsContext::ELeft);
        if (v.Length()) Shadow(v, f, sel ? TRgb(255, 226, 150) : vc, q, CGraphicsContext::ERight);
    }
    void Row(TInt x0, TInt y, TInt x1, const char *l, const char *v, TBool sel, TRgb vc = TRgb(226, 178, 92)) { TBuf<30> t; t.Copy(TPtrC8((const TUint8 *)v)); Row(x0, y, x1, l, t, sel, vc); }
    void Paint()
    {
        const CFont *big = AknLayoutUtils::FontFromId(EAknLogicalFontTitleFont), *small = AknLayoutUtils::FontFromId(EAknLogicalFontSecondaryFont);
        TRgb lit(255, 240, 214), grey(160, 140, 130), gold(226, 178, 92);
        if (iError) {
            Back(0); Box(TRect(0, 0, SCREEN_W, SCREEN_H), TRgb(20, 4, 4));
            Shadow(_L("Game data not found"), big, lit, TRect(10, 50, 310, 80), CGraphicsContext::ECenter);
            Shadow(_L("Copy the data files to E:\\data\\samurai\\"), FitZ(_L("Copy the data files to E:\\data\\samurai\\"), 296), grey, TRect(10, 100, 310, 120), CGraphicsContext::ECenter);
            Shadow(_L("Press OK to leave"), small, gold, TRect(10, 150, 310, 170), CGraphicsContext::ECenter);
            return;
        }
        if (iPage == EGame) { Back(1); Shadow(_L("Loading..."), big, lit, TRect(0, 100, SCREEN_W, 140), CGraphicsContext::ECenter); return; }
        if (iPage == EMain) {
            Back(0);
            const TInt X0 = 164, X1 = 316, W = X1 - X0;
            Shadow(_L("SAMURAI"), FitZ(_L("SAMURAI"), W - 10, ETrue), lit, TRect(X0, 6, X1, 34), CGraphicsContext::ECenter);
            Shadow(_L("Way of the Warrior"), FitZ(_L("Way of the Warrior"), W - 10), gold, TRect(X0, 32, X1, 50), CGraphicsContext::ECenter);
            static const char *const l[7] = { "Play", "3D Res.", "Textures", "Frame skip", "FPS HUD", "Keys", "Exit" };
            const char *v[7] = { "", KResName[gCfg.iRes], gCfg.iTex ? "SHARP" : "FAST", KSkipName[gCfg.iSkip], gCfg.iHud ? "ON" : "OFF", ">", "" };
            for (TInt i = 0; i < 7; i++) Row(X0, 54 + i * 22, X1, l[i], v[i], i == iSel);
            TPtrC h(iSel >= 1 && iSel <= 4 ? _L("Left / right: change") : _L("OK: choose"));
            Shadow(h, FitZ(h, W - 8), grey, TRect(X0, 212, X1, 228), CGraphicsContext::ECenter);
            Text(TPtrC((const TText *)SAM_V), small, TRgb(120, 96, 90), TRect(X0, 226, X1, 240), CGraphicsContext::ECenter);
            return;
        }
        Back(1);
        Shadow(_L("Key Settings"), big, lit, TRect(14, 4, SCREEN_W - 14, 32), CGraphicsContext::ELeft);
        const TInt vis = 7, rows = KKeys + 2;
        if (iSel < iTop) iTop = iSel; if (iSel >= iTop + vis) iTop = iSel - vis + 1;
        TBuf<40> n;
        for (TInt i = 0; i < vis && iTop + i < rows; i++) {
            TInt k = iTop + i; TBool s = k == iSel;
            if (k < KKeys) { if (s && iGrab) n.Copy(_L("press a key...")); else KeyName(gCfg.iKey[k], n); Row(12, 40 + i * 24, 300, KAct[k].iName, n, s, gold); }
            else Row(12, 40 + i * 24, 300, k == KKeys ? "Restore default keys" : "Back", "", s);
        }
        Box(TRect(307, 42, 309, 206), TRgb(60, 20, 20)); Box(TRect(307, 42 + 164 * iTop / rows, 309, 42 + 164 * (iTop + vis) / rows), TRgb(210, 60, 50));
        #ifdef E6
        TPtrC h(iGrab ? _L("Press the new key") : _L("OK: change key    Backspace: back"));
#else
        TPtrC h(iGrab ? _L("Press the new key") : _L("OK: change key    Right soft: back"));
#endif
        Shadow(h, FitZ(h, SCREEN_W - 20), iGrab ? lit : grey, TRect(10, 214, SCREEN_W - 10, 234), CGraphicsContext::ECenter);
    }
    void Draw(const TRect &) const
    {
        CWindowGc &gc = SystemGc();
#ifdef E6
        if (iPage == EGame && iShow) { gc.DrawBitmap(Rect(), iShow); return; }
#endif
        TRect r(Place(), TSize(SCREEN_W * KZ, SCREEN_H * KZ));
        if (r != Rect()) { gc.SetBrushColor(KRgbBlack); gc.SetBrushStyle(CGraphicsContext::ESolidBrush); gc.Clear(); }
        gc.BitBlt(r.iTl, iPage == EGame && iShow ? iShow : iBmp);
    }
    CFbsBitmap *iBmp, *iArt[2]; CFbsBitmapDevice *iDev; CFbsBitGc *iGc;
    CSamClock *iClock; CSamAudio *iAudio; CSamMusic *iMusic; CDirectScreenAccess *iDsa; CFbsBitmap *iShow; CFbsBitmapDevice *iShowDev;
    TPage iPage; TInt iSel, iTop, iError; TBool iGrab, iDsaOn, iFg, iLate;
#ifdef E6
    CGl *iGl; TInt iWay, iTried, iLost, iUsGl, iUsWs; double iTime; TBool iFixed;
#endif
    TInt iFresh, iKeys, iTap, iFrames, iSkips, iSkipped, iShown, iFps, iMs, iFramesS; double iLast, iStatT, iFpsT, iGame, iGameS, iBlit, iConv;
};

/* ---------------------------------------------------------------- application */
class CSamAppUi : public CAknAppUi
{
public:
    void ConstructL() { BaseConstructL(EAknEnableSkin); SetKeyBlockMode(ENoKeyBlock); /* else S60 drops a key pressed while another is held */ SetOrientationL(EAppUiOrientationLandscape); iView = new (ELeave) CSamView; iView->ConstructL(); AddToStackL(iView); }
    ~CSamAppUi() { if (iView) { RemoveFromStack(iView); delete iView; } }
    void HandleCommandL(TInt c) { if (c == EEikCmdExit || c == EAknSoftkeyExit) Exit(); }
    TKeyResponse HandleKeyEventL(const TKeyEvent &k, TEventCode t) { if (t == EEventKey && k.iCode == EKeyNo) { Exit(); return EKeyWasConsumed; } return EKeyWasNotConsumed; }
    void HandleForegroundEventL(TBool f) { CAknAppUi::HandleForegroundEventL(f); if (iView) iView->SetForeground(f); }
private:
    CSamView *iView;
};
class CSamDocument : public CAknDocument { public: CSamDocument(CEikApplication &a) : CAknDocument(a) {} CEikAppUi *CreateAppUiL() { return new (ELeave) CSamAppUi; } };
class CSamApplication : public CAknApplication { TUid AppDllUid() const { return KUidSam; } CApaDocument *CreateDocumentL() { return new (ELeave) CSamDocument(*this); } };
LOCAL_C CApaApplication *NewApplication() { return new CSamApplication; }
void E32Main_addr_probe() {}
GLDEF_C TInt E32Main() { gFpErr = User::SetFloatingPointMode(EFpModeRunFast); return EikStart::RunApplication(NewApplication); }
