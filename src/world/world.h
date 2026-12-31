/* World: placed model instances + collision mesh with a uniform XZ grid.
 * Generated at start-up by worldgen.c (+ the files in gen/). */
#ifndef BRW_WORLD_H
#define BRW_WORLD_H

/* round 57: the portals (worldgen builds them, portal.c draws the swirl and takes you through): 3x wide - cars fit */
#define PORTAL_HALF 15.0f /* half width of the opening */
#define PORTAL_POSTH 6.0f /* the posts' height: the arch's centre (the arch's inner top = PORTAL_POSTH + PORTAL_HALF) */

#include "../asset/model.h"
#include "../core/vmath.h"

#define MAX_WALK 6000 /* pedestrian lane points (city pavements + island pavements) */
#define MAX_POSTS 416 /* people at fixed places: gangs, sellers, shopkeepers and customers */

#define MAX_GSHOP 48 /* the gun shops' weapons (3 shops x 10) + the power-up shop's 5 */
#define MAX_PATROL 5
typedef struct {
    Model *model;
    Model *lod;     /* optional coarse version used beyond lod_dist */
    f32 lod_dist;
    Mat4 xf;
    Vec3 pos;
    f32 radius;
    int hidden; /* broken (a car drove through it) */
} WorldInst;

/* Terrain heightfield (procedural districts): heights on a regular XZ grid.
 * Ground, walls (steep terrain) and camera rays all respect it. */
typedef struct {
    f32 x0, z0, cell;
    int nx, nz;      /* vertex counts */
    f32 *h;          /* nx*nz heights */
    u8 *roof;        /* optional: 1 = rock over a tunnel, ignored by collision */
} HeightField;

typedef struct { u16 a, b, c, surf; } CollTri;
enum { BUILD_CANNON, BUILD_DRAGON, BUILD_SINGER, BUILD_MINIGUN, BUILD_SNIPER, BUILD_SHIP, BUILD_SPEAKER, BUILD_RADIOHOST, BUILD_FENCE, BUILD_GANTRY, BUILD_NEST, BUILD_TYPES }; /* NEST: 20-12, a minigun pirate behind a ring of sandbags in the base */ /* GANTRY: 20-12, a minigun pirate up on a metal gantry over the base's far road */ /* FENCE: 18-12, the base's see-through fence (basefence.c) */ /* SPEAKER: round 72, the party house's power-up (bought) */ /* buildable things (dragon: the flying dragon by the knights' castle, round 39) */
enum { WSPOT_MUSKET, WSPOT_PISTOL, WSPOT_SLIME, WSPOT_FREEZE, WSPOT_FLAME, WSPOT_SAW, WSPOT_BOW, WSPOT_PISTOL5, WSPOT_COUNT }; /* World.wspot kinds */
#define MAX_BUILDS 16
#define MAX_CUSTOM 20
enum { CUST_GUN, CUST_POWER, CUST_BURGER, CUST_ICE, CUST_CLOTHES, CUST_GYM, CUST_WIND, CUST_WC };
#define MAX_CHESTS 32 /* (16-12: + 10 in the dungeon) */ /* (round 59: 12 -> 16, the Blacktron base) */ /* (8 until round 30: the pyramid top got one) */
/* what the gun shops and the sellers' menus have, {weapon (combat.h WPN_*), gold}: pistol, bow, musket, chainsaw, laser on the back
 * table, minigun, bazooka, slime, freeze, flamethrower on the middle one */
