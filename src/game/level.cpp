/* PersistentData, LevelData and its caches, GameZone / GameZoneSP / GameZoneDojo, LoadNextLevel, Teleport, RotateObject. */
#include "game.h"

/* ---------------- PersistentData ---------------- */
PersistentData *PersistentData::Instance;
void PersistentData::Awake()
{
    if (alive(Instance) && Instance != this) { Destroy(this); return; }
    Instance = this;
    DontDestroyOnLoad(this);
}
void PersistentData::OnDestroy() { if (Instance == this) Instance = 0; }
void PersistentData::SetExperience(int value)
{
    HudManager *hud = HudManager::GetInstance();
    if (GameType == E_SINGLEPLAYER) {
        int old = _ExperienceSP;
        _ExperienceSP = value;
        if (GameState == E_GAME && hud) {
            static const int lv[] = { 300, 1000, 2250, 4000, 6000, 8500 };
            for (int i = 0; i < 6; i++) if (old < lv[i] && _ExperienceSP > lv[i]) { hud->StartCoroutine(hud->ShowComboMessage()); break; }
            hud->SetExperience(_ExperienceSP);
        }
    } else {
        _ExperienceDojo = value;
        if (GameState == E_GAME && hud) hud->SetExperience(_ExperienceDojo);
    }
}
void PersistentData::SaveSingleplayer()
{
    if (GameType != E_SINGLEPLAYER) return;
    PlayerPrefs::SetInt("level", CurrentLevel()); PlayerPrefs::SetInt("zone", CurrentZone()); PlayerPrefs::SetInt("exp", Experience());
}
void PersistentData::SaveDojo()
{
    if (GameType != E_DOJO) return;
    if (BestRounds() < CurrentRound()) PlayerPrefs::SetInt("BestRounds", CurrentRound());
    if (BestScore() < Experience()) PlayerPrefs::SetInt("BestScore", Experience());
}
void PersistentData::LoadSinglePlayer()
{
    if (GameType != E_SINGLEPLAYER) return;
    SetCurrentLevel(PlayerPrefs::GetInt("level")); SetCurrentZone(PlayerPrefs::GetInt("zone")); SetExperience(PlayerPrefs::GetInt("exp"));
}
void PersistentData::LoadMainMenu()
{
    Time::timeScale = 1;
    SetCurrentRound(0); SetCurrentZone(0); SetExperience(0);
    Application::LoadLevel(0);
}
void PersistentData::StartNewGame()
{
    GameType = E_SINGLEPLAYER; SetCurrentLevel(9); SetCurrentZone(0); SetExperience(0);
    SaveSingleplayer();
    Application::LoadLevel(CurrentLevel());
}
void PersistentData::StartNewDojo()
{
    GameType = E_DOJO; SetCurrentLevel(8); SetCurrentZone(0); SetExperience(0); SetCurrentRound(1);
    Application::LoadLevel(CurrentLevel());
}
void PersistentData::ResumeSinglePlayer()
{
    GameType = E_SINGLEPLAYER;
    LoadSinglePlayer();
    Application::LoadLevel(CurrentLevel());
}
void PersistentData::StartTutorial()
{
    GameType = E_TUTORIAL; SetCurrentLevel(17); SetCurrentZone(0); SetExperience(0);
    Application::LoadLevel(CurrentLevel());
}
void PersistentData::LoadLevel(int nextLevel, int currentZone)
{
    SetCurrentLevel(nextLevel); SetCurrentZone(currentZone);
    SaveSingleplayer();
    Application::LoadLevel(nextLevel);
}
bool PersistentData::Message(const char *name, void *)
{
    if (str_eq(name, "ReSpawn")) { LoadSinglePlayer(); return true; }
    return false;
}

