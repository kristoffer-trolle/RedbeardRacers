/* On-foot minifig: rigid-skinned model + skeleton, procedural walk cycle,
 * swapping face expressions, simple character controller. */
#ifndef BRW_ACTOR_H
#define BRW_ACTOR_H

#include "../asset/model.h"
#include "../asset/skeleton.h"
#include "../world/world.h"

enum { EXPR_DEFAULT, EXPR_ANGRY, EXPR_HAPPY, EXPR_BLINK, EXPR_COUNT };

typedef struct {
    Model *model;
    Skeleton *skel;
    Vec3 pos; /* feet */
    f32 yaw;
    Vec3 vel; /* units/s, Source-style movement */
    f32 speed; /* horizontal speed (derived, for animation) */
    int on_ground;
    f32 walk_phase, anim_time;
    /* stop-motion (round 41): the pose is taken a few times a second (brick-film style), held in between */
    int tick;
    int by_phase; /* the next pose's legs follow walk_phase itself (the treadmill, set before every actor_animate) */
    int step; /* walking: which of the four poses of a stride (leg forward, hop, other leg, hop) */
    f32 tick_off, held_phase, held_amt, held_time, look, look_to, look_t, held_aim, held_punch, held_cheer, held_wave;
    /* round 68: the last pose's key - unchanged = bones[] are still right, the skeleton maths is skipped (most frames) */
    int pk_tick, pk_flags;
    f32 pk_hold2, pk_hip;
    const void *pk_skel;
    /* bones driven procedurally (-1 when missing) */
    int b_root, b_thigh[2], b_knee[2], b_shoulder[2], b_elbow[2], b_wrist[2], b_waist;
    int b_upright[4]; /* waist, chest, neck, head-dummy: straightened */
    f32 hip_height;
    int feet_fixed; /* hip height corrected so the soles touch the ground */
    f32 aim;        /* 0..1: right arm raised straight forward (pistol) */
    f32 arm_in;     /* eating: that arm turned in, so far (radians) - its hand before the mouth; the pose follows at once, not in steps */
    f32 punch;      /* 0..1: right arm thrust (fist) */
    f32 wave;       /* 0..1: the right arm up, waving to somebody */
    f32 cheer;      /* 0..1: both arms thrown up in the air (taunting) */
    f32 flop;       /* 0..1: fallen flat on his face (noob.c) */
    int dance;      /* round 72: dancing (1..4 = the move), to dance_beat (beats, the party music's) */
    f32 dance_beat;
    f32 hold2;      /* 0..1: both arms forward, holding something in both hands (round 55h: the chainsaw) - punch swings it */
    f32 swim;       /* 0..1: lying on the belly in the water, arms going round (crawl) */
    int sit;        /* sitting (on a bench): thighs forward, shins down; 2 = on the ground, legs straight out (round 69: blockade), 3 = lying on the back, feet at pos */
    int on_ladder;  /* ladder index + 1 while climbing (0 = not) */
    f32 speed_mul, jump_mul; /* power-ups (0 = normal) */
    f32 jet;        /* the jetpack (jetpack.c): > 0 = the height it climbs to; `jump` held: up */
    int jetting;    /* (it burns right now) */
    f32 boss_k;                   /* 20-12: != 0: walks/runs this much faster (the event bosses, BOSS_SPEED_K) */
    /* grafted upper body: a seated racer driver (admiral, islander...) on this figure's legs */
    const Model *upper;
    const Mat4 *upper_bones;
    int upper_nb;
    struct Model *upper_neck; /* 19-12: a yellow neck under a lifted driver's head (bk, pm, rk: their heads sat down in the torso) */
    Vec3 upper_root;      /* the driver's pelvis in its own model space */
    int upper_arm[2];     /* its arm bones (arm_l, arm_r; -1: none) - they held the steering wheel: hung down and swung (round 41) */
    unsigned long long keep_mask; /* bones of this figure that stay visible (legs) */
    unsigned long long leg_mask;  /* leg bones (power-up: long legs) */
    struct Model *head;           /* our own minifig head (custom/head.brm) drawn on b_head instead of rr1's racing helmet */
    u32 head_tex[2];              /* its face: default, blink (0: the head model's own) */
    u64 head_hide;                /* other figures (guy1 ...): their own head + hair bones, hidden under a driver's head */
    u8 alpha;                     /* 0 = solid; else drawn see-through with this alpha (r_skin_alpha) */
    f32 helmet_over;              /* > 0: rr1's racing helmet stays, scaled this much, over our head (the helmeted policeman) */
    struct Model *cap;            /* round 69: a cap on our head (actor_cap_model; head space like the visor) */
    u8 head_capsp;                /* 24-12: head is in our head's space (a driver-builder part's own head): drawn as the cap */
    Mat4 cap_xf; u8 cap_xf_ok;    /* (our head baked onto another figure by put_head: head-model space -> the head bone's space) */
    struct Model *visor;          /* round 58: a see-through visor in front of our head (actor_visor_model; drawn last, no depth write) */
    f32 head_s;                   /* round 66: > 0: our head this much smaller/bigger (a designed soldier's 'small head' mod) */
    u8 head_raw;                  /* head is already in the head bone's space (a driver's head + hat: actor_set_driver_head) */
    int b_head, b_helmet_face;    /* rr1: the helmet bone and the little face bone (both hidden when there is a head) */
    int b_hide;                   /* a bone drawn shrunk to nothing (-1: none): Rocket Racer's spare head 'object02' stuck out
                                   * as a yellow lump behind the shoulder of every rr1 figure */
    f32 leg_stretch;              /* > 1: legs this many times longer */
    f32 draw_scale;               /* > 0: whole figure scaled (power-up: giant) */
    f32 draw_wide;                /* > 0: also this much wider / deeper than tall (big figs: 2 tall x 1.5 = 3 wide) */
    struct Model *armor; int armor_bone; /* 16-12: the knight's armour over the chest (actor_armor_model; NULL = none) */
    f32 idle_t; /* 18-12 (speed): standing still on the ground this long - the wall/ground tests are skipped (rechecked every 0.5 s) */
    f32 arm_k, leg_k; /* 18-12 (PIRATFITNESS, gym.c): > 0 = the arms / the legs this much thicker (never longer when hanging) */
    f32 fat_body, fat_legs, fat_head; /* 16-12 (the burgers): > 0 = the belly / the legs / the head this much wider and deeper (never
                                   * taller); the arms move out with the belly. 0 = off */
    Model *metal;                 /* untextured silver copy (power-up: invincible) */
    int metal_on;
    u32 tint;                     /* != 0: drawn in this colour (slime) */
    u32 paint;                    /* 20-12: != 0: the clothes shop's FARVE - all of him (hat too) this colour, under a slime tint */
    u8 hot;                       /* a red face (a spicy taco: taco.c) */
    u32 leg_tint;                 /* 16-12: != 0: only the legs in this colour (the toilet: trousers off - bare yellow minifig legs) */
    int own_tex; /* model header copied (retextured figure) */
    f32 ladder_t;   /* 0 = bottom .. 1 = top */
    /* faces */
    int face_mat;
    u32 face_tex[EXPR_COUNT];
    int expr;
    f32 expr_timer, blink_timer;
    BonePose pose[MAX_BONES];
    Mat4 bones[MAX_BONES];
} Actor;

