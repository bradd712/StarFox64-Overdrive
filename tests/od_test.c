/* Native tests for the Overdrive run core. Build: see tests/run_tests.sh */
#include <stdio.h>
#include <string.h>
#include "../src/overdrive/od.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void test_util(void) {
    char b[32];
    b[0] = 0; od_cat_int(b, 32, 1234567); CHECK(!strcmp(b, "1,234,567"), "got %s", b);
    b[0] = 0; od_cat_int(b, 32, 0); CHECK(!strcmp(b, "0"), "got %s", b);
    b[0] = 0; od_cat_int(b, 32, 999); CHECK(!strcmp(b, "999"), "got %s", b);
    b[0] = 0; od_cat_int(b, 32, 1000); CHECK(!strcmp(b, "1,000"), "got %s", b);
    b[0] = 0; od_cat_int(b, 32, -4200); CHECK(!strcmp(b, "-4,200"), "got %s", b);
    b[0] = 0; od_cat_fixed2(b, 32, 650); CHECK(!strcmp(b, "6.50"), "got %s", b);
    b[0] = 0; od_cat_fixed2(b, 32, 105); CHECK(!strcmp(b, "1.05"), "got %s", b);
    b[0] = 0; od_cat_int(b, 5, 1234567); CHECK(strlen(b) == 4, "truncation len %d", (int) strlen(b));
}

static void test_targets(void) {
    int a, prev = 0;
    CHECK(od_blind_target_for(1, 0, 0) == 1500, "ante1 small");
    CHECK(od_blind_target_for(1, 1, 0) == 2200 || od_blind_target_for(1, 1, 0) == 2300, "ante1 big %d", od_blind_target_for(1, 1, 0));
    CHECK(od_blind_target_for(1, 2, 0) == 3000, "ante1 boss");
    CHECK(od_blind_target_for(1, 2, OD_BOSS_TOUGH_TARGET) == 3700, "tough %d", od_blind_target_for(1, 2, OD_BOSS_TOUGH_TARGET));
    for (a = 1; a < 200; a++) {
        int t = od_blind_target_for(a, 2, OD_BOSS_TOUGH_TARGET);
        CHECK(t >= prev && t > 0, "monotonic ante %d: %d < %d", a, t, prev);
        prev = t;
    }
}

/* Simulated player: kills per tick and damage chance depend on skill; plays whole runs and checks invariants. */
static int sim_run(unsigned seed, int skill, int verbose) {
    OdRun r; OdMeta m; int level, t, safety = 0;
    od_meta_init(&m);
    od_run_start(&r, &m, seed);
    while (r.phase != OD_PHASE_RUN_OVER && safety++ < 5000) {
        switch (r.phase) {
        case OD_PHASE_BLIND_SELECT:
            if (od_can_skip(&r) && od_rand_range(&r, 4) == 0) { CHECK(od_skip_blind(&r), "skip"); break; }
            CHECK(od_select_blind(&r, &level), "select");
            CHECK(level >= 0 && level <= 18, "level %d", level);
            break;
        case OD_PHASE_STAGE: {
            int dies = od_rand_range(&r, 100) < (r.ante > 6 ? 8 : 2);
            for (t = 0; t < 30 * 90; t++) {
                od_event_tick(&r);
                if (od_rand_range(&r, 12) == 0) od_event_kills(&r, 1 + od_rand_range(&r, 2) * (skill / 2));
                if (od_rand_range(&r, 400) == 0) od_event_bomb_used(&r);
                if (od_rand_range(&r, 500) == 0) od_event_damage(&r);
                CHECK(r.live.score >= 0 && r.live.score <= 2000000000, "score range %d", r.live.score);
                CHECK(od_hud_mult_x100(&r) >= 100, "mult");
                CHECK(r.live.score == r.live.scoreCombat + r.live.scoreSkill + r.live.scoreObjective, "buckets");
            }
            od_stage_end(&r, &m, !dies);
            break; }
        case OD_PHASE_CASHOUT:
            CHECK(r.cash.total == r.cash.reward + r.cash.interest + r.cash.overflow + r.cash.salvage, "cash sum");
            od_cashout_continue(&r);
            break;
        case OD_PHASE_SHOP: {
            int i;
            for (i = 0; i < OD_SHOP_SIZE; i++) {
                int before = r.credits;
                if (od_shop_buy(&r, i)) CHECK(r.credits < before, "buy charged");
            }
            if (od_rand_range(&r, 2)) od_shop_reroll(&r);
            for (i = 0; i < OD_SHOP_SIZE; i++) od_shop_buy(&r, i);
            CHECK(r.credits >= 0, "credits negative %d", r.credits);
            for (i = 0; i < OD_EQUIP_SLOTS; i++) CHECK(r.equip[i].level >= 1 && r.equip[i].level <= od_equip_def(r.equip[i].id)->maxLevel, "level");
            for (i = 0; i < OD_EQUIP_SLOTS; i++) CHECK(od_equip_def(r.equip[i].id)->slot == i, "slot %d holds %d", i, r.equip[i].id);
            od_shop_leave(&r);
            break; }
        default: CHECK(0, "bad phase %d", r.phase); return 0;
        }
    }
    CHECK(r.phase == OD_PHASE_RUN_OVER, "run did not end");
    if (verbose) printf("seed %u skill %d: ante %d, blinds %d, score %d, over=%d\n", seed, skill, r.ante, r.blindsCleared, r.runScore, r.overReason);
    return r.ante;
}

