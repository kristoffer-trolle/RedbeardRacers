/* 16-12: the pirate maths school (the old trading post, gen/buildings.c math_school). {X} at the board by the
 * teacher opens a sum on the screen: left the blackboard with the sum (counting coins under the numbers while they are small)
 * and four answers to pick from; right Redbeard, glad or cross. Right: 1 gold and the next, harder sum (1 + 2, 4 + 3,
 * 5 + 8, 10 + 5, 10 + 11 ... up and up); wrong: an easier one. The level is the player's own (mathclass.c g_safe_lv): shared with the
 * safes and the locked cars, and saved. */
#ifndef BRW_MATHCLASS_H
#define BRW_MATHCLASS_H

#include "../core/vmath.h"
#include "../platform/platform.h"
#include "../world/world.h"
#include "actor.h"

void math_init(void);
int math_near(const World *w, Vec3 p);
void math_open(void);
void math_close(void);
int math_is_open(void);
/* 1 = right (a gold coin), -1 = wrong, 0 = nothing; 2 = closed */
int math_update(const Input *in, f32 dt);
int math_level(void);
void math_test_right(void); /* (test: the right answer picked) */
/* 22-12: a money safe opens with one sum (safe.c). Right: SAFE_GOLD gold; wrong: thrown out, try again. Its own
 * level that follows the player (mathclass.c g_safe_lv): 1 + 2 first, harder when right, easier for one safe after a miss. */
#define SAFE_GOLD 5
void math_open_safe(void);
void math_open_lock(void);   /* a parked car's lock: the same, no gold */
int math_is_safe(void);      /* one of those two is up */
int math_is_lock(void);
int math_safe_level(void);
#define MATH_MAX_LEVEL 40
void math_set_level(int lv); /* from the save file */
void math_safe_reset(void);  /* (tests) */
void math_test_wrong(void);  /* (test: a wrong answer picked) */
void math_draw3d(const Actor *hero, Vec3 eye, Vec3 fwd, f32 dt); /* Redbeard on the right, his face glad / cross */
void math_hud(int sw, int sh, f32 sc, int gold);

#endif