/* ---------------- LevelData caches ---------------- */
void LevelData_HumanCache::Init()
{
    for (int i = 0; i < MaxCount; i++) {
        GameObject *g = (GameObject *)Object::Instantiate(Prefab);
        if (!g) continue;
        g->SetActiveRecursively(false);
        g->tag = "cache_free";
        Cache.Add(g);
    }
}
GameObject *LevelData_HumanCache::Get()
{
    for (int i = 0; i < Cache.n; i++) {
        GameObject *g = Cache[i];
        if (str_eq(g->tag, "cache_free")) {
            g->SetActiveRecursively(true);
            g->transform->setPosition(Vector3(0, 0, 10000));
            g->tag = "cache_inuse";
            return g;
        }
    }
    plat_log("%d No enemies in cache!!!", EnemyType);
    return 0;
}
struct HideCo : Coroutine {
    GameObject *enemy;
    bool MoveNext()
    {
        CO_BEGIN
        enemy->SetActiveRecursively(false);
        CO_WAIT(0.01f);
        enemy->tag = "cache_free";
        CO_END
    }
};
bool LevelData_HumanCache::Return(GameObject *enemy)
{
    for (int i = 0; i < Cache.n; i++) if (Cache[i] == enemy) {
        HideCo *c = new HideCo; c->enemy = enemy;
        LevelData::GetInstance()->StartCoroutine(c);
        return true;
    }
    return false;
}
void LevelData_DeathBodyCache::Init()
{
    for (int i = 0; i < DeathHumasTypes.n; i++)
        for (int j = 0; j < DeathHumasTypes[i]->Bodies.n; j++) {
            LevelData_DeathBodyCache_DeathBodiesObjects *b = DeathHumasTypes[i]->Bodies[j];
            for (int k = 0; k < b->Count; k++) {
                GameObject *g = (GameObject *)Object::Instantiate(b->Prefab);
                if (!g) continue;
                g->SetActiveRecursively(false);
                b->Objects.Add(g);
            }
        }
}
GameObject *LevelData_DeathBodyCache::Get(int bodyType, int decapType, Transform *t)
{
    if (bodyType < 0 || bodyType >= DeathHumasTypes.n || decapType < 0 || decapType >= DeathHumasTypes[bodyType]->Bodies.n) return 0;
    LevelData_DeathBodyCache_DeathBodiesObjects *b = DeathHumasTypes[bodyType]->Bodies[decapType];
    for (int i = 0; i < b->Objects.n; i++) {
        GameObject *g = b->Objects[i];
        if (!g->active()) { g->SetActiveRecursively(true); g->SendMessage("ReSpawn", t); return g; }
    }
    plat_log("!!!! Not in cache : %d %d", bodyType, decapType);
    return 0;
}
bool LevelData_DeathBodyCache::Return(GameObject *body)
{
    for (int i = 0; i < DeathHumasTypes.n; i++)
        for (int j = 0; j < DeathHumasTypes[i]->Bodies.n; j++) {
            List<GameObject *> &l = DeathHumasTypes[i]->Bodies[j]->Objects;
            for (int k = 0; k < l.n; k++) if (l[k] == body) { body->SetActiveRecursively(false); return true; }
        }
    return false;
}

/* ---------------- LevelData ---------------- */
LevelData *LevelData::Instance;
#define MAX_MUSIC 0.6f
void LevelData::Awake() { Instance = this; }
void LevelData::OnDestroy() { if (Instance == this) Instance = 0; }
Vector3 LevelData::PlayerPosition() { return Player->TransformProperty()->position(); }
float LevelData::PlayerHealth() { return Player->HealthProperty()->Health(); }

struct LDFadeIn : Coroutine {
    LevelData *t; float speed, volume;
    bool MoveNext()
    {
        CO_BEGIN
        volume = 0;
        if (t->Music) t->Music->Play();
        while (!(volume >= MAX_MUSIC)) {
            volume += speed * Time::deltaTime * MAX_MUSIC;
            if (volume > MAX_MUSIC) volume = MAX_MUSIC;
            if (t->Music) t->Music->setVolume(volume);
            CO_FRAME();
        }
        CO_END
    }
};
struct LDFadeOut : Coroutine {
    LevelData *t; float speed, volume;
    bool MoveNext()
    {
        CO_BEGIN
        volume = MAX_MUSIC;
        while (!(volume <= 0)) {
            volume -= speed * Time::deltaTime * MAX_MUSIC;
            if (volume < 0) volume = 0;
            if (t->Music) t->Music->setVolume(volume);
            CO_FRAME();
        }
        if (t->Music) t->Music->Stop();
        CO_END
    }
};
Coroutine *LevelData::FadeInMusic(float speed) { LDFadeIn *c = new LDFadeIn; c->t = this; c->speed = speed; return c; }
Coroutine *LevelData::FadeOutMusic(float speed) { LDFadeOut *c = new LDFadeOut; c->t = this; c->speed = speed; return c; }

struct RespawnPlayerCo : Coroutine {
    LevelData *t;
    bool MoveNext()
    {
        CO_BEGIN
        t->Player->TransformProperty()->setPosition(Vector3(0, -1000, 0));
        CO_FRAME();
        {
            GameZone *z = t->CurrentGameZone();
            t->Player->gameObject->SendMessage("ReSpawn", z->PlayerSpawn ? z->PlayerSpawn->transform() : t->Player->transform());
            z->Restart();
            t->ReleaseBloodSprites();
            HudManager::GetInstance()->Reset();
            HudManager::GetInstance()->FadeIn();
            t->StartCoroutine(t->FadeInMusic(3));
        }
        CO_END
    }
};

