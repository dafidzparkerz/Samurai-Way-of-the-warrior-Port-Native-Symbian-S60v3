/* PlayerController (touch replaced by keys), Input, CameraBehaviour, CameraTargetAttributes. */
#include "game.h"

/* ---------------- PlayerController ---------------- */
void PlayerController::Awake()
{
    m_ControllerManager = (ControllersManager *)GetComponent("ControllersManager");
    MoveData_ = ((AnimController *)GetComponent("AnimController"))->MovementData;
    CameraAttributes = (CameraTargetAttributes *)GetComponent("CameraTargetAttributes");
    MyTransform = transform();
    Audio = audio();
    SwordBloodSplashParent = new GameObject("SwordSplash");
    SwordBloodSplashParent->transform->parent = MyTransform; MyTransform->children.Add(SwordBloodSplashParent->transform);
    SwordBloodSplashParent->transform->localPosition = Vector3(0.5f, 0.05f, -0.3f);
    SwordBloodSplashParent->transform->setLocalEulerAngles(Vector3(0, 90, 0));
}
void PlayerController::Update()
{
    if (HitTimerCount < Time::timeSinceLevelLoad && HitsCount > 0) SetHitsCount(0);
    if (DodgeAttacker && DodgeAttacker->EnemyProperty() && DodgeAttacker->EnemyProperty()->GetEnemyState() != E_ATTACK_WARNING && DodgeAttacker->EnemyProperty()->GetEnemyState() != E_ATTACKING)
        DodgeAttacker = 0;
    LevelData *ld = LevelData::GetInstance();
    if (MoveData_->MoveType == E_MT_RUN) {
        if (StepTime < Time::timeSinceLevelLoad && ld) { Audio->PlayOneShot(ld->StepSound(), 0.5f); StepTime = Time::timeSinceLevelLoad + RandomRange(0.25f, 0.28f); }
    } else if (MoveData_->MoveType == E_MT_WALK && StepTime < Time::timeSinceLevelLoad && ld) {
        Audio->PlayOneShot(ld->StepSound(), 0.5f); StepTime = Time::timeSinceLevelLoad + RandomRange(0.4f, 0.43f);
    }
}
void PlayerController::LateUpdate()
{
    m_RequestedAction = 0;
    if (m_CurrentAction && !m_CurrentAction->IsActive()) {
        if (is(m_CurrentAction, AK_ATTACK) || is(m_CurrentAction, AK_COUNTER)) SetAttackingTarget(0);
        m_CurrentAction = 0;
    }
    if (!m_CurrentAction) {
        IdleTime -= Time::deltaTime;
        if (IdleTime <= 0) { ActionCheckEnemy(); IdleTime = RandomRange(1.5f, 3.0f); }
    } else IdleTime = RandomRange(1.5f, 3.0f);
}

/* Keys instead of the touch screen. The original: a tap on the ground walks there, a short swipe attacks
   (its direction picks the combo branch), a touch while an enemy prepares its blow sets up a counter. Here the
   d-pad walks, 4 / 5 (or the centre key) / 6 are the swipes right-to-left / forward / left-to-right. */
int g_continueFrame = -10;
int engine_can_continue(void) { return Time::frameCount - g_continueFrame <= 1; }

