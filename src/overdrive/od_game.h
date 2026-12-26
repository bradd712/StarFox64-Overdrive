#ifndef OD_GAME_H
#define OD_GAME_H

#include "od.h"

/* Shared between od_game.c (game hooks) and od_ui.c (RmlUi screens). */

typedef enum { OD_MODE_UNSET, OD_MODE_NORMAL, OD_MODE_OVERDRIVE } OdMode;

typedef enum {
    OD_SCREEN_NONE,
    OD_SCREEN_MODE,
    OD_SCREEN_BLIND,
    OD_SCREEN_CASHOUT,
    OD_SCREEN_SHOP,
    OD_SCREEN_OVER,
    OD_SCREEN_DEBUG
} OdScreen;

typedef enum {
    OD_ACT_NONE,
    OD_ACT_MODE_NORMAL,
    OD_ACT_MODE_OVERDRIVE,
    OD_ACT_SELECT,
    OD_ACT_SKIP,
    OD_ACT_CASH_CONTINUE,
    OD_ACT_BUY,
    OD_ACT_REROLL,
    OD_ACT_SELL,
    OD_ACT_SELL_MOD,
    OD_ACT_SELL_ACTIVE,
    OD_ACT_LEAVE,
    OD_ACT_NEW_RUN,
    OD_ACT_MODE_SELECT,
    OD_ACT_DEBUG_VIEW,   /* arg: -1 back to the shop, else tab * 100 + page */
    OD_ACT_DEBUG_GIVE,   /* arg: kind * 1000 + id */
    OD_ACT_DEBUG_REMOVE  /* arg: kind * 1000 + slot */
} OdAction;

extern int gOdDebugTab, gOdDebugPage; /* developer-mode catalog view, -1 tab = closed */
extern OdRun gOdRun;
extern OdMeta gOdMeta;

/* Called from UI click callbacks (possibly off the game thread). Applied on the game thread next frame. */
void od_post_action(int action, int arg);

/* od_ui.c */
void od_ui_init(void);
void od_ui_show_screen(int screen);  /* rebuilds the menu context for this screen (OD_SCREEN_NONE hides it) */
void od_ui_nav(int dir);     /* controller: -1 previous / +1 next button */
int od_ui_confirm(void);     /* controller: press the highlighted button, returns 1 if one was pressed */
void od_ui_poll_hover(void); /* mouse hover -> highlight, called once per frame */
void od_ui_hud_show(int show);
void od_ui_fx_flash(int rgb, int ticks);            /* full-screen colour pulse (0xRRGGBB) */
void od_ui_fx_ring(int rgb, int ticks, int inward); /* ring from the screen centre: outward burst or inward charge */
void od_ui_debug_refresh(void);                    /* debug catalog: restyle the loadout chips in place */
void od_ui_hud_update(void);         /* refreshes HUD text if the numbers changed */

#endif
