/* Car radio: LEGO Racers' tunes in ~30 s pieces, and between them short silly news (spoken by
 * tools/tts/make_radio.py, files radio/<subject>_<n>.bra) about what Redbeard has been up to - "back to the music!".
 * Streamed (snd_mus_*, 21-12): a piece of the file at a time. */
#ifndef BRW_RADIO_H
#define BRW_RADIO_H

#include "../core/arena.h"

typedef struct {
    int adm, kni;   /* admirals / knights killed (cumulative) */
    int cars;       /* cars blown up */
    int kills;      /* people killed */
    int gold;       /* gold he has */
    int zone;       /* 0 city, 1 pirate town, 2 knights' district */
} RadioNews;

void radio_init(const char *root); /* (21-12: streamed - no buffer any more) */
/* vol: 0 = radio off (stops; the next time it starts with the next tune), else loudness of the music.
 * next: skip to the next tune */
/* ice: he is in an Ice Planet car / the spaceship - only the Ice Planet song (round 55) */
void radio_update(f32 dt, f32 vol, int next, const RadioNews *n);
/* 16-12: 1 = pirate radio (the pirate host bought in Radio Bricks' studio): radio/pirate_<n>.bra and the shanties instead */
void radio_pirate(int on);
/* a song of its own in the car instead of the radio (the taxi missions): music/<name>.bra, whole, again from loop_s; NULL = the radio.
 * {R} skips it as any tune. No such file: the radio goes on */
void radio_song(const char *name, f32 loop_s);
/* what is on now (for the HUD): tune name, or NULL during the news / off */

#endif
