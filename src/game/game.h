/* The game scripts of Samurai: Way of the Warrior, translated from the C# of the iPhone version.
   Class and member names follow the original so the two can be read side by side. */
#ifndef GAME_H
#define GAME_H
#include "../engine.h"
#include "../pak.h"
#include "../render.h"

struct SetupAnims; struct ControllersManager; struct AnimController; struct HealthController; struct PlayerController;
struct EnemyInterface; struct GameZone; struct GameZoneSP; struct GameZoneDojo; struct SpawnPoint; struct SpawnPointEnemy;
struct SpawnPointPlayer; struct SpriteManager; struct SpriteUI; struct Sprite; struct CameraTargetAttributes;
struct LevelData; struct HudManager;
#include "gen_fields.h"

/* small helpers */
bool script_is(const char *script, const char *type);   /* gen_load.cpp */
inline int RandomRange(int a, int b) { return Random::Range(a, b); }          /* max excluded */
inline float RandomRange(float a, float b) { return Random::Range(a, b); }
AnimationState *anim_state(Animation *a, const char *name);                    /* never 0 */
namespace Mathfx {
    inline float Hermite(float s, float e, float v) { return Mathf::Lerp(s, e, v * v * (3 - 2 * v)); }
    inline Vector3 Hermite(const Vector3 &s, const Vector3 &e, float v) { return Vector3(Hermite(s.x, e.x, v), Hermite(s.y, e.y, v), Hermite(s.z, e.z, v)); }
    inline float Sinerp(float s, float e, float v) { return Mathf::Lerp(s, e, Mathf::Sin(v * PI_F * 0.5f)); }
    inline Vector3 Sinerp(const Vector3 &s, const Vector3 &e, float v) { return Vector3(Sinerp(s.x, e.x, v), Sinerp(s.y, e.y, v), Sinerp(s.z, e.z, v)); }
}

/* ---------------- enums ---------------- */
enum E_AttackPhase { E_AP_NOTSET = -1, E_AP_FIRST, E_AP_SECOND, E_AP_THIRD, E_AP_MAX };
enum E_AttackType { E_AT_NOTSET = -1, E_AT_FROM_RIGHT_TO_LEFT, E_AT_FROM_LEFT_TO_RIGHT, E_AT_FORWARD, E_AT_MAX };
enum E_DecapType { E_NONE = -1, E_BEHEADED, E_HALFBODY, E_HALFBODY_2, E_SLICE, E_DECAP_MAX };
enum E_MoveType { E_MT_STAND, E_MT_WALK, E_MT_RUN, E_MT_RUN_TO_ATTACK, E_MT_ATTACK, E_MT_ZANSHIN, E_MT_DODGE, E_MT_COUNTER_ATTACK, E_MT_INJURY, E_MT_DEAD };
enum E_EnemyState { E_CALM, E_ALERT, E_MOVE_TO_PLAYER, E_MOVE_LEFT, E_MOVE_RIGHT, E_MOVE_BACK, E_DODGE, E_ATTACK_WARNING, E_ATTACKING, E_ZANSHIN, E_INJURY, E_DEATH, E_COUNTER_ATTACK };
enum E_HumanType { E_HT_NONE, E_ENEMY_01_LOW, E_ENEMY_01_MIDDLE, E_ENEMY_01_HIGH, E_FREE1, E_FREE2, E_FREE3, E_ENEMY_02_LOW, E_ENEMY_02_HIGH,
                   E_ENEMY_03_LOW, E_ENEMY_03_MIDDLE, E_ENEMY_03_HIGH, E_FREE4, E_FREE5, E_FREE6, E_BOSS_01, E_BOSS_02, E_BOSS_HATORO };
enum E_GameState { E_MAIN_MENU, E_INGAME_MENU, E_GAME };
enum E_GameType { E_SINGLEPLAYER, E_DOJO, E_TUTORIAL };
enum E_HeightType { E_CALM_H, E_ENEMIES_ARE_FAR, E_ENEMIES_ARE_NEAR };
enum E_HudMessageType { E_MSG_NONE, E_MSG_DEATH, E_MSG_DOJO_START, E_MSG_AREA_CLEAR, E_MSG_GO, E_MSG_NEW_COMBO };
enum E_TouchCommandType { E_TC_UNKNOWN, E_TC_TAP, E_TC_LEFT_TO_RIGHT, E_TC_RIGHT_TO_LEFT, E_TC_UP, E_TC_DOWN };

/* ---------------- actions ----------------
   C# leaves them to the garbage collector; here they are counted: holders keep a Ref, and the ones nobody
   holds are freed at the end of the frame (they all live in one list). */
