#include "od.h"

/* ---------------------------------------------------------------------------------------------------------------
 * Item tables. Effects live in od_run.c; the descriptions here must match them.
 * ------------------------------------------------------------------------------------------------------------- */

static const OdEquipDef sEquipDefs[OD_EQ_COUNT] = {
    { OD_EQ_NONE, "Empty", "---", "Nothing equipped.", OD_RARITY_COMMON, OD_SLOT_LASER, 1 },
    { OD_EQ_BASIC_LASER, "Standard Cannon", "STD", "+2 chips per kill, per level.", OD_RARITY_COMMON, OD_SLOT_LASER, 5 },
    { OD_EQ_TWIN_LENS, "Twin Lens Array", "TWN", "Twin lasers. +4 chips per kill, per level.", OD_RARITY_UNCOMMON,
      OD_SLOT_LASER, 5 },
    { OD_EQ_HYPER_CORE, "Hyper Core", "HYP", "Hyper lasers. +6 chips per kill, per level.", OD_RARITY_RARE, OD_SLOT_LASER,
      4 },
    { OD_EQ_ARC_CANNON, "Arc Cannon", "ARC", "Twin lasers. Every 5th kill adds +25 chips, per level.", OD_RARITY_RARE,
      OD_SLOT_LASER, 4 },
    { OD_EQ_BOMB_RACK, "Bomb Rack", "RCK", "Start each stage with 2 bombs, +1 per level.", OD_RARITY_COMMON, OD_SLOT_BOMB,
      5 },
    { OD_EQ_CLUSTER_BOMB, "Cluster Bomb", "CLB", "Like Bomb Rack. Bomb kills add +3 chips, per level.", OD_RARITY_RARE,
      OD_SLOT_BOMB, 4 },
    { OD_EQ_STOCK_HULL, "Stock Hull", "STK", "No bonus.", OD_RARITY_COMMON, OD_SLOT_HULL, 5 },
    { OD_EQ_ABLATIVE_HULL, "Ablative Hull", "ABL", "Absorbs the first hit of each stage, +1 hit per level.",
      OD_RARITY_COMMON, OD_SLOT_HULL, 3 },
    { OD_EQ_REACTIVE_PLATING, "Reactive Plating", "RPL", "Each hit you take adds +1.0 Mult this blind, per level.",
      OD_RARITY_UNCOMMON, OD_SLOT_HULL, 4 },
    { OD_EQ_STOCK_ENGINE, "Stock Thrusters", "THR", "No bonus.", OD_RARITY_COMMON, OD_SLOT_ENGINE, 5 },
    { OD_EQ_AFTERBURNER, "Afterburner Thrusters", "AFT", "+1 chip per kill, per level, for every 10 s survived this stage.",
      OD_RARITY_RARE, OD_SLOT_ENGINE, 4 },
    { OD_EQ_PLASMA_REPEATER, "Plasma Repeater", "PLR", "Twin lasers. Every 4th combo kill fires bonus plasma: +12 chips, per level.",
      OD_RARITY_UNCOMMON, OD_SLOT_LASER, 5 },
    { OD_EQ_RAIL_ACCELERATOR, "Rail Accelerator", "RAL", "Every 10th kill scores double points (+0.5x per extra level).",
      OD_RARITY_UNCOMMON, OD_SLOT_LASER, 4 },
    { OD_EQ_TWIN_NOVA, "Twin Nova Cannons", "NVA", "Twin lasers. Formation kills (2+ in quick succession) add +8 chips, per level.",
      OD_RARITY_RARE, OD_SLOT_LASER, 4 },
    { OD_EQ_ANDROSS_PROTOTYPE, "Andross Prototype", "APR", "Hyper lasers. A scoring blast worth 4 kills (+2 per level) every 25 s (-3 s per level).",
      OD_RARITY_LEGENDARY, OD_SLOT_LASER, 3 },
    { OD_EQ_SEEKER_PAYLOAD, "Seeker Payload", "SKR", "Like Bomb Rack. Bomb kills add +0.3 Mult and 0.5 s of combo time, per level.",
      OD_RARITY_UNCOMMON, OD_SLOT_BOMB, 4 },
    { OD_EQ_EMP_WARHEAD, "EMP Warhead", "EMP", "Like Bomb Rack. After a bomb your combo cannot be broken by damage for 3 s, +1 s per level.",
      OD_RARITY_UNCOMMON, OD_SLOT_BOMB, 4 },
    { OD_EQ_MIRV_LAUNCHER, "MIRV Launcher", "MIR", "Like Bomb Rack. A third of bomb kills trigger a secondary blast worth half a kill, per level.",
      OD_RARITY_RARE, OD_SLOT_BOMB, 4 },
    { OD_EQ_PLANET_BUSTER, "Planet Buster", "PLB", "Like Bomb Rack. Every bomb you use adds +0.5 Mult for the rest of the blind, per level.",
      OD_RARITY_RARE, OD_SLOT_BOMB, 4 },
    { OD_EQ_PHASE_SHIELD, "Phase Shield", "PHS", "Every 3 s without damage adds +0.2 Mult this blind, per level.",
      OD_RARITY_UNCOMMON, OD_SLOT_HULL, 4 },
    { OD_EQ_KINETIC_CONVERTER, "Kinetic Converter", "KIN", "Each hit you take pays a bonus of 40 chips x Mult, per level.",
      OD_RARITY_UNCOMMON, OD_SLOT_HULL, 4 },
    { OD_EQ_REFLECTIVE_ARMOR, "Reflective Armor", "RFL", "Every 8 s, hits taken are reflected as a burst worth 1 kill per hit (max 10), per level.",
      OD_RARITY_RARE, OD_SLOT_HULL, 3 },
    { OD_EQ_BIO_ARMOR, "Andross Bio-Armor", "BIO", "Every 10th combo kill restores shield (8, +4 per level).",
      OD_RARITY_RARE, OD_SLOT_HULL, 3 },
    { OD_EQ_VECTOR_THRUSTERS, "Vector Thrusters", "VEC", "Every 2 s spent boosting adds +0.15 Mult this blind, per level.",
      OD_RARITY_UNCOMMON, OD_SLOT_ENGINE, 4 },
    { OD_EQ_WARP_CAPACITOR, "Warp Capacitor", "WRP", "Refills your boost meter every 23 s (-3 s per level).",
      OD_RARITY_UNCOMMON, OD_SLOT_ENGINE, 4 },
    { OD_EQ_TACHYON_DRIVE, "Tachyon Drive", "TCH", "+0.08 Mult per kill since your last hit (max 100 kills), per level.",
      OD_RARITY_RARE, OD_SLOT_ENGINE, 4 },
    { OD_EQ_GREAT_FOX_ENGINE, "Great Fox Experimental Engine", "GFE", "Every 29 s (-3 s per level) Overdrive doubles all kill points for 5 s (+1 s per level).",
      OD_RARITY_LEGENDARY, OD_SLOT_ENGINE, 3 },
    { OD_EQ_BUILT_DIFFERENT, "Built Different", "BLT", "Every 2 s boosting adds +0.2 Mult (per level), +10% per blind cleared. Boost meter drains 33% faster.",
      OD_RARITY_LEGENDARY, OD_SLOT_ENGINE, 3 },
    { OD_EQ_MOMENTUM_BANK, "Momentum Bank", "MOM", "When a combo ends, the next combo starts with 25% (+10% per level) of its Combo Mult.",
      OD_RARITY_UNCOMMON, OD_SLOT_HULL, 3 },
};