void LevelData::Start()
{
    for (int i = 0; i < HumansCache.n; i++) HumansCache[i]->Init();
    if (DeathBodies) DeathBodies->Init();
    ActivateFirstGameZone();
    if (Music) Music->setVolume(0);
    StartCoroutine(FadeInMusic(0.1f));
    PersistentData::GetInstance()->GameState = E_GAME;
    PersistentData::GetInstance()->SetCurrentLevel(Application::loadedLevel);
}
void LevelData::FixedUpdate()
{
    if (RestartTimer > 0) {
        RestartTimer -= Time::fixedDeltaTime;
        if (RestartTimer <= 0) {
            RestartTimer = 0;
            PersistentData::GetInstance()->LoadSinglePlayer();
            RespawnPlayerCo *c = new RespawnPlayerCo; c->t = this; StartCoroutine(c);
        }
    }
    if (Sprites.n > 35) { BloodSplattersManager->RemoveSprite(Sprites[0]); Sprites.RemoveAt(0); }
}
void LevelData::RestartGame() { HudManager::GetInstance()->FadeOut(); StartCoroutine(FadeOutMusic(2)); RestartTimer = 1; }
void LevelData::EndOfLevel() { HudManager::GetInstance()->FadeOut(); StartCoroutine(FadeOutMusic(0.3f)); }
void LevelData::EndOfDojo() { PersistentData::GetInstance()->SaveDojo(); StartCoroutine(FadeOutMusic(5)); }
void LevelData::LoadMenu() { Application::LoadLevel(0); }

struct UpdateSplatter : Coroutine {
    LevelData *t; Sprite *s; float size, maxSize, speed, f;
    bool MoveNext()
    {
        CO_BEGIN
        f = size;
        while (!(f >= maxSize)) {
            f += speed * Time::deltaTime;
            if (f > maxSize) f = maxSize;
            s->SetSizeXZ(f, f);
            CO_FRAME();
        }
        t->Sprites.Add(s);
        CO_END
    }
};
static GameObject *splat_object(const char *name, Transform *t)
{
    GameObject *g = new GameObject(name);
    g->transform->setPosition(Vector3(t->position().x, 0.05f, t->position().z));
    g->transform->setEulerAngles(Vector3(0, (float)RandomRange(0, 360), 0));
    return g;
}
void LevelData::CreateBloodSlatter(Transform *t, float minLen, float maxLen)
{
    if (!BloodSplattersManager) return;
    float maxSize = RandomRange(minLen, maxLen);
    GameObject *g = splat_object("splatter", t);
    Sprite *s = BloodSplattersManager->AddSprite(g, 0.2f, 0.2f, 128, 128, 128, 128, false);
    UpdateSplatter *c = new UpdateSplatter; c->t = this; c->s = s; c->size = 0.5f; c->maxSize = maxSize; c->speed = 0.8f;
    StartCoroutine(c);
}
void LevelData::CreateBlood(Transform *t)
{
    if (!BloodSplattersManager) return;
    float n = RandomRange(1.0f, 1.5f);
    GameObject *g = splat_object("splash", t);
    if (RandomRange(0, 10) % 2 == 0) Sprites.Add(BloodSplattersManager->AddSprite(g, n, n, 128, 128, 128, 128, false));
    else Sprites.Add(BloodSplattersManager->AddSprite(g, n * 0.8f, n * 0.8f, 128, 256, 128, 128, false));
}
void LevelData::CreateSwordBlood(GameObject *parent)
{
    if (BloodSplattersManager) Sprites.Add(BloodSplattersManager->AddSprite(parent, 1.2f, 1, 36, 128, 92, 128, false));
}
void LevelData::ReleaseBloodSprites()
{
    while (Sprites.n > 0) { BloodSplattersManager->RemoveSprite(Sprites[0]); Sprites.RemoveAt(0); }
}
GameObject *LevelData::GetHuman(int type, Transform *t)
{
    for (int i = 0; i < HumansCache.n; i++) if (HumansCache[i]->EnemyType == type) {
        GameObject *g = HumansCache[i]->Get();
        if (!g) return 0;
        ControllersManager *cm = (ControllersManager *)g->GetComponent("ControllersManager");
        if (cm) cm->Reset();
        g->SendMessage("ReSpawn", t);
        return g;
    }
    plat_log("%d No enemies in cache!!!", type);
    return 0;
}
void LevelData::ReturnHuman(GameObject *enemy)
{
    for (int i = 0; i < HumansCache.n; i++) if (HumansCache[i]->Return(enemy)) return;
    plat_log("%s Unable return enemie in cache!!!", enemy->name);
}
void LevelData::GameZoneSPDone(bool showMessage)
{
    Player->PlayerProperty()->HideWeapon(3.5f);
    if (CurrentZoneIndex > 0) GameZones[CurrentZoneIndex - 1]->gameObject->SetActiveRecursively(false);
    if (CurrentZoneIndex < GameZones.n - 1) { CurrentZoneIndex++; GameZones[CurrentZoneIndex]->gameObject->SetActiveRecursively(true); }
    PersistentData::GetInstance()->SetCurrentZone(CurrentZoneIndex);
    PersistentData::GetInstance()->SaveSingleplayer();
    Player->HealthProperty()->HealToFullHealth();
    if (showMessage) HudManager::GetInstance()->StartCoroutine(HudManager::GetInstance()->ShowGoMessage());
}
void LevelData::DisablePreviousZones()
{
    for (int i = 0; i < CurrentZoneIndex; i++) GameZones[i]->gameObject->SetActiveRecursively(false);
    if (CurrentZoneIndex > 0) {
        GameZones[CurrentZoneIndex]->Reset();
        GameZoneSP *prev = (GameZoneSP *)GameZones[CurrentZoneIndex - 1];
        if (script_is(prev->script, "GameZoneSP") && prev->BlockToLeave) prev->BlockToLeave->SetActiveRecursively(true);
    }
}
void LevelData::ActivateFirstGameZone()
{
    for (int i = 0; i < GameZones.n; i++) GameZones[i]->gameObject->SetActiveRecursively(false);
    CurrentZoneIndex = PersistentData::GetInstance()->CurrentZone();
    if (CurrentZoneIndex < 0 || CurrentZoneIndex >= GameZones.n) CurrentZoneIndex = 0;
    GameZones[CurrentZoneIndex]->gameObject->SetActiveRecursively(true);
    RespawnPlayerCo *c = new RespawnPlayerCo; c->t = this; StartCoroutine(c);
}

