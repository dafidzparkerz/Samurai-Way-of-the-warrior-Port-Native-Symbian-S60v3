/* EnemyController / EnemyController02 / EnemyController03 / BossController01 (variant v = 1, 2, 3, 4) and DeadBody. */
#include "game.h"

#define V1 (v == 1)
#define V2 (v == 2)
#define V3 (v == 3)
#define VB (v == 4)
#define NOW Time::timeSinceLevelLoad

EnemyAI::EnemyAI(int variant) : v(variant), Sounds(0), m_ControllerManager(0), Player(0), DistanceToPlayer(0), DodgeChance(0), WaitTimer(0), SoundTimer(0),
    AttackChance(variant == 2 ? 10.0f : 20.0f), MyTransform(0), Audio(0) {}

void EnemyAI::Awake()
{
    m_ControllerManager = (ControllersManager *)GetComponent("ControllersManager");
    MyTransform = transform();
    Audio = audio();
}
void EnemyAI::Start() { ReSpawn(transform()); }

void EnemyAI::FixedUpdate()
{
    float dt = Time::deltaTime;
    switch (EnemyState) {
    case E_CALM:
        CheckForPlayer();
        if (Player) InitAlertState();
        break;
    case E_ALERT:
        CheckForPlayer();
        if (!Player) { InitCalmState(); return; }
        UpdateAlertState();
        DodgeChance += (V1 || V2 ? 10.0f : 2.0f) * dt;
        break;
    case E_MOVE_TO_PLAYER:
        CheckForPlayer();
        if (!Player) { InitCalmState(); return; }
        if (!is(m_CurrentAction, AK_MOVE)) { InitAlertState(); return; }
        UpdateMoveState();
        DodgeChance -= (V2 ? 5.0f : VB ? 1.0f : 10.0f) * dt;
        break;
    case E_MOVE_BACK:
        CheckForPlayer();
        if (!Player) { InitCalmState(); return; }
        if (!is(m_CurrentAction, AK_MOVE)) { InitAlertState(); return; }
        UpdateBackMoveState();
        DodgeChance += (V3 ? 1.0f : VB ? 2.0f : 5.0f) * dt;
        break;
    case E_DODGE:
        if (!is(m_CurrentAction, AK_DODGE)) {
            EnemyState = E_ALERT;
            if (Player) ActionRotate(Player->TransformProperty()->position());
            if (V1) { AttackChance += RandomRange(30, 40); DodgeChance -= RandomRange(20, 30); }
            else if (V2) { AttackChance += RandomRange(10, 40); DodgeChance -= RandomRange(10, 30); }
            else if (V3) { AttackChance += RandomRange(30, 40); DodgeChance = 0; }
            else { AttackChance += RandomRange(60, 100); DodgeChance = 10; }
        }
        break;
    case E_COUNTER_ATTACK:
        if (!is(m_CurrentAction, AK_COUNTER)) {
            EnemyState = E_ALERT;
            AttackChance += RandomRange(10, 20);
            DodgeChance = VB ? 10.0f : 0.0f;
        }
        break;
    case E_INJURY:
        CheckForPlayer();
        if (!is(m_CurrentAction, AK_DAMAGE)) {
            ActionRotate(LevelData::GetInstance()->PlayerPosition());
            InitAlertState();
            if (VB) {
                if (SoundTimer < NOW && RandomRange(0, 100) < 40) PlayCrumbleSound();
                DodgeChance += RandomRange(25, 50);
            } else if (SoundTimer < NOW && RandomRange(0, 100) < 20) {
                PlayCrumbleSound();
                AttackChance += V2 ? RandomRange(70, 100) : RandomRange(30, 40);
                DodgeChance += RandomRange(0, 10);
            } else {
                AttackChance += RandomRange(10, 15);
                DodgeChance += V2 ? RandomRange(30, 60) : V3 ? RandomRange(5, 10) : RandomRange(15, 25);
            }
        }
        break;
    case E_DEATH:
        return;
    case E_ATTACK_WARNING:
        if (WaitTimer < NOW) {
            if (V3 || VB) { ActionAttack(); break; }
            HumanActionAttack *a = new HumanActionAttack;
            a->Target = Player; a->Phase = E_AP_FIRST;
            a->Type = V2 && RandomRange(0, 2) == 0 ? E_AT_FROM_LEFT_TO_RIGHT : E_AT_FROM_RIGHT_TO_LEFT;
            a->AnimAttackPhase = m_ControllerManager->AnimProperty()->Animset->GetFirstAttackPhase(a->Type);
            RequestAction(a);
        }
        break;
    case E_ATTACKING:
        if (!is(m_CurrentAction, AK_ATTACK)) {
            EnemyState = E_ALERT;
            if (Player) ActionRotate(Player->TransformProperty()->position());
            DodgeChance -= V2 ? RandomRange(5, 30) : VB ? RandomRange(25, 35) : RandomRange(5, 15);
        }
        break;
    }
}
void EnemyAI::LateUpdate()
{
    m_RequestedAction = 0;
    if (m_CurrentAction && !m_CurrentAction->IsActive()) m_CurrentAction = 0;
}
void EnemyAI::RequestAction(HumanAction *a)
{
    if (is(m_CurrentAction, AK_ATTACK) && !is(a, AK_ATTACK)) a->SetFailed();
    else if (!m_RequestedAction || is(m_RequestedAction, AK_LOOKAT)) { m_RequestedAction = a; m_ControllerManager->AddAction(a); }
}
void EnemyAI::DoAction(HumanAction *a)
{
    if (is(a, AK_LOOKAT)) return;
    if (V1) PrepareForAttack(false);
    if (is(a, AK_WEAPON_ON)) { EnemyState = E_ALERT; return; }
    if (is(a, AK_WEAPON_OFF)) { if (V2 || VB) PrepareForAttack(false); EnemyState = E_CALM; return; }
    if (is(a, AK_DAMAGE)) { PrepareForAttack(false); EnemyState = E_INJURY; StopSound(); }
    else if (is(a, AK_DEATH)) { PrepareForAttack(false); EnemyState = E_DEATH; StopSound(); }
    else if (is(a, AK_DODGE)) {
        PrepareForAttack(false); EnemyState = E_DODGE;
        DodgeChance = V1 ? 0.0f : V2 ? 30.0f : V3 ? 10.0f : 20.0f;
        WaitTimer = NOW + (VB ? RandomRange(0.3f, 1.0f) : RandomRange(1.0f, 3.0f));
    } else if (is(a, AK_COUNTER) && (V3 || VB)) {
        PrepareForAttack(false); EnemyState = E_COUNTER_ATTACK;
        DodgeChance = VB ? 20.0f : 10.0f;
        WaitTimer = NOW + RandomRange(2.0f, 4.0f);
    } else if (is(a, AK_ATTACK)) { EnemyState = E_ATTACKING; AttackChance = V2 ? 10.0f : 20.0f; }
    else if (is(a, AK_MOVE)) {
        PrepareForAttack(false);
        HumanActionMove *m = (HumanActionMove *)a;
        if (m->MoveType == E_MV_FORWARD) EnemyState = E_MOVE_TO_PLAYER;
        else if (m->MoveType == E_MV_BACKWARD) EnemyState = E_MOVE_BACK;
    } else if (is(a, AK_INCOMMING)) {
        IncommingAttack((HumanActionIncommingAttack *)a);
        a->SetSuccess();
        return;
    }
    m_CurrentAction = a;
}
void EnemyAI::ActionStand() { RequestAction(new HumanActionStand); }
void EnemyAI::ActionMove(const Vector3 &pos, int moveType)
{
    if (!IsGroundThere(pos)) return;
    HumanActionMove *m = new HumanActionMove; m->FinalPosition = pos; m->MoveType = moveType;
    RequestAction(m);
}
void EnemyAI::ActionRotate(const Vector3 &p) { HumanActionLookAt *l = new HumanActionLookAt; l->Position = p; RequestAction(l); }
void EnemyAI::CheckForPlayer()
{
    LevelData *ld = LevelData::GetInstance();
    if (ld->PlayerHealth() <= 0) { Player = 0; return; }
    if (VB || PersistentData::GetInstance()->GameType == E_DOJO) { Player = ld->Player; return; }
    bool had = Player != 0;
    Vector3 rhs = ld->PlayerPosition() - MyTransform->position();
    float range = EnemyState != E_CALM ? 7.5f : 7.0f;
    DistanceToPlayer = rhs.magnitude();
    if (DistanceToPlayer > range) { Player = 0; return; }
    rhs = rhs.normalized();
    if (Vector3::Dot(MyTransform->forward(), rhs) < -0.2f) { Player = 0; if (had) ActionRotate(ld->PlayerPosition()); }
    else Player = ld->Player;
}
void EnemyAI::InitAlertState()
{
    if (!m_ControllerManager->MoveProperty()->WeaponOn) RequestAction(new HumanActionWeaponOn);
    else EnemyState = E_ALERT;
    WaitTimer = NOW + RandomRange(0.5f, 3.5f);
}
void EnemyAI::InitCalmState()
{
    if (m_ControllerManager->MoveProperty()->WeaponOn) RequestAction(new HumanActionWeaponOff);
    else EnemyState = E_CALM;
}
bool EnemyAI::InitAttackState()
{
    if ((float)RandomRange(0, 100) > AttackChance) return false;
    InitPreAttackState();
    return true;
}
void EnemyAI::InitPreAttackState()
{
    EnemyState = E_ATTACK_WARNING;
    WaitTimer = NOW + 0.1f;
    PrepareForAttack(true);
    PlayAttackSound();
}
void EnemyAI::InitMoveState()
{
    if (!Player) return;
    Vector3 d = Player->TransformProperty()->position() - MyTransform->position();
    d *= VB ? RandomRange(0.5f, 0.7f) : RandomRange(0.2f, 0.5f);
    ActionMove(MyTransform->position() + d, E_MV_FORWARD);
    if (V1 ? (RandomRange(0, 100) < 90 && d.sqrMagnitude() > 1) : (RandomRange(0, 100) < 80 && d.sqrMagnitude() > 4)) PlayCrumbleSound();
    WaitTimer = NOW + (VB ? RandomRange(1.0f, 2.5f) : RandomRange(2.0f, 3.5f));
}
void EnemyAI::InitBackMoveState()
{
    if (!Player) return;
    if (V1 && !IsGroundThere(MyTransform->position() - MyTransform->forward())) return;
    Vector3 d = (Player->TransformProperty()->position() - MyTransform->position()).normalized();
    if (V1 && RandomRange(0, 100) < 80) PlayCrumbleSound();
    float k = V2 ? RandomRange(1.7f, 3.0f) : VB ? RandomRange(2.0f, 4.0f) : RandomRange(0.7f, 3.0f);
    ActionMove(MyTransform->position() - d * k, E_MV_BACKWARD);
    WaitTimer = NOW + (VB ? RandomRange(2.0f, 2.5f) : RandomRange(2.0f, 3.5f));
}
void EnemyAI::UpdateAlertState()
{
    if (!Player) return;
    ActionRotate(Player->transform()->position());
    float sq = (Player->TransformProperty()->position() - MyTransform->position()).sqrMagnitude();
    float near_ = V3 ? 4.84f : 4.0f;
    if ((!IsPlayerDangerousForMe() && sq < near_ && (!V1 || WaitTimer < NOW) && InitAttackState()) || IsPlayerAttackingMe()) return;
    if (sq < 1) InitBackMoveState();
    else if (WaitTimer < NOW) {
        if (sq < 20.25f && RandomRange(0.0f, 1.0f) < 0.4f) InitBackMoveState();
        else if (WaitTimer < NOW && sq > 2.25f && (VB || sq < 64)) InitMoveState();
    }
}
void EnemyAI::UpdateMoveState()
{
    if (!Player || !m_CurrentAction) return;
    Vector3 d = Player->TransformProperty()->position() - MyTransform->position();
    if (IsPlayerAttackingMe() || d.sqrMagnitude() < 2.25f) StopMoveState();
    else if (Player->MoveProperty()->MoveType == E_MT_RUN || Player->MoveProperty()->MoveType == E_MT_WALK)
        ActionMove(MyTransform->position() + d * RandomRange(0.2f, 0.6f), E_MV_FORWARD);
}
void EnemyAI::UpdateBackMoveState()
{
    if (!Player) return;
    if ((Player->TransformProperty()->position() - MyTransform->position()).sqrMagnitude() > 25) StopMoveState();
}
void EnemyAI::StopMoveState() { RequestAction(new HumanActionStand); }
void EnemyAI::IncommingAttack(HumanActionIncommingAttack *a)
{
    bool flag = (float)RandomRange(0, 100) < DodgeChance;
    if (V1 || V2) {
        bool flag2 = !IsGroundThere(MyTransform->position() - MyTransform->forward());
        if ((EnemyState == E_ALERT || EnemyState == E_MOVE_BACK) && (flag || flag2)) ActionDodge(a);
    } else if (V3) {
        bool flag2 = (float)RandomRange(0, 100) < DodgeChance;
        bool flag3 = !IsGroundThere(MyTransform->position() - MyTransform->forward());
        if (EnemyState == E_ALERT || EnemyState == E_MOVE_BACK) { if (flag) ActionCounterAttack(a); else if (flag2 || flag3) ActionDodge(a); }
        else if (EnemyState == E_MOVE_TO_PLAYER && (flag2 || flag3)) ActionDodge(a);
    } else {
        bool flag2 = !IsGroundThere(MyTransform->position() - MyTransform->forward() * 2.5f);
        if (EnemyState == E_ALERT || EnemyState == E_MOVE_BACK) { if (flag || flag2) ActionDodge(a); }
        else if (EnemyState == E_MOVE_TO_PLAYER && (flag || flag2)) ActionDodge(a);
    }
}
void EnemyAI::ActionDodge(HumanActionIncommingAttack *a)
{
    float reset = V1 ? 0.0f : V2 ? 30.0f : V3 ? 10.0f : 20.0f;
    if ((V1 || V2) && ((EnemyState != E_ALERT && EnemyState != E_MOVE_BACK) ||
                       ((float)RandomRange(0, 100) >= DodgeChance && IsGroundThere(MyTransform->position() - MyTransform->forward() * 2)))) return;
    Vector3 p = MyTransform->position(), fw = MyTransform->forward(), rt = MyTransform->right();
    int num = RandomRange(0, 2);
    HumanActionDodge *d = new HumanActionDodge;
    if (num == 0 && IsGroundThere(p + rt * 1.5f + fw * 0.7f)) { d->DodgeType = E_DODGE_RIGHT; d->MoveTimer = 0.2f; }
    else if (num == 1 && IsGroundThere(p - rt * 1.5f + fw * 0.7f)) { d->DodgeType = E_DODGE_LEFT; d->MoveTimer = 0.2f; }
    else {
        if (num != 1 || !IsGroundThere(p - fw * (V3 ? 1.5f : 1.0f))) { DodgeChance = reset; return; }
        d->DodgeType = E_DODGE_BACK; d->MoveTimer = 0.15f;
    }
    d->DodgeTimer = a->HitTime + 0.1f;
    RequestAction(d);
    WaitTimer = NOW + (VB ? RandomRange(0.2f, 1.0f) : RandomRange(1.0f, 2.0f));
    DodgeChance = reset;
}
void EnemyAI::ActionCounterAttack(HumanActionIncommingAttack *a)
{
    /* EnemyController03 only (the boss has the code but never calls it) */
    if (m_CurrentAction) return;
    MyTransform->LookAt(a->Attacker->TransformProperty()->position());
    Vector3 p = MyTransform->position(), fw = MyTransform->forward(), rt = MyTransform->right();
    int num = RandomRange(0, 2);
    HumanActionCounterAttack *c = new HumanActionCounterAttack;
    c->Target = a->Attacker; c->DodgeTimer = a->HitTime + 0.1f; c->AttackTimer = 0.3f; c->ZanshinTimer = 0.2f; c->Damage = 15;
    if (num == 0 && IsGroundThere(p + rt * 1.5f + fw * 0.7f)) { c->Type = E_COUNTER_RIGHT; c->WaitTimer = 0.2f; }
    else if (num == 1 && IsGroundThere(p - rt * 1.5f + fw * 0.7f)) { c->Type = E_COUNTER_LEFT; c->WaitTimer = 0.4f; c->AttackTimer = 0.2f; }
    else if (IsGroundThere(p - fw)) { c->Type = E_COUNTER_BACK; c->WaitTimer = 0.2f; }
    else { c->SetFailed(); return; }
    RequestAction(c);
}
void EnemyAI::ActionAttack()
{
    HumanActionAttack *a = new HumanActionAttack;
    a->Target = Player; a->Phase = E_AP_FIRST;
    int n = RandomRange(0, 100);
    a->Type = n < 20 ? E_AT_FROM_LEFT_TO_RIGHT : n < 40 ? E_AT_FROM_RIGHT_TO_LEFT : E_AT_FORWARD;
    a->AnimAttackPhase = m_ControllerManager->AnimProperty()->Animset->GetFirstAttackPhase(a->Type);
    if (!a->AnimAttackPhase) a->AnimAttackPhase = m_ControllerManager->AnimProperty()->Animset->GetFirstAttackPhase(E_AT_FROM_RIGHT_TO_LEFT);
    RequestAction(a);
}
void EnemyAI::ReSpawn(Transform *)
{
    if (m_RequestedAction) m_RequestedAction->SetSuccess();
    m_RequestedAction = 0;
    if (m_CurrentAction) m_CurrentAction->SetSuccess();
    m_CurrentAction = 0;
    EnemyState = E_CALM;
    Player = 0;
    WaitTimer = NOW + (V3 || VB ? 2.0f : (float)RandomRange(1, 4));
    AttackChance = V2 ? 20.0f : 40.0f;
    DodgeChance = V1 ? 0.0f : V2 ? 60.0f : V3 ? 20.0f : 40.0f;
    if (V1) enabled = true;
    ActionStand();
}
bool EnemyAI::IsGroundThere(const Vector3 &pos)
{
    Vector3 o = pos; o.y = 0.5f;
    return Physics::Raycast(o, Vector3(0, -1, 0), 1);
}
void EnemyAI::PrepareForAttack(bool p) { m_ControllerManager->PreparingForAttack = p; }
bool EnemyAI::IsPlayerDangerousForMe()
{
    ControllersManager *pl = LevelData::GetInstance()->Player;
    if (pl->PlayerProperty()->AttackingTarget() == m_ControllerManager) return true;
    Vector3 rhs = MyTransform->position() - pl->TransformProperty()->position();
    if (rhs.sqrMagnitude() > 9) return false;
    rhs = rhs.normalized();
    if (Vector3::Dot(pl->TransformProperty()->forward(), rhs) < (V3 ? 0.7f : 0.8f)) return false;
    int mt = pl->MoveProperty()->MoveType;
    return mt == E_MT_ATTACK || mt == E_MT_COUNTER_ATTACK || (!V3 && mt == E_MT_DODGE);
}
bool EnemyAI::IsPlayerAttackingMe()
{
    ControllersManager *pl = LevelData::GetInstance()->Player;
    return Player && pl->PlayerProperty()->AttackingTarget() == m_ControllerManager;
}
void EnemyAI::StopSound() { if (Audio) Audio->Stop(); }
void EnemyAI::PlayAttackSound()
{
    if (SoundTimer > NOW || !Sounds || !Sounds->n || !Audio) return;
    Audio->clip = (*Sounds)[RandomRange(0, Sounds->n - 1)];
    Audio->Play();
    SoundTimer = NOW + 0.5f;
}
void EnemyAI::PlayCrumbleSound() { PlayAttackSound(); }
bool EnemyAI::Message(const char *name, void *arg)
{
    if (str_eq(name, "ReSpawn")) { ReSpawn((Transform *)arg); return true; }
    return false;
}

