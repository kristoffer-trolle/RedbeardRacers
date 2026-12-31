/* Pedestrians: minifigs strolling along the pavements (World.walk lanes). Only a few
 * near the player exist at a time; they are recycled as the player moves.
 * Every 3rd one carries a pistol, every 3rd one carries gold. Hit them (car, fist, bullet)
 * and they fly / fall; two hits and they are dead: they lie in a pool of blood for a minute
 * and drop their pistol / gold. An armed pedestrian that was hit shoots back at Redbeard;
 * unarmed ones run away. About 1 in 100 is a berserker who attacks everybody.
 * Posts (World.posts): people at fixed places - the weapon seller, the admiral gang on the
 * fort (shoot Redbeard on sight), shopkeepers and their armed customers (rob the shop and the
 * whole shop turns on you). */
#ifndef BRW_PEDS_H
#define BRW_PEDS_H

#include "../core/arena.h"
#include "actor.h"
#include "car.h"

#define MAX_STREET 28 /* recycled pedestrians on the pavements */
#define MERC_MAX 2 /* pirate soldiers at a time (round 62: before 5) */
#define POST_END 64   /* + people at posts */
#if defined(__3DS__) || defined(GEKKO)
#define ZOMBIE_SLOTS 0
#elif defined(__ANDROID__)
#define ZOMBIE_SLOTS 12 /* + zombies only (zombie.c): a machine that can draw more of them at once */
#else
#define ZOMBIE_SLOTS 36
#endif
#define MAX_PEDS (POST_END + ZOMBIE_SLOTS)
#define MAX_PED_KINDS 112
#define MAX_PED_EVENTS 64
#define GROUP_PIRATES 12 /* post group of the friendly pirates at the base */
#define GROUP_BLACKTRON 20 /* round 58: Blacktron's guards in the Ice Planet's cave */

enum { PED_WALK, PED_FLY, PED_LIE, PED_DEAD };
/* voice groups (tools/tts/make_lines.py): what a figure says depends on who it is */
enum { VG_PIR, VG_ISL, VG_ADM, VG_KNG, VG_SKL, VG_RUM, VG_RID, VG_BAS, VG_STR, VG_MYS, VG_SHP, VG_DEM, VG_POL, VG_BMB, VG_ROB, VG_HEX, VG_SKD, VG_GUN, VG_BCM, VG_BCF, VG_ZOM, VG_NOOB, VG_COUNT }; /* (round 69: Robin Hood's men, the witch) */
enum { PEV_HURT, PEV_DIE, PEV_SHOT, PEV_DROP, PEV_FLEE, PEV_COIN, PEV_SHOUT, PEV_PUNCH, PEV_RELOAD, PEV_CHANT, PEV_STAB, PEV_BONK, PEV_HURRA, PEV_BOOM, PEV_CONVERT, PEV_SLIME };