static void test_shop_rules(void) {
    OdRun r; OdMeta m; int level, i;
    od_meta_init(&m);
    od_run_start(&r, &m, 7);
    od_select_blind(&r, &level);
    r.live.score = r.target[0];
    od_stage_end(&r, &m, 1);
    CHECK(r.phase == OD_PHASE_CASHOUT, "cashout");
    CHECK(r.cash.reward == 3, "reward");
    od_cashout_continue(&r);
    CHECK(r.phase == OD_PHASE_SHOP, "shop");
    r.credits = 1000;
    for (i = 0; i < OD_SHOP_SIZE; i++) CHECK(r.shop[i].isPassive == (i >= 2), "slot kinds");
    /* locked items never appear */
    for (i = 0; i < 300; i++) {
        int k; od_shop_reroll(&r);
        for (k = 0; k < OD_SHOP_SIZE; k++) {
            if (!r.shop[k].id) continue;
            if (r.shop[k].isPassive) CHECK(od_passive_unlock_ante(r.shop[k].id) == 0, "locked passive %d", r.shop[k].id);
            else CHECK(od_equip_unlock_ante(r.shop[k].id) == 0, "locked equip %d", r.shop[k].id);
        }
        r.credits = 1000;
    }
    /* reroll pricing */
    r.rerollCost = 5; r.freeRerolls = 0; r.credits = 100;
    od_shop_reroll(&r); CHECK(r.credits == 95 && r.rerollCost == 6, "reroll cost");
    r.freeRerolls = 1; od_shop_reroll(&r); CHECK(r.credits == 95 && r.freeRerolls == 0, "free reroll");
    r.credits = 5; r.rerollCost = 6; CHECK(!od_shop_reroll(&r), "cannot afford");
    /* passive limit + sell */
    for (i = 0; i < OD_PASSIVE_SLOTS; i++) r.passive[i] = OD_PS_LUCKY_STAR;
    r.credits = 1000;
    CHECK(od_free_passive_slot(&r) == -1, "full");
    r.shop[2].id = OD_PS_HOT_STREAK; r.shop[2].isPassive = 1; r.shop[2].sold = 0;
    CHECK(!od_shop_buy(&r, 2), "buy with full slots");
    r.credits = 0; od_sell_passive(&r, 0); CHECK(r.credits == 2 && r.passive[0] == OD_PS_NONE, "sell half: %d", r.credits);
}

