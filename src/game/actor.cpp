/* Actions, animation set-up, AnimController and its states, ControllersManager, HealthController. */
#include "game.h"

/* ---------------- actions ---------------- */
static List<HumanAction *> g_actions;
HumanAction::HumanAction(int k) : kind(k), Status(AS_ACTIVE), refs(0) { g_actions.Add(this); }
void actions_sweep(void)
{
    int k = 0;
    for (int i = 0; i < g_actions.n; i++) {
        HumanAction *a = g_actions[i];
        if (a->refs <= 0) delete a; else g_actions[k++] = a;
    }
    g_actions.n = k;
}

AnimationState *anim_state(Animation *a, const char *name)
{
    AnimationState *s = a ? a->state(name) : 0;
    if (s) return s;
    static AnimationState dummy; static bool told;
    if (!told) { told = true; plat_log("no animation state %s", name); }
    memset(&dummy, 0, sizeof dummy);
    dummy.name = name;
    return &dummy;
}

/* ---------------- SetupAnims ---------------- */
SetupAnims::~SetupAnims() { for (int i = 0; i < owned.n; i++) delete owned[i]; }
AttackPhase *SetupAnims::Phase(const char *anim, float damage, float hitTime, float attackEnd, float zanshinEnd, int decap, bool through, float angle, bool big, int minExp)
{
    AttackPhase *p = new AttackPhase;
    p->Anim = anim; p->NextAttacks[0] = p->NextAttacks[1] = p->NextAttacks[2] = 0;
    p->Damage = damage; p->HitTime = hitTime; p->AttackEndTime = attackEnd; p->ZanshinEndTime = zanshinEnd;
    p->DecapType = decap; p->MoveThroughWhileDecap = through; p->HitAngle = angle; p->BigHit = big; p->MinExperience = minExp;
    owned.Add(p);
    return p;
}
const char *SetupAnims::CounterAttackLeftAnim() { return _CounterAttackLeftAnims[RandomRange(0, _CounterAttackLeftAnims.n)]; }
const char *SetupAnims::CounterAttackRightAnim() { return _CounterAttackRightAnims[RandomRange(0, _CounterAttackRightAnims.n)]; }
const char *SetupAnims::CounterAttackBackAnim() { return _CounterAttackBackAnims[RandomRange(0, _CounterAttackBackAnims.n)]; }

static void layer(Animation *a, const char *n, int l) { anim_state(a, n)->layer = l; }
static void wrap(Animation *a, const char *n, int w) { anim_state(a, n)->wrapMode = w; }

/* the set-up shared by all enemies and bosses (SetupAnimsEnemy.Respawn and its copies) */
void SetupAnims::SetupEnemyAnims(const char **attacks, int nattacks, bool counters, int swordLayer, int deathWrap)
{
    Animation *a = animation();
    a->wrapMode = WrapMode_Loop;
    const char *l1[] = { "idle", "walk", "run", "runSword", "idleSword", "walkSword", "walkBackSword" };
    for (int i = 0; i < 7; i++) layer(a, l1[i], 1);
    const char *ev[] = { "evadeBack", "evadeRight", "evadeLeft" };
    for (int i = 0; i < 3; i++) { layer(a, ev[i], 3); wrap(a, ev[i], WrapMode_Once); }
    if (counters) {
        const char *co[] = { "counterBack", "counterRight", "counterLeft" };
        for (int i = 0; i < 3; i++) { layer(a, co[i], 3); wrap(a, co[i], WrapMode_Once); }
    }
    for (int i = 0; i < nattacks; i++) { layer(a, attacks[i], 5); wrap(a, attacks[i], WrapMode_Once); }
    layer(a, "drawSword", swordLayer); layer(a, "hideSword", swordLayer);
    Transform *pater = transform()->Find("root/pater");
    if (pater) { anim_state(a, "drawSword")->AddMixingTransform(pater); anim_state(a, "hideSword")->AddMixingTransform(pater); }
    wrap(a, "drawSword", WrapMode_Once); wrap(a, "hideSword", WrapMode_Once);
    const char *inj[] = { "injury", "injuryFront1", "injuryBack1", "death", "injuryBigFront", "injuryBigBack" };
    for (int i = 0; i < 6; i++) { layer(a, inj[i], 6); wrap(a, inj[i], WrapMode_Once); }
    wrap(a, "death", deathWrap);
    a->Stop();
}

