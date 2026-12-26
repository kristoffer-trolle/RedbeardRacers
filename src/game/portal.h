/* Round 51: the portal in the space base and the one on the Ice Planet (World.portal_p/portal_f; round 57: always on,
 * 3x wide, cars drive through), and the Ice Planet itself drawn in the sky. */
#ifndef BRW_PORTAL_H
#define BRW_PORTAL_H

#include "play.h"

void portal_init(Arena *a, const char *root);
void portal_update(Play *p, f32 dt);
void portal_draw(const Play *p);
/* 19-12: a portal's swirl anywhere (the dungeon's gates): base = the middle of the opening on the floor, f = its front, s = size (1 = PORTAL_HALF) */
void portal_swirl(Vec3 base, Vec3 f, f32 s, double now);
/* the planet in the sky: before the world (after the sky dome); far away a coarse one pulled in front of the far plane */
void portal_draw_planet(const World *w, Vec3 eye, f32 far, int fog); /* fog: up in the snow storm (round 55c) */
#endif
