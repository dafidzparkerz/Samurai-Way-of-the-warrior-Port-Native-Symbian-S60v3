/* Sprites (blood on the ground, the 2D interface), HudManager, ScoreTable, MainMenu, ComixLevel, Tutorial, game_init. */
#include "game.h"

int g_debugKeys;

/* ---------------- portrait layout -> landscape screen ---------------- */
/* the original UI is 320 x 480 portrait; each group is scaled uniformly and placed on the 320 x 240 screen */
static const float G_S[]  = { 1, 0.75f, 0.75f, 0.75f, 0.59f, 0.75f, 0.65f, 1 };
static const float G_AX[] = { 0, 0, 80, 40, 65.6f, 40, 56, 0 };
static const float G_AY[] = { 0, 0, 0, -55, -30, -89.5f, -37.4f, 0 };

void SpriteUI::ToScreen(const Sprite *s, float &x, float &y, float &w, float &h)
{
    int g = s->group;
    if (g == G_FULL) { /* stretched over the whole screen */
        x = (s->cx - s->width * 0.5f) * (SCREEN_W / 320.0f); y = (s->cy - s->height * 0.5f) * (SCREEN_H / 480.0f);
        w = s->width * (SCREEN_W / 320.0f); h = s->height * (SCREEN_H / 480.0f);
        return;
    }
    float k = G_S[g];
    w = s->width * k; h = s->height * k;
    x = G_AX[g] + (s->cx - s->width * 0.5f) * k;
    y = G_AY[g] + (s->cy - s->height * 0.5f) * k;
}

/* ---------------- Sprite / SpriteManager ---------------- */
List<SpriteManager *> SpriteManager::all;

void Sprite::SetSizeXZ(float w, float h)
{
    width = w; height = h;
    Vector3 l[4] = { Vector3(-w / 2, 0, h / 2), Vector3(-w / 2, 0, -h / 2), Vector3(w / 2, 0, -h / 2), Vector3(w / 2, 0, h / 2) };
    if (manager && manager->plane == 0) { l[0] = Vector3(-w / 2, h / 2, 0); l[1] = Vector3(-w / 2, -h / 2, 0); l[2] = Vector3(w / 2, -h / 2, 0); l[3] = Vector3(w / 2, h / 2, 0); }
    for (int i = 0; i < 4; i++) wv[i] = client ? client->transform->TransformPoint(l[i]) : l[i];
}

SpriteManager::~SpriteManager() { for (int i = 0; i < sprites.n; i++) delete sprites[i]; all.Remove(this); }
void SpriteManager::Awake() { all.Add(this); }
void SpriteManager::OnDestroy() { all.Remove(this); }
int SpriteManager::texW() { return material && material->mainTexture ? material->mainTexture->width : 512; }
int SpriteManager::texH() { return material && material->mainTexture ? material->mainTexture->height : 512; }

Sprite *SpriteManager::AddSprite(GameObject *client, float w, float h, int lpx, int bpy, int pw, int ph, bool billboarded)
{
    Sprite *s = 0;
    for (int i = 0; i < sprites.n; i++) if (!sprites[i]->inUse) { s = sprites[i]; break; }
    if (!s) { s = new Sprite; sprites.Add(s); }
    *s = Sprite();
    s->manager = this; s->client = client; s->inUse = true; s->billboarded = billboarded; s->plane = plane;
    s->lowerLeftUV = PixelCoordToUVCoord(lpx, bpy);
    s->uvDimensions = PixelSpaceToUVSpace(pw, ph);
    s->SetSizeXZ(w, h);
    return s;
}
void SpriteManager::RemoveSprite(Sprite *s)
{
    if (!s || !s->inUse) return;
    if (s->client && !s->group) Object::Destroy(s->client);   /* the blood objects are made only for their sprite */
    s->inUse = false; s->client = 0; s->hidden = true;
}
void SpriteManager::DrawWorld(Camera *cam)
{
    if (!gameObject->activeSelf || !(cam->cullingMask & (1u << gameObject->layer))) return;
    for (int i = 0; i < sprites.n; i++) {
        Sprite *s = sprites[i];
        if (!s->inUse || s->hidden || s->group) continue;
        Vector2 uv[4] = { Vector2(s->lowerLeftUV.x, s->lowerLeftUV.y + s->uvDimensions.y), s->lowerLeftUV,
                          Vector2(s->lowerLeftUV.x + s->uvDimensions.x, s->lowerLeftUV.y), s->lowerLeftUV + s->uvDimensions };
        render_quad(s->wv, uv, material);
    }
}

/* ---------------- SpriteUI ---------------- */
Sprite *SpriteUI::AddElement(int group, float x, float y, float w, float h, float depth, int lpx, int bpy, int pw, int ph)
{
    Sprite *s = 0;
    for (int i = 0; i < sprites.n; i++) if (!sprites[i]->inUse) { s = sprites[i]; break; }
    if (!s) { s = new Sprite; sprites.Add(s); }
    *s = Sprite();
    s->manager = this; s->inUse = true; s->group = group; s->depth = depth;
    UpdateSpriteSize(s, x, y, w, h, lpx, bpy, pw, ph);
    /* keep the list in drawing order: far (big depth) first */
    sprites.Remove(s);
    int k = 0; while (k < sprites.n && sprites[k]->depth >= depth) k++;
    sprites.Insert(k, s);
    return s;
}
void SpriteUI::UpdateSpriteSize(Sprite *s, float x, float y, float w, float h, int lpx, int bpy, int pw, int ph)
{
    s->width = w; s->height = h; s->cx = x + w * 0.5f; s->cy = y + h * 0.5f;
    s->lowerLeftUV = PixelCoordToUVCoord(lpx, bpy);
    s->uvDimensions = PixelSpaceToUVSpace(pw, ph);
}
void SpriteUI::Draw()
{
    Texture2D *t = material ? material->mainTexture : 0;
    if (!t || !gameObject->activeSelf) return;
    for (int i = 0; i < sprites.n; i++) {
        Sprite *s = sprites[i];
        if (!s->inUse || s->hidden || s->width <= 0 || s->height <= 0) continue;
        float x, y, w, h; ToScreen(s, x, y, w, h);
        int sx = (int)(s->lowerLeftUV.x * t->width + 0.5f), sw = (int)(s->uvDimensions.x * t->width + 0.5f);
        int sh = (int)(s->uvDimensions.y * t->height + 0.5f);
        int sy = (int)((1 - s->lowerLeftUV.y) * t->height + 0.5f) - sh;
        int ix = (int)(x + 0.5f), iy = (int)(y + 0.5f), iw = (int)(x + w + 0.5f) - ix, ih = (int)(y + h + 0.5f) - iy;
        u32 tint = ((u32)(s->color.r * 255) << 16) | ((u32)(s->color.g * 255) << 8) | (u32)(s->color.b * 255);
        draw_image(t, sx, sy, sw, sh, ix, iy, iw, ih, s->color.a, tint);
    }
}