#define GUN_WARES {{1, 2}, {2, 2}, {7, 2}, {11, 2}, {6, 4}, {3, 7}, {5, 7}, {8, 4}, {9, 7}, {10, 7}}
#define NGUN_WARES 10
enum { POST_VENDOR, POST_GANG, POST_SHOPKEEPER, POST_CUSTOMER, POST_MERCHANT, POST_SEAT, POST_SMITH, POST_OCTAN, POST_PAINTER, POST_ICEMERCH, POST_RECRUITER, POST_TAILOR, POST_MECHANIC, POST_CARBUILDER, POST_DANCER, POST_DJ, POST_CLOCKMAKER, POST_RADIOTECH, POST_ARMORER, POST_TEACHER, POST_PLATER, POST_COP, POST_ARTPAINTER /* the painter who lets one draw the car's pattern */, POST_WINDMAN /* sells the tornado power-up */ }; /* COP: 18-12, the officers at the police station (police on the beat who stand there) */ /* PLATER: 16-12, the number plate shop (an Octan man) */ /* TEACHER: 16-12, the maths school */ /* ARMORER: 16-12, the armour smith by the knights' castle */ /* RADIOTECH: 16-12, Radio Bricks' technicians */ /* CLOCKMAKER: round 73, sells slow time */ /* DANCER/DJ: round 72, the party house */ /* MECHANIC: round 70, Octan people strolling round the workshop */ /* TAILOR: round 65, the clothes shop (Redbeard's outfit) */ /* RECRUITER: round 62, the barracks (design your own soldier) */ /* ICEMERCH: round 58g, the Ice Planet soldier seller in the dome */ /* PAINTER: the paint shop */ /* OCTAN: the petrol station man (helicopter conversion) */ /* SMITH: sells the bazooka */ /* SEAT: someone sitting on a bench */

typedef struct {
    Vec3 pos;      /* trigger center */
    f32 radius;
    int target;    /* index into worlds.txt */
    Vec3 exit_pos; /* where you come back out */
    Vec3 exit_fwd;
} Portal;

