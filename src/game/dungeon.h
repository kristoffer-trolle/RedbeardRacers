/* 19-12: the dungeon under the pyramid (the rooms: src/world/gen/dungeon.c).
 * Down the ladder in the pyramid's pit -> the hall (Johnny Thunder: "pas på derinde!", a portal). Through the portal -> wave 1 in the
 * wave room: enemies (dungeon mobs: the pharaoh and the skeleton with swords, Sam Sinister and Dr. Kilroy with pistols), traps (lava
 * pits, spike plates, darts from the walls), cover pieces - all drawn by lot for each wave, harder and harder: more of them, more
 * health, harder hits, better weapons later; every 3rd wave a mini boss (a big fig), every 5th a boss alone (big, glowing colours).
 * All down: a chest with gold (more each wave) -> the next portal opens -> the next wave (the same room, drawn anew - nothing is
 * kept from the last one, nothing is built). The green exit door: out (above the pyramid, he drops onto it); dying down there too.
 * Every change of place fades to black and back. */
#ifndef BRW_DUNGEON_H
#define BRW_DUNGEON_H

#include "play.h"

void dungeon_init(Arena *a, const char *root);
void dungeon_update(Play *p, f32 dt);              /* after Redbeard and the peds have moved */
void dungeon_vis(World *w, Vec3 eye);              /* before drawing: the rooms (and this wave's cover) only seen from down there */
void dungeon_draw(const Play *p);                  /* traps, chest, portals, glows (with the other 3D things) */
void dungeon_hud(const Play *p, int sw, int sh, f32 sc); /* the wave, enemies left, the reward, the fade */
int dungeon_died(Play *p);                         /* knocked out: 1 = he was down there (handled) - in a wave he is asked where to go on */
int dungeon_asking(void);              /* the menu after a knock-out in a wave is open: the same wave again, the hall, right out */
int dungeon_ask_input(int up, int down, int ok); /* 0, or the line chosen + 1 */
int dungeon_safe_near(const Play *p);  /* 22-12: by the wave's money safe */
int dungeon_safe_at(Vec3 *at); /* it stands there now */
int dungeon_safe_open(Play *p);        /* its sum was right: the reward, the portal (the gold given) */
#define JT_PRICE 2 /* 19-12: Johnny Thunder comes along */
#define JT_HP_UP 20 /* ... at most this up on the island */
#define JT_HP 40    /* (an ordinary soldier 8) */
int dungeon_jt_near(const Play *p);                /* by Johnny Thunder in the hall, not hired yet */
int dungeon_jt_hire(Play *p);                      /* {X} there: pay and he comes along (1) */

#endif
