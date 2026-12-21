/* Drives every Overdrive UI screen against stub recompui calls to catch crashes / overflow. */
#include <stdio.h>
#include <string.h>
#include "../src/overdrive/od_game.h"
int g_calls; unsigned long g_next = 100; int g_maxdepth;
static int notes, longest;
void stub_note(const char* fn, const char* s) { int n = (int) strlen(s); notes++; if (n > longest) longest = n; if (n > 100) printf("long text (%d): %.60s\n", n, s); }
OdRun gOdRun; OdMeta gOdMeta;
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
    printf("ui smoke ok: %d calls, %d text sets, longest %d\n", g_calls, notes, longest);
    return 0;
}