/* ---------------- GameZone ---------------- */
void GameZone::SpawnDeathBody(ControllersManager *alive_, int bodyType, int decap, bool bounce)
{
    GameObject *g = LevelData::GetInstance()->DeathBodies->Get(bodyType, decap, alive_->TransformProperty());
    if (!g) return;
    Renderer *r = (Renderer *)g->GetComponentInChildren("Renderer");
    Material *src = alive_->RendererProperty() ? alive_->RendererProperty()->material() : 0;
    if (r && src && r->materials.n) { r->materials[0] = new Material(*src); r->ownMaterial = true; }
    g->SendMessage("Bounce", &bounce);
    DeadBodies.Add(g);
    LevelData::GetInstance()->ReturnHuman(alive_->GameObjectProperty());
}
void GameZone::Reset()
{
    EnemiesAlive.Clear();
    for (int i = Enemies.n - 1; i >= 0; i--) LevelData::GetInstance()->ReturnHuman(Enemies[i]);
    Enemies.Clear();
    for (int i = DeadBodies.n - 1; i >= 0; i--) LevelData::GetInstance()->DeathBodies->Return(DeadBodies[i]);
    DeadBodies.Clear();
    LevelData::GetInstance()->ReleaseBloodSprites();
}
ControllersManager *GameZone::GetNearestPreparingEnemy(const Vector3 &c, float maxLen)
{
    float best = maxLen * maxLen; ControllersManager *r = 0;
    for (int i = EnemiesAlive.n - 1; i >= 0; i--) {
        ControllersManager *e = EnemiesAlive[i];
        if (e->HealthProperty()->IsAlive() && e->RendererProperty()->isVisible && e->PreparingForAttack) {
            float d = (e->TransformProperty()->position() - c).sqrMagnitude();
            if (d < best) { best = d; r = e; }
        }
    }
    return r;
}
ControllersManager *GameZone::GetNearestEnemy(const Vector3 &c, float maxLen, bool testVisible)
{
    float best = maxLen * maxLen; ControllersManager *r = 0;
    for (int i = EnemiesAlive.n - 1; i >= 0; i--) {
        ControllersManager *e = EnemiesAlive[i];
        if (e->HealthProperty()->IsAlive() && (!testVisible || e->RendererProperty()->isVisible) && !e->MoveProperty()->IsAttacking()) {
            float d = (e->TransformProperty()->position() - c).sqrMagnitude();
            if (d < best) { best = d; r = e; }
        }
    }
    return r;
}
ControllersManager *GameZone::GetNearestAttackingEnemy(const Vector3 &c, float maxLen)
{
    float best = maxLen * maxLen; ControllersManager *r = 0;
    for (int i = EnemiesAlive.n - 1; i >= 0; i--) {
        ControllersManager *e = EnemiesAlive[i];
        if (e->HealthProperty()->IsAlive() && e->RendererProperty()->isVisible && e->MoveProperty()->IsAttacking()) {
            float d = (e->TransformProperty()->position() - c).sqrMagnitude();
            if (d < best) { best = d; r = e; }
        }
    }
    return r;
}
ControllersManager *GameZone::GetNearestEnemyToPlayer(float maxLen)
{
    float best = 1000; ControllersManager *r = 0;
    ControllersManager *pl = LevelData::GetInstance()->Player;
    Vector3 pp = pl->TransformProperty()->position();
    for (int i = EnemiesAlive.n - 1; i >= 0; i--) {
        ControllersManager *e = EnemiesAlive[i];
        if (!e->HealthProperty()->IsAlive() || !e->RendererProperty()->isVisible) continue;
        Vector3 rhs = e->TransformProperty()->position() - pp;
        float sq = rhs.sqrMagnitude();
        if (sq > maxLen * maxLen) continue;
        rhs = rhs.normalized();
        float score = sq + 1 - Vector3::Dot(pl->TransformProperty()->forward(), rhs);
        if (!(score > best)) { best = score; r = e; }
    }
    return r;
}
/* the blow lands: the main target, then (for the player) everybody else in reach, 0.07 s apart */
struct EnemiesRecvDamageCo : Coroutine {
    GameZone *t; ControllersManager *attacker, *mainTarget; float damage, distance, maxAngle; int decap; bool moveBack, bighit, playSound;
    Vector3 center, attackerDir; int i;
    bool MoveNext()
    {
        CO_BEGIN
        playSound = true;
        if (mainTarget && mainTarget->MoveProperty()->MoveType != E_MT_DODGE && mainTarget->MoveProperty()->MoveType != E_MT_COUNTER_ATTACK) {
            mainTarget->RecvDamage(attacker, damage, decap, moveBack, bighit);
            attacker->AudioProperty()->PlayOneShot(attacker->EnemyProperty() ? LevelData::GetInstance()->HitPlayerSound() : LevelData::GetInstance()->HitNPCSound(), 0.7f);
            playSound = false;
            CO_WAIT(0.07f);
        }
        if (attacker->PlayerProperty()) {
            center = attacker->TransformProperty()->position();
            attackerDir = attacker->TransformProperty()->forward();
            for (i = t->EnemiesAlive.n - 1; i >= 0; i--) {
                if (i >= t->EnemiesAlive.n) continue;
                {
                    ControllersManager *e = t->EnemiesAlive[i];
                    if (e == mainTarget || e->MoveProperty()->MoveType == E_MT_DODGE || e->MoveProperty()->MoveType == E_MT_COUNTER_ATTACK || !e->HealthProperty()->IsAlive() || !e->RendererProperty()->isVisible) continue;
                    Vector3 d = e->TransformProperty()->position() - center;
                    if (d.sqrMagnitude() > distance * distance) continue;
                    d = d.normalized();
                    if (maxAngle != -1 && Vector3::Angle(attackerDir, d) > maxAngle) continue;
                    e->RecvDamage(attacker, damage, E_NONE, moveBack, bighit);
                    if (playSound) { attacker->AudioProperty()->PlayOneShot(LevelData::GetInstance()->HitNPCSound(), 0.7f); playSound = false; }
                }
                CO_WAIT(0.07f);
            }
        }
        if (playSound) attacker->AudioProperty()->PlayOneShot(LevelData::GetInstance()->MissSound());
        CO_END
    }
};
Coroutine *GameZone::EnemiesRecvDamage(ControllersManager *attacker, ControllersManager *mainTarget, float damage, float distance, float maxAngle, int decap, bool moveBack, bool bighit)
{
    EnemiesRecvDamageCo *c = new EnemiesRecvDamageCo;
    c->t = this; c->attacker = attacker; c->mainTarget = mainTarget; c->damage = damage; c->distance = distance; c->maxAngle = maxAngle;
    c->decap = decap; c->moveBack = moveBack; c->bighit = bighit;
    return c;
}
/* the camera rises as enemies come near (shared by GameZoneSP and GameZoneDojo) */
void GameZone::UpdateCameraHeight(CameraTargetAttributes *ca, bool removeDead)
{
    int h = E_CALM_H;
    Vector3 pp = LevelData::GetInstance()->PlayerPosition();
    for (int i = EnemiesAlive.n - 1; i >= 0; i--) {
        ControllersManager *e = EnemiesAlive[i];
        if ((!removeDead || e->GameObjectProperty()->active()) && e->HealthProperty()->IsAlive()) {
            if (e->RendererProperty()->isVisible) {
                float sq = (e->TransformProperty()->position() - pp).sqrMagnitude();
                if (h != E_ENEMIES_ARE_FAR && sq >= 12.25f && sq < 49) h = E_ENEMIES_ARE_FAR;
                else if (h != E_ENEMIES_ARE_NEAR && sq < 12.25f) h = E_ENEMIES_ARE_NEAR;
            }
        } else EnemiesAlive.RemoveAt(i);
    }
    if (ca) ca->HeightType = h;
}