/* ---------------- HudManager ---------------- */
HudManager *HudManager::Instance;
struct UiRect { int Left, Bottom, Width, Height; };
static const UiRect Health100 = { 322, 187, 110, 24 }, Health125 = { 322, 213, 135, 24 }, Health150 = { 322, 239, 160, 24 }, HBar = { 443, 183, 24, 16 };
static const UiRect BloodTypes[4] = { { 322, 399, 82, 50 }, { 404, 399, 45, 50 }, { 449, 399, 62, 50 }, { 463, 456, 48, 57 } };

HudManager::HudManager()
    : currentAlpha(1), currentDuration(0), fadeDirection(-1), targetAlpha(0), alphaDifference(0), alphaColor(0, 0, 0, 1),
      Fade(0), OptionsButton(0), ComboButton(0), HealthBorder(0), HealthBar(0), HitsSprite(0), ExpSprite(0), CombosIsOn(false), ComboBackground(0),
      ComboGameTimeScale(1), MessageSprite(0), CurrentMessage(0), MenuResume(0), MenuQuit(0), MenuSeparator(0), MenuTimeScale(1), menuSel(0)
{
    DefaultSpriteUI = 0; startAlpha = 1; fadeDuration = 1; fadeIntoScene = true;
}
void HudManager::Awake() { Instance = this; }
void HudManager::OnDestroy() { if (Instance == this) Instance = 0; }
void HudManager::Start()
{
    SpriteUI *u = DefaultSpriteUI;
    Fade = u->AddElement(G_FULL, 0, 0, 320, 480, 1, 15, 15, 10, 10);
    OptionsButton = u->AddElement(G_TOPL, 0, 12, 26, 28, 10, 324, 161, 26, 28);
    ComboButton = u->AddElement(G_TOPR, 277, 6, 43, 35, 10, 468, 49, 43, 35);
    HealthBorder = u->AddElement(G_TOPR, 123, 13, 106, 24, 9, Health100.Left, Health100.Bottom, Health100.Width, Health100.Height);
    HealthBar = u->AddElement(G_TOPR, 126, 13, 100, 20, 8, HBar.Left, HBar.Bottom, HBar.Width, HBar.Height);
    HitsSprite = u->AddElement(G_TOPL, 68, 54, 90, 36, 10, 422, 160, 89, 29);
    HitsNumbers[0] = u->AddElement(G_TOPL, 34, 52, 28, 36, 10, 1, 94, 28, 36);
    HitsNumbers[1] = u->AddElement(G_TOPL, 10, 52, 28, 36, 10, 29, 94, 28, 36);
    u->HideSprite(HitsSprite); u->HideSprite(HitsNumbers[0]); u->HideSprite(HitsNumbers[1]);
    ExpSprite = u->AddElement(G_TOPL, 27, 9, 31, 31, 10, 480, 205, 31, 31);
    static const float ex[4] = { 105, 89, 73, 57 };
    for (int i = 0; i < 4; i++) ExpNumbers[i] = u->AddElement(G_TOPL, ex[i], 13, 18, 25, 10, 322, 131, 18, 25);
    u->HideSprite(ExpNumbers[1]); u->HideSprite(ExpNumbers[2]); u->HideSprite(ExpNumbers[3]);
    for (int i = 0; i < 8; i++) { Sprite *s = u->AddElement(G_CENTER, 0, 0, 0, 0, 7, 0, 0, 0, 0); u->HideSprite(s); BloodGui.Add(s); }
    ComboBackground = u->AddElement(G_COMBO, 0, 51, 320, 407, 5, 0, 512, 320, 407);
    u->HideSprite(ComboBackground);
    for (int j = 0; j < 6; j++) { HideComboSprites[j] = u->AddElement(G_COMBO, 55, (float)(214 + 35 * j), 270, 35, 4, 321, 511, 190, 15); u->HideSprite(HideComboSprites[j]); }
    MessageSprite = u->AddElement(G_CENTER, 50, 206, 222, 52, 3, 290, 106, 222, 52);
    CurrentMessage = E_MSG_NONE;
    MenuResume = u->AddElement(G_MENU, 67, 146, 190, 53, 2, 322, 295, 190, 53);
    MenuQuit = u->AddElement(G_MENU, 67, 227, 190, 53, 2, 322, 348, 190, 53);
    MenuSeparator = u->AddElement(G_MENU, 149, 393, 23, 33, 2, 488, 239, 23, 33);
    MenuTime[0] = u->AddElement(G_MENU, 188, 393, 19, 29, 2, 1, 94, 28, 36);
    MenuTime[1] = u->AddElement(G_MENU, 167, 393, 19, 29, 2, 29, 94, 28, 36);
    MenuTime[2] = u->AddElement(G_MENU, 125, 393, 19, 29, 2, 1, 94, 28, 36);
    MenuTime[3] = u->AddElement(G_MENU, 104, 393, 19, 29, 2, 29, 94, 28, 36);
    HideIngameMenu();
    ShowMessage(E_MSG_NONE);
    currentAlpha = startAlpha;
    if (fadeIntoScene) FadeIn();
}
static void now_hm(int &h, int &m) { plat_clock(&h, &m); }
void HudManager::Update()
{
    PersistentData *pd = PersistentData::GetInstance();
    SpriteUI *u = DefaultSpriteUI;
    if (pd->GameState == E_INGAME_MENU) {
        int h, m; now_hm(h, m);
        u->SetUV(MenuTime[0], 1 + 28 * (m % 10), 94); u->SetUV(MenuTime[1], 1 + 28 * (m / 10), 94);
        u->SetUV(MenuTime[2], 1 + 28 * (h % 10), 94); u->SetUV(MenuTime[3], 1 + 28 * (h / 10), 94);
        /* keys instead of touching the buttons */
        if (key_hit(K_UP) || key_hit(K_DOWN)) { menuSel ^= 1; PlayButton(); }
        Color dim(0.55f, 0.55f, 0.55f, 1), full(1, 1, 1, 1);
        MenuResume->SetColor(menuSel == 0 ? full : dim); MenuQuit->SetColor(menuSel == 1 ? full : dim);
        if (key_hit(K_FIRE) || key_hit(K_B)) {
            struct Press : Coroutine {
                HudManager *t; Sprite *s; float y; int which;
                bool MoveNext()
                {
                    CO_BEGIN
                    Time::timeScale = t->MenuTimeScale;
                    t->DefaultSpriteUI->UpdateSpriteSize(s, 67, y, 185, 50, 322, which ? 348 : 295, 190, 53);
                    t->PlayButton();
                    CO_WAIT(0.1f);
                    t->DefaultSpriteUI->UpdateSpriteSize(s, 67, y, 190, 53, 322, which ? 348 : 295, 190, 53);
                    CO_WAIT(0.1f);
                    if (which) PersistentData::GetInstance()->LoadMainMenu(); else t->HideIngameMenu();
                    CO_END
                }
            };
            Press *c = new Press; c->t = this; c->which = menuSel; c->s = menuSel ? MenuQuit : MenuResume; c->y = menuSel ? 227.0f : 146.0f;
            StartCoroutine(c);
            menuSel = 0;
        } else if (key_hit(K_MENU) || key_hit(K_BACK)) { PlayButton(); HideIngameMenu(); }
        return;
    }
    if (CombosIsOn) {
        if (key_hit(K_BACK) || key_hit(K_MENU) || key_hit(K_FIRE)) { PlayButton(); ShowComboUI(); }
        return;
    }
    if (pd->GameState != E_GAME) return;
    if (key_hit(K_MENU)) { PlayButton(); ShowIngameMenu(); }
    else if (key_hit(K_BACK)) { PlayButton(); ShowComboUI(); }
}
void HudManager::PlayButton() { if (ButtonSounds.n && audio()) audio()->PlayOneShot(ButtonSounds[RandomRange(0, ButtonSounds.n)]); }
void HudManager::Reset()
{
    StopAllCoroutines();
    while (BloodGuiInUse.n > 0) { Sprite *s = BloodGuiInUse[0]; DefaultSpriteUI->HideSprite(s); BloodGui.Add(s); BloodGuiInUse.RemoveAt(0); }
    SetHitsCount(0);
}
void HudManager::ShowIngameMenu()
{
    PersistentData *pd = PersistentData::GetInstance();
    if (pd->GameState == E_INGAME_MENU) return;
    if (CombosIsOn) ShowComboUI();
    SpriteUI *u = DefaultSpriteUI;
    u->ShowSprite(MenuResume); u->ShowSprite(MenuQuit); u->ShowSprite(MenuSeparator);
    for (int i = 0; i < 4; i++) u->ShowSprite(MenuTime[i]);
    MenuTimeScale = Time::timeScale;
    Time::timeScale = 0;
    pd->GameState = E_INGAME_MENU;
    menuSel = 0;
    MenuResume->SetColor(Color(1, 1, 1, 1)); MenuQuit->SetColor(Color(0.55f, 0.55f, 0.55f, 1));
    u->UpdateSpriteSize(OptionsButton, 0, 10, 30, 32, 324, 161, 26, 28);
}
void HudManager::HideIngameMenu()
{
    SpriteUI *u = DefaultSpriteUI;
    u->HideSprite(MenuResume); u->HideSprite(MenuQuit); u->HideSprite(MenuSeparator);
    for (int i = 0; i < 4; i++) u->HideSprite(MenuTime[i]);
    Time::timeScale = MenuTimeScale;
    PersistentData::GetInstance()->GameState = E_GAME;
    u->UpdateSpriteSize(OptionsButton, 0, 12, 26, 28, 324, 161, 26, 28);
}
void HudManager::SetHealthPercent(float cur, float max)
{
    if (!HealthBar) return;
    int num = (int)max;
    int w = (int)(cur / max * num);
    if (cur == 0) { DefaultSpriteUI->HideSprite(HealthBar); return; }
    DefaultSpriteUI->ShowSprite(HealthBar);
    DefaultSpriteUI->UpdateSpriteSize(HealthBar, 128, 16, (float)(w - 4), 17, HBar.Left, HBar.Bottom, HBar.Width, HBar.Height);
}
struct BlinkSprite : Coroutine {
    Sprite *s; int bw, bh; float i;
    bool MoveNext()
    {
        CO_BEGIN
        i = 0;
        while (!(i >= 20)) { i += 200 * Time::deltaTime; if (i > 20) i = 20; s->SetSizeXY(bw + i, bh + i); CO_FRAME(); }
        while (!(i <= 0)) { i -= 200 * Time::deltaTime; if (i < 0) i = 0; s->SetSizeXY(bw + i, bh + i); CO_FRAME(); }
        CO_END
    }
};
struct DisappearSprites : Coroutine {
    HudManager *t; int i;
    bool MoveNext()
    {
        CO_BEGIN
        for (i = 0; i > -10; i--) {
            t->HitsNumbers[0]->SetSizeXY(28.0f + i, 36.0f + i);
            if (!t->HitsNumbers[1]->hidden) t->HitsNumbers[1]->SetSizeXY(28.0f + i, 36.0f + i);
            CO_WAIT(0.04f);
        }
        t->DefaultSpriteUI->HideSprite(t->HitsSprite);
        t->DefaultSpriteUI->HideSprite(t->HitsNumbers[0]);
        t->DefaultSpriteUI->HideSprite(t->HitsNumbers[1]);
        CO_END
    }
};
void HudManager::SetHitsCount(int hits)
{
    if (!HitsSprite) return;
    SpriteUI *u = DefaultSpriteUI;
    if (hits == 0) {
        if (!HitsSprite->hidden) { DisappearSprites *c = new DisappearSprites; c->t = this; StartCoroutine(c); }
        return;
    }
    if (hits > 99) hits = 99;
    u->ShowSprite(HitsSprite); u->ShowSprite(HitsNumbers[0]); u->ShowSprite(HitsNumbers[1]);
    u->SetUV(HitsNumbers[0], 1 + 28 * (hits % 10), 94);
    { BlinkSprite *c = new BlinkSprite; c->s = HitsNumbers[0]; c->bw = 28; c->bh = 36; StartCoroutine(c); }
    if (hits > 9) {
        u->SetUV(HitsNumbers[1], 1 + 28 * (hits / 10), 94);
        BlinkSprite *c = new BlinkSprite; c->s = HitsNumbers[1]; c->bw = 28; c->bh = 36; StartCoroutine(c);
    } else u->HideSprite(HitsNumbers[1]);
}
void HudManager::SetExperience(int e)
{
    if (!ExpSprite) return;
    SpriteUI *u = DefaultSpriteUI;
    if (e == 0) { u->HideSprite(ExpNumbers[1]); u->HideSprite(ExpNumbers[2]); u->HideSprite(ExpNumbers[3]); u->SetUV(ExpNumbers[0], 322, 131); return; }
    if (e > 9999) e = 9999;
    int d[4] = { e % 10, e % 100 / 10, e % 1000 / 100, e / 1000 }, lim[4] = { 0, 9, 99, 999 };
    for (int i = 0; i < 4; i++) {
        if (e > lim[i]) { u->ShowSprite(ExpNumbers[i]); u->SetUV(ExpNumbers[i], 322 + 18 * d[i], 131); }
        else u->HideSprite(ExpNumbers[i]);
    }
}
void HudManager::ShowComboUI()
{
    ShowMessage(E_MSG_NONE);
    PersistentData *pd = PersistentData::GetInstance();
    if (pd->GameState == E_INGAME_MENU) return;
    SpriteUI *u = DefaultSpriteUI;
    if (CombosIsOn) {
        u->UpdateSpriteSize(ComboButton, 277, 6, 43, 35, 468, 49, 43, 35);
        Time::timeScale = ComboGameTimeScale;
        u->HideSprite(ComboBackground);
        for (int i = 0; i < 6; i++) u->HideSprite(HideComboSprites[i]);
    } else {
        ComboGameTimeScale = Time::timeScale;
        Time::timeScale = 0;
        u->ShowSprite(ComboBackground);
        if (pd->GameType == E_SINGLEPLAYER) {
            static const int lv[6] = { 300, 1000, 2250, 4000, 6000, 8500 };
            int e = pd->Experience();
            for (int i = 0; i < 6; i++) if (e < lv[i]) u->ShowSprite(HideComboSprites[i]);
        }
        u->UpdateSpriteSize(ComboButton, 277, 6, 47, 39, 468, 49, 43, 35);
    }
    CombosIsOn = !CombosIsOn;
}
struct ShowBloodCo : Coroutine {
    HudManager *t; Sprite *s; Color c;
    bool MoveNext()
    {
        CO_BEGIN
        if (t->BloodGui.n == 0) { pc = -1; return false; }
        s = t->BloodGui[0];
        t->BloodGui.RemoveAt(0);
        t->BloodGuiInUse.Add(s);
        CO_WAIT(RandomRange(0.0f, 0.05f));
        {
            c = Color(1, 1, 1, 0);   /* new Color(1,1,1) has alpha 1 in Unity: the splash appears at once */
            c.a = 1;
            const UiRect &r = BloodTypes[RandomRange(0, 4)];
            t->DefaultSpriteUI->UpdateSpriteSize(s, (float)RandomRange(50, 270), (float)RandomRange(100, 400),
                r.Width * RandomRange(0.8f, 1.1f), r.Height * RandomRange(0.8f, 1.1f), r.Left, r.Bottom, r.Width, r.Height);
            s->hidden = false;
        }
        s->SetColor(c);
        CO_WAIT(RandomRange(0.8f, 1.5f));
        while (!(c.a <= 0)) {
            c.a -= Time::deltaTime * 0.3f;
            if (c.a < 0) c.a = 0;
            s->SetColor(c);
            CO_FRAME();
        }
        t->DefaultSpriteUI->HideSprite(s);
        t->BloodGui.Add(s);
        t->BloodGuiInUse.Remove(s);
        CO_END
    }
};
void HudManager::ShowBloodSplash()
{
    int n = RandomRange(3, 6);
    while (n-- > 0) { ShowBloodCo *c = new ShowBloodCo; c->t = this; StartCoroutine(c); }
}
struct BlinkMessage : Coroutine {
    HudManager *t; int msg, count; float first, on, off; int i;
    bool MoveNext()
    {
        CO_BEGIN
        CO_WAIT(first);
        for (i = 0; i < count; i++) {
            t->ShowMessage(msg);
            CO_WAIT(on);
            HudManager::GetInstance()->ShowMessage(E_MSG_NONE);
            CO_WAIT(off);
        }
        CO_END
    }
};
Coroutine *HudManager::ShowGoMessage() { BlinkMessage *c = new BlinkMessage; c->t = this; c->msg = E_MSG_GO; c->count = 6; c->first = 1; c->on = 0.5f; c->off = 0.2f; return c; }
Coroutine *HudManager::ShowComboMessage() { BlinkMessage *c = new BlinkMessage; c->t = this; c->msg = E_MSG_NEW_COMBO; c->count = 4; c->first = 0.5f; c->on = 0.4f; c->off = 0.15f; return c; }
void HudManager::ShowMessage(int m)
{
    if (!MessageSprite) return;
    SpriteUI *u = DefaultSpriteUI;
    switch (m) {
    case E_MSG_NONE: u->HideSprite(MessageSprite); return;
    case E_MSG_DEATH: u->UpdateSpriteSize(MessageSprite, 50, 206, 222, 54, 290, 106, 222, 52); break;
    case E_MSG_DOJO_START: u->UpdateSpriteSize(MessageSprite, 50, 206, 222, 54, 2, 52, 222, 52); break;
    case E_MSG_AREA_CLEAR: u->UpdateSpriteSize(MessageSprite, 50, 206, 222, 54, 226, 52, 222, 52); break;
    case E_MSG_GO: u->UpdateSpriteSize(MessageSprite, 90, 108, 140, 59, 322, 459, 140, 59); break;
    case E_MSG_NEW_COMBO: u->UpdateSpriteSize(MessageSprite, 73, 204, 191, 35, 321, 494, 191, 35); break;
    }
    CurrentMessage = m;
    u->ShowSprite(MessageSprite);
}
void HudManager::FadeIn(float duration, float to) { currentDuration = duration; targetAlpha = to; alphaDifference = Mathf::Clamp01(currentAlpha - targetAlpha); fadeDirection = -1; }
void HudManager::FadeOut(float duration, float to) { currentDuration = duration; targetAlpha = to; alphaDifference = Mathf::Clamp01(targetAlpha - currentAlpha); fadeDirection = 1; }
void HudManager::LateUpdate()
{
    if ((fadeDirection == -1 && !(currentAlpha <= targetAlpha)) || (fadeDirection == 1 && currentAlpha < targetAlpha)) {
        currentAlpha += fadeDirection * alphaDifference * (Time::deltaTime / (currentDuration > 0 ? currentDuration : 0.001f));
        currentAlpha = Mathf::Clamp01(currentAlpha);
    }
    if (!Fade) return;
    alphaColor.a = currentAlpha;
    Fade->SetColor(alphaColor);
    if (currentAlpha == 0) DefaultSpriteUI->HideSprite(Fade); else DefaultSpriteUI->ShowSprite(Fade);
}

