/* 21-12: the mine under the knights' castle. Down the ladder in the pit behind the castle -> a huge room full of blocks
 * stacked to the ceiling (MINE_W x MINE_D cells, World.mine). Redbeard gets a pickaxe (chosen when he lands; his other weapons come
 * along; gone again when he climbs out): a few quick blows and a block is gone. Some hold gold or a weapon, red TNT blocks blow up a
 * moment after they are hit, and here and there he breaks into a cave - knights, Basil and his men, islanders, skeletons, now and then
 * a big one (a mini boss) or a treasure chest. The ladder up by the back wall (where he starts) is the way out.
 * Only the chunks round him are built (CH x CH cells each, a few slots of memory reused): nothing of the island is unloaded. */
#ifndef BRW_MINE_H
#define BRW_MINE_H

#include "play.h"

void mine_init(Arena *a, World *w, const char *root);
void mine_update(Play *p, f32 dt);   /* after Redbeard and the peds have moved: the ladders, the blows, the chunks to (re)build */
void mine_draw(const Play *p);       /* the blocks round him (with the other 3D things) */
void mine_hud(const Play *p, int sw, int sh, f32 sc); /* the fade */
int mine_died(Play *p);
int mine_safe_near(const Play *p);    /* 22-12: by a full money safe in a cave (its number, -1 none) */
void mine_safe_open(Play *p, int k); /* its sum was right: empty for 20 min (the gold given by safe.c) */              /* knocked out: 1 = he was down there - put up by the pit (handled) */

#endif
