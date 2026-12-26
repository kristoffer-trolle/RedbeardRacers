/* 19-12: RØDSKÆG BØRNEHAVE (the building: src/world/gen/kindergarten.c). Behind the big unbreakable glass front play
 * Redbeard's children - his own figure (body, legs, hat) with a baby face, 40 % tall - and their pedagogue (head 14, body 68, legs 80).
 * Only spawned while he is near (figure slots). When he walks by in front of the glass, the children run to the window, wave at him
 * and call out ("Far Rødskæg!", "Mig pirat, guga guga!" ...); the pedagogue says "Se børn! Det er far Rødskæg!". */
#ifndef BRW_KINDERGARTEN_H
#define BRW_KINDERGARTEN_H

#include "play.h"

void kindergarten_init(Arena *a, const char *root);
void kindergarten_update(Play *p, f32 dt);
void kindergarten_draw(const Play *p); /* the glass (see-through, no depth writes: after the figures) */

#endif
