#include "modding.h"
#include "recomputils.h"
#include "recompconfig.h"

#include "context.h"
#include "sf64thread.h"
#include "sf64player.h"
#include "audioseq_cmd.h"
#include "bgm.h"

#include "od_game.h"
#include "od_world.h"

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
static int sBgmFixPending; /* make sure the stage music starts if the intro did not play */
static int sSawIntro;
static int sIntroFrames;
static int sIntroInjected; /* we pressed START to skip the intro */      /* the level intro actually ran (so its script starts the music itself) */
static int sAwaitStart = 0; /* we asked for a PLAY transition and it has not happened yet */

extern u8 sSaveSlotFromLevel[20];
extern s32 gAllRangeCheckpoint;
extern u8 gMissedZoSearchlight;
extern u8 gSavedZoSearchlightStatus;
extern Actor* gTeamHelpActor;
extern s32 gTeamHelpTimer;
extern s32 Play_GetMaxShields(void);
/* What the map runs right before it launches a level: loads that level's audio banks (instruments/samples).
 * Venom 1 is the one pool stage with no entry, which is exactly the one stage that had music. */
extern void Map_LevelStart_AudioSpecSetup(s32 level);

/* per-stage sampling baselines */
static int sLastHit;
static int sLastBombs;
static Actor* sPrevHelpActor; /* wingman rescue detection (Road to Venom) */

/* menu input: our own edge detection + a short lockout after each screen change */
static u16 sPrevHold;
static int sInputLock;
int gOdDebugTab = -1;
int gOdDebugPage;
static int sKonamiIdx;
static f32 sPrevBoostMeter;
static int sMenuFrame, sLastBuildFrame, sBuildCount;
static int sStateAge, sPrevGameState = -1; /* frames since the game state last changed */
static int sPrevDUp; /* D-Pad Up edge detection for the Active Ability */

/* ---- in-world effects for Active Abilities ----
 * These only call the game's own effect spawners (Effect_Sparkle_Spawn / Effect_FireSmoke1_SpawnMoving). Both are
 * no-ops when the effect pool is full, nothing here keeps pointers, and the per-tick spawn count is capped, so the
 * effect pool cannot be exhausted or leaked by this code. */
extern void Effect_Sparkle_Spawn(f32 xPos, f32 yPos, f32 zPos, f32 scale2);

static const f32 sRingX[8] = { 1.0f, 0.707f, 0.0f, -0.707f, -1.0f, -0.707f, 0.0f, 0.707f };
static const f32 sRingY[8] = { 0.0f, 0.707f, 1.0f, 0.707f, 0.0f, -0.707f, -1.0f, -0.707f };
static int sVfxPrevLeft, sVfxPrevActive, sVfxPrevCd, sVfxPhase;

static int sVfxSpawned; /* spawns this tick, capped */

static void vfx_spark(f32 x, f32 y, f32 z, f32 scale) {
    if (sVfxSpawned >= 10) {
        return;
    }
    sVfxSpawned++;
    Effect_Sparkle_Spawn(x, y, z, scale);
}

static void vfx_ring(const Player* pl, f32 radius, f32 scale) {
    int i;
    for (i = 0; i < 8; i++) {
        vfx_spark(pl->pos.x + sRingX[i] * radius, pl->pos.y + sRingY[i] * radius, pl->pos.z, scale);
    }
}