void SetupAnimsPlayer::Awake()
{
    Animation *a = animation();
    a->wrapMode = WrapMode_Loop;
    const char *l1[] = { "idle", "idleSword", "walk", "walkSword", "run", "runSword" };
    for (int i = 0; i < 6; i++) layer(a, l1[i], 1);
    anim_state(a, "idleSword")->speed = 0.1f;
    const char *ev[] = { "evadeBack", "evadeRight", "evadeLeft" };
    for (int i = 0; i < 3; i++) { layer(a, ev[i], 2); wrap(a, ev[i], WrapMode_Once); }
    const char *co[] = { "counterRight", "counterLeft", "counterBack" };
    for (int i = 0; i < 3; i++) { wrap(a, co[i], WrapMode_Once); layer(a, co[i], 5); }
    layer(a, "drawSword", 2); layer(a, "hideSword", 2);
    wrap(a, "drawSword", WrapMode_Once); wrap(a, "hideSword", WrapMode_Once);
    Transform *pater = transform()->Find("root/pater");
    if (pater) { anim_state(a, "drawSword")->AddMixingTransform(pater); anim_state(a, "hideSword")->AddMixingTransform(pater); }
    const char *inj[] = { "injury", "injuryFront1", "injuryBack1", "death", "injuryBigFront", "injuryBigBack" };
    for (int i = 0; i < 6; i++) { layer(a, inj[i], 6); wrap(a, inj[i], WrapMode_Once); }
    const char *at[] = { "attackA1", "attackA3", "attackB2", "attackB3", "attackC3", "attackD3", "attackE1", "attackE2", "attackE3", "attackF1", "attackF2", "attackF3" };
    for (int i = 0; i < 12; i++) { wrap(a, at[i], WrapMode_Once); layer(a, at[i], 5); }
    a->Stop();
}
void SetupAnimsPlayer::Start()
{
    InitAttacks[0] = Phase("attackE1", 15, 0.3f, 0.4f, 0.87f, E_HALFBODY, false, 90, false, 0);
    InitAttacks[1] = Phase("attackF1", 15, 0.3f, 0.4f, 0.87f, E_HALFBODY_2, false, 90, false, 0);
    InitAttacks[2] = Phase("attackA1", 20, 0.3f, 0.5f, 0.87f, E_SLICE, false, 45, false, 0);
    InitAttacks[0]->NextAttacks[1] = Phase("attackE2", 20, 0.3f, 0.5f, 0.87f, E_BEHEADED, false, 180, true, 0);
    InitAttacks[1]->NextAttacks[0] = Phase("attackF2", 20, 0.3f, 0.5f, 0.087f, E_HALFBODY, false, 90, false, 0);
    InitAttacks[2]->NextAttacks[1] = Phase("attackB2", 20, 0.3f, 0.5f, 0.87f, E_BEHEADED, false, 120, false, 0);
    InitAttacks[0]->NextAttacks[1]->NextAttacks[0] = Phase("attackE3", 60, 0.6f, 0.8f, 0.93f, E_HALFBODY_2, false, 90, false, 1000);
    InitAttacks[1]->NextAttacks[0]->NextAttacks[2] = Phase("attackC3", 70, 0.6f, 0.8f, 0.93f, E_BEHEADED, false, 90, true, 4000);
    InitAttacks[1]->NextAttacks[0]->NextAttacks[1] = Phase("attackD3", 65, 0.6f, 0.8f, 0.93f, E_HALFBODY, false, 180, false, 2250);
    InitAttacks[1]->NextAttacks[0]->NextAttacks[2] = Phase("attackF3", 75, 0.6f, 0.8f, 0.93f, E_SLICE, false, 120, false, 6000);   /* replaces C3, as in the original */
    InitAttacks[2]->NextAttacks[1]->NextAttacks[0] = Phase("attackB3", 45, 0.6f, 0.8f, 0.93f, E_HALFBODY_2, false, 120, true, 300);
    InitAttacks[2]->NextAttacks[1]->NextAttacks[1] = Phase("attackA3", 95, 0.6f, 0.8f, 0.93f, E_SLICE, false, 180, true, 8500);
}

void SetupAnimsEnemy::Awake() { const char *at[] = { "attack1" }; SetupEnemyAnims(at, 1, false, 2, WrapMode_Once); }
void SetupAnimsEnemy::Start() { InitAttacks[0] = Phase("attack1", 10, 0.2f, 0.38f, 0.58f, E_NONE, false, 0.7f); }
void SetupAnimsEnemy2_01::Awake() { const char *at[] = { "attackE1", "attackF1" }; SetupEnemyAnims(at, 2, false, 0, WrapMode_Once); }
void SetupAnimsEnemy2_01::Start()
{
    InitAttacks[0] = Phase("attackE1", 20, 0.2f, 0.38f, 0.58f, E_NONE, false, 0.7f);
    InitAttacks[1] = Phase("attackF1", 20, 0.2f, 0.38f, 0.58f, E_NONE, false, 0.7f);
}
void SetupAnimsEnemy3_01::Awake() { const char *at[] = { "attackE1", "attackC3", "attackF1" }; SetupEnemyAnims(at, 3, true, 2, WrapMode_Once); }
void SetupAnimsEnemy3_01::Start()
{
    InitAttacks[2] = Phase("attackE1", 10, 0.3f, 0.4f, 0.58f, E_NONE, false, 45);
    InitAttacks[1] = Phase("attackF1", 15, 0.3f, 0.4f, 0.58f, E_NONE, false, 180, false);
    InitAttacks[0] = Phase("attackC3", 20, 0.3f, 0.4f, 0.58f, E_NONE, false, 90, true);
}
void SetupAnimsBoss01::Awake() { const char *at[] = { "attackE1", "attackF3", "attackE2" }; SetupEnemyAnims(at, 3, true, 0, WrapMode_ClampForever); }
void SetupAnimsBoss01::Start()
{
    InitAttacks[2] = Phase("attackE1", 10, 0.2f, 0.38f, 0.58f, E_NONE, false, 45);
    InitAttacks[1] = Phase("attackE2", 15, 0.2f, 0.38f, 0.78f, E_NONE, false, 90, true);
    InitAttacks[0] = Phase("attackF3", 20, 0.6f, 0.8f, 0.93f, E_NONE, false, 45, true);
}
void SetupAnimsBoss02::Awake() { const char *at[] = { "attackE1", "attackF3", "attackF1" }; SetupEnemyAnims(at, 3, true, 0, WrapMode_ClampForever); }
void SetupAnimsBoss02::Start()
{
    InitAttacks[2] = Phase("attackE1", 10, 0.2f, 0.38f, 0.58f, E_NONE, false, 45);
    InitAttacks[1] = Phase("attackF1", 10, 0.2f, 0.38f, 0.78f, E_NONE, false, 45, true);
    InitAttacks[0] = Phase("attackF3", 20, 0.6f, 0.8f, 0.93f, E_NONE, false, 45, true);
}
void SetupAnimsBoss03::Awake() { const char *at[] = { "attackE3", "attackF3", "attackC3" }; SetupEnemyAnims(at, 3, true, 0, WrapMode_ClampForever); }
void SetupAnimsBoss03::Start()
{
    InitAttacks[2] = Phase("attackE3", 20, 0.6f, 0.8f, 0.93f, E_NONE, false, 45, true);
    InitAttacks[1] = Phase("attackF3", 20, 0.6f, 0.8f, 0.93f, E_NONE, false, 45, true);
    InitAttacks[0] = Phase("attackC3", 25, 0.6f, 0.8f, 0.93f, E_NONE, false, 45, true);
}

/* ---------------- AnimState ---------------- */
AnimState::AnimState(AnimController *c) : Controller(c), Finished(false), OwnerTransform(c->transform()) {}
bool AnimState::Move(const Vector3 &dir, float distance)
{
    Vector3 v = OwnerTransform->position() + dir * distance;
    v.y = 5;
    if (!Physics::Raycast(v, Vector3(0, -1, 0), 6)) return false;
    v.y = 0;
    OwnerTransform->setPosition(v);
    return true;
}
bool AnimState::MoveTo(Vector3 p)
{
    p.y = 5;
    if (!Physics::Raycast(p, Vector3(0, -1, 0), 6)) return false;
    p.y = 0;
    OwnerTransform->setPosition(p);
    return true;
}
bool AnimState::IsGroundThere(const Vector3 &pos)
{
    Vector3 o = pos; o.y = 0.5f;
    return Physics::Raycast(o, Vector3(0, -1, 0), 1);
}
#define AC GetAnimController()
#define MD (*GetAnimController()->MovementData)
#define ANIMS GetAnimController()->GetAnimations()