/* ---------------- GameZoneSP ---------------- */
void GameZoneSP::Start() { CameraAtributes = (CameraTargetAttributes *)LevelData::GetInstance()->Player->GetComponent("CameraTargetAttributes"); }
void GameZoneSP::FixedUpdate()
{
    if (EnemiesAlive.n == 0) return;
    UpdateCameraHeight(CameraAtributes, true);
    if (EnemiesAlive.n == 0) {
        Finished = true;
        if (BlockToLeave) BlockToLeave->SetActiveRecursively(false);
        if (TriggerToNextLevel) TriggerToNextLevel->SetActiveRecursively(true);
        LevelData::GetInstance()->GameZoneSPDone(BlockToLeave != 0);
    }
}
void GameZoneSP::OnTriggerEnter(Collider *other)
{
    if (PlayerInside || other->gameObject->layer != 22) return;
    PlayerInside = true;
    LevelData *ld = LevelData::GetInstance();
    if (!Finished) ld->Player->PlayerProperty()->ShowWeapon();
    if (!Finished && EnemiesAlive.n <= 0) {
        PersistentData::GetInstance()->SaveSingleplayer();
        ld->DisablePreviousZones();
        if (BlockToLeave) BlockToLeave->SetActiveRecursively(true);
        if (TriggerToNextLevel) TriggerToNextLevel->SetActiveRecursively(false);
        struct SpawnEnemies : Coroutine {
            GameZoneSP *t; int i;
            bool MoveNext()
            {
                CO_BEGIN
                CO_FRAME();
                for (i = 0; i < t->SpawnPoints.n; i++) {
                    {
                        SpawnPointEnemy *sp = t->SpawnPoints[i];
                        GameObject *e = LevelData::GetInstance()->GetHuman(sp->EnemyType, sp->transform());
                        if (e) {
                            t->Enemies.Add(e);
                            ControllersManager *cm = (ControllersManager *)e->GetComponent("ControllersManager");
                            cm->m_GameZone = t;
                            t->EnemiesAlive.Add(cm);
                        }
                    }
                    CO_WAIT(0.2f);
                }
                CO_END
            }
        };
        SpawnEnemies *c = new SpawnEnemies; c->t = this; StartCoroutine(c);
    }
}
void GameZoneSP::OnTriggerExit(Collider *other)
{
    if (!PlayerInside || other->gameObject->layer != 22) return;
    PlayerInside = false;
    if (!Finished) LevelData::GetInstance()->Player->PlayerProperty()->HideWeapon(0);
    else Reset();
}
void GameZoneSP::Restart()
{
    GameZone::Restart();
    Reset();
    PlayerInside = false;
    if (BlockToLeave) BlockToLeave->SetActiveRecursively(true);
    if (TriggerToNextLevel) TriggerToNextLevel->SetActiveRecursively(false);
}

