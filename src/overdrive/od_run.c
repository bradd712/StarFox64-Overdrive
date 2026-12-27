#include "od.h"

/* Plain C run core: blinds, scoring, economy, shop. No game or UI dependencies. */

#define OD_FAR_TICKS (1 << 28)
#define OD_MAX_SCORE 2000000000
#define OD_MAX_MULT_X100 1000000
#define OD_MAX_CHIPS 100000
#define OD_COMBO_WINDOW_TICKS 90
#define OD_BOMB_KILL_WINDOW 90

/* ------------------------------------------------------------------------------------------------------------ */
/* RNG                                                                                                          */
/* ------------------------------------------------------------------------------------------------------------ */

unsigned int od_rand(OdRun* r) {
    unsigned int x = r->seed;
    if (x == 0) {
        x = 0x1234567u;
    }
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    r->seed = x;
    return x;
}

int od_rand_range(OdRun* r, int n) {
    if (n <= 1) {
        return 0;
    }
    return (int) ((od_rand(r) >> 8) % (unsigned int) n);
}

/* ------------------------------------------------------------------------------------------------------------ */
/* Lookups                                                                                                      */
/* ------------------------------------------------------------------------------------------------------------ */

int od_equip_level(const OdRun* r, int id) {
    int i;
    for (i = 0; i < OD_EQUIP_SLOTS; i++) {
        if (r->equip[i].id == id) {
            return r->equip[i].level;
        }
    }
    return 0;
}

/* Copies of a card in effect: physical copies plus Arwing Blueprints pointing at it. A Blueprint copies the first
 * card to its right (skipping other Blueprints). */
int od_passive_count(const OdRun* r, int id) {
    int i;
    int n = 0;
    if (id == OD_PS_NONE) {
        return 0;
    }
    for (i = 0; i < OD_PASSIVE_SLOTS; i++) {
        if (r->passive[i] == id) {
            n++;
        } else if (r->passive[i] == OD_PS_BLUEPRINT && id != OD_PS_BLUEPRINT) {
            int j = i + 1;
            while (j < OD_PASSIVE_SLOTS && r->passive[j] == OD_PS_BLUEPRINT) {
                j++;
            }
            if (j < OD_PASSIVE_SLOTS && r->passive[j] == id) {
                n++;
            }
        }
    }
    return n;
}

int od_has_passive(const OdRun* r, int id) {
    return od_passive_count(r, id) > 0;
}

int od_has_mod(const OdRun* r, int id) {
    int i;
    for (i = 0; i < OD_MOD_SLOTS; i++) {
        if (r->mod[i] == id && id != OD_MOD_NONE) {
            return 1;
        }
    }
    return 0;
}

int od_free_mod_slot(const OdRun* r) {
    int i;
    for (i = 0; i < OD_MOD_SLOTS; i++) {
        if (r->mod[i] == OD_MOD_NONE) {
            return i;
        }
    }
    return -1;
}

static int passive_occupied(const OdRun* r) {
    int i;
    int n = 0;
    for (i = 0; i < OD_PASSIVE_SLOTS; i++) {
        if (r->passive[i] != OD_PS_NONE) {
            n++;
        }
    }
    return n;
}

int od_free_passive_slot(const OdRun* r) {
    int i;
    for (i = 0; i < OD_PASSIVE_SLOTS; i++) {
        if (r->passive[i] == OD_PS_NONE) {
            return i;
        }
    }
    return -1;
}

int od_current_blind_kind(const OdRun* r) {
    if (r->current < 0) {
        return OD_BLIND_SMALL;
    }
    if (r->current > OD_BLIND_BOSS) {
        return OD_BLIND_BOSS;
    }
    return r->current;
}

static int boss_active(const OdRun* r, int cond) {
    return od_current_blind_kind(r) == OD_BLIND_BOSS && r->bossCond == cond && !od_has_passive(r, OD_PS_ROB_OVERRIDE);
}

/* Boss target depends on ROB's Override (no Tough Target), so refresh it whenever the cards change. */
static void retarget(OdRun* r) {
    r->target[OD_BLIND_BOSS] =
        od_blind_target_for(r->ante, OD_BLIND_BOSS, od_has_passive(r, OD_PS_ROB_OVERRIDE) ? OD_BOSS_NONE : r->bossCond);
}

/* ------------------------------------------------------------------------------------------------------------ */
/* Targets and rewards                                                                                          */
/* ------------------------------------------------------------------------------------------------------------ */

int od_blind_target_for(int ante, int kind, int bossCond) {
    static const int base[OD_ANTES_BEFORE_ENDLESS] = { 1500, 4000, 9000, 18000, 32000, 55000, 90000, 140000 };
    int v;
    int i;
    int pct = (kind == OD_BLIND_BOSS) ? 200 : (kind == OD_BLIND_BIG ? 150 : 100);

    if (ante < 1) {
        ante = 1;
    }
    if (ante <= OD_ANTES_BEFORE_ENDLESS) {
        v = base[ante - 1];
    } else {
        v = base[OD_ANTES_BEFORE_ENDLESS - 1];
        for (i = OD_ANTES_BEFORE_ENDLESS; i < ante && v < 400000000; i++) {
            v = (v / 10) * 16;
        }
        if (v > 400000000) {
            v = 400000000;
        }
    }
    v = (v / 100) * pct;
    if (kind == OD_BLIND_BOSS && bossCond == OD_BOSS_TOUGH_TARGET) {
        v = (v / 4) * 5;
    }
    v = (v / 100) * 100;
    if (v > 1000000000) {
        v = 1000000000;
    }
    return v;
}

static int is_shop_equip(int id);

int od_blind_reward(int kind) {
    return kind == OD_BLIND_BOSS ? 5 : (kind == OD_BLIND_BIG ? 4 : 3);
}

/* ------------------------------------------------------------------------------------------------------------ */
/* Planning an ante                                                                                             */
/* ------------------------------------------------------------------------------------------------------------ */

static void plan_ante(OdRun* r) {
    int idx[32];
    int n = od_pool_size();
    int i;

    if (n > 32) {
        n = 32;
    }
    for (i = 0; i < n; i++) {
        idx[i] = i;
    }
    /* partial Fisher-Yates: first three entries are distinct stages */
    for (i = 0; i < OD_BLINDS_PER_ANTE; i++) {
        int j = i + od_rand_range(r, n - i);
        int t = idx[i];
        idx[i] = idx[j];
        idx[j] = t;
        r->stage[i] = od_pool_stage(idx[i]);
        r->blindState[i] = OD_BLIND_UPCOMING;
        r->tag[i] = OD_TAG_NONE;
    }
    r->bossCond = 1 + od_rand_range(r, OD_BOSS_COUNT - 1);
    for (i = 0; i < OD_BLINDS_PER_ANTE; i++) {
        r->target[i] = od_blind_target_for(r->ante, i, r->bossCond);
    }
    retarget(r);
    r->tag[OD_BLIND_SMALL] = od_rand_range(r, 2) ? OD_TAG_REROLLS : OD_TAG_CREDITS;
    r->tag[OD_BLIND_BIG] = od_rand_range(r, 2) ? OD_TAG_REROLLS : OD_TAG_CREDITS;
    r->current = 0;
    r->endless = r->ante > OD_ANTES_BEFORE_ENDLESS;
}

/* ------------------------------------------------------------------------------------------------------------ */
/* Meta / run start                                                                                             */
/* ------------------------------------------------------------------------------------------------------------ */

void od_meta_init(OdMeta* m) {
    m->bestAnte = 0;
    m->bestScore = 0;
    m->runsPlayed = 0;
}

void od_run_start(OdRun* r, OdMeta* m, unsigned int seed) {
    int i;
    unsigned char* p = (unsigned char*) r;
    for (i = 0; i < (int) sizeof(OdRun); i++) {
        p[i] = 0;
    }
    r->seed = seed ? seed : 0x9E3779B9u;
    /* decorrelate low-entropy seeds */
    for (i = 0; i < 8; i++) {
        od_rand(r);
    }
    r->ante = 1;
    r->credits = 4;
    r->equip[OD_SLOT_LASER].id = OD_EQ_BASIC_LASER;
    r->equip[OD_SLOT_BOMB].id = OD_EQ_BOMB_RACK;
    r->equip[OD_SLOT_HULL].id = OD_EQ_STOCK_HULL;
    r->equip[OD_SLOT_ENGINE].id = OD_EQ_STOCK_ENGINE;
    for (i = 0; i < OD_EQUIP_SLOTS; i++) {
        r->equip[i].level = 1;
    }
    plan_ante(r);
    r->phase = OD_PHASE_BLIND_SELECT;
}

/* ------------------------------------------------------------------------------------------------------------ */
/* Scoring helpers                                                                                              */
/* ------------------------------------------------------------------------------------------------------------ */

