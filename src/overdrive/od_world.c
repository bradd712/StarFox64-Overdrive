#include "modding.h"
#include "recomputils.h"
#include "recompconfig.h"

#include "context.h"
#include "sf64player.h"
#include "sf64event.h"
#include "sfx.h"

#include "od_game.h"
#include "od_world.h"

extern void Effect_Sparkle_Spawn(f32 xPos, f32 yPos, f32 zPos, f32 scale2);
extern void Effect_Effect384_Spawn(f32 xPos, f32 yPos, f32 zPos, f32 scale1, s32 arg4);
extern void Effect_FireSmoke1_Spawn4(f32 xPos, f32 yPos, f32 zPos, f32 scale2); /* the puff every enemy explosion uses */

#define MAX_MISSILES 6
#define MAX_MARKS 4
#define MAX_ACTORS 60

typedef struct {
    int live;
    int life;
    int target;     /* actor index */
    int targetId;   /* obj.id when chosen, to notice slot reuse */
    f32 x, y, z;
    f32 vx, vy, vz;
} Missile;

static Missile sMissiles[MAX_MISSILES];
static int sMarkIdx[MAX_MARKS];
static int sMarkId[MAX_MARKS];
static int sMarkCount;
static int sLastPopMarks = -1;
static int sReleaseTimer;         /* Dead Eye: still crediting kills just after the release volley */
static int sBountyIdx = -1;
static int sBountyId;
static f32 sStrikeX[3], sStrikeY[3], sStrikeZ[3];
static int sStrikeCount;
static u8 sWas[MAX_ACTORS];        /* Tesla: actor was a live target last tick */
static f32 sLastX[MAX_ACTORS], sLastY[MAX_ACTORS], sLastZ[MAX_ACTORS];
static int sPrevActive, sPrevLeft;
static unsigned int sRng = 12345u;
static int sTick;
static int sFree;                  /* free effect slots this tick */
static int sBudget;                /* sparkles we may still spawn this tick */
static int sSmoke;                 /* smoke puffs we may still spawn this tick */
static int sVfxOff;                /* kill switch: the shared effect pool ran dry, no more VFX this stage */

/* ---- sound: the game's own effects, triggered by id. Rate limited, and switchable in the mod config. ---- */

static Player* sPl;
static int sSfxLast = -100;

static void play_sfx(u32 id) {
    if (sPl == NULL || recomp_get_config_u32("ability_sfx") != 0 || sTick - sSfxLast < 5) {
        return;
    }
    sSfxLast = sTick;
    AUDIO_PLAY_SFX(id, sPl->sfxSource, 4);
}

/* ---- 2D screen effects (HUD layer): a colour pulse and rings, per ability ---- */

#define COL_PINK 0xFF4FC3
#define COL_CYANF 0x38D6FF
#define COL_VIOLET 0x9B6BFF
#define COL_ORANGE 0xFFA030
#define COL_RED 0xFF4040
#define COL_GOLDF 0xFFD040
#define COL_WHITE 0xFFFFFF

static void screen_fx(int active, int ending) {
    int col;
    if (recomp_get_config_u32("ability_vfx") != 0) {
        return;
    }
    col = od_ability_rgb(active);
    switch (active) {
        case OD_AB_TRUE_LASER:
            if (!ending) {
                od_ui_fx_flash(col, 6);
                od_ui_fx_ring(col, 14, 0);
            }
            break;
        case OD_AB_RAILGUN:
            if (!ending) {
                od_ui_fx_ring(col, 90, 1); /* charge: the ring tightens for the whole 3 s */
            } else {
                od_ui_fx_flash(COL_WHITE, 14);
                od_ui_fx_ring(col, 20, 0);
            }
            break;
        case OD_AB_TESLA_CANNON:
            if (!ending) {
                od_ui_fx_flash(col, 8);
                od_ui_fx_ring(col, 16, 0);
            }
            break;
        case OD_AB_ORBITAL_STRIKE:
            if (!ending) {
                od_ui_fx_ring(col, 60, 1); /* target lock closing in */
            } else {
                od_ui_fx_flash(col, 16);
                od_ui_fx_ring(col, 26, 0);
            }
            break;
        case OD_AB_SWARM_MISSILES:
            if (!ending) {
                od_ui_fx_flash(col, 6);
                od_ui_fx_ring(col, 12, 0);
            }
            break;
        case OD_AB_DEAD_EYE:
            if (!ending) {
                od_ui_fx_ring(col, 40, 1);
            } else {
                od_ui_fx_flash(col, 12);
            }
            break;
        case OD_AB_BOUNTY_HUNTER:
            if (!ending) {
                od_ui_fx_flash(col, 8);
                od_ui_fx_ring(col, 14, 0);
            }
            break;
        default:
            break;
    }
}

