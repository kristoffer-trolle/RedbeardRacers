/* The mounted minigun on the pirate hideout's top platform (round 42, BUILD_MINIGUN): Redbeard mans it with {X}. */
#ifndef BRW_TURRET_H
#define BRW_TURRET_H

#include "../platform/platform.h"
#include "play.h"

void turret_init(Arena *a);
int turret_manned(void);
int turret_try_mount(Play *p, Vec3 at);                 /* {X} by a bought minigun: take it (1) */
void turret_update(Play *p, Input *in, Actor *hero, f32 dt); /* aim, fire, heat; eats the input it uses */
void turret_view(const World *w, Vec3 *eye, Vec3 *target);  /* the camera behind the gun (only while manned) */
void turret_draw(const Play *p);
void turret_hud(int sw, int sh, f32 sc, const Mat4 *vp); /* heat bar + crosshair */

#endif