static int clamp_i(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

int od_combo_window(const OdRun* r) {
    int w = OD_COMBO_WINDOW_TICKS;
    if (od_has_passive(r, OD_PS_STEADY_AIM)) {
        w += 45;
    }
    if (boss_active(r, OD_BOSS_FRAIL_COMBO)) {
        w /= 2;
    }
    return w + r->live.salvCombat;
}

/* Global tuning knob for the additive "+N Mult" Flight Cards (100 = as written on the cards). */
#define OD_CARD_MULT_PCT 100

/* m * pct / 100 without overflow or 64-bit maths. */
/* Andross's Secret Formula: equipment chip bonuses are 50% stronger */
static int eq_scale(const OdRun* r, int v) {
    return od_has_mod(r, OD_MOD_ANDROSS_FORMULA) ? (v * 3) / 2 : v;
}

void od_pop(OdRun* r, int kind, int val) {
    r->live.popKind = kind;
    r->live.popVal = val;
    r->live.popSeq = (r->live.popSeq + 1) & 0xFFFF;
}

static int mulx(int m, int pct) {
    int v = (m / 100) * pct + ((m % 100) * pct) / 100;
    return clamp_i(v, 100, OD_MAX_MULT_X100);
}

static int is_fib_level(int lv) {
    return lv == 1 || lv == 2 || lv == 3 || lv == 5 || lv == 8;
}

static int popcount3(int v) {
    return (v & 1) + ((v >> 1) & 1) + ((v >> 2) & 1);
}

/* Current multiplier (x100). `extra` is an additive bonus specific to the scoring event. */

/* ---- Active Ability effects (table driven) ----
 * Every ability is a row: what it adds to each kill, how it defends, what it pays when it ends or every second, and
 * what it hands to the game glue on activation. The game-world half (bombs, shield) goes through bombReq/healReq. */
typedef struct {
    int id;
    int chips;      /* +chips on every kill while active */
    int bonusPct;   /* +% points on every kill while active */
    int multAdd;    /* +Mult (x100) while active */
    int absorb;     /* 1: every hit is ignored while active, 2: intercepts abCount hits, 3: absorbs hits into abCharge */
    int absorbCount;
    int burst;      /* pays this many kills' worth when it ends */
    int pulse;      /* pays this many kills' worth every second while active */
    int bombs;      /* smart bombs added on activation */
    int freezeCombo;
    int dmgPct;     /* damage taken while active, in percent (0 = no change) */
    int creditEvery;/* every Nth kill pays a credit */
    int markEvery;  /* re-arm the x3 mark every N seconds */
    int deadEye;    /* pays +50% of everything scored while active when it ends */
} OdAbFx;

static const OdAbFx sAbFx[] = {
    { OD_AB_TRUE_LASER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { OD_AB_CLUSTER_BOMB, 0, 0, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 0 },
    { OD_AB_TESLA_CANNON, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { OD_AB_ORBITAL_STRIKE, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { OD_AB_RAILGUN, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { OD_AB_SWARM_MISSILES, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { OD_AB_DEAD_EYE, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { OD_AB_TIME_BREAK, 0, 0, 0, 0, 0, 0, 0, 0, 1, 50, 0, 0, 0 },
    { OD_AB_GHOST_PROTOCOL, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { OD_AB_GRAVITY_WELL, 30, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { OD_AB_FALCO, 15, 25, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { OD_AB_SLIPPY, 0, 0, 50, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { OD_AB_PEPPY, 0, 0, 0, 2, 3, 0, 0, 0, 0, 0, 0, 0, 0 },
    { OD_AB_LAST_CALL, 0, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 0, 0 },
    { OD_AB_WING_FORMATION, 0, 50, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { OD_AB_TARGET_DESIGNATION, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0 },
    { OD_AB_WINGMAN_BARRAGE, 0, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 0, 0 },
    { OD_AB_PHANTOM_SQUADRON, 0, 100, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { OD_AB_ENERGY_ABSORPTION, 0, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { OD_AB_NOVA_BURST, 0, 0, 0, 0, 0, 14, 0, 0, 0, 0, 0, 0, 0 },
    { OD_AB_WARP_STEP, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { OD_AB_HIJACK_PROTOCOL, 0, 100, 0, 0, 0, 0, 0, 0, 0, 0, 5, 0, 0 },
};

static void ab_pay(OdRun* r, int kills);

static const OdAbFx* ab_fx(const OdRun* r) {
    unsigned int i;
    if (r->active < OD_AB_TRUE_LASER) {
        return 0;
    }
    for (i = 0; i < sizeof(sAbFx) / sizeof(sAbFx[0]); i++) {
        if (sAbFx[i].id == r->active) {
            return &sAbFx[i];
        }
    }
    return 0;
}

/* the effect of the equipped ability, only while it is running */
static const OdAbFx* ab_live(const OdRun* r) {
    return r->live.abLeft > 0 ? ab_fx(r) : 0;
}

static int calc_mult(const OdRun* r, int extra) {
    const OdLive* L = &r->live;
    int need = od_has_passive(r, OD_PS_FOUR_WING) ? 4 : 5;
    int add = 0;
    int c;
    int m;
    int i;

    c = od_passive_count(r, OD_PS_FALCO_EGO);
    if (c > 0) {
        int others = passive_occupied(r) - 1;
        add += c * 300 * (others > 0 ? others : 0);
    }
    if (L->formationKills >= 2) {
        add += 800 * od_passive_count(r, OD_PS_FORMATION_ACE);
    }
    if (L->burstKills >= 3) {
        add += 1200 * od_passive_count(r, OD_PS_TRIPLE_THREAT);
    }
    if (popcount3(L->typesMask) >= 2) {
        add += 1000 * od_passive_count(r, OD_PS_DOUBLE_TROUBLE);
    }
    if (L->tierRun >= need) {
        add += 1200 * od_passive_count(r, OD_PS_STRAIGHT_SHOOTER);
    }
    if (L->formationKills >= need) {
        add += 1000 * od_passive_count(r, OD_PS_TARGET_SPECIALIST);
    }
    c = od_passive_count(r, OD_PS_WOLFS_RIVALRY);
    if (c > 0) {
        add += c * 500 * ((L->combo >= 20) + (L->combo >= 40) + (L->combo >= 60));
    }
    c = od_passive_count(r, OD_PS_FORMATION_GEOMETRY);
    if (c > 0 && L->formationKills >= 2) {
        static const int fg[6] = { 0, 0, 200, 400, 700, 1100 };
        add += c * fg[clamp_i(L->formationKills, 2, 5)];
    }
    add = (add / 100) * OD_CARD_MULT_PCT;
    if (L->combo > 0) {
        add += L->bankMultX100;
    }
    c = od_equip_level(r, OD_EQ_TACHYON_DRIVE);
    if (c > 0) {
        add += clamp_i(L->cleanKills, 0, 100) * 8 * c;
    }
    if (od_has_mod(r, OD_MOD_BLACK_HOLE)) {
        add += clamp_i(L->kills, 0, 400) * 4;
    }
    if (od_has_mod(r, OD_MOD_VENOMIAN_TECH)) {
        add += clamp_i(r->venomX100, 0, 3000);
    }

    if (L->abPerfect > 0 && L->abLeft > 0 && r->active == OD_AB_PERFECT_RUN) {
        add += clamp_i((L->abPerfect / OD_TICKS_PER_SEC) * 50, 0, 600);
    }
    {
        const OdAbFx* afx = ab_live(r);
        if (afx != 0) {
            add += afx->multAdd;
        }
    }
    m = 100 + L->combo * 25 + L->flatMultX100 + add + extra;
    m = clamp_i(m, 100, OD_MAX_MULT_X100);

    if (od_has_passive(r, OD_PS_HOT_STREAK) && L->combo >= 10) {
        m = mulx(m, 150);
    }
    if (od_has_passive(r, OD_PS_OVERDRIVE_CORE) && L->ticksSinceDamage >= 10 * OD_TICKS_PER_SEC) {
        m = mulx(m, 200);
    }
    c = od_passive_count(r, OD_PS_EMPTY_COCKPIT);
    for (i = 0; i < c; i++) {
        m = mulx(m, 100 * (OD_PASSIVE_SLOTS - passive_occupied(r) + 1));
    }
    if (r->astroX > 0 && od_has_passive(r, OD_PS_ASTRO_SURVEYOR)) {
        m = mulx(m, 100 + r->astroX);
    }
    if (r->expX > 0 && od_has_passive(r, OD_PS_EXPERIMENTAL_ENGINE)) {
        m = mulx(m, 100 + r->expX);
    }
    if (L->repeatStage) {
        c = od_passive_count(r, OD_PS_REPEAT_OFFENDER);
        for (i = 0; i < c; i++) {
            m = mulx(m, 300);
        }
    }
    c = od_passive_count(r, OD_PS_CORNERIAN_ARSENAL);
    if (c > 0) {
        int unc = 0;
        for (i = 0; i < OD_PASSIVE_SLOTS; i++) {
            if (r->passive[i] != OD_PS_NONE && od_passive_def(r->passive[i])->rarity == OD_RARITY_UNCOMMON) {
                unc++;
            }
        }
        for (i = 0; i < c * unc; i++) {
            m = mulx(m, 150);
        }
    }
    if (r->campfireX > 0 && od_has_passive(r, OD_PS_AFTERBURNER_CORE)) {
        m = mulx(m, 100 + r->campfireX);
    }
    if (r->active == OD_AB_HYPERDRIVE && L->abLeft > 0) {
        m = mulx(m, 150);
    }
    if (od_has_mod(r, OD_MOD_ACE_PILOT)) {
        m = mulx(m, 100 + 4 * clamp_i(L->combo, 0, 50));
    }
    if (od_has_mod(r, OD_MOD_SCORE_MULT)) {
        m = mulx(m, 150);
    }
    if (od_has_mod(r, OD_MOD_BERSERKER)) {
        m = mulx(m, 100 + (100 - clamp_i(L->shieldPct, 0, 100)));
    }
    if (od_has_mod(r, OD_MOD_LAST_STAND_CRIT) && L->shieldPct < 25) {
        m = mulx(m, 200);
    }
    if (od_has_mod(r, OD_MOD_WOLFS_EYE) && r->bossesCleared > 0) {
        m = mulx(m, 100 + 25 * clamp_i(r->bossesCleared, 0, 40));
    }
    if (r->momentumStreak > 0) {
        c = od_passive_count(r, OD_PS_MOMENTUM);
        for (i = 0; i < c; i++) {
            m = mulx(m, 100 + 20 * r->momentumStreak);
        }
    }
    if (L->assists > 0) {
        c = od_passive_count(r, OD_PS_ROAD_TO_VENOM);
        for (i = 0; i < c; i++) {
            m = mulx(m, 100 + 50 * L->assists);
        }
    }
    return clamp_i(m, 100, OD_MAX_MULT_X100);
}

int od_hud_mult_x100(const OdRun* r) {
    return calc_mult(r, 0);
}

int od_hud_chips(const OdRun* r) {
    int c = 10;
    int afterburnerSteps = r->live.stageTicks / (10 * OD_TICKS_PER_SEC);
    c += eq_scale(r, 2 * od_equip_level(r, OD_EQ_BASIC_LASER) + 4 * od_equip_level(r, OD_EQ_TWIN_LENS) +
                         6 * od_equip_level(r, OD_EQ_HYPER_CORE) + od_equip_level(r, OD_EQ_AFTERBURNER) * afterburnerSteps);
    if (od_has_passive(r, OD_PS_SLIPPYS_WORKSHOP)) {
        c += r->workshopBonus;
    }
    if (od_has_passive(r, OD_PS_ACE_PILOT) && r->live.damageTaken == 0) {
        c += 3;
    }
    if (od_has_passive(r, OD_PS_BANKED)) {
        c += r->credits / 10;
    }
    c += r->live.salvChips;
    c += (r->live.slipKills / 5) * 2 * od_passive_count(r, OD_PS_SLIPSTREAM);
    c += r->combatBonus * od_passive_count(r, OD_PS_COMBAT_TRAINING);
    c += r->cloneBonus * od_passive_count(r, OD_PS_CLONING_BAY);
    return clamp_i(c, 0, OD_MAX_CHIPS);
}

static int points_for(int chips, int multX100) {
    int whole = multX100 / 100;
    int frac = multX100 % 100;
    chips = clamp_i(chips, 0, OD_MAX_CHIPS);
    return chips * whole + (chips * frac) / 100;
}

static void add_points(OdRun* r, int* bucket, int pts) {
    if (pts < 0) {
        pts = 0;
    }
    if (r->live.score > OD_MAX_SCORE - pts) {
        pts = OD_MAX_SCORE - r->live.score;
    }
    r->live.score += pts;
    *bucket += pts;
    r->live.lastPoints = pts;
    if (r->live.score >= r->target[r->current]) {
        r->live.targetReached = 1;
    }
}

static void hist_push(OdRun* r, int kind, int pts, int chips, int mult) {
    OdLive* L = &r->live;
    int i;
    if (pts <= 0) {
        return;
    }
    if (L->histCount > 0 && L->histKind[0] == kind && L->histAge[0] < 30) { /* merge quick repeats */
        L->histPts[0] = (pts > OD_MAX_SCORE - L->histPts[0]) ? OD_MAX_SCORE : L->histPts[0] + pts;
        L->histN[0]++;
        L->histAge[0] = 0;
        L->histChips[0] = chips;
        L->histMult[0] = mult;
        return;
    }
    if (L->histCount < OD_HIST) {
        L->histCount++;
    }
    for (i = L->histCount - 1; i > 0; i--) {
        L->histKind[i] = L->histKind[i - 1];
        L->histPts[i] = L->histPts[i - 1];
        L->histN[i] = L->histN[i - 1];
        L->histAge[i] = L->histAge[i - 1];
        L->histChips[i] = L->histChips[i - 1];
        L->histMult[i] = L->histMult[i - 1];
    }
    L->histKind[0] = kind;
    L->histPts[0] = pts;
    L->histN[0] = 1;
    L->histAge[0] = 0;
    L->histChips[0] = chips;
    L->histMult[0] = mult;
}

int od_combo_timer_pct(const OdRun* r) {
    int window = od_combo_window(r) * (r->active == OD_AB_COMBO_ACCELERATOR && r->live.abLeft > 0 ? 2 : 1);
    if (r->live.combo <= 0 || window <= 0) {
        return 0;
    }
    return clamp_i((r->live.comboTimer * 100) / window, 0, 100);
}

/* Time Dilation: scoring events repeat during Boss Blinds. */
static int event_reps(const OdRun* r) {
    if (od_current_blind_kind(r) == OD_BLIND_BOSS) {
        return 1 + od_passive_count(r, OD_PS_TIME_DILATION);
    }
    return 1;
}

/* ------------------------------------------------------------------------------------------------------------ */
/* Scoring events                                                                                               */
/* ------------------------------------------------------------------------------------------------------------ */

void od_event_kills(OdRun* r, int n) {
    int k;
    int before = r->live.score;
    int bombKill;
    int reps;
    int echoes = 0; /* Double or Nothing: extra full kills awarded this batch */

    if (r->phase != OD_PHASE_STAGE) {
        return;
    }
    n = clamp_i(n, 0, 200);
    if (n == 0) {
        return;
    }
    bombKill = r->live.ticksSinceBomb < OD_BOMB_KILL_WINDOW;
    reps = event_reps(r);

    /* context shared by every kill in this batch */
    r->live.formationKills += n;
    r->live.burstKills += n;
    r->live.ticksSinceKill = 0;
    r->live.typesMask |= bombKill ? 4 : (n >= 2 ? 2 : 1);

    for (k = 0; k < n + echoes; k++) {
        int chips;
        int rp;
        int extra = 0;
        int zeroKill = 0;
        int repsK;
        int arc = od_equip_level(r, OD_EQ_ARC_CANNON);
        int tier;

        /* Double or Nothing: each real kill is a coin flip. Heads: it counts as 2 kills (the echo is a full
         * kill, so combo, objectives and every per-kill effect trigger twice). Tails: it scores 0 points but
         * still counts as a kill. Echo kills are never rolled again. */
        if (od_has_mod(r, OD_MOD_DOUBLE_OR_NOTHING) && k < n) {
            if (od_rand_range(r, 2) == 0) {
                echoes++;
                r->live.formationKills++;
                r->live.burstKills++;
                od_pop(r, OD_POP_JACKPOT, 0);
            } else {
                zeroKill = 1;
                od_pop(r, OD_POP_NOPE, 0);
            }
        }

        r->live.kills++;
        r->live.combo++;
        r->live.slipKills = clamp_i(r->live.slipKills + 1, 0, 100000);
        r->live.reflexKills++;
        if (r->live.reflexKills % 5 == 0 && od_has_passive(r, OD_PS_COMBAT_REFLEXES)) {
            r->live.flatMultX100 =
                clamp_i(r->live.flatMultX100 + 100 * od_passive_count(r, OD_PS_COMBAT_REFLEXES), 0, OD_MAX_MULT_X100 / 2);
        }
        r->live.comboTimer = od_combo_window(r) * (r->active == OD_AB_COMBO_ACCELERATOR && r->live.abLeft > 0 ? 2 : 1);
        if (r->live.combo > r->live.bestCombo) {
            r->live.bestCombo = r->live.combo;
        }
        /* combo tiers (every 3 combo) for Straight Shooter */
        tier = (r->live.combo + 2) / 3;
        if (tier > r->live.lastTier) {
            if (tier == r->live.lastTier + 1 || od_has_passive(r, OD_PS_SHORTCUT_DRIVE)) {
                r->live.tierRun++;
            } else {
                r->live.tierRun = 1;
            }
        } else if (tier < r->live.lastTier) {
            r->live.tierRun = 1;
        }
        r->live.lastTier = tier;

        if (bombKill && od_has_passive(r, OD_PS_THERMAL_CHARGE)) {
            r->live.flatMultX100 = clamp_i(r->live.flatMultX100 + 50, 0, OD_MAX_MULT_X100 / 2);
        }

        chips = od_hud_chips(r);
        if (od_has_mod(r, OD_MOD_KILL_STREAK)) {
            chips += clamp_i(r->live.combo / 2, 0, 100);
        }
        if (r->active == OD_AB_OVERKILL && r->live.abLeft > 0) {
            chips += 20;
        }
        if (ab_live(r) != 0) {
            chips += ab_live(r)->chips;
        }
        if (arc > 0) {
            r->live.killsSinceArc++;
            if (r->live.killsSinceArc >= 5) {
                r->live.killsSinceArc = 0;
                chips += eq_scale(r, 25 * arc);
            }
        }
        if (bombKill) {
            chips += eq_scale(r, 3 * od_equip_level(r, OD_EQ_CLUSTER_BOMB));
        }
        if (od_equip_level(r, OD_EQ_PLASMA_REPEATER) > 0 && r->live.combo % 4 == 0) {
            chips += eq_scale(r, 12 * od_equip_level(r, OD_EQ_PLASMA_REPEATER));
        }
        if (od_equip_level(r, OD_EQ_TWIN_NOVA) > 0 && r->live.formationKills >= 2) {
            chips += eq_scale(r, 8 * od_equip_level(r, OD_EQ_TWIN_NOVA));
        }
        if (bombKill && od_equip_level(r, OD_EQ_SEEKER_PAYLOAD) > 0) {
            int sk = od_equip_level(r, OD_EQ_SEEKER_PAYLOAD);
            r->live.flatMultX100 = clamp_i(r->live.flatMultX100 + 30 * sk, 0, OD_MAX_MULT_X100 / 2);
            r->live.comboTimer = clamp_i(r->live.comboTimer + 15 * sk, 0, od_combo_window(r) * 2);
        }
        if (od_equip_level(r, OD_EQ_BIO_ARMOR) > 0 && r->live.combo % 10 == 0) {
            r->live.healReq = clamp_i(r->live.healReq + 4 + 4 * od_equip_level(r, OD_EQ_BIO_ARMOR), 0, 255);
        }
        r->live.cleanKills = clamp_i(r->live.cleanKills + 1, 0, 100000);
        if (od_has_passive(r, OD_PS_LUCKY_STAR) && od_rand_range(r, 5) == 0) {
            chips *= 2;
        }
        if (is_fib_level(r->equip[OD_SLOT_LASER].level)) {
            extra += 800 * od_passive_count(r, OD_PS_LUCKY_64);
        }
        repsK = reps;
        if (r->live.kills % 10 == 0) {
            repsK += od_passive_count(r, OD_PS_AFTERIMAGE);
        }
        for (rp = 0; rp < repsK; rp++) {
            int pts = points_for(chips, calc_mult(r, extra));
            r->live.evChips = chips;
            r->live.evMult = calc_mult(r, extra);
            if (rp == 0 && od_equip_level(r, OD_EQ_RAIL_ACCELERATOR) > 0 && r->live.kills % 10 == 0) {
                pts = (clamp_i(pts, 0, OD_MAX_SCORE / 4) * (150 + 50 * od_equip_level(r, OD_EQ_RAIL_ACCELERATOR))) / 100;
            }
            if (r->live.gfLeft > 0) {
                pts = clamp_i(pts, 0, OD_MAX_SCORE / 2) * 2;
            }
            if (bombKill && od_equip_level(r, OD_EQ_MIRV_LAUNCHER) > 0 && od_rand_range(r, 3) == 0) {
                int ml = od_equip_level(r, OD_EQ_MIRV_LAUNCHER);
                pts += (clamp_i(pts, 0, OD_MAX_SCORE / 8) * ml) / 2;
            }
            if (rp == 0 && r->active == OD_AB_BOUNTY_HUNTER && r->live.abMark && !r->live.abWorld) {
                r->live.abMark = 0;
                pts = clamp_i(pts, 0, OD_MAX_SCORE / 3) * 3;
                od_pop(r, OD_POP_X3, 3);
            }
            if (rp == 0 && r->active == OD_AB_HIGH_ROLLER && r->live.abRollLeft > 0) {
                pts = (clamp_i(pts, 0, OD_MAX_SCORE / 2) * r->live.abRollMult) / 100;
                od_pop(r, r->live.abRollMult >= 100 ? OD_POP_ROLL_X2 : OD_POP_ROLL_HALF, r->live.abRollLeft - 1);
                if (--r->live.abRollLeft == 0) {
                    r->live.abLeft = 0;
                }
            }
            if (rp == 0 && r->active == OD_AB_TARGET_DESIGNATION && r->live.abMark && r->live.abLeft > 0) {
                r->live.abMark = 0;
                pts = clamp_i(pts, 0, OD_MAX_SCORE / 3) * 3;
            }
            if (ab_live(r) != 0 && ab_live(r)->bonusPct > 0) {
                pts += clamp_i(pts, 0, OD_MAX_SCORE / 4) * ab_live(r)->bonusPct / 100;
            }
            if (rp == 0 && r->active == OD_AB_ENERGY_ABSORPTION && r->live.abCharge > 0) {
                pts = clamp_i(pts, 0, OD_MAX_SCORE / 6) * (1 + r->live.abCharge);
                od_pop(r, OD_POP_ENERGY, r->live.abCharge);
                r->live.abCharge = 0;
            }
            if (r->live.abLeft > 0) {
                switch (r->active) {
                    case OD_AB_OVERKILL:
                    case OD_AB_FALCO:
                    case OD_AB_PHANTOM_SQUADRON:
                    case OD_AB_WING_FORMATION:
                    case OD_AB_GRAVITY_WELL:
                    case OD_AB_HYPERDRIVE:
                    case OD_AB_SLIPPY:
                        od_pop(r, OD_POP_ABKILL, r->active);
                        break;
                    default:
                        break;
                }
            }
            if (zeroKill) {
                pts = 0;
            }
            add_points(r, &r->live.scoreCombat, pts);
            if (ab_live(r) != 0 && ab_live(r)->deadEye) {
                r->live.abAccum = clamp_i(r->live.abAccum + clamp_i(pts, 0, OD_MAX_SCORE / 8), 0, OD_MAX_SCORE / 2);
            }
        }
        if (ab_live(r) != 0 && ab_live(r)->creditEvery > 0 && (++r->live.killsSinceHijack % ab_live(r)->creditEvery) == 0) {
            r->credits++;
            r->creditsEarned++;
            od_pop(r, OD_POP_CREDIT, 1);
        }
        if (od_has_mod(r, OD_MOD_COMBO_BREAKER) && r->live.combo > 0 && r->live.combo % 10 == 0) {
            add_points(r, &r->live.scoreCombat, clamp_i(points_for(chips, calc_mult(r, extra)), 0, OD_MAX_SCORE / 4) * 3);
        }
        if (r->live.kills % 6 == 0 && od_has_passive(r, OD_PS_LOADED_DICE) && !zeroKill) {
            add_points(r, &r->live.scoreCombat,
                       (clamp_i(points_for(chips, calc_mult(r, extra)), 0, OD_MAX_SCORE / 4) / 2) * od_passive_count(r, OD_PS_LOADED_DICE));
        }
        if (od_has_mod(r, OD_MOD_GOLDEN_ARWING) && ++r->live.killsSinceGolden >= 10) {
            r->live.killsSinceGolden = 0;
            r->credits++;
            r->creditsEarned++;
        }
        if (od_has_mod(r, OD_MOD_GOD_OF_CORNERIA) && ++r->live.killsSinceGod >= 50) {
            r->live.killsSinceGod = 0;
            add_points(r, &r->live.scoreCombat, clamp_i(points_for(chips, calc_mult(r, extra)), 0, OD_MAX_SCORE / 16) * 15);
        }
        if (od_has_mod(r, OD_MOD_VAMPIRE) && ++r->live.killsSinceVamp >= 10) {
            r->live.killsSinceVamp = 0;
            r->live.healReq = clamp_i(r->live.healReq + 16, 0, 255);
        }
        if (od_has_mod(r, OD_MOD_INF_BOMBARDMENT) && ++r->live.killsSinceBomb >= 12) {
            r->live.killsSinceBomb = 0;
            r->live.bombReq = clamp_i(r->live.bombReq + 1, 0, 9);
        }

        /* Cloning Bay: only the first kill of a blind, and only if it was a lone kill */
        if (!r->live.firstDone) {
            r->live.firstDone = 1;
            if (n == 1 && od_has_passive(r, OD_PS_CLONING_BAY)) {
                int cl = od_passive_count(r, OD_PS_CLONING_BAY);
                r->cloneBonus = clamp_i(r->cloneBonus + od_hud_chips(r) - r->cloneBonus * cl, 0, 1500);
            }
        }
        if (od_has_passive(r, OD_PS_COMBAT_TRAINING)) {
            r->combatBonus = clamp_i(r->combatBonus + 5 * od_passive_count(r, OD_PS_COMBAT_TRAINING), 0, 2000);
        }

        if (od_has_passive(r, OD_PS_SCRAP_MAGNET)) {
            r->live.killsSinceScrap++;
            if (r->live.killsSinceScrap >= 20) {
                r->live.killsSinceScrap = 0;
                r->credits++;
                r->creditsEarned++;
            }
        }
    }
    r->live.lastPoints = r->live.score - before;
    hist_push(r, bombKill ? OD_H_BOMB : (r->live.burstKills >= 3 ? OD_H_TRIPLE : (r->live.formationKills >= 2 ? OD_H_FORMATION : OD_H_KILL)),
              r->live.score - before, r->live.evChips, r->live.evMult);
}

/* pay "n kills' worth" of the current chips x mult (ability bursts, pulses and strikes) */
static void ab_pay(OdRun* r, int kills) {
    int rp;
    int before = r->live.score;
    for (rp = 0; rp < event_reps(r); rp++) {
        add_points(r, &r->live.scoreSkill, clamp_i(points_for(od_hud_chips(r), calc_mult(r, 0)), 0, OD_MAX_SCORE / 20) * kills);
    }
    hist_push(r, OD_H_ABILITY, r->live.score - before, od_hud_chips(r) * kills, calc_mult(r, 0));
}

int od_event_damage(OdRun* r) {
    int plating;
    if (r->phase != OD_PHASE_STAGE) {
        return 0;
    }
    if (r->active == OD_AB_OVERDRIVE_SHIELD && r->live.abLeft > 0) {
        return 1; /* Overdrive Shield absorbs it */
    }
    if (ab_live(r) != 0) {
        const OdAbFx* fx = ab_live(r);
        if (fx->absorb == 1) {
            return 1; /* every hit is ignored */
        }
        if (fx->absorb == 2 && r->live.abAbsorb > 0) {
            od_pop(r, OD_POP_INTERCEPT, r->live.abAbsorb - 1);
            if (--r->live.abAbsorb == 0) {
                r->live.abLeft = 0;
            }
            return 1;
        }
        if (fx->absorb == 3) {
            r->live.abCharge = clamp_i(r->live.abCharge + 1, 0, 5);
            return 1;
        }
    }
    if (r->active == OD_AB_PERFECT_RUN && r->live.abLeft > 0) {
        r->live.abPerfect = 0;
        r->live.abLeft = 0; /* a hit ends Perfect Run (the cooldown keeps running) */
    }
    if (r->live.ablativeUsed < od_equip_level(r, OD_EQ_ABLATIVE_HULL)) {
        r->live.ablativeUsed++;
        return 1;
    }
    r->live.damageTaken++;
    r->live.ticksSinceDamage = 0;
    r->live.cleanKills = 0;
    r->live.slipKills = 0;
    if (r->live.empLeft > 0) {
        /* EMP Warhead: the combo survives this hit */
    } else if (od_has_mod(r, OD_MOD_QUICK_RECOVERY)) {
        r->live.combo = (r->live.combo / 4) * 3;
        r->live.tierRun = 0;
        r->live.lastTier = 0;
    } else {
        r->live.combo /= 2;
        r->live.tierRun = 0;
        r->live.lastTier = 0;
    }
    if (od_equip_level(r, OD_EQ_KINETIC_CONVERTER) > 0) {
        int before = r->live.score;
        int pts = points_for(eq_scale(r, 40 * od_equip_level(r, OD_EQ_KINETIC_CONVERTER)), calc_mult(r, 0));
        add_points(r, &r->live.scoreSkill, pts);
        hist_push(r, OD_H_SKILL, r->live.score - before, eq_scale(r, 40 * od_equip_level(r, OD_EQ_KINETIC_CONVERTER)), calc_mult(r, 0));
    }
    if (od_equip_level(r, OD_EQ_REFLECTIVE_ARMOR) > 0) {
        r->live.reflectStored = clamp_i(r->live.reflectStored + 1, 0, 10);
    }
    plating = od_equip_level(r, OD_EQ_REACTIVE_PLATING);
    if (plating > 0) {
        r->live.flatMultX100 = clamp_i(r->live.flatMultX100 + 100 * plating, 0, OD_MAX_MULT_X100 / 2);
    }
    return 0;
}

void od_event_bomb_used(OdRun* r) {
    if (r->phase == OD_PHASE_STAGE) {
        r->live.ticksSinceBomb = 0;
        if (od_has_passive(r, OD_PS_SALVAGE_PROTOCOL)) {
            int sc = od_passive_count(r, OD_PS_SALVAGE_PROTOCOL);
            int pick = od_rand_range(r, 3);
            if (pick == 0) {
                r->live.salvChips = clamp_i(r->live.salvChips + 5 * sc, 0, 2000);
            } else if (pick == 1) {
                r->live.flatMultX100 = clamp_i(r->live.flatMultX100 + 50 * sc, 0, OD_MAX_MULT_X100 / 2);
            } else {
                r->live.salvCombat = clamp_i(r->live.salvCombat + 30 * sc, 0, 600);
            }
        }
        if (od_equip_level(r, OD_EQ_EMP_WARHEAD) > 0) {
            r->live.empLeft = (3 + od_equip_level(r, OD_EQ_EMP_WARHEAD)) * OD_TICKS_PER_SEC;
        }
        if (od_equip_level(r, OD_EQ_PLANET_BUSTER) > 0) {
            r->live.flatMultX100 =
                clamp_i(r->live.flatMultX100 + 50 * od_equip_level(r, OD_EQ_PLANET_BUSTER), 0, OD_MAX_MULT_X100 / 2);
        }
    }
}

void od_event_assist(OdRun* r) {
    if (r->phase == OD_PHASE_STAGE && r->live.assists < 100) {
        r->live.assists++;
    }
}

int od_try_last_stand(OdRun* r) {
    int i;
    if (r->phase != OD_PHASE_STAGE || r->live.score < r->target[r->current] / 4) {
        return 0;
    }
    for (i = 0; i < OD_PASSIVE_SLOTS; i++) {
        if (r->passive[i] == OD_PS_LAST_STAND) {
            r->passive[i] = OD_PS_NONE;
            r->passiveAge[i] = 0;
            return 1;
        }
    }
    for (i = 0; i < OD_PASSIVE_SLOTS; i++) { /* only a Blueprint copy: the Blueprint is what burns out */
        if (r->passive[i] == OD_PS_BLUEPRINT && od_passive_count(r, OD_PS_LAST_STAND) > 0) {
            int j = i + 1;
            while (j < OD_PASSIVE_SLOTS && r->passive[j] == OD_PS_BLUEPRINT) {
                j++;
            }
            if (j < OD_PASSIVE_SLOTS && r->passive[j] == OD_PS_LAST_STAND) {
                r->passive[i] = OD_PS_NONE;
                r->passiveAge[i] = 0;
                return 1;
            }
        }
    }
    return 0;
}

void od_set_shield_pct(OdRun* r, int pct) {
    r->live.shieldPct = clamp_i(pct, 0, 100);
}

int od_emergency_check(OdRun* r, int shields) {
    if (r->phase == OD_PHASE_STAGE && od_has_mod(r, OD_MOD_EMERGENCY_SHIELD) && !r->live.emergencyUsed && shields > 0 &&
        shields < 64) {
        r->live.emergencyUsed = 1;
        return 1;
    }
    return 0;
}

int od_try_revive(OdRun* r, int* shieldsOut) {
    int i;
    if (r->phase != OD_PHASE_STAGE) {
        return 0;
    }
    if (od_has_mod(r, OD_MOD_PHOENIX) && !r->live.phoenixUsed) {
        r->live.phoenixUsed = 1;
        r->live.livesLost++;
        *shieldsOut = 128;
        return 1;
    }
    for (i = 0; i < OD_MOD_SLOTS; i++) {
        if (r->mod[i] == OD_MOD_EXTRA_LIFE) {
            r->mod[i] = OD_MOD_NONE;
            r->live.livesLost++;
            *shieldsOut = 100;
            return 1;
        }
    }
    return 0;
}

int od_damage_scale_pct(const OdRun* r) {
    int pct = od_has_mod(r, OD_MOD_REINFORCED_WINGS) ? 75 : 100;
    if (ab_live(r) != 0 && ab_live(r)->dmgPct > 0) {
        pct = pct * ab_live(r)->dmgPct / 100;
    }
    return pct;
}

int od_mercy_bonus(const OdRun* r) {
    return od_has_mod(r, OD_MOD_QUICK_RECOVERY) ? 15 : 0;
}

int od_take_heal(OdRun* r) {
    int v = r->live.healReq;
    r->live.healReq = 0;
    return v;
}

int od_take_bombs(OdRun* r) {
    int v = r->live.bombReq;
    r->live.bombReq = 0;
    return v;
}

int od_take_boost(OdRun* r) {
    int v = r->live.boostReq;
    r->live.boostReq = 0;
    return v;
}

void od_event_boost(OdRun* r) {
    int vt = od_equip_level(r, OD_EQ_VECTOR_THRUSTERS);
    int bd = od_equip_level(r, OD_EQ_BUILT_DIFFERENT);
    if (r->phase != OD_PHASE_STAGE || (vt <= 0 && bd <= 0)) {
        return;
    }
    r->live.boostTicks++;
    if (r->live.boostTicks % (2 * OD_TICKS_PER_SEC) == 0) {
        int gain = 15 * vt;
        if (bd > 0) { /* Built Different: its own bonus, and every boost bonus grows 10% per cleared blind */
            gain = ((gain + 20 * bd) * (100 + 10 * clamp_i(r->blindsCleared, 0, 200))) / 100;
        }
        r->live.flatMultX100 = clamp_i(r->live.flatMultX100 + gain, 0, OD_MAX_MULT_X100 / 2);
    }
}

int od_max_shield_penalty(const OdRun* r) {
    return 64 * od_passive_count(r, OD_PS_REINFORCED_HULL);
}

void od_event_tick(OdRun* r) {
    int rp;
    int reps;
    if (r->phase != OD_PHASE_STAGE) {
        return;
    }
    r->live.stageTicks++;
    if (r->live.ticksSinceDamage < OD_FAR_TICKS) {
        r->live.ticksSinceDamage++;
    }
    if (r->live.ticksSinceBomb < OD_FAR_TICKS) {
        r->live.ticksSinceBomb++;
    }
    if (r->live.ticksSinceKill < OD_FAR_TICKS) {
        r->live.ticksSinceKill++;
    }
    if (od_has_mod(r, OD_MOD_REGEN_SHIELD) && r->live.stageTicks % OD_TICKS_PER_SEC == 0) {
        r->live.healReq = clamp_i(r->live.healReq + 3, 0, 255);
    }
    if (od_has_mod(r, OD_MOD_INF_PAYLOAD) && r->live.stageTicks % (20 * OD_TICKS_PER_SEC) == 0) {
        r->live.bombReq = clamp_i(r->live.bombReq + 1, 0, 9);
    }
    if (r->live.empLeft > 0) {
        r->live.empLeft--;
    }
    if (r->live.gfLeft > 0) {
        r->live.gfLeft--;
    }
    {
        int pl = od_equip_level(r, OD_EQ_PHASE_SHIELD);
        int ap = od_equip_level(r, OD_EQ_ANDROSS_PROTOTYPE);
        int rf = od_equip_level(r, OD_EQ_REFLECTIVE_ARMOR);
        int wc = od_equip_level(r, OD_EQ_WARP_CAPACITOR);
        int gf = od_equip_level(r, OD_EQ_GREAT_FOX_ENGINE);
        int t = r->live.stageTicks;
        if (pl > 0 && r->live.ticksSinceDamage > 0 && r->live.ticksSinceDamage % (3 * OD_TICKS_PER_SEC) == 0) {
            r->live.flatMultX100 = clamp_i(r->live.flatMultX100 + 20 * pl, 0, OD_MAX_MULT_X100 / 2);
        }
        if (ap > 0 && t % (clamp_i(28 - 3 * ap, 10, 25) * OD_TICKS_PER_SEC) == 0) {
            ab_pay(r, 2 + 2 * ap);
        }
        if (rf > 0 && t % (8 * OD_TICKS_PER_SEC) == 0 && r->live.reflectStored > 0) {
            ab_pay(r, r->live.reflectStored * rf);
            r->live.reflectStored = 0;
        }
        if (wc > 0 && t % (clamp_i(26 - 3 * wc, 8, 23) * OD_TICKS_PER_SEC) == 0) {
            r->live.boostReq = 1;
        }
        if (gf > 0 && t % (clamp_i(32 - 3 * gf, 10, 29) * OD_TICKS_PER_SEC) == 0) {
            r->live.gfLeft = (4 + gf) * OD_TICKS_PER_SEC;
        }
    }
    if (r->live.ticksSinceKill > 45) {
        r->live.formationKills = 0;
    }
    if (r->live.ticksSinceKill > 6) {
        r->live.burstKills = 0;
    }
    /* Active Ability timers */
    if (r->live.abCooldown > 0) {
        r->live.abCooldown--;
    }
    if (r->live.stageTicks % OD_TICKS_PER_SEC == 0) {
        r->live.shieldHist[(r->live.stageTicks / OD_TICKS_PER_SEC) & 7] = r->live.shieldPct;
    }
    if (r->live.abLeft > 0) {
        const OdAbFx* fx = ab_fx(r);
        if (fx != 0 && r->live.abLeft % OD_TICKS_PER_SEC == 0) {
            if (fx->pulse > 0) {
                ab_pay(r, fx->pulse);
            }
            if (fx->markEvery > 0 && (r->live.abLeft / OD_TICKS_PER_SEC) % fx->markEvery == 0) {
                r->live.abMark = 1;
            }
        }
        r->live.abPerfect++;
        r->live.abLeft--;
        if (r->live.abLeft == 0 && fx != 0) {
            if (fx->burst > 0) {
                ab_pay(r, fx->burst);
                od_pop(r, OD_POP_BURST, fx->burst);
            }
            if (fx->deadEye && r->live.abAccum > 0) {
                int bonus = r->live.abAccum / 2;
                add_points(r, &r->live.scoreSkill, bonus);
                hist_push(r, OD_H_ABILITY, bonus, r->live.abAccum / 100, 150);
            }
            r->live.abAccum = 0;
            r->live.abCharge = 0;
        }
        if (r->live.abLeft == 0) {
            if (r->active == OD_AB_OVERDRIVE_SHIELD) {
                int rp2;
                int before = r->live.score;
                for (rp2 = 0; rp2 < event_reps(r); rp2++) {
                    add_points(r, &r->live.scoreSkill,
                               clamp_i(points_for(od_hud_chips(r), calc_mult(r, 0)), 0, OD_MAX_SCORE / 5) * 5);
                }
                hist_push(r, OD_H_ABILITY, r->live.score - before, od_hud_chips(r) * 5, calc_mult(r, 0));
            }
            r->live.abMark = 0;
            r->live.abRollLeft = 0;
            r->live.abPerfect = 0;
        }
    }
    if (r->live.combo > 0 && !(r->active == OD_AB_COMBO_ACCELERATOR && r->live.abLeft > 0 && (r->live.stageTicks & 1)) &&
        !(ab_live(r) != 0 && ab_live(r)->freezeCombo)) {
        r->live.comboTimer--;
        if (r->live.comboTimer <= 0) {
            {
                int mb = od_equip_level(r, OD_EQ_MOMENTUM_BANK);
                r->live.bankMultX100 = mb > 0 ? clamp_i((r->live.combo * 25 * (15 + 10 * mb)) / 100, 0, OD_MAX_MULT_X100 / 4) : 0;
            }
            r->live.combo = 0;
            r->live.comboTimer = 0;
            r->live.tierRun = 0;
            r->live.lastTier = 0;
            r->live.histCount = 0; /* the history belongs to the combo */
        }
    }
    {
        int h;
        for (h = 0; h < r->live.histCount; h++) {
            r->live.histAge[h]++;
        }
        while (r->live.histCount > 0 && r->live.histAge[r->live.histCount - 1] > OD_HIST_FADE_TICKS) {
            r->live.histCount--;
        }
    }
    /* skill points: every 5 undamaged seconds */
    if (r->live.ticksSinceDamage > 0 && r->live.ticksSinceDamage % (5 * OD_TICKS_PER_SEC) == 0) {
        reps = event_reps(r);
        for (rp = 0; rp < reps; rp++) {
            int before = r->live.score;
            add_points(r, &r->live.scoreSkill, points_for(20, calc_mult(r, 0)));
            hist_push(r, OD_H_SKILL, r->live.score - before, 20, calc_mult(r, 0));
        }
    }
}

/* ------------------------------------------------------------------------------------------------------------ */
/* Loadout effects                                                                                              */
/* ------------------------------------------------------------------------------------------------------------ */

int od_bombs_allowed(const OdRun* r) {
    return !boss_active(r, OD_BOSS_NO_BOMBS);
}

int od_start_bombs(const OdRun* r) {
    int n = 3;
    if (!od_bombs_allowed(r)) {
        return 0;
    }
    if (r->equip[OD_SLOT_BOMB].id != OD_EQ_NONE) {
        n = 2 + r->equip[OD_SLOT_BOMB].level; /* Bomb Rack and every other bomb equipment */
    }
    return clamp_i(n, 0, 9);
}

int od_wanted_laser(const OdRun* r) {
    int l = 0;
    if (boss_active(r, OD_BOSS_SINGLE_LASER)) {
        return 0;
    }
    if (od_equip_level(r, OD_EQ_TWIN_LENS) > 0 || od_equip_level(r, OD_EQ_ARC_CANNON) > 0 ||
        od_equip_level(r, OD_EQ_PLASMA_REPEATER) > 0 || od_equip_level(r, OD_EQ_TWIN_NOVA) > 0) {
        l = 1;
    }
    if (od_equip_level(r, OD_EQ_HYPER_CORE) > 0 || od_equip_level(r, OD_EQ_ANDROSS_PROTOTYPE) > 0) {
        l = 2;
    }
    return l;
}

/* ------------------------------------------------------------------------------------------------------------ */
/* Blind flow                                                                                                   */
/* ------------------------------------------------------------------------------------------------------------ */

int od_select_blind(OdRun* r, int* outLevel) {
    OdLive* L;
    unsigned char* p;
    int i;

    if (r->phase != OD_PHASE_BLIND_SELECT || r->current < 0 || r->current >= OD_BLINDS_PER_ANTE ||
        r->blindState[r->current] != OD_BLIND_UPCOMING) {
        return 0;
    }
    L = &r->live;
    p = (unsigned char*) L;
    for (i = 0; i < (int) sizeof(OdLive); i++) {
        p[i] = 0;
    }
    L->ticksSinceDamage = 0;
    L->ticksSinceBomb = OD_FAR_TICKS;
    L->ticksSinceKill = OD_FAR_TICKS;
    L->shieldPct = 100;
    L->abCharges = od_ability_def(r->active)->charges;
    if (r->stage[r->current] >= 0 && r->stage[r->current] < 31) {
        L->repeatStage = (r->visited >> r->stage[r->current]) & 1;
        r->visited |= 1 << r->stage[r->current];
    }
    retarget(r);
    if (boss_active(r, OD_BOSS_TAXMAN)) {
        r->credits = clamp_i(r->credits - 3, 0, 1000000000);
    }
    {
        int lc = od_passive_count(r, OD_PS_LUCKY_COMPUTER);
        int li;
        int total = 0;
        for (li = 0; li < lc; li++) {
            total += 1 + od_rand_range(r, 6);
        }
        if (total > 0) {
            L->flatMultX100 += 100 * total;
            od_pop(r, OD_POP_LUCKY, total);
        }
    }
    r->phase = OD_PHASE_STAGE;
    if (outLevel != OD_NULL) {
        *outLevel = r->stage[r->current];
    }
    return 1;
}

int od_can_skip(const OdRun* r) {
    return r->phase == OD_PHASE_BLIND_SELECT && r->current >= 0 && r->current < OD_BLIND_BOSS &&
           r->blindState[r->current] == OD_BLIND_UPCOMING;
}

int od_skip_blind(OdRun* r) {
    if (!od_can_skip(r)) {
        return 0;
    }
    if (r->tag[r->current] == OD_TAG_REROLLS) {
        r->freeRerolls += 2;
    } else if (r->tag[r->current] == OD_TAG_CREDITS) {
        r->credits += 6;
        r->creditsEarned += 6;
    }
    r->blindState[r->current] = OD_BLIND_SKIPPED;
    r->current++;
    return 1;
}

static void finish_run(OdRun* r, OdMeta* m, int reason) {
    r->overReason = reason;
    r->phase = OD_PHASE_RUN_OVER;
    if (r->debugUsed) {
        return; /* developer-mode runs are never recorded */
    }
    m->runsPlayed++;
    if (r->ante > m->bestAnte) {
        m->bestAnte = r->ante;
    }
    if (r->runScore > m->bestScore) {
        m->bestScore = r->runScore;
    }
}

void od_stage_end(OdRun* r, OdMeta* m, int cleared) {
    OdLive* L = &r->live;
    int kind;
    int target;

    if (r->phase != OD_PHASE_STAGE) {
        return;
    }
    kind = od_current_blind_kind(r);
    target = r->target[r->current];

    if (cleared) {
        int rp;
        int reps = event_reps(r);
        int chips = 250 + 50 * r->ante + 250 * od_passive_count(r, OD_PS_REINFORCED_HULL);
        if (kind == OD_BLIND_BOSS && od_has_mod(r, OD_MOD_BOSS_BOUNTY)) {
            chips += 500;
        }
        int extra = 0;
        int i;
        for (i = od_passive_count(r, OD_PS_LUCKY_SHOT); i > 0; i--) {
            extra += od_rand_range(r, 24) * 100; /* 0..23 Mult */
        }
        extra = (extra / 100) * OD_CARD_MULT_PCT;
        for (rp = 0; rp < reps; rp++) {
            add_points(r, &L->scoreObjective, points_for(chips, calc_mult(r, extra)));
        }
        if (L->bombsLeft > 0 && od_has_passive(r, OD_PS_RESERVE_FUEL)) {
            add_points(r, &L->scoreObjective, 30 * clamp_i(L->bombsLeft, 0, 9) * od_passive_count(r, OD_PS_RESERVE_FUEL));
        }
    }
    if (L->bestCombo > r->bestCombo) {
        r->bestCombo = L->bestCombo;
    }
    if (r->runScore > OD_MAX_SCORE - L->score) {
        r->runScore = OD_MAX_SCORE;
    } else {
        r->runScore += L->score;
    }

    if (!cleared) {
        finish_run(r, m, OD_OVER_DIED);
        return;
    }
    if (L->score < target) {
        finish_run(r, m, OD_OVER_MISSED);
        return;
    }

    {
        OdCashout* c = &r->cash;
        int over = L->score - target;
        int step = target / 4;
        int steps;
        if (step < 1) {
            step = 1;
        }
        steps = clamp_i(over / step, 0, 3);
        c->reward = od_blind_reward(kind);
        c->interest = clamp_i(r->credits / 5, 0, 5);
        c->overflow = od_has_passive(r, OD_PS_OVERFLOW_VALVE) ? steps * 2 : steps;
        c->salvage = od_has_passive(r, OD_PS_SALVAGE_CONTRACT) ? 2 : 0;
        c->contract = 4 * od_passive_count(r, OD_PS_CORNERIAN_CONTRACT) +
                      clamp_i(L->kills / 40, 0, 8) * od_passive_count(r, OD_PS_STAR_WOLF_CONTRACT);
        c->supportEquip = 0;
        c->bargainEquip = 0;
        c->mods = 0;
        if (od_has_mod(r, OD_MOD_CREDIT_MAGNET)) {
            c->mods += 3;
        }
        if (od_has_mod(r, OD_MOD_SCRAP_COLLECTOR)) {
            c->mods += clamp_i(L->kills / 25, 0, 6);
        }
        if (kind == OD_BLIND_BOSS && od_has_mod(r, OD_MOD_BOSS_BOUNTY)) {
            c->mods += 5;
        }
        if (L->livesLost == 0) {
            c->mods += 3 * od_passive_count(r, OD_PS_PEPPYS_WISDOM);
        }
        c->total = c->reward + c->interest + c->overflow + c->salvage + c->contract + c->mods;
        r->credits += c->total;
        r->creditsEarned += c->total;
    }
    {
        /* end-of-blind card effects */
        int i;
        int best = 0;
        int bestUse = 0;
        int cur = r->equip[OD_SLOT_LASER].id;
        for (i = 0; i < OD_PASSIVE_SLOTS; i++) {
            if (r->passive[i] != OD_PS_NONE) {
                r->passiveAge[i]++;
            }
        }
        /* Unstoppable Momentum: weapon = laser equipment; streak counts clears that avoid the most-used one */
        for (i = 1; i < OD_EQ_COUNT; i++) {
            if (r->laserUse[i] > bestUse) {
                bestUse = r->laserUse[i];
                best = i;
            }
        }
        if (best != 0 && cur != best) {
            r->momentumStreak = clamp_i(r->momentumStreak + 1, 0, 50);
        } else {
            r->momentumStreak = 0;
        }
        if (cur > 0 && cur < OD_EQ_COUNT) {
            r->laserUse[cur]++;
        }
        if (kind == OD_BLIND_BOSS) {
            r->campfireX = 0;
            r->bossesCleared++;
            if (od_has_mod(r, OD_MOD_VENOMIAN_TECH)) {
                r->venomX100 = clamp_i(r->venomX100 + 40, 0, 3000);
            }
        }
        if (od_has_passive(r, OD_PS_GREAT_FOX_SUPPORT) && (r->blindsCleared + 1) % 3 == 0) {
            int cand[OD_EQUIP_SLOTS];
            int nc = 0;
            for (i = 0; i < OD_EQUIP_SLOTS; i++) {
                int id = r->equip[i].id;
                if (is_shop_equip(id) && r->equip[i].level < od_equip_def(id)->maxLevel) {
                    cand[nc++] = i;
                }
            }
            if (nc > 0) {
                int pick = cand[od_rand_range(r, nc)];
                r->equip[pick].level++;
                r->cash.supportEquip = r->equip[pick].id;
            }
        }
        if (od_has_passive(r, OD_PS_ANDROSS_BARGAIN)) {
            int cand[OD_EQUIP_SLOTS];
            int nc = 0;
            for (i = 0; i < OD_EQUIP_SLOTS; i++) {
                int id = r->equip[i].id;
                if (is_shop_equip(id) && r->equip[i].level < od_equip_def(id)->maxLevel) {
                    cand[nc++] = i;
                }
            }
            if (nc > 0) {
                int pick = cand[od_rand_range(r, nc)];
                r->equip[pick].level++;
                r->cash.bargainEquip = r->equip[pick].id;
            }
        }
    }
    r->blindState[r->current] = OD_BLIND_CLEARED;
    r->blindsCleared++;
    r->phase = OD_PHASE_CASHOUT;
}

/* ------------------------------------------------------------------------------------------------------------ */
/* Shop                                                                                                         */
/* ------------------------------------------------------------------------------------------------------------ */

static int is_shop_equip(int id) {
    return id != OD_EQ_NONE && id != OD_EQ_STOCK_HULL && id != OD_EQ_STOCK_ENGINE;
}

static int pick_rarity(OdRun* r) {
    int k = clamp_i(r->ante - 1, 0, 7);
    int w[OD_RARITY_COUNT];
    int total;
    int roll;
    int i;
    w[0] = 60 - 5 * k;
    w[1] = 28 + 2 * k;
    w[2] = 10 + 2 * k;
    w[3] = 2 + k;
    if (od_has_mod(r, OD_MOD_BLACK_MARKET)) { /* Black Market */
        w[0] -= 15;
        w[2] += 10;
        w[3] += 5;
    }
    total = w[0] + w[1] + w[2] + w[3];
    roll = od_rand_range(r, total);
    for (i = 0; i < OD_RARITY_COUNT; i++) {
        if (roll < w[i]) {
            return i;
        }
        roll -= w[i];
    }
    return 0;
}

/* kind: 0 equipment, 1 Flight Card, 2 Upgrade */
static int candidate_ok(const OdRun* r, int kind, int id) {
    if (kind == 1) {
        return id != OD_PS_NONE && !od_has_passive(r, id);
    }
    if (kind == 2) {
        return id != OD_MOD_NONE && !od_has_mod(r, id);
    }
    if (kind == 3) {
        return id != 0 && r->active != id;
    }
    if (!is_shop_equip(id)) {
        return 0;
    }
    return od_equip_level(r, id) < od_equip_def(id)->maxLevel;
}

static int item_rarity(int kind, int id) {
    return kind == 1 ? od_passive_def(id)->rarity :
           (kind == 2 ? od_mod_def(id)->rarity : (kind == 3 ? od_ability_def(id)->rarity : od_equip_def(id)->rarity));
}

/* Picks an item of the wanted rarity, falling back down then up the rarity ladder. Returns 0 if nothing fits. */
static int pick_item(OdRun* r, int kind, int rarity, const int* avoid, int numAvoid) {
    int order[OD_RARITY_COUNT];
    int n = 0;
    int i;
    int tier;

    for (i = rarity; i >= 0; i--) {
        order[n++] = i;
    }
    for (i = rarity + 1; i < OD_RARITY_COUNT; i++) {
        order[n++] = i;
    }
    for (tier = 0; tier < n; tier++) {
        int cand[OD_EQ_COUNT + OD_PS_COUNT + OD_MOD_COUNT + OD_AB_COUNT];
        int nc = 0;
        int count = kind == 1 ? OD_PS_COUNT : (kind == 2 ? OD_MOD_COUNT : (kind == 3 ? OD_AB_COUNT : OD_EQ_COUNT));
        for (i = 1; i < count; i++) {
            int dup = 0;
            int a;
            if (item_rarity(kind, i) != order[tier] || !candidate_ok(r, kind, i)) {
                continue;
            }
            for (a = 0; a < numAvoid; a++) {
                if (avoid[a] == i) {
                    dup = 1;
                }
            }
            if (!dup) {
                cand[nc++] = i;
            }
        }
        if (nc > 0) {
            return cand[od_rand_range(r, nc)];
        }
    }
    return 0;
}

int od_shop_item_price(const OdRun* r, const OdShopItem* it) {
    if (r->debug) {
        return 0;
    }
    if (it->isPassive) {
        return od_rarity_base_price(od_passive_def(it->id)->rarity);
    }
    if (it->isMod) {
        return od_rarity_base_price(od_mod_def(it->id)->rarity);
    }
    if (it->isActive) {
        return od_rarity_base_price(od_ability_def(it->id)->rarity);
    }
    {
        const OdEquipDef* d = od_equip_def(it->id);
        int level = od_equip_level(r, it->id);
        int base = od_rarity_base_price(d->rarity);
        base = level > 0 ? base + 2 * level : base;
        if (od_has_mod(r, OD_MOD_RESEARCH_GRANT)) {
            base = clamp_i((base * 3) / 4, 1, base);
        }
        return base;
    }
}

static void refresh_shop(OdRun* r) {
    int i;
    for (i = 0; i < OD_SHOP_SIZE; i++) {
        OdShopItem* it = &r->shop[i];
        if (it->id == 0) {
            continue;
        }
        it->isUpgrade = 0;
        it->replaces = 0;
        if (it->isActive) {
            it->replaces = r->active != 0;
        } else if (!it->isPassive && !it->isMod) {
            const OdEquipDef* d = od_equip_def(it->id);
            if (od_equip_level(r, it->id) > 0) {
                it->isUpgrade = 1;
            } else if (r->equip[d->slot].id != OD_EQ_NONE) {
                it->replaces = 1;
            }
        }
        it->price = od_shop_item_price(r, it);
    }
}

/* Every shop slot independently rolls what kind of item it sells: any mix is possible. */
static int pick_kind(OdRun* r) {
    int roll = od_rand_range(r, 100);
    if (roll < 25) {
        return 0; /* equipment */
    }
    if (roll < 55) {
        return 1; /* Flight Card */
    }
    if (roll < 85) {
        return 2; /* Upgrade */
    }
    return 3; /* Active Ability */
}

static void generate_shop(OdRun* r) {
    int i;
    int used[4][OD_SHOP_SIZE];
    int usedN[4] = { 0, 0, 0, 0 };
    for (i = 0; i < OD_SHOP_SIZE; i++) {
        OdShopItem* it = &r->shop[i];
        int kind = pick_kind(r);
        int id;
        int tries;
        it->sold = 0;
        id = pick_item(r, kind, pick_rarity(r), used[kind], usedN[kind]);
        for (tries = 1; id == 0 && tries < 4; tries++) { /* that kind is exhausted: try the next one */
            kind = (kind + 1) % 4;
            id = pick_item(r, kind, pick_rarity(r), used[kind], usedN[kind]);
        }
        it->isPassive = kind == 1;
        it->isMod = kind == 2;
        it->isActive = kind == 3;
        it->id = id;
        if (id == 0) {
            it->sold = 1;
        } else {
            used[kind][usedN[kind]++] = id;
        }
    }
    refresh_shop(r);
}

void od_cashout_continue(OdRun* r) {
    if (r->phase != OD_PHASE_CASHOUT) {
        return;
    }
    r->rerollCost = 5;
    r->chaosFree = od_passive_count(r, OD_PS_CHAOS_CONTROL);
    generate_shop(r);
    r->phase = OD_PHASE_SHOP;
}

int od_shop_buy(OdRun* r, int index) {
    OdShopItem* it;
    int price;

    if (r->phase != OD_PHASE_SHOP || index < 0 || index >= OD_SHOP_SIZE) {
        return 0;
    }
    it = &r->shop[index];
    if (it->sold || it->id == 0) {
        return 0;
    }
    price = od_shop_item_price(r, it);
    if (r->credits < price) {
        return 0;
    }
    if (it->isActive) {
        r->active = it->id; /* replaces whatever was equipped */
    } else if (it->isMod) {
        int slot = od_free_mod_slot(r);
        if (slot < 0) {
            return 0;
        }
        r->mod[slot] = it->id;
    } else if (it->isPassive) {
        int slot = od_free_passive_slot(r);
        if (slot < 0) {
            return 0;
        }
        r->passive[slot] = it->id;
        r->passiveAge[slot] = 0;
        retarget(r);
    } else {
        const OdEquipDef* d = od_equip_def(it->id);
        OdEquip* e = &r->equip[d->slot];
        if (e->id == it->id) {
            if (e->level >= d->maxLevel) {
                return 0;
            }
            e->level++;
            r->workshopBonus = clamp_i(r->workshopBonus + 12 * od_passive_count(r, OD_PS_SLIPPYS_WORKSHOP), 0, 2000);
            r->astroX = clamp_i(r->astroX + 10 * od_passive_count(r, OD_PS_ASTRO_SURVEYOR), 0, 100000);
        } else {
            e->id = it->id;
            e->level = 1;
            r->expX = clamp_i(r->expX + 25 * od_passive_count(r, OD_PS_EXPERIMENTAL_ENGINE), 0, 100000);
        }
    }
    r->credits -= price;
    it->sold = 1;
    refresh_shop(r);
    return 1;
}

int od_shop_reroll(OdRun* r) {
    if (r->phase != OD_PHASE_SHOP) {
        return 0;
    }
    if (r->debug) {
        /* free */
    } else if (r->chaosFree > 0) {
        r->chaosFree--;
    } else if (r->freeRerolls > 0) {
        r->freeRerolls--;
    } else {
        if (r->credits < r->rerollCost) {
            return 0;
        }
        r->credits -= r->rerollCost;
        r->rerollCost++;
    }
    generate_shop(r);
    return 1;
}

int od_sell_mod(OdRun* r, int slot) {
    if (r->phase != OD_PHASE_SHOP || slot < 0 || slot >= OD_MOD_SLOTS || r->mod[slot] == OD_MOD_NONE) {
        return 0;
    }
    r->credits += od_rarity_base_price(od_mod_def(r->mod[slot])->rarity) / 2;
    r->mod[slot] = OD_MOD_NONE;
    return 1;
}

int od_sell_active(OdRun* r) {
    if (r->phase != OD_PHASE_SHOP || r->active == 0) {
        return 0;
    }
    r->credits += od_rarity_base_price(od_ability_def(r->active)->rarity) / 2;
    r->active = 0;
    return 1;
}

int od_ability_ready(const OdRun* r) {
    const OdAbilityDef* d = od_ability_def(r->active);
    if (r->phase != OD_PHASE_STAGE || r->active == 0 || r->live.abLeft > 0 || r->live.abCooldown > 0) {
        return 0;
    }
    return d->charges == 0 || r->live.abCharges > 0;
}

int od_ability_seconds_left(const OdRun* r) {
    int t = r->live.abLeft > 0 ? r->live.abLeft : r->live.abCooldown;
    return (t + OD_TICKS_PER_SEC - 1) / OD_TICKS_PER_SEC;
}

int od_activate_ability(OdRun* r) {
    const OdAbilityDef* d = od_ability_def(r->active);
    OdLive* L = &r->live;
    if (!od_ability_ready(r)) {
        return 0;
    }
    if (d->charges > 0) {
        L->abCharges--;
    }
    L->abLeft = d->duration * OD_TICKS_PER_SEC;
    L->abCooldown = (d->duration + d->cooldown) * OD_TICKS_PER_SEC;
    L->abPerfect = 0;
    switch (r->active) {
        case OD_AB_BOUNTY_HUNTER:
            L->abMark = 1;
            break;
        case OD_AB_HIGH_ROLLER:
            L->abRollLeft = 10;
            L->abRollMult = od_rand_range(r, 2) ? 200 : 50;
            break;
        case OD_AB_EMERGENCY_EXTRACTION:
            L->healReq = clamp_i(L->healReq + 100, 0, 255);
            od_pop(r, OD_POP_SHIELD, 100);
            break;
        case OD_AB_CHRONO_REWIND: {
            int best = 0;
            int k;
            for (k = 0; k < 8; k++) {
                if (L->shieldHist[k] > best) {
                    best = L->shieldHist[k];
                }
            }
            if (best > L->shieldPct) {
                L->healReq = clamp_i(L->healReq + (best - L->shieldPct) * 255 / 100, 0, 255);
                od_pop(r, OD_POP_RESTORED, best - L->shieldPct);
            }
            break;
        }
        default:
            break;
    }
    {
        const OdAbFx* fx = ab_fx(r);
        L->abAccum = 0;
        L->abCharge = 0;
        if (fx != 0) {
            L->abAbsorb = fx->absorbCount;
            if (fx->markEvery > 0) {
                L->abMark = 1;
            }
            if (fx->bombs > 0) {
                L->bombReq = clamp_i(L->bombReq + fx->bombs, 0, 255);
                od_pop(r, OD_POP_BOMBS, fx->bombs);
            }
        }
    }
    return r->active;
}

int od_phantom_ready(const OdRun* r, int slot) {
    int i;
    if (slot < 0 || slot >= OD_PASSIVE_SLOTS || r->passive[slot] != OD_PS_PHANTOM_SQUADRON || r->passiveAge[slot] < 2) {
        return 0;
    }
    for (i = 0; i < OD_PASSIVE_SLOTS; i++) {
        if (i != slot && r->passive[i] != OD_PS_NONE && r->passive[i] != OD_PS_PHANTOM_SQUADRON) {
            return 1;
        }
    }
    return 0;
}

int od_sell_passive(OdRun* r, int slot) {
    int id;
    if (r->phase != OD_PHASE_SHOP || slot < 0 || slot >= OD_PASSIVE_SLOTS || r->passive[slot] == OD_PS_NONE) {
        return 0;
    }
    if (od_phantom_ready(r, slot)) {
        /* sell the Phantom to duplicate a random other card into its slot */
        int cand[OD_PASSIVE_SLOTS];
        int nc = 0;
        int i;
        for (i = 0; i < OD_PASSIVE_SLOTS; i++) {
            if (i != slot && r->passive[i] != OD_PS_NONE && r->passive[i] != OD_PS_PHANTOM_SQUADRON) {
                cand[nc++] = i;
            }
        }
        r->passive[slot] = r->passive[cand[od_rand_range(r, nc)]];
        r->passiveAge[slot] = 0;
        retarget(r);
        refresh_shop(r);
        return 1;
    }
    id = r->passive[slot];
    r->credits += od_rarity_base_price(od_passive_def(id)->rarity) / 2;
    r->passive[slot] = OD_PS_NONE;
    r->passiveAge[slot] = 0;
    r->campfireX = clamp_i(r->campfireX + 25 * od_passive_count(r, OD_PS_AFTERBURNER_CORE), 0, 100000);
    retarget(r);
    refresh_shop(r);
    return 1;
}

void od_shop_leave(OdRun* r) {
    if (r->phase != OD_PHASE_SHOP) {
        return;
    }
    r->current++;
    if (r->current >= OD_BLINDS_PER_ANTE) {
        r->ante++;
        plan_ante(r);
    }
    r->phase = OD_PHASE_BLIND_SELECT;
}

/* ---- developer mode ---- */

void od_debug_set(OdRun* r, int on) {
    r->debug = on ? 1 : 0;
    if (on) {
        r->debugUsed = 1;
    }
    if (r->phase == OD_PHASE_SHOP) {
        refresh_shop(r); /* prices follow the mode */
    }
}

/* Equip anything without paying. A full slot group replaces its last slot, so combinations can be swapped freely. */
int od_debug_give(OdRun* r, int kind, int id) {
    if (!r->debug || id <= 0) {
        return 0;
    }
    r->debugUsed = 1;
    if (kind == 3) {
        r->active = id;
    } else if (kind == 2) {
        int slot = od_free_mod_slot(r);
        r->mod[slot < 0 ? OD_MOD_SLOTS - 1 : slot] = id;
    } else if (kind == 1) {
        int slot = od_free_passive_slot(r);
        slot = slot < 0 ? OD_PASSIVE_SLOTS - 1 : slot;
        r->passive[slot] = id;
        r->passiveAge[slot] = 0;
        retarget(r);
    } else {
        const OdEquipDef* d = od_equip_def(id);
        OdEquip* e = &r->equip[d->slot];
        if (e->id == id) {
            e->level = e->level >= d->maxLevel ? 1 : e->level + 1; /* cycles through the levels */
        } else {
            e->id = id;
            e->level = 1;
        }
    }
    return 1;
}

/* Developer mode: take an item out of the loadout. kind 1 Flight Card, 2 Upgrade, 3 Active Ability (index is the slot). */
int od_debug_remove(OdRun* r, int kind, int index) {
    if (!r->debug) {
        return 0;
    }
    if (kind == 3) {
        r->active = 0;
    } else if (kind == 2 && index >= 0 && index < OD_MOD_SLOTS) {
        r->mod[index] = OD_MOD_NONE;
    } else if (kind == 1 && index >= 0 && index < OD_PASSIVE_SLOTS) {
        r->passive[index] = 0;
        retarget(r);
    } else {
        return 0;
    }
    return 1;
}

/* Safety net for the shop and inventory: every id in range, no negative money. The normal operations never produce
 * an invalid state (the fuzz test checks that), so this only ever fixes something that came from outside. */
int od_run_validate(OdRun* r) {
    int fixed = 0;
    int i;
    if (r->credits < 0) {
        r->credits = 0;
        fixed++;
    }
    if (r->freeRerolls < 0) {
        r->freeRerolls = 0;
        fixed++;
    }
    if (r->active < 0 || r->active >= OD_AB_COUNT) {
        r->active = 0;
        fixed++;
    }
    for (i = 0; i < OD_MOD_SLOTS; i++) {
        if (r->mod[i] < 0 || r->mod[i] >= OD_MOD_COUNT) {
            r->mod[i] = 0;
            fixed++;
        }
    }
    for (i = 0; i < OD_PASSIVE_SLOTS; i++) {
        if (r->passive[i] < 0 || r->passive[i] >= OD_PS_COUNT) {
            r->passive[i] = 0;
            fixed++;
        }
    }
    for (i = 0; i < OD_EQUIP_SLOTS; i++) {
        if (r->equip[i].id < 0 || r->equip[i].id >= OD_EQ_COUNT) {
            r->equip[i].id = 0;
            r->equip[i].level = 0;
            fixed++;
        }
    }
    for (i = 0; i < OD_SHOP_SIZE; i++) {
        OdShopItem* it = &r->shop[i];
        int lim = it->isActive ? OD_AB_COUNT : (it->isMod ? OD_MOD_COUNT : (it->isPassive ? OD_PS_COUNT : OD_EQ_COUNT));
        if (it->id < 0 || it->id >= lim || it->price < 0) {
            it->sold = 1;
            it->price = it->price < 0 ? 0 : it->price;
            fixed++;
        }
    }
    return fixed;
}

/* A marked enemy was destroyed in the game world. Dead Eye pays 3 kills' worth per mark, Bounty Hunter pays 5. */
void od_marked_kill(OdRun* r) {
    if (r->phase != OD_PHASE_STAGE) {
        return;
    }
    if (r->active == OD_AB_DEAD_EYE) {
        ab_pay(r, 3);
    } else if (r->active == OD_AB_BOUNTY_HUNTER) {
        ab_pay(r, 5);
        r->live.abMark = 0;
        od_pop(r, OD_POP_CLAIMED, 5);
    }
}
