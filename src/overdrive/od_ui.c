#include "modding.h"
#include "recompui.h"

#include "od_game.h"

/*
 * Overdrive UI. Layout is ported from the 1280x720 design mockups; recompui works in dp on a 1080-high canvas, so
 * every design pixel is scaled by 1.5 (PX). Screens are rebuilt from scratch whenever they change: menu contexts are
 * only touched from the game thread (inside Game_Update hooks), click callbacks just post an action.
 */

#define PX(v) ((float) (v) * 1.5f)

static const RecompuiColor COL_BG = { 6, 10, 21, 255 };
static const RecompuiColor COL_PANEL = { 14, 22, 44, 255 };
static const RecompuiColor COL_PANEL2 = { 20, 32, 62, 255 };
static const RecompuiColor COL_LINE = { 44, 62, 104, 255 };
static const RecompuiColor COL_TEXT = { 232, 238, 250, 255 };
static const RecompuiColor COL_DIM = { 140, 156, 190, 255 };
static const RecompuiColor COL_CYAN = { 56, 214, 255, 255 };
static const RecompuiColor COL_RED = { 255, 107, 94, 255 };
static const RecompuiColor COL_GOLD = { 255, 200, 61, 255 };
static const RecompuiColor COL_GREEN = { 61, 220, 151, 255 };
static const RecompuiColor COL_CRIMSON = { 255, 107, 126, 255 };
static const RecompuiColor COL_CLEAR = { 0, 0, 0, 0 };
static const RecompuiColor COL_HUD = { 6, 10, 21, 200 };

static RecompuiContext sMenuCtx = RECOMPUI_NULL_CONTEXT;
static RecompuiContext sHudCtx = RECOMPUI_NULL_CONTEXT;
static RecompuiResource sMenuBody = RECOMPUI_NULL_RESOURCE;
static int sMenuVisible = 0;
static int sHudVisible = 0;

/* HUD labels */
static RecompuiResource sHudBlind, sHudScore, sHudMath, sHudCombo, sHudCredits;
#define HUD_SIG 22
static int sHudSig[HUD_SIG];
static RecompuiResource sHudAbility;
static RecompuiResource sHudTrack, sHudFill, sHudHist[OD_HIST], sHudToast, sHudToastTxt, sHudFrame;
#define HIST_ROWS 3
static RecompuiResource sHudSmash, sHudRemain, sHudBrk[1];
static int sLastKind, sLastN, sLastValid;
static int sHudFrameCtr;

/* 2D screen effects: a full-screen colour pulse and two rings (outward burst / inward charge). All elements are
 * created once at init and only restyled afterwards, never created or destroyed while playing. */
static RecompuiResource sFxFlash, sFxRing[2];
static int sFxFlashLeft, sFxFlashMax, sFxRingLeft[2], sFxRingMax[2], sFxRingIn[2];
static RecompuiColor sFxFlashCol, sFxRingCol[2];
static int sFxRingNext;

/* popup (JACK POT!, x2, N KILLS BONUS ...) and the ability duration bar */
static RecompuiResource sHudPop, sHudPopTxt, sHudBarTrack, sHudBarFill, sHudTag, sHudSeg[5];
static int sSegSeen = -1;     /* last lit-segment count (to announce MAXIMUM CHARGE / NOVA READY once) */
static int sTagSig = -1;
static int sPopLeft, sPopSeen;
static char sPopText[128]; /* BUF */
static RecompuiColor sPopCol;
#define POP_TICKS 36
#define BAR_W 300.0f
static int sPrevCombo, sPulse, sShake, sSmashLeft, sSmashChips, sSmashMult, sSmashPts, sPrevEvSig;
static int sToastLeft; /* ticks the toast stays up */
static int sPrevAbLeft, sPrevAbCd, sPrevActive;
static char sToastText[128];

/* ---- button callbacks ---- */

typedef struct {
    int act;
    int arg;
    int late; /* navigation order: late buttons come after all others (e.g. sell buttons) */
    int infoKind; /* what the info box shows while this button is highlighted: 0 none, 1 equipment, 2 Flight Card, 3 Upgrade */
    int infoId;
    int index; /* position in sBtns */
    RecompuiResource id;
} BtnData;

#define MAX_BTNS 48
static BtnData sBtns[MAX_BTNS];
static int sBtnCount;
static int sNav[MAX_BTNS]; /* indices into sBtns in controller navigation order */
static int sNavCount;
static int sSel;
static int sLastScreen = -1; /* rebuilding the same screen (after a buy) keeps your highlight */
static int sBuildLate; /* set while building the loadout so its buttons are navigated last */
static int sNextInfoKind, sNextInfoId; /* info for the next button() call */
static volatile int sHoverReq = -1;     /* button index the mouse is over (written by the UI thread, read by the game) */
static RecompuiResource sInfoName = RECOMPUI_NULL_RESOURCE;
static RecompuiResource sInfoDesc = RECOMPUI_NULL_RESOURCE;
static RecompuiResource sInfoKind = RECOMPUI_NULL_RESOURCE;

static void on_click(RecompuiResource resource, const RecompuiEventData* event, void* userdata) {
    BtnData* b = (BtnData*) userdata;
    if (b == 0) {
        return;
    }
    if (event->type == UI_EVENT_CLICK) {
        od_post_action(b->act, b->arg);
    } else if (event->type == UI_EVENT_HOVER && event->data.hover.active) {
        sHoverReq = b->index; /* handled on the game thread */
    }
}

/* ---- element helpers (all must run between open_context / close_context) ---- */

static const RecompuiColor* rarity_color(int rarity) {
    static const RecompuiColor c[4] = { { 185, 198, 219, 255 }, { 61, 220, 151, 255 }, { 124, 156, 255, 255 },
                                        { 255, 122, 224, 255 } };
    return &c[rarity < 0 ? 0 : (rarity > 3 ? 3 : rarity)];
}

static RecompuiResource box(RecompuiContext c, RecompuiResource parent, int row, const RecompuiColor* bg, float radius,
                            float pad, float gap) {
    RecompuiResource e = recompui_create_element(c, parent);
    recompui_set_display(e, DISPLAY_FLEX);
    recompui_set_flex_direction(e, row ? FLEX_DIRECTION_ROW : FLEX_DIRECTION_COLUMN);
    if (bg != 0) {
        recompui_set_background_color(e, bg);
    }
    if (radius > 0) {
        recompui_set_border_radius(e, PX(radius), UNIT_DP);
    }
    if (pad > 0) {
        recompui_set_padding(e, PX(pad), UNIT_DP);
    }
    if (gap > 0) {
        recompui_set_gap(e, PX(gap), UNIT_DP);
    }
    return e;
}

static void size(RecompuiResource e, float w, float h) {
    if (w >= 0) {
        recompui_set_width(e, PX(w), UNIT_DP);
    }
    if (h >= 0) {
        recompui_set_height(e, PX(h), UNIT_DP);
    }
}

static void outline(RecompuiResource e, const RecompuiColor* col, float w) {
    recompui_set_border_width(e, PX(w), UNIT_DP);
    recompui_set_border_color(e, col);
}

static RecompuiResource text(RecompuiContext c, RecompuiResource parent, const char* s, float px,
                             const RecompuiColor* col) {
    RecompuiResource e = recompui_create_label(c, parent, s, LABELSTYLE_NORMAL);
    recompui_set_font_size(e, PX(px), UNIT_DP);
    recompui_set_color(e, col);
    recompui_set_font_weight(e, 700);
    recompui_set_margin(e, 0.0f, UNIT_DP);
    return e;
}

static RecompuiResource button(RecompuiContext c, RecompuiResource parent, const char* s, int primary, int act, int arg,
                               float w, float h) {
    RecompuiResource e = recompui_create_button(c, parent, s, primary ? BUTTONSTYLE_PRIMARY : BUTTONSTYLE_SECONDARY);
    size(e, w, h);
    if (sBtnCount < MAX_BTNS) {
        sBtns[sBtnCount].act = act;
        sBtns[sBtnCount].arg = arg;
        sBtns[sBtnCount].late = sBuildLate;
        sBtns[sBtnCount].infoKind = sNextInfoKind;
        sBtns[sBtnCount].infoId = sNextInfoId;
        sBtns[sBtnCount].index = sBtnCount;
        sBtns[sBtnCount].id = e;
        recompui_register_callback(e, on_click, &sBtns[sBtnCount]);
        sBtnCount++;
    }
    sNextInfoKind = 0;
    sNextInfoId = 0;
    return e;
}

static void spacer(RecompuiContext c, RecompuiResource parent) {
    RecompuiResource e = recompui_create_element(c, parent);
    recompui_set_flex_grow(e, 1.0f);
}

/* ---- string helpers ---- */

#define BUF 128

static void num(char* b, int v) {
    b[0] = 0;
    od_cat_int(b, BUF, v);
}

/* label "TITLE" over a big value */
static void stat(RecompuiContext c, RecompuiResource parent, const char* label, const char* value,
                 const RecompuiColor* col, float vpx) {
    RecompuiResource b = box(c, parent, 0, 0, 0, 0, 2);
    text(c, b, label, 11, &COL_DIM);
    text(c, b, value, vpx, col);
}

static void header_row(RecompuiContext c, RecompuiResource parent, const char* title, const RecompuiColor* tcol) {
    char b[BUF];
    RecompuiResource row = box(c, parent, 1, 0, 0, 0, 0);
    recompui_set_align_items(row, ALIGN_ITEMS_CENTER);
    text(c, row, title, 36, tcol);
    if (gOdRun.debug) {
        RecompuiResource tag = text(c, row, "   DEBUG MODE ENABLED", 20, &COL_RED);
        recompui_set_margin_left(tag, PX(12), UNIT_DP);
    }
    spacer(c, row);
    num(b, gOdRun.credits);
    stat(c, row, "CREDITS", b, &COL_GOLD, 30);
}

static void make_info_box(RecompuiContext c, RecompuiResource parent, float w, float h) {
    RecompuiResource info = box(c, parent, 0, &COL_PANEL, 10, 12, 4);
    size(info, w, h);
    recompui_set_overflow(info, OVERFLOW_HIDDEN);
    outline(info, &COL_LINE, 1);
    sInfoKind = text(c, info, "", 11, &COL_DIM);
    sInfoName = text(c, info, "Highlight an item to read it.", 16, &COL_TEXT);
    sInfoDesc = text(c, info, "", 12, &COL_DIM);
}

/* Debug catalog loadout: every slot is a button holding a label, built once. Giving or removing an item only restyles
 * these 14 chips (text, colour, what pressing does) instead of rebuilding ~100 elements for every press. */
#define DBG_CHIPS 14
static struct {
    int btn; /* index into sBtns, -1 if the button table was full */
    RecompuiResource label;
    RecompuiResource el;
} sChipSlot[DBG_CHIPS];
static int sChipSlots;

