/* 16-12: the public toilet (world: buildings.c public_toilet, World.wc_*). {X} at one of its three things and the
 * camera shows Redbeard from outside (3rd person) doing it:
 *  - the sink: he washes his hands (both hands rubbing in the basin), the tap runs (water sound, a stream);
 *  - the toilet: he sits down, his trousers come off (bare yellow minifig legs: Actor.leg_tint) under a big pixelated censor
 *    block, a big fart (and a green cloud), "ARRGH!", the flush;
 *  - the urinal: seen from behind, a yellow stream sprays all over the wall at random (splashes stay on the wall), "ARRGH!".
 * {Y} stops it early. He cannot be hurt meanwhile (Combat.in_menu). */
#ifndef BRW_TOILET_H
#define BRW_TOILET_H

#include "../platform/platform.h"
#include "play.h"

enum { WC_SINK, WC_TOILET, WC_URINAL, WC_GRAVE /* a headstone in the cemetery (World.grave): all over it - and a zombie comes up */ };

void toilet_init(Arena *a);                         /* the drops, splashes, cloud */
void toilet_init_sound(Arena *a, const char *root); /* the running water */
int toilet_near(const World *w, Vec3 hero);         /* WC_* he stands at (on foot), -1: none */
void toilet_start(Play *p, Actor *hero, int k);
int toilet_active(void);
void toilet_input(Input *in);                       /* while it plays: eats the input ({Y}: stop) */
void toilet_update(Play *p, Actor *hero, f32 dt);   /* after his own update: where he is, his pose, the sounds */
void toilet_view(const World *w, Vec3 *eye, Vec3 *target);
void toilet_draw3d(const World *w, const Actor *hero); /* the stream, the splashes, the water, the cloud */
/* 19-12 (3): the big mirror over the sink - when he and the camera are inside: the room again behind it, reflected, and
 * him in it (in front of all drawn so far: the depth's near end), then the mirror's wall and him again over that */
/* (a secret: look into it for 20 s and the light flickers - and Basil stands behind him in the mirror, only there, till it stops) */
void toilet_mirror_draw(Play *p, Actor *hero, Vec3 eye, f32 dt);
/* somebody from the street on toilet wc (shopping.c): t s into it, returns 0 when done. After the people's own update */
int toilet_npc(Play *p, Actor *a, int wc, int k, f32 *t, int *ch, f32 dt);
void toilet_npc_draw(const World *w, const Actor *a, int wc, int k, f32 t);
Vec3 toilet_npc_stand(const World *w, int wc, int k); /* where he walks to first */
int toilet_used(int wc); /* what Redbeard is using in there, -1: nothing */
void toilet_hud(const Actor *hero, const Mat4 *vp, int sw, int sh); /* the censor block */

#endif
