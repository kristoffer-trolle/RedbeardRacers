/* Redbeard's fights: fists (always) and pistols picked up from fallen pedestrians,
 * his health, dropped weapons on the ground, bullet tracers and blood pools.
 *   Fire: F / left Ctrl / left mouse (pad: right trigger, Wii: d-pad down)
 *   Tab (on foot): switch weapon */
#ifndef BRW_COMBAT_H
#define BRW_COMBAT_H
#define NITRO_PRICE 8 /* round 69: Octan's nitro turbo (8 gold) */
#define HELI_PRICE 50 /* the Octan man: car -> helicopter */

#include "../core/arena.h"
#include "../audio/audio.h"
#include "actor.h"
#include "car.h"
#include "peds.h"

#define MAX_PICKUPS 64
#define MAX_TRACERS 12
#define HERO_HP 21.0f /* (100 until round 28, 50 until round 30, 30 until round 41: -30 % - weapons and power-ups count) */

enum { WPN_FIST, WPN_PISTOL, WPN_BOW, WPN_MINIGUN, WPN_KNIFE, WPN_BAZOOKA, WPN_LASER, WPN_MUSKET, WPN_SLIME, WPN_FREEZE, WPN_FLAME, WPN_SAW, WPN_PICK, WPN_COUNT }; /* (WPN_PICK, 21-12: the mine's pickaxe - only down there) */ /* (WPN_SAW: round 55h, the Ice Planet chainsaw - melee) */
enum { CSFX_PUNCH = 1, CSFX_PUNCH_HIT = 2, CSFX_SHOT = 4, CSFX_PICKUP = 8, CSFX_EMPTY = 16, CSFX_COIN = 32, CSFX_GLASS = 64, CSFX_MUSKET = 128, CSFX_FLAME = 256, CSFX_SAW = 512, CSFX_MOLO = 1024, CSFX_POW = 2048 }; /* (POW: a big-arm punch from the gym) */

