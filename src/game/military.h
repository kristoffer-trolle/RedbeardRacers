/* The military: when Redbeard kills very many people in a short time (MIL_* below), a tank comes for him along the roads (a traffic
 * car, TrafficCar.tank, goal slot 2) with three soldiers with miniguns walking beside it. The turret turns slowly and the gun fires
 * slow shells now and then - run round it and it can't keep up. It takes a great many hits. Redbeard can take the tank and drive it:
 * its turret follows the camera and it fires when he does. */
#ifndef BRW_MILITARY_H
#define BRW_MILITARY_H

#include "play.h"

#define MIL_SOLDIERS 3
#define MIL_RING 35     /* kills remembered */
#define MIL_AGAIN 60.0f /* at most one group in this many seconds */
#define MIL_HP 70       /* the tank: pistol shots (a rocket: TANK_BLAST) */
#define MIL_GOLD 8

int military_due(const double *t, int n, double now); /* t: the times of the last n kills - 1: enough of them */
void military_init(Arena *a);
void military_update(Play *p, f32 dt);
void military_draw(const Play *p);
f32 military_wrap(f32 a);        /* an angle within -pi..pi */
void military_shell(Play *p, const TrafficCar *c, Vec3 to); /* c's gun fires at a zombie there: nobody else is hurt */
void military_shell_giant(Play *p, const TrafficCar *c, Vec3 to); /* ... at the Brickosaurus (kaiju.c): hurts only that */
void military_ball(Play *p, Vec3 at, Vec3 dir); /* the king's cannon (governor.c): hurts Redbeard less than the tank, never the knights */
void military_hud(const Play *p, int sw, int sh, f32 sc);
int military_vis(void);          /* the tank's CarVis (-1: none) */
int military_is_tank(int vis);
int military_own_fire(Play *p);  /* Redbeard at the wheel fires the gun: 1 if it did */
f32 military_own_yaw(void);      /* his turret (against the hull), for drawing his car */
void military_blown(Combat *c, TrafficCar *tc);
void military_hijacked(Peds *ps, Traffic *t, int ti, Vec3 out);

#endif
