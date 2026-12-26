/* The spoken-line queue (round 37): every NPC line (people, pirates, chatter, police, the dragon, the freed pirate) goes
 * through one queue. One line at a time: a line is heard to the end, then a random pause of 1-3 s (about 2 on average)
 * before the next one - the pirates' base used to talk all the time, over each other. Lines that waited more than
 * SPEECH_STALE seconds are dropped (they no longer fit what is happening). Screams/ouch are not speech (they play at once).
 * Round 38: the queue holds at most 2 waiting lines (more are refused) and is ONLY for random NPC chatter; important
 * dialogue / dialogue with the player (shop, mercenary, angry driver, the freed pirate, a converted pirate) uses cut_in:
 * played at once, never refused.
 * Round 69e: up to SPEECH_VOICES (2) lines play at once, but never start together (the next start is 0.9-1.8 s after the last),
 * each voice takes a 1-3 s breath after its line, and up to 4 lines may wait in the queue. */
#ifndef BRW_SPEECH_H
#define BRW_SPEECH_H

#include "play.h"

void speech_update(Sfx *x, double now);  /* once a frame: notices the end of a line, starts the next after the pause */
int speech_free(const Sfx *x);        /* nobody talking, nothing waiting, the pause is over: a good moment for a line */
/* queue a random line from person ped (-1: nobody in particular). cut_in = important: stops the chatter, plays now */
extern f32 g_speech_slow; /* round 73: the NPCs' voices are drawn out while slow time is on (drive.c sets it) */
void speech_say(Sfx *x, const Sound *s, f32 vol, f32 pitch, f32 pan, int ped, int cut_in);
void speech_cancel(Sfx *x, int ped);  /* the person runs / is hit: his line stops, and his waiting lines go */

#endif
