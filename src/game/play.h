/* State shared by the game modules (drive.c runs the frame; police, dragon, cannons, space base ... are modules
 * that get a Play with everything they may touch). */
#ifndef BRW_PLAY_H
#define BRW_PLAY_H

#include "../asset/model.h"
#include "../audio/audio.h"
#include "../audio/voicebank.h"
#include "../world/world.h"
#include "actor.h"
#include "car.h"
#include "combat.h"
#include "peds.h"
#include "traffic.h"

#define MAX_PARKED 48 /* (16 until round 37: with a full car park the newest - the painted ones - were dropped on loading) */

typedef struct { int vis; Vec3 pos; f32 yaw; int heli; int burning; int paint; int falling; int nitro; char plate[16]; int locked; } Parked; /* locked: somebody else's - a sum opens it, once (safe.c) */ /* plate: 16-12, its number plate (plate.c, UTF-8, "" = none) */ /* nitro: Octan's nitro turbo (round 69) */ /* falling: left in the air, sinks down */ /* paint: the paint shop's colour (carvis.h) */ /* heli: Octan helicopter conversion; burning: he got out of it on fire */

typedef struct PlayerState {
    Car car; /* the car the player drives (valid when in_car) */
    int vis; /* carvis index of the player's current car */
    Vec3 safe_pos, safe_fwd; /* last place on dry land (for falling into the sea) */
    Vec3 dun_good; int dun_ok; /* 17-12: his last spot inside the dungeon's rooms (out through a wall / under the floor = back here) */
    int lava_hits;
    Vec3 hist_pos[6], hist_fwd[6]; /* safe spots, one every 0.5 s: respawn ~2.5 s back */
    int hist_n;
    f32 safe_t;
    int in_car;
    int heli;  /* the car he drives is a helicopter (1: Octan conversion) or the dragon (2, round 39) or the Ice Planet spaceship (3, round 53) */
    int paint; /* its paint (carvis.h CAR_PAINTS, 0 = own look) */
    char plate[16]; /* 16-12: its number plate (plate.c; "" = none) */
    int nitro; /* round 69: it has Octan's nitro turbo (x5 top speed, fire from the exhaust, kept in the save file) */
    f32 nitro_snd; /* (the nitro roar's loudness, smoothed) */
    f32 rotor; /* rotor angle */
    Actor hero;
    Parked parked[MAX_PARKED];
    int nparked;
    struct { Model *m; Mat4 xf; Vec3 p, v; f32 t, spin; } deb[24]; /* pieces of smashed street props */
    int ndeb;
    int carry_ped, carry_brk; /* index + 1 of what Redbeard holds up (a person / a bin, a barrel ...) */
    struct { Model *m; Mat4 xf; Vec3 p, v; f32 t, spin; int barrel; } proj[6]; /* thrown things in the air */
    int swimming;
    f32 burn_t;      /* Redbeard's car is on fire: it blows up when this runs out (time to jump out) */
    int burn_npc;    /* 1: not his doing (the lava) */
    int burn_parked; /* 1: a parked car is burning (the one with Parked.burning - he got out in time) */
    struct { Vec3 p, v; f32 t; } rocket; /* a bazooka rocket in the air */
    int help;        /* F1: the controls on the screen */
    int paused;      /* the pause screen is up */
    int cam_snap; /* round 58: set by a jump (the portals): the camera is put in place at once, no gliding */
    f32 slow_k;      /* round 73: how fast the rest of the world goes (1; SLOW_K while slow time is chosen) - Redbeard always 1 */
    int pulled_out;  /* 14-12: the police drag him out of his car (police.c sets it, drive.c gets him out) */
    f32 ice_t;       /* frozen by Shadow Redbeard's shock wave (shadow.c): no control until it has melted */
    f32 fling_t;     /* 17-12: Basil-Brine's sword threw him up into the air (brine.c): no control, he tumbles until he lands */
    u8 outfit[OUT_ROWS]; /* round 65: what Redbeard wears (the clothes shop: hat, face (19-12), shirt, trousers - peds_outfit_*) */
} PlayerState;

#define SPEECH_VOICES 2 /* round 69e: lines that may play at once (speech.c) */
typedef struct { const Sound *s; f32 vol, pitch, pan; int ped; double t; } SpeechReq; /* speech.c */

