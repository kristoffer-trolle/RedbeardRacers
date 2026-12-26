/* The tornado power-up (PU_TORNADO): while it is chosen a whirlwind spins round Redbeard for TORNADO_ON s, rests for as long, and so
 * on. Everybody who comes near - not his pirates, soldiers and friends - is thrown away, cars and the police's cars too, bins, crates
 * and lamp posts fly off. Nobody is hurt by it: they land, get up and walk on (peds_blow). The event bosses are only pushed back. */
#ifndef BRW_TORNADO_H
#define BRW_TORNADO_H

#include "play.h"

#define TORNADO_R 18.0f     /* people within this of him (on foot) */
#define TORNADO_CAR_R 24.0f /* cars */

void tornado_init(Arena *a, const char *root);
void tornado_update(Play *p, f32 dt);
void tornado_draw(const Play *p);
#define TORNADO_NPC_R 8.0f
void tornado_npc_draw(Vec3 c, f32 k);                /* a smaller one round somebody on the street (k 0..1: how much of it) */
int tornado_npc_blow(Play *p, int who, f32 dt); /* throws the people round him: how many just now */

#endif
