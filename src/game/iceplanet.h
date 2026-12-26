/* The Ice Planet's game side: the orange dome, drawn see-through after everything else, and (round 55c) the snow storm up
 * there - heavy fog, a veil over the starry sky, flakes blown past the eye, the storm's howl. (Round 54 had its own little
 * car system here; since round 55 the Ice Planet's cars are ordinary traffic on its ring road - traffic.c, World.ip_lroad.)
 * The landscape itself is built by worldgen (gen/iceplanet.c). */
#ifndef BRW_ICEPLANET_H
#define BRW_ICEPLANET_H

#include "play.h"

#define ICE_STORM_RGB 0x7a86a6 /* the storm's fog colour */
#define ICE_FOG_START 3.0f
#define ICE_FOG_END 135.0f
#define ICE_STORM_DARK 0.18f /* round 55e: the screen tint is this much darker in the storm */

void iceplanet_init(Arena *a);
f32 iceplanet_storm(const World *w, Vec3 eye);            /* 0..1: how much of the storm there is where the eye is */
void iceplanet_draw_veil(Vec3 eye, f32 radius, f32 k);    /* after the sky: the storm hides the stars */
void iceplanet_draw_snow(const Play *p, f32 k);           /* the flakes (late, see-through) */
void iceplanet_sound(const Play *p, f32 k);               /* the storm's howl (a loop) */
void iceplanet_draw_btbase(const Play *p);                /* round 59: the Blacktron base's shields + glow */
void iceplanet_draw_dome(const Play *p);                  /* last: the see-through dome */

#endif
