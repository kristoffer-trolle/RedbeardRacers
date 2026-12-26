/* Shadow Redbeard (16-12, the player's idea): after 25 minutes of play a red copy of Redbeard turns up somewhere on the island
 * and walks at him - slowly (a quarter of his speed), wherever he goes, for as long as it takes. He never goes away and can't
 * be escaped, only beaten: 15x the health of other people, a sword that kills with one blow. He says Redbeard's own lines,
 * slowed down and deep. After the first one a new one comes every 25 minutes (if the last one is gone). Beaten: 8 gold coins
 * spread round him.
 * The walking/fighting is in peds.c (Ped.shadow, shadow_walk); this module keeps the clock, the voice and the HUD bar. */
#ifndef BRW_SHADOW_H
#define BRW_SHADOW_H

#include "play.h"
#define SHADOW_PITCH 0.5f /* (Redbeard's own lines at half speed: slow and deep) */

#define SHADOW_FIRST 3600.0 /* seconds of play before the first one (19-12: 60 min - the 1-hour clock, chief.h) */
#define SHADOW_EVERY 3600.0 /* then one every hour (16-12: 25 min) */
#define SPAWN_SAFE 10.0f    /* Redbeard can't be hurt this long after he is back on his feet (start again / knocked out) */

void shadow_update(Play *p, f32 dt);
void shadow_hud(const Play *p, int sw, int sh, f32 sc); /* the big red health bar while he is close */
/* 16-12: while he is out there the world is darker (fades in over a few s) and he glows red, lighting the ground round him */
u32 shadow_tint(u32 tint);       /* the time of day's screen tint, darkened */
void shadow_glow(const Play *p); /* queues his red glow (drawn by atmos_oglow_flush after the tint) */
/* how near a boss gets a figure (BOSS_FIG; it goes beyond BOSS_FIG_FAR), and where its beam fades: away nearer than BOSS_BEAM0, full
 * beyond BOSS_BEAM1 - just outside where people are drawn (peds.c PED_DRAW), a big screen shows a figure from far off */
#if defined(__3DS__)
#define BOSS_FIG 110.0f
#define BOSS_FIG_FAR 150.0f
#define BOSS_BEAM0 65.0f
#define BOSS_BEAM1 130.0f
#elif defined(GEKKO)
#define BOSS_FIG 140.0f
#define BOSS_FIG_FAR 180.0f
#define BOSS_BEAM0 85.0f
#define BOSS_BEAM1 150.0f
#else
#define BOSS_FIG 190.0f
#define BOSS_FIG_FAR 225.0f
#define BOSS_BEAM0 125.0f
#define BOSS_BEAM1 200.0f
#endif
void shadow_init(Arena *a); /* 17-12: his light beam's models */
/* 17-12 (hard to find far away): a tall red beam of light up through him, seen from far off; it fades out as
 * Redbeard comes near (gone within BOSS_BEAM0) */
void shadow_beam(const Play *p);
void shadow_beam_at(const Play *p, Vec3 at, int purple); /* 17-12: the same beam anywhere (purple 1: Basil-Brine's, brine.c; 2: the chief's yellow; 3: the army's blue) */
void shadow_voice(Play *p, int ped, Vec3 at, int dying);
/* his wall of fire: a swing of the sword at range - a wall of flames shoots up out of the ground where Redbeard stands (shadow.c) */
void shadow_wall_draw(const Play *p); /* PEV_HURT / PEV_DIE of Shadow Redbeard: Redbeard's "av", deep */

#endif
