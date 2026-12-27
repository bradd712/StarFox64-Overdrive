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
            CHECK(r.cash.total == r.cash.reward + r.cash.interest + r.cash.overflow + r.cash.salvage + r.cash.contract + r.cash.mods, "cash sum");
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
    for (i = 0; i < OD_SHOP_SIZE; i++) CHECK(r.shop[i].isPassive + r.shop[i].isMod + r.shop[i].isActive <= 1, "one kind per slot");
    for (i = 0; i < 300; i++) {
        int k; od_shop_reroll(&r);
        for (k = 0; k < OD_SHOP_SIZE; k++) {
            if (!r.shop[k].id) continue;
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
    r.shop[2].id = OD_PS_HOT_STREAK; r.shop[2].isPassive = 1; r.shop[2].isMod = 0; r.shop[2].isActive = 0; r.shop[2].sold = 0;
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

static void test_cards(void) {
    OdRun r; OdMeta m; int level, i, base;
    od_meta_init(&m);
    od_run_start(&r, &m, 11);
    CHECK(od_passive_count(&r, OD_PS_FALCO_EGO) == 0, "none");
    r.passive[0] = OD_PS_BLUEPRINT; r.passive[1] = OD_PS_FALCO_EGO;
    CHECK(od_passive_count(&r, OD_PS_FALCO_EGO) == 2, "blueprint copies right: %d", od_passive_count(&r, OD_PS_FALCO_EGO));
    r.passive[0] = OD_PS_FALCO_EGO; r.passive[1] = OD_PS_BLUEPRINT; r.passive[2] = OD_PS_NONE;
    CHECK(od_passive_count(&r, OD_PS_FALCO_EGO) == 1, "blueprint with empty right copies nothing");

    /* formation + triple threat context */
    for (i = 0; i < OD_PASSIVE_SLOTS; i++) r.passive[i] = OD_PS_NONE;
    od_select_blind(&r, &level);
    base = od_hud_mult_x100(&r);
    r.passive[0] = OD_PS_FORMATION_ACE; r.passive[1] = OD_PS_TRIPLE_THREAT;
    od_event_kills(&r, 3);
    CHECK(od_hud_mult_x100(&r) >= base + 75 + 800 + 1200, "formation+triple mult %d", od_hud_mult_x100(&r));
    for (i = 0; i < 10; i++) od_event_tick(&r);
    CHECK(od_hud_mult_x100(&r) == base + 75 + 800, "burst expires %d", od_hud_mult_x100(&r));
    for (i = 0; i < 60; i++) od_event_tick(&r);
    CHECK(r.live.formationKills == 0, "formation expires");

    /* last stand needs 25% of the target and is consumed */
    r.passive[2] = OD_PS_LAST_STAND;
    r.live.score = 0;
    CHECK(!od_try_last_stand(&r), "last stand needs score");
    r.live.score = r.target[r.current] / 4;
    CHECK(od_try_last_stand(&r) && !od_has_passive(&r, OD_PS_LAST_STAND), "last stand consumed");

    /* ROB removes tough target */
    od_run_start(&r, &m, 12);
    r.bossCond = OD_BOSS_TOUGH_TARGET; r.current = OD_BLIND_BOSS; r.phase = OD_PHASE_BLIND_SELECT;
    base = od_blind_target_for(r.ante, OD_BLIND_BOSS, OD_BOSS_TOUGH_TARGET);
    r.passive[0] = OD_PS_ROB_OVERRIDE;
    od_select_blind(&r, &level);
    CHECK(r.target[OD_BLIND_BOSS] == od_blind_target_for(r.ante, OD_BLIND_BOSS, OD_BOSS_NONE) && r.target[2] < base, "rob");

    /* phantom */
    od_run_start(&r, &m, 13);
    r.phase = OD_PHASE_SHOP;
    r.passive[0] = OD_PS_PHANTOM_SQUADRON; r.passive[1] = OD_PS_CHAOS_CONTROL;
    CHECK(!od_phantom_ready(&r, 0), "phantom not ready");
    r.passiveAge[0] = 2;
    CHECK(od_phantom_ready(&r, 0) && od_sell_passive(&r, 0) && r.passive[0] == OD_PS_CHAOS_CONTROL && r.passive[1] == OD_PS_CHAOS_CONTROL, "phantom dup");

    /* campfire + experimental */
    od_run_start(&r, &m, 14);
    r.phase = OD_PHASE_SHOP; r.credits = 100;
    r.passive[0] = OD_PS_AFTERBURNER_CORE; r.passive[1] = OD_PS_LUCKY_STAR;
    od_sell_passive(&r, 1);
    CHECK(r.campfireX == 25, "campfire %d", r.campfireX);
}

static void test_mods(void) {
    OdRun r; OdMeta m; int level, i, sh, base;
    od_meta_init(&m);
    od_run_start(&r, &m, 21);
    r.phase = OD_PHASE_SHOP; r.credits = 1000;
    /* buying an upgrade fills a mod slot, never a passive slot */
    r.shop[4].id = OD_MOD_GOLDEN_ARWING; r.shop[4].isMod = 1; r.shop[4].isPassive = 0; r.shop[4].sold = 0;
    CHECK(od_shop_buy(&r, 4) && r.mod[0] == OD_MOD_GOLDEN_ARWING && r.passive[0] == 0, "buy mod");
    CHECK(od_sell_mod(&r, 0) && r.mod[0] == 0, "sell mod");
    r.phase = OD_PHASE_BLIND_SELECT; od_select_blind(&r, &level);
    r.mod[0] = OD_MOD_GOLDEN_ARWING;
    i = r.credits; od_event_kills(&r, 10);
    CHECK(r.credits == i + 1, "golden arwing");
    r.mod[1] = OD_MOD_VAMPIRE; od_event_kills(&r, 10);
    CHECK(od_take_heal(&r) == 16 && od_take_heal(&r) == 0, "vampire heal");
    /* Phoenix once per stage, Extra Life consumed */
    r.mod[2] = OD_MOD_PHOENIX; r.mod[3] = OD_MOD_EXTRA_LIFE;
    CHECK(od_try_revive(&r, &sh) && sh == 128, "phoenix");
    CHECK(od_try_revive(&r, &sh) && sh == 100 && !od_has_mod(&r, OD_MOD_EXTRA_LIFE), "extra life");
    CHECK(!od_try_revive(&r, &sh), "nothing left");
    /* emergency shield once */
    r.mod[3] = OD_MOD_EMERGENCY_SHIELD;
    CHECK(!od_emergency_check(&r, 200) && od_emergency_check(&r, 40) && !od_emergency_check(&r, 30), "emergency");
    /* berserker */
    r.mod[0] = OD_MOD_BERSERKER; r.mod[1] = 0;
    od_set_shield_pct(&r, 100); base = od_hud_mult_x100(&r);
    od_set_shield_pct(&r, 0);   CHECK(od_hud_mult_x100(&r) == base * 2, "berserker %d vs %d", od_hud_mult_x100(&r), base);
    CHECK(od_damage_scale_pct(&r) == 100, "no wings");
    r.mod[1] = OD_MOD_REINFORCED_WINGS; CHECK(od_damage_scale_pct(&r) == 75, "wings");
}

static void test_history(void) {
    OdRun r; OdMeta m; int level, i;
    od_meta_init(&m);
    od_run_start(&r, &m, 5);
    r.phase = OD_PHASE_BLIND_SELECT; od_select_blind(&r, &level);
    CHECK(od_combo_timer_pct(&r) == 0 && r.live.histCount == 0, "empty at start");
    od_event_kills(&r, 1);
    CHECK(r.live.histCount == 1 && r.live.histPts[0] > 0, "kill logged");
    CHECK(od_combo_timer_pct(&r) > 90, "timer full after a kill %d", od_combo_timer_pct(&r));
    for (i = 0; i < 60; i++) od_event_tick(&r);
    CHECK(od_combo_timer_pct(&r) < 60 && od_combo_timer_pct(&r) > 0, "timer drains %d", od_combo_timer_pct(&r));
    for (i = 0; i < 60; i++) od_event_tick(&r);
    CHECK(r.live.combo == 0 && r.live.histCount == 0, "history cleared on combo break");
    /* bounded: many distinct events never exceed the ring */
    for (i = 0; i < 200; i++) { od_event_kills(&r, 1 + (i % 4)); od_event_tick(&r); od_event_tick(&r); od_event_tick(&r); }
    CHECK(r.live.histCount >= 0 && r.live.histCount <= OD_HIST, "history bounded %d", r.live.histCount);
    for (i = 0; i < r.live.histCount; i++) CHECK(r.live.histAge[i] <= OD_HIST_FADE_TICKS, "aged out");
}

static void test_scoring_consistency(void) {
    OdRun r; OdMeta m; int level, i, k;
    for (k = 0; k < 20; k++) {
        od_meta_init(&m);
        od_run_start(&r, &m, 900 + k);
        r.phase = OD_PHASE_BLIND_SELECT; od_select_blind(&r, &level);
        for (i = 0; i < 3000; i++) {
            int before = r.live.score;
            int histBefore = r.live.histCount > 0 ? r.live.histPts[0] : 0;
            int n = r.live.histCount > 0 ? r.live.histN[0] : 0;
            int kindBefore = r.live.histCount > 0 ? r.live.histKind[0] : 0;
            if (i % 7 == 0) {
                od_event_kills(&r, 1 + (i % 3));
                if (r.live.score > before) {
                    int gained = r.live.score - before;
                    int merged = r.live.histKind[0] == kindBefore && n > 0 && r.live.histN[0] == n + 1;
                    int shown = merged ? r.live.histPts[0] - histBefore : r.live.histPts[0];
                    CHECK(shown == gained || r.live.score >= 2000000000 - 1, "history %d vs gained %d", shown, gained);
                }
            }
            od_event_tick(&r);
            CHECK(r.live.score == r.live.scoreCombat + r.live.scoreSkill + r.live.scoreObjective, "buckets %d != %d+%d+%d",
                  r.live.score, r.live.scoreCombat, r.live.scoreSkill, r.live.scoreObjective);
        }
    }
}

static void test_debug_mode(void) {
    OdRun r; OdMeta m; int i;
    od_meta_init(&m);
    od_run_start(&r, &m, 77);
    r.phase = OD_PHASE_SHOP; r.credits = 0;
    CHECK(!od_debug_give(&r, 3, OD_AB_HYPERDRIVE), "give refused outside debug mode");
    od_debug_set(&r, 1);
    CHECK(od_debug_give(&r, 3, OD_AB_HYPERDRIVE) && r.active == OD_AB_HYPERDRIVE, "free active");
    for (i = 1; i < OD_MOD_COUNT; i++) CHECK(od_debug_give(&r, 2, i), "mod %d", i);
    for (i = 1; i < OD_PS_COUNT; i++) CHECK(od_debug_give(&r, 1, i), "passive %d", i);
    for (i = 1; i < OD_EQ_COUNT; i++) CHECK(od_debug_give(&r, 0, i), "equip %d", i);
    CHECK(od_debug_remove(&r, 1, 0) && r.passive[0] == 0, "remove passive");
    CHECK(od_debug_remove(&r, 3, 0) && r.active == 0, "remove active");
    CHECK(od_shop_item_price(&r, &r.shop[0]) == 0, "shop is free");
    CHECK(r.credits == 0, "no credits spent");
    od_debug_set(&r, 0);
    CHECK(!od_debug_give(&r, 3, OD_AB_HYPERDRIVE), "off again");
    od_debug_set(&r, 1);
    for (i = 0; i < 50; i++) { r.phase = OD_PHASE_STAGE; od_stage_end(&r, &m, 0); if (r.phase == OD_PHASE_RUN_OVER) break; }
    CHECK(m.runsPlayed == 0 && m.bestScore == 0, "meta untouched %d", m.runsPlayed);
}

static void test_shop_fuzz(void) {
    unsigned int rng = 12345u;
    int k, i;
    for (k = 0; k < 60; k++) {
        OdRun r; OdMeta m; int level;
        od_meta_init(&m);
        od_run_start(&r, &m, 5000 + k);
        r.phase = OD_PHASE_BLIND_SELECT;
        od_select_blind(&r, &level);
        r.live.score = r.target[r.current] + 100;
        od_stage_end(&r, &m, 1);
        od_cashout_continue(&r);
        for (i = 0; i < 4000; i++) {
            int before = r.credits;
            rng = rng * 1664525u + 1013904223u;
            if (r.phase != OD_PHASE_SHOP) break;
            switch ((rng >> 16) % 8) {
                case 0: case 1: case 2: {
                    int idx = (int) ((rng >> 8) % OD_SHOP_SIZE);
                    int price = od_shop_item_price(&r, &r.shop[idx]);
                    int wasSold = r.shop[idx].sold;
                    int ok = od_shop_buy(&r, idx);
                    if (ok) { CHECK(!wasSold, "bought a sold item"); CHECK(r.credits == before - price, "credits %d vs %d-%d", r.credits, before, price); }
                    else CHECK(r.credits == before, "failed buy changed credits");
                    /* the same press twice in a row must not buy twice */
                    if (ok) CHECK(!od_shop_buy(&r, idx), "double buy");
                    break; }
                case 3: od_shop_reroll(&r); break;
                case 4: od_sell_passive(&r, (int) ((rng >> 8) % OD_PASSIVE_SLOTS)); break;
                case 5: od_sell_mod(&r, (int) ((rng >> 8) % OD_MOD_SLOTS)); break;
                case 6: od_sell_active(&r); break;
                case 7: r.credits += 20; break;
            }
            CHECK(od_run_validate(&r) == 0, "invalid state after op at step %d", i);
        }
    }
}

static void test_fit_font(void) {
    int i;
    CHECK(od_fit_font("Short", 200, 1, 17, 12) == 17, "short text keeps its size");
    CHECK(od_fit_font("A very long upgrade name that cannot possibly fit on one line", 200, 1, 17, 12) == 12, "long text shrinks to the minimum");
    CHECK(od_fit_font("A long description that wraps over two lines but fits", 220, 3, 12, 9) >= 9, "wrapping preferred");
    for (i = 1; i < OD_PS_COUNT; i++) {
        const OdPassiveDef* d = od_passive_def(i);
        int px = od_fit_font(d->desc, 220, 6, 12, 9);
        CHECK(px >= 9 && px <= 12, "font in range");
    }
}

static void test_all_abilities(void) {
    int id, i;
    for (id = 1; id < OD_AB_COUNT; id++) {
        OdRun r; OdMeta m; int level, fired = 0, tookHits = 0;
        od_meta_init(&m);
        od_run_start(&r, &m, 300 + id);
        r.active = id;
        r.phase = OD_PHASE_BLIND_SELECT;
        od_select_blind(&r, &level);
        r.live.shieldPct = 60;
        for (i = 0; i < 2400; i++) {
            int before;
            if (i % 5 == 0) od_event_kills(&r, 1 + i % 3);
            if (i % 40 == 0 && od_ability_ready(&r)) { CHECK(od_activate_ability(&r) == id, "activate %d", id); fired++; }
            if (i % 55 == 0) { before = r.live.damageTaken; od_event_damage(&r); if (r.live.damageTaken > before) tookHits++; }
            od_event_tick(&r);
            CHECK(r.live.score == r.live.scoreCombat + r.live.scoreSkill + r.live.scoreObjective, "buckets ability %d", id);
            CHECK(r.live.score >= 0 && r.credits >= 0 && r.live.abLeft >= 0 && r.live.abCooldown >= 0, "ranges ability %d", id);
            CHECK(r.live.histCount <= OD_HIST, "hist");
            od_take_heal(&r); od_take_bombs(&r);
        }
        CHECK(fired >= 1, "ability %d never became ready (%d)", id, fired);
        CHECK(od_run_validate(&r) == 0, "state after ability %d", id);
    }
    {
        /* specific behaviours */
        OdRun r; OdMeta m; int level, before, a, b;
        od_meta_init(&m);
        od_run_start(&r, &m, 99);
        r.active = OD_AB_GHOST_PROTOCOL; r.phase = OD_PHASE_BLIND_SELECT; od_select_blind(&r, &level);
        od_activate_ability(&r);
        before = r.live.damageTaken; od_event_damage(&r);
        CHECK(r.live.damageTaken == before, "ghost protocol ignores hits");
        r.active = OD_AB_PEPPY; r.live.abLeft = 0; r.live.abCooldown = 0; od_activate_ability(&r);
        for (a = 0; a < 3; a++) { before = r.live.damageTaken; od_event_damage(&r); CHECK(r.live.damageTaken == before, "peppy intercepts %d", a); }
        before = r.live.damageTaken; od_event_damage(&r); CHECK(r.live.damageTaken == before + 1, "peppy is spent after 3");
        r.active = OD_AB_CLUSTER_BOMB; r.live.abLeft = 0; r.live.abCooldown = 0; r.live.bombReq = 0;
        od_activate_ability(&r); CHECK(r.live.bombReq == 3, "cluster bomb adds 3 bombs");
        r.active = OD_AB_ENERGY_ABSORPTION; r.live.abLeft = 0; r.live.abCooldown = 0; od_activate_ability(&r);
        od_event_damage(&r); od_event_damage(&r);
        CHECK(r.live.abCharge == 2, "energy absorption stores hits");
        a = r.live.score; od_event_kills(&r, 1); b = r.live.score - a;
        CHECK(r.live.abCharge == 0 && b > 0, "stored hits are spent on the next kill");
        r.active = OD_AB_CHRONO_REWIND; r.live.abLeft = 0; r.live.abCooldown = 0; r.live.shieldPct = 20;
        r.live.shieldHist[3] = 90; r.live.healReq = 0; od_activate_ability(&r);
        CHECK(r.live.healReq > 150, "chrono rewind heals back toward the best recent shield %d", r.live.healReq);
        r.active = OD_AB_DEAD_EYE; r.live.abLeft = 0; r.live.abCooldown = 0; od_activate_ability(&r);
        a = r.live.score; od_marked_kill(&r);
        CHECK(r.live.score > a, "a Dead Eye mark pays when its target dies");
        r.active = OD_AB_BOUNTY_HUNTER; r.live.abLeft = 0; r.live.abCooldown = 0; od_activate_ability(&r);
        r.live.abWorld = 1;
        a = r.live.score; od_event_kills(&r, 1); b = r.live.score - a;
        r.live.abMark = 1; a = r.live.score; od_marked_kill(&r);
        CHECK(r.live.score > a && b > 0, "a world-marked bounty pays on the marked kill, not on any kill");
        r.live.abWorld = 0;
        r.active = OD_AB_NOVA_BURST; r.live.abLeft = 0; r.live.abCooldown = 0; a = r.live.score; od_activate_ability(&r);
        for (b = 0; b < 4 * OD_TICKS_PER_SEC + 2; b++) od_event_tick(&r);
        CHECK(r.live.score > a, "nova burst pays when the charge ends");
    }
}

static void test_abilities(void) {
    OdRun r; OdMeta m; int level, i, a, kinds[4] = { 0, 0, 0, 0 }, pts;
    od_meta_init(&m);
    od_run_start(&r, &m, 31);
    /* shop slots are fully random: all four kinds show up, in any mix */
    r.phase = OD_PHASE_SHOP; r.credits = 1000;
    for (i = 0; i < 300; i++) {
        int k;
        r.phase = OD_PHASE_CASHOUT; od_cashout_continue(&r);
        for (k = 0; k < OD_SHOP_SIZE; k++) if (r.shop[k].id) kinds[r.shop[k].isActive ? 3 : (r.shop[k].isMod ? 2 : (r.shop[k].isPassive ? 1 : 0))]++;
    }
    CHECK(kinds[0] && kinds[1] && kinds[2] && kinds[3], "all kinds sold %d %d %d %d", kinds[0], kinds[1], kinds[2], kinds[3]);
    /* buy + replace + sell */
    r.phase = OD_PHASE_SHOP; r.credits = 1000;
    r.shop[0].id = OD_AB_HYPERDRIVE; r.shop[0].isActive = 1; r.shop[0].isPassive = r.shop[0].isMod = 0; r.shop[0].sold = 0;
    CHECK(od_shop_buy(&r, 0) && r.active == OD_AB_HYPERDRIVE, "buy ability");
    CHECK(od_sell_active(&r) && r.active == 0, "sell ability");
    /* bounty hunter: next kill x3 */
    r.active = OD_AB_BOUNTY_HUNTER;
    r.phase = OD_PHASE_BLIND_SELECT; od_select_blind(&r, &level);
    CHECK(od_ability_ready(&r), "ready");
    od_event_kills(&r, 1); pts = r.live.score;
    r.live.score = 0; r.live.combo = 0;
    CHECK(od_activate_ability(&r) == OD_AB_BOUNTY_HUNTER && !od_ability_ready(&r), "fires");
    od_event_kills(&r, 1);
    CHECK(r.live.score >= pts * 3 - 3 && r.live.abMark == 0, "x3 kill %d vs %d", r.live.score, pts);
    for (i = 0; i < 18 * OD_TICKS_PER_SEC; i++) od_event_tick(&r);
    CHECK(od_ability_ready(&r), "cooldown ends");
    /* high roller affects exactly 10 kills */
    r.active = OD_AB_HIGH_ROLLER; r.live.abLeft = r.live.abCooldown = 0;
    od_activate_ability(&r);
    CHECK(r.live.abRollLeft == 10 && (r.live.abRollMult == 200 || r.live.abRollMult == 50), "roller");
    for (i = 0; i < 10; i++) od_event_kills(&r, 1);
    CHECK(r.live.abRollLeft == 0 && r.live.abLeft == 0, "roller done");
    /* overdrive shield absorbs a hit and pays out when it ends */
    r.active = OD_AB_OVERDRIVE_SHIELD; r.live.abLeft = r.live.abCooldown = 0;
    od_activate_ability(&r);
    CHECK(od_event_damage(&r) == 1 && r.live.damageTaken == 0, "shield absorbs");
    a = r.live.score;
    for (i = 0; i < 6 * OD_TICKS_PER_SEC; i++) od_event_tick(&r);
    CHECK(r.live.score > a, "burst");
    /* perfect run: a hit cancels it */
    r.active = OD_AB_PERFECT_RUN; r.live.abLeft = r.live.abCooldown = 0;
    od_activate_ability(&r);
    for (i = 0; i < 4 * OD_TICKS_PER_SEC; i++) od_event_tick(&r);
    a = od_hud_mult_x100(&r);
    CHECK(a >= 100 + 150, "perfect run builds mult %d", a);
    od_event_damage(&r);
    CHECK(r.live.abLeft == 0, "hit ends perfect run");
    /* emergency extraction: one charge per blind */
    r.active = OD_AB_EMERGENCY_EXTRACTION; r.live.abLeft = r.live.abCooldown = 0; r.live.abCharges = 1;
    CHECK(od_activate_ability(&r) && od_take_heal(&r) == 100 && !od_ability_ready(&r), "extraction");
}

static void test_no_unlocks(void) {
    OdRun r; OdMeta m; int level, seen_rare = 0, seen_leg = 0, i, n;
    od_meta_init(&m);
    od_run_start(&r, &m, 5);
    r.ante = 8; r.phase = OD_PHASE_SHOP; r.credits = 1000;
    for (n = 0; n < 200; n++) {
        od_cashout_continue(&r); r.phase = OD_PHASE_CASHOUT; od_cashout_continue(&r);
        for (i = 0; i < OD_SHOP_SIZE; i++) {
            int id = r.shop[i].id;
            if (!id) continue;
            if (r.shop[i].isPassive) { int rar = od_passive_def(id)->rarity; if (rar == OD_RARITY_RARE) seen_rare = 1; if (rar == OD_RARITY_LEGENDARY) seen_leg = 1; }
        }
    }
    (void) level;
    CHECK(seen_rare && seen_leg, "late-game rarities appear from the start");
    /* ante 1 shops can already offer rare equipment (Hyper Core / Arc / Cluster / Afterburner) */
    od_run_start(&r, &m, 9); r.phase = OD_PHASE_CASHOUT; n = 0;
    for (i = 0; i < 300; i++) { int j; r.phase = OD_PHASE_CASHOUT; od_cashout_continue(&r);
        for (j = 0; j < 2; j++) if (r.shop[j].id == OD_EQ_HYPER_CORE || r.shop[j].id == OD_EQ_ARC_CANNON) n = 1; }
    CHECK(n, "hyper/arc offered at ante 1");
}


/* ---- patch content: 16 equipment, 5 Flight Cards, 4 Upgrades ---- */
static void begin(OdRun* r, OdMeta* m, unsigned seed) {
    int level;
    od_meta_init(m); od_run_start(r, m, seed);
    r->phase = OD_PHASE_BLIND_SELECT; od_select_blind(r, &level);
}
static void equip(OdRun* r, int id, int lv) { const OdEquipDef* d = od_equip_def(id); r->equip[d->slot].id = id; r->equip[d->slot].level = lv; }

static void test_new_content(void) {
    OdRun r; OdMeta m; int i, a, b, lv;
    /* every table row sits at its own id, and names/abbreviations fit */
    for (i = 1; i < OD_EQ_COUNT; i++) CHECK(od_equip_def(i)->id == i && od_equip_def(i)->maxLevel >= 3, "equip row %d", i);
    for (i = 1; i < OD_PS_COUNT; i++) CHECK(od_passive_def(i)->id == i, "passive row %d", i);
    for (i = 1; i < OD_MOD_COUNT; i++) CHECK(od_mod_def(i)->id == i, "mod row %d", i);

    /* laser: Plasma Repeater pays more on every 4th combo kill; Nova on formations */
    begin(&r, &m, 31); equip(&r, OD_EQ_PLASMA_REPEATER, 1);
    od_event_kills(&r, 1); od_event_kills(&r, 1); od_event_kills(&r, 1); a = r.live.score; od_event_kills(&r, 1); b = r.live.score - a;
    begin(&r, &m, 31); od_event_kills(&r, 1); od_event_kills(&r, 1); od_event_kills(&r, 1); a = r.live.score; od_event_kills(&r, 1);
    CHECK(b > r.live.score - a, "plasma 4th kill pays more (%d vs %d)", b, r.live.score - a);
    begin(&r, &m, 32); equip(&r, OD_EQ_TWIN_NOVA, 2); od_event_kills(&r, 3); a = r.live.score;
    begin(&r, &m, 32); od_event_kills(&r, 3);
    CHECK(a > r.live.score, "nova formation bonus");
    begin(&r, &m, 33); equip(&r, OD_EQ_RAIL_ACCELERATOR, 1);
    for (i = 0; i < 9; i++) od_event_kills(&r, 1);
    a = r.live.score; od_event_kills(&r, 1); b = r.live.score - a;
    begin(&r, &m, 33); for (i = 0; i < 9; i++) od_event_kills(&r, 1); a = r.live.score; od_event_kills(&r, 1);
    CHECK(b > r.live.score - a, "rail accelerator 10th kill (%d vs %d)", b, r.live.score - a);
    begin(&r, &m, 34); equip(&r, OD_EQ_ANDROSS_PROTOTYPE, 1); a = r.live.score;
    for (i = 0; i < 26 * OD_TICKS_PER_SEC; i++) od_event_tick(&r);
    CHECK(r.live.scoreSkill > 0 && od_wanted_laser(&r) == 2, "andross prototype blast");

    /* bombs: every bomb equipment starts with 2 + level bombs */
    begin(&r, &m, 35);
    for (i = OD_EQ_SEEKER_PAYLOAD; i <= OD_EQ_PLANET_BUSTER; i++) { equip(&r, i, 2); CHECK(od_start_bombs(&r) == 4, "bombs %d", i); }
    equip(&r, OD_EQ_SEEKER_PAYLOAD, 1); od_event_kills(&r, 1); a = r.live.flatMultX100; od_event_bomb_used(&r); od_event_kills(&r, 1);
    CHECK(r.live.flatMultX100 == a + 30, "seeker mult");
    equip(&r, OD_EQ_PLANET_BUSTER, 2); a = r.live.flatMultX100; od_event_bomb_used(&r);
    CHECK(r.live.flatMultX100 == a + 100, "planet buster");
    equip(&r, OD_EQ_EMP_WARHEAD, 1); r.live.combo = 20; od_event_bomb_used(&r); od_event_damage(&r);
    CHECK(r.live.combo == 20, "emp protects the combo");
    for (i = 0; i < 5 * OD_TICKS_PER_SEC; i++) od_event_tick(&r);
    r.live.combo = 20; od_event_damage(&r);
    CHECK(r.live.combo == 10, "emp wears off");

    /* hull */
    begin(&r, &m, 36); equip(&r, OD_EQ_KINETIC_CONVERTER, 1); a = r.live.score; od_event_damage(&r);
    CHECK(r.live.score > a, "kinetic converter pays on hit");
    equip(&r, OD_EQ_PHASE_SHIELD, 1); a = r.live.flatMultX100;
    for (i = 0; i < 7 * OD_TICKS_PER_SEC; i++) od_event_tick(&r);
    CHECK(r.live.flatMultX100 > a, "phase shield mult");
    begin(&r, &m, 37); equip(&r, OD_EQ_REFLECTIVE_ARMOR, 1); od_event_damage(&r); od_event_damage(&r); a = r.live.score;
    for (i = 0; i < 8 * OD_TICKS_PER_SEC; i++) od_event_tick(&r);
    CHECK(r.live.score > a && r.live.reflectStored == 0, "reflective armor");
    begin(&r, &m, 38); equip(&r, OD_EQ_BIO_ARMOR, 1); od_event_kills(&r, 10);
    CHECK(od_take_heal(&r) == 8, "bio armor heal");

    /* engine */
    begin(&r, &m, 39); equip(&r, OD_EQ_VECTOR_THRUSTERS, 1); a = r.live.flatMultX100;
    for (i = 0; i < 2 * OD_TICKS_PER_SEC; i++) od_event_boost(&r);
    CHECK(r.live.flatMultX100 == a + 15, "vector thrusters");
    begin(&r, &m, 40); equip(&r, OD_EQ_WARP_CAPACITOR, 1);
    for (i = 0; i < 23 * OD_TICKS_PER_SEC; i++) od_event_tick(&r);
    CHECK(od_take_boost(&r) == 1 && od_take_boost(&r) == 0, "warp capacitor");
    begin(&r, &m, 41); equip(&r, OD_EQ_TACHYON_DRIVE, 1); a = od_hud_mult_x100(&r); od_event_kills(&r, 5); b = od_hud_mult_x100(&r);
    od_event_damage(&r); od_event_tick(&r);
    CHECK(b > a && od_hud_mult_x100(&r) < b, "tachyon grows and resets on a hit");
    begin(&r, &m, 42); equip(&r, OD_EQ_GREAT_FOX_ENGINE, 1);
    for (i = 0; i < 29 * OD_TICKS_PER_SEC; i++) od_event_tick(&r);
    CHECK(r.live.gfLeft > 0, "great fox overdrive starts");
    a = r.live.score; od_event_kills(&r, 1); b = r.live.score - a;
    begin(&r, &m, 42); a = r.live.score; od_event_kills(&r, 1);
    CHECK(b >= 2 * (r.live.score - a), "overdrive doubles kills");

    /* Flight Cards */
    begin(&r, &m, 43); r.passive[0] = OD_PS_WOLFS_RIVALRY; a = od_hud_mult_x100(&r); r.live.combo = 25; b = od_hud_mult_x100(&r);
    begin(&r, &m, 43); r.live.combo = 25; CHECK(b > od_hud_mult_x100(&r), "wolf's rivalry at combo 25");
    begin(&r, &m, 44); r.passive[0] = OD_PS_SLIPPYS_WORKSHOP; a = od_hud_chips(&r);
    r.phase = OD_PHASE_SHOP; r.credits = 1000; equip(&r, OD_EQ_BASIC_LASER, 1);
    r.shop[0].id = OD_EQ_BASIC_LASER; r.shop[0].isPassive = r.shop[0].isMod = r.shop[0].isActive = 0; r.shop[0].sold = 0;
    CHECK(od_shop_buy(&r, 0) && od_hud_chips(&r) > a + 10, "slippy's workshop");
    begin(&r, &m, 45); r.passive[0] = OD_PS_STAR_WOLF_CONTRACT; r.passive[1] = OD_PS_PEPPYS_WISDOM; r.live.kills = 0;
    od_event_kills(&r, 80); r.live.score = r.target[r.current] + 5; a = r.credits;
    od_stage_end(&r, &m, 1);
    CHECK(r.cash.contract == 2 && r.cash.mods >= 3 && r.credits > a, "star wolf + peppy payouts");
    begin(&r, &m, 46); r.passive[0] = OD_PS_GREAT_FOX_SUPPORT; equip(&r, OD_EQ_BASIC_LASER, 1); r.blindsCleared = 2;
    r.live.score = r.target[r.current] + 5; od_stage_end(&r, &m, 1);
    CHECK(r.equip[OD_SLOT_LASER].level == 2 && r.cash.supportEquip == OD_EQ_BASIC_LASER, "great fox support upgrade");

    /* Upgrades */
    begin(&r, &m, 47); a = od_hud_mult_x100(&r); r.mod[0] = OD_MOD_BLACK_HOLE; r.live.kills = 100; b = od_hud_mult_x100(&r);
    CHECK(b == a + 400, "black hole %d", b - a);
    begin(&r, &m, 48); r.phase = OD_PHASE_SHOP; { OdShopItem it; it.isPassive = it.isMod = it.isActive = 0; it.id = OD_EQ_TWIN_LENS; it.sold = 0;
      a = od_shop_item_price(&r, &it); r.mod[0] = OD_MOD_RESEARCH_GRANT; CHECK(od_shop_item_price(&r, &it) < a, "research grant"); }
    begin(&r, &m, 49); r.mod[0] = OD_MOD_VENOMIAN_TECH; r.current = 2; r.live.score = r.target[2] + 5; a = od_hud_mult_x100(&r);
    od_stage_end(&r, &m, 1); CHECK(r.venomX100 == 40 && od_hud_mult_x100(&r) == a + 40, "venomian tech permanent mult");
    begin(&r, &m, 50); equip(&r, OD_EQ_TWIN_LENS, 3); a = od_hud_chips(&r); r.mod[0] = OD_MOD_ANDROSS_FORMULA;
    CHECK(od_hud_chips(&r) > a, "andross formula");

    /* validation and clamping with everything at once */
    begin(&r, &m, 51);
    for (i = OD_EQ_PLASMA_REPEATER; i < OD_EQ_COUNT; i++) equip(&r, i, od_equip_def(i)->maxLevel);
    for (i = 0; i < OD_MOD_SLOTS; i++) r.mod[i] = OD_MOD_BLACK_HOLE + i;
    for (i = 0; i < OD_PASSIVE_SLOTS; i++) r.passive[i] = OD_PS_PEPPYS_WISDOM + (i % 5);
    for (lv = 0; lv < 400; lv++) { od_event_kills(&r, 1 + lv % 4); if (lv % 13 == 0) od_event_damage(&r); if (lv % 17 == 0) od_event_bomb_used(&r); for (i = 0; i < 30; i++) { od_event_tick(&r); od_event_boost(&r); } }
    CHECK(r.live.score >= 0 && r.live.score <= 2000000000 && od_hud_mult_x100(&r) <= 1000000 && od_run_validate(&r) >= 0, "everything stacked stays in range");
}

static void test_idea_update(void) {
    OdRun r; OdMeta m; int i, a, b;
    /* Slipstream: +2 chips per 5 kills in a row, reset by a hit */
    begin(&r, &m, 71); r.passive[0] = OD_PS_SLIPSTREAM; a = od_hud_chips(&r);
    od_event_kills(&r, 5); CHECK(od_hud_chips(&r) == a + 2, "slipstream +2");
    od_event_damage(&r); CHECK(od_hud_chips(&r) == a, "slipstream resets on a hit");
    /* Combat Reflexes: +1 Mult per 5 kills */
    begin(&r, &m, 72); r.passive[0] = OD_PS_COMBAT_REFLEXES; a = r.live.flatMultX100;
    od_event_kills(&r, 10); CHECK(r.live.flatMultX100 == a + 200, "reflexes +2 Mult after 10 kills");
    /* Salvage Protocol: every bomb pays one bonus */
    begin(&r, &m, 73); r.passive[0] = OD_PS_SALVAGE_PROTOCOL;
    a = r.live.salvChips + r.live.flatMultX100 + r.live.salvCombat; od_event_bomb_used(&r);
    CHECK(r.live.salvChips + r.live.flatMultX100 + r.live.salvCombat > a, "salvage bonus");
    /* Lucky Flight Computer: +1..+6 Mult each blind */
    for (i = 0; i < 30; i++) { begin(&r, &m, 100 + i); r.passive[0] = OD_PS_LUCKY_COMPUTER; r.phase = OD_PHASE_BLIND_SELECT; { int lv; r.live.flatMultX100 = 0; od_select_blind(&r, &lv); } CHECK(r.live.flatMultX100 >= 100 && r.live.flatMultX100 <= 600 && r.live.popKind == OD_POP_LUCKY, "lucky roll %d", r.live.flatMultX100); }
    /* Formation Geometry: 2/3/4/5 kills -> +2/+4/+7/+11 */
    begin(&r, &m, 74); a = od_hud_mult_x100(&r); od_event_kills(&r, 1); b = od_hud_mult_x100(&r);
    r.passive[0] = OD_PS_FORMATION_GEOMETRY; begin(&r, &m, 74); r.passive[0] = OD_PS_FORMATION_GEOMETRY;
    od_event_kills(&r, 5); CHECK(od_hud_mult_x100(&r) >= 100 + 5 * 25 + 1100, "formation of 5 pays +11");
    /* Afterimage: the 10th kill scores twice */
    begin(&r, &m, 75); od_event_kills(&r, 9); a = r.live.score; od_event_kills(&r, 1); a = r.live.score - a;
    begin(&r, &m, 75); r.passive[0] = OD_PS_AFTERIMAGE; od_event_kills(&r, 9); b = r.live.score; od_event_kills(&r, 1); b = r.live.score - b;
    CHECK(b >= a * 2 - 2 && b <= a * 2 + 2, "afterimage doubles the 10th kill (%d vs %d)", a, b);
    /* Loaded Dice: 6th kill gets +50% */
    begin(&r, &m, 76); od_event_kills(&r, 5); a = r.live.score; od_event_kills(&r, 1); a = r.live.score - a;
    begin(&r, &m, 76); r.passive[0] = OD_PS_LOADED_DICE; od_event_kills(&r, 5); b = r.live.score; od_event_kills(&r, 1); b = r.live.score - b;
    CHECK(b > a, "loaded dice bonus");
    /* Built Different grows per cleared blind, and works without Vector Thrusters */
    begin(&r, &m, 77); equip(&r, OD_EQ_BUILT_DIFFERENT, 1); a = r.live.flatMultX100;
    for (i = 0; i < 2 * OD_TICKS_PER_SEC; i++) od_event_boost(&r);
    b = r.live.flatMultX100 - a; CHECK(b == 20, "built different +0.2 per 2 s (%d)", b);
    r.blindsCleared = 5; a = r.live.flatMultX100; for (i = 0; i < 2 * OD_TICKS_PER_SEC; i++) od_event_boost(&r);
    CHECK(r.live.flatMultX100 - a == 30, "built different +50%% after 5 blinds (%d)", r.live.flatMultX100 - a);
    /* Momentum Bank: next combo keeps 25% of the last combo's Combo Mult */
    begin(&r, &m, 78); equip(&r, OD_EQ_MOMENTUM_BANK, 1); od_event_kills(&r, 20);
    for (i = 0; i < 20 * OD_TICKS_PER_SEC && r.live.combo > 0; i++) od_event_tick(&r);
    CHECK(r.live.combo == 0 && r.live.bankMultX100 == (20 * 25 * 25) / 100, "bank stored %d", r.live.bankMultX100);
    a = od_hud_mult_x100(&r); od_event_kills(&r, 1); b = od_hud_mult_x100(&r);
    CHECK(b > a, "bank applies to the next combo");
}

static void test_pops(void) {
    OdRun r; OdMeta m; int i, seq, seen = 0;
    begin(&r, &m, 61); r.mod[0] = OD_MOD_DOUBLE_OR_NOTHING; seq = r.live.popSeq;
    for (i = 0; i < 60; i++) { od_event_kills(&r, 1); if (r.live.popKind == OD_POP_JACKPOT || r.live.popKind == OD_POP_NOPE) seen = 1; }
    CHECK(seen && r.live.popSeq != seq, "double or nothing popups");
    {
        int wins = 0, zeros = 0, kills0, pts0, combo0, bad = 0, zeroPts = 0;
        begin(&r, &m, 65); r.mod[0] = OD_MOD_DOUBLE_OR_NOTHING;
        for (i = 0; i < 400; i++) {
            kills0 = r.live.kills; pts0 = r.live.score; combo0 = r.live.combo;
            od_event_kills(&r, 1);
            if (r.live.kills == kills0 + 2) { wins++; if (r.live.combo != combo0 + 2 || r.live.score <= pts0) bad++; }
            else if (r.live.kills == kills0 + 1) { zeros++; if (r.live.combo != combo0 + 1) bad++; if (r.live.score == pts0) zeroPts++; }
            else bad++;
        }
        CHECK(bad == 0, "double or nothing only ever gives 1 or 2 kills");
        CHECK(wins > 140 && zeros > 140, "roughly 50/50 (%d/%d)", wins, zeros);
        CHECK(zeroPts == zeros, "tails score nothing");
    }
    begin(&r, &m, 62); r.active = OD_AB_HIGH_ROLLER; r.live.abCharges = 9; CHECK(od_activate_ability(&r), "activate");
    od_event_kills(&r, 1); CHECK((r.live.popKind == OD_POP_ROLL_X2 || r.live.popKind == OD_POP_ROLL_HALF) && r.live.popVal == 9, "high roller counts down");
    begin(&r, &m, 63); r.active = OD_AB_EMERGENCY_EXTRACTION; r.live.abCharges = 1; od_activate_ability(&r); CHECK(r.live.popKind == OD_POP_SHIELD && r.live.popVal == 100, "extraction popup");
    begin(&r, &m, 64); r.active = OD_AB_NOVA_BURST; r.live.abCharges = 1; od_activate_ability(&r);
    for (i = 0; i < 6 * OD_TICKS_PER_SEC; i++) od_event_tick(&r);
    CHECK(r.live.popKind == OD_POP_BURST && r.live.popVal > 0, "nova burst popup");
    for (i = 1; i < OD_AB_COUNT; i++) CHECK(od_ability_rgb(i) > 0 && od_ability_rgb(i) <= 0xFFFFFF, "colour %d", i);
}

int main(void) {
    unsigned s; int hist[40] = {0}, i;
    test_util(); test_targets(); test_shop_rules(); test_scoring(); test_cards(); test_mods(); test_abilities(); test_history(); test_no_unlocks(); test_scoring_consistency(); test_debug_mode(); test_shop_fuzz(); test_fit_font(); test_all_abilities(); test_new_content(); test_pops();
    test_idea_update();
    for (s = 1; s <= 400; s++) { int a = sim_run(s * 2654435761u, 2 + (int) (s % 6) * 2, 0); hist[a < 39 ? a : 39]++; }
    printf("ante reached histogram:"); for (i = 1; i < 40; i++) if (hist[i]) printf(" %d:%d", i, hist[i]); printf("\n");
    sim_run(1, 6, 1); sim_run(2, 10, 1);
    printf(fails ? "FAILED (%d)\n" : "ALL OK\n", fails);
    return fails != 0;
}
