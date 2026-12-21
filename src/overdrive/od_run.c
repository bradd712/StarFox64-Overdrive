#include "od.h"

/* Plain C run core: blinds, scoring, economy, shop, unlocks. No game or UI dependencies. */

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

int od_has_passive(const OdRun* r, int id) {
    int i;
    for (i = 0; i < OD_PASSIVE_SLOTS; i++) {
        if (r->passive[i] == id) {
            return 1;
        }
    }
    return 0;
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
    return od_current_blind_kind(r) == OD_BLIND_BOSS && r->bossCond == cond;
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
    r->tag[OD_BLIND_SMALL] = od_rand_range(r, 2) ? OD_TAG_REROLLS : OD_TAG_CREDITS;
    r->tag[OD_BLIND_BIG] = od_rand_range(r, 2) ? OD_TAG_REROLLS : OD_TAG_CREDITS;
    r->current = 0;
    r->endless = r->ante > OD_ANTES_BEFORE_ENDLESS;
}

/* ------------------------------------------------------------------------------------------------------------ */
/* Meta / run start                                                                                             */
/* ------------------------------------------------------------------------------------------------------------ */

void od_meta_init(OdMeta* m) {
    int i;
    m->equipUnlocked = 0;
    m->passiveUnlocked = 0;
    for (i = 1; i < OD_EQ_COUNT; i++) {
        if (od_equip_unlock_ante(i) == 0) {
            m->equipUnlocked |= 1u << i;
        }
    }
    for (i = 1; i < OD_PS_COUNT; i++) {
        if (od_passive_unlock_ante(i) == 0) {
            m->passiveUnlocked |= 1u << i;
        }
    }
    m->bestAnte = 0;
    m->bestScore = 0;
    m->runsPlayed = 0;
    m->numNewEquip = 0;
    m->numNewPassive = 0;
    for (i = 0; i < 4; i++) {
        m->newUnlockEquip[i] = 0;
        m->newUnlockPassive[i] = 0;
    }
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
    r->equipPool = m->equipUnlocked;
    r->passivePool = m->passiveUnlocked;
    m->numNewEquip = 0;
    m->numNewPassive = 0;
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
    return w;
}

int od_hud_mult_x100(const OdRun* r) {
    int m = 100 + r->live.combo * 25 + r->live.flatMultX100;
    m = clamp_i(m, 100, 1000000);
    if (od_has_passive(r, OD_PS_HOT_STREAK) && r->live.combo >= 10) {
        m = (m / 100) * 150 + ((m % 100) * 150) / 100;
    }
    if (od_has_passive(r, OD_PS_OVERDRIVE_CORE) && r->live.ticksSinceDamage >= 10 * OD_TICKS_PER_SEC) {
        m *= 2;
    }
    return clamp_i(m, 100, OD_MAX_MULT_X100);
}

