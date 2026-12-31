/* The Brickosaurus: a giant sea monster. At 35 min of play, and then every half hour (between the bosses), it stands far out in the sea off the beach, half under
 * water. If Redbeard swims or flies out to it (or shoots at it, or leaves it alone for a minute) it roars, wades ashore and walks the island's roads, slowly, and wrecks what it meets:
 * it treads on people and cars, throws them, spits fire, stamps, swings its tail. When it sees Redbeard it leaves the road for him, for a
 * while. It has very much health; rockets, the tank's gun, the dragon's bombs and the spaceship's missiles hurt it the most. One at a time. */
#ifndef BRW_KAIJU_H
#define BRW_KAIJU_H

#include "play.h"

#define KAIJU_FIRST 2100.0
#define KAIJU_EVERY 1800.0
#define KAIJU_HP 1170
#define KAIJU_GOLD 25

void kaiju_init(Arena *a, const char *root);
void kaiju_update(Play *p, f32 dt);
void kaiju_draw(const Play *p);
void kaiju_glow(const Play *p); /* its fire's light, after the tint */
void kaiju_hud(const Play *p, int sw, int sh, f32 sc);
int kaiju_where(Vec3 *at);                 /* on land: where (the arrow at the screen's edge, the traffic brakes) */
int kaiju_inside(Vec3 q, f32 pad);         /* q is in its body, or within pad of it */
void kaiju_shelled(Vec3 at);                /* a shell of the tank that is after it */
int kaiju_near(Vec3 from, f32 r, Vec3 *at);  /* it is within r of there (not its width): where */
void kaiju_punch(Play *p, int dmg);         /* GIGA-Redbeard hits it: it staggers and drops what it holds */
void kaiju_blast(Vec3 c, f32 r, f32 size); /* an explosion of Redbeard's (play_blast) */

#endif