typedef struct {
    int weapon;
    int mine_hit; Vec3 mine_f; /* 21-12: the pickaxe just struck (mine.c takes it: the block in front), facing mine_f */
    int amm[WPN_COUNT];     /* shots of each weapon (> 0: he has it; the sword: 1) - what each one does: k_wpn in combat.c */
    f32 wspot_wait[16];      /* the weapons at fixed spots (World.wspot): back this many seconds after he took one */
    struct { Vec3 p, v; f32 t; } blob[4];  /* slime gun: blobs flying in an arc */
    struct { Vec3 p; f32 t, gx, gz, depth; } slime[8]; /* (p.y: its rim's height in the middle; gx/gz: the slope it lies on;
                                                        * depth: how far its sides go down - into the ground everywhere) */    /* ... and the green puddles where they land: people slip, cars spin */
    f32 flame_t;            /* the flamethrower is spitting fire (drawn from flame_a to flame_b while > 0) */
    Vec3 flame_a, flame_b;
    int in_menu; /* in a shop / the designer: he can't be hurt (combat_damage) */
    int title;   /* 18-12: the title screen is on (title.c): nothing hurts him */
    f32 safe_t;  /* 16-12: just back on his feet (start again / knocked out): nothing hurts him for a while (he blinks gold) */
    Vec3 nf_a[8], nf_b[8];  /* round 62: soldiers' flamethrowers (drawn while nf_t > 0) */
    f32 nf_t[8], nf_w[8]; /* (nf_w: how thick, 1 = a flamethrower) */
    struct { Vec3 p, v; f32 t; } molo[6];  /* round 66: activists' molotov cocktails in the air */
    struct { Vec3 p; f32 t; } mfire[6];    /* ... and the fires where they broke */
    f32 mf_tick;                           /* (standing in one: a burn every 0.5 s) */
    int flame_new;          /* a burst just went out: the game sets fire to parked vehicles / police cars on it (flame_a..b) */
    int rocket_new;         /* a rocket was just fired: the game flies it (rocket_a, rocket_dir) */
    f32 big_look; Vec3 big_top; int rocket_big; /* how straight the camera looks at it (cosine); its shoulders (seen over the houses); the rocket is after it */
    Vec3 big_at; f32 big_r; /* a giant to aim at (kaiju.c): the middle of its body and how wide it is; 0: none */
    Vec3 rocket_a, rocket_dir;
    int shop_kind;          /* 0: market seller, 1: shop (sells the minigun), 2: pirate merchant (soldiers), 3: smith, 4: Octan */
    int pu_have[12]; /* (>= PU_COUNT) */
    int pu_last; f32 pu_t;  /* the power-up chosen last frame, seconds since it was */
           /* power-ups collected (kept; one of them can be active) */
    int chest_taken[MAX_CHESTS];
    f32 chest_wait[MAX_CHESTS];
    f32 cool, punch_t, aim_t, punched;
    f32 hp, hurt_t, dead_t; /* dead_t > 0: knocked out, respawn when it runs out */
    f32 armor, armor_hurt_t; /* 16-12: the knight's armour (armor.c): takes every hit while > 0, then it is gone */
    int armor_broke;         /* (set when it breaks: the game plays the clank and says so) */
    int armor_hit;           /* (set on each hit it takes: armor.c plays a metal clang) */
    int gold;
    int heli_paid; /* the Octan conversion was paid once: free from then on (saved, save.c) */
    int shop_open, shop_sel; /* the seller's menu */
    struct { Vec3 pos; int ammo, gold, wpn; f32 life; Vec3 lat; f32 lift; /* a big coin: so much higher than pos is the ground under its whole width (worked out at lat) */ } pick[MAX_PICKUPS];
    int npick;
    struct { Vec3 a, b; f32 t; int arrow; } tr[MAX_TRACERS];
    int ntr;
    Vec3 shot_a, shot_b; /* Redbeard's last bullet (props in its way break) */
    int nshot;
    char msg[256];  /* the message on the screen: "[ICON]"s and text (icons.h) */
    f32 msg_t;
    struct { Vec3 p; f32 t, s; } fx[6];        /* explosions (s = size: 1 car, ~3 bazooka) */
    struct { Vec3 p; f32 t, s; } magic[6];     /* the pirate musket's hit: a white puff and coloured sparkles (s: size, 1 normal) */
    struct { Vec3 p, v; f32 t, s; } haze[8];   /* a big gun's smoke at the muzzle */
    struct { Vec3 p; f32 yaw, t; int vis; } wreck[8]; /* burnt-out cars */
    struct { Vec3 p; f32 t, s; } pow[4];       /* 18-12: a big-arm punch (gym): a see-through little blast where the fist lands */
    f32 car_hp, car_hurt_t;                    /* the car Redbeard drives */
    f32 car_max;                               /* its full health (CAR_HP x the car type's k_hp; set by the game) */
    f32 hp_mul;                                /* the treasures: Redbeard's full health x this (+10 % each; 0 = 1) */
    struct { Vec3 p; int type; f32 wait; int fixed; } pu[44]; /* power-up bricks lying about (fixed: always at that place) */
    int npu, power;                            /* power: PU_* active (0 = none) */
    f32 power_t;
    f32 beat; /* round 72: the party music's beat (the speaker on his back pumps to it; set by the game) */
    struct { Vec3 p; f32 life; } mini[2]; /* rare little money safes somewhere in the world (a sum opens one: safe.c) */
    f32 mini_wait;
    int ammo_odd;    /* double-ammo power-up: every second shot is free */
    Vec3 car_at;     /* in the car: pick things up here (set by the game) */
    f32 shake;              /* camera shake (decays; the game shakes the camera by it) */
    f32 rumble, rumble_t;   /* a controller rumble asked for: strength 0..1 and seconds (the game sends it on) */
    Vec3 fx_at; f32 fx_sc; /* where the power-up effects go (him, or his car when he drives) and how big (set by the game) */
} Combat;
#define ARMOR_HP 64.0f /* the armour's health (his own: HERO_HP 21) */
#define ARMOR_PRICE 7
#define CAR_HP 5.2f /* (10 until round 30, 5 in round 30, 6.5 until round 41: -20 %) */
#define PAINT_PRICE 2 /* the paint shop (14-12: 2, before 3) */
#define ULTRA_PRICE 20 /* the pirate merchant: a huge pirate soldier with a minigun (one at a time) */
const char *combat_paint_name(int paint); /* 1..CAR_PAINTS-1 */
#define combat_base_hp(c) (HERO_HP * ((c)->hp_mul > 0 ? (c)->hp_mul : 1.0f)) /* with the treasures */
#define combat_max_hp(c) ((c)->power == PU_METAL ? 2.0f * combat_base_hp(c) : combat_base_hp(c)) /* double health power-up */
#define TORNADO_PRICE 3 /* the tornado power-up in the wind shop */
#define SLOW_PRICE 3 /* round 73: the slow-time power-up at the clockmaker's (16-12: 20 -> 3) */
#define SLOW_K 0.25f  /* how fast everything else goes while it is chosen */
enum { PU_NONE, PU_JUMP, PU_SPEED, PU_AMMO, PU_METAL, PU_GIANT, PU_SPEAKER, PU_SLOW, PU_TORNADO, PU_JET, PU_COUNT }; /* (PU_JET: jetpack.c) */
#define SLOW_ON 5.0f     /* slow time: this long slow, this long normal, and so on while it is chosen */
#define TORNADO_ON 10.0f /* the tornado (tornado.c): the same */
void combat_power_tick(Combat *c, f32 dt);  /* the chosen power-up's clock */
int combat_power_on(const Combat *c);       /* 1 = it works right now (slow time and the tornado work by turns, starting when chosen) */ /* SLOW: round 73, bought at the clockmaker's - everything but Redbeard at 25 % */ /* SPEAKER: round 72, bought in the party house - a speaker on his back */