static void chip_desc(int k, char* b, const RecompuiColor** col, int* act, int* arg, int* kind, int* id) {
    b[0] = 0;
    *act = OD_ACT_NONE;
    *arg = 0;
    if (k < OD_EQUIP_SLOTS) {
        const OdEquipDef* d = od_equip_def(gOdRun.equip[k].id);
        od_cat(b, BUF, d->name);
        od_cat(b, BUF, "  L");
        od_cat_int(b, BUF, gOdRun.equip[k].level);
        *col = rarity_color(d->rarity);
        *kind = 1;
        *id = gOdRun.equip[k].id;
    } else if (k == OD_EQUIP_SLOTS) {
        const OdAbilityDef* ad = od_ability_def(gOdRun.active);
        od_cat(b, BUF, gOdRun.active ? ad->name : "No Active Ability");
        *col = gOdRun.active ? rarity_color(ad->rarity) : &COL_LINE;
        *kind = 4;
        *id = gOdRun.active;
        if (*id) {
            *act = OD_ACT_DEBUG_REMOVE;
            *arg = 3000;
        }
    } else if (k < OD_EQUIP_SLOTS + 1 + OD_PASSIVE_SLOTS) {
        int i = k - OD_EQUIP_SLOTS - 1;
        const OdPassiveDef* d = od_passive_def(gOdRun.passive[i]);
        od_cat(b, BUF, gOdRun.passive[i] ? d->name : "Empty Flight Card slot");
        *col = gOdRun.passive[i] ? rarity_color(d->rarity) : &COL_LINE;
        *kind = 2;
        *id = gOdRun.passive[i];
        if (*id) {
            *act = OD_ACT_DEBUG_REMOVE;
            *arg = 1000 + i;
        }
    } else {
        int i = k - OD_EQUIP_SLOTS - 1 - OD_PASSIVE_SLOTS;
        const OdModDef* d = od_mod_def(gOdRun.mod[i]);
        od_cat(b, BUF, gOdRun.mod[i] ? d->name : "Empty Upgrade slot");
        *col = gOdRun.mod[i] ? rarity_color(d->rarity) : &COL_LINE;
        *kind = 3;
        *id = gOdRun.mod[i];
        if (*id) {
            *act = OD_ACT_DEBUG_REMOVE;
            *arg = 2000 + i;
        }
    }
}

static void debug_chip(RecompuiContext c, RecompuiResource row, int k, float w) {
    char b[BUF];
    const RecompuiColor* col;
    int act, arg, kind, id;
    RecompuiResource e;
    chip_desc(k, b, &col, &act, &arg, &kind, &id);
    sBuildLate = 1;
    sNextInfoKind = kind;
    sNextInfoId = id;
    e = button(c, row, "", 0, act, arg, w, 30);
    sBuildLate = 0;
    outline(e, col, 1);
    sChipSlot[k].btn = sBtnCount > 0 && sBtnCount <= MAX_BTNS && sBtns[sBtnCount - 1].id == e ? sBtnCount - 1 : -1;
    sChipSlot[k].el = e;
    sChipSlot[k].label = text(c, e, b, 13, id ? &COL_TEXT : &COL_DIM);
    sChipSlots = k + 1;
}

static void build_debug_loadout(RecompuiContext c, RecompuiResource parent) {
    int k = 0;
    int i;
    RecompuiResource panel = box(c, parent, 0, &COL_PANEL, 10, 10, 6);
    RecompuiResource row;
    size(panel, 1192, -1);
    sChipSlots = 0;
    row = box(c, panel, 1, 0, 0, 0, 6);
    for (i = 0; i < OD_EQUIP_SLOTS; i++) {
        debug_chip(c, row, k++, 226);
    }
    debug_chip(c, row, k++, 262);
    row = box(c, panel, 1, 0, 0, 0, 6);
    for (i = 0; i < OD_PASSIVE_SLOTS; i++) {
        debug_chip(c, row, k++, 226);
    }
    row = box(c, panel, 1, 0, 0, 0, 6);
    for (i = 0; i < OD_MOD_SLOTS; i++) {
        debug_chip(c, row, k++, 288);
    }
}

static int sInfoShownKind = -1, sInfoShownId = -1;
static void update_info(int navIndex);

/* restyle the loadout chips from gOdRun without touching the element tree */
void od_ui_debug_refresh(void) {
    int k;
    if (!sMenuVisible || sLastScreen != OD_SCREEN_DEBUG || sChipSlots != DBG_CHIPS) {
        return;
    }
    recompui_open_context(sMenuCtx);
    for (k = 0; k < DBG_CHIPS; k++) {
        char b[BUF];
        const RecompuiColor* col;
        int act, arg, kind, id;
        chip_desc(k, b, &col, &act, &arg, &kind, &id);
        recompui_set_text(sChipSlot[k].label, b);
        recompui_set_color(sChipSlot[k].label, id ? &COL_TEXT : &COL_DIM);
        recompui_set_border_color(sChipSlot[k].el, col);
        if (sChipSlot[k].btn >= 0) {
            sBtns[sChipSlot[k].btn].act = act;
            sBtns[sChipSlot[k].btn].arg = arg;
            sBtns[sChipSlot[k].btn].infoKind = kind;
            sBtns[sChipSlot[k].btn].infoId = id;
        }
    }
    sInfoShownKind = -1;
    sInfoShownId = -1;
    update_info(sSel);
    recompui_close_context(sMenuCtx);
}

/* ---- screens ---- */

static void build_mode(RecompuiContext c, RecompuiResource body) {
    char b[BUF];
    RecompuiResource row;
    recompui_set_align_items(body, ALIGN_ITEMS_CENTER);
    recompui_set_justify_content(body, JUSTIFY_CONTENT_CENTER);
    recompui_set_gap(body, PX(14), UNIT_DP);

    text(c, body, "SCORE-ATTACK ARCADE ROGUELIKE", 14, &COL_CYAN);
    text(c, body, "STAR FOX 64", 34, &COL_TEXT);
    text(c, body, "OVERDRIVE", 84, &COL_GOLD);
    text(c, body, "Hit the target. Build the machine. Don't die.", 16, &COL_DIM);
    row = box(c, body, 1, 0, 0, 0, 20);
    recompui_set_margin_top(row, PX(24), UNIT_DP);
    button(c, row, "NORMAL", 0, OD_ACT_MODE_NORMAL, 0, 260, 56);
    button(c, row, "OVERDRIVE", 1, OD_ACT_MODE_OVERDRIVE, 0, 260, 56);
    b[0] = 0;
    od_cat(b, BUF, "BEST ANTE ");
    od_cat_int(b, BUF, gOdMeta.bestAnte);
    od_cat(b, BUF, "   BEST SCORE ");
    od_cat_int(b, BUF, gOdMeta.bestScore);
    od_cat(b, BUF, "   RUNS ");
    od_cat_int(b, BUF, gOdMeta.runsPlayed);
    text(c, body, b, 14, &COL_DIM);
}

static void blind_card(RecompuiContext c, RecompuiResource parent, int i) {
    static const char* const names[3] = { "SMALL BLIND", "BIG BLIND", "BOSS BLIND" };
    char b[BUF];
    int state = gOdRun.blindState[i];
    int isCurrent = (i == gOdRun.current) && state == OD_BLIND_UPCOMING;
    int boss = i == OD_BLIND_BOSS;
    const RecompuiColor* accent = boss ? &COL_CRIMSON : (i == 1 ? &COL_GOLD : &COL_CYAN);
    RecompuiResource card = box(c, parent, 0, isCurrent ? &COL_PANEL2 : &COL_PANEL, 12, 14, 4);

    size(card, 384, 332);
    recompui_set_overflow(card, OVERFLOW_HIDDEN);
    outline(card, isCurrent ? accent : &COL_LINE, isCurrent ? 3 : 1);
    if (!isCurrent) {
        recompui_set_opacity(card, 0.7f);
    }
    text(c, card, names[i], 20, accent);
    text(c, card, od_stage_name(gOdRun.stage[i]), 26, &COL_TEXT);
    num(b, gOdRun.target[i]);
    stat(c, card, "SCORE TARGET", b, &COL_CYAN, 30);
    b[0] = 0;
    od_cat(b, BUF, "REWARD  +");
    od_cat_int(b, BUF, od_blind_reward(i));
    od_cat(b, BUF, " credits");
    text(c, card, b, 15, &COL_GOLD);
    if (boss) {
        text(c, card, od_boss_cond_name(gOdRun.bossCond), 18, &COL_CRIMSON);
        text(c, card, od_boss_cond_desc(gOdRun.bossCond), 14, &COL_DIM);
    }
    spacer(c, card);
    if (isCurrent) {
        button(c, card, "SELECT", 1, OD_ACT_SELECT, 0, -1, 44);
        if (od_can_skip(&gOdRun)) {
            b[0] = 0;
            od_cat(b, BUF, "SKIP   ");
            od_cat(b, BUF, gOdRun.tag[i] == OD_TAG_CREDITS ? "+6 CREDITS" : "+2 FREE REROLLS");
            button(c, card, b, 0, OD_ACT_SKIP, 0, -1, 34);
        } else if (boss) {
            text(c, card, "Boss blinds cannot be skipped.", 13, &COL_DIM);
        }
    } else if (state == OD_BLIND_CLEARED) {
        text(c, card, "CLEARED", 20, &COL_GREEN);
    } else if (state == OD_BLIND_SKIPPED) {
        text(c, card, "SKIPPED", 20, &COL_DIM);
    } else {
        text(c, card, "UPCOMING", 20, &COL_DIM);
    }
}

static void build_blind(RecompuiContext c, RecompuiResource body) {
    char b[BUF];
    RecompuiResource row;
    int i;

    b[0] = 0;
    if (gOdRun.endless) {
        od_cat(b, BUF, "ENDLESS ANTE ");
    } else {
        od_cat(b, BUF, "ANTE ");
    }
    od_cat_int(b, BUF, gOdRun.ante);
    if (!gOdRun.endless) {
        od_cat(b, BUF, " / ");
        od_cat_int(b, BUF, OD_ANTES_BEFORE_ENDLESS);
    }
    od_cat(b, BUF, "     RUN SCORE ");
    od_cat_int(b, BUF, gOdRun.runScore);
    header_row(c, body, b, &COL_GOLD);
    recompui_set_gap(body, PX(10), UNIT_DP);

    row = box(c, body, 1, 0, 0, 0, 20);
    recompui_set_justify_content(row, JUSTIFY_CONTENT_CENTER);
    for (i = 0; i < OD_BLINDS_PER_ANTE; i++) {
        blind_card(c, row, i);
    }
    text(c, body, "Equipment, Flight Cards, Upgrades and your Active Ability are managed in the shop.", 14, &COL_DIM);
}

