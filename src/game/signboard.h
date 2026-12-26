/* Round 71: the blank sign in front of the pirates' base (World.sign_at). {X} at it opens a big keyboard on the screen:
 * two short lines of text (A-Z, ÆØÅ, digits, a few marks), OK puts them on the sign. The text is kept in the save file
 * between games ("sign <1|2> <text>"). PC: a real keyboard types straight in (plat_text_mode). */
#ifndef BRW_SIGNBOARD_H
#define BRW_SIGNBOARD_H

#include "../core/arena.h"
#include "../core/vmath.h"
#include "../platform/platform.h"
#include "../world/world.h"

#define SIGN_LEN 14 /* letters per line */
#define SIGN_SCALE 1.3f /* the model (posts 6.1 from the middle, 7.7 high) is drawn this much bigger (worldgen's post walls follow) */

void signboard_init(Arena *a);
/* b: 0 the sign in front of the base, 1 the billboard on the town corner (16-12, World.bill_*, its text is saved too: "bill") */
void signboard_set(int b, const char *l1, const char *l2); /* UTF-8; characters the sign can't show are dropped */
void signboard_get(int b, int line, char *out, int cap);    /* line 0 / 1 as UTF-8 */
int signboard_near(const World *w, Vec3 p); /* 1 the sign, 2 the billboard, 0 neither */
void signboard_draw(const World *w, Vec3 eye, f32 now, int marker);
void billboard_draw(const World *w, Vec3 eye, f32 now, int marker); /* after the night tint: it shines */

void signboard_open(int b);
void signboard_close(void);
int signboard_is_open(void);
int signboard_update(const Input *in, f32 dt); /* 1 = OK (the sign has the new text), 2 = closed without a change */
int signboard_event(void); /* the last thing the keyboard did: 1 letter, -1 deleted, 2 full, 3 moved (0: nothing) */
void signboard_hud(int sw, int sh, f32 sc);
void signboard_test_type(const char *utf8); /* test: as if typed ('|' = the second line) */
/* 16-12: the number plate shop (plate.c) - the same keyboard, one line of at most PLATE_LEN, drawn as a plate. OK: 1 from
 * signboard_update and the text is in signboard_plate_text (UTF-8, "" = no plate) */
#define PLATE_LEN 7
void signboard_open_plate(const char *cur);
int signboard_is_plate(void); /* the keyboard open (or just closed) is the plate's */
void signboard_plate_text(char *out, int cap);
/* the letters (for the plates): which the keyboard can type (0 = none, lower case made upper) and their 3x5 / 5x5 pixels */
u32 signboard_char(u32 c);
const char *signboard_glyph(u32 ch, int *w);

#endif
