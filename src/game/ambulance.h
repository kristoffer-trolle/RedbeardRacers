/* 16-12: the ambulance. Some time after Redbeard kills people (1 time in 5), if he is still about, an ambulance comes
 * along the roads with its siren going; two ambulance men get out, go to each body and bring it back with the defibrillator
 * ("CLEAR!" and the zap), then they get back in and drive away from him, and are gone when far enough off. Never Shadow
 * Redbeard or other special people (Peds.corpse[].revive). */
#ifndef BRW_AMBULANCE_H
#define BRW_AMBULANCE_H

#include "play.h"

void ambulance_init(void);
void ambulance_update(Play *p, f32 dt);
void ambulance_draw(const Play *p);
void ambulance_set_zap(const Sound *s); /* the defibrillator's zap (voices_tts/zap.bra) */
int ambulance_at(Vec3 *at); /* 17-12: 1 while it is out (where): the traffic stops for it */
void ambulance_glow(const Play *p); /* the flashing lights (after the screen tint, like the lamps) */
int ambulance_vis(void);              /* 19-12: its CarVis (he drives it: the siren, like the police car) */
void ambulance_hijacked(Peds *ps, Traffic *t, int ti, Vec3 out); /* 19-12: he took traffic car ti (if it is the ambulance): its driver out at `out` */

#endif