/* ---------------- GameZoneDojo ---------------- */
void GameZoneDojo::Awake() { Audio = audio(); }
void GameZoneDojo::Start()
{
    PlayerController *pc = LevelData::GetInstance()->Player->PlayerProperty();
    CameraAtributes = (CameraTargetAttributes *)LevelData::GetInstance()->Player->GetComponent("CameraTargetAttributes");
    DojoPhase = E_WAITING_FOR_START;
    pc->SetDojo(this);
    pc->StopMove(true);
}
void GameZoneDojo::FixedUpdate()
{
    if (DojoPhase == E_DOJO_FAILED || DojoPhase == E_ROUND_FINISHED) return;
    LevelData *ld = LevelData::GetInstance();
    if (!ld->Player->HealthProperty()->IsAlive()) { DojoPhase = E_DOJO_FAILED; Invoke("RoundEnd", 4); return; }
    if (EnemiesAlive.n == 0) {
        if (DojoPhase == E_ROUND_SPAWNS_DONE) {
            struct RoundEndFx : Coroutine {
                GameZoneDojo *t;
                bool MoveNext()
                {
                    CO_BEGIN
                    if (t->Rounds[t->RoundNumber]->HealPlayer) LevelData::GetInstance()->Player->HealthProperty()->HealToFullHealth();
                    CO_WAIT(0.7f);
                    if (t->Audio) t->Audio->PlayOneShot(t->SoundEndRound);
                    HudManager::GetInstance()->ShowMessage(E_MSG_AREA_CLEAR);
                    LevelData::GetInstance()->Player->PlayerProperty()->HideWeapon(1);
                    LevelData::GetInstance()->Player->PlayerProperty()->StopMove(true);
                    CO_WAIT(1.5f);
                    HudManager::GetInstance()->ShowMessage(E_MSG_NONE);
                    CO_END
                }
            };
            RoundEndFx *c = new RoundEndFx; c->t = this; StartCoroutine(c);
            DojoPhase = E_ROUND_FINISHED;
            Invoke("RoundEnd", 4);
        }
        return;
    }
    UpdateCameraHeight(CameraAtributes, false);
}
void GameZoneDojo::EndOfDojo() { ScoreTable::GetInstance()->SetOn(); }
struct DojoCleanUp : Coroutine {
    GameZoneDojo *t;
    bool MoveNext()
    {
        CO_BEGIN
        HudManager::GetInstance()->FadeOut();
        CO_WAIT(1);
        {
            t->Reset();
            HudManager::GetInstance()->Reset();
            for (int i = t->Enemies.n - 1; i >= 0; i--) { LevelData::GetInstance()->ReturnHuman(t->Enemies[i]); t->Enemies.RemoveAt(i); }
            t->EnemiesAlive.Clear();
            LevelData::GetInstance()->ReleaseBloodSprites();
            if (t->RoundNumber == t->Rounds.n - 1 || t->DojoPhase == E_DOJO_FAILED) {
                t->DojoPhase = E_DOJO_FINISHED;
                t->EndOfDojo();
                pc = -1; return false;
            }
            Transform *pt = LevelData::GetInstance()->Player->TransformProperty();
            pt->setPosition(t->PlayerSpawn->transform()->position());
            pt->setRotation(t->PlayerSpawn->transform()->rotation());
            HudManager::GetInstance()->FadeIn();
        }
        CO_WAIT(1);
        if (t->DojoPhase == E_WAITING_FOR_START) t->StartFirstRound(); else t->StartNextRound();
        CO_END
    }
};
void GameZoneDojo::RoundEnd() { DojoCleanUp *c = new DojoCleanUp; c->t = this; StartCoroutine(c); }

