/* Help is on its way - as in every zombie film: when there are RESCUE_AMB zombies about, an ambulance comes with its siren on, two
 * ambulance men jump out and run right up to them; at RESCUE_POL a police car, whose officers shoot until they have no bullets left.
 * It ends the same way for all of them (Ped.bait). It waits until Redbeard is where he can see it, and comes again only when the
 * zombies have been few in between. The cars are borrowed from the traffic (TrafficCar.resc) and stand empty afterwards. */
#ifndef BRW_RESCUE_H
#define BRW_RESCUE_H

#include "play.h"

#define RESCUE_AMB 5
#define RESCUE_POL 12

void rescue_init(void);
void rescue_update(Play *p, f32 dt);
void rescue_glow(const Play *p); /* the blue lights */

#endif
