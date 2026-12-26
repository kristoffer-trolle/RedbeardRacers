/* 22-12: Governor Broadside, a mini boss in his own car (carvis "gb") - and the king in his ("rk"): the same, but from the castle's yard,
 * with a cannon instead of the pistol and the mines: he stops, turns the car to him and fires; hit, he drives home without stopping
 * (Redbeard at its wheel shoots three burning arrows forward).
 * Governor Broadside: Now and then one of the traffic cars becomes his
 * (never two at once) and drives about the island like the others; seeing Redbeard or one of his pirates he shoots at them
 * with his pistol. Hit, he turns for home - slowly, by road (traffic_goto, goal slot 1) to the admirals' fort - dropping
 * mines behind him that blow up when someone comes near. His car glows white; Redbeard at its wheel can drop mines himself (they
 * go off under traffic and enemies, never under him). At home he waits until nobody has hit him for a while, then drives
 * out again. Before he drives out he goes round and
 * round the fort in it (the fort's patrol car: never both). Without a car (beaten, robbed) he stands on the roof of the fort's
 * guard house (World.gov_post) for GOV_AGAIN s. Blown up: gold. */
#ifndef BRW_GOVERNOR_H
#define BRW_GOVERNOR_H

#include "play.h"

#define GOV_HP 12       /* his car's health (other traffic: 2) */
#define GOV_FIRST 480.0 /* seconds of play before his car first comes out */
#define KING_FIRST 600.0 /* (the king's: later) */
#define GOV_AGAIN 300.0 /* blown up / taken: a new car (round the fort) after this ... */
#define GOV_GUARD 300.0 /* ... and out on the roads after this long there */
#define GOV_GOLD 6

void governor_init(Arena *a, const World *w);
void governor_update(Play *p, f32 dt);
void governor_draw(const Play *p);                      /* the mines */
void governor_hud(const Play *p, int sw, int sh, f32 sc); /* his car's health bar while it is near */
void governor_car_glow(Vec3 car, f32 now, int king);    /* the white (the king's: blue) light round his car (also when Redbeard has it) */
int governor_is_car(int vis);                           /* 1: this is the governor's car, 2: the king's, 0: neither */
int governor_patrol(int grp);                           /* a patrol group whose car is driven from here */
int governor_own_arrows(Play *p);                       /* Redbeard in the king's car shoots its burning arrows: 1 if it did */
int governor_own_mine(Play *p);                         /* Redbeard in his car drops a mine behind him: 1 if it did */
void governor_blown(Combat *c, Vec3 at, int gov);                /* drive.c: his car blew up */
void governor_hijacked(Peds *ps, Traffic *t, int ti, Vec3 out); /* drive.c: Redbeard took his car - he jumps out */

#endif