typedef struct {
    Actor a;
    int active, state; /* PED_* */
    int wi, dir;       /* walk lane point we head for, direction along the lane */
    f32 pace;          /* fraction of walking speed */
    f32 timer, roll, roll_v, wait;
    Vec3 vel;          /* while flying */
    int hp, armed, hostile, rich, berserk; /* armed: 1 = pistol, 2 = bow (islanders), 3 = knife, 13 = spear (islanders, 21-12: melee like the sword, never dropped) */
    int hp0; /* the most hp seen since it was (re)spawned: the health bar's full (drive.c) */
    int post; /* World.posts index + 1 (0 = street pedestrian) */
    int voice; /* VG_* of its figure */
    f32 shoot_t, flee_t, dead_t, shout_t;
    f32 taunt_t, brawl_t; /* taunting back (arms up) / provoked into a fist fight with Redbeard */
    f32 chase_t; /* how long it has been after Redbeard */
    int foe;   /* ped index + 1 this one is fighting (gang wars); 0 = Redbeard if hostile */
    int squad; /* Basil squads: leader's index + 1 (the leader has its own) */
    f32 reload_t; /* the gun is being reloaded (lowered) */
    int riding; /* a soldier riding on Redbeard's car */
    u8 icemerc; /* round 58g: the bought Ice Planet soldier (also merc) */
    u8 custom;  /* round 62: a soldier Redbeard designed at the barracks (also merc): his figure slot + 1 */
    int merc;  /* a pirate soldier Redbeard has hired: follows him, fights whoever attacks him */
    Vec3 safe; f32 safe_t; /* round 69: a merc's last dry spot (no lava, no sea) - lava and sea don't kill mercs, they come back here */
    int convert; /* hit by the pirate musket: now a friendly pirate - fights Redbeard's enemies near where it happened */
    Vec3 home;   /* (convert: where he was turned - he stays round there) */
    f32 frozen_t; /* frozen into an ice block by the freeze gun: does nothing (can be pushed); melts during the last ICE_MELT s */
    int vanish;   /* died in the ice: gone at once (no body) */
    u8 dance_pick; /* 19-12: a dungeon enemy / event boss in a dance zone: (not the bosses) 1 dances (1 in 4), 2 does not - until he leaves it */
    f32 slime_cd; /* 20-12: an event boss in slime: 1 on the first touch, then 1 every SLIME_BOSS_EVERY s while he stands in it */
    f32 fire_t, fire_cd; /* 19-12: a dungeon boss / mini boss on fire (does not burn up): flames this long, fire_cd till the next burn */
    int burning; /* round 47: set on fire by the flamethrower (runs about screaming with slimed_t, flames on him, then a charred corpse) */
    f32 slimed_t, slime_turn; /* walked into slime: all green, screams, runs to and fro - dead when it runs out */
    int drowned;  /* died in the sea: the body floats on the surface for a few seconds, then it is gone */
    int has_goal; /* walk to `goal` when calm (a driver going back to his car) */
    int freed;    /* a pirate Redbeard let out of a cage: runs home to the base (goal), then he lives there (a post) */
    int band;     /* a roaming pirate band (converts): leader slot + 1 - the others keep close to him */
    f32 prog_t, detour_t, detour_ang; /* stuck: trying to walk but not getting anywhere -> a short detour to one side */
    Vec3 prog_pos;
    int detour_side;
    u8 stuck_n; /* hired soldiers: times stuck in a row (hop, then a detour, then back beside Redbeard) */
    f32 follow_t; /* hired soldiers: how long they have been far behind */
    int form_col;  /* demonstrators: the column it keeps in the march (0 = straight behind the leader where there is no room) */
    f32 form_t, stuck_t; /* (re-check the spot now and then; not getting anywhere) */
    u8 fac, pal;  /* fac: 1 + FAC_* for a raider / a wave's enemy; pal: he takes Redbeard for one of his own (set every frame) */
    int raider;   /* raids.c: storming a base - 1 the pirates' base (pirates and Redbeard), 2 the admirals' fort (admirals) */
    int pcop;     /* a police officer on the beat (pairs on the pavements): steps in when someone is attacked nearby,
                   * gives up like any other attacker - no wanted level */
    Vec3 goal;
    f32 goal_yaw; /* 16-12: the army knights face this way when in their place */
    int demo;   /* demonstrators: leader's index + 1 (they march together with signs) */
    int block;  /* round 69: a road blockade - sits on the road at block_pos (facing block_yaw) until someone attacks it */
    Vec3 block_pos;
    f32 block_yaw;
    int hero_dmg; /* the last damage came from Redbeard (his fists, guns, car, throws, rockets) - only those deaths count */
    f32 help_t;     /* round 50: a pirate friend called to help Redbeard - may leave its post / wander far (seconds left) */
    f32 boss_foe_t; /* 18-12: a boss (shadow) was hit by `foe` - goes for that one instead of Redbeard while this lasts (if nearer) */
    /* 19-12: the police go for whoever STARTED a fight - not the one answering back */
    f32 hero_hit_t;   /* Redbeard hurt this one (seconds left) */
    f32 hero_start_t; /* this one went for Redbeard first (he had not hurt it): his answering back is no police matter */
    f32 hit_by_t;     /* hit_by (another person, index + 1) hurt this one (seconds left) */
    u8 hit_by;
    f32 hero_foe_t; /* round 49: Redbeard attacked this one - his pirate friends (base, hired, turned) go for it at once (seconds left) */
    int bomber; /* a lone activist with a dynamite belt: 1 = marching, 2 = charging at Redbeard (blows up on contact), 3 = 20-12: the race's -
                 * walks to and fro across the road (goal = the road's middle, goal_yaw = its direction) and charges when he comes */
    u8 racebomb; /* 20-12: spawned by the race (race.c): back to 3 when he loses Redbeard, removed after the race */
    f32 cheese_t; /* 22-12: in Ben Gunn's cheese puddle (gunn.c): moves and attacks at half speed while > 0 */
    f32 cheese_hurt; /* 22-12: the cheese's damage gathered (GUNN_HURT a second; a whole 1 taken off hp) */
    u8 gunn;     /* 20-12: the hired Ben Gunn (a soldier who never shoots; he throws brooms - gunn.c) */
    f32 bomb_t; /* chant timer / how long it has been charging */
    int sign;   /* sign model + 1 carried over the head */
    f32 pester_t; /* Basil's men: in Redbeard's face for a while before it turns into a fight */
    Vec3 road_side; /* demonstrators' leader: which side of the pavement the road is */
    int talk;   /* chatting with this ped (index + 1): both stand still facing each other for a while */
    int demo_gid; /* demonstrators: their march (Peds.dg) - kill them all: HURRA */
    f32 argue_t;  /* two people quarrelling (threats, shouting) - when it runs out they fight to the death */
    int cop;      /* 2: a soldier (military.c). 1: a policeman (from a police car): goes for Redbeard and does not give up */
    int held;   /* Redbeard holds this one up in front of him */
    int thrown; /* 1: thrown, the first hard knock hurts; 2: already hurt by it */
    int bounces;
    u8 blown; Vec3 blow_at; /* thrown by the tornado (peds_blow): lands unhurt; over deep water he is put back here */
    f32 fade;   /* see-through (0..1): the ultra soldier between the camera and Redbeard (round 47k) */
    u8 mini;    /* round 66: a mini fig (1 in 200, or a designed soldier's mod) */
    f32 giant_t, giant_no; /* shot at the giant (Peds.giant_r) - this long ago or less it knows; no clear line to it for so long yet */
    f32 blind_t, move_t; /* 17-12: shooting without a clear line (a wall between): after a while he moves instead (fight) */
    int nohurt; /* 17-12: the pirate radio's host - can't be hurt, burnt, frozen, slimed or turned */
    int skuddi; /* 1 = Skuddi, 2 = Ben Gunn (16-12: fixed, unhurt, turns to Redbeard, own lines); round 69e: Skuddi on the volcano's perch, with his QR sign */
    u8 medic;   /* 16-12: an ambulance man (ambulance.c): walks to `goal` and stands there, never hostile */
    u8 seated;  /* 16-12: sits still, placed from outside every frame (the ambulance's driver: ambulance.c sets a.pos / a.yaw) */
    u8 mob;     /* 19-12: a dungeon wave's enemy (dungeon.c) - always at Redbeard, never gives up, never recycled */
    u8 nursery; /* 19-12: Rødskæg Børnehave - 1 a child, 2 the pedagogue (kindergarten.c moves `goal`) */
    u8 dhelp;   /* 19-12: Johnny Thunder paid to help in the dungeon - the only soldier who comes along down there */
    u8 guide;   /* 19-12: stands still and turns to Redbeard, can't be hurt (Johnny Thunder in the dungeon's hall) */
    f32 dmg_mul; /* 19-12: how hard it hits (0 = 1; the dungeon's waves) */
    u8 shield;  /* 21-12: a shield in the left hand while a sword/spear is out (combat.c): 1 knight, 2 the king, 3 Basil, 4 islander */
    u8 army;    /* 16-12: a knight of the army (army.c) - marches in the ranks to `goal`, fights Redbeard when `hostile` */
    u8 shadow;  /* 16-12: Shadow Redbeard (shadow.c) - all red, walks slowly at Redbeard forever, one sword blow kills.
                * 17-12: 2 = Basil-Brine (brine.c) - the same boss rules (never recycled, drowned, revived; a hit takes at most
                * SHADOW_MAX_HIT ...), his own mind (brine_walk) */
    f32 stun_t; /* 20-12 (no more lying down after every hit): a short stagger - arms flung up, pushed back a little */
    u8 noob;    /* noob.c: clumsy, storms into people and things, one at a time */
    u8 goblin;  /* 20-12: the treasure goblin (goblin.c): 1 = pottering about, 2 = running away (gob_t s so far) */
    f32 gob_t;
    u8 hunt;    /* a soldier (cop 2): the zombie he is after, + 1 (outbreak.c) */
    u8 zombie;  /* a zombie (zombie.c): slow, goes for the nearest person and bites; whoever dies of it is one too (not pirates) */
    u8 zserve;  /* the shop's post + 1 is zpost: stays round it, the shop is shut until he is shot and a new one has come */
    int zpost;
    f32 rise_t; /* > 0: coming up out of the ground */
    int zfoe;   /* who it is after: ped index + 1, -1 = Redbeard, 0 = nobody */
    f32 zlook_t, zbite_t;
    Vec3 zgoal; u8 zgoal_on; /* somewhere to go when there is nobody (zombie.c: a car standing still) */
    f32 sick_t, spew_t, imm_t; /* fish.c: a rotten fish (or the sight of what is left of one) in him - this long yet, till the next time, then nothing for a while */
    f32 taco_t, fart_t; /* taco.c: a spicy taco in him - this long yet, the next flame */
    u8 tq;      /* taco.c, shopping.c, taxi.c (TQ_TAXI): a customer: walks to `goal`, faces goal_yaw */
    u8 buy;     /* shopping.c: what he bought (BUY_*) and still feels ... */
    f32 buy_t, buy_k, buy_pace; /* ... this long yet; how much of it shows (0-1); his own pace */
    u8 dress; /* the figure slot of the clothes he bought (peds_dress), 0: his own */
    u8 hothead; /* bought a gun: HOTHEAD_K times as quick to shoot, picks fights and goes for people (shopping.c) */
    u8 bait;    /* one of the crew that comes for the zombies (rescue.c): the zombies win, and he becomes one of them */
    u8 burn_npc; /* set on fire by somebody else than Redbeard */
    u8 charge;  /* 17-12: Basil-Brine is charging his fire ring (brine.c sets it): stands still, arms up, shaking */
    f32 lazy_dt; /* 18-12 (speed): time not yet updated - far-off walkers are updated every 2nd / 4th frame with the time saved */
    f32 dive_t; /* 18-12: he just threw himself aside (the police car's siren) - no second dive meanwhile */
    u8 running; f32 run_t; /* 17-12: Basil-Brine's chase: running now / seconds left of this walk or run spell */
    int big;    /* 1: a big fig (1 in 300): 2x tall, 3x wide, 3x health, hits 2x as hard (a pirate 3x), shouts 2x as loud, drops
                 * 5 gold and often a rare gun; 2: the ultra soldier Redbeard bought (a huge pirate with a minigun, one at a time) */
} Ped;