/* ---- helpers ---- */

static unsigned int rnd(void) {
    sRng = sRng * 1664525u + 1013904223u;
    return sRng >> 8;
}

static f32 fsqrt(f32 v) {
    union {
        f32 f;
        u32 i;
    } u;
    f32 x;
    if (v <= 0.0f) {
        return 0.0f;
    }
    u.f = v;
    u.i = 0x1FBD1DF5 + (u.i >> 1);
    x = u.f;
    x = 0.5f * (x + v / x);
    x = 0.5f * (x + v / x);
    return x;
}

static void count_free_effects(void) {
    int i;
    sFree = 0;
    for (i = 0; i < 100; i++) {
        if (gEffects[i].obj.status == OBJ_FREE) {
            sFree++;
        }
    }
    sSmoke = 3;
    if (sFree < 10) {
        sVfxOff = 1; /* the game itself is short of effect slots: stop adding to the pile for the rest of the stage */
    }
}

/* every position handed to an effect spawner goes through this: finite and inside the playfield */
static int pos_ok(f32 x, f32 y, f32 z) {
    return x == x && y == y && z == z && x > -30000.0f && x < 30000.0f && y > -30000.0f && y < 30000.0f &&
           z > -200000.0f && z < 200000.0f;
}

static void smoke(f32 x, f32 y, f32 z, f32 scale) {
    if (sVfxOff || sSmoke <= 0 || sFree < 45 || !pos_ok(x, y, z)) {
        return;
    }
    if (scale < 1.0f) {
        scale = 1.0f;
    } else if (scale > 30.0f) {
        scale = 30.0f;
    }
    sSmoke--;
    sFree--;
    Effect_FireSmoke1_Spawn4(x, y, z, scale);
}

/* every visual goes through here: bounded per tick, and never when the shared effect pool is getting full */
static void spark(f32 x, f32 y, f32 z, f32 scale) {
    if (sVfxOff || sBudget <= 0 || sFree < 35 || !pos_ok(x, y, z)) {
        return;
    }
    sBudget--;
    sFree--;
    Effect_Sparkle_Spawn(x, y, z, scale);
}

static int is_target(const Actor* a) {
    if (a->obj.status != OBJ_ACTIVE || a->info.targetOffset == 0.0f) {
        return 0;
    }
    if (a->obj.id == OBJ_ACTOR_ALLRANGE && a->aiType < AI360_ENEMY) {
        return 0; /* the team and Star Wolf rivals' friendly slots */
    }
    if (a->obj.id == OBJ_ACTOR_EVENT &&
        (a->eventType == EVID_TEAMMATE || (a->iwork[EVA_TEAM_ID] >= TEAM_ID_FALCO && a->iwork[EVA_TEAM_ID] <= TEAM_ID_BILL))) {
        return 0;
    }
    return 1;
}

/* damage delivered exactly like a player laser hit, so the actor's own handler does the rest */
static void hurt(Actor* a, int damage) {
    if (a->timer_0C2 != 0) {
        return;
    }
    a->dmgType = DMG_BEAM;
    a->dmgPart = 0;
    a->timer_0C2 = 2;
    a->damage = damage;
    a->dmgSource = 1;
    a->hitPos.x = a->obj.pos.x;
    a->hitPos.y = a->obj.pos.y;
    a->hitPos.z = a->obj.pos.z;
}

typedef struct {
    f32 ox, oy, oz;
    f32 dx, dy, dz;
} Ray;

static void make_ray(const Player* pl, Ray* r) {
    f32 a = (pl->yRot_114 + pl->rot.y + 180.0f) * M_DTOR;
    f32 p = pl->rot.x * M_DTOR;
    f32 cp = __cosf(p);
    r->ox = pl->pos.x;
    r->oy = pl->pos.y;
    r->oz = pl->trueZpos;
    r->dx = cp * __sinf(a);
    r->dy = __sinf(p);
    r->dz = cp * __cosf(a);
}

