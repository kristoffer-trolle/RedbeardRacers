/* 18-12: the title screen after the loading screen. The game itself in the background: Redbeard stands still in
 * the pirate base, seen from high up like a drone circling him (over the palms and the towers), the shanty plays (streamed:
 * load/menu.bra), RØDSKÆG RACERS big at the top and "press a key". A key: the camera swoops down behind him and the game
 * starts. While it is on nothing hurts him, nobody attacks him and the event bosses wait (their clocks stand still).
 * Later: the language menu and other choices go here. */
#ifndef BRW_TITLE_H
#define BRW_TITLE_H
#include "../core/vmath.h"
#include "../platform/platform.h"

#include "../core/arena.h"
/* on: show it (not in test runs, unless BRW_TITLE=1); loads the announcer's "RØDSKÆG RACERS!" (sfx/title_voice.bra, our own voice +
 * reverb and echo: gamedata/stemmer/titel/LAES.txt) */
void title_init(Arena *a, const char *root, int on);
int title_on(void);                        /* the title or the swoop down: no input to the game, no HUD, he is safe */
void title_input(Input *in, f32 dt);       /* right after plat_poll: a key starts the swoop; the game gets no input */
/* after the game's camera: the drone's view instead (blended into the game's during the swoop) */
void title_camera(Vec3 hero, Vec3 *eye, Vec3 *target);
void title_draw(int sw, int sh, f32 sc, f32 big); /* in 2D: the name, the prompt, the fade in from black */
#endif