struct AnimStateIdle : AnimState {
    Ref<HumanAction> Action; ControllersManager *CM;
    AnimStateIdle(AnimController *c) : AnimState(c) { CM = (ControllersManager *)c->GetComponent("ControllersManager"); }
    int Kind() const { return ST_IDLE; }
    void Release() { SetFinished(true); }
    void OnActivate() { SetFinished(false); MD.MoveType = E_MT_STAND; PlayIdleAnim(); }
    void OnDeactivate() { if (Action) Action->SetSuccess(); Action = 0; }
    void NewAction(HumanAction *a)
    {
        if (is(a, AK_STAND)) {
            if (Action) Action->SetSuccess();
            Action = a;
            if (!IsFinished()) PlayIdleAnim();
        } else if (is(a, AK_WEAPON_ON) || is(a, AK_WEAPON_OFF)) { PlayIdleAnim(); a->SetSuccess(); }
    }
    void PlayIdleAnim() { ANIMS->CrossFade(MD.WeaponOn ? "idleSword" : "idle", 0.4f); }
};

struct AnimStateRotation : AnimState {
    Vector3 LookAtPos; Quaternion StartQ, FinalQ; float RotationPhase; int RotationType; Ref<HumanAction> Action;
    AnimStateRotation(AnimController *c) : AnimState(c), RotationPhase(0), RotationType(0) {}
    int Kind() const { return ST_ROTATE; }
    void OnActivate() { RotationType = 0; SetFinished(false); }
    void OnDeactivate() { RotationType = 0; if (Action) Action->SetSuccess(); }
    void Release() { SetFinished(true); }
    void Update()
    {
        if (RotationType == 1) {
            RotationPhase += MD.RotationSmoothing * Time::deltaTime;
            if (RotationPhase >= 1) { RotationPhase = 1; RotationType = 0; OwnerTransform->setRotation(FinalQ); }
            else OwnerTransform->setRotation(Quaternion::Slerp(StartQ, FinalQ, RotationPhase));
        }
    }
    void NewAction(HumanAction *a)
    {
        if (!is(a, AK_LOOKAT)) return;
        if (Action) Action->SetSuccess();
        Action = a;
        LookAtPos = ((HumanActionLookAt *)a)->Position;
        Vector3 d = LookAtPos - OwnerTransform->position(); d.y = 0;
        if (d.sqrMagnitude() < 1e-8f) return;        /* Unity leaves the rotation as it was for a zero vector */
        d = d.normalized();
        FinalQ = Quaternion::LookRotation(d);
        StartQ = OwnerTransform->rotation();
        RotationPhase = 0; RotationType = 1;
    }
};

struct AnimStateMoving : AnimState {
    Vector3 FinalPos; ControllersManager *CM; Ref<HumanActionMove> Action; float MaxSpeed;
    AnimStateMoving(AnimController *c) : AnimState(c), MaxSpeed(0) { CM = (ControllersManager *)c->GetComponent("ControllersManager"); }
    int Kind() const { return ST_MOVE; }
    void OnActivate()
    {
        SetFinished(false);
        if (Action->Motion == E_M_RUN || (OwnerTransform->position() - FinalPos).sqrMagnitude() > 6.25f) Run(); else Walk();
    }
    void OnDeactivate() { MD.Velocity = Vector3(); Action = 0; }
    void Update()
    {
        float t = MD.SpeedSmoothing * Time::deltaTime;
        MD.Speed = Mathf::Lerp(MD.Speed, MaxSpeed, t);
        Vector3 d = FinalPos - OwnerTransform->position(); d.y = 0; d = d.normalized();
        MD.Direction = d;
        MD.Velocity = d * MD.Speed;
        if (!Move(MD.Direction, MD.Speed * Time::deltaTime)) Release();
        else if ((FinalPos - OwnerTransform->position()).sqrMagnitude() < 0.09f) Release();
        else if ((FinalPos - OwnerTransform->position()).sqrMagnitude() < 1) Walk();
    }
    void Release() { if (Action) Action->SetSuccess(); SetFinished(true); }
    void NewAction(HumanAction *a)
    {
        if (is(a, AK_MOVE)) {
            if (Action) Action->SetSuccess();
            Action = (HumanActionMove *)a;
            FinalPos = Action->FinalPosition;
            if (Action->Motion == E_M_RUN || (OwnerTransform->position() - FinalPos).sqrMagnitude() > 6.25f) Run(); else Walk();
        } else if (is(a, AK_WEAPON_ON)) {
            if (Action && Action->MoveType == E_MV_BACKWARD) ANIMS->CrossFade("walkBackSword", 0.4f);
            else if (MD.MoveType == E_MT_RUN) ANIMS->CrossFade("runSword", 0.4f);
            else ANIMS->CrossFade("walkSword", 0.4f);
        } else if (is(a, AK_WEAPON_OFF)) {
            ANIMS->CrossFade(MD.MoveType == E_MT_RUN ? "run" : "walk", 0.4f);
        }
    }
    void Run()
    {
        if (MD.MoveType == E_MT_RUN) return;
        ANIMS->CrossFade(MD.WeaponOn ? "runSword" : "run", 0.4f);
        MaxSpeed = MD.RunSpeed; MD.MoveType = E_MT_RUN;
    }
    void Walk()
    {
        if (MD.MoveType == E_MT_WALK) return;
        ANIMS->CrossFade(MD.WeaponOn ? "walkSword" : "walk", 0.4f);
        MaxSpeed = MD.WalkSpeed; MD.MoveType = E_MT_WALK;
    }
};

