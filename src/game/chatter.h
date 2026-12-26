/* Situational lines (round 36): the world answers what Redbeard does. The base's pirates greet him when he comes home
 * by car or helicopter, pirates riding in his car talk about the trip (and complain when he crashes), his pirate
 * friends cheer when he beats an enemy or something blows up, and ordinary people he hurts say his name ("Rødskæg,
 * lad være med at skyde!"). The lines are made beforehand (tools/tts/make_lines.py: pcar pheli prid pfst pbmp pchr
 * pbm hit hitf) and use the speech queue (speech.c, Sfx.speech_ch[]). */
#ifndef BRW_CHATTER_H
#define BRW_CHATTER_H

#include "play.h"

void chatter_init(Arena *a, const char *root);
/* after the game has read this frame's pedestrian events (they are still in peds->ev); booms = cars / props blown up
 * this frame (by anyone), car_bump = how hard his car hit something */
void chatter_update(Play *p, f32 dt, f32 car_speed, f32 car_bump, int booms);

#endif