/* ---------------- ScoreTable ---------------- */
ScoreTable *ScoreTable::Instance;
static const int SNumbers[10] = { 487, 289, 311, 333, 355, 377, 399, 421, 443, 465 };
void ScoreTable::Awake() { Instance = this; }
void ScoreTable::OnDestroy() { if (Instance == this) Instance = 0; }
Sprite *ScoreTable::Num(float x, float y) { return DefaultSpriteUI->AddElement(G_SCORE, x, y, 22, 30, 9, SNumbers[0], 32, 22, 30); }
void ScoreTable::Start()
{
    SpriteUI *u = DefaultSpriteUI;
    Background = u->AddElement(G_FULL, 0, 0, 320, 480, 10, 300, 70, 10, 10);
    Caption = u->AddElement(G_SCORE, 72, 76, 176, 134, 9, 335, 188, 176, 134);
    CaptionBest1 = u->AddElement(G_SCORE, 66, 248, 49, 18, 9, 265, 53, 49, 18);
    CaptionBest2 = u->AddElement(G_SCORE, 116, 248, 138, 18, 9, 369, 53, 138, 18);
    CaptionCurrent1 = u->AddElement(G_SCORE, 66, 350, 49, 18, 9, 317, 53, 49, 18);
    CaptionCurrent2 = u->AddElement(G_SCORE, 116, 350, 138, 18, 9, 369, 53, 138, 18);
    BestRounds[0] = Num(220, 275); BestRounds[1] = Num(198, 275);
    CurrentRounds[0] = Num(220, 379); CurrentRounds[1] = Num(198, 379);
    static const float sx[4] = { 144, 122, 100, 78 };
    for (int i = 0; i < 4; i++) { BestScore[i] = Num(sx[i], 275); CurrentScore[i] = Num(sx[i], 379); }
    for (int i = 0; i < u->sprites.n; i++) u->sprites[i]->hidden = true;
}
void ScoreTable::ShowNumber(Sprite **d, int nd, int v)
{
    SpriteUI *u = DefaultSpriteUI;
    int maxv = nd == 2 ? 99 : 9999;
    if (v > maxv) v = maxv;
    int lim = 0;
    for (int i = 0; i < nd; i++) {
        int dig = v; for (int k = 0; k < i; k++) dig /= 10; dig %= 10;
        if (i == 0 || v > lim) { u->ShowSprite(d[i]); u->SetUV(d[i], SNumbers[dig], 32); }
        else u->HideSprite(d[i]);
        lim = lim * 10 + 9;
    }
}
void ScoreTable::SetOn()
{
    struct Show : Coroutine {
        ScoreTable *t;
        bool MoveNext()
        {
            CO_BEGIN
            HudManager::GetInstance()->FadeOut(0.5f);
            CO_WAIT(0.6f);
            {
                SpriteUI *u = t->DefaultSpriteUI;
                u->ShowSprite(t->Background); u->ShowSprite(t->Caption); u->ShowSprite(t->CaptionBest1); u->ShowSprite(t->CaptionBest2);
                u->ShowSprite(t->CaptionCurrent1); u->ShowSprite(t->CaptionCurrent2);
                PersistentData *pd = PersistentData::GetInstance();
                t->ShowNumber(t->BestScore, 4, pd->BestScore());
                t->ShowNumber(t->CurrentScore, 4, pd->Experience());
                t->ShowNumber(t->CurrentRounds, 2, pd->CurrentRound());
                t->ShowNumber(t->BestRounds, 2, pd->BestRounds());
                t->ScoreOn = true;
                t->WaitTimer = Time::timeSinceLevelLoad + 1;
            }
            CO_END
        }
    };
    Show *c = new Show; c->t = this; StartCoroutine(c);
}
void ScoreTable::FadeTo(const Color &c)
{
    Sprite *l[] = { Caption, CaptionBest1, CaptionBest2, CaptionCurrent1, CaptionCurrent2, BestRounds[0], BestRounds[1], CurrentRounds[0], CurrentRounds[1],
                    BestScore[0], BestScore[1], BestScore[2], BestScore[3], CurrentScore[0], CurrentScore[1], CurrentScore[2], CurrentScore[3] };
    for (unsigned i = 0; i < sizeof l / sizeof l[0]; i++) l[i]->SetColor(c);
}
void ScoreTable::Update()
{
    if (!ScoreOn || WaitTimer > Time::timeSinceLevelLoad || !(g_keys & ~g_keysPrev)) return;
    struct LoadMenu : Coroutine {
        ScoreTable *t; Color c;
        bool MoveNext()
        {
            CO_BEGIN
            t->ScoreOn = false;
            c = Color(1, 1, 1, 1);
            LevelData::GetInstance()->EndOfDojo();
            while (!(c.a <= 0)) { c.a -= Time::deltaTime; if (c.a < 0) c.a = 0; t->FadeTo(c); CO_FRAME(); }
            CO_FRAME();
            PersistentData::GetInstance()->LoadMainMenu();
            CO_END
        }
    };
    LoadMenu *c = new LoadMenu; c->t = this; StartCoroutine(c);
}