enum ActionKind { AK_ATTACK, AK_COUNTER, AK_DAMAGE, AK_DEATH, AK_DODGE, AK_INCOMMING, AK_LOOKAT, AK_MOVE, AK_ROTATE, AK_STAND, AK_WEAPON_OFF, AK_WEAPON_ON };
enum ActionState { AS_ACTIVE, AS_SUCCESS, AS_FAILED };
struct HumanAction {
    int kind, Status, refs;
    explicit HumanAction(int k);
    virtual ~HumanAction() {}
    bool IsActive() const { return Status == AS_ACTIVE; }
    bool IsFailed() const { return Status == AS_FAILED; }
    bool IsSuccess() const { return Status == AS_SUCCESS; }
    void SetSuccess() { Status = AS_SUCCESS; }
    void SetFailed() { Status = AS_FAILED; }
};
inline bool is(const HumanAction *a, int k) { return a && a->kind == k; }
void actions_sweep(void);
template <class T> struct Ref {
    T *p;
    Ref() : p(0) {}
    Ref(T *x) : p(x) { if (p) p->refs++; }
    Ref(const Ref &o) : p(o.p) { if (p) p->refs++; }
    ~Ref() { if (p) p->refs--; }
    Ref &operator=(T *x) { if (x) x->refs++; if (p) p->refs--; p = x; return *this; }
    Ref &operator=(const Ref &o) { return *this = o.p; }
    T *operator->() const { return p; }
    operator T *() const { return p; }
};
struct ActList {                          /* ArrayList of actions */
    List<HumanAction *> l;
    void Add(HumanAction *a) { a->refs++; l.Add(a); }
    void RemoveAt(int i) { l[i]->refs--; l.RemoveAt(i); }
    void Clear() { for (int i = 0; i < l.n; i++) l[i]->refs--; l.Clear(); }
    int Count() const { return l.n; }
    HumanAction *operator[](int i) const { return l.d[i]; }
};

struct AttackPhase {                      /* SetupAnims.AttackPhase */
    const char *Anim; AttackPhase *NextAttacks[3]; float Damage, AttackEndTime, ZanshinEndTime, HitTime;
    int DecapType; bool MoveThroughWhileDecap; float HitAngle; bool BigHit; int MinExperience;
};

struct HumanActionAttack : HumanAction {
    ControllersManager *Target; bool Hit; int Phase, Type, DecapType; AttackPhase *AnimAttackPhase;
    HumanActionAttack() : HumanAction(AK_ATTACK), Target(0), Hit(false), Phase(E_AP_NOTSET), Type(E_AT_NOTSET), DecapType(E_NONE), AnimAttackPhase(0) {}
};
enum { E_COUNTER_NONE, E_COUNTER_BACK, E_COUNTER_RIGHT, E_COUNTER_LEFT };
struct HumanActionCounterAttack : HumanAction {
    int Type; ControllersManager *Target; float DodgeTimer, WaitTimer, AttackTimer, ZanshinTimer; bool Bounce; int DecapType; float Damage; bool Hit, BigHit;
    HumanActionCounterAttack() : HumanAction(AK_COUNTER), Type(0), Target(0), DodgeTimer(0.2f), WaitTimer(0.1f), AttackTimer(0.2f), ZanshinTimer(0.2f), Bounce(false), DecapType(E_NONE), Damage(0), Hit(false), BigHit(false) {}
};
struct HumanActionDamage : HumanAction { ControllersManager *Attacker; float Damage; bool FromBehind, BigHit; HumanActionDamage() : HumanAction(AK_DAMAGE), Attacker(0), Damage(0), FromBehind(false), BigHit(false) {} };
struct HumanActionDeath : HumanAction { ControllersManager *Attacker; float Damage; bool Bounce; int DecapType; HumanActionDeath() : HumanAction(AK_DEATH), Attacker(0), Damage(0), Bounce(false), DecapType(E_BEHEADED) {} };
enum { E_DODGE_NONE, E_DODGE_BACK, E_DODGE_RIGHT, E_DODGE_LEFT };
struct HumanActionDodge : HumanAction { int DodgeType; float MoveTimer, DodgeTimer; HumanActionDodge() : HumanAction(AK_DODGE), DodgeType(0), MoveTimer(0.2f), DodgeTimer(0.5f) {} };
struct HumanActionIncommingAttack : HumanAction { ControllersManager *Attacker; float HitTime; HumanActionIncommingAttack() : HumanAction(AK_INCOMMING), Attacker(0), HitTime(0) {} };
struct HumanActionLookAt : HumanAction { Vector3 Position; HumanActionLookAt() : HumanAction(AK_LOOKAT) {} };
enum { E_MV_FORWARD, E_MV_BACKWARD, E_STRAFE_LEFT, E_STRAFE_RIGHT };
enum { E_M_AUTO, E_M_WALK, E_M_RUN };
struct HumanActionMove : HumanAction { Vector3 FinalPosition; int MoveType, Motion; HumanActionMove() : HumanAction(AK_MOVE), MoveType(0), Motion(0) {} };
struct HumanActionStand : HumanAction { int IdleType; HumanActionStand() : HumanAction(AK_STAND), IdleType(0) {} };
struct HumanActionWeaponOn : HumanAction { HumanActionWeaponOn() : HumanAction(AK_WEAPON_ON) {} };
struct HumanActionWeaponOff : HumanAction { HumanActionWeaponOff() : HumanAction(AK_WEAPON_OFF) {} };

/* ---------------- serialized helper classes ---------------- */
struct AnimController_MoveData { FIELDS_AnimController_MoveData
    bool IsAttacking() const { return MoveType == E_MT_ATTACK || MoveType == E_MT_COUNTER_ATTACK || MoveType == E_MT_RUN_TO_ATTACK; } };
