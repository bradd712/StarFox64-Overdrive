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
#define OD_SHOP_SIZE 6 /* 2 equipment + 2 Flight Cards + 2 Upgrades */
#define OD_MOD_SLOTS 4
#define OD_BLINDS_PER_ANTE 3
#define OD_ANTES_BEFORE_ENDLESS 8

/* Game ticks per second the scoring timers are tuned for (SF64 logic runs at 30 Hz). */
#define OD_TICKS_PER_SEC 30

/* Combo action history (HUD): newest first, at most OD_HIST entries. */
#define OD_HIST 5
#define OD_HIST_FADE_TICKS 180
enum { OD_H_KILL = 1, OD_H_FORMATION, OD_H_TRIPLE, OD_H_BOMB, OD_H_SKILL, OD_H_ABILITY };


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
    /* laser */
    OD_EQ_PLASMA_REPEATER,
    OD_EQ_RAIL_ACCELERATOR,
    OD_EQ_TWIN_NOVA,
    OD_EQ_ANDROSS_PROTOTYPE,
    /* bomb */
    OD_EQ_SEEKER_PAYLOAD,
    OD_EQ_EMP_WARHEAD,
    OD_EQ_MIRV_LAUNCHER,
    OD_EQ_PLANET_BUSTER,
    /* hull */
    OD_EQ_PHASE_SHIELD,
    OD_EQ_KINETIC_CONVERTER,
    OD_EQ_REFLECTIVE_ARMOR,
    OD_EQ_BIO_ARMOR,
    /* engine */
    OD_EQ_VECTOR_THRUSTERS,
    OD_EQ_WARP_CAPACITOR,
    OD_EQ_TACHYON_DRIVE,
    OD_EQ_GREAT_FOX_ENGINE,
    OD_EQ_BUILT_DIFFERENT,
    OD_EQ_MOMENTUM_BANK,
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
    /* Flight Cards: common */
    OD_PS_FALCO_EGO,
    OD_PS_FORMATION_ACE,
    OD_PS_TRIPLE_THREAT,
    OD_PS_DOUBLE_TROUBLE,
    OD_PS_STRAIGHT_SHOOTER,
    OD_PS_TARGET_SPECIALIST,
    OD_PS_RESERVE_FUEL,
    OD_PS_CORNERIAN_CONTRACT,
    OD_PS_LUCKY_SHOT,
    OD_PS_CHAOS_CONTROL,
    /* uncommon */
    OD_PS_EMPTY_COCKPIT,
    OD_PS_FOUR_WING,
    OD_PS_REINFORCED_HULL,
    OD_PS_TIME_DILATION,
    OD_PS_LUCKY_64,
    OD_PS_ASTRO_SURVEYOR,
    OD_PS_COMBAT_TRAINING,
    OD_PS_REPEAT_OFFENDER,
    OD_PS_SHORTCUT_DRIVE,
    OD_PS_EXPERIMENTAL_ENGINE,
    /* rare */
    OD_PS_CLONING_BAY,
    OD_PS_MOMENTUM,
    OD_PS_CORNERIAN_ARSENAL,
    OD_PS_AFTERBURNER_CORE,
    OD_PS_BLUEPRINT,
    OD_PS_ROAD_TO_VENOM,
    OD_PS_LAST_STAND,
    OD_PS_PHANTOM_SQUADRON,
    /* legendary */
    OD_PS_ROB_OVERRIDE,
    OD_PS_ANDROSS_BARGAIN,
    OD_PS_PEPPYS_WISDOM,
    OD_PS_SLIPPYS_WORKSHOP,
    OD_PS_WOLFS_RIVALRY,
    OD_PS_STAR_WOLF_CONTRACT,
    OD_PS_GREAT_FOX_SUPPORT,
    OD_PS_SLIPSTREAM,
    OD_PS_AFTERIMAGE,
    OD_PS_COMBAT_REFLEXES,
    OD_PS_SALVAGE_PROTOCOL,
    OD_PS_LOADED_DICE,
    OD_PS_LUCKY_COMPUTER,
    OD_PS_FORMATION_GEOMETRY,
    OD_PS_COUNT
} OdPassiveId;