typedef struct {
    int type, ped; /* PEV_* */
    Vec3 from, to; /* shots: muzzle -> where the bullet went; drops / coins: where */
    int hit;       /* shot hit Redbeard / number of coins */
} PedEvent;

typedef struct {
    Ped p[MAX_PEDS];
    Vec3 hero_at;               /* Redbeard (peds_update) - for the see-through ultra soldier */
    Vec3 giant_at; f32 giant_r, giant_dmg; int giant_by; /* kaiju.c: something huge to shoot at stands here, this wide (0: none); what the shots did to it since it last looked, and the last one who did */
    int zombie_hunt; /* the army is after them (outbreak.c): no new ones out there */
    int nzombie, zombie_max; /* zombies about, near and far (zombie.c counts them), and how many there may be */
    u8 post_shut[MAX_POSTS]; /* this shop's seller has become a zombie: shut until a new one stands there */
    int hero_safe;      /* 14-12: he is in a shop/menu (drive.c sets it): nobody attacks him, they wait */
    f32 time_k; /* 17-12: the world's slow time (drive.c G.slow_k; 0/1 = normal) - Shadow Redbeard is not slowed by it */
    f32 ride_back, ride_row, ride_side, ride_up, ride_rise; int ride_sit; /* where mercenaries ride (vehicle space; ride_back 0 = on the car's back) - the spaceship */
    Actor kind[MAX_PED_KINDS]; /* loaded figures, copied into the pedestrians */
    int nkinds, nstreet_kinds; /* kinds after nstreet_kinds: gang figures (admirals, islanders) */
    int hits;   /* pedestrians knocked over */
    int kills, zkills; /* (zkills: those of them that were zombies) */
    u32 nspawn; /* every 3rd spawn gets a pistol */
    const World *last_w;
    struct { Actor a; f32 roll, t; u8 revive, voice, claimed; } corpse[24]; /* the dead lie on (their pedestrian slot is free again).
        * 16-12: revive = the ambulance may bring him back (not Shadow Redbeard, soldiers, the drowned ...); claimed: a medic is on his way */
    int ncorpse;
    int test; /* BRW_PED_KIND: spawn right next to the player */
    PedEvent ev[MAX_PED_EVENTS];
    int nev;  /* events since the game last read them (drive.c: sounds, tracers, damage) */
    int post_ped[MAX_POSTS];   /* ped index + 1 standing at each post */
    f32 post_wait[MAX_POSTS];  /* a killed post stays empty for a while */
    int call_police;           /* a shop was robbed / its staff attacked by Redbeard: the police come */
    int kill_grp[64];          /* killed per post group (0 admirals, 11 knights ...) - for the radio news */
    struct Model *sign[8];     /* the demonstrators' signs */
    struct Model *banner;      /* round 69: the blockade's orange STOP RØDSKÆG banner */
    int blk_on;                /* a blockade on the road right now (rare): banner at blk_c across the road (blk_f = along it) */
    Vec3 blk_c, blk_f;
    f32 blk_down, blk_fall;    /* the banner knocked over (0 standing .. 1 flat), which way it falls */
    int blk_gone;              /* ... or in pieces: not drawn */
    int nsign;
    f32 age;                   /* seconds in this world */
    struct { int left, ok; } dg[8]; /* demonstrations: members still standing; ok = 0 once one wandered off */
    int demo_song; /* 21-12: the marchers' song (Kapitalist-Pirat) is heard - builds.c sets it; the leader's chants keep quiet */
    int ndg;
    f32 angry[64];      /* group (gang / shop) is out for Redbeard for this long */
    f32 dmg_mul; /* the treasures on the table: Redbeard's and his pirates' hits x this (1 = normal; set by the game) */
    f32 hp_mul;  /* ... and his pirates take the hits / this (their health x it: +10 % a treasure) */
    Vec3 dz_c[2], dz_f[2]; f32 dz_r[2]; int dz_n; /* (dz_f: what the dancers turn to - the DJ / Redbeard) */ /* round 72: dance zones (the party house, Redbeard's speaker): everyone in one dances */
    int dz_merc[2]; /* (his soldiers dance in this one too) */
    f32 beat;    /* the party music's beat (beats; set by the game) */
    int gunn_hired; /* 20-12: Ben Gunn hired (his island's post stays empty while he lives) - the soldier's slot + 1 */
    /* round 74: DJ Redbeard's club (set by dj.c before peds_update): everyone in the box (club_c, axes club_ax/club_az, half sizes)
     * stops what they do and faces club_f; club_mood 0 = stands still, 1 = dances to club_beat (loves the song), -1 = boos */
    int club_on, club_mood;
    Vec3 club_c, club_ax, club_az, club_f;
    f32 club_hx, club_hz, club_beat;
    u32 lazy_skips, room_hidden; /* (test log: far-off walker updates skipped, figures not drawn behind a room's walls) */
    int siren; /* 18-12: Redbeard drives the police car, siren on (drive.c): people ahead dive out of the way, early */
    int club_only; /* round 74b: DJ mode - only the club's people are drawn (the street below is in the fog: saves CPU) */
    int shadow_shock; Vec3 shock_at; /* Shadow Redbeard let his shock waves go (shadow.c) */
    int shadow_wall; Vec3 wall_at, wall_to; /* 22-12: Shadow Redbeard swung his sword at range - shadow.c sends a wall of fire from wall_at towards wall_to */
} Peds;