/* ---------------- MainMenu ---------------- */
/* the buttons are 3D objects whose colliders sit on layers 26..31; keys pick one and a frame marks it */
static GameObject *menu_button(int layer)
{
    for (int i = 0; i < g_objects.n; i++) {
        GameObject *g = g_objects[i];
        if (g->layer == layer && g->activeSelf && g->GetComponent("BoxCollider")) return g;
    }
    return 0;
}
static bool button_rect(GameObject *g, float &x0, float &y0, float &x1, float &y1)
{
    BoxCollider *b = (BoxCollider *)g->GetComponent("BoxCollider");
    Camera *cam = Camera::main();
    if (!b || !cam) return false;
    x0 = y0 = 1e9f; x1 = y1 = -1e9f;
    Transform *t = g->transform;
    for (int i = 0; i < 8; i++) {
        Vector3 p = b->center + Vector3((i & 1 ? 0.5f : -0.5f) * b->size.x, (i & 2 ? 0.5f : -0.5f) * b->size.y, (i & 4 ? 0.5f : -0.5f) * b->size.z);
        float sx, sy;
        if (!render_world_to_screen(cam, t->TransformPoint(p), sx, sy)) return false;
        if (sx < x0) x0 = sx; if (sx > x1) x1 = sx; if (sy < y0) y0 = sy; if (sy > y1) y1 = sy;
    }
    return true;
}
static void frame_rect(float x0, float y0, float x1, float y1, u16 c)
{
    int a = (int)x0 - 2, b = (int)y0 - 2, w = (int)(x1 - x0) + 4, h = (int)(y1 - y0) + 4;
    draw_fill(a, b, w, 2, c); draw_fill(a, b + h - 2, w, 2, c); draw_fill(a, b, 2, h, c); draw_fill(a + w - 2, b, 2, h, c);
}
static MainMenu *g_menu;

