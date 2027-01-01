/* The game: Redbeard on foot or in a car (or an Octan helicopter) on the pirate island and its islets.
 * drive_run() loads everything and runs the frame: input, the player, the people (peds.c), traffic, combat, the
 * world's modules (police, dragon, cannons, space base, volcano: each its own file, given a Play), camera, drawing,
 * sound and the HUD. Controls: see keys.c (F1 / Back shows them for the controller in use).
 * Test hooks (env): BRW_SHOT, BRW_SPAWN, BRW_AUTODRIVE, BRW_TEST_* ... */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "../asset/meshbuild.h"
#include "../asset/model.h"
#include "../platform/platform.h"
#include "../render/render.h"
#include "../world/world.h"
#include "actor.h"
#include "car.h"
#include "carvis.h"
#include "game.h"
#include "../audio/audio.h"
#include "atmos.h"
#include "combat.h"
#include "peds.h"
#include "radio.h"
#include "keys.h"
#include "traffic.h"
#include "heli.h"
#include "nitro.h"
#include "boostpad.h"
#include "save.h"
#include "play.h"
#include "dragon.h"
#include "spaceship.h"
#include "iceplanet.h"
#include "spacebase.h"
#include "police.h"
#include "chatter.h"
#include "speech.h"
#include "trophies.h"
#include "raids.h"
#include "builds.h"
#include "bank.h"
#include "dungeon.h"
#include "mine.h"
#include "crusher.h"
#include "kindergarten.h"
#include "basefence.h"
#include "title.h"
#include "turret.h"
#include "designer.h"
#include "carbuild.h"
#include "signboard.h"
#include "paintsign.h"
#include "plate.h"
#include "toilet.h"
#include "gym.h"
#include "party.h"
#include "dj.h"
#include "volcano.h"
#include "foley.h"
#include "giga.h"
#include "rescue.h"
#include "portal.h"
#include "icons.h"
#include "worldcheck.h"
#include "shadow.h"
#include "bossarrow.h"
#include "chief.h"
#include "goblin.h"
#include "zombie.h"
#include "outbreak.h"
#include "taco.h"
#include "fish.h"
#include "noob.h"
#include "kaiju.h"
#include "parrot.h"
#include "jetpack.h"
#include "shopping.h"
#include "taxi.h"
#include "taximode.h"
#include "race.h"
#include "gunn.h"
#include "safe.h"
#include "statue.h"
#include "weather.h"
#include "governor.h"
#include "sawcar.h"
#include "mutant.h"
#include "brine.h"
#include "tornado.h"
#include "burger.h"
#include "armor.h"
#include "army.h"
#include "mathclass.h"
#include "ambulance.h"
#include "military.h"
#include "radiostation.h"
#include "lang.h"

#ifdef __3DS__
#ifdef BRW_N3DS
#define VIEW_DIST r_view_dist()
#else
#define VIEW_DIST 320.0f
#endif
static int g_pause_shot; /* 3DS: a screenshot this frame (L in the pause) */ /* (3DS: a slower GPU and CPU - and a small screen: the fog closes in sooner) */
#else
#ifdef BRW_GFX
#include "gfxmenu.h"
#include "../render/gfx.h"
#define VIEW_DIST gfx_view()
#else
#define VIEW_DIST 600.0f
#endif
#endif
#define FOG_START 10.0f
#define ENTER_RANGE 9.0f
static Vec3 g_dbg_eye, g_dbg_target; static f32 g_dbg_cam_k, g_dbg_fog0, g_dbg_fog1; static int g_dbg_bad; /* 20-12: the photo's state dump */
#define HPBAR_R 16.0f /* health bars over the people within this of him */


PlayerState G;

/* ---- the police: 20 people dead and two police cars come after Redbeard (own LEGO Town-style model) ---- */
/* breadth-first search from node a to node b along the roads: the node to drive to next (a couple of nodes along
 * the way, so the car follows the road smoothly), b itself when it is close, -1 when there is no way */
static HeliModels g_heli_m; /* the Octan helicopter's rotor and tail */
f32 play_rnd(f32 lo, f32 hi) { static u32 r = 99; r = r * 1664525u + 1013904223u; return lo + (hi - lo) * (f32)(r >> 8) / 16777216.0f; }




static f32 wrapf(f32 a) {
    while (a > 3.14159265f) a -= 6.2831853f;
    while (a < -3.14159265f) a += 6.2831853f;
    return a;
}

static int g_safe_test_n; /* (test BRW_TEST_SAFE=3: safes opened - wrong, right, wrong ...) */
Mat4 yaw_matrix(Vec3 pos, f32 yaw) {
    Vec3 f = v3(cosf(yaw), 0, -sinf(yaw)), s = v3_cross(f, v3(0, 1, 0));
    Mat4 m = {{f.x, 0, f.z, 0, 0, 1, 0, 0, s.x, s.y, s.z, 0, pos.x, pos.y, pos.z, 1}};
    return m;
}

/* city: start on foot next to the parked car; tracks: start driving */
/* on the pirates' car park (cars left there stay when he dies or starts again) */
int play_in_car_park(const World *w, Vec3 p) {
    for (int k = 0; k < w->nhpad; k++) { /* (the helicopter pads count as the car park: kept and saved) */
        Vec3 d = v3_sub(p, w->hpad[k]);
        if (w->hpad_roof[k] ? d.x * d.x + d.z * d.z < 12.0f * 12.0f && fabsf(d.y) < 5.0f /* (on a roof: not what stands down in the street) */
                            : d.x * d.x + d.z * d.z < 15.0f * 15.0f && fabsf(d.y) < 12.0f) return 1; /* (generous: a heli landed a bit off the ring counts) */
    }
    if (w->gar_hu > 0) { /* round 70: inside the Octan workshop */
        Vec3 d = v3_sub(p, w->gar_c), u = w->gar_u;
        if (fabsf(d.x * u.x + d.z * u.z) < w->gar_hu && fabsf(-d.x * u.z + d.z * u.x) < w->gar_hv && fabsf(d.y) < 6.0f) return 1;
    }
    if (w->park_hu <= 0) return 0;
    Vec3 d = v3_sub(p, w->park_c), u = w->park_u;
    f32 a = d.x * u.x + d.z * u.z, b = -d.x * u.z + d.z * u.x;
    return fabsf(a) < w->park_hu + 1.0f && fabsf(b) < w->park_hv + 1.0f && fabsf(d.y) < 8.0f;
}

static void spawn_player(const World *w, int on_foot, Vec3 pos, Vec3 fwd) {
    static Vec3 open[MAX_PARKED]; /* the cars whose locks he has opened (still where they stood: they stay open) */
    int nopen = 0;
    for (int i = 0; i < G.nparked; i++) if (!G.parked[i].locked) open[nopen++] = G.parked[i].pos;
    car_spawn(&G.car, w, pos, fwd);
    int keep = 0;
    for (int i = 0; i < G.nparked; i++) /* the cars on the car park stay (not a burning one); the rest are gone */
        if (play_in_car_park(w, G.parked[i].pos) && !G.parked[i].burning && keep < MAX_PARKED - 1) G.parked[keep++] = G.parked[i];
    G.nparked = keep;
    G.burn_parked = 0;
    G.burn_t = 0;
    G.heli = 0;
    if (on_foot) {
        G.in_car = 0;
        if (!TESTENV("BRW_NOCAR")) /* (test: no car parked beside him - indoors it was in the way) */
        G.parked[G.nparked] = (Parked){G.vis, v3_sub(G.car.pos, v3(0, 0.5f, 0)), G.car.yaw, 0, 0, G.paint, 0, G.nitro, {0}, 0}, memcpy(G.parked[G.nparked++].plate, G.plate, sizeof G.plate); /* (car_spawn drops it
                                                                                   * from 0.5 up - parked it stood in the air) */
        Vec3 side = v3_cross(v3(cosf(G.car.yaw), 0, -sinf(G.car.yaw)), v3(0, 1, 0));
        G.hero.pos = v3_add(G.car.pos, v3_scale(side, -7.0f));
        G.hero.yaw = G.car.yaw;
        if (w->spawn_hero.y != 0 && v3_len(v3_sub(pos, w->spawn)) < 1.0f) { /* the start place: his own spot, looking at the car */
            G.hero.pos = w->spawn_hero;
            Vec3 d = v3_sub(G.car.pos, G.hero.pos);
            G.hero.yaw = atan2f(-d.z, d.x); /* (yaw 0 = +x, forward = (cos, 0, -sin)) */
        }
        f32 th;
        GroundHit gh;
        if (world_ground(w, G.hero.pos.x, G.hero.pos.z, G.hero.pos.y + 3.0f, &gh)) G.hero.pos.y = gh.y;
        else if (world_terrain(w, G.hero.pos.x, G.hero.pos.z, &th, NULL)) G.hero.pos.y = th;
        G.hero.vel = v3(0, 0, 0);
    } else {
        G.in_car = 1;
    }
    spacebase_park_cars(w, &G); /* (the three space cars in the cavern are always there) */
    if (w->robin_on && carvis_find("rh") >= 0 && G.nparked < MAX_PARKED - 1) { /* round 69: Robin Hood's car at his tree */
        int there = 0;
        for (int i = 0; i < G.nparked; i++) there |= v3_len(v3_sub(G.parked[i].pos, w->robin_car)) < 4.0f;
        if (!there) G.parked[G.nparked++] = (Parked){carvis_find("rh"), w->robin_car, w->robin_car_yaw, 0, 0, 0, 0, 0, {0}, 1};
    }
    for (int k = 0; k < w->npol_car && G.nparked < MAX_PARKED - 1 && police_vis() >= 0; k++) { /* 18-12: the police station's two cars */
        int there = 0;
        for (int i = 0; i < G.nparked; i++) there |= v3_len(v3_sub(G.parked[i].pos, w->pol_car[k])) < 4.0f;
        if (!there) G.parked[G.nparked++] = (Parked){police_vis(), w->pol_car[k], w->pol_car_yaw[k], 0, 0, 0, 0, 0, {0}, 1};
    }
    for (int k = 0; k < w->npk_car && G.nparked < MAX_PARKED - 1 && carvis_count() > 0; k++) { /* 16-12: the car park house's cars */
        int there = 0;
        for (int i = 0; i < G.nparked; i++) there |= v3_len(v3_sub(G.parked[i].pos, w->pk_car[k])) < 4.0f;
        if (!there) G.parked[G.nparked++] = (Parked){(int)((k * 7u + 3u) % (u32)carvis_count()), w->pk_car[k], w->pk_yaw[k], 0, 0, 0, 0, 0, {0}, 1};
    }
    for (int i = 0; i < G.nparked; i++)
        for (int k = 0; k < nopen && G.parked[i].locked; k++) if (v3_len(v3_sub(G.parked[i].pos, open[k])) < 4.0f) G.parked[i].locked = 0;
}

/* round 55d: start again / back on the feet - on the Ice Planet (the portal's planet end is up there) where you come out of
 * the portal, with the car parked next to him; everywhere else the game's one spawn point by the pirates' base */
static void respawn(const World *w, int on_foot) {
    Vec3 at = G.in_car ? G.car.pos : G.hero.pos, pp = w->portal_p[1];
    if (pp.y > 300.0f && at.y > 300.0f) {
        spawn_player(w, on_foot, v3(pp.x + 9.0f, pp.y + 2.0f, pp.z + 14.0f), v3(0, 0, 1));
        if (on_foot) { /* (him just in front of the portal, looking away from it) */
            GroundHit gh;
            G.hero.pos = v3(pp.x, pp.y + 2.0f, pp.z + 6.0f);
            if (world_ground(w, G.hero.pos.x, G.hero.pos.z, G.hero.pos.y + 3.0f, &gh)) G.hero.pos.y = gh.y;
            G.hero.yaw = -1.5707963f;
        }
        LOG("respawn on the Ice Planet: %.0f %.1f %.0f", G.hero.pos.x, G.hero.pos.y, G.hero.pos.z);
        return;
    }
    spawn_player(w, on_foot, w->spawn, w->spawn_fwd);
}

/* which menu a seller has (combat.c k_menu): street seller 0, shop 1, pirate merchant 2, smith 3, Octan 4, painter 5 */
static int post_shop_kind(int role) {
    return role == POST_MERCHANT ? 2 : role == POST_SMITH ? 3 : role == POST_OCTAN ? 4 : role == POST_PAINTER ? 5 : role == POST_ICEMERCH ? 6 : role == POST_RECRUITER ? 7 : role == POST_TAILOR ? 8 : role == POST_CARBUILDER ? 9 : role == POST_CLOCKMAKER ? 10 : role == POST_PLATER ? 11 : role == POST_WINDMAN ? 12 : role == POST_ARTPAINTER ? 13 : role == POST_SHOPKEEPER;
}

/* how hard an enemy hits Redbeard: easy round the pirates' base, hard from the admirals (their fort is the
 * toughest place on the island), normal elsewhere */
static f32 danger(const World *w, const Peds *ps, int ped, Vec3 me) {
    if (w->pirate_home.y != 0) {
        Vec3 d = v3_sub(me, w->pirate_home);
        if (d.x * d.x + d.z * d.z < 220.0f * 220.0f) return 0.6f;
    }
    const Ped *pd = &ps->p[ped];
    f32 big = peds_hit_mul(ps, ped); /* big figs: 2x (a big pirate 3x) */
    if (pd->post && (w->posts[pd->post - 1].group & 63) == 0) return 1.5f * big;
    return big;
}

/* round 70: the Octan workshop's garage - inside it (margin: a little more round it) */
static int in_garage(const World *w, Vec3 p, f32 margin) {
    if (w->gar_hu <= 0) return 0;
    Vec3 d = v3_sub(p, w->gar_c), u = w->gar_u;
    return fabsf(d.x * u.x + d.z * u.z) < w->gar_hu + margin && fabsf(-d.x * u.z + d.z * u.x) < w->gar_hv + margin && fabsf(d.y) < 6.0f;
}
/* 16-12: the number plate shop - the car standing in its garage (index in G.parked, -1: none) and the one whose plate is being made */
/* the paint shop where one draws the pattern oneself: the car in its garage, and which of the CAR_ART_N pictures it gets - its own one
 * again, else one no car wears, else the one of the car furthest away (that car changes too) */
static int g_art_car = -1;
static int art_garage_car(const World *w) {
    int best = -1;
    f32 bd = 14.0f * 14.0f;
    for (int k = 0; k < G.nparked && w->art_c.y != 0; k++) {
        Vec3 d = v3_sub(G.parked[k].pos, w->art_c);
        if (d.x * d.x + d.z * d.z < bd && fabsf(d.y) < 5.0f && !G.parked[k].burning && G.parked[k].heli < 2) bd = d.x * d.x + d.z * d.z, best = k;
    }
    return best;
}
static int art_slot(int car, int *fresh) {
    f32 far[CAR_ART_N];
    int best = 0;
    *fresh = !CAR_IS_ART(G.parked[car].paint);
    if (!*fresh) return G.parked[car].paint - CAR_ART;
    for (int k = 0; k < CAR_ART_N; k++) far[k] = 1e30f;
    for (int k = 0; k < G.nparked; k++)
        if (CAR_IS_ART(G.parked[k].paint)) far[G.parked[k].paint - CAR_ART] = MIN(far[G.parked[k].paint - CAR_ART], v3_dist2_xz(G.parked[k].pos, G.parked[car].pos));
    for (int k = 1; k < CAR_ART_N; k++) if (far[k] > far[best]) best = k;
    return best;
}
static int g_plate_car = -1;
static int plate_garage_car(const World *w) {
    int best = -1;
    f32 bd = 13.0f * 13.0f;
    for (int k = 0; k < G.nparked && w->plate_c.y != 0; k++) {
        Vec3 d = v3_sub(G.parked[k].pos, w->plate_c);
        if (d.x * d.x + d.z * d.z < bd && fabsf(d.y) < 5.0f && !G.parked[k].burning && G.parked[k].heli == 0) bd = d.x * d.x + d.z * d.z, best = k;
    }
    return best;
}
static int garage_has_car(const World *w) {
    if (G.in_car && in_garage(w, G.car.pos, 0)) return 1;
    for (int i = 0; i < G.nparked; i++)
        if (!G.parked[i].burning && in_garage(w, G.parked[i].pos, 0)) return 1;
    return 0;
}
/* a built-car slot no car uses now (-1: all taken) */
static int free_car_slot(void) {
    for (int s = 0; s < CB_SLOTS; s++) {
        int vis = CARVIS_CUSTOM + s, used = G.in_car && G.vis == vis;
        for (int i = 0; i < G.nparked; i++) used |= G.parked[i].vis == vis;
        if (!used) return s;
    }
    return -1;
}

/* round 70: a built car that is kept: its bricks go in the save file too (before the cars) */
static void save_add_design(SaveData *s, int vis) {
    int slot = carbuild_slot_of(vis);
    if (slot < 0 || s->ndesign >= SAVE_MAX_DESIGNS) return;
    for (int i = 0; i < s->ndesign; i++) if (s->designs[i].slot == slot) return;
    s->designs[s->ndesign].slot = slot;
    carbuild_encode(carbuild_design(slot), s->designs[s->ndesign].hex, (int)sizeof s->designs[0].hex);
    s->ndesign++;
}

/* the save file (save.h): the vehicles on the car park + the Octan payment, as they are now */
static void save_collect(const World *w, SaveData *s) {
    memset(s, 0, sizeof *s);
    /* ONLY the vehicles on the car park and the heli pads (+ what save.h lists) are kept between games - nothing else
     * (freed pirates, purchases, the Octan payment live for one game: prog_* without saving) */
    for (int i = 0; i < G.nparked && s->ncars < SAVE_MAX_CARS; i++) {
        const CarVis *cv = carvis_get(G.parked[i].vis);
        if (!cv || !play_in_car_park(w, G.parked[i].pos) || G.parked[i].burning) continue;
        SaveCar *c = &s->cars[s->ncars++];
        memcpy(c->prefix, cv->prefix, sizeof c->prefix);
        c->prefix[sizeof c->prefix - 1] = 0;
        c->pos = G.parked[i].pos;
        c->yaw = G.parked[i].yaw;
        c->heli = G.parked[i].heli;
        c->paint = G.parked[i].paint;
        c->nitro = G.parked[i].nitro;
        memcpy(c->plate, G.parked[i].plate, sizeof c->plate);
    }
    if (G.in_car && fabsf(G.car.speed) < 1.0f && play_in_car_park(w, G.car.pos) && G.burn_t <= 0) save_add_design(s, G.vis);
    /* the vehicle he sits in, standing still on the car park (quitting from the driver's seat keeps it) */
    if (G.in_car && fabsf(G.car.speed) < 1.0f && play_in_car_park(w, G.car.pos) && s->ncars < SAVE_MAX_CARS && G.burn_t <= 0) {
        const CarVis *cv = carvis_get(G.vis);
        if (cv) {
            SaveCar *c = &s->cars[s->ncars++];
            memcpy(c->prefix, cv->prefix, sizeof c->prefix);
            c->prefix[sizeof c->prefix - 1] = 0;
            c->pos = G.car.pos;
            c->yaw = G.car.yaw;
            c->heli = G.heli;
            c->paint = G.paint;
            c->nitro = G.nitro;
            memcpy(c->plate, G.plate, sizeof c->plate);
        }
    }
    for (int i = 0; i < G.nparked; i++)
        if (play_in_car_park(w, G.parked[i].pos) && !G.parked[i].burning) save_add_design(s, G.parked[i].vis);
    for (int l = 0; l < 2; l++) signboard_get(0, l, s->sign[l], (int)sizeof s->sign[0]); /* round 71: the sign's text is kept too */
    for (int l = 0; l < 2; l++) signboard_get(1, l, s->bill[l], (int)sizeof s->bill[0]); /* 16-12: and the billboard's */
    s->bill_set = 1;
    s->bank = bank_balance(); /* 19-12: the bank account */
    s->statue = statue_coins(); /* 20-12: the gold statue */
    s->math = math_safe_level();
    s->art_set = 0;
    for (int i = 0; i < s->ncars; i++) if (CAR_IS_ART(s->cars[i].paint)) s->art_set |= 1 << (s->cars[i].paint - CAR_ART);
    for (int k = 0; k < CAR_ART_N; k++)
        for (int r = 0; r < 32 && (s->art_set >> k & 1); r++) {
            char hex[PS_CW + 1];
            paintsign_get_row(1 + k, r, hex);
            for (int x = 0; x < 32; x++) {
#define NIB(c) ((c) <= '9' ? (c) - '0' : (c) - 'a' + 10)
                s->art[k][r][x] = (u8)(NIB(hex[x * 2]) << 4 | NIB(hex[x * 2 + 1]));
#undef NIB
            }
        }
    s->paint_set = !paintsign_blank(0); /* 18-12: the painted sign's picture */
    for (int r = 0; r < 32 && s->paint_set; r++) paintsign_get_row(0, r, s->paint[r]);
}

/* back from the file: only cars the game still has (by prefix) that stand on today's car park */
static void save_apply(const World *w, const SaveData *s) {
    bank_set(s->bank); /* 19-12 */
    statue_set_coins(s->statue); /* 20-12 */
    math_set_level(s->math);
    signboard_set(0, s->sign[0], s->sign[1]); /* round 71 */
    if (s->bill_set) signboard_set(1, s->bill[0], s->bill[1]); /* 16-12 (none in the file: its first text, signboard_init) */
    for (int r = 0; r < 32 && s->paint_set; r++) paintsign_set_row(0, r, s->paint[r]); /* 18-12 */
    for (int k = 0; k < CAR_ART_N; k++)
        for (int r = 0; r < 32 && (s->art_set >> k & 1); r++) {
            char hex[PS_CW + 1];
            for (int x = 0; x < 32; x++) snprintf(hex + x * 2, 3, "%02x", s->art[k][r][x]);
            paintsign_set_row(1 + k, r, hex);
        }
    for (int i = 0; i < s->ndesign; i++) { /* round 70: the built cars first (their cars' prefixes are u<slot>) */
        CbDesign d;
        if (carbuild_decode(s->designs[i].hex, &d)) carbuild_make(s->designs[i].slot, &d);
    }
    for (int i = 0; i < s->ncars && G.nparked < MAX_PARKED - 1; i++) {
        int vis = carvis_find(s->cars[i].prefix);
        if (vis < 0 || !play_in_car_park(w, s->cars[i].pos)) { LOG("save: car %s skipped", s->cars[i].prefix); continue; }
        int dup = 0; /* (not on top of one already there - the start car) */
        for (int k = 0; k < G.nparked; k++) dup |= v3_len(v3_sub(G.parked[k].pos, s->cars[i].pos)) < 3.0f;
        if (dup) continue;
        G.parked[G.nparked] = (Parked){vis, s->cars[i].pos, s->cars[i].yaw, s->cars[i].heli, 0, s->cars[i].paint, 0, s->cars[i].nitro, {0}, 0};
        memcpy(G.parked[G.nparked++].plate, s->cars[i].plate, sizeof s->cars[i].plate);
    }
    int np = 0;
    int nn = 0, npl = 0;
    for (int i = 0; i < G.nparked; i++) np += G.parked[i].paint != 0, nn += G.parked[i].nitro != 0, npl += G.parked[i].plate[0] != 0;
    LOG("save: %d vehicles parked after loading (%d painted, %d with nitro, %d with a number plate)", G.nparked, np, nn, npl);
}

static u32 lerp_rgb(u32 a, u32 b, f32 t) {
    u32 r = 0;
    for (int sh = 0; sh <= 16; sh += 8) {
        f32 x = (f32)((a >> sh) & 255), y = (f32)((b >> sh) & 255);
        r |= (u32)CLAMP(x + (y - x) * t, 0.0f, 255.0f) << sh;
    }
    return r;
}

static f32 g_gdoor; /* round 70: the workshop's door, 0 shut .. 1 open */
#define NITRO_ON (G.nitro && G.heli <= 1) /* the car's or the helicopter's (not the dragon's, not the spaceship's) */
static f32 g_car_thr; /* round 69: the throttle this frame (the nitro's flames and roar) */

static int nearest_parked(Vec3 p, f32 range) {
    int best = -1;
    f32 bd = range * range;
    for (int i = 0; i < G.nparked; i++) {
        Vec3 d = v3_sub(G.parked[i].pos, p);
        if (G.parked[i].burning) continue; /* on fire */
        if (v3_dot(d, d) < bd) { bd = v3_dot(d, d); best = i; }
    }
    return best;
}

/* E pressed: get in (parked car, or hijack a traffic car) or get out */
static void enter_or_exit(Traffic *t, const World *w, Peds *ps) {
    if (G.in_car) {
        int air = G.heli && !G.car.on_ground; /* round 42: jump out of a flying helicopter / dragon - it sinks slowly down */
        if (fabsf(G.car.speed) > 12.0f && !air) { LOG("exit refused: speed %.1f (heli %d, stuck %.2f)", G.car.speed, G.heli, G.car.stuck_t); return; }
        if (G.nparked >= MAX_PARKED) { /* full: the oldest car left somewhere else (not on the car park) goes */
            int k = 0;
            while (k < G.nparked && play_in_car_park(w, G.parked[k].pos)) k++;
            if (k >= G.nparked) { /* (all on the car park: never stuck in the car - the oldest one goes) */
                k = 0;
                LOG("exit: all %d parked vehicles on the car park - the oldest goes", G.nparked);
            }
            for (; k + 1 < G.nparked; k++) G.parked[k] = G.parked[k + 1];
            G.nparked--;
        }
        G.parked[G.nparked] = (Parked){G.vis, G.car.pos, G.car.yaw, G.heli, 0, G.paint, air, G.nitro, {0}, 0};
        memcpy(G.parked[G.nparked++].plate, G.plate, sizeof G.plate);
        if (air) { /* he drops out beside it, keeping a little of its speed (the landing may hurt: fall damage) */
            Vec3 f = car_forward(&G.car), side = v3_cross(f, v3(0, 1, 0));
            G.hero.pos = v3_add(G.car.pos, v3_add(v3_scale(side, -5.0f), v3(0, -1.0f, 0)));
            G.hero.vel = v3(f.x * G.car.speed * 0.3f, 0, f.z * G.car.speed * 0.3f);
            G.hero.on_ground = 0;
            G.hero.yaw = G.car.yaw;
            G.in_car = 0;
            return;
        }
        Vec3 side = v3_cross(car_forward(&G.car), v3(0, 1, 0)), f = car_forward(&G.car);
        /* the driver's side - unless there is no floor there (the edge of a bridge): the other side, ahead, behind */
        Vec3 tries[4] = {v3_scale(side, -6.0f), v3_scale(side, 6.0f), v3_scale(f, 7.0f), v3_scale(f, -7.0f)};
        G.hero.pos = G.car.pos;
        for (int k = 0; k < 4; k++) {
            Vec3 p = v3_add(G.car.pos, tries[k]);
            GroundHit g;
            if (world_ground(w, p.x, p.z, G.car.pos.y + 3.0f, &g) && g.y > G.car.pos.y - 2.5f && g.y > w->sea_level) {
                G.hero.pos = v3(p.x, g.y, p.z);
                break;
            }
        }
        G.hero.yaw = G.car.yaw;
        G.hero.vel = v3(0, 0, 0);
        G.in_car = 0;
        return;
    }
    int pi = nearest_parked(G.hero.pos, ENTER_RANGE);
    int ti = t->n ? traffic_nearest(t, G.hero.pos, ENTER_RANGE) : -1;
    Car pcar;
    if (pi < 0 && ti < 0 && police_take(G.hero.pos, ENTER_RANGE, &pcar)) { /* 14-12: the police car is his now */
        G.vis = police_vis();
        G.heli = 0;
        G.paint = 0;
        G.nitro = 0;
        G.plate[0] = 0;
        car_spawn(&G.car, w, pcar.pos, car_forward(&pcar));
        G.in_car = 1;
        return;
    }
    if (pi >= 0) {
        Parked p = G.parked[pi];
        G.parked[pi] = G.parked[--G.nparked];
        G.vis = p.vis;
        G.heli = p.heli;
        G.paint = p.paint;
        G.nitro = p.nitro;
        memcpy(G.plate, p.plate, sizeof G.plate);
        car_spawn(&G.car, w, p.pos, v3(cosf(p.yaw), 0, -sinf(p.yaw)));
        G.in_car = 1;
    } else if (ti >= 0) { /* hijack: the driver is thrown out, the car is yours */
        TrafficCar *tc = &t->cars[ti];
        G.vis = tc->model;
        G.heli = 0;
        G.paint = 0;
        G.nitro = 0;
        G.plate[0] = 0;
        car_spawn(&G.car, w, tc->pos, tc->fwd);
        /* the driver is thrown out on the other side */
        Vec3 side = v3_cross(tc->fwd, v3(0, 1, 0));
        if (v3_dot(side, v3_sub(G.hero.pos, tc->pos)) > 0) side = v3_scale(side, -1.0f);
        const char *drv = traffic_driver(t, ti);
        if (tc->taxi) taxi_hijacked(ps, t, w, ti, v3_add(tc->pos, v3_scale(side, 5.0f))); /* (the passenger; the driver as in any car) */
        if (tc->amb) ambulance_hijacked(ps, t, ti, v3_add(tc->pos, v3_scale(side, 3.0f))); /* 19-12: its white driver jumps out */
        else if (tc->tank) military_hijacked(ps, t, ti, v3_add(tc->pos, v3_scale(side, 6.0f)));
        else if (tc->gov) governor_hijacked(ps, t, ti, v3_add(tc->pos, v3_scale(side, 3.0f))); /* 22-12: the governor jumps out, pistol out */
        else if (tc->eaten_t <= 0 && !tc->resc) peds_eject(ps, v3_add(tc->pos, v3_scale(side, 3.0f)), side, drv); /* (nobody in it) */
        tc->active = 0;
        G.in_car = 1;
    }
}

/* pieces of a smashed prop: n smaller copies tumble away from `at` in direction f */
static void spawn_debris(Model *m, Mat4 xf, Vec3 at, Vec3 f, f32 sp, int n) {
    static u32 dr = 77;
    for (int p = 0; p < n; p++) {
        dr = dr * 1664525u + 1013904223u;
        int s = G.ndeb < 24 ? G.ndeb++ : (int)(dr % 24);
        f32 v = fabsf(sp) * (0.35f + (f32)((dr >> 8) & 63) / 160.0f);
        G.deb[s].m = m;
        G.deb[s].xf = xf;
        G.deb[s].p = v3_add(at, v3((f32)((dr >> 4) & 7) - 3.5f, (f32)((dr >> 12) & 3), (f32)((dr >> 16) & 7) - 3.5f));
        G.deb[s].v = v3(f.x * v + (f32)((dr >> 20) & 15) - 7.5f, 8.0f + (f32)((dr >> 24) & 15), f.z * v + (f32)((dr >> 26) & 15) - 7.5f);
        G.deb[s].spin = 4.0f + (f32)((dr >> 6) & 7);
        G.deb[s].t = 1.6f;
    }
}

/* a street prop goes: hidden, its walls become go-through, (pieces fly) - back later when nobody looks */
static void hide_prop(World *w, int b) {
    __typeof__(w->brk[0]) *br = &w->brk[b];
    w->inst[br->inst].hidden = 1;
    br->wait = party_speaker(w, b) ? PARTY_SPK_BACK : 60.0f;
    for (int t = 0; t < br->nt; t++) if (w->tris[br->t0 + t].surf == 1) w->tris[br->t0 + t].surf = 3;
}
int smash_prop(World *w, int b, Vec3 f, f32 sp) {
    WorldInst *wi = &w->inst[w->brk[b].inst];
    if (wi->hidden) return 0;
    hide_prop(w, b);
    spawn_debris(wi->model, wi->xf, wi->pos, f, sp, 4);
    return 1;
}

/* how close the segment a-b comes to p */
static f32 seg_dist(Vec3 a, Vec3 b, Vec3 p) {
    Vec3 s = v3_sub(b, a), d = v3_sub(p, a);
    f32 t = CLAMP(v3_dot(d, s) / (v3_dot(s, s) + 1e-4f), 0.0f, 1.0f);
    return v3_len(v3_sub(d, v3_scale(s, t)));
}
int smash_signs(Peds *ps, Vec3 a, Vec3 b, f32 r, Vec3 f, f32 sp) {
    int n = 0;
    Mat4 m;
    struct Model *mo;
    if (peds_banner_at(ps, &m))
        for (int k = -1; k <= 1; k++) { /* (8 across: three points along it) */
            Vec3 q = m4_point(&m, v3(0, 1.5f, 2.8f * (f32)k));
            if (seg_dist(a, b, q) > r + 1.6f) continue;
            peds_banner_smashed(ps);
            spawn_debris((Model *)ps->banner, m, m4_point(&m, v3(0, 1.0f, 0)), f, sp, 5);
            n++;
            break;
        }
    for (int i = 0; i < MAX_STREET; i++) {
        if (!ps->p[i].sign || !peds_sign_at(ps, i, &m, &mo)) continue;
        if (seg_dist(a, b, m4_point(&m, v3(0, 6.6f, 0))) > r + 2.2f && seg_dist(a, b, m4_point(&m, v3(0, 2.6f, 0))) > r + 0.6f) continue; /* the board, the stick */
        ps->p[i].sign = 0;
        spawn_debris(mo, m, m4_point(&m, v3(0, 4.0f, 0)), f, sp, 3);
        n++;
    }
    if (n && TESTENV("BRW_LOGBLOCK")) LOG("signs: %d smashed", n);
    return n;
}

static f32 g_blast_self = 1.0f; /* how much of a blast Redbeard (and his vehicle) takes */
#define ROCKET_SELF 0.5f        /* his own bazooka: half */
void play_blast(Play *p, Vec3 c, f32 R, f32 size) {
    World *w = p->w;
    Peds *ps = p->peds;
    Traffic *tr = p->traffic;
    combat_explode_big(p->cmb, c, size);
    snd_play(p->sfx->boom, 1.0f, 0.55f, 0, 0);
    snd_play(p->sfx->boom, 0.8f, 0.8f, 0, 0);
    peds_alarm(ps, c, 120.0f);
    kaiju_blast(c, R, size);
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped *pd = &ps->p[i];
        Vec3 d = v3_sub(pd->a.pos, c);
        f32 dl = sqrtf(d.x * d.x + d.z * d.z) + 1e-3f;
        peds_area_src = 1;
        if (pd->active && pd->state != PED_DEAD && !peds_loyal(ps, i) && dl < R && fabsf(d.y) < R) peds_hurt(ps, i, 99, v3(d.x / dl, 0, d.z / dl), 45.0f); /* (not his pirates) */
        peds_area_src = 0;
    }
    for (int k = 0; k < tr->n; k++)
        if (tr->cars[k].active && v3_len(v3_sub(tr->cars[k].pos, c)) < R) traffic_wreck(&tr->cars[k]);
    police_blast(c, R);
    smash_signs(ps, c, c, R, v3(0, 0.5f, 0), 40.0f);
    for (int b = 0; b < w->nbrk; b++) {
        Vec3 d = v3_sub(w->brk[b].p, c);
        if (v3_len(d) < R) smash_prop(w, b, v3_norm(v3(d.x, 0.5f, d.z)), 40.0f);
    }
    f32 hd = v3_len(v3_sub(p->me, c));
    if (hd < 8.0f) { if (p->pl->in_car) p->cmb->car_hp -= g_blast_self * (p->pl->heli == 2 ? 0.1f * p->cmb->car_max : p->pl->heli == 3 ? 0.04f * p->cmb->car_max : 6.0f); /* (round 54: the ship's own lasers hardly) */ /* (the dragon: its own fire bombs only singe it, round 42) */ else combat_damage(p->cmb, g_blast_self * 60.0f * (1.0f - hd / 8.0f)); }
}

int figsheet_run(GameCtx *g, const char *dir);
int animsheet_run(GameCtx *g, const char *path);
int groupsheet_run(GameCtx *g, const char *dir);
int partsheet_run(GameCtx *g, const char *dir);
int modelsheet_run(GameCtx *g, const char *dir);
int bricksheet_run(GameCtx *g, const char *dir);

/* a big centred banner that always fits the screen (the Wii / 3DS are 4:3 / small): too wide -> two lines, split at
 * the space nearest the middle; still too wide -> smaller */
static void banner_fit(const char *t, f32 sw, f32 y, f32 sc, u32 col) {
    f32 maxw = sw * 0.94f;
    if (icon_text_width(t, sc) <= maxw) {
        icon_text_draw(t, (sw - icon_text_width(t, sc)) * 0.5f, y, sc, col);
        return;
    }
    char a[128], b[128];
    int n = (int)strlen(t), cut = -1;
    for (int i = 0; i < n && n < 127; i++)
        if (t[i] == ' ' && t[i - 1] != ']' && (cut < 0 || abs(i - n / 2) < abs(cut - n / 2))) cut = i; /* (not right after an icon) */
    if (cut < 0) { /* one long word: just smaller */
        f32 s2 = sc * maxw / icon_text_width(t, sc);
        icon_text_draw(t, (sw - icon_text_width(t, s2)) * 0.5f, y, s2, col);
        return;
    }
    memcpy(a, t, (size_t)cut);
    a[cut] = 0;
    snprintf(b, sizeof b, "%s", t + cut + 1);
    f32 wa = icon_text_width(a, sc), wb = icon_text_width(b, sc), w = MAX(wa, wb);
    if (w > maxw) sc *= maxw / w, wa = icon_text_width(a, sc), wb = icon_text_width(b, sc);
    icon_text_draw(a, (sw - wa) * 0.5f, y, sc, col);
    icon_text_draw(b, (sw - wb) * 0.5f, y + 9.5f * sc, sc, col);
}

int drive_run(GameCtx *g) {
    Arena *a = g->mem;
    size_t memmap_last = a->used; /* test BRW_MEMMAP: the arena each init takes */
#define MEMMAP(nm) do { if (TESTENV("BRW_MEMMAP")) LOG("memmap %-22s %6u KB", nm, (unsigned)((a->used - memmap_last) >> 10)); memmap_last = a->used; } while (0)
    if (TESTENV("BRW_FIGSHEET")) return figsheet_run(g, TESTENV("BRW_FIGSHEET"));
    if (TESTENV("BRW_GROUPSHEET")) return groupsheet_run(g, TESTENV("BRW_GROUPSHEET")); /* test: every figure, by group */
    if (TESTENV("BRW_PARTSHEET")) return partsheet_run(g, TESTENV("BRW_PARTSHEET")); /* test: the create-a-racer parts */
    if (TESTENV("BRW_ANIMSHEET")) return animsheet_run(g, TESTENV("BRW_ANIMSHEET")); /* test: the walk cycle, side view */
    if (TESTENV("BRW_MODELSHEET")) return modelsheet_run(g, TESTENV("BRW_MODELSHEET"));
    if (TESTENV("BRW_BRICKSHEET")) return bricksheet_run(g, TESTENV("BRW_BRICKSHEET")); /* test: the car builder's bricks */
    memset(&G, 0, sizeof G);
    carvis_load_all(a, g->root);
    MEMMAP("carvis_load_all");
    carbuild_init(a, g->root); /* round 70: the car builder's bricks */
    MEMMAP("carbuild_init");
    signboard_init(a);         /* round 71: the sign in front of the base */
    MEMMAP("signboard_init");
    paintsign_init(a);         /* 18-12: the painted sign over the street */
    MEMMAP("paintsign_init");
    plate_init(a);             /* 16-12: the number plates */
    MEMMAP("plate_init");
    police_init(a);
    MEMMAP("police_init");
    taxi_init();
    taximode_init(a);
    ambulance_init(); /* 16-12: the ambulance (its car of bricks) */
    MEMMAP("ambulance_init");
    military_init(a); /* the military's tank (bricks too) */
    MEMMAP("military_init");
    heli_init(&g_heli_m, a);
    MEMMAP("heli_init");
    builds_init(a, g->root);
    MEMMAP("builds_init");
    turret_init(a);
    MEMMAP("turret_init");
    trophies_init(a, g->root); /* treasures and caged pirates (round 36) */
    MEMMAP("trophies_init");
    dragon_init(a, g->root);
    kaiju_init(a, g->root);
    parrot_init(a, g->root);
    jetpack_init(a, g->root);
    MEMMAP("dragon_init");
    iceplanet_init(a); /* round 55c: the snow storm */
    MEMMAP("iceplanet_init");
    ship_init(a, g->root);
    MEMMAP("ship_init");
    volcano_init(a);
    MEMMAP("volcano_init");
    party_init(a, g->root);
    MEMMAP("party_init");
    dj_init_models(a); /* round 74b */
    MEMMAP("dj_init_models");
    portal_init(a, g->root); /* round 51: the portals + the Ice Planet man */
    MEMMAP("portal_init");
    dungeon_init(a, g->root); /* 19-12 */
    MEMMAP("dungeon_init");
    race_init(a); /* 20-12: the island race */
    MEMMAP("race_init");
    statue_init(a); /* 20-12: the gold statue (prototype, BRW_STATUE) */
    MEMMAP("statue_init");
    kindergarten_init(a, g->root); /* 19-12: Rødskæg Børnehave */
    MEMMAP("kindergarten_init");
    G.vis = carvis_find("cr"); /* Redbeard's own car */
    const char *tc = TESTENV("BRW_TEST_CAR"); /* test: drive this car prefix */
    if (tc && carvis_find(tc) >= 0) G.vis = carvis_find(tc);
    if (tc && !strcmp(tc, "tank") && military_vis() >= 0) G.vis = military_vis();
    if (TESTENV("BRW_TEST_DESIGN")) { /* test: drive a built car (carbuild_encode hex, as in the save file) */
        CbDesign d;
        int v = carbuild_decode(TESTENV("BRW_TEST_DESIGN"), &d) ? carbuild_make(0, &d) : -1;
        if (v >= 0) G.vis = v;
    }
    if (!actor_init(&G.hero, a, g->root, "menudata/circuit1/guy1.brm", "cr_"))
        LOG("no Redbeard figure (menudata/circuit1/guy1) - on foot disabled");
    int have_hero = G.hero.model && G.hero.skel;
    static Traffic traffic;
    static Peds peds;
    { size_t m0 = arena_mark(a); peds_init(&peds, a, g->root); LOG("pedestrians: %u KB for the figures (+ %u KB static)", (unsigned)((arena_mark(a) - m0) >> 10), (unsigned)(sizeof peds >> 10)); }
    MEMMAP("peds_init");
    if (have_hero) { peds_outfit_init(&G.hero, a); peds_outfit_default(G.outfit); } /* round 65: the clothes shop (his own clothes to start with) */
    if (have_hero && TESTENV("BRW_WEAR")) { /* test: Redbeard dressed like this from the start (hat,shirt,trousers as in the shop) */
        int v[OUT_ROWS] = {0}; /* (hat,face,shirt,trousers) */
        sscanf(TESTENV("BRW_WEAR"), "%d,%d,%d,%d,%d", &v[0], &v[1], &v[2], &v[3], &v[4]); /* (+ paint, 20-12) */
        for (int k = 0; k < OUT_ROWS; k++) G.outfit[k] = (u8)(v[k] % peds_outfit_count(k));
        peds_outfit_wear(&G.hero, G.outfit);
    }
    atmos_init(a);
    MEMMAP("atmos_init");
    weather_init(a, g->root, g->shot != 0); /* 22-12: tropical / overcast days, rain, storms */
    MEMMAP("weather_init");
    extern Vec3 g_atmos_eye;
    /* day and night: a whole day takes DAY_LENGTH seconds, the game starts in the morning.
     * BRW_TIME=0..1 fixes the time of day (0.5 = noon, 0 = midnight) */
    f32 tod = TESTENV("BRW_TIME") ? (f32)atof(TESTENV("BRW_TIME")) : 0.33f;
    int tod_fixed = TESTENV("BRW_TIME") != NULL;
    static Combat cmb;
    extern const World *g_combat_world;
    static const World *last_pu_world;
    combat_init(&cmb, a, g->root);
    gunn_init(a); /* 22-12: Ben Gunn's cheese and its puddle */
    safe_init(a); /* 22-12: the money safes */
    MEMMAP("combat_init");
    if (have_hero) actor_make_metal(&G.hero, a); /* for the "invincible" power-up */
    if (TESTENV("BRW_GIVE_BAZOOKA")) { /* test: start with the bazooka */
        cmb.amm[WPN_BAZOOKA] = 10;
        cmb.weapon = WPN_BAZOOKA;
    }
    if (TESTENV("BRW_GIVE_LASER")) { /* test: start with a laser gun */
        cmb.amm[WPN_LASER] = 20;
        cmb.weapon = WPN_LASER;
    }
    if (TESTENV("BRW_GIVE_SAW")) { /* test: start with the Ice Planet chainsaw (round 55h) */
        cmb.amm[WPN_SAW] = 1;
        cmb.weapon = WPN_SAW;
    }
    if (TESTENV("BRW_GIVE_SWORD")) { /* test: start with the sword */
        cmb.amm[WPN_KNIFE] = 1;
        cmb.weapon = WPN_KNIFE;
    }
    if (TESTENV("BRW_GIVE_SPECIAL")) { /* test: start with the special guns (1 musket, 2 slime, 3 freeze) */
        int k = atoi(TESTENV("BRW_GIVE_SPECIAL"));
        int wp = k == 1 ? WPN_MUSKET : k == 2 ? WPN_SLIME : k == 4 ? WPN_FLAME : WPN_FREEZE; /* (4: the flamethrower) */
        cmb.amm[wp] = TESTENV("BRW_SPECIAL_AMMO") ? atoi(TESTENV("BRW_SPECIAL_AMMO")) : 10;
        cmb.weapon = wp;
    }
    if (TESTENV("BRW_GIVE_PISTOL")) { /* test: start with a pistol */
        cmb.amm[WPN_PISTOL] = 30;
        cmb.weapon = WPN_PISTOL;
    }
    /* sound effects from LEGO Racers */
    static Sfx X;
    memset(&X, 0, sizeof X);
    X.ch_lava = X.ch_engine = X.ch_surf = X.ch_skid = X.ch_cr = X.ch_wind = X.ch_crick = X.ch_traffic = X.chant_ch = X.speech_ch[0] = X.speech_ch[1] = X.ch_siren = X.ch_rotor = X.ch_nitro = -1;
    for (int i = 0; i < MAX_PEDS; i++) X.say_ch[i] = -1;
    LOG("arena before the sounds: %u KB used", (unsigned)(a->used >> 10));
    snd_keep = 12000u << 10; /* (the world is built after the sounds: it needs ~11.5 MB of the arena now - 16-12: 9 MB was too little,
                              * the 3DS ran out of memory while building the island) */
    if (snd_init()) {
        X.engine = snd_load(a, g->root, "gamedata/common/engine.bra");
        X.hitcar = snd_load(a, g->root, "gamedata/common/hitcar.bra");
        X.hitenv = snd_load(a, g->root, "gamedata/common/hitenv.bra");
        X.skid = snd_load(a, g->root, "gamedata/common/skid.bra");
        for (int i = 0; i < 6; i++) {
            char p[64];
            snprintf(p, sizeof p, "gamedata/common/horn%02d.bra", i + 1);
            X.horn[i] = snd_load(a, g->root, p);
        }
        X.gull[0] = snd_load(a, g->root, "gamedata/racec0r1/gull1.bra");
        X.gull[1] = snd_load(a, g->root, "gamedata/racec0r1/gull2.bra");
        X.surf = snd_load(a, g->root, "gamedata/racec0r1/surf.bra");
        /* pedestrians' "ouch": negative lines of a few racers */
        static const char *vl[] = {"jt_n00", "jt_n04", "jt_n11", "kk_n", "ad_n13", "ad_n33", "al_n03", "al_n07",
                                   "bb_n05", "bb_n18", "gs_n", "pm_n", "rr_n", "ss_n", "vv_n", "ww_n"};
        for (int i = 0; i < 16; i++) {
            char p[64];
            if (strlen(vl[i]) > 4) {
                snprintf(p, sizeof p, "gamedata/voices/%s.bra", vl[i]);
                if ((X.voice[X.nvoice] = snd_load(a, g->root, p))) X.nvoice++;
            } else { /* the first take of that racer we can find */
                for (int k = 0; k < 60; k++) {
                    snprintf(p, sizeof p, "gamedata/voices/%s%02d.bra", vl[i], k);
                    if ((X.voice[X.nvoice] = snd_load(a, g->root, p))) {
                        X.nvoice++;
                        break;
                    }
                }
            }
        }
        X.shot = snd_load(a, g->root, "gamedata/common/cansht.bra");
        X.burn = snd_load(a, g->root, "gamedata/racec2r2/burn.bra"); /* (the flamethrower) */
        X.bullet_hit = snd_load(a, g->root, "gamedata/common/canhit.bra");
        X.swish = snd_load(a, g->root, "gamedata/racec0r0/penswish.bra");
        X.saw = combat_saw_sound(a);
        X.punch = snd_load(a, g->root, "gamedata/racec0r0/penhit.bra");
        X.coin = snd_load(a, g->root, "gamedata/common/enhbonus.bra");
        X.boom = snd_load(a, g->root, "gamedata/racec0r3/boom1.bra");
        if (!X.boom) X.boom = snd_load(a, g->root, "gamedata/common/octexp0.bra");
        /* Redbeard's own lines: n = ouch / annoyed, p = happy */
        static const char *crn[] = {"cr_n02", "cr_n09", "cr_n16", "cr_n32", "cr_n34", "cr_n50"};
        static const char *crp[] = {"cr_p05", "cr_p13", "cr_p16", "cr_p17", "cr_p20", "cr_p36"};
        for (int i = 0; i < 6; i++) {
            char p[64];
            snprintf(p, sizeof p, "gamedata/voices/%s.bra", crn[i]);
            if ((X.cr_n[X.ncr_n] = snd_load(a, g->root, p))) X.ncr_n++;
            snprintf(p, sizeof p, "gamedata/voices/%s.bra", crp[i]);
            if ((X.cr_p[X.ncr_p] = snd_load(a, g->root, p))) X.ncr_p++;
        }
        /* pedestrians' taunts / chatter: happy lines of the other racers */
        static const char *tl[] = {"jt_p", "kk_p", "ad_p", "al_p", "bb_p", "gs_p", "pm_p", "rr_p", "ss_p", "vv_p",
                                   "ww_p", "bj_p", "gb_p", "lh_p", "sk_p", "tc_p"};
        for (int i = 0; i < 16; i++)
            for (int k = 0; k < 60; k++) {
                char p[64];
                snprintf(p, sizeof p, "gamedata/voices/%s%02d.bra", tl[i], k);
                if ((X.taunt[X.ntaunt] = snd_load(a, g->root, p))) {
                    X.ntaunt++;
                    break;
                }
            }
        X.cr_t = 8.0f;
        static const char *vg_name[VG_COUNT] = {"pir", "isl", "adm", "kng", "skl", "spc", "kni", "bas", "str", "mys", "shp", "dem", "pol", "bmb", "rob", "hex", "skd", "gun", "bcm", "bcf", "zom", "nob"};
        /* round 69e: the spoken lines stream (voicebank.h): one line per set now, the rest while playing */
#if defined(__3DS__) && !defined(BRW_N3DS)
        vb_init(a, g->root, 2560u << 10); /* (more would mean more to read from the slow card at the start) */
#elif defined(GEKKO)
        vb_init(a, g->root, 3u << 20); /* (Wii lines are 12 kHz) */
#else
        vb_init(a, g->root, 9u << 20); /* (every set has its line ready: ~7 MB) */
#endif
        for (int s = 0; s < VG_COUNT; s++)
            for (int m = 0; m < 2; m++) {
                char f[48];
                snprintf(f, sizeof f, "voices_tts/%s_%c%%d.bra", vg_name[s], m ? 'a' : 'n');
                X.vo[s][m] = vb_set(f, 32);
                X.nvo[s][m] = vb_count(X.vo[s][m]);
            }
        X.dmf = vb_set("voices_tts/dmf_n%d.bra", 32), X.ndmf = vb_count(X.dmf);
        X.blk = vb_set("voices_tts/blk_%d.bra", 32), X.nblk = vb_count(X.blk);
        for (int k = 0; k < 8; k++) {
            char p[64];
            snprintf(p, sizeof p, "voices_tts/fear_%d.bra", k);
            if ((X.fear[X.nfear] = snd_load(a, g->root, p))) X.nfear++;
        }
        for (int k = 0; k < 6; k++) {
            char p[64];
            snprintf(p, sizeof p, "voices_tts/slm_%d.bra", k);
            if ((X.slm[X.nslm] = snd_load(a, g->root, p))) X.nslm++;
        }
        for (int k = 0; k < 6; k++) {
            char p[64];
            snprintf(p, sizeof p, "voices_tts/arr_%d.bra", k);
            if ((X.arr[X.narr] = snd_load(a, g->root, p))) X.narr++;
        }
        X.wind = snd_load(a, g->root, "gamedata/racec0r2/wind05.bra");
        X.siren = snd_load(a, g->root, "voices_tts/siren.bra");
        X.rotor = heli_sound(a);
        X.nitro = nitro_sound(a);
        X.crick = snd_load(a, g->root, "gamedata/racec0r0/crick.bra");
        X.jungle[0] = snd_load(a, g->root, "menudata/circuit2/tropbir2.bra");
        X.jungle[1] = snd_load(a, g->root, "menudata/circuit5/tropbird.bra");
        X.jungle[2] = snd_load(a, g->root, "gamedata/racec0r0/bird2.bra");
        X.frog = snd_load(a, g->root, "gamedata/racec0r0/frog2.bra");
        X.kk = snd_load(a, g->root, "menudata/circuit2/kk_p05.bra");
        X.lava = snd_load(a, g->root, "gamedata/racec0r3/lava.bra");
        X.laugh[0] = snd_load(a, g->root, "gamedata/voices/vb_p17.bra");
        X.laugh[1] = snd_load(a, g->root, "menudata/circuit7/rr_p25.bra");
        X.magic = snd_load(a, g->root, "menudata/circuit6/matrlize.bra");
        X.beam = snd_load(a, g->root, "menudata/circuit6/trnsbeam.bra");
        X.door = snd_load(a, g->root, "menudata/sounds/blddoor1.bra");
        X.confirm = snd_load(a, g->root, "menudata/sounds/confirm.bra");
        X.cancel = snd_load(a, g->root, "menudata/sounds/cancel.bra");
        X.drill = snd_load(a, g->root, "menudata/sounds/testdrve.bra");
        {
            const Sound *l64[] = { X.jungle[0], X.jungle[1], X.jungle[2], X.frog, X.kk, X.lava, X.laugh[0], X.laugh[1], X.magic, X.beam, X.door, X.confirm, X.cancel, X.drill };
            int n64 = 0;
            for (int k = 0; k < 14; k++) n64 += l64[k] != NULL;
            LOG("sounds: %d of 14 extra (jungle, lava, laughs, magic, menus...)", n64);
        }
        foley_init(a, g->root); /* 16-12: footsteps, water, jumps, ladder, doors */
        toilet_init_sound(a, g->root);
        X.owl = snd_load(a, g->root, "gamedata/racec0r0/owl1.bra");
        for (int k = 0; k < 3; k++) {
            char p[64];
            snprintf(p, sizeof p, "gamedata/racec0r0/bird%d.bra", k + 1);
            X.bird[k] = snd_load(a, g->root, p);
        }
        for (int k = 0; k < 4; k++) {
            char p[64];
            snprintf(p, sizeof p, "voices_tts/meow_%d.bra", k);
            if ((X.meow[X.nmeow] = snd_load(a, g->root, p))) X.nmeow++;
        }
        X.drv = vb_set("voices_tts/drv_%d.bra", 32), X.ndrv = vb_count(X.drv);
        X.dpr = vb_set("voices_tts/dpr_%d.bra", 32), X.ndpr = vb_count(X.dpr);
        X.mrc = vb_set("voices_tts/mrc_%d.bra", 32), X.nmrc = vb_count(X.mrc);
        X.ocb[0] = vb_set("voices_tts/ocbhi_%d.bra", 8), X.ocb[1] = vb_set("voices_tts/ocbin_%d.bra", 8);
        X.ocb[2] = vb_set("voices_tts/ocbgold_%d.bra", 8), X.ocb[3] = vb_set("voices_tts/ocbdone_%d.bra", 8);
        X.apa[0] = vb_set("voices_tts/apahi_%d.bra", 8), X.apa[1] = vb_set("voices_tts/oplin_%d.bra", 8); /* the painter who lets one draw */
        X.apa[2] = vb_set("voices_tts/apagold_%d.bra", 8), X.apa[3] = vb_set("voices_tts/apadone_%d.bra", 8);
        X.opl[0] = vb_set("voices_tts/oplhi_%d.bra", 8), X.opl[1] = vb_set("voices_tts/oplin_%d.bra", 8); /* 16-12: the number plate man */
        X.opl[2] = vb_set("voices_tts/oplgold_%d.bra", 8), X.opl[3] = vb_set("voices_tts/opldone_%d.bra", 8);
        ambulance_set_zap(snd_load(a, g->root, "voices_tts/zap.bra")); /* 16-12: the ambulance's zap + "clear!" */
        {
            Sound *cl[4];
            char nm[32];
            for (int k = 0; k < 4; k++) snprintf(nm, sizeof nm, "sfx/armor%d.bra", k), cl[k] = snd_load(a, g->root, nm);
            armor_set_sounds(cl); /* 16-12: hits on the armour clang */
        }
        dj_init(); /* round 74: the club crowd's cheers and boos */
        chatter_init(a, g->root); /* the situational lines (round 36) */
        LOG("audio: %d voices, redbeard %d/%d, taunts %d", X.nvoice, X.ncr_n, X.ncr_p, X.ntaunt);
    }
    MEMMAP("sounds+voices");
    radio_init(g->root); /* the car radio (21-12: streamed - the 4.4 MB music buffer is gone) */
    MEMMAP("radio_init");
    static RadioNews news;
    static int cars_blown;
    static f32 day_night; /* last frame's darkness (sounds run before this frame's sky) */
    int autodrive = TESTENV("BRW_AUTODRIVE") ? atoi(TESTENV("BRW_AUTODRIVE")) : 0, autowalk = TESTENV("BRW_AUTOWALK") != NULL;

    LOG("arena before the world: %u KB used of %u KB", (unsigned)(a->used >> 10), (unsigned)(a->size >> 10));
    snd_keep = 0;
    World *w = world_generate(a, g->root, NULL, 0); /* the island (the race tracks are not played any more) */
    MEMMAP("world_generate");
    if (!w) return 1;
    radiost_init(w, a); /* 16-12: Radio Bricks' studio (the hiss, the barricade hidden) */
    MEMMAP("radiost_init");
    burger_init(a); /* 16-12: MC PIRAT */
    MEMMAP("burger_init");
    toilet_init(a); /* 16-12: the public toilet */
    zombie_init(), outbreak_init(), rescue_init(), taco_init(a, g->root), fish_init(a, g->root), noob_init(a, g->root), shopping_init();
    MEMMAP("toilet_init");
    gym_init(a); /* 18-12: PIRATFITNESS */
    MEMMAP("gym_init");
    basefence_init(a, w); /* 18-12: the base's see-through fence */
    MEMMAP("basefence_init");
    mine_init(a, w, g->root); /* 21-12: the mine under the knights' castle */
    MEMMAP("mine_init");
    crusher_init(a); /* 21-12: the car crusher */
    MEMMAP("crusher_init");
    boostpad_init(a, w); /* 19-12: speed boost pads on the roads */
    MEMMAP("boostpad_init");
    extern int g_skip_title; /* (main.c: -skipToGame) */
    title_init(a, g->root, (!g->shot && !TESTENV("BRW_SPAWN") && !TESTENV("BRW_NOTITLE") && !g_skip_title) || TESTENV("BRW_TITLE")); /* 18-12: the title screen */
    MEMMAP("title_init");
    shadow_init(a); /* 17-12: Shadow Redbeard's beam */
    MEMMAP("shadow_init");
    taximode_voices();
    brine_init(a); /* 17-12: Basil-Brine's lines */
    governor_init(a, w); /* 22-12: Governor Broadside's car */
    MEMMAP("brine_init");
    math_init(); /* 16-12: the maths school */
    MEMMAP("math_init");
    if (have_hero) armor_init(&G.hero, a); /* 16-12: the armour smith (the breastplate fitted to him) */
    MEMMAP("armor_init");
    tornado_init(a, g->root);
    giga_init();    /* 16-12: GIGA Redbeard */
    MEMMAP("giga_init");
    spawn_player(w, have_hero && !autodrive, w->spawn, w->spawn_fwd);
    if (TESTENV("BRW_TEST_RAMP") && w->test_ramp.y != 0) spawn_player(w, 0, w->test_ramp, v3(0, 0, 1));
    const char *tr = TESTENV("BRW_TEST_ROAD"); /* test: start in the car on generated road point n */
    if (tr && atoi(tr) < w->ntest) spawn_player(w, 0, w->test_pts[atoi(tr)], w->test_dirs[atoi(tr)]);
    const char *sp = TESTENV("BRW_SPAWN"); /* test: "x,z[,car]" start position facing +z */
    if (sp) {
        float sx = 0, sz = 0;
        float dx = 0, dz = 1;
        const char *sd = TESTENV("BRW_DIR"); /* test: "dx,dz" heading for BRW_SPAWN */
        if (sd) sscanf(sd, "%f,%f", &dx, &dz);
        f32 sy = TESTENV("BRW_SPAWN_Y") ? (f32)atof(TESTENV("BRW_SPAWN_Y")) : 0.0f; /* (a car too: down in the cavern) */
        if (sscanf(sp, "%f,%f", &sx, &sz) == 2) spawn_player(w, !strstr(sp, "car") && have_hero, v3(sx, sy, sz), v3_norm(v3(dx, 0, dz)));
        if (TESTENV("BRW_SPAWN_Y") && !G.in_car) { /* test: start up on something (a bridge, a roof) */
            G.hero.pos = v3(sx, (f32)atof(TESTENV("BRW_SPAWN_Y")), sz);
            G.hero.yaw = atan2f(-dz, dx);
        }
    }
    if (title_on() && have_hero && w->base_ha > 0 && !TESTENV("BRW_SPAWN")) { /* 18-12: the title screen - he stands out in the base's
        * yard (the hideout overhangs his usual start: the drone could not see him) */
        f32 u = -20.0f, v = 40.0f;
        if (TESTENV("BRW_TITLE_SPOT")) sscanf(TESTENV("BRW_TITLE_SPOT"), "%f,%f", &u, &v); /* (test: base u, v) */
        Vec3 bz = v3(-w->base_ax.z, 0, w->base_ax.x), p = v3_add(w->base_c, v3_add(v3_scale(w->base_ax, u), v3_scale(bz, v)));
        GroundHit gh;
        if (world_ground(w, p.x, p.z, p.y + 30.0f, &gh)) p.y = gh.y;
        spawn_player(w, 1, p, w->spawn_fwd); /* (19-12: the car points at the town like at the usual start - it pointed into the base) */
    }
    if (TESTENV("BRW_TEST_PLATE") && !TESTENV("BRW_TEST_SHOP") && !TESTENV("BRW_TEST_PARK")) /* test: a plate on every car (see where they sit) */
        for (int i = 0; i < G.nparked; i++) snprintf(G.parked[i].plate, sizeof G.parked[0].plate, "%s", TESTENV("BRW_TEST_PLATE"));
    static SaveData saved; /* what the file holds now (written again when the car park changes) */
    if (save_read(&saved)) save_apply(w, &saved); /* (only the parked vehicles: see save_collect) */
    if (TESTENV("BRW_SIGN_TEXT")) { /* test: the sign says this ("line 1|line 2") */
        char l1[64];
        snprintf(l1, sizeof l1, "%s", TESTENV("BRW_SIGN_TEXT"));
        char *bar = strchr(l1, '|');
        if (bar) *bar++ = 0;
        signboard_set(0, l1, bar);
    }
    save_collect(w, &saved);
    { /* test hook BRW_HMAP=x,z,r,ytop: the highest walkable surface below ytop on a 2.5-unit grid (ASCII) */
        const char *he = TESTENV("BRW_HMAP");
        float q[4] = {0, 0, 30, 200};
        if (he && sscanf(he, "%f,%f,%f,%f", &q[0], &q[1], &q[2], &q[3]) >= 3)
            for (f32 z = q[1] - q[2]; z <= q[1] + q[2]; z += 2.5f) {
                char line[400];
                int n = snprintf(line, sizeof line, "hmap z %5.0f:", z);
                for (f32 x = q[0] - q[2]; x <= q[0] + q[2] && n < 390; x += 2.5f) {
                    GroundHit gh;
                    n += snprintf(line + n, sizeof line - n, "%3d", world_ground(w, x, z, q[3], &gh) ? (int)lrintf(gh.y) : -9);
                }
                LOG("%s", line);
            }
    }
    { /* test hook BRW_SMAP=x,z,r,file.ppm[,step]: a map from above - grey road, green grass, blue water (ground under 0.5), brown
       * walls, white pavement points (World.walk), red: x,z (16-12) */
        const char *se = TESTENV("BRW_SMAP");
        float q[5] = {0, 0, 100, 1.0f, 0};
        char fn[200] = "";
        if (se && sscanf(se, "%f,%f,%f,%199[^,],%f", &q[0], &q[1], &q[2], fn, &q[4]) >= 4) {
            f32 st = q[4] > 0 ? q[4] : 1.0f;
            int n = (int)(2.0f * q[2] / st) + 1;
            u8 *img = (u8 *)malloc((size_t)n * n * 3);
            FILE *f = img ? fopen(fn, "wb") : NULL;
            if (f) {
                for (int j = 0; j < n; j++)
                    for (int i = 0; i < n; i++) {
                        f32 x = q[0] - q[2] + i * st, z = q[1] - q[2] + j * st;
                        GroundHit gh;
                        u8 *c = img + ((size_t)j * n + i) * 3;
                        int ok = world_ground(w, x, z, 300.0f, &gh);
                        const char *sn = ok && gh.surf >= 0 && gh.surf < w->nsurf ? w->surf_names[gh.surf] : "";
                        int r = 60, g = 60, b = 60;
                        if (!ok || gh.y < 0.5f) r = 40, g = 90, b = 200;
                        else if (gh.y < 2.5f) r = 220, g = 200, b = 130; /* (the beach) */
                        else if (strstr(sn, "road")) r = 70, g = 140, b = 70; /* (the terrain says "road") */
                        else if (strstr(sn, "wall")) r = 120, g = 80, b = 50;
                        else if (strstr(sn, "grass")) r = 60, g = 150, b = 60;
                        else r = 200, g = 180, b = 120;
                        f32 k = ok ? CLAMP(0.75f + gh.y / 80.0f, 0.5f, 1.3f) : 1.0f;
                        c[0] = (u8)MIN(255.0f, r * k), c[1] = (u8)MIN(255.0f, g * k), c[2] = (u8)MIN(255.0f, b * k);
                    }
                for (int k = 0; k < w->nwalk; k++) {
                    int i = (int)((w->walk[k].x - (q[0] - q[2])) / st), j = (int)((w->walk[k].z - (q[1] - q[2])) / st);
                    if (i >= 0 && j >= 0 && i < n && j < n) { u8 *c = img + ((size_t)j * n + i) * 3; c[0] = c[1] = c[2] = 255; }
                }
                { int i = n / 2; u8 *c = img + ((size_t)i * n + i) * 3; c[0] = 255, c[1] = c[2] = 0; }
                fprintf(f, "P6 %d %d 255\n", n, n);
                fwrite(img, 1, (size_t)n * n * 3, f);
                fclose(f);
                LOG("smap: %s %dx%d (surfaces: %d)", fn, n, n, w->nsurf);
                for (int k = 0; k < w->nsurf; k++) LOG("  surf %d %s", k, w->surf_names[k]);
            }
            free(img);
        }
    }
    { /* test hook BRW_PROFILE=x0,z0,x1,z1[,y]: terrain / roof / ground along a line */
        const char *pe = TESTENV("BRW_PROFILE");
        float q[5] = {0, 0, 0, 0, 200};
        if (pe && sscanf(pe, "%f,%f,%f,%f,%f", &q[0], &q[1], &q[2], &q[3], &q[4]) >= 4)
            for (int i = 0; i <= 24; i++) {
                f32 t = i / 24.0f, x = q[0] + (q[2] - q[0]) * t, z = q[1] + (q[3] - q[1]) * t, th = 0;
                int rf = 0;
                world_terrain_ex(w, x, z, &th, NULL, &rf);
                GroundHit gh;
                int gg = world_ground(w, x, z, q[4], &gh);
                LOG("prof %.0f %.0f terrain %.1f roof %d ground %s%.1f", x, z, th, rf, gg ? "" : "none ", gg ? gh.y : 0.0f);
                const HeightField *f = &w->hf[0];
                if (f->nx) {
                    int ix = (int)((x - f->x0) / f->cell), iz = (int)((z - f->z0) / f->cell), k = iz * f->nx + ix;
                    LOG("   corners %.1f%s %.1f%s %.1f%s %.1f%s", f->h[k], f->roof[k] ? "R" : "", f->h[k + 1],
                        f->roof[k + 1] ? "R" : "", f->h[k + f->nx], f->roof[k + f->nx] ? "R" : "", f->h[k + f->nx + 1],
                        f->roof[k + f->nx + 1] ? "R" : "");
                }
            }
    }
#if defined(__3DS__) && !defined(BRW_N3DS)
    const int ntraffic = 26; /* (round 62: 3DS - fewer cars, CPU) */
#else
    const int ntraffic = 36;
#endif
    traffic_spawn(&traffic, w, ntraffic, 777u, carvis_find("cr"), G.in_car ? G.car.pos : G.hero.pos);
    traffic_add_patrols(&traffic, w);
    if (TESTENV("BRW_NOTRAFFIC")) traffic.n = 0; /* test: empty roads */
    Vec3 cam = v3_add(G.car.pos, v3(-20, 10, 0));
    f32 look_yaw = TESTENV("BRW_LOOKYAW") ? (f32)atof(TESTENV("BRW_LOOKYAW")) : 0, look_pitch = 0; /* (test: the camera already turned so far round him) */
    float tcam[6];
    const char *tce = TESTENV("BRW_TEST_CAM"); /* test: "ex,ey,ez,tx,ty,tz" */
    int test_cam = tce && sscanf(tce, "%f,%f,%f,%f,%f,%f", &tcam[0], &tcam[1], &tcam[2], &tcam[3], &tcam[4], &tcam[5]) == 6;
    int check_on = TESTENV("BRW_CHECK") && worldcheck_scan(w, TESTENV("BRW_CHECK")) >= 0; /* test: the world check (worldcheck.h; 0 spots = the tour ends at once) */
    char check_shot[300] = "";

    Input in = {0};
    double last = plat_time(), fps_t = last, work_sum = 0;
    double prof_upd = 0, prof_3d = 0, prof_hud = 0, prof_mark = 0; /* (test: where a frame's time goes) */
    static double prof_s[8], prof_t;
    static double prof_d[8]; static u32 prof_dc;
    static int s_fslow[8]; /* (test: frames by length - under 18 ms, under 34, longer: a missed screen refresh shows) */
    static double prof_u[8]; /* (test: update's big parts - traffic, peds, combat, police, party) */
#define UPROF(k_, call_) do { double u0_ = plat_time(); call_; if (frame_no >= 10) prof_u[k_] += plat_time() - u0_; } while (0) /* (draw calls per part of the frame) */
#define PMARK(i) do { double t_ = plat_time(); u32 dc_ = r_frame_end().draw_calls; if (frame_no >= 10) prof_s[i] += t_ - prof_t, prof_d[i] += (f32)(dc_ - prof_dc); prof_t = t_; prof_dc = dc_; } while (0)
    int frames = 0, frame_no = 0;
    char title[200];
    while (!in.quit) {
        plat_poll(&in);
        double wall = plat_time();
        f32 dt = (f32)(wall - last);
        if (g->shot) dt = TESTENV("BRW_HZ") ? 1.0f / (f32)atof(TESTENV("BRW_HZ")) : 1.0f / 60.0f; /* test runs: fixed step, reproducible */
        last = wall;
        dt = CLAMP(dt, 0.001f, 1.0f / 20.0f);
        title_input(&in, dt); /* 18-12: the title screen takes the input (a key: down to him, the game starts) */
        cmb.title = title_on();
        combat_markers(!title_on()); /* (the title screen: no arrows, no price tags) */
        snd_voices(!title_on()); /* (... and no voices: nobody talks, no "ARRR") */
        /* pause: Start (Esc / Enter, Wii HOME) - everything holds, "PAUSE" on the screen. In the pause: the same
         * button (or A) goes on, {X} starts again from the beginning, {QUIT} (Q / B / Wii HOME again) quits */
        static int paused;
        static int restart;
        restart = 0;
        if (TESTENV("BRW_PAUSE") && frame_no == 60) in.pressed |= BTN_BACK; /* test */
        if (TESTENV("BRW_SHOWCASE") && frame_no == 2) { /* test: x,y,z,yaw - the spear and the shields in a row */
            f32 sx = 0, sh = 0, sz = 0, sy = 0; /* (x,y,z,yaw) */
            sscanf(TESTENV("BRW_SHOWCASE"), "%f,%f,%f,%f", &sx, &sh, &sz, &sy);
            peds_showcase(&peds, v3(sx, sh, sz), sy);
        }
        if (TESTENV("BRW_TEST_ENTER") && frame_no == atoi(TESTENV("BRW_TEST_ENTER"))) in.pressed |= BTN_START; /* test: Enter */
        if (!paused) {
            if (signboard_is_open()) {} /* (round 71: the sign's keyboard - Enter = OK, Esc = back: signboard_update) */
            else if (in.pressed & BTN_BACK) { paused = 1; snd_pause(1); in.pressed = 0; } /* Back / Esc / GameCube Z / Wii HOME */
            else if ((in.pressed & BTN_START) && (cmb.shop_open || designer_is_open() || carbuild_is_open())) { /* in a shop / the designer: Enter = OK
                                                                * (it started the game again - back at the base after buying) */
                in.pressed = (in.pressed & ~BTN_START) | BTN_X;
            } else if (in.pressed & BTN_START) restart = 1;                          /* Start / Enter: start again */
        } else {
            int wiimote = plat_ctrl() == CTRL_NUNCHUK || plat_ctrl() == CTRL_REMOTE; /* (HOME again quits there) */
#ifdef __3DS__
            if (in.pressed & BTN_R) g_pause_shot = 1;
            if ((in.pressed & BTN_HELP) && plat_getenv("BRW_C3D_TEST")) r_debug_mode(r_debug_mode(-1) + 1); /* round 62: Select in the pause = next render test mode */ /* 3DS: L in the pause = a screenshot of the game (without the pause screen) on the SD card */
#endif
#ifdef BRW_GFX
            if (TESTENV("BRW_GFXMENU") && frame_no == 62) gfxmenu_show(1); /* test */
            if (gfxmenu_open()) gfxmenu_input(&in), in.pressed = 0;
            else if (in.pressed & BTN_HELP) gfxmenu_show(1), in.pressed = 0;
#endif
            if (in.pressed & (BTN_Y | (wiimote ? BTN_BACK : 0))) break;
            if (in.pressed & (BTN_X | BTN_START)) restart = 1;
            if (in.pressed & (BTN_A | BTN_X | BTN_START | (wiimote ? 0 : BTN_BACK))) { paused = 0; snd_pause(0); }
        }
        G.paused = paused;
        f32 real_dt = dt; /* 22-12: a safe's sum holds the game still (as the pause) - the sum itself runs on real_dt */
        if (math_is_safe() && !paused) dt = 1e-5f;
        if (paused) { /* nothing moves: no input, (almost) no time */
            in.pressed = in.held = 0;
            in.lx = in.ly = in.rx = in.ry = 0;
            dt = 1e-5f;
        }
        f32 wdt = dt * (G.slow_k > 0 ? G.slow_k : 1.0f); /* round 73: the world's step (slow time; set again below) */
        /* the game clock: stands still in the pause (lava falls, the dragon, flames ...) and runs with the fixed
         * step in test runs (reproducible) */
        static double game_clock = 1000.0;
        game_clock += dt;
        speech_update(&X, game_clock);
        vb_update(game_clock);
        if (TESTENV("BRW_LOGVOICE") && frame_no % 300 == 0) { /* round 69e: the voice bank's memory */
            int vr, vl;
            size_t vu, vp;
            vb_stats(&vr, &vl, &vu, &vp);
            LOG("voice bank %u: %d lines in memory, %d loading, %u of %u KB", (unsigned)frame_no, vr, vl, (unsigned)(vu >> 10), (unsigned)(vp >> 10));
        }
        double now = game_clock;
        f32 frame_bump = 0; /* how hard his car hit something this frame (for the riders' "pas på!") */
        static f32 taunt_t; /* the taunt (further down): he stands still while shouting */
        if (TESTENV("BRW_STICK") && !paused) { /* test (19-12): the left stick held - "lx,ly,from,to[,run]" (frames) */
            float sx = 0, sy = 0, sr = 0; int s0 = 0, s1 = 1 << 30;
            sscanf(TESTENV("BRW_STICK"), "%f,%f,%d,%d,%f", &sx, &sy, &s0, &s1, &sr);
            if ((int)frame_no >= s0 && (int)frame_no < s1) { in.lx = sx, in.ly = sy; if (sr > 0) in.held |= BTN_B; }
        }
        if (taunt_t > 0 && !G.in_car) in.lx = in.ly = 0;
        Vec3 me = G.in_car ? G.car.pos : G.hero.pos;
        Play ctx = {.w = w, .cmb = &cmb, .peds = &peds, .traffic = &traffic, .sfx = &X, .pl = &G, .me = me, .eye = me,
                    .now = now, .frame = frame_no, .have_hero = have_hero}; /* for the modules */
        if (!paused) boostpad_update(&ctx, dt); /* 19-12: speed pads under his car and the traffic's */

        int knocked_out = cmb.dead_t > 0;
        if (knocked_out) { /* lying on the ground: no control */
            in.lx = in.ly = 0;
            in.pressed &= ~(BTN_X | BTN_A | BTN_FIRE);
            in.held &= ~(BTN_A | BTN_B);
        }
        if (G.fling_t > 0) { /* 17-12: Basil-Brine's sword threw him up (brine.c): no control until he lands */
            G.fling_t -= dt;
            if (G.in_car || knocked_out || G.swimming || (G.hero.on_ground && G.fling_t < 1.4f) || G.fling_t <= 0) {
                if (TESTENV("BRW_LOGBRINE")) LOG("brine: Redbeard landed at %.1f %.1f %.1f", G.hero.pos.x, G.hero.pos.y, G.hero.pos.z);
                G.fling_t = 0;
            }
            in.lx = in.ly = 0;
            in.pressed &= ~(BTN_X | BTN_A | BTN_FIRE);
            in.held &= ~(BTN_A | BTN_B);
        }
        if (G.ice_t > 0) { /* frozen by Shadow Redbeard's shock wave (shadow.c) */
            G.ice_t = knocked_out ? 0 : G.ice_t - dt;
            in.lx = in.ly = 0;
            in.pressed &= ~(BTN_X | BTN_A | BTN_FIRE | BTN_Y);
            in.held &= ~(BTN_A | BTN_B | BTN_FIRE | BTN_X | BTN_Y);
            if (G.in_car) G.car.speed *= expf(-6.0f * dt);
        }
        /* remember dry land; fall in the sea = back to the last dry spot */
        {
            int grounded = G.in_car ? G.car.on_ground : G.hero.on_ground;
            G.safe_t += dt;
            int lava = world_in_lava(w, me);
            if (grounded && me.y > w->sea_level + 0.6f && G.safe_t > 0.5f && !lava) {
                Vec3 fwd = G.in_car ? car_forward(&G.car) : v3(cosf(G.hero.yaw), 0, -sinf(G.hero.yaw));
                G.hist_pos[G.hist_n % 6] = me;
                G.hist_fwd[G.hist_n % 6] = fwd;
                G.hist_n++;
                int old = G.hist_n >= 6 ? G.hist_n - 6 : 0; /* the oldest we have */
                G.safe_pos = G.hist_pos[old % 6];
                G.safe_fwd = G.hist_fwd[old % 6];
                G.safe_t = 0;
            }
            if (w->hf[0].nx && ((me.y < w->sea_level - 2.0f && (G.in_car || !have_hero) && !spacebase_underground(w, me)) || lava) && G.safe_pos.y > 0.0f) {
                if (lava) G.lava_hits++; /* sizzle */
                else if (G.in_car) foley_splash(1.0f); /* 16-12: into the sea */
                if (G.in_car) {
                    car_spawn(&G.car, w, G.safe_pos, G.safe_fwd);
                } else {
                    G.hero.pos = G.safe_pos;
                    G.hero.vel = v3(0, 0, 0);
                }
                me = G.safe_pos;
                G.hist_n = 0; /* start a fresh trail from here */
            }
        }
        if (!G.in_car && have_hero && w->dun_max.y != 0) { /* 17-12 (the player took a chest, fell through the wall and was stuck):
            * down in the dungeon - a step that went through a wall, or a fall under its floor, puts him back where he last stood inside */
            Vec3 lo = w->dun_min, hi = w->dun_max;
            int near = G.hero.pos.x > lo.x - 30 && G.hero.pos.x < hi.x + 30 && G.hero.pos.z > lo.z - 30 && G.hero.pos.z < hi.z + 30 && G.hero.pos.y < hi.y;
            if (!near || G.hero.on_ladder) G.dun_ok = 0; /* (18-12: not on the ladder - he stuck under the shaft's top ceiling on the way down) */
            else if (G.dun_ok) {
                Vec3 a = v3_add(G.dun_good, v3(0, 1.5f, 0)), b = v3_add(G.hero.pos, v3(0, 1.5f, 0));
                int out = G.hero.pos.y < lo.y - 1.0f || (v3_len(v3_sub(a, b)) > 0.01f && world_raycast(w, a, b) < 0.999f);
                if (out) {
                    if (TESTENV("BRW_LOGDUN")) LOG("dungeon: out through a wall at %.1f %.1f %.1f - back to %.1f %.1f %.1f", G.hero.pos.x, G.hero.pos.y, G.hero.pos.z, G.dun_good.x, G.dun_good.y, G.dun_good.z);
                    G.hero.pos = G.dun_good;
                    G.hero.vel = v3(0, 0, 0);
                } else if (world_dungeon(w, G.hero.pos)) G.dun_good = G.hero.pos;
            } else if (world_dungeon(w, G.hero.pos) && G.hero.on_ground) G.dun_good = G.hero.pos, G.dun_ok = 1;
        }
        if (TESTENV("BRW_RESTART_AT") && frame_no == atoi(TESTENV("BRW_RESTART_AT"))) restart = 1; /* test: start again */
        if (TESTENV("BRW_PRESS_X_AT") && frame_no == atoi(TESTENV("BRW_PRESS_X_AT"))) in.pressed |= BTN_X; /* test: {X} once (buy, use) */
        if (TESTENV("BRW_PRESS_X_EVERY") && frame_no > 60 && frame_no % atoi(TESTENV("BRW_PRESS_X_EVERY")) == 0) in.pressed |= BTN_X; /* test: {X} every n frames */
        if (TESTENV("BRW_TEST_POLSTEAL") && !G.in_car) { /* test (14-12): at frame n he stands by police car 0 and presses {X} */
            int n = atoi(TESTENV("BRW_TEST_POLSTEAL"));
            Vec3 pp;
            if (frame_no == n && police_car(0, &pp)) G.hero.pos = v3_add(pp, v3(3.0f, 0.5f, 0)), G.hero.vel = v3(0, 0, 0);
            if (frame_no == n + 2) in.pressed |= BTN_X;
        }
        if (TESTENV("BRW_TEST_POLSTEAL") && G.in_car && frame_no > atoi(TESTENV("BRW_TEST_POLSTEAL")) && frame_no < atoi(TESTENV("BRW_TEST_POLSTEAL")) + 200) {
            in.ly = 1.0f, in.gas = 1.0f; /* (and drives off in it) */
            if (frame_no % 30 == 0) LOG("polsteal: in car %s speed %.1f at %.0f %.0f", carvis_get(G.vis) ? carvis_get(G.vis)->prefix : "?", G.car.speed, G.car.pos.x, G.car.pos.z);
        }
        if (TESTENV("BRW_TEST_BIGCOIN") && frame_no == 20) { /* test: a coin worth so much, 26 in front of him, on the ground */
            Vec3 q = v3_add(me, v3_scale(v3(cosf(G.hero.yaw), 0, -sinf(G.hero.yaw)), 26.0f));
            GroundHit gh;
            if (world_ground(w, q.x, q.z, me.y + 15.0f, &gh)) q.y = gh.y;
            combat_drop_gold(&cmb, q, atoi(TESTENV("BRW_TEST_BIGCOIN")));
        }
        if (TESTENV("BRW_TEST_COINS") && frame_no == 20) for (int k = 0; k < 4; k++) combat_drop_gold(&cmb, v3_add(me, v3(k * 3.0f - 4.5f, 2.0f, 24.0f)), 1); /* test: coins on the ground */
        if (TESTENV("BRW_TEST_GOLD") && !TESTENV("BRW_TEST_SHOP") && frame_no == 2) cmb.gold = atoi(TESTENV("BRW_TEST_GOLD")); /* test: some gold */
        if (TESTENV("BRW_TEST_PARK") && frame_no == 30 && G.nparked < MAX_PARKED - 1 && w->park_hu > 0) { /* test: one on the car park, one outside, restart */
            G.parked[G.nparked++] = (Parked){G.vis, w->park_c, 0.0f, 0, 0, 0, 0, 0, {0}, 0};
            if (TESTENV("BRW_TEST_PLATE")) snprintf(G.parked[G.nparked - 1].plate, sizeof G.parked[0].plate, "%s", TESTENV("BRW_TEST_PLATE")); /* (16-12: with a number plate) */
            G.parked[G.nparked++] = (Parked){G.vis, v3_add(w->park_c, v3(0, 0, 200.0f)), 0.0f, 0, 0, 0, 0, 0, {0}, 0};
            LOG("park test: %d parked before", G.nparked);
            restart = 1;
        }
        if (frame_no % 60 == 59) { /* the save file: written when the car park (or the Octan payment) changed */
            static SaveData now; /* (big: not on the stack) */
            save_collect(w, &now);
            if (!save_same(&now, &saved) && save_write(&now)) saved = now;
        }
        if (TESTENV("BRW_LOGPIR") && frame_no % 20 == 0) /* test: the base's pirates (post group 12) */
            for (int k = 0; k < MAX_PEDS; k++) {
                const Ped *pd = &peds.p[k];
                if (!pd->active || !pd->post || w->posts[pd->post - 1].group != GROUP_PIRATES) continue;
                Vec3 h = w->posts[pd->post - 1].pos;
                LOG("pir %d f%d: %.1f %.1f %.1f yaw %.2f home %.1f foe %d host %d st %d", k, frame_no, pd->a.pos.x, pd->a.pos.y, pd->a.pos.z,
                    pd->a.yaw, v3_len(v3_sub(h, pd->a.pos)), pd->foe, pd->hostile, pd->state);
            }
        if (TESTENV("BRW_PED_KIND") && frame_no % 50 == 0) /* test: where the test figures are */
            for (int k = 0; k < MAX_PEDS; k++) if (peds.p[k].active) LOG("pedpos %d f%d: %.1f %.1f %.1f yaw %.2f", k, frame_no, peds.p[k].a.pos.x, peds.p[k].a.pos.y, peds.p[k].a.pos.z, peds.p[k].a.yaw);
        if (TESTENV("BRW_LOGDEMO") && frame_no % 30 == 0) /* test: the demonstrators: distance to their leader, fleeing */
            for (int k = 0; k < MAX_STREET; k++) {
                const Ped *pd = &peds.p[k];
                if (!pd->active || !pd->demo || pd->demo - 1 == k) continue;
                LOG("demo f%d: %d to leader %.1f flee %.1f st %d", frame_no, k, v3_len(v3_sub(pd->a.pos, peds.p[pd->demo - 1].a.pos)), pd->flee_t, pd->state);
            }
        if (TESTENV("BRW_LOGPEDOVL") && frame_no % 60 == 0) { /* test: pedestrians closer than 1.5 to each other */
            int n = 0, tot = 0;
            for (int i = 0; i < MAX_PEDS; i++) {
                const Ped *p1 = &peds.p[i];
                if (!p1->active || p1->state != PED_WALK || p1->riding || p1->a.sit) continue;
                tot++;
                for (int k = i + 1; k < MAX_PEDS; k++) {
                    const Ped *p2 = &peds.p[k];
                    if (!p2->active || p2->state != PED_WALK || p2->riding || p2->a.sit) continue;
                    f32 dx = p2->a.pos.x - p1->a.pos.x, dz = p2->a.pos.z - p1->a.pos.z;
                    n += dx * dx + dz * dz < 1.5f * 1.5f && fabsf(p2->a.pos.y - p1->a.pos.y) < 2.5f;
                }
            }
            LOG("pedovl f%d: %d close pairs of %d walking", frame_no, n, tot);
        }
        if (frame_no == 1) log_live(0); /* 16-12: the small log file - loaded, from now on light (base.h) */
        if (TESTENV("BRW_LOGPARK") && frame_no == 1) /* test: where the parked cars stand */
            for (int k = 0; k < G.nparked; k++) LOG("parked %d: %s at %.1f %.1f %.1f yaw %.2f", k, carvis_get(G.parked[k].vis) ? carvis_get(G.parked[k].vis)->prefix : "?",
                                                    G.parked[k].pos.x, G.parked[k].pos.y, G.parked[k].pos.z, G.parked[k].yaw);
        if (TESTENV("BRW_TEST_PARK") && frame_no == 31)
            for (int k = 0; k < G.nparked; k++) LOG("park test: car %d at %.0f %.0f (on the car park %d)", k, G.parked[k].pos.x, G.parked[k].pos.z, play_in_car_park(w, G.parked[k].pos));
        if (TESTENV("BRW_COLQUERY") && frame_no == 2) { /* test: "x,y,z,r" - the collision triangles round a point (an invisible wall?) */
            f32 qx = 0, qy = 0, qz = 0, qr = 3;
            sscanf(TESTENV("BRW_COLQUERY"), "%f,%f,%f,%f", &qx, &qy, &qz, &qr);
            for (int t = 0; t < w->ntris; t++) {
                Vec3 a0 = w->verts[w->tris[t].a], a1 = w->verts[w->tris[t].b], a2 = w->verts[w->tris[t].c];
                Vec3 mn = v3(MIN(a0.x, MIN(a1.x, a2.x)), MIN(a0.y, MIN(a1.y, a2.y)), MIN(a0.z, MIN(a1.z, a2.z)));
                Vec3 mx = v3(MAX(a0.x, MAX(a1.x, a2.x)), MAX(a0.y, MAX(a1.y, a2.y)), MAX(a0.z, MAX(a1.z, a2.z)));
                if (qx < mn.x - qr || qx > mx.x + qr || qy < mn.y - qr || qy > mx.y + qr || qz < mn.z - qr || qz > mx.z + qr) continue;
                LOG("colq tri %d surf %s solid %d n %.2f %.2f %.2f: box %.1f %.1f %.1f .. %.1f %.1f %.1f", t, w->surf_names[w->tris[t].surf], w->surf_solid[w->tris[t].surf],
                    w->tri_n[t].x, w->tri_n[t].y, w->tri_n[t].z, mn.x, mn.y, mn.z, mx.x, mx.y, mx.z);
            }
        }
        { /* 18-12 (on the 3DS he was suddenly on the Ice Planet, just as he drove onto the sky ramp): a sudden jump of
           * more than 40 in one frame is logged (in the small log too) - where from, where to, car/heli, speed, height speed */
            static Vec3 s_last;
            static int s_have;
            if (have_hero && !G.in_car && !v3_ok(G.hero.pos)) { /* 19-12: never a broken number on foot either */
                LOG("hero: NaN - back to %.1f %.1f %.1f", s_last.x, s_last.y, s_last.z);
                G.hero.pos = s_have ? s_last : w->spawn_hero, G.hero.vel = v3(0, 0, 0);
            }
            Vec3 now_at = G.in_car ? G.car.pos : G.hero.pos;
            if (s_have && v3_len(v3_sub(now_at, s_last)) > 40.0f)
                LOG("JUMP f%d: %.0f %.1f %.0f -> %.0f %.1f %.0f (car %d heli %d, speed %.1f vy %.1f, restart %d, paused %d)", frame_no, s_last.x, s_last.y, s_last.z,
                    now_at.x, now_at.y, now_at.z, G.in_car, G.heli, G.car.speed, G.car.vy, restart, paused);
            s_last = now_at, s_have = 1;
        }
        if (TESTENV("BRW_LOGCARPOS") && G.in_car && frame_no % 10 == 0) /* test: the car's way (where it is, how fast; jumps in it = a bump) */
            LOG("carpos f%d: %.1f %.1f %.1f speed %.1f vy %.1f", frame_no, G.car.pos.x, G.car.pos.y, G.car.pos.z, G.car.speed, G.car.vy);
        if (restart || (me.y < w->bmin.y - 60.0f && !world_dungeon(w, me))) { /* (19-12: not the dungeon, deep down) */
            respawn(w, have_hero);
            cmb.safe_t = SPAWN_SAFE;
        }
        int cheat = plat_cheat();
        if (TESTENV("BRW_WPN") && frame_no == 25) { int k = atoi(TESTENV("BRW_WPN")); if (k > 0 && k < WPN_COUNT) cmb.amm[k] = 50, cmb.weapon = k; } /* test: this weapon (10 = the flamethrower) */
        if (cheat == 1) { /* the secret words (PC keyboard, not on any help screen): 1 = gold */
            cmb.gold += 1000;
            cmb.msg_t = 3.0f;
            snprintf(cmb.msg, sizeof cmb.msg, "[GOLD] +1000 GOLD");
            if (X.coin) snd_play(X.coin, 1.0f, 1.0f, 0, 0);
        } else if (cheat == 2) { /* 2 = every weapon (well stocked) and every power-up */
            static const int full[WPN_COUNT] = {[WPN_PISTOL] = 30, [WPN_BOW] = 20, [WPN_MINIGUN] = 100, [WPN_KNIFE] = 1, [WPN_SAW] = 1, [WPN_BAZOOKA] = 10,
                                                [WPN_LASER] = 30, [WPN_MUSKET] = 10, [WPN_SLIME] = 10, [WPN_FREEZE] = 10, [WPN_FLAME] = 50};
            for (int k = 1; k < WPN_COUNT; k++) cmb.amm[k] = MAX(cmb.amm[k], full[k]);
            for (int k = PU_NONE + 1; k < PU_COUNT; k++) cmb.pu_have[k] = MAX(cmb.pu_have[k], 1);
            cmb.msg_t = 3.0f;
            snprintf(cmb.msg, sizeof cmb.msg, "[PIRATE] ALL WEAPONS AND POWER-UPS!");
            if (X.coin) snd_play(X.coin, 1.0f, 1.2f, 0, 0);
        }
        if (TESTENV("BRW_HERO_YAW") && (frame_no == 2 || TESTENV("BRW_HERO_YAW_HOLD"))) G.hero.yaw = (f32)atof(TESTENV("BRW_HERO_YAW")); /* test: turn him (facing a car) */
        if (TESTENV("BRW_AMB_TAKE") && frame_no == atoi(TESTENV("BRW_AMB_TAKE")) && !G.in_car) { /* test (19-12): he takes the ambulance */
            for (int i = 0; i < traffic.n; i++)
                if (traffic.cars[i].amb && traffic.cars[i].active) {
                    const TrafficCar *c = &traffic.cars[i];
                    G.hero.pos = v3_add(c->pos, v3_scale(v3_cross(c->fwd, v3(0, 1, 0)), 4.0f));
                    enter_or_exit(&traffic, w, &peds);
                    LOG("amb take test: in car %d, vis %d (ambulance %d)", G.in_car, G.vis, ambulance_vis());
                    break;
                }
        }
        if (TESTENV("BRW_TAXI_TAKE") && !G.in_car) { /* test: he takes the first taxi with a passenger in it */
            int ti = taxi_riding(&traffic);
            if (ti >= 0) {
                const TrafficCar *c = &traffic.cars[ti];
                G.hero.pos = v3_add(c->pos, v3_scale(v3_cross(c->fwd, v3(0, 1, 0)), 4.0f));
                enter_or_exit(&traffic, w, &peds);
                LOG("taxi take test: in car %d, vis %d (taxi %d)", G.in_car, G.vis, taxi_vis());
            }
        }
        crusher_update(&ctx, &in, dt); /* 21-12: the car crusher - the warning, the crushing (hands off meanwhile) */
        if (crusher_busy()) in.pressed = in.held = 0, in.lx = in.ly = in.gas = in.rev = 0;
        else if ((in.pressed & BTN_X) && have_hero && cmb.dead_t <= 0 && !cmb.shop_open) {
            if (G.in_car && !G.heli && fabsf(G.car.speed) < 3.0f && crusher_plate(w, G.car.pos)) { /* (from the driver's seat: out, then ask) */
                enter_or_exit(&traffic, w, &peds);
                if (!G.in_car) foley_door(0, 0), crusher_ask(&ctx);
                in.pressed &= ~BTN_X;
            } else if (!G.in_car && crusher_near(&ctx)) crusher_ask(&ctx), in.pressed &= ~BTN_X;
        }
        if (TESTENV("BRW_CRUSH") && frame_no == 40 && !G.in_car && nearest_parked(G.hero.pos, 40.0f) >= 0) { /* test: the nearest parked car
                                                                     * onto the plate (BRW_CRUSH_PAINT/NITRO), he beside it, ask */
            int k = nearest_parked(G.hero.pos, 40.0f);
            G.parked[k].pos = v3_add(w->crush_c, v3(0, 0.1f, 0)), G.parked[k].yaw = w->crush_yaw;
            if (TESTENV("BRW_CRUSH_PAINT")) G.parked[k].paint = 2;
            if (TESTENV("BRW_CRUSH_NITRO")) G.parked[k].nitro = 1;
            G.hero.pos = v3_add(w->crush_stand, v3(0, 0.2f, 0)), G.cam_snap = 1;
            crusher_ask(&ctx);
        }
        if ((in.pressed & BTN_X) && have_hero && cmb.dead_t <= 0 && !cmb.shop_open && race_try_start(&ctx)) in.pressed &= ~BTN_X; /* 20-12: the race */
        if ((in.pressed & BTN_X) && have_hero && cmb.dead_t <= 0 && !cmb.shop_open && gunn_try_hire(&ctx)) in.pressed &= ~BTN_X; /* 20-12: Ben Gunn */
        taximode_input(&ctx, &in);
        race_input(&in); /* (the countdown, the prize-giving: hands off) */
        if (TESTENV("BRW_EXIT_AT") && frame_no == atoi(TESTENV("BRW_EXIT_AT"))) { /* test: get out at this frame (also in the air) */
            LOG("exit test: frame %d, in car %d heli %d y %.1f ground %d", frame_no, G.in_car, G.heli, G.car.pos.y, G.car.on_ground);
            enter_or_exit(&traffic, w, &peds);
        }
        for (int i = 0; i < G.nparked; i++) /* round 42: a helicopter / dragon left in the air sinks slowly down */
            if (G.parked[i].falling) {
                Parked *pk = &G.parked[i];
                GroundHit g;
                f32 floor = world_ground(w, pk->pos.x, pk->pos.z, pk->pos.y + 1.0f, &g) ? g.y : w->sea_level;
                floor = MAX(floor, w->sea_level);
                pk->pos.y -= 7.0f * dt;
                if (pk->pos.y <= floor) { pk->pos.y = floor; pk->falling = 0; }
            }
        int manned = 0; /* round 42: the hideout's minigun - while he holds it, it gets the stick and the buttons */
        if (!G.in_car && have_hero && cmb.dead_t <= 0) {
            if (!turret_manned() && (in.pressed & BTN_X) && turret_try_mount(&ctx, G.hero.pos)) in.pressed &= ~BTN_X;
            if (TESTENV("BRW_TURRET") && frame_no == 20) { /* test: stand at the minigun, buy it, man it and fire (log) */
                int k = builds_find(w, BUILD_MINIGUN);
                if (k >= 0) { builds_set(w, k, 1); G.hero.pos = w->builds[k].pos; turret_try_mount(&ctx, G.hero.pos); }
            }
            if (turret_manned()) {
                if (TESTENV("BRW_TURRET")) { in.held |= frame_no > 40 ? BTN_FIRE : 0; in.lx = frame_no > 60 && frame_no < 140 ? 0.6f : 0.0f; in.ly = frame_no > 140 ? -0.5f : 0.0f; }
                turret_update(&ctx, &in, &G.hero, dt);
                manned = turret_manned();
                if (manned) { in.lx = in.ly = in.rx = in.ry = 0; in.held &= ~(BTN_FIRE | BTN_A | BTN_B); }
            } else turret_update(&ctx, &in, &G.hero, dt); /* (cools down, steam) */
        } else turret_update(&ctx, &in, &G.hero, dt);
        if (dj_is_open()) { /* round 74: DJ Redbeard behind the decks - the list gets the input, he stays put */
            if (G.in_car || !have_hero || cmb.dead_t > 0) dj_close(&ctx);
            else {
                dj_input(&ctx, &in, dt);
                manned = dj_is_open();
            }
        }
        if (TESTENV("BRW_HOVER") && !G.in_car && frame_no > 30) { /* test: he hangs so high over the ground */
            f32 gy = 0;
            world_terrain(w, G.hero.pos.x, G.hero.pos.z, &gy, NULL);
            G.hero.pos.y = gy + (f32)atof(TESTENV("BRW_HOVER")), G.hero.vel.y = 0;
        }
        if (TESTENV("BRW_TEST_DJ") && frame_no == 20 && have_hero && w->dj_on) { G.hero.pos = w->dj_front; dj_open(&ctx); } /* (test) */
        if (TESTENV("BRW_TEST_WC") && frame_no == 20 && have_hero && w->nwc && !G.in_car) { /* test: =0 sink, 1 toilet, 2 urinal */
            int k = atoi(TESTENV("BRW_TEST_WC")) % 4; /* (3: a grave) */
            G.hero.pos = k == WC_GRAVE ? v3_add(w->grave[TESTENV("BRW_WC2") ? atoi(TESTENV("BRW_WC2")) : 0], v3(0, 0, -4.0f)) : w->wc[TESTENV("BRW_WC2") ? 1 : 0].at[k];
            toilet_start(&ctx, &G.hero, k);
        }
        if (toilet_active() && (G.in_car || !have_hero || cmb.dead_t > 0)) toilet_update(&ctx, &G.hero, 1e6f); /* (ends it) */
        toilet_input(&in); /* 16-12: the public toilet - he does his thing, the input waits ({Y} stops it) */
        if (TESTENV("BRW_TEST_GYM") && frame_no == 20 && have_hero && w->gym_on && !G.in_car) { /* test: =0 lift, 1 treadmill */
            int k = atoi(TESTENV("BRW_TEST_GYM")) & 1;
            G.hero.pos = w->gym_at[k];
            gym_start(&ctx, &G.hero, k);
        }
        if (gym_active() && (G.in_car || !have_hero || cmb.dead_t > 0)) gym_update(&ctx, &G.hero, 1e6f); /* (ends it) */
        gym_input(&ctx, &in, dt); /* 18-12: PIRATFITNESS - the arrows ({Y} stops it) */
        /* the seller's menu: E next to a seller opens it; W/S choose, E/Space buy, Q closes */
        int seller = !G.in_car && have_hero ? peds_near_post(&peds, w, G.hero.pos, POST_VENDOR, 7.0f) : -1;
        if (seller < 0 && !G.in_car && have_hero) seller = peds_near_post(&peds, w, G.hero.pos, POST_SHOPKEEPER, 9.0f);
        if (seller < 0 && !G.in_car && have_hero) seller = peds_near_post(&peds, w, G.hero.pos, POST_MERCHANT, 7.0f);
        if (seller < 0 && !G.in_car && have_hero) seller = peds_near_post(&peds, w, G.hero.pos, POST_SMITH, 7.0f);
        if (seller < 0 && !G.in_car && have_hero) seller = peds_near_post(&peds, w, G.hero.pos, POST_OCTAN, 7.0f);
        if (seller < 0 && !G.in_car && have_hero) seller = peds_near_post(&peds, w, G.hero.pos, POST_PAINTER, 7.0f);
        if (seller < 0 && !G.in_car && have_hero) seller = peds_near_post(&peds, w, G.hero.pos, POST_ICEMERCH, 7.0f);
        if (seller < 0 && !G.in_car && have_hero) seller = peds_near_post(&peds, w, G.hero.pos, POST_RECRUITER, 7.0f);
        if (seller < 0 && !G.in_car && have_hero) seller = peds_near_post(&peds, w, G.hero.pos, POST_TAILOR, 9.0f); /* (behind his counter) */
        if (seller < 0 && !G.in_car && have_hero) seller = peds_near_post(&peds, w, G.hero.pos, POST_CARBUILDER, 7.0f);
        if (seller < 0 && !G.in_car && have_hero) seller = peds_near_post(&peds, w, G.hero.pos, POST_CLOCKMAKER, 9.0f); /* (behind his counter) */
        if (seller < 0 && !G.in_car && have_hero) seller = peds_near_post(&peds, w, G.hero.pos, POST_WINDMAN, 9.0f);
        if (seller < 0 && !G.in_car && have_hero) seller = peds_near_post(&peds, w, G.hero.pos, POST_ARTPAINTER, 7.0f);
        if (seller < 0 && !G.in_car && have_hero) seller = peds_near_post(&peds, w, G.hero.pos, POST_PLATER, 7.0f); /* 16-12: the number plates */
        if (TESTENV("BRW_TEST_SHOP") && frame_no == (TESTENV("BRW_TEST_SHOP_AT") ? atoi(TESTENV("BRW_TEST_SHOP_AT")) : 2) && !G.in_car) { /* test: walk up to a seller (=2: a shopkeeper within 500 of x,z 0,0) */
            int city = atoi(TESTENV("BRW_TEST_SHOP")) == 2, seat = atoi(TESTENV("BRW_TEST_SHOP")) == 3, best = -1;
            int octan = atoi(TESTENV("BRW_TEST_SHOP")) == 4; /* =4: the Octan man, with the car parked beside him */
            int painter = atoi(TESTENV("BRW_TEST_SHOP")) == 5; /* =5: the painter, the car in the garage */
            int icem = atoi(TESTENV("BRW_TEST_SHOP")) == 6; /* =6: the Ice Planet soldier seller */
            int recr = atoi(TESTENV("BRW_TEST_SHOP")) == 7; /* =7: the barracks (design a soldier; BRW_DESIGN=h,f,b,l,w) */
            int tail = atoi(TESTENV("BRW_TEST_SHOP")) == 8; /* =8: the clothes shop (BRW_OUTFIT=hat,face,shirt,trousers) */
            int cbld = atoi(TESTENV("BRW_TEST_SHOP")) == 9;
            int clk = atoi(TESTENV("BRW_TEST_SHOP")) == 10;
            int plt = atoi(TESTENV("BRW_TEST_SHOP")) == 11; /* =11: the number plate shop, the car in the garage (BRW_TEST_PLATE=text) */ /* =10: the clockmaker (slow time) */ /* =9: the car builder (BRW_CARBUILD=bricks placed already) */
            f32 bd = 1e30f;
            for (int p = 0; p < w->nposts; p++) {
                int r = w->posts[p].role;
                if (atoi(TESTENV("BRW_TEST_SHOP")) == 13 ? r != POST_ARTPAINTER : atoi(TESTENV("BRW_TEST_SHOP")) == 12 ? r != POST_WINDMAN : plt ? r != POST_PLATER : clk ? r != POST_CLOCKMAKER : cbld ? r != POST_CARBUILDER : tail ? r != POST_TAILOR : recr ? r != POST_RECRUITER : icem ? r != POST_ICEMERCH : painter ? r != POST_PAINTER : octan ? r != POST_OCTAN : seat ? r != POST_SEAT : city ? r != POST_SHOPKEEPER || fabsf(w->posts[p].pos.x) > 500 || fabsf(w->posts[p].pos.z) > 500
                         : r != POST_VENDOR && r != POST_SHOPKEEPER && r != POST_MERCHANT) continue;
                Vec3 d = v3_sub(w->posts[p].pos, G.hero.pos);
                if (v3_dot(d, d) < bd) { bd = v3_dot(d, d); best = p; }
            }
            if (best >= 0) {
                f32 y = w->posts[best].yaw;
                G.hero.pos = v3_add(w->posts[best].pos, v3(cosf(y) * 4.0f, 0.5f, -sinf(y) * 4.0f));
                G.hero.yaw = y + 3.14159f;
                cam = v3_add(G.hero.pos, v3(cosf(y) * 12.0f, 7.0f, -sinf(y) * 12.0f));
                LOG("shop test: post %d (role %d) at %.0f %.0f", best, w->posts[best].role, w->posts[best].pos.x, w->posts[best].pos.z);
                if (octan && G.nparked) G.parked[0].pos = v3_add(G.hero.pos, v3(7.0f, 0, 0));
                if (painter && G.nparked) G.parked[0].pos = v3_add(w->paint_c, v3(0, 0.5f, 0));
                if (atoi(TESTENV("BRW_TEST_SHOP")) == 13 && G.nparked) G.parked[0].pos = v3_add(w->art_c, v3(0, 0.5f, 0));
                if (plt && G.nparked) G.parked[0].pos = v3_add(w->plate_c, v3(0, 0.5f, 0)), G.parked[0].yaw = 0;
            }
        }
        if (TESTENV("BRW_LADTOP") && frame_no == 20 && have_hero) { /* test: Redbeard at the top of this ladder (the bosses climb up after him) */
            int l = CLAMP(atoi(TESTENV("BRW_LADTOP")), 0, w->nlad - 1);
            Vec3 q = v3_add(w->lad_top[l], v3_scale(w->lad_out[l], -3.0f));
            G.hero.pos = v3(q.x, q.y + 1.0f, q.z), G.hero.vel = v3(0, 0, 0);
            for (int k = 0; k < w->nlad; k++) LOG("ladder %d: %.0f %.1f %.0f -> %.1f out %.1f %.1f down %d", k, w->lad_bot[k].x, w->lad_bot[k].y, w->lad_bot[k].z, w->lad_top[k].y, w->lad_out[k].x, w->lad_out[k].z, w->lad_down[k]);
        }
        if (TESTENV("BRW_TEST_LADDOWN")) { /* test: on the dungeon's ladder at its top (frame 30), climbing down; his height logged */
            if (frame_no == 30)
                for (int i = 0; i < w->nlad; i++)
                    if (w->lad_down[i]) { G.hero.on_ladder = i + 1, G.hero.ladder_t = 0.9f, G.hero.pos = w->lad_top[i]; break; }
            if (frame_no > 30 && frame_no % 10 == 0) LOG("laddown f%d: %.1f %.1f %.1f ladder %d ground %d vy %.1f", frame_no, G.hero.pos.x, G.hero.pos.y, G.hero.pos.z, G.hero.on_ladder, G.hero.on_ground, G.hero.vel.y);
        }
        if (TESTENV("BRW_TEST_SIGN") && frame_no == 80) { /* test: {X} at the sign (BRW_SPAWN next to it) */
            LOG("sign test: hero %.1f %.1f %.1f, sign %.1f %.1f %.1f, near %d", G.hero.pos.x, G.hero.pos.y, G.hero.pos.z, w->sign_at.x, w->sign_at.y, w->sign_at.z, signboard_near(w, G.hero.pos));
            in.pressed |= BTN_X;
        }
        if (TESTENV("BRW_TEST_SHOP") && seller >= 0 && !cmb.shop_open && !designer_is_open() && !carbuild_is_open() && !paintsign_is_open() && frame_no < (cmb.shop_kind == 12 ? 170 : cmb.shop_kind == 13 ? 60 : 500)) { /* test: open the menu (once) with some gold */
            cmb.shop_open = 1;
            cmb.gold = 25;
            cmb.shop_sel = 3;
            { int role = w->posts[peds.p[seller].post - 1].role;
              cmb.shop_kind = post_shop_kind(role); }
            if (cmb.shop_kind == 4) { cmb.gold = 60; cmb.shop_sel = 0; }
            if (cmb.shop_kind == 5) { cmb.gold = 10; cmb.shop_sel = 1; } /* (red) */
            if (cmb.shop_kind == 10 || cmb.shop_kind == 12) cmb.shop_sel = 0;
            if ((cmb.shop_kind >= 7 && cmb.shop_kind <= 9) || cmb.shop_kind == 11 || cmb.shop_kind == 13) { cmb.shop_open = 0; in.pressed |= BTN_X; } /* (the barracks, the clothes shop: the real way in - {X}) */
            if (TESTENV("BRW_TEST_GOLD")) cmb.gold = atoi(TESTENV("BRW_TEST_GOLD"));
        }
        if (TESTENV("BRW_TEST_SHOP") && (cmb.shop_kind == 5 || cmb.shop_kind == 10 || cmb.shop_kind == 12) && cmb.shop_open && frame_no == 150) in.pressed |= BTN_X; /* paint test: buy red (10: slow time) */
        if (TESTENV("BRW_TEST_SHOP") && cmb.shop_kind == 12 && cmb.shop_open && frame_no == 170) in.pressed |= BTN_Y; /* (closed again: the wind starts) */
        if (TESTENV("BRW_TEST_SHOP") && designer_is_open() && atoi(TESTENV("BRW_TEST_SHOP")) >= 7 && frame_no == atoi(TESTENV("BRW_TEST_SHOP_BUY") ? TESTENV("BRW_TEST_SHOP_BUY") : "150"))
            in.pressed |= BTN_X; /* designer test: BYG */
        if (TESTENV("BRW_TEST_BUY_MORE") && atoi(TESTENV("BRW_TEST_SHOP")) == 7 && frame_no > 400 && frame_no % 120 == 0 &&
            frame_no < 400 + 120 * atoi(TESTENV("BRW_TEST_BUY_MORE"))) { /* round 69 test: buy again and again (reopen, BYG) */
            if (!designer_is_open()) in.pressed |= BTN_X;
            LOG("buy-more test %d: %d designed soldiers, gold %d (%s)", frame_no, peds_customs(&peds), cmb.gold, cmb.msg);
        }
        if (TESTENV("BRW_TEST_BUY_MORE") && designer_is_open() && frame_no > 400 && frame_no % 120 == 60) in.pressed |= BTN_X;
        if (TESTENV("BRW_SIGN_SMASH") && have_hero && !G.in_car && frame_no > 150 && frame_no % 40 == 0) { /* test: in front of the banner / an activist's sign, and hit it */
            Mat4 tm;
            struct Model *tmo;
            int ok = peds_banner_at(&peds, &tm);
            for (int i = 0; i < MAX_STREET && !ok; i++) ok = peds.p[i].sign && peds.p[i].state == PED_WALK && peds_sign_at(&peds, i, &tm, &tmo);
            if (ok) G.hero.pos = m4_point(&tm, v3(2.4f, 0.4f, 0)), G.hero.yaw = atan2f(tm.m[2], -tm.m[0]), in.pressed |= BTN_FIRE;
        }
        if (TESTENV("BRW_TRIP") && have_hero && !G.in_car) { /* test: x,z,from,to - somewhere else on foot between those frames, then back again */
            static Vec3 left;
            f32 tx = 0, tz = 0;
            int f0 = 0, f1 = 0;
            GroundHit g;
            sscanf(TESTENV("BRW_TRIP"), "%f,%f,%d,%d", &tx, &tz, &f0, &f1);
            if (frame_no == f0 && world_ground(w, tx, tz, 400.0f, &g)) left = G.hero.pos, G.hero.pos = v3(tx, g.y + 0.5f, tz), G.hero.vel = v3(0, 0, 0), LOG("trip: away");
            if (frame_no == f1) G.hero.pos = left, G.hero.vel = v3(0, 0, 0), LOG("trip: back");
        }
        if (TESTENV("BRW_DIE_AT") && frame_no == atoi(TESTENV("BRW_DIE_AT"))) { cmb.armor = 0; combat_damage(&cmb, 9999.0f); LOG("test: Redbeard dies"); } /* (19-12) */
        if (TESTENV("BRW_KILL_SELLER") && frame_no % 600 == 200) { /* test: kill the painter once, log him coming back (2 min) */
            int k = peds_near_post(&peds, w, w->paint_c, POST_PAINTER, 40.0f);
            LOG("seller test %d: painter %s", frame_no, k >= 0 ? "there" : "gone");
            if (k >= 0 && frame_no == 200) peds_hurt(&peds, k, 99, v3(1, 0, 0), 0);
        }
        if (TESTENV("BRW_TEST_SHOP") && cmb.shop_kind == 4) { /* Octan test: buy, then get in */
            if (frame_no == 99 && TESTENV("BRW_TEST_NITRO") && atoi(TESTENV("BRW_TEST_NITRO")) == 2 && G.nparked) G.parked[0].heli = 1; /* (2: for the helicopter) */
            if (frame_no == 100 && cmb.shop_open) { if (TESTENV("BRW_TEST_NITRO")) cmb.shop_sel = 2; in.pressed |= BTN_X; } /* (nitro test: the 3rd line) */
            if (frame_no == 125 && !G.in_car) G.hero.pos = v3_add(G.hero.pos, v3(3.0f, 0, 0)); /* step towards the car */
            if (frame_no == 130 && !G.in_car) in.pressed |= BTN_X;
            if (frame_no == 101 || frame_no == 135) LOG("octan test: gold %d, parked heli %d, in car %d heli %d (%s)", cmb.gold,
                                                       G.nparked ? G.parked[0].heli : -1, G.in_car, G.heli, cmb.msg);
        }
        if (TESTENV("BRW_TEST_SHOP") && cmb.shop_kind == 6 && cmb.shop_open) { /* round 58g test: buy the Ice Planet soldier, then try a second */
            if (frame_no == 100 || frame_no == 140) { cmb.shop_sel = 0; in.pressed |= BTN_X; }
            if (frame_no == 101 || frame_no == 141) LOG("ice soldier test: gold %d (%s)", cmb.gold, cmb.msg);
        }
        if (TESTENV("BRW_TEST_CARBUILD") && frame_no == 30) carbuild_open(); /* test: the car builder straight away (BRW_CB_CHAS, BRW_CB_STATE) */
        if (TESTENV("BRW_TEST_DESIGNER") && frame_no == 30) designer_open(); /* test: the barracks' designer straight away (BRW_DESIGN=...) */
        if (cmb.shop_open && cmb.shop_kind == 7) { cmb.shop_open = 0; designer_open(); } /* round 62: the barracks: design a soldier */
        if (cmb.shop_open && cmb.shop_kind == 8) { cmb.shop_open = 0; designer_open_outfit(G.outfit); } /* round 65: the clothes shop */
        cmb.in_menu = cmb.shop_open || designer_is_open() || carbuild_is_open() || signboard_is_open() || paintsign_is_open() || dj_is_open() || math_is_open() || toilet_active() || gym_active() || dungeon_asking(); /* (no one hurts him while he shops: combat_damage) */
        peds.hero_safe = cmb.in_menu || title_on(); /* (and nobody attacks him: they wait - 14-12; the title screen too) */
        if (TESTENV("BRW_LOGPAL") && frame_no % 60 == 0) { /* test: his health, and who near him is after him / takes him for one of them */
            int nh = 0, np = 0;
            for (int k = 0; k < MAX_PEDS; k++) if (peds.p[k].active && v3_dist_xz(peds.p[k].a.pos, G.hero.pos) < 90.0f) nh += peds.p[k].hostile != 0, np += peds.p[k].pal;
            LOG("disguise: f%d hp %.1f, %d hostile, %d pals", frame_no, cmb.hp, nh, np);
        }
        if (TESTENV("BRW_TEST_MENUHURT") && cmb.in_menu && frame_no % 30 == 0) { combat_damage(&cmb, 5.0f); LOG("menu hurt test: hp %.1f", cmb.hp); }
        if (designer_is_open()) {
            if (G.in_car || !have_hero || (seller < 0 && !TESTENV("BRW_TEST_DESIGNER")) || cmb.dead_t > 0) designer_close();
            int dpx = (in.pressed & (BTN_X | BTN_A)) != 0;
            int dbuy = designer_update(&in, dt);
            if (designer_is_open()) { /* (build the preview figure here, not mid-drawing) */
                if (designer_mode()) peds_outfit_preview(designer_outfit_sel());
                else peds_design_preview(&peds, designer_sel());
            }
            if (!dbuy && !designer_is_open()) { if (X.cancel) snd_play(X.cancel, 0.8f, 1.0f, 0, 0); } /* (round 64: menu sounds) */
            else if (dpx && X.confirm) snd_play(X.confirm, 0.7f, 1.0f, 0, 0);
            if (dbuy && designer_mode()) { /* round 65: KØB - Redbeard in his new clothes */
                cmb.msg_t = 3.0f;
                if (cmb.gold < OUTFIT_PRICE) snprintf(cmb.msg, sizeof cmb.msg, T("[GOLD][X] YOU NEED %d MORE GOLD"), OUTFIT_PRICE - cmb.gold);
                else {
                    cmb.gold -= OUTFIT_PRICE;
                    memcpy(G.outfit, designer_outfit_sel(), OUT_ROWS);
                    peds_outfit_wear(&G.hero, G.outfit);
                    snprintf(cmb.msg, sizeof cmb.msg, "[STAR][OK] LOOKING GOOD, CAPTAIN! NEW CLOTHES!");
                    int fp, ff = peds_outfit_fac(G.outfit, &fp);
                    if (fp == 3) snprintf(cmb.msg, sizeof cmb.msg, T("[SHIRT][OK] %s: YOU ARE ONE OF US!"), lang_tr(peds_fac_name(ff))), cmb.msg_t = 5.0f;
                    combat_magic(&cmb, v3_add(G.hero.pos, v3(0, 2.0f, 0)));
                    if (X.coin) snd_play(X.coin, 0.7f, 1.0f, 0, 0);
                    designer_close();
                }
                if (TESTENV("BRW_TEST_SHOP")) LOG("outfit test: %s, gold %d, wearing %d %d %d %d", cmb.msg, cmb.gold, G.outfit[0], G.outfit[1], G.outfit[2], G.outfit[3]);
            } else if (dbuy) { /* BYG */
                cmb.msg_t = 3.0f;
                if (peds_customs(&peds) >= CUSTOM_MAX)
                    snprintf(cmb.msg, sizeof cmb.msg, T("[PIRATE][X] YOU ALREADY HAVE %d DESIGNED SOLDIERS"), CUSTOM_MAX);
                else if (cmb.gold < CUSTOM_PRICE)
                    snprintf(cmb.msg, sizeof cmb.msg, T("[GOLD][X] YOU NEED %d MORE GOLD"), CUSTOM_PRICE - cmb.gold);
                else {
                    int sl = peds_hire_custom(&peds, G.hero.pos, designer_sel());
                    if (sl) { /* round 69: out in the open, not inside the barracks (a big one stuck in its wall): 10 away from him,
                               * the direction with the most room (raycasts at hip and head height, a wall test, ground at his level) */
                        Ped *np = &peds.p[sl - 1];
                        f32 best = -1, by = 0;
                        Vec3 bp = np->a.pos;
                        for (int k = 0; k < 16; k++) {
                            f32 an = 6.2831853f * k / 16.0f, cx = cosf(an), cz = sinf(an);
                            Vec3 h0 = v3_add(G.hero.pos, v3(0, 1.5f, 0));
                            f32 f = MIN(world_raycast(w, h0, v3_add(h0, v3(cx * 16, 0, cz * 16))),
                                        world_raycast(w, v3_add(h0, v3(0, 3.5f, 0)), v3_add(h0, v3(cx * 16, 3.5f, cz * 16))));
                            Vec3 at = v3_add(G.hero.pos, v3(cx * 10, 2.0f, cz * 10));
                            GroundHit gh;
                            if (!world_ground(w, at.x, at.z, at.y + 3.0f, &gh) || fabsf(gh.y - G.hero.pos.y) > 3.0f) continue;
                            Vec3 c = v3(at.x, gh.y + 2.5f, at.z), pn;
                            if (world_push_sphere(w, &c, 2.4f, 0.5f, &pn)) f *= 0.5f;
                            if (f > best) best = f, bp = v3(at.x, gh.y + 0.3f, at.z), by = an;
                        }
                        if (best > 0.6f) np->a.pos = bp;
                        (void)by;
                        if (TESTENV("BRW_TEST_SHOP")) LOG("designer test: placed %.0f %.0f (room %.2f), hero %.0f %.0f", np->a.pos.x, np->a.pos.z, best,
                                                          G.hero.pos.x, G.hero.pos.z);
                    }
                    if (TESTENV("BRW_TEST_SHOP")) LOG("designer test: soldier in slot %d", sl - 1);
                    if (sl) {
                        cmb.gold -= CUSTOM_PRICE;
                        snprintf(cmb.msg, sizeof cmb.msg, "[PIRATE][OK] YOUR SOLDIER IS READY!");
                        combat_magic(&cmb, v3_add(peds.p[sl - 1].a.pos, v3(0, 2.0f, 0)));
                        if (X.coin) snd_play(X.coin, 0.7f, 1.0f, 0, 0);
                        if (X.nmrc) speech_say(&X, vb_pick(X.mrc, (u32)(now * 7)), 1.3f, 0.95f, 0, -1, 1);
                        designer_close();
                    } else snprintf(cmb.msg, sizeof cmb.msg, "[PIRATE][X] TRY AGAIN IN A MOMENT");
                }
                if (TESTENV("BRW_TEST_SHOP")) LOG("designer test: %s, gold %d, %d designed soldiers", cmb.msg, cmb.gold, peds_customs(&peds));
            }
            in.lx = in.ly = 0;
            in.pressed &= ~(BTN_X | BTN_A | BTN_FIRE | BTN_Y | BTN_B | BTN_UP | BTN_DOWN | BTN_LEFT | BTN_RIGHT | BTN_L | BTN_WPN_PREV | BTN_PU | BTN_PU_PREV | BTN_TAUNT | BTN_R);
            in.held &= ~(BTN_FIRE | BTN_A | BTN_B);
        }
        if (math_is_open()) { /* 16-12: the maths school's sums */
            if (G.in_car || !have_hero || cmb.dead_t > 0) math_close();
            if (TESTENV("BRW_TEST_MATH")) { /* test: answer right (BRW_TEST_MATH=1) or wrong (2) every 120 frames */
                if (frame_no % 120 == 60) in.pressed |= BTN_X;
                if (frame_no % 120 == 50 && atoi(TESTENV("BRW_TEST_MATH")) == 1) math_test_right();
            }
            int was_safe = math_is_safe();
            if (TESTENV("BRW_TEST_SAFE") && was_safe && frame_no % 120 == 50) { /* test: 1 right, 2 wrong, 3 wrong then right ... */
                int m = atoi(TESTENV("BRW_TEST_SAFE"));
                int ok = m == 1 || (m == 3 && !(g_safe_test_n & 1));
                if (ok) math_test_right(); else math_test_wrong();
                LOG("safe test: frame %d - answering %s", frame_no, ok ? "right" : "wrong");
            }
            if (TESTENV("BRW_TEST_SAFE") && was_safe && frame_no % 120 == 60) in.pressed |= BTN_X;
            int r = math_update(&in, was_safe ? real_dt : dt);
            if (r == 1 && was_safe) {
                int lock = math_is_lock();
                safe_answer(&ctx, 1);
                if (X.coin && !lock) snd_play(X.coin, 1.0f, 1.0f, 0, 0);
                if (X.ncr_p) speech_say(&X, X.cr_p[(u32)(now * 7) % (u32)X.ncr_p], 1.2f, 1.0f, 0, -1, 1);
            } else if (r == 1) {
                cmb.gold++;
                if (X.coin) snd_play(X.coin, 1.0f, 1.0f, 0, 0);
                if (X.ncr_p) speech_say(&X, X.cr_p[(u32)(now * 7) % (u32)X.ncr_p], 1.2f, 1.0f, 0, -1, 1);
            } else if (r == -1) {
                if (X.cancel) snd_play(X.cancel, 0.8f, 0.8f, 0, 0);
                if (X.ncr_n) speech_say(&X, X.cr_n[(u32)(now * 7) % (u32)X.ncr_n], 1.2f, 1.0f, 0, -1, 1);
            } else if (r == 2 && X.cancel) snd_play(X.cancel, 0.8f, 1.0f, 0, 0);
            if (r && r != 2 && was_safe) LOG("safe: sum %s, gold %d", r == 1 ? "right" : "wrong", cmb.gold);
            if (r && r != 2 && TESTENV("BRW_TEST_MATH")) LOG("math test: %s, level %d, gold %d", r == 1 ? "right" : "wrong", math_level(), cmb.gold);
            in.lx = in.ly = 0;
            in.pressed &= ~(BTN_X | BTN_A | BTN_FIRE | BTN_Y | BTN_B | BTN_UP | BTN_DOWN | BTN_LEFT | BTN_RIGHT | BTN_L | BTN_WPN_PREV | BTN_PU | BTN_PU_PREV | BTN_TAUNT | BTN_R | BTN_START | BTN_BACK);
            in.held &= ~(BTN_FIRE | BTN_A | BTN_B);
        }
        if (signboard_is_open()) { /* round 71: writing on the sign */
            if (G.in_car || !have_hero || cmb.dead_t > 0) signboard_close();
            if (TESTENV("BRW_TEST_SHOP") && signboard_is_plate()) { /* test: the plate's text, OK */
                if (frame_no == 140) signboard_test_type(TESTENV("BRW_TEST_PLATE") ? TESTENV("BRW_TEST_PLATE") : "~RØDSKÆG");
                if (frame_no == 200) in.pressed |= BTN_START;
            }
            if (TESTENV("BRW_TEST_SIGN")) { /* test: move round the keys, type, OK */
                static const int k_seq[][2] = {{90, BTN_RIGHT}, {96, BTN_RIGHT}, {102, BTN_DOWN}, {108, BTN_X}, {114, BTN_DOWN}, {120, BTN_DOWN},
                                               {126, BTN_DOWN}, {132, BTN_X}};
                for (int k = 0; k < (int)(sizeof k_seq / sizeof *k_seq); k++) if (frame_no == k_seq[k][0]) in.pressed |= (u32)k_seq[k][1];
                if (frame_no == 140) signboard_test_type(TESTENV("BRW_TEST_SIGN")[0] > '1' ? TESTENV("BRW_TEST_SIGN") : "SKUDDI|ER SEJ!");
                if (frame_no == 200) in.pressed |= BTN_START;
            }
            int r = signboard_update(&in, dt);
            int ev = signboard_event();
            if (ev == 1 && X.confirm) snd_play(X.confirm, 0.5f, 1.5f, 0, 0);
            else if (ev == -1 && X.cancel) snd_play(X.cancel, 0.5f, 1.3f, 0, 0);
            else if (ev == 2 && X.cancel) snd_play(X.cancel, 0.8f, 0.8f, 0, 0);
            if (r == 2 && X.cancel) snd_play(X.cancel, 0.8f, 1.0f, 0, 0);
            if (r == 1 && signboard_is_plate()) { /* 16-12: the new number plate on the car in the garage (1 gold) */
                char t[PLATE_BYTES];
                signboard_plate_text(t, sizeof t);
                int k = g_plate_car;
                cmb.msg_t = 3.5f;
                if (k < 0 || k >= G.nparked || plate_garage_car(w) != k) snprintf(cmb.msg, sizeof cmb.msg, "[CAR][X] THE CAR IS NOT IN THE GARAGE");
                else if (!strcmp(t, G.parked[k].plate)) snprintf(cmb.msg, sizeof cmb.msg, "[CAR][OK] THE NUMBER PLATE IS THE SAME");
                else if (cmb.gold < PLATE_PRICE) snprintf(cmb.msg, sizeof cmb.msg, T("[GOLD][X] YOU NEED %d MORE GOLD"), PLATE_PRICE - cmb.gold);
                else {
                    cmb.gold -= PLATE_PRICE;
                    snprintf(G.parked[k].plate, sizeof G.parked[k].plate, "%s", t);
                    if (t[0]) snprintf(cmb.msg, sizeof cmb.msg, T("[CAR][OK] NEW NUMBER PLATE: %s"), t);
                    else snprintf(cmb.msg, sizeof cmb.msg, "[CAR][OK] THE NUMBER PLATE IS OFF");
                    combat_magic(&cmb, v3_add(G.parked[k].pos, v3(0, 2.0f, 0)));
                    if (X.drill) snd_play(X.drill, 0.8f, 1.3f, 0, 0);
                    if (X.coin) snd_play(X.coin, 0.7f, 1.0f, 0, 0);
                    if (X.opl[3]) speech_say(&X, vb_pick(X.opl[3], (u32)(now * 10)), 1.3f, 1.0f, 0, -1, 1);
                }
                if (TESTENV("BRW_TEST_SHOP")) LOG("plate test: '%s' -> %s (gold %d)", t, cmb.msg, cmb.gold);
            } else if (r == 1) {
                char l1[48], l2[48];
                int bb = signboard_near(w, G.hero.pos) == 2;
                signboard_get(bb, 0, l1, sizeof l1), signboard_get(bb, 1, l2, sizeof l2);
                combat_magic(&cmb, bb ? v3_add(w->bill_at, v3(0, 5.0f, 0)) : v3_add(w->sign_at, v3(0, 5.0f, 0)));
                if (X.confirm) snd_play(X.confirm, 0.8f, 1.0f, 0, 0);
                if (TESTENV("BRW_TEST_SIGN")) LOG("sign test: the sign says '%s' / '%s'", l1, l2);
            }
            in.lx = in.ly = 0;
            in.pressed &= ~(BTN_X | BTN_A | BTN_FIRE | BTN_Y | BTN_B | BTN_UP | BTN_DOWN | BTN_LEFT | BTN_RIGHT | BTN_L | BTN_WPN_PREV | BTN_PU | BTN_PU_PREV | BTN_TAUNT | BTN_R | BTN_START | BTN_BACK);
            in.held &= ~(BTN_FIRE | BTN_A | BTN_B);
        }
        if (paintsign_is_open()) { /* 18-12: painting the big sign over the street */
            if (G.in_car || !have_hero || cmb.dead_t > 0) paintsign_close();
            if (TESTENV("BRW_TEST_ART") && frame_no == 80) paintsign_test("smile"), in.pressed |= BTN_START;
            if (TESTENV("BRW_TEST_PAINT") && frame_no == 120) paintsign_test("smile");
            if (TESTENV("BRW_TEST_PAINT") && frame_no == 130) in.lx = 0.7f, in.ly = 0.3f; /* (the brush moves a little) */
            if (TESTENV("BRW_TEST_PAINT") && frame_no == 180) in.pressed |= BTN_START;
            int r = paintsign_update(&in, dt), ev = paintsign_event();
            static f32 s_brush;
            if (ev == 1 && X.confirm) snd_play(X.confirm, 0.5f, 1.4f, 0, 0);
            if (ev == 2 && (s_brush -= dt) <= 0 && X.drill) s_brush = 0.25f, snd_play(X.drill, 0.12f, 2.2f, 0, 0); /* (a soft scratch while painting) */
            if (r == 2 && X.cancel) snd_play(X.cancel, 0.8f, 1.0f, 0, 0);
            if (r == 1 && paintsign_car() >= 0) { /* a car's own paint: paid and on the car (an empty picture: nothing happens) */
                int k = g_art_car, sl = paintsign_car();
                g_art_car = -1;
                if (k >= 0 && k < G.nparked && !paintsign_blank(1 + sl) && cmb.gold >= PAINT_PRICE) {
                    cmb.gold -= PAINT_PRICE;
                    G.parked[k].paint = CAR_ART + sl;
                    paintsign_world_update();
                    carvis_paint_body(G.parked[k].vis, G.parked[k].paint); /* (made here, not while drawing) */
                    combat_magic(&cmb, v3_add(G.parked[k].pos, v3(0, 2.0f, 0)));
                    if (X.drill) snd_play(X.drill, 1.0f, 1.0f, 0, 0);
                    if (X.apa[3]) speech_say(&X, vb_pick(X.apa[3], (u32)(now * 10)), 1.3f, 1.0f, 0, -1, 1);
                    cmb.msg_t = 3.0f;
                    snprintf(cmb.msg, sizeof cmb.msg, "[CAR][PAINT][OK] YOUR PICTURE IS ALL OVER THE CAR!");
                    LOG("own paint: car %d gets picture %d, gold %d", k, sl, cmb.gold);
                }
            } else if (r == 1) {
                combat_magic(&cmb, w->psign_c);
                if (X.confirm) snd_play(X.confirm, 0.8f, 1.0f, 0, 0);
                if (X.coin) snd_play(X.coin, 0.6f, 1.3f, 0, 0);
                cmb.msg_t = 3.0f;
                snprintf(cmb.msg, sizeof cmb.msg, "[PAINT][OK] YOUR PICTURE IS ON THE SIGN!");
            }
            in.lx = in.ly = 0;
            in.pressed &= ~(BTN_X | BTN_A | BTN_FIRE | BTN_Y | BTN_B | BTN_UP | BTN_DOWN | BTN_LEFT | BTN_RIGHT | BTN_L | BTN_WPN_PREV | BTN_PU | BTN_PU_PREV | BTN_TAUNT | BTN_R | BTN_START | BTN_BACK);
            in.held &= ~(BTN_FIRE | BTN_A | BTN_B | BTN_X | BTN_UP | BTN_DOWN | BTN_LEFT | BTN_RIGHT);
        }
        paintsign_world_update(); /* (a new picture: built here, not while drawing) */
        if (TESTENV("BRW_TEST_PAINT") && frame_no == 60 && !paintsign_is_open()) paintsign_open(); /* test: open the painting */
        if (carbuild_is_open()) { /* round 70: the car builder */
            if (G.in_car || !have_hero || (seller < 0 && !TESTENV("BRW_TEST_CARBUILD")) || cmb.dead_t > 0) carbuild_close();
            if (TESTENV("BRW_TEST_SHOP") && atoi(TESTENV("BRW_TEST_SHOP")) == 9) { /* test: a few moves, then BYG */
                /* (round 76: VÆLG KLODS, brick 2, colour +1, turn, on, right, on, done; VÆLG KLODS, left x2 = SLET, take one off, done,
                 * right = KØB; BRW_TEST_CB_ASK=1: ANNULLER, ja, nej (stays); =2: then ANNULLER, ja, ja (out)) */
                static const int k_seq[][2] = {{110, BTN_X}, {120, BTN_RIGHT}, {130, BTN_X}, {140, BTN_RIGHT}, {150, BTN_X}, {160, BTN_TAUNT},
                                               {170, BTN_X}, {180, BTN_RIGHT}, {185, BTN_RIGHT}, {190, BTN_X}, {200, BTN_Y}, {210, BTN_RIGHT},
                                               {220, BTN_X}, {240, BTN_X}, {250, BTN_X}, {260, BTN_Y}, {270, BTN_RIGHT}};
                static const int k_ask[][2] = {{280, BTN_RIGHT}, {290, BTN_X}, {300, BTN_RIGHT}, {310, BTN_X}, {320, BTN_X}, {330, BTN_X}, {340, BTN_RIGHT}, {350, BTN_X}, {360, BTN_RIGHT}, {370, BTN_X}};
                if (TESTENV("BRW_TEST_CB_ASK")) for (int k = 0; k < (atoi(TESTENV("BRW_TEST_CB_ASK")) == 2 ? 10 : 5); k++) if (frame_no == k_ask[k][0]) in.pressed |= (u32)k_ask[k][1];
                int stop = TESTENV("BRW_TEST_SHOP_BUY") ? atoi(TESTENV("BRW_TEST_SHOP_BUY")) : 400;
                for (int k = 0; k < (int)(sizeof k_seq / sizeof *k_seq); k++) if (frame_no == k_seq[k][0] && frame_no < stop) in.pressed |= (u32)k_seq[k][1];
            }
            int r = carbuild_update(&in, dt);
            if (TESTENV("BRW_TEST_SHOP") && atoi(TESTENV("BRW_TEST_SHOP")) == 9 && frame_no == (TESTENV("BRW_TEST_SHOP_BUY") ? atoi(TESTENV("BRW_TEST_SHOP_BUY")) : 400) + 2)
                r = 1; /* (test: BYG) */
            int ev = carbuild_event();
            if (ev == 1 && X.confirm) snd_play(X.confirm, 0.7f, 1.3f, 0, 0);
            else if (ev == -1 && X.cancel) snd_play(X.cancel, 0.6f, 1.2f, 0, 0);
            else if (ev == 2 && X.cancel) snd_play(X.cancel, 0.8f, 0.8f, 0, 0);
            else if (ev == 3 && X.confirm) snd_play(X.confirm, 0.35f, 1.7f, 0, 0); /* (round 76: moving in the menu) */
            else if (ev == 4 && X.cancel) snd_play(X.cancel, 1.0f, 0.6f, 0, 0);   /* (the warning) */
            if (r == 2 && X.cancel) snd_play(X.cancel, 0.8f, 1.0f, 0, 0);
            if (r == 2 && TESTENV("BRW_TEST_SHOP")) LOG("car builder test: left the builder at frame %d", frame_no);
            if (r == 1) { /* BYG: 10 gold, the car stands in the garage facing out, the door opens */
                int slot = free_car_slot(), vis = -1;
                cmb.msg_t = 3.5f;
                if (garage_has_car(w)) snprintf(cmb.msg, sizeof cmb.msg, "[CAR][X] THERE IS A CAR IN THE GARAGE");
                else if (cmb.gold < CB_PRICE) snprintf(cmb.msg, sizeof cmb.msg, T("[GOLD][X] YOU NEED %d MORE GOLD"), CB_PRICE - cmb.gold);
                else if (slot < 0 || G.nparked >= MAX_PARKED || (vis = carbuild_make(slot, carbuild_current())) < 0)
                    snprintf(cmb.msg, sizeof cmb.msg, "[CAR][X] THERE IS NO ROOM FOR MORE CARS");
                else {
                    cmb.gold -= CB_PRICE;
                    Vec3 u = w->gar_u;
                    f32 yaw = atan2f(u.x, u.z); /* (facing out of the door: the garage's -z = (u.z, 0, -u.x); forward = (cos, 0, -sin)) */
                    G.parked[G.nparked++] = (Parked){vis, v3_add(w->gar_c, v3(0, 0.5f, 0)), yaw, 0, 0, 0, 0, 0, {0}, 0};
                    snprintf(cmb.msg, sizeof cmb.msg, "[CAR][OK] YOUR NEW CAR IS IN THE GARAGE!");
                    combat_magic(&cmb, v3_add(w->gar_c, v3(0, 3.0f, 0)));
                    if (X.coin) snd_play(X.coin, 0.7f, 1.0f, 0, 0);
                    if (X.ocb[3]) speech_say(&X, vb_pick(X.ocb[3], (u32)(now * 10)), 1.3f, 1.0f, 0, -1, 1);
                    carbuild_forget_draft();
                    carbuild_close();
                }
                if (TESTENV("BRW_TEST_SHOP")) LOG("car builder test: %s, gold %d, vis %d, %d bricks", cmb.msg, cmb.gold, vis, carbuild_current()->n);
            }
            in.lx = in.ly = 0;
            in.pressed &= ~(BTN_X | BTN_A | BTN_FIRE | BTN_Y | BTN_B | BTN_UP | BTN_DOWN | BTN_LEFT | BTN_RIGHT | BTN_L | BTN_WPN_PREV | BTN_PU | BTN_PU_PREV | BTN_TAUNT | BTN_R);
            in.held &= ~(BTN_FIRE | BTN_A | BTN_B);
        }
        { /* round 70: the workshop's glass door - open only while a car stands in the garage (a built one comes out; his own can't get in),
           * held open while he is in the doorway; shut it is a wall (its collision tris go_thru while open) */
            Vec3 me_at = G.in_car ? G.car.pos : G.hero.pos;
            int want = w->gdoor_nt > 0 && (garage_has_car(w) || (g_gdoor > 0.05f && in_garage(w, me_at, 5.0f)));
            g_gdoor = CLAMP(g_gdoor + (want ? 0.7f : -0.7f) * dt, 0.0f, 1.0f);
            u16 sf = g_gdoor > 0.9f ? 3 : 1;
            for (int t = 0; t < w->gdoor_nt; t++) w->tris[w->gdoor_t0 + t].surf = sf;
        }
        if (!cmb.shop_open && cmb.dead_t <= 0 && statue_input(&ctx, in.pressed, in.held, dt)) in.pressed &= ~BTN_X; /* 20-12: the gold statue (held: coin after coin) */
        if (cmb.shop_open) {
            static f32 last_ly;
            int up = (in.pressed & BTN_UP) || (in.ly > 0.5f && last_ly <= 0.5f);
            int down = (in.pressed & BTN_DOWN) || (in.ly < -0.5f && last_ly >= -0.5f);
            last_ly = in.ly;
            int bought = combat_shop(&cmb, up, down, (in.pressed & (BTN_X | BTN_A)) != 0);
            if (in.pressed & (BTN_X | BTN_A)) { /* (round 64: menu sounds - "GÅ UD" closed it: cancel) */
                const Sound *ms = cmb.shop_open ? X.confirm : X.cancel;
                if (ms) snd_play(ms, 0.7f, 1.0f, 0, 0);
            }
            if (bought == 5) { /* the ultra soldier with the minigun (only one at a time) */
                if (peds_hire_ultra(&peds, G.hero.pos)) {
                    if (X.nmrc) speech_say(&X, vb_pick(X.mrc, (u32)(now * 7)), 1.95f, 0.8f, 0, -1, 1);
                    cmb.msg_t = 3.0f;
                    snprintf(cmb.msg, sizeof cmb.msg, "[MINIGUN][OK] THE ULTRA SOLDIER IS WITH YOU!");
                } else {
                    cmb.gold += ULTRA_PRICE;
                    cmb.msg_t = 2.5f;
                    snprintf(cmb.msg, sizeof cmb.msg, "[MINIGUN][X] YOU ALREADY HAVE AN ULTRA SOLDIER");
                }
            }
            if (bought == 6) { /* round 58g: the Ice Planet soldier (one at a time) */
                cmb.msg_t = 2.5f;
                int sl = peds_hire_ice(&peds, G.hero.pos);
                if (TESTENV("BRW_TEST_SHOP")) LOG("ice soldier: slot %d", sl - 1);
                if (sl) snprintf(cmb.msg, sizeof cmb.msg, "[SAW][OK] THE ICE PLANET SOLDIER IS WITH YOU!");
                else {
                    cmb.gold += 10;
                    snprintf(cmb.msg, sizeof cmb.msg, "[SAW][X] YOU ALREADY HAVE AN ICE PLANET SOLDIER");
                }
            }
            if (bought == 2) { /* a pirate soldier joins Redbeard */
                if (peds_hire(&peds, w, G.hero.pos)) {
                    if (X.nmrc) speech_say(&X, vb_pick(X.mrc, (u32)(now * 7)), 1.3f, 0.95f, 0, -1, 1);
                } else {
                    cmb.gold += 10;
                    cmb.msg_t = 2.5f;
                    snprintf(cmb.msg, sizeof cmb.msg, "[PIRATE][X] YOU ALREADY HAVE TWO SOLDIERS");
                }
            }
            if (bought == 3 || bought == 4) { /* Octan: rebuild his parked car (the one standing at the station) */
                int best = -1, ok = 0;
                f32 bd = 45.0f * 45.0f;
                for (int k = 0; k < G.nparked; k++) {
                    Vec3 d = v3_sub(G.parked[k].pos, G.hero.pos);
                    if (v3_dot(d, d) < bd && G.parked[k].heli == (bought == 4)) { bd = v3_dot(d, d); best = k; }
                }
                cmb.msg_t = 3.0f;
                if (best < 0)
                    snprintf(cmb.msg, sizeof cmb.msg, bought == 3 ? "[CAR][FUEL] DRIVE YOUR CAR TO THE GAS STATION" : "[HELI][FUEL] LAND THE HELICOPTER AT THE GAS STATION");
                else if (bought == 3 && !cmb.heli_paid && cmb.gold < HELI_PRICE)
                    snprintf(cmb.msg, sizeof cmb.msg, T("[GOLD][X] YOU NEED %d MORE GOLD"), HELI_PRICE - cmb.gold);
                else {
                    if (bought == 3 && !cmb.heli_paid) { cmb.gold -= HELI_PRICE; cmb.heli_paid = 1; } /* paid once: free ever after */
                    G.parked[best].heli = bought == 3;
                    snprintf(cmb.msg, sizeof cmb.msg, bought == 3 ? "[HELI][OK] HELICOPTER! [UP]{A}  [DOWN]{HB}" : "[CAR][OK] IT'S A CAR AGAIN");
                    { char t[sizeof cmb.msg]; key_text(t, sizeof t, cmb.msg); memcpy(cmb.msg, t, sizeof t); }
                    ok = bought == 3; /* (the coin sound) */
                    if (X.hitenv) snd_play(X.hitenv, 0.8f, 0.7f, 0, 0);
                    cmb.shop_open = 0;
                }
                bought = ok;
            }
            if (bought == 7) { /* round 69: Octan's nitro turbo for the car parked at the station */
                int best = -1;
                f32 bd = 45.0f * 45.0f;
                for (int k = 0; k < G.nparked; k++) {
                    Vec3 d = v3_sub(G.parked[k].pos, G.hero.pos);
                    if (v3_dot(d, d) < bd && G.parked[k].heli <= 1 && !G.parked[k].burning) { bd = v3_dot(d, d); best = k; }
                }
                cmb.msg_t = 3.0f;
                if (best < 0) snprintf(cmb.msg, sizeof cmb.msg, "[CAR][FUEL] PARK YOUR CAR AT THE GAS STATION");
                else if (G.parked[best].nitro) snprintf(cmb.msg, sizeof cmb.msg, "[CAR][FIRE] THE CAR ALREADY HAS NITRO");
                else if (cmb.gold < NITRO_PRICE) snprintf(cmb.msg, sizeof cmb.msg, T("[GOLD][X] YOU NEED %d MORE GOLD"), NITRO_PRICE - cmb.gold);
                else {
                    cmb.gold -= NITRO_PRICE;
                    G.parked[best].nitro = 1;
                    snprintf(cmb.msg, sizeof cmb.msg, "%s", G.parked[best].heli ? T("[FIRE][HELI][OK] NITRO! THE HELICOPTER FLIES MUCH FASTER!") : T("[FIRE][CAR][OK] NITRO! THE CAR IS 5 TIMES FASTER!"));
                    combat_magic(&cmb, v3_add(G.parked[best].pos, v3(0, 2.5f, 0)));
                    if (X.coin) snd_play(X.coin, 0.7f, 1.0f, 0, 0);
                    cmb.shop_open = 0;
                }
                if (TESTENV("BRW_TEST_SHOP")) LOG("nitro test: %s, gold %d", cmb.msg, cmb.gold);
                bought = 0;
            }
            if (bought >= 11 && bought < 10 + CAR_PAINTS) { /* the painter: the car standing in the garage gets the colour */
                int paint = bought - 10, best = -1;
                f32 bd = 14.0f * 14.0f;
                for (int k = 0; k < G.nparked && w->paint_c.y != 0; k++) {
                    Vec3 d = v3_sub(G.parked[k].pos, w->paint_c);
                    if (d.x * d.x + d.z * d.z < bd && !G.parked[k].burning && G.parked[k].heli < 2) { bd = d.x * d.x + d.z * d.z; best = k; } /* (not the dragon / spaceship) */
                }
                cmb.msg_t = 3.0f;
                if (best < 0) snprintf(cmb.msg, sizeof cmb.msg, "[CAR][X] DRIVE THE CAR INTO THE GARAGE FIRST");
                else if (cmb.gold < PAINT_PRICE) snprintf(cmb.msg, sizeof cmb.msg, T("[GOLD][X] YOU NEED %d MORE GOLD"), PAINT_PRICE - cmb.gold);
                else {
                    cmb.gold -= PAINT_PRICE;
                    G.parked[best].paint = paint;
                    snprintf(cmb.msg, sizeof cmb.msg, T("[CAR][OK] THE CAR IS PAINTED %s!"), combat_paint_name(paint));
                    if (X.drill) snd_play(X.drill, 1.0f, 1.0f, 0, 0); /* (round 64: the paint gun / drill) */
                    else if (X.hitenv) snd_play(X.hitenv, 0.5f, 1.6f, 0, 0);
                    combat_magic(&cmb, v3_add(G.parked[best].pos, v3(0, 2.0f, 0)));
                    cmb.shop_open = 0;
                    if (TESTENV("BRW_TEST_SHOP")) LOG("paint test: car %d painted %d", best, paint);
                }
                bought = 0;
            }
            if (bought && X.coin) snd_play(X.coin, 0.7f, 1.0f, 0, 0);
            if ((in.pressed & BTN_Y) || (plat_ctrl() == CTRL_GC && (in.pressed & BTN_B)) || seller < 0) { /* (GameCube: B closes) */
                if (cmb.shop_open && seller >= 0 && X.cancel) snd_play(X.cancel, 0.8f, 1.0f, 0, 0);
                cmb.shop_open = 0;
            }
            in.lx = in.ly = 0;
            in.pressed &= ~(BTN_X | BTN_A | BTN_FIRE | BTN_Y);
        } else if (dungeon_asking()) { /* knocked out in a wave: again, the hall or right out */
            static f32 ask_ly;
            int up = (in.pressed & BTN_UP) || (in.ly > 0.5f && ask_ly <= 0.5f), down = (in.pressed & BTN_DOWN) || (in.ly < -0.5f && ask_ly >= -0.5f);
            ask_ly = in.ly;
            int ch = dungeon_ask_input(up, down, (in.pressed & (BTN_X | BTN_A)) != 0);
            if (ch && (ch == 2 ? X.cancel : X.confirm)) snd_play(ch == 2 ? X.cancel : X.confirm, 0.7f, 1.0f, 0, 0);
            in.lx = in.ly = 0;
            in.pressed &= ~(BTN_X | BTN_A | BTN_FIRE | BTN_Y | BTN_UP | BTN_DOWN), in.held &= ~BTN_FIRE;
        } else if ((in.pressed & BTN_X) && seller >= 0 && /* (a car right here and the seller a step away: get in instead) */
                   !(nearest_parked(G.hero.pos, ENTER_RANGE) >= 0 && v3_len(v3_sub(peds.p[seller].a.pos, G.hero.pos)) > 4.0f)) {
            cmb.shop_open = 1;
            cmb.shop_sel = 0;
            { int role = w->posts[peds.p[seller].post - 1].role;
              cmb.shop_kind = post_shop_kind(role); }
            if (cmb.shop_kind == 7) { /* the barracks: straight to the designer (the shop HUD drawn for one frame with kind 7 read past
                                       * its table: crash) - but only with the gold for a soldier and room for one more */
                cmb.shop_open = 0;
                cmb.msg_t = 3.0f;
                if (peds_customs(&peds) >= CUSTOM_MAX)
                    snprintf(cmb.msg, sizeof cmb.msg, T("[PIRATE][X] YOU ALREADY HAVE %d DESIGNED SOLDIERS"), CUSTOM_MAX);
                else if (cmb.gold < CUSTOM_PRICE)
                    snprintf(cmb.msg, sizeof cmb.msg, T("[GOLD][X] YOU CAN'T AFFORD IT - A SOLDIER COSTS %d GOLD"), CUSTOM_PRICE);
                else { cmb.msg_t = 0; designer_open(); }
                if (cmb.msg_t > 0 && X.cancel) snd_play(X.cancel, 0.8f, 1.0f, 0, 0);
            }
            if (cmb.shop_kind == 8) { /* round 65: the clothes shop - Redbeard's outfit (only with the gold for it) */
                cmb.shop_open = 0;
                if (cmb.gold < OUTFIT_PRICE) {
                    cmb.msg_t = 3.0f;
                    snprintf(cmb.msg, sizeof cmb.msg, T("[GOLD][X] YOU CAN'T AFFORD IT - NEW CLOTHES COST %d GOLD"), OUTFIT_PRICE);
                    if (X.cancel) snd_play(X.cancel, 0.8f, 1.0f, 0, 0);
                } else designer_open_outfit(G.outfit);
            }
            if (cmb.shop_kind == 13) { /* the painter who lets one draw: the car in his garage, the price, then the canvas */
                cmb.shop_open = 0;
                g_art_car = art_garage_car(w);
                cmb.msg_t = 3.5f;
                if (g_art_car < 0) snprintf(cmb.msg, sizeof cmb.msg, "[CAR][X] DRIVE THE CAR INTO THE GARAGE FIRST");
                else if (cmb.gold < PAINT_PRICE) snprintf(cmb.msg, sizeof cmb.msg, T("[GOLD][X] YOU NEED %d MORE GOLD"), PAINT_PRICE - cmb.gold);
                else cmb.msg_t = 0;
                VoiceSet *vs = X.apa[g_art_car < 0 ? 1 : cmb.msg_t > 0 ? 2 : 0];
                if (vs) speech_say(&X, vb_pick(vs, (u32)(now * 10)), 1.3f, 1.0f, 0, -1, 1);
                if (cmb.msg_t > 0) {
                    if (X.cancel) snd_play(X.cancel, 0.8f, 1.0f, 0, 0);
                } else {
                    int fresh, sl = art_slot(g_art_car, &fresh);
                    paintsign_open_car(sl, fresh);
                    if (X.confirm) snd_play(X.confirm, 0.6f, 1.0f, 0, 0);
                }
                in.pressed &= ~BTN_X;
            } else
            if (cmb.shop_kind == 11) { /* 16-12: the number plate shop - the car must stand in its garage, 1 gold */
                cmb.shop_open = 0;
                g_plate_car = plate_garage_car(w);
                cmb.msg_t = 3.5f;
                if (g_plate_car < 0) snprintf(cmb.msg, sizeof cmb.msg, "[CAR][X] DRIVE THE CAR INTO THE GARAGE FIRST");
                else if (cmb.gold < PLATE_PRICE) snprintf(cmb.msg, sizeof cmb.msg, T("[GOLD][X] YOU NEED %d MORE GOLD"), PLATE_PRICE - cmb.gold);
                else cmb.msg_t = 0;
                if (cmb.msg_t > 0) {
                    if (X.cancel) snd_play(X.cancel, 0.8f, 1.0f, 0, 0);
                    VoiceSet *vs = X.opl[g_plate_car < 0 ? 1 : 2];
                    if (vs) speech_say(&X, vb_pick(vs, (u32)(now * 10)), 1.3f, 1.0f, 0, -1, 1);
                } else {
                    signboard_open_plate(G.parked[g_plate_car].plate);
                    if (X.confirm) snd_play(X.confirm, 0.6f, 1.0f, 0, 0);
                    if (X.opl[0]) speech_say(&X, vb_pick(X.opl[0], (u32)(now * 10)), 1.3f, 1.0f, 0, -1, 1);
                }
                in.pressed &= ~BTN_X;
            } else
            if (cmb.shop_kind == 9) { /* round 70: the Octan car builder - not with a car in the garage, not without the gold */
                cmb.shop_open = 0;
                int why = garage_has_car(w) ? 1 : cmb.gold < CB_PRICE ? 2 : free_car_slot() < 0 ? 3 : !carbuild_ready() ? 4 : 0;
                if (why) {
                    cmb.msg_t = 3.5f;
                    if (why == 1) snprintf(cmb.msg, sizeof cmb.msg, "[CAR][X] THERE IS A CAR IN THE GARAGE - DRIVE IT OUT FIRST");
                    else if (why == 2) snprintf(cmb.msg, sizeof cmb.msg, T("[GOLD][X] YOU CAN'T AFFORD IT - A CAR COSTS %d GOLD"), CB_PRICE);
                    else if (why == 3) snprintf(cmb.msg, sizeof cmb.msg, T("[CAR][X] YOU HAVE BUILT %d CARS - DRIVE ONE AWAY FIRST"), CB_SLOTS);
                    else snprintf(cmb.msg, sizeof cmb.msg, "[BUILD][X] NO BRICKS (RIP THE GAME AGAIN)");
                    if (X.cancel) snd_play(X.cancel, 0.8f, 1.0f, 0, 0);
                    if (why <= 2 && X.ocb[why]) speech_say(&X, vb_pick(X.ocb[why], (u32)(now * 10)), 1.3f, 1.0f, 0, -1, 1);
                } else {
                    carbuild_open();
                    if (X.ocb[0]) speech_say(&X, vb_pick(X.ocb[0], (u32)(now * 10)), 1.3f, 1.0f, 0, -1, 1);
                    if (TESTENV("BRW_LOGVOICE")) LOG("car builder: hello line %s (%d in the set)", X.ocb[0] ? "ok" : "missing", vb_count(X.ocb[0]));
                }
                in.pressed &= ~BTN_X;
            } else {
            in.pressed &= ~BTN_X;
            if (X.nvo[VG_SHP][0]) speech_say(&X, vb_pick(X.vo[VG_SHP][0], (u32)(now * 10)), 1.2f, 1.0f, 0, -1, 1);
            }
        } else if ((in.pressed & BTN_X) && !G.in_car && have_hero && peds_shop_shut(&peds, w, G.hero.pos)) { /* its seller is a zombie */
            snprintf(cmb.msg, sizeof cmb.msg, "[ZOMBIE][X] THE SHOP IS SHUT: THE SELLER IS A ZOMBIE");
            cmb.msg_t = 3.0f;
            if (X.cancel) snd_play(X.cancel, 0.8f, 1.0f, 0, 0);
            in.pressed &= ~BTN_X;
        } else if ((in.pressed & BTN_X) && !G.in_car && have_hero && taco_near(w, G.hero.pos)) {
            taco_buy(&ctx);
            in.pressed &= ~BTN_X;
        } else if ((in.pressed & BTN_X) && !G.in_car && have_hero && fish_near(w, G.hero.pos)) {
            fish_buy(&ctx);
            in.pressed &= ~BTN_X;
        } else if ((in.pressed & BTN_X) && !G.in_car && have_hero && gym_near(w, G.hero.pos) >= 0) { /* 18-12: PIRATFITNESS */
            gym_start(&ctx, &G.hero, gym_near(w, G.hero.pos));
            in.pressed &= ~BTN_X;
        } else if ((in.pressed & BTN_X) && !G.in_car && have_hero && toilet_near(w, G.hero.pos) >= 0) { /* 16-12: the public toilet */
            toilet_start(&ctx, &G.hero, toilet_near(w, G.hero.pos));
            in.pressed &= ~BTN_X;
        } else if ((in.pressed & BTN_X) && !G.in_car && have_hero && !dj_is_open() && dj_near(w, G.hero.pos)) { /* round 74: be the DJ */
            dj_open(&ctx);
            in.pressed &= ~BTN_X;
        } else if ((in.pressed & BTN_X) && !G.in_car && have_hero && math_near(w, G.hero.pos)) { /* 16-12: the maths school */
            math_open();
            if (X.confirm) snd_play(X.confirm, 0.6f, 1.0f, 0, 0);
            in.pressed &= ~BTN_X;
        } else if ((in.pressed & BTN_X) && !G.in_car && have_hero && paintsign_near(w, G.hero.pos)) { /* 18-12: the painted sign's computer (free) */
            paintsign_open();
            if (X.confirm) snd_play(X.confirm, 0.6f, 1.0f, 0, 0);
        } else if ((in.pressed & BTN_X) && !G.in_car && have_hero && signboard_near(w, G.hero.pos)) { /* round 71: write on the sign (16-12: or the billboard) */
            signboard_open(signboard_near(w, G.hero.pos) - 1);
            if (X.confirm) snd_play(X.confirm, 0.6f, 1.0f, 0, 0);
            in.pressed &= ~BTN_X;
        } else if ((in.pressed & BTN_X) && !G.in_car && have_hero && giga_near(w, G.hero.pos)) { /* 16-12: the witch's green soup */
            if (giga_buy(&ctx)) { if (X.magic) snd_play(X.magic, 1.0f, 0.8f, 0, 0); }
            else if (!giga_active() && X.cancel) snd_play(X.cancel, 0.8f, 1.0f, 0, 0);
            in.pressed &= ~BTN_X;
        } else if ((in.pressed & BTN_X) && !G.in_car && have_hero && armor_near(w, G.hero.pos)) { /* 16-12: the armour smith */
            if (armor_buy(&ctx)) { if (X.coin) snd_play(X.coin, 1.0f, 1.0f, 0, 0); }
            else if (X.cancel) snd_play(X.cancel, 0.8f, 1.0f, 0, 0);
            in.pressed &= ~BTN_X;
        } else if ((in.pressed & BTN_X) && !G.in_car && have_hero && burger_near(w, G.hero.pos)) { /* 16-12: MC PIRAT - a burger */
            if (burger_buy(&ctx, burger_near(w, G.hero.pos) == 2)) { if (X.coin) snd_play(X.coin, 1.0f, 1.0f, 0, 0); }
            else if (X.cancel) snd_play(X.cancel, 0.8f, 1.0f, 0, 0);
            in.pressed &= ~BTN_X;
        } else if ((in.pressed & BTN_X) && !G.in_car && have_hero && combat_gunshop_near(w, G.hero.pos) >= 0) { /* 16-12: the gun shop */
            if (combat_gunshop_buy(&cmb, w, combat_gunshop_near(w, G.hero.pos))) { if (X.coin) snd_play(X.coin, 1.0f, 1.0f, 0, 0); }
            else if (X.cancel) snd_play(X.cancel, 0.8f, 1.0f, 0, 0);
            in.pressed &= ~BTN_X;
        } else if ((in.pressed & BTN_X) && !G.in_car && have_hero && dungeon_jt_near(&ctx)) { /* 19-12: Johnny Thunder in the dungeon */
            if (dungeon_jt_hire(&ctx)) { if (X.coin) snd_play(X.coin, 1.0f, 1.0f, 0, 0); }
            else if (X.cancel) snd_play(X.cancel, 0.8f, 1.0f, 0, 0);
            in.pressed &= ~BTN_X;
        } else if ((in.pressed & BTN_X) && !G.in_car && have_hero && bank_near(w, G.hero.pos) >= 0) { /* 19-12: Rødskæg Bank */
            if (bank_use(&ctx, bank_near(w, G.hero.pos))) { if (X.coin) snd_play(X.coin, 1.0f, 0.8f, 0, 0); }
            else if (X.cancel) snd_play(X.cancel, 0.8f, 1.0f, 0, 0);
            in.pressed &= ~BTN_X;
        } else if ((in.pressed & BTN_X) && !G.in_car && have_hero && basefence_near_hole(&ctx) >= 0) { /* 18-12: a hole in the base's fence */
            if (!basefence_fix(&ctx, basefence_near_hole(&ctx)) && X.cancel) snd_play(X.cancel, 0.8f, 1.0f, 0, 0);
            in.pressed &= ~BTN_X;
        } else if ((in.pressed & BTN_X) && !G.in_car && have_hero && builds_near(w, G.hero.pos) >= 0) {
            builds_buy(&ctx, builds_near(w, G.hero.pos));
            in.pressed &= ~BTN_X;
        }
        if (TESTENV("BRW_SAFE_AT") && frame_no == 20 && w->nchests) { /* test: by safe n of the world (BRW_TEST_SAFE answers its sums) */
            Vec3 c = w->chests[atoi(TESTENV("BRW_SAFE_AT")) % w->nchests];
            G.hero.pos = v3_add(c, v3(0, 0.4f, -3.0f)), G.hero.vel = v3(0, 0, 0), G.cam_snap = 1;
        }
        if (TESTENV("BRW_LOCK_AT") && (frame_no == 20 || (TESTENV("BRW_LOCK_LOG") && frame_no == atoi(TESTENV("BRW_LOCK_LOG"))))) { /* test: beside locked car n (BRW_TEST_SAFE answers its sums) */
            for (int i = 0, n = atoi(TESTENV("BRW_LOCK_AT")); i < G.nparked; i++) {
                LOG("lock test: parked %d (%s) at %.0f %.1f %.0f locked %d", i, carvis_get(G.parked[i].vis) ? carvis_get(G.parked[i].vis)->prefix : "?", G.parked[i].pos.x, G.parked[i].pos.y, G.parked[i].pos.z, G.parked[i].locked);
                if (frame_no == 20 && G.parked[i].locked && n-- == 0) G.hero.pos = v3_add(G.parked[i].pos, v3(-4.5f * sinf(G.parked[i].yaw), 0.4f, -4.5f * cosf(G.parked[i].yaw))), G.hero.vel = v3(0, 0, 0), G.cam_snap = 1;
            }
        }
        if (TESTENV("BRW_TEST_SAFE") && !math_is_open() && frame_no % 120 == 30 && frame_no > 25) in.pressed |= BTN_X, g_safe_test_n++; /* test: {X} at the safe */
        if (0) {
        } else if ((in.pressed & BTN_X) && !G.in_car && have_hero && safe_try_open(&ctx)) { /* 22-12: a money safe - its sum */
            in.pressed &= ~BTN_X;
        }
        { /* treasures and cages (trophies.c): {X} by a cage lets the pirate out */
            int use = (in.pressed & BTN_X) && !G.in_car && have_hero && trophies_near_cage(w, G.hero.pos) >= 0;
            if (TESTENV("BRW_OPEN_CAGE") && frame_no == 40 && w->ncage) { /* test: stand by cage n and open it */
                G.hero.pos = v3_add(w->cage[atoi(TESTENV("BRW_OPEN_CAGE")) % w->ncage], v3(0, 0.3f, -3.0f));
                use = 1;
            }
            if (use) in.pressed &= ~BTN_X;
            trophies_update(&ctx, use, dt);
        }
        { /* round 73: slow time - everything but Redbeard (and what he drives/shoots) runs at SLOW_K; glides in and out */
            f32 want = cmb.power == PU_SLOW && combat_power_on(&cmb) && cmb.dead_t <= 0 ? SLOW_K : 1.0f, was = G.slow_k;
            if (G.slow_k <= 0) G.slow_k = 1.0f;
            G.slow_k += CLAMP(want - G.slow_k, -2.5f * dt, 2.5f * dt);
            if (was > 0.97f && G.slow_k <= 0.97f && X.magic) snd_play(X.magic, 0.8f, 0.55f, 0, 0); /* (whoosh down) */
            if (was < 0.97f && G.slow_k >= 0.97f && X.magic) snd_play(X.magic, 0.6f, 1.3f, 0, 0);
            wdt = dt * G.slow_k;
            g_speech_slow = 0.45f + 0.55f * G.slow_k; /* (they talk slowly: deep and drawn out) */
            if (TESTENV("BRW_LOGSLOW") && frame_no % 60 == 0) LOG("slow %d: k %.2f, power %d, have %d, gold %d", frame_no, G.slow_k, cmb.power, cmb.pu_have[PU_SLOW], cmb.gold);
        }
        if (!title_on()) { /* (the title screen: no raids, no event bosses - their clocks stand still) */
            raids_update(&ctx, wdt); /* now and then a base is attacked (raids.c) */
            shadow_update(&ctx, dt); /* 16-12: Shadow Redbeard (19-12: at 60 min, then every hour) */
            brine_update(&ctx, dt); /* 17-12: Basil-Brine (19-12: at 30 min, then every hour) */
            mutant_update(&ctx, dt); /* 19-12: the Blacktron mutant on the Ice Planet */
            race_update(&ctx, dt); /* 20-12: the island race */
            gunn_update(&ctx, dt); /* 22-12: Ben Gunn's cheeses and their puddles */
            statue_update(&ctx, dt); /* 20-12: the gold statue */
            zombie_update(&ctx, dt);
            taco_update(&ctx, dt);
            fish_update(&ctx, dt);
            shopping_update(&ctx, dt);
            taxi_update(&ctx, dt);
            taximode_update(&ctx, dt);
            noob_update(&ctx, dt);
            kaiju_update(&ctx, wdt); /* the Brickosaurus (after a minute, then every hour) */
            parrot_update(&ctx, wdt);
            jetpack_update(&ctx, dt);
            bosswait_update(&ctx, dt);
            goblin_update(&ctx, dt); /* 20-12: the treasure goblin (10 min, then every 25) */
            chief_update(&ctx, dt); /* 19-12: the islanders' chief (after 15 minutes, then every 35) */
            army_update(&ctx, dt); /* 16-12: the knights' army (after 40 minutes, then 30 after the last was beaten) */
        }
        if ((in.pressed & BTN_X) && have_hero && !giga_active()) {
            int was = G.in_car, pk = was ? -1 : nearest_parked(G.hero.pos, ENTER_RANGE);
            if (pk >= 0 && G.parked[pk].locked) safe_try_car(&ctx, pk);
            else enter_or_exit(&traffic, w, &peds);
            if (G.in_car != was) foley_door(G.in_car, G.heli); /* 16-12: the door (the dragon: the saddle) */
        }

        /* camera-relative directions for walking */
        Vec3 cdir = v3_sub(me, cam);
        f32 cl = sqrtf(cdir.x * cdir.x + cdir.z * cdir.z);
        Vec3 cf = cl > 0.01f ? v3(cdir.x / cl, 0, cdir.z / cl) : v3(1, 0, 0);
        ctx.cam_fwd = cf;
        Vec3 cr = v3(-cf.z, 0, cf.x);
#if defined(__3DS__) || defined(GEKKO) || defined(__ANDROID__) /* the camera swings round to where he runs */
        const int cam_assist = 1;
#else
        const int cam_assist = TESTENV("BRW_CAMASSIST") != NULL; /* (PC: as before; BRW_CAMASSIST=1 tries the handheld camera) */
#endif
        Vec3 mf = cf, mr = cr; /* the walking directions: while the stick is held they stay as they were when it was pushed
                                * (latched), so the camera can swing round after him without turning him again - before, the
                                * camera only followed a FORWARD walk (sideways it ran him in circles round it). Let go, or
                                * turn the stick more than ~60 degrees: the directions are taken from the camera again. */
        if (cam_assist && !G.in_car) {
            static Vec3 hold_f; static f32 hold_x, hold_y; static int hold_on;
            f32 sl = sqrtf(in.lx * in.lx + in.ly * in.ly);
            if (sl < 0.2f || restart) hold_on = 0;
            else {
                if (!hold_on || in.rx || (in.lx * hold_x + in.ly * hold_y) / sl < 0.5f) {
                    hold_f = cf, hold_x = in.lx / sl, hold_y = in.ly / sl, hold_on = 1;
                }
                mf = hold_f, mr = v3(-mf.z, 0, mf.x);
            }
        }

        if (G.in_car) {
            /* a pad with triggers: RT / R gas, LT / L brake and reverse, the stick only steers, handbrake on B (Xbox B is
             * BTN_Y, the GameCube B is BTN_B); keyboard and Wii Remote: as before (stick / W S, Shift / B) */
            u32 hb_btn = plat_ctrl() == CTRL_PAD ? BTN_Y : BTN_B;
            static const char *ugd = (const char *)-1; /* test BRW_UG_DRIVE=r: round the cavern at radius r, full gas, log where it sticks */
            if (ugd == (const char *)-1) ugd = TESTENV("BRW_UG_DRIVE");
            if (TESTENV("BRW_SHOVE") && frame_no >= 60) { /* test: right behind (1) / before (2) a traffic car, and slowly into it */
                static int sv = -1;
                static f32 up, far;
                if (sv < 0 && (sv = traffic_nearest(&traffic, G.car.pos, 1e4f)) >= 0) {
                    const TrafficCar *tc = &traffic.cars[sv];
                    f32 q = atoi(TESTENV("BRW_SHOVE")) == 2 ? -1.0f : 1.0f;
                    G.car.pos = v3_sub(tc->pos, v3_scale(tc->fwd, 14.0f * q)), G.car.yaw = atan2f(-tc->fwd.z * q, tc->fwd.x * q);
                }
                if (sv >= 0) {
                    TrafficCar *tc = &traffic.cars[sv];
                    if (tc->shove == 0 && far < 1.0f) tc->stun = 0.5f;
                    up = MAX(up, tc->boff.y), far = MAX(far, fabsf(tc->shove));
                    in.triggers = 0, in.lx = 0, in.ly = G.car.speed < 14.0f ? 1.0f : 0.0f;
                    if (fmodf((f32)now, 1.0f) < dt) LOG("shove: car %d up %.1f (most %.1f), aside %.1f (most %.1f), v %.1f; Redbeard v %.1f, %.1f away", sv, tc->boff.y, up, tc->shove, far, tc->speed, G.car.speed, v3_dist_xz(tc->pos, G.car.pos));
                }
            }
            if (TESTENV("BRW_GAS")) { /* test: full gas straight ahead, log height and speed (hill climbing) */
                in.triggers = 0; in.ly = 1; in.lx = 0;
                if (frame_no % 30 == 0) LOG("gas %d: %.1f %.1f %.1f speed %.1f", frame_no, G.car.pos.x, G.car.pos.y, G.car.pos.z, G.car.speed);
            }
            if (ugd && w->ug_r > 0) {
                f32 R0 = (f32)atof(ugd);
                Vec3 d = v3_sub(G.car.pos, w->ug_c);
                f32 an = atan2f(d.z, d.x) + 0.12f, rr = sqrtf(d.x * d.x + d.z * d.z);
                Vec3 tgt = v3(w->ug_c.x + cosf(an) * R0, 0, w->ug_c.z + sinf(an) * R0);
                Vec3 f = car_forward(&G.car), to = v3_norm(v3(tgt.x - G.car.pos.x, 0, tgt.z - G.car.pos.z));
                f32 cr = f.x * to.z - f.z * to.x;
                in.triggers = 1; in.gas = 1; in.rev = 0; in.lx = CLAMP(cr * 3.0f, -1.0f, 1.0f); in.ly = 1;
                static f32 slow;
                slow = fabsf(G.car.speed) < 4.0f && frame_no > 120 ? slow + dt : 0;
                if (frame_no % 30 == 0) LOG("ugdrive %d: %.1f %.1f %.1f r %.1f speed %.1f", frame_no, G.car.pos.x, G.car.pos.y, G.car.pos.z, rr, G.car.speed);
                if (slow > 1.0f && slow < 1.0f + dt * 1.5f) LOG("ugdrive STUCK at %.1f %.1f %.1f r %.1f", G.car.pos.x, G.car.pos.y, G.car.pos.z, rr);
            }
            CarInput ci = {in.triggers ? in.gas - in.rev : in.ly, in.lx, (in.held & hb_btn) != 0, (in.pressed & BTN_A) != 0};
            if (autodrive) ci.throttle = 1.0f;
            if (TESTENV("BRW_HOPCAR")) { /* test: at the nearest car head on, and over it with a hop so far (n) before it */
                static int hk = -1;
                for (int k = 0; k < traffic.n && hk < 0 && frame_no >= 60; k++) { /* (one on a straight, level road) */
                    const TrafficCar *tc = &traffic.cars[k];
                    Vec3 at = v3_add(tc->pos, v3_scale(tc->fwd, 45.0f));
                    GroundHit hg;
                    if (!tc->active || !tc->on_lane || tc->speed < 5.0f || !world_ground(w, at.x, at.z, at.y + 2.0f, &hg) || fabsf(hg.y - tc->pos.y) > 0.8f) continue;
                    if (world_raycast(w, v3_add(tc->pos, v3(0, 3, 0)), v3_add(at, v3(0, 3, 0))) < 1.0f) continue;
                    hk = k;
                    car_spawn(&G.car, w, at, v3_scale(tc->fwd, -1.0f));
                    G.car.speed = TESTENV("BRW_HOPCAR_V") ? (f32)atof(TESTENV("BRW_HOPCAR_V")) : 45.0f;
                }
                if (hk >= 0) {
                    static int done;
                    Vec3 hd = v3_sub(traffic.cars[hk].pos, G.car.pos), hf = car_forward(&G.car);
                    f32 al = hd.x * hf.x + hd.z * hf.z;
                    if (frame_no % 5 == 0 && al > -30.0f && al < 60.0f) LOG("hop: f%d %.0f ahead, %.1f aside, %.1f up, speed %.0f, ground %d", frame_no, al, hd.x * -hf.z + hd.z * hf.x, -hd.y, G.car.speed, G.car.on_ground);
                    ci.throttle = 1.0f;
                    ci.jump = !done && al < (f32)atof(TESTENV("BRW_HOPCAR")) && G.car.on_ground;
                    if (ci.jump) done = 1;
                    if (al < -8.0f && done == 1) done = 2, LOG("hop: past car %d, speed %.0f", hk, G.car.speed);
                }
            }
            static int t_heli = -1; /* test: BRW_HELI=1 = a helicopter; climbs, flies ahead, comes down (logs) */
            if (t_heli < 0) { t_heli = TESTENV("BRW_HELI") || TESTENV("BRW_DRAGON") || TESTENV("BRW_SHIP"); if (t_heli) G.heli = TESTENV("BRW_DRAGON") ? 2 : TESTENV("BRW_SHIP") ? 3 : 1; } /* (BRW_SHIP: the Ice Planet spaceship) */ /* (BRW_DRAGON: the dragon, bombs from frame 200) */
            if (t_heli) {
                in.held &= ~(BTN_A | BTN_B);
                if (frame_no < 150) in.held |= BTN_A;
                if (frame_no > 500) in.held |= BTN_B;
                ci.throttle = frame_no > 60 && frame_no < 450 ? 1.0f : 0.0f;
                ci.steer = frame_no > 250 && frame_no < 330 ? 0.6f : 0.0f;
                if (TESTENV("BRW_HELI_Y")) { /* (14-12 test: hover at this height, still - e.g. under the Ice Planet) */
                    G.car.pos.y = (f32)atof(TESTENV("BRW_HELI_Y")), G.car.vy = 0, G.car.on_ground = 0;
                    in.held &= ~(BTN_A | BTN_B), ci.throttle = 0, ci.steer = 0, G.car.speed = 0;
                }
                if (frame_no % 60 == 0) LOG("heli %d: %.0f %.1f %.0f v %.0f ground %d", frame_no, G.car.pos.x, G.car.pos.y, G.car.pos.z, G.car.speed, G.car.on_ground);
            }
            int ar = TESTENV("BRW_AUTOROAD") ? atoi(TESTENV("BRW_AUTOROAD")) : 0; /* (18-12: any road - BRW_AUTOROAD=n) */
            if (ar < 0 || ar >= w->nlroad) ar = 0;
            if (autodrive == 2 && w->lroad[ar].n) { /* test autopilot: follow the island ring road (or road BRW_AUTOROAD) */
                Vec3 f = car_forward(&G.car), right = v3(-f.z, 0, f.x);
                const int af = w->lroad[ar].first, an = w->lroad[ar].n, al = w->lroad[ar].loop;
#define AWR(i_) (al ? (((i_) % an) + an) % an : CLAMP((i_), 0, an - 1))
                int bi = 0;
                f32 bd = 1e30f;
                for (int i = 0; i < an; i++) {
                    Vec3 d = v3_sub(w->lane[af + i], G.car.pos);
                    f32 dd = d.x * d.x + d.z * d.z + (ar ? d.y * d.y * 4.0f : 0.0f); /* (a road over itself: the nearest in height too) */
                    if (dd < bd) { bd = dd; bi = i; }
                }
                Vec3 ahead = v3_sub(w->lane[af + AWR(bi + 1)], w->lane[af + AWR(bi)]);
                if (bi == an - 1) ahead = v3_sub(w->lane[af + bi], w->lane[af + bi - 1]);
                int dir = (ahead.x * f.x + ahead.z * f.z) >= 0 ? 1 : -1;
                int ti = AWR(bi + dir * 6);
                Vec3 t = w->lane[af + ti], seg = v3_sub(w->lane[af + AWR(ti + dir)], t);
                if (AWR(ti + dir) == ti) seg = v3_scale(v3_sub(w->lane[af + AWR(ti - dir)], t), -1.0f);
#undef AWR
                f32 sl = sqrtf(seg.x * seg.x + seg.z * seg.z) + 1e-4f;
                t = v3_add(t, v3(-seg.z / sl * 6.5f, 0, seg.x / sl * 6.5f)); /* right-hand lane */
                Vec3 d = v3_sub(t, G.car.pos);
                f32 dl = sqrtf(d.x * d.x + d.z * d.z) + 1e-4f;
                ci.steer = CLAMP((d.x * right.x + d.z * right.z) / dl * 3.0f, -1.0f, 1.0f);
                ci.throttle = fabsf(ci.steer) > 0.6f && G.car.speed > 40.0f ? 0.0f : 0.8f; /* ease off in bends */
                ci.brake = fabsf(ci.steer) > 0.9f && G.car.speed > 50.0f;
                for (int k = 0; k < traffic.n; k++) { /* brake for cars ahead in our lane */
                    Vec3 q = v3_sub(traffic.cars[k].pos, G.car.pos);
                    f32 ah = q.x * f.x + q.z * f.z, sd = fabsf(q.x * right.x + q.z * right.z);
                    if (traffic.cars[k].active && ah > 0 && ah < 30.0f && sd < 6.0f) {
                        ci.throttle = 0;
                        ci.brake = ah < 18.0f;
                    }
                }
            }
            int steps = (int)ceilf(dt / (1.0f / 120.0f)); /* fixed sub-steps keep collision stable */
            if (carvis_get(G.vis)) G.car.k_speed = carvis_get(G.vis)->k_speed, G.car.k_accel = carvis_get(G.vis)->k_accel;
            if (TESTENV("BRW_NITRO") && frame_no < 3) G.nitro = 1; /* test: the car has nitro */
            if (TESTENV("BRW_PAINTALL") && frame_no >= 30 && frame_no < 30 + 8 * (CAR_PAINTS - 1 + CAR_ART_N)) { /* test: every colour on his car, one after the other, then the drawn pictures */
                G.paint = 1 + (frame_no - 30) / 8;
                if (G.paint >= CAR_PAINTS) G.paint = CAR_ART + G.paint - CAR_PAINTS;
                if ((frame_no - 30) % 8 == 7) carvis_flash_body(G.vis), LOG("paintall %d: %s (%u KB)", G.paint, carvis_paint_body(G.vis, G.paint) == carvis_get(G.vis)->body ? "NOT PAINTED" : "painted", carvis_get(G.vis)->own ? (unsigned)(arena_mark(carvis_get(G.vis)->own) >> 10) : 0);
            }
            if (TESTENV("BRW_TEST_PAINT") && frame_no < 3) G.paint = atoi(TESTENV("BRW_TEST_PAINT")); /* test: the car is painted */
            G.car.nitro = G.nitro && !G.heli; /* round 69 */
            G.car.pad_mul = G.heli ? 0.0f : boostpad_player_mul(); /* 19-12: a speed pad */
            for (int s = 0; s < steps; s++) {
                if (G.heli) /* the Octan helicopter: {A} climbs, {B} descends */
                    heli_fly(&G.car, w, ci.throttle, ci.steer, (in.held & BTN_A) != 0, (in.held & hb_btn) != 0, G.heli == 3 ? SHIP_SPEED_MUL : NITRO_ON ? NITRO_HELI : 1.0f, dt / steps);
                else
                    car_update(&G.car, w, &ci, dt / steps);
                g_car_thr = ci.throttle;
                ci.jump = 0;
            }
            { /* 19-12 (the 3DS: in the car park house the car's position became NaN, and the portal took it to the Ice Planet):
               * never a broken number in the car - back to the last good place, standing still */
                static Car good; static int good_ok;
                Car *c = &G.car;
                int bad = !v3_ok(c->pos) || !f32_ok(c->speed) || !f32_ok(c->vy) || !f32_ok(c->yaw) || !v3_ok(c->up);
                if (bad) {
                    LOG("car: NaN at %.1f %.1f %.1f (speed %.1f) - back to %.1f %.1f %.1f", c->pos.x, c->pos.y, c->pos.z, c->speed, good.pos.x, good.pos.y, good.pos.z);
                    if (good_ok) *c = good;
                    else car_spawn(c, w, w->spawn, w->spawn_fwd);
                    c->speed = c->vy = 0;
                } else good = *c, good_ok = 1;
            }
            if (TESTENV("BRW_LOGFLY") && frame_no % 60 == 0) LOG("fly: heli %d nitro %d speed %.0f height %.0f", G.heli, G.nitro, G.car.speed, G.car.pos.y);
            G.rotor += dt * (G.heli ? (G.car.on_ground && G.car.speed < 1.0f && !(in.held & BTN_A) ? 14.0f : 30.0f) : 0.0f);
        } else {
            f32 fwd = autowalk && (!TESTENV("BRW_AUTOWALK_AT") || frame_no >= atoi(TESTENV("BRW_AUTOWALK_AT"))) ? 1.0f : in.ly; /* (BRW_AUTOWALK_AT: start later) */
            if (autowalk && TESTENV("BRW_JUMP_AT") && frame_no == atoi(TESTENV("BRW_JUMP_AT"))) in.held |= BTN_A; /* test: hop once */
            if (autowalk && TESTENV("BRW_JUMP_EVERY") && frame_no % atoi(TESTENV("BRW_JUMP_EVERY")) == 0) in.held |= BTN_A; /* test: keep hopping */
            if (TESTENV("BRW_JET_HOLD")) { /* test: {A} held from frame a to b */
                int a_ = 0, b_ = 0;
                sscanf(TESTENV("BRW_JET_HOLD"), "%d,%d", &a_, &b_);
                if (frame_no >= a_ && frame_no < b_) in.held |= BTN_A;
            }
            f32 mx = mf.x * fwd + mr.x * in.lx, mz = mf.z * fwd + mr.z * in.lx;
            static Vec3 walk_dir;
            if (autowalk && TESTENV("BRW_DIR")) { /* test: walk in the BRW_DIR direction */
                if (walk_dir.x == 0 && walk_dir.z == 0) {
                    float dx = 0, dz = 1;
                    sscanf(TESTENV("BRW_DIR"), "%f,%f", &dx, &dz);
                    walk_dir = v3_norm(v3(dx, 0, dz));
                }
                mx = walk_dir.x;
                mz = walk_dir.z;
            }
            if (giga_active()) { /* 16-12: GIGA - he strides over everything (no walls, no swimming: he wades) */
                G.swimming = 0;
                giga_move(&ctx, mx, mz, (in.held & BTN_B) != 0, dt);
            } else {
            GroundHit wg; /* deep water round the island: he swims (on his belly, arms going round) */
            int deep = w->hf[0].nx && !spacebase_underground(w, G.hero.pos) &&
                       (!world_ground(w, G.hero.pos.x, G.hero.pos.z, G.hero.pos.y + 1.0f, &wg) || wg.y < w->sea_level - 2.4f);
            G.swimming = deep && (G.swimming || G.hero.pos.y < w->sea_level - 0.6f) && !G.hero.on_ladder; /* stays afloat while it is deep */
            if (G.swimming) {
                f32 ml = sqrtf(mx * mx + mz * mz), sp = (in.held & BTN_B) ? 13.0f : 8.5f;
                if (ml > 1.0f) { mx /= ml; mz /= ml; ml = 1.0f; }
                Vec3 np = v3_add(G.hero.pos, v3(mx * sp * dt, 0, mz * sp * dt));
                np.y = w->sea_level - 0.15f + 0.12f * sinf((f32)now * 3.0f);
                Vec3 at_ = G.hero.pos; /* 17-12: never out past the sea's edge (where the world ends); along it he glides, and back in he always may */
                G.hero.pos.y = np.y;
                for (int k = 0; k < 3; k++) { /* the way he wants, else only its x, else only its z */
                    f32 dx = k == 2 ? 0 : mx, dz = k == 1 ? 0 : mz, eth_;
                    Vec3 q = v3(at_.x + dx * sp * dt, np.y, at_.z + dz * sp * dt);
                    if (dx * dx + dz * dz < 1e-4f) continue;
                    int edge_ = !world_terrain(w, q.x, q.z, &eth_, NULL) || !world_terrain(w, q.x + dx * 30.0f, q.z + dz * 30.0f, &eth_, NULL);
                    if (edge_ && world_sea_out(w, q) >= world_sea_out(w, at_)) continue;
                    if (world_raycast(w, v3_add(at_, v3(0, 1.0f, 0)), v3_add(q, v3(0, 1.0f, 0))) >= 1.0f) { G.hero.pos = q; break; }
                    if (!edge_) break; /* (a wall: stops, as before) */
                }
                if (ml > 0.1f) G.hero.yaw += wrapf(atan2f(-mz, mx) - G.hero.yaw) * CLAMP(6.0f * dt, 0, 1);
                G.hero.vel = v3(0, 0, 0);
                G.hero.speed = ml * sp;
                G.hero.on_ground = 1;
                G.hero.swim = MIN(1.0f, G.hero.swim + dt * 3.0f);
                if (in.pressed & BTN_A) { /* a big jump up out of the water */
                    G.swimming = 0;
                    G.hero.vel = v3(mx * 10.0f, 15.0f * 1.45f, mz * 10.0f);
                    G.hero.on_ground = 0;
                    G.hero.swim = 0;
                }
                actor_animate(&G.hero, dt);
            } else {
                G.hero.swim = MAX(0.0f, G.hero.swim - dt * 4.0f);
                if (manned) { Vec3 hp = G.hero.pos; f32 hy = G.hero.yaw; actor_update(&G.hero, w, 0, 0, 0, 0, dt); G.hero.pos.x = hp.x; G.hero.pos.z = hp.z; G.hero.yaw = hy; G.hero.aim = 1.0f; }
                else {
                    f32 vy0 = G.hero.vel.y;
                    int air0 = !G.hero.on_ground && !G.hero.on_ladder;
                    Vec3 p0 = G.hero.pos;
                    actor_update(&G.hero, w, mx, mz, (in.held & BTN_B) != 0, (in.held & BTN_A) != 0, dt);
                    jetpack_edge(&ctx, p0);
                    safe_push(&ctx);
                    /* round 42: a fall from high up hurts a little (10 % of his health; ~18+ units down, not with the jump power-up) */
                    if (air0 && G.hero.on_ground && vy0 < -40.0f && cmb.power != PU_JUMP && cmb.power != PU_JET && cmb.dead_t <= 0) {
                        combat_damage(&cmb, 0.1f * combat_max_hp(&cmb));
                        if (X.hitenv) snd_play(X.hitenv, 0.8f, 0.7f, 0, 0);
                        if (TESTENV("BRW_LOGFALL")) LOG("fall damage: landed at %.1f m/s", -vy0);
                    }
                }
            }
            }
        }
        if (have_hero && !G.in_car) toilet_update(&ctx, &G.hero, dt); /* 16-12: at the sink / on the toilet / at the urinal */
        if (have_hero) gym_update(&ctx, &G.hero, dt); /* 18-12: PIRATFITNESS - lifting / running, and the strength wearing off */
        foley_update(&ctx, dt); /* 16-12: his footsteps, splashes, jumps, ladder rungs */
        { /* traffic stops for parked cars, Redbeard on foot and people crossing the road */
            Vec3 obst[MAX_PARKED + 3 + MAX_STREET];
            int no = 0;
            if (ambulance_at(&obst[no])) no++; /* (17-12: the ambulance on its rails - the traffic waits for it) */
            for (int i = 0; i < G.nparked; i++) obst[no++] = G.parked[i].pos;
            if (!G.in_car) obst[no++] = G.hero.pos;
            if (kaiju_where(&obst[no])) no++;
            if (TESTENV("BRW_TEST_BLOCKAMB")) { /* test: something immovable in the road in front of the ambulance (20 ahead of where it was first seen driving) */
                static Vec3 bl;
                static int on, said;
                for (int i = 0; i < traffic.n; i++) {
                    const TrafficCar *c = &traffic.cars[i];
                    if (!c->active || !c->goal_on) continue;
                    if (!on && c->speed > 8.0f) on = 1, bl = v3_add(c->pos, v3_scale(c->fwd, 20.0f)), LOG("block test: in front of car %d at %.0f %.0f", i, bl.x, bl.z);
                    if (on && !said && c->tries && v3_dist_xz(c->pos, bl) > 22.0f) said = 1, LOG("block test: got round it after %d tries", c->tries);
                }
                if (on) obst[no++] = bl;
            }
            for (int i = 0; i < MAX_STREET; i++)
                if (peds.p[i].active && peds.p[i].state == PED_WALK && !peds.p[i].seated && !(peds.p[i].noob && noob_busy())) obst[no++] = peds.p[i].a.pos;
            { /* 18-12: driving the police car - the siren goes and the traffic pulls over for him */
                static int s_ch = -1;
                int on = G.in_car && !G.heli && ((police_vis() >= 0 && G.vis == police_vis()) || (ambulance_vis() >= 0 && G.vis == ambulance_vis()) || TESTENV("BRW_TEST_SIREN")) && !G.paused && G.burn_t <= 0;
                traffic.siren = on || race_running(); /* (20-12: the race - the traffic pulls over for it too, no siren) */
                peds.siren = on || race_running(); /* (people dive out of the way too) */
                if (TESTENV("BRW_TEST_SIREN") && frame_no % 60 == 0) { /* (test: any car in a car, siren on - how many pulled over) */
                    int np = 0, near = 0;
                    for (int k = 0; k < traffic.n; k++) {
                        const TrafficCar *tc = &traffic.cars[k];
                        if (!tc->active || !tc->on_lane) continue;
                        near += v3_len(v3_sub(tc->pos, G.car.pos)) < 75.0f;
                        np += tc->pull > 0.9f;
                    }
                    LOG("siren: %d cars within 75, %d pulled over, overlaps %d", near, np, traffic_overlaps(&traffic, 4.0f, NULL));
                }
                if (on && X.siren) {
                    if (s_ch < 0 || !snd_playing(s_ch)) s_ch = snd_play(X.siren, 0.45f, 1.0f, 0, 1);
                } else if (s_ch >= 0) {
                    snd_stop(s_ch);
                    s_ch = -1;
                }
            }
            UPROF(0, traffic_update(&traffic, w, G.in_car && !(G.heli && !G.car.on_ground) ? &G.car : NULL, obst, no, wdt)); /* (a flying helicopter is not in their way) */
            if (TESTENV("BRW_TEST_FISTPED") && !G.in_car && have_hero) { /* test (18-12, the gym): someone put in front of him every 2 s -
                                                                            * how far a punch sends them (BRW_AUTOFIRE punches) */
                static int s_k = -1;
                static Vec3 s_from;
                Vec3 f = v3(cosf(G.hero.yaw), 0, -sinf(G.hero.yaw));
                if (frame_no % 120 == 15) {
                    if (s_k >= 0) { Vec3 d = v3_sub(peds.p[s_k].a.pos, s_from); LOG("fist test: ped %d %s, %.0f away (%.0f up)", s_k, peds.p[s_k].state == PED_DEAD ? "dead" : "alive", sqrtf(d.x * d.x + d.z * d.z), d.y); }
                    s_k = -1;
                    f32 bd = 80.0f * 80.0f;
                    for (int i = 0; i < MAX_STREET; i++) {
                        Vec3 d = v3_sub(peds.p[i].a.pos, G.hero.pos);
                        if (peds.p[i].active && peds.p[i].state == PED_WALK && d.x * d.x + d.z * d.z < bd) bd = d.x * d.x + d.z * d.z, s_k = i;
                    }
                    if (s_k >= 0) peds.p[s_k].a.pos = s_from = v3_add(G.hero.pos, v3_scale(f, 1.8f)), peds.p[s_k].a.vel = v3(0, 0, 0);
                }
            }
            if (TESTENV("BRW_TEST_PUNCHCAR") && !G.in_car && have_hero && traffic.n > 0) { /* test: car 0 parked right in front of him */
                TrafficCar *tc = &traffic.cars[0];
                static int s_hp = -9;
                if (tc->hp != s_hp && TESTENV("BRW_LOGPUNCHCAR")) { LOG("punchcar test: frame %d hp %d skid %.1f burn %.1f", frame_no, tc->hp, tc->skid_t, tc->burn_t); s_hp = tc->hp; }
                if (tc->active && tc->hp > 0 && tc->burn_t <= 0 && v3_len(v3_sub(tc->pos, G.hero.pos)) > 12.0f) { /* (once per car) */
                    Vec3 f = v3(cosf(G.hero.yaw), 0, -sinf(G.hero.yaw));
                    tc->pos = v3_add(G.hero.pos, v3_scale(f, 5.5f));
                    tc->speed = 0;
                    tc->stun = 1.0f;
                }
            }
            { /* cars smash small street props (lamps, flags, crates, barrels): pieces fly, the prop is gone */
                Vec3 hit_by[1 + MAX_TRAFFIC];
                f32 hit_sp[1 + MAX_TRAFFIC];
                int nh = 0;
                if (G.in_car && fabsf(G.car.speed) > 7.0f) { hit_by[nh] = G.car.pos; hit_sp[nh++] = G.car.speed * (G.car.scale > 1 ? 1.6f : 1.0f); }
                for (int k = 0; k < traffic.n; k++)
                    if (traffic.cars[k].active && fabsf(traffic.cars[k].speed) > 7.0f) { hit_by[nh] = traffic.cars[k].pos; hit_sp[nh++] = traffic.cars[k].speed; }
                for (int b = 0; b < w->nbrk; b++) {
                    __typeof__(w->brk[0]) *br = &w->brk[b];
                    WorldInst *wi = &w->inst[br->inst];
                    if (wi->hidden) { /* back again after a while, when nobody is looking */
                        if (radiost_owns(w, b)) continue; /* (Radio Bricks' studio: back with the studio, radiostation.c) */
                        Vec3 d = v3_sub(br->p, me);
                        if ((br->wait -= dt) <= 0 && (v3_dot(d, d) > 170.0f * 170.0f || party_speaker(w, b))) { /* (the party speakers: after 5 min, wherever he is) */
                            wi->hidden = 0;
                            for (int t = 0; t < br->nt; t++) w->tris[br->t0 + t].surf = w->tris[br->t0 + t].surf == 3 ? 1 : w->tris[br->t0 + t].surf;
                        }
                        continue;
                    }
                    for (int h = 0; h < nh; h++) {
                        Vec3 d = v3_sub(br->p, hit_by[h]);
                        f32 rr = br->r + (h == 0 && G.in_car && G.car.scale > 1 ? 6.0f : 3.6f);
                        if (d.x * d.x + d.z * d.z > rr * rr || fabsf(d.y) > 12.0f) continue;
                        smash_prop(w, b, v3_norm(v3(d.x, 0, d.z)), hit_sp[h]);
                        if (h == 0 && G.in_car) {
                            G.car.speed *= 0.9f;
                            snd_play(X.hitenv, 0.7f, 1.3f, 0, 0);
                        }
                        break;
                    }
                }
                for (int s = 0; s < G.ndeb; s++) { /* debris flies, falls, shrinks away */
                    if (G.deb[s].t <= 0) continue;
                    G.deb[s].t -= dt;
                    G.deb[s].v.y -= 40.0f * dt;
                    G.deb[s].p = v3_add(G.deb[s].p, v3_scale(G.deb[s].v, dt));
                    GroundHit gh;
                    if (G.deb[s].v.y < 0 && world_ground(w, G.deb[s].p.x, G.deb[s].p.z, G.deb[s].p.y + 2.0f, &gh) && G.deb[s].p.y < gh.y) {
                        G.deb[s].p.y = gh.y;
                        G.deb[s].v = v3_scale(G.deb[s].v, 0.4f);
                        G.deb[s].v.y = -G.deb[s].v.y * 0.5f;
                    }
                }
            }
            { /* pirates drive Redbeard's racer when his own is gone (blown up) or far away: steal it back */
                int cr = carvis_find("cr"), own = G.in_car && G.vis == cr;
                for (int i = 0; i < G.nparked && !own; i++)
                    own = G.parked[i].vis == cr && v3_len(v3_sub(G.parked[i].pos, me)) < 500.0f;
                traffic.allow_cr = !own;
            }
            traffic_recycle(&traffic, w, me, ctx.cam_fwd);
            traffic_recycle(&traffic, w, me, ctx.cam_fwd);
            traffic_fill_road(&traffic, w, me, ctx.eye, ctx.cam_fwd, dt);
            for (int k = 0; k < traffic.n; k++) { /* the gang cars shoot at Redbeard from the window */
                TrafficCar *tc = &traffic.cars[k];
                if (!tc->patrol || !tc->active || tc->gov || governor_patrol(w->patrol_grp[tc->patrol - 1])) { /* (the fort's and the king's: governor.c) */
                    static f32 back[MAX_TRAFFIC]; /* a destroyed gang car returns after 5 min away */
                    Vec3 d = v3_sub(tc->pos, me);
                    if (tc->patrol && !governor_patrol(w->patrol_grp[tc->patrol - 1]) && !tc->active && v3_dot(d, d) > 300.0f * 300.0f && (back[k] += dt) > 300.0f) {
                        back[k] = 0;
                        tc->active = 1;
                        tc->hp = 2;
                        tc->boff = tc->bvel = v3(0, 0, 0), tc->byaw = tc->bspin = 0, tc->stun = 0, tc->waited = 0;
                    }
                    continue;
                }
                Vec3 d = v3_sub(me, tc->pos);
                f32 dl = v3_len(d);
                tc->shoot_t -= dt;
                if (dl > 55.0f || tc->shoot_t > 0 || cmb.dead_t > 0 || peds_pal_fac(peds_group_fac(w->patrol_grp[tc->patrol - 1]))) continue;
                tc->shoot_t = 2.6f;
                Vec3 from = v3_add(tc->pos, v3(0, 4.5f, 0)), to = v3_add(me, v3(0, 2.6f, 0));
                if (world_raycast(w, from, to) < 0.98f) continue;
                static u32 pr = 5;
                pr = pr * 1664525u + 1013904223u;
                int hit = ((pr >> 10) % 3) == 0; /* 1 in 3 */
                if (!hit) to = v3_add(to, v3((f32)((pr >> 4) % 9) - 4.0f, (f32)((pr >> 8) % 4), (f32)((pr >> 14) % 9) - 4.0f));
                if (traffic.cars[k].patrol && w->patrol_grp[traffic.cars[k].patrol - 1] == 14) combat_arrow(&cmb, from, to);
                else combat_tracer(&cmb, from, to);
                snd_play(X.shot, 0.56f * CLAMP(1.0f - dl / 80.0f, 0.1f, 1.0f), 1.8f, 0, 0);
                if (hit) {
                    if (G.in_car) { cmb.car_hp -= 1.0f; cmb.car_hurt_t = 0.3f; }
                    else if (!G.in_car) combat_damage(&cmb, 4.0f);
                }
            }
            for (int k = 0; k < traffic.n; k++) { /* angry drivers: blocked by Redbeard (or his car) */
                TrafficCar *tc = &traffic.cars[k];
                if (!tc->active || tc->patrol || tc->gov || tc->tank) { /* (22-12: the governor does not get out - he drives home) */
                    if (tc->driver) peds.p[tc->driver - 1].has_goal = 0; /* no car to go back to */
                    tc->driver = tc->shot = 0;
                    continue;
                }
                if (tc->shot && !tc->driver) { /* shot at: the driver jumps out and fights back */
                    tc->shot = 0;
                    Vec3 side = v3_cross(tc->fwd, v3(0, 1, 0));
                    static u32 sr = 7;
                    sr = sr * 1664525u + 1013904223u;
                    int armed = (sr >> 12) & 1; /* half come out shooting, the others run for it */
                    int pi = peds_angry_driver(&peds, tc->pos, side, traffic_driver(&traffic, k), armed);
                    if (pi >= 0) {
                        tc->driver = pi + 1;
                        tc->speed = 0;
                        if (armed) peds.p[pi].brawl_t = 20.0f;
                        if (g->shot) LOG("shot car %d: driver out (%s)", k, armed ? "armed" : "runs");
                    }
                    continue;
                }
                tc->shot = 0;
                if (tc->driver) { /* out of the car: back in when done */
                    Ped *pd = &peds.p[tc->driver - 1];
                    if (!pd->active || pd->state == PED_DEAD || !pd->has_goal) {
                        tc->driver = 0; /* gone for good: the car stays where it is */
                        continue;
                    }
                    pd->goal = tc->pos;
                    tc->stun = 1.0f;
                    Vec3 d = v3_sub(pd->a.pos, tc->pos);
                    if (pd->brawl_t <= 0 && pd->state == PED_WALK && d.x * d.x + d.z * d.z < 4.0f * 4.0f) {
                        pd->active = 0;   /* gets in */
                        if (g->shot) LOG("angry driver back in car %d", k);
                        tc->driver = 0;
                        tc->stun = 0;
                        traffic_uturn(&traffic, w, k); /* and finds another way */
                        tc->waited = 0;
                    }
                    continue;
                }
                if (tc->waited < 0.1f) tc->angry = 0;
                if (tc->waited < 2.5f || tc->angry) continue;
                Vec3 bl = G.in_car ? G.car.pos : G.hero.pos, d = v3_sub(bl, tc->pos);
                if (d.x * d.x + d.z * d.z > 16.0f * 16.0f || d.x * tc->fwd.x + d.z * tc->fwd.z < 0) continue;
                tc->angry = 1;
                static u32 ar = 31;
                ar = ar * 1664525u + 1013904223u;
                if (X.ndrv) {
                    f32 dl = v3_len(d);
                    if (dl < 45.0f) speech_say(&X, vb_pick(X.drv, ar >> 9), 2.0f * powf(1.0f - dl / 45.0f, 1.3f), 0.9f + (f32)((ar >> 3) & 15) / 80.0f, 0, -1, 1); /* (to him: important) */
                }
                if (g->shot) LOG("angry driver (car %d) shouts", k);
                int friends = 0; /* (his soldiers close by: the driver who honks at him gets out - and they go for him) */
                for (int q = 0; q < MAX_PEDS && !friends; q++)
                    friends = peds.p[q].active && peds.p[q].merc && peds.p[q].state == PED_WALK && v3_len(v3_sub(peds.p[q].a.pos, bl)) < 70.0f;
                if (((ar >> 16) % 10) < 4 || friends || TESTENV("BRW_TEST_ANGRY")) { /* gets out to have a word (and a punch) */
                    Vec3 side = v3_cross(tc->fwd, v3(0, 1, 0));
                    int pi = peds_angry_driver(&peds, tc->pos, side, traffic_driver(&traffic, k), 1);
                    if (pi >= 0) {
                        peds.p[pi].hero_foe_t = 25.0f; /* whoever honks at Redbeard has his friends to deal with */
                        if (g->shot) LOG("angry driver out at %.0f %.0f (%s)", tc->pos.x, tc->pos.z, traffic_driver(&traffic, k));
                        tc->driver = pi + 1;
                        tc->speed = 0;
                    }
                }
            }
            for (int k = 0; k < traffic.n; k++) { /* AI cars can run people over too */
                TrafficCar *tc = &traffic.cars[k];
                if (!tc->active || fabsf(tc->speed) < 15.0f) continue;
                for (int i = 0; i < MAX_PEDS; i++) {
                    Ped *pd = &peds.p[i];
                    if (!pd->active || pd->state != PED_WALK) continue;
                    Vec3 d = v3_sub(pd->a.pos, tc->pos);
                    if (pd->merc || pd->seated || (pd->noob && noob_busy()) || (tc->driver && tc->driver - 1 == i)) continue; /* (19-12: not the ambulance's own driver in
                                                                                                     * his seat - it ran him over: one spinning out after the other) */
                    if (d.x * d.x + d.z * d.z < 4.2f * 4.2f && fabsf(d.y) < 4.0f) {
                        peds_npc_src = 1;
                        peds_hurt(&peds, i, 1, tc->fwd, fabsf(tc->speed) * 0.7f); /* knocked over, gets up again */
                        peds_npc_src = 0;
                        tc->speed *= 0.7f;
                    }
                }
            }
        }
        { extern Vec3 g_peds_view; g_peds_view = cf; }
        if (G.in_car && G.heli == 3) ship_ride(&peds.ride_back, &peds.ride_row, &peds.ride_side, &peds.ride_up, &peds.ride_rise), peds.ride_sit = 1; /* (in the spaceship's back) */
        else peds.ride_back = 0, peds.ride_sit = 0;
        UPROF(4, party_update(&ctx, dt)); /* round 72: the dance zones and the beat */
        dj_tick(&ctx, dt); /* round 74: DJ Redbeard's club - the crowd's mood */
        peds.time_k = G.slow_k > 0 ? G.slow_k : 1.0f;
        UPROF(1, peds_update(&peds, w, G.in_car ? G.car.pos : G.hero.pos, G.in_car ? &G.car : NULL, wdt));
        if (TESTENV("BRW_AUTOTAUNT") && frame_no == 300) in.pressed |= BTN_TAUNT; /* test */
        { /* taunt: arms up, a shout, and the people around react */
            if ((in.pressed & BTN_TAUNT) && !G.in_car && have_hero && cmb.dead_t <= 0 && taunt_t <= 0) {
                taunt_t = 1.4f;
                peds_taunted(&peds, G.hero.pos, 40.0f);
                if (X.ncr_p && (X.ch_cr < 0 || !snd_playing(X.ch_cr))) {
                    static u32 tr = 99;
                    tr = tr * 1664525u + 1013904223u;
                    X.ch_cr = snd_play(X.cr_p[(tr >> 12) % (u32)X.ncr_p], 1.0f, 1.0f, 0, 0);
                    X.cr_t = 12.0f;
                }
            }
            taunt_t -= dt;
            G.hero.cheer = taunt_t > 0 ? MIN(1.0f, (1.4f - taunt_t) * 6.0f) * MIN(1.0f, taunt_t * 4.0f) : 0.0f;
        }
        if (TESTENV("BRW_TEST_GRAB") && !G.in_car) { /* test: walk up to someone (=prop: a bin/barrel), lift, throw */
            int prop = !strcmp(TESTENV("BRW_TEST_GRAB"), "prop");
            if (frame_no == 50) {
                Vec3 tp = G.hero.pos;
                f32 bd = 1e30f;
                if (prop) {
                    for (int b = 0; b < w->nbrk; b++) {
                        Vec3 d = v3_sub(w->brk[b].p, G.hero.pos);
                        if (w->brk[b].kind && v3_dot(d, d) < bd) { bd = v3_dot(d, d); tp = w->brk[b].p; }
                    }
                } else {
                    for (int i = 0; i < MAX_STREET; i++) {
                        Vec3 d = v3_sub(peds.p[i].a.pos, G.hero.pos);
                        if (peds.p[i].active && peds.p[i].state == PED_WALK && v3_dot(d, d) < bd) { bd = v3_dot(d, d); tp = peds.p[i].a.pos; }
                    }
                }
                G.hero.pos = v3_add(tp, v3(-2.0f, 0.3f, 0));
                G.hero.yaw = 0;
                in.pressed |= BTN_R;
            }
            if (frame_no >= 50 && frame_no < 100) in.held |= BTN_R;
            if (frame_no == 99) LOG("grab test: holding ped %d prop %d", G.carry_ped, G.carry_brk);
            static int tp_ = -1;
            if (frame_no == 99) tp_ = G.carry_ped - 1;
            if (tp_ >= 0 && frame_no >= 100 && frame_no % 5 == 0 && frame_no < 160) {
                const Ped *pd = &peds.p[tp_];
                LOG("  f%d thrown ped: state %d hp %d thrown %d pos %.1f %.1f %.1f vel %.1f %.1f %.1f", frame_no, pd->state, pd->hp, pd->thrown,
                    pd->a.pos.x, pd->a.pos.y, pd->a.pos.z, pd->vel.x, pd->vel.y, pd->vel.z);
            }
        }
        { /* grab (G / GC L / Wiimote 2): a person or a loose prop (bin, barrel, crate) is held up in front of him;
           * letting go of the button throws it where the camera looks */
            Vec3 hf = v3(cosf(G.hero.yaw), 0, -sinf(G.hero.yaw));
            f32 gs = G.hero.draw_scale > 0 ? G.hero.draw_scale : 1.0f;
            Vec3 hold = v3_add(G.hero.pos, v3_add(v3_scale(hf, 2.4f * gs), v3(0, 2.0f * gs, 0)));
            int can = !G.in_car && have_hero && cmb.dead_t <= 0 && !cmb.shop_open && !G.swimming && !G.hero.on_ladder && !giga_active();
            if (G.carry_ped && (!peds.p[G.carry_ped - 1].active || !peds.p[G.carry_ped - 1].held)) G.carry_ped = 0; /* shot in his arms */
            if (can && (in.pressed & BTN_R) && !G.carry_ped && !G.carry_brk) {
                int pi = peds_grab(&peds, G.hero.pos, hf, 4.2f * gs);
                if (pi >= 0) G.carry_ped = pi + 1, foley_lift(0);
                else {
                    f32 bd = 4.2f * gs * 4.2f * gs;
                    int best = -1;
                    for (int b = 0; b < w->nbrk; b++) {
                        if (!w->brk[b].kind || w->inst[w->brk[b].inst].hidden) continue;
                        Vec3 d = v3_sub(w->brk[b].p, G.hero.pos);
                        if (d.x * d.x + d.z * d.z < bd && fabsf(d.y) < 3.0f) { bd = d.x * d.x + d.z * d.z; best = b; }
                    }
                    if (best >= 0) {
                        hide_prop(w, best);
                        G.carry_brk = best + 1;
                        foley_lift(1);
                    }
                }
            }
            int carrying = G.carry_ped || G.carry_brk;
            if (carrying && can && (in.held & BTN_R)) { /* holding it up */
                if (G.carry_ped) peds_hold(&peds, G.carry_ped - 1, v3_sub(hold, v3(0, 1.2f * gs, 0)), G.hero.yaw);
                G.hero.cheer = 0.45f;
            } else if (carrying) { /* let go: thrown where he looks (dropped when he can't) */
                Vec3 tv = can ? v3_add(v3_scale(cf, 24.0f * gs), v3(0, 21.0f, 0)) : v3(0, 3.0f, 0); /* up in a big arc */
                if (G.carry_ped) peds_throw(&peds, G.carry_ped - 1, tv);
                else {
                    int k = 0;
                    for (int q = 1; q < 6; q++) if (G.proj[q].t < G.proj[k].t) k = q;
                    const __typeof__(w->brk[0]) *br = &w->brk[G.carry_brk - 1];
                    G.proj[k].m = w->inst[br->inst].model;
                    G.proj[k].xf = w->inst[br->inst].xf;
                    G.proj[k].p = hold;
                    G.proj[k].v = tv;
                    G.proj[k].t = 4.0f;
                    G.proj[k].spin = 5.0f;
                    G.proj[k].barrel = br->kind == 2;
                }
                G.carry_ped = G.carry_brk = 0;
                if (X.swish) snd_play(X.swish, 0.8f, 0.9f, 0, 0);
            }
            for (int k = 0; k < 6; k++) { /* thrown bins and barrels: fly, knock people over, a barrel blows up a car */
                __typeof__(G.proj[0]) *pj = &G.proj[k];
                if (pj->t <= 0) continue;
                pj->t -= dt;
                pj->v.y -= 40.0f * dt;
                Vec3 old = pj->p;
                pj->p = v3_add(pj->p, v3_scale(pj->v, dt));
                f32 sp = v3_len(pj->v);
                Vec3 f = v3_norm(v3(pj->v.x, 0, pj->v.z));
                int impact = world_raycast(w, old, pj->p) < 1.0f;
                GroundHit gh;
                if (pj->v.y < 0 && world_ground(w, pj->p.x, pj->p.z, pj->p.y + 2.0f, &gh) && pj->p.y < gh.y) impact = 1;
                for (int i = 0; i < MAX_PEDS && !impact; i++) {
                    Ped *pd = &peds.p[i];
                    Vec3 d = v3_sub(pd->a.pos, pj->p);
                    if (!pd->active || pd->merc || pd->held || pd->state == PED_DEAD || d.x * d.x + d.z * d.z > 2.8f * 2.8f || d.y > 1.0f || d.y < -5.0f) continue;
                    peds_hurt(&peds, i, pj->barrel ? 2 : 1, f, sp * 0.7f);
                    impact = 1;
                }
                for (int c = 0; c < traffic.n && !impact; c++) {
                    TrafficCar *tc = &traffic.cars[c];
                    Vec3 d = v3_sub(tc->pos, pj->p);
                    if (!tc->active || d.x * d.x + d.z * d.z > 5.5f * 5.5f || fabsf(d.y) > 5.0f) continue;
                    if (pj->barrel) traffic_wreck(tc); /* boom */
                    else { tc->hp--; tc->stun = 1.0f; tc->hero_hit = 1; }
                    tc->shot = 1;
                    impact = 1;
                }
                for (int b = 0; b < w->nbrk; b++) {
                    Vec3 d = v3_sub(w->brk[b].p, pj->p);
                    f32 rr = w->brk[b].r + 1.5f;
                    if (d.x * d.x + d.z * d.z < rr * rr && d.y > -6.0f && d.y < 1.0f && smash_prop(w, b, f, sp)) pj->v = v3_scale(pj->v, 0.7f);
                }
                if (impact || pj->t <= 0) {
                    spawn_debris(pj->m, pj->xf, pj->p, f, sp * 0.5f, 4);
                    snd_play(X.hitenv, 0.9f, 0.7f, 0, 0);
                    snd_play(X.punch, 0.6f, 0.6f, 0, 0);
                    pj->t = 0;
                }
            }
            for (int i = 0; i < MAX_PEDS; i++) { /* thrown people smash props and dent cars */
                Ped *pd = &peds.p[i];
                if (!pd->active || pd->state != PED_FLY || !pd->thrown || pd->held || v3_len(pd->vel) < 8.0f) continue;
                Vec3 f = v3_norm(v3(pd->vel.x, 0, pd->vel.z));
                for (int b = 0; b < w->nbrk; b++) {
                    Vec3 d = v3_sub(w->brk[b].p, pd->a.pos);
                    f32 rr = w->brk[b].r + 1.8f;
                    if (d.x * d.x + d.z * d.z < rr * rr && d.y > -6.0f && d.y < 2.0f && smash_prop(w, b, f, v3_len(pd->vel)))
                        snd_play(X.hitenv, 0.8f, 0.8f, 0, 0);
                }
                for (int c = 0; c < traffic.n && pd->thrown == 1; c++) {
                    TrafficCar *tc = &traffic.cars[c];
                    Vec3 d = v3_sub(tc->pos, pd->a.pos);
                    if (!tc->active || d.x * d.x + d.z * d.z > 5.0f * 5.0f || fabsf(d.y) > 5.0f) continue;
                    tc->hp--;
                    tc->hero_hit = 1;
                    tc->stun = 1.0f;
                    pd->vel = v3_scale(pd->vel, -0.3f);
                    pd->thrown = 2;
                    peds_hurt(&peds, i, 1, v3(0, 0, 0), 0);
                    snd_play(X.hitcar, 0.9f, 0.8f, 0, 0);
                }
            }
        }
        int fire = (in.pressed & BTN_FIRE) != 0 && !G.carry_ped && !G.carry_brk && !G.swimming; /* (17-12: GIGA too - his weapons grow with him) */
        if (TESTENV("BRW_DRAGON") && G.in_car && G.heli == 2 && frame_no > 200 && frame_no % 30 == 0) fire = 1; /* test: bombs away */
#ifdef __3DS__
        int dragon_fire = G.in_car && G.heli == 2 && ((in.pressed & BTN_TAUNT) || (TESTENV("BRW_DRAGON") && fire)); /* (3DS: R is the gas - Y drops the bombs) */
#else
        int dragon_fire = G.in_car && G.heli == 2 && fire;
#endif
        if (dragon_fire) fire = 0; /* (the dragon's fire button drops bombs, nothing else) */
#ifdef __3DS__
        int ship_fire = G.in_car && G.heli == 3 && ((in.pressed & BTN_TAUNT) || (in.held & BTN_TAUNT)); /* (3DS: R is the gas) */
#else
        int ship_fire = G.in_car && G.heli == 3 && ((in.held & BTN_FIRE) != 0 || (TESTENV("BRW_SHIP") && frame_no > 150 && frame_no % 20 == 0));
#endif
        if (ship_fire) fire = 0; /* (round 54: the spaceship's fire button: its lasers - held = shoots on, slowly) */
        int autofire = TESTENV("BRW_AUTOFIRE") && (!TESTENV("BRW_AUTOFIRE_UNTIL") || frame_no < atoi(TESTENV("BRW_AUTOFIRE_UNTIL"))); /* (test: until frame n) */
        if (autofire && frame_no % 40 == 20) fire = 1; /* test: fire now and then */
        if (w != last_pu_world) { /* new world: new power-up bricks */
            safe_place(w);
            combat_powerups_init(&cmb, w);
            last_pu_world = w;
        }
        if (combat_powerups(&cmb, w, G.in_car ? G.car.pos : G.hero.pos, &G.hero, &G.car, dt) && X.coin)
            snd_play(X.coin, 0.9f, 0.7f, 0, 0);
        if (TESTENV("BRW_TEST_ANGRY") && frame_no == 60 && G.in_car) { /* test: park in front of an AI car */
            int k = traffic_nearest(&traffic, G.car.pos, 2000.0f);
            if (k >= 0) car_spawn(&G.car, w, v3_add(traffic.cars[k].pos, v3_scale(traffic.cars[k].fwd, 12.0f)), traffic.cars[k].fwd);
        }
        if (TESTENV("BRW_TEST_ANGRY") && frame_no % 30 == 0 && frame_no > 60) {
            int k = traffic_nearest(&traffic, G.car.pos, 2000.0f);
            if (k >= 0) { TrafficCar *tc = &traffic.cars[k]; Vec3 d = v3_sub(G.car.pos, tc->pos);
                LOG("angry test f%d: car %d dist %.1f ahead %.1f waited %.1f speed %.1f ghost %.1f rev %.1f lane %d", frame_no, k, v3_len(d),
                    d.x * tc->fwd.x + d.z * tc->fwd.z, tc->waited, tc->speed, tc->ghost, tc->rev_t, tc->on_lane);
                if (tc->driver) { Ped *pd = &peds.p[tc->driver - 1];
                    LOG("  carhp %.2f", cmb.car_hp);
                    LOG("  driver: act %d state %d brawl %.1f goal %d host %d pos %.1f %.1f car %.1f %.1f", pd->active, pd->state, pd->brawl_t,
                        pd->has_goal, pd->hostile, pd->a.pos.x, pd->a.pos.z, tc->pos.x, tc->pos.z); } }
        }
        if (TESTENV("BRW_TEST_SMASH") && G.in_car && frame_no >= 30 && frame_no < 75) { /* test: drive into the nearest prop */
            static int tb = -1;
            if (tb < 0) {
                f32 bd = 1e30f;
                for (int b = 0; b < w->nbrk; b++) {
                    Vec3 d = v3_sub(w->brk[b].p, G.car.pos);
                    if (v3_dot(d, d) < bd && v3_dot(d, d) > 30.0f * 30.0f) { bd = v3_dot(d, d); tb = b; }
                }
                if (tb >= 0) {
                    Vec3 d = v3_norm(v3(w->brk[tb].p.x - G.car.pos.x, 0, w->brk[tb].p.z - G.car.pos.z));
                    car_spawn(&G.car, w, v3_sub(w->brk[tb].p, v3_scale(d, 22.0f)), d);
                    LOG("smash test: prop %d at %.0f %.0f", tb, w->brk[tb].p.x, w->brk[tb].p.z);
                }
            }
            G.car.speed = 40.0f;
            if (frame_no == 74 && tb >= 0) LOG("smash test: hidden %d, debris %d, car at %.0f %.0f", w->inst[w->brk[tb].inst].hidden, G.ndeb, G.car.pos.x, G.car.pos.z);
        }
        if (TESTENV("BRW_FOLLOW") && frame_no == 40 && !G.in_car) { /* test: stand next to the demonstrators (demo) / Basil's men (basil) */
            int demo = !strcmp(TESTENV("BRW_FOLLOW"), "demo"), bomb = !strcmp(TESTENV("BRW_FOLLOW"), "bomber");
            { int nd = 0, na = 0; for (int i = 0; i < MAX_STREET; i++) { nd += peds.p[i].active && peds.p[i].demo; na += peds.p[i].active; }
              LOG("follow test: %d demonstrators of %d", nd, na); }
            for (int i = 0; i < MAX_STREET; i++) {
                Ped *pd = &peds.p[i];
                if (!pd->active || (bomb ? !pd->bomber : demo ? pd->demo != i + 1 : pd->squad != i + 1)) continue;
                f32 y = pd->a.yaw, fd = bomb ? 13.0f : demo ? 16.0f : 30.0f;
                G.hero.pos = v3_add(pd->a.pos, v3(cosf(y) * fd, 1.0f, -sinf(y) * fd));
                G.hero.yaw = y + 3.14159f;
                cam = v3_add(G.hero.pos, v3(cosf(y) * 14.0f, 7.0f, -sinf(y) * 14.0f));
                LOG("follow test: leader %d at %.0f %.0f", i, pd->a.pos.x, pd->a.pos.z);
                break;
            }
        }
        if (TESTENV("BRW_TAUNT_AT") && frame_no == atoi(TESTENV("BRW_TAUNT_AT"))) peds_taunted(&peds, G.hero.pos, 40.0f); /* test */
        if (TESTENV("BRW_ENEMIES_AT") && frame_no == atoi(TESTENV("BRW_ENEMIES_AT"))) /* test: 3 street people 25 away turn on him (armed) */
            for (int k = 0, n = 0; k < MAX_STREET && n < 3; k++) {
                Ped *o = &peds.p[k];
                if (!o->active || o->merc || o->post || o->state != PED_WALK) continue;
                o->a.pos = v3_add(G.hero.pos, v3(cosf((f32)n * 2.1f) * 25.0f, 1.0f, sinf((f32)n * 2.1f) * 25.0f));
                o->hostile = 1, o->armed = 1, o->shoot_t = 3.0f, o->flee_t = 0;
                LOG("test enemy: ped %d", k);
                n++;
            }
        if (TESTENV("BRW_GROUNDSCAN") && frame_no == 2) { /* test: holes in the floor - cx,cz,r,y,step: points with no ground
                                                             * within 3 below y */
            f32 cx = 0, cz = 0, r = 0, y = 0, st = 1, dep = 3.0f; /* (6th: how deep a drop counts as a hole) */
            sscanf(TESTENV("BRW_GROUNDSCAN"), "%f,%f,%f,%f,%f,%f", &cx, &cz, &r, &y, &st, &dep);
            if (st < 0.1f) st = 0.1f;
            int holes = 0, n = 0;
            for (f32 x = cx - r; x <= cx + r; x += st)
                for (f32 z = cz - r; z <= cz + r; z += st) {
                    GroundHit gh;
                    n++;
                    if (!world_ground(w, x, z, y, &gh) || gh.y < y - dep) {
                        if (holes++ < 200) LOG("groundscan hole %.1f %.1f (%s %.1f)", x, z, world_ground(w, x, z, y, &gh) ? "ground" : "none", gh.y);
                    }
                }
            LOG("groundscan: %d holes of %d", holes, n);
        }
        if (TESTENV("BRW_LOGHERO") && frame_no % atoi(TESTENV("BRW_LOGHERO")) == 0) /* test: where he is */
            LOG("hero %d: %.1f %.1f %.1f", frame_no, G.in_car ? G.car.pos.x : G.hero.pos.x, G.in_car ? G.car.pos.y : G.hero.pos.y, G.in_car ? G.car.pos.z : G.hero.pos.z);
        if (TESTENV("BRW_LOGWATER") && frame_no % 120 == 0) /* test: where his friends are */
            for (int i = 0; i < MAX_PEDS; i++)
                if (peds.p[i].active && peds.p[i].merc)
                    LOG("water %d: merc %d at %.0f %.1f %.0f (state %d), hero %.0f %.1f %.0f", frame_no, i, peds.p[i].a.pos.x, peds.p[i].a.pos.y, peds.p[i].a.pos.z, peds.p[i].state, G.hero.pos.x, G.hero.pos.y, G.hero.pos.z);
        if (TESTENV("BRW_HIRE") && frame_no == 30) /* test: hire n pirate soldiers */
            for (int k = 0; k < atoi(TESTENV("BRW_HIRE")); k++) peds_hire(&peds, w, G.hero.pos);
        if (TESTENV("BRW_HIRE_CUSTOM") && frame_no == 30) { /* test: hire n designed soldiers (the designer's current pick) */
            int n = atoi(TESTENV("BRW_HIRE_CUSTOM"));
            for (int k = 0; k < n; k++) LOG("designed soldier %d: %s (now %d)", k + 1, peds_hire_custom(&peds, G.hero.pos, designer_sel()) ? "hired" : "no", peds_customs(&peds));
        }
        if (TESTENV("BRW_HIRE_ULTRA") && frame_no == 30) LOG("ultra soldier: %s", peds_hire_ultra(&peds, G.hero.pos) ? "hired" : "no"); /* test */
        if (TESTENV("BRW_POWER") && frame_no < 3) { /* test: start with power-up n */
            cmb.power = atoi(TESTENV("BRW_POWER"));
            cmb.pu_have[cmb.power] = 1;
            cmb.power_t = 9999.0f;
        }
        combat_power_tick(&cmb, dt);
        /* power-ups change how Redbeard looks */
        G.hero.leg_stretch = 0.0f; /* (jump: glowing rings now, no long legs) */
        G.hero.draw_scale = cmb.power == PU_GIANT ? 1.5f : 0.0f;
        burger_update(&ctx, dt); /* 16-12: MC PIRAT - eating, getting wide, slimming down */
        if (have_hero) armor_update(&ctx, dt); /* 16-12: the armour on him (or not) */
        if (TESTENV("BRW_GIGA") && frame_no == atoi(TESTENV("BRW_GIGA")) && have_hero && !G.in_car) { /* test: drink the soup now */
            cmb.gold += GIGA_PRICE;
            LOG("giga test: the pot at %.1f %.1f %.1f", w->witch_pot.x, w->witch_pot.y, w->witch_pot.z);
            giga_buy(&ctx);
        }
        tornado_update(&ctx, dt);
        shopping_late(&ctx, dt);
        taxi_late(&ctx);
        taximode_late(&ctx);
        giga_update(&ctx, dt);   /* 16-12: GIGA Redbeard - his size, the stomping, the laughing */
        G.hero.metal_on = cmb.power == PU_METAL;
        g_combat_world = w;
        cmb.car_at = G.in_car ? G.car.pos : G.hero.pos; /* (swimming: pick up where he is, not at the parked car) */
        double cu0_ = plat_time();
        int csfx = combat_update(&cmb, w, &G.hero, !G.in_car && have_hero && !G.swimming, fire, ((in.held & BTN_FIRE) != 0 || (autofire && frame_no % 120 < 50)) && !G.swimming && !G.carry_ped && !G.carry_brk && !cmb.shop_open,
                                 !G.in_car ? ((in.pressed & BTN_L) ? 1 : (in.pressed & BTN_WPN_PREV) ? -1 : 0) : 0, &peds, &traffic, dt);
        if (frame_no >= 10) prof_u[2] += plat_time() - cu0_;
        if (cmb.flame_new) { /* round 47: the flamethrower's fire also sets police cars and parked vehicles (helicopters too) alight */
            cmb.flame_new = 0;
            police_ignite(cmb.flame_a, cmb.flame_b);
            Vec3 fd = v3_sub(cmb.flame_b, cmb.flame_a);
            f32 fl = v3_len(fd) + 1e-3f;
            for (int i = 0; i < G.nparked && !G.burn_parked && G.burn_t <= 0; i++) {
                if (G.parked[i].burning || G.parked[i].heli == 2) continue; /* (not the dragon: it breathes fire itself) */
                Vec3 q = v3_sub(v3_add(G.parked[i].pos, v3(0, 2, 0)), cmb.flame_a);
                f32 t = v3_dot(q, fd) / fl;
                if (t < -1.0f || t > fl + 2.0f || v3_len(v3_sub(q, v3_scale(fd, t / fl))) > 3.6f + t * 0.07f) continue;
                G.parked[i].burning = G.burn_parked = 1; /* (the burning-car machinery: flames, then the bang) */
                G.burn_t = 4.0f;
                if (TESTENV("BRW_AUTOFIRE")) LOG("flame: parked vehicle %d on fire", i);
            }
        }
        if (cmb.rocket_new) { /* bazooka: the rocket leaves the tube */
            combat_kick(&cmb, 0.4f, 0.7f, 0.15f);
            cmb.rocket_new = 0;
            G.rocket.p = cmb.rocket_a;
            G.rocket.v = v3_scale(cmb.rocket_dir, 95.0f);
            G.rocket.t = 3.0f;
            snd_play(X.boom, 0.5f, 1.8f, 0, 0);
        }
        if (G.rocket.t > 0) { /* flies straight; whatever it touches: a comically huge explosion that takes everything with it */
            G.rocket.t -= dt;
            Vec3 old = G.rocket.p;
            if (cmb.rocket_big && cmb.big_r > 0) { /* after the giant: it walks on meanwhile */
                Vec3 to = v3_norm(v3_sub(cmb.big_at, old)), v = v3_norm(G.rocket.v);
                G.rocket.v = v3_scale(v3_norm(v3_lerp(v, to, CLAMP(3.0f * dt, 0, 1))), 95.0f);
            }
            G.rocket.p = v3_add(G.rocket.p, v3_scale(G.rocket.v, dt));
            combat_tracer(&cmb, old, G.rocket.p);
            int boom = G.rocket.t <= 0 || world_raycast(w, old, G.rocket.p) < 1.0f;
            GroundHit gh;
            if (world_ground(w, G.rocket.p.x, G.rocket.p.z, G.rocket.p.y + 1.0f, &gh) && G.rocket.p.y < gh.y + 0.3f) boom = 1;
            for (int i = 0; i < MAX_PEDS && !boom; i++)
                if (peds.p[i].active && !peds.p[i].merc && peds.p[i].state != PED_DEAD && v3_len(v3_sub(v3_add(peds.p[i].a.pos, v3(0, 2, 0)), G.rocket.p)) < 2.6f) boom = 1;
            for (int k = 0; k < traffic.n && !boom; k++)
                if (traffic.cars[k].active && v3_len(v3_sub(traffic.cars[k].pos, G.rocket.p)) < 5.0f) boom = 1;
            if (!boom && (police_near(G.rocket.p, 5.0f) || kaiju_inside(G.rocket.p, 0.5f))) boom = 1;
            if (boom) {
                G.rocket.t = 0;
                ctx.me = me;
                g_blast_self = ROCKET_SELF;
                blast_mul = ROCKET_MUL;
                play_blast(&ctx, G.rocket.p, 26.0f, 3.2f);
                blast_mul = 1;
                g_blast_self = 1.0f;
            }
        }
        volcano_update(&ctx, wdt);
        if (w->nlfall && have_hero) { /* the lava falls in the volcano tunnel: the car goes up, on foot it burns */
            static f32 lava_cool;
            lava_cool -= dt;
            if (G.in_car && !G.heli && cmb.car_hp > 0 && !race_running() && volcano_fall_hit(w, now, G.car.pos, 2.6f)) { /* (the race: race.c) */
                cmb.car_hp = 0;
                G.burn_t = 0.001f; /* (straight up, no 5 s) */
                cmb.msg_t = 2.5f;
                snprintf(cmb.msg, sizeof cmb.msg, "[FIRE][CAR] LAVA!");
            } else if (!G.in_car && lava_cool <= 0 && volcano_fall_hit(w, now, G.hero.pos, 0.8f)) {
                combat_damage(&cmb, 15.0f);
                lava_cool = 1.0f;
            }
        }
        ctx.me = me;
        dragon_update(&ctx, dragon_fire, dt);
        ship_update(&ctx, ship_fire, dt);
        if (TESTENV("BRW_PLACECHECK")) worldcheck_dynamic(&ctx, frame_no); /* test: people / cars in the air or the ground */
        spacebase_update(&ctx, wdt);
        portal_update(&ctx, dt);
        dungeon_update(&ctx, dt); /* 19-12: the dungeon under the pyramid */
        mine_update(&ctx, dt); /* 21-12: the mine */
        kindergarten_update(&ctx, dt); /* 19-12: Rødskæg Børnehave */
        builds_update(&ctx, wdt);
        basefence_update(&ctx, wdt); /* 18-12 */
        UPROF(3, cars_blown += police_update(&ctx, wdt));
        ambulance_update(&ctx, wdt); /* 16-12 */
        governor_update(&ctx, wdt); /* 22-12 */
        military_update(&ctx, wdt);
        outbreak_update(&ctx, wdt);
        rescue_update(&ctx, wdt);
        { /* Redbeard at the wheel of the tank: its gun */
            static int was;
            int tank = G.in_car && !G.heli && military_is_tank(G.vis), free_fire = plat_ctrl() == CTRL_KEYBOARD || plat_ctrl() == CTRL_NUNCHUK || plat_ctrl() == CTRL_REMOTE;
            if (tank && !was) cmb.msg_t = 4.0f, key_text(cmb.msg, sizeof cmb.msg, free_fire ? "[FIRE][TANK] {FIRE}: FIRE THE GUN" : "[FIRE][TANK] {TAUNT}: FIRE THE GUN");
            was = tank;
            if (tank && !cmb.in_menu && ((in.held & BTN_TAUNT) || (free_fire && (in.held & BTN_FIRE)) || (TESTENV("BRW_MIL_FIRE") && frame_no % 100 == 50))) military_own_fire(&ctx);
        }
        { /* Redbeard at the wheel of Governor Broadside's car: his own mines; of the king's: burning arrows */
            static int was;
            int mine_car = G.in_car && !G.heli ? governor_is_car(G.vis) : 0, free_fire = plat_ctrl() == CTRL_KEYBOARD || plat_ctrl() == CTRL_NUNCHUK || plat_ctrl() == CTRL_REMOTE; /* (where fire is not the gas) */
            if (mine_car == 2 && !was) cmb.msg_t = 4.0f, key_text(cmb.msg, sizeof cmb.msg, free_fire ? "[FIRE][BOW] {FIRE}: SHOOT BURNING ARROWS" : "[FIRE][BOW] {TAUNT}: SHOOT BURNING ARROWS");
            else if (mine_car && !was) cmb.msg_t = 4.0f, key_text(cmb.msg, sizeof cmb.msg, free_fire ? "[FIRE][CAR] {FIRE}: DROP A MINE" : "[FIRE][CAR] {TAUNT}: DROP A MINE");
            was = mine_car;
            if (mine_car == 2 && !cmb.in_menu && ((in.held & BTN_TAUNT) || (free_fire && (in.held & BTN_FIRE)) || (TESTENV("BRW_GOV_MINES") && frame_no % 60 == 30))) governor_own_arrows(&ctx);
            else if (mine_car == 1 && !cmb.in_menu && ((in.pressed & BTN_TAUNT) || (free_fire && (in.pressed & BTN_FIRE)) || (TESTENV("BRW_GOV_MINES") && frame_no % 60 == 30)) && governor_own_mine(&ctx) && X.confirm)
                snd_play(X.confirm, 0.6f, 0.5f, 0, 0);
        }
        { /* the Ice Planet buggy: its chainsaw */
            static int was;
            int saw = G.in_car && !G.heli && sawcar_is(G.vis), free_fire = plat_ctrl() == CTRL_KEYBOARD || plat_ctrl() == CTRL_NUNCHUK || plat_ctrl() == CTRL_REMOTE;
            if (saw && !was) cmb.msg_t = 4.0f, key_text(cmb.msg, sizeof cmb.msg, free_fire ? "[SAW][CAR] HOLD {FIRE}: THE CHAINSAW" : "[SAW][CAR] HOLD {TAUNT}: THE CHAINSAW");
            was = saw;
            sawcar_update(&ctx, !cmb.in_menu && ((in.held & BTN_TAUNT) || (free_fire && (in.held & BTN_FIRE)) || (TESTENV("BRW_SAWCAR") && frame_no > 100)), wdt);
        }
        if (G.pulled_out) { /* 14-12: an officer dragged him out of his car (it stays parked there) */
            G.pulled_out = 0;
            if (G.in_car && !G.heli) {
                G.car.speed = 0;
                enter_or_exit(&traffic, w, &peds);
                foley_door(0, 0);
                if (!G.in_car) {
                    cmb.msg_t = 3.0f;
                    snprintf(cmb.msg, sizeof cmb.msg, "[POLICE][CAR] THE POLICE PULLED YOU OUT OF THE CAR!");
                    combat_kick(&cmb, 0.5f, 0.6f, 0.3f);
                    if (X.punch) snd_play(X.punch, 0.8f, 1.0f, 0, 0);
                }
            }
        }
        { /* his bullets break the props in their way (fences, lamps, bins ...) */
            static int last_nshot;
            if (cmb.nshot != last_nshot) {
                last_nshot = cmb.nshot;
                Vec3 s = v3_sub(cmb.shot_b, cmb.shot_a);
                f32 sl = v3_len(s) + 1e-3f;
                if (smash_signs(&peds, cmb.shot_a, cmb.shot_b, 0.4f, v3_scale(s, 1.0f / sl), 14.0f)) snd_play(X.hitenv, 0.7f, 1.5f, 0, 0);
                for (int b = 0; b < w->nbrk; b++) {
                    Vec3 c = v3_add(w->brk[b].p, v3(0, 1.5f, 0)), d = v3_sub(c, cmb.shot_a);
                    f32 t = CLAMP(v3_dot(d, s) / (sl * sl), 0.0f, 1.0f);
                    Vec3 q = v3_sub(c, v3_add(cmb.shot_a, v3_scale(s, t)));
                    if (v3_dot(q, q) < (w->brk[b].r * 0.6f + 0.8f) * (w->brk[b].r * 0.6f + 0.8f) && smash_prop(w, b, v3_scale(s, 1.0f / sl), 14.0f))
                        snd_play(X.hitenv, 0.7f, 1.5f, 0, 0);
                }
            }
        }
        if (!cmb.shop_open && (in.pressed & BTN_PU)) combat_power_cycle(&cmb, 1);
        if (!cmb.shop_open && (in.pressed & BTN_PU_PREV)) combat_power_cycle(&cmb, -1);
        { /* a punch smashes props */
            int smashed = 0;
            Mat4 sm;
            struct Model *smo;
            for (int i = 0; i < MAX_STREET; i++) /* an activist knocked off his feet: his sign breaks */
                if (peds.p[i].sign && peds.p[i].state != PED_WALK && peds_sign_at(&peds, i, &sm, &smo)) {
                    peds.p[i].sign = 0;
                    spawn_debris(smo, sm, m4_point(&sm, v3(0, 4.0f, 0)), v3(0, 0, 0), 8.0f, 3);
                }
            if (peds.blk_down > 0 && !peds.blk_gone && G.in_car && fabsf(G.car.speed) > 16.0f && smash_signs(&peds, G.car.pos, G.car.pos, 5.0f, car_forward(&G.car), G.car.speed)) snd_play(X.hitenv, 0.9f, 1.2f, 0, 0); /* (driven right through) */
            if (!G.in_car && G.hero.punch > 0.6f) {
                Vec3 hf = v3(cosf(G.hero.yaw), 0, -sinf(G.hero.yaw));
                for (int b = 0; b < w->nbrk; b++) { /* a punch breaks bins, fences, lamps ... */
                    Vec3 d = v3_sub(w->brk[b].p, v3_add(G.hero.pos, v3_scale(hf, 1.5f)));
                    f32 rr = w->brk[b].r + 1.6f;
                    if (d.x * d.x + d.z * d.z < rr * rr && d.y > -4.0f && d.y < 2.0f && smash_prop(w, b, hf, 14.0f)) smashed++;
                }
                Vec3 pa = v3_add(G.hero.pos, v3(0, 2.4f, 0));
                smashed += smash_signs(&peds, pa, v3_add(pa, v3_scale(hf, 2.6f)), 0.8f, hf, 14.0f);
            }
            if (smashed) {
                snd_play(X.hitenv, 0.9f, 2.2f, 0, 0);
                snd_play(X.skid, 0.4f, 2.6f, 0, 0);
                if (G.in_car) G.car.speed *= 0.85f;
            }
        }
        { /* cars: health, explosions, burnt-out wrecks */
            static int was_in_car;
            if (TESTENV("BRW_TEST_BOOM") && frame_no == 100) { /* test: blow up the nearest AI car (=player: own car) */
                if (!strcmp(TESTENV("BRW_TEST_BOOM"), "player")) cmb.car_hp = 0;
                else {
                    int k = traffic_nearest(&traffic, G.in_car ? G.car.pos : G.hero.pos, 400.0f);
                    if (k >= 0) { traffic.cars[k].hp = 0; LOG("boom test: car at %.0f %.0f", traffic.cars[k].pos.x, traffic.cars[k].pos.z); }
                }
            }
            if (carvis_get(G.vis)) cmb.car_max = CAR_HP * carvis_get(G.vis)->k_hp; /* (fast cars are fragile, heavy ones tough) */
            if (G.heli) cmb.car_max *= 2.0f;  /* round 41: a helicopter (Octan) or the dragon: twice the health */
            if (G.paint) cmb.car_max *= 1.5f; /* a car from the paint shop: half as much again */
            if (G.in_car && !was_in_car) cmb.car_hp = cmb.power == PU_METAL ? 2.0f * cmb.car_max : cmb.car_max; /* a fresh car */
            was_in_car = G.in_car;
            Vec3 bang[12];
            u8 bang_h[12]; /* 19-12 (the police came for him for a fight he never started): his doing? */
            int nbang = 0;
            for (int k = 0; k < traffic.n && nbang < 10; k++) { /* (2 places left for his own car / a parked one) */
                TrafficCar *tc = &traffic.cars[k];
                if (!tc->active || tc->hp > 0) continue;
                bang_h[nbang] = tc->hero_hit;
                if (TESTENV("BRW_LOGFOE")) LOG("bang: traffic car %d (%s)", k, tc->hero_hit ? "Redbeard's doing" : "not his doing");
                bang[nbang++] = tc->pos;
                cars_blown++;
                combat_wreck(&cmb, tc->pos, atan2f(-tc->fwd.z, tc->fwd.x), tc->model);
                Vec3 side = v3_cross(tc->fwd, v3(0, 1, 0));
                combat_drop_gold(&cmb, v3_add(tc->pos, v3_scale(side, 5.0f)), 1); /* the driver's purse */
                if (tc->tank) military_blown(&cmb, tc);
                if (tc->gov) governor_blown(&cmb, v3_add(tc->pos, v3_scale(side, -5.0f)), tc->gov), tc->gov = 0; /* 22-12: Governor Broadside / the king beaten */
                tc->active = 0;
            }
            if (G.in_car && cmb.car_hp <= 0 && G.burn_t <= 0 && !G.burn_parked) { /* wrecked: on fire - 5 s to get out */
                G.burn_t = 5.0f;
                cmb.msg_t = 3.0f;
                snprintf(cmb.msg, sizeof cmb.msg, "[CAR][FIRE] THE CAR IS ON FIRE - GET OUT!");
            }
            if (G.burn_t > 0) {
                G.burn_t -= dt;
                if (!G.in_car && !G.burn_parked && G.nparked) G.burn_parked = G.parked[G.nparked - 1].burning = 1; /* he got out: that car burns on */
            }
            if (G.burn_parked && G.burn_t <= 0) { /* the empty car goes up */
                int pi = 0;
                while (pi < G.nparked && !G.parked[pi].burning) pi++;
                if (pi < G.nparked) {
                    bang_h[nbang] = !G.burn_npc; /* (his flamethrower) */
                    bang[nbang++] = G.parked[pi].pos;
                    combat_wreck(&cmb, G.parked[pi].pos, G.parked[pi].yaw, G.parked[pi].vis);
                    G.parked[pi] = G.parked[--G.nparked];
                }
                if (!G.burn_npc) cars_blown++;
                G.burn_parked = G.burn_npc = 0;
            }
            if (G.in_car && cmb.car_hp <= 0 && G.burn_t <= 0 && !G.burn_parked) { /* Redbeard's own car: he goes up with it */
                bang_h[nbang] = 0; /* (they wrecked it) */
                bang[nbang++] = G.car.pos;
                combat_wreck(&cmb, G.car.pos, G.car.yaw, G.vis);
                Vec3 side = v3_cross(car_forward(&G.car), v3(0, 1, 0));
                G.hero.pos = v3_add(G.car.pos, v3_scale(side, -4.0f));
                G.hero.vel = v3(0, 0, 0);
                G.in_car = 0;
                was_in_car = 0;
                combat_damage(&cmb, 999.0f);
                cmb.car_hp = cmb.car_max;
                G.burn_t = 0;
            }
            for (int b = 0; b < nbang; b++) { /* the blast hurts everything around it */
                Vec3 p = bang[b];
                combat_explode(&cmb, p);
                snd_play(X.boom, 1.0f, 0.8f, 0, 0);
                peds_alarm(&peds, p, 60.0f);
                for (int i = 0; i < MAX_PEDS; i++) {
                    Ped *pd = &peds.p[i];
                    Vec3 d = v3_sub(pd->a.pos, p);
                    f32 dl = sqrtf(d.x * d.x + d.z * d.z) + 1e-3f;
                    if (pd->active && pd->state != PED_DEAD && dl < 11.0f) {
                        peds_npc_src = !bang_h[b]; /* (not his bang: no kill for him, no police) */
                        peds_area_src = 1; /* (19-12: a blast - the bosses take BOSS_AREA_HIT, the knights 1) */
                        peds_hurt(&peds, i, 2, v3(d.x / dl, 0, d.z / dl), 30.0f);
                        peds_area_src = peds_npc_src = 0;
                    }
                }
                for (int k = 0; k < traffic.n; k++) {
                    Vec3 d = v3_sub(traffic.cars[k].pos, p);
                    if (traffic.cars[k].active && v3_dot(d, d) < 10.0f * 10.0f) {
                        traffic.cars[k].hp--;
                        if (bang_h[b]) traffic.cars[k].hero_hit = 1; /* (a chain of bangs stays whose it was) */
                    }
                }
                Vec3 d = v3_sub(G.in_car ? G.car.pos : G.hero.pos, p);
                f32 dl = v3_len(d);
                if (dl < 12.0f && dl > 0.5f) {
                    if (G.in_car) { /* the giant car shrugs off the blasts it causes */
                        if (cmb.power != PU_GIANT && !sawcar_shield()) {
                            cmb.car_hp -= 6.0f;
                            cmb.car_hurt_t = 0.3f;
                        }
                    } else {
                        combat_damage(&cmb, 50.0f * (1.0f - dl / 12.0f));
                    }
                }
            }
        }
        { /* 19-12 (once in the dungeon he lay dead and never came back): a watchdog - no health for 7 s (the knock-out
           * takes 3.5) and he is put back on his feet whatever stopped it */
            static f32 zero_t;
            if (have_hero && cmb.hp <= 0 && !paused) zero_t += dt; else zero_t = 0;
            if (zero_t > 7.0f) {
                LOG("knocked out: stuck with no health (dead_t %.1f, in the dungeon %d) - up again", cmb.dead_t, world_dungeon(w, G.hero.pos));
                zero_t = 0, knocked_out = 1, cmb.dead_t = 0;
            }
        }
        if (knocked_out && cmb.dead_t <= 0) { /* back on the feet: always at the game's one spawn point (by the pirates'
                                                * base, with his car next to him), never where he fell */
            cmb.hp = combat_max_hp(&cmb);
            if (!dungeon_died(&ctx) && !mine_died(&ctx)) respawn(w, have_hero); /* (19-12: down in the dungeon - above the pyramid instead) */
            cmb.safe_t = SPAWN_SAFE; /* 16-12: a moment safe (Shadow Redbeard may be waiting at the base) */
            G.safe_pos = G.hero.pos;
            if (have_hero) LOG("knocked out: back at the spawn point %.0f %.0f", G.hero.pos.x, G.hero.pos.z);
        }
        { /* sound */
            snd_pump(dt);
            static u32 srng = 777;
            srng = srng * 1664525u + 1013904223u;
            if (G.in_car && G.heli == 1 && X.rotor) { /* the helicopter: its own deep tuk-tuk-tuk, all the time it is on (the dragon: dragon.c) */
                if (X.ch_engine >= 0) { snd_stop(X.ch_engine); X.ch_engine = -1; }
                f32 sp = fabsf(G.car.speed), lift = G.car.on_ground ? 0.0f : 1.0f;
                f32 pitch = 0.85f + lift * 0.12f + sp / 62.0f * 0.18f;
                if (X.ch_rotor < 0 || !snd_playing(X.ch_rotor)) X.ch_rotor = snd_play(X.rotor, 0.2f, pitch, 0, 1);
                snd_set(X.ch_rotor, 0.16f + lift * 0.06f + sp / 62.0f * 0.04f, pitch, 0);
            } else if (X.ch_rotor >= 0) {
                snd_stop(X.ch_rotor);
                X.ch_rotor = -1;
            }
            { /* round 69: the nitro roar - on the gas, louder and higher the faster (a whoosh when it kicks in) */
                f32 want = 0;
                if (G.in_car && NITRO_ON && G.car.speed > 1.0f)
                    want = CLAMP(g_car_thr, 0.0f, 1.0f) * (0.35f + 0.65f * CLAMP(G.car.speed / 160.0f, 0.0f, 1.0f)) + 0.25f * CLAMP((G.car.speed - 49.0f) / 150.0f, 0.0f, 1.0f);
                G.nitro_snd += (want - G.nitro_snd) * CLAMP(dt * (want > G.nitro_snd ? 6.0f : 2.5f), 0, 1);
                if (X.nitro && G.nitro_snd > 0.02f) {
                    f32 pitch = 0.75f + 0.6f * CLAMP(G.car.speed / 245.0f, 0.0f, 1.0f);
                    if (X.ch_nitro < 0 || !snd_playing(X.ch_nitro)) X.ch_nitro = snd_play(X.nitro, 0.01f, pitch, 0, 1);
                    snd_set(X.ch_nitro, 0.34f * G.nitro_snd, pitch, 0);
                } else if (X.ch_nitro >= 0) {
                    snd_stop(X.ch_nitro);
                    X.ch_nitro = -1;
                }
            }
            if (G.in_car && !G.heli && X.engine) { /* ~30 % of before: the radio has to be heard over it; a little louder on the gas */
                static f32 gas;
                gas += (((in.triggers ? in.gas : in.ly) > 0.1f ? 1.0f : 0.0f) - gas) * CLAMP(dt * 4.0f, 0, 1);
                f32 sp = MIN(fabsf(G.car.speed), 110.0f), pitch = 0.7f + sp / 80.0f * 1.35f + gas * 0.08f; /* (nitro: capped - x5 speed squealed) */
                if (X.ch_engine < 0 || !snd_playing(X.ch_engine)) X.ch_engine = snd_play(X.engine, 0.08f, pitch, 0, 1);
                snd_set(X.ch_engine, 0.075f + sp / 80.0f * 0.045f + gas * 0.03f, pitch, 0);
            } else if (X.ch_engine >= 0) {
                snd_stop(X.ch_engine);
                X.ch_engine = -1;
            }
            { /* the other cars: one engine voice, louder the closer they are, capped so a jam doesn't drown everything */
                f32 sum = 0, near_sp = 0, nd = 1e9f, pan = 0;
                Vec3 lis = G.in_car ? G.car.pos : G.hero.pos;
                for (int k = 0; k < traffic.n; k++) {
                    const TrafficCar *tc = &traffic.cars[k];
                    if (!tc->active) continue;
                    Vec3 d = v3_sub(tc->pos, lis);
                    f32 dl = v3_len(d);
                    if (dl > 70.0f) continue;
                    sum += 0.07f * (1.0f - dl / 70.0f) * (1.0f - dl / 70.0f);
                    if (dl < nd) { nd = dl; near_sp = fabsf(tc->speed); pan = dl > 1 ? v3_dot(d, v3_norm(v3(-(lis.z - cam.z), 0, lis.x - cam.x))) / dl : 0; }
                }
                f32 v = MIN(sum, 0.1f);
                if (X.engine && v > 0.004f) {
                    f32 pitch = 0.75f + near_sp / 80.0f * 1.2f;
                    if (X.ch_traffic < 0 || !snd_playing(X.ch_traffic)) X.ch_traffic = snd_play(X.engine, v, pitch, 0, 1);
                    snd_set(X.ch_traffic, v, pitch, CLAMP(pan, -1.0f, 1.0f) * 0.6f);
                } else if (X.ch_traffic >= 0) {
                    snd_stop(X.ch_traffic);
                    X.ch_traffic = -1;
                }
            }
            { /* ambience on foot (no music out there): wind, birds by day, crickets and an owl at night, cats in the towns */
                int foot = !G.in_car, night = day_night > 0.5f;
                f32 wv = foot ? 0.09f : 0.03f;
                int life = me.y < 380.0f; /* (round 54: up on the Ice Planet only the wind - no crickets, owls, birds or cats) */
                if (X.wind && (X.ch_wind < 0 || !snd_playing(X.ch_wind))) X.ch_wind = snd_play(X.wind, wv, 0.8f, 0, 1);
                snd_set(X.ch_wind, wv, 0.8f, 0);
                if (X.crick && night && foot && life) {
                    if (X.ch_crick < 0 || !snd_playing(X.ch_crick)) X.ch_crick = snd_play(X.crick, 0.08f, 1.0f, 0, 1);
                } else if (X.ch_crick >= 0) {
                    snd_stop(X.ch_crick);
                    X.ch_crick = -1;
                }
                X.amb_t -= dt;
                if (foot && life && X.amb_t <= 0) {
                    X.amb_t = 5.0f + (f32)((srng >> 9) & 255) / 30.0f;
                    f32 pan = ((f32)((srng >> 17) & 255) / 127.5f) - 1.0f;
                    if (night && X.owl && ((srng >> 5) & 1)) snd_play(X.owl, 0.18f, 0.9f + (f32)((srng >> 3) & 15) / 100.0f, pan, 0);
                    else if (!night && X.bird[(srng >> 6) % 3]) snd_play(X.bird[(srng >> 6) % 3], 0.2f, 0.9f + (f32)((srng >> 3) & 15) / 80.0f, pan, 0);
                }
                /* round 64: the jungle - away from the roads, on the island's land: tropical birds by day, a frog at night */
                if ((X.jungle_chk -= dt) <= 0) {
                    X.jungle_chk = 1.0f;
                    X.in_jungle = 0;
                    if (foot && life && me.y > w->sea_level + 1.0f && me.y < 120.0f && w->nlane > 0) {
                        f32 best = 1e9f;
                        for (int k = 0; k < w->nlane; k += 2) {
                            f32 dx = w->lane[k].x - me.x, dz = w->lane[k].z - me.z;
                            if (dx * dx + dz * dz < best) best = dx * dx + dz * dz;
                        }
                        X.in_jungle = best > 40.0f * 40.0f && !spacebase_underground(w, me);
                        if (TESTENV("BRW_LOGAMB")) LOG("ambience: road %.0f away, jungle %d", sqrtf(best), X.in_jungle);
                    }
                }
                if (X.in_jungle && (X.jungle_t -= dt) <= 0) {
                    X.jungle_t = 3.0f + (f32)((srng >> 10) & 255) / 64.0f; /* 3-7 s */
                    f32 pan = ((f32)((srng >> 15) & 255) / 127.5f) - 1.0f;
                    const Sound *js = night ? X.frog : ((srng >> 7) % 4 == 3 ? X.frog : X.jungle[(srng >> 8) % 3]);
                    if (js) snd_play(js, 0.22f + (f32)((srng >> 4) & 15) / 100.0f, 0.92f + (f32)((srng >> 2) & 15) / 100.0f, pan, 0);
                }
                { /* round 64: the volcano's lava bubbles (the crater lake and the lava falls in the tunnel) */
                    f32 lv = 0;
                    if (X.lava && w->lava_r > 0) {
                        f32 dx = me.x - w->lava_c.x, dz = me.z - w->lava_c.z;
                        f32 dd = sqrtf(dx * dx + dz * dz) - w->lava_r;
                        if (dd < 110.0f) lv = 0.45f * powf(1.0f - MAX(dd, 0.0f) / 110.0f, 2.0f);
                        for (int k = 0; k < w->nlfall; k++) {
                            f32 fd = v3_len(v3_sub(me, w->lfall[k]));
                            if (fd < 60.0f) lv = MAX(lv, 0.4f * powf(1.0f - fd / 60.0f, 2.0f));
                        }
                    }
                    if (lv > 0.01f) {
                        if (X.ch_lava < 0 || !snd_playing(X.ch_lava)) X.ch_lava = snd_play(X.lava, lv, 0.9f, 0, 1);
                        snd_set(X.ch_lava, lv, 0.9f, 0);
                    } else if (X.ch_lava >= 0) {
                        snd_stop(X.ch_lava);
                        X.ch_lava = -1;
                    }
                }
                { /* round 64: a space beam humming on and off in the space base and the Ice Planet base */
                    int base = spacebase_underground(w, me);
                    if (!base && w->dome_r > 0) {
                        f32 dx = me.x - w->dome_c.x, dz = me.z - w->dome_c.z;
                        base = fabsf(me.y - w->dome_c.y) < 40.0f && dx * dx + dz * dz < (w->dome_r + 50.0f) * (w->dome_r + 50.0f);
                    }
                    if (base && X.beam && (X.beam_t -= dt) <= 0) {
                        X.beam_t = 9.0f + (f32)((srng >> 12) & 255) / 28.0f; /* 9-18 s */
                        snd_play(X.beam, 0.35f, 0.9f + (f32)((srng >> 5) & 15) / 60.0f, ((f32)((srng >> 18) & 255) / 127.5f) - 1.0f, 0);
                    }
                }
                X.meow_t -= dt;
                if (foot && life && X.meow_t <= 0) {
                    X.meow_t = 14.0f + (f32)((srng >> 11) & 255) / 12.0f;
                    if (X.nmeow) snd_play(X.meow[(srng >> 4) % (u32)X.nmeow], 0.3f, 0.9f + (f32)((srng >> 2) & 31) / 120.0f,
                                          ((f32)((srng >> 19) & 255) / 127.5f) - 1.0f, 0);
                }
                for (int q = 0; q < 8; q++) /* the chorus: the same line a moment later from other throats */
                    if (X.later[q].s && (X.later[q].t -= dt) <= 0) {
                        snd_play(X.later[q].s, X.later[q].vol, X.later[q].pitch, X.later[q].pan, 0);
                        X.later[q].s = NULL;
                    }
            }
            if (G.car.bump > 0) {
                f32 v = CLAMP(G.car.bump / 60.0f, 0.2f, 1.0f);
                snd_play(G.car.bump_car ? X.hitcar : X.hitenv, v, 0.9f + (f32)(srng >> 28) / 40.0f, 0, 0);
                frame_bump = G.car.bump;
                G.car.bump = 0;
                G.car.bump_car = 0;
            }
            int skidding = G.in_car && G.car.on_ground && (in.held & (plat_ctrl() == CTRL_PAD ? BTN_Y : BTN_B)) && fabsf(G.car.speed) > 20.0f; /* (the handbrake button) */
            if (skidding && (X.ch_skid < 0 || !snd_playing(X.ch_skid))) X.ch_skid = snd_play(X.skid, 0.35f, 1.0f, 0, 0);
            static int last_lava;
            if (G.lava_hits != last_lava) { /* drove into the lava: back to safety with a hiss */
                last_lava = G.lava_hits;
                snd_play(X.hitenv, 0.8f, 0.6f, 0, 0);
                snd_play(X.skid, 0.6f, 0.5f, 0, 0);
            }
            /* positional sound: volume by distance, pan by the camera's right vector */
            Vec3 cfw = v3_norm(v3_sub(me, cam)), crt = v3_norm(v3(-cfw.z, 0, cfw.x));
            int cr_say = 0; /* 1 = ouch, 2 = happy */
            /* who says what: the figure's voice group (king, skeleton, spaceman ...), calm or angry lines,
             * a brighter or darker voice per person */
#define VOICE_VOL 3.9f /* spoken lines (3.0 until round 31: +30 %) */
#define VOICE_R 45.0f /* people are only heard talking within this distance - loud close up, silent beyond */
#define SAYP(pi, vol) do { \
        int ang_, vg_ = peds_voice(&peds, (pi), &ang_); Vec3 dd_ = v3_sub(peds.p[(pi)].a.pos, me); f32 l_ = v3_len(dd_); \
        if (!X.nvo[vg_][ang_]) ang_ = !ang_; \
        if (X.nvo[vg_][ang_] && l_ < VOICE_R && peds.p[(pi)].flee_t <= 0 && !peds.p[(pi)].skuddi && speech_free(&X) &&             (vg_ != VG_PIR || ((srng >> 21) & 1))) /* (pirates say half as much: round 38) */ \
            speech_say(&X, vg_ == VG_ISL && X.kk && (srng >> 13) % 3 == 0 ? X.kk : vb_pick(X.vo[vg_][ang_], srng >> 9), /* (round 64: 1/3 King Kahuka's call) */ \
                  (vol) * VOICE_VOL * peds_loud(&peds, (pi)) * powf(1.0f - l_ / VOICE_R, 1.6f),                   (peds.p[(pi)].big ? 0.8f : 0.9f) + (f32)(((pi) * 37) % 9) * 0.025f, /* (big figs: louder, a little deeper) */ \
                  l_ > 1 ? CLAMP(v3_dot(dd_, crt) / l_, -1.0f, 1.0f) * 0.7f : 0, (pi), 0); \
    } while (0)
            for (int e = 0; e < peds.nev; e++) {
                const PedEvent *ev = &peds.ev[e];
                u32 r = srng = srng * 1664525u + 1013904223u;
                Vec3 dd = v3_sub(ev->from, me);
                f32 dl = v3_len(dd), near = CLAMP(1.0f - dl / 180.0f, 0.0f, 1.0f);
                f32 pan = dl > 1.0f ? CLAMP(v3_dot(dd, crt) / dl, -1.0f, 1.0f) * 0.8f : 0.0f;
                switch (ev->type) {
                case PEV_HURT:
                case PEV_DIE:
                    if (ev->ped >= 0 && peds.p[ev->ped].shadow == 2) { /* 17-12: Basil-Brine - a deep groan / his last words */
                        brine_voice(&ctx, ev->ped, ev->from, ev->type == PEV_DIE);
                        if (ev->type == PEV_DIE) cr_say = 2;
                        break;
                    }
                    if (ev->ped >= 0 && peds.p[ev->ped].shadow == 1) { /* Shadow Redbeard: Redbeard's own "av", slow and deep (the chief: his own voice) */
                        shadow_voice(&ctx, ev->ped, ev->from, ev->type == PEV_DIE);
                        if (ev->type == PEV_DIE) cr_say = 2;
                        break;
                    }
                    speech_cancel(&X, ev->ped);
                    if (X.nvoice && dl < 50.0f) snd_play(X.voice[(r >> 8) % (u32)X.nvoice], 2.4f * (1.0f - dl / 50.0f), 0.92f + (f32)((r >> 4) & 15) / 90.0f, pan, 0); /* ("av!": twice as loud, round 52) */
                    if (G.in_car) snd_play(X.hitcar, 0.5f, 1.3f, 0, 0);
                    if (ev->type == PEV_DIE && (r >> 20) % 3 != 0) cr_say = 2;
                    break;
                case PEV_SHOT:
                    if (peds_loyal(&peds, ev->ped)) { /* his friends' bullets break the props in their way too (they stood
                                                       * shooting a fence a thousand times at someone behind it) */
                        Vec3 sa = ev->from, s = v3_sub(ev->to, sa);
                        f32 sl = v3_len(s) + 1e-3f;
                        for (int b = 0; b < w->nbrk; b++) {
                            Vec3 c = v3_add(w->brk[b].p, v3(0, 1.5f, 0)), d = v3_sub(c, sa);
                            f32 t = CLAMP(v3_dot(d, s) / (sl * sl), 0.0f, 1.0f);
                            Vec3 q = v3_sub(c, v3_add(sa, v3_scale(s, t)));
                            if (v3_dot(q, q) < (w->brk[b].r * 0.6f + 0.8f) * (w->brk[b].r * 0.6f + 0.8f) && smash_prop(w, b, v3_scale(s, 1.0f / sl), 14.0f)) {
                                snd_play(X.hitenv, 0.7f * MAX(near, 0.2f), 1.5f, pan, 0);
                                if (TESTENV("BRW_LOGSMASH")) LOG("friend %d shot prop %d to pieces", ev->ped, b);
                            }
                        }
                    }
                    { /* round 62: the special guns of Redbeard's designed soldiers (they only shoot at his enemies) */
                        int arm = peds.p[ev->ped].armed;
                        if (arm == 12) { /* round 66: an activist lobs a molotov cocktail (the fire does the damage) */
                            snd_play(X.swish, 0.8f * MAX(near, 0.2f), 0.7f, pan, 0);
                            combat_molotov(&cmb, ev->from, ev->to);
                            if (ev->hit) peds_hero_attacked(&peds, w, ev->ped, me);
                            if (TESTENV("BRW_LOGDEMO")) LOG("demo: ped %d throws a molotov (%.0f away)", ev->ped, dl);
                            break;
                        }
                        if (arm >= 7 && arm <= 11) {
                            if (arm == 7) { /* bazooka: a rocket and a small blast round its target (not him, not his friends) */
                                snd_play(X.shot, 0.7f * MAX(near, 0.2f), 0.55f, pan, 0);
                                combat_tracer(&cmb, ev->from, ev->to);
                                combat_explode_big(&cmb, ev->to, 1.1f);
                                snd_play(X.boom, 0.8f * MAX(near, 0.3f), 0.75f, pan, 0);
                                peds_npc_src = 1;
                                for (int k = 0; k < MAX_PEDS; k++) {
                                    Ped *o = &peds.p[k];
                                    Vec3 d = v3_sub(o->a.pos, ev->to);
                                    f32 dl = sqrtf(d.x * d.x + d.z * d.z) + 1e-3f;
                                    if (o->active && o->state != PED_DEAD && !peds_loyal(&peds, k) && !peds_bystander(&peds, k) && dl < 7.0f && fabsf(d.y) < 7.0f)
                                        peds_area_src = 1, blast_mul = ROCKET_MUL, peds_hurt(&peds, k, 99, v3(d.x / dl, 0, d.z / dl), 30.0f), peds_area_src = 0, blast_mul = 1;
                                }
                                peds_npc_src = 0;
                            } else if (arm == 8) { /* flamethrower */
                                combat_npc_flame(&cmb, ev->from, ev->to);
                                if (X.burn && near > 0.1f) snd_play(X.burn, 0.5f * near, 1.2f, pan, 0);
                            } else if (arm == 10) { /* slime: a green streak */
                                snd_play(X.swish, 0.7f * MAX(near, 0.2f), 0.8f, pan, 0);
                                combat_laser(&cmb, ev->from, ev->to);
                            } else { /* the musket / the freeze gun */
                                snd_play(X.shot, 0.6f * MAX(near, 0.15f), arm == 9 ? 1.2f : 2.4f, pan, 0);
                                combat_tracer(&cmb, ev->from, ev->to);
                            }
                            break;
                        }
                    }
                    int laser = peds.p[ev->ped].armed == 4; /* the space people's laser guns: twice the damage */
                    int dbl = laser && !peds_blacktron(&peds, w, ev->ped); /* (round 58: Blacktron's lasers hurt like a pistol - two guards in the cave killed him in 3 s) */
                    if (peds.p[ev->ped].armed == 2) { /* islander: bow and arrow */
                        snd_play(X.swish, 0.7f * MAX(near, 0.2f), 1.5f, pan, 0);
                        combat_arrow(&cmb, ev->from, ev->to);
                    } else if (laser) {
                        snd_play(X.shot, 0.56f * MAX(near, 0.15f), 2.6f, pan, 0);
                        combat_laser(&cmb, ev->from, ev->to);
                    } else if (peds.p[ev->ped].armed == 5) { /* the ultra soldier's minigun: quick, lighter rattle */
                        snd_play(X.shot, 0.38f * MAX(near, 0.15f), 2.2f + (f32)((r >> 4) & 15) / 50.0f, pan, 0);
                        combat_tracer(&cmb, ev->from, ev->to);
                        if (peds.p[ev->ped].cop == 2 && ev->hit) { /* a soldier's: many bullets, each a scratch */
                            if (G.in_car) cmb.car_hp -= 0.12f, cmb.car_hurt_t = 0.2f;
                            else combat_damage(&cmb, 0.4f);
                            if (((r >> 9) & 3) == 0) peds_hero_attacked(&peds, w, ev->ped, me), snd_play(X.bullet_hit, 0.4f, 1.4f, 0, 0);
                        }
                        break;
                    } else {
                        snd_play(X.shot, 0.64f * MAX(near, 0.15f), 1.7f + (f32)((r >> 4) & 15) / 60.0f, pan, 0);
                        combat_tracer(&cmb, ev->from, ev->to);
                    }
                    if (ev->hit) peds_hero_attacked(&peds, w, ev->ped, me); /* (round 50: his pirate friends come) */
                    if (ev->hit && G.in_car) { /* the car takes it: about 20 hits and it blows up */
                        cmb.car_hp -= dbl ? 2.0f : 1.0f;
                        cmb.car_hurt_t = 0.3f;
                        snd_play(X.bullet_hit, 0.6f, 1.1f, 0, 0);
                    } else if (ev->hit) {
                        combat_damage(&cmb, (dbl ? 8.0f : 4.0f) * danger(w, &peds, ev->ped, me) * (peds.p[ev->ped].cop || peds.p[ev->ped].pcop ? 2.0f : 1.0f)); /* (19-12 (3): police x2) */
                        snd_play(X.bullet_hit, 0.6f, 1.4f, 0, 0);
                        cr_say = 1;
                    } else if (((r >> 12) & 7) == 0 && X.ntaunt && dl < VOICE_R) { /* the shooter shouts something */
                        snd_play(X.taunt[(r >> 16) % (u32)X.ntaunt], near, 0.9f, pan, 0);
                    }
                    break;
                case PEV_DROP:
                    if (ev->hit > 16) combat_drop_bought(&cmb, ev->to, ev->hit - 16); /* (the gun he bought in a shop) */
                    else if (ev->hit == 2) combat_drop_weapon(&cmb, ev->to, WPN_BOW, 8);
                    else if (ev->hit == 1) combat_drop(&cmb, ev->to, 4); /* a dropped pistol: 4 shots (round 55f; 2 from round 41) */
                    else if (ev->hit == 3 && cmb.amm[WPN_KNIFE] <= 0) combat_drop_weapon(&cmb, ev->to, WPN_KNIFE, 1); /* (no more swords once he has one) */
                    else if (ev->hit == 4) combat_drop_weapon(&cmb, ev->to, WPN_LASER, 10);
                    else if (ev->hit == 5) combat_drop_weapon(&cmb, ev->to, WPN_SLIME, 14);   /* (a big fig's rare guns) */
                    else if (ev->hit == 6) combat_drop_weapon(&cmb, ev->to, WPN_FREEZE, 10);
                    else if (ev->hit == 7 && cmb.amm[WPN_SAW] <= 0) combat_drop_weapon(&cmb, ev->to, WPN_SAW, 1); /* round 55h: the Ice Planet chainsaw */
                    break;
                case PEV_CHANT: /* demonstrators: the whole group shouts the same line, a little out of step, different voices */
                    if (ev->hit == 1 && X.nblk && dl < VOICE_R * 1.5f && speech_free(&X)) /* round 69: the road blockade's slogans */
                        speech_say(&X, vb_pick(X.blk, r >> 9), 2.0f * VOICE_VOL * powf(1.0f - dl / (VOICE_R * 1.5f), 1.4f), 0.92f + (f32)((ev->ped * 37) % 9) * 0.025f, pan, ev->ped, 0);
                    else if (ev->hit != 1 && X.nvo[VG_DEM][0] && dl < VOICE_R && speech_free(&X)) { /* one voice at a time */
                        const Sound *s = (ev->ped & 1) ? vb_pick(X.dmf, r >> 9) : NULL; /* (every other one: the second voice) */
                        if (!s) s = vb_pick(X.vo[VG_DEM][0], r >> 9);
                        speech_say(&X, s, 2.0f * VOICE_VOL * powf(1.0f - dl / VOICE_R, 1.6f), 0.92f + (f32)((ev->ped * 37) % 9) * 0.025f, pan, ev->ped, 0);
                    }
                    break;
                case PEV_BONK: /* a thrown / knocked person hits something: boing, bonk */
                    if (dl < 120.0f) {
                        snd_play(X.hitenv, MIN(1.0f, 0.3f + (f32)ev->hit / 40.0f) * (1.0f - dl / 120.0f), 0.55f + (f32)((r >> 5) & 15) / 40.0f, pan, 0);
                        if (ev->hit > 14) snd_play(X.punch, 0.6f * (1.0f - dl / 120.0f), 0.7f, pan, 0);
                    }
                    break;
                case PEV_BOOM: { /* the dynamite activist: a big bang, everything close by goes flying */
                    const f32 R = 12.0f;
                    Vec3 c = ev->to;
                    combat_explode_big(&cmb, v3_add(c, v3(0, 1.5f, 0)), 1.7f);
                    snd_play(X.boom, 1.0f, 0.7f, pan, 0);
                    snd_play(X.boom, 0.7f, 1.0f, pan, 0);
                    for (int k = 0; k < MAX_PEDS; k++) {
                        Ped *o = &peds.p[k];
                        Vec3 d = v3_sub(o->a.pos, c);
                        f32 l2 = sqrtf(d.x * d.x + d.z * d.z) + 1e-3f;
                        if (k != ev->ped && o->active && o->state != PED_DEAD && !o->merc && l2 < R)
                        {
                            peds_npc_src = 1;
                            peds_area_src = 1;
                            peds_hurt(&peds, k, l2 < R * 0.5f ? 99 : 1, v3(d.x / l2, 0, d.z / l2), 35.0f);
                            peds_area_src = 0;
                            peds_npc_src = 0;
                        }
                    }
                    for (int k = 0; k < traffic.n; k++)
                        if (traffic.cars[k].active && v3_len(v3_sub(traffic.cars[k].pos, c)) < 8.0f) traffic_wreck(&traffic.cars[k]);
                    smash_signs(&peds, c, c, R, v3(0, 0.5f, 0), 30.0f);
                    for (int b = 0; b < w->nbrk; b++) {
                        Vec3 d = v3_sub(w->brk[b].p, c);
                        if (v3_len(d) < R) smash_prop(w, b, v3_norm(v3(d.x, 0.5f, d.z)), 30.0f);
                    }
                    f32 hd = v3_len(v3_sub(me, c));
                    LOG("dynamite activist blew up at %.0f %.0f, %.1f from Redbeard (reached him: %d)", c.x, c.z, hd, ev->hit);
                    race_blast(c); /* (20-12: the racers) */
                    if (hd < 7.5f) { /* caught in it: BOMB_DMG kills him (30 health) - only a full double health (60) survives it;
                                      * in the car: it goes up with him */
                        if (G.in_car && race_running()) { /* 20-12 (3): in the race - a third of the car, a hop, nearly stopped */
                            cmb.car_hp -= cmb.car_max * 0.34f;
                            cmb.car_hurt_t = 0.3f;
                            G.car.speed *= 0.15f, G.car.vy = 13.0f, G.car.on_ground = 0;
                            cmb.car_hp = MAX(cmb.car_hp, cmb.car_max * 0.08f); /* (never the car's end: the race goes on) */
                        } else if (G.in_car) { cmb.car_hp = 0; G.burn_t = 0.001f; }
                        else combat_damage(&cmb, 45.0f);
                        cr_say = 1;
                    }
                    break;
                }
                case PEV_CONVERT: /* the pirate musket: a puff of smoke and he's a pirate - "ARRR!" */
                    combat_magic_size(&cmb, v3_add(ev->to, v3(0, 2.0f, 0)), 2.4f); /* (big magic: a white puff, a sparkle whirl and ring) */
                    if (X.magic) snd_play(X.magic, 1.2f * MAX(near, 0.4f), 1.0f, pan, 0); /* (round 64) */
                    if (X.nvo[VG_PIR][1]) speech_say(&X, vb_pick(X.vo[VG_PIR][1], r), 1.6f * MAX(near, 0.4f), 1.0f, pan, ev->ped, 1);
                    cmb.msg_t = 2.0f;
                    snprintf(cmb.msg, sizeof cmb.msg, "[PIRATE][OK] ARRR! ONE MORE PIRATE");
                    break;
                case PEV_HURRA: { /* the last of a demonstration went down */
                    Vec3 hd = v3_sub(ev->to, me);
                    /* round 41: shot by someone else (his pirate friends, the cannon...): only a HURRA if he is near enough to see it
                     * (~140: not right beside them - he may have driven off a little), not from the other end of the island */
                    if (ev->hit < 0 && hd.x * hd.x + hd.z * hd.z > 140.0f * 140.0f) break;
                    cmb.gold += ev->hit < 0 ? -ev->hit : ev->hit;
                }
                    X.hurra_t = 3.0f;
                    if (X.coin) snd_play(X.coin, 1.0f, 1.2f, 0, 0);
                    cr_say = 2;
                    break;
                case PEV_RELOAD: /* click-clack */
                    if (near > 0.15f) snd_play(X.hitenv, 0.35f * near, 2.6f, pan, 0);
                    break;
                case PEV_COIN:
                    combat_drop_gold(&cmb, ev->to, ev->hit);
                    break;
                case PEV_SHOUT: /* the gangs shout their lines, berserkers and taunters too */
                    if (X.nvo[VG_STR][0]) SAYP(ev->ped, 1.0f);
                    else if (X.ntaunt && dl < VOICE_R) snd_play(X.taunt[(r >> 16) % (u32)X.ntaunt], near, 0.85f + (f32)((r >> 4) & 15) / 60.0f, pan, 0);
                    break;
                case PEV_STAB: /* a knife: hurts more than a fist */
                    if (TESTENV("BRW_LOGBLOW")) LOG("blow: ped %d strikes him, %.1f over its feet", ev->ped, me.y - ev->from.y);
                    if (ev->hit == CHIEF_BOLT || ev->hit == CHIEF_BOLT_VIS) { /* 19-12: the chief's lightning */
                        chief_bolt(&ctx, ev->from, ev->to, ev->hit == CHIEF_BOLT);
                        if (ev->hit == CHIEF_BOLT) peds_hero_attacked(&peds, w, ev->ped, me);
                        break;
                    }
                    peds_hero_attacked(&peds, w, ev->ped, me);
                    if (ev->hit == BRINE_HIT) { /* 17-12: Basil-Brine's sword - Redbeard flies up and a little away (his car jumps) */
                        brine_strike(&ctx, ev->from);
                        cr_say = 1;
                        break;
                    }
                    if (ev->hit == SHADOW_HIT) { /* Shadow Redbeard's sword: one blow and he is down (in the car: 16-12, it blows up at once) */
                        snd_play(X.swish, 0.9f, 1.2f, pan, 0);
                        if (TESTENV("BRW_LOGSHADOW")) LOG("shadow: a blow at frame %d (safe %.1f, in car %d)", frame_no, cmb.safe_t, G.in_car);
                        if (cmb.safe_t > 0 || cmb.in_menu) break;
                        if (giga_active() && !G.in_car) { /* 17-12: GIGA-Redbeard - his sword can't kill him while he is big */
                            snd_play(X.punch, 0.6f, 1.3f, pan, 0);
                            break;
                        }
                        if (G.in_car) {
                            cmb.car_hp = 0, cmb.car_hurt_t = 0.3f;
                            G.burn_t = 0.001f; /* (no 5 s of flames first: smashed in one blow, as the lava falls do it) */
                            snd_play(X.punch, 1.0f, 0.6f, 0, 0);
                        } else {
                            int had_armor = cmb.armor > 0;
                            combat_damage(&cmb, 9999.0f); /* (with armour: this blow only takes the armour) */
                            if (had_armor) cmb.safe_t = MAX(cmb.safe_t, 1.5f); /* 17-12: the armour is one blow, then one
                                                                                 * more - not the next swing a moment later */
                            snd_play(X.punch, 1.0f, 0.8f, 0, 0);
                        }
                        break;
                    }
                    snd_play(X.swish, 0.7f * MAX(near, 0.3f), 1.9f, pan, 0);
                    if (ev->hit == 2 && X.saw) snd_play(X.saw, 0.9f * MAX(near, 0.3f), 1.0f, pan, 0); /* round 55h: the chainsaw */
                    if (G.in_car) {
                        { cmb.car_hp -= ev->hit == 2 ? 0.5f : 0.3f; cmb.car_hurt_t = 0.2f; } /* (round 58c: the chainsaw hurts the car a bit more than a sword) */
                        break;
                    }
                    combat_damage(&cmb, (ev->hit == 2 ? 3.0f : 9.0f) * danger(w, &peds, ev->ped, me)); /* (round 58c: the chainsaw ~7 cuts, not one) */
                    snd_play(X.punch, 0.9f, 1.3f, 0, 0);
                    cr_say = 1;
                    break;
                case PEV_PUNCH:
                    if (TESTENV("BRW_LOGBLOW")) LOG("blow: ped %d strikes him, %.1f over its feet", ev->ped, me.y - ev->from.y);
                    peds_hero_attacked(&peds, w, ev->ped, me);
                    if (G.in_car) { /* banging on the car: dents it a little */
                        { cmb.car_hp -= 0.25f; cmb.car_hurt_t = 0.2f; }
                        snd_play(X.punch, 0.8f, 0.7f, 0, 0);
                        break;
                    }
                    combat_damage(&cmb, 5.0f * danger(w, &peds, ev->ped, me));
                    snd_play(X.punch, 0.8f, 0.9f, 0, 0);
                    cr_say = 1;
                    break;
                case PEV_SLIME: /* slimed: "AAARGH!" (a scream if the lines aren't there) */
                    speech_cancel(&X, ev->ped);
                    if (dl < 70.0f) {
                        Sound **set = X.nslm ? X.slm : X.fear;
                        int n = X.nslm ? X.nslm : X.nfear;
                        if (n) snd_play(set[(r >> 14) % (u32)n], 5.2f * powf(1.0f - dl / 70.0f, 1.2f), /* (round 52: twice as loud, and not
                                                                     * a "say" channel - speech_cancel at his death cut the scream off) */
                                                            0.9f + (f32)((ev->ped * 37) % 9) * 0.03f, pan, 0);
                    }
                    break;
                case PEV_FLEE: /* scared: stops talking, screams */
                    speech_cancel(&X, ev->ped);
                    if (X.nfear && dl < 50.0f)
                        snd_play(X.fear[(r >> 14) % (u32)X.nfear], 4.4f * powf(1.0f - dl / 50.0f, 1.3f), /* (screams: twice as loud, round 52) */
                                                     0.9f + (f32)((ev->ped * 37) % 9) * 0.03f, pan, 0);
                    else if (X.nvoice && dl < 50.0f) snd_play(X.voice[(r >> 14) % (u32)X.nvoice], 1.8f * (1.0f - dl / 50.0f), 1.15f, pan, 0);
                    break;
                }
            }
            { /* situational lines: greetings, riders, cheers, bangs, "Rødskæg, lad være!" (chatter.c) */
                static int blown_seen;
                chatter_update(&ctx, dt, G.car.speed, frame_bump, cars_blown - blown_seen);
                blown_seen = cars_blown;
            }
            peds.nev = 0;
            X.chat_t -= dt; /* people in the street chat now and then */
            if (X.chat_t <= 0 && !speech_free(&X)) X.chat_t = 0.7f; /* (round 69f: someone is talking - try again soon, the turn is not lost) */
            else if (X.chat_t <= 0) {
                X.chat_t = 6.0f + (f32)((srng >> 12) & 255) / 50.0f; /* 6-11 s (7-13 before round 69f: ~15 % more talk) */
                int found = 0, p0 = (int)((srng >> 3) % MAX_PEDS);
                for (int t = 0; t < MAX_PEDS; t++) { /* (all of them from a random start - 8 random slots of 64 often found nobody) */
                    int pi = (p0 + t) % MAX_PEDS;
                    const Ped *pd = &peds.p[pi];
                    Vec3 d = v3_sub(pd->a.pos, me);
                    if (pd->active && pd->state == PED_WALK && !pd->hostile && !pd->skuddi && v3_dot(d, d) < 36.0f * 36.0f) {
                        found = 1;
                        int vgl_, angl_, lg = (srng >> 17) % 2;
                        vgl_ = peds_voice(&peds, pi, &angl_);
                        if (vgl_ == VG_STR && X.laugh[lg] && (srng >> 19) % 6 == 0 && speech_free(&X)) { /* round 64: now and then a laugh */
                            f32 l_ = sqrtf(v3_dot(d, d));
                            speech_say(&X, X.laugh[lg], 0.8f * VOICE_VOL * powf(1.0f - l_ / 40.0f, 1.6f), 0.95f + (f32)((pi * 37) % 9) * 0.02f,
                                       l_ > 1 ? CLAMP(v3_dot(d, crt) / l_, -1.0f, 1.0f) * 0.7f : 0, pi, 0);
                        } else
                        SAYP(pi, 0.9f);
                        break;
                    }
                }
                if (!found) X.chat_t = 1.5f; /* (nobody near: look again soon) */
            }
            X.base_t -= dt; /* angry gangs keep shouting at him */
            if (X.base_t <= 0 && !speech_free(&X)) X.base_t = 0.7f;
            else if (X.base_t <= 0) {
                X.base_t = 5.2f + (f32)((srng >> 14) & 127) / 46.0f; /* 5.2-8 s (6-9.2 before round 69f) */
                for (int i = MAX_STREET; i < MAX_PEDS; i++) {
                    const Ped *pd = &peds.p[i];
                    Vec3 d = v3_sub(pd->a.pos, me);
                    if (pd->active && pd->hostile && pd->state == PED_WALK && v3_dot(d, d) < 70.0f * 70.0f) {
                        SAYP(i, 1.0f);
                        break;
                    }
                }
            }
            { /* his pirate friends (the base's pirates, hired soldiers, musket converts) talk to him often - loyal lines when calm,
               * battle cries in a fight - going round all the lines in turn so the same one doesn't come again and again */
                static f32 pir_t = 4.0f;
                static u32 rot_calm, rot_fight;
                if ((pir_t -= dt) <= 0 && !speech_free(&X)) pir_t = 0.7f; /* (round 69f: the turn waits for a free voice) */
                else if (pir_t <= 0) {
                    pir_t = 4.5f + (f32)((srng >> 11) & 63) / 24.0f; /* 4.5-7.1 s (5.2-8.2 before round 69f) */
                    int best = -1;
                    f32 bd = 45.0f * 45.0f;
                    for (int i = 0; i < MAX_PEDS; i++) {
                        const Ped *pd = &peds.p[i];
                        if (!pd->active || pd->state != PED_WALK || pd->flee_t > 0) continue;
                        int friend_ = pd->merc || pd->convert || (!pd->skuddi && pd->post && w->posts[pd->post - 1].group == GROUP_PIRATES && !(w->posts[pd->post - 1].pad & 232)); /* (not Robin Hood / the witch / Skuddi: pirate lines) */
                        Vec3 d = v3_sub(pd->a.pos, me);
                        if (friend_ && v3_dot(d, d) < bd) { bd = v3_dot(d, d); best = i; }
                    }
                    if (best >= 0 && speech_free(&X)) {
                        const Ped *pd = &peds.p[best];
                        int fighting = pd->foe || pd->hostile || cmb.hurt_t > -3.0f;
                        int ncalm = X.nvo[VG_PIR][0] + X.nmrc, nfight = X.nvo[VG_PIR][1];
                        const Sound *s = NULL;
                        if (fighting && nfight) s = vb_pick(X.vo[VG_PIR][1], rot_fight++);
                        else if (ncalm) { /* (pirate lines and the soldiers' lines by their share) */
                            int k = (int)(rot_calm++ % (u32)ncalm), first = k < X.nvo[VG_PIR][0];
                            s = vb_pick(first ? X.vo[VG_PIR][0] : X.mrc, rot_calm);
                            if (!s) s = vb_pick(first ? X.mrc : X.vo[VG_PIR][0], rot_calm);
                        }
                        f32 l = sqrtf(bd);
                        if (s && l < VOICE_R) {
                            Vec3 dd = v3_sub(pd->a.pos, me);
                            speech_say(&X, s, VOICE_VOL * peds_loud(&peds, best) * powf(1.0f - l / VOICE_R, 1.6f), (pd->big ? 0.8f : 0.9f) + (f32)((best * 37) % 9) * 0.025f,
                                       l > 1 ? CLAMP(v3_dot(dd, crt) / l, -1.0f, 1.0f) * 0.7f : 0, best, 0);
                        }
                    }
                }
            }
            { /* round 69e: Skuddi on the volcano's perch greets Redbeard and asks him to subscribe (his lines: voices_tts/skd_n*) */
                static f32 skd_t = 1.0f;
                int si = peds_skuddi(&peds);
                if (si >= 0 && X.nvo[VG_SKD][0] && (skd_t -= dt) <= 0) {
                    Vec3 d = v3_sub(peds.p[si].a.pos, me);
                    f32 l = v3_len(d);
                    skd_t = 0.5f;
                    if (l < 30.0f && speech_free(&X)) {
                        const Sound *ln = vb_pick(X.vo[VG_SKD][0], (u32)(now * 13.0));
                        if (ln) {
                            speech_say(&X, ln, 1.3f * VOICE_VOL * powf(1.0f - l / VOICE_R, 1.2f), 1.0f, l > 1 ? CLAMP(v3_dot(d, crt) / l, -1.0f, 1.0f) * 0.7f : 0, si, 0);
                            peds.p[si].a.cheer = 1.0f;
                            skd_t = play_rnd(6.0f, 10.0f); /* (21-12: 12-18 s felt like he froze) */
                        }
                    }
                }
            }
            { /* 16-12: Ben Gunn on his island - about cheese (voices_tts/gun_n*), every 9-14 s when Redbeard is near */
                static f32 gun_t = 1.0f;
                int gi = peds_gunn(&peds);
                if (gi >= 0 && X.nvo[VG_GUN][0] && (gun_t -= dt) <= 0) {
                    Vec3 d = v3_sub(peds.p[gi].a.pos, me);
                    f32 l = v3_len(d);
                    gun_t = 0.5f;
                    if (l < 25.0f && speech_free(&X)) {
                        const Sound *ln = vb_pick(X.vo[VG_GUN][0], (u32)(now * 13.0));
                        if (ln) {
                            speech_say(&X, ln, 1.3f * VOICE_VOL * powf(1.0f - l / VOICE_R, 1.2f), 1.0f, l > 1 ? CLAMP(v3_dot(d, crt) / l, -1.0f, 1.0f) * 0.7f : 0, gi, 0);
                            peds.p[gi].a.cheer = 1.0f;
                            gun_t = play_rnd(9.0f, 14.0f);
                            if (TESTENV("BRW_LOGVOICE")) LOG("ben gunn speaks at frame %d (%.0f away)", frame_no, l);
                        }
                    }
                }
            }
            { /* the demonstrators provoke him when he comes close: "Rødskæg er en idiot!" (in turn, one at a time) */
                static f32 dpr_t;
                static u32 dpr_rot;
                if ((dpr_t -= dt) <= 0 && X.ndpr) {
                    dpr_t = 0.4f;
                    for (int i = 0; i < MAX_PEDS; i++) {
                        Ped *pd = &peds.p[i];
                        Vec3 d = v3_sub(pd->a.pos, me);
                        if (!pd->active || !pd->demo || pd->state != PED_WALK || pd->flee_t > 0 || v3_dot(d, d) > 10.0f * 10.0f) continue;
                        if (!speech_free(&X)) break;
                        f32 l = v3_len(d);
                        speech_say(&X, vb_pick(X.dpr, dpr_rot++), 2.0f * VOICE_VOL * powf(1.0f - l / VOICE_R, 1.2f), /* (activists: x2, round 47b) */
                                   0.95f + (f32)((i * 37) % 9) * 0.02f, l > 1 ? CLAMP(v3_dot(d, crt) / l, -1.0f, 1.0f) * 0.7f : 0, i, 0);
                        pd->a.cheer = 1.0f; /* fists up */
                        dpr_t = 2.2f;
                        break;
                    }
                }
            }
            if (csfx & CSFX_SHOT) snd_play(X.shot, 0.6f, 1.6f, 0, 0);
            if ((csfx & CSFX_FLAME) && X.burn) snd_play(X.burn, 1.3f, play_rnd(0.8f, 1.0f), 0, 0); /* the flamethrower: a roar of fire */
            if ((csfx & CSFX_MUSKET) && X.narr) { /* the pirate musket: Redbeard roars "ARRR!" with every shot */
                static u32 ar = 5;
                ar = ar * 1664525u + 1013904223u;
                snd_play(X.arr[(ar >> 16) % (u32)X.narr], 2.2f, 0.95f + (f32)((ar >> 8) & 15) * 0.006f, 0, 0);
            }
            if (csfx & CSFX_PUNCH) snd_play(X.swish, 0.6f, 1.2f, 0, 0);
            if ((csfx & CSFX_MOLO) && X.burn) { /* round 66: a molotov breaks - glass and a whoosh of fire */
                snd_play(X.hitenv, 0.7f, 2.4f, 0, 0);
                snd_play(X.burn, 1.1f, 1.1f, 0, 0);
            }
            if ((csfx & CSFX_SAW) && X.saw) snd_play(X.saw, 0.85f, play_rnd(0.95f, 1.05f), 0, 0); /* round 55h: the chainsaw */
            if (csfx & CSFX_POW) { /* 18-12: a big-arm punch from the gym - POW! a heavy, deep smack and a thump */
                snd_play(X.punch, 1.0f, 0.55f, 0, 0);
                if (X.boom) snd_play(X.boom, 0.55f, 1.6f, 0, 0);
                gym_pow();
            } else if (csfx & CSFX_PUNCH_HIT) snd_play(X.punch, 0.8f, 1.0f, 0, 0);
            if (csfx & CSFX_PICKUP) snd_play(X.hitenv, 0.5f, 1.8f, 0, 0);
            if (csfx & CSFX_COIN) snd_play(X.coin, 0.7f, 1.2f, 0, 0);
            if (csfx & CSFX_GLASS) snd_play(X.hitenv, 0.9f, 2.2f, 0, 0);
            /* Redbeard talks: when hurt, when he crashes, when he is pleased, and just now and then */
            if (G.car.bump > 30.0f && G.in_car) cr_say = 1;
            if (cmb.hp <= 0 && cmb.dead_t > 3.4f) cr_say = 1;
            X.cr_cool -= dt;
            X.cr_t -= dt;
            if (X.cr_t <= 0) {
                cr_say = ((srng >> 7) & 3) ? 2 : 1;
                X.cr_t = 14.0f + (f32)((srng >> 10) & 255) / 18.0f;
            }
            if (cr_say && X.cr_cool <= 0 && (X.ch_cr < 0 || !snd_playing(X.ch_cr))) {
                int n = cr_say == 1 ? X.ncr_n : X.ncr_p;
                Sound **set = cr_say == 1 ? X.cr_n : X.cr_p;
                if (n) X.ch_cr = snd_play(set[(srng >> 13) % (u32)n], 1.0f, 1.0f, 0, 0);
                X.cr_cool = cr_say == 1 ? 1.5f : 4.0f;
                X.cr_t = MAX(X.cr_t, 9.0f);
            }
            for (int k = 0; k < traffic.n; k++) { /* impatient drivers honk */
                TrafficCar *tc = &traffic.cars[k];
                if (tc->waited > 1.2f && !tc->honked) {
                    tc->honked = 1;
                    f32 dist = v3_len(v3_sub(tc->pos, me));
                    if (dist < 120.0f) snd_play(X.horn[k % 6], 0.6f * (1.0f - dist / 120.0f), 1.0f, 0, 0);
                } else if (tc->waited <= 0.0f) {
                    tc->honked = 0;
                }
            }
            /* the sea: surf near the shore, seagulls over the island */
            f32 th = 99.0f;
            int island = w->hf[0].nx > 0 && world_terrain(w, me.x, me.z, &th, NULL);
            f32 surf = island ? CLAMP((7.0f - th) / 7.0f, 0.0f, 1.0f) * 0.35f : 0.0f;
            if (surf > 0.01f && X.surf) {
                if (X.ch_surf < 0 || !snd_playing(X.ch_surf)) X.ch_surf = snd_play(X.surf, surf, 1.0f, 0, 1);
                snd_set(X.ch_surf, surf, 1.0f, 0);
            } else if (X.ch_surf >= 0) {
                snd_stop(X.ch_surf);
                X.ch_surf = -1;
            }
            { /* the car radio (no music on foot - only faintly from the car he just left) */
                int zone = 0;
                for (int i = 0; i < w->nzones; i++)
                    if (fabsf(me.x - w->zones[i].center.x) < w->zones[i].half && fabsf(me.z - w->zones[i].center.z) < w->zones[i].half && i > 0)
                        zone = i;
                const char *zn = zone > 0 && w->zones[zone].name ? w->zones[zone].name : "";
                news.zone = strstr(zn, "PIRAT") ? 1 : strstr(zn, "KNIGHT") ? 2 : 0; /* (the zone names are English keys - 21-12) */
                news.adm = peds.kill_grp[0] + peds.kill_grp[13];
                news.kni = peds.kill_grp[11];
                news.cars = cars_blown;
                news.kills = peds.kills;
                news.gold = cmb.gold;
                f32 rv = 0;
                if (G.in_car) rv = 0.42f;
                else if (G.nparked > 0) {
                    f32 d = v3_len(v3_sub(G.parked[G.nparked - 1].pos, G.hero.pos));
                    rv = d < 45.0f ? 0.42f * 0.35f * (1.0f - d / 45.0f) : 0.0f;
                }
                f32 st = radiost_volume(w, me); /* 16-12: Radio Bricks plays in its studio (and a bit outside) */
                f32 hiss = rv;
                if (st > rv) rv = st;
                if (w->robin_radio_on) { /* (Robin Hood's radio hisses too when the station is off the air) */
                    f32 rd = v3_len(v3_sub(w->robin_radio, me));
                    if (rd < 70.0f) hiss = MAX(hiss, 0.5f * powf(1.0f - rd / 70.0f, 1.2f));
                }
                static int dragon_song; /* on the dragon: its own song, over and over - never the radio (also when that is off the air) */
                int dragon = G.in_car && G.heli == 2;
                if (dragon != dragon_song) radio_song(dragon ? "moat" : NULL, 0), dragon_song = dragon;
                if (dragon) rv = 0.42f, hiss = 0;
                radio_update(dt, radiost_dead() && !dragon ? 0.0f : rv, G.in_car && !dragon && (in.pressed & BTN_R) != 0 && plat_ctrl() != CTRL_GC && plat_ctrl() != CTRL_3DS && plat_ctrl() != CTRL_N3DS, &news); /* (GC: L is the brake) */
                ctx.me = me;
                radiost_update(&ctx, dt, hiss);
            }
            X.gull_t -= dt;
            if (island && X.gull_t <= 0) {
                X.gull_t = 5.0f + (f32)(srng >> 24) / 25.0f;
                snd_play(X.gull[(srng >> 3) & 1], 0.22f, 0.9f + (f32)((srng >> 12) & 31) / 150.0f,
                         ((f32)((srng >> 16) & 255) / 127.5f) - 1.0f, 0);
            }
        }
        me = G.in_car ? G.car.pos : G.hero.pos;

        /* chase camera: behind the car/figure, lags a little; right stick orbits */
        look_yaw = wrapf(look_yaw + in.rx * 2.5f * dt); /* (round 52: kept within one turn - orbiting on foot wound it up, and in
                                                        * the car it eased back to 0 the long way: 2-3 turns round) */
        look_pitch = CLAMP(look_pitch + in.ry * 1.5f * dt, -0.4f, 0.9f);
        if (!in.rx && G.in_car) look_yaw *= 1.0f - CLAMP(2.0f * dt, 0, 1);
        static f32 look_t; /* on foot with the handheld camera: 0.7 s after the right stick was let go it eases back behind him as he walks */
        look_t = in.rx ? 0.0f : look_t + dt;
        if (cam_assist && !G.in_car && look_t > 0.7f && G.hero.speed > 2.0f && in.lx * in.lx + in.ly * in.ly > 0.04f) look_yaw *= 1.0f - CLAMP(2.5f * dt, 0, 1);
        static f32 cam_yaw; /* the camera turns after him with a little delay (not locked to every left/right) */
        static int cam_yaw_set;
        f32 yaw = G.in_car ? G.car.yaw : G.hero.yaw;
        if (!cam_yaw_set || restart || G.cam_snap) { cam_yaw = yaw; cam_yaw_set = 1; }
        { /* on foot the camera only turns after him while he walks AWAY from it (the stick's forward part): walking is
           * camera-relative, so following a sideways walk turned him again and again - an endless circle round him
           * (3DS: a circle pad that drifts a little to the side was enough) */
            f32 follow = 3.2f;
            if (!G.in_car) {
                if (cam_assist) { /* 19-12: the walk is latched (above) - follow every way he runs, fast when running;
                                   * not while he stands or pushes against a wall (speed ~0) */
                    f32 sl = sqrtf(in.lx * in.lx + in.ly * in.ly);
                    follow = sl > 0.2f && G.hero.speed > 2.0f && look_t > 0.3f ? 1.6f + 0.13f * MIN(G.hero.speed, 30.0f) : 0.0f; /* walk ~3.5, run ~5 */
                } else follow = 2.6f; /* (PC: as before - the camera swings round after him) */
            }
            cam_yaw += wrapf(yaw - cam_yaw) * CLAMP(follow * dt, 0, 1);
            if (TESTENV("BRW_LOGCAMYAW") && frame_no % 5 == 0) LOG("camyaw f%d: car %d yaw %.2f cam %.2f look %.2f", frame_no, G.in_car, yaw, cam_yaw, look_yaw);
        }
        yaw = cam_yaw;
        Vec3 f = v3(cosf(yaw), 0, -sinf(yaw));
        f32 cy = cosf(look_yaw), sy = sinf(look_yaw);
        Vec3 back = v3(-(f.x * cy - f.z * sy), 0, -(f.z * cy + f.x * sy));
        f32 dist = G.in_car ? 38.0f + fabsf(G.car.speed) * 0.07f : 19.0f; /* (round 45: further out - more of the world in view) */
        f32 height = G.in_car ? 17.0f : 8.0f;
        if (G.in_car && G.heli) { /* round 39: helicopter / dragon - well back and up (more 3rd person: the dragon is big) */
            static f32 air;
            air += ((G.car.on_ground ? 0.0f : 1.0f) - air) * MIN(1.0f, dt * 1.5f);
            dist = (G.heli == 2 ? 50.0f : G.heli == 3 ? 46.0f : 42.0f) + air * 12.0f + fabsf(G.car.speed) * 0.08f;
            height = (G.heli == 2 ? 24.0f : 19.0f) + air * 6.0f;
        }
        static f32 tun_k; /* the tunnel down to the space base (low): the camera close behind and low, eased in and out */
        f32 tun_y = 0, tun_a = 0;
        Vec3 tun_s = v3(0, 0, 0);
        int in_tun = spacebase_tunnel(w, me, 30.0f, &tun_y, &tun_a, &tun_s);
        if (G.cam_snap || restart) tun_k = (f32)in_tun;
        tun_k += CLAMP((f32)in_tun - tun_k, -1.2f * dt, 2.0f * dt);
        if (G.in_car && tun_k > 0) {
            dist += (MIN(dist, G.heli ? 26.0f : 21.0f + fabsf(G.car.speed) * 0.03f) - dist) * tun_k;
            height += (MIN(height, 6.5f) - height) * tun_k;
        }
        f32 gcam = 1.0f;
        if (!G.in_car && giga_active()) { /* 16-12: GIGA - the camera far out (he is taller than the island) */
            gcam = 1.0f + (giga_scale() - 1.0f) * 0.55f;
            dist *= gcam, height *= gcam;
        }
        Vec3 want_eye = v3_add(me, v3(back.x * dist * cosf(look_pitch + 0.3f), height + dist * sinf(look_pitch),
                                      back.z * dist * cosf(look_pitch + 0.3f)));
        if (tun_k > 0) { /* (the road slopes: over the road where the camera is, not where he is) */
            f32 ey, ea;
            Vec3 es;
            spacebase_tunnel(w, want_eye, 0, &ey, &ea, &es);
            if (in_tun) want_eye.y += (ey - tun_y) * tun_k;
        }
        cam = v3_add(cam, v3_scale(v3_sub(want_eye, cam), CLAMP((G.in_car ? 5.0f : cam_assist ? 7.0f : 3.0f) * dt, 0, 1))); /* (19-12: handheld on foot:
                                                        * less lag on top of the yaw's - it cut across close to him when it swung) */
        if (G.cam_snap) { cam = want_eye; G.cam_snap = 0; } /* (through a portal: there at once) */
        int tun_cam = 0;
        if (gcam <= 1.0f && w->ug_cov > 0 && spacebase_underground(w, me)) { /* never over its ceiling or out through its walls */
            f32 ey, ea;
            Vec3 es, q = cam;
            q.y = -1e3f;
            spacebase_tunnel(w, q, 0, &ey, &ea, &es);
            q.y = ey + 1.0f;
            q = v3_sub(q, v3_scale(es, ea - CLAMP(ea, -UG_HALF + 1.0f, UG_HALF - 1.0f)));
            int cam_tun = spacebase_tunnel(w, q, in_tun ? 45.0f : 0.0f, &ey, &ea, &es) && fabsf(v3_dot(v3_sub(cam, q), es)) < 14.0f;
            tun_cam = in_tun || cam_tun;
            if (tun_cam) {
                cam.y = MIN(cam.y, ey + UG_TOP - 1.5f);
                if (cam_tun) cam.x = q.x, cam.z = q.z;
            }
        }
        Vec3 target = v3_add(me, v3(0, G.in_car ? (G.heli == 2 ? 9.0f : G.heli == 3 ? 6.0f : 5.0f) : 2.8f * (gcam > 1.0f ? giga_scale() : 1.0f), 0));
        f32 hit = gcam > 1.0f || tun_cam ? 1.0f : world_raycast(w, target, cam); /* keep the camera out of walls and ceilings (not round the giant) */
        static f32 cam_k = 1.0f; /* how far out along target -> cam: pulled in at once when something is in the way, eased
                                  * back out slowly (it flicked back and forth going in and out of the volcano tunnel) */
        f32 want_k = hit < 1.0f ? MAX(0.1f, hit - 0.08f) : 1.0f;
        cam_k = want_k < cam_k ? want_k : cam_k + (want_k - cam_k) * CLAMP(1.5f * dt, 0.0f, 1.0f);
        Vec3 eye = v3_add(target, v3_scale(v3_sub(cam, target), cam_k));
        if (TESTENV("BRW_TEST_NAN") && frame_no == atoi(TESTENV("BRW_TEST_NAN"))) { /* test: a NaN in the camera - it must come back */
            union { u32 u; f32 f; } nan = {0x7fc00000u};
            cam.x = nan.f, cam_k = nan.f;
            eye = v3_add(target, v3_scale(v3_sub(cam, target), cam_k));
        }
        { /* 20-12 (a real 3DS: picking the speaker power-up by the kindergarten, the world went sky blue - the HUD fine, even after
           * a respawn): a NaN that the smoothed camera keeps for ever. Found: logged once (what was bad), all put right again */
            int bad = (!v3_ok(cam)) | (!f32_ok(cam_k)) << 1 | (!f32_ok(cam_yaw)) << 2 | (!f32_ok(look_yaw)) << 3 | (!f32_ok(look_pitch)) << 4 |
                      (!v3_ok(target)) << 5 | (!f32_ok(G.hero.yaw)) << 6 | (!v3_ok(G.hero.vel)) << 7 | (!f32_ok(G.car.yaw)) << 8 |
                      (!f32_ok(cmb.shake)) << 9 | (!v3_ok(G.car.up)) << 10 | (!f32_ok(hit)) << 11 | (!v3_ok(want_eye)) << 12;
            static int nbad;
            if (bad) {
                if (nbad++ < 20)
                    LOG("NaN camera f%d: bits %x - cam %.1f %.1f %.1f k %.2f yaw %.2f look %.2f %.2f target %.1f %.1f %.1f hero yaw %.2f vel %.1f %.1f %.1f "
                        "car %d yaw %.2f up %.2f %.2f %.2f shake %.2f hit %.2f power %d beat %.2f scale %.2f dance %d", frame_no, bad, cam.x, cam.y, cam.z,
                        cam_k, cam_yaw, look_yaw, look_pitch, target.x, target.y, target.z, G.hero.yaw, G.hero.vel.x, G.hero.vel.y, G.hero.vel.z,
                        G.in_car, G.car.yaw, G.car.up.x, G.car.up.y, G.car.up.z, cmb.shake, hit, cmb.power, cmb.beat, G.hero.draw_scale, G.hero.dance);
                if (!f32_ok(G.hero.yaw)) G.hero.yaw = 0;
                if (!v3_ok(G.hero.vel)) G.hero.vel = v3(0, 0, 0);
                if (!f32_ok(G.car.yaw)) G.car.yaw = 0;
                if (!v3_ok(G.car.up)) G.car.up = v3(0, 1, 0);
                if (!f32_ok(cmb.shake)) cmb.shake = 0;
                cam_k = 1.0f, cam_yaw = G.in_car ? G.car.yaw : G.hero.yaw, look_yaw = 0, look_pitch = 0;
                target = v3_add(me, v3(0, 2.8f, 0));
                cam = v3_add(target, v3(-8.0f * cosf(cam_yaw), 3.0f, 8.0f * sinf(cam_yaw)));
                eye = cam;
            }
            if (TESTENV("BRW_MIL_EYE")) { /* test: the camera beside the military's tank (forward, up, to the right of it) */
                f32 e[3] = {0};
                sscanf(TESTENV("BRW_MIL_EYE"), "%f,%f,%f", &e[0], &e[1], &e[2]);
                for (int k = 0; k < traffic.n; k++) {
                    const TrafficCar *tc = &traffic.cars[k];
                    if (!tc->tank || !tc->active) continue;
                    eye = v3_add(tc->pos, v3(tc->fwd.x * e[0] - tc->fwd.z * e[2], e[1], tc->fwd.z * e[0] + tc->fwd.x * e[2]));
                    target = v3_add(tc->pos, v3(0, 2.8f, 0));
                }
            }
            if (TESTENV("BRW_TAXICAM") && (atoi(TESTENV("BRW_TAXICAM")) == 4 ? taximode_cam(&ctx, &eye, &target) : taxi_cam(&ctx, &eye, &target))) cam = eye;
            if (TESTENV("BRW_NOOBCAM")) { /* test: the camera so far in front of the noob */
                Vec3 np;
                f32 ny, nd = (f32)atof(TESTENV("BRW_NOOBCAM"));
                if (noob_at(&peds, &np, &ny)) eye = cam = v3_add(np, v3(cosf(ny + 0.35f) * nd, (nd < 6 ? 4.4f : 2.2f) + nd * 0.22f, -sinf(ny + 0.35f) * nd)), target = v3_add(np, v3(0, nd < 6 ? 4.4f : 2.0f + nd * 0.1f, 0));
            }
            if (TESTENV("BRW_EYE")) { /* 20-12 (test): the camera at x,y,z looking at x,y,z (screenshots of the gold statue) */
                f32 e[6];
                if (sscanf(TESTENV("BRW_EYE"), "%f,%f,%f,%f,%f,%f", &e[0], &e[1], &e[2], &e[3], &e[4], &e[5]) == 6)
                    eye = cam = v3(e[0], e[1], e[2]), target = v3(e[3], e[4], e[5]);
            }
            g_dbg_eye = eye, g_dbg_target = target, g_dbg_cam_k = cam_k, g_dbg_bad = nbad;
            static int last_pw = -1;
            if (cmb.power != last_pw) { /* (20-12: what he picked - the sky-blue screen came when picking the speaker) */
                if (frame_no > 5) LOG("power-up now %d (was %d) at %.0f %.0f %.0f, weapon %d, in car %d", cmb.power, last_pw, me.x, me.y, me.z, cmb.weapon, G.in_car);
                last_pw = cmb.power;
            }
            static double beat_t;
            if (now - beat_t > 60.0) { /* (a heartbeat a minute: if the picture goes wrong, the last good one is in the log) */
                beat_t = now;
                LOG("state: eye %.0f %.0f %.0f k %.2f, hero %.0f %.0f %.0f yaw %.2f, power %d beat %.1f, car %d, NaN fixes %d, arena %u KB", eye.x, eye.y, eye.z, cam_k,
                    G.hero.pos.x, G.hero.pos.y, G.hero.pos.z, G.hero.yaw, cmb.power, cmb.beat, G.in_car, nbad, (unsigned)(a->used >> 10));
            }
            /* 21-12 (the tests): BRW_LOGMEM=n - the arena every n frames (a long run must not grow: the 3DS has ~1 MB to spare) */
            if (TESTENV("BRW_LOGMEM") && frame_no % MAX(1, atoi(TESTENV("BRW_LOGMEM"))) == 0)
                LOG("mem f%d: used %u KB, peak %u KB", frame_no, (unsigned)(a->used >> 10), (unsigned)(a->peak >> 10));
        }
        if (TESTENV("BRW_LOGCAM") && frame_no % 4 == 0) LOG("cam f%d: k %.2f want %.2f car %.0f %.0f", frame_no, cam_k, want_k, me.x, me.z);
        if (cmb.shake > 0.01f && !G.paused) { /* game feel: shots, blows and bangs shake the camera a little */
            f32 k = cmb.shake * cmb.shake * 0.9f, t = (f32)frame_no;
            eye = v3_add(eye, v3(k * sinf(t * 2.7f), k * 0.6f * sinf(t * 3.9f + 1.0f), k * sinf(t * 3.3f + 2.0f)));
            target = v3_add(target, v3(k * 0.4f * sinf(t * 3.1f), 0, 0));
        }
        cmb.shake *= expf(-7.0f * dt);
        if (cmb.rumble > 0) { plat_rumble(cmb.rumble, cmb.rumble_t); cmb.rumble = 0; }
        if (turret_manned()) turret_view(w, &eye, &target); /* behind the minigun */
        dj_view(w, &eye, &target); /* round 74: behind DJ Redbeard, over the crowd */
        toilet_view(w, &eye, &target); /* 16-12: the toilet's 3rd person views */
        gym_view(w, &eye, &target); /* 18-12: PIRATFITNESS */
        statue_view(&ctx, &eye, &target, dt); /* 21-12: a coin given to the gold statue: all of it in view */
        title_camera(me, &eye, &target); /* 18-12: the title screen's drone round him */
        race_camera(&eye, &target); /* 20-12: the race's prize-giving */
        world_cutaway(title_on(), eye, me);
        if (test_cam) { /* test: fixed free camera */
            eye = v3(tcam[0], tcam[1], tcam[2]);
            target = v3(tcam[3], tcam[4], tcam[5]);
        }
        if (TESTENV("BRW_BOSSCAM")) { /* test (19-12, the boss sheet): "dist,height,side[,look_up]" - a camera on the event boss (his
                                       * figure: shadow 1-4; else the knights' army), from Redbeard's side */
            float bd = 14, bh = 4, bs = 6, bu = 2.5f;
            sscanf(TESTENV("BRW_BOSSCAM"), "%f,%f,%f,%f", &bd, &bh, &bs, &bu);
            Vec3 bp;
            int got = 0;
            for (int i = 0; i < MAX_PEDS && !got; i++)
                if (peds.p[i].active && peds.p[i].shadow && peds.p[i].hp > 0) bp = peds.p[i].a.pos, got = 1;
            if (!got) got = army_song(&bp);
            if (got) {
                Vec3 d = v3_sub(G.hero.pos, bp);
                f32 dl = sqrtf(d.x * d.x + d.z * d.z);
                Vec3 f = dl > 0.1f ? v3(d.x / dl, 0, d.z / dl) : v3(1, 0, 0), sd = v3(-f.z, 0, f.x);
                target = v3_add(bp, v3(0, bu, 0));
                eye = v3_add(target, v3(f.x * bd + sd.x * bs, bh, f.z * bd + sd.z * bs));
            }
        }
        int check_now = 0;
        if (check_on) { /* the world check's photo tour: the camera at each problem spot in turn */
            int r = worldcheck_tour(frame_no, &eye, &target, check_shot, (int)sizeof check_shot);
            if (r < 0) in.quit = 1;
            check_now = r == 1;
        }

        if (frame_no >= 10) prof_upd += plat_time() - wall;
        if (TESTENV("BRW_DRAWSTATS") && frame_no == atoi(TESTENV("BRW_DRAWSTATS"))) world_drawstats(); /* test: draw calls per model */
        prof_mark = plat_time();
        int sw, sh;
        prof_t = prof_mark;
        plat_size(&sw, &sh);
        r_resize(sw, sh);
        f32 far = test_cam ? 3000.0f : VIEW_DIST;
        f32 gfog = gcam > 1.0f ? 19.0f * (gcam - 1.0f) : 0.0f; /* 16-12: GIGA - the fog and the view start further out */
        far += gfog;
        static f32 g_fovk; /* round 69: nitro - the view widens at speed */
        f32 padk = G.in_car && !G.heli ? (boostpad_player_mul() - 1.0f) / 0.7f : 0.0f; /* 19-12: a boost pad looks like nitro */
        g_fovk += (MAX(G.in_car && NITRO_ON ? CLAMP((fabsf(G.car.speed) - NITRO_STREAK_FROM) / 140.0f, 0.0f, 1.0f) : 0.0f, 0.75f * padk) - g_fovk) * CLAMP(dt * 3.0f, 0, 1);
        Mat4 proj = m4_perspective(1.05f + 0.28f * g_fovk, (f32)sw / (f32)(sh ? sh : 1), 0.5f, far);
        Mat4 view = m4_look_at(eye, target, v3(0, 1, 0));
        Mat4 vp = m4_mul(&proj, &view), cvp = vp; /* (cvp: what is on the screen - for leaving things out) */
#ifdef BRW_N3DS /* (stereoscopic 3D: each eye sees a little past the middle picture's sides) */
        r_stereo_focus(v3_len(v3_sub(target, eye)));
        Mat4 wide = proj;
        wide.m[0] *= 0.95f;
        cvp = m4_mul(&wide, &view);
#endif
        /* down in the space base: its own darker, greenish light (not the sun's tint), fading in down the ramp */
        f32 ugk = w->ug_r > 0 && !world_dungeon(w, eye) && spacebase_underground(w, eye) ? CLAMP((w->ug_ra.y - 6.0f - eye.y) / 25.0f, 0.0f, 1.0f) : 0.0f;
        f32 dunk = world_dungeon(w, eye) ? CLAMP((w->dun_c.y - 8.0f - eye.y) / 14.0f, 0.0f, 1.0f) : 0.0f; /* 16-12: down in the dungeon: torch light */
        dungeon_vis(w, eye); /* 19-12: the dungeon's rooms (and this wave's cover) only seen from down there */
        f32 spk = atmos_space(eye); /* round 54: up by the Ice Planet it is always a starry night (fades in with the altitude) */
        u32 fogc = ugk > 0 ? lerp_rgb(w->sky_rgb, 0x16261c, ugk) : w->sky_rgb;
        if (dunk > 0) fogc = lerp_rgb(fogc, 0x1a120c, dunk);
        if (spk > 0) fogc = lerp_rgb(fogc, ATMOS_SPACE, spk);
        f32 stk = test_cam ? 0.0f : iceplanet_storm(w, eye); /* round 55c: a snow storm on the Ice Planet - thick fog */
        f32 fog0 = FOG_START + gfog, fog1 = far, wfar = far;
        if (world_mine(w, eye)) fog0 = 6.0f, fog1 = wfar = MIN(far, 70.0f); /* 21-12: the mine - dark a little way off (only the chunks round him are built) */
        if (dj_is_open()) { /* round 74b: DJ mode looks at the crowd - only the club and a bit of the town below are drawn */
#if defined(__3DS__) || defined(GEKKO)
            f32 dfar = 170.0f;
#else
            f32 dfar = 260.0f;
#endif
            fog1 = wfar = MIN(wfar, dfar);
        }
        if (stk > 0) {
            fogc = lerp_rgb(fogc, ICE_STORM_RGB, stk);
            fog0 += (ICE_FOG_START - fog0) * stk;
            fog1 += (ICE_FOG_END - fog1) * stk;
            wfar += (ICE_FOG_END + 25.0f - wfar) * stk; /* (nothing is seen past the fog: not drawn) */
        }
        const f32 outdoors = (1.0f - ugk) * (1.0f - dunk) * (1.0f - spk) * (1.0f - stk) * (world_mine(w, eye) ? 0.0f : 1.0f);
        weather_update(dt, tod, outdoors); /* 22-12 */
        if (!test_cam && !dj_is_open()) {
            atmos_dusk_fog(tod, v3_sub(target, eye), outdoors, &fogc, &fog0, &fog1);
            weather_fog(&fogc, &fog0, &fog1, day_night);
            if (weather_rain() > 0.95f) wfar = MIN(wfar, fog1 + 25.0f); /* (nothing is seen past a downpour's fog: not drawn) */
        }
        g_dbg_fog0 = fog0, g_dbg_fog1 = fog1;
        r_frame_begin(&proj, &view, fogc, test_cam ? 2000.0f : fog0, test_cam ? far : fog1); /* long, gentle fade: atmosphere */
        PMARK(0);
        u32 drawn = 0;
        if (!tod_fixed) { /* the day lasts twice as long as before, the night half as long */
            tod += dt * atmos_day_rate(tod);
        }
        DayTime day = atmos_daytime(tod);
        if (ugk > 0) {
            day.tint = lerp_rgb(day.tint, 0x5e8e6c, ugk);
            day.night *= 1.0f - ugk;
        }
        if (dunk > 0) {
            day.tint = lerp_rgb(day.tint, 0xe8d0b0, dunk);
            day.night *= 1.0f - dunk;
        }
        if (spk > 0) {
            day.tint = lerp_rgb(day.tint, ATMOS_SPACE_TINT, spk);
            day.night += (1.0f - day.night) * spk;
        }
        if (stk > 0) { /* round 55e: the storm is a little darker */
            u32 t = day.tint;
            f32 k = 1.0f - ICE_STORM_DARK * stk;
            day.tint = ((u32)(((t >> 16) & 255) * k) << 16) | ((u32)(((t >> 8) & 255) * k) << 8) | (u32)((t & 255) * k);
        }
        weather_light(&day); /* 22-12: the day's kind, rain, lightning */
        day_night = day.night;
        g_atmos_eye = eye;
        ctx.eye = eye;
        if (turret_manned()) { /* 20-12: behind the minigun the camera looks where the gun does - the boss arrows too */
            f32 tx = target.x - eye.x, tz = target.z - eye.z, tl = sqrtf(tx * tx + tz * tz);
            if (tl > 0.01f) ctx.cam_fwd = v3(tx / tl, 0, tz / tl);
        }
        ctx.me = me;
        if (!test_cam && stk < 0.99f) atmos_sky(eye, far * 0.94f, &day, spk);
        if (stk > 0) iceplanet_draw_veil(eye, far * 0.9f, stk); /* (the storm hides the stars) */
        if (weather_rain() < 0.5f) portal_draw_planet(w, eye, far, stk > 0.02f); /* round 51: the Ice Planet in the sky (no fog: always seen - but in its storm) */
        world_draw(w, &cvp, eye, world_dungeon(w, eye) ? MIN(wfar, 125.0f) : wfar, &drawn); /* (19-12: down in the temple: nothing of the world over it) */
        PMARK(1);
        { /* blob shadows: cars, Redbeard, pedestrians */
            if (G.in_car) {
                GroundHit gh;
                Vec3 cp = G.car.pos;
                if (G.car.on_ground || world_ground(w, cp.x, cp.z, cp.y + 1.0f, &gh)) {
                    f32 s = G.car.scale > 1.0f ? G.car.scale : 1.0f;
                    if (!G.car.on_ground) s *= CLAMP(1.0f - (G.car.pos.y - gh.y) / 80.0f, 0.3f, 1.0f), cp.y = gh.y;
                    atmos_shadow(cp, G.car.yaw, 4.6f * s, 6.8f * s);
                }
            } else if (have_hero && !G.swimming) { /* in the air: the shadow stays on the ground below him (and shrinks) */
                Vec3 hp = G.hero.pos;
                GroundHit gh;
                f32 s = G.hero.draw_scale > 0 ? G.hero.draw_scale : 1.0f;
                if (G.hero.on_ground && !G.hero.on_ladder) atmos_shadow(hp, G.hero.yaw, 2.4f * s, 2.4f * s);
                else if (world_ground(w, hp.x, hp.z, hp.y + 0.5f, &gh) && hp.y - gh.y < 90.0f) {
                    s *= CLAMP(1.0f - (hp.y - gh.y) / 60.0f, 0.35f, 1.0f);
                    atmos_shadow(v3(hp.x, gh.y, hp.z), G.hero.yaw, 2.4f * s, 2.4f * s);
                }
            }
            /* 22-12: shadows only within sight and on the screen (each is a draw call: ~40 parked cars' were drawn everywhere) */
            const f32 shfar = (wfar + 10.0f) * (wfar + 10.0f);
            for (int i = 0; i < G.nparked; i++) {
                Vec3 d = v3_sub(G.parked[i].pos, eye);
                f32 dd = v3_dot(d, d);
                if (dd > shfar || (dd > 15.0f * 15.0f && !frustum_sphere(&cvp, G.parked[i].pos, 9.0f))) continue;
                if (!world_planet_hides(w, eye, G.parked[i].pos)) atmos_shadow(G.parked[i].pos, G.parked[i].yaw, 4.6f, 6.8f);
            }
            for (int k = 0; k < traffic.n; k++) {
                const TrafficCar *tc = &traffic.cars[k];
                Vec3 d = v3_sub(tc->pos, eye);
                if (!tc->active || v3_dot(d, d) > 160.0f * 160.0f || !frustum_sphere(&cvp, tc->pos, 9.0f) || world_planet_hides(w, eye, tc->pos)) continue;
                atmos_shadow(tc->pos, atan2f(-tc->fwd.z, tc->fwd.x), 4.6f, 6.8f);
            }
            for (int i = 0; i < MAX_PEDS; i++) {
                const Ped *pd = &peds.p[i];
                Vec3 d = v3_sub(pd->a.pos, eye);
                if (!pd->active || pd->state != 0 || v3_dot(d, d) > 120.0f * 120.0f || !frustum_sphere(&cvp, pd->a.pos, 4.0f * (pd->a.draw_scale > 1.0f ? pd->a.draw_scale : 1.0f)) ||
                    world_planet_hides(w, eye, pd->a.pos)) continue;
                /* 19-12 (3: the kindergarten's babies had a ring round their feet that went up with them when they hopped):
                 * as big as the figure, and on the ground under one in the air (smaller the higher) */
                f32 s = pd->a.draw_scale > 0 ? pd->a.draw_scale : 1.0f;
                if (pd->a.on_ground) atmos_shadow(pd->a.pos, 0, 2.3f * s, 2.3f * s);
                else {
                    GroundHit gh;
                    if (world_ground(w, pd->a.pos.x, pd->a.pos.z, pd->a.pos.y + 0.5f, &gh) && pd->a.pos.y - gh.y < 40.0f)
                        s *= CLAMP(1.0f - (pd->a.pos.y - gh.y) / 30.0f, 0.35f, 1.0f), atmos_shadow(v3(pd->a.pos.x, gh.y, pd->a.pos.z), 0, 2.3f * s, 2.3f * s);
                }
            }
        }
        carvis_glass_begin();
        traffic_draw(&traffic, &cvp, eye, MIN(VIEW_DIST * 0.8f, wfar));
        PMARK(2);
        for (int k = 0; k < traffic.n; k++) /* cars on fire (the flamethrower) */
            if (traffic.cars[k].active && traffic.cars[k].burn_t > 0) combat_flames(traffic.cars[k].pos, (f32)now);
        for (int k = 0; k < traffic.n; k++) /* the freeze gun's ice blocks round cars */
            if (traffic.cars[k].active && traffic.cars[k].frozen_t > 0) {
                Mat4 m = traffic_matrix(&traffic.cars[k]);
                m.m[13] = traffic.cars[k].pos.y + traffic.cars[k].boff.y; /* (the ice stays where it is, the car sinks) */
                combat_ice_car(&m, traffic.cars[k].frozen_t);
            }
        police_draw(&ctx);
        ambulance_draw(&ctx); /* 16-12 */
        governor_draw(&ctx); /* 22-12: his mines */
        military_draw(&ctx); /* the tank's shells */
        goblin_draw(&ctx);
        taco_draw(&ctx);
        fish_draw(&ctx);
        shopping_draw(&ctx);
        if (G.in_car && !G.heli && governor_is_car(G.vis)) governor_car_glow(G.car.pos, (f32)ctx.now, governor_is_car(G.vis) == 2);
        for (int k = 0; k < G.nparked; k++)
            if (!G.parked[k].heli && !G.parked[k].burning && governor_is_car(G.parked[k].vis) && v3_dist_xz(G.parked[k].pos, eye) < 280.0f) governor_car_glow(G.parked[k].pos, (f32)ctx.now, governor_is_car(G.parked[k].vis) == 2);
        { /* the Ice Planet buggies' glowing saws: his, the parked ones, the traffic's */
            f32 t = (f32)ctx.now;
            if (G.in_car && !G.heli && sawcar_is(G.vis)) { Mat4 m = car_matrix(&G.car); sawcar_glow(&m, G.vis, 1, eye, t); }
            for (int k = 0; k < G.nparked; k++)
                if (!G.parked[k].heli && !G.parked[k].burning && sawcar_is(G.parked[k].vis)) { Mat4 m = yaw_matrix(G.parked[k].pos, G.parked[k].yaw); sawcar_glow(&m, G.parked[k].vis, 0, eye, t); }
            for (int k = 0; k < traffic.n; k++)
                if (traffic.cars[k].active && sawcar_is(traffic.cars[k].model)) { Mat4 m = traffic_matrix(&traffic.cars[k]); sawcar_glow(&m, traffic.cars[k].model, 0, eye, t); }
        }
        if (G.burn_t > 0) { /* the burning car */
            Vec3 fp = G.car.pos;
            for (int i = 0; i < G.nparked; i++) if (G.parked[i].burning) fp = G.parked[i].pos;
            combat_flames(fp, (f32)now);
        }
        for (int s = 0; s < G.ndeb; s++) { /* pieces of smashed props: a shrunk, tumbling copy */
            if (G.deb[s].t <= 0 || !G.deb[s].m) continue;
            f32 k = 0.35f * MIN(1.0f, G.deb[s].t / 0.5f), a = G.deb[s].t * G.deb[s].spin, c = cosf(a), sn = sinf(a);
            const f32 *m = G.deb[s].xf.m;
            Mat4 r = {{c * k, sn * k, 0, 0, -sn * k, c * k, 0, 0, 0, 0, k, 0, 0, 0, 0, 1}};
            Mat4 base = G.deb[s].xf; /* the prop's own rotation/scale, moved to the piece, then tumbled */
            base.m[12] = base.m[13] = base.m[14] = 0;
            Mat4 xf = m4_mul(&base, &r);
            (void)m;
            xf.m[12] = G.deb[s].p.x;
            xf.m[13] = G.deb[s].p.y;
            xf.m[14] = G.deb[s].p.z;
            r_draw_model(G.deb[s].m, &xf);
        }
        combat_draw_pickups(&cmb, (f32)now); /* (17-12: before the people - the coins must always show) */
        peds_draw(&peds, eye, v3_norm(v3_sub(target, eye)));
        PMARK(3);
        { /* the prop he holds up, and the ones in the air (turning over) */
            for (int k = -1; k < 6; k++) {
                Model *m;
                Mat4 xf;
                Vec3 p;
                f32 a = 0;
                if (k < 0) {
                    if (!G.carry_brk) continue;
                    const __typeof__(w->brk[0]) *br = &w->brk[G.carry_brk - 1];
                    m = w->inst[br->inst].model;
                    xf = w->inst[br->inst].xf;
                    f32 gs = G.hero.draw_scale > 0 ? G.hero.draw_scale : 1.0f;
                    p = v3_add(G.hero.pos, v3(cosf(G.hero.yaw) * 2.4f * gs, 2.0f * gs, -sinf(G.hero.yaw) * 2.4f * gs));
                } else {
                    if (G.proj[k].t <= 0) continue;
                    m = G.proj[k].m;
                    xf = G.proj[k].xf;
                    p = G.proj[k].p;
                    a = (4.0f - G.proj[k].t) * G.proj[k].spin;
                }
                Mat4 r = {{1, 0, 0, 0, 0, cosf(a), sinf(a), 0, 0, -sinf(a), cosf(a), 0, 0, 0, 0, 1}};
                xf.m[12] = xf.m[13] = xf.m[14] = 0;
                Mat4 x2 = m4_mul(&r, &xf);
                x2.m[12] = p.x;
                x2.m[13] = p.y;
                x2.m[14] = p.z;
                r_draw_model(m, &x2);
            }
        }
        plate_frame();
        for (int i = 0; i < G.nparked; i++) {
            Vec3 pd = v3_sub(G.parked[i].pos, eye); /* far away: not there (kept as a few bytes, drawn again on the way back) */
            if (v3_dot(pd, pd) > (wfar + 10.0f) * (wfar + 10.0f) || world_planet_hides(w, eye, G.parked[i].pos)) continue; /* (18-12: not past the fog - it was 420 on the 3DS too) */
            if (v3_dot(pd, pd) > 15.0f * 15.0f && !frustum_sphere(&cvp, G.parked[i].pos, 9.0f)) continue; /* (18-12: off the screen) */
            Mat4 m = yaw_matrix(G.parked[i].pos, G.parked[i].yaw);
            { f32 sq = crusher_squash(i); m.m[4] *= sq, m.m[5] *= sq, m.m[6] *= sq; } /* 21-12: in the crusher */
            if (G.parked[i].heli == 1) heli_draw(&g_heli_m, &m, 0.4f);
            if (G.parked[i].heli < 2 && carvis_get(G.parked[i].vis))
                carvis_draw_ex(carvis_get(G.parked[i].vis), G.parked[i].paint ? carvis_paint_body(G.parked[i].vis, G.parked[i].paint) : NULL, NULL, NULL, &m);
            if (G.parked[i].heli == 0 && G.parked[i].plate[0] && v3_dot(pd, pd) < 160.0f * 160.0f) plate_draw(carvis_get(G.parked[i].vis), &m, G.parked[i].plate);
            if (G.parked[i].heli == 2) { dragon_draw_vehicle(&m); continue; } /* (no car under the dragon) */
            if (G.parked[i].heli == 3) { ship_draw_vehicle(&m, 0); continue; }
        }
        if (G.in_car) {
            Mat4 cm = car_matrix(&G.car);
            if (G.car.scale > 1.0f) /* giant: the car grows with him */
                for (int k = 0; k < 12; k++) cm.m[k] *= G.car.scale;
            /* Redbeard drives whatever car he took */
            if (G.heli == 3) { /* the Ice Planet spaceship: he sits in the pilot's seat */
                ship_draw_vehicle(&cm, !G.car.on_ground);
                if (have_hero) {
                    Vec3 keep = G.hero.pos;
                    f32 ky = G.hero.yaw;
                    int ks = G.hero.sit;
                    G.hero.pos = ship_seat(&cm);
                    G.hero.yaw = G.car.yaw;
                    G.hero.sit = 1;
                    actor_animate(&G.hero, dt); /* (dt: the stop-motion pose has to tick to sit down) */
                    burger_pose(&G.hero);
                    actor_draw(&G.hero);
                    G.hero.pos = keep, G.hero.yaw = ky, G.hero.sit = ks;
                }
            } else if (G.heli == 2) { /* the dragon: he stands in its basket */
                dragon_draw_vehicle(&cm);
                if (have_hero) {
                    Vec3 keep = G.hero.pos;
                    f32 ky = G.hero.yaw;
                    G.hero.pos = dragon_seat(&cm);
                    G.hero.yaw = G.car.yaw;
                    actor_animate(&G.hero, 0.0f);
                    burger_pose(&G.hero);
                    actor_draw(&G.hero);
                    G.hero.pos = keep, G.hero.yaw = ky;
                }
            } else if (carvis_get(G.vis)) {
                const CarVis *cv = carvis_get(G.vis);
                int cr = carvis_find("cr");
                const CarVis *drv = have_hero ? carvis_get(cr) : cv;
                /* double health: Redbeard turns silver (the driver), the car keeps its own colour / paint */
                const Model *dm = cmb.power == PU_METAL && have_hero ? carvis_metal_driver(cr) : NULL;
                static f32 roll; /* the wheels turn with the distance driven */
                roll = fmodf(roll + G.car.speed * dt, 10000.0f);
                if (military_is_tank(G.vis)) carvis_turret(military_own_yaw());
                if (!G.heli) carvis_spin(-roll / MAX(cv->radius, 0.5f));
                g_carvis_driver_wide = have_hero ? burger_wide() : 1.0f; /* (16-12: the burgers show in the car too - comically) */
                carvis_draw_ex(cv, G.paint ? carvis_paint_body(G.vis, G.paint) : NULL, drv, dm, &cm);
                g_carvis_driver_wide = 1.0f;
                if (!G.heli) plate_draw(cv, &cm, G.plate);
                if (NITRO_ON && cv->body) { /* round 69: nitro - fire out of two pipes at the back while on the gas */
                    f32 k = g_car_thr > 0.05f && G.car.speed > -1.0f ? CLAMP(g_car_thr, 0.0f, 1.0f) * (0.45f + 0.55f * CLAMP(G.car.speed / 150.0f, 0.0f, 1.0f)) : 0.0f;
                    Vec3 back = v3_scale(car_forward(&G.car), -1.0f);
                    f32 bx = cv->body->h->bmin[0] - 0.2f, by = cv->lift + 1.1f;
                    for (int sd = -1; sd <= 1; sd += 2)
                        combat_exhaust(m4_point(&cm, v3(bx, by, sd * 0.9f)), back, k, (f32)now + sd * 0.37f);
                }
            }
            if (G.heli == 1) heli_draw(&g_heli_m, &cm, G.rotor);
        } else if (cmb.dead_t > 0) {
            actor_draw_tilted(&G.hero, 1.5707963f, 0.8f); /* knocked out */
        } else if (G.fling_t > 0 && !G.hero.on_ground) {
            actor_draw_tilted(&G.hero, (1.6f - G.fling_t) * 9.0f, 0.8f); /* 17-12: thrown by Basil-Brine - tumbling head over heels */
        } else {
            taco_pose(&G.hero);
            fish_pose(&G.hero);
            burger_pose(&G.hero); /* (16-12: as wide as the burgers made him, the arm up while he eats) */
            const char *capf = TESTENV("BRW_CAPHERO"); /* 20-12 (test): Redbeard's triangles to a file (the gold statue) */
            if (capf && frame_no == 100) r_capture(capf);
            statue_capture_begin(&ctx);
            actor_draw(&G.hero);
            statue_capture_end();
            if (capf && frame_no == 100) r_capture(NULL); /* (just back he cannot be hurt for SPAWN_SAFE s - unseen: 16-12, the player dropped the gold blinking) */
            burger_draw(&G.hero);
        }
        cmb.fx_at = G.in_car ? G.car.pos : G.hero.pos; /* power-up effects follow him into the car (and out again) */
        cmb.fx_sc = G.in_car ? 2.4f * (G.car.scale > 1.0f ? G.car.scale : 1.0f) : 1.0f;
        combat_draw(&cmb, &G.hero, !G.in_car && have_hero && !G.swimming && G.hero.swim < 0.05f && !turret_manned() && !toilet_active() && !gym_active(), &peds, (f32)now);
        if (!G.in_car && have_hero && !G.swimming && !toilet_active() && !gym_active()) jetpack_draw(&ctx);
        noob_draw(&ctx);
        gunn_draw(&ctx); /* 22-12: Ben Gunn's cheese in the air, the puddles */
        if (G.ice_t > 0) { /* frozen: the block melts away at the end */
            f32 k = MIN(1.0f, G.ice_t / 0.35f);
            if (G.in_car) { Mat4 m = car_matrix(&G.car); combat_ice_car(&m, k); }
            else combat_ice_man(G.hero.pos, k);
        }
        brine_draw(&ctx); /* 17-12: Basil-Brine's fire ring */
        carbuild_door_draw(w, g_gdoor);
        signboard_draw(w, eye, (f32)now, have_hero && !G.in_car && !signboard_is_open()); /* round 71: the sign in front of the base (+ the yellow arrow) */
        designer_draw3d(&peds, eye, v3_norm(v3_sub(target, eye)), dt); /* round 62: the soldier being designed */
        math_draw3d(have_hero ? &G.hero : NULL, eye, v3_norm(v3_sub(target, eye)), math_is_safe() ? real_dt : dt); /* 16-12: glad / cross Redbeard by the sums */
        gym_draw3d(w, have_hero ? &G.hero : NULL); /* 18-12: the barbell */
        toilet_draw3d(w, have_hero ? &G.hero : NULL); /* 16-12: the stream, the splashes, the tap, the cloud */
        if (have_hero && !G.in_car && !cmb.dead_t) toilet_mirror_draw(&ctx, &G.hero, eye, dt); /* 19-12 (3): the big mirror (last: it draws in front) */
        PMARK(4);
        carvis_glass_draw(); /* 29-12: the cars' windscreens */
        tornado_draw(&ctx); /* (see-through) */
        shopping_draw_air(&ctx);
        weather_draw(eye); /* 22-12: the rain (tinted with the rest) */
        { /* the light of the time of day (round 73: slow time tints it a cool blue) */
            u32 tint = day.tint;
            if (G.slow_k < 0.999f) {
                f32 k = (1.0f - G.slow_k) / (1.0f - SLOW_K);
                static const int cool[3] = {0xb4, 0xc8, 0xff};
                int r = (int)(((tint >> 16) & 255) * (1.0f - k * (1.0f - cool[0] / 255.0f)));
                int gg = (int)(((tint >> 8) & 255) * (1.0f - k * (1.0f - cool[1] / 255.0f)));
                int b = (int)((tint & 255) * (1.0f - k * (1.0f - cool[2] / 255.0f)));
                tint = (u32)(r << 16 | gg << 8 | b);
            }
            tint = shadow_tint(tint); /* 16-12: Shadow Redbeard is out there - it goes dark */
            if (tint != 0xffffff) r_tint_screen(tint);
        }
        shadow_wall_draw(&ctx); /* Shadow Redbeard's wall of fire (after the tint: it lights up in his dark) */
        paintsign_draw(w, eye); /* 18-12: the picture on the big sign over the street (22-12: after the tint - lit at night) */
        if (ugk > 0.05f) { /* the space base: strong green lights under the ceiling and on the base, green pools on the floor */
            for (int k = 0; k < 16; k++) {
                f32 an = 6.2831853f * (f32)(k * 3) / 48.0f, r = w->ug_r - 20.0f;
                Vec3 lp = v3(w->ug_c.x + cosf(an) * r, w->ug_c.y + 28.6f, w->ug_c.z + sinf(an) * r);
                atmos_pool_green(v3(lp.x, w->ug_c.y, lp.z), 16.0f * ugk);
                atmos_glow_green(lp, 4.5f * ugk);
            }
            atmos_glow_green(v3_add(w->ug_c, v3(0, 22.0f, 0)), 9.0f * ugk); /* over the command centre's green dome */
        }
        radiost_lights(w, eye, day.night, now);
        ambulance_glow(&ctx);
        police_lamps(&ctx);
        traffic_blue_lamps(&traffic, eye, (f32)now);
        if (G.in_car && !G.heli && G.burn_t <= 0 && carvis_get(G.vis)) { /* his own (one he built with lamps on, too) */
            Mat4 m = car_matrix(&G.car);
            blue_lamps(carvis_get(G.vis), &m, (f32)now);
        }
        if (day.night > 0.02f) { /* lamps, windows of light on the ground, headlights */
            Vec3 vd = v3_norm(v3_sub(target, eye));
            for (int i = 0; i < w->nlamps; i++) {
                if (w->lamp_brk[i] > 0 && w->inst[w->brk[w->lamp_brk[i] - 1].inst].hidden) continue; /* smashed: no light */
                Vec3 d = v3_sub(w->lamps[i], eye);
                f32 dd = v3_dot(d, d);
                if (dd > 260.0f * 260.0f || (dd > 900.0f && v3_dot(d, vd) < 0)) continue;
                if (!frustum_sphere(&cvp, v3_sub(w->lamps[i], v3(0, 6.3f, 0)), 14.0f)) continue; /* (22-12: 2 draw calls each - not off the screen) */
                atmos_pool(v3_sub(w->lamps[i], v3(0, 12.6f, 0)), 10.0f * day.night);
                atmos_glow(w->lamps[i], 3.2f * day.night, day.night);
            }
            if (w->bill_on) /* 16-12: the billboard's lamps */
                for (int i = 0; i < 6; i++) atmos_glow(w->bill_lamp[i], 2.0f * day.night, day.night);
            for (int i = 0; i < w->nflamp; i++) { /* 22-12: the lamp over every shop's door, its light on the pavement */
                Vec3 d = v3_sub(w->flamp[i], eye);
                if (v3_dot(d, d) > 260.0f * 260.0f || !frustum_sphere(&cvp, w->flamp_pool[i], 12.0f)) continue;
                atmos_pool(w->flamp_pool[i], 9.0f * day.night);
                atmos_glow(w->flamp[i], 2.4f * day.night, day.night);
            }
            statue_lights(&ctx, day.night); /* 22-12: floodlights on the gold statue */
            atmos_moonpath(eye, &day, w->sea_level, day.night * (1.0f - g_atmos_cloud) * outdoors); /* 22-12: the moon on the sea */
            Vec3 cars[64];
            f32 yaws[64];
            int nc = 0;
            if (G.in_car) { cars[nc] = G.car.pos; yaws[nc++] = G.car.yaw; }
            for (int k = 0; k < traffic.n && nc < 64; k++)
                if (traffic.cars[k].active) { cars[nc] = traffic.cars[k].pos; yaws[nc++] = atan2f(-traffic.cars[k].fwd.z, traffic.cars[k].fwd.x); }
            /* 14-12: car lights only come on when it has got properly dark (night 0.35 -> full at 0.65), not at the first dusk */
            f32 hk = CLAMP((day.night - 0.35f) / 0.3f, 0.0f, 1.0f);
            for (int k = 0; k < nc && hk > 0; k++) {
                Vec3 d = v3_sub(cars[k], eye);
                if (v3_dot(d, d) > 200.0f * 200.0f) continue;
                Vec3 f = v3(cosf(yaws[k]), 0, -sinf(yaws[k])), s = v3(-f.z, 0, f.x);
                if (!(k == 0 && G.in_car) && !frustum_sphere(&cvp, v3_add(cars[k], v3_scale(f, 6.0f)), 15.0f)) continue; /* (22-12: 3 calls each) */
                for (int sd = -1; sd <= 1; sd += 2)
                    atmos_glow(v3_add(cars[k], v3_add(v3_add(v3_scale(f, 5.0f), v3_scale(s, sd * 2.2f)), v3(0, 2.6f, 0))), 1.4f * hk, 1);
                if (k == 0 && G.in_car && !G.heli) atmos_beam(w, cars[k], f, hk); /* his own car: one long cone of light on the ground,
                                                                                    * wider and fainter further out (atmos.c) */
                else atmos_pool(v3_add(cars[k], v3_scale(f, 12.0f)), 7.0f * hk);
            }
        }
        builds_draw(&ctx, dt);
        boostpad_draw(&ctx); /* 19-12 */
        turret_draw(&ctx);
        trophies_draw(&ctx, dt);
        dragon_draw(&ctx);
        kaiju_draw(&ctx);
        statue_draw(&ctx); /* 20-12: the gold statue */
        ship_draw(&ctx);
        volcano_draw(&ctx);
        party_draw(&ctx);
        spacebase_draw(&ctx);
        portal_draw(&ctx);
        dungeon_draw(&ctx);
        mine_draw(&ctx);
        crusher_draw(&ctx);
        iceplanet_draw_snow(&ctx, stk); /* round 55c: the snow storm's flakes */
        iceplanet_sound(&ctx, stk);
        iceplanet_draw_btbase(&ctx); /* round 59: the Blacktron base's shields */
        iceplanet_draw_dome(&ctx); /* (round 54: see-through - last) */
        basefence_draw(&ctx); /* 18-12: the base's see-through fence (no depth writes) */
        kindergarten_draw(&ctx); /* 19-12: the kindergarten's glass front (no depth writes) */
        world_draw_faded(); /* 18-12: what the title's drone flies through, see-through */
        carbuild_draw3d(eye, v3_norm(v3_sub(target, eye)), 1.05f + 0.28f * g_fovk, (f32)sw / (f32)(sh ? sh : 1), dt); /* round 70: the car
                                                                * builder - last, over everything (not darkened at night) */
        dj_draw(&ctx); /* round 74b: the club's lights (after the tint) */
        billboard_draw(w, eye, (f32)now, 0); /* 16-12: lit at night */
        if (world_dungeon(w, eye)) /* 16-12: the dungeon's torches */
            for (int i = 0; i < w->ndun_torch; i++) atmos_oglow(w->dun_torch[i], 2.6f, 0.9f, 120.0f);
        shadow_glow(&ctx); /* 16-12: his red glow */
        shadow_beam(&ctx); /* 17-12: a tall red beam up through him (seen from far, fades out near) */
        brine_glow(&ctx); /* 17-12: Basil-Brine's eyes, his fire ring's glow, his purple beam */
        zombie_glow(&ctx);
        rescue_glow(&ctx);
        kaiju_glow(&ctx);
        mutant_glow(&ctx); /* 19-12: the mutant's green glow */
        taximode_draw(&ctx);
        race_draw(&ctx); /* 20-12: the racers, the gates, the medals */
        statue_glow(&ctx);
        chief_glow(&ctx); /* 19-12: the chief's yellow glow, beam and lightning */
        army_glow(&ctx); /* 16-12: the army's king glows gold */
        atmos_oglow_flush(); /* round 58f: the orange glows (dome, antennas, chainsaws) - after the tint, through the storm */
        for (int i = MAX_STREET; i < MAX_PEDS; i++) { /* arrows over the sellers */
            const Ped *pd = &peds.p[i];
            if (!pd->active || !pd->post || pd->state != PED_WALK || pd->hostile || world_planet_hides(w, eye, pd->a.pos)) continue;
            int role = w->posts[pd->post - 1].role;
            if (role == POST_VENDOR || role == POST_SHOPKEEPER || role == POST_MERCHANT || role == POST_SMITH || role == POST_OCTAN || role == POST_PAINTER || role == POST_ICEMERCH || role == POST_RECRUITER || role == POST_TAILOR || role == POST_CARBUILDER || role == POST_CLOCKMAKER || role == POST_WINDMAN || role == POST_PLATER || role == POST_ARTPAINTER) combat_marker(pd->a.pos, (f32)now);
        }

        PMARK(5);
        if (frame_no >= 10) prof_3d += plat_time() - prof_mark;
        prof_mark = plat_time();
        /* HUD */
        if (title_on()) { /* 18-12: the title screen instead of the HUD */
#ifdef __3DS__
            f32 tsc = 1.5f, tbig = 0.5f;
#else
            f32 tsc = (f32)MAX(2, sh / 240), tbig = 1.0f;
#endif
            r_begin_2d(sw, sh);
            title_draw(sw, sh, tsc, tbig);
            r_end_2d();
        } else if (!check_on) { /* (not on the world check's photos) */
            char buf[96];
#ifdef __3DS__
            f32 sc = 1.5f; /* (the 3DS's small screen: 2 overlapped - text and boxes ran into each other) */
            f32 big = 0.5f; /* the big banners / HURRA / PAUSE: half size on the 3DS (they filled the screen) */
#else
            f32 sc = (f32)MAX(2, sh / 240);
            f32 big = 1.0f;
#endif
            r_begin_2d(sw, sh);
            { /* round 69: speed streaks ("motion blur") over the nitro speed; 19-12: and on a boost pad */
                f32 st = G.in_car && NITRO_ON ? CLAMP((fabsf(G.car.speed) - NITRO_STREAK_FROM) / 120.0f, 0.0f, 1.0f) : 0.0f;
                if (G.in_car && !G.heli) st = MAX(st, 0.85f * (boostpad_player_mul() - 1.0f) / 0.7f);
                if (st > 0.0f) nitro_streaks(sw, sh, st, (u32)frame_no);
            }
            { /* the name of the place (the last zone that fits wins) */
                const char *zn = "PIRATE ISLAND";
                for (int i = 0; i < w->nzones; i++)
                    if (fabsf(me.x - w->zones[i].center.x) < w->zones[i].half &&
                        fabsf(me.z - w->zones[i].center.z) < w->zones[i].half)
                        zn = w->zones[i].name;
                if (w->planet_m && me.y > w->planet_c.y - 40.0f) zn = "ICE PLANET"; /* (round 51: up in the sky) */
                if (world_mine(w, me)) zn = "THE MINE";
                else if (world_dungeon(w, me)) zn = "THE TEMPLE"; /* 16-12 (19-12: the Egyptian temple) */
                snprintf(buf, sizeof buf, "%s", zn);
            }
            /* 22-12: a menu up (shop, sums, builders, signs, DJ): no other HUD over it - each menu shows the gold itself */
            const int menu_up = cmb.shop_open || designer_is_open() || carbuild_is_open() || signboard_is_open() || paintsign_is_open() || dj_is_open() || math_is_open();
            if (!menu_up) font_draw_shadow(buf, 8 * sc, 6 * sc, sc, 0xffffffff);
            /* (round 50: no speedometer any more - the player found it useless) */
            const char *hint = NULL;
            if (!G.in_car && have_hero && !designer_is_open()) {
                /* 22-12: reuse each proximity result only when its hint is reached. */
                int near_hint;
                const char *safe_text;
                if (seller >= 0 && !cmb.shop_open && peds.p[seller].post && w->posts[peds.p[seller].post - 1].role == POST_PLATER) {
                    snprintf(buf, sizeof buf, T("[CAR] PRESS {X}: NEW NUMBER PLATE (%d GOLD)"), PLATE_PRICE); /* 16-12 */
                    hint = buf;
                }
                else if (seller >= 0 && !cmb.shop_open && peds.p[seller].post && w->posts[peds.p[seller].post - 1].role == POST_ARTPAINTER) {
                    snprintf(buf, sizeof buf, T("[CAR][PAINT] PRESS {X}: DRAW THE CAR'S PAINT (%d GOLD)"), PAINT_PRICE);
                    hint = buf;
                }
                else if (seller >= 0 && !cmb.shop_open)
                    hint = "[GOLD] PRESS {X} TO SHOP";
                else if (peds_shop_shut(&peds, w, G.hero.pos))
                    hint = "[ZOMBIE][X] THE SHOP IS SHUT: THE SELLER IS A ZOMBIE";
                else if (taco_near(w, G.hero.pos))
                    hint = "[TACO][FIRE] PRESS {X}: EAT A SPICY TACO (FREE)";
                else if (fish_near(w, G.hero.pos))
                    hint = "[FISH] PRESS {X}: EAT A ROTTEN FISH (FREE)";
                else if (trophies_near_cage(w, G.hero.pos) >= 0)
                    hint = "[PIRATE] PRESS {X} TO FREE THE PIRATE";
                else if ((safe_text = safe_hint(&ctx)))
                    hint = safe_text; /* 22-12: a money safe */
                else if ((near_hint = gym_near(w, G.hero.pos)) >= 0) /* 18-12: PIRATFITNESS */
                    hint = near_hint == GYM_LIFT ? "[FIST] PRESS {X}: LIFT THE BARBELL" : "[LEGS] PRESS {X}: RUN ON THE TREADMILL";
                else if ((near_hint = toilet_near(w, G.hero.pos)) >= 0) { /* 16-12: the public toilet */
                    int k = near_hint;
                    hint = k == WC_SINK ? "[SINK] PRESS {X}: WASH HANDS" : k == WC_TOILET ? "[TOILET] PRESS {X}: USE THE TOILET" : k == WC_GRAVE ? "[URINAL] PRESS {X}: PEE ON THE GRAVE" : "[URINAL] PRESS {X}: PEE";
                }
                else if (math_near(w, G.hero.pos))
                    hint = "[STAR] PRESS {X}: DO SUMS AND GET GOLD";
                else if (paintsign_near(w, G.hero.pos))
                    hint = "[PAINT] PRESS {X} TO DRAW ON THE BIG SIGN";
                else if ((near_hint = signboard_near(w, G.hero.pos)))
                    hint = near_hint == 2 ? "[BUILD] PRESS {X} TO WRITE ON THE GIANT SIGN" : "[BUILD] PRESS {X} TO WRITE ON THE SIGN";
                else if (!dj_is_open() && dj_near(w, G.hero.pos))
                    hint = "[STAR] PRESS {X} TO BE THE DJ";
                else if (giga_near(w, G.hero.pos) && !giga_active()) { /* 16-12: the witch's green soup */
                    snprintf(buf, sizeof buf, T("[WITCH] PRESS {X}: DRINK GREEN SOUP (%d GOLD)"), GIGA_PRICE);
                    hint = buf;
                }
                else if (crusher_near(&ctx)) hint = T("[CAR][GOLD] PRESS {X}: SCRAP THE CAR"); /* 21-12 */
                else if (armor_near(w, G.hero.pos)) { /* 16-12: the armour smith */
                    snprintf(buf, sizeof buf, T("[ARMOR] PRESS {X}: BUY ARMOUR (%d GOLD)"), ARMOR_PRICE);
                    hint = buf;
                }
                else if (burger_near(w, G.hero.pos)) { /* 16-12: MC PIRAT */
                    snprintf(buf, sizeof buf, burger_near(w, G.hero.pos) == 2 ? T("[CONE] PRESS {X}: BUY AN ICE CREAM (%d GOLD)") : T("[BURGER] PRESS {X}: BUY A BURGER (%d GOLD)"), BURGER_PRICE);
                    hint = buf;
                }
                else if ((near_hint = combat_gunshop_near(w, G.hero.pos)) >= 0) { /* 16-12: the gun shop */
                    int gi = near_hint;
                    if (combat_gunshop_have(&cmb, w, gi)) snprintf(buf, sizeof buf, T("%s [OK] YOU ALREADY HAVE IT"), lang_tr(combat_wpn_name(w->gshop_wpn[gi])));
                    else snprintf(buf, sizeof buf, T("%s [GOLD] PRESS {X}: BUY (%d GOLD)"), lang_tr(combat_wpn_name(w->gshop_wpn[gi])), w->gshop_price[gi]);
                    hint = buf;
                }
                else if (dungeon_jt_near(&ctx)) { /* 19-12 */
                    snprintf(buf, sizeof buf, T("[FIST][GOLD] PRESS {X}: JOHNNY THUNDER HELPS YOU (%d GOLD)"), JT_PRICE);
                    hint = buf;
                }
                else if ((near_hint = bank_near(w, G.hero.pos)) >= 0) { /* 19-12: Rødskæg Bank (green: in, red: out) */
                    if (near_hint == 0) snprintf(buf, sizeof buf, T("[GOLD][DOWN][CHEST] PRESS {X}: PUT IN %d GOLD (IN THE BANK: %d)"), cmb.gold, bank_balance());
                    else snprintf(buf, sizeof buf, T("[CHEST][UP][GOLD] PRESS {X}: TAKE OUT %d GOLD (IN THE BANK: %d)"), bank_balance(), bank_balance());
                    hint = buf;
                }
                else if (basefence_near_hole(&ctx) >= 0) { /* 18-12 */
                    snprintf(buf, sizeof buf, T("[SHIELD][GOLD] PRESS {X}: REBUILD THE FENCE (%d GOLD)"), FENCE_FIX_PRICE);
                    hint = buf;
                }
                else if ((near_hint = builds_near(w, G.hero.pos)) >= 0) {
                    const __typeof__(w->builds[0]) *b = &w->builds[near_hint];
                    if (b->type == BUILD_DRAGON) snprintf(buf, sizeof buf, T("[DRAGON][GOLD] PRESS {X}: BUY THE DRAGON (%d GOLD)"), b->cost);
                    else if (b->type == BUILD_SHIP) snprintf(buf, sizeof buf, T("[HELI][GOLD] PRESS {X}: BUY THE SPACESHIP (%d GOLD)"), b->cost);
                    else if (b->type == BUILD_RADIOHOST) snprintf(buf, sizeof buf, T("[RADIO][PIRATE][GOLD] PRESS {X}: BUY A PIRATE HOST (%d GOLD)"), b->cost);
                    else if (b->type == BUILD_FENCE) snprintf(buf, sizeof buf, T("[SHIELD][GOLD] PRESS {X}: BUY A FENCE AROUND THE FORT (%d GOLD)"), b->cost);
                    else snprintf(buf, sizeof buf, T("[BUILD][GOLD] PRESS {X}: BUILD %s (%d GOLD)"), lang_tr(builds_name(b->type)), b->cost);
                    hint = buf;
                }
                else if ((near_hint = nearest_parked(G.hero.pos, ENTER_RANGE)) >= 0)
                    hint = G.parked[near_hint].locked ? "[LOCK][CAR] PRESS {X}: UNLOCK THE CAR" : "[CAR] PRESS {X} TO GET IN";
                else if (traffic.n && traffic_nearest(&traffic, G.hero.pos, ENTER_RANGE) >= 0)
                    hint = "[FIST][CAR] PRESS {X} TO STEAL THE CAR";
                else if (police_take(G.hero.pos, ENTER_RANGE, NULL))
                    hint = "[POLICE][CAR] PRESS {X} TO STEAL THE POLICE CAR";
            } else if (have_hero && G.heli && !G.car.on_ground) {
#ifdef __3DS__
                hint = G.heli == 2 ? "[UP] {A}   [DOWN] {HB}   [FIRE] {TAUNT}: FIRE BOMB"
                                    : G.heli == 3 ? "[UP] {A}   [DOWN] {HB}   [LASER] {TAUNT}: LASER"
#else
                hint = G.heli == 2 ? "[UP] {A}   [DOWN] {HB}   [FIRE] {FIRE}: FIRE BOMB"
                                    : G.heli == 3 ? "[UP] {A}   [DOWN] {HB}   [LASER] {FIRE}: LASER"
#endif
                                    : "[UP] {A}   [DOWN] {HB}   ([HELI] LAND TO GET OUT)";
            } else if (have_hero && fabsf(G.car.speed) < 3.0f) {
                /* 22-12: on the crusher's plate {X} scraps the car (this hint sat in the on-foot chain and never showed) */
                hint = !G.heli && crusher_plate(w, G.car.pos) ? T("[CAR][GOLD] PRESS {X}: SCRAP THE CAR") : "[CAR] PRESS {X} TO GET OUT";
            }
            { const char *rh = race_hint(&ctx); if (rh) hint = rh; else if (race_running()) hint = NULL; } { const char *ah = gunn_hint(&ctx); if (ah) hint = ah; } { const char *sh = statue_hint(&ctx); if (sh) hint = sh; } /* 20-12: the race's flag */
            if (hint && !menu_up) { /* (round 69: not under a menu) */
                char kt[160];
                key_text(kt, sizeof kt, hint);
                icon_text_draw(kt, (sw - icon_text_width(kt, sc)) * 0.5f, sh * 0.75f, sc, 0xffffffff);
            }
            if (TESTENV("BRW_CLOCK")) { /* the clock (debug)*/
                int mins = (int)(day.tod * 24 * 60);
                snprintf(buf, sizeof buf, T("%02d:%02d"), mins / 60, mins % 60);
                font_draw_shadow(buf, 8 * sc, 18 * sc, sc, day.night > 0.5f ? 0x9ab0ffff : 0xffffffff);
            }
            if (have_hero && (!menu_up || cmb.shop_open)) combat_hud(&cmb, sw, sh, sc, !G.in_car); /* (a shop: only its gold + the menu) */
            if (!menu_up && !G.help) shadow_hud(&ctx, sw, sh, sc), brine_hud(&ctx, sw, sh, sc), chief_hud(&ctx, sw, sh, sc), mutant_hud(&ctx, sw, sh, sc), kaiju_hud(&ctx, sw, sh, sc), army_hud(&ctx, sw, sh, sc), military_hud(&ctx, sw, sh, sc), dungeon_hud(&ctx, sw, sh, sc), mine_hud(&ctx, sw, sh, sc), crusher_hud(&ctx, sw, sh, sc), bossarrow_hud(&ctx, sw, sh, sc), race_hud(&ctx, sw, sh, sc), taximode_hud(&ctx, sw, sh, sc), governor_hud(&ctx, sw, sh, sc);
            designer_hud(&peds, sw, sh, sc, cmb.gold);
            carbuild_hud(sw, sh, sc, cmb.gold);
            signboard_hud(sw, sh, sc);
            paintsign_hud(sw, sh, sc);
            math_hud(sw, sh, sc, cmb.gold);
            dj_hud(sw, sh, sc, cmb.gold);
            if (have_hero && !G.in_car) toilet_hud(&G.hero, &vp, sw, sh); /* 16-12: the censor block */
            gym_hud(sw, sh, sc); /* 18-12: PIRATFITNESS - the arrows */
            gym_pow_hud(sw, sh, sc); /* (the POW! of a big-arm punch) */
            if (have_hero && !gym_active() && !menu_up)
                gym_status(sw - 70 * sc - 8 * sc, (G.in_car ? 50 : 39) * sc + (cmb.armor > 0 ? 11 * sc : 0), sc); /* (the strength bars under the gold) */
            turret_hud(sw, sh, sc, &vp);
            for (int i = 0; have_hero && !menu_up && i < MAX_PEDS; i++) { /* health bars over the people close to him */
                Ped *pd = &peds.p[i];
                if (!pd->active || pd->state == PED_DEAD || pd->hp <= 0) { if (pd->active) pd->hp0 = 0; continue; }
                if (pd->hp > pd->hp0) pd->hp0 = pd->hp;
                if (pd->seated && G.in_car) continue; /* (his own passenger) */
                if (pd->nursery) continue; /* (19-12: no health bars in the kindergarten - the children, the pedagogue) */
                if (pd->guide && race_running()) continue; /* (20-12: the racers on the podium) */
                Vec3 hp_at = v3_add(pd->a.pos, v3(0, 5.7f * (pd->a.draw_scale > 0 ? pd->a.draw_scale : 1.0f), 0)), dd = v3_sub(hp_at, G.hero.pos);
                f32 d2 = v3_dot(dd, dd);
                f32 hpr = pd->mob ? 80.0f : HPBAR_R, hbs = pd->mob ? (pd->big ? 2.4f : 1.7f) : 1.0f; /* 19-12: the dungeon's enemies - seen from
                                                                                    * across the room, bigger: every hit shows */
                if (giga_active() && (pd->shadow || pd->army)) hpr = giga_far(hpr), hbs = 2.6f; /* (he hits them from high above: over the boss too) */
                if (d2 > hpr * hpr) continue;
                const f32 *m = vp.m;
                f32 cx = m[0] * hp_at.x + m[4] * hp_at.y + m[8] * hp_at.z + m[12], cy = m[1] * hp_at.x + m[5] * hp_at.y + m[9] * hp_at.z + m[13];
                f32 cw = m[3] * hp_at.x + m[7] * hp_at.y + m[11] * hp_at.z + m[15];
                if (cw < 0.5f) continue;
                f32 fade = CLAMP((hpr - sqrtf(d2)) / 5.0f, 0.0f, 1.0f), k = CLAMP((f32)pd->hp / (f32)pd->hp0, 0.0f, 1.0f);
                f32 bw = 20 * sc * hbs, bh = 3 * sc * hbs, x = (cx / cw * 0.5f + 0.5f) * sw - bw * 0.5f, y = (0.5f - cy / cw * 0.5f) * sh;
                u32 al = (u32)(fade * 220.0f);
                u32 col = peds_loyal(&peds, i) ? 0x40a0ff00 : k > 0.6f ? 0x40e040 << 8 : k > 0.3f ? 0xffc02000 : 0xff302000;
                r_quad2d(x - sc, y - sc, bw + 2 * sc, bh + 2 * sc, 0, 0, 0, 0, 0, (al * 2 / 3));
                r_quad2d(x, y, bw * k, bh, 0, 0, 0, 0, 0, col | al);
            }
            if (in.pressed & BTN_HELP) G.help ^= 1;
            if (TESTENV("BRW_HELP") && frame_no == 2) G.help = 1; /* test */
            if (G.help) { /* F1: the keys */
                static const char *keys[][2] = { /* button (placeholder, see keys.h) - what it does */
                    {"{HELP}", "CONTROLS  (CLOSES)"},
                    {"{MOVE}", "WALK / STEER THE CAR"},
                    {"{GAS}", "CAR: ACCELERATE"},
                    {"{REV}", "CAR: BRAKE / REVERSE"},
                    {"{HB}", "CAR: HANDBRAKE  (HELICOPTER: DOWN)"},
                    {"{CAM}", "LOOK AROUND (CAMERA)"},
                    {"{B}", "RUN"},
                    {"{A}", "JUMP (ALSO OUT OF THE WATER)"},
                    {"{X}", "GET IN/OUT, OPEN SAFE, SHOP, BUILD"},
                    {"{FIRE}", "SHOOT / PUNCH / STAB"},
                    {"{WPN}", "SWITCH WEAPON"},
                    {"{R}", "GRAB AND THROW  (IN A CAR: NEXT SONG)"},
                    {"{TAUNT}", "TAUNT"},
                    {"{PU}", "SWITCH POWER-UP"},
                    {"{UPDOWN} + {X}", "PICK IN THE SHOP"},
                    {"{Y}", "CLOSE THE SHOP"},
                    {"{PAUSE}", "PAUSE  (AND QUIT)"},
                    {"{START}", "START OVER"},
                                    };
                int n = (int)(sizeof keys / sizeof keys[0]), rows = 0;
                char lines[20][160], desc[20][64]; /* two columns, measured (Æ/Ø/Å are 2 bytes: no printf padding) */
                for (int i = 0; i < n && rows < 20; i++) {
                    char k[160];
                    key_text(k, sizeof k, keys[i][0]);
                    if (!strcmp(k, "-") && i) continue; /* this controller has no such button */
                    if (i == 0) snprintf(lines[rows], 160, strcmp(k, "-") ? T("CONTROLS  (%s CLOSES)") : "CONTROLS", k), desc[rows++][0] = 0;
                    else snprintf(lines[rows], 160, "%s", k), snprintf(desc[rows++], 64, "%s", keys[i][1]);
                }
                if (plat_ctrl() == CTRL_KEYBOARD && rows < 20) snprintf(lines[rows], 160, "ALT+ENTER"), snprintf(desc[rows++], 64, "FULL SCREEN");
                f32 kw = 0, dw = 0;
                for (int i = 1; i < rows; i++) {
                    kw = MAX(kw, font_width(lines[i], 1.0f));
                    dw = MAX(dw, font_width(desc[i], 1.0f));
                }
                /* 14-12: measured at scale 1, then the biggest scale that fits the screen (3DS 400x240 at HUD scale 1.5 ran far off
                 * the edges) - a whole number when it can be (the pixel font stays sharp) */
                f32 w1 = MAX(kw + 10 + dw, font_width(lines[0], 1.0f)) + 12, h1 = rows * 11.0f + 8;
                f32 want = MAX(sc, 1.0f), hs = MIN(want, MIN(sw * 0.96f / w1, sh * 0.92f / h1)); /* (Wii: at least 1 - its HUD scale was tiny) */
                if (hs < want && hs >= 1.0f) hs = floorf(hs);
                kw *= hs, dw *= hs;
                f32 lh = 11 * hs, gap = 10 * hs, bw = MAX(kw + gap + dw, font_width(lines[0], hs)), bx = (sw - bw) * 0.5f;
                f32 by = MIN(sh * 0.12f, (sh - rows * lh) * 0.5f);
                r_quad2d(bx - 6 * hs, by - 4 * hs, bw + 12 * hs, rows * lh + 8 * hs, 0, 0, 0, 0, 0, 0x000000d0);
                for (int i = 0; i < rows; i++) {
                    font_draw_shadow(lines[i], bx, by + i * lh, hs, i ? 0xffffffff : 0xF2CD37ff);
                    if (desc[i][0]) font_draw_shadow(desc[i], bx + kw + gap, by + i * lh, hs, 0xffffffff);
                }
            } else if (frame_no < 600 || (frame_no & 1023) < 300) {
                if (key_name("HELP")[0] && !menu_up) { /* only where there is a help button */
                    char t[160];
                    key_text(t, sizeof t, "{HELP}: CONTROLS");
                    font_draw_shadow(t, sw - font_width(t, sc * 0.8f) - 8 * sc, sh - 12 * sc, sc * 0.8f, 0xc0c0c0ff);
                }
            }
            if (r_debug_mode(-1)) { /* round 62 (3DS): the render test mode, always on the screen (it shows in videos) */
                char t[64];
                snprintf(t, sizeof t, "TEST %d: %s", r_debug_mode(-1), r_debug_name(r_debug_mode(-1)));
                font_draw_shadow(t, (sw - font_width(t, sc)) * 0.5f, sh - 22 * sc, sc, 0x40ff40ff);
            }
            if (plat_mem_note()[0]) font_draw_shadow(plat_mem_note(), 8 * sc, 18 * sc, sc, 0xff4040ff); /* Wii: memory missing */
#ifdef __3DS__
            if (g_pause_shot) { /* (round 62: to show glitches on a real 3DS) */
                static int nshot;
                char sp[64];
                snprintf(sp, sizeof sp, "sdmc:/3ds/brw/billede_%02d.tga", nshot++ % 100);
                r_screenshot(sp, sw, sh);
                LOG("screenshot: %s at %.0f %.0f %.0f", sp, me.x, me.y, me.z);
                /* 20-12: a little state dump with every photo (what the camera and he were doing - the sky-blue screen) */
                LOG("  dump: eye %.1f %.1f %.1f target %.1f %.1f %.1f k %.2f (NaN fixes %d) hero yaw %.2f vel %.1f %.1f %.1f scale %.2f, car %d heli %d, "
                    "power %d beat %.2f shake %.2f hp %.0f car_hp %.0f weapon %d, fog %.0f..%.0f", g_dbg_eye.x, g_dbg_eye.y, g_dbg_eye.z, g_dbg_target.x,
                    g_dbg_target.y, g_dbg_target.z, g_dbg_cam_k, g_dbg_bad, G.hero.yaw, G.hero.vel.x, G.hero.vel.y, G.hero.vel.z, G.hero.draw_scale,
                    G.in_car, G.heli, cmb.power, cmb.beat, cmb.shake, cmb.hp, cmb.car_hp, cmb.weapon, g_dbg_fog0, g_dbg_fog1);
            }
            if (G.paused && !g_pause_shot) { /* the pause screen: dark, PAUSE in the middle, what the buttons do */
#else
            if (G.paused) { /* the pause screen: dark, PAUSE in the middle, what the buttons do */
#endif
#ifdef BRW_GFX
                if (gfxmenu_open()) gfxmenu_draw(sw, sh, sc);
                else {
#else
                {
#endif
                r_quad2d(0, 0, (f32)sw, (f32)sh, 0, 0, 0, 0, 0, 0x00000090);
                font_draw_shadow("PAUSE", (sw - font_width("PAUSE", sc * 4 * big)) * 0.5f, sh * 0.32f, sc * 4 * big, 0xF2CD37ff);
                int wiimote = plat_ctrl() == CTRL_NUNCHUK || plat_ctrl() == CTRL_REMOTE; /* (HOME in the pause quits there) */
                const char *pl[5] = {wiimote ? "[OK] {A}: CONTINUE" : "[OK] {PAUSE}: CONTINUE", "[STAR] {X}: START OVER", "[X] {QUIT}: QUIT",
                                     "[STAR] L: SCREENSHOT TO THE SD CARD", "SELECT: CHANGE TEST"};
#ifdef __3DS__
                int npl = plat_getenv("BRW_C3D_TEST") ? 5 : 4; /* (the render test menu only with BRW_C3D_TEST in env.txt) */
#elif defined(BRW_GFX)
                int npl = 4;
                pl[3] = "[BRUSH] {HELP}: GRAPHICS";
#else
                int npl = 3;
#endif
                for (int k = 0; k < npl; k++) {
                    char t[160];
                    key_text(t, sizeof t, pl[k]);
                    icon_text_draw(t, (sw - icon_text_width(t, sc)) * 0.5f, sh * 0.32f + (36 + k * 14) * sc, sc, 0xffffffff);
                }
                }
            }
            if (raids_banner() && !menu_up) { /* a raid: big, yellow, flashing */
                const char *rb = raids_banner();
                u32 col = fmodf((f32)now * 3.0f, 1.0f) < 0.5f ? 0xF2CD37ff : 0xffe680ff;
                banner_fit(rb, (f32)sw, 46 * sc, sc * 2 * big, col);
            }
            if (police_banner() && !menu_up) { /* blue/white flashing "POLITI" for the first 20 s */
                u32 col = fmodf((f32)now * 3.0f, 1.0f) < 0.5f ? 0x5080ffff : 0xffffffff;
                banner_fit("[POLICE] POLICE!", (f32)sw, 22 * sc, sc * 2 * big, col);
            }
            if (X.hurra_t > 0) { /* HURRA! big, wobbling, fading out */
                X.hurra_t -= dt;
                f32 hs = sc * big * (5.0f + 0.4f * sinf((f32)now * 12.0f)), al = MIN(1.0f, X.hurra_t);
                const char *ht = "HOORAY!";
                u32 a8 = (u32)(al * 255.0f);
                font_draw_shadow(ht, (sw - font_width(ht, hs)) * 0.5f, sh * 0.32f, hs, 0xF2CD3700u | a8);
                icon_text_draw("[GOLD] +2 GOLD", (sw - icon_text_width("[GOLD] +2 GOLD", sc * 2 * big)) * 0.5f, sh * 0.32f + 9 * hs, sc * 2 * big, 0xffffff00u | a8);
            }
#ifdef BRW_GFX
            if (gfx_get(GFX_FPS)) {
                snprintf(buf, sizeof buf, "%.0f fps", gfx_fps());
                font_draw_shadow(buf, sw - font_width(buf, sc) - 6 * sc, sh - 24 * sc, sc, 0x80ff80ff);
            }
#endif
#ifdef BRW_DEV /* position readout for bug reports : only the local dev build (cmake -DBRW_DEV=ON) */
            snprintf(buf, sizeof buf, "X %d  Y %d  Z %d", (int)lrintf(me.x), (int)lrintf(me.y), (int)lrintf(me.z));
            if (!menu_up) font_draw_shadow(buf, 8 * sc, sh - 12 * sc, sc, 0xd0d0d0ff);
#endif
            r_end_2d();
#ifdef __3DS__
            g_pause_shot = 0;
#endif
        }
        RenderStats st = r_frame_end();

        if (frame_no >= 10) work_sum += plat_time() - wall, prof_hud += plat_time() - prof_mark;
        if (frame_no >= 10) {
            double ft_ = (plat_time() - wall) * 1000.0;
            s_fslow[ft_ < 18.0 ? 0 : ft_ < 34.0 ? 1 : 2]++;
#ifdef __3DS__
            extern double g_r_wait;
            double wk_ = ft_ - g_r_wait * 1000.0; /* (the work alone, without waiting for the GPU / the screen) */
            s_fslow[3 + (wk_ < 12.0 ? 0 : wk_ < 14.0 ? 1 : wk_ < 16.0 ? 2 : wk_ < 18.0 ? 3 : 4)]++;
#endif
        }
        if (TESTENV("BRW_LOGHITCH") && frame_no >= 10 && plat_time() - wall > 0.020) /* test: frames that took long (hitches) */
            LOG("hitch f%d: %.1f ms%s", frame_no, (plat_time() - wall) * 1000.0, plat_bg_busy() ? " (bg job running)" : "");
        if (autodrive && G.in_car && frame_no % (TESTENV("BRW_LOG_FAST") ? 10 : 60) == 0) /* test track log: x y z speed */
        {
            f32 th = 0;
            int rf = 0;
            world_terrain_ex(w, G.car.pos.x, G.car.pos.z, &th, NULL, &rf);
            LOG("auto %d: %.0f %.1f %.0f v %.0f (terrain %.1f roof %d)", frame_no, G.car.pos.x, G.car.pos.y, G.car.pos.z,
                G.car.speed, th, rf);
        }
        ++frame_no; /* (also in real play: the save file, camera shake and hints count frames) */
        if (check_now) r_screenshot(check_shot, sw, sh);
        if (g->shot && frame_no == g->shot_frame) {
            if (TESTENV("BRW_PLACECHECK")) worldcheck_dynamic_report();
            r_screenshot(g->shot, sw, sh);
            {
                f32 h0 = 0, h1 = 0, h2 = 0;
                Vec3 fw = G.in_car ? car_forward(&G.car) : v3(1, 0, 0);
                world_terrain(w, me.x, me.z, &h0, NULL);
                world_terrain(w, me.x + fw.x * 3, me.z + fw.z * 3, &h1, NULL);
                world_terrain(w, me.x + fw.x * 6, me.z + fw.z * 6, &h2, NULL);
                LOG("terrain under/ahead: %.1f %.1f %.1f (y %.1f)", h0, h1, h2, me.y);
            }
            if (traffic_overlaps(&traffic, 6.0f, NULL) > 3)
                for (int k = 0; k < traffic.n; k++)
                    LOG("  car %d lane %d ls %.2f dir %d speed %.1f pos %.0f %.1f %.0f wait %.1f", k, traffic.cars[k].on_lane,
                        traffic.cars[k].ls, traffic.cars[k].dir, traffic.cars[k].speed, traffic.cars[k].pos.x,
                        traffic.cars[k].pos.y, traffic.cars[k].pos.z, traffic.cars[k].waited);
            { int nw = 0; for (int k = 0; k < 8; k++) nw += cmb.wreck[k].t > 0;
              LOG("mercs: %d, ladder %d t %.2f car yaw %.2f", peds_mercs(&peds), G.hero.on_ladder, G.hero.ladder_t, G.car.yaw);
              for (int i = 0; i < MAX_PEDS; i++) if (peds.p[i].active && peds.p[i].merc) LOG("  merc %d riding %d yaw %.2f aim %.2f, %.0f from him", i, peds.p[i].riding, peds.p[i].a.yaw, peds.p[i].a.aim, v3_len(v3_sub(peds.p[i].a.pos, G.hero.pos)));
            { int sq = 0, hs = 0, pir = 0, bnd = 0, pc = 0, pch = 0; for (int i = 0; i < MAX_PEDS; i++) { const Ped *pd = &peds.p[i]; if (!pd->active) continue;
                sq += pd->squad != 0; hs += pd->squad && pd->hostile; pir += pd->post && w->posts[pd->post - 1].group == 12;
                bnd += pd->band != 0; pc += pd->pcop; pch += pd->pcop && pd->hostile; }
              LOG("gangs: %d basil (%d hostile), %d pirates, %d in a pirate band, %d police on the beat (%d after him)", sq, hs, pir, bnd, pc, pch); }
            { int ns = 0, np = 0; for (int i = 0; i < MAX_PEDS; i++) { const Ped *pd = &peds.p[i]; if (!pd->active || !pd->post) continue; np++;
                if (w->posts[pd->post - 1].role == POST_SEAT) { ns++; LOG("  sitting ped %d at %.1f %.1f %.1f sit %d state %d", i, pd->a.pos.x, pd->a.pos.y, pd->a.pos.z, pd->a.sit, pd->state); } }
              int seats = 0; for (int p = 0; p < w->nposts; p++) seats += w->posts[p].role == POST_SEAT;
              LOG("posts: %d of %d manned, %d seats (%d taken)", np, w->nposts, seats, ns); }
            LOG("combat: hp %.0f ammo %d pickups %d, peds hit %d killed %d, wrecks %d", cmb.hp, cmb.amm[WPN_PISTOL], cmb.npick, peds.hits, peds.kills, nw); }
        { int np = 0; for (int i = 0; i < MAX_PEDS; i++) np += peds.p[i].active && v3_len(v3_sub(peds.p[i].a.pos, me)) < 200.0f;
          LOG("peds: %d active within 200", np); }
            for (int i = 0; i < MAX_PEDS; i++)
                if (peds.p[i].active && peds.p[i].state == PED_DEAD)
                    LOG("  dead ped at %.0f %.1f %.0f", peds.p[i].a.pos.x, peds.p[i].a.pos.y, peds.p[i].a.pos.z);
            LOG("lamps: %d", w->nlamps);
            for (int i = 0; i < cmb.npu; i++) LOG("  power-up %d at %.0f %.1f %.0f", cmb.pu[i].type, cmb.pu[i].p.x, cmb.pu[i].p.y, cmb.pu[i].p.z);
            for (int i = 0; i < cmb.npick; i++) LOG("  pickup at %.0f %.1f %.0f", cmb.pick[i].pos.x, cmb.pick[i].pos.y, cmb.pick[i].pos.z);
            {
                int stopped = 0;
                for (int k = 0; k < traffic.n; k++) stopped += traffic.cars[k].active && fabsf(traffic.cars[k].speed) < 1.0f;
                LOG("traffic stopped: %d of %d", stopped, traffic.n);
                if (TESTENV("BRW_LOGTRAF"))
                    for (int k = 0; k < traffic.n; k++)
                        LOG("  car %d road %d ls %.0f v %.1f active %d at %.0f %.0f %.0f wait %.1f", k, traffic.cars[k].road, traffic.cars[k].ls, traffic.cars[k].speed,
                            traffic.cars[k].active, traffic.cars[k].pos.x, traffic.cars[k].pos.y, traffic.cars[k].pos.z, traffic.cars[k].waited);
                int cr = 0;
                for (int k = 0; k < traffic.n; k++) cr += traffic.cars[k].active && traffic.cars[k].model == traffic.cr_model;
                LOG("pirate racers: %d", cr);
            }
            LOG("traffic overlaps: %d (player %d)", traffic_overlaps(&traffic, 6.0f, NULL),
                traffic_overlaps(&traffic, 6.0f, &me) - traffic_overlaps(&traffic, 6.0f, NULL));
            LOG("%s: world %s, %s (%.1f %.1f %.1f), %u inst, %u draws, %u tris, cpu %.2f ms/frame", g->shot,
                "island", G.in_car ? "car" : "on foot", me.x, me.y, me.z, drawn,
                st.draw_calls, st.tris, work_sum / (g->shot_frame - 10) * 1000.0);
            LOG("frame time: update %.2f ms, 3D %.2f ms, HUD + rest %.2f ms", prof_upd / (g->shot_frame - 10) * 1000.0,
                prof_3d / (g->shot_frame - 10) * 1000.0, prof_hud / (g->shot_frame - 10) * 1000.0);
            { f32 k = 1000.0f / (g->shot_frame - 10);
              LOG("  3D: begin %.2f, sky+world %.2f, shadows+traffic %.2f, police..peds %.2f, figures..combat %.2f, rest %.2f ms",
                  prof_s[0] * k, prof_s[1] * k, prof_s[2] * k, prof_s[3] * k, prof_s[4] * k, prof_s[5] * k);
              LOG("  frames: %d under 18 ms, %d under 34 ms, %d longer; work alone (3DS): <12 %d, <14 %d, <16 %d, <18 %d, more %d", s_fslow[0], s_fslow[1], s_fslow[2],
                  s_fslow[3], s_fslow[4], s_fslow[5], s_fslow[6], s_fslow[7]);
              LOG("  update: traffic %.2f, peds %.2f, combat %.2f, police %.2f, party %.2f ms", prof_u[0] * k, prof_u[1] * k, prof_u[2] * k, prof_u[3] * k, prof_u[4] * k);
              LOG("  peds: %.1f far-off walker updates skipped, %.1f hidden in rooms a frame", (double)peds.lazy_skips / (double)MAX(1, frame_no), (double)peds.room_hidden / (double)MAX(1, frame_no));
              { extern double g_actor_upd_t; extern int g_actor_upd_n; LOG("  actor_update: %.2f ms, %.1f calls a frame (all frames)", g_actor_upd_t / frame_no * 1000.0, (double)g_actor_upd_n / frame_no); }
              k = 1.0f / (g->shot_frame - 10);
              LOG("  draws: sky+world %.0f, shadows+traffic %.0f, police..peds %.0f, figures..combat %.0f, rest %.0f", prof_d[1] * k, prof_d[2] * k, prof_d[3] * k, prof_d[4] * k, prof_d[5] * k); }
            in.quit = 1;
        }
        plat_swap();
        frames++;
        if (wall - fps_t >= 0.5) {
            snprintf(title, sizeof title, "Redbeard Racers | %s | %.0f fps | %u inst %u draws %u tris",
                     "island", frames / (wall - fps_t), (unsigned)drawn, (unsigned)st.draw_calls, (unsigned)st.tris);
            plat_set_title(title);
            frames = 0;
            fps_t = wall;
        }
    }
    { /* the save file once more on the way out (a car parked a moment ago) */
        static SaveData last_s;
        save_collect(w, &last_s);
        plat_bg_wait(); /* (a background read/write still going) */
        if (!save_same(&last_s, &saved)) save_write(&last_s);
        plat_bg_wait();
    }
    return 0;
}