/* is the point inside the beam? t is the distance along it */
static int in_ray(const Ray* r, f32 x, f32 y, f32 z, f32 radius, f32 length, f32* t) {
    f32 vx = x - r->ox;
    f32 vy = y - r->oy;
    f32 vz = z - r->oz;
    f32 d = vx * r->dx + vy * r->dy + vz * r->dz;
    f32 perp2;
    if (d < 0.0f || d > length) {
        return 0;
    }
    perp2 = vx * vx + vy * vy + vz * vz - d * d;
    if (perp2 > radius * radius) {
        return 0;
    }
    if (t != NULL) {
        *t = d;
    }
    return 1;
}

static int nearest_target(const Ray* ray, f32 maxDist2, int skip, int ahead) {
    int i;
    int best = -1;
    f32 bestD = maxDist2;
    for (i = 0; i < MAX_ACTORS; i++) {
        const Actor* a = &gActors[i];
        f32 vx, vy, vz, d2;
        if (i == skip || !is_target(a)) {
            continue;
        }
        vx = a->obj.pos.x - ray->ox;
        vy = a->obj.pos.y - ray->oy;
        vz = a->obj.pos.z - ray->oz;
        if (ahead && (vx * ray->dx + vy * ray->dy + vz * ray->dz) <= 0.0f) {
            continue;
        }
        d2 = vx * vx + vy * vy + vz * vz;
        if (d2 < bestD) {
            bestD = d2;
            best = i;
        }
    }
    return best;
}

static void glow(f32 x, f32 y, f32 z, f32 scale);

/* ---- abilities ---- */

static void true_laser(const Ray* ray) {
    int i;
    f32 t;
    for (i = 0; i < MAX_ACTORS; i++) {
        Actor* a = &gActors[i];
        if (is_target(a) && in_ray(ray, a->obj.pos.x, a->obj.pos.y + a->info.targetOffset * 0.5f, a->obj.pos.z, 150.0f, 6000.0f, &t)) {
            hurt(a, 10);
            if ((sTick & 7) == 0) {
                od_pop(&gOdRun, OD_POP_PIERCE, 0);
            }
            spark(a->obj.pos.x, a->obj.pos.y, a->obj.pos.z, 5.0f);
            if ((sTick & 3) == 0) {
                smoke(a->obj.pos.x, a->obj.pos.y, a->obj.pos.z, 5.0f);
            }
        }
    }
    /* the beam itself: a few sparks per tick at random distances along its length, which reads as a solid shimmering line */
    sBudget = 7;
    for (i = 0; i < 3; i++) {
        /* dense near the nose, so the beam looks bright and thin at its source */
        f32 d = 60.0f + (f32) (rnd() % 12) * 40.0f;
        spark(ray->ox + ray->dx * d, ray->oy + ray->dy * d, ray->oz + ray->dz * d, 2.0f);
    }
    for (i = 0; i < 4; i++) {
        f32 d = 500.0f + (f32) (rnd() % 50) * 70.0f;
        spark(ray->ox + ray->dx * d, ray->oy + ray->dy * d, ray->oz + ray->dz * d, 3.0f);
    }
}

static void railgun_charge(const Ray* ray) {
    /* energy gathering at the nose */
    f32 d = 40.0f + (f32) (rnd() % 80);
    spark(ray->ox + ray->dx * d, ray->oy + ray->dy * d, ray->oz + ray->dz * d, 4.0f);
}

static void railgun_fire(const Ray* ray) {
    int i;
    f32 t;
    for (i = 0; i < MAX_ACTORS; i++) {
        Actor* a = &gActors[i];
        if (is_target(a) && in_ray(ray, a->obj.pos.x, a->obj.pos.y + a->info.targetOffset * 0.5f, a->obj.pos.z, 170.0f, 9000.0f, &t)) {
            a->timer_0C2 = 0;
            hurt(a, 100);
            sBudget = 4;
            glow(a->obj.pos.x, a->obj.pos.y, a->obj.pos.z, 45.0f);
            spark(a->obj.pos.x, a->obj.pos.y, a->obj.pos.z, 8.0f);
        }
    }
    sBudget = 22;
    glow(ray->ox + ray->dx * 120.0f, ray->oy + ray->dy * 120.0f, ray->oz + ray->dz * 120.0f, 30.0f);
    for (i = 0; i < 22; i++) {
        f32 d = 80.0f + (f32) i * 150.0f;
        spark(ray->ox + ray->dx * d, ray->oy + ray->dy * d, ray->oz + ray->dz * d, 6.0f);
        if ((i % 5) == 2) {
            smoke(ray->ox + ray->dx * d, ray->oy + ray->dy * d, ray->oz + ray->dz * d, 5.0f);
        }
    }
}

