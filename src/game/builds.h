/* Things to buy: at the pirates' base a pirate cannon and a singing pirate (sea shanties, music/shanty_<n>.bra); by the
 * knights' castle the dragon (round 39, dragon.c: then a vehicle). Bought = for this game (not saved). */
#ifndef BRW_BUILDS_H
#define BRW_BUILDS_H

#include "play.h"

void builds_init(Arena *a, const char *root);
#define BUILD_REACH_GUN 13.0f /* the minigun on the hideout: bought and manned from this far (its plank is 8 long) */
int builds_near(const World *w, Vec3 p);   /* an unbought thing within reach of p (-1: none) */
const char *builds_name(int type);
void builds_buy(Play *p, int k);           /* pay for it (or say how much gold is missing) */
void builds_set(World *w, int k, int bought); /* bought or for sale again, without paying (the dragon) */
f32 builds_party_beat(double now, f32 slow_k); /* (slow_k: round 73 slow time - the beat goes slower) */ /* round 72: the party song's beat (beats since its start; free-running when silent) */
int builds_music_playing(void); /* round 53: the Ice Planet music player is playing (Redbeard near it) */
int builds_find(const World *w, int type); /* the first of that type (-1: none) */
void builds_update(Play *p, f32 dt);       /* the cannons aim and fire, their balls fly */
void builds_draw(const Play *p, f32 dt);   /* price tags, gunners, balls */

/* round 74: DJ Redbeard's songs at the club (dj.c): name = music/<name>.bra (parts 0) or music/<name>_<k>.bra (parts k); NULL stops */
void builds_dj_song(const char *name, int parts);
int builds_dj_state(void);  /* 0 none, 1 starting, 2 playing, 3 over */
f32 builds_dj_time(void);   /* seconds into the song */
#endif
