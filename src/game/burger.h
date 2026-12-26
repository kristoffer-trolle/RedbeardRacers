/* MC PIRAT, the burger bar (16-12; world: buildings.c burger_bar). In front of the counter X buys a burger for
 * BURGER_PRICE gold; Redbeard eats it at once (the burger held up to his mouth, three bites, a fart after) and gets fatter per
 * burger (16-12): the belly +30 % wider and deeper, the legs +15 %, the head +5 % - never taller - up to
 * BURGER_MAX burgers (the belly then 450 %). BURGER_TIME s after the last one he slims back to normal. */
#ifndef BRW_BURGER_H
#define BRW_BURGER_H

#include "play.h"

#define BURGER_PRICE 1
#define BURGER_BELLY 0.30f /* per burger: the belly this much wider and deeper ... */
#define BURGER_LEGS 0.15f  /* ... the legs ... */
#define BURGER_HEAD 0.05f  /* ... the head */
#define BURGER_FAT_MAX 4.5f /* the belly at most 450 % (16-12: was 300) */
#define BURGER_MAX 12      /* burgers that count: 12 x 30 % reaches the 450 % (legs 280 %, head 160 %) */
#define BURGER_FULL_BODY 4.5f /* full of burgers: the belly, the legs, the head */
#define BURGER_FULL_LEGS (1.0f + BURGER_LEGS * BURGER_MAX)
#define BURGER_FULL_HEAD (1.0f + BURGER_HEAD * BURGER_MAX)
#define BURGER_TIME 600.0f /* then, this long after the last burger, he slims down again */

void burger_init(Arena *a);
int burger_near(const World *w, Vec3 p);   /* at the counter (on foot): 1 = MC PIRAT, 2 = an ice cream stand on a beach (World.ice_p) */
int burger_buy(Play *p, int ice);          /* X at the counter: 1 = bought (and eating); an ice cream is as fattening as a burger */
void burger_update(Play *p, f32 dt);       /* the eating, the getting slim again */
void burger_pose(Actor *hero);             /* before drawing him: how wide; the arm up while he eats */
void burger_in_hand(const Actor *a, int ice, f32 left);
void burger_draw(const Actor *hero);       /* the burger in his hand while he eats */
f32 burger_wide(void);                     /* how wide his belly is now (1 = normal) - the car's driver */

#endif
