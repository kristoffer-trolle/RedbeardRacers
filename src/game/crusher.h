/* 21-12: the car crusher by the harbour road (world: gen/crusher.c). A car parked on its plate, X (from the driver's
 * seat or standing by it) -> a warning: scrap the car for N gold? Yes: Redbeard goes to the control box, the press comes down, the car
 * is flattened and gone - and its built-car slot is free again (the 4/6-car limit). Gold: 1 for a plain car, +1 painted, a built
 * car half its price (CB_PRICE / 2) instead of the 1, nitro + half the nitro's price. */
#ifndef BRW_CRUSHER_H
#define BRW_CRUSHER_H

#include "play.h"
#include "../platform/platform.h"

void crusher_init(Arena *a);
int crusher_car(const Play *p);                  /* the parked car on the plate (-1: none) */
int crusher_near(const Play *p);                 /* he is by it on foot with a car on the plate (the hint, X) */
int crusher_plate(const World *w, Vec3 p);       /* p (a car he drives) is on the plate */
void crusher_ask(Play *p);                       /* X: the warning for the car on the plate */
int crusher_busy(void);                          /* the warning is up or it is crushing: the rest of the game leaves input alone */
void crusher_update(Play *p, const Input *in, f32 dt);
void crusher_draw(const Play *p);                /* the press head */
f32 crusher_squash(int parked);                  /* how tall parked car k is now (1 = whole) */
void crusher_hud(const Play *p, int sw, int sh, f32 sc);

#endif