struct DojoSpawn : Coroutine {
    GameZoneDojo *t; GameZoneDojo_RoundInfo *round; GameZoneDojo_EnemyInfo *info; int ii, iii;
    bool MoveNext()
    {
        CO_BEGIN
        t->DojoPhase = E_ROUND_IN_PROGRESS;
        plat_log("dojo round %d: %d groups", t->RoundNumber, round->Enemies.n);
        {
            struct StartFx : Coroutine {
                GameZoneDojo *t;
                bool MoveNext()
                {
                    CO_BEGIN
                    if (t->Audio) t->Audio->PlayOneShot(t->SoundStartRound);
                    HudManager::GetInstance()->ShowMessage(E_MSG_DOJO_START);
                    CO_WAIT(1.5f);
                    HudManager::GetInstance()->ShowMessage(E_MSG_NONE);
                    CO_END
                }
            };
            StartFx *c = new StartFx; c->t = t; t->StartCoroutine(c);
        }
        CO_WAIT(1);
        LevelData::GetInstance()->Player->PlayerProperty()->ShowWeapon();
        LevelData::GetInstance()->Player->PlayerProperty()->StopMove(false);
        for (ii = 0; ii < round->Enemies.n; ii++) {
            info = round->Enemies[ii];
            plat_log("dojo group %d: type %d count %d delay %.2f", ii, info->EnemyType, info->EnemiesCount, info->SpawnDelay);
            for (iii = 0; iii < info->EnemiesCount; iii++) {
                {
                    GameObject *e = LevelData::GetInstance()->GetHuman(info->EnemyType, t->GetFreeSpawnPoint()->transform());
                    if (e) {
                        t->Enemies.Add(e);
                        ControllersManager *cm = (ControllersManager *)e->GetComponent("ControllersManager");
                        cm->m_GameZone = t;
                        t->EnemiesAlive.Add(cm);
                    }
                }
                CO_FRAME();
            }
            if (info->SpawnDelay > 0) { CO_WAIT(info->SpawnDelay); continue; }
            /* no delay: wait until this group is dead */
            while (t->EnemiesAlive.n > 0) CO_WAIT(0.2f);
            CO_WAIT(0.2f);
        }
        CO_WAIT(1.1f);
        plat_log("dojo spawns done");
        t->DojoPhase = E_ROUND_SPAWNS_DONE;
        CO_END
    }
};
void GameZoneDojo::StartNextRound()
{
    RoundNumber++;
    PersistentData::GetInstance()->SetCurrentRound(RoundNumber + 1);
    DojoPhase = E_WAITING_FOR_START;
    DojoSpawn *c = new DojoSpawn; c->t = this; c->round = Rounds[RoundNumber]; StartCoroutine(c);
}
void GameZoneDojo::StartFirstRound()
{
    RoundNumber = 0;
    PlayerController *pc = LevelData::GetInstance()->Player->PlayerProperty();
    pc->SetDojo(this);
    pc->StopMove(true);
    DojoSpawn *c = new DojoSpawn; c->t = this; c->round = Rounds[RoundNumber]; StartCoroutine(c);
}
SpawnPoint *GameZoneDojo::GetFreeSpawnPoint()
{
    /* nearest to the player first (insertion sort, as Array.Sort with the distance comparer) */
    Vector3 pp = LevelData::GetInstance()->PlayerPosition();
    for (int i = 1; i < SpawnPoints.n; i++) {
        SpawnPoint *s = SpawnPoints[i]; float d = (s->transform()->position() - pp).sqrMagnitude(); int k = i - 1;
        while (k >= 0 && (SpawnPoints[k]->transform()->position() - pp).sqrMagnitude() > d) { SpawnPoints[k + 1] = SpawnPoints[k]; k--; }
        SpawnPoints[k + 1] = s;
    }
    for (int i = SpawnPoints.n - 1; i > 0; i--) if (!GetNearestEnemy(SpawnPoints[i]->transform()->position(), 1.5f, false)) return SpawnPoints[i];
    return SpawnPoints[RandomRange(0, SpawnPoints.n)];
}
void GameZoneDojo::Restart()
{
    GameZone::Restart();
    Reset();
    RoundNumber = -1;
    DojoCleanUp *c = new DojoCleanUp; c->t = this; StartCoroutine(c);
}
bool GameZoneDojo::Message(const char *name, void *)
{
    if (str_eq(name, "RoundEnd")) { RoundEnd(); return true; }
    return false;
}

