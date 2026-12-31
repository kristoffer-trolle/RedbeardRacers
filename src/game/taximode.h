/* Redbeard's own taxi: he takes a taxi and presses {TAUNT} - somebody near by waves for a ride. Fetch him, stop by him, drive him to
 * his shop before the time runs out: gold, and more of it the faster it goes. Then the next one, a little farther off with a little
 * less time each trip. Over when he presses again (the line low on the screen says so), gets out, or a passenger comes too late. */
#ifndef BRW_TAXIMODE_H
#define BRW_TAXIMODE_H

#include "play.h"
#include "../platform/platform.h"

void taximode_init(Arena *a);
void taximode_voices(void);                  /* after vb_init: the passengers' lines */
void taximode_input(Play *p, Input *in);     /* {TAUNT} in a taxi: start / stop (takes the press) */
void taximode_update(Play *p, f32 dt);       /* before the people's own update */
void taximode_late(Play *p);                 /* after the car has moved: the passenger in his seat */
int taximode_cam(const Play *p, Vec3 *eye, Vec3 *at); /* test: BRW_TAXICAM=4 */
void taximode_draw(const Play *p);           /* the place to stop, the arrow over the taxi */
void taximode_hud(const Play *p, int sw, int sh, f32 sc);

#endif