static void build_cashout(RecompuiContext c, RecompuiResource body) {
    char b[BUF];
    char t[BUF];
    RecompuiResource panel;
    const OdCashout* cash = &gOdRun.cash;
    const OdLive* L = &gOdRun.live;

    recompui_set_align_items(body, ALIGN_ITEMS_CENTER);
    recompui_set_justify_content(body, JUSTIFY_CONTENT_CENTER);
    recompui_set_gap(body, PX(16), UNIT_DP);

    text(c, body, "BLIND CLEARED", 56, &COL_GREEN);
    t[0] = 0;
    num(b, L->score);
    od_cat(t, BUF, "SCORE ");
    od_cat(t, BUF, b);
    od_cat(t, BUF, "   /   TARGET ");
    od_cat_int(t, BUF, gOdRun.target[gOdRun.current]);
    text(c, body, t, 24, &COL_CYAN);
    t[0] = 0;
    od_cat(t, BUF, "Combat ");
    od_cat_int(t, BUF, L->scoreCombat);
    od_cat(t, BUF, "    Skill ");
    od_cat_int(t, BUF, L->scoreSkill);
    od_cat(t, BUF, "    Objective ");
    od_cat_int(t, BUF, L->scoreObjective);
    od_cat(t, BUF, "    Best combo ");
    od_cat_int(t, BUF, L->bestCombo);
    text(c, body, t, 14, &COL_DIM);

    panel = box(c, body, 0, &COL_PANEL, 12, 20, 8);
    size(panel, 460, -1);
    outline(panel, &COL_LINE, 1);
    {
        const char* labels[6] = { "Blind reward", "Interest", "Overflow bonus", "Salvage Contract", "Cornerian Contract", "Upgrade bonuses" };
        int vals[6];
        int i;
        vals[0] = cash->reward;
        vals[1] = cash->interest;
        vals[2] = cash->overflow;
        vals[3] = cash->salvage;
        vals[4] = cash->contract;
        vals[5] = cash->mods;
        for (i = 0; i < 6; i++) {
            RecompuiResource r;
            if (i >= 3 && vals[i] == 0) {
                continue;
            }
            r = box(c, panel, 1, 0, 0, 0, 0);
            text(c, r, labels[i], 18, &COL_TEXT);
            spacer(c, r);
            b[0] = 0;
            od_cat(b, BUF, "+");
            od_cat_int(b, BUF, vals[i]);
            text(c, r, b, 18, &COL_GOLD);
        }
        {
            RecompuiResource r = box(c, panel, 1, 0, 0, 0, 0);
            recompui_set_margin_top(r, PX(8), UNIT_DP);
            text(c, r, "TOTAL", 22, &COL_TEXT);
            spacer(c, r);
            b[0] = 0;
            od_cat(b, BUF, "+");
            od_cat_int(b, BUF, cash->total);
            text(c, r, b, 26, &COL_GOLD);
        }
        if (cash->supportEquip > 0) {
            b[0] = 0;
            od_cat(b, BUF, "Great Fox Support: free level for ");
            od_cat(b, BUF, od_equip_def(cash->supportEquip)->name);
            text(c, panel, b, 14, &COL_GREEN);
        }
        if (cash->bargainEquip > 0) {
            b[0] = 0;
            od_cat(b, BUF, "Andross's Bargain: free level for ");
            od_cat(b, BUF, od_equip_def(cash->bargainEquip)->name);
            text(c, panel, b, 14, &COL_GREEN);
        }
    }
    button(c, body, "TO THE SHOP", 1, OD_ACT_CASH_CONTINUE, 0, 300, 52);
}

/* ---- shop ---- */

#define SHOP_CARD_W 244
#define SHOP_CARD_H 226
#define SHOP_SIDE_W 424

static void shop_card(RecompuiContext c, RecompuiResource parent, int i) {
    char b[BUF];
    const OdShopItem* it = &gOdRun.shop[i];
    RecompuiResource card = box(c, parent, 0, &COL_PANEL, 10, 12, 4);
    const char* name;
    const char* desc;
    const char* kind;
    int rarity;
    int price;
    int canBuy;
    int noSlot;

    size(card, SHOP_CARD_W, SHOP_CARD_H);
    recompui_set_overflow(card, OVERFLOW_HIDDEN);
    if (it->id == 0) {
        outline(card, &COL_LINE, 1);
        text(c, card, "SOLD OUT", 18, &COL_DIM);
        return;
    }
    if (it->isActive) {
        const OdAbilityDef* d = od_ability_def(it->id);
        name = d->name; desc = d->desc; rarity = d->rarity; kind = "ACTIVE ABILITY";
    } else if (it->isMod) {
        const OdModDef* d = od_mod_def(it->id);
        name = d->name; desc = d->desc; rarity = d->rarity; kind = "UPGRADE";
    } else if (it->isPassive) {
        const OdPassiveDef* d = od_passive_def(it->id);
        name = d->name; desc = d->desc; rarity = d->rarity; kind = "FLIGHT CARD";
    } else {
        const OdEquipDef* d = od_equip_def(it->id);
        name = d->name; desc = d->desc; rarity = d->rarity; kind = "EQUIPMENT";
    }
    price = od_shop_item_price(&gOdRun, it);
    outline(card, rarity_color(rarity), it->sold ? 1 : 2);
    if (it->sold) {
        recompui_set_opacity(card, 0.45f);
    }
    b[0] = 0;
    od_cat(b, BUF, od_rarity_name(rarity));
    od_cat(b, BUF, "  -  ");
    od_cat(b, BUF, kind);
    text(c, card, b, 11, rarity_color(rarity));
    text(c, card, name, (float) od_fit_font(name, SHOP_CARD_W - 24, 2, 17, 12), &COL_TEXT);
    text(c, card, desc, (float) od_fit_font(desc, SHOP_CARD_W - 24, 6, 12, 9), &COL_DIM);
    if (it->isActive) {
        if (it->replaces) {
            b[0] = 0;
            od_cat(b, BUF, "REPLACES ");
            od_cat(b, BUF, od_ability_def(gOdRun.active)->name);
            text(c, card, b, 12, &COL_RED);
        }
    } else if (!it->isPassive && !it->isMod) {
        b[0] = 0;
        if (it->isUpgrade) {
            od_cat(b, BUF, "UPGRADE TO LEVEL ");
            od_cat_int(b, BUF, od_equip_level(&gOdRun, it->id) + 1);
            text(c, card, b, 12, &COL_GREEN);
        } else if (it->replaces) {
            od_cat(b, BUF, "REPLACES ");
            od_cat(b, BUF, od_equip_def(gOdRun.equip[od_equip_def(it->id)->slot].id)->name);
            text(c, card, b, 12, &COL_RED);
        }
    }
    spacer(c, card);
    if (it->sold) {
        text(c, card, "SOLD", 18, &COL_DIM);
        return;
    }
    noSlot = (it->isPassive && od_free_passive_slot(&gOdRun) < 0) || (it->isMod && od_free_mod_slot(&gOdRun) < 0);
    canBuy = gOdRun.credits >= price && !noSlot;
    b[0] = 0;
    if (noSlot) {
        od_cat(b, BUF, "SLOTS FULL");
    } else if (gOdRun.credits < price) {
        od_cat(b, BUF, "NEED ");
        od_cat_int(b, BUF, price);
    } else {
        od_cat(b, BUF, "BUY  ");
        od_cat_int(b, BUF, price);
    }
    if (canBuy) {
        sNextInfoKind = it->isActive ? 4 : (it->isMod ? 3 : (it->isPassive ? 2 : 1));
        sNextInfoId = it->id;
        button(c, card, b, 1, OD_ACT_BUY, i, -1, 34);
    } else {
        text(c, card, b, 14, &COL_DIM);
    }
}

/* One loadout row on the right of the shop: name left, SELL (or ACTIVATE) right. */
#define SIDE_TEXT_W 250 /* room left of the SELL button in a loadout row */

static void side_row(RecompuiContext c, RecompuiResource parent, const char* label, const char* sub,
                     const RecompuiColor* col, int infoKind, int infoId, int act, int arg, const char* btn) {
    char b[BUF];
    RecompuiResource row = box(c, parent, 1, &COL_PANEL2, 5, 4, 6);
    size(row, -1, 25);
    recompui_set_align_items(row, ALIGN_ITEMS_CENTER);
    recompui_set_overflow(row, OVERFLOW_HIDDEN);
    outline(row, col, 1);
    b[0] = 0;
    od_cat(b, BUF, label);
    if (sub != 0) {
        od_cat(b, BUF, "  ");
        od_cat(b, BUF, sub);
    }
    text(c, row, b, (float) od_fit_font(b, SIDE_TEXT_W, 1, 13, 9), infoId ? &COL_TEXT : &COL_DIM);
    spacer(c, row);
    if (btn != 0 && infoId) {
        sBuildLate = 1;
        sNextInfoKind = infoKind;
        sNextInfoId = infoId;
        button(c, row, btn, 0, act, arg, 112, 20);
        sBuildLate = 0;
    }
}

static void side_label(RecompuiContext c, RecompuiResource parent, const char* s) {
    text(c, parent, s, 11, &COL_DIM);
}

static void build_shop_side(RecompuiContext c, RecompuiResource side) {
    char b[BUF];
    char sub[BUF];
    int i;
    RecompuiResource panel = box(c, side, 0, &COL_PANEL, 10, 10, 3);

    size(panel, SHOP_SIDE_W, -1);
    side_label(c, panel, "EQUIPMENT");
    for (i = 0; i < OD_EQUIP_SLOTS; i++) {
        const OdEquipDef* d = od_equip_def(gOdRun.equip[i].id);
        sub[0] = 0;
        od_cat(sub, BUF, "LV ");
        od_cat_int(sub, BUF, gOdRun.equip[i].level);
        od_cat(sub, BUF, "/");
        od_cat_int(sub, BUF, d->maxLevel);
        side_row(c, panel, d->name, sub, rarity_color(d->rarity), 1, gOdRun.equip[i].id, 0, 0, 0);
    }
    side_label(c, panel, "FLIGHT CARDS");
    for (i = 0; i < OD_PASSIVE_SLOTS; i++) {
        int id = gOdRun.passive[i];
        const OdPassiveDef* d = od_passive_def(id);
        b[0] = 0;
        if (od_phantom_ready(&gOdRun, i)) {
            od_cat(b, BUF, "ACTIVATE");
        } else {
            od_cat(b, BUF, "SELL +");
            od_cat_int(b, BUF, od_rarity_base_price(d->rarity) / 2);
        }
        side_row(c, panel, id ? d->name : "Empty slot", 0, id ? rarity_color(d->rarity) : &COL_LINE, 2, id, OD_ACT_SELL, i, b);
    }
    side_label(c, panel, "ACTIVE ABILITY  (D-PAD UP IN STAGE)");
    {
        const OdAbilityDef* d = od_ability_def(gOdRun.active);
        b[0] = 0;
        od_cat(b, BUF, "SELL +");
        od_cat_int(b, BUF, od_rarity_base_price(d->rarity) / 2);
        side_row(c, panel, gOdRun.active ? d->name : "Empty slot", 0,
                 gOdRun.active ? rarity_color(d->rarity) : &COL_LINE, 4, gOdRun.active, OD_ACT_SELL_ACTIVE, 0, b);
    }
    side_label(c, panel, "UPGRADES");
    for (i = 0; i < OD_MOD_SLOTS; i++) {
        int id = gOdRun.mod[i];
        const OdModDef* d = od_mod_def(id);
        b[0] = 0;
        od_cat(b, BUF, "SELL +");
        od_cat_int(b, BUF, od_rarity_base_price(d->rarity) / 2);
        side_row(c, panel, id ? d->name : "Empty slot", 0, id ? rarity_color(d->rarity) : &COL_LINE, 3, id, OD_ACT_SELL_MOD, i, b);
    }

    /* description box: follows the highlighted button (controller) or the hovered one (mouse) */
    make_info_box(c, side, SHOP_SIDE_W, 84);
}

