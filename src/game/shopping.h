/* The people on the street go shopping (World.custom, made with the shops): one walks in at the door, stands at the goods for a
 * moment, and comes out with what he bought:
 *   gun shop       a gun picked at random - and a temper: he goes for people round him now and then, HOTHEAD_K times as quick to
 *                  shoot. The activists in a march buy guns too
 *   power-up shop  one of: jump (hops all the way down the street, on people's heads too), speed (runs people over), double
 *                  health (silver), giant. Never slow time
 *   wind shop      a tornado of his own, on and off: the people round him fly
 *   burger bar, ice cream stand   all he can eat in one go: huge and slow, his belly pushes people aside
 *   gym            enormous arms and legs, knocks over whoever he runs into
 *   clothes shop   a new hat, face, top and trousers, now and then one colour from top to toe (peds_dress)
 *   toilet         the sink, the toilet or the urinal, whichever is free (toilet_npc)
 * It wears off after BUY_TIME s (the gun and the clothes stay his, and the gun falls when he does). */
#ifndef BRW_SHOPPING_H
#define BRW_SHOPPING_H

#include "play.h"

#define BUY_TIME 300.0f

void shopping_init(void);
void shopping_update(Play *p, f32 dt);
void shopping_late(Play *p, f32 dt); /* after the people's own update: those on the toilet */
void shopping_draw_air(const Play *p); /* the tornadoes (see-through) */
void shopping_draw(const Play *p); /* the burger / the ice cream in their hands */

#endif