/* Upgrades (third item category, own slots). 0 = empty slot. */
typedef enum {
    OD_MOD_NONE,
    /* score & economy */
    OD_MOD_ACE_PILOT,
    OD_MOD_GOLDEN_ARWING,
    OD_MOD_COMBO_BREAKER,
    OD_MOD_BLACK_MARKET,
    OD_MOD_KILL_STREAK,
    OD_MOD_CREDIT_MAGNET,
    OD_MOD_DOUBLE_OR_NOTHING,
    OD_MOD_SCORE_MULT,
    OD_MOD_BOSS_BOUNTY,
    OD_MOD_SCRAP_COLLECTOR,
    /* defense */
    OD_MOD_REINFORCED_WINGS,
    OD_MOD_EMERGENCY_SHIELD,
    OD_MOD_REGEN_SHIELD,
    OD_MOD_QUICK_RECOVERY,
    OD_MOD_EXTRA_LIFE,
    OD_MOD_PHOENIX,
    /* experimental / legendary / special */
    OD_MOD_BERSERKER,
    OD_MOD_WOLFS_EYE,
    OD_MOD_GOD_OF_CORNERIA,
    OD_MOD_VAMPIRE,
    OD_MOD_LAST_STAND_CRIT,
    OD_MOD_INF_BOMBARDMENT,
    OD_MOD_INF_PAYLOAD,
    /* boost & engine */
    OD_MOD_RAPID_RECHARGE,
    OD_MOD_INFINITE_BOOST,
    /* tech */
    OD_MOD_BLACK_HOLE,
    OD_MOD_RESEARCH_GRANT,
    OD_MOD_VENOMIAN_TECH,
    OD_MOD_ANDROSS_FORMULA,
    OD_MOD_COUNT
} OdModId;

typedef struct {
    int id;
    const char* name;
    const char* abbr; /* 2 letters */
    const char* desc;
    int rarity;
} OdModDef;

/* Active Abilities: one slot, fired with D-Pad Up during a stage. */
typedef enum {
    OD_ACT_NONE_ID,
    OD_AB_BOUNTY_HUNTER,
    OD_AB_COMBO_ACCELERATOR,
    OD_AB_HIGH_ROLLER,
    OD_AB_OVERKILL,
    OD_AB_PERFECT_RUN,
    OD_AB_OVERDRIVE_SHIELD,
    OD_AB_HYPERDRIVE,
    OD_AB_EMERGENCY_EXTRACTION,
    OD_AB_TRUE_LASER,
    OD_AB_CLUSTER_BOMB,
    OD_AB_TESLA_CANNON,
    OD_AB_ORBITAL_STRIKE,
    OD_AB_RAILGUN,
    OD_AB_SWARM_MISSILES,
    OD_AB_DEAD_EYE,
    OD_AB_TIME_BREAK,
    OD_AB_GHOST_PROTOCOL,
    OD_AB_GRAVITY_WELL,
    OD_AB_FALCO,
    OD_AB_SLIPPY,
    OD_AB_PEPPY,
    OD_AB_LAST_CALL,
    OD_AB_WING_FORMATION,
    OD_AB_TARGET_DESIGNATION,
    OD_AB_WINGMAN_BARRAGE,
    OD_AB_PHANTOM_SQUADRON,
    OD_AB_ENERGY_ABSORPTION,
    OD_AB_CHRONO_REWIND,
    OD_AB_NOVA_BURST,
    OD_AB_WARP_STEP,
    OD_AB_HIJACK_PROTOCOL,
    OD_AB_COUNT
} OdAbilityId;

/* HUD popups: the run core says what happened, the HUD decides how to show it. One slot: the newest wins. */
enum { OD_POP_NONE, OD_POP_JACKPOT, OD_POP_NOPE, OD_POP_ROLL_X2, OD_POP_ROLL_HALF, OD_POP_BURST, OD_POP_CREDIT,
       OD_POP_RESTORED, OD_POP_SHIELD, OD_POP_BOMBS, OD_POP_MARKS,
       OD_POP_ABKILL, /* val = ability id: its per-kill message */
       OD_POP_X3, OD_POP_ENERGY, OD_POP_INTERCEPT, OD_POP_CLAIMED, OD_POP_CHAIN, OD_POP_PIERCE, OD_POP_LUCKY };

typedef struct {
    int id;
    const char* name;
    const char* abbr;
    const char* desc;
    int rarity;
    int duration; /* seconds the effect lasts (0 = instant) */
    int cooldown; /* seconds after the effect ends before it can fire again */
    int charges;  /* uses per blind (0 = unlimited, cooldown only) */
} OdAbilityDef;

typedef struct {
    int id;
    const char* name;
    const char* abbr; /* 3 letters for slot icons */
    const char* desc;
    int rarity;
    int slot;
    int maxLevel;
} OdEquipDef;

typedef struct {
    int id;
    const char* name;
    const char* abbr; /* 2 letters for slot icons */
    const char* desc;
    int rarity;
} OdPassiveDef;

typedef struct {
    int id;
    int level;
} OdEquip;

