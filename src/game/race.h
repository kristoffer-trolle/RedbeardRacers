/* 20-12: the island race. A chequered flag by the south coast road (World.race_flag, gen/race.c): walk or drive up
 * to it and press {X} - Redbeard is put in his car (his own, else the one he drove last) on the ring road, two random racers in
 * their own cars beside him (Basil in his, the king in his ...), 3 2 1 GO! One lap of the island along the ring road
 * (World.lroad[0]): through the town, the volcano's tunnel, past the pirates' base and back to the flag, through checkpoint gates
 * as wide as the road. Progress is followed along the road (you can't miss a gate while you drive the road). 1st 10 gold,
 * 2nd 4, 3rd 1, then a short prize-giving on the podium (gold, silver, bronze medals). */
#ifndef BRW_RACE_H
#define BRW_RACE_H

#include "play.h"
#include "../platform/platform.h"

#define RACE_GOLD1 10
#define RACE_GOLD2 4
#define RACE_GOLD3 1

void race_init(Arena *a);
int race_try_start(Play *p);                 /* {X} by the flag: starts it (1 = took the press) */
void race_input(Input *in);                  /* the countdown and the prize-giving: no control */
void race_update(Play *p, f32 dt);
void race_draw(const Play *p);               /* the racers' cars, the gates, the next gate's arrow, the medals */
void race_hud(const Play *p, int sw, int sh, f32 sc);
int race_camera(Vec3 *eye, Vec3 *target);    /* the prize-giving's camera (1 = it has the camera) */
const char *race_hint(const Play *p);        /* "start the race" by the flag (NULL: none) */
int race_running(void);
int race_near(Vec3 c, f32 r);                /* one of the other racers within r of c (his mines, the tank's shells) */
void race_blast(Vec3 c);                     /* 20-12 (3): a dynamite activist blew up here (the racers near it hop) */

#endif