void PlayerController::PlayerInput()
{
    int attack = -1;
    if (key_hit(K_A)) attack = E_TC_RIGHT_TO_LEFT;
    else if (key_hit(K_C)) attack = E_TC_LEFT_TO_RIGHT;
    else if (key_hit(K_B) || key_hit(K_D) || key_hit(K_FIRE)) attack = E_TC_UP;
    if (!m_ControllerManager->HealthProperty()->IsAlive()) {
        /* the original waits for a tap; the phone shows which key continues */
        if (PersistentData::GetInstance()->GameType == E_SINGLEPLAYER && RespawnTime < Time::timeSinceLevelLoad && !(LevelData::GetInstance()->RestartTimer > 0))
            g_continueFrame = Time::frameCount;
        if ((attack >= 0 || key_hit(K_FIRE)) && PersistentData::GetInstance()->GameType == E_SINGLEPLAYER && RespawnTime < Time::timeSinceLevelLoad)
            LevelData::GetInstance()->RestartGame();
        return;
    }
    if (Stop || is(m_CurrentAction, AK_DAMAGE)) return;
    if (attack >= 0) {
        /* touch began: turn to the enemy; touch ended: attack unless a counter is being set up */
        if (!DodgeAttacker && !ActionPrepareForCounterAttack()) ActionAttack(attack);
        moving = false;
        return;
    }
    Vector3 d;
    if (key_down(K_UP)) d.z += 1;
    if (key_down(K_DOWN)) d.z -= 1;
    if (key_down(K_LEFT)) d.x -= 1;
    if (key_down(K_RIGHT)) d.x += 1;
    if (d.sqrMagnitude() > 0) {
        /* relative to the camera, which looks along +z */
        Camera *cam = Camera::main();
        if (cam) {
            Vector3 f = cam->transform()->forward(); f.y = 0;
            if (f.sqrMagnitude() > 1e-4f) {
                f = f.normalized(); Vector3 r(f.z, 0, -f.x);
                d = r * d.x + f * d.z;
            }
        }
        d = d.normalized();
        moveRepeat -= Time::deltaTime;
        bool changed = !moving;
        if (changed || moveRepeat <= 0) {
            Vector3 p = MyTransform->position();
            bool ok = false;
            for (float dist = 3.0f; dist >= 0.75f && !ok; dist *= 0.5f) ok = ActionMoveTo(p + d * dist);
            moveRepeat = 0.15f;
            moving = ok;
        }
    } else if (moving) {
        moving = false;
        if (is(m_CurrentAction, AK_MOVE)) ActionStand();
    }
}
void PlayerController::RequestAction(HumanAction *a)
{
    if (DodgeAttacker) {
        if (is(a, AK_COUNTER) || is(a, AK_DODGE) || is(a, AK_INCOMMING)) m_ControllerManager->AddAction(a);
        else a->SetFailed();
    } else if (is(m_CurrentAction, AK_ATTACK) && !is(a, AK_ATTACK) && !is(a, AK_WEAPON_OFF) && !is(a, AK_WEAPON_ON)) a->SetFailed();
    else if (is(m_CurrentAction, AK_DAMAGE) || is(m_CurrentAction, AK_DEATH)) a->SetFailed();
    else if (is(m_CurrentAction, AK_COUNTER)) a->SetFailed();
    else if (is(a, AK_LOOKAT)) m_ControllerManager->AddAction(a);
    else if (m_RequestedAction && !is(a, AK_WEAPON_OFF) && !is(a, AK_WEAPON_ON)) a->SetFailed();
    else { m_RequestedAction = a; m_ControllerManager->AddAction(a); }
}
void PlayerController::DoAction(HumanAction *a)
{
    if (a->IsFailed() || is(a, AK_LOOKAT)) return;
    if (is(a, AK_DAMAGE)) {
        if (((HumanActionDamage *)a)->Attacker == DodgeAttacker) DodgeAttacker = 0;
        SetHitsCount(0);
        CameraAttributes->InjuryShake();
    }
    if (is(a, AK_DEATH)) { RespawnTime = Time::timeSinceLevelLoad + 3.5f; SetHitsCount(0); Invoke("PlayDeathSound", 1.3f); }
    if (is(a, AK_WEAPON_OFF)) { Invoke("CreateSwordBlood", 0.6f); Audio->PlayOneShot(LevelData::GetInstance()->SwordSwish); }
    if (is(a, AK_INCOMMING)) {
        HumanActionIncommingAttack *ia = (HumanActionIncommingAttack *)a;
        if (ia->Attacker == DodgeAttacker) { ActionCounterAttack(ia); DodgeAttacker = 0; }
        ia->SetSuccess();
        return;
    }
    if (is(a, AK_ATTACK)) { if (((HumanActionAttack *)a)->Phase != E_AP_THIRD) PlayShortKya(); }
    else if (is(a, AK_COUNTER)) PlayShortKya();
    m_CurrentAction = a;
}
void PlayerController::OnTriggerEnter(Collider *) { CurrentGameZone = LevelData::GetInstance()->CurrentGameZone(); }
void PlayerController::ActionStand() { RequestAction(new HumanActionStand); }
bool PlayerController::ActionMoveTo(const Vector3 &point)
{
    /* the original raycast the touch point onto the ground colliders */
    RaycastHit hit;
    if (!Physics::Raycast(Vector3(point.x, 5, point.z), Vector3(0, -1, 0), hit, 10)) return false;
    HumanActionLookAt *l = new HumanActionLookAt; l->Position = hit.point;
    RequestAction(l);
    HumanActionMove *m = new HumanActionMove;
    m->MoveType = E_MV_FORWARD; m->FinalPosition = hit.point;
    m->Motion = MoveData_->WeaponOn ? E_M_RUN : E_M_AUTO;
    RequestAction(m);
    return !m->IsFailed();
}
void PlayerController::ShowWeapon() { RequestAction(new HumanActionWeaponOn); }
void PlayerController::hideWeapon()
{
    if (MoveData_->WeaponOn && (!CurrentGameZone || !CurrentGameZone->IsActive())) RequestAction(new HumanActionWeaponOff);
}
void PlayerController::CreateSwordBlood() { LevelData::GetInstance()->CreateSwordBlood(SwordBloodSplashParent); }
void PlayerController::ActionCheckEnemy()
{
    if (!m_ControllerManager->MoveProperty()->WeaponOn || !CurrentGameZone) return;
    ControllersManager *e = CurrentGameZone->GetNearestEnemy(MyTransform->position(), 6, true);
    if (!e) return;
    HumanActionLookAt *l = new HumanActionLookAt; l->Position = e->TransformProperty()->position();
    RequestAction(l);
}
void PlayerController::ActionCounterAttack(HumanActionIncommingAttack *action)
{
    if (m_CurrentAction) DodgeAttacker = 0;
    MyTransform->LookAt(action->Attacker->TransformProperty()->position());
    int num = RandomRange(0, 2);
    HumanActionCounterAttack *c = new HumanActionCounterAttack;
    if (num == 0 && IsGroundThere(MyTransform->position() + MyTransform->right() * 1.5f)) c->Type = E_COUNTER_RIGHT;
    else if (num == 1 && IsGroundThere(MyTransform->position() - MyTransform->right() * 1.5f)) c->Type = E_COUNTER_LEFT;
    else c->Type = E_COUNTER_BACK;
    c->Target = action->Attacker; c->DodgeTimer = action->HitTime + 0.1f; c->WaitTimer = 0.1f; c->AttackTimer = 0.3f; c->ZanshinTimer = 0.2f; c->Damage = 35;
    RequestAction(c);
}
bool PlayerController::ActionPrepareForCounterAttack()
{
    if (!CurrentGameZone || is(m_CurrentAction, AK_ATTACK) || is(m_CurrentAction, AK_COUNTER)) return false;
    ControllersManager *e = CurrentGameZone->GetNearestPreparingEnemy(MyTransform->position(), 2.5f);
    if (!e) return false;
    DodgeAttacker = e;
    return true;
}
void PlayerController::ActionAttack(int command)
{
    if (DodgeAttacker) return;
    HumanActionAttack *cur = is(m_CurrentAction, AK_ATTACK) ? (HumanActionAttack *)(HumanAction *)m_CurrentAction : 0;
    if (cur && cur->Phase == E_AP_THIRD) return;
    HumanActionAttack *a = new HumanActionAttack;
    a->Target = CurrentGameZone ? CurrentGameZone->GetNearestEnemyToPlayer(3) : 0;
    a->Type = command == E_TC_LEFT_TO_RIGHT ? E_AT_FROM_LEFT_TO_RIGHT : command == E_TC_RIGHT_TO_LEFT ? E_AT_FROM_RIGHT_TO_LEFT : E_AT_FORWARD;
    SetupAnims *set = m_ControllerManager->AnimProperty()->Animset;
    if (!cur) { a->Phase = E_AP_FIRST; a->AnimAttackPhase = set->GetFirstAttackPhase(a->Type); }
    else if (cur->Phase == E_AP_FIRST) { a->Phase = E_AP_SECOND; a->AnimAttackPhase = set->GetNextAttackPhase(cur->AnimAttackPhase, a->Type); }
    else if (cur->Phase == E_AP_SECOND) { a->Phase = E_AP_THIRD; a->AnimAttackPhase = set->GetNextAttackPhase(cur->AnimAttackPhase, a->Type); }
    else { a->Phase = E_AP_FIRST; a->AnimAttackPhase = set->GetFirstAttackPhase(a->Type); }
    PersistentData *pd = PersistentData::GetInstance();
    if (a->AnimAttackPhase && (pd->GameType != E_SINGLEPLAYER || a->AnimAttackPhase->MinExperience <= pd->Experience())) RequestAction(a);
}
void PlayerController::ReSpawn(Transform *t)
{
    if (m_RequestedAction) m_RequestedAction->SetSuccess();
    m_RequestedAction = 0;
    if (m_CurrentAction) m_CurrentAction->SetSuccess();
    m_CurrentAction = 0;
    Stop = false; CurrentGameZone = 0;
    Camera *cam = Camera::main();
    if (cam) { cam->transform()->setRotation(t->rotation()); cam->transform()->setPosition(t->position()); }
    DodgeAttacker = 0; SetAttackingTarget(0);
    IdleTime = 0; HitTimerCount = 0;
    SetHitsCount(0);
    ActionStand();
    PersistentData::GetInstance()->LoadSinglePlayer();
    HudManager::GetInstance()->ShowMessage(E_MSG_NONE);
    moving = false;
}
bool PlayerController::IsGroundThere(const Vector3 &pos)
{
    Vector3 o = pos; o.y = 0.5f;
    return Physics::Raycast(o, Vector3(0, -1, 0), 1);
}
void PlayerController::TargetKilled(ControllersManager *target, int decap)
{
    if (DodgeAttacker == target) DodgeAttacker = 0;
    float num = target->Experience * (1 + HitsCount * 0.025f);
    if (decap != E_NONE) num *= 1.5f;
    PersistentData *pd = PersistentData::GetInstance();
    pd->SetExperience(pd->Experience() + (int)num);
}
void PlayerController::TargetHit(ControllersManager *target)
{
    if (DodgeAttacker == target) DodgeAttacker = 0;
    SetHitsCount(HitsCount + 1);
    HitTimerCount = Time::timeSinceLevelLoad + 5;
}
void PlayerController::TargetAttacking(HumanActionAttack *action) { if (action->Phase == E_AP_THIRD) CameraAttributes->ComboShake(); }
void PlayerController::SetHitsCount(int n) { HitsCount = n; if (HudManager::GetInstance()) HudManager::GetInstance()->SetHitsCount(HitsCount); }
void PlayerController::PlayFinalComboKya() { if (AttackKya.n) Audio->PlayOneShot(AttackKya[RandomRange(0, AttackKya.n)]); }
void PlayerController::PlayShortKya() { if (RandomRange(0, 100) >= 40 && AttackShortKya.n) Audio->PlayOneShot(AttackShortKya[RandomRange(0, AttackShortKya.n)]); }
void PlayerController::PlayHealingSound() { Audio->PlayOneShot(HealingSound); }
void PlayerController::PlayDeathSound() { Audio->PlayOneShot(DeathSound); HudManager::GetInstance()->ShowMessage(E_MSG_DEATH); }
void PlayerController::StopMove(bool stop)
{
    if (stop) {
        if (m_RequestedAction) m_RequestedAction->SetSuccess();
        m_RequestedAction = 0;
        if (m_CurrentAction) m_CurrentAction->SetSuccess();
        m_CurrentAction = 0;
        m_ControllerManager->AddAction(new HumanActionStand);
        HideWeapon(0.5f);
    }
    Stop = stop;
}
bool PlayerController::Message(const char *name, void *arg)
{
    if (str_eq(name, "ReSpawn")) { ReSpawn((Transform *)arg); return true; }
    if (str_eq(name, "PlayerInput")) { PlayerInput(); return true; }
    if (str_eq(name, "hideWeapon")) { hideWeapon(); return true; }
    if (str_eq(name, "CreateSwordBlood")) { CreateSwordBlood(); return true; }
    if (str_eq(name, "PlayDeathSound")) { PlayDeathSound(); return true; }
    return false;
}