typedef AnimController_MoveData MoveData;
struct BossController01_SpecialDeathTypes { FIELDS_BossController01_SpecialDeathTypes };
struct EnemyController_SpecialDeathTypes { FIELDS_EnemyController_SpecialDeathTypes };
struct EnemyController02_SpecialDeathTypes { FIELDS_EnemyController02_SpecialDeathTypes };
struct EnemyController03_SpecialDeathTypes { FIELDS_EnemyController03_SpecialDeathTypes };
struct GameZoneDojo_EnemyInfo { FIELDS_GameZoneDojo_EnemyInfo };
struct GameZoneDojo_RoundInfo { FIELDS_GameZoneDojo_RoundInfo };
struct LevelData_HumanCache { FIELDS_LevelData_HumanCache
    List<GameObject *> Cache;
    void Init();
    GameObject *Get();
    bool Return(GameObject *enemy);
};
struct LevelData_DeathBodyCache_DeathBodiesObjects { FIELDS_LevelData_DeathBodyCache_DeathBodiesObjects List<GameObject *> Objects; };
struct LevelData_DeathBodyCache_DeathBodies { FIELDS_LevelData_DeathBodyCache_DeathBodies };
struct LevelData_DeathBodyCache { FIELDS_LevelData_DeathBodyCache
    void Init();
    GameObject *Get(int bodyType, int decapType, Transform *t);
    bool Return(GameObject *body);
};

/* ---------------- animation set-up ---------------- */
struct SetupAnims : MonoBehaviour { FIELDS_SetupAnims
    AttackPhase *InitAttacks[3];
    List<AttackPhase *> owned;
    SetupAnims() { InitAttacks[0] = InitAttacks[1] = InitAttacks[2] = 0; }
    ~SetupAnims();
    void LoadFields(FieldReader &r);
    AttackPhase *Phase(const char *anim, float damage, float hitTime, float attackEnd, float zanshinEnd, int decap, bool through, float angle, bool big = false, int minExp = 0);
    const char *CounterAttackLeftAnim();
    const char *CounterAttackRightAnim();
    const char *CounterAttackBackAnim();
    AttackPhase *GetFirstAttackPhase(int type) { return type >= 0 && type < 3 ? InitAttacks[type] : 0; }
    AttackPhase *GetNextAttackPhase(AttackPhase *parent, int type) { return parent && type >= 0 && type < 3 ? parent->NextAttacks[type] : 0; }
    void SetupEnemyAnims(const char **attacks, int nattacks, bool counters, int swordLayer, int deathWrap);
};
struct SetupAnimsPlayer : SetupAnims { FIELDS_SetupAnimsPlayer void LoadFields(FieldReader &r); void Awake(); void Start(); };
struct SetupAnimsEnemy : SetupAnims { FIELDS_SetupAnimsEnemy void LoadFields(FieldReader &r); void Awake(); void Start(); };
struct SetupAnimsEnemy2_01 : SetupAnims { FIELDS_SetupAnimsEnemy2_01 void LoadFields(FieldReader &r); void Awake(); void Start(); };
struct SetupAnimsEnemy3_01 : SetupAnims { FIELDS_SetupAnimsEnemy3_01 void LoadFields(FieldReader &r); void Awake(); void Start(); };
struct SetupAnimsBoss01 : SetupAnims { FIELDS_SetupAnimsBoss01 void LoadFields(FieldReader &r); void Awake(); void Start(); };
struct SetupAnimsBoss02 : SetupAnims { FIELDS_SetupAnimsBoss02 void LoadFields(FieldReader &r); void Awake(); void Start(); };
struct SetupAnimsBoss03 : SetupAnims { FIELDS_SetupAnimsBoss03 void LoadFields(FieldReader &r); void Awake(); void Start(); };

/* ---------------- controllers ---------------- */
struct ControllerInterface : MonoBehaviour { FIELDS_ControllerInterface
    void LoadFields(FieldReader &r);
    virtual void DoAction(HumanAction *action) = 0;
    virtual void ReSpawn(Transform *spawnTransform) = 0;
    virtual void TargetKilled(ControllersManager *, int) {}
    virtual void TargetHit(ControllersManager *) {}
};

struct AnimState {
    AnimController *Controller; bool Finished; Transform *OwnerTransform;
    explicit AnimState(AnimController *c);
    virtual ~AnimState() {}
    virtual int Kind() const = 0;
    virtual void OnActivate() {}
    virtual void OnDeactivate() {}
    virtual void Release() {}
    virtual void NewAction(HumanAction *) {}
    virtual void Update() {}
    bool IsFinished() const { return Finished; }
    void SetFinished(bool f) { Finished = f; }
    AnimController *GetAnimController() const { return Controller; }
    bool Move(const Vector3 &dir, float distance);
    bool MoveTo(Vector3 finalPos);
    bool IsGroundThere(const Vector3 &pos);
};
enum { ST_IDLE, ST_MOVE, ST_ATTACK, ST_COUNTER, ST_DODGE, ST_INJURY, ST_DEATH, ST_ROTATE };