void peds_init(Peds *ps, Arena *a, const char *root);
const char *peds_kind_group(const Peds *ps, int k); /* BRW_GROUPSHEET: the folder (group) of a loaded figure */
const char *peds_kind_label(const Peds *ps, int k);
/* "the body" (round 47f): a chest texture for rr1 (every borger/aktivist figure) in one shirt colour, the hands ALWAYS
 * LEGO yellow, and an optional print on the front: BODY_PLAIN, BODY_FIST (a yellow LEGO hand raised as a fist - BLM-style),
 * BODY_RAINBOW (the shirt in rainbow stripes; shirt colour ignored), BODY_IMPERIAL (LEGO torso 973pb0204, the imperial soldier: white with
 * blue triangles in the shirt colour, striped black/olive bandoliers crossing in a grey diamond, olive buttons). Returns a texture handle (r_texture_create_rgba). */
enum { BODY_PLAIN, BODY_FIST, BODY_RAINBOW, BODY_IMPERIAL, BODY_STAR, BODY_BLACKTRON, BODY_CROSS, BODY_BLACKTRON_MUT,
       BODY_BAREARM, /* the shirt colour, bare (yellow) arms */ BODY_ZOMBIE, /* the zombie: a ragged olive jacket over a torn shirt, light green hands */ BODY_CAMO, /* army camouflage (shirt colour ignored) */ BODY_SWIM /* the bathing suit (ART_BODY_SWIM), yellow arms - shirt colour ignored */ }; /* (BODY_BLACKTRON_MUT, 19-12: the mutant - white arms + hands, coloured by actor_mutant_model) */ /* (BODY_CROSS, 16-12: the ambulance men - white, a red cross) */ /* (BODY_STAR, round 50: a yellow 5-pointed star;
    * BODY_BLACKTRON, round 58: white, black arms and hands, the green "B" on a black octagon - shirt colour ignored) */
