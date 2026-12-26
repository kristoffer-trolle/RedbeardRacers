/* 19-12: RØDSKÆG BANK (the building: src/world/gen/bank.c). At the green counter {X} pays all the gold he carries into
 * his account, at the red one {X} takes it all out again. The account is kept between games (the save file: "bank <n>"). */
#ifndef BRW_BANK_H
#define BRW_BANK_H

#include "play.h"

int bank_near(const World *w, Vec3 p); /* the counter he stands at: 0 = pay in, 1 = take out, -1 = none */
int bank_use(Play *p, int k);          /* 1 = gold moved */
int bank_balance(void);
void bank_set(int gold);               /* (from the save file) */

#endif