static bool ComputeCritical(ControllersManager *CM, ControllersManager *target, float damage, int base, int hitsTimes, float healthK)
{
    if (CM->EnemyProperty() || !target || !target->EnemyProperty() || !target->EnemyProperty()->CriticalHitsAllowed) return false;
    int num = base;
    for (int i = 0; i < hitsTimes; i++) num += Mathf::Min(CM->PlayerProperty()->CurrentHitsCount(), 30);
    float rest = target->HealthProperty()->Health() - damage;
    num = rest <= 0 ? num + 10 : num + (int)(rest / target->HealthProperty()->InitHealth * healthK);
    num = (int)(num * target->EnemyProperty()->CritticalHitModifier);
    return RandomRange(0, 100) < num;
}

struct AnimStateAttack : AnimState {
    enum { P_NONE, P_ATTACKING, P_ZANSHIN, P_RETURN, P_DONE };
    Ref<HumanActionAttack> AttackAction; ActList NextAttackActions; int Phase_;
    Vector3 StartPos, FinalPos; Quaternion FinalQ, StartQ; Animation *Anims; ControllersManager *CM;
    AnimStateAttack(AnimController *c) : AnimState(c), Phase_(0)
    { CM = (ControllersManager *)c->GetComponent("ControllersManager"); Anims = c->GetAnimations(); }
    int Kind() const { return ST_ATTACK; }
    void Release() { SetFinished(true); }
    void NewAction(HumanAction *a)
    {
        if (!is(a, AK_ATTACK)) return;
        if (Phase_ == P_RETURN || Phase_ == P_DONE) { a->SetFailed(); return; }
        SetFinished(false);
        if (AttackAction) NextAttackActions.Add(a); else AttackAction = (HumanActionAttack *)a;
    }
    void OnActivate()
    {
        if (!AttackAction || AttackAction->IsFailed()) { SetFinished(true); return; }
        SetFinished(false);
        ActivateAttackAction();
    }
    void OnDeactivate()
    {
        if (CM->PlayerProperty()) CM->PlayerProperty()->SetAttackingTarget(0);
        if (AttackAction) {
            if (AttackAction->AnimAttackPhase) Anims->Stop(AttackAction->AnimAttackPhase->Anim);
            AttackAction->SetSuccess(); AttackAction = 0;
        }
        for (int i = 0; i < NextAttackActions.Count(); i++) NextAttackActions[i]->SetFailed();
        NextAttackActions.Clear();
        Phase_ = P_NONE;
    }
    void Update()
    {
        MD.Velocity = Vector3();
        if (!AttackAction || !AttackAction->AnimAttackPhase) { SetFinished(true); return; }
        AttackPhase *ap = AttackAction->AnimAttackPhase;
        AnimationState *st = anim_state(Anims, ap->Anim);
        float time = st->time;
        if (Phase_ == P_ATTACKING) {
            if (time > ap->HitTime) {
                st->speed = 1;
                OwnerTransform->setRotation(FinalQ);
                DoHit();
            } else {
                ControllersManager *tg = AttackAction->Target;
                if (alive(tg) && tg->MoveProperty()->MoveType != E_MT_DODGE && tg->MoveProperty()->MoveType != E_MT_COUNTER_ATTACK && AttackAction->DecapType == E_NONE) {
                    FinalPos = tg->TransformProperty()->position();
                    Vector3 axis = (FinalPos - StartPos).normalized();
                    if (axis.sqrMagnitude() > 0) FinalQ = Quaternion::LookRotation(axis);
                    FinalPos -= axis * 0.3f;
                }
                if (!ap->MoveThroughWhileDecap || AttackAction->DecapType == E_NONE) MoveTo(Mathfx::Hermite(StartPos, FinalPos, time / ap->HitTime));
                OwnerTransform->setRotation(Quaternion::Slerp(StartQ, FinalQ, time / ap->HitTime));
            }
            if (time > ap->AttackEndTime) InitZanshin();
            else if (ap->MoveThroughWhileDecap && AttackAction->DecapType != E_NONE) MoveTo(Mathfx::Hermite(StartPos, FinalPos, time / ap->AttackEndTime));
        } else if (Phase_ == P_ZANSHIN) {
            if (!(time <= ap->ZanshinEndTime) || time == 0) { if (!InitNextAttackAction()) Phase_ = P_RETURN; }
            else if (time > ap->AttackEndTime * 1.1f) InitNextAttackAction();
        } else if (Phase_ == P_RETURN && !Anims->IsPlaying(ap->Anim)) {
            Phase_ = P_DONE; SetFinished(true);
        }
    }
    void ActivateAttackAction()
    {
        StartPos = OwnerTransform->position();
        StartQ = OwnerTransform->rotation();
        Vector3 v;
        ControllersManager *tg = AttackAction->Target;
        if (alive(tg) && (!(tg->HealthProperty()->Health() > 0) || !tg->GameObjectProperty()->active())) {
            if (CM->PlayerProperty()) AttackAction->Target = LevelData::GetInstance()->CurrentGameZone()->GetNearestEnemyToPlayer(3);
            else AttackAction->Target = 0;
        }
        tg = AttackAction->Target;
        if (alive(tg)) {
            FinalPos = tg->TransformProperty()->position();
            v = (FinalPos - StartPos).normalized();
            if (v.sqrMagnitude() > 0) FinalQ = Quaternion::LookRotation(v); else FinalQ = StartQ;
            FinalPos -= v * 0.3f;
        } else {
            FinalPos = StartPos + OwnerTransform->forward() * 1.5f;
            FinalQ = StartQ;
        }
        Phase_ = P_ATTACKING;
        MD.MoveType = E_MT_ATTACK;
        AttackPhase *ap = AttackAction->AnimAttackPhase;
        AnimationState *st = anim_state(Anims, ap->Anim);
        st->wrapMode = WrapMode_Once; st->speed = 1.3f;
        Anims->Stop();
        Anims->CrossFade(ap->Anim, 0.05f);
        if (alive(tg)) {
            if (!ComputeCritical(CM, tg, ap->Damage, 2 + (AttackAction->Phase == E_AP_SECOND ? 4 : AttackAction->Phase == E_AP_THIRD ? 8 : 0), 2, 5))
                AC->StartCoroutine(tg->IncommingAttack(CM, ap->HitTime));
            else {
                CM->PreparingForAttack = false;
                if (ap->MoveThroughWhileDecap) FinalPos += v * 1.5f;
                AttackAction->DecapType = ap->DecapType;
            }
            CM->TargetAttacking(AttackAction);
        }
        MD.Direction = OwnerTransform->forward();
        if (CM->PlayerProperty()) CM->PlayerProperty()->SetAttackingTarget(AttackAction->Target);
    }
    void InitZanshin()
    {
        if (CM->PlayerProperty()) CM->PlayerProperty()->SetAttackingTarget(0);
        Phase_ = P_ZANSHIN;
        OwnerTransform->setRotation(FinalQ);
        MD.MoveType = E_MT_ZANSHIN;
    }
    bool InitNextAttackAction()
    {
        if (NextAttackActions.Count() > 0) {
            AttackAction->SetSuccess();
            AttackAction = (HumanActionAttack *)NextAttackActions[0];
            ActivateAttackAction();
            NextAttackActions.RemoveAt(0);
            return true;
        }
        return false;
    }
    void DoHit()
    {
        if (AttackAction->Hit) return;
        AttackAction->Hit = true;
        AttackPhase *ap = AttackAction->AnimAttackPhase;
        if (AttackAction->Target && AttackAction->DecapType != E_NONE) HudManager::GetInstance()->ShowBloodSplash();
        AC->StartCoroutine(LevelData::GetInstance()->CurrentGameZone()->EnemiesRecvDamage(CM, AttackAction->Target, ap->Damage, 1.5f, ap->HitAngle, AttackAction->DecapType, !ap->MoveThroughWhileDecap, ap->BigHit));
    }
};