typedef struct {
    WorldInst *inst;
    int ninst;
    const Vec3 *verts;
    CollTri *tris; /* surf can change at run time (smashed props) */
    Vec3 *tri_n; /* precomputed unit normals */
    int ntris, nsurf;
    const char (*surf_names)[16];
    u8 *surf_solid; /* 0 = drive-through trigger (go_thru, checkpoints...) */
    /* collision grid over XZ */
    f32 gx0, gz0, cell;
    int gw, gh;
    u32 *cell_first; /* gw*gh+1 prefix offsets into cell_tris */
    u16 *cell_tris;
    Vec3 spawn, spawn_fwd;
    Vec3 spawn_hero; /* where Redbeard stands at the start (looking at the car at spawn); y 0 = beside the car */
    Vec3 bmin, bmax;
    Portal *portals;
    int nportals;
    u32 sky_rgb;
    Vec3 test_ramp; /* run-up start in front of a stunt ramp (for tests) */
    struct { Vec3 center; f32 half; const char *name; } zones[8]; /* named places (HUD): the last one that fits wins */
    int nzones;
    HeightField hf[2]; /* up to two terrain patches; nx == 0 = unused */
    Vec3 test_pts[12], test_dirs[12]; /* points along generated roads (automatic tests) */
    Vec3 *lane;  /* road centre points for traffic: every road one after the other (lroad says where each starts) */
    struct { int first, n, loop, end_road[2], end_s[2]; } lroad[16]; /* the roads in `lane` (0 = the ring, a loop); an end that
                                                                       * meets another road: end_road/end_s there, else -1 (turn round) */
    int nlroad;
    int ip_lroad; /* round 55: the Ice Planet's ring road in lroad (-1: none) - only Ice Planet cars drive it, and they stay on it */
    /* the traffic's road network (round 37), separate from the road meshes: every junction where a road's end meets another
     * road (main road + its sample, side road + which end) - cars turn off there or come back onto the main road */
    struct { short main, s, side, end; } tj[32];
    int ntj;
    /* lava (volcano): a lake and a stream of points with widths; touching it = back to safety */
    Vec3 lava_c;
    f32 lava_r, lava_y;
    Vec3 lfall[2], lfall_side[2]; /* two lava falls from the volcano tunnel's roof (road point, unit vector across the road) */
    f32 lfall_h;                  /* their height (the arch) */
    int nlfall;
    Vec3 lava_pts[80];
    f32 lava_w[80];
    int nlava;
    Vec3 *walk;  /* pedestrian lanes: pavement centre points; walk_brk[i] = no path from i to i+1 */
    u8 *walk_brk;
    int nwalk;
    u8 bch_on[(MAX_WALK + 7) / 8]; /* a bit per lane point: on the sand of the beaches (only the bathers walk there) */
    /* crowded places (market): walk points [hot_first, hot_first+hot_n) get extra pedestrians */
    Vec3 hot_c[4];
    int hot_first[4], hot_n[4], nhot;
    /* ladders you can climb (walk into them): bottom / top centre, horizontal direction the climber faces from */
    Vec3 lad_bot[48], lad_top[48], lad_out[48];
    f32 lad_hw[48];
    u8 lad_down[48]; /* 16-12: can be grabbed from the top too (walk into it over the edge: he climbs down - the dungeon's) */ /* half its width (0: a narrow one) - it can be grabbed anywhere across it */
    /* small street props a car can smash (lamps, flags, crates, barrels): instance + its collision triangles */
    struct { Vec3 p; f32 r, wait; int inst, t0, nt, kind; } brk[1600]; /* kind: 0 fixed, 1 can be picked up and thrown, 2 a barrel (blows up cars) */
    int nbrk;
    int nlad;
    /* people at fixed places: weapon seller, admiral gang on the fort, shopkeepers and their customers */
    struct { Vec3 pos; f32 yaw; u8 role, group, armed, pad; } posts[MAX_POSTS];
    int nposts;
    Vec3 patrol_c[MAX_PATROL]; /* gang cars drive round these circles (fort, islander camp) */
    f32 patrol_r[MAX_PATROL];
    f32 patrol_sq[MAX_PATROL]; /* > 0: round-cornered square of this half size instead (the fort: clear of its corner towers) */
    u8 patrol_grp[MAX_PATROL];
    int npatrol;
    Vec3 pu_spot[32]; /* fixed power-up places (the top of Sabre Island's tower: a reward for the climb) */
    int npu_spot;
    u8 pu_type[32]; /* round 69: 0 = the mix, else always that kind (combat.h PU_*: the witch's tree)*/
    Vec3 chests[MAX_CHESTS];  /* money safes in the gang bases ({X} and a sum: SAFE_GOLD, safe.c) */
    int nchests;
    Vec3 lamps[700]; /* street lamp bulbs: they glow at night */
    short lamp_brk[700]; /* brk index + 1 of the lamp post (smashed: dark), 0 = none */
    int nlamps;
    Vec3 flamp[48], flamp_pool[48]; int nflamp; /* 22-12: a lamp over the door of every shop / special house (bulb, its light on the
                                                 * pavement) - lit at night */
    int nlane;
    int ntest;
    f32 sea_level;     /* below this inside a terrain patch you are in the water */
    Vec3 witch_pot;    /* 16-12: the soup's surface in the witch's cauldron (y 0 = none) - giga.c */
    u8 *gmat;          /* 16-12 (footsteps): per hf[0] vertex, bit 0 = road/pavement, bit 1 = sandy ground (NULL: none) */
    /* things Redbeard can buy and have built (a pirate cannon ...): see-through with a price tag until bought */
    struct { Vec3 pos; f32 yaw, aim, reload; int type, cost, bought, inst, ghost, post, extra; Model *tag; } builds[MAX_BUILDS]; /* extra: a second instance shown when bought (the fence itself), -1 none */
    /* round 36: the four treasures (crown, knight's sword, admiral's hat, magic idol; y = 0: none), the treasure table
     * in the pirates' base, and the cages with captured pirates (cage_post: the base post a freed one moves into,
     * locked with posts[].pad bit 4 until the game sets cage_freed) */
    Vec3 treasure_at[4];
    Vec3 table_c; f32 table_yaw;
    Vec3 cage[12]; int ncage; int cage_post[12]; u8 cage_freed[12]; /* (20-12: 6 + 3 on roofs) */
    Vec3 plate_c; /* 16-12: the number plate shop's garage floor (y = 0: none) */
    /* 16-12: the public toilet (toilet.c) - where he stands / sits at the sink, the toilet and the urinal, which way he
     * faces there (unit), and the middle of the wall the urinal hangs on (its splashes) */
    /* 19-12 (3: a big mirror he can see himself in): the toilet's frame (local -> world), its floor height (local y), the
     * mirrored room behind the mirror (drawn reflected) and the wall with the mirror's hole + the sink (drawn again over it) */
    struct { Vec3 at[3], dir[3], wall; Mat4 xf; f32 by; } wc[2]; int nwc; /* (in the town and beside Radio Bricks) */
    struct Model *wc_room, *wc_front; /* (one pair for both, made at the first one's floor height wc[0].by) */
    Vec3 fort_c, gov_post; f32 gov_yaw; int fort_on; /* 22-12: the admirals' fort - Governor Broadside's home (governor.c), his spot on the guard house's roof */
    Vec3 chief_c; int chief_on; /* 19-12: the islanders' camp, in front of the hut - where their chief sets off (chief.c) */
    int kg_on; Vec3 kg_c, kg_ax, kg_az, kg_glass[4]; /* 19-12: Rødskæg Børnehave - the floor's middle, the local x / z axes (world; -z = the
                                                          * glass front), the glass's 4 corners (gen/kindergarten.c, game/kindergarten.c) */
    Vec3 bank_at[2]; int bank_on; Vec3 bank_c[2], bank_ax; /* (bank_c/ax: the whole counter + clerk area - bank_near) */
    /* 19-12: Rødskæg Bank - where he stands at the counter to pay in (0) / take out (1) (gen/bank.c, bank.c) */
    Vec3 gym_at[2], gym_dir[2]; int gym_on; /* 18-12: PIRATFITNESS - where he stands to lift (0) / run on the treadmill (1), facing */
    Vec3 paint_c, art_c; /* the paint shop's garage floor (a car standing within 12 of it gets the paint; y = 0: none) */
    Vec3 base_c, base_ax; /* the pirates' base: centre and its model's x axis (ground plane) */
    f32 base_ha, base_hb; /* 18-12: its palisade's half lengths along base_ax / across (basefence.c) */
    int parrot; /* the parrot on the pirates' base roof: its index in brk + 1 (0 = none) */
    Vec3 base_fl[160]; /* 18-12: the see-through fence's ring just inside the palisade, kept off the roads and pavements (y: the ground's
                        * height is found in the game); 16 pieces of 10 steps, base_fl[s*10 .. s*10+10] (wrapping) */
    Vec3 sign_at; f32 sign_yaw;
    Vec3 math_p; int math_on; /* 16-12: the maths school - where he stands at the board (gen/buildings.c math_school, mathclass.c) */
    Mat4 psign_xf; Vec3 psign_c, psign_pc; int psign_on; /* 18-12: the painted sign over the street (gen/paintsign.c, game/paintsign.c) */
    Vec3 pol_car[2]; f32 pol_car_yaw[2]; int npol_car; Vec3 pol_c; /* 18-12: the police station's two parked police cars, its forecourt (gen/police.c) */
    Vec3 pk_car[16]; f32 pk_yaw[16]; int npk_car; /* 16-12: cars parked in the car park house (gen/parkhouse.c) */
    /* 16-12: the dungeon (gen/dungeon.c): the shaft's top middle, its box, the underground model, the torches */
    Vec3 dun_c, dun_min, dun_max; int dun_inst; Vec3 dun_torch[40]; int ndun_torch;
    /* 19-12: the new dungeon (gen/dungeon.c builds it, game/dungeon.c runs it): a ladder in the pyramid's chamber down to the hall
     * (Johnny Thunder, a portal), and the wave room (one room, its cover pieces switched on and off per wave) */
#define DG_OBS 14
    int dg_on, dg_lad_pyr, dg_lad_hall, dg_i0, dg_i1; /* (ladders: World.lad index; dg_i0..dg_i1: the instances down there) */
    f32 dg_pyr_y, dg_hall_y, dg_ar_y, dg_ar_r;
    Vec3 dg_pyr_out, dg_pyr_sky, dg_hall_in, dg_jt, dg_hall_portal, dg_ar_c, dg_ar_in, dg_ar_portal, dg_ar_exit, dg_exit_sign;
    int dg_nob, dg_ob_inst[DG_OBS], dg_ob_t0[DG_OBS], dg_ob_nt[DG_OBS];
    Vec3 dg_ob_min[DG_OBS], dg_ob_max[DG_OBS];
    Vec3 bill_at, bill_p; f32 bill_yaw; int bill_on; Vec3 bill_lamp[6]; /* 16-12: the billboard (board's bottom middle, platform middle, its lamps) */
    /* 18-12 (speed, GTA's interiors): closed houses with one door in the local -z wall - a figure inside is not drawn from outside
     * (nor one outside from inside) unless the line of sight goes through the door. world_room_hides(). */
    struct { Vec3 c, ax, az; f32 hx, hz, y0, y1, door_hw, door_h; } rooms[8];
    int nrooms;
    int party_on;              /* round 72: the party house (buildings.c party_house; party.c: speakers, disco ball, the dance zone) */
    Mat4 party_xf;             /* its frame (local y = world y) */
    Vec3 party_c;              /* the dance floor's middle (ground floor) */
    Vec3 party_spk[2];         /* the two big speakers (feet, world), facing the house's -z */
    int party_inst[2];         /* their instances: breakable props (brk) - both smashed = the music stops, nobody dances */
    int dj_on;                 /* round 74: DJ Redbeard's club on the volcano (buildings.c dj_club, game/dj.c) */
    Mat4 dj_xf;                /* its frame (z = out over the slope) */
    Vec3 dj_booth, dj_front;   /* where the DJ stands / where you stand to take over the booth */
    Vec3 dj_c; f32 dj_hx, dj_hz; /* the crowd's box (hall + deck) in the frame's axes */
    Vec3 dj_eye, dj_look;      /* the camera while he is the DJ: behind him, over the crowd */
    Vec3 party_ball, party_deck; /* the disco ball; the DJ's turntables (between the two records) */ /* round 71: the blank sign in front of the base (Redbeard writes on it; y = 0: none), its front = (sin yaw, 0, cos yaw) */
    int nbuilds;
    /* the road network as a graph (for path finding: the police): a node every few road samples, links along the
     * roads and across the junctions (up to 4 per node) */
    /* the underground space base: centre of the cavern (floor level), radius of the round road in it, the hovering
     * spaceship (instance + where it hovers) */
    Vec3 ug_c;
    f32 ug_road_r, ug_r;
    f32 ug_cov; /* the ramp is a tunnel from this part of its length (0..1) on: UG_TOP over the road */
#define UG_TOP 12.0f
#define UG_HALF 11.0f /* (gen/spacebase.c UG_RW) */
    Vec3 ug_ra, ug_rb;
    Vec3 robin_car; f32 robin_car_yaw; int robin_on; /* round 69: Robin Hood's tree - his car parked at the foot */
    /* 16-12: Radio Bricks' studio (buildings.c radio_station; game/radiostation.c): the host at the mic (posts radio_post .. +2: host
     * sitting, 2 technicians), the studio props (brk radio_brk0 .. +radio_nbrk, the microphone first) and the barricade that comes
     * the second time (brk radio_bar0 .. +radio_nbar, hidden at the start) */
    int radio_out; Vec3 radio_lamp[14]; int nradio_lamp; /* the first of the two hosts outside (posts, 0: none), the bulbs round the big sign */
    int radio_on, radio_post, radio_brk0, radio_nbrk, radio_bar0, radio_nbar; Vec3 radio_c;
    /* 16-12: the gun shop (a town house you walk into): weapons on display, walk up to one and press X to buy it */
    Vec3 gshop_p[MAX_GSHOP]; u8 gshop_wpn[MAX_GSHOP], gshop_price[MAX_GSHOP]; int ngshop; /* (20-12: two gun shops; 22-12: three + the power-ups) */
    Vec3 house[96]; f32 house_top[96]; int nhouse; /* the houses: their middle on the ground, the highest point */
    Vec3 jet_desk; /* the jetpack shop's counter: it is sold there too */
    Vec3 armor_p; int armor_on; /* 16-12: the armour smith outside the knights' castle - where you buy (in front of the anvil) */
    Vec3 fish_p, fish_q; int fish_on; /* the ROTTEN FISH stand: the same (fish.c) */
    Vec3 taco_p, taco_q; int taco_on; /* the taco stand: where you buy, which way the queue goes from there (gen/buildings.c, taco.c) */
    f32 grave_hw[24]; /* half as wide as the stone is */
    Vec3 grave[24], cem_c; int ngrave; /* the cemetery: its headstones (foot, the front to -z), its middle (gen/cemetery.c) */
    struct { Vec3 front, door, in, till; u8 kind, wc; /* (CUST_WC: which of World.wc) */ } custom[MAX_CUSTOM]; int ncustom; /* where people on the street go shopping (CUST_*, game/shopping.c): outside, just inside the door, at the goods, whoever serves */
    Vec3 ice_p[4]; int nice; /* the beaches' ice cream stands: where you buy (gen/beach.c) */
    Vec3 burger_p; int burger_on; /* 16-12: MC PIRAT, the burger bar - where you buy (in front of the counter) */
    int radio_build, radio_pirate; /* 16-12: the pirate host to buy while Radio Bricks is off the air (World.builds), 1 = pirate radio on */
    Vec3 robin_radio; int robin_radio_on;            /* round 75: a radio on a table up on his platform (the radio's clips) */
    Vec3 dragon_home; /* round 39: where the dragon stands (for sale, then a vehicle - dragon.c) */
    f32 dragon_yaw;
    Vec3 ship_home; f32 ship_yaw; /* round 53: the Ice Planet spaceship's place (for sale, then a vehicle - spaceship.c) */
    Vec3 music_at; f32 music_yaw; /* round 53: the music player by the planet's portal (always playing - spaceship.c) */
    /* weapons waiting at fixed spots (turning, a yellow arrow over them), back a while after they were taken:
     * the pirate musket on the hideout, a pistol on its end block, the slime pistol on the pyramid, the freeze pistol
     * on the Sabre tower */
    struct { Vec3 p; int kind; } wspot[16]; /* (18-12: 16 - the police station's pistol was the 13th) */ /* kind: WSPOT_* */
    int nwspot;
    Vec3 pirate_home;
    Vec3 statue_base, statue_emb; f32 statue_yaw; int statue_on; /* 20-12: the gold statue: its plinth's top, the emblem (X), facing (gen/statue.c) */
    Vec3 race_flag, race_pod[3]; f32 race_pod_yaw; int race_on; /* 20-12: the island race's start flag, the podium's step tops (1st, 2nd, 3rd), facing (gen/race.c) */
    Vec3 gantry_top; f32 gantry_yaw; /* 20-12: the minigun gantry - where its pirate stands (on the beam's middle), the beam's direction */
    Vec3 gar_c, gar_u; f32 gar_hu, gar_hv;
    Vec3 gdoor_o; f32 gdoor_hw, gdoor_h; int gdoor_t0, gdoor_nt; /* round 70: its glass door (top middle of the opening, half width, height;
                                                                * collision tris: wall while shut, go_thru while open - drive.c) */ /* round 70: inside the Octan workshop (a car parked there is kept/saved like the car park; hu 0: none) */
    Vec3 park_c, park_u; f32 park_hu, park_hv; /* the car park in the pirates' base (centre, its long axis, half sizes; hu 0: none) */ /* the pirates' base (y = 0: none): it is safer round here */ /* the knights' island: the dragon flies round here (y = 0: none) */ /* the ramp / tunnel down to it: from (top) to (bottom) */
    Vec3 hpad[4]; int nhpad; u8 hpad_roof[4]; /* helicopter pads: in the pirates' base and on two roofs (what stands on them is kept, like the car park) */
    int ufo_inst;
    int dish_inst[4], ndish; f32 dish_s[4]; Vec3 dish_p[4], dish_c[4]; /* (dish_c: the model's middle - the turning axis goes through it) */ /* round 57: Ice Planet satellite dishes (racec1r3/dish 16) the game turns round */
    Vec3 ant_tip[4]; int nant; /* round 57: the glowing orange antennas outside the dome (their tips glow) */
    Vec3 ufo_pos;
    /* round 51: portals (floor centre of the opening; it faces +-z, you come out on its +z side): 0 = the space base
     * (off until the Ice Planet man opens it - portal.c), 1 = on the Ice Planet (always on) */
    Vec3 portal_p[2];
    int nportal;
    Vec3 portal_f[2]; /* round 57: each portal's forward (its exit side; the opening runs across it) */
    /* the Ice Planet: a half sphere in the sky (flat top at planet_c.y), drawn by the game (always visible: no fog,
     * a coarse model far away pulled in front of the far plane), not a world instance; its collision is in tris */
    Model *planet_m, *planet_lo;
    Vec3 planet_c;
    f32 planet_r;
    /* round 54: the planet's landscape - the ring road's centre line (a loop, its cars: iceplanet.c), the orange dome
     * (its see-through shell is drawn last by the game), the secret cave's room (floor centre) */
    Vec3 *ip_road;
    int nip_road;
    Model *dome_m;
    Vec3 dome_c;
    Vec3 dome_glow; /* round 55h: the orange crystals on a table in the dome - the game draws their glow here (y 0 = none) */
    f32 dome_r;
    Vec3 ip_cave;
    /* round 59: the Blacktron base on the Ice Planet (a grey moon plate with two see-through neon shields; y 0 = none):
     * bt_xf = its frame (x along the plate, z = front, towards the planet's middle), bt_shield_m = the shields (local,
     * drawn see-through by the game), bt_gate = where new Blacktron walk out, bt_glow = the shields' middles, bt_ant = antenna tips */
    Vec3 bt_c, bt_gate, bt_glow[2], bt_ant[2];
    Mat4 bt_xf;
    Model *bt_shield_m;
    Vec3 *rnode;
    short (*rlink)[4];
    u8 *rnlink;
    int nrnode;
    /* 21-12: the mine (game/mine.c owns the grid, gen/mine.c the ladders): MINE_W x MINE_D cells of MINE_CS, floor MINE_Y0, ceiling
     * MINE_Y0 + MINE_H; a cell: 0 air, 1..MINE_SOLID solid (a block, gold/weapon inside, TNT, a chest), 0x80 | n the air of cave n
     * not reached yet. world.c: its own floor, walls and ray hits (no collision triangles - the blocks go away) */
    u8 *mine;
    int mine_lad_top, mine_lad_in;   /* the ladder down behind the knights' castle, the ladder up by the mine's back wall */
    Vec3 crush_c, crush_stand; f32 crush_yaw; /* 21-12: the car crusher - the plate's middle (y 0: none), where he stands, a car's heading in */
    Vec3 mine_top, mine_out;         /* the pit's floor level there; where he comes up (beside the pit) */
} World;
#define MINE_W 160
#define MINE_D 160
#define MINE_CS 4.0f
#define MINE_X0 (-1100.0f)
#define MINE_Z0 (100.0f)  /* the back wall (the ladder up), the mine goes on towards +z */
#define MINE_Y0 (-300.0f)
#define MINE_H 12.0f
#define MINE_SOLID 0x7f