u32 peds_body_texture(u32 shirt, int print);
/* round 58, the player's own parts: a "hard" face for our head (angry brows, dot eyes with a white glint, a crooked frown and a short
 * line under it; blink = eyes shut) and rr1's black helmet (helmet2) with a neon-green visor. Made once, cached. */
u32 peds_hard_face(int blink);
u32 peds_goblin_face(int look); /* 20-12: the treasure goblin - 0 grin, 1 grin blinking, 2 snarl, 3 snarl blinking */
u32 peds_mutant_face(int blink); /* 19-12: the Blacktron mutant */
u32 peds_beard_face(int blink); /* 16-12: the white-bearded old man (Ben Gunn) */
u32 peds_visor_helmet(void);
u32 peds_legs_camo(void); /* the soldiers' trousers */
u32 peds_legs_swim(void); /* leg_bkrd (ID 70) with the black made yellow: bare legs, red trunks */
u32 peds_legs_white_black(void); /* round 58: leg_bkbl (ID 69) with the black made white and the blue (hips) black */
void peds_clear(Peds *ps);
const Actor *peds_basil_kind(const Peds *ps); /* 19-12 (3): Basil's figure template (NULL: none) */
int peds_clear_dead_near(Peds *ps, Vec3 c, f32 r); /* 16-12: takes the dead (falling bodies, corpses) near c away */
/* car: the player's car (NULL when on foot); hero: Redbeard's position */
void peds_update(Peds *ps, const World *w, Vec3 hero, Car *car, f32 dt);
void peds_draw(Peds *ps, Vec3 eye, Vec3 view_dir);
extern int peds_area_src; /* 17-12: set while a blast hurts people (cannons, the dragon, bazookas): the knights' army takes 1 */
extern int peds_npc_src; /* set while traffic / a dynamite activist hurts people: not Redbeard's doing */
/* damage pedestrian i (fist / bullet / car): knocked in direction dir with speed push */
void peds_hurt(Peds *ps, int i, int dmg, Vec3 dir, f32 push);
/* everybody near p who heard a shot / saw a fight: unarmed run, armed draw their pistols */
void peds_alarm(Peds *ps, Vec3 p, f32 radius);
int peds_demo_march(const Peds *ps, Vec3 me, Vec3 *at); /* 21-12: the nearest calm demonstration march (not a blockade): its leader */
/* a driver thrown out of a hijacked car: lands, gets up and runs */
void peds_eject(Peds *ps, Vec3 p, Vec3 dir, const char *driver); /* driver: racer prefix (same figure as in the car) */
/* round 62: Redbeard's own soldiers, designed at the barracks (designer.c): hat/helmet, face, body, legs, weapon */
enum { DES_HAT, DES_FACE, DES_BODY, DES_LEGS, DES_WPN, DES_MOD, DES_ROWS };
/* round 66: the MODS row */
enum { MOD_NONE, MOD_SMALLHEAD, MOD_BIG, MOD_FAST, MOD_MINI, MOD_FAT, MOD_COUNT }; /* FAT: as Redbeard full of burgers */
#define MINI_H 0.6f /* a mini fig: 60 % as tall, 80 % as wide/deep, a high voice */
#define MINI_W 0.8f
#define MINI_PITCH 1.55f
f32 peds_pitch_mul(int i); /* voice pitch for ped i (mini figs: high) - speech_say uses it */
#define CUSTOM_MAX 4   /* designed soldiers at a time */
#define CUSTOM_PRICE 12 /* (16-12: 12, not 15) */
int peds_design_count(int row);
const char *peds_design_name(int row, int idx, char *buf, int n); /* (weapons: with their icon) */
int peds_design_face_free(int hat);                               /* 0: this hat comes with its own face (a racer's head) */
Actor *peds_design_preview(Peds *ps, const u8 sel[DES_ROWS]);     /* the figure as chosen (rebuilt when the choice changed) */
int peds_hire_custom(Peds *ps, Vec3 hero, const u8 sel[DES_ROWS]); /* 0: he already has CUSTOM_MAX */
int peds_customs(const Peds *ps);
/* round 65: Redbeard's own clothes (the clothes shop, designer.c's outfit mode): hat, shirt, trousers. 19-12: hat and
 * face exactly as at the barracks (OUT_HAT/OUT_FACE use the DES_HAT/DES_FACE lists and peds_design_face_free) */