struct AnimController : ControllerInterface { FIELDS_AnimController
    AnimState *CurrentAnimState, *NextAnimState, *Rotator;
    Transform *OwnerTransform, *RootTransform; Animation *Anims;
    AnimState *StateMove, *StateIdle, *StateAttack, *StateInjury, *StateDeath, *StateDodge, *StateCounterAttack;
    ControllersManager *CM; Vector3 RootPosition;
    AnimController() : CurrentAnimState(0), NextAnimState(0), Rotator(0), OwnerTransform(0), RootTransform(0), Anims(0), StateMove(0), StateIdle(0), StateAttack(0), StateInjury(0), StateDeath(0), StateDodge(0), StateCounterAttack(0), CM(0) { MovementData = 0; Animset = 0; }
    ~AnimController();
    void LoadFields(FieldReader &r);
    Animation *GetAnimations() { return Anims; }
    void Awake(); void Start(); void Update(); void LateUpdate();
    void DoAction(HumanAction *action);
    void ReSpawn(Transform *t);
    bool Message(const char *name, void *arg);
    void Switch(AnimState *s, HumanAction *action, bool sameAllowed);
};

struct HealthController : ControllerInterface { FIELDS_HealthController
    ControllersManager *m_ControllerManager; float health;
    HealthController() : m_ControllerManager(0), health(100) { InitHealth = 100; }
    void LoadFields(FieldReader &r);
    float Health() const { return health; }
    void SetHealth(float v);
    void Awake();
    void DoAction(HumanAction *action);
    bool IsAlive() const { return health > 0; }
    void ReSpawn(Transform *) { SetHealth(InitHealth); }
    void HealToFullHealth();
    bool Message(const char *name, void *arg);
};

struct ControllersManager : MonoBehaviour { FIELDS_ControllersManager
    PlayerController *m_PlayerController; AnimController *m_AnimController; HealthController *m_HealthController;
    GameObject *_GameObject; Renderer *m_Renderer; MoveData *m_MovementData; Transform *m_Transform; AudioSource *m_Audio;
    GameZone *m_GameZone; ActList m_Actions;
    ControllersManager() : m_PlayerController(0), m_AnimController(0), m_HealthController(0), _GameObject(0), m_Renderer(0), m_MovementData(0), m_Transform(0), m_Audio(0), m_GameZone(0), PreparingForAttack(false) { m_EnemyController = 0; Experience = 100; }
    void LoadFields(FieldReader &r);
    Renderer *RendererProperty() { return m_Renderer; }
    PlayerController *PlayerProperty() { return m_PlayerController; }
    EnemyInterface *EnemyProperty() { return m_EnemyController; }
    AnimController *AnimProperty() { return m_AnimController; }
    HealthController *HealthProperty() { return m_HealthController; }
    MoveData *MoveProperty() { return m_MovementData; }
    Transform *TransformProperty() { return m_Transform; }
    AudioSource *AudioProperty() { return m_Audio; }
    GameObject *GameObjectProperty() { return _GameObject; }
    bool PreparingForAttack;
    void Awake(); void Start(); void LateUpdate();
    void AddAction(HumanAction *a) { m_Actions.Add(a); }
    void ProcessActions();
    Coroutine *IncommingAttack(ControllersManager *attacker, float hitTime);
    void RecvDamage(ControllersManager *attacker, float damage, int decap, bool moveBack, bool bigHit);
    void TargetKilled(ControllersManager *target, int decap);
    void TargetHit(ControllersManager *target);
    void TargetAttacking(HumanActionAttack *action);
    void Reset() {}
    bool Message(const char *name, void *arg);
};

struct PlayerController : ControllerInterface { FIELDS_PlayerController
    ControllersManager *m_ControllerManager; Ref<HumanAction> m_RequestedAction, m_CurrentAction;
    GameZone *CurrentGameZone; MoveData *MoveData_; Transform *MyTransform; ControllersManager *DodgeAttacker, *_AttackTarget;
    AudioSource *Audio; CameraTargetAttributes *CameraAttributes; GameObject *SwordBloodSplashParent;
    float RespawnTime, IdleTime, StepTime; int HitsCount; float HitTimerCount; bool Stop;
    float moveRepeat; bool moving;        /* key movement */
    PlayerController() : m_ControllerManager(0), CurrentGameZone(0), MoveData_(0), MyTransform(0), DodgeAttacker(0), _AttackTarget(0), Audio(0), CameraAttributes(0), SwordBloodSplashParent(0),
        RespawnTime(0), IdleTime(0), StepTime(0), HitsCount(0), HitTimerCount(0), Stop(false), moveRepeat(0), moving(false) { DeathSound = HealingSound = 0; }
    void LoadFields(FieldReader &r);
    ControllersManager *AttackingTarget() const { return _AttackTarget; }
    void SetAttackingTarget(ControllersManager *t) { _AttackTarget = t; }
    int CurrentHitsCount() const { return HitsCount; }
    void Awake(); void Update(); void LateUpdate();
    void PlayerInput();
    void RequestAction(HumanAction *action);
    void DoAction(HumanAction *action);
    void OnTriggerEnter(Collider *other);
    void ActionStand();
    bool ActionMoveTo(const Vector3 &point);
    void ShowWeapon();
    void HideWeapon(float delay) { Invoke("hideWeapon", delay); }
    void hideWeapon();
    void CreateSwordBlood();
    void ActionCheckEnemy();
    void ActionCounterAttack(HumanActionIncommingAttack *action);
    bool ActionPrepareForCounterAttack();
    void ActionAttack(int command);
    void ReSpawn(Transform *t);
    bool IsGroundThere(const Vector3 &pos);
    HumanAction *GetCurrentAction() { return m_CurrentAction; }
    void TargetKilled(ControllersManager *target, int decap);
    void TargetHit(ControllersManager *target);
    void TargetAttacking(HumanActionAttack *action);
    void SetDojo(GameZone *zone) { CurrentGameZone = zone; }
    void SetHitsCount(int n);
    void PlayFinalComboKya(); void PlayShortKya(); void PlayHealingSound(); void PlayDeathSound();
    void StopMove(bool stop);
    bool Message(const char *name, void *arg);
};