static void od_vfx_tick(const Player* pl) {
    const OdRun* r = &gOdRun;
    int left = r->live.abLeft;
    int cd = r->live.abCooldown;
    int fired;
    int ended;

    sVfxSpawned = 0;
    if (!r->active || r->active != sVfxPrevActive) {
        sVfxPrevActive = r->active;
        sVfxPrevLeft = left;
        sVfxPrevCd = cd;
        return;
    }
    fired = (left > 0 && sVfxPrevLeft <= 0) || (cd > 0 && sVfxPrevCd <= 0 && left <= 0);
    ended = left <= 0 && sVfxPrevLeft > 0;
    sVfxPrevLeft = left;
    sVfxPrevCd = cd;

    /* effects are optional (config), and only ever spawned during plain gameplay with a sane Arwing position */
    if (recomp_get_config_u32("ability_vfx") != 0 || gGameState != GSTATE_PLAY || gPlayState != PLAY_UPDATE ||
        pl->state != PLAYERSTATE_ACTIVE) {
        return;
    }
    if (!(pl->pos.x > -30000.0f && pl->pos.x < 30000.0f && pl->pos.y > -30000.0f && pl->pos.y < 30000.0f &&
          pl->pos.z > -200000.0f && pl->pos.z < 200000.0f)) {
        return;
    }
    if (fired) {
        recomp_printf("[Overdrive] vfx: activation\n");
        vfx_ring(pl, 140.0f, 5.0f);
        vfx_ring(pl, 70.0f, 4.0f);
    } else if (ended) {
        vfx_ring(pl, 100.0f, 3.0f);
    } else if (left > 0) {
        sVfxPhase++;
        if ((sVfxPhase % 4) == 0) {
            int k = (sVfxPhase / 4) & 7;
            vfx_spark(pl->pos.x + sRingX[k] * 90.0f, pl->pos.y + sRingY[k] * 90.0f, pl->pos.z, 3.0f);
        }
    }
}
static int sActionLock; /* frames during which further UI actions are discarded */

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

static void mark_all_stages_cleared(void);

static void start_run(void) {
    sRunCounter++;
    gOdDebugTab = -1;
    mark_all_stages_cleared();
    od_run_start(&gOdRun, &gOdMeta, (unsigned int) gGameFrameCount * 2654435761u + (unsigned int) sRunCounter * 40503u);
}

/* Mark a level's planet as already cleared in the save. The game only lets you skip a level intro (START) on planets
 * you have beaten, so OverDrive makes it think every stage in the pool has been beaten. Done before a run starts. */
static void mark_stage_cleared(int level) {
    if (level >= 0 && level < 20) {
        gSaveFile.save.data.planet[sSaveSlotFromLevel[level]].normalClear = 1;
    }
}

static void mark_all_stages_cleared(void) {
    int i;
    for (i = 0; i < od_pool_size(); i++) {
        mark_stage_cleared(od_pool_stage(i));
    }
}

/* Start a stage by asking the game for a PLAY transition (Game_SetGameState does the rest). */
static void begin_stage(int level) {
    recomp_printf("[Overdrive] start stage: level=%d (%s) blind=%d ante=%d bossCond=%d target=%d\n", level,
                  od_stage_name(level), od_current_blind_kind(&gOdRun), gOdRun.ante, gOdRun.bossCond,
                  gOdRun.target[gOdRun.current]);
    mark_stage_cleared(level);
    if (recomp_get_config_u32("load_stage_audio") == 0) {
        Map_LevelStart_AudioSpecSetup(level);
    }
    gNextLevel = level;
    gNextLevelPhase = 0;
    gNextGameState = GSTATE_PLAY;
    /* The map clears checkpoints from the previous stage before a launch; a stale one makes the next level load from
     * the wrong place. */
    gSavedObjectLoadIndex = 0;
    gSavedPathProgress = 0.0f;
    gHitCount = 0;
    gSavedHitCount = 0;
    /* More per-stage leftovers that Play_Setup clears on the map's normal path: all-range checkpoint (Katina, Bolse,
     * Sector Z...), Zoness searchlight state, carried-over gold rings. Repeated stages and later antes hit these. */
    gAllRangeCheckpoint = 0;
    gMissedZoSearchlight = 0;
    gSavedZoSearchlightStatus = 0;
    gSavedGoldRingCount[0] = 0;
    gGoldRingCount[0] = 0;
    gLifeCount[0] = 0; /* a previous death leaves this at -1, which would read as an instant game over */
    sAwaitStart = 1;
    sNeedLoadout = 1;
    sPrevHelpActor = NULL;
    od_world_reset();
    sSeenActive = 0;
    sSawDown = 0;
    sSawIntro = 0;
    sIntroInjected = 0;
    sIntroFrames = 0;
    sBgmFixPending = 1;
}

/* A cheap fingerprint of everything the menus draw. A press that changes none of it (a refused buy, a debug give into a
 * full slot, a repeated click) does not need the whole screen rebuilt, and every rebuild creates and destroys a few
 * hundred UI elements in the host. */
