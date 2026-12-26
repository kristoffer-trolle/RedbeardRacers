/* 22-12: money safes instead of treasure chests. Every chest in the world (the gang bases, the rare ones on the paths),
 * the dungeon's reward and one in every cave of the mine is now a grey money safe with a gold dial. {X} by one opens a sum
 * (mathclass.c, math_open_safe): right = SAFE_GOLD gold (the dungeon: its wave's reward) and the safe stands open and empty for
 * SAFE_BACK s (20 min), then it is full again; wrong = out of the sum, try again (the next sum a step easier). */
#ifndef BRW_SAFE_H
#define BRW_SAFE_H

#include "play.h"

#define SAFE_BACK 1200.0f /* 20 min */
enum { SAFE_NONE, SAFE_WORLD, SAFE_MINI, SAFE_DUNGEON, SAFE_MINE };

void safe_init(Arena *a);
void safe_draw(Vec3 p, f32 yaw, f32 scale, int open); /* the model (closed with its dial / open and empty) */
int safe_near(const Play *p, int *idx);                /* the kind of safe he stands by (SAFE_NONE: none) */
int safe_try_open(Play *p);                            /* {X}: by a safe - its sum opens (1 = took the press) */
void safe_answer(Play *p, int r);                      /* the sum's result (1 right: the gold) */
const char *safe_hint(const Play *p);                  /* "press {X}: open the safe" (NULL: none) */

#endif
