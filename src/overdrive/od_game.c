#include "modding.h"
#include "recomputils.h"
#include "recompconfig.h"

#include "context.h"
#include "sf64thread.h"
#include "sf64player.h"
#include "audioseq_cmd.h"
#include "bgm.h"

#include "od_game.h"

/*
 * Game glue for Star Fox 64: Overdrive.
 *
 * The OverDrive "hub" is the game's own GSTATE_MAP covered by an opaque, input-capturing UI. Stages are started by
 * setting gNextLevel / gNextGameState exactly like the map does, and every stage ends by the game asking for
 * GSTATE_MAP (cleared) or GSTATE_GAME_OVER (died); we intercept that in Game_SetGameState and hand it to the run core.
 */

OdRun gOdRun;
OdMeta gOdMeta;

static int sMode = OD_MODE_UNSET;
static int sShownScreen = -1;
static int sUiDirty = 1;
static int sNeedLoadout = 0; /* apply loadout on the first live frame of the stage */
static int sRunCounter = 0;

/* per-stage flags */
static int sSeenActive;    /* the player has been in control at least once this stage */
static int sSawDown;       /* the Arwing was destroyed (PLAYERSTATE_DOWN) this stage */
static int sBgmFixPending; /* we skipped the intro, so make sure the stage music starts */

/* Game functions we call that are not in the headers (both exist in Starfox64RecompSyms). They are what the map
 * itself runs when you launch a level, which is why we call them instead of setting gNextGameState ourselves. */
extern void Map_LevelStart_AudioSpecSetup(s32 level);
extern void Map_PlayLevel(void);

/* per-stage sampling baselines */
static int sLastHit;
static int sLastShields;
static int sLastBombs;
static int sHitCooldown;

/* menu input: our own edge detection + a short lockout after each screen change */
static u16 sPrevHold;
static int sInputLock;

/* ---- action mailbox (UI callbacks -> game thread) ---- */
#define OD_MAILBOX_SIZE 16
static volatile int sMailAct[OD_MAILBOX_SIZE];
static volatile int sMailArg[OD_MAILBOX_SIZE];
static volatile int sMailHead; /* written by the producer */
static volatile int sMailTail; /* written by the game thread */

void od_post_action(int action, int arg) {
    int head = sMailHead;
    int next = (head + 1) % OD_MAILBOX_SIZE;
    if (next == sMailTail) {
        return; /* full: drop the click */
    }
    sMailAct[head] = action;
    sMailArg[head] = arg;
    sMailHead = next;
}

/* ---- helpers ---- */

static void start_run(void) {
    sRunCounter++;
    od_run_start(&gOdRun, &gOdMeta, (unsigned int) gGameFrameCount * 2654435761u + (unsigned int) sRunCounter * 40503u);
}

/*
 * Launch a stage exactly like the map does. Setting gNextLevel/gNextGameState alone skips things the map does for
 * us: the per-level audio spec (instrument/sample banks), clearing saved checkpoints from the previous stage
 * (gSavedObjectLoadIndex / gSavedPathProgress) and the intro-cutscene flag. A stale checkpoint from another level is
 * a very likely cause of crashes when a different stage is loaded "out of order".
 */
static void begin_stage(int level) {
    recomp_printf("[Overdrive] start stage: level=%d (%s) blind=%d ante=%d bossCond=%d target=%d\n", level,
                  od_stage_name(level), od_current_blind_kind(&gOdRun), gOdRun.ante, gOdRun.bossCond,
                  gOdRun.target[gOdRun.current]);
    gCurrentLevel = level;
    gNextLevel = level;
    gNextLevelPhase = 0;
    gLevelPhase = 0;
    Map_LevelStart_AudioSpecSetup(level);
    Map_PlayLevel(); /* sets GSTATE_PLAY, Play_Setup(), zeroes checkpoints, re-arms the intro */
    gHitCount = 0;
    gSavedHitCount = 0;
    gLifeCount[0] = 0; /* a previous death leaves this at -1, which would read as an instant game over */
    sNeedLoadout = 1;
    sHitCooldown = 0;
    sSeenActive = 0;
    sSawDown = 0;
    sBgmFixPending = 0;
    od_ui_hud_show(1);
}

static void apply_action(int act, int arg) {
    int level;
    switch (act) {
        case OD_ACT_MODE_NORMAL:
            sMode = OD_MODE_NORMAL;
            break;
        case OD_ACT_MODE_OVERDRIVE:
            sMode = OD_MODE_OVERDRIVE;
            start_run();
            break;
        case OD_ACT_SELECT:
            /* config "Boss Conditions: Off" lets you test whether a crash comes from a boss condition */
            if (recomp_get_config_u32("boss_conditions") != 0) {
                gOdRun.bossCond = OD_BOSS_NONE;
            }
            if (sMode == OD_MODE_OVERDRIVE && od_select_blind(&gOdRun, &level)) {
                begin_stage(level);
            }
            break;
        case OD_ACT_SKIP:
            od_skip_blind(&gOdRun);
            break;
        case OD_ACT_CASH_CONTINUE:
            od_cashout_continue(&gOdRun);
            break;
        case OD_ACT_BUY:
            od_shop_buy(&gOdRun, arg);
            break;
        case OD_ACT_REROLL:
            od_shop_reroll(&gOdRun);
            break;
        case OD_ACT_SELL:
            od_sell_passive(&gOdRun, arg);
            break;
        case OD_ACT_LEAVE:
            od_shop_leave(&gOdRun);
            break;
        case OD_ACT_NEW_RUN:
            if (sMode == OD_MODE_OVERDRIVE) {
                start_run();
            }
            break;
        case OD_ACT_MODE_SELECT:
            sMode = OD_MODE_UNSET;
            gOdRun.phase = OD_PHASE_IDLE;
            break;
        default:
            break;
    }
    sUiDirty = 1;
}

