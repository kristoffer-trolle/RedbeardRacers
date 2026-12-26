/* Round 72: the party house - its speakers pump and hop to the party song, the disco ball turns, the DJ's
 * records spin; everyone in and round the house dances (Peds dance zones), and round Redbeard when he wears the speaker
 * power-up (PU_SPEAKER, bought upstairs for 3 gold). The music itself is builds.c's (the song memory, mode 3). */
#ifndef BRW_PARTY_H
#define BRW_PARTY_H

#include "play.h"

#define PARTY_ZONE 30.0f /* round the house (the dance floor's middle): out onto the street a little */
#define PACK_ZONE 22.0f  /* round Redbeard with the speaker on his back (a little smaller) */

void party_init(Arena *a, const char *root);
void party_update(Play *p, f32 dt); /* before peds_update: the dance zones and the beat */
void party_draw(const Play *p);
#define PARTY_SPK_BACK 300.0f /* a smashed party speaker is back after 5 minutes */
int party_speaker(const World *w, int brk); /* brk is one of the house's two speakers */
int party_playing(const World *w); /* a speaker in the house still stands (both smashed: no music, no dancing there) */

#endif
