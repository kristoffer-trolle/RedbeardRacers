/* Traffic: AI cars on the island's ring road (World.lane, right-hand traffic) and the gangs' patrol cars. */
#ifndef BRW_TRAFFIC_H
#define BRW_TRAFFIC_H

#include "../world/world.h"
#include "car.h"

#define MAX_TRAFFIC 52
#define TAXI_MAX 3
#define TAXI_GOAL(n) (7 + (n)) /* (n: TrafficCar.taxi) */
#define KFOE_GOAL (8 + TAXI_MAX) /* the one after the Brickosaurus (kaijufoe.c) */
#define TRAFFIC_GOALS (9 + TAXI_MAX)
#define TAXI_DRIVER "vv" /* whose driver figure sits in them */

typedef struct {
    Vec3 pos;
    int dir;     /* +1 / -1 */
    f32 speed, cruise;
    f32 pad_t;   /* 19-12: > 0 = boosted by a speed pad (boostpad.c): cruise x 1.4 */
    f32 roll; /* distance driven (the wheels turn with it) */
    int model;   /* carvis index */
    f32 stun;    /* seconds of stopping after a bump */
    f32 waited;  /* seconds stuck behind something; after a while it squeezes past */
    int honked;  /* horn sounded for this wait */
    int hp;      /* 2 bullets or two good rams and it blows up */
    f32 rev_t;   /* > 0: backing up to get round something */
    f32 ghost;   /* > 0: impatient, drives through other AI cars for a moment (unlocks jammed junctions) */
    int on_lane; /* 1 = follows World.lane (the island's ring road) */
    f32 ls;      /* position along the lane in samples (on its road: World.lroad[road]) */
    int road;    /* which road (0 = the ring) */
    f32 turn_cd; /* no turning off for a moment after a junction */
    f32 bl_t, bl_dur, bl_yaw; /* round 37: a soft change of road / U-turn - from bl_pos/bl_yaw onto the lane over bl_dur s */
    Vec3 bl_pos;
    Vec3 fwd;    /* current heading */
    int active;
    int patrol;  /* World.patrol index + 1: a gang car circling its base, shooting at Redbeard */
    f32 pang, shoot_t;
    u8 hero_hit; /* 19-12: Redbeard damaged it (its bang is then his doing - else no police for the blast) */
    int angry;   /* shouted at whoever blocks the road (this wait) */
    int shot;    /* Redbeard shot at it: the driver gets out and shoots back */
    Vec3 boff, bvel; /* knocked about by a crash: offset from the lane (visual), its velocity */
    f32 byaw, bspin;
    int driver;  /* ped index + 1: the driver got out to sort it out */
    f32 skid_t, skid_turn, skid_spin; /* slime: out of control - slides on in a wandering direction, spinning round (s left) */
    Vec3 skid_v;
    f32 dents;    /* round 50: fist / sword blows add up here - each whole one costs a life (5 punches / 3 sword cuts kill a 2-life car) */
    f32 hit_t;    /* > 0: just struck - it flashes white */
    f32 pull;     /* 18-12: 0..1, pulled over onto the pavement for Redbeard in the police car with the siren on */
    f32 burn_t;   /* round 47: the flamethrower set it on fire - it stops, burns, and blows up when this runs out */
    f32 frozen_t; /* the freeze gun: > 0 = an ice block (melts during the last ICE_MELT s, then the car is gone) */
    Vec3 st_p;    /* 16-12: where it was when st_t started - st_t = seconds it has moved less than STUCK_MOVE from there */
    f32 st_t;     /*   (a queue somewhere out of sight: traffic_recycle puts it back near Redbeard) */
    int amb;      /* 19-12: the ambulance (ambulance.c) - drives in the traffic like the others; can be hijacked */
    int goal_on;  /*   on a call: it finds its way to Traffic.goal[goal_on - 1] by road (traffic_goto) ... */
    int arrived;  /*   ... and stands still there */
    f32 side, side_to, side_t; /* going round something in its way (the cars with goal_on): this far to the right (+) / left (-) of its lane,
                                * where that is heading, how long it stays there */
    f32 shove, shove_t, knock_t; /* pushed by Redbeard's car: this far aside (+: right), how long yet, and since the last hard knock */
    s8 shove_s;   /*   which way */
    u8 tries;     /*   how many times in a row (every other one: the other side) */
    f32 tank_yaw; /* a tank: its turret, against the hull */
    u8 tank;      /* 4: the one after the Brickosaurus (kaijufoe.c). 2, 3: the army's against the zombies (outbreak.c), goal slots 4, 5. 1: the military's tank (military.c): goal slot 2; hardly slowed, never frozen or skidding, a blast takes TANK_BLAST */
    u8 gov;       /* 1: the governor's car, 2: the king's (governor.c) - the way home is goal slot 1 / 3 (the ambulance: slot 0) */
    u8 resc;      /* 3: the police car after the Brickosaurus (kaijufoe.c). 1: the ambulance, 2: the police car that comes for the zombies (rescue.c): goal slots 6, 7 */
    u8 taxi;      /* 1.. : a taxi (taxi.c), goal slot TAXI_GOAL */
    f32 eaten_t;  /* > 0: a zombie ate the driver (zombie.c): it stands there empty this long */
    u8 held;      /* somebody carries it (noob.c): pos and fwd are his to set, until traffic_let_go / traffic_put_down */
    s16 civ;      /* 1 + the car it was before that: again when it is recycled */
} TrafficCar;