enum { OUT_HAT, OUT_FACE, OUT_BODY, OUT_LEGS, OUT_PAINT, OUT_ROWS }; /* (OUT_PAINT 20-12: INGEN or a car paint - all of him that colour) */
#define OUTFIT_PRICE 3
void peds_outfit_init(const Actor *hero, Arena *a);  /* after peds_init: keeps his plain figure */
int peds_outfit_count(int row);
const char *peds_outfit_name(int row, int idx, char *buf, int n);
void peds_outfit_default(u8 sel[OUT_ROWS]);          /* his own hat, coat and peg leg */
Actor *peds_outfit_preview(const u8 sel[OUT_ROWS]);  /* a copy of him dressed like this (rebuilt when the choice changed) */
void peds_outfit_wear(Actor *hero, const u8 sel[OUT_ROWS]); /* dresses him (his looks, and who takes him for one of them) */
/* disguises: hat, top and trousers of one gang = that gang leaves him alone (Ped.pal) until he hurts one of them */
enum { BUY_NONE, BUY_JUMP, BUY_SPEED, BUY_METAL, BUY_GIANT, BUY_FAT, BUY_STRONG, BUY_CLOTHES, BUY_TORNADO, BUY_COUNT };
int peds_dress(Peds *ps, int i, int colour); /* new clothes from every row of the clothes shop, colour: a car paint for all of him (0: none) */
#define HOTHEAD_K 2.0f
int peds_hero_inside(void); /* he is in a shop (under a roof or in its menu) */
void peds_set_giant(Peds *ps, int i, int on);
void peds_bump(Peds *ps, int by, int k, Vec3 dir, f32 push); /* k is run into / jumped on by `by` */
enum { FAC_ADMIRAL, FAC_ISLANDER, FAC_BASIL, FAC_BLACKTRON, FAC_KNIGHT, FAC_PYRAMID, FAC_ZOMBIE, FAC_COUNT };
int peds_outfit_parts(const u8 sel[OUT_ROWS], int fac); /* 0-3 of the parts are this gang's */
int peds_outfit_fac(const u8 sel[OUT_ROWS], int *parts); /* the gang the clothes are most like */
const char *peds_fac_name(int fac);
int peds_pal_fac(int fac); /* they take him for one of their own just now */
int peds_dislikes(const Peds *ps, int i); /* someone who is after Redbeard / whom his friends go for (not a pirate, not a pal of his clothes) */
int peds_group_fac(int group); /* a post/patrol group -> FAC_* or -1 */
void peds_fac_grudge(int fac); /* he attacked them: seen through for a minute */
/* hire a pirate soldier next to Redbeard (max MERC_MAX); returns 0 if he already has that many */
int peds_hire(Peds *ps, const World *w, Vec3 hero);
int peds_hire_ice(Peds *ps, Vec3 hero);   /* round 58g: the Ice Planet soldier: slot + 1 (0: he already has one) */
int peds_hire_ultra(Peds *ps, Vec3 hero); /* the ultra soldier (0: he already has one) */
f32 peds_hit_mul(const Peds *ps, int i);   /* how much harder this one hits (big figs) */
f32 peds_loud(const Peds *ps, int i);      /* how much louder this one talks (big figs) */
int peds_mercs(const Peds *ps);
int peds_loyal(const Peds *ps, int i);
int peds_bystander(const Peds *ps, int i); /* 22-12: a seller not in a fight: Redbeard's soldiers' blasts spare him */ /* hired soldiers and the pirate gang: always on Redbeard's side */
/* 20-12: an event boss (Shadow Redbeard, Basil-Brine, the chief, the mutant) or a knight of the army - Redbeard's side
 * (pirates at the base, mercs, converts, the cannons, the snipers) goes for them straight away, not only once they attack */
#define BOSS_SPEED_K 1.1f /* 20-12: every event boss and the knights' army 10 % faster (Actor.boss_k, the far glides) */
#define ARMY_K 1.1f /* the knights' army so much faster still, marching and charging */
#define SLIME_BOSS_EVERY 3.0f
#define PED_EVENT_FOE(o) (((o)->shadow || (o)->army) && (o)->hp > 0)
int peds_blacktron(const Peds *ps, const World *w, int i); /* round 58: a Blacktron raider / rover / cave guard */
void peds_hero_attacked(Peds *ps, const World *w, int ped, Vec3 hero); /* round 50: ped hurt Redbeard - his pirate friends near by come and help */
int peds_skuddi(const Peds *ps); /* the active Skuddi's slot, or -1 */
int peds_gunn(const Peds *ps);   /* 16-12: the active Ben Gunn's slot, or -1 */
int peds_hire_gunn(Peds *ps, int from); /* 20-12: Ben Gunn (slot from, on his island) joins Redbeard: the soldier's slot or -1 */
#define GUNN_PRICE 4
#define GUNN_HP 180 /* (22-12: 150 + 20 %) */
/* 16-12: Shadow Redbeard - a red copy of Redbeard (his plain figure, peds_outfit_init) with a sword that walks at him at a quarter
 * of his speed wherever he is, never goes away, never gives up; SHADOW_HP health, a hit takes at most SHADOW_MAX_HIT; his blow =
 * PEV_STAB hit SHADOW_HIT (drive.c: dead at once / the car burns) */
