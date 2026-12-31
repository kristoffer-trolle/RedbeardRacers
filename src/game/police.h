/* The police (20 dead or a robbed shop: two police cars come). */
#ifndef BRW_POLICE_H
#define BRW_POLICE_H

#include "carvis.h"
#include "play.h"

#define POLICE_CARS 2

void police_init(Arena *a);
int police_update(Play *p, f32 dt); /* returns how many police cars blew up this frame */
void police_lamps(const Play *p); /* the chasing cars' (after the screen tint) */
void blue_lamps(const CarVis *cv, const Mat4 *car, f32 t); /* a car's flashing blue lamps (car: where carvis_draw put it) */
void police_draw(const Play *p);
int police_banner(void);               /* the flashing "POLITI!" (the first 20 s) */
int police_near(Vec3 p, f32 r);        /* a police car within r of p */
void police_push(const World *w, Vec3 c, f32 r, f32 dt); /* the tornado: police cars within r are shoved away (not hurt) */
void police_blast(Vec3 c, f32 r);      /* an explosion: every police car within r is done for */
int police_car(int k, Vec3 *pos);      /* police car k: 1 if it is out (and where) */
void police_hit(int k, int dmg);
int police_take(Vec3 hero, f32 range, Car *out); /* 14-12: he gets into a standing police car: 1 (and the car), it is no longer the police's (out NULL: only asks) */
int police_vis(void);                 /* the police car's CarVis (-1: the old box model) */
void police_ignite(Vec3 a, Vec3 b);
int police_scorch(Vec3 c, f32 r); /* police cars on hot ground within r of c burn: how many */
int police_road_nearest(const World *w, Vec3 p);     /* the road node nearest p (World.rnode) */
int police_road_next(const World *w, int a, int b);  /* from node a towards node b: a node 2-3 steps along (-1: no way) */ /* the flamethrower's fire: police cars on it burn for 4 s, then blow up */

#endif