static int wanted_screen(void) {
    if (gGameState != GSTATE_MAP) {
        return OD_SCREEN_NONE;
    }
    if (sMode == OD_MODE_UNSET) {
        return OD_SCREEN_MODE;
    }
    if (sMode != OD_MODE_OVERDRIVE) {
        return OD_SCREEN_NONE;
    }
    switch (gOdRun.phase) {
        case OD_PHASE_BLIND_SELECT:
            return OD_SCREEN_BLIND;
        case OD_PHASE_CASHOUT:
            return OD_SCREEN_CASHOUT;
        case OD_PHASE_SHOP:
            return OD_SCREEN_SHOP;
        case OD_PHASE_RUN_OVER:
            return OD_SCREEN_OVER;
        default:
            return OD_SCREEN_NONE;
    }
}

static int in_stage(void) {
    return sMode == OD_MODE_OVERDRIVE && gOdRun.phase == OD_PHASE_STAGE;
}

/* ---- hooks ---- */

/* Runs before Game_Update: apply UI actions, keep the UI in sync, and stop the map reacting to the pad. */
RECOMP_HOOK("Game_Update") void od_on_game_update_pre(void) {
    int want;

    while (sMailTail != sMailHead) {
        int t = sMailTail;
        int act = sMailAct[t];
        int arg = sMailArg[t];
        sMailTail = (t + 1) % OD_MAILBOX_SIZE;
        apply_action(act, arg);
    }

    /* soft reset / back to title: drop the mode so the select screen shows again next time */
    if (gGameState == GSTATE_TITLE || gGameState == GSTATE_INIT) {
        if (sMode != OD_MODE_UNSET) {
            sMode = OD_MODE_UNSET;
            gOdRun.phase = OD_PHASE_IDLE;
            sUiDirty = 1;
        }
    }

    /* Skip the level intro with the game's own START-to-skip path (it only works for planets you have cleared once
     * in your save; otherwise the intro simply plays, with its normal audio). */
    if (in_stage() && gGameState == GSTATE_PLAY && gPlayer[0].state == PLAYERSTATE_LEVEL_INTRO &&
        recomp_get_config_u32("skip_intros") == 0) {
        gControllerPress[gMainController].button |= START_BUTTON;
        sBgmFixPending = 1;
    }

    want = wanted_screen();
    if (want != sShownScreen || sUiDirty) {
        if (want != sShownScreen) {
            sInputLock = 12; /* ignore the pad briefly so a held A cannot act on the new screen */
        }
        od_ui_show_screen(want);
        sShownScreen = want;
        sUiDirty = 0;
    }
    {
        u16 hold = gControllerHold[0].button;
        u16 edge = hold & ~sPrevHold; /* buttons that went down this frame */
        sPrevHold = hold;
        if (sShownScreen != OD_SCREEN_NONE) {
            if (sInputLock > 0) {
                sInputLock--;
            } else {
                if (edge & (CONT_UP | CONT_LEFT)) {
                    od_ui_nav(-1);
                }
                if (edge & (CONT_DOWN | CONT_RIGHT)) {
                    od_ui_nav(1);
                }
                if (edge & (CONT_A | CONT_START)) {
                    if (od_ui_confirm()) {
                        sInputLock = 12; /* one action per press, and a breather while the screen rebuilds */
                    }
                }
            }
            /* keep the map underneath from reacting. Only the press edge is cleared: the game derives presses from
             * the hold state itself, so touching hold would make it see a fresh press every frame. */
            gControllerPress[0].button = 0;
        }
    }
}

/* Runs before Game_SetGameState: a stage ending is the game asking to leave GSTATE_PLAY. */
RECOMP_HOOK("Game_SetGameState") void od_on_set_state_pre(void) {
    if (!in_stage() || gNextGameState == GSTATE_NONE) {
        return;
    }
    switch (gNextGameState) {
        case GSTATE_GAME_OVER:
            recomp_printf("[Overdrive] stage ended: died\n");
            od_stage_end(&gOdRun, &gOdMeta, 0);
            gNextGameState = GSTATE_MAP;
            break;
        case GSTATE_MAP:
        case GSTATE_ENDING:
        case GSTATE_PLAY: /* level chains such as Venom -> Andross: the blind is cleared */
            recomp_printf("[Overdrive] stage ended: cleared (next state %d)\n", (int) gNextGameState);
            od_stage_end(&gOdRun, &gOdMeta, 1);
            gNextGameState = GSTATE_MAP;
            break;
        default: /* title / menu: abandon OverDrive */
            sMode = OD_MODE_UNSET;
            gOdRun.phase = OD_PHASE_IDLE;
            break;
    }
    od_ui_hud_show(0);
    sUiDirty = 1;
}

