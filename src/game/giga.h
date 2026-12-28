/* 16-12: GIGA GODZILLA REDBEARD. In the witch's hut a cauldron of green soup (world: islets.c robin_tree,
 * World.witch_pot): X drinks for GIGA_PRICE gold and Redbeard grows (GIGA_GROW s) till he is taller than the island's
 * highest point. For GIGA_TIME s he stomps about: everything he treads on dies or blows up (people but his friends, cars,
 * the police, props) - every footstep a BOOM - he laughs all the time and nothing hurts him. Then he shrinks back.
 * While giga: no car, no ladders, no swimming (he wades); the camera goes far out. His weapons (17-12) grow with him:
 * drawn hero->draw_scale big, the flamethrower's fire as long and wide as he is (combat.c hsc / g_wsc). */
#ifndef BRW_GIGA_H
#define BRW_GIGA_H

#include "play.h"

#define GIGA_PRICE 8
#define GIGA_TIME 60.0f
#define GIGA_GROW 3.0f

void giga_init(void);
int giga_near(const World *w, Vec3 p);                    /* at the cauldron (on foot) */
int giga_buy(Play *p);                                    /* X at the cauldron: 1 = drunk */
int giga_active(void);
f32 giga_far(f32 r); /* how far off he sees a boss's health: r, much further while he is giga (a step is 60, he looks down on it all) */                                    /* giga (growing, big or shrinking) */
f32 giga_scale(void);                                     /* his size now (1 = normal) */
void giga_move(Play *p, f32 mx, f32 mz, int run, f32 dt); /* instead of the normal walking while giga */
void giga_update(Play *p, f32 dt);                        /* the time, the stomping, the laughing (after combat) */
f32 giga_cam(void);                                       /* 0..1: how far the camera is out for him */

#endif