struct EnemyInterface : ControllerInterface { FIELDS_EnemyInterface
    int EnemyState;
    EnemyInterface() : EnemyState(E_CALM) { DeathBodyType = 0; CriticalHitsAllowed = true; CritticalHitModifier = 1; }
    void LoadFields(FieldReader &r);
    int GetEnemyState() const { return EnemyState; }
};

/* EnemyController, EnemyController02, EnemyController03 and BossController01 differ only in numbers and a few
   branches: one translation with the variant v (1, 2, 3, 4 = boss) */
struct EnemyAI : EnemyInterface {
    int v; Arr<AudioClip *> *Sounds;
    ControllersManager *m_ControllerManager; Ref<HumanAction> m_RequestedAction, m_CurrentAction;
    ControllersManager *Player; float DistanceToPlayer, DodgeChance, WaitTimer, SoundTimer, AttackChance;
    Transform *MyTransform; AudioSource *Audio;
    EnemyAI(int variant);
    void Awake(); void Start(); void FixedUpdate(); void LateUpdate();
    void RequestAction(HumanAction *action);
    void DoAction(HumanAction *action);
    void ActionStand(); void ActionMove(const Vector3 &pos, int moveType); void ActionRotate(const Vector3 &p);
    void CheckForPlayer(); void InitAlertState(); void InitCalmState(); bool InitAttackState(); void InitPreAttackState();
    void InitMoveState(); void InitBackMoveState(); void UpdateAlertState(); void UpdateMoveState(); void UpdateBackMoveState(); void StopMoveState();
    void IncommingAttack(HumanActionIncommingAttack *action); void ActionDodge(HumanActionIncommingAttack *action);
    void ActionCounterAttack(HumanActionIncommingAttack *action); void ActionAttack();
    void ReSpawn(Transform *t);
    bool IsGroundThere(const Vector3 &pos);
    void PrepareForAttack(bool p);
    bool IsPlayerDangerousForMe(); bool IsPlayerAttackingMe();
    void StopSound(); void PlayAttackSound(); void PlayCrumbleSound();
    bool Message(const char *name, void *arg);
};
struct EnemyController : EnemyAI { FIELDS_EnemyController EnemyController() : EnemyAI(1) { Sounds = &AttackSounds; DeathTypes = 0; } void LoadFields(FieldReader &r); };
struct EnemyController02 : EnemyAI { FIELDS_EnemyController02 EnemyController02() : EnemyAI(2) { Sounds = &AttackSounds; DeathTypes = 0; } void LoadFields(FieldReader &r); };
struct EnemyController03 : EnemyAI { FIELDS_EnemyController03 EnemyController03() : EnemyAI(3) { Sounds = &AttackSounds; DeathTypes = 0; } void LoadFields(FieldReader &r); };
struct BossController01 : EnemyAI { FIELDS_BossController01 BossController01() : EnemyAI(4) { Sounds = &AttackSounds; DeathTypes = 0; } void LoadFields(FieldReader &r); };

struct DeadBody : MonoBehaviour { FIELDS_DeadBody
    Transform *MyTransform; Animation *Anims; int State; Vector3 StartPos, FinalPos; bool Bouncing; AudioSource *Audio; bool blood1, blood2;
    DeadBody() : MyTransform(0), Anims(0), State(0), Bouncing(false), Audio(0), blood1(false), blood2(false) { DecapType = 0; }
    void LoadFields(FieldReader &r);
    void Awake(); void Update(); void FixedUpdate();
    void ReSpawn(Transform *t); void Bounce(bool b); bool MoveTo(Vector3 p);
    bool Message(const char *name, void *arg);
};