struct AnimStateCounterAttack : AnimState {
    enum { P_NONE, P_DODGE, P_WAIT, P_ATTACKING, P_ZANSHIN, P_DONE };
    int Phase_; Vector3 FinalPos, FinalDir, StartPos, StartDir; Ref<HumanActionCounterAttack> Action; Animation *Anims; ControllersManager *CM;
    const char *CounterAttackAnim; float MoveTimer;
    AnimStateCounterAttack(AnimController *c) : AnimState(c), Phase_(0), CounterAttackAnim(""), MoveTimer(0)
    { CM = (ControllersManager *)c->GetComponent("ControllersManager"); Anims = c->GetAnimations(); }
    int Kind() const { return ST_COUNTER; }
    void OnActivate()
    {
        SetFinished(false);
        MD.MoveType = E_MT_COUNTER_ATTACK;
        InitDodgePhase();
        if (CM->PlayerProperty()) CM->PlayerProperty()->SetAttackingTarget(Action->Target);
    }
    void OnDeactivate()
    {
        if (CM->PlayerProperty()) CM->PlayerProperty()->SetAttackingTarget(0);
        if (Action) Action->SetSuccess();
        Action = 0; Phase_ = P_NONE;
    }
    void Release() { SetFinished(true); }
    void Update()
    {
        AnimationState *st = anim_state(Anims, CounterAttackAnim);
        if (Phase_ == P_DODGE) {
            MoveTimer += Time::deltaTime;
            float k = MoveTimer / Action->DodgeTimer;
            if (k >= 1) {
                MoveTo(FinalPos);
                if (Action->Type != E_COUNTER_BACK) OwnerTransform->setForward(FinalDir);
                MoveTimer = 0; Phase_ = P_WAIT;
            } else if (k > 0) {
                MoveTo(Vector3::Slerp(StartPos, FinalPos, k));
                if (Action->Type != E_COUNTER_BACK) OwnerTransform->setForward(Vector3::Slerp(StartDir, FinalDir, k));
            }
        } else if (Phase_ == P_WAIT) {
            MoveTimer += Time::deltaTime;
            if (MoveTimer / Action->WaitTimer >= 1) InitAttackPhase();
        } else if (Phase_ == P_ATTACKING) {
            float n3 = st->length() > 0 ? st->time / st->length() : 1;
            MoveTimer += Time::deltaTime;
            float n4 = MoveTimer / Action->AttackTimer;
            if (n3 > 0.2f && !Action->Hit) DoHit();
            if (n4 >= 1) { OwnerTransform->setForward(FinalDir); MoveTo(FinalPos); Phase_ = P_ZANSHIN; }
            else { MoveTo(Mathfx::Sinerp(StartPos, FinalPos, n4)); OwnerTransform->setForward(Vector3::Slerp(StartDir, FinalDir, n4)); }
        } else if (Phase_ == P_ZANSHIN) {
            float n5 = st->length() > 0 ? st->time / st->length() : 1;
            if (!(n5 >= 0.9f) || !Anims->IsPlaying(CounterAttackAnim)) SetFinished(true);
        }
    }
    void NewAction(HumanAction *a)
    {
        if (is(a, AK_DAMAGE) || is(a, AK_DEATH)) SetFinished(true);
        else if (is(a, AK_COUNTER)) Action = (HumanActionCounterAttack *)a;
    }
    void InitDodgePhase()
    {
        StartDir = OwnerTransform->forward(); StartPos = OwnerTransform->position();
        Vector3 right = OwnerTransform->right();
        SetupAnims *set = CM->AnimProperty()->Animset;
        if (Action->Type == E_COUNTER_BACK) { CounterAttackAnim = set->CounterAttackBackAnim(); FinalPos = StartPos - StartDir; FinalDir = StartDir; }
        else if (Action->Type == E_COUNTER_RIGHT) { CounterAttackAnim = set->CounterAttackRightAnim(); FinalPos = StartPos + StartDir * 0.5f + right; FinalDir = -right; }
        else { CounterAttackAnim = set->CounterAttackLeftAnim(); FinalPos = StartPos + StartDir * 0.5f - right; FinalDir = right; }
        anim_state(Anims, CounterAttackAnim)->speed = 0.2f;
        Anims->CrossFade(CounterAttackAnim, 0.2f);
        Phase_ = P_DODGE; MoveTimer = 0;
        CM->PreparingForAttack = true;
    }
    void InitAttackPhase()
    {
        anim_state(Anims, CounterAttackAnim)->speed = 1;
        Phase_ = P_ATTACKING;
        StartPos = OwnerTransform->position(); StartDir = OwnerTransform->forward();
        FinalPos = Action->Target ? Action->Target->TransformProperty()->position() : StartPos + StartDir;
        FinalDir = (FinalPos - OwnerTransform->position()).normalized();
        if (ComputeCritical(CM, Action->Target, Action->Damage, 10, 1, 10)) {
            if (Action->Type == E_COUNTER_BACK) {
                int n = RandomRange(0, 100);
                Action->DecapType = n < 40 ? E_SLICE : n < 65 ? E_BEHEADED : E_HALFBODY;
                Action->Bounce = true;
            } else {
                int n = RandomRange(0, 100);
                Action->DecapType = n < 25 ? E_BEHEADED : n < 60 ? E_HALFBODY : E_HALFBODY_2;
                Action->Bounce = false;
                FinalPos += FinalDir;
            }
        }
        MoveTimer = 0;
        CM->PreparingForAttack = false;
    }
    void DoHit()
    {
        Action->Hit = true;
        if (Action->Target && Action->DecapType != E_NONE) HudManager::GetInstance()->ShowBloodSplash();
        AC->StartCoroutine(LevelData::GetInstance()->CurrentGameZone()->EnemiesRecvDamage(CM, Action->Target, Action->Damage, 1.5f, 120, Action->DecapType, Action->Bounce, Action->BigHit));
    }
};

