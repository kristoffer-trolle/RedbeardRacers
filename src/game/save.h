/* What survives closing the game: the vehicles parked on the pirates' car park (cars and Octan helicopters) and
 * whether the Octan conversion has been paid for. A small text file, versioned, read with validation (anything odd
 * is skipped, never trusted):
 *   BRWSAVE 1
 *   heli_paid 0|1
 *   car <carvis prefix> <x> <y> <z> <yaw> <heli 0|1|2|3 (2 = the dragon, 3 = the Ice Planet spaceship)> [<paint 0..6> [<nitro 0|1> [<plate>]]]   (version 1 files: no paint = own look; version 3: nitro;
 *                          version 7: the number plate, UTF-8, '_' for a space, '-' alone = none)
 *   bought <name>          (a bought base upgrade: cannon, fence, singer ...)
 *   flag <name>            (a permanent achievement: treasures, freed pirates)
 *   design <slot> <hex>    (version 4: a built car's bricks, carbuild_encode - before the cars, whose prefix is u<slot>)
 *   sign <1|2> <text>      (version 5: a line on the sign in front of the base, the rest of the line, UTF-8)
 *   bill <1|2> <text>      (version 6: a line on the billboard - always written, empty too: none = its first text)
 *   paint <row> <64 hex>   (version 8, 18-12: a row of the painted sign over the street - one hex digit a cell's colour)
 *   art <slot> <row> <64 hex>  (a row of the picture a car is painted with: the car's paint = 32 + slot)
 *   bank <gold>            (version 9, 19-12: the gold in Rødskæg Bank)
 *   statue <n>             (version 10, 20-12: gold coins given to the gold statue, 0..1000)
 *   math <n>               (the level at the sums, 0..40; an older game skips the line)
 * PC: brw_save.txt next to brw.exe (BRW_SAVE=<file> overrides), Wii: sd:/apps/brw/save.txt.
 * Test runs (BRW_SHOT) never read or write it unless BRW_SAVE is given. */
#ifndef BRW_SAVE_H
#define BRW_SAVE_H

#include "../core/base.h"
#include "../core/vmath.h"

#define SAVE_VERSION 10 /* (10: the gold statue, 20-12; 9: the bank account, 19-12) */ /* (8: the painted sign, 18-12; 7: number plates, 16-12; 3: nitro, round 69; 4: built cars' designs, round 70; 5: the sign's text, round 71; 6: the billboard, 16-12) */
#define SAVE_MAX_DESIGNS 8
#define SAVE_MAX_FLAGS 32
#define SAVE_MAX_CARS 40

typedef struct { char prefix[8]; Vec3 pos; f32 yaw; int heli, paint, nitro; char plate[16]; } SaveCar; /* plate: version 7 */
typedef struct {
    int heli_paid;
    int ncars;
    SaveCar cars[SAVE_MAX_CARS];
    int nflags;                     /* "bought cannon", "flag treasure_crown" ... (whole line after the keyword) */
    char flags[SAVE_MAX_FLAGS][32]; /* stored as "<keyword> <name>" */
    int ndesign; /* round 70: the cars built in the car builder that are kept (their car is on the car park): "design <slot> <hex>" */
    struct { int slot; char hex[700]; } designs[SAVE_MAX_DESIGNS];
    char sign[2][48]; /* round 71: the two lines on the sign in front of the base (UTF-8, "" = empty) - "sign <1|2> <text>" */
    char paint[32][65]; int paint_set; /* 18-12: the painted sign's picture ("paint <row> <hex>"; paint_set = the file had it) */
    u8 art[4][32][32]; int art_set; /* the cars' own paints (two cells a byte; art_set: a bit a slot) - "art <slot> <row> <hex>" */
    int bank; /* 19-12: the gold in the bank ("bank <n>") */
    int math; /* how far the player has come with the sums ("math <n>", mathclass.c) */
    int statue; /* 20-12: coins given to the gold statue ("statue <n>") */
    char bill[2][48]; int bill_set; /* 16-12: the billboard's two lines ("bill <1|2> <text>"; bill_set = the file had them) */
} SaveData;

int save_has(const SaveData *s, const char *flag);  /* e.g. save_has(s, "bought fence") */
void save_set(SaveData *s, const char *flag);

/* progress during ONE game ("flag treasure_crown", "flag cage_3" ...): kept through dying and starting again, not
 * written to the save file (only the parked vehicles are kept between games). prog_load/prog_store exist for
 * a time that might want it. */
int prog_has(const char *flag);
void prog_set(const char *flag);
void prog_load(const SaveData *s);
void prog_store(SaveData *s);

int save_read(SaveData *s);        /* 1 = a save was read (s is always set: empty on 0) */
int save_write(const SaveData *s); /* 1 = written */
int save_same(const SaveData *a, const SaveData *b);

#endif
