/* Round 70: the car builder at the Octan workshop - LEGO Racers' own bricks (menudata/piecedb/bricks.bpl, ripped from
 * LPIECEHI.LEB by tools/ripper/pieces.py) on Redbeard's chassis (CRchas0, a 10 x 6 stud grid), placed one by one
 * like in LEGO Racers: the brick drops onto the highest studs under it, 90 degree turns, take bricks off again. A finished
 * car is a CarVis of its own (carvis_custom_*: Redbeard's wheels and seat, the built body), so it drives, parks, saves,
 * gets painted and gets nitro like any other car. */
#ifndef BRW_CARBUILD_H
#define BRW_CARBUILD_H

#include "../core/arena.h"
#include "../core/vmath.h"
#include "../platform/platform.h"
#include "../world/world.h"

#define CB_PRICE 10      /* gold for a built car */
#define CB_MAX_BRICKS 64 /* (LEGO Racers' limit, the chassis not counted) */
#ifdef __3DS__
#define CB_SLOTS 4 /* built cars that can exist at once (each its own body in memory, 320 KB; 21-12: 3 -> 4) */
#else
#define CB_SLOTS 6
#endif
#define CB_GRID_W 10
#define CB_GRID_D 6

typedef struct { u8 piece, col; s8 x, y; u8 rot, h; } CbBrick; /* x, y: the corner (< 0: parts of it out over the side); h: plates above the grid's floor (worked out when placed) */
typedef struct { int n; CbBrick b[CB_MAX_BRICKS]; u8 chas, wheel; } CbDesign; /* chas (21-12): which chassis (carbuild.c's list, 0 = LR's plain DACHAS0 - every car from before);
                                                                * wheel (22-12): the wheel set (carvis_nwheels, 0 = the standard ones - every car from before) */

int carbuild_init(Arena *a, const char *root); /* the brick library (0: none - no builder) */
int carbuild_ready(void);

/* the built cars: slot k is the CarVis carvis_custom_vis(k) (carvis.h) */
int carbuild_make(int slot, const CbDesign *d); /* builds the body; returns its vis or -1 */
const CbDesign *carbuild_design(int slot);
int carbuild_make_police(void); /* 14-12: the police car (CarVis "po", carvis.h CARVIS_POLICE_SLOT); its vis or -1 */
int carbuild_make_tank(void); /* the military's tank (CarVis "tk", CARVIS_TANK_SLOT) with its turret; its vis or -1 */
int carbuild_make_taxi(void); /* the taxis (CarVis "tx", CARVIS_TAXI_SLOT); its vis or -1 */
int carbuild_make_ambulance(void); /* 16-12: the ambulance (CarVis "am", CARVIS_AMBULANCE_SLOT); its vis or -1 */
int carbuild_slot_of(int vis); /* -1: not a built car */

/* the save file: a design as hex text (and back; bricks that no longer fit are dropped) */
int carbuild_encode(const CbDesign *d, char *out, int cap);
int carbuild_decode(const char *s, CbDesign *d);

/* the menu */
void carbuild_open(void);
void carbuild_close(void);
void carbuild_forget_draft(void); /* a car was built: the next visit starts from an empty chassis (cancelling keeps nothing either) */
int carbuild_is_open(void);
int carbuild_update(const Input *in, f32 dt); /* 1 = BYG chosen, 2 = cancelled (closed) */
const CbDesign *carbuild_current(void);
void carbuild_draw3d(Vec3 eye, Vec3 fwd, f32 fovy, f32 aspect, f32 dt);
void carbuild_hud(int sw, int sh, f32 sc, int gold);
/* the Octan workshop's glass door: open 0 (shut) .. 1 (up under the ceiling) */
void carbuild_door_draw(const World *w, f32 open);
int carbuild_event(void); /* the last thing the menu did: 1 brick on, -1 brick off, 2 doesn't fit, 3 moved in the menu, 4 the warning (0: nothing) */

/* the export (BRW_BRICKSHEET, modelsheet.c) */
int carbuild_npieces(void);
const char *carbuild_piece_info(int p, int *w, int *d, int *type);
Model *carbuild_piece_model(Arena *a, int p);
/* a library brick by name as a world prop (worldgen.c bpl_prop; carbuild_init must have run) */
Model *carbuild_brick_model(Arena *a, const char *name, const char *col);
Model *carbuild_brick_flat(Arena *a, const char *name, const char *col, f32 keep); /* 21-12: only its top part */
Model *carbuild_brick_cut(Arena *a, const char *name, const char *col, int keep, f32 sc); /* 21-12: 1 = the brown shaft, 2 = a shield's plate */

#endif