static void launch_missile(const Ray* ray) {
    int i;
    int tgt;
    for (i = 0; i < MAX_MISSILES; i++) {
        if (!sMissiles[i].live) {
            break;
        }
    }
    if (i == MAX_MISSILES) {
        return;
    }
    tgt = nearest_target(ray, 4500.0f * 4500.0f, -1, 1);
    if (tgt < 0) {
        return;
    }
    sMissiles[i].live = 1;
    sMissiles[i].life = 150;
    sMissiles[i].target = tgt;
    sMissiles[i].targetId = gActors[tgt].obj.id;
    sMissiles[i].x = ray->ox + (f32) ((int) (rnd() % 3) - 1) * 60.0f;
    sMissiles[i].y = ray->oy;
    sMissiles[i].z = ray->oz;
    /* leave the nose sideways so the turn toward the target is visible */
    sMissiles[i].vx = (f32) ((int) (rnd() % 3) - 1) * 50.0f;
    sMissiles[i].vy = 20.0f;
    sMissiles[i].vz = ray->dz * 40.0f;
}

static void update_missiles(const Ray* ray) {
    int i;
    for (i = 0; i < MAX_MISSILES; i++) {
        Missile* m = &sMissiles[i];
        Actor* a;
        f32 tx, ty, tz, dx, dy, dz, d2, d, inv, speed;
        if (!m->live) {
            continue;
        }
        m->life--;
        a = &gActors[m->target];
        if (!is_target(a) || a->obj.id != m->targetId) {
            m->target = nearest_target(ray, 4500.0f * 4500.0f, -1, 0);
            if (m->target < 0) {
                m->live = 0;
                continue;
            }
            m->targetId = gActors[m->target].obj.id;
            a = &gActors[m->target];
        }
        tx = a->obj.pos.x;
        ty = a->obj.pos.y + a->info.targetOffset * 0.5f;
        tz = a->obj.pos.z;
        dx = tx - m->x;
        dy = ty - m->y;
        dz = tz - m->z;
        d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < 110.0f * 110.0f) {
            a->timer_0C2 = 0;
            hurt(a, 40);
            sBudget = 4;
            glow(m->x, m->y, m->z, 35.0f);
            smoke(m->x, m->y, m->z, 12.0f);
            spark(m->x, m->y, m->z, 7.0f);
            m->live = 0;
            continue;
        }
        d = fsqrt(d2);
        inv = 1.0f / d;
        speed = 95.0f;
        /* steer: blend the current velocity toward the target direction, so the missile visibly curves */
        m->vx += (dx * inv * speed - m->vx) * 0.18f;
        m->vy += (dy * inv * speed - m->vy) * 0.18f;
        m->vz += (dz * inv * speed - m->vz) * 0.18f;
        m->x += m->vx;
        m->y += m->vy;
        m->z += m->vz;
        spark(m->x, m->y, m->z, 3.5f); /* bright head */
        if (((sTick + i) & 1) == 0) {
            smoke(m->x - m->vx * 0.8f, m->y - m->vy * 0.8f, m->z - m->vz * 0.8f, 3.0f); /* exhaust trail */
        }
        if (m->life <= 0) {
            m->live = 0;
        }
    }
}