typedef struct {
    int isPassive; /* 0 = equipment, 1 = Flight Card */
    int isMod;     /* 1 = Upgrade (isPassive is 0) */
    int isActive;  /* 1 = Active Ability */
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

    /* Flight Card context for this blind */
    int ticksSinceKill;
    int formationKills; /* kills with gaps <= 1.5 s between them */
    int burstKills;     /* kills with gaps <= 0.2 s (one attack) */
    int typesMask;      /* bit 0 single kill, bit 1 multi kill, bit 2 bomb kill */
    int tierRun;        /* consecutive combo tiers reached */
    int lastTier;
    int firstDone;
    int assists;
    int repeatStage;
    int bombsLeft; /* set by the game glue just before the stage ends */

    /* Upgrade state for this blind */
    int shieldPct; /* 0-100, set by the game glue every frame */
    int killsSinceGolden;
    int killsSinceGod;
    int killsSinceVamp;
    int killsSinceBomb;
    int healReq; /* shield points the glue should restore */
    int bombReq; /* bombs the glue should add */
    int emergencyUsed;
    int phoenixUsed;
    int empLeft;       /* EMP Warhead: ticks of combo protection left */
    int gfLeft;        /* Great Fox Experimental Engine: ticks of Overdrive left */
    int cleanKills;    /* Tachyon Drive: kills since the last hit */
    int boostTicks;    /* Vector Thrusters: ticks spent boosting */
    int boostReq;      /* Warp Capacitor: ask the glue to refill the boost meter */
    int reflectStored; /* Reflective Armor: hits waiting to be reflected */
    int livesLost;     /* revives used this blind (Peppy's Wisdom) */
    int abMarks;       /* Dead Eye: targets currently marked (set by the world half) */
    int slipKills;     /* Slipstream Protocol: kills since the last hit */
    int reflexKills;   /* Combat Reflexes */
    int salvChips;     /* Salvage Protocol: bonus chips per kill this blind */
    int salvCombat;    /* Salvage Protocol: extra combo window ticks this blind */
    int bankMultX100;  /* Momentum Bank: carried Combo Mult for the current combo */
    int popKind, popVal, popSeq; /* latest HUD popup request (see OD_POP_*) */

    /* Active Ability state for this blind (all in 30 Hz ticks) */
    int abLeft;     /* effect time left */
    int abCooldown; /* time until it can fire again */
    int abCharges;
    int abMark;      /* Bounty Hunter / Target Designation: next kill pays x3 */
    int killsSinceHijack;
    int abWorld;     /* the game marked a real enemy: the x3 mark belongs to it, not to the next kill */
    int abAccum;     /* Dead Eye: points earned while it was marking */
    int abAbsorb;    /* Peppy: hits left to intercept */
    int abCharge;    /* Energy Absorption: stored hits */
    int shieldHist[8]; /* Chrono Rewind: shield sampled once a second */
    int abRollLeft;  /* High Roller: kills left */
    int abRollMult;  /* x100: 200 or 50 */
    int abPerfect;   /* Perfect Run: ticks without damage */

    int histCount;
    int histChips[OD_HIST];  /* breakdown of the entry: chips x mult (x100) */
    int histMult[OD_HIST];
    int evChips, evMult;     /* scratch: chips and multiplier of the scoring event in progress */
    int histKind[OD_HIST];
    int histPts[OD_HIST];
    int histN[OD_HIST]; /* how many events were merged into the entry */
    int histAge[OD_HIST];
} OdLive;