int od_hud_chips(const OdRun* r) {
    int c = 10;
    int afterburnerSteps = r->live.stageTicks / (10 * OD_TICKS_PER_SEC);
    c += 2 * od_equip_level(r, OD_EQ_BASIC_LASER);
    c += 4 * od_equip_level(r, OD_EQ_TWIN_LENS);
    c += 6 * od_equip_level(r, OD_EQ_HYPER_CORE);
    c += od_equip_level(r, OD_EQ_AFTERBURNER) * afterburnerSteps;
    if (od_has_passive(r, OD_PS_ACE_PILOT) && r->live.damageTaken == 0) {
        c += 3;
    }
    if (od_has_passive(r, OD_PS_BANKED)) {
        c += r->credits / 10;
    }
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

/* ------------------------------------------------------------------------------------------------------------ */
/* Scoring events                                                                                               */
/* ------------------------------------------------------------------------------------------------------------ */

void od_event_kills(OdRun* r, int n) {
    int k;
    int total = 0;
    int before = r->live.score;

    if (r->phase != OD_PHASE_STAGE) {
        return;
    }
    n = clamp_i(n, 0, 200);
    for (k = 0; k < n; k++) {
        int chips;
        int bombKill = r->live.ticksSinceBomb < OD_BOMB_KILL_WINDOW;
        int arc = od_equip_level(r, OD_EQ_ARC_CANNON);

        r->live.kills++;
        r->live.combo++;
        r->live.comboTimer = od_combo_window(r);
        if (r->live.combo > r->live.bestCombo) {
            r->live.bestCombo = r->live.combo;
        }
        if (bombKill && od_has_passive(r, OD_PS_THERMAL_CHARGE)) {
            r->live.flatMultX100 = clamp_i(r->live.flatMultX100 + 50, 0, OD_MAX_MULT_X100 / 2);
        }

        chips = od_hud_chips(r);
        if (arc > 0) {
            r->live.killsSinceArc++;
            if (r->live.killsSinceArc >= 5) {
                r->live.killsSinceArc = 0;
                chips += 25 * arc;
            }
        }
        if (bombKill) {
            chips += 3 * od_equip_level(r, OD_EQ_CLUSTER_BOMB);
        }
        if (od_has_passive(r, OD_PS_LUCKY_STAR) && od_rand_range(r, 5) == 0) {
            chips *= 2;
        }
        add_points(r, &r->live.scoreCombat, points_for(chips, od_hud_mult_x100(r)));
        total += r->live.lastPoints;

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
    (void) total;
}

int od_event_damage(OdRun* r) {
    int plating;
    if (r->phase != OD_PHASE_STAGE) {
        return 0;
    }
    if (r->live.ablativeUsed < od_equip_level(r, OD_EQ_ABLATIVE_HULL)) {
        r->live.ablativeUsed++;
        return 1;
    }
    r->live.damageTaken++;
    r->live.ticksSinceDamage = 0;
    r->live.combo /= 2;
    plating = od_equip_level(r, OD_EQ_REACTIVE_PLATING);
    if (plating > 0) {
        r->live.flatMultX100 = clamp_i(r->live.flatMultX100 + 100 * plating, 0, OD_MAX_MULT_X100 / 2);
    }
    return 0;
}

void od_event_bomb_used(OdRun* r) {
    if (r->phase == OD_PHASE_STAGE) {
        r->live.ticksSinceBomb = 0;
    }
}

void od_event_tick(OdRun* r) {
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
    if (r->live.combo > 0) {
        r->live.comboTimer--;
        if (r->live.comboTimer <= 0) {
            r->live.combo = 0;
            r->live.comboTimer = 0;
        }
    }
    /* skill points: every 5 undamaged seconds */
    if (r->live.ticksSinceDamage > 0 && r->live.ticksSinceDamage % (5 * OD_TICKS_PER_SEC) == 0) {
        add_points(r, &r->live.scoreSkill, points_for(20, od_hud_mult_x100(r)));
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
    if (od_equip_level(r, OD_EQ_CLUSTER_BOMB) > 0) {
        n = 2 + od_equip_level(r, OD_EQ_CLUSTER_BOMB);
    } else if (od_equip_level(r, OD_EQ_BOMB_RACK) > 0) {
        n = 2 + od_equip_level(r, OD_EQ_BOMB_RACK);
    }
    return clamp_i(n, 0, 9);
}

int od_wanted_laser(const OdRun* r) {
    int l = 0;
    if (boss_active(r, OD_BOSS_SINGLE_LASER)) {
        return 0;
    }
    if (od_equip_level(r, OD_EQ_TWIN_LENS) > 0 || od_equip_level(r, OD_EQ_ARC_CANNON) > 0) {
        l = 1;
    }
    if (od_equip_level(r, OD_EQ_HYPER_CORE) > 0) {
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
    if (boss_active(r, OD_BOSS_TAXMAN)) {
        r->credits = clamp_i(r->credits - 3, 0, 1000000000);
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
    int i;
    r->overReason = reason;
    r->phase = OD_PHASE_RUN_OVER;
    m->runsPlayed++;
    if (r->ante > m->bestAnte) {
        m->bestAnte = r->ante;
    }
    if (r->runScore > m->bestScore) {
        m->bestScore = r->runScore;
    }
    for (i = 1; i < OD_EQ_COUNT; i++) {
        int need = od_equip_unlock_ante(i);
        if (need > 0 && r->ante >= need && !(m->equipUnlocked & (1u << i)) && m->numNewEquip < 4) {
            m->equipUnlocked |= 1u << i;
            m->newUnlockEquip[m->numNewEquip++] = i;
        }
    }
    for (i = 1; i < OD_PS_COUNT; i++) {
        int need = od_passive_unlock_ante(i);
        if (need > 0 && r->ante >= need && !(m->passiveUnlocked & (1u << i)) && m->numNewPassive < 4) {
            m->passiveUnlocked |= 1u << i;
            m->newUnlockPassive[m->numNewPassive++] = i;
        }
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
        add_points(r, &L->scoreObjective, points_for(250 + 50 * r->ante, od_hud_mult_x100(r)));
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
        c->total = c->reward + c->interest + c->overflow + c->salvage;
        r->credits += c->total;
        r->creditsEarned += c->total;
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

static int candidate_ok(const OdRun* r, int isPassive, int id) {
    if (isPassive) {
        return id != OD_PS_NONE && (r->passivePool & (1u << id)) && !od_has_passive(r, id);
    }
    if (!is_shop_equip(id) || !(r->equipPool & (1u << id))) {
        return 0;
    }
    return od_equip_level(r, id) < od_equip_def(id)->maxLevel;
}

/* Picks an item of the wanted rarity, falling back down then up the rarity ladder. Returns 0 if nothing fits. */
static int pick_item(OdRun* r, int isPassive, int rarity, const int* avoid, int numAvoid) {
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
        int cand[OD_EQ_COUNT + OD_PS_COUNT];
        int nc = 0;
        int count = isPassive ? OD_PS_COUNT : OD_EQ_COUNT;
        for (i = 1; i < count; i++) {
            int rar = isPassive ? od_passive_def(i)->rarity : od_equip_def(i)->rarity;
            int dup = 0;
            int a;
            if (rar != order[tier] || !candidate_ok(r, isPassive, i)) {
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
    if (it->isPassive) {
        return od_rarity_base_price(od_passive_def(it->id)->rarity);
    }
    {
        const OdEquipDef* d = od_equip_def(it->id);
        int level = od_equip_level(r, it->id);
        int base = od_rarity_base_price(d->rarity);
        return level > 0 ? base + 2 * level : base;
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
        if (!it->isPassive) {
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

static void generate_shop(OdRun* r) {
    int i;
    int usedEq[2] = { 0, 0 };
    int usedPs[2] = { 0, 0 };
    for (i = 0; i < OD_SHOP_SIZE; i++) {
        OdShopItem* it = &r->shop[i];
        int isPassive = i >= 2;
        int id;
        it->sold = 0;
        it->isPassive = isPassive;
        id = pick_item(r, isPassive, pick_rarity(r), isPassive ? usedPs : usedEq, isPassive ? i - 2 : i);
        it->id = id;
        if (isPassive) {
            usedPs[i - 2] = id;
        } else {
            usedEq[i] = id;
        }
        if (id == 0) {
            it->sold = 1; /* nothing left to offer */
        }
    }
    refresh_shop(r);
}

void od_cashout_continue(OdRun* r) {
    if (r->phase != OD_PHASE_CASHOUT) {
        return;
    }
    r->rerollCost = 5;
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
    if (it->isPassive) {
        int slot = od_free_passive_slot(r);
        if (slot < 0) {
            return 0;
        }
        r->passive[slot] = it->id;
    } else {
        const OdEquipDef* d = od_equip_def(it->id);
        OdEquip* e = &r->equip[d->slot];
        if (e->id == it->id) {
            if (e->level >= d->maxLevel) {
                return 0;
            }
            e->level++;
        } else {
            e->id = it->id;
            e->level = 1;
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
    if (r->freeRerolls > 0) {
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

int od_sell_passive(OdRun* r, int slot) {
    int id;
    if (r->phase != OD_PHASE_SHOP || slot < 0 || slot >= OD_PASSIVE_SLOTS || r->passive[slot] == OD_PS_NONE) {
        return 0;
    }
    id = r->passive[slot];
    r->credits += od_rarity_base_price(od_passive_def(id)->rarity) / 2;
    r->passive[slot] = OD_PS_NONE;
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
