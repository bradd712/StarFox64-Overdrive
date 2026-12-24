#ifndef OD_WORLD_H
#define OD_WORLD_H

#include "sf64player.h"

/* In-world half of the Active Abilities: real beams, missiles, chain lightning, orbital strikes and enemy marks.
 * Damage is delivered the way the game's own lasers do it (dmgType / damage / dmgPart on the Actor), so kills, score
 * and explosions all go through the game's normal paths. */
void od_world_reset(void);
void od_world_tick(Player* pl, int newKills);

#endif