static const OdPassiveDef sPassiveDefs[OD_PS_COUNT] = {
    { OD_PS_NONE, "Empty", "--", "Nothing equipped.", OD_RARITY_COMMON },
    { OD_PS_HOT_STREAK, "Hot Streak", "HS", "x1.5 Mult while your combo is 10 or higher.", OD_RARITY_UNCOMMON },
    { OD_PS_THERMAL_CHARGE, "Thermal Charge", "TC", "Bomb kills add +0.5 Mult for the rest of the blind.", OD_RARITY_RARE },
    { OD_PS_SCRAP_MAGNET, "Scrap Magnet", "SM", "Every 20 kills pays 1 credit.", OD_RARITY_COMMON },
    { OD_PS_ACE_PILOT, "Ace Pilot", "AP", "+3 chips per kill until you take a hit.", OD_RARITY_UNCOMMON },
    { OD_PS_OVERDRIVE_CORE, "Overdrive Core", "OC", "x2 Mult if you have not been hit for 10 seconds.",
      OD_RARITY_LEGENDARY },
    { OD_PS_SALVAGE_CONTRACT, "Salvage Contract", "SC", "+2 credits after every cleared blind.", OD_RARITY_COMMON },
    { OD_PS_BANKED, "Banked", "BK", "+1 chip per kill for every 10 credits you hold.", OD_RARITY_UNCOMMON },
    { OD_PS_OVERFLOW_VALVE, "Overflow Valve", "OV", "Doubles the credits earned from score over the target.",
      OD_RARITY_RARE },
    { OD_PS_LUCKY_STAR, "Lucky Star", "LS", "1 in 5 kills has its chips doubled.", OD_RARITY_COMMON },
    { OD_PS_STEADY_AIM, "Steady Aim", "SA", "Your combo timer lasts 1.5 seconds longer.", OD_RARITY_UNCOMMON },
    /* ---- Flight Cards. Mult is shown as the value added to the multiplier (+8 = +8.00). ---- */
    { OD_PS_FALCO_EGO, "Falco's Ego", "FE", "+3 Mult for every other Flight Card you own.", OD_RARITY_COMMON },
    { OD_PS_FORMATION_ACE, "Formation Ace", "FA", "+8 Mult while you are scoring a formation (2+ kills in quick succession).",
      OD_RARITY_COMMON },
    { OD_PS_TRIPLE_THREAT, "Triple Threat", "TT", "+12 Mult when 3 enemies fall to one attack.", OD_RARITY_COMMON },
    { OD_PS_DOUBLE_TROUBLE, "Double Trouble", "DT", "+10 Mult once you have killed 2 kinds of enemy this blind.",
      OD_RARITY_COMMON },
    { OD_PS_STRAIGHT_SHOOTER, "Straight Shooter", "SS", "+12 Mult after 5 consecutive combo tiers.", OD_RARITY_COMMON },
    { OD_PS_TARGET_SPECIALIST, "Target Specialist", "TS", "+10 Mult when you clear a whole formation of 5.",
      OD_RARITY_COMMON },
    { OD_PS_RESERVE_FUEL, "Reserve Fuel", "RF", "+30 points for every unused bomb when a blind ends.", OD_RARITY_COMMON },
    { OD_PS_CORNERIAN_CONTRACT, "Cornerian Contract", "CC", "Earn 4 credits after every cleared blind.",
      OD_RARITY_COMMON },
    { OD_PS_LUCKY_SHOT, "Lucky Shot", "LK", "Adds a random 0-23 Mult when a blind ends.", OD_RARITY_COMMON },
    { OD_PS_CHAOS_CONTROL, "Chaos Control", "CH", "One free shop reroll per visit.", OD_RARITY_COMMON },

    { OD_PS_EMPTY_COCKPIT, "Empty Cockpit", "EC", "x1 Mult for every empty Flight Card slot, including this one.",
      OD_RARITY_UNCOMMON },
    { OD_PS_FOUR_WING, "Four-Wing Formation", "4W", "Formation and tier cards need 4 instead of 5.", OD_RARITY_UNCOMMON },
    { OD_PS_REINFORCED_HULL, "Reinforced Hull", "RH", "+250 chips on the clear bonus, but your Arwing has 64 less shield.",
      OD_RARITY_UNCOMMON },
    { OD_PS_TIME_DILATION, "Time Dilation", "TD", "Every scoring event is retriggered during Boss Blinds.",
      OD_RARITY_UNCOMMON },
    { OD_PS_LUCKY_64, "Lucky Number 64", "64", "Kills with a laser at level 1, 2, 3 or 5 give +8 Mult.",
      OD_RARITY_UNCOMMON },
    { OD_PS_ASTRO_SURVEYOR, "Astro Surveyor", "AS", "x0.1 Mult every time you upgrade a piece of equipment.",
      OD_RARITY_UNCOMMON },
    { OD_PS_COMBAT_TRAINING, "Combat Training", "CT", "Every kill permanently adds +5 chips per kill this run.",
      OD_RARITY_UNCOMMON },
    { OD_PS_REPEAT_OFFENDER, "Repeat Offender", "RO", "x3 Mult in a stage you have already flown this run.",
      OD_RARITY_UNCOMMON },
    { OD_PS_SHORTCUT_DRIVE, "Shortcut Drive", "SD", "Combo tiers may be skipped when counting consecutive tiers.",
      OD_RARITY_UNCOMMON },
    { OD_PS_EXPERIMENTAL_ENGINE, "Experimental Engine", "EE", "x0.25 Mult every time you add new equipment.",
      OD_RARITY_UNCOMMON },

    { OD_PS_CLONING_BAY, "Cloning Bay", "CB", "If your first kill of a blind is a lone kill, its chips are added to every kill.",
      OD_RARITY_RARE },
    { OD_PS_MOMENTUM, "Unstoppable Momentum", "UM", "x0.2 Mult per blind in a row cleared without your most-used laser.",
      OD_RARITY_RARE },
    { OD_PS_CORNERIAN_ARSENAL, "Cornerian Arsenal", "CA", "x1.5 Mult for every Uncommon Flight Card you own.",
      OD_RARITY_RARE },
    { OD_PS_AFTERBURNER_CORE, "Afterburner Core", "AC", "x0.25 Mult for every Flight Card sold. Resets after a Boss Blind.",
      OD_RARITY_RARE },
    { OD_PS_BLUEPRINT, "Arwing Blueprint", "BP", "Copies the Flight Card to its right.", OD_RARITY_RARE },
    { OD_PS_ROAD_TO_VENOM, "Road to Venom", "RV", "x0.5 Mult for every wingman rescue this blind.", OD_RARITY_RARE },
    { OD_PS_LAST_STAND, "Last Stand", "LA", "Survive one lethal hit if you hold 25% of the target. Then it is gone.",
      OD_RARITY_RARE },
    { OD_PS_PHANTOM_SQUADRON, "Phantom Squadron", "PS", "After 2 blinds, activate it to duplicate a random Flight Card.",
      OD_RARITY_RARE },

    { OD_PS_ROB_OVERRIDE, "ROB's Override", "RB", "Disables the condition of every Boss Blind.", OD_RARITY_LEGENDARY },
    { OD_PS_ANDROSS_BARGAIN, "Andross's Bargain", "AB", "Each cleared blind levels up a random equipped upgrade for free.",
      OD_RARITY_LEGENDARY },
    { OD_PS_PEPPYS_WISDOM, "Peppy's Wisdom", "PW", "Clearing a blind without needing a revive pays +3 credits.", OD_RARITY_UNCOMMON },
    { OD_PS_SLIPPYS_WORKSHOP, "Slippy's Workshop", "SW", "Each equipment upgrade you buy adds +12 chips to every kill, for the rest of the run.",
      OD_RARITY_UNCOMMON },
    { OD_PS_WOLFS_RIVALRY, "Wolf's Rivalry", "WR", "+5 Mult at combo 20, and +5 more at 40 and again at 60.", OD_RARITY_RARE },
    { OD_PS_STAR_WOLF_CONTRACT, "Star Wolf Contract", "SW", "Cleared blinds pay 1 credit per 40 kills (max 8).", OD_RARITY_COMMON },
    { OD_PS_GREAT_FOX_SUPPORT, "Great Fox Support", "GF", "Every 3rd cleared blind upgrades a random equipped item for free.",
      OD_RARITY_LEGENDARY },
    { OD_PS_SLIPSTREAM, "Slipstream Protocol", "SP", "Every 5 kills in a row adds +2 chips per kill. A hit resets it.", OD_RARITY_COMMON },
    { OD_PS_AFTERIMAGE, "Afterimage", "AI", "Every 10th kill triggers its scoring effects a second time.", OD_RARITY_RARE },
    { OD_PS_COMBAT_REFLEXES, "Combat Reflexes", "CR", "Every 5 kills adds +1 Mult for the rest of the blind.", OD_RARITY_UNCOMMON },
    { OD_PS_SALVAGE_PROTOCOL, "Salvage Protocol", "SV", "Each bomb used: random bonus this blind: +5 chips, +0.5 Mult or +1 s combo time.",
      OD_RARITY_RARE },
    { OD_PS_LOADED_DICE, "Loaded Dice", "LD", "Every 6th kill also scores a bonus worth 50% of its points.", OD_RARITY_UNCOMMON },
    { OD_PS_LUCKY_COMPUTER, "Lucky Flight Computer", "LF", "Each blind starts with a random +1 to +6 Mult.", OD_RARITY_UNCOMMON },
    { OD_PS_FORMATION_GEOMETRY, "Formation Geometry", "FG", "Formation of 2/3/4/5 kills: +2/+4/+7/+11 Mult.", OD_RARITY_RARE },
};