static void tesla_tick(int newKills) {
    int i;
    int chains = 0;
    Ray none;
    (void) none;
    for (i = 0; i < MAX_ACTORS; i++) {
        Actor* a = &gActors[i];
        int now = is_target(a);
        if (sWas[i] && !now && newKills > 0 && chains < 2) {
            /* an enemy just died: arc to the closest other enemy */
            f32 bx = sLastX[i], by = sLastY[i], bz = sLastZ[i];
            int j, best = -1;
            f32 bestD = 1300.0f * 1300.0f;
            for (j = 0; j < MAX_ACTORS; j++) {
                const Actor* o = &gActors[j];
                f32 vx, vy, vz, d2;
                if (j == i || !is_target(o)) {
                    continue;
                }
                vx = o->obj.pos.x - bx;
                vy = o->obj.pos.y - by;
                vz = o->obj.pos.z - bz;
                d2 = vx * vx + vy * vy + vz * vz;
                if (d2 < bestD) {
                    bestD = d2;
                    best = j;
                }
            }
            if (best >= 0) {
                Actor* t = &gActors[best];
                t->timer_0C2 = 0;
                hurt(t, 30);
                sBudget = 12;
                {
                    /* a jagged arc: every point is knocked off the straight line by a random amount */
                    int q;
                    for (q = 1; q < 9; q++) {
                        f32 u = (f32) q / 9.0f;
                        spark(bx + (t->obj.pos.x - bx) * u + (f32) ((int) (rnd() % 121) - 60),
                              by + (t->obj.pos.y - by) * u + (f32) ((int) (rnd() % 121) - 60),
                              bz + (t->obj.pos.z - bz) * u + (f32) ((int) (rnd() % 121) - 60), 3.0f);
                    }
                    glow(t->obj.pos.x, t->obj.pos.y, t->obj.pos.z, 28.0f);
                    od_pop(&gOdRun, OD_POP_CHAIN, 0);
                }
                spark(t->obj.pos.x, t->obj.pos.y, t->obj.pos.z, 7.0f);
                chains++;
            }
        }
        sWas[i] = (u8) now;
        if (now) {
            sLastX[i] = a->obj.pos.x;
            sLastY[i] = a->obj.pos.y;
            sLastZ[i] = a->obj.pos.z;
        }
    }
}

/* Orbital Strike. The Arwing flies several hundred units per second, so a fixed world point is behind the camera
 * long before the strike lands. Each strike point therefore FOLLOWS its target actor; when the target is gone the
 * point falls back to a spot ahead of the Arwing, recomputed every tick. */
static int sStrikeIdx[3];
static int sStrikeId[3];
static f32 sAheadDist;

static void glow(f32 x, f32 y, f32 z, f32 scale) {
    if (!sVfxOff && sBudget > 0 && sFree >= 35 && pos_ok(x, y, z)) {
        sBudget--;
        sFree--;
        Effect_Effect384_Spawn(x, y, z, scale, 6);
    }
}

static void orbital_update_points(const Ray* ray) {
    int k;
    for (k = 0; k < sStrikeCount; k++) {
        int idx = sStrikeIdx[k];
        if (idx >= 0) {
            const Actor* a = &gActors[idx];
            if (is_target(a) && a->obj.id == sStrikeId[k]) {
                sStrikeX[k] = a->obj.pos.x;
                sStrikeY[k] = a->obj.pos.y;
                sStrikeZ[k] = a->obj.pos.z;
                continue;
            }
            sStrikeIdx[k] = -1; /* target destroyed or gone: keep striking the area where it was, ahead of the ship */
        }
        sStrikeX[k] = ray->ox + ray->dx * sAheadDist + (f32) (k - 1) * 450.0f;
        sStrikeY[k] = ray->oy + ray->dy * sAheadDist;
        sStrikeZ[k] = ray->oz + ray->dz * sAheadDist;
    }
}

static void orbital_begin(const Ray* ray) {
    int k, j;
    int used[3] = { -1, -1, -1 };
    sStrikeCount = 0;
    sAheadDist = 1800.0f;
    for (k = 0; k < 3; k++) {
        int i, best = -1;
        f32 bestD = 6000.0f * 6000.0f;
        for (i = 0; i < MAX_ACTORS; i++) {
            const Actor* a = &gActors[i];
            f32 vx, vy, vz, d2;
            int dup = 0;
            if (!is_target(a)) {
                continue;
            }
            for (j = 0; j < k; j++) {
                dup |= (used[j] == i);
            }
            vx = a->obj.pos.x - ray->ox;
            vy = a->obj.pos.y - ray->oy;
            vz = a->obj.pos.z - ray->oz;
            if (dup || (vx * ray->dx + vy * ray->dy + vz * ray->dz) <= 0.0f) {
                continue;
            }
            d2 = vx * vx + vy * vy + vz * vz;
            if (d2 < bestD) {
                bestD = d2;
                best = i;
            }
        }
        if (best < 0) {
            break;
        }
        used[k] = best;
        sStrikeIdx[k] = best;
        sStrikeId[k] = gActors[best].obj.id;
        sStrikeCount++;
    }
    if (sStrikeCount == 0) {
        sStrikeIdx[0] = -1;
        sStrikeCount = 1;
    }
    orbital_update_points(ray);
}

