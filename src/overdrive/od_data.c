#include "od.h"

/* ---------------------------------------------------------------------------------------------------------------
 * Item tables. Effects live in od_run.c; the descriptions here must match them.
 * ------------------------------------------------------------------------------------------------------------- */

static const OdEquipDef sEquipDefs[OD_EQ_COUNT] = {
    { OD_EQ_NONE, "Empty", "---", "Nothing equipped.", OD_RARITY_COMMON, OD_SLOT_LASER, 1, 1 },
    { OD_EQ_BASIC_LASER, "Standard Cannon", "STD", "+2 chips per kill, per level.", OD_RARITY_COMMON, OD_SLOT_LASER, 5, 1 },
    { OD_EQ_TWIN_LENS, "Twin Lens Array", "TWN", "Twin lasers. +4 chips per kill, per level.", OD_RARITY_UNCOMMON,
      OD_SLOT_LASER, 5, 1 },
    { OD_EQ_HYPER_CORE, "Hyper Core", "HYP", "Hyper lasers. +6 chips per kill, per level.", OD_RARITY_RARE, OD_SLOT_LASER,
      4, 0 },
    { OD_EQ_ARC_CANNON, "Arc Cannon", "ARC", "Twin lasers. Every 5th kill adds +25 chips, per level.", OD_RARITY_RARE,
      OD_SLOT_LASER, 4, 0 },
    { OD_EQ_BOMB_RACK, "Bomb Rack", "RCK", "Start each stage with 2 bombs, +1 per level.", OD_RARITY_COMMON, OD_SLOT_BOMB,
      5, 1 },
    { OD_EQ_CLUSTER_BOMB, "Cluster Bomb", "CLB", "Like Bomb Rack. Bomb kills add +3 chips, per level.", OD_RARITY_RARE,
      OD_SLOT_BOMB, 4, 0 },
    { OD_EQ_STOCK_HULL, "Stock Hull", "STK", "No bonus.", OD_RARITY_COMMON, OD_SLOT_HULL, 5, 1 },
    { OD_EQ_ABLATIVE_HULL, "Ablative Hull", "ABL", "Absorbs the first hit of each stage, +1 hit per level.",
      OD_RARITY_COMMON, OD_SLOT_HULL, 3, 1 },
    { OD_EQ_REACTIVE_PLATING, "Reactive Plating", "RPL", "Each hit you take adds +1.0 Mult this blind, per level.",
      OD_RARITY_UNCOMMON, OD_SLOT_HULL, 4, 1 },
    { OD_EQ_STOCK_ENGINE, "Stock Thrusters", "THR", "No bonus.", OD_RARITY_COMMON, OD_SLOT_ENGINE, 5, 1 },
    { OD_EQ_AFTERBURNER, "Afterburner Core", "AFT", "+1 chip per kill, per level, for every 10 s survived this stage.",
      OD_RARITY_RARE, OD_SLOT_ENGINE, 4, 0 },
};

static const OdPassiveDef sPassiveDefs[OD_PS_COUNT] = {
    { OD_PS_NONE, "Empty", "--", "Nothing equipped.", OD_RARITY_COMMON, 1 },
    { OD_PS_HOT_STREAK, "Hot Streak", "HS", "x1.5 Mult while your combo is 10 or higher.", OD_RARITY_UNCOMMON, 1 },
    { OD_PS_THERMAL_CHARGE, "Thermal Charge", "TC", "Bomb kills add +0.5 Mult for the rest of the blind.", OD_RARITY_RARE,
      0 },
    { OD_PS_SCRAP_MAGNET, "Scrap Magnet", "SM", "Every 20 kills pays 1 credit.", OD_RARITY_COMMON, 1 },
    { OD_PS_ACE_PILOT, "Ace Pilot", "AP", "+3 chips per kill until you take a hit.", OD_RARITY_UNCOMMON, 1 },
    { OD_PS_OVERDRIVE_CORE, "Overdrive Core", "OC", "x2 Mult if you have not been hit for 10 seconds.",
      OD_RARITY_LEGENDARY, 0 },
    { OD_PS_SALVAGE_CONTRACT, "Salvage Contract", "SC", "+2 credits after every cleared blind.", OD_RARITY_COMMON, 1 },
    { OD_PS_BANKED, "Banked", "BK", "+1 chip per kill for every 10 credits you hold.", OD_RARITY_UNCOMMON, 0 },
    { OD_PS_OVERFLOW_VALVE, "Overflow Valve", "OV", "Doubles the credits earned from score over the target.",
      OD_RARITY_RARE, 0 },
    { OD_PS_LUCKY_STAR, "Lucky Star", "LS", "1 in 5 kills has its chips doubled.", OD_RARITY_COMMON, 1 },
    { OD_PS_STEADY_AIM, "Steady Aim", "SA", "Your combo timer lasts 1.5 seconds longer.", OD_RARITY_UNCOMMON, 0 },
};

