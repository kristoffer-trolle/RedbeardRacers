/* 16-12: number plates. A car has none until the plate shop (Octan's, in the harbour town) gives it one: up to
 * PLATE_LEN letters on a white Danish-style plate (red edge, blue strip), front and back. The text lives with the car
 * (PlayerState.plate / Parked.plate) and is kept in the save file with the car on the car park. One small model per text,
 * made when first drawn (a handful of slots, the oldest one not drawn lately is made again). */
#ifndef BRW_PLATE_H
#define BRW_PLATE_H

#include "../core/arena.h"
#include "../core/vmath.h"
#include "carvis.h"

#define PLATE_BYTES 16 /* the text as UTF-8 (PLATE_LEN letters, Æ Ø Å are two bytes) */
#define PLATE_PRICE 1

void plate_init(Arena *a);
void plate_frame(void); /* once a frame, before the cars are drawn */
/* the plates of car cv drawn at world (the car's own matrix, as carvis_draw_ex gets it); txt "" = none */
void plate_draw(const CarVis *cv, const Mat4 *world, const char *txt);

#endif