static void orbital_charge(const Ray* ray) {
    int k;
    orbital_update_points(ray);
    for (k = 0; k < sStrikeCount; k++) {
        /* targeting beacon: a column of sparks above the mark and a tightening ring */
        f32 h = 120.0f + (f32) (rnd() % 8) * 110.0f;
        f32 ang = (f32) (rnd() % 12) * 0.5236f;
        spark(sStrikeX[k], sStrikeY[k] + h, sStrikeZ[k], 4.0f);
        spark(sStrikeX[k] + __cosf(ang) * 650.0f, sStrikeY[k], sStrikeZ[k] + __sinf(ang) * 650.0f, 3.5f);
    }
}

static void orbital_strike(const Ray* ray) {
    int k, i, h;
    orbital_update_points(ray);
    for (k = 0; k < sStrikeCount; k++) {
        for (i = 0; i < MAX_ACTORS; i++) {
            Actor* a = &gActors[i];
            f32 vx, vy, vz;
            if (!is_target(a)) {
                continue;
            }
            vx = a->obj.pos.x - sStrikeX[k];
            vy = a->obj.pos.y - sStrikeY[k];
            vz = a->obj.pos.z - sStrikeZ[k];
            if (vx * vx + vy * vy + vz * vz < 750.0f * 750.0f) {
                a->timer_0C2 = 0;
                hurt(a, 100);
                glow(a->obj.pos.x, a->obj.pos.y, a->obj.pos.z, 45.0f);
            }
        }
        sBudget = 26;
        glow(sStrikeX[k], sStrikeY[k], sStrikeZ[k], 70.0f);
        smoke(sStrikeX[k], sStrikeY[k], sStrikeZ[k], 22.0f);
        smoke(sStrikeX[k], sStrikeY[k] + 250.0f, sStrikeZ[k], 16.0f);
        for (h = 0; h < 8; h++) {
            spark(sStrikeX[k], sStrikeY[k] + 80.0f + (f32) h * 130.0f, sStrikeZ[k], 7.0f);
        }
        for (h = 0; h < 12; h++) {
            f32 ang = (f32) h * 0.5236f; /* 30 degrees */
            spark(sStrikeX[k] + __cosf(ang) * 750.0f, sStrikeY[k], sStrikeZ[k] + __sinf(ang) * 750.0f, 5.0f);
        }
    }
    sStrikeCount = 0;
}

/* ---- marks (Dead Eye / Bounty Hunter) ---- */

static void marks_clear(void) {
    sMarkCount = 0;
    sReleaseTimer = 0;
    sBountyIdx = -1;
    gOdRun.live.abWorld = 0;
}

static void dead_eye_begin(const Ray* ray) {
    int k;
    sMarkCount = 0;
    for (k = 0; k < MAX_MARKS; k++) {
        int best = -1;
        f32 bestD = 5000.0f * 5000.0f;
        int i;
        for (i = 0; i < MAX_ACTORS; i++) {
            const Actor* a = &gActors[i];
            f32 vx, vy, vz, d2;
            int taken = 0, m;
            if (!is_target(a)) {
                continue;
            }
            for (m = 0; m < sMarkCount; m++) {
                if (sMarkIdx[m] == i) {
                    taken = 1;
                }
            }
            if (taken) {
                continue;
            }
            vx = a->obj.pos.x - ray->ox;
            vy = a->obj.pos.y - ray->oy;
            vz = a->obj.pos.z - ray->oz;
            if ((vx * ray->dx + vy * ray->dy + vz * ray->dz) <= 0.0f) {
                continue;
            }
            d2 = vx * vx + vy * vy + vz * vz;
            if (d2 < bestD) {
                bestD = d2;
                best = i;
            }
        }
        if (best < 0) {
            break;
        }
        sMarkIdx[sMarkCount] = best;
        sMarkId[sMarkCount] = gActors[best].obj.id;
        sMarkCount++;
    }
}