#define SHADOW_HP 110 /* (40 -> 85 -> 100 -> 130 -> 15 % less) */ /* (18-12: 30 -> 21, 30 % less - too hard; 19-12 (12): 40 pistol shots - the hardest, at the hour) */
#define SHADOW_MAX_HIT 3
#define SHADOW_HIT 9
#define SHADOW_TINT 0xd81010
int peds_spawn_shadow(Peds *ps, Vec3 p); /* slot or -1 */
int peds_shadow(const Peds *ps);         /* his slot while he stands (alive), or -1 */
/* 17-12: Basil-Brine - Basil the Bat Lord's figure with glowing eyes (brine.c keeps him as numbers far away, a figure near):
 * walks and runs at Redbeard by turns (runs when he sees him), BRINE_HIT = his sword (drive.c: Redbeard flies) */
#define BRINE_HP 23 /* (21-12: too hard now - 29 -> 23; 20-12: too easy - 8 -> 16 -> 22 -> +30 % 29) */ /* (18-12: 45 -> 90, twice - too easy; 19-12 (3): too hard - 60; then Shadow
                    * Redbeard's 21 + 60 % = 34; 19-12 (12): 8 pistol shots / 4 cannon balls) */
#define BOSS_AREA_HIT 2 /* 19-12: a blast (cannon ball, bazooka, dynamite) takes 2 from an event boss - as 2 pistol shots;
                         * the blasts' strength is the area, not the one hit */
#define BRINE_HIT 11
int peds_spawn_brine(Peds *ps, Vec3 p, f32 yaw, int hp); /* slot or -1 */
/* 19-12: the islanders' chief (chief.c) - Ped.shadow 3, figure ID 61 (the tc driver on legs). The easiest boss: walks at
 * Redbeard, stops a little way off, raises his arms and throws yellow lightning (PEV_STAB CHIEF_BOLT: chief_bolt in drive.c) */
#define MUTANT_HP 78 /* (20-12: +30 %, 60 -> 78) */ /* 19-12: the Blacktron mutant on the Ice Planet - more than Basil-Brine */
#define CHIEF_HP 23 /* (20-12: too easy - 4 -> 8 -> 14 -> +30 % 18; 22-12: +30 % 23) */ /* (19-12: 4 pistol shots and he is down - 10 was too hard) */
#define CHIEF_BOLT 13     /* at Redbeard (hit or miss: chief.c decides) */
#define CHIEF_BOLT_VIS 14 /* at someone else (the hurt is done already): only the lightning */
int peds_spawn_zombie(Peds *ps, Vec3 p, f32 yaw, f32 rise); /* rise: seconds it takes to come up out of the ground (0: stands there) */
int peds_zombie_eyes(const Peds *ps, int i, Vec3 eye[2]);
int peds_shop_shut(const Peds *ps, const World *w, Vec3 p); /* 1: p is in / at a shop whose seller has become a zombie */
void peds_spit_fire(Peds *ps, Vec3 a, Vec3 b, int by); /* everyone (not his pirates, not the sellers) along a flame from a to b catches fire; by: ped index, -1 = Redbeard */
int peds_marcher(const Peds *ps, int i); /* an activist in a march (not its leader), nothing going on */
int peds_ordinary(const Peds *ps, int i); /* one of the passers-by, whatever he is doing: also running away, on the ground, marching */
int peds_spawn_fare(Peds *ps, const World *w, int king, Vec3 p, f32 yaw); /* taximode.c: the king (1) or an admiral (0) who waits for a taxi (TQ_TAXI) */
#define TQ_TAXI 3
void peds_rejoin_walk(Peds *ps, const World *w, int i); /* on along the pavement nearest to where he is */
int peds_calm_walker(const Peds *ps, int i); /* an ordinary pedestrian on his way somewhere, nothing going on */
u32 peds_zombie_face(int blink);
int peds_yanked_driver(Peds *ps, Vec3 p, Vec3 dir, const char *driver); /* pulled out of the car at p, flung towards dir; walks back to it afterwards */
int peds_spawn_noob(Peds *ps, const World *w, Vec3 hero); /* Ped.noob, on the pavement near Redbeard, coming his way; -1: no room */
int peds_spawn_goblin(Peds *ps, Vec3 p, f32 yaw); /* 20-12: Ped.goblin (goblin.c); -1: no room */
#define GOBLIN_HP 9 /* pistol shots */
#define GOBLIN_FLEE 10.0f /* s of running away, then gone in a puff of magic */
int peds_spawn_mutant(Peds *ps, Vec3 p, f32 yaw, int hp, Vec3 home); /* 19-12: Ped.shadow 4 (mutant.c) */
int peds_spawn_chief(Peds *ps, Vec3 p, f32 yaw, int hp);
int peds_brine_eyes(const Peds *ps, int i, Vec3 eye[2]); /* where his two eyes are (world), 0: not drawn now */
/* 19-12: the dungeon (dungeon.c): kind 0 the pharaoh (sword), 1 Sam Sinister (pistol), 2 Dr. Kilroy (pistol), 3 the skeleton (sword);
 * armed: the weapon (3 sword, 6 chainsaw, 1 pistol, 4 laser); big: a big fig; slot or -1 */
