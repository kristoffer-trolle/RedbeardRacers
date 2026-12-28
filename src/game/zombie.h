/* Zombies: they come up out of a grave in the cemetery when Redbeard pees on it (toilet.c). Slow, both arms out, red eyes;
 * each goes for the nearest person (peds.c zombie_walk) and whoever it bites to death gets up as one too - never a pirate or
 * Redbeard; the event bosses are bitten too, but never turn. A shop whose seller has become one is shut until he is shot and a new one has come. A car standing still beside one:
 * it gets in, eats the driver, and two get out. At most ZOMBIES_MAX; those far from Redbeard are only numbers (they stay about
 * where he left them, and now and then bite somebody out there). They keep out of the pirates' base. */
#ifndef BRW_ZOMBIE_H
#define BRW_ZOMBIE_H

#include "play.h"

#if defined(__3DS__) && !defined(BRW_N3DS)
#define ZOMBIES_MAX 28
#elif defined(__3DS__) || defined(GEKKO)
#define ZOMBIES_MAX 36
#elif defined(__ANDROID__)
#define ZOMBIES_MAX 100
#else
#define ZOMBIES_MAX 220
#endif
int zombie_max(void); /* (ZOMBIES_MAX) */

void zombie_init(void);
void zombie_update(Play *p, f32 dt);
void zombie_rise(Play *p, Vec3 at, f32 yaw); /* one comes up out of the ground there */
int zombie_far_n(void);                      /* those that are only numbers: how many, where, and one shot (outbreak.c) */
Vec3 zombie_far_at(int k);
void zombie_far_kill(Peds *ps, int k);
void zombie_glow(const Play *p);             /* the red eyes */

#endif