/* BGM that level scripts normally start when the intro ends. After a skipped intro, levels whose environment has no
 * BGM would be silent, so start it ourselves. */
static void fix_bgm_after_skip(void) {
    u16 seq = SEQ_ID_NONE;
    if (gBgmSeqId != SEQ_ID_NONE) {
        return; /* Play_Init already started it */
    }
    switch (gCurrentLevel) {
        case LEVEL_SOLAR:
            seq = NA_BGM_STAGE_SO;
            break;
        case LEVEL_ZONESS:
            seq = NA_BGM_STAGE_ZO;
            break;
        case LEVEL_AREA_6:
            seq = NA_BGM_STAGE_A6;
            break;
        case LEVEL_SECTOR_Y:
            seq = NA_BGM_STAGE_SY;
            break;
        case LEVEL_VENOM_1:
            seq = NA_BGM_STAGE_VE1;
            break;
        default:
            break;
    }
    if (seq != SEQ_ID_NONE) {
        recomp_printf("[Overdrive] restoring stage BGM after intro skip (level %d)\n", (int) gCurrentLevel);
        AUDIO_PLAY_BGM(seq);
    }
}

/* Leaving a stage by the pause menu's restart option is not a death. OverDrive turns it into "New Run". */
static void restart_run(void) {
    recomp_printf("[Overdrive] stage restart requested: starting a new run\n");
    start_run();
    od_ui_hud_show(0);
    gNextGameState = GSTATE_MAP;
    sUiDirty = 1;
}

/* Runs after Game_Update: sample the game, feed the run core, apply the loadout. */
RECOMP_HOOK_RETURN("Game_Update") void od_on_game_update_post(void) {
    Player* pl;
    int bombs;
    int shields;
    int dHit;

    if (!in_stage() || gGameState != GSTATE_PLAY) {
        return;
    }
    pl = &gPlayer[0];

    if (pl->state == PLAYERSTATE_DOWN) {
        sSawDown = 1;
    }
    if (pl->state == PLAYERSTATE_ACTIVE && !sSeenActive) {
        sSeenActive = 1;
        if (sBgmFixPending) {
            sBgmFixPending = 0;
            fix_bgm_after_skip();
        }
    }

    /* One life only. Never raise a negative count: the game decrements it on death and on the pause menu's restart,
     * and "below zero" is how it decides to go to game over. */
    if (gLifeCount[0] > 0) {
        gLifeCount[0] = 0;
    }
    if (gLifeCount[0] < 0 && !sSawDown && sSeenActive) {
        restart_run(); /* pause menu -> restart stage */
        return;
    }
    if (gPlayState == PLAY_INIT && sSeenActive) {
        restart_run(); /* any other attempt to re-run the stage */
        return;
    }
    if (gPlayState != PLAY_UPDATE) {
        return;
    }

    if (sNeedLoadout) {
        sNeedLoadout = 0;
        gBombCount[0] = od_start_bombs(&gOdRun);
        gLaserStrength[0] = od_wanted_laser(&gOdRun);
        sLastHit = gHitCount;
        sLastShields = pl->shields;
        sLastBombs = gBombCount[0];
    }

    gLaserStrength[0] = od_wanted_laser(&gOdRun);
    if (!od_bombs_allowed(&gOdRun)) {
        gBombCount[0] = 0;
    } else if (gBombCount[0] > 9) {
        gBombCount[0] = 9;
    }

    if (pl->state != PLAYERSTATE_ACTIVE) {
        sLastHit = gHitCount;
        sLastShields = pl->shields;
        sLastBombs = gBombCount[0];
        od_ui_hud_update();
        return;
    }

    od_event_tick(&gOdRun);

    dHit = gHitCount - sLastHit;
    sLastHit = gHitCount;
    if (dHit > 0) {
        od_event_kills(&gOdRun, dHit);
    }

    bombs = gBombCount[0];
    if (bombs < sLastBombs) {
        od_event_bomb_used(&gOdRun);
    }
    sLastBombs = bombs;

    if (sHitCooldown > 0) {
        sHitCooldown--;
    }
    shields = pl->shields;
    if (shields < sLastShields && sHitCooldown == 0) {
        sHitCooldown = 15; /* one hit per half second: continuous damage (Solar heat) is not a hit per frame */
        if (od_event_damage(&gOdRun)) {
            pl->shields = sLastShields; /* Ablative Hull soaked it */
            shields = sLastShields;
        }
    }
    sLastShields = shields;

    od_ui_hud_update();
}

RECOMP_CALLBACK("*", recomp_on_init) void od_on_init(void) {
    od_meta_init(&gOdMeta);
    od_run_start(&gOdRun, &gOdMeta, 1);
    gOdRun.phase = OD_PHASE_IDLE;
    od_ui_init();
}