/* ---------------- Input ---------------- */
void Input::Update()
{
    PersistentData *pd = PersistentData::GetInstance();
    if (pd && pd->GameState == E_INGAME_MENU) return;
    for (int i = 0; i < Recievers.n; i++) if (alive(Recievers[i])) Recievers[i]->SendMessage("PlayerInput", 0);
}

/* ---------------- CameraTargetAttributes ---------------- */
CameraTargetAttributes::CameraTargetAttributes() : InjuryShakePositon(0), ComboShakePositon(0), Player(0)
{
    HeightType = 0; currentHeightOffset = 0; DistanceModifier = 1; VelocityLookAhead = 0.15f; MaxLookAhead = Vector2(3, 3); HieghtSpeed = 1;
    startingShakeDistance = 0.8f; decreasePercentage = 0.5f; shakeSpeed = 55; numberOfShakes = 3; MinTimeScale = 0.5f; MinCameraPosition = 1; ComboShakeSpeed = 1;
}
void CameraTargetAttributes::Awake() { Player = (PlayerController *)GetComponent("PlayerController"); }
void CameraTargetAttributes::Start() { if (HeightOffset.n) currentHeightOffset = HeightOffset[0]; }
void CameraTargetAttributes::Update()
{
    if (HeightType < 0 || HeightType >= HeightOffset.n) return;
    float t = HeightOffset[HeightType];
    if (currentHeightOffset > t) { currentHeightOffset -= HieghtSpeed * Time::deltaTime; if (currentHeightOffset < t) currentHeightOffset = t; }
    else if (currentHeightOffset < t) { currentHeightOffset += HieghtSpeed * Time::deltaTime; if (currentHeightOffset > t) currentHeightOffset = t; }
}
/* the slow motion and camera dip of the third blow of a combo */
struct FinalComboShake : Coroutine {
    CameraTargetAttributes *t; float progress, scale; bool playSound;
    bool MoveNext()
    {
        CO_BEGIN
        progress = 0; playSound = true;
        while (!(progress >= 2)) {
            progress += Time::deltaTime * t->ComboShakeSpeed / (Time::timeScale > 0 ? Time::timeScale : 1);
            scale = Mathfx::Sinerp(1, t->MinTimeScale, progress);
            Time::timeScale = scale;
            t->ComboShakePositon = Mathfx::Sinerp(0, t->MinCameraPosition, progress);
            if (progress > 0.8f && playSound) { if (t->Player) t->Player->PlayFinalComboKya(); playSound = false; }
            CO_FRAME();
        }
        t->ComboShakePositon = 0;
        Time::timeScale = 1;
        CO_END
    }
};
void CameraTargetAttributes::ComboShake() { FinalComboShake *c = new FinalComboShake; c->t = this; StartCoroutine(c); }
bool CameraTargetAttributes::Message(const char *name, void *)
{
    if (str_eq(name, "ReSpawn")) { HeightType = 0; if (HeightOffset.n) currentHeightOffset = HeightOffset[0]; return true; }
    return false;
}

/* ---------------- CameraBehaviour ---------------- */
void CameraBehaviour::Start()
{
    TargetTransform = Target->transform;
    CameraTransform = transform();
    TargetMoveData = ((AnimController *)Target->GetComponent("AnimController"))->MovementData;
    TargetAttributes = (CameraTargetAttributes *)Target->GetComponent("CameraTargetAttributes");
}
void CameraBehaviour::LateUpdate()
{
    if (!TargetTransform) return;
    Vector3 goal = GetGoalPosition();
    float k = TargetMoveData->MoveType == E_MT_ATTACK ? Springiness : Springiness * 2;
    CameraTransform->setPosition(Vector3::Lerp(CameraTransform->position(), goal, Time::deltaTime * k));
    CameraTransform->LookAt(TargetTransform->position() + Vector3(0, 0, 2));
}
Vector3 CameraBehaviour::GetGoalPosition()
{
    if (!alive(Target)) return CameraTransform->position();
    float h = TargetAttributes->CurrentHeightOffset(), m = TargetAttributes->DistanceModifier;
    return TargetTransform->position() + Vector3(0, h, -Distance * m);
}