static void build_shop(RecompuiContext c, RecompuiResource body) {
    char b[BUF];
    RecompuiResource main;
    RecompuiResource left;
    RecompuiResource side;
    RecompuiResource row;
    int r;
    int col;

    header_row(c, body, "SHOP", &COL_GOLD);
    recompui_set_gap(body, PX(12), UNIT_DP);

    main = box(c, body, 1, 0, 0, 0, 16);
    left = box(c, main, 0, 0, 0, 0, 12);
    side = box(c, main, 0, 0, 0, 0, 10);

    /* columns = equipment / Flight Cards / Upgrades, rows = the two offers of each */
    for (r = 0; r < 2; r++) {
        row = box(c, left, 1, 0, 0, 0, 12);
        for (col = 0; col < 3; col++) {
            shop_card(c, row, r * 3 + col);
        }
    }
    row = box(c, left, 1, 0, 0, 0, 12);
    b[0] = 0;
    if (gOdRun.freeRerolls + gOdRun.chaosFree > 0) {
        od_cat(b, BUF, "REROLL  (FREE x");
        od_cat_int(b, BUF, gOdRun.freeRerolls + gOdRun.chaosFree);
        od_cat(b, BUF, ")");
    } else {
        od_cat(b, BUF, "REROLL  ");
        od_cat_int(b, BUF, gOdRun.rerollCost);
    }
    if (gOdRun.debug) {
        button(c, row, "REROLL  (FREE)", 0, OD_ACT_REROLL, 0, 240, 44);
        button(c, row, "DEBUG CATALOG", 0, OD_ACT_DEBUG_VIEW, 0, 240, 44);
        button(c, row, "NEXT BLIND", 1, OD_ACT_LEAVE, 0, 240, 44);
    } else {
        button(c, row, b, 0, OD_ACT_REROLL, 0, 366, 44);
        button(c, row, "NEXT BLIND", 1, OD_ACT_LEAVE, 0, 366, 44);
    }

    build_shop_side(c, side);
}

static void build_over(RecompuiContext c, RecompuiResource body) {
    char b[BUF];
    int i;
    RecompuiResource panel;
    RecompuiResource row;

    recompui_set_align_items(body, ALIGN_ITEMS_CENTER);
    recompui_set_justify_content(body, JUSTIFY_CONTENT_CENTER);
    recompui_set_gap(body, PX(14), UNIT_DP);

    text(c, body, "RUN OVER", 64, &COL_CRIMSON);
    text(c, body, gOdRun.overReason == OD_OVER_DIED ? "Your Arwing was destroyed." : "You missed the score target.", 20,
         &COL_DIM);

    panel = box(c, body, 0, &COL_PANEL, 12, 20, 8);
    size(panel, 520, -1);
    outline(panel, &COL_LINE, 1);
    {
        const char* labels[5] = { "Ante reached", "Blinds cleared", "Run score", "Best combo", "Credits earned" };
        int vals[5];
        vals[0] = gOdRun.ante;
        vals[1] = gOdRun.blindsCleared;
        vals[2] = gOdRun.runScore;
        vals[3] = gOdRun.bestCombo;
        vals[4] = gOdRun.creditsEarned;
        for (i = 0; i < 5; i++) {
            row = box(c, panel, 1, 0, 0, 0, 0);
            text(c, row, labels[i], 18, &COL_TEXT);
            spacer(c, row);
            num(b, vals[i]);
            text(c, row, b, 20, i == 2 ? &COL_CYAN : &COL_GOLD);
        }
    }
    row = box(c, body, 1, 0, 0, 0, 20);
    recompui_set_margin_top(row, PX(12), UNIT_DP);
    button(c, row, "NEW RUN", 1, OD_ACT_NEW_RUN, 0, 240, 52);
    button(c, row, "MODE SELECT", 0, OD_ACT_MODE_SELECT, 0, 240, 52);
}

/* ---- controller navigation ----
 * Click events only reach the mod if the host dispatches UI callbacks, so every screen is also fully usable with the
 * pad: od_game.c feeds D-pad / A presses to od_ui_nav / od_ui_confirm. */


/* Developer-mode catalog: every item, free. Pressing a loadout chip removes it. */
static void build_debug(RecompuiContext c, RecompuiResource body) {
    static const char* const tabs[4] = { "EQUIPMENT", "FLIGHT CARDS", "UPGRADES", "ACTIVES" };
    int counts[4];
    int tab = gOdDebugTab & 3;
    int per = 15;
    int pages;
    int page;
    int i;
    RecompuiResource row;

    counts[0] = OD_EQ_COUNT - 1;
    counts[1] = OD_PS_COUNT - 1;
    counts[2] = OD_MOD_COUNT - 1;
    counts[3] = OD_AB_COUNT - 1;
    pages = (counts[tab] + per - 1) / per;
    page = gOdDebugPage;
    if (page < 0) {
        page = 0;
    }
    if (page >= pages) {
        page = pages - 1;
    }

    header_row(c, body, "DEBUG CATALOG", &COL_RED);
    recompui_set_gap(body, PX(8), UNIT_DP);

    row = box(c, body, 1, 0, 0, 0, 10);
    for (i = 0; i < 4; i++) {
        RecompuiResource e = button(c, row, tabs[i], i == tab, OD_ACT_DEBUG_VIEW, i * 100, 232, 40);
        (void) e;
    }
    {
        int n = 0;
        int id;
        RecompuiResource gridRow = 0;
        for (id = page * per + 1; id <= counts[tab] && n < per; id++, n++) {
            const char* nm;
            int rar;
            char b[BUF];
            if ((n % 5) == 0) {
                gridRow = box(c, body, 1, 0, 0, 0, 10);
            }
            if (tab == 0) {
                nm = od_equip_def(id)->name; rar = od_equip_def(id)->rarity;
            } else if (tab == 1) {
                nm = od_passive_def(id)->name; rar = od_passive_def(id)->rarity;
            } else if (tab == 2) {
                nm = od_mod_def(id)->name; rar = od_mod_def(id)->rarity;
            } else {
                nm = od_ability_def(id)->name; rar = od_ability_def(id)->rarity;
            }
            b[0] = 0;
            od_cat(b, BUF, nm);
            sNextInfoKind = tab + 1;
            sNextInfoId = id;
            {
                RecompuiResource e = button(c, gridRow, b, 0, OD_ACT_DEBUG_GIVE, tab * 1000 + id, 228, 44);
                outline(e, rarity_color(rar), 1);
            }
        }
    }
    row = box(c, body, 1, 0, 0, 0, 10);
    button(c, row, "PREV PAGE", 0, OD_ACT_DEBUG_VIEW, tab * 100 + (page > 0 ? page - 1 : pages - 1), 232, 40);
    button(c, row, "NEXT PAGE", 0, OD_ACT_DEBUG_VIEW, tab * 100 + (page + 1 < pages ? page + 1 : 0), 232, 40);
    button(c, row, "BACK TO SHOP", 1, OD_ACT_DEBUG_VIEW, -1, 232, 40);
    {
        char b[BUF];
        b[0] = 0;
        od_cat(b, BUF, "Page ");
        od_cat_int(b, BUF, page + 1);
        od_cat(b, BUF, " / ");
        od_cat_int(b, BUF, pages);
        od_cat(b, BUF, "   Press an item to equip it (equipment: again to cycle levels). Press an equipped chip to remove it.");
        text(c, body, b, 12, &COL_DIM);
    }
    build_debug_loadout(c, body);
    make_info_box(c, body, 1192, 64);
}

static void style_selected(int navIndex, int selected) {
    RecompuiResource id;
    if (navIndex < 0 || navIndex >= sNavCount) {
        return;
    }
    id = sBtns[sNav[navIndex]].id;
    if (selected) {
        recompui_set_border_width(id, PX(3), UNIT_DP);
        recompui_set_border_color(id, &COL_GOLD);
    } else {
        recompui_set_border_width(id, 0.0f, UNIT_DP);
    }
}

/* Fill the description box for the highlighted button (shop only). */

static void update_info(int navIndex) {
    const char* name = 0;
    const char* desc = 0;
    const char* kind = "";
    int rarity = 0;
    BtnData* bd;

    if (sInfoName == RECOMPUI_NULL_RESOURCE || navIndex < 0 || navIndex >= sNavCount) {
        return;
    }
    bd = &sBtns[sNav[navIndex]];
    if (bd->infoKind == sInfoShownKind && bd->infoId == sInfoShownId) {
        return; /* nothing new to show: leave the labels alone */
    }
    sInfoShownKind = bd->infoKind;
    sInfoShownId = bd->infoId;
    if (bd->infoKind == 1) {
        const OdEquipDef* d = od_equip_def(bd->infoId);
        name = d->name; desc = d->desc; rarity = d->rarity; kind = "EQUIPMENT";
    } else if (bd->infoKind == 2) {
        const OdPassiveDef* d = od_passive_def(bd->infoId);
        name = d->name; desc = d->desc; rarity = d->rarity; kind = "FLIGHT CARD";
    } else if (bd->infoKind == 3) {
        const OdModDef* d = od_mod_def(bd->infoId);
        name = d->name; desc = d->desc; rarity = d->rarity; kind = "UPGRADE";
    } else if (bd->infoKind == 4) {
        const OdAbilityDef* d = od_ability_def(bd->infoId);
        name = d->name; desc = d->desc; rarity = d->rarity; kind = "ACTIVE ABILITY";
    }
    if (name == 0) {
        recompui_set_text(sInfoKind, "");
        recompui_set_text(sInfoName, "Highlight an item to read it.");
        recompui_set_text(sInfoDesc, "");
        recompui_set_color(sInfoName, &COL_DIM);
        return;
    }
    {
        char b[BUF];
        b[0] = 0;
        od_cat(b, BUF, od_rarity_name(rarity));
        od_cat(b, BUF, "  -  ");
        od_cat(b, BUF, kind);
        recompui_set_text(sInfoKind, b);
        recompui_set_color(sInfoKind, rarity_color(rarity));
    }
    recompui_set_text(sInfoName, name);
    recompui_set_color(sInfoName, &COL_TEXT);
    recompui_set_font_size(sInfoName, PX((float) od_fit_font(name, 1100, 1, 16, 11)), UNIT_DP);
    recompui_set_text(sInfoDesc, desc);
    recompui_set_font_size(sInfoDesc, PX((float) od_fit_font(desc, 1100, 3, 12, 9)), UNIT_DP);
}

static void build_nav(int keepSel) {
    int i;
    sNavCount = 0;
    for (i = 0; i < sBtnCount; i++) {
        if (!sBtns[i].late) {
            sNav[sNavCount++] = i;
        }
    }
    for (i = 0; i < sBtnCount; i++) {
        if (sBtns[i].late) {
            sNav[sNavCount++] = i;
        }
    }
    sSel = (keepSel >= 0 && keepSel < sNavCount) ? keepSel : 0;
    style_selected(sSel, 1);
    update_info(sSel);
}