static const OdModDef sModDefs[OD_MOD_COUNT] = {
    { OD_MOD_NONE, "Empty", "--", "Nothing equipped.", OD_RARITY_COMMON },
    { OD_MOD_ACE_PILOT, "The Ace Pilot", "AP", "Mult grows with every kill in your streak (x0.04 per combo, up to x3).",
      OD_RARITY_UNCOMMON },
    { OD_MOD_GOLDEN_ARWING, "Golden Arwing", "GA", "Every 10 kills pays 1 credit.", OD_RARITY_COMMON },
    { OD_MOD_COMBO_BREAKER, "Combo Breaker", "CB", "Reaching a combo of 10, 20, 30... pays a bonus worth 3 kills.",
      OD_RARITY_UNCOMMON },
    { OD_MOD_BLACK_MARKET, "Black Market", "BM", "Shops offer Rare and Legendary items much more often.", OD_RARITY_RARE },
    { OD_MOD_KILL_STREAK, "Kill Streak Bonus", "KS", "Each kill is worth +1 chip per 2 combo (up to +100).", OD_RARITY_COMMON },
    { OD_MOD_CREDIT_MAGNET, "Credit Magnet", "CM", "Collects 3 extra credits after every cleared blind.", OD_RARITY_COMMON },
    { OD_MOD_DOUBLE_OR_NOTHING, "Double or Nothing", "DN", "Each kill: 50% counts as 2 kills, 50% scores 0 points (still counts as a kill).",
      OD_RARITY_UNCOMMON },
    { OD_MOD_SCORE_MULT, "Score Multiplier", "SM", "x1.5 Mult while equipped.", OD_RARITY_UNCOMMON },
    { OD_MOD_BOSS_BOUNTY, "Boss Bounty", "BB", "Boss Blinds pay +5 credits and +500 chips on the clear bonus.",
      OD_RARITY_UNCOMMON },
    { OD_MOD_SCRAP_COLLECTOR, "Scrap Collector", "SC", "Cleared blinds pay 1 credit per 25 kills (max 6).",
      OD_RARITY_COMMON },
    { OD_MOD_REINFORCED_WINGS, "Reinforced Wings", "RW", "You take 25% less damage.", OD_RARITY_COMMON },
    { OD_MOD_EMERGENCY_SHIELD, "Emergency Shield", "ES", "Once per stage, a shield burst when health drops below 25%.",
      OD_RARITY_UNCOMMON },
    { OD_MOD_REGEN_SHIELD, "Regenerative Shield", "RS", "Slowly restores shield (about 3 per second).", OD_RARITY_COMMON },
    { OD_MOD_QUICK_RECOVERY, "Quick Recovery", "QR", "Hits cost 25% of your combo instead of 50%, and give extra mercy time.",
      OD_RARITY_COMMON },
    { OD_MOD_EXTRA_LIFE, "Extra Life", "EL", "Survive one death this run (revive at 40% shield). Then it is gone.",
      OD_RARITY_RARE },
    { OD_MOD_PHOENIX, "Phoenix Revival", "PR", "Revive once per stage at 50% shield.", OD_RARITY_RARE },
    { OD_MOD_BERSERKER, "Berserker Mode", "BK", "Mult rises as your shield falls (up to x2 at 0%).", OD_RARITY_RARE },
    { OD_MOD_WOLFS_EYE, "Wolf's Eye", "WE", "x0.25 Mult for every Boss Blind cleared this run.", OD_RARITY_LEGENDARY },
    { OD_MOD_GOD_OF_CORNERIA, "God of Corneria", "GC", "Every 50 kills triggers a blast worth 15 kills.",
      OD_RARITY_LEGENDARY },
    { OD_MOD_VAMPIRE, "Vampire", "VA", "Every 10 kills restores 16 shield.", OD_RARITY_UNCOMMON },
    { OD_MOD_LAST_STAND_CRIT, "Last Stand (Crit)", "LS", "x2 Mult while your shield is under 25%.", OD_RARITY_RARE },
    { OD_MOD_INF_BOMBARDMENT, "Infinite Bombardment", "IB", "Every 12 kills creates a free bomb.", OD_RARITY_UNCOMMON },
    { OD_MOD_INF_PAYLOAD, "Infinite Payload", "IP", "Regain 1 bomb every 20 seconds.", OD_RARITY_COMMON },
    { OD_MOD_RAPID_RECHARGE, "Rapid Recharge", "RR", "Boost energy recovers much faster.", OD_RARITY_COMMON },
    { OD_MOD_INFINITE_BOOST, "Infinite Boost", "IN", "Boost and brake never run out of energy.", OD_RARITY_RARE },
    { OD_MOD_BLACK_HOLE, "Black Hole Technology", "BH", "Every kill adds +0.04 Mult for the blind (max +16).", OD_RARITY_RARE },
    { OD_MOD_RESEARCH_GRANT, "Cornerian Research Grant", "RG", "Equipment costs 25% less in the shop.", OD_RARITY_UNCOMMON },
    { OD_MOD_VENOMIAN_TECH, "Venomian Technology", "VT", "Every Boss Blind cleared adds +0.4 Mult permanently (max +30).", OD_RARITY_RARE },
    { OD_MOD_ANDROSS_FORMULA, "Andross's Secret Formula", "AF", "Chip bonuses from your equipment are 50% stronger.",
      OD_RARITY_LEGENDARY },
};