void MainMenu::Awake() { Music = audio(); g_menu = this; }
void MainMenu::OnDestroy() { if (g_menu == this) g_menu = 0; g_orthoZoom = 0; g_orthoPan = 0; if (g_sideArt) { xfree(g_sideArt); g_sideArt = 0; } }
/* The menu page is portrait and stays whole in the middle; the sides show a blurred copy of the title picture (data/menu_bg.bin, tools/launcher_art.py) */
void MainMenu::Update() { g_orthoZoom = 0; }
struct MenuFadeInMusic : Coroutine {
    MainMenu *t; float speed, volume;
    bool MoveNext()
    {
        CO_BEGIN
        volume = 0;
        while (!(volume >= 0.7f)) { volume += speed * Time::deltaTime * 0.7f; if (volume > 0.7f) volume = 0.7f; if (t->Music) t->Music->setVolume(volume); CO_FRAME(); }
        CO_END
    }
};
struct MenuFadeOutMusic : Coroutine {
    MainMenu *t; float speed, volume;
    bool MoveNext()
    {
        CO_BEGIN
        volume = 0.7f;
        while (!(volume <= 0)) {
            volume -= speed * Time::deltaTime * 0.7f;
            if (volume < 0) { if (t->Music) t->Music->Stop(); volume = 0; }
            if (t->Music) t->Music->setVolume(volume);
            CO_FRAME();
        }
        CO_END
    }
};
Coroutine *MainMenu::FadeOutMusic(float speed) { MenuFadeOutMusic *c = new MenuFadeOutMusic; c->t = this; c->speed = speed; return c; }
void MainMenu::Start()
{
    Anims = animation();
    MenuFadeInMusic *c = new MenuFadeInMusic; c->t = this; c->speed = 0.1f; StartCoroutine(c);
    PersistentData::GetInstance()->GameState = E_MAIN_MENU;
    PersistentData::GetInstance()->LoadSinglePlayer();
    g_orthoZoom = 0; g_orthoPan = 0;
    if (!g_sideArt) { int n = 0; g_sideArt = (u16 *)plat_load("menu_bg.bin", &n); if (g_sideArt && n != SCREEN_W * SCREEN_H * 2) { xfree(g_sideArt); g_sideArt = 0; } }
    sel = PersistentData::GetInstance()->IsSaveExist() ? 28 : 29;
}
struct StartGameCo : Coroutine {
    MainMenu *t;
    bool MoveNext()
    {
        CO_BEGIN
        CO_WAIT(0.3f);
        t->Anims->Play(PersistentData::GetInstance()->IsSaveExist() ? "fadeoutR" : "fadeOut");
        t->StartCoroutine(t->FadeOutMusic(4));
        CO_WAIT(0.4f);
        if (t->LoadingScreen && t->LoadingScreen->animation()) t->LoadingScreen->animation()->Play();
        CO_WAIT(0.4f);
        t->LoadLevel();
        CO_END
    }
};
void MainMenu::Press(int id)
{
    PersistentData *pd = PersistentData::GetInstance();
    ButtonID = id;
    AudioClip *click = ButtonClips.n > 1 ? ButtonClips[1] : 0;
    if (MenuState == 1) {
        AudioSource::PlayClipAtPoint(click, Vector3());
        MenuState = 0;
        if (id == 28) { Anims->Play("resumeR"); }
        else if (id == 29) {
            if (pd->IsSaveExist()) {
                struct Confirm : Coroutine {
                    MainMenu *t;
                    bool MoveNext()
                    {
                        CO_BEGIN
                        t->Anims->Play("newGameR");
                        CO_WAIT(0.5f);
                        if (t->ConfirmDialog->animation()) t->ConfirmDialog->animation()->Play("fadeIn");
                        t->MenuState = 3;
                        t->sel = 27;
                        CO_END
                    }
                };
                Confirm *c = new Confirm; c->t = this; StartCoroutine(c);
                return;
            }
            Anims->Play("newGame");
        } else if (id == 30) Anims->Play(pd->IsSaveExist() ? "dojoR" : "dojo");
        else if (id == 31) Anims->Play(pd->IsSaveExist() ? "helpR" : "help");
        StartGameCo *c = new StartGameCo; c->t = this; StartCoroutine(c);
    } else if (MenuState == 3) {
        MenuState = 0;
        if (id == 26) {
            AudioSource::PlayClipAtPoint(click, Vector3());
            struct Yes : Coroutine {
                MainMenu *t;
                bool MoveNext()
                {
                    CO_BEGIN
                    t->ConfirmDialog->animation()->Play("clickYes");
                    CO_WAIT(0.3f);
                    t->ConfirmDialog->animation()->Play("fadeOut");
                    t->Anims->Play(PersistentData::GetInstance()->IsSaveExist() ? "fadeoutR" : "fadeOut");
                    t->StartCoroutine(t->FadeOutMusic(4));
                    CO_WAIT(0.3f);
                    if (t->LoadingScreen && t->LoadingScreen->animation()) t->LoadingScreen->animation()->Play();
                    CO_WAIT(0.4f);
                    t->LoadLevel();
                    CO_END
                }
            };
            Yes *c = new Yes; c->t = this; StartCoroutine(c);
        } else {
            AudioSource::PlayClipAtPoint(ButtonClips.n ? ButtonClips[0] : 0, Vector3());
            struct No : Coroutine {
                MainMenu *t;
                bool MoveNext()
                {
                    CO_BEGIN
                    t->ConfirmDialog->animation()->Play("clickNo");
                    CO_WAIT(0.4f);
                    t->ConfirmDialog->animation()->Play("fadeOut");
                    CO_WAIT(0.4f);
                    t->MenuState = 1;
                    t->sel = 29;
                    CO_END
                }
            };
            No *c = new No; c->t = this; StartCoroutine(c);
        }
    }
}
void MainMenu::PlayerInput()
{
    u32 hit = g_keys & ~g_keysPrev;
    if (!hit) return;
    PersistentData *pd = PersistentData::GetInstance();
    if (MenuState == 2) {
        MenuState = 0;
        Anims->Play(pd->IsSaveExist() ? "fadeInR" : "fadeIn");
        if (TouchToStart && TouchToStart->animation()) TouchToStart->animation()->Play("fadeOut", PlayMode_StopSameLayer);
        Invoke("FadeIn", 0.5f);
        AudioSource::PlayClipAtPoint(TouchClip, Vector3());
    } else if (MenuState == 1) {
        int first = pd->IsSaveExist() ? 28 : 29;
        if (key_hit(K_UP)) sel = sel > first ? sel - 1 : 31;
        else if (key_hit(K_DOWN)) sel = sel < 31 ? sel + 1 : first;
        else if (key_hit(K_FIRE) || key_hit(K_B) || key_hit(K_MENU)) Press(sel);
    } else if (MenuState == 3) {
        if (key_hit(K_LEFT) || key_hit(K_RIGHT) || key_hit(K_UP) || key_hit(K_DOWN)) sel = sel == 26 ? 27 : 26;
        else if (key_hit(K_FIRE) || key_hit(K_B)) Press(sel);
        else if (key_hit(K_BACK)) Press(27);
    }
}
void MainMenu::LoadLevel()
{
    PersistentData *pd = PersistentData::GetInstance();
    if (ButtonID == 29 || ButtonID == 26) pd->StartNewGame();
    else if (ButtonID == 28) pd->ResumeSinglePlayer();
    else if (ButtonID == 30) pd->StartNewDojo();
    else if (ButtonID == 31) pd->StartTutorial();
}
void MainMenu::Draw()
{
    if (MenuState != 1 && MenuState != 3) return;
    GameObject *b = menu_button(sel);
    float x0, y0, x1, y1;
    if (b && button_rect(b, x0, y0, x1, y1)) frame_rect(x0, y0, x1, y1, 0xf800);
}
bool MainMenu::Message(const char *name, void *)
{
    if (str_eq(name, "PlayerInput")) { PlayerInput(); return true; }
    if (str_eq(name, "FadeIn")) { MenuState = 1; return true; }
    return false;
}