typedef struct Sfx {
    Sound *engine, *hitcar, *hitenv, *skid, *horn[6], *gull[2], *surf, *voice[16];
    Sound *burn;
    const Sound *saw; /* round 55h: the Ice Planet chainsaw (synthesized: combat_saw_sound) */
    Sound *shot, *bullet_hit, *swish, *punch, *coin, *boom, *cr_n[6], *cr_p[6], *taunt[16];
    int nvoice, ncr_n, ncr_p, ntaunt, ch_engine, ch_surf, ch_skid, ch_cr;
    VoiceSet *vo[VG_COUNT][2]; /* spoken lines (tools/tts) per voice group: [0] calm, [1] angry - streamed (voicebank.h) */
    int nvo[VG_COUNT][2];
    VoiceSet *drv, *mrc, *dpr;
    VoiceSet *apa[4]; /* the painter who lets one draw the paint - hello, no car in the garage, no gold, done */
    VoiceSet *opl[4]; /* 16-12: the number plate man - hello, no car in the garage, no gold, done */
    VoiceSet *ocb[4]; /* round 70: the car builder - hello, a car is in the garage, no gold, the car is ready */ /* blocked drivers, hired pirate soldiers, the demonstrators' taunts close up */
    int ndpr;
    int ndrv, nmrc;
    VoiceSet *dmf; /* the demonstrators' chants in a second (woman's) voice */
    VoiceSet *blk; /* round 69: the road blockade's slogans */
    int nblk;
    int ndmf;
    Sound *fear[8]; /* "aaah!" - people running away */
    int nfear;
    Sound *slm[6]; /* "AAARGH!" - slimed (round 40) */
    int nslm;
    Sound *arr[6]; /* "ARRR!" - Redbeard firing the pirate musket (round 41) */
    int narr;
    int say_ch[MAX_PEDS]; /* the channel each person is talking on (stopped when it runs / is hit) */
    int chant_ch;
    int speech_ch[SPEECH_VOICES];
    const Sound *speech_s[SPEECH_VOICES]; /* (what each voice plays: handed back to the voice bank when it ends) */ /* round 69e: up to 2 people talk at once (never starting together) - every line is heard to the end */
    SpeechReq sq[4]; /* the speech queue (speech.c): at most 4 waiting random lines */
    int sqn;
    double sp_now, sp_gap[SPEECH_VOICES], sp_next; /* (per voice: a breath after its line; sp_next: the earliest next start) */
    u32 sp_rng;
    f32 hurra_t;   /* a whole demonstration wiped out: HURRA! on the screen */
    Sound *wind, *crick, *owl, *bird[3], *meow[4]; /* ambience on foot */
    /* round 64 (the player's picks from the sound export): jungle birds/frog, King Kahuka's call for the islanders, lava,
     * two laughs, magic (musket, portal), a space beam, a chest's door, menu confirm/cancel, the painter's drill */
    Sound *jungle[3], *frog, *kk, *lava, *laugh[2], *magic, *beam, *door, *confirm, *cancel, *drill;
    int ch_lava;
    f32 jungle_t, jungle_chk, beam_t;
    int in_jungle;
    Sound *siren;
    const Sound *rotor; /* the helicopter (heli_sound) */
    int ch_rotor;
    const Sound *nitro; /* round 69: the nitro roar (nitro_sound) */
    int ch_nitro;
    int ch_siren;
    int nmeow, ch_wind, ch_crick, ch_traffic;
    f32 amb_t, meow_t;
    struct { const Sound *s; f32 t, vol, pitch, pan; } later[8]; /* sounds to play a moment later (the chorus) */
    f32 chat_t, base_t;
    f32 gull_t, cr_t, cr_cool;
} Sfx;

typedef struct Play {
    World *w;
    Combat *cmb;
    Peds *peds;
    Traffic *traffic;
    Sfx *sfx;
    PlayerState *pl;
    Vec3 me;     /* where Redbeard is (or his car) */
    Vec3 eye;    /* the camera (set before drawing) */
    Vec3 cam_fwd; /* the camera's direction on the ground */
    double now;
    int frame;
    int have_hero;
} Play;

f32 play_rnd(f32 lo, f32 hi); /* one shared random sequence for the modules (reproducible test runs) */
Mat4 yaw_matrix(Vec3 pos, f32 yaw);
int smash_signs(Peds *ps, Vec3 a, Vec3 b, f32 r, Vec3 f, f32 sp); /* the activists' signs / banner within r of the line a-b go to pieces: how many */
int smash_prop(World *w, int b, Vec3 f, f32 sp); /* a breakable prop goes to pieces (0: it was gone already) */
/* a huge explosion (bazooka, dragon bombs): everyone but his pirates within r dies, cars / police / props / windows go;
 * Redbeard is hurt within 8 */
void play_blast(Play *p, Vec3 c, f32 r, f32 size);

/* the ground under a walking boss / knight at p: what it stands on (at most 8 below), else the terrain (in the sea: wading) */
static inline f32 play_ground_y(const World *w, Vec3 p) {
    GroundHit g;
    f32 th;
    if (world_ground(w, p.x, p.z, p.y + 6.0f, &g) && g.y > p.y - 8.0f) return g.y;
    if (world_terrain(w, p.x, p.z, &th, NULL)) return MAX(th, w->sea_level - 1.5f);
    return p.y;
}
/* a sound at `at`: its pan (-0.7 left .. 0.7 right) as heard from Redbeard, the camera looking along cam_fwd */
static inline f32 play_pan_of(const Play *p, Vec3 at) {
    Vec3 d = v3_sub(at, p->me), cr = v3(-p->cam_fwd.z, 0, p->cam_fwd.x);
    f32 l = v3_len(d);
    return l > 1.0f ? CLAMP(v3_dot(d, cr) / l, -1.0f, 1.0f) * 0.7f : 0.0f;
}
/* the dungeon / the mine: Redbeard is put at `at` looking along yaw (standing, the camera snaps there) */
static inline void play_move_hero(Play *p, Vec3 at, f32 yaw) {
    Actor *h = &p->pl->hero;
    h->pos = at, h->vel = v3(0, 0, 0), h->yaw = yaw;
    h->on_ladder = 0, h->ladder_t = 0, h->on_ground = 0;
    p->pl->dun_ok = 0;
    p->pl->cam_snap = 1;
}

int play_in_car_park(const World *w, Vec3 p); /* the car park, the helicopter pads, the Octan workshop: what stands there is kept and saved (drive.c) */
#endif
