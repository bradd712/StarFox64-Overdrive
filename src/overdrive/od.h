#ifndef OD_H
#define OD_H

/*
 * Star Fox 64: Overdrive - run core.
 *
 * Everything in od_run.c / od_data.c / od_util.c is plain C with no game or UI dependencies, so the same code
 * builds for MIPS (inside the mod) and for the host (tests/od_test.c). Only `int` / `unsigned int` are used so the
 * 32-bit MIPS build and the host build behave identically.
 *
 * Score model (Balatro-style): every scoring event is worth  chips x mult.
 *   chips = base chips per kill + equipment / passive bonuses
 *   mult  = (1.00 + combo bonus + accumulated flat mult) x product of passive multipliers
 * Multipliers are kept in fixed point (x100) so the maths is deterministic.
 */

#define OD_NULL ((void*)0)

#define OD_EQUIP_SLOTS 4
#define OD_PASSIVE_SLOTS 5
#define OD_SHOP_SIZE 4 /* 2 equipment + 2 passives */
#define OD_BLINDS_PER_ANTE 3
#define OD_ANTES_BEFORE_ENDLESS 8

/* Game ticks per second the scoring timers are tuned for (SF64 logic runs at 30 Hz). */
#define OD_TICKS_PER_SEC 30

typedef enum {
    OD_RARITY_COMMON,
    OD_RARITY_UNCOMMON,
    OD_RARITY_RARE,
    OD_RARITY_LEGENDARY,
    OD_RARITY_COUNT
} OdRarity;

typedef enum { OD_BLIND_SMALL, OD_BLIND_BIG, OD_BLIND_BOSS } OdBlindKind;

typedef enum { OD_SLOT_LASER, OD_SLOT_BOMB, OD_SLOT_HULL, OD_SLOT_ENGINE } OdEquipSlot;

typedef enum {
    OD_PHASE_IDLE,
    OD_PHASE_BLIND_SELECT,
    OD_PHASE_STAGE,
    OD_PHASE_CASHOUT,
    OD_PHASE_SHOP,
    OD_PHASE_RUN_OVER
} OdPhase;

typedef enum { OD_BLIND_UPCOMING, OD_BLIND_CLEARED, OD_BLIND_SKIPPED } OdBlindState;

typedef enum { OD_TAG_NONE, OD_TAG_REROLLS, OD_TAG_CREDITS } OdTag;

typedef enum {
    OD_BOSS_NONE,
    OD_BOSS_NO_BOMBS,
    OD_BOSS_FRAIL_COMBO,
    OD_BOSS_TOUGH_TARGET,
    OD_BOSS_SINGLE_LASER,
    OD_BOSS_TAXMAN,
    OD_BOSS_COUNT
} OdBossCond;

typedef enum { OD_OVER_NONE, OD_OVER_DIED, OD_OVER_MISSED } OdOverReason;

/* Equipment ids (0 = empty slot). */
typedef enum {
    OD_EQ_NONE,
    OD_EQ_BASIC_LASER,
    OD_EQ_TWIN_LENS,
    OD_EQ_HYPER_CORE,
    OD_EQ_ARC_CANNON,
    OD_EQ_BOMB_RACK,
    OD_EQ_CLUSTER_BOMB,
    OD_EQ_STOCK_HULL,
    OD_EQ_ABLATIVE_HULL,
    OD_EQ_REACTIVE_PLATING,
    OD_EQ_STOCK_ENGINE,
    OD_EQ_AFTERBURNER,
    OD_EQ_COUNT
} OdEquipId;

/* Passive ids (0 = empty slot). */
typedef enum {
    OD_PS_NONE,
    OD_PS_HOT_STREAK,
    OD_PS_THERMAL_CHARGE,
    OD_PS_SCRAP_MAGNET,
    OD_PS_ACE_PILOT,
    OD_PS_OVERDRIVE_CORE,
    OD_PS_SALVAGE_CONTRACT,
    OD_PS_BANKED,
    OD_PS_OVERFLOW_VALVE,
    OD_PS_LUCKY_STAR,
    OD_PS_STEADY_AIM,
    OD_PS_COUNT
} OdPassiveId;

typedef struct {
    int id;
    const char* name;
    const char* abbr; /* 3 letters for slot icons */
    const char* desc;
    int rarity;
    int slot;
    int maxLevel;
    int startUnlocked;
} OdEquipDef;

typedef struct {
    int id;
    const char* name;
    const char* abbr; /* 2 letters for slot icons */
    const char* desc;
    int rarity;
    int startUnlocked;
} OdPassiveDef;

typedef struct {
    int id;
    int level;
} OdEquip;

typedef struct {
    int isPassive; /* 0 = equipment, 1 = passive */
    int id;
    int price;
    int isUpgrade; /* equipment already owned: buying raises its level */
    int replaces;  /* equipment in that slot is replaced (not an upgrade) */
    int sold;
} OdShopItem;

/* Live scoring state for the blind that is currently being played. */
typedef struct {
    int score;
    int scoreCombat;
    int scoreSkill;
    int scoreObjective;
    int kills;
    int combo;
    int comboTimer;
    int bestCombo;
    int flatMultX100; /* accumulated flat mult from passives / equipment (x100) */
    int damageTaken;
    int ticksSinceDamage;
    int ticksSinceBomb;
    int stageTicks;
    int killsSinceScrap;
    int killsSinceArc;
    int ablativeUsed;
    int targetReached;
    int lastPoints; /* points awarded by the most recent event, for HUD popups */
} OdLive;