/* ---------------- ComixLevel ---------------- */
/* the page is portrait: it is shown at full width, scrolling down by itself; up / down scroll by hand */
static float g_comixScroll; static bool g_comixManual;
static const char *AnimForward[11] = { "move1", "move2", "move3", "move4", "move5", "move6", "move7", "move8", "move9", "move10", "move11" };
static const char *AnimBack[11] = { "back1", "back2", "back3", "back4", "back5", "back6", "back7", "back8", "back9", "back10", "back11" };
struct ComixMusic : Coroutine {
    ComixLevel *t; float speed, volume; bool in;
    bool MoveNext()
    {
        CO_BEGIN
        volume = in ? 0 : 0.4f;
        while (in ? !(volume >= 0.4f) : !(volume <= 0)) {
            volume += (in ? 1 : -1) * speed * Time::deltaTime * 0.4f;
            if (volume > 0.4f) volume = 0.4f; if (volume < 0) volume = 0;
            if (t->Music) t->Music->setVolume(volume);
            CO_FRAME();
        }
        CO_END
    }
};
void ComixLevel::Awake() { anim_state(animation(), "load")->layer = 1; }
void ComixLevel::Start()
{
    Music = audio();
    ComixMusic *c = new ComixMusic; c->t = this; c->speed = 4; c->in = true; StartCoroutine(c);
    g_orthoZoom = 1; g_orthoPan = -1; g_comixScroll = 0; g_comixManual = false;
}
void ComixLevel::OnDestroy() { g_orthoZoom = 0; g_orthoPan = 0; }
void ComixLevel::Update()
{
    if (key_down(K_UP)) { g_orthoPan -= 1.5f * Time::deltaTime; g_comixManual = true; }
    else if (key_down(K_DOWN)) { g_orthoPan += 1.5f * Time::deltaTime; g_comixManual = true; }
    else if (!g_comixManual) { g_comixScroll += Time::deltaTime; if (g_comixScroll > 1.5f) g_orthoPan += 0.25f * Time::deltaTime; }
    g_orthoPan = Mathf::Clamp(g_orthoPan, -1.0f, 1.0f);
}
void ComixLevel::PlayerInput()
{
    bool next = key_hit(K_RIGHT) || key_hit(K_FIRE) || key_hit(K_C) || key_hit(K_B);
    bool back = key_hit(K_LEFT) || key_hit(K_A);
    if (!next && !back) return;
    AudioClip *snd = NextPage.n ? NextPage[RandomRange(0, NextPage.n)] : 0;
    if (next) {
        if (CurrentPage < MaxPages - 1) {
            AudioSource::PlayClipAtPoint(snd, transform()->position());
            animation()->Play(AnimForward[CurrentPage]);
            CurrentPage++;
        } else if (CurrentPage == MaxPages - 1) {
            AudioSource::PlayClipAtPoint(snd, transform()->position());
            if (LoadingScreen && LoadingScreen->animation()) LoadingScreen->animation()->Play("loading");
            ComixMusic *c = new ComixMusic; c->t = this; c->speed = 2; c->in = false; StartCoroutine(c);
            Invoke("LoadNextLevel", 1);
            CurrentPage++;
        } else return;
    } else if (CurrentPage <= MaxPages && CurrentPage > 0 && CurrentPage - 1 < 11) {
        AudioSource::PlayClipAtPoint(snd, transform()->position());
        animation()->Play(AnimBack[CurrentPage - 1]);
        CurrentPage--;
    } else return;
    g_orthoPan = -1; g_comixScroll = 0; g_comixManual = false;
}
bool ComixLevel::Message(const char *name, void *)
{
    if (str_eq(name, "PlayerInput")) { PlayerInput(); return true; }
    if (str_eq(name, "LoadNextLevel")) { PersistentData::GetInstance()->LoadLevel(NextLevel, 0); return true; }
    return false;
}