/* ---------------- camera ---------------- */
struct CameraTargetAttributes : MonoBehaviour { FIELDS_CameraTargetAttributes
    float InjuryShakePositon, ComboShakePositon; PlayerController *Player;
    CameraTargetAttributes();
    void LoadFields(FieldReader &r);
    float CurrentHeightOffset() const { return currentHeightOffset + InjuryShakePositon + ComboShakePositon; }
    void Awake(); void Start(); void Update();
    void InjuryShake() {}
    void ComboShake();
    bool Message(const char *name, void *arg);
};
struct CameraBehaviour : MonoBehaviour { FIELDS_CameraBehaviour
    Transform *TargetTransform, *CameraTransform; CameraTargetAttributes *TargetAttributes; MoveData *TargetMoveData;
    CameraBehaviour() : TargetTransform(0), CameraTransform(0), TargetAttributes(0), TargetMoveData(0) { Target = 0; Distance = 15; Springiness = 4; }
    void LoadFields(FieldReader &r);
    void Start(); void LateUpdate();
    Vector3 GetGoalPosition();
};
struct CameraShake : MonoBehaviour { FIELDS_CameraShake void LoadFields(FieldReader &r); };

/* ---------------- input ----------------
   The touch screen is replaced by keys: Input sends "PlayerInput" to its receivers each frame. */
struct Input : MonoBehaviour { FIELDS_Input void LoadFields(FieldReader &r); void Update(); };

/* ---------------- level ---------------- */
struct PersistentData : MonoBehaviour { FIELDS_PersistentData
    int _CurrentLevel, _ExperienceSP, _ExperienceDojo, _CurrentRound, GameState, GameType;
    static PersistentData *Instance;
    PersistentData() : _CurrentLevel(0), _ExperienceSP(0), _ExperienceDojo(0), _CurrentRound(0), GameState(0), GameType(0) { _CurrentZone = 0; }
    void LoadFields(FieldReader &r);
    static PersistentData *GetInstance() { return Instance; }
    int Experience() const { return GameType == E_SINGLEPLAYER ? _ExperienceSP : _ExperienceDojo; }
    void SetExperience(int v);
    int CurrentLevel() const { return _CurrentLevel; } void SetCurrentLevel(int v) { _CurrentLevel = v; }
    int CurrentZone() const { return _CurrentZone; } void SetCurrentZone(int v) { _CurrentZone = v; }
    int CurrentRound() const { return _CurrentRound; } void SetCurrentRound(int v) { _CurrentRound = v; }
    int BestRounds() { return PlayerPrefs::GetInt("BestRounds", 0); }
    int BestScore() { return PlayerPrefs::GetInt("BestScore", 0); }
    void Awake(); void OnDestroy();
    void SaveSingleplayer(); void SaveDojo(); void LoadSinglePlayer();
    bool IsSaveExist() { return PlayerPrefs::GetInt("level", 0) != 0; }
    void LoadMainMenu(); void StartNewGame(); void StartNewDojo(); void ResumeSinglePlayer(); void StartTutorial();
    void LoadLevel(int nextLevel, int currentZone);
    bool Message(const char *name, void *arg);
};

struct LevelData : MonoBehaviour { FIELDS_LevelData
    static LevelData *Instance;
    int CurrentZoneIndex; float RestartTimer; List<Sprite *> Sprites;
    LevelData() : CurrentZoneIndex(0), RestartTimer(0) { Player = 0; BloodSplattersManager = 0; Music = 0; DeathBodies = 0; SwordSwish = 0; }
    void LoadFields(FieldReader &r);
    static LevelData *GetInstance() { return Instance; }
    Vector3 PlayerPosition();
    float PlayerHealth();
    GameZone *CurrentGameZone() { return GameZones[CurrentZoneIndex]; }
    AudioClip *HitNPCSound() { return HitNPCSounds[RandomRange(0, HitNPCSounds.n)]; }
    AudioClip *HitPlayerSound() { return HitPlayerSounds[RandomRange(0, HitPlayerSounds.n)]; }
    AudioClip *MissSound() { return MissSounds[RandomRange(0, MissSounds.n)]; }
    AudioClip *StepSound() { return StepSounds[RandomRange(0, StepSounds.n)]; }
    void Awake(); void Start(); void FixedUpdate(); void OnDestroy();
    void RestartGame(); void EndOfLevel(); void EndOfDojo(); void LoadMenu();
    void CreateBloodSlatter(Transform *t, float minLen, float maxLen);
    void CreateBloodEffect(Transform *) {}
    void CreateBlood(Transform *t);
    void CreateSwordBlood(GameObject *parent);
    void ReleaseBloodSprites();
    GameObject *GetHuman(int type, Transform *t);
    void ReturnHuman(GameObject *enemy);
    Coroutine *FadeInMusic(float speed); Coroutine *FadeOutMusic(float speed);
    void GameZoneSPDone(bool showMessage);
    void DisablePreviousZones();
    void ActivateFirstGameZone();
};