struct AnimStateDodge : AnimState {
    Vector3 DodgePos, StartPos; Quaternion DodgeQ, StartQ; Ref<HumanActionDodge> Action; bool Moving; float DodgeTimer;
    AnimStateDodge(AnimController *c) : AnimState(c), Moving(false), DodgeTimer(0) {}
    int Kind() const { return ST_DODGE; }
    void OnActivate() { SetFinished(false); MD.MoveType = E_MT_DODGE; }
    void OnDeactivate() { if (Action) Action->SetSuccess(); Action = 0; }
    void Release() { SetFinished(true); }
    void Update()
    {
        if (!Action) { SetFinished(true); return; }
        DodgeTimer += Time::deltaTime;
        float n = DodgeTimer / Action->DodgeTimer, n2 = DodgeTimer / Action->MoveTimer;
        if (n >= 1) SetFinished(true);
        if (!Moving) return;
        if (n2 >= 1) {
            MoveTo(DodgePos);
            if (Action->DodgeType != E_DODGE_BACK) OwnerTransform->setRotation(DodgeQ);
            Moving = false;
        } else if (n2 > 0) {
            MoveTo(Vector3::Slerp(StartPos, DodgePos, n2));
            if (Action->DodgeType != E_DODGE_BACK) OwnerTransform->setRotation(Quaternion::Slerp(StartQ, DodgeQ, n2));
        }
    }
    void NewAction(HumanAction *a)
    {
        if (is(a, AK_DAMAGE) || is(a, AK_DEATH)) { SetFinished(true); return; }
        if (!is(a, AK_DODGE)) return;
        Action = (HumanActionDodge *)a;
        Vector3 fw = OwnerTransform->forward(), right = OwnerTransform->right();
        StartQ = OwnerTransform->rotation(); StartPos = OwnerTransform->position();
        if (Action->DodgeType == E_DODGE_BACK) { DodgePos = StartPos - fw * 1.5f; DodgeQ = Quaternion::LookRotation(fw); ANIMS->CrossFade("evadeBack", 0.2f); }
        else if (Action->DodgeType == E_DODGE_RIGHT) { DodgePos = StartPos + fw * 0.7f + right; DodgeQ = Quaternion::LookRotation(-right); ANIMS->CrossFade("evadeRight", 0.2f); }
        else { DodgePos = StartPos + fw * 0.7f - right; DodgeQ = Quaternion::LookRotation(right); ANIMS->CrossFade("evadeLeft", 0.2f); }
        Moving = true; DodgeTimer = 0;
    }
};

struct AnimStateInjury : AnimState {
    Vector3 FinalPos, StartPos; Quaternion FinalQ, StartQ; Ref<HumanActionDamage> Action; Animation *Anims; bool SpawnedSplash; const char *AnimName; ControllersManager *CM;
    AnimStateInjury(AnimController *c) : AnimState(c), SpawnedSplash(false), AnimName("injury")
    { Anims = c->GetAnimations(); CM = (ControllersManager *)c->GetComponent("ControllersManager"); }
    int Kind() const { return ST_INJURY; }
    void OnActivate()
    {
        MD.MoveType = E_MT_INJURY;
        SetFinished(false); SpawnedSplash = false;
        if (Action->FromBehind) AnimName = Action->BigHit ? "injuryBigBack" : "injuryBack1";
        else if (Action->BigHit) AnimName = "injuryBigFront";
        else AnimName = RandomRange(0, 2) == 0 ? "injuryFront1" : "injury";
        anim_state(Anims, AnimName)->speed = 1;
        Anims->CrossFade(AnimName, 0.1f);
        StartPos = OwnerTransform->position(); StartQ = OwnerTransform->rotation();
        Transform *at = Action->Attacker->transform();
        FinalPos = OwnerTransform->position() + at->forward() * (Action->BigHit ? 2.5f : 1.0f);
        Vector3 look = Action->Attacker->TransformProperty()->position() - FinalPos; look.y = 0;
        if (look.sqrMagnitude() > 1e-8f) FinalQ = Quaternion::LookRotation(look.normalized()); else FinalQ = StartQ;
    }
    void OnDeactivate() { if (Action) Action->SetSuccess(); Action = 0; }
    void Update()
    {
        AnimationState *st = anim_state(Anims, AnimName);
        float n = st->length() > 0 ? st->time / st->length() : 1;
        if (!(n < 0.9f) || !Anims->IsPlaying(AnimName)) { OwnerTransform->setRotation(FinalQ); SetFinished(true); }
        if (Action->BigHit) {
            if (n < 0.9f && n > 0) MoveTo(Mathfx::Sinerp(StartPos, FinalPos, n));
            if (n > 0.85f) OwnerTransform->setRotation(Quaternion::Slerp(StartQ, FinalQ, (n - 0.85f) / 0.15f));
        } else if (n <= 0.5f && n > 0) MoveTo(Mathfx::Sinerp(StartPos, FinalPos, n * 2));
        else OwnerTransform->setRotation(Quaternion::Slerp(StartQ, FinalQ, (n - 0.5f) / 0.5f));
        if (n >= 0.3f && !SpawnedSplash) {
            SpawnedSplash = true;
            LevelData::GetInstance()->CreateBlood(OwnerTransform);
            LevelData::GetInstance()->CreateBloodEffect(OwnerTransform);
        }
    }
    void NewAction(HumanAction *a)
    {
        if (is(a, AK_DAMAGE)) {
            bool again = false;
            if (Action) { Action->SetSuccess(); again = true; }
            Action = (HumanActionDamage *)a;
            if (again) OnActivate();
        }
    }
};