static void test_scoring(void) {
    OdRun r; OdMeta m; int level;
    od_meta_init(&m); od_run_start(&r, &m, 3); od_select_blind(&r, &level);
    CHECK(od_hud_chips(&r) == 12, "base chips %d", od_hud_chips(&r));
    CHECK(od_hud_mult_x100(&r) == 100, "base mult");
    od_event_kills(&r, 1);
    CHECK(r.live.score == 12 * 125 / 100, "first kill %d", r.live.score); /* 12 * 1.25 = 15 */
    CHECK(r.live.combo == 1, "combo");
    od_event_damage(&r);
    CHECK(r.live.combo == 0, "damage halves combo");
    /* combo expires */
    od_event_kills(&r, 4); { int i; for (i = 0; i < 100; i++) od_event_tick(&r); }
    CHECK(r.live.combo == 0, "combo expired");
    /* ablative */
    od_run_start(&r, &m, 3); r.equip[OD_SLOT_HULL].id = OD_EQ_ABLATIVE_HULL; od_select_blind(&r, &level);
    CHECK(od_event_damage(&r) == 1, "absorb"); CHECK(od_event_damage(&r) == 0, "second hit lands");
    /* hot streak */
    od_run_start(&r, &m, 3); r.passive[0] = OD_PS_HOT_STREAK; od_select_blind(&r, &level);
    od_event_kills(&r, 10); CHECK(od_hud_mult_x100(&r) == (100 + 250) * 150 / 100, "hot streak %d", od_hud_mult_x100(&r));
    /* boss conds */
    od_run_start(&r, &m, 3); r.current = 2; r.bossCond = OD_BOSS_NO_BOMBS; r.blindState[2] = OD_BLIND_UPCOMING;
    CHECK(!od_bombs_allowed(&r) && od_start_bombs(&r) == 0, "no bombs");
    r.bossCond = OD_BOSS_SINGLE_LASER; r.equip[OD_SLOT_LASER].id = OD_EQ_HYPER_CORE; CHECK(od_wanted_laser(&r) == 0, "single laser");
    r.bossCond = OD_BOSS_FRAIL_COMBO; CHECK(od_combo_window(&r) == 45, "frail");
    r.bossCond = OD_BOSS_NONE; CHECK(od_wanted_laser(&r) == 2, "hyper wanted");
    CHECK(od_start_bombs(&r) == 3, "start bombs");
    /* missed target */
    od_run_start(&r, &m, 3); od_select_blind(&r, &level); r.live.score = 10;
    od_stage_end(&r, &m, 1); CHECK(r.phase == OD_PHASE_RUN_OVER && r.overReason == OD_OVER_MISSED, "missed");
    /* death */
    od_run_start(&r, &m, 3); od_select_blind(&r, &level); od_stage_end(&r, &m, 0);
    CHECK(r.phase == OD_PHASE_RUN_OVER && r.overReason == OD_OVER_DIED, "died");
    /* skip tags & boss cannot be skipped */
    od_run_start(&r, &m, 3); { int c = r.credits; int tag = r.tag[0]; CHECK(od_skip_blind(&r), "skip");
        if (tag == OD_TAG_CREDITS) CHECK(r.credits == c + 6, "credit tag"); else CHECK(r.freeRerolls == 2, "reroll tag"); }
    od_skip_blind(&r); CHECK(!od_can_skip(&r) && r.current == 2, "boss unskippable");
}

static void test_unlocks(void) {
    OdRun r; OdMeta m; int level;
    od_meta_init(&m);
    CHECK(!(m.equipUnlocked & (1u << OD_EQ_HYPER_CORE)), "hyper locked");
    od_run_start(&r, &m, 5); r.ante = 3; od_select_blind(&r, &level); od_stage_end(&r, &m, 0);
    CHECK(m.equipUnlocked & (1u << OD_EQ_HYPER_CORE), "hyper unlocked at ante 3");
    CHECK(m.passiveUnlocked & (1u << OD_PS_THERMAL_CHARGE), "thermal unlocked");
    CHECK(m.numNewEquip == 2 && m.numNewPassive == 3, "new counts %d %d", m.numNewEquip, m.numNewPassive);
    CHECK(m.bestAnte == 3 && m.runsPlayed == 1, "meta");
    od_run_start(&r, &m, 5); CHECK(r.equipPool & (1u << OD_EQ_HYPER_CORE), "pool carries unlocks");
}

int main(void) {
    unsigned s; int hist[40] = {0}, i;
    test_util(); test_targets(); test_shop_rules(); test_scoring(); test_unlocks();
    for (s = 1; s <= 400; s++) { int a = sim_run(s * 2654435761u, 2 + (int) (s % 6) * 2, 0); hist[a < 39 ? a : 39]++; }
    printf("ante reached histogram:"); for (i = 1; i < 40; i++) if (hist[i]) printf(" %d:%d", i, hist[i]); printf("\n");
    sim_run(1, 6, 1); sim_run(2, 10, 1);
    printf(fails ? "FAILED (%d)\n" : "ALL OK\n", fails);
    return fails != 0;
}