/* After verts/tris/surf_names are set: normals, solid flags and the collision grid. */
void world_finalize(World *w, Arena *a);
/* Procedural open world: LEGO City + themed districts with portals to the
 * ripped tracks named in `names` (worldgen.c). */
World *world_generate(Arena *a, const char *root, const char (*names)[64], int nworlds);
/* 1 if the sphere intersects the view frustum of view_proj. */
int frustum_sphere(const Mat4 *view_proj, Vec3 center, f32 radius);
/* Draws visible instances. view_proj is used for frustum culling. */
void world_cutaway(int on, Vec3 eye, Vec3 hero); /* 18-12: the title screen: what the drone flies through / stands between it and him */
void world_draw_faded(void); /* ... is drawn see-through here: late in the 3D picture (after the figures), depth writes off */
void world_draw(const World *w, const Mat4 *view_proj, Vec3 eye, f32 max_dist, u32 *drawn);
void world_drawstats(void); /* test: the next frame logs which models cost the draw calls */

typedef struct {
    f32 y;
    Vec3 n;
    int surf;
} GroundHit;
/* Highest solid floor at (x, z) below `from_y`. Returns 0 when nothing is hit. */
int world_ground(const World *w, f32 x, f32 z, f32 from_y, GroundHit *hit);
/* Pushes sphere out of solid steep triangles (walls). Returns number of contacts;
 * *push_n receives the summed push normal. */