void od_ui_nav(int dir) {
    int next;
    if (!sMenuVisible || sNavCount <= 1 || dir == 0) {
        return;
    }
    next = (sSel + (dir > 0 ? 1 : sNavCount - 1)) % sNavCount;
    recompui_open_context(sMenuCtx);
    style_selected(sSel, 0);
    style_selected(next, 1);
    update_info(next);
    recompui_close_context(sMenuCtx);
    sSel = next;
}

/* Mouse hover: move the highlight (and the description box) to the hovered button. Game thread only. */
void od_ui_poll_hover(void) {
    int idx = sHoverReq;
    int i;
    if (idx < 0) {
        return;
    }
    sHoverReq = -1;
    if (!sMenuVisible || sNavCount == 0) {
        return;
    }
    for (i = 0; i < sNavCount; i++) {
        if (sNav[i] == idx && i != sSel) {
            recompui_open_context(sMenuCtx);
            style_selected(sSel, 0);
            style_selected(i, 1);
            update_info(i);
            recompui_close_context(sMenuCtx);
            sSel = i;
            return;
        }
    }
}

int od_ui_confirm(void) {
    if (!sMenuVisible || sNavCount == 0) {
        return 0;
    }
    od_post_action(sBtns[sNav[sSel]].act, sBtns[sNav[sSel]].arg);
    return 1;
}

/* ---- public ---- */

void od_ui_show_screen(int screen) {
    RecompuiResource root;
    if (sMenuCtx == RECOMPUI_NULL_CONTEXT) {
        return;
    }
    if (screen == OD_SCREEN_NONE) {
        if (sMenuVisible) {
            recompui_hide_context(sMenuCtx);
            sMenuVisible = 0;
            sLastScreen = -1;
        }
        return;
    }
    root = recompui_context_root(sMenuCtx);
    recompui_open_context(sMenuCtx);
    if (sMenuBody != RECOMPUI_NULL_RESOURCE) {
        recompui_destroy_element(root, sMenuBody);
    }
    sBtnCount = 0;
    sInfoName = RECOMPUI_NULL_RESOURCE;
    sInfoDesc = RECOMPUI_NULL_RESOURCE;
    sInfoKind = RECOMPUI_NULL_RESOURCE;
    sHoverReq = -1;
    sInfoShownKind = -1;
    sInfoShownId = -1;
    sMenuBody = box(sMenuCtx, root, 0, 0, 0, 0, 0);
    recompui_set_width(sMenuBody, 100.0f, UNIT_PERCENT);
    recompui_set_height(sMenuBody, 100.0f, UNIT_PERCENT);
    recompui_set_padding(sMenuBody, PX(36), UNIT_DP);
    switch (screen) {
        case OD_SCREEN_MODE:
            build_mode(sMenuCtx, sMenuBody);
            break;
        case OD_SCREEN_BLIND:
            build_blind(sMenuCtx, sMenuBody);
            break;
        case OD_SCREEN_CASHOUT:
            build_cashout(sMenuCtx, sMenuBody);
            break;
        case OD_SCREEN_SHOP:
            build_shop(sMenuCtx, sMenuBody);
            break;
        case OD_SCREEN_OVER:
            build_over(sMenuCtx, sMenuBody);
            break;
        case OD_SCREEN_DEBUG:
            build_debug(sMenuCtx, sMenuBody);
            break;
    }
    spacer(sMenuCtx, sMenuBody);
    {
        RecompuiResource hint = text(sMenuCtx, sMenuBody, "D-PAD  SELECT        A  CONFIRM", 13, &COL_DIM);
        recompui_set_text_align(hint, TEXT_ALIGN_CENTER);
    }
    build_nav(screen == sLastScreen ? sSel : -1);
    sLastScreen = screen;
    recompui_close_context(sMenuCtx);
    if (!sMenuVisible) {
        recompui_show_context(sMenuCtx);
        sMenuVisible = 1;
    }
}

void od_ui_hud_show(int show) {
    if (sHudCtx == RECOMPUI_NULL_CONTEXT || show == sHudVisible) {
        return;
    }
    if (show) {
        int i;
        for (i = 0; i < HUD_SIG; i++) {
            sHudSig[i] = -1;
        }
        sToastLeft = 0;
        sPrevAbLeft = 0;
        sPrevAbCd = 0;
        sPrevActive = 0;
        sHudFrameCtr = 0;
        sPrevCombo = 0;
        sPulse = 0;
        sShake = 0;
        sSmashLeft = 0;
        sPrevEvSig = 0;
        sLastValid = 0;
        recompui_show_context(sHudCtx);
    } else {
        recompui_hide_context(sHudCtx);
    }
    sHudVisible = show;
}

static const char* hist_label(int kind) {
    switch (kind) {
        case OD_H_KILL: return "KILL";
        case OD_H_FORMATION: return "FORMATION";
        case OD_H_TRIPLE: return "TRIPLE KILL";
        case OD_H_BOMB: return "BOMB";
        case OD_H_SKILL: return "NO-HIT BONUS";
        case OD_H_ABILITY: return "ABILITY";
        default: return "";
    }
}

/* one colour per scoring source */
static const RecompuiColor* hist_color(int kind) {
    static const RecompuiColor ability = { 255, 122, 224, 255 };
    static const RecompuiColor bomb = { 255, 150, 60, 255 };
    switch (kind) {
        case OD_H_FORMATION: return &COL_GREEN;
        case OD_H_TRIPLE: return &COL_GOLD;
        case OD_H_BOMB: return &bomb;
        case OD_H_SKILL: return &COL_GREEN;
        case OD_H_ABILITY: return &ability;
        default: return &COL_CYAN;
    }
}

/* The HUD runs at most every other game tick, only rewrites labels whose inputs changed, and only opens the UI
 * context when something did. Everything it shows is read from the run state, nothing accumulates. */
static RecompuiColor fx_col(int rgb) {
    RecompuiColor c;
    c.r = (unsigned char) ((rgb >> 16) & 255);
    c.g = (unsigned char) ((rgb >> 8) & 255);
    c.b = (unsigned char) (rgb & 255);
    c.a = 255;
    return c;
}

/* ticks are HUD updates (about 30 per second) */
void od_ui_fx_flash(int rgb, int ticks) {
    if (ticks < 1 || ticks > 60) {
        return;
    }
    sFxFlashCol = fx_col(rgb);
    sFxFlashLeft = sFxFlashMax = ticks;
}

void od_ui_fx_ring(int rgb, int ticks, int inward) {
    int k;
    if (ticks < 1 || ticks > 90) {
        return;
    }
    k = sFxRingNext & 1;
    sFxRingNext++;
    sFxRingCol[k] = fx_col(rgb);
    sFxRingLeft[k] = sFxRingMax[k] = ticks;
    sFxRingIn[k] = inward != 0;
}

/* Segment meter for the abilities that have a natural count: charge stages, shield time, stored cells, hits left. */
static void seg_info(const OdRun* r, int* total, int* lit) {
    const OdAbilityDef* d = od_ability_def(r->active);
    int tot = d->duration * OD_TICKS_PER_SEC;
    int elapsed = tot - r->live.abLeft;
    *total = 0;
    *lit = 0;
    if (r->live.abLeft <= 0 || tot <= 0) {
        return;
    }
    switch (r->active) {
        case OD_AB_RAILGUN:
            *total = 3;
            *lit = 1 + elapsed * 3 / (tot + 1);
            break;
        case OD_AB_NOVA_BURST:
            *total = 4;
            *lit = 1 + elapsed * 4 / (tot + 1);
            break;
        case OD_AB_WINGMAN_BARRAGE:
            *total = 4;
            *lit = 1 + elapsed * 4 / (tot + 1);
            break;
        case OD_AB_OVERDRIVE_SHIELD:
            *total = 5;
            *lit = (r->live.abLeft * 5 + tot - 1) / tot;
            break;
        case OD_AB_ENERGY_ABSORPTION:
            *total = 5;
            *lit = r->live.abCharge;
            break;
        case OD_AB_PEPPY:
            *total = 3;
            *lit = r->live.abAbsorb;
            break;
        case OD_AB_DEAD_EYE:
            *total = 4;
            *lit = r->live.abMarks;
            break;
        case OD_AB_PHANTOM_SQUADRON:
            *total = 2;
            *lit = 2;
            break;
        case OD_AB_WING_FORMATION:
            *total = 3;
            *lit = 3;
            break;
        default:
            break;
    }
    if (*lit > *total) {
        *lit = *total;
    }
    if (*lit < 0) {
        *lit = 0;
    }
}

/* the status line shown under the duration bar: what the running ability is doing right now */
static void tag_text(const OdRun* r, char* b) {
    int secs = (r->live.abLeft + OD_TICKS_PER_SEC - 1) / OD_TICKS_PER_SEC;
    int total, lit;
    const char* t = "";
    b[0] = 0;
    seg_info(r, &total, &lit);
    switch (r->active) {
        case OD_AB_BOUNTY_HUNTER: t = r->live.abMark ? "BOUNTY TARGET" : "BOUNTY CLAIMED"; break;
        case OD_AB_COMBO_ACCELERATOR: t = "TIME EXTENDED"; break;
        case OD_AB_HIGH_ROLLER: t = "HIGH ROLLER"; break;
        case OD_AB_OVERKILL: t = "OVERKILL ACTIVE"; break;
        case OD_AB_PERFECT_RUN: t = "PERFECT RUN"; break;
        case OD_AB_OVERDRIVE_SHIELD: t = "OVERDRIVE SHIELD"; break;
        case OD_AB_HYPERDRIVE: t = "HYPERDRIVE  x1.5"; break;
        case OD_AB_TRUE_LASER: t = "TRUE LASER"; break;
        case OD_AB_TESLA_CANNON: t = "TESLA COIL LIVE"; break;
        case OD_AB_ORBITAL_STRIKE: t = "ORBITAL LOCK"; break;
        case OD_AB_RAILGUN: t = lit >= 3 ? "MAXIMUM CHARGE" : "RAILGUN CHARGING"; break;
        case OD_AB_SWARM_MISSILES: t = "MISSILES LOCKED"; break;
        case OD_AB_DEAD_EYE: t = "MARKED TARGETS"; break;
        case OD_AB_TIME_BREAK: t = "TIME FROZEN"; break;
        case OD_AB_GHOST_PROTOCOL: t = "CLOAKED"; break;
        case OD_AB_GRAVITY_WELL: t = "GRAVITY FIELD  +30 CHIP / +30%"; break;
        case OD_AB_ENERGY_ABSORPTION: t = "STORED ENERGY"; break;
        case OD_AB_WARP_STEP: t = "WARP STEP  INVULNERABLE"; break;
        case OD_AB_FALCO: t = "FALCO SUPPORT ACTIVE"; break;
        case OD_AB_SLIPPY: t = "SCANNING WEAK POINTS"; break;
        case OD_AB_PEPPY: t = "PEPPY SHIELD"; break;
        case OD_AB_LAST_CALL: t = "GREAT FOX FIRING"; break;
        case OD_AB_WING_FORMATION: t = "WING FORMATION"; break;
        case OD_AB_TARGET_DESIGNATION: t = r->live.abMark ? "TARGET DESIGNATED  x3" : "DESIGNATING"; break;
        case OD_AB_WINGMAN_BARRAGE: t = "SQUADRON BARRAGE"; break;
        case OD_AB_PHANTOM_SQUADRON: t = "PHANTOM SQUADRON  +100%"; break;
        case OD_AB_HIJACK_PROTOCOL: t = "HIJACK PROTOCOL"; break;
        case OD_AB_NOVA_BURST: t = lit >= 4 ? "NOVA READY" : "NOVA CHARGING"; break;
        default: break;
    }
    od_cat(b, BUF, t);
    if (total > 0 && (r->active == OD_AB_ENERGY_ABSORPTION || r->active == OD_AB_PEPPY || r->active == OD_AB_DEAD_EYE)) {
        od_cat(b, BUF, "  ");
        od_cat_int(b, BUF, lit);
        od_cat(b, BUF, "/");
        od_cat_int(b, BUF, total);
    }
    if (r->active == OD_AB_PERFECT_RUN) {
        int m = ((r->live.abPerfect / OD_TICKS_PER_SEC) * 50 > 600 ? 600 : (r->live.abPerfect / OD_TICKS_PER_SEC) * 50);
        od_cat(b, BUF, "  +");
        od_cat_int(b, BUF, m / 100);
        od_cat(b, BUF, ".");
        od_cat_int(b, BUF, (m % 100) / 10);
        od_cat(b, BUF, " MULT");
    }
    od_cat(b, BUF, "   ");
    od_cat_int(b, BUF, secs);
    od_cat(b, BUF, "s");
}

