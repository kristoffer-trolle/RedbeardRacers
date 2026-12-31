/* The parrot on the roof of the pirates' base (World.parrot): it squawks when somebody comes close, and when it is shot to pieces */
#ifndef BRW_PARROT_H
#define BRW_PARROT_H

#include "play.h"

void parrot_init(Arena *a, const char *root);
void parrot_update(Play *p, f32 dt);

#endif