int world_push_sphere(const World *w, Vec3 *center, f32 r, f32 max_normal_y, Vec3 *push_n);

/* Segment a->b vs solid collision triangles: fraction of the first hit (1 = clear). */
f32 world_raycast(const World *w, Vec3 a, Vec3 b);

/* 14-12: something standing on the Ice Planet's top can't be seen from below its top (the body hides it) - far off the planet is
 * drawn shrunk without depth writes, so such things must be skipped or they show through it */
static inline int world_planet_hides(const World *w, Vec3 eye, Vec3 p) {
    if (!w || !w->planet_m || eye.y > w->planet_c.y - 4.0f || p.y < w->planet_c.y - 40.0f) return 0;
    f32 dx = p.x - w->planet_c.x, dz = p.z - w->planet_c.z, r = w->planet_r + 25.0f;
    return dx * dx + dz * dz < r * r;
}

int world_room_hides(const World *w, Vec3 eye, Vec3 p); /* p: a figure's feet */
void world_add_room(World *w, const Mat4 *xf, f32 hx, f32 hz, f32 y0, f32 y1, f32 door_hw, f32 door_h); /* xf: local y = world y */

/* Terrain height at (x,z): 1 if inside a heightfield (writes *h and optionally the normal). */
int world_terrain(const World *w, f32 x, f32 z, f32 *h, Vec3 *n);
f32 world_sea_out(const World *w, Vec3 p); /* how far out past the edge of the sea; 0: over the terrain */
int world_in_lava(const World *w, Vec3 p);
int world_terrain_ex(const World *w, f32 x, f32 z, f32 *h, Vec3 *n, int *roof); /* roof: tunnel rock */
f32 hf_get(const HeightField *f, f32 x, f32 z); /* bilinear, clamped to the patch */