static void fx_step(void) {
    int k;
    if (sPopLeft > 0) {
        sPopLeft--;
    }
    if (sFxFlashLeft > 0) {
        sFxFlashLeft--;
    }
    for (k = 0; k < 2; k++) {
        if (sFxRingLeft[k] > 0) {
            sFxRingLeft[k]--;
        }
    }
}

static void fx_apply(void) {
    int k;
    if (sFxFlashLeft > 0) {
        float a = 0.45f * (float) sFxFlashLeft / (float) sFxFlashMax;
        recompui_set_background_color(sFxFlash, &sFxFlashCol);
        recompui_set_opacity(sFxFlash, a);
    } else {
        recompui_set_opacity(sFxFlash, 0.0f);
    }
    for (k = 0; k < 2; k++) {
        if (sFxRingLeft[k] > 0) {
            float u = 1.0f - (float) sFxRingLeft[k] / (float) sFxRingMax[k]; /* 0 -> 1 over the life */
            float grow = sFxRingIn[k] ? 1.0f - u : u;
            float d = 90.0f + grow * 900.0f;      /* diameter in design pixels */
            float a = sFxRingIn[k] ? 0.25f + 0.65f * u : 0.9f * (1.0f - u);
            recompui_set_border_color(sFxRing[k], &sFxRingCol[k]);
            recompui_set_width(sFxRing[k], PX(d), UNIT_DP);
            recompui_set_height(sFxRing[k], PX(d), UNIT_DP);
            recompui_set_left(sFxRing[k], PX(640.0f - d * 0.5f), UNIT_DP);
            recompui_set_top(sFxRing[k], PX(360.0f - d * 0.5f), UNIT_DP);
            recompui_set_border_radius(sFxRing[k], PX(d * 0.5f), UNIT_DP);
            recompui_set_opacity(sFxRing[k], a);
        } else {
            recompui_set_opacity(sFxRing[k], 0.0f);
        }
    }
}