int peds_spawn_mob(Peds *ps, int kind, Vec3 p, f32 yaw, int hp, int armed, int big, f32 dmg);
int peds_spawn_guide(Peds *ps, const char *driver, Vec3 p, f32 yaw); /* a figure that stands, turns to him, can't be hurt; slot or -1 */
void peds_clear_mobs(Peds *ps); /* all mobs and guides gone (and the dead near them) */
int peds_spawn_nursery(Peds *ps, int kind, Vec3 p, f32 yaw); /* 19-12: 0 a child of Redbeard's, 1 the pedagogue; slot or -1 */
void peds_clear_nursery(Peds *ps);
u32 peds_baby_face(int blink);
u32 peds_derp_face(int blink); /* the simpleton: square eyes that look each their own way, an open mouth, dribbling */
int peds_spawn_army(Peds *ps, Vec3 p, f32 yaw, int hp, int kind); /* 16-12: a knight of the army (kind 0..: which knight figure, -1: the king, bigger); slot or -1 */
void peds_showcase(Peds *ps, Vec3 p, f32 yaw); /* 21-12, test BRW_SHOWCASE: spear + shields in a row */
int peds_voice(const Peds *ps, int i, int *angry); /* which voice group speaks for pedestrian i, and whether it is in a fighting mood */
/* an angry driver gets out of his car at p and goes for Redbeard; returns the ped index or -1 */
int peds_angry_driver(Peds *ps, Vec3 p, Vec3 dir, const char *driver, int armed); /* armed 0: runs away instead */
/* Redbeard taunts: people nearby either come for him (50 %) or taunt back (50 %) */
void peds_taunted(Peds *ps, Vec3 hero, f32 radius);
/* the standing (alive, calm) post person of this role nearest to p within range, or -1 */
int peds_near_post(const Peds *ps, const World *w, Vec3 p, int role, f32 range);
/* grab: the nearest person in front of `at` within range (not his soldiers) is lifted up; -1 = nobody */
int peds_grab(Peds *ps, Vec3 at, Vec3 fwd, f32 range);
int peds_snatch(Peds *ps, int i);                /* somebody else than Redbeard lifts him up (peds_hold, peds_throw): 1 */
void peds_hold(Peds *ps, int i, Vec3 p, f32 yaw); /* while held: where */
int peds_blow(Peds *ps, int i, const World *w, Vec3 dir, f32 out, f32 up, f32 dt); /* the tornado: thrown away, never hurt (1); a boss is pushed back (2); 0: not him */
void peds_throw(Peds *ps, int i, Vec3 vel);       /* let go: flies, bounces, hurts on the first hard knock */
/* a policeman gets out of a police car at p and goes for Redbeard; returns the ped index or -1 */
int peds_spawn_cop(Peds *ps, Vec3 p, f32 yaw);
int peds_spawn_soldier(Peds *ps, Vec3 p, f32 yaw, int hp); /* the military (military.c): cop 2, a minigun; walks to `goal` until `hostile` */
int peds_spawn_bomber(Peds *ps, Vec3 road, f32 road_yaw, f32 side); /* 20-12: the race's dynamite activist on the road (slot or -1) */
void peds_bomber_blow(Peds *ps, int i);   /* 20-12: he blows up where he is (a racer drove into him) */
int peds_spawn_amb_driver(Peds *ps, Vec3 p, f32 yaw); /* 16-12: the ambulance's driver (white shirt, white trousers), seated */
int peds_spawn_bait(Peds *ps, Vec3 p, f32 yaw, int police); /* rescue.c: an ambulance man / an officer against the zombies */
int peds_spawn_medic(Peds *ps, Vec3 p, f32 yaw);           /* 16-12: an ambulance man (-1: no figure / no slot) */
int peds_revive(Peds *ps, const World *w, int c);          /* 16-12: corpse c up on his feet again (the ped index, -1: no slot) */
/* a pirate let out of a cage at p: says thanks and runs home to the base (goes when he gets there) - slot or -1 */
int peds_spawn_freed(Peds *ps, Vec3 p, Vec3 home);
/* a raider (raids.c): faction 0 admirals, 1 islanders, 2 Basil's men; marches on `goal`, attacks `against` (Ped.raider) */
int peds_spawn_raider(Peds *ps, int faction, Vec3 p, Vec3 goal, int against);
void peds_ignite(Peds *ps, int i); /* the flamethrower: on fire, screaming, running about - dead after ~5 s */
/* the activists' signs and the blockade's banner as things that can be smashed (drive.c smash_signs): where each is drawn */
int peds_sign_at(const Peds *ps, int i, Mat4 *m, struct Model **model); /* the sign ped i holds up (0: none) */
int peds_banner_at(const Peds *ps, Mat4 *m);                     /* the banner standing across the road (0: none) */
void peds_banner_smashed(Peds *ps);                              /* it is gone - the sit-in is over */
void peds_slime(Peds *ps, int i); /* into the slime: green, screaming, running about, then dead (PEV_SLIME) */
void peds_convert(Peds *ps, int i); /* the pirate musket: a friendly pirate (PEV_CONVERT: smoke + ARRR) */
void peds_freeze(Peds *ps, int i, f32 t); /* the freeze gun: an ice block for t seconds */

#endif
