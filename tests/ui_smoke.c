/* Drives every Overdrive UI screen against stub recompui calls to catch crashes / overflow. */
#include <stdio.h>
#include <string.h>
#include "../src/overdrive/od_game.h"
int g_calls; unsigned long g_next = 100; int g_maxdepth;
static int notes, longest;
void stub_note(const char* fn, const char* s) { int n = (int) strlen(s); notes++; if (n > longest) longest = n; if (n > 100) printf("long text (%d): %.60s\n", n, s); }
OdRun gOdRun; OdMeta gOdMeta;
int gOdDebugTab = -1, gOdDebugPage;
static int posted;
void od_post_action(int a, int b) { posted++; }
int main(void) {
    int s, level, i;
    od_meta_init(&gOdMeta);
    od_run_start(&gOdRun, &gOdMeta, 42);
    od_ui_init();
    od_ui_show_screen(OD_SCREEN_MODE);
    od_ui_show_screen(OD_SCREEN_BLIND);
    od_select_blind(&gOdRun, &level);
    od_ui_hud_show(1);
    od_event_kills(&gOdRun, 12); od_ui_hud_update();
    gOdRun.live.score = gOdRun.target[0] + 500;
    od_stage_end(&gOdRun, &gOdMeta, 1);
    od_ui_show_screen(OD_SCREEN_CASHOUT);
    od_cashout_continue(&gOdRun);
    gOdRun.credits = 60;
    for (i = 0; i < 4; i++) od_shop_buy(&gOdRun, i);
    od_ui_show_screen(OD_SCREEN_SHOP);
    od_shop_leave(&gOdRun);
    od_ui_show_screen(OD_SCREEN_BLIND);
    od_select_blind(&gOdRun, &level); od_stage_end(&gOdRun, &gOdMeta, 0);
    od_ui_show_screen(OD_SCREEN_OVER);
    od_ui_nav(1); od_ui_nav(-1); od_ui_nav(1); od_ui_confirm();
    od_ui_show_screen(OD_SCREEN_NONE);
    od_ui_nav(1);
    for (s = 1; s <= 5; s++) od_ui_show_screen(s);
    /* HUD animation over many ticks, then the debug catalog on every tab and page */
    od_run_start(&gOdRun, &gOdMeta, 5);
    od_select_blind(&gOdRun, &level);
    od_ui_hud_show(1);
    for (i = 0; i < 600; i++) { if (i % 5 == 0) od_event_kills(&gOdRun, 1 + i % 3); od_event_tick(&gOdRun); if (i % 50 == 0) { od_ui_fx_flash(0xFF4FC3, 16); gOdRun.live.popKind = 1 + (i / 50) % 10; gOdRun.live.popVal = i; gOdRun.live.popSeq++; od_ui_fx_ring(0x38D6FF, 60, i % 100 == 0); } od_ui_hud_update(); }
    od_ui_hud_show(0);
    od_debug_set(&gOdRun, 1);
    gOdRun.phase = OD_PHASE_SHOP;
    for (s = 0; s < 4; s++) { int pg; for (pg = 0; pg < 4; pg++) { gOdDebugTab = s; gOdDebugPage = pg; od_debug_give(&gOdRun, s, 1 + pg); od_ui_show_screen(OD_SCREEN_DEBUG); od_ui_nav(1); } }
    { /* rapid open/close stress with out-of-range tab/page values */
        int k;
        for (k = 0; k < 600; k++) {
            gOdDebugTab = (k * 7) % 9 - 2;
            gOdDebugPage = (k * 13) % 40 - 5;
            od_ui_show_screen((k & 1) ? OD_SCREEN_DEBUG : OD_SCREEN_SHOP);
            od_ui_nav((k % 2) ? 1 : -1);
            od_ui_poll_hover();
        }
    }
    od_ui_show_screen(OD_SCREEN_SHOP);
    { /* whole runs: build the screen of every phase as it is reached, through boss blinds and several antes */
        int run, step;
        for (run = 0; run < 40; run++) {
            OdMeta m; OdRun* r = &gOdRun; int lv;
            od_meta_init(&m);
            od_run_start(r, &m, 9000 + run);
            for (step = 0; step < 60 && r->phase != OD_PHASE_RUN_OVER; step++) {
                if (r->phase == OD_PHASE_BLIND_SELECT) {
                    od_ui_show_screen(OD_SCREEN_BLIND);
                    od_select_blind(r, &lv);
                } else if (r->phase == OD_PHASE_STAGE) {
                    r->credits += 300 * run;
                    r->live.score = r->target[r->current] + (run % 3 ? 100 : -50);
                    od_stage_end(r, &m, 1);
                } else if (r->phase == OD_PHASE_CASHOUT) {
                    od_ui_show_screen(OD_SCREEN_CASHOUT);
                    od_cashout_continue(r);
                } else if (r->phase == OD_PHASE_SHOP) {
                    int b;
                    od_ui_show_screen(OD_SCREEN_SHOP);
                    for (b = 0; b < OD_SHOP_SIZE; b++) od_shop_buy(r, b);
                    od_ui_show_screen(OD_SCREEN_SHOP);
                    od_shop_reroll(r);
                    od_ui_show_screen(OD_SCREEN_SHOP);
                    od_shop_leave(r);
                } else break;
            }
            od_ui_show_screen(OD_SCREEN_OVER);
        }
    }
    { /* long debug-shop session: thousands of gives, removes, page flips and rebuilds with random navigation */
        unsigned int rng = 777u; int k;
        gOdRun.debug = 1;
        for (k = 0; k < 20000; k++) {
            rng = rng * 1664525u + 1013904223u;
            gOdDebugTab = (int) ((rng >> 8) & 3);
            gOdDebugPage = (int) ((rng >> 12) % 4);
            od_debug_give(&gOdRun, 1 + (int) ((rng >> 16) % 4), 1 + (int) ((rng >> 20) % 8));
            od_ui_show_screen(OD_SCREEN_DEBUG);
            od_debug_give(&gOdRun, 1 + (int) ((rng >> 4) % 4), 1 + (int) ((rng >> 9) % 6));
            od_ui_debug_refresh();
            od_debug_remove(&gOdRun, (int) ((rng >> 6) % 4), (int) ((rng >> 10) % 4));
            od_ui_debug_refresh();
            od_ui_nav((rng & 1) ? 1 : -1);
            od_ui_poll_hover();
            od_ui_confirm();
            if ((k % 7) == 0) od_ui_show_screen(OD_SCREEN_SHOP);
        }
    }
    { /* the reported case: a full loadout with no Active Ability, then open the ACTIVES tab and browse it */
        int k, pg;
        gOdRun.debug = 1; gOdRun.active = 0;
        for (k = 1; k < OD_EQ_COUNT; k++) od_debug_give(&gOdRun, 0, k);
        for (k = 0; k < 6; k++) od_debug_give(&gOdRun, 1, 1 + k);
        for (k = 0; k < 5; k++) od_debug_give(&gOdRun, 2, 1 + k);
        od_ui_show_screen(OD_SCREEN_DEBUG);
        od_ui_debug_refresh();
        for (pg = 0; pg < 3; pg++) {
            gOdDebugTab = 3; gOdDebugPage = pg;
            od_ui_show_screen(OD_SCREEN_SHOP);
            od_ui_show_screen(OD_SCREEN_DEBUG);
            for (k = 0; k < 60; k++) { od_ui_nav(1); od_ui_poll_hover(); od_ui_confirm(); }
            od_debug_give(&gOdRun, 3, 1 + pg * 10);
            od_ui_debug_refresh();
            for (k = 0; k < 60; k++) { od_ui_nav(-1); od_ui_confirm(); }
        }
    }
    { /* every ability running, every popup kind: the status line, segment meter and popups must always build */
        int ab, t, k;
        for (ab = 1; ab < OD_AB_COUNT; ab++) {
            gOdRun.active = ab; gOdRun.phase = OD_PHASE_STAGE;
            for (t = 0; t < 200; t++) {
                gOdRun.live.abLeft = od_ability_def(ab)->duration * OD_TICKS_PER_SEC - t * 2; if (gOdRun.live.abLeft < 1) gOdRun.live.abLeft = 1;
                gOdRun.live.abCharge = t % 6; gOdRun.live.abAbsorb = t % 4; gOdRun.live.abMarks = t % 5; gOdRun.live.abMark = t & 1;
                gOdRun.live.popKind = t % 17; gOdRun.live.popVal = t % 30; gOdRun.live.popSeq++;
                for (k = 0; k < 2; k++) od_ui_hud_update();
            }
        }
        gOdRun.active = 0;
    }
    printf("ui smoke ok: %d calls, %d text sets, longest %d\n", g_calls, notes, longest);
    return 0;
}