/* ---------------- Tutorial ---------------- */
/* the tutorial is a film made for the tall screen: show its whole height */
void Tutorial::Start() { g_fovScale = 1.0f; }
void Tutorial::OnDestroy() { g_fovScale = 0.7f; }
void Tutorial::Update() { if (Time::timeSinceLevelLoad > 0.5f && (g_keys & ~g_keysPrev)) PersistentData::GetInstance()->LoadMainMenu(); }

/* ---------------- hooks ---------------- */
static void draw3d(Camera *cam)
{
    if (cam->orthographic) return;
    for (int i = 0; i < SpriteManager::all.n; i++) {
        SpriteManager *m = SpriteManager::all[i];
        if (!script_is(m->script, "SpriteUI")) m->DrawWorld(cam);
    }
}
static void draw2d(void)
{
    /* UI managers by their camera depth */
    SpriteUI *l[8]; int n = 0;
    for (int i = 0; i < SpriteManager::all.n && n < 8; i++) {
        SpriteManager *m = SpriteManager::all[i];
        if (!script_is(m->script, "SpriteUI")) continue;
        SpriteUI *u = (SpriteUI *)m;
        int k = n; while (k > 0 && l[k - 1]->DrawDepth > u->DrawDepth) { l[k] = l[k - 1]; k--; }
        l[k] = u; n++;
    }
    for (int i = 0; i < n; i++) {
        SpriteUI *u = l[i];
        /* the fade is a black square: drawn as a fill */
        HudManager *h = HudManager::GetInstance();
        if (h && h->DefaultSpriteUI == u && h->Fade) {
            bool fh = h->Fade->hidden; h->Fade->hidden = true;
            u->Draw();
            h->Fade->hidden = fh;
            if (!fh) draw_fill(0, 0, SCREEN_W, SCREEN_H, 0, h->Fade->color.a);
        } else u->Draw();
    }
    if (g_menu) g_menu->Draw();
}
static void frame_end(void)
{
    actions_sweep();
}
void game_init(void)
{
    g_frameEnd = frame_end;
    g_draw3d = draw3d;
    g_draw2d = draw2d;
}