static unsigned int ui_sig(void) {
    unsigned int h = 2166136261u;
    int i;
#define MIX(v) (h = (h ^ (unsigned int) (v)) * 16777619u)
    MIX(gOdRun.phase);
    MIX(gOdRun.current);
    MIX(gOdRun.ante);
    MIX(gOdRun.credits);
    MIX(gOdRun.rerollCost);
    MIX(gOdRun.active);
    MIX(gOdRun.debug);
    MIX(sMode);
    MIX(gOdDebugTab);
    MIX(gOdDebugPage);
    for (i = 0; i < OD_EQUIP_SLOTS; i++) {
        MIX(gOdRun.equip[i].id);
        MIX(gOdRun.equip[i].level);
    }
    for (i = 0; i < OD_PASSIVE_SLOTS; i++) {
        MIX(gOdRun.passive[i]);
    }
    for (i = 0; i < OD_MOD_SLOTS; i++) {
        MIX(gOdRun.mod[i]);
    }
    for (i = 0; i < OD_SHOP_SIZE; i++) {
        MIX(gOdRun.shop[i].id);
        MIX(gOdRun.shop[i].sold);
    }
#undef MIX
    return h;
}

static void apply_action(int act, int arg) {
    unsigned int before = ui_sig();
    int level;
    recomp_printf("[Overdrive] action %d arg %d (phase %d, blind %d, ante %d)\n", act, arg, gOdRun.phase, gOdRun.current,
                  gOdRun.ante);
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
        case OD_ACT_SELL_MOD:
            od_sell_mod(&gOdRun, arg);
            break;
        case OD_ACT_SELL_ACTIVE:
            od_sell_active(&gOdRun);
            break;
        case OD_ACT_LEAVE:
            od_shop_leave(&gOdRun);
            break;
        case OD_ACT_NEW_RUN:
            if (sMode == OD_MODE_OVERDRIVE) {
                start_run();
            }
            break;
        case OD_ACT_DEBUG_VIEW:
            if (gOdRun.debug) {
                if (arg < 0) {
                    gOdDebugTab = -1;
                } else {
                    gOdDebugTab = (arg / 100) & 3;
                    gOdDebugPage = arg % 100;
                    if (gOdDebugPage > 9) {
                        gOdDebugPage = 0;
                    }
                }
            }
            break;
        case OD_ACT_DEBUG_GIVE:
            if (gOdRun.debug) {
                od_debug_give(&gOdRun, arg / 1000, arg % 1000);
            }
            break;
        case OD_ACT_DEBUG_REMOVE:
            if (gOdRun.debug) {
                od_debug_remove(&gOdRun, arg / 1000, arg % 1000);
            }
            break;
        case OD_ACT_MODE_SELECT:
            sMode = OD_MODE_UNSET;
            gOdRun.phase = OD_PHASE_IDLE;
            break;
        default:
            break;
    }
    if (ui_sig() != before) {
        sUiDirty = 1;
    }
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
            return (gOdRun.debug && gOdDebugTab >= 0) ? OD_SCREEN_DEBUG : OD_SCREEN_SHOP;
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

    /* One UI action per cooldown window, and none while the screen is (re)building: double clicks, a held button
     * and clicks on a screen that no longer exists are all dropped instead of being applied twice. */
    if ((int) gGameState != sPrevGameState) {
        sPrevGameState = (int) gGameState;
        sStateAge = 0;
    } else if (sStateAge < 1000000) {
        sStateAge++;
    }
    if (sActionLock > 0) {
        sActionLock--;
        sMailTail = sMailHead;
    } else if (sMailTail != sMailHead) {
        int t = sMailTail;
        int act = sMailAct[t];
        int arg = sMailArg[t];
        sMailTail = sMailHead; /* the rest of the queue is duplicates */
        /* A screen has to have been up for a moment, and the game must have settled after any state change (stage
         * end -> map, map -> play), before presses count: pressing CONTINUE the instant it appears used to run the
         * next phase while the game was still switching. */
        if (!sUiDirty && wanted_screen() == sShownScreen && act != OD_ACT_NONE && sMenuFrame - sLastBuildFrame >= 20 &&
            sStateAge >= 60) {
            apply_action(act, arg);
            if (od_run_validate(&gOdRun) != 0) {
                recomp_printf("[Overdrive] repaired an invalid inventory state after action %d\n", act);
            }
            sActionLock = 8;
        }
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
    if (in_stage() && gGameState == GSTATE_PLAY && gPlayState == PLAY_UPDATE &&
        gPlayer[0].state == PLAYERSTATE_LEVEL_INTRO && !sIntroInjected && recomp_get_config_u32("skip_intros") == 0) {
        /* ONE press, after the intro has had a moment to initialise (the game's skip re-runs its level init, so
         * pressing every frame would re-run it while it is half way through). */
        if (++sIntroFrames >= 20) {
            int pad = (gMainController >= 0 && gMainController < 4) ? gMainController : 0;
            gControllerPress[pad].button |= START_BUTTON;
            sIntroInjected = 1;
            recomp_printf("[Overdrive] skipping level intro\n");
        }
    }

    want = wanted_screen();
    sMenuFrame++;
    /* Rebuilding a screen destroys and recreates every element. Back-to-back rebuilds (entering the debug shop in a
     * hurry, mashing the Konami code, buying while a screen is still switching) are coalesced: wait a few frames. */
    if ((want != sShownScreen || sUiDirty) && sMenuFrame - sLastBuildFrame >= 6) {
        sLastBuildFrame = sMenuFrame;
        if (want != sShownScreen) {
            sInputLock = 12; /* ignore the pad briefly so a held A cannot act on the new screen */
        }
        recomp_printf("[Overdrive] building screen %d (debug tab %d page %d, active %d)\n", want, (int) gOdDebugTab, (int) gOdDebugPage, (int) gOdRun.active);
        od_ui_show_screen(want);
        recomp_printf("[Overdrive] screen %d ready (build #%d)\n", want, ++sBuildCount);
        sShownScreen = want;
        sUiDirty = 0;
    }
    {
        u16 hold = gControllerHold[0].button;
        u16 edge = hold & ~sPrevHold; /* buttons that went down this frame */
        sPrevHold = hold;
        /* Konami code, only while the shop (or its debug catalog) is open */
        if ((sShownScreen == OD_SCREEN_SHOP || sShownScreen == OD_SCREEN_DEBUG) && gOdRun.phase == OD_PHASE_SHOP) {
            static const u16 code[10] = { CONT_UP, CONT_UP, CONT_DOWN, CONT_DOWN, CONT_LEFT, CONT_RIGHT, CONT_LEFT, CONT_RIGHT, CONT_B, CONT_A };
            u16 pressed = edge & (CONT_UP | CONT_DOWN | CONT_LEFT | CONT_RIGHT | CONT_A | CONT_B);
            if (pressed != 0 && sMenuFrame - sLastBuildFrame >= 20) {
                if (pressed == code[sKonamiIdx]) {
                    sKonamiIdx++;
                } else {
                    sKonamiIdx = (pressed == code[0]) ? 1 : 0;
                }
                if (sKonamiIdx >= 10) {
                    sKonamiIdx = 0;
                    od_debug_set(&gOdRun, !gOdRun.debug);
                    gOdDebugTab = -1;
                    recomp_printf("[Overdrive] developer mode %d\n", gOdRun.debug);
                    edge &= ~CONT_A; /* the final A must not press the highlighted button */
                    sInputLock = 12;
                    sUiDirty = 1;
                }
            }
        } else {
            sKonamiIdx = 0;
        }
        if (sShownScreen != OD_SCREEN_NONE) {
            od_ui_poll_hover();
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
            {
                int pi;
                /* the hub is the game's own map, which also reads the stick (camera and cursor): scrolling a menu with the
                 * stick would otherwise spin the map camera underneath for as long as you sit here */
                for (pi = 0; pi < 4; pi++) {
                    gControllerPress[pi].button = 0;
                    gControllerPress[pi].stick_x = 0;
                    gControllerPress[pi].stick_y = 0;
                }
            }
        }
    }
}

