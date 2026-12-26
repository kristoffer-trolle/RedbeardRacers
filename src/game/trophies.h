/* Rewards Redbeard brings home (round 36) - for one game (kept through dying, not between games: the player wants only
 * the parked vehicles saved):
 *  - four treasures (the pharaoh's golden crown, the knight's sword, the admiral's hat, the islanders' magic idol) lie
 *    in the enemies' places (World.treasure_at); picked up, each one stands on the treasure table in the pirates' base
 *    ("PIRATE TREASURE") and makes Redbeard and every pirate hit 10 % harder - shown on the table as a sword, a plus and a
 *    star per treasure;
 *  - captured pirates in cages (World.cage): {X} by a cage lets one out, he says thanks and runs home - and from then
 *    on lives in the base (a post that was locked till now). */
#ifndef BRW_TROPHIES_H
#define BRW_TROPHIES_H

#include "play.h"

void trophies_init(Arena *a, const char *root);
int trophies_near_cage(const World *w, Vec3 p); /* a closed cage within reach (-1: none) */
void trophies_update(Play *p, int use, f32 dt); /* use: {X} pressed on foot (opens a cage) */
void trophies_draw(const Play *p, f32 dt);
int trophies_count(void);
int trophies_have(int k);                       /* 19-12 */
const Model *trophies_model(int k);
void trophies_give(Play *p, int k, Vec3 at);    /* 19-12: the dungeon's wave 3 chest gives the crown (k 0), once */                       /* treasures at home (0..4) */

#endif