static void bounty_begin(const Ray* ray) {
    int i, n = 0, pick;
    int cand[MAX_ACTORS];
    for (i = 0; i < MAX_ACTORS; i++) {
        const Actor* a = &gActors[i];
        f32 vx = a->obj.pos.x - ray->ox, vy = a->obj.pos.y - ray->oy, vz = a->obj.pos.z - ray->oz;
        if (is_target(a) && (vx * ray->dx + vy * ray->dy + vz * ray->dz) > 0.0f && (vx * vx + vy * vy + vz * vz) < 5000.0f * 5000.0f) {
            cand[n++] = i;
        }
    }
    if (n == 0) {
        sBountyIdx = -1;
        gOdRun.live.abWorld = 0;
        return;
    }
    pick = cand[rnd() % (unsigned int) n];
    sBountyIdx = pick;
    sBountyId = gActors[pick].obj.id;
    gOdRun.live.abWorld = 1;
}

static void marks_tick(int newKills, int showMarks) {
    int m;
    for (m = 0; m < sMarkCount; m++) {
        const Actor* a = &gActors[sMarkIdx[m]];
        if (!is_target(a) || a->obj.id != sMarkId[m]) {
            if (newKills > 0) {
                od_marked_kill(&gOdRun);
            }
            sMarkIdx[m] = sMarkIdx[sMarkCount - 1];
            sMarkId[m] = sMarkId[sMarkCount - 1];
            sMarkCount--;
            m--;
            continue;
        }
        if (showMarks && (sTick & 3) == m) {
            /* a pair of sparks above the target reads as a clear "marked" indicator */
            spark(a->obj.pos.x, a->obj.pos.y + a->info.targetOffset + 120.0f, a->obj.pos.z, 6.0f);
            spark(a->obj.pos.x, a->obj.pos.y + a->info.targetOffset + 200.0f, a->obj.pos.z, 4.0f);
        }
    }
}

static void bounty_tick(const Ray* ray, int newKills) {
    if (sBountyIdx < 0) {
        return;
    }
    {
        Actor* a = &gActors[sBountyIdx];
        if (!is_target(a) || a->obj.id != sBountyId) {
            if (newKills > 0) {
                od_marked_kill(&gOdRun);
                sBountyIdx = -1;
                return;
            }
            /* it left the field: pick another bounty */
            bounty_begin(ray);
            return;
        }
        a->lockOnTimers[0] = 2; /* the game's own lock-on reticle follows the target */
        if ((sTick % 5) == 0) {
            spark(a->obj.pos.x, a->obj.pos.y + a->info.targetOffset + 150.0f, a->obj.pos.z, 7.0f);
        }
    }
}

/* ---- entry points ---- */

void od_world_reset(void) {
    int i;
    for (i = 0; i < MAX_MISSILES; i++) {
        sMissiles[i].live = 0;
    }
    for (i = 0; i < MAX_ACTORS; i++) {
        sWas[i] = 0;
    }
    sMarkCount = 0;
    sReleaseTimer = 0;
    sBountyIdx = -1;
    sStrikeCount = 0;
    sVfxOff = 0;
    sPl = NULL;
    sSfxLast = -100;
    sPrevActive = 0;
    sPrevLeft = 0;
    sTick = 0;
}

