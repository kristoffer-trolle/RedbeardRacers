/* Round 74: DJ Redbeard - the club on the volcano (buildings.c dj_club). {X} at the booth's front: he steps
 * behind the turntables, the camera looks over his shoulder at the crowd, a list of songs (ours + LEGO Racers' tunes).
 * Each song has a party score (tools/dev/dj_score.py: tempo, how hard the beat thumps, bass, drive): a good one and the crowd
 * dances and cheers (JUHUU!), a bad one (or the same one again) and they boo (BUHH!). Cheered long enough: +1 gold. */
#ifndef BRW_DJ_H
#define BRW_DJ_H

#include "../platform/platform.h"
#include "play.h"

void dj_init(void);
void dj_init_models(Arena *a);      /* (round 74b: bananas, the mirror ball, the lights) */
void dj_draw(const Play *p);        /* after the screen tint: the lights shine */
void dj_tick(Play *p, f32 dt);           /* before peds_update: the crowd's mood, shouts, gold */
int dj_near(const World *w, Vec3 hero);  /* at the booth's front */
void dj_open(Play *p);
void dj_close(Play *p);
int dj_is_open(void);
void dj_input(Play *p, Input *in, f32 dt); /* the song list (eats the input) */
void dj_view(const World *w, Vec3 *eye, Vec3 *target);
void dj_hud(int sw, int sh, f32 sc, int gold);

#endif