void od_ui_hud_update(void) {
    const OdRun* r = &gOdRun;
    int sig[HUD_SIG];
    char b[BUF];
    char t[BUF];
    int i;
    int changed = 0;
    int pct;
    int abOn;
    static const char* const kinds[3] = { "SMALL BLIND", "BIG BLIND", "BOSS BLIND" };

    if (!sHudVisible || sHudCtx == RECOMPUI_NULL_CONTEXT) {
        return;
    }
    sHudFrameCtr++;
    if ((sHudFrameCtr & 1) != 0) {
        return;
    }
    fx_step();

    /* ability toast: edges of the ability state */
    abOn = r->active && r->live.abLeft > 0;
    if (r->active && r->active == sPrevActive) {
        const char* nm = od_ability_def(r->active)->name;
        if ((r->live.abLeft > 0 && sPrevAbLeft <= 0) || (r->live.abCooldown > 0 && sPrevAbCd <= 0 && r->live.abLeft <= 0)) {
            sToastText[0] = 0;
            od_cat(sToastText, BUF, nm);
            od_cat(sToastText, BUF, "  ACTIVATED");
            sToastLeft = 45;
            if (r->active != OD_AB_TRUE_LASER && r->active != OD_AB_RAILGUN && r->active != OD_AB_TESLA_CANNON &&
                r->active != OD_AB_ORBITAL_STRIKE && r->active != OD_AB_SWARM_MISSILES && r->active != OD_AB_DEAD_EYE &&
                r->active != OD_AB_BOUNTY_HUNTER) {
                od_ui_fx_flash(od_ability_rgb(r->active), 5);
                od_ui_fx_ring(od_ability_rgb(r->active), 12, 0);
            }
        } else if (r->live.abLeft <= 0 && sPrevAbLeft > 0) {
            sToastText[0] = 0;
            od_cat(sToastText, BUF, nm);
            od_cat(sToastText, BUF, "  ENDED");
            sToastLeft = 30;
            od_ui_fx_ring(od_ability_rgb(r->active), 10, 1); /* the frame collapses */
        }
    }
    sPrevActive = r->active;
    sPrevAbLeft = r->live.abLeft;
    sPrevAbCd = r->live.abCooldown;
    if (r->live.popSeq != sPopSeen) {
        char nb[BUF];
        sPopSeen = r->live.popSeq;
        sPopText[0] = 0;
        nb[0] = 0;
        od_cat_int(nb, BUF, r->live.popVal);
        switch (r->live.popKind) {
            case OD_POP_JACKPOT:
                od_cat(sPopText, BUF, "JACK POT!");
                sPopCol = fx_col(0x3DDC97);
                od_ui_fx_flash(0x3DDC97, 10);
                break;
            case OD_POP_NOPE:
                od_cat(sPopText, BUF, "NOPE!");
                sPopCol = fx_col(0xFF5A5A);
                od_ui_fx_flash(0xFF5A5A, 10);
                break;
            case OD_POP_ROLL_X2:
            case OD_POP_ROLL_HALF:
                od_cat(sPopText, BUF, r->live.popKind == OD_POP_ROLL_X2 ? "x2   " : "x0.5   ");
                od_cat(sPopText, BUF, nb);
                od_cat(sPopText, BUF, " LEFT");
                sPopCol = fx_col(r->live.popKind == OD_POP_ROLL_X2 ? 0xFFC83D : 0xFF5A5A);
                od_ui_fx_flash(r->live.popKind == OD_POP_ROLL_X2 ? 0xFFC83D : 0xFF5A5A, 6);
                break;
            case OD_POP_BURST:
                od_cat(sPopText, BUF, nb);
                od_cat(sPopText, BUF, " KILLS BONUS");
                sPopCol = fx_col(od_ability_rgb(r->active));
                od_ui_fx_flash(0xFFFFFF, 16);
                od_ui_fx_ring(od_ability_rgb(r->active), 26, 0);
                break;
            case OD_POP_CREDIT:
                od_cat(sPopText, BUF, "+1 CREDIT");
                sPopCol = fx_col(0xFFC83D);
                break;
            case OD_POP_RESTORED:
                od_cat(sPopText, BUF, "TIMELINE RESTORED  +");
                od_cat(sPopText, BUF, nb);
                od_cat(sPopText, BUF, "% SHIELD");
                sPopCol = fx_col(0xDCEBFF);
                od_ui_fx_flash(0xDCEBFF, 12);
                break;
            case OD_POP_SHIELD:
                od_cat(sPopText, BUF, "+");
                od_cat(sPopText, BUF, nb);
                od_cat(sPopText, BUF, " SHIELD");
                sPopCol = fx_col(0x3DDC97);
                break;
            case OD_POP_BOMBS:
                od_cat(sPopText, BUF, "+");
                od_cat(sPopText, BUF, nb);
                od_cat(sPopText, BUF, " BOMBS");
                sPopCol = fx_col(0xFFA030);
                break;
            case OD_POP_MARKS:
                od_cat(sPopText, BUF, "MARKED TARGETS  ");
                od_cat(sPopText, BUF, nb);
                sPopCol = fx_col(0xFF4040);
                break;
            case OD_POP_ABKILL:
                switch (r->live.popVal) {
                    case OD_AB_OVERKILL: od_cat(sPopText, BUF, "+20 CHIP"); break;
                    case OD_AB_FALCO: od_cat(sPopText, BUF, "FALCO ASSIST  +15 CHIPS"); break;
                    case OD_AB_PHANTOM_SQUADRON: od_cat(sPopText, BUF, "+100% POINTS"); break;
                    case OD_AB_WING_FORMATION: od_cat(sPopText, BUF, "TEAM ASSIST  +50%"); break;
                    case OD_AB_GRAVITY_WELL: od_cat(sPopText, BUF, "+30 CHIP  +30% POINTS"); break;
                    case OD_AB_HYPERDRIVE: od_cat(sPopText, BUF, "x1.5"); break;
                    case OD_AB_SLIPPY: od_cat(sPopText, BUF, "WEAK POINT DETECTED  +0.5 MULT"); break;
                    default: break;
                }
                sPopCol = fx_col(od_ability_rgb(r->active));
                break;
            case OD_POP_X3:
                od_cat(sPopText, BUF, "x3 SCORE");
                sPopCol = fx_col(0xFFE94D);
                od_ui_fx_flash(0xFFE94D, 8);
                break;
            case OD_POP_ENERGY:
                od_cat(sPopText, BUF, "ENERGY RELEASED  x");
                od_cat_int(sPopText, BUF, 1 + r->live.popVal);
                sPopCol = fx_col(0x3DDC97);
                od_ui_fx_flash(0x3DDC97, 8);
                break;
            case OD_POP_INTERCEPT:
                od_cat(sPopText, BUF, "PEPPY INTERCEPTED HIT");
                sPopCol = fx_col(0x9BF0A0);
                od_ui_fx_ring(0x9BF0A0, 10, 1);
                break;
            case OD_POP_CLAIMED:
                od_cat(sPopText, BUF, "BOUNTY CLAIMED");
                sPopCol = fx_col(0xFFC83D);
                break;
            case OD_POP_CHAIN:
                od_cat(sPopText, BUF, "CHAIN TARGET");
                sPopCol = fx_col(0x9B6BFF);
                od_ui_fx_flash(0x9B6BFF, 4);
                break;
            case OD_POP_PIERCE:
                od_cat(sPopText, BUF, "PIERCING HIT");
                sPopCol = fx_col(0x38D6FF);
                break;
            default:
                break;
        }
        if (sPopText[0] != 0) {
            sPopLeft = POP_TICKS; /* a new popup refreshes the old one instead of stacking */
        }
    }
    if (sToastLeft > 0) {
        sToastLeft--;
    }

    pct = od_combo_timer_pct(r);
    if (r->live.combo <= 0) {
        pct = 0;
    }

    /* combo counter animation: pulse on every step, shake on milestones, smash line on every scoring event */
    if (r->live.combo > sPrevCombo) {
        sPulse = 6;
        if (r->live.combo % 10 == 0) {
            sShake = r->live.combo >= 50 ? 10 : (r->live.combo >= 25 ? 7 : 4);
        }
    }
    sPrevCombo = r->live.combo;
    {
        int ev = r->live.histCount > 0 ? r->live.histPts[0] + r->live.histN[0] * 7 + r->live.histKind[0] : 0;
        if (ev != 0 && ev != sPrevEvSig) {
            sSmashLeft = 26;
            sSmashChips = r->live.histChips[0];
            sSmashMult = r->live.histMult[0];
            sSmashPts = r->live.histPts[0];
            sLastKind = r->live.histKind[0];
            sLastN = r->live.histN[0];
            sLastValid = 1;
            if (r->target[r->current] > 0 && sSmashPts * 25 >= r->target[r->current]) {
                sShake = sShake > 8 ? sShake : 8; /* a big hit */
            }
        }
        sPrevEvSig = ev;
    }
    if (sPulse > 0) {
        sPulse--;
    }
    if (sShake > 0) {
        sShake--;
    }
    if (sSmashLeft > 0) {
        sSmashLeft--;
    }
    sig[0] = r->live.score;
    sig[1] = od_hud_chips(r);
    sig[2] = od_hud_mult_x100(r);
    sig[3] = r->live.combo;
    sig[4] = r->credits;
    sig[5] = r->current;
    sig[6] = r->target[r->current];
    sig[7] = r->ante;
    sig[8] = r->active;
    sig[9] = r->active ? (od_ability_ready(r) ? 1000 : od_ability_seconds_left(r) + (r->live.abLeft > 0 ? 500 : 0)) : 0;
    sig[10] = pct / 4;
    sig[11] = r->live.histCount;
    sig[12] = r->live.histCount > 0 ? r->live.histPts[0] + r->live.histN[0] * 7 + r->live.histKind[0] : 0;
    sig[13] = r->live.histCount > 0 ? r->live.histAge[r->live.histCount - 1] / 20 + r->live.histAge[0] / 20 : 0;
    sig[14] = sToastLeft > 0 ? 1 : 0;
    sig[15] = abOn;
    sig[16] = sPulse;
    sig[17] = sShake;
    sig[18] = sSmashLeft;
    sig[19] = r->live.histCount > 0 ? r->live.histMult[0] : 0;
    sig[20] = sFxFlashLeft * 1000 + sFxRingLeft[0] * 37 + sFxRingLeft[1];
    sig[21] = sPopLeft * 7 + (abOn ? r->live.abLeft / 3 : 0);
    sig[1] += r->live.abCharge * 3 + r->live.abAbsorb * 5 + r->live.abMarks * 7 + r->live.abMark;
    for (i = 0; i < HUD_SIG; i++) {
        if (sig[i] != sHudSig[i]) {
            changed = 1;
        }
        sHudSig[i] = sig[i];
    }
    if (!changed) {
        return;
    }
    recompui_open_context(sHudCtx);

    t[0] = 0;
    od_cat(t, BUF, "ANTE ");
    od_cat_int(t, BUF, r->ante);
    od_cat(t, BUF, "  ");
    od_cat(t, BUF, kinds[od_current_blind_kind(r)]);
    recompui_set_text(sHudBlind, t);

    t[0] = 0;
    num(b, r->live.score);
    od_cat(t, BUF, b);
    od_cat(t, BUF, " / ");
    od_cat_int(t, BUF, r->target[r->current]);
    recompui_set_text(sHudScore, t);
    recompui_set_color(sHudScore, r->live.targetReached ? &COL_GREEN : &COL_CYAN);
    t[0] = 0;
    if (r->live.score >= r->target[r->current]) {
        od_cat(t, BUF, "TARGET REACHED");
    } else {
        od_cat(t, BUF, "REMAINING ");
        num(b, r->target[r->current] - r->live.score);
        od_cat(t, BUF, b);
    }
    recompui_set_text(sHudRemain, t);
    recompui_set_color(sHudRemain, r->live.score >= r->target[r->current] ? &COL_GREEN : &COL_DIM);

    t[0] = 0;
    od_cat_int(t, BUF, od_hud_chips(r));
    od_cat(t, BUF, "  x  ");
    od_cat_fixed2(t, BUF, od_hud_mult_x100(r));
    recompui_set_text(sHudMath, t);

    t[0] = 0;
    if (r->live.combo > 0) {
        int sz = 22 + (r->live.combo / 5 > 10 ? 10 : r->live.combo / 5) + sPulse * 2;
        od_cat(t, BUF, "COMBO ");
        od_cat_int(t, BUF, r->live.combo);
        recompui_set_font_size(sHudCombo, PX((float) sz), UNIT_DP);
        recompui_set_color(sHudCombo, r->live.combo >= 50 ? &COL_RED : (r->live.combo >= 25 ? &COL_GOLD : (r->live.combo >= 10 ? &COL_CYAN : &COL_TEXT)));
    } else {
        od_cat(t, BUF, "NO COMBO");
        recompui_set_font_size(sHudCombo, PX(16.0f), UNIT_DP);
        recompui_set_color(sHudCombo, &COL_DIM);
    }
    recompui_set_text(sHudCombo, t);
    recompui_set_margin_left(sHudCombo, PX((float) (sShake > 0 ? ((sShake & 1) ? sShake : -sShake) : 0)), UNIT_DP);

    /* last action: source, chips x mult, base and bonus on one line; the result lands below and stays until the next action */
    if (sLastValid) {
        int base = (sSmashChips < 20000 && sSmashMult < 100000) ? sSmashChips * sSmashMult / 100 : -1;
        int bonus = (base >= 0 && sLastN == 1) ? sSmashPts - base : 0;
        t[0] = 0;
        od_cat(t, BUF, hist_label(sLastKind));
        if (sLastN > 1) {
            od_cat(t, BUF, " x");
            od_cat_int(t, BUF, sLastN);
        }
        od_cat(t, BUF, "  ");
        od_cat_int(t, BUF, sSmashChips);
        od_cat(t, BUF, " x ");
        od_cat_fixed2(t, BUF, sSmashMult);
        if (bonus > 0) {
            od_cat(t, BUF, " +");
            num(b, bonus);
            od_cat(t, BUF, b);
        }
        recompui_set_text(sHudBrk[0], t);
        recompui_set_color(sHudBrk[0], hist_color(sLastKind));
        t[0] = 0;
        if (sSmashLeft > 14) {
            od_cat_int(t, BUF, sSmashChips);
            od_cat(t, BUF, "  x  ");
            od_cat_fixed2(t, BUF, sSmashMult);
            recompui_set_font_size(sHudSmash, PX(16.0f + (float) (sSmashLeft - 14) * 0.4f), UNIT_DP);
            recompui_set_color(sHudSmash, &COL_TEXT);
        } else {
            od_cat(t, BUF, "+");
            num(b, sSmashPts);
            od_cat(t, BUF, b);
            od_cat(t, BUF, " POINTS");
            recompui_set_font_size(sHudSmash, PX(18.0f), UNIT_DP);
            recompui_set_color(sHudSmash, &COL_GOLD);
        }
        recompui_set_text(sHudSmash, t);
    } else {
        recompui_set_text(sHudBrk[0], "no action yet");
        recompui_set_text(sHudSmash, "");
    }

    t[0] = 0;
    od_cat(t, BUF, "CREDITS ");
    od_cat_int(t, BUF, r->credits);
    recompui_set_text(sHudCredits, t);

    t[0] = 0;
    if (r->active) {
        od_cat(t, BUF, "D-PAD UP  ");
        od_cat(t, BUF, od_ability_def(r->active)->name);
        if (od_ability_ready(r)) {
            od_cat(t, BUF, "  READY");
        } else if (r->live.abLeft > 0) {
            od_cat(t, BUF, "  ACTIVE ");
            od_cat_int(t, BUF, od_ability_seconds_left(r));
            od_cat(t, BUF, "s");
        } else if (od_ability_def(r->active)->charges > 0 && r->live.abCharges <= 0) {
            od_cat(t, BUF, "  USED");
        } else {
            od_cat(t, BUF, "  ");
            od_cat_int(t, BUF, od_ability_seconds_left(r));
            od_cat(t, BUF, "s");
        }
    }
    recompui_set_text(sHudAbility, t);
    recompui_set_color(sHudAbility, r->active && od_ability_ready(r) ? &COL_GREEN : &COL_DIM);

    /* combo timer bar: drains with the real combo window, green -> gold -> red */
    recompui_set_width(sHudFill, (float)pct, UNIT_PERCENT);
    recompui_set_background_color(sHudFill, pct > 50 ? &COL_GREEN : (pct > 25 ? &COL_GOLD : &COL_RED));
    recompui_set_opacity(sHudTrack, r->live.combo > 0 ? 1.0f : 0.35f);

    /* combo action history: newest first, older entries fade, all cleared when the combo breaks */
    /* the newest entry is the last action shown above, so the rows list the ones before it */
    for (i = 0; i < HIST_ROWS; i++) {
        int hx = i + 1;
        if (hx < r->live.histCount) {
            float a = 1.0f - (float)r->live.histAge[hx] / (float)OD_HIST_FADE_TICKS;
            if (a < 0.25f) {
                a = 0.25f;
            }
            t[0] = 0;
            od_cat(t, BUF, hist_label(r->live.histKind[hx]));
            if (r->live.histN[hx] > 1) {
                od_cat(t, BUF, " x");
                od_cat_int(t, BUF, r->live.histN[hx]);
            }
            od_cat(t, BUF, "   +");
            num(b, r->live.histPts[hx]);
            od_cat(t, BUF, b);
            recompui_set_color(sHudHist[i], hist_color(r->live.histKind[hx]));
            recompui_set_text(sHudHist[i], t);
            recompui_set_opacity(sHudHist[i], a);
        } else {
            recompui_set_text(sHudHist[i], "");
            recompui_set_opacity(sHudHist[i], 0.0f);
        }
    }

    /* ability toast and active-state frame */
    if (sToastLeft > 0) {
        recompui_set_text(sHudToastTxt, sToastText);
        recompui_set_opacity(sHudToast, sToastLeft > 12 ? 1.0f : (float)sToastLeft / 12.0f);
    } else {
        recompui_set_opacity(sHudToast, 0.0f);
    }
    recompui_set_opacity(sHudFrame, abOn ? 0.55f : 0.0f);
    if (r->active != 0) {
        RecompuiColor ac = fx_col(od_ability_rgb(r->active));
        const OdAbilityDef* ad = od_ability_def(r->active);
        recompui_set_color(sHudToastTxt, &ac);
        recompui_set_border_color(sHudToast, &ac);
        recompui_set_border_color(sHudFrame, &ac);
        recompui_set_background_color(sHudBarFill, &ac);
        if (abOn && ad->duration > 0) {
            int total = ad->duration * OD_TICKS_PER_SEC;
            int pct = r->live.abLeft * 100 / (total > 0 ? total : 1);
            recompui_set_width(sHudBarFill, PX(BAR_W * (float) (pct > 100 ? 100 : pct) / 100.0f), UNIT_DP);
            recompui_set_opacity(sHudBarTrack, 1.0f);
        } else {
            recompui_set_opacity(sHudBarTrack, 0.0f);
        }
    } else {
        recompui_set_opacity(sHudBarTrack, 0.0f);
    }
    if (abOn) {
        char tg[BUF];
        int total, lit, k;
        RecompuiColor ac = fx_col(od_ability_rgb(r->active));
        seg_info(r, &total, &lit);
        tag_text(r, tg);
        recompui_set_text(sHudTag, tg);
        recompui_set_color(sHudTag, &ac);
        /* Time Break pulses its TIME FROZEN label */
        recompui_set_opacity(sHudTag, (r->active == OD_AB_TIME_BREAK && ((r->live.abLeft / 15) & 1)) ? 0.45f : 1.0f);
        for (k = 0; k < 5; k++) {
            recompui_set_opacity(sHudSeg[k], k < total ? 1.0f : 0.0f);
            recompui_set_background_color(sHudSeg[k], k < lit ? &ac : &COL_LINE);
        }
        if (lit != sSegSeen) {
            if (lit == total && total > 0 && (r->active == OD_AB_RAILGUN || r->active == OD_AB_NOVA_BURST)) {
                od_cat(sPopText, BUF, "");
                sPopText[0] = 0;
                od_cat(sPopText, BUF, r->active == OD_AB_RAILGUN ? "MAXIMUM CHARGE" : "NOVA READY");
                sPopCol = ac;
                sPopLeft = POP_TICKS;
            }
            sSegSeen = lit;
        }
    } else {
        int k;
        recompui_set_opacity(sHudTag, 0.0f);
        for (k = 0; k < 5; k++) {
            recompui_set_opacity(sHudSeg[k], 0.0f);
        }
        sSegSeen = -1;
    }
    if (sPopLeft > 0) {
        float u = (float) sPopLeft / (float) POP_TICKS;
        recompui_set_text(sHudPopTxt, sPopText);
        recompui_set_color(sHudPopTxt, &sPopCol);
        recompui_set_top(sHudPop, PX(230.0f - (1.0f - u) * 36.0f), UNIT_DP); /* rises while it fades */
        recompui_set_opacity(sHudPop, u > 0.3f ? 1.0f : u / 0.3f);
    } else {
        recompui_set_opacity(sHudPop, 0.0f);
    }
    fx_apply();

    recompui_close_context(sHudCtx);
}