static const OdAbilityDef sAbilityDefs[OD_AB_COUNT] = {
    { OD_ACT_NONE_ID, "No Ability", "--", "Nothing equipped.", OD_RARITY_COMMON, 0, 0, 0 },
    { OD_AB_BOUNTY_HUNTER, "Bounty Hunter", "BH", "Marks one enemy ahead (10 s). Destroying it pays a big bounty. Cooldown 8 s.", OD_RARITY_UNCOMMON,
      10, 8, 0 },
    { OD_AB_COMBO_ACCELERATOR, "Combo Accelerator", "CA", "Your combo timer runs at half speed for 10 s. Cooldown 12 s.",
      OD_RARITY_COMMON, 10, 12, 0 },
    { OD_AB_HIGH_ROLLER, "High Roller", "HR", "Your next 10 kills all score x2 or x0.5 (coin flip). Cooldown 15 s.",
      OD_RARITY_RARE, 20, 15, 0 },
    { OD_AB_OVERKILL, "Overkill", "OK", "For 12 s every kill is worth +20 chips. Cooldown 14 s.", OD_RARITY_UNCOMMON, 12, 14, 0 },
    { OD_AB_PERFECT_RUN, "Perfect Run", "PR", "12 s: +0.5 Mult per second you stay unhit. A hit ends it. Cooldown 15 s.",
      OD_RARITY_RARE, 12, 15, 0 },
    { OD_AB_OVERDRIVE_SHIELD, "Overdrive Shield", "OS", "5 s of invulnerability, then a burst worth 5 kills. Cooldown 20 s.",
      OD_RARITY_COMMON, 5, 20, 0 },
    { OD_AB_HYPERDRIVE, "Hyperdrive", "HD", "For 8 s every score is x1.5. Cooldown 16 s.", OD_RARITY_COMMON, 8, 16, 0 },
    { OD_AB_EMERGENCY_EXTRACTION, "Emergency Extraction", "EX", "Restore 100 shield instantly. One use per blind.",
      OD_RARITY_RARE, 0, 0, 1 },
    { OD_AB_TRUE_LASER, "True Laser", "TL", "8 s: a piercing beam fires straight ahead and damages everything it touches. Cooldown 16 s.", OD_RARITY_RARE, 8, 16, 0 },
    { OD_AB_CLUSTER_BOMB, "Cluster Bomb", "CB", "Adds 3 smart bombs to your stock. Cooldown 12 s.", OD_RARITY_COMMON, 0, 12, 0 },
    { OD_AB_TESLA_CANNON, "Tesla Cannon", "TC", "10 s: when you destroy an enemy, lightning chains to the nearest other enemy and hits it. Cooldown 14 s.", OD_RARITY_UNCOMMON, 10, 14, 0 },
    { OD_AB_ORBITAL_STRIKE, "Orbital Strike", "OR", "Targets the nearest enemies. After 2 s a beam lands and destroys everything in the blast. Cooldown 20 s.", OD_RARITY_RARE, 2, 20, 0 },
    { OD_AB_RAILGUN, "Railgun", "RG", "Charges for 3 s, then fires a piercing shot that heavily damages every enemy in its path. Cooldown 18 s.", OD_RARITY_RARE, 3, 18, 0 },
    { OD_AB_SWARM_MISSILES, "Swarm Missiles", "SM", "8 s: heat-seeking missiles launch at nearby enemies. Cooldown 12 s.", OD_RARITY_UNCOMMON, 8, 12, 0 },
    { OD_AB_DEAD_EYE, "Dead Eye", "DE", "Marks up to 4 enemies. Each marked kill pays a bonus, and the rest are shot when it ends. Cooldown 18 s.", OD_RARITY_RARE, 6, 18, 0 },
    { OD_AB_TIME_BREAK, "Time Break", "TB", "8 s: combo timer frozen and damage taken halved. Cooldown 18 s.", OD_RARITY_RARE, 8, 18, 0 },
    { OD_AB_GHOST_PROTOCOL, "Ghost Protocol", "GP", "6 s: enemies lose track of you, every hit is ignored. Cooldown 16 s.", OD_RARITY_UNCOMMON, 6, 16, 0 },
    { OD_AB_GRAVITY_WELL, "Gravity Well", "GW", "8 s: enemies bunch up. Every kill is worth +30 chips and +30% points. Cooldown 14 s.", OD_RARITY_UNCOMMON, 8, 14, 0 },
    { OD_AB_FALCO, "Radio In: Falco", "FA", "12 s: Falco attacks your targets. Every kill is worth +15 chips and +25% points. Cooldown 16 s.", OD_RARITY_UNCOMMON, 12, 16, 0 },
    { OD_AB_SLIPPY, "Radio In: Slippy", "SL", "12 s: weak points revealed, +0.5 Mult. Cooldown 16 s.", OD_RARITY_UNCOMMON, 12, 16, 0 },
    { OD_AB_PEPPY, "Radio In: Peppy", "PE", "10 s: intercepts the next 3 hits. Cooldown 16 s.", OD_RARITY_UNCOMMON, 10, 16, 0 },
    { OD_AB_LAST_CALL, "Last Call", "LC", "The Great Fox fires for 3 s: worth 15 kills. Cooldown 45 s.", OD_RARITY_LEGENDARY, 3, 45, 0 },
    { OD_AB_WING_FORMATION, "Wing Formation", "WF", "10 s: the whole team attacks. Every kill is worth +50% points. Cooldown 18 s.", OD_RARITY_RARE, 10, 18, 0 },
    { OD_AB_TARGET_DESIGNATION, "Target Designation", "TD", "8 s: a new designated target every 2 s. The designated kill scores x3. Cooldown 12 s.", OD_RARITY_UNCOMMON, 8, 12, 0 },
    { OD_AB_WINGMAN_BARRAGE, "Wingman Barrage", "WB", "4 s of coordinated fire: worth 12 kills. Cooldown 40 s.", OD_RARITY_LEGENDARY, 4, 40, 0 },
    { OD_AB_PHANTOM_SQUADRON, "Phantom Squadron", "PS", "10 s: two holographic copies shoot with you. Every kill is worth +100% points. Cooldown 18 s.", OD_RARITY_RARE, 10, 18, 0 },
    { OD_AB_ENERGY_ABSORPTION, "Energy Absorption", "EA", "8 s: hits are absorbed and stored. Your next kill pays +100% per stored hit (max 5). Cooldown 14 s.", OD_RARITY_UNCOMMON, 8, 14, 0 },
    { OD_AB_CHRONO_REWIND, "Chrono Rewind", "CR", "Restores your shield to its best level from the last 8 seconds. Cooldown 40 s.", OD_RARITY_LEGENDARY, 0, 40, 0 },
    { OD_AB_NOVA_BURST, "Nova Burst", "NB", "Charges for 4 s, then a huge explosion worth 14 kills. Cooldown 30 s.", OD_RARITY_LEGENDARY, 4, 30, 0 },
    { OD_AB_WARP_STEP, "Warp Step", "WS", "A blink: 2 s where hits cannot touch you. Cooldown 6 s.", OD_RARITY_RARE, 2, 6, 0 },
    { OD_AB_HIJACK_PROTOCOL, "Hijack Protocol", "HP", "10 s: captured ships fight for you. Kills score +100% and every 5th kill pays 1 credit. Cooldown 30 s.", OD_RARITY_LEGENDARY, 10, 30, 0 },
};