typedef struct Traffic {
    TrafficCar cars[MAX_TRAFFIC];
    int n;
    int cr_model;  /* Redbeard's racer (carvis index): not in traffic while he has it ... */
    int allow_cr;  /* ... but pirates drive one when his own is gone / far away (set by the game) */
    int pirate_drv; /* carvis whose driver (bj, the blue-coat pirate) sits in those */
    int siren;      /* 18-12: he drives the police car (siren going): everyone near pulls over onto the pavement (set by the game) */
    Vec3 goal[TRAFFIC_GOALS];   /* 19-12: where the cars with goal_on are going (slot 0 the ambulance, 1 the governor, 2 the tank, 3 the king, 4 and 5 the army, 6 and 7 rescue.c, then the taxis): road groad, sample gs; rdist = roads to go */
    int groad[TRAFFIC_GOALS];
    f32 gs[TRAFFIC_GOALS];
    u8 rdist[TRAFFIC_GOALS][16];
} Traffic;
#define TANK_BLAST 10
extern int blast_mul; /* peds.c: 2 (ROCKET_MUL) while a bazooka's rocket blows up, else 1: for all that stands more than one blast */
#define ROCKET_MUL 2
/* a blast / a fire: the end of an ordinary car */
static inline void traffic_wreck(TrafficCar *c) { if (c->tank) c->hp -= TANK_BLAST * blast_mul; else c->hp = 0; }
/* the racer prefix of whoever drives car k (the pirate in Redbeard's racer) */
const char *traffic_driver(const Traffic *t, int k);

/* exclude: carvis index never used for traffic (the player's own car) */
void traffic_spawn(Traffic *t, const World *w, int count, u32 seed, int exclude, Vec3 avoid);
/* Moves cars. player: the player's car or NULL (on foot). obst: other things to stop
 * for (parked cars, the player on foot). Cars never drive through each other. */
void traffic_update(Traffic *t, const World *w, Car *player, const Vec3 *obst, int nobst, f32 dt);
void traffic_blue_lamps(const Traffic *t, Vec3 eye, f32 now); /* the ambulance / police car on its way (after the screen tint) */
void traffic_draw(const Traffic *t, const Mat4 *view_proj, Vec3 eye, f32 max_dist);
Mat4 traffic_matrix(const TrafficCar *c);
/* Nearest AI car within `range` of p, or -1. */
int traffic_nearest(const Traffic *t, Vec3 p, f32 range);
/* test: number of traffic pairs closer than `d` (and to point p, if given) */
int traffic_overlaps(const Traffic *t, f32 d, const Vec3 *p);
/* cars far from the player (or gone) come back on a road near him, out of sight in the fog */
int traffic_uturn(Traffic *t, const World *w, int i);
/* the same place in the other lane, heading the other way; 0: another car is there */
int traffic_other_side(const Traffic *t, const World *w, int i, Vec3 *pos, Vec3 *fwd);
int traffic_put_down(Traffic *t, const World *w, int i); /* a held car: set down there; 0: no room */
void traffic_let_go(Traffic *t, const World *w, int i);  /* a held car: dropped, finds back to its own lane */
void traffic_make_way(Traffic *t, Vec3 p, f32 lo, f32 hi); /* the cars heading for p stop when they are lo..hi from it (call it every frame) */
/* cam_fwd: the camera's heading (new cars come in out of view); cars stuck in a queue out of his sight go too */
void traffic_recycle(Traffic *t, const World *w, Vec3 player, Vec3 cam_fwd);
void traffic_fill_road(Traffic *t, const World *w, Vec3 me, Vec3 eye, Vec3 cam_fwd, f32 dt); /* cars on the road he is on */
/* 19-12: car i (the ambulance) drives to the road point nearest goal (by the roads, choosing its way at junctions) and stops there:
 * TrafficCar.arrived. 0: no road near enough (within 65). */
int traffic_goto(Traffic *t, const World *w, int i, Vec3 goal);
void traffic_goal_off(Traffic *t, int i);
/* car i put on a road lo..hi from c (out of his view if it can): 1 if it found a place */
int traffic_place_near(Traffic *t, const World *w, int i, Vec3 c, f32 lo, f32 hi, Vec3 cam_fwd);
/* the gang cars (World.patrol): admirals' car, islanders' car */
void traffic_add_patrols(Traffic *t, const World *w);

#endif