void od_world_tick(Player* pl, int newKills) {
    const OdRun* r = &gOdRun;
    int active = r->active;
    int left = r->live.abLeft;
    int started = active != 0 && active == sPrevActive && left > 0 && sPrevLeft <= 0;
    int ended = active != 0 && active == sPrevActive && left <= 0 && sPrevLeft > 0;
    Ray ray;

    sPrevActive = active;
    sPrevLeft = left;
    sTick++;

    if (recomp_get_config_u32("ability_world") != 0 || gGameState != GSTATE_PLAY || gPlayState != PLAY_UPDATE ||
        pl->state != PLAYERSTATE_ACTIVE) {
        return;
    }
    if (!(pl->pos.x > -30000.0f && pl->pos.x < 30000.0f && pl->pos.y > -30000.0f && pl->pos.y < 30000.0f)) {
        return;
    }

    sPl = pl;
    count_free_effects();
    sBudget = 6;
    make_ray(pl, &ray);

    if (started || ended) {
        screen_fx(active, ended);
        recomp_printf("[Overdrive] world ability %d %s (stage %d)\n", active, started ? "start" : "end", (int) gCurrentLevel);
    }
    if (active == OD_AB_DEAD_EYE && left > 0 && sMarkCount != sLastPopMarks) {
        sLastPopMarks = sMarkCount;
        gOdRun.live.abMarks = sMarkCount;
        od_pop(&gOdRun, OD_POP_MARKS, sMarkCount);
    } else if (active != OD_AB_DEAD_EYE || left <= 0) {
        sLastPopMarks = -1;
        gOdRun.live.abMarks = 0;
    }
    if (started) {
        switch (active) {
            case OD_AB_TRUE_LASER:
            case OD_AB_RAILGUN:
                play_sfx(NA_SE_LOCK_ON_LASER);
                break;
            case OD_AB_TESLA_CANNON:
            case OD_AB_ORBITAL_STRIKE:
            case OD_AB_DEAD_EYE:
            case OD_AB_BOUNTY_HUNTER:
                play_sfx(NA_SE_LOCK_ON);
                break;
            default:
                break;
        }
        sBudget = 4;
        switch (active) {
            case OD_AB_DEAD_EYE:
                dead_eye_begin(&ray);
                break;
            case OD_AB_BOUNTY_HUNTER:
                bounty_begin(&ray);
                break;
            case OD_AB_ORBITAL_STRIKE:
                orbital_begin(&ray);
                break;
            case OD_AB_TESLA_CANNON: {
                int i;
                for (i = 0; i < MAX_ACTORS; i++) {
                    sWas[i] = (u8) is_target(&gActors[i]);
                    sLastX[i] = gActors[i].obj.pos.x;
                    sLastY[i] = gActors[i].obj.pos.y;
                    sLastZ[i] = gActors[i].obj.pos.z;
                }
                break;
            }
            default:
                break;
        }
        sBudget = 6;
    }

    if (left > 0) {
        switch (active) {
            case OD_AB_TRUE_LASER:
                true_laser(&ray);
                break;
            case OD_AB_RAILGUN:
                railgun_charge(&ray);
                break;
            case OD_AB_SWARM_MISSILES:
                if ((left % 24) == 0) {
                    play_sfx(NA_SE_ARWING_SHOT_F);
                    launch_missile(&ray);
                }
                break;
            case OD_AB_TESLA_CANNON:
                tesla_tick(newKills);
                {
                    /* crackling around the Arwing while the coil is live, so the active state is obvious */
                    f32 ang = (f32) (rnd() % 12) * 0.5236f;
                    sBudget = 2;
                    spark(ray.ox + __cosf(ang) * 110.0f, ray.oy + __sinf(ang) * 110.0f, ray.oz, 3.0f);
                }
                break;
            case OD_AB_ORBITAL_STRIKE:
                orbital_charge(&ray);
                break;
            case OD_AB_DEAD_EYE:
                marks_tick(newKills, 1);
                break;
            case OD_AB_BOUNTY_HUNTER:
                bounty_tick(&ray, newKills);
                break;
            default:
                break;
        }
    }
    if (ended) {
        sBudget = 24;
        if (active == OD_AB_RAILGUN) {
            play_sfx(NA_SE_EN_EXPLOSION_M);
            railgun_fire(&ray);
        } else if (active == OD_AB_ORBITAL_STRIKE) {
            play_sfx(NA_SE_EN_EXPLOSION_M);
            orbital_strike(&ray);
        } else if (active == OD_AB_DEAD_EYE) {
            int m;
            for (m = 0; m < sMarkCount; m++) {
                Actor* a = &gActors[sMarkIdx[m]];
                if (is_target(a) && a->obj.id == sMarkId[m]) {
                    a->timer_0C2 = 0;
                    hurt(a, 100);
                    spark(a->obj.pos.x, a->obj.pos.y, a->obj.pos.z, 8.0f);
                }
            }
            sReleaseTimer = 30; /* keep crediting the volley's kills for a moment */
        } else if (active == OD_AB_BOUNTY_HUNTER) {
            sBountyIdx = -1;
            gOdRun.live.abWorld = 0;
        }
    }
    if (sReleaseTimer > 0) {
        sReleaseTimer--;
        marks_tick(newKills, 0);
        if (sReleaseTimer == 0) {
            sMarkCount = 0;
        }
    }
    if (active == OD_AB_SWARM_MISSILES || sMissiles[0].live || sMissiles[1].live || sMissiles[2].live ||
        sMissiles[3].live || sMissiles[4].live || sMissiles[5].live) {
        sBudget = 6;
        update_missiles(&ray);
    }
    if (active != OD_AB_DEAD_EYE && active != OD_AB_BOUNTY_HUNTER && sReleaseTimer == 0) {
        marks_clear();
    }
}
