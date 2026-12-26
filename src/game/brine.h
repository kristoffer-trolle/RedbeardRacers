/* Basil-Brine (17-12, the player's third boss event): 52 minutes into a game, and then every 25 minutes (if the last one is
 * gone), a creepy Basil the Bat Lord with two glowing eyes wakes at the foot of Basil's black tower and goes after Redbeard -
 * walking and running by turns, running whenever he sees him. His sword throws Redbeard up into the air and a little away;
 * now and then he stops, raises his arms and charges a ring of fire (a red glow on the ground shows how far it will reach -
 * time to run) that burns everything round him. Much more health than anybody (BRINE_HP, a hit takes at most 3, like Shadow
 * Redbeard). He speaks slowly in Basil's voice, deep and creepy (voices_tts/brn*). Beaten: 10 gold coins round him.
 * Memory (as the knights' army): far away he is only a few numbers (where he is, his health); he gets a figure (a street
 * slot, Ped.shadow = 2 - the same boss rules as Shadow Redbeard) only within BRINE_NEAR of Redbeard, and loses it beyond
 * BRINE_FAR. The walking/fighting is in peds.c (brine_walk); this module keeps the clock, the fire ring, his voice, the
 * glow, the beam and the HUD bar. */
#ifndef BRW_BRINE_H
#define BRW_BRINE_H

#include "play.h"

#define BRINE_FIRST 1800.0 /* seconds of play before the first one (19-12: 30 min - the 1-hour clock, chief.h) */
#define BRINE_EVERY 3600.0 /* then one every hour (if the last one is gone) */

void brine_init(Arena *a); /* after vb_init: his lines */
void brine_update(Play *p, f32 dt);
void brine_draw(const Play *p); /* the fire ring's flames (in the 3D pass, before the night tint) */
void brine_glow(const Play *p); /* his eyes, the ring's red glow on the ground, the purple beam (after the tint) */
void brine_hud(const Play *p, int sw, int sh, f32 sc); /* his purple health bar near; the fire warning */
void brine_strike(Play *p, Vec3 from); /* PEV_STAB BRINE_HIT: his sword hits Redbeard (he flies) / his car (it jumps) */
void brine_voice(Play *p, int ped, Vec3 at, int dying); /* PEV_HURT / PEV_DIE */
void brine_fling(Play *p, Vec3 dir, f32 out, f32 up); /* Redbeard thrown up into the air (on foot) */
int brine_say_waiting(Play *p, Vec3 at, f32 vol); /* one of his lines, now (0: none in memory yet) */
int brine_where(Vec3 *at); /* 19-12: where he is (0: not out) */

#endif