/* Cash-out breakdown shown after a cleared blind. */
typedef struct {
    int reward;
    int interest;
    int overflow;
    int salvage;
    int total;
} OdCashout;

typedef struct {
    unsigned int seed; /* RNG state (xorshift32) */
    int phase;
    int ante; /* 1-based */
    int endless;
    int credits;
    int rerollCost;
    int freeRerolls;

    OdEquip equip[OD_EQUIP_SLOTS];
    int passive[OD_PASSIVE_SLOTS];

    /* item pools for this run (copied from OdMeta at run start so the shop needs no meta pointer) */
    unsigned int equipPool;
    unsigned int passivePool;

    /* plan for the current ante */
    int stage[OD_BLINDS_PER_ANTE]; /* game level ids */
    int blindState[OD_BLINDS_PER_ANTE];
    int target[OD_BLINDS_PER_ANTE];
    int tag[OD_BLINDS_PER_ANTE]; /* skip tag per blind (boss has none) */
    int bossCond;
    int current; /* index of the blind that is selected / being played / next */

    OdLive live;
    OdCashout cash;
    OdShopItem shop[OD_SHOP_SIZE];

    /* run summary */
    int runScore;
    int bestCombo;
    int creditsEarned;
    int overReason;
    int blindsCleared;
} OdRun;

/* Permanent progression: survives between runs while the game is open. */
typedef struct {
    unsigned int equipUnlocked;   /* bit per OdEquipId */
    unsigned int passiveUnlocked; /* bit per OdPassiveId */
    int bestAnte;
    int bestScore;
    int runsPlayed;
    int newUnlockEquip[4]; /* unlocked by the run that just ended */
    int newUnlockPassive[4];
    int numNewEquip;
    int numNewPassive;
} OdMeta;

/* ---- data (od_data.c) ---- */
const OdEquipDef* od_equip_def(int id);
const OdPassiveDef* od_passive_def(int id);
const char* od_rarity_name(int rarity);
const char* od_stage_name(int level);
const char* od_boss_cond_name(int cond);
const char* od_boss_cond_desc(int cond);
int od_pool_size(void);
int od_pool_stage(int index);
int od_rarity_base_price(int rarity);
int od_equip_unlock_ante(int id);   /* 0 = unlocked from the start, otherwise "reach this ante" */
int od_passive_unlock_ante(int id); /* same */

/* ---- utilities (od_util.c) ---- */
/* Writes a decimal number with thousands separators. Returns the number of chars written (without the NUL). */
int od_fmt_int(char* out, int outSize, int value);
/* Appends src to dst (dst has `size` bytes total). */
void od_cat(char* dst, int size, const char* src);
void od_cat_int(char* dst, int size, int value);
void od_cat_fixed2(char* dst, int size, int valueX100); /* 650 -> "6.50" */
int od_strlen(const char* s);

/* ---- run logic (od_run.c) ---- */
void od_meta_init(OdMeta* m);
void od_run_start(OdRun* r, OdMeta* m, unsigned int seed);

unsigned int od_rand(OdRun* r);
int od_rand_range(OdRun* r, int n);

int od_blind_target_for(int ante, int kind, int bossCond);
int od_blind_reward(int kind);
int od_current_blind_kind(const OdRun* r);
int od_equip_level(const OdRun* r, int id);
int od_has_passive(const OdRun* r, int id);
int od_free_passive_slot(const OdRun* r);

/* Blind flow. */
int od_select_blind(OdRun* r, int* outLevel); /* BLIND_SELECT -> STAGE. Returns 1 on success. */
int od_can_skip(const OdRun* r);
int od_skip_blind(OdRun* r);
void od_stage_end(OdRun* r, OdMeta* m, int cleared); /* STAGE -> CASHOUT or RUN_OVER */
void od_cashout_continue(OdRun* r);                  /* CASHOUT -> SHOP */
void od_shop_leave(OdRun* r);                        /* SHOP -> BLIND_SELECT (advances blind / ante) */

/* Shop. */
int od_shop_buy(OdRun* r, int index); /* returns 1 on success */
int od_shop_reroll(OdRun* r);
int od_sell_passive(OdRun* r, int slot);
int od_shop_item_price(const OdRun* r, const OdShopItem* it);

/* Scoring events (call while phase == OD_PHASE_STAGE). */
void od_event_kills(OdRun* r, int n);
int od_event_damage(OdRun* r); /* returns 1 if the hit was absorbed by an Ablative Hull */
void od_event_bomb_used(OdRun* r);
void od_event_tick(OdRun* r);

/* HUD readouts. */
int od_hud_chips(const OdRun* r);
int od_hud_mult_x100(const OdRun* r);
int od_combo_window(const OdRun* r);
int od_start_bombs(const OdRun* r);
int od_wanted_laser(const OdRun* r); /* 0 single, 1 twin, 2 hyper */
int od_bombs_allowed(const OdRun* r);

#endif