/* model_rel: .brm path; skeleton is the .brs next to it. face_prefix e.g. "cr_" */
void actor_share(Arena *ar); /* round 69: share figure files loaded into this arena (NULL = stop) */
int actor_init(Actor *a, Arena *ar, const char *root, const char *model_rel, const char *face_prefix);
/* move_x/move_z: desired direction in world space (length <= 1) */
void actor_update(Actor *a, const World *w, f32 move_x, f32 move_z, int run, int jump, f32 dt);
void actor_draw(Actor *a);
extern const Mat4 *g_actor_mirror; /* 19-12 (3): set = the figures drawn now are reflected by it (the toilet's mirror, toilet.c) */
void actor_animate(Actor *a, f32 dt);              /* pose only (no movement) */
void actor_draw_tilted(Actor *a, f32 roll, f32 lift); /* tumbling / lying figures */
Mat4 actor_matrix(const Actor *a);                    /* model -> world (upright) */
/* swap the upper body for driver <prefix>pelvis (gamedata/common): 1 = done */
int actor_graft_driver(Actor *a, Arena *ar, const char *root, const char *prefix);
void actor_make_metal(Actor *a, Arena *ar); /* builds a->metal */
/* own copy of the vertices with every vertex colour a bright neutral white (shading kept, a little lifted) - the skeleton's
 * white body: textures stay, so the texture decides the pattern; arms and hands (untextured) turn white too */
void actor_whiten(Actor *a, Arena *ar);
/* give this figure its own copy of the model's texture list and replace every texture whose name
 * contains `match` (e.g. "_chst") by the texture `rel` (e.g. "menudata/partdb/in_chst.brt") */
