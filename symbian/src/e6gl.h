/* Nokia E6 only: the small picture goes to the graphics chip as a texture, the chip enlarges it to the whole screen (OpenGL ES 1.x).
   libgles_cm.dll is loaded by hand (its ordinals are frozen), so the game also starts where it is missing. */
#ifndef E6GL_H
#define E6GL_H
class CGlWin : public CCoeControl                           /* a window of its own above the launcher's: whatever the window server draws into a window covers the chip's picture */
{
public: void ConstructL() { CreateWindowL(); SetExtentToWholeScreen(); ActivateL(); } RWindow &Win() { return Window(); }
private: void Draw(const TRect &) const {}
};
class CGl : public CBase
{
public:
    enum { KTexW = 512, KTexH = 256 }; TUint16 iPix[KTexW * KTexH]; TInt iErr, iStep;
    ~CGl() { Close(); }
    TInt Open()                                             /* 0, or the step that failed (iErr: the reason) */
    {
        iStep = 1; iErr = iLib.Load(_L("libgles_cm.dll")); if (iErr) return iStep; iLoaded = ETrue; static const TUint8 ord[EFns] = { 14, 17, 1, 6, 3, 18, 22, 133, 15, 8, 7, 23, 67, 29, 125, 128, 127, 100, 56, 57, 131, 120, 54, 132, 68 };
        iStep = 2; for (TInt i = 0; i < EFns; i++) if (!(iF[i] = iLib.Lookup(ord[i]))) { iErr = -1000 - ord[i]; return iStep; }
        iStep = 3; iWin = new CGlWin; if (!iWin) { iErr = KErrNoMemory; return iStep; } TRAP(iErr, iWin->ConstructL()); if (iErr) return iStep; CCoeEnv::Static()->WsSession().Flush();
        iStep = 4; iDpy = F1(EGetDisplay, 0); if (!iDpy || !F3(EInit, iDpy, 0, 0)) return Bad();
        iStep = 5; const TInt at[] = { 0x3033, 4, 0x3024, 5, 0x3023, 6, 0x3022, 5, 0x3038 }; TInt cfg[16], n = 0; if (!F5(EChoose, iDpy, (TInt)at, (TInt)cfg, 16, (TInt)&n) || n < 1) return Bad();       /* window surface, 5 6 5 bits or more */
        iStep = 6; TInt c = 0; for (; c < n; c++) if ((iSurf = F4(EWindow, iDpy, cfg[c], (TInt)&iWin->Win(), 0)) != 0) break; if (!iSurf) return Bad();
        iStep = 7; iCtx = F4(EContext, iDpy, cfg[c], 0, 0); if (!iCtx) return Bad(); iStep = 8; if (!F4(ECurrent, iDpy, iSurf, iSurf, iCtx)) return Bad(); F2(EInterval, iDpy, 0);
        iStep = 9; TUint t = 0; F2(EGenTex, 1, (TInt)&t); F2(EBindTex, 0xDE1, t); F3(ETexPar, 0xDE1, 0x2801, 0x2601); F3(ETexPar, 0xDE1, 0x2800, 0x2601); F3(ETexPar, 0xDE1, 0x2802, 0x812F); F3(ETexPar, 0xDE1, 0x2803, 0x812F);         /* smooth, clamped */
        F2(EStore, 0xCF5, 2); F9(EImage, 0xDE1, 0, 0x1907, KTexW, KTexH, 0, 0x1907, 0x8363, 0); F1(EEnable, 0xDE1); F1(EArray, 0x8074); F1(EArray, 0x8078); TSize s = iWin->Size(); F4(EView, 0, 0, s.iWidth, s.iHeight);
        iErr = F0(EGlErr); if (iErr) return iStep; iStep = 0; return 0;
    }
    TInt Upload(TInt w, TInt h) { F9(ESub, 0xDE1, 0, 0, 0, w, h, 0x1907, 0x8363, (TInt)iPix); return 0; }
    TBool Show(TInt w, TInt h)                              /* corners in 16.16; half a texel inside, so that nothing from beside the picture mixes in */
    {
        const TInt o = 65536, u0 = o / 2 / KTexW, v0 = o / 2 / KTexH, u1 = (w * 2 - 1) * (o / 2 / KTexW), v1 = (h * 2 - 1) * (o / 2 / KTexH);
        const TInt p[8] = { -o, o, o, o, -o, -o, o, -o }, t[8] = { u0, v0, u1, v0, u0, v1, u1, v1 }; F4(EVertex, 2, 0x140C, 0, (TInt)p); F4(ECoord, 2, 0x140C, 0, (TInt)t); F3(EDraw, 5, 0, 4);
        if (F2(ESwap, iDpy, iSurf)) return ETrue; iStep = 10; Bad(); return EFalse;
    }
    void Close()
    {
        if (iDpy) { F4(ECurrent, iDpy, 0, 0, 0); if (iCtx) F2(EFreeCtx, iDpy, iCtx); if (iSurf) F2(EFreeSurf, iDpy, iSurf); F1(ETerm, iDpy); } iDpy = iCtx = iSurf = 0; delete iWin; iWin = 0; if (iLoaded) iLib.Close(); iLoaded = EFalse;
    }
private:
    enum { EGetDisplay, EInit, EChoose, EWindow, EContext, ECurrent, ESwap, EInterval, EEglErr, EFreeSurf, EFreeCtx, ETerm, EGenTex, EBindTex, EImage, ESub, ETexPar, EStore, EEnable, EArray, EVertex, ECoord, EDraw, EView, EGlErr, EFns };
    TInt Bad() { iErr = F0(EEglErr); return iStep; }
    TInt F0(TInt f) { return ((TInt (*)())iF[f])(); }
    TInt F1(TInt f, TInt a) { return ((TInt (*)(TInt))iF[f])(a); }
    TInt F2(TInt f, TInt a, TInt b) { return ((TInt (*)(TInt, TInt))iF[f])(a, b); }
    TInt F3(TInt f, TInt a, TInt b, TInt c) { return ((TInt (*)(TInt, TInt, TInt))iF[f])(a, b, c); }
    TInt F4(TInt f, TInt a, TInt b, TInt c, TInt d) { return ((TInt (*)(TInt, TInt, TInt, TInt))iF[f])(a, b, c, d); }
    TInt F5(TInt f, TInt a, TInt b, TInt c, TInt d, TInt e) { return ((TInt (*)(TInt, TInt, TInt, TInt, TInt))iF[f])(a, b, c, d, e); }
    TInt F9(TInt f, TInt a, TInt b, TInt c, TInt d, TInt e, TInt g, TInt h, TInt i, TInt j) { return ((TInt (*)(TInt, TInt, TInt, TInt, TInt, TInt, TInt, TInt, TInt))iF[f])(a, b, c, d, e, g, h, i, j); }
    RLibrary iLib; TBool iLoaded; TLibraryFunction iF[EFns]; CGlWin *iWin; TInt iDpy, iSurf, iCtx;
};
#endif