/* 21-12: inside the mine's box */
static inline int world_mine(const World *w, Vec3 p) {
    return w->mine && p.y > MINE_Y0 - 6.0f && p.y < MINE_Y0 + MINE_H + 8.0f && p.x > MINE_X0 - 4.0f && p.x < MINE_X0 + MINE_W * MINE_CS + 4.0f &&
           p.z > MINE_Z0 - 4.0f && p.z < MINE_Z0 + MINE_D * MINE_CS + 4.0f;
}
/* the mine's cell at (x, z): solid (1..) or air (0); outside the grid: solid (its walls) */
static inline int world_mine_solid(const World *w, f32 x, f32 z) {
    int ix = (int)floorf((x - MINE_X0) / MINE_CS), iz = (int)floorf((z - MINE_Z0) / MINE_CS);
    if (ix < 0 || iz < 0 || ix >= MINE_W || iz >= MINE_D) return 1;
    u8 c = w->mine[iz * MINE_W + ix];
    return c && c <= MINE_SOLID;
}
/* 16-12: inside the dungeon (under the grass: below its shaft's top) - 21-12: or the mine */
static inline int world_dungeon(const World *w, Vec3 p) {
    if (world_mine(w, p)) return 1;
    return w->dun_max.y != 0 && p.x > w->dun_min.x && p.x < w->dun_max.x && p.z > w->dun_min.z && p.z < w->dun_max.z && p.y > w->dun_min.y && p.y < w->dun_max.y;
}

static inline int world_on_beach(const World *w, int i) { return w->bch_on[i >> 3] >> (i & 7) & 1; }
#endif