struct GameZone : MonoBehaviour { FIELDS_GameZone
    List<GameObject *> Enemies, DeadBodies; List<ControllersManager *> EnemiesAlive;
    GameZone() { PlayerSpawn = 0; }
    void LoadFields(FieldReader &r);
    void SpawnDeathBody(ControllersManager *alive, int bodyType, int decap, bool bounce);
    virtual void Restart() { StopAllCoroutines(); }
    virtual void Reset();
    ControllersManager *GetNearestPreparingEnemy(const Vector3 &c, float maxLen);
    ControllersManager *GetNearestEnemy(const Vector3 &c, float maxLen, bool testVisible);
    ControllersManager *GetNearestAttackingEnemy(const Vector3 &c, float maxLen);
    ControllersManager *GetNearestEnemyToPlayer(float maxLen);
    Coroutine *EnemiesRecvDamage(ControllersManager *attacker, ControllersManager *mainTarget, float damage, float distance, float maxAngle, int decap, bool moveBack, bool bighit);
    bool IsActive() { return EnemiesAlive.n > 0; }
    void UpdateCameraHeight(CameraTargetAttributes *ca, bool removeDead);
};
struct GameZoneSP : GameZone { FIELDS_GameZoneSP
    CameraTargetAttributes *CameraAtributes; bool PlayerInside, Finished;
    GameZoneSP() : CameraAtributes(0), PlayerInside(false), Finished(false) { BlockToLeave = TriggerToNextLevel = 0; }
    void LoadFields(FieldReader &r);
    void Start(); void FixedUpdate();
    void OnTriggerEnter(Collider *other); void OnTriggerExit(Collider *other);
    void Restart();
};
enum { E_WAITING_FOR_START, E_ROUND_IN_PROGRESS, E_ROUND_SPAWNS_DONE, E_ROUND_FINISHED, E_DOJO_FINISHED, E_DOJO_FAILED };
struct GameZoneDojo : GameZone { FIELDS_GameZoneDojo
    AudioSource *Audio; int RoundNumber, DojoPhase; CameraTargetAttributes *CameraAtributes;
    GameZoneDojo() : Audio(0), RoundNumber(-1), DojoPhase(0), CameraAtributes(0) { SoundStartRound = SoundEndRound = 0; }
    void LoadFields(FieldReader &r);
    void Awake(); void Start(); void FixedUpdate();
    void EndOfDojo(); void RoundEnd(); void StartNextRound(); void StartFirstRound();
    SpawnPoint *GetFreeSpawnPoint();
    void Restart();
    bool Message(const char *name, void *arg);
};
struct SpawnPoint : MonoBehaviour { FIELDS_SpawnPoint void LoadFields(FieldReader &r); void Start() { enabled = false; } };
struct SpawnPointEnemy : SpawnPoint { FIELDS_SpawnPointEnemy void LoadFields(FieldReader &r); };
struct SpawnPointPlayer : SpawnPoint { FIELDS_SpawnPointPlayer void LoadFields(FieldReader &r); };
struct LoadNextLevel : MonoBehaviour { FIELDS_LoadNextLevel LoadNextLevel() { NextLevel = 0; IsTrigger = false; Delay = 1; } void LoadFields(FieldReader &r); void OnTriggerEnter(Collider *other); };
struct Teleport : MonoBehaviour { FIELDS_Teleport Teleport() { Destination = 0; Delay = 1; } void LoadFields(FieldReader &r); void OnTriggerEnter(Collider *other); };
struct RotateObject : MonoBehaviour { FIELDS_RotateObject Transform *MyTransform; Renderer *Mesh_;
    RotateObject() : MyTransform(0), Mesh_(0) {} void LoadFields(FieldReader &r); void Awake(); void Update(); };
struct FpsCounter : MonoBehaviour { FIELDS_FpsCounter void LoadFields(FieldReader &r); };

/* ---------------- sprites and the 2D interface ---------------- */
/* how the original portrait coordinates (320 x 480) are laid out on the 320 x 240 landscape screen */
enum { G_WORLD, G_TOPL, G_TOPR, G_CENTER, G_COMBO, G_MENU, G_SCORE, G_FULL };
struct Sprite {
    SpriteManager *manager; GameObject *client; float width, height; Vector2 lowerLeftUV, uvDimensions; Color color;
    bool hidden, billboarded, inUse; int plane, group; float depth;
    float cx, cy;                         /* UI: centre in portrait pixels, y down */
    Vector3 wv[4];                        /* world: corners, fixed when the size is set (as SpriteManager does) */
    Sprite() : manager(0), client(0), width(0), height(0), color(1, 1, 1, 1), hidden(false), billboarded(false), inUse(false), plane(0), group(0), depth(0), cx(0), cy(0) {}
    void SetSizeXY(float w, float h) { width = w; height = h; }
    void SetSizeXZ(float w, float h);
    void SetColor(const Color &c) { color = c; }
};
struct SpriteManager : MonoBehaviour { FIELDS_SpriteManager
    List<Sprite *> sprites;
    static List<SpriteManager *> all;
    SpriteManager() { material = 0; allocBlockSize = 0; plane = 0; winding = 0; autoUpdateBounds = false; }
    ~SpriteManager();
    void LoadFields(FieldReader &r);
    void Awake(); void OnDestroy();
    int texW(); int texH();
    Vector2 PixelSpaceToUVSpace(int x, int y) { return Vector2((float)x / texW(), (float)y / texH()); }
    Vector2 PixelCoordToUVCoord(int x, int y) { return Vector2((float)x / texW(), 1 - (float)y / texH()); }
    Sprite *AddSprite(GameObject *client, float w, float h, int leftPixelX, int bottomPixelY, int pixelW, int pixelH, bool billboarded);
    void RemoveSprite(Sprite *s);
    void HideSprite(Sprite *s) { s->hidden = true; }
    void ShowSprite(Sprite *s) { if (s->client || s->group) s->hidden = false; }
    void DrawWorld(Camera *cam);
};
struct SpriteUI : SpriteManager { FIELDS_SpriteUI
    SpriteUI() { DrawDepth = 100; UILayer = 0; ZeroLocation = -1; VerticalOrientation = true; NumberOfTouches = 1; UseOnTouch = false; }
    void LoadFields(FieldReader &r);
    void Awake() { SpriteManager::Awake(); }
    Sprite *AddElement(int group, float x, float y, float w, float h, float depth, int lpx, int bpy, int pw, int ph);
    void UpdateSpriteSize(Sprite *s, float x, float y, float w, float h, int lpx, int bpy, int pw, int ph);
    void SetUV(Sprite *s, int lpx, int bpy) { s->lowerLeftUV = PixelCoordToUVCoord(lpx, bpy); }
    void Draw();
    static void ToScreen(const Sprite *s, float &x, float &y, float &w, float &h);
};