/* Runs before Game_SetGameState: a stage ending is the game asking to leave GSTATE_PLAY. */
RECOMP_HOOK("Game_SetGameState") void od_on_set_state_pre(void) {
    if (!in_stage() || gNextGameState == GSTATE_NONE) {
        return;
    }
    if (sAwaitStart && gNextGameState == GSTATE_PLAY) {
        return; /* this is our own stage start */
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

RECOMP_HOOK_RETURN("Game_SetGameState") void od_on_set_state_post(void) {
    if (sAwaitStart && gGameState == GSTATE_PLAY) {
        sAwaitStart = 0;
        od_ui_hud_show(1);
    }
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
    int dHit;

    if (!in_stage() || gGameState != GSTATE_PLAY) {
        return;
    }
    pl = &gPlayer[0];

    /* The player struct still holds the previous stage's state until the new stage has initialised, so only trust it
     * once the game is actually updating. */
    if (gPlayState == PLAY_UPDATE && pl->state == PLAYERSTATE_DOWN) {
        sSawDown = 1;
    }
    if (gPlayState == PLAY_UPDATE && pl->state == PLAYERSTATE_LEVEL_INTRO) {
        sSawIntro = 1;
    }
    if (gPlayState == PLAY_UPDATE && pl->state == PLAYERSTATE_ACTIVE && !sSeenActive) {
        sSeenActive = 1;
        if (sBgmFixPending) {
            sBgmFixPending = 0;
            if (!sSawIntro || sIntroInjected) {
                fix_bgm_after_skip(); /* the intro (and the music its script starts) was skipped */
            }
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
        sLastBombs = gBombCount[0];
        sPrevHelpActor = gTeamHelpActor;
    }

    gLaserStrength[0] = od_wanted_laser(&gOdRun);
    if (!od_bombs_allowed(&gOdRun)) {
        gBombCount[0] = 0;
    } else if (gBombCount[0] > 9) {
        gBombCount[0] = 9;
    }

    if (pl->state != PLAYERSTATE_ACTIVE) {
        sLastHit = gHitCount;
        sLastBombs = gBombCount[0];
        od_ui_hud_update();
        return;
    }

    od_event_tick(&gOdRun);
    od_vfx_tick(pl);

    /* Active Ability: D-Pad Up (not used by the stage controls) */
    {
        int up = (gControllerHold[0].button & CONT_UP) != 0;
        if (up && !sPrevDUp && gPlayState == PLAY_UPDATE) {
            int id = od_activate_ability(&gOdRun);
            if (id) {
                recomp_printf("[Overdrive] ability %d fired\n", id);
            }
        }
        sPrevDUp = up;
    }

    dHit = gHitCount - sLastHit;
    sLastHit = gHitCount;
    if (dHit > 0) {
        od_event_kills(&gOdRun, dHit);
    }
    od_world_tick(pl, dHit > 0 ? dHit : 0);

    bombs = gBombCount[0];
    if (bombs < sLastBombs) {
        od_event_bomb_used(&gOdRun);
    }
    sLastBombs = bombs;

    gOdRun.live.bombsLeft = bombs;

    /* Road to Venom: a wingman's chaser was destroyed while he was asking for help */
    if (sPrevHelpActor != NULL && gTeamHelpActor == NULL && gTeamHelpTimer > 0) {
        od_event_assist(&gOdRun);
    }
    sPrevHelpActor = gTeamHelpActor;

    /* Upgrades that touch the Arwing: shield regeneration / Vampire, Emergency Shield, free bombs */
    {
        int maxSh = Play_GetMaxShields() - od_max_shield_penalty(&gOdRun);
        int heal;
        int bombsAdd;
        if (maxSh < 32) {
            maxSh = 32;
        }
        heal = od_take_heal(&gOdRun);
        if (heal > 0 && pl->shields > 0) {
            pl->shields += heal;
        }
        if (od_emergency_check(&gOdRun, pl->shields)) {
            recomp_printf("[Overdrive] Emergency Shield burst\n");
            pl->shields += 120;
        }
        bombsAdd = od_take_bombs(&gOdRun);
        if (bombsAdd > 0 && od_bombs_allowed(&gOdRun)) {
            gBombCount[0] += bombsAdd;
            if (gBombCount[0] > 9) {
                gBombCount[0] = 9;
            }
            sLastBombs = gBombCount[0]; /* a free bomb is not a bomb being used */
        }
        /* Boost & Engine upgrades work on the boost meter (0 = full energy, 90 = exhausted) */
        if (pl->boostMeter > sPrevBoostMeter + 0.01f) {
            od_event_boost(&gOdRun); /* the meter only fills up while boosting or braking */
        } else if (od_has_mod(&gOdRun, OD_MOD_INFINITE_BOOST) && gInputHold != NULL &&
                   (gInputHold->button & gBoostButton[0]) && !(gInputHold->button & gBrakeButton[0]) &&
                   pl->state != PLAYERSTATE_U_TURN) {
            od_event_boost(&gOdRun); /* Infinite Boost keeps the meter at 0, so read the boost button instead */
        }
        if (od_equip_level(&gOdRun, OD_EQ_BUILT_DIFFERENT) > 0 && pl->boostMeter > sPrevBoostMeter + 0.01f) {
            /* Built Different: 25% less boost capacity = the meter fills a third faster */
            pl->boostMeter += (pl->boostMeter - sPrevBoostMeter) / 3.0f;
            if (pl->boostMeter > 90.0f) {
                pl->boostMeter = 90.0f;
            }
        }
        if (od_take_boost(&gOdRun)) {
            pl->boostMeter = 0.0f;
            pl->boostCooldown = false;
        }
        if (od_has_mod(&gOdRun, OD_MOD_INFINITE_BOOST)) {
            pl->boostMeter = 0.0f;
            pl->boostCooldown = false;
        } else if (od_has_mod(&gOdRun, OD_MOD_RAPID_RECHARGE) && pl->boostMeter > 0.0f) {
            pl->boostMeter -= 1.0f;
            if (pl->boostMeter < 0.0f) {
                pl->boostMeter = 0.0f;
            }
        }
        sPrevBoostMeter = pl->boostMeter;
        /* Reinforced Hull lowers the ceiling; clamp to it */
        if (pl->shields > maxSh) {
            pl->shields = maxSh;
        }
        if (Play_GetMaxShields() > 0) {
            od_set_shield_pct(&gOdRun, (pl->shields * 100) / Play_GetMaxShields());
        }
    }

    od_ui_hud_update();
}

/* Every hit on the Arwing goes through Player_ApplyDamage. It runs once per hit (hitTimer is set to 20 there), and
 * leaves player->damage at 0 when a shield pickup absorbed the hit. */
RECOMP_HOOK_RETURN("Player_ApplyDamage") void od_on_apply_damage(void) {
    Player* pl = &gPlayer[0];
    if (!in_stage() || gPlayState != PLAY_UPDATE || pl->state != PLAYERSTATE_ACTIVE) {
        return;
    }
    if (pl->hitTimer != 20 || pl->damage <= 0) {
        return;
    }
    if (od_event_damage(&gOdRun)) {
        pl->damage = 0; /* Ablative Hull soaked it */
        return;
    }
    pl->damage = (pl->damage * od_damage_scale_pct(&gOdRun)) / 100; /* Reinforced Wings */
    pl->mercyTimer += od_mercy_bonus(&gOdRun);                        /* Quick Recovery */
}

/* Runs right before the game decides the Arwing is destroyed (shields at 0 -> Player_Down). Last Stand intercepts. */
RECOMP_HOOK_RETURN("Player_UpdateShields") void od_on_update_shields(void) {
    Player* pl = &gPlayer[0];
    if (!in_stage() || gPlayState != PLAY_UPDATE || pl->state != PLAYERSTATE_ACTIVE) {
        return;
    }
    if (pl->shields <= 0) {
        int revive = 0;
        if (od_try_last_stand(&gOdRun)) {
            revive = 63;
        } else if (od_try_revive(&gOdRun, &revive)) {
            recomp_printf("[Overdrive] revived by an Upgrade\n");
        }
        if (revive > 0) {
            pl->shields = revive;
            pl->damage = 0;
            pl->mercyTimer = 90;
            sUiDirty = 1;
        }
    }
}

RECOMP_CALLBACK("*", recomp_on_init) void od_on_init(void) {
    od_meta_init(&gOdMeta);
    od_run_start(&gOdRun, &gOdMeta, 1);
    gOdRun.phase = OD_PHASE_IDLE;
    od_ui_init();
}