int actor_retexture(Actor *a, Arena *ar, const char *match, const char *rel);
/* rr1 figures: our own minifig head instead of the racing helmet, with this face ("menudata/partdb/<f>_dflt.brt" + _blink) */
void actor_set_head(Actor *a, struct Model *head, const char *face_prefix);
/* round 58: a see-through neon-green space visor for our head (head space: the face looks along +x, y 0..1) - make once, share */
struct Model *actor_visor_model(Arena *a);
/* round 69: a classic minifig cap (dome + rounded peak forward along +x, little button on top) in this colour - one per colour, shared */
struct Model *actor_cap_model(Arena *a, u32 rgb);
struct Model *actor_helmet_model(Arena *ar, const Actor *src, u32 tex); /* 19-12: rr1's racing helmet in head space (a hat for any head) */
/* 17-12: a driver's head-gear alone (its textured parts on the head bone: King Kahuka's mask + feathers), in our head's space like
 * the cap - worn over our own head with a face of one's choice (the barracks' designer) */
struct Model *actor_driver_hat(Arena *ar, const char *root, const char *prefix);
struct Model *actor_driver_hat_only(Arena *ar, const char *root, const char *prefix); /* 20-12: a racer's hat cut from its head, for our head */
struct Model *actor_part_hat(Arena *ar, const char *root, const char *name); /* 24-12: a driver-builder part (menudata/partdb/hats/<name>.brm) on our head (Actor.cap) */
struct Model *actor_part_head(Arena *ar, const char *root, const char *name); /* the head made for that part */
int actor_part_hat_exists(const char *root, const char *name);
int actor_torso_wrap(Actor *a, Arena *ar, f32 u); /* rr1: the chest print goes on round the sides and the back (column u of 32) */
int actor_print_all(Actor *a, Arena *ar, int parts); /* parts: 1 the top, 2 the legs */ /* rr1: the arms, the back and the legs' sides get the pattern of the chest / leg picture too (camouflage) */
int actor_wear_part(Actor *a, Arena *ar, const char *root, const char *name); /* hat -> cap, head -> the part's own; 0 = no part */
struct Model *actor_headset_model(Arena *a); /* 16-12: a radio host's headset (in Actor.cap) */
/* 16-12: a silver breastplate with shoulder pads and a gold cross, fitted round this figure's chest (its own vertices) - in the
 * chest bone's space; *bone = that bone (Actor.armor / armor_bone). NULL: no chest bone. */
struct Model *actor_armor_model(const Actor *a, Arena *ar, int *bone);
struct Model *actor_mutant_model(const Actor *a, Arena *ar, int side, u32 green, u32 dark, int parts); /* 19-12: parts 1 = the arms (one green
                                                                                                  * + a 2nd green one under it, the other dark), 2 = that side's leg green */
struct Model *actor_mask_model(Arena *ar); /* 19-12: the mutant's breathing mask (head space, as the cap) */
#define CAP_HEADSET 0xFE000000u /* (19-12: peds' cap list only - actor_headset_model) */
#define CAP_MUTANT 0xFD000000u  /* (19-12: actor_mask_model) */
#define CAP_CAMO 0xFC000000u     /* (actor_cap_model: army camouflage) */
#define CAP_DANNEBROG 0xFF000000u /* (rgb for actor_cap_model: red with the Danish flag's white cross on the dome) */
/* rr1 figures, round 47g: a racer's own head WITH its hat (gamedata/common/<prefix>pelvis: the head bone's triangles - face and
 * hat are one texture there, so the hat can't come off alone) instead of our head. 0 = failed (the figure is unchanged). */
int actor_set_driver_head(Actor *a, Arena *ar, const char *root, const char *prefix);
/* our own minifig head with this face on any figure (rr1: actor_set_head; walking figures: replaces their own head) */
struct Model *actor_head_model(Arena *ar, const char *root); /* our minifig head, its neck long enough to reach the torso */
int actor_set_head_any(Actor *a, Arena *ar, const char *root, const char *face);
/* round 47g: another figure's legs (e.g. Redbeard's peg leg, menudata/circuit1/guy1.brm) on this figure: its leg triangles
 * are dropped, the other's leg geometry is moved onto this skeleton's leg bones (same bind pose, hips aligned, scaled to the
 * same leg length) - one new model, animated like any leg. Their materials keep their textures (retexture "leg_peg"). */
int actor_graft_legs(Actor *a, Arena *ar, const char *root, const char *model_rel);
/* same with a texture handle (made in code) */
int actor_retexture_tex(Actor *a, Arena *ar, const char *match, u32 t);
Vec3 actor_hand_s(const Actor *a, int s);             /* left (0) / right (1) hand in world space */
Vec3 actor_hand(const Actor *a);                      /* right hand in world space */
Vec3 actor_face_at(const Actor *a);                   /* the middle of the face in world space */

#endif
