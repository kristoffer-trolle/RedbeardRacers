/* Raids (round 36): now and then a band of 6 from another faction attacks a base while Redbeard is there.
 *  - the pirates' base: never in the first minute of a game; while he is at the base, a roll every 2.5 minutes
 *    (half the time) - admirals, islanders or Basil's men march in from outside; the base's pirates and the cannon
 *    defend it; a big yellow "PIRATREDEN ER UNDER ANGREB!".
 *  - the admirals' fort: when he comes there after 1.5 minutes away, 4 times in 5 islanders or Basil's men are
 *    storming it - he can help either side, join in or just watch.
 * The raiders are ordinary pedestrians (Ped.raider) using the same fighting as everyone else. */
#ifndef BRW_RAIDS_H
#define BRW_RAIDS_H

#include "play.h"

void raids_update(Play *p, f32 dt);
const char *raids_banner(void); /* the text to show big and yellow (NULL: none) */

#endif
