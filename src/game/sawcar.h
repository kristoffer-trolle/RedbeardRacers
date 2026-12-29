/* The Ice Planet buggy's chainsaw (carvis "ip": the big blade in front). It glows orange on every such car; with Redbeard at the
 * wheel it cuts while the fire button is held - people, cars and props, like the chainsaw in his hands but a little wider. */
#ifndef BRW_SAWCAR_H
#define BRW_SAWCAR_H
#include "play.h"

int sawcar_is(int vis);                          /* a car with a saw in front */
void sawcar_update(Play *p, int held, f32 dt);   /* held: the button */
int sawcar_shield(void);                         /* just cut something: the car he sawed up blows up right in front - it does not hurt his own */
void sawcar_glow(const Mat4 *car, int vis, int own, Vec3 eye, f32 now); /* the blade's orange light (own: Redbeard's, brighter while it cuts) */
#endif
