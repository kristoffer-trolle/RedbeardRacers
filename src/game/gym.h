/* 18-12: PIRATFITNESS - two rhythm games in the gym (world: gen/fitness.c, World.gym_*).
 * {X} at the lifting platform or the middle treadmill: the camera shows Redbeard from outside (3rd person, in the middle of the
 * screen) and arrows (up / down) slide in along a track at the bottom to a ring at the left, Guitar Hero style - press the stick
 * (or d-pad, W/S) up or down as each one reaches the ring. Lifting: he stands up and pushes the barbell over his head on an up,
 * squats with it on a down (slow). Running: his legs step on the beat (faster).
 * A good set (most arrows hit) makes him stronger - lifting: bigger arms, the fist hits harder (more damage, they fly further, from
 * the 1st good set one punch kills (with a comic POW! burst and a heavy bang), at the top they fly almost out of sight); running: thicker legs, he runs faster. Each set
 * adds less than the one before (strength creeps up towards a top); an hour after the last set of a kind it wears off again.
 * Nothing of it is saved. {Y} stops a set early. He cannot be hurt meanwhile (Combat.in_menu). */
#ifndef BRW_GYM_H
#define BRW_GYM_H

#include "../platform/platform.h"
#include "play.h"

enum { GYM_LIFT, GYM_RUN };

void gym_init(Arena *a);                       /* the barbell model */
int gym_near(const World *w, Vec3 hero);       /* GYM_* he stands at (on foot), -1: none */
void gym_start(Play *p, Actor *hero, int k);
int gym_active(void);
void gym_input(Play *p, Input *in, f32 dt);    /* while it plays: reads the arrows, eats the input ({Y}: stop) */
void gym_update(Play *p, Actor *hero, f32 dt); /* every frame: the effects wearing off, his size; in a set: where he is, his pose */
void gym_view(const World *w, Vec3 *eye, Vec3 *target);
void gym_draw3d(const World *w, const Actor *hero); /* the barbell */
void gym_hud(int sw, int sh, f32 sc);          /* the track, the arrows, the score */
void gym_status(f32 x, f32 y, f32 sc);         /* the little "[FIST] / [LEGS]" strength bars under the gold (when trained) */
f32 gym_strength(void);                        /* 0..1: the lifting effect now */
f32 gym_speed(void);                           /* 0..1: the running effect now */
void gym_pow(void);                            /* a big-arm punch landed: the comic "POW!" burst */
void gym_pow_hud(int sw, int sh, f32 sc);

#endif
