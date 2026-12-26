/* 19-12 (the player's fourth boss event, the easiest): the islanders' chief. 15 minutes into a game, then every 35 minutes (if the last
 * one is gone), he sets off from the islanders' camp (World.chief_c) and walks at Redbeard. Close by he stops a little way off,
 * raises his arms (the lightning gathers in his hands) and throws a yellow bolt of lightning at him. Little health (CHIEF_HP).
 * Yellow: a yellow glow round him, a yellow beam over him seen from far off, a yellow edge arrow (bossarrow.c).
 * Memory: as Basil-Brine - far off only numbers, a figure (Ped.shadow = 3, peds.c chief_walk) within CHIEF_NEAR. */
#ifndef BRW_CHIEF_H
#define BRW_CHIEF_H

#include "play.h"

#define CHIEF_FIRST 900.0  /* seconds of play before the first one (15 min) - 19-12: the bosses take turns on a 1-hour clock:
                           * the chief at :15, Basil-Brine :30, the knights' army :45, Shadow Redbeard :00 */
#define CHIEF_EVERY 3600.0 /* then every hour */

void chief_update(Play *p, f32 dt);
void chief_glow(const Play *p); /* his yellow glow, the beam, the lightning (after the tint) */
void chief_hud(const Play *p, int sw, int sh, f32 sc); /* his yellow health bar near */
void chief_bolt(Play *p, Vec3 from, Vec3 to, int at_hero); /* PEV_STAB CHIEF_BOLT / CHIEF_BOLT_VIS */
int chief_where(Vec3 *at); /* where he is (0: not out) */

#endif