/* Cash-out breakdown shown after a cleared blind. */
typedef struct {
    int reward;
    int interest;
    int overflow;
    int salvage;
    int contract;     /* Cornerian Contract */
    int mods;         /* Credit Magnet, Scrap Collector, Boss Bounty */
    int bargainEquip; /* equipment id levelled up by Andross's Bargain (0 = none) */
    int supportEquip; /* equipment id levelled up by Great Fox Support (0 = none) */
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
    int mod[OD_MOD_SLOTS];
    int debug;     /* Konami developer mode: free shop, any item. Never saved, and the run is not recorded in OdMeta. */
    int debugUsed; /* debug mode was on at some point in this run */
    int active; /* equipped Active Ability (OdAbilityId, 0 = none) */
    int bossesCleared;

    /* Flight Card state that lasts the whole run */
    int passiveAge[OD_PASSIVE_SLOTS]; /* blinds cleared while holding the card */
    int combatBonus;                  /* Combat Training: +chips per kill */
    int cloneBonus;                   /* Cloning Bay: +chips per kill */
    int astroX;                       /* Astro Surveyor, x100 */
    int expX;                         /* Experimental Engine, x100 */
    int campfireX;                    /* Afterburner Core, x100 */
    int workshopBonus;                /* Slippy's Workshop: permanent chips per kill */
    int venomX100;                    /* Venomian Technology: permanent Mult (x100) */
    int momentumStreak;
    int laserUse[OD_EQ_COUNT];
    int visited;     /* bitmask of stages already played this run */
    int chaosFree;   /* free rerolls from Chaos Control this shop visit */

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

/* Best results across runs while the game is open. (No unlocks: every item is in the shop from the start.) */
typedef struct {
    int bestAnte;
    int bestScore;
    int runsPlayed;
} OdMeta;

/* ---- data (od_data.c) ---- */
const OdEquipDef* od_equip_def(int id);
const OdPassiveDef* od_passive_def(int id);
const OdModDef* od_mod_def(int id);
const OdAbilityDef* od_ability_def(int id);
const char* od_rarity_name(int rarity);
const char* od_stage_name(int level);
const char* od_boss_cond_name(int cond);
const char* od_boss_cond_desc(int cond);
int od_pool_size(void);
int od_pool_stage(int index);
int od_rarity_base_price(int rarity);

/* ---- utilities (od_util.c) ---- */
/* Writes a decimal number with thousands separators. Returns the number of chars written (without the NUL). */
int od_fmt_int(char* out, int outSize, int value);
/* Appends src to dst (dst has `size` bytes total). */
void od_cat(char* dst, int size, const char* src);
void od_cat_int(char* dst, int size, int value);
int od_fit_font(const char* s, int boxW, int maxLines, int maxPx, int minPx);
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
int od_has_passive(const OdRun* r, int id);   /* count > 0 */
int od_passive_count(const OdRun* r, int id); /* copies owned, including Arwing Blueprint copies */
int od_free_passive_slot(const OdRun* r);
int od_has_mod(const OdRun* r, int id);
int od_free_mod_slot(const OdRun* r);
int od_sell_mod(OdRun* r, int slot);
int od_sell_active(OdRun* r);
int od_combo_timer_pct(const OdRun* r); /* 0-100, how much of the combo window is left */

/* Developer mode (Konami code in the shop). kind: 0 equipment, 1 Flight Card, 2 Upgrade, 3 Active Ability. */
void od_debug_set(OdRun* r, int on);
int od_debug_give(OdRun* r, int kind, int id);
int od_debug_remove(OdRun* r, int kind, int index);
int od_activate_ability(OdRun* r);
void od_marked_kill(OdRun* r); /* a marked enemy (Dead Eye / Bounty Hunter) was destroyed: pays the ability's bonus */        /* returns the ability id if it fired, else 0 */
int od_ability_ready(const OdRun* r);     /* 1 = can be fired now */
int od_ability_seconds_left(const OdRun* r); /* shown on the HUD: effect time, or cooldown */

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
int od_run_validate(OdRun* r); /* repairs impossible values (negative credits, bad ids); returns how many it fixed */
int od_sell_passive(OdRun* r, int slot); /* a ready Phantom Squadron duplicates a card instead of selling */
int od_phantom_ready(const OdRun* r, int slot);
int od_shop_item_price(const OdRun* r, const OdShopItem* it);

/* Scoring events (call while phase == OD_PHASE_STAGE). */
void od_event_kills(OdRun* r, int n);
int od_event_damage(OdRun* r); /* returns 1 if the hit was absorbed by an Ablative Hull */
void od_event_bomb_used(OdRun* r);
void od_event_assist(OdRun* r);
void od_set_shield_pct(OdRun* r, int pct);
int od_emergency_check(OdRun* r, int shields); /* 1 = glue should add a shield burst now */
int od_try_revive(OdRun* r, int* shieldsOut);   /* Phoenix Revival / Extra Life */
int od_damage_scale_pct(const OdRun* r);        /* Reinforced Wings */
int od_mercy_bonus(const OdRun* r);             /* Quick Recovery */
int od_take_heal(OdRun* r);
int od_take_bombs(OdRun* r);
int od_take_boost(OdRun* r);
void od_pop(OdRun* r, int kind, int val);   /* ask the HUD for a popup */
int od_ability_rgb(int id);                  /* 0xRRGGBB colour identity of an Active Ability */   /* 1 once when the glue should refill the boost meter */
void od_event_boost(OdRun* r); /* called every tick the Arwing is boosting */
int od_try_last_stand(OdRun* r);          /* 1 = the Arwing is saved (card consumed) */
int od_max_shield_penalty(const OdRun* r); /* Reinforced Hull */
void od_event_tick(OdRun* r);

/* HUD readouts. */
int od_hud_chips(const OdRun* r);
int od_hud_mult_x100(const OdRun* r);
int od_combo_window(const OdRun* r);
int od_start_bombs(const OdRun* r);
int od_wanted_laser(const OdRun* r); /* 0 single, 1 twin, 2 hyper */
int od_bombs_allowed(const OdRun* r);

#endif