struct AnimStateDeath : AnimState {
    Vector3 FinalPos; Ref<HumanActionDeath> Action; Animation *Anims; bool dontUpdate;
    AnimStateDeath(AnimController *c) : AnimState(c), dontUpdate(false) { Anims = c->GetAnimations(); }
    int Kind() const { return ST_DEATH; }
    void OnActivate()
    {
        MD.MoveType = E_MT_DEAD;
        SetFinished(false);
        anim_state(Anims, "death")->wrapMode = WrapMode_ClampForever;
        Anims->CrossFade("death", 0.1f);
        dontUpdate = false;
        LevelData::GetInstance()->CreateBloodEffect(OwnerTransform);
        LevelData::GetInstance()->CreateBlood(OwnerTransform);
    }
    void OnDeactivate() { if (Action) Action->SetSuccess(); Action = 0; }
    void Update()
    {
        if (dontUpdate) return;
        AnimationState *st = anim_state(Anims, "death");
        float n = st->length() > 0 ? st->time / st->length() : 1;
        if (!(n < 0.9f) || !Anims->IsPlaying("death")) {
            MoveTo(FinalPos);
            LevelData::GetInstance()->CreateBloodSlatter(OwnerTransform, 2.5f, 3);
            dontUpdate = true;
        } else MoveTo(Mathfx::Sinerp(OwnerTransform->position(), FinalPos, n));
    }
    void NewAction(HumanAction *a)
    {
        if (!is(a, AK_DEATH)) return;
        Action = (HumanActionDeath *)a;
        FinalPos = OwnerTransform->position() + Action->Attacker->transform()->forward() * 1.5f;
    }
};

/* ---------------- AnimController ---------------- */
AnimController::~AnimController()
{
    delete StateMove; delete StateIdle; delete StateAttack; delete StateCounterAttack; delete StateDodge; delete StateInjury; delete StateDeath; delete Rotator;
}
void AnimController::Awake()
{
    CM = (ControllersManager *)GetComponent("ControllersManager");
    OwnerTransform = transform();
    RootTransform = OwnerTransform->Find("root");
    Anims = animation();
    StateMove = new AnimStateMoving(this);
    StateIdle = new AnimStateIdle(this);
    StateAttack = new AnimStateAttack(this);
    StateCounterAttack = new AnimStateCounterAttack(this);
    StateDodge = new AnimStateDodge(this);
    StateInjury = new AnimStateInjury(this);
    StateDeath = new AnimStateDeath(this);
    Rotator = new AnimStateRotation(this);
}
void AnimController::Start() { ReSpawn(OwnerTransform); }
void AnimController::Update()
{
    Rotator->Update();
    if (CurrentAnimState->IsFinished()) {
        CurrentAnimState->OnDeactivate();
        if (NextAnimState) { CurrentAnimState = NextAnimState; CurrentAnimState->OnActivate(); NextAnimState = 0; }
        else { CurrentAnimState = StateIdle; CurrentAnimState->OnActivate(); }
    }
    CurrentAnimState->Update();
    if (RootTransform) RootPosition = RootTransform->localPosition;
}
void AnimController::LateUpdate()
{
    /* the root bone keeps its height from the animation but not its sideways motion */
    if (RootTransform) { RootPosition.y = RootTransform->localPosition.y; RootTransform->localPosition = RootPosition; }
    Vector3 p = OwnerTransform->position(); p.y = 0; OwnerTransform->setPosition(p);
}
void AnimController::Switch(AnimState *s, HumanAction *action, bool sameAllowed)
{
    if (CurrentAnimState->Kind() == s->Kind()) {
        if (!sameAllowed) { plat_log("anim state %d: no other action %d", s->Kind(), action->kind); return; }
        CurrentAnimState->NewAction(action);
        NextAnimState = 0;
    } else {
        CurrentAnimState->Release();
        NextAnimState = s;
        NextAnimState->NewAction(action);
    }
}
void AnimController::DoAction(HumanAction *a)
{
    if (a->IsFailed()) return;
    if (CurrentAnimState->Kind() == ST_DEATH || (NextAnimState && NextAnimState->Kind() == ST_DEATH)) { a->SetFailed(); return; }
    if (CurrentAnimState->Kind() == ST_INJURY && !is(a, AK_DEATH) && !is(a, AK_DAMAGE)) { a->SetFailed(); return; }
    switch (a->kind) {
    case AK_MOVE: Switch(StateMove, a, true); break;
    case AK_STAND: Switch(StateIdle, a, true); break;
    case AK_ATTACK: Switch(StateAttack, a, true); break;
    case AK_ROTATE: case AK_LOOKAT: Rotator->NewAction(a); break;
    case AK_DAMAGE: Switch(StateInjury, a, true); break;
    case AK_DEATH: Switch(StateDeath, a, false); break;
    case AK_DODGE: Switch(StateDodge, a, false); break;
    case AK_COUNTER: Switch(StateCounterAttack, a, false); break;
    case AK_WEAPON_ON:
        if (!MovementData->WeaponOn) {
            MovementData->WeaponOn = true;
            anim_state(Anims, "drawSword")->wrapMode = WrapMode_Once;
            Anims->CrossFade("drawSword", 0.1f);
            CurrentAnimState->NewAction(a);
        }
        break;
    case AK_WEAPON_OFF:
        if (MovementData->WeaponOn) {
            MovementData->WeaponOn = false;
            Anims->CrossFade("hideSword", 0.1f);
            CurrentAnimState->NewAction(a);
        }
        break;
    }
}
void AnimController::ReSpawn(Transform *t)
{
    Anims->Stop();
    Anims->Play("idle", PlayMode_StopSameLayer);
    MovementData->MoveType = E_MT_STAND;
    MovementData->Direction = t->forward();
    MovementData->Speed = 0;
    MovementData->Velocity = Vector3();
    MovementData->WeaponOn = false;
    OwnerTransform->setPosition(t->position());
    OwnerTransform->setRotation(t->rotation());
    RootPosition = Vector3();
    CurrentAnimState = StateIdle;
    CurrentAnimState->OnActivate();
    NextAnimState = 0;
    Rotator->OnActivate();
}
bool AnimController::Message(const char *name, void *arg)
{
    if (str_eq(name, "ReSpawn")) { ReSpawn((Transform *)arg); return true; }
    return false;
}