const OdAbilityDef* od_ability_def(int id) {
    if (id < 0 || id >= OD_AB_COUNT) {
        id = 0;
    }
    return &sAbilityDefs[id];
}

const OdModDef* od_mod_def(int id) {
    if (id < 0 || id >= OD_MOD_COUNT) {
        id = OD_MOD_NONE;
    }
    return &sModDefs[id];
}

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

int od_ability_rgb(int id) {
    switch (id) {
        case OD_AB_BOUNTY_HUNTER: case OD_AB_HIGH_ROLLER: case OD_AB_LAST_CALL: return 0xFFC83D;
        case OD_AB_COMBO_ACCELERATOR: case OD_AB_HYPERDRIVE: case OD_AB_TIME_BREAK: case OD_AB_FALCO:
        case OD_AB_WING_FORMATION: return 0x4C8DFF;
        case OD_AB_OVERKILL: case OD_AB_CLUSTER_BOMB: case OD_AB_RAILGUN: case OD_AB_WINGMAN_BARRAGE: return 0xFFA030;
        case OD_AB_PERFECT_RUN: case OD_AB_OVERDRIVE_SHIELD: case OD_AB_TRUE_LASER: case OD_AB_WARP_STEP: return 0x38D6FF;
        case OD_AB_TESLA_CANNON: return 0x9B6BFF;
        case OD_AB_ORBITAL_STRIKE: return 0xFF4FC3;
        case OD_AB_SWARM_MISSILES: return 0xFFBF3F;
        case OD_AB_DEAD_EYE: return 0xFF4040;
        case OD_AB_GHOST_PROTOCOL: case OD_AB_ENERGY_ABSORPTION: case OD_AB_SLIPPY: case OD_AB_HIJACK_PROTOCOL:
        case OD_AB_EMERGENCY_EXTRACTION: return 0x3DDC97;
        case OD_AB_GRAVITY_WELL: case OD_AB_PHANTOM_SQUADRON: return 0xB06BFF;
        case OD_AB_CHRONO_REWIND: return 0xDCEBFF;
        case OD_AB_PEPPY: return 0x9BF0A0;
        case OD_AB_TARGET_DESIGNATION: return 0xFFE94D;
        case OD_AB_NOVA_BURST: return 0xFF6A3A;
        default: return 0x38D6FF;
    }
}
