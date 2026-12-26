/* The knights' army (16-12, the player's second boss event): 40 minutes into a game, and then 30 minutes after the last one was
 * beaten, ARMY_N knights set off from the knights' castle in close ranks and march slowly at Redbeard - wherever he is, for as long
 * as it takes - until all of them are down.
 * Memory: no figure is kept for them while they are far away. The army is a few numbers (the ranks' middle, each knight's health);
 * only when it comes within ARMY_NEAR of him do the knights get figures (peds_spawn_army: ordinary street slots of the fixed
 * Peds array - nothing is allocated), and beyond ARMY_FAR the figures go again (their health kept). */
#ifndef BRW_ARMY_H
#define BRW_ARMY_H

#include "play.h"
#include "shadow.h"

#define ARMY_N 12 /* (19-12 (3): too hard - 20 -> 16 -> 12, 3 rows of 4; the king is no. 5) */
#define ARMY_HP 4 /* (20-12: too easy - 12 x 3 + the king 4 = 40; then +30 %: 12 x 4 + 4 = 52) */          /* (17-12: twice - before 3; 19-12 (3): 6 -> 4 -> 3, too hard; 19-12 (12): 2 pistol shots) */
#define ARMY_KING 5      /* the king: in the middle of the ranks (row 1 of 3, 4 across - 19-12: was no. 9 of 20), bigger, glowing gold */
#define ARMY_KING_HP 4 /* (19-12 (3): 16 -> 12 -> 9; 19-12 (12): 4) */
#define ARMY_FIRST 2700.0  /* seconds of play before the first (19-12: 45 min - the 1-hour clock, chief.h) */
#define ARMY_EVERY 3600.0  /* then every hour on the clock (not while the last one is still out) */
#define ARMY_SPEED 2.97f /* (20-12: + 10 %) */    /* the ranks' pace (Redbeard walks 15; 17-12: 4.5 -> 2.7, 40 % slower) */
#define ARMY_NEAR BOSS_FIG   /* figures within this of him */
#define ARMY_FAR BOSS_FIG_FAR    /* none beyond this */
#define ARMY_FIGHT 40.0f   /* a knight this near him breaks ranks and runs at him (peds.c ARMY_CHARGE) */

void army_update(Play *p, f32 dt);
void army_hud(const Play *p, int sw, int sh, f32 sc); /* a row of red marks: how many are left (while they are near) */
/* 17-12: the knights' marching song (music/army_0.bra, builds.c) - 1 while any of them still stands, *at = the ranks' middle */
int army_song(Vec3 *at);
void army_glow(const Play *p); /* the king's gold glow (queued for atmos_oglow_flush) */

#endif