void combat_init(Combat *c, Arena *a, const char *root);
void combat_reset(Combat *c); /* full health, fists, nothing on the ground */
const Sound *combat_saw_sound(Arena *a); /* round 55h: the chainsaw's sound (synthesized) */
/* on foot: fire / switch / pick up. Returns CSFX_* bits for the sounds to play. */
struct Traffic;
int combat_update(Combat *c, const World *w, Actor *hero, int on_foot, int fire, int fire_held, int switch_wpn, Peds *ps, struct Traffic *t, f32 dt);
/* 22-12: the money safes (World.chests, safe.c): the one he stands by (-1 none); its sum right - empty for SAFE_BACK s */
int combat_near_chest(const Combat *c, const World *w, Vec3 p);
void combat_take_chest(Combat *c, int i);
int combat_near_mini(const Combat *c, Vec3 p); /* the rare little ones on the paths */
void combat_take_mini(Combat *c, int k);
const Model *combat_chest_model(void); /* LEGO Racers' treasure chest (the dungeon's reward, most waves) */
int combat_gunshop_near(const World *w, Vec3 p);          /* 16-12: the gun shop display he stands at, or -1 */
int combat_gunshop_buy(Combat *c, const World *w, int i); /* 1 = bought (gold taken, the weapon in his hand) */
int combat_gunshop_have(const Combat *c, const World *w, int i); /* 21-12: a power-up he has already (not sold again) */
const char *combat_wpn_name(int wpn);                     /* "[PISTOL] PISTOL" */
void combat_tracer(Combat *c, Vec3 a, Vec3 b);
void combat_npc_flame(Combat *c, Vec3 a, Vec3 b);
void combat_thin_flame(Combat *c, Vec3 a, Vec3 b); /* the same, a thin one */
void combat_molotov(Combat *c, Vec3 from, Vec3 to); /* round 66: an activist lobs a burning bottle at 'to' */ /* round 62: a designed soldier's flamethrower burst */
void combat_arrow(Combat *c, Vec3 a, Vec3 b); /* an islander's arrow flying from a to b */
void combat_laser(Combat *c, Vec3 a, Vec3 b); /* a green laser beam (the space people's laser guns) */
void combat_drop(Combat *c, Vec3 p, int ammo);
void combat_drop_bought(Combat *c, Vec3 p, int armed);
void combat_drop_weapon(Combat *c, Vec3 p, int wpn, int ammo);
void combat_drop_gold(Combat *c, Vec3 p, int coins);
/* seller's menu: up/down move, buy = take the selected item. Returns 1 when something was bought,
 * 2 when a pirate soldier was paid for (the game hires him). */