/* ---------------- triggers and props ---------------- */
void LoadNextLevel::OnTriggerEnter(Collider *)
{
    if (!IsTrigger) return;
    LevelData::GetInstance()->Player->PlayerProperty()->StopMove(true);
    struct Load : Coroutine {
        LoadNextLevel *t;
        bool MoveNext()
        {
            CO_BEGIN
            CO_WAIT(t->Delay);
            LevelData::GetInstance()->EndOfLevel();
            CO_WAIT(1);
            PersistentData::GetInstance()->LoadLevel(t->NextLevel, 0);
            CO_END
        }
    };
    Load *c = new Load; c->t = this; StartCoroutine(c);
}
void Teleport::OnTriggerEnter(Collider *)
{
    struct TeleportPlayer : Coroutine {
        Teleport *t;
        bool MoveNext()
        {
            CO_BEGIN
            LevelData::GetInstance()->Player->PlayerProperty()->StopMove(true);
            CO_WAIT(t->Delay);
            HudManager::GetInstance()->FadeOut(0.3f);
            CO_WAIT(0.4f);
            {
                Transform *d = t->Destination->transform, *pt = LevelData::GetInstance()->Player->TransformProperty();
                pt->setPosition(d->position()); pt->setRotation(d->rotation());
                Camera *cam = Camera::main();
                if (cam) cam->transform()->setPosition(d->position() - d->forward() * 3 + Vector3(0, 10, 0));
                HudManager::GetInstance()->FadeIn(0.3f);
                LevelData::GetInstance()->Player->PlayerProperty()->StopMove(false);
                t->enabled = false;
            }
            CO_END
        }
    };
    TeleportPlayer *c = new TeleportPlayer; c->t = this; StartCoroutine(c);
}
void RotateObject::Awake() { MyTransform = transform(); Mesh_ = renderer(); }
void RotateObject::Update()
{
    if (!Mesh_ || Mesh_->isVisible) MyTransform->Rotate(RotationSpeedX * Time::deltaTime, RotationSpeedY * Time::deltaTime, RotationSpeedZ * Time::deltaTime);
}