void od_ui_init(void) {
    RecompuiResource root;
    RecompuiResource panel, panelA, col;
    int i;

    /* Menu context: opaque, full screen. */
    sMenuCtx = recompui_create_context();
    recompui_open_context(sMenuCtx);
    root = recompui_context_root(sMenuCtx);
    recompui_set_display(root, DISPLAY_FLEX);
    recompui_set_flex_direction(root, FLEX_DIRECTION_COLUMN);
    recompui_set_width(root, 100.0f, UNIT_PERCENT);
    recompui_set_height(root, 100.0f, UNIT_PERCENT);
    recompui_set_background_color(root, &COL_BG);
    recompui_close_context(sMenuCtx);
    /* Contexts start hidden; hiding one that is not shown is a fatal error in the host. Clicks are captured so the
     * game does not see the mouse; pad input is NOT captured, od_game.c reads the pad itself and masks it. */
    recompui_set_context_captures_input(sMenuCtx, 0);
    recompui_set_context_captures_mouse(sMenuCtx, 1);

    /* HUD context: transparent, never captures input. */
    sHudCtx = recompui_create_context();
    recompui_open_context(sHudCtx);
    root = recompui_context_root(sHudCtx);
    recompui_set_display(root, DISPLAY_FLEX);
    recompui_set_width(root, 100.0f, UNIT_PERCENT);
    recompui_set_height(root, 100.0f, UNIT_PERCENT);
    recompui_set_background_color(root, &COL_CLEAR);
    /* three independent sections stacked in one column, bottom-left, so nothing can overlap:
     * A live combo list, B last action breakdown, C run status and the main score */
    col = box(sHudCtx, root, 0, &COL_CLEAR, 0, 0, 8);
    recompui_set_position(col, POSITION_ABSOLUTE);
    recompui_set_left(col, PX(24), UNIT_DP);
    recompui_set_bottom(col, PX(24), UNIT_DP);

    /* one combined box: current combo + timer, the last action with its math, and the recent actions */
    panelA = box(sHudCtx, col, 0, &COL_HUD, 8, 6, 1);
    size(panelA, 280, -1);
    outline(panelA, &COL_LINE, 1);
    sHudCombo = text(sHudCtx, panelA, "", 22, &COL_TEXT);
    sHudTrack = box(sHudCtx, panelA, 0, &COL_LINE, 3, 0, 0);
    size(sHudTrack, 200, 6);
    sHudFill = box(sHudCtx, sHudTrack, 0, &COL_GREEN, 3, 0, 0);
    recompui_set_width(sHudFill, 0.0f, UNIT_PERCENT);
    recompui_set_height(sHudFill, 100.0f, UNIT_PERCENT);
    sHudBrk[0] = text(sHudCtx, panelA, "", 13, &COL_TEXT);
    recompui_set_height(sHudBrk[0], PX(17), UNIT_DP);
    sHudSmash = text(sHudCtx, panelA, "", 18, &COL_GOLD);
    for (i = 0; i < HIST_ROWS; i++) {
        sHudHist[i] = text(sHudCtx, panelA, "", 12, &COL_CYAN);
        recompui_set_height(sHudHist[i], PX(15), UNIT_DP);
        recompui_set_opacity(sHudHist[i], 0.0f);
    }

    panel = box(sHudCtx, col, 0, &COL_HUD, 8, 8, 2);
    size(panel, 280, -1);
    outline(panel, &COL_LINE, 1);
    sHudBlind = text(sHudCtx, panel, "", 12, &COL_DIM);
    sHudScore = text(sHudCtx, panel, "", 20, &COL_CYAN);
    sHudRemain = text(sHudCtx, panel, "", 13, &COL_DIM);
    sHudMath = text(sHudCtx, panel, "", 24, &COL_RED);
    sHudCredits = text(sHudCtx, panel, "", 14, &COL_GOLD);
    sHudAbility = text(sHudCtx, panel, "", 13, &COL_DIM);

    sHudToast = box(sHudCtx, root, 0, &COL_HUD, 8, 10, 0);
    recompui_set_position(sHudToast, POSITION_ABSOLUTE);
    recompui_set_top(sHudToast, PX(70), UNIT_DP);
    recompui_set_left(sHudToast, 38.0f, UNIT_PERCENT);
    outline(sHudToast, &COL_GOLD, 2);
    sHudToastTxt = text(sHudCtx, sHudToast, "", 22, &COL_GOLD);
    recompui_set_opacity(sHudToast, 0.0f);

    sHudFrame = box(sHudCtx, root, 0, &COL_CLEAR, 0, 0, 0);
    recompui_set_position(sHudFrame, POSITION_ABSOLUTE);
    recompui_set_left(sHudFrame, 0.0f, UNIT_DP);
    recompui_set_top(sHudFrame, 0.0f, UNIT_DP);
    recompui_set_width(sHudFrame, 100.0f, UNIT_PERCENT);
    recompui_set_height(sHudFrame, 100.0f, UNIT_PERCENT);
    outline(sHudFrame, &COL_CYAN, 6);
    recompui_set_opacity(sHudFrame, 0.0f);

    sHudBarTrack = box(sHudCtx, root, 0, &COL_HUD, 3, 0, 0);
    recompui_set_position(sHudBarTrack, POSITION_ABSOLUTE);
    recompui_set_top(sHudBarTrack, PX(128), UNIT_DP);
    recompui_set_left(sHudBarTrack, 38.0f, UNIT_PERCENT);
    size(sHudBarTrack, BAR_W, 8);
    sHudBarFill = box(sHudCtx, sHudBarTrack, 0, &COL_CYAN, 3, 0, 0);
    size(sHudBarFill, BAR_W, 8);
    recompui_set_opacity(sHudBarTrack, 0.0f);

    sHudTag = text(sHudCtx, root, "", 16, &COL_CYAN);
    recompui_set_position(sHudTag, POSITION_ABSOLUTE);
    recompui_set_top(sHudTag, PX(142), UNIT_DP);
    recompui_set_left(sHudTag, 38.0f, UNIT_PERCENT);
    recompui_set_opacity(sHudTag, 0.0f);
    for (i = 0; i < 5; i++) {
        sHudSeg[i] = box(sHudCtx, root, 0, &COL_LINE, 3, 0, 0);
        recompui_set_position(sHudSeg[i], POSITION_ABSOLUTE);
        recompui_set_top(sHudSeg[i], PX(168), UNIT_DP);
        recompui_set_left(sHudSeg[i], 38.0f + (float) i * 3.0f, UNIT_PERCENT);
        size(sHudSeg[i], 52, 10);
        recompui_set_opacity(sHudSeg[i], 0.0f);
    }

    sHudPop = box(sHudCtx, root, 0, &COL_HUD, 10, 12, 0);
    recompui_set_position(sHudPop, POSITION_ABSOLUTE);
    recompui_set_top(sHudPop, PX(230), UNIT_DP);
    recompui_set_left(sHudPop, 36.0f, UNIT_PERCENT);
    sHudPopTxt = text(sHudCtx, sHudPop, "", 30, &COL_GOLD);
    recompui_set_opacity(sHudPop, 0.0f);

    sFxFlash = box(sHudCtx, root, 0, &COL_CLEAR, 0, 0, 0);
    recompui_set_position(sFxFlash, POSITION_ABSOLUTE);
    recompui_set_left(sFxFlash, 0.0f, UNIT_DP);
    recompui_set_top(sFxFlash, 0.0f, UNIT_DP);
    recompui_set_width(sFxFlash, 100.0f, UNIT_PERCENT);
    recompui_set_height(sFxFlash, 100.0f, UNIT_PERCENT);
    recompui_set_opacity(sFxFlash, 0.0f);
    for (i = 0; i < 2; i++) {
        sFxRing[i] = box(sHudCtx, root, 0, 0, 0, 0, 0);
        recompui_set_position(sFxRing[i], POSITION_ABSOLUTE);
        recompui_set_width(sFxRing[i], PX(100.0f), UNIT_DP);
        recompui_set_height(sFxRing[i], PX(100.0f), UNIT_DP);
        outline(sFxRing[i], &COL_CYAN, 7);
        recompui_set_opacity(sFxRing[i], 0.0f);
    }
    recompui_close_context(sHudCtx);
    recompui_set_context_captures_input(sHudCtx, 0);
    recompui_set_context_captures_mouse(sHudCtx, 0);
}
