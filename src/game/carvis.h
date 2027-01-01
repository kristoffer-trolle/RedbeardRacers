/* Car visuals: body + rigid-skinned wheel set + seated driver minifig.
 * Loaded from <data>/cars.txt (tools/ripper/cars.py). */
#ifndef BRW_CARVIS_H
#define BRW_CARVIS_H

#include "../asset/model.h"
#include "../asset/skeleton.h"

#define MAX_CARVIS 24
#define CARVIS_LAMPS 4

typedef struct {
    char prefix[8];
    Model *body, *wheels, *driver;
    Model *burnt; /* the body charred black, untextured (wrecks) */
    Model *flash;        /* round 50: the body in white (struck: it flashes), made when first needed */
    Model *metal_driver; /* the driver in polished silver (Redbeard with double health), made when first needed */
    Skeleton *wheel_skel, *driver_skel;
    Vec3 mount;   /* driver seat, car space */
    f32 radius;   /* wheel radius (from CHASSIS.CMB) */
    f32 lift;     /* raise the model so the lowest wheel point touches the ground */
    Mat4 wheel_bones[MAX_BONES], driver_bones[MAX_BONES]; /* bind poses, built once */
    Vec3 axle_c[MAX_BONES]; /* centre of each wheel bone's axle (car space): the wheels turn round it */
    Model *roller; Vec3 roller_c[4]; int nroller; /* round 55d: rollers instead of wheels (the ice buggy): one model, axle = z, drawn at
                                                  * each centre (car space) and turned by carvis_spin */
    Mat4 pre; int has_pre; /* round 55: the body drawn through this first (a ripped prop made a car: turned, scaled, on the ground) */
    Vec3 saw_c; f32 saw_r; /* a chainsaw in front (sawcar.c): the blade's middle in car space, its radius (0: none) */
    Model *turret; Vec3 turret_at; /* the tank: turns on the body (carvis_turret); its driver is inside, not drawn */
    Model *glass;         /* 29-12: its windscreen, drawn see-through after everything else */
    Vec3 lamp[CARVIS_LAMPS]; int nlamp; /* its blue lamps (on the body: carvis_body_xf) */
    f32 k_speed, k_accel, k_hp; /* how it drives: x the standard top speed / acceleration / car health (carvis.c k_class) */
    Arena *own; /* round 70: a built car's own arena (its paint / flash / burnt copies go there, freed with it); NULL = the main one */
} CarVis;

int carvis_load_all(Arena *a, const char *root); /* returns count */
/* the paint shop: 0 = own look, 1.. = green red blue yellow black white pink orange purple turquoise lime light-blue brown (solid LEGO colours, shading kept) */
#define CAR_PAINTS 14 /* (the save file takes up to 16) */
extern const u32 k_car_paint[CAR_PAINTS];
/* a picture the player drew (paintsign.c), repeated all over the body: paint CAR_ART + slot */
#define CAR_ART 32
#define CAR_ART_N 4
#define CAR_IS_ART(p) ((p) >= CAR_ART && (p) < CAR_ART + CAR_ART_N)
Model *carvis_paint_body(int vis, int paint); /* the body in that paint (made once, cached) */
Model *carvis_metal_driver(int vis);          /* the driver in silver (made once) */
Model *carvis_flash_body(int vis);            /* the body all white (a car struck by a fist / sword flashes; made once) */
int carvis_count(void); /* (the ripped cars only - traffic picks from these) */
/* round 70: cars built in the car builder (carbuild.c): vis CARVIS_CUSTOM + slot, prefix "u<slot>", the standard chassis' wheels, seat
 * and lift (carvis_custom_base) and Redbeard as the driver, with the built body. set: (re)made from body (in arena a, which the slot owns), returns the vis; clear: gone. */
#define CARVIS_CUSTOM 32
#define CARVIS_NCUSTOM 10
const char *carvis_custom_base(void);
int carvis_custom_set(int slot, Model *body, Arena *a);
void carvis_custom_clear(int slot);
int carvis_custom_named(int slot, Model *body, Arena *a, const char *prefix, f32 speed, f32 accel, f32 hp); /* (the police car) */
/* 22-12: the wheels of a built car - another racer's wheel set, each axle moved onto the standard chassis' axles (bigger wheels lift
 * the car). 0 = the standard ones (every car from before). Saved by number: only ever add to the end of the list (carvis.c). */
int carvis_nwheels(void);
const char *carvis_wheel_car(int w); /* the racer it comes from ("a", "jt" ...) */
void carvis_wheels_onto(CarVis *cv, int w); /* cv: a copy of the standard car (or a built car) - gets wheel set w */
void carvis_custom_wheels(int slot, int w);
#define CARVIS_TANK_SLOT (CARVIS_NCUSTOM - 1)
#define CARVIS_POLICE_SLOT (CARVIS_NCUSTOM - 2) /* (never a car builder slot: CB_SLOTS <= 6) */
#define CARVIS_AMBULANCE_SLOT (CARVIS_NCUSTOM - 3) /* 16-12 (CB_SLOTS <= 6) */
#define CARVIS_TAXI_SLOT (CARVIS_NCUSTOM - 4)
void carvis_custom_seat(int slot, f32 dx); /* the driver's seat this much further forward */
Vec3 carvis_seat(const CarVis *cv, const Mat4 *world); /* 16-12: the driver's seat (mount) in the world */
Mat4 carvis_body_xf(const CarVis *cv, const Mat4 *world); /* where the body is drawn (lifted onto the wheels) */
CarVis *carvis_get(int i);
int carvis_find(const char *prefix); /* -1 if none */
/* world: car origin on the ground. draw_driver: 0 for empty parked cars */
void carvis_draw(const CarVis *cv, const Mat4 *world, int draw_driver);
/* the wheels' roll angle (radians) for the next carvis_draw / carvis_draw_as only (then back to 0) */
void carvis_spin(f32 angle);
void carvis_turret(f32 yaw); /* the same for the tank's turret (against the body) */
void carvis_custom_turret(int slot, Model *turret, Vec3 at); /* no wheels of its own: the tracks are in the body */
void carvis_custom_glass(int slot, Model *glass, const Vec3 *lamp, int nlamp);
/* between these the windscreens are kept back and then drawn last (the figures behind them show through); else at once */
void carvis_glass_begin(void); /* once a frame, before the cars */
void carvis_glass_draw(void);
/* the car of cv with the driver of drv in its seat (Redbeard in a hijacked car) */
void carvis_draw_as(const CarVis *cv, const CarVis *drv, const Mat4 *world);
/* everything: body (NULL = its own; a paint copy), driver drv (NULL = none) drawn as drv_model (NULL = its own) */
void carvis_draw_ex(const CarVis *cv, const Model *body, const CarVis *drv, const Model *drv_model, const Mat4 *world);
/* only the wheels: rolled by roll, k times as big about their axles (the car builder's wheel screen; cv.wheels = NULL + carvis_draw_ex = the rest) */
void carvis_draw_wheels(const CarVis *cv, const Mat4 *world, f32 roll, f32 k);
extern f32 g_carvis_driver_wide; /* 16-12: > 1 = the driver drawn this much wider (Redbeard after burgers: the game sets it around his own car) */

#endif