const OdEquipDef* od_equip_def(int id) {
    if (id < 0 || id >= OD_EQ_COUNT) {
        id = OD_EQ_NONE;
    }
    return &sEquipDefs[id];
}

const OdPassiveDef* od_passive_def(int id) {
    if (id < 0 || id >= OD_PS_COUNT) {
        id = OD_PS_NONE;
    }
    return &sPassiveDefs[id];
}

const char* od_rarity_name(int rarity) {
    static const char* const names[OD_RARITY_COUNT] = { "COMMON", "UNCOMMON", "RARE", "LEGENDARY" };
    if (rarity < 0 || rarity >= OD_RARITY_COUNT) {
        return "COMMON";
    }
    return names[rarity];
}

int od_rarity_base_price(int rarity) {
    static const int prices[OD_RARITY_COUNT] = { 4, 6, 9, 14 };
    if (rarity < 0 || rarity >= OD_RARITY_COUNT) {
        return prices[0];
    }
    return prices[rarity];
}

/* ---------------------------------------------------------------------------------------------------------------
 * Stage pool: Arwing-only levels, listed by the game's LevelId value. od_game.c static-asserts these against the
 * decomp's enum so a decomp update cannot silently shift them.
 * ------------------------------------------------------------------------------------------------------------- */

typedef struct {
    int level;
    const char* name;
} OdStageEntry;

static const OdStageEntry sStagePool[] = {
    { 0, "Corneria" }, { 1, "Meteo" },  { 5, "Sector Y" }, { 14, "Fortuna" }, { 16, "Katina" }, { 2, "Sector X" },
    { 7, "Solar" },    { 8, "Zoness" }, { 17, "Bolse" },   { 18, "Sector Z" }, { 3, "Area 6" },  { 6, "Venom" },
};

int od_pool_size(void) {
    return (int) (sizeof(sStagePool) / sizeof(sStagePool[0]));
}

int od_pool_stage(int index) {
    if (index < 0 || index >= od_pool_size()) {
        index = 0;
    }
    return sStagePool[index].level;
}

const char* od_stage_name(int level) {
    int i;
    for (i = 0; i < od_pool_size(); i++) {
        if (sStagePool[i].level == level) {
            return sStagePool[i].name;
        }
    }
    return "Unknown";
}

const char* od_boss_cond_name(int cond) {
    switch (cond) {
        case OD_BOSS_NO_BOMBS:
            return "NO BOMBS";
        case OD_BOSS_FRAIL_COMBO:
            return "FRAIL COMBO";
        case OD_BOSS_TOUGH_TARGET:
            return "TOUGH TARGET";
        case OD_BOSS_SINGLE_LASER:
            return "SINGLE LASER";
        case OD_BOSS_TAXMAN:
            return "TAXMAN";
        default:
            return "NONE";
    }
}

const char* od_boss_cond_desc(int cond) {
    switch (cond) {
        case OD_BOSS_NO_BOMBS:
            return "Bombs are disabled for this stage.";
        case OD_BOSS_FRAIL_COMBO:
            return "Your combo timer is cut in half.";
        case OD_BOSS_TOUGH_TARGET:
            return "The score target is 25% higher.";
        case OD_BOSS_SINGLE_LASER:
            return "Lasers are forced to single shot.";
        case OD_BOSS_TAXMAN:
            return "Lose 3 credits when the blind starts.";
        default:
            return "No special condition.";
    }
}

/* Permanent unlocks: items that do not start unlocked appear in shops once a run has reached this ante. */
int od_equip_unlock_ante(int id) {
    switch (id) {
        case OD_EQ_CLUSTER_BOMB:
            return 2;
        case OD_EQ_HYPER_CORE:
            return 3;
        case OD_EQ_ARC_CANNON:
            return 4;
        case OD_EQ_AFTERBURNER:
            return 5;
        default:
            return 0;
    }
}

int od_passive_unlock_ante(int id) {
    switch (id) {
        case OD_PS_BANKED:
            return 2;
        case OD_PS_THERMAL_CHARGE:
        case OD_PS_STEADY_AIM:
            return 3;
        case OD_PS_OVERFLOW_VALVE:
            return 4;
        case OD_PS_OVERDRIVE_CORE:
            return 6;
        default:
            return 0;
    }
}
