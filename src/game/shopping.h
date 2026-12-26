/* The people on the street go shopping (World.custom, made with the shops): one walks in at the door, stands at the goods for a
 * moment, and comes out with what he bought:
 *   gun shop       a gun picked at random - and a temper: HOTHEAD_K times as quick to pick a fight and to shoot
 *   power-up shop  one of: jump (hops all the way down the street, on people's heads too), speed (runs people over), double
 *                  health (silver), giant. Never slow time or the tornado
 *   burger bar, ice cream stand   all he can eat in one go: huge and slow, his belly pushes people aside
 *   gym            enormous arms and legs, knocks over whoever he runs into
 *   clothes shop   one colour from top to toe
 * It wears off after BUY_TIME s (the gun stays his). */
#ifndef BRW_SHOPPING_H
#define BRW_SHOPPING_H

#include "play.h"

#define BUY_TIME 300.0f

void shopping_init(void);
void shopping_update(Play *p, f32 dt);
void shopping_draw(const Play *p); /* the burger / the ice cream in their hands */

#endif