struct HudManager : MonoBehaviour { FIELDS_HudManager
    static HudManager *Instance;
    float currentAlpha, currentDuration; int fadeDirection; float targetAlpha, alphaDifference; Color alphaColor;
    Sprite *Fade, *OptionsButton, *ComboButton;
    Sprite *HealthBorder, *HealthBar; Sprite *HitsSprite, *HitsNumbers[2]; Sprite *ExpSprite, *ExpNumbers[4];
    bool CombosIsOn; Sprite *ComboBackground; float ComboGameTimeScale; Sprite *HideComboSprites[6];
    Sprite *MessageSprite; int CurrentMessage;
    List<Sprite *> BloodGui, BloodGuiInUse;
    Sprite *MenuResume, *MenuQuit, *MenuSeparator, *MenuTime[4]; float MenuTimeScale; int menuSel;
    HudManager();
    void LoadFields(FieldReader &r);
    static HudManager *GetInstance() { return Instance; }
    void Awake(); void Start(); void Update(); void LateUpdate(); void OnDestroy();
    void Reset();
    void ShowIngameMenu(); void HideIngameMenu();
    void SetHealthPercent(float cur, float max);
    void SetHitsCount(int hits);
    void SetExperience(int e);
    void ShowComboUI();
    void ShowBloodSplash();
    Coroutine *ShowGoMessage(); Coroutine *ShowComboMessage();
    void ShowMessage(int m);
    void FadeIn(float duration, float to); void FadeIn() { FadeIn(fadeDuration, 0); } void FadeIn(float d) { FadeIn(d, 0); }
    void FadeOut(float duration, float to); void FadeOut() { FadeOut(fadeDuration, 1); } void FadeOut(float d) { FadeOut(d, 1); }
    void PlayButton();
    void Draw();
};

struct ScoreTable : MonoBehaviour { FIELDS_ScoreTable
    static ScoreTable *Instance;
    bool ScoreOn; Sprite *Background, *Caption, *CaptionBest1, *CaptionBest2, *CaptionCurrent1, *CaptionCurrent2;
    Sprite *BestRounds[2], *CurrentRounds[2], *BestScore[4], *CurrentScore[4]; float WaitTimer;
    ScoreTable() : ScoreOn(false), WaitTimer(0) { DefaultSpriteUI = 0; }
    void LoadFields(FieldReader &r);
    static ScoreTable *GetInstance() { return Instance; }
    void Awake(); void Start(); void Update(); void OnDestroy();
    void SetOn();
    void ShowNumber(Sprite **digits, int nd, int value);
    Sprite *Num(float x, float y);
    void FadeTo(const Color &c);
};

struct MainMenu : MonoBehaviour { FIELDS_MainMenu
    int MenuState; Animation *Anims; AudioSource *Music; int ButtonID; int sel;
    MainMenu() : MenuState(2), Anims(0), Music(0), ButtonID(0), sel(0) { LoadingScreen = ConfirmDialog = TouchToStart = 0; TouchClip = 0; }
    void LoadFields(FieldReader &r);
    void Awake(); void Start(); void Update(); void OnDestroy();
    void PlayerInput();
    void Press(int id);
    void LoadLevel();
    bool Message(const char *name, void *arg);
    Coroutine *FadeOutMusic(float speed);
    void Draw();
};
struct ComixLevel : MonoBehaviour { FIELDS_ComixLevel
    int CurrentPage; AudioSource *Music;
    ComixLevel() : CurrentPage(0), Music(0) { NextLevel = MaxPages = 0; LoadingScreen = 0; }
    void LoadFields(FieldReader &r);
    void Awake(); void Start(); void Update(); void OnDestroy();
    void PlayerInput();
    bool Message(const char *name, void *arg);
};
struct Tutorial : MonoBehaviour { FIELDS_Tutorial void LoadFields(FieldReader &r); void Start(); void Update(); void OnDestroy(); };

/* game.cpp */
void game_init(void);
extern int g_debugKeys;
#endif