/* ---------------- HealthController ---------------- */
void HealthController::SetHealth(float v)
{
    health = v;
    if (m_ControllerManager && m_ControllerManager->PlayerProperty() && HudManager::GetInstance()) HudManager::GetInstance()->SetHealthPercent(health, InitHealth);
}
void HealthController::Awake() { m_ControllerManager = (ControllersManager *)GetComponent("ControllersManager"); }
void HealthController::DoAction(HumanAction *a)
{
    if (a->IsFailed()) return;
    if (is(a, AK_DAMAGE)) {
        SetHealth(health - ((HumanActionDamage *)a)->Damage);
        if (health <= 0) { plat_log("damage error"); a->SetFailed(); }
    } else if (is(a, AK_DEATH)) SetHealth(0);
}
struct HealingUp : Coroutine {
    HealthController *t; float healingHP, h;
    bool MoveNext()
    {
        CO_BEGIN
        CO_WAIT(1.5f);
        healingHP = t->InitHealth - t->health + 1;
        if (t->m_ControllerManager->PlayerProperty()) t->m_ControllerManager->PlayerProperty()->PlayHealingSound();
        while (!(healingHP <= 0)) {
            h = 33 * Time::deltaTime;
            if (healingHP - h < 0) h = healingHP;
            healingHP -= h;
            t->SetHealth(t->health + h);
            CO_FRAME();
        }
        if (t->health > 100) t->SetHealth(100);
        CO_END
    }
};
void HealthController::HealToFullHealth() { HealingUp *c = new HealingUp; c->t = this; StartCoroutine(c); }
bool HealthController::Message(const char *name, void *arg)
{
    if (str_eq(name, "ReSpawn")) { ReSpawn((Transform *)arg); return true; }
    return false;
}

/* ---------------- ControllersManager ---------------- */
void ControllersManager::Awake()
{
    m_PlayerController = (PlayerController *)GetComponent("PlayerController");
    m_AnimController = (AnimController *)GetComponent("AnimController");
    m_HealthController = (HealthController *)GetComponent("HealthController");
    m_MovementData = m_AnimController->MovementData;
    m_Transform = transform();
    m_Audio = audio();
    _GameObject = gameObject;
}
void ControllersManager::Start()
{
    m_Renderer = (Renderer *)_GameObject->GetComponentInChildren("Renderer");
    if (!m_Renderer) plat_log("no renderer ?");
}
void ControllersManager::LateUpdate() { ProcessActions(); }
void ControllersManager::ProcessActions()
{
    for (int i = 0; i < m_Actions.Count(); i++) {
        HumanAction *a = m_Actions[i];
        if (m_PlayerController) m_PlayerController->DoAction(a);
        if (a->IsFailed()) continue;
        if (m_EnemyController) m_EnemyController->DoAction(a);
        if (a->IsFailed()) continue;
        m_HealthController->DoAction(a);
        if (a->IsFailed()) continue;
        m_AnimController->DoAction(a);
        if (!a->IsFailed() && is(a, AK_DEATH) && ((HumanActionDeath *)a)->DecapType != E_NONE && m_GameZone && m_EnemyController) {
            HumanActionDeath *d = (HumanActionDeath *)a;
            m_GameZone->SpawnDeathBody(this, m_EnemyController->DeathBodyType, d->DecapType, d->Bounce);
            LevelData::GetInstance()->CreateBloodEffect(m_Transform);
        }
    }
    m_Actions.Clear();
}
struct IncommingAttackCo : Coroutine {
    ControllersManager *t, *Attacker; float hitTime;
    bool MoveNext()
    {
        CO_BEGIN
        CO_WAIT(hitTime * 0.3f);
        {
            Attacker->PreparingForAttack = false;
            HumanActionIncommingAttack *a = new HumanActionIncommingAttack;
            a->HitTime = hitTime - 0.1f; a->Attacker = Attacker;
            t->AddAction(a);
        }
        CO_END
    }
};
Coroutine *ControllersManager::IncommingAttack(ControllersManager *attacker, float hitTime)
{
    IncommingAttackCo *c = new IncommingAttackCo; c->t = this; c->Attacker = attacker; c->hitTime = hitTime; return c;
}
void ControllersManager::RecvDamage(ControllersManager *attacker, float damage, int decap, bool moveBack, bool bigHit)
{
    if (HealthProperty()->Health() <= 0) return;
    attacker->TargetHit(this);
    if (!(HealthProperty()->Health() - damage > 0) || decap != E_NONE) {
        HumanActionDeath *d = new HumanActionDeath;
        d->Attacker = attacker; d->Damage = 10000; d->Bounce = moveBack; d->DecapType = decap;
        AddAction(d);
        attacker->TargetKilled(this, decap);
    } else {
        HumanActionDamage *d = new HumanActionDamage;
        d->Attacker = attacker; d->Damage = damage;
        d->FromBehind = Vector3::Dot(attacker->TransformProperty()->forward(), m_Transform->forward()) > 0;
        d->BigHit = bigHit;
        AddAction(d);
    }
}
void ControllersManager::TargetKilled(ControllersManager *target, int decap)
{
    if (m_EnemyController) m_EnemyController->TargetKilled(target, decap);
    if (m_PlayerController) m_PlayerController->TargetKilled(target, decap);
}
void ControllersManager::TargetHit(ControllersManager *target)
{
    if (m_EnemyController) m_EnemyController->TargetHit(target);
    if (m_PlayerController) m_PlayerController->TargetHit(target);
}
void ControllersManager::TargetAttacking(HumanActionAttack *action)
{
    if (m_PlayerController) m_PlayerController->TargetAttacking(action);
    while (m_Actions.Count() > 0) { m_Actions[0]->SetFailed(); m_Actions.RemoveAt(0); }
}
bool ControllersManager::Message(const char *name, void *)
{
    if (str_eq(name, "ReSpawn")) { PreparingForAttack = false; return true; }
    return false;
}
