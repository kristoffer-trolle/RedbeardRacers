/* Taxis: a few of the traffic cars (TrafficCar.taxi), yellow brick cars. Somebody on the pavement waves for one, it finds its way to
 * him by road (traffic_goto), he gets in on the back seat, it drives him to a shop and lets him out there. */
#ifndef BRW_TAXI_H
#define BRW_TAXI_H

#include "carvis.h"
#include "play.h"

void taxi_init(void);
void taxi_update(Play *p, f32 dt); /* before the people's own update */
void taxi_late(Play *p);           /* after the traffic's: the passengers in their seats */
void taxi_hijacked(Peds *ps, Traffic *t, const World *w, int ti, Vec3 out); /* Redbeard takes it: the passenger is put off at out */
int taxi_vis(void);
Vec3 taxi_back_seat(const CarVis *cv, const Mat4 *m); /* where a passenger's feet are (m: the car's matrix) */
int taxi_kerb(const World *w, Vec3 q, Vec3 *out);            /* the point on the pavement beside the road nearest q; 0: no road near */
int taxi_riding(const Traffic *t); /* a traffic car that is a taxi with a passenger, -1: none */
int taxi_cam(const Play *p, Vec3 *eye, Vec3 *at); /* test: BRW_TAXICAM=1 waving, 3 riding */

#endif