int combat_shop(Combat *c, int up, int down, int buy);
/* choose the active power-up among those collected (dir +1 / -1; "none" is one of the choices) */
void combat_power_cycle(Combat *c, int dir);
void combat_kick(Combat *c, f32 shake, f32 rumble, f32 secs); /* game feel: shake the camera, rumble the pad */
void combat_damage(Combat *c, f32 dmg); /* Redbeard is hit */
void combat_draw_pickups(Combat *c, f32 time); /* the coins and guns lying about (before the people: they always show) */
void combat_gas(Vec3 p, f32 r, f32 t, f32 a); /* a see-through green cloud (r: its size, t: its age, a: 0-1) - late in the picture */
void combat_draw(Combat *c, const Actor *hero, int on_foot, const Peds *ps, f32 time);
void combat_hud(Combat *c, int sw, int sh, f32 sc, int on_foot);
void combat_markers(int on); /* 18-12: 0 = no arrows over things, no price tags (the title screen) */
int combat_markers_on(void);
void combat_marker(Vec3 p, f32 time);
void combat_marker_big(Vec3 p, f32 time, f32 k);
void combat_powerups_init(Combat *c, const World *w); /* scatter power-up bricks over the pavements */
/* pick-ups by Redbeard (on foot or in the car at p); applies the power to him and his car */
int combat_powerups(Combat *c, const World *w, Vec3 p, Actor *hero, Car *car, f32 dt);
void combat_ice_man(Vec3 p, f32 k); /* ... and round a figure (Redbeard, frozen by Shadow Redbeard) */
void combat_ice_car(const Mat4 *car_matrix, f32 frozen_t); /* the freeze gun's ice block round a car */
void combat_gunsmoke(Combat *c, Vec3 p, Vec3 dir); /* a tank's / a big gun's shot: a flash and thin, very see-through smoke */
void combat_magic(Combat *c, Vec3 p); /* the pirate musket's hit: white puff + coloured sparkles */
#define COIN_R(gold) (0.95f * (1.0f + 0.25f * (f32)((gold) - 1))) /* how big a coin worth so much is */
void combat_explode(Combat *c, Vec3 p);
void combat_explode_big(Combat *c, Vec3 p, f32 size); /* the bazooka: a comically big one */
void combat_magic_size(Combat *c, Vec3 p, f32 size);  /* the musket's magic, bigger (2.4: a pirate made) */
void combat_exhaust(Vec3 p, Vec3 back, f32 k, f32 time); /* round 69: nitro flames out of the back */
void combat_fireball(Vec3 p, f32 s); /* 17-12: one flickering flame (the burning-car fireball) s big - Basil-Brine's fire ring */
void combat_flames(Vec3 p, f32 time); /* a burning car */                 /* fireball + mushroom cloud */
void combat_wreck(Combat *c, Vec3 p, f32 yaw, int vis); /* leaves a black burnt-out car */ /* bobbing yellow arrow over someone you can talk to */

#endif