/* ---------------- DeadBody ---------------- */
void DeadBody::Awake()
{
    MyTransform = transform(); Anims = animation(); Audio = audio();
    anim_state(Anims, "death")->wrapMode = WrapMode_Once;
}
void DeadBody::Update()
{
    if (!Bouncing) return;
    AnimationState *st = anim_state(Anims, "death");
    if (st->time > 0.1f) {
        Bouncing = false;
        MoveTo(FinalPos);
        if (DecapType == E_HALFBODY) LevelData::GetInstance()->CreateBloodSlatter(MyTransform, 3, 3.5f);
    } else MoveTo(Mathfx::Sinerp(StartPos, FinalPos, st->time * 10));
}
void DeadBody::FixedUpdate()
{
    AnimationState *st = anim_state(Anims, "death");
    float n = st->length() > 0 ? st->time / st->length() : 1;
    LevelData *ld = LevelData::GetInstance();
    if (DecapType == E_BEHEADED) {
        if (n > 0.3f && !blood1) { blood1 = true; Transform *h = MyTransform->Find("head"); if (h) ld->CreateBloodSlatter(h, 1, 1.5f); }
        else if (n > 0.85f && !blood2) { Transform *h = MyTransform->Find("root/pater/rarm"); if (h) ld->CreateBloodSlatter(h, 2, 3); blood2 = true; }
    } else if (DecapType == E_SLICE) {
        if (n > 0.5f && !blood1) {
            blood1 = true;
            Transform *a = MyTransform->Find("root/lbody"), *b = MyTransform->Find("root/rbody");
            if (a) ld->CreateBloodSlatter(a, 2, 3);
            if (b) ld->CreateBloodSlatter(b, 2, 3);
        }
    }
    if (!Anims->IsPlaying("death")) enabled = false;
}
void DeadBody::ReSpawn(Transform *t)
{
    State = 0;
    MyTransform->setPosition(t->position());
    MyTransform->setRotation(t->rotation());
    Anims->Play("death");
    if (Audio) Audio->Play();
    blood1 = blood2 = false;
    enabled = true;   /* Unity keeps it disabled; FixedUpdate would stop the blood: the original relies on a new death playing */
}
void DeadBody::Bounce(bool b)
{
    if (b) { StartPos = MyTransform->position(); FinalPos = StartPos - MyTransform->forward() * 0.5f; }
    else if (DecapType == E_HALFBODY) LevelData::GetInstance()->CreateBloodSlatter(MyTransform, 3, 3.5f);
    Bouncing = b;
}
bool DeadBody::MoveTo(Vector3 p)
{
    p.y = 5;
    if (!Physics::Raycast(p, Vector3(0, -1, 0), 6)) return false;
    p.y = 0;
    MyTransform->setPosition(p);
    return true;
}
bool DeadBody::Message(const char *name, void *arg)
{
    if (str_eq(name, "ReSpawn")) { ReSpawn((Transform *)arg); return true; }
    if (str_eq(name, "Bounce")) { Bounce(*(bool *)arg); return true; }
    return false;
}
