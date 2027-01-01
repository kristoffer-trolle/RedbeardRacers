#include "peds.h"
#include "burger.h"
#include "goblin.h"
#include "noob.h"
#include "gunn.h"
#include "lang.h"
#include "blocktext.h"
#define SEAT_DROP 0.75f

#include <stdlib.h>
#include <string.h>

#include "../platform/platform.h"
#include "../asset/meshbuild.h"
#include "../render/render.h"
#include "spacebase.h"
#include "carvis.h"
#include "combat.h"
#include "../asset/arttex.h"

#ifdef BRW_N3DS /* (New 3DS: a faster CPU - all the street people, seen from further away) */
#define PED_NEAR 65.0f
#define PED_FAR 190.0f
#define PED_DROP 235.0f
#define POST_NEAR 190.0f
#define STREET_ON MAX_STREET
#elif defined(__3DS__) /* round 62: the 3DS draws figures only within PED_DRAW - keep the street people nearer and fewer (CPU) */
#define PED_NEAR 55.0f
#define PED_FAR 140.0f
#define PED_DROP 175.0f
#define POST_NEAR 150.0f
#define STREET_ON 18 /* street slots in use (of MAX_STREET) */
#else
#define PED_NEAR 70.0f   /* spawn no closer than this to the player ... */
#define PED_FAR 230.0f   /* ... and no further; beyond PED_DROP they are recycled */
#define PED_DROP 280.0f
#define POST_NEAR 210.0f /* posts are manned when Redbeard comes this close */
#define STREET_ON MAX_STREET
#endif
#define PED_CLOSE 65.0f    /* most of them turn up within PED_NEAR + this: the pavements round Redbeard are not empty */
#define PED_GRAVITY 45.0f
#define SHOOT_RANGE 42.0f /* they have to come fairly close to shoot */
#define DEAD_TIME 60.0f
#define GANG_SIGHT 80.0f

static void post_gone(Peds *ps, int post); /* (below) */
static int ally_dry(const World *w, Ped *pd, Vec3 old); /* (below) */
static u32 g_rng = 12345;
Vec3 g_peds_view = {1, 0, 0}; /* the camera's look direction (set by the game): far peds behind it are recycled first */
static u32 rnd(void) {
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 17;
    g_rng ^= g_rng << 5;
    return g_rng;
}
static f32 frnd(f32 lo, f32 hi) { return lo + (hi - lo) * (f32)(rnd() & 0xffff) / 65535.0f; }

/* Every pedestrian moves through here (the actor_update below is this): one that tries to walk but hardly gets
 * anywhere for a while (a fence, a slope, a crowd) turns off to one side for a moment and then tries again - the
 * other side the next time. */
static void ped_move(Actor *a, const World *w, f32 mx, f32 mz, int run, int jump, f32 dt) {
    Ped *pd = (Ped *)((char *)a - offsetof(Ped, a));
    f32 want = sqrtf(mx * mx + mz * mz);
    if (pd->detour_t > 0) { /* on the detour: the same push, turned */
        pd->detour_t -= dt;
        f32 c = cosf(pd->detour_ang), s = sinf(pd->detour_ang), x = mx * c - mz * s, z = mx * s + mz * c;
        mx = x, mz = z;
        if (want < 0.2f) pd->detour_t = 0;
    } else if (want > 0.2f && a->on_ground && !a->on_ladder) {
        if ((pd->prog_t += dt) > 1.3f) {
            f32 dx = a->pos.x - pd->prog_pos.x, dz = a->pos.z - pd->prog_pos.z;
            if (dx * dx + dz * dz < 0.8f * 0.8f) { /* stuck: off to one side (alternating), a little longer each time it fails */
                if (pd->merc && pd->stuck_n < 250) pd->stuck_n++;
                if (pd->merc && (pd->stuck_n & 1)) { /* hired soldiers: first a hop (a fence, a crate), then a detour */
                    jump = 1;
                    if (TESTENV("BRW_LOGSTUCK")) LOG("merc stuck at %.0f %.0f: hop (%d)", a->pos.x, a->pos.z, pd->stuck_n);
                } else {
                pd->detour_side ^= 1;
                pd->detour_ang = (pd->detour_side ? 1.0f : -1.0f) * frnd(1.0f, 1.7f);
                pd->detour_t = frnd(0.9f, 1.6f);
                if (TESTENV("BRW_LOGSTUCK")) LOG("ped stuck at %.0f %.0f: detour %.1f rad", a->pos.x, a->pos.z, pd->detour_ang);
                }
            } else if (pd->merc && dx * dx + dz * dz > 3.0f * 3.0f) pd->stuck_n = 0; /* (getting somewhere again) */
            pd->prog_t = 0;
            pd->prog_pos = a->pos;
        }
    } else {
        pd->prog_t = 0;
        pd->prog_pos = a->pos;
    }
    Vec3 old = a->pos;
    actor_update(a, w, mx, mz, run, jump, dt);
    ally_dry(w, pd, old);
}
#define actor_update ped_move
static int attack_weapon(void) { return (rnd() & 3) == 0 ? 3 : 1; } /* a quarter of the attackers have a sword, the rest a pistol */

/* Figures (see gamedata/figurer, BRW_FIGSHEET). Walking cutscene figures with real heads, plus every
 * racer driver (seated, no legs) grafted onto walking legs. c_award2 / wincar / circuit7 guy1 have
 * blocky placeholder heads, c_award1/3, singrace and circuit6 come out broken: not used.
 * Picked: admirals = gb + al, islanders = circuit2/dummy01, winrrcar, il, kk, tc. */
static const char *k_walk[] = {"menudata/circuit3/guy1.brm", "menudata/circuit4/guy1.brm", "menudata/circuit5/guy1.brm",
                               "menudata/circuit7/rr1.brm",  "menudata/circuit7/vv.brm",   "menudata/winvvcar/guy1.brm"};
static const char *k_drive[] = {"ad", "ap", "bb", "bj", "bk", "cc", "gm", "gs", "jt", "nh", "pm", "rh", "rk", "rr", "sb", "vb", "vv", "ww"};
#define GROUP_ISLANDERS 14
static int g_vendor = 2;  /* circuit5 (explorer) */
static int g_adm0 = -1, g_nadm, g_isl0 = -1, g_nisl;
static int g_oct0 = -1, g_noct; /* Octan team: shop staff */
static int g_pir0 = -1, g_npir; /* the friendly pirate gang */
/* a pirate kind for a new pirate: any of them - the captain (the merchant's figure) too (round 47d: the Redbeard look-alike is gone -
 * the player is Redbeard) */
static int pirate_kind(const Peds *ps) {
    (void)ps;
    return g_npir ? g_pir0 + (int)(rnd() % (u32)g_npir) : g_pir0;
}
static int g_bas0 = -1, g_nbas;
static int street_kind(const Peds *ps);
static int g_nice; /* round 51: Ice Planet figures g_ice0 .. +g_nice (the first one is the frozen man in the space base) */
static int g_btr0 = -1, g_nbtr;
static int g_zom = -1; /* the zombie's figure */
static int g_noob = -1; /* the noob's figure (noob.c) */
static int g_gob = -1; /* 20-12: the treasure goblin's figure */
static int g_mut = -1; /* 19-12: the Blacktron mutant's figure */ /* round 58: Blacktron (raider 3 = storming the Ice Planet base, 4 = roaming the planet; group 20 = the ice cave) */
static int g_ice0 = -1, g_hatfig = -1, g_spc0 = -1, g_nspc; /* round 47g: the Ice Planet figure, the hat + peg leg figure (no group yet) */
static int g_kni0 = -1, g_nkni; /* the king (rk) and his knights (bk black knight, rh forestman) */ /* Basil the Bat Lord's gang (city squads) */
#define ZBITE_BOSS 0.3f /* this part of the zombies' bites costs an event boss a life */
static int g_attacker = -1;
static int g_flat_dmg; /* 19-12: the ultra soldier's minigun - each bullet exactly 1 (no big-fig / friend multipliers) */
int peds_npc_src;
int peds_area_src;
int blast_mul = 1;
static unsigned char g_kvoice[MAX_PED_KINDS]; /* VG_* per loaded figure */
static char g_klabel[MAX_PED_KINDS][32];    /* a readable name for each figure (BRW_GROUPSHEET pictures) */
static char g_kdrv[MAX_PED_KINDS][4];        /* racer prefix of the driver body grafted on (identity when getting out) */
static int g_skel = -1;                       /* the skeleton */
static int g_paed = -1; /* 19-12: the kindergarten's pedagogue (lg face, ww_chst, leg_red - the player's figure parts 14 + 68 + 80) */
static int g_bch0 = -1; /* the bathers: a man, a woman (g_bch0 + 1) - the only people on the beaches */
static int g_gunn = -1; /* 16-12: Ben Gunn, the castaway on the little island out west (posts[].pad bit 8) */
static int g_skuddi = -1;                     /* round 69e: Skuddi - a skeleton in the Dannebrog cap (Skuddi's LEGO) */
static struct Model *g_qr_sign;               /* his sign: the channel's QR code + SUBSCRIBE */
static int g_rad0 = -1, g_nrad;                /* 16-12: Radio Bricks' hosts (headsets) */
static int g_cit0 = -1, g_ncit;               /* ordinary townsfolk (create-a-racer parts): also the demonstrators */
static int g_act0 = -1, g_nact;               /* the activists: their own figures, only for demonstrations / dynamite (round 47c) */
static int cit_kind(void) { /* an activist (no activist figures: a citizen) */
    return g_nact ? g_act0 + (int)(rnd() % (u32)g_nact) : g_cit0 + (int)(rnd() % (u32)g_ncit);
}
static int g_soldier = -1; /* the military's soldier */
static int g_medic = -1; /* 16-12: the ambulance man */
static int g_amb_drv = -1; /* 16-12: the ambulance's driver */
static int g_cop = -1, g_cop2 = -1;                        /* the policeman: black uniform with white buttons and badge, white hat */
static const Actor *g_kind0;     /* ped hitting someone right now (-1: Redbeard / a car) */
#define GROUP_KNIGHTS 11 /* the king's knights at the castle (knight district) */
static int ped_fac(const Peds *ps, const World *w, const Ped *pd); /* the gang someone belongs to (FAC_*), -1 = none */

/* 3x5 pixel letters for the signs */
static const char *glyph(char ch) {
    static const char *az[26] = {"010101111101101", "110101110101110", "011100100100011", "110101101101110", "111100110100111",
                                 "111100110100100", "011100101101011", "101101111101101", "111010010010111", "001001001101010",
                                 "101101110101101", "100100100100111", "101111111101101", "110101101101101", "010101101101010",
                                 "110101110100100", "010101101111011", "110101110101101", "011100010001110", "111010010010010",
                                 "101101101101111", "101101101101010", "101101111111101", "101101010101101", "101101010010010",
                                 "111001010100111"};
    if (ch >= 'A' && ch <= 'Z') return az[ch - 'A'];
    if (ch == '!') return "010010010000010";
    if (ch == '#') return "011101111101110"; /* Ø */
    if (ch == '$') return "011110111110111"; /* Æ */
    if (ch == '\'') return "010010000000000";
    return "000000000000000";
}

/* walking base figure (cached) + optional driver upper body */
static int add_kind(Peds *ps, Arena *a, const char *root, const char *legs, const char *drv) {
    static Actor base[4];
    static const char *base_name[4];
    static int nbase;
    if (ps->nkinds >= MAX_PED_KINDS) return -1;
    Actor *k = &ps->kind[ps->nkinds];
    g_kind0 = ps->kind;
    { /* the voice that fits the figure (drivers by their racer prefix) */
        static const char *pre[] = {"ad", "ap", "cc", "nh", "bb", "bj", "bk", "rh", "rk", "kk", "gb", "al", "il", "tc", "pm", "ww", "sb"};
        static const unsigned char vg[] = {VG_RUM, VG_RUM, VG_RUM, VG_RUM, VG_BAS, VG_PIR, VG_RID, VG_RID, VG_KNG, VG_KNG, VG_ADM, VG_ADM,
                                           VG_ISL, VG_ISL, VG_MYS, VG_MYS, VG_BAS};
        int v = VG_STR;
        if (drv) {
            for (int i = 0; i < (int)sizeof vg; i++)
                if (!strcmp(drv, pre[i])) v = vg[i];
        } else if (strstr(legs, "circuit3")) {
            v = VG_BAS;
        } else if (strstr(legs, "dummy01") || strstr(legs, "winrrcar")) {
            v = VG_ISL;
        }
        g_kvoice[ps->nkinds] = (unsigned char)v;
        snprintf(g_kdrv[ps->nkinds], sizeof g_kdrv[0], "%s", drv ? drv : "");
        if (drv) snprintf(g_klabel[ps->nkinds], sizeof g_klabel[0], "forer_%s", drv);
        else { /* the walking figure's own name: menudata/circuit4/guy1.brm -> circuit4_guy1 */
            const char *n = strncmp(legs, "menudata/", 9) ? legs : legs + 9;
            snprintf(g_klabel[ps->nkinds], sizeof g_klabel[0], "%s", n);
            for (char *q = g_klabel[ps->nkinds]; *q; q++) if (*q == '/') *q = '_'; else if (*q == '.') { *q = 0; break; }
        }
    }
    int bi = -1;
    for (int i = 0; i < nbase; i++)
        if (base_name[i] == legs) bi = i;
    if (drv) {
        if (bi < 0 && nbase < 4) { /* load the legs once */
            if (!actor_init(&base[nbase], a, root, legs, "zz_")) return -1;
            base_name[nbase] = legs;
            bi = nbase++;
        }
        if (bi < 0) return -1;
        *k = base[bi];
        if (!actor_graft_driver(k, a, root, drv)) return -1;
    } else if (!actor_init(k, a, root, legs, "zz_")) {
        return -1;
    }
    return ps->nkinds++;
}

/* our own minifig head (tools/head/make_head.py -> custom/head.brm) for Rocket Racer's figure instead of its racing helmet;
 * face = a car builder face prefix ("lh" -> menudata/partdb/lh_dflt.brt); no head file: the helmet stays */
static Model *g_head;
static void des_init(Peds *ps, Arena *a, const char *root);
static void give_head(Actor *k, const char *face) {
    if (g_head) actor_set_head(k, g_head, face);
    if (TESTENV("BRW_HEADDBG")) LOG("head: face %s tex %u/%u bone %d", face, k->head_tex[0], k->head_tex[1], k->b_head);
}

/* a policeman's figure: the classic one or (round 48) the one with a man's head under the helmet */
static int cop_kind(void) { return g_cop2 >= 0 && (rnd() & 1) ? g_cop2 : g_cop; }

/* round 47g: an rr1 figure from the parts sheet (gamedata/eksport/figurdele): face on our head, chest, legs (partdb names) */
static int rr1_kind(Peds *ps, Arena *a, const char *root, const char *face, const char *chest, const char *legs, const char *label) {
    int k = add_kind(ps, a, root, "menudata/circuit7/rr1.brm", NULL);
    if (k < 0) return -1;
    char p[64];
    snprintf(p, sizeof p, "menudata/partdb/%s.brt", chest); actor_retexture(&ps->kind[k], a, "rr_chst", p);
    snprintf(p, sizeof p, "menudata/partdb/%s.brt", legs); actor_retexture(&ps->kind[k], a, "rr_leg", p);
    snprintf(p, sizeof p, "menudata/partdb/%s_dflt.brt", face); actor_retexture(&ps->kind[k], a, "rr_dflt", p);
    give_head(&ps->kind[k], face);
    snprintf(g_klabel[k], sizeof g_klabel[0], "%s", label);
    return k;
}

/* small 2D helpers for the printed bodies: point in triangle / convex quad, distance to a segment (t = 0..1 along it) */
static int tri_in(f32 px, f32 py, f32 ax, f32 ay, f32 bx, f32 by, f32 cx, f32 cy) {
    f32 d1 = (px - bx) * (ay - by) - (ax - bx) * (py - by), d2 = (px - cx) * (by - cy) - (bx - cx) * (py - cy),
        d3 = (px - ax) * (cy - ay) - (cx - ax) * (py - ay);
    return !(((d1 < 0) || (d2 < 0) || (d3 < 0)) && ((d1 > 0) || (d2 > 0) || (d3 > 0)));
}
static int quad_in(f32 px, f32 py, f32 ax, f32 ay, f32 bx, f32 by, f32 cx, f32 cy, f32 dx, f32 dy) {
    return tri_in(px, py, ax, ay, bx, by, cx, cy) || tri_in(px, py, ax, ay, cx, cy, dx, dy);
}
static f32 seg_dist(f32 px, f32 py, f32 ax, f32 ay, f32 bx, f32 by, f32 *t) {
    f32 ex = bx - ax, ey = by - ay, k = ((px - ax) * ex + (py - ay) * ey) / (ex * ex + ey * ey);
    k = k < 0 ? 0 : k > 1 ? 1 : k;
    *t = k;
    f32 qx = ax + ex * k - px, qy = ay + ey * k - py;
    return sqrtf(qx * qx + qy * qy);
}

/* rr1's chest texture (see skeleton_suit): row 0 = the waist, row 31 = the neck, x across the front (centre ~16); the
 * arms sample ~(1,8), the back ~(1,15), the hands ~(1,21) -> x < 2, rows 18-26 = the hands (yellow). */
/* army camouflage at (x, y): soft blobs of four colours, a few dark twigs */
static f32 camo_noise(f32 x, f32 y, u32 seed) {
    int ix = (int)floorf(x), iy = (int)floorf(y);
    f32 fx = x - (f32)ix, fy = y - (f32)iy, v[4];
    for (int k = 0; k < 4; k++) {
        u32 h = ((u32)(ix + (k & 1)) * 374761393u + (u32)(iy + (k >> 1)) * 668265263u) ^ seed * 2246822519u;
        h = (h ^ (h >> 13)) * 1274126177u;
        v[k] = (f32)((h ^ (h >> 16)) & 1023) / 1023.0f;
    }
    fx = fx * fx * (3 - 2 * fx), fy = fy * fy * (3 - 2 * fy);
    return (v[0] + (v[1] - v[0]) * fx) * (1 - fy) + (v[2] + (v[3] - v[2]) * fx) * fy;
}
static u32 camo(f32 x, f32 y) {
    u32 c = 0xA39668;
    if (camo_noise(x * 0.16f, y * 0.24f, 3) > 0.50f) c = 0x66743F;
    if (camo_noise(x * 0.20f + 9, y * 0.30f, 5) > 0.62f) c = 0x6A4E34;
    if (camo_noise(x * 0.30f, y * 0.42f + 5, 7) > 0.74f) c = 0xC9BE94;
    if (camo_noise(x * 0.34f + 3, y * 0.50f, 11) > 0.77f) c = 0x343A24;
    return c;
}
u32 peds_legs_camo(void) {
    static u32 t;
    static u8 px[32 * 32 * 4];
    if (t) return t;
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            u32 c = camo((f32)x + 40.0f, (f32)y);
            u8 *q = &px[(y * 32 + x) * 4];
            q[0] = (u8)(c >> 16), q[1] = (u8)(c >> 8), q[2] = (u8)c, q[3] = 255;
        }
    return t = r_texture_create_rgba(32, 32, px);
}

#define NOOB_SHIRT 0x00A8A8 /* turquoise */
#define NOOB_LEGS 0x5C32A0  /* purple (the shop's "#5c32a0") */
static u32 plain_tex(u32 c) { /* one plain colour */
    u8 px[4 * 4 * 4];
    for (int i = 0; i < 16; i++) px[i * 4] = (u8)(c >> 16), px[i * 4 + 1] = (u8)(c >> 8), px[i * 4 + 2] = (u8)c, px[i * 4 + 3] = 255;
    return r_texture_create_rgba(4, 4, px);
}
u32 peds_body_texture(u32 shirt, int print) {
    static u8 px[64 * 64 * 4]; /* (64x64: the print gets smooth edges; coordinates below in the 32-texel units) */
    static const u32 rainbow[6] = {0xE40303, 0xFF8C00, 0xFFED00, 0x008026, 0x004DFF, 0x750787};
    const u32 yellow = 0xFFD83A; /* (a bit brighter than LEGO yellow: the figure's shading darkens it) */
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            f32 fx = (x + 0.5f) * 0.5f, fy = (y + 0.5f) * 0.5f;
            f32 dx = fx - 16.0f, yy = 32.0f - fy; /* yy: 0 = the neck, down the chest */
            u32 col = print == BODY_RAINBOW ? rainbow[MIN(5, (int)(yy * 6.0f / 32.0f))] : shirt;
            if (print == BODY_FIST) { /* a raised arm with a LEGO hand on top: the C-clip, its slit opening upwards */
                f32 hy = yy - 10.0f, r = sqrtf(dx * dx + hy * hy);
                if (r < 6.0f && r > 2.4f && !(hy < -1.5f && fabsf(dx) < 1.1f)) col = yellow;  /* the hand (C) */
                if (fabsf(dx) < 2.3f && yy >= 14.0f && yy < 18.0f) col = yellow;               /* the wrist ... */
                if (fabsf(dx) < 2.3f + (yy - 18.0f) * 0.09f && yy >= 18.0f && yy < 30.0f) col = yellow; /* ... the forearm */
            }
            if (print == BODY_IMPERIAL) { /* LEGO torso 973pb0204 (Imperial Soldier/officer, pi063): measured off the picture */
                f32 ax = fabsf(dx), sx = dx < 0 ? -1.0f : 1.0f;
                col = 0xF4F4F0;                                                                   /* white */
                if (tri_in(ax, yy, 17.0f, 0.4f, 3.7f, 10.6f, 17.0f, 19.0f)) col = shirt;         /* blue, upper (both sides) */
                if (quad_in(ax, yy, 1.7f, 17.8f, 17.0f, 23.4f, 17.0f, 33.0f, 3.6f, 33.0f)) col = shirt; /* blue, lower */
                /* the black/olive striped bandoliers: an X through the diamond (from the neck, and down to the hem) */
                f32 t, d = seg_dist(ax, yy, 4.3f, 0.0f, 0.0f, 11.4f, &t), len = 10.9f, along = t * len;
                f32 t2, d2 = seg_dist(dx * sx, yy, 0.0f, 11.4f, sx < 0 ? 9.0f : 8.5f, 32.5f, &t2);
                if (d2 < d) { d = d2; along = 11.0f + t2 * 22.8f; }
                if (d < 1.35f) col = ((int)(along * 0.62f + 8.0f) & 1) ? 0x1a1a1a : 0xA9A56A;
                f32 dd = ax + fabsf(yy - 11.4f) * 1.25f;                                         /* the grey diamond (hollow) */
                if (dd < 4.0f) col = dd < 2.7f ? 0xF4F4F0 : 0x9EA2A8;
                static const f32 btn[6] = {2.6f, 6.6f, 19.2f, 23.0f, 26.8f, 30.6f};               /* olive buttons, centre line */
                for (int b = 0; b < 6; b++) { f32 by = yy - btn[b]; if (dx * dx + by * by < 0.55f) col = 0xA9A56A; }
            }
            if (print == BODY_STAR) { /* a yellow five-pointed star, point up (10 corners: outer R, inner R x 0.382) */
                const f32 R = 8.5f, cy = 12.5f;
                for (int c = 0; c < 10; c++) {
                    f32 a0 = (f32)c * 0.6283185f, a1 = (f32)(c + 1) * 0.6283185f;
                    f32 r0 = (c & 1) ? R * 0.382f : R, r1 = (c & 1) ? R : R * 0.382f;
                    if (tri_in(dx, yy, 0.0f, cy, sinf(a0) * r0, cy - cosf(a0) * r0, sinf(a1) * r1, cy - cosf(a1) * r1)) { col = 0xFFE040; break; }
                }
            }
            if (print == BODY_CROSS) { /* 16-12: the ambulance man - white, a red cross on the chest, a red belt */
                col = 0xF4F4F4;
                if ((fabsf(dx) < 1.6f && yy > 5.0f && yy < 16.0f) || (fabsf(dx) < 5.5f && yy > 8.8f && yy < 12.2f)) col = 0xC91A09;
                if (yy > 29.0f) col = 0xC91A09;
            }
            if (print == BODY_BLACKTRON || print == BODY_BLACKTRON_MUT) { /* round 58: Blacktron (white, black arms + hands, the green B on a black octagon) */
                const f32 cy = 13.0f;
                f32 u = dx, v = yy - cy, au = fabsf(u), av = fabsf(v);
                f32 oct = MAX(MAX(au, av), (au + av) * 0.7071f);
                col = 0xF2F2EE;
                if (oct < 10.2f) col = 0x111111;                    /* the black octagon ... */
                if (oct < 9.2f && oct > 8.5f) col = 0xF2F2EE;       /* ... a thin white ring inside it */
                f32 bu = u + v * 0.18f;                             /* the B (leaning forward) */
                int in = 0;
                if (bu > -4.6f && bu < -2.0f && av < 5.6f) in = 1;                                  /* the stem */
                f32 t1 = (bu - 0.8f) * (bu - 0.8f) + (v + 2.9f) * (v + 2.9f);                       /* top bowl */
                if ((bu >= -4.6f && bu <= 0.8f && fabsf(v + 2.9f) < 2.7f) || (bu > 0.8f && t1 < 2.7f * 2.7f)) in = 1;
                f32 t2 = (bu - 1.3f) * (bu - 1.3f) + (v - 2.8f) * (v - 2.8f);                       /* bottom bowl */
                if ((bu >= -4.6f && bu <= 1.3f && fabsf(v - 2.8f) < 2.8f) || (bu > 1.3f && t2 < 2.8f * 2.8f)) in = 1;
                if (bu > -2.0f && bu < 0.8f && fabsf(v + 2.9f) < 0.9f) in = 0;                       /* the holes */
                if (bu > 0.8f && t1 < 0.9f * 0.9f) in = 0;
                if (bu > -2.0f && bu < 1.3f && fabsf(v - 2.8f) < 1.0f) in = 0;
                if (bu > 1.3f && t2 < 1.0f * 1.0f) in = 0;
                if (in && oct < 8.4f) col = 0x8CE03A;               /* Blacktron green */
                if (fx < 2.0f && fy < 13.0f) col = print == BODY_BLACKTRON_MUT ? 0xF2F2EE : 0x161616; /* the arms (sampled ~(1,8)); the mutant's white (vertex colours) */
            }
            if (print == BODY_ZOMBIE) { /* an open olive jacket with a torn collar, a sea-green shirt in rags, brown at the waist */
                const u32 olive = 0x8E8E3C, shirt_ = 0x86B8A6, fold = 0x2E6A62, ink = 0x14181A, skin = 0xBCE070, waist = 0x4E2E24;
                f32 ax = fabsf(dx), t, edge = 6.0f + yy * 0.05f + (yy > 4.0f && yy < 11.0f ? 2.2f - 0.9f * fabsf(yy - 7.5f) + (fmodf(yy, 2.4f) < 1.2f ? 0.5f : -0.4f) : 0.0f);
                if (dx < 0 && yy > 4.0f && yy < 11.0f) edge -= 0.7f;
                col = olive;
                if (ax < edge + 0.75f) col = ink;
                if (ax < edge) {
                    f32 rag = 26.3f + 1.4f * sinf(dx * 1.7f) + (fmodf(dx + 40.0f, 3.1f) < 1.2f ? 1.0f : 0.0f);
                    col = yy < rag ? shirt_ : yy < rag + 0.6f ? ink : waist;
                    if (yy > rag + 2.4f && fabsf(yy - rag - 2.6f - dx * 0.06f) < 0.3f) col = ink;
                    f32 neck = ax * ax / 26.0f + yy * yy / 14.0f; /* the bare neck in the shirt's opening */
                    if (neck < 1.45f && yy < 6.0f) col = ink;
                    if (neck < 1.0f) col = skin;
                    if (seg_dist(dx, yy, -3.0f, 9.5f, 1.0f, 13.0f, &t) < 0.5f || seg_dist(dx, yy, 1.0f, 13.0f, 4.8f, 12.2f, &t) < 0.5f ||
                        seg_dist(dx, yy, -4.6f, 16.0f, -1.0f, 19.5f, &t) < 0.45f || seg_dist(dx, yy, 0.5f, 21.0f, 4.5f, 19.0f, &t) < 0.45f) col = fold;
                } else if (seg_dist(ax, yy, 12.2f, 13.0f, 10.8f, 22.0f, &t) < 0.45f || seg_dist(ax, yy, 10.8f, 22.0f, 11.6f, 32.0f, &t) < 0.45f) col = fold; /* the jacket's creases */
                if (fx < 2.5f) col = olive; /* (the arms, the sides and the back) */
            }
            if (print == BODY_CAMO) col = camo(fx, fy);
            if (print == BODY_SWIM) {
                const u8 *c = art_rgb(ART_BODY_SWIM) + ((63 - y) * 64 + x) * 3; /* (the picture has its top row first) */
                if (fx < 3.5f) c -= x * 3 - 5 * 3; /* (the left edge, plain: the sides and the back - actor_torso_wrap) */
                col = (u32)c[0] << 16 | (u32)c[1] << 8 | c[2];
            }
            if ((print == BODY_SWIM || print == BODY_BAREARM) && fx < 2.0f && fy < 13.0f) col = yellow; /* the arms */
            if (fx < 2.0f && fy >= 18.0f && fy < 27.0f) col = print == BODY_BLACKTRON ? 0x161616 : print == BODY_BLACKTRON_MUT ? 0xF2F2EE : print == BODY_ZOMBIE ? 0xBCE070 : yellow; /* the hands */
            u8 *q = &px[(y * 64 + x) * 4];
            q[0] = (u8)(col >> 16); q[1] = (u8)(col >> 8); q[2] = (u8)col; q[3] = 255;
        }
    return r_texture_create_rgba(64, 64, px);
}

/* round 58: the player's "hard" face (64x64 like the car builder's faces; drawn in picture rows, top = 0, flipped on upload) */
/* 19-12: a baby face for Redbeard's children - big round eyes with a white glint (shut: two little arcs), pink cheeks,
 * a small round mouth, a little curl of hair on the forehead. 64x64 like peds_hard_face (picture rows, top = 0, flipped on upload). */
#define DERP_X 12 /* where the squares start, and their size */
#define DERP_Y 22
#define DERP_W 5
#define DERP_H 6
u32 peds_derp_face(int blink) {
    static u32 made[2];
    blink &= 1;
    if (made[blink]) return made[blink];
    static u8 px[64 * 64 * 4];
    static const char *const k[7] = { /* 8 x 7 squares under the hair: k black, w white, r/d the tongue, b the dribble */
        "kw....wk", "..kkkk..", "...krd..", "....b...", ".....b..", "....bb..", "....b..."};
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            int cx = x - DERP_X, cy = y - DERP_Y;
            char q0 = cx < 0 || cy < 0 || cx >= 8 * DERP_W || cy >= 7 * DERP_H ? '.' : k[cy / DERP_H][cx / DERP_W];
            if (blink && cy >= 0 && cy < DERP_H && cx / DERP_W < 2 && q0 != '.') q0 = cy == DERP_H / 2 || cy == DERP_H / 2 + 1 ? 'k' : '.'; /* (he blinks with one eye) */
            u32 c = q0 == 'k' ? 0x101010 : q0 == 'w' ? 0xF8F8F8 : q0 == 'r' ? 0xFF1212 : q0 == 'd' ? 0xD10F0F : q0 == 'b' ? 0x00C4FF : 0xFFDF00;
            u8 *q = &px[((63 - y) * 64 + x) * 4];
            q[0] = (u8)(c >> 16), q[1] = (u8)(c >> 8), q[2] = (u8)c, q[3] = 255;
        }
    made[blink] = r_texture_create_rgba(64, 64, px);
    return made[blink];
}
u32 peds_baby_face(int blink) {
    static u32 made[2];
    if (made[blink & 1]) return made[blink & 1];
    static u8 px[64 * 64 * 4];
    const u32 skin = 0xFFDF00, ink = 0x141414, pink = 0xFF8A80, red = 0xC0302A;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            f32 r = 0, g = 0, b = 0;
            for (int s2 = 0; s2 < 4; s2++) {
                f32 px0 = x + 0.25f + 0.5f * (s2 & 1), py0 = y + 0.25f + 0.5f * (s2 >> 1), t;
                u32 c = skin;
                for (int e = 0; e < 2; e++) {
                    f32 ex = e ? 42.0f : 22.0f, ey = 29.0f;
                    f32 cx = px0 - (e ? 50.0f : 14.0f), cy = py0 - 39.0f;
                    if (cx * cx + cy * cy < 4.5f * 4.5f) c = pink; /* cheeks */
                    if (blink) { if (fabsf(sqrtf((px0 - ex) * (px0 - ex) + (py0 - ey + 2.0f) * (py0 - ey + 2.0f)) - 4.0f) < 0.9f && py0 > ey - 0.5f) c = ink; }
                    else {
                        f32 dx = px0 - ex, dy = py0 - ey;
                        if (dx * dx + dy * dy < 5.2f * 5.2f) c = ink;
                        f32 gx = px0 - (ex + 1.6f), gy = py0 - (ey - 1.8f);
                        if (gx * gx + gy * gy < 1.8f * 1.8f) c = 0xFFFFFF;
                        f32 hx = px0 - (ex - 1.8f), hy = py0 - (ey + 2.0f);
                        if (hx * hx + hy * hy < 0.8f * 0.8f) c = 0xFFFFFF;
                    }
                }
                { f32 mx = px0 - 32.0f, my = py0 - 45.0f; /* the little "o" mouth */
                  f32 d = sqrtf(mx * mx * 1.4f + my * my);
                  if (d < 3.4f) c = d < 2.0f ? red : ink; }
                if (seg_dist(px0, py0, 30.0f, 10.0f, 34.0f, 13.0f, &t) < 1.1f || seg_dist(px0, py0, 34.0f, 13.0f, 33.0f, 16.0f, &t) < 1.1f) c = 0x8a4a1a; /* a curl */
                r += (f32)((c >> 16) & 255) * 0.25f, g += (f32)((c >> 8) & 255) * 0.25f, b += (f32)(c & 255) * 0.25f;
            }
            u8 *q = &px[((63 - y) * 64 + x) * 4];
            q[0] = (u8)r, q[1] = (u8)g, q[2] = (u8)b, q[3] = 255;
        }
    return made[blink & 1] = r_texture_create_rgba(64, 64, px);
}

/* 19-12 (the player's Blacktron mutant, from his photos): yellow, a lime-green patch over one side with dark green spots, that eye pink
 * with a dark ring, the other a black dot, thick angry brows; the mouth is under the breathing mask (actor_mask_model) */
/* 20-12 (the player's picture): the treasure goblin's face - a green goblin head with the green made yellow like his body:
 * dark ochre creases and eye hollows, fierce black brows, orange eyes, a wide grin with fangs (fleeing: gritted teeth). 64x64 as
 * peds_mutant_face (picture rows, top = 0, flipped on upload). */
u32 peds_goblin_face(int look) {
    static u32 made[4];
    look &= 3;
    if (made[look]) return made[look];
    static u8 px[64 * 64 * 4];
    const u32 skin = 0xFFDF00, crease = 0xB89000, hollow = 0x8A6200, ink = 0x141414, eye = 0xFF6A00, white = 0xF4F4EC;
    int blink = look & 1, snarl = look >> 1;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            f32 acc[3] = {0, 0, 0};
            for (int s2 = 0; s2 < 4; s2++) {
                f32 px0 = x + 0.25f + 0.5f * (s2 & 1), py0 = y + 0.25f + 0.5f * (s2 >> 1), t;
                f32 dx = px0 - 32.0f, ax = fabsf(dx), mx = 32.0f - ax; /* mx: the left half's x (the face is mirrored) */
                u32 c = skin;
                /* creases: down the cheeks, round the mouth, over the brow */
                if (seg_dist(mx, py0, 11.0f, 33.0f, 14.0f, 44.0f, &t) < 0.75f || seg_dist(mx, py0, 14.0f, 44.0f, 19.0f, 53.0f, &t) < 0.75f ||
                    seg_dist(mx, py0, 17.0f, 38.0f, 18.5f, 46.0f, &t) < 0.6f || seg_dist(mx, py0, 22.0f, 15.5f, 28.5f, 17.5f, &t) < 0.6f ||
                    seg_dist(mx, py0, 13.0f, 18.0f, 18.0f, 16.5f, &t) < 0.6f)
                    c = crease;
                { f32 hx = (mx - 22.5f) / 8.0f, hy = (py0 - 29.0f) / 5.2f; if (hx * hx + hy * hy < 1.0f && py0 > 22.0f + (mx - 14.0f) * 0.35f) c = hollow; }
                if (seg_dist(mx, py0, 14.0f, 20.0f, 29.5f, snarl ? 27.0f : 25.5f, &t) < 1.7f) c = ink; /* the angry brows (a V) */
                { f32 ex = mx - 23.0f, ey = py0 - 29.5f, r2 = ex * ex + ey * ey;
                  if (blink) { if (seg_dist(mx, py0, 19.5f, 29.5f, 26.5f, 30.5f, &t) < 0.9f) c = ink; }
                  else if (r2 < 3.4f * 3.4f) {
                      c = ink;
                      if (r2 < 2.6f * 2.6f && !(snarl && ey < -1.2f)) c = eye; /* (snarling: narrowed) */
                      if (r2 < 0.9f * 0.9f) c = ink;
                      f32 gx = ex - 0.9f, gy = ey + 0.9f; if (gx * gx + gy * gy < 0.55f * 0.55f) c = white;
                  } }
                if (seg_dist(mx, py0, 29.0f, 36.5f, 30.0f, 38.0f, &t) < 0.6f) c = crease; /* the nostrils */
                if (!snarl) { /* the grin: corners up, a black mouth, the top teeth with two fangs, two little fangs below */
                    f32 u = dx / 12.5f, top = 40.5f + 3.0f * (1.0f - u * u), bot = 40.5f + 10.0f * (1.0f - u * u);
                    if (ax < 12.5f && py0 > top - 0.9f && py0 < bot + 0.9f) {
                        c = ink;
                        if (ax < 10.5f && py0 > top + 0.4f && py0 < top + 2.6f) c = white;
                        for (int f = -1; f <= 1; f += 2) {
                            f32 fx = dx - f * 5.0f; if (fabsf(fx) < 1.4f - (py0 - top - 2.6f) * 0.4f && py0 > top && py0 < top + 6.0f) c = white;
                            f32 gx2 = dx - f * 2.8f; if (fabsf(gx2) < 1.2f - (bot - 0.2f - py0) * 0.4f && py0 < bot - 0.2f && py0 > bot - 3.5f) c = white;
                        }
                        if (c == white && fmodf(dx + 40.0f, 3.0f) < 0.35f && fabsf(fabsf(dx) - 5.0f) > 1.2f) c = ink; /* (the gaps between teeth) */
                    }
                } else { /* the snarl: a wide frown, gritted teeth */
                    f32 u = dx / 11.0f, top = 41.5f + 2.0f * u * u, bot = 49.5f + 1.0f * u * u;
                    if (ax < 11.0f && py0 > top - 1.0f && py0 < bot + 1.0f) {
                        c = ink;
                        if (ax < 9.8f && py0 > top + 0.3f && py0 < bot - 0.3f && fabsf(py0 - (top + bot) * 0.5f) > 0.5f) c = white;
                        if (c == white && fmodf(dx + 40.0f, 3.2f) < 0.4f) c = ink;
                    }
                }
                for (int ch = 0; ch < 3; ch++) acc[ch] += (f32)((c >> (16 - ch * 8)) & 255) * 0.25f;
            }
            u8 *q = &px[((63 - y) * 64 + x) * 4];
            q[0] = (u8)acc[0], q[1] = (u8)acc[1], q[2] = (u8)acc[2], q[3] = 255;
        }
    return made[look] = r_texture_create_rgba(64, 64, px);
}

/* the zombie: a lime-green head with darker creases, round red eyes with a glint, a crooked open mouth with a few teeth */
u32 peds_zombie_face(int blink) {
    static u32 made[2];
    blink &= 1;
    if (made[blink]) return made[blink];
    static u8 px[64 * 64 * 4];
    const u32 skin = 0xBCE070, crease = 0x82B45C, shade = 0x4E8E62, ink = 0x101410, red = 0xF01818, white = 0xF4F4EC;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            f32 acc[3] = {0, 0, 0};
            for (int s2 = 0; s2 < 4; s2++) {
                f32 px0 = x + 0.25f + 0.5f * (s2 & 1), py0 = y + 0.25f + 0.5f * (s2 >> 1), t;
                f32 dx = px0 - 32.0f, ax = fabsf(dx), mx = 32.0f - ax; /* (the left half's x: mirrored) */
                u32 c = skin;
                if (seg_dist(mx, py0, 14.0f, 17.0f, 22.0f, 14.5f, &t) < 0.9f || seg_dist(mx, py0, 22.0f, 14.5f, 30.0f, 17.0f, &t) < 0.9f || /* the brow */
                    seg_dist(mx, py0, 13.0f, 23.0f, 17.0f, 20.0f, &t) < 0.8f || seg_dist(mx, py0, 29.0f, 20.0f, 30.5f, 25.0f, &t) < 0.8f ||
                    seg_dist(mx, py0, 9.0f, 33.0f, 12.0f, 40.0f, &t) < 0.9f || seg_dist(mx, py0, 12.0f, 40.0f, 13.0f, 46.0f, &t) < 0.8f || /* the cheeks */
                    seg_dist(mx, py0, 19.0f, 41.0f, 17.0f, 48.0f, &t) < 0.8f) c = crease;
                f32 ex = mx - 22.5f, ey = py0 - 29.0f, r2 = ex * ex + ey * ey;
                { f32 hx = ex / 7.6f, hy = (ey - 1.6f) / 6.8f; if (hx * hx + hy * hy < 1.0f) c = crease; }
                if (ey > 4.0f && r2 < 7.6f * 7.6f && ex < 5.0f) c = shade; /* (dark under the eyes) */
                if (blink) { if (seg_dist(mx, py0, 18.0f, 30.0f, 27.0f, 30.0f, &t) < 1.1f) c = ink; }
                else if (r2 < 5.5f * 5.5f) {
                    c = r2 < 3.9f * 3.9f ? red : ink;
                    f32 gx = px0 - (dx < 0 ? 22.5f : 41.5f) + 0.8f, gy = ey + 1.4f;
                    if (gx * gx + gy * gy < 1.2f * 1.2f) c = white;
                }
                { f32 u = dx / 10.0f, top = 43.0f + 3.6f * u * u, bot = 51.0f + 2.0f * u * u; /* the mouth, its corners down */
                  if (ax < 10.0f && py0 > top && py0 < bot) {
                      c = ink;
                      if (py0 > top + 3.4f && py0 < bot - 1.4f && ((dx > -5.5f && dx < -0.8f) || (dx > 1.2f && dx < 5.0f))) c = white;
                  } }
                for (int ch = 0; ch < 3; ch++) acc[ch] += (f32)((c >> (16 - ch * 8)) & 255) * 0.25f;
            }
            u8 *q = &px[((63 - y) * 64 + x) * 4];
            q[0] = (u8)acc[0], q[1] = (u8)acc[1], q[2] = (u8)acc[2], q[3] = 255;
        }
    return made[blink] = r_texture_create_rgba(64, 64, px);
}

u32 peds_mutant_face(int blink) {
    static u32 made[2];
    if (made[blink & 1]) return made[blink & 1];
    static u8 px[64 * 64 * 4];
    const u32 skin = 0xFFDF00, lime = 0x9CCB3A, spot = 0x4E8A2A, ink = 0x141414, pink = 0xF050B0;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            f32 acc[3] = {0, 0, 0};
            for (int s2 = 0; s2 < 4; s2++) {
                f32 px0 = x + 0.25f + 0.5f * (s2 & 1), py0 = y + 0.25f + 0.5f * (s2 >> 1), t;
                u32 c = skin;
                /* the green patch: the left third and up round the eye, a wavy edge */
                f32 edge = 25.0f + 4.0f * sinf(py0 * 0.35f) + (py0 < 22.0f ? (22.0f - py0) * 0.6f : 0.0f);
                if (px0 < edge && py0 > 14.0f) {
                    c = lime;
                    static const f32 sp[5][3] = {{10, 40, 1.8f}, {16, 47, 1.4f}, {7, 30, 1.3f}, {19, 37, 1.1f}, {13, 53, 1.5f}};
                    for (int k = 0; k < 5; k++) { f32 dx = px0 - sp[k][0], dy = py0 - sp[k][1]; if (dx * dx + dy * dy < sp[k][2] * sp[k][2]) c = spot; }
                }
                for (int e = 0; e < 2; e++) {
                    f32 sx = e ? -1.0f : 1.0f, ex = e ? 41.0f : 23.0f;
                    f32 bx0 = 32.0f - sx * 14.5f, bx1 = 32.0f - sx * 5.0f;
                    if (seg_dist(px0, py0, bx0, 20.5f, bx1, 24.8f, &t) < 1.5f) c = ink; /* the angry brows */
                    if (blink) { if (seg_dist(px0, py0, ex - 3.0f, 29.5f, ex + 3.0f, 29.5f, &t) < 0.9f) c = ink; continue; }
                    f32 ddx = px0 - ex, ddy = py0 - 29.5f, r2 = ddx * ddx + ddy * ddy;
                    if (e == 0) { if (r2 < 4.2f * 4.2f) c = ink; if (r2 < 3.2f * 3.2f) c = pink; if (r2 < 1.0f) c = 0xFFFFFF; } /* the pink eye */
                    else if (r2 < 3.0f * 3.0f) c = ink;
                }
                for (int ch = 0; ch < 3; ch++) acc[ch] += (f32)((c >> (16 - ch * 8)) & 255) * 0.25f;
            }
            u8 *q = &px[((63 - y) * 64 + x) * 4];
            q[0] = (u8)acc[0], q[1] = (u8)acc[1], q[2] = (u8)acc[2], q[3] = 255;
        }
    return made[blink & 1] = r_texture_create_rgba(64, 64, px);
}

u32 peds_hard_face(int blink) {
    static u32 made[2];
    if (made[blink & 1]) return made[blink & 1];
    static u8 px[64 * 64 * 4];
    const u32 skin = 0xFFDF00, ink = 0x141414;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            f32 cov = 0, glint = 0;
            for (int s2 = 0; s2 < 4; s2++) { /* 4 samples: soft edges */
                f32 px0 = x + 0.25f + 0.5f * (s2 & 1), py0 = y + 0.25f + 0.5f * (s2 >> 1), t;
                int on = 0, wh = 0;
                for (int e = 0; e < 2; e++) {
                    f32 sx = e ? -1.0f : 1.0f, ex = e ? 41.0f : 23.0f;
                    /* brows: thick, the inner end lower (an angry look) */
                    f32 bx0 = 32.0f - sx * 14.5f, bx1 = 32.0f - sx * 5.0f;
                    if (seg_dist(px0, py0, bx0, 20.5f, bx1, 24.8f, &t) < 1.5f) on = 1;
                    if (blink) { if (seg_dist(px0, py0, ex - 3.0f, 29.5f, ex + 3.0f, 29.5f, &t) < 0.9f) on = 1; }
                    else {
                        f32 ddx = px0 - ex, ddy = py0 - 29.5f;
                        if (ddx * ddx + ddy * ddy < 3.0f * 3.0f) on = 1;
                        f32 gx = px0 - (ex + 1.0f), gy = py0 - 28.3f;
                        if (gx * gx + gy * gy < 1.15f * 1.15f) wh = 1; /* the white glint */
                    }
                }
                /* the crooked frown: low on the left, up at the right corner */
                if (seg_dist(px0, py0, 24.0f, 45.0f, 37.5f, 43.4f, &t) < 1.25f) on = 1;
                if (seg_dist(px0, py0, 37.5f, 43.4f, 41.0f, 41.4f, &t) < 1.25f) on = 1;
                if (seg_dist(px0, py0, 29.0f, 49.0f, 34.5f, 49.0f, &t) < 0.8f) on = 1; /* the short line under it */
                cov += on ? 0.25f : 0.0f;
                glint += wh ? 0.25f : 0.0f;
            }
            u32 c = skin;
            u8 *q = &px[((63 - y) * 64 + x) * 4];
            for (int ch = 0; ch < 3; ch++) {
                int sh = 16 - ch * 8;
                f32 v = ((skin >> sh) & 255) * (1.0f - cov) + ((ink >> sh) & 255) * cov;
                v = v * (1.0f - glint) + 255.0f * glint;
                q[ch] = (u8)v;
            }
            (void)c;
            q[3] = 255;
        }
    return made[blink & 1] = r_texture_create_rgba(64, 64, px);
}
/* 16-12: an old man's face with a big white beard (Ben Gunn; the player's picture of a LEGO head): bushy grey-white
 * brows, round black eyes with a glint, orange laugh lines, a cream beard over the whole lower face with a fluffy top edge and a
 * grey moustache over it (no mouth seen). 64x64 like peds_hard_face (picture rows, top = 0, flipped on upload). */
u32 peds_beard_face(int blink) {
    static u32 made[2];
    if (made[blink & 1]) return made[blink & 1];
    static u8 px[64 * 64 * 4];
    const u32 skin = 0xFFDF00;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            f32 acc[3] = {0, 0, 0};
            for (int s2 = 0; s2 < 4; s2++) { /* 4 samples: soft edges */
                f32 X = x + 0.25f + 0.5f * (s2 & 1), Y = y + 0.25f + 0.5f * (s2 >> 1), t;
                u32 col = skin;
                /* the beard: up to the cheekbones at the sides, lower in the middle (under the nose), a scalloped top */
                f32 dxm = (X - 32.0f) / 9.0f, top = 40.0f + 3.5f * expf(-dxm * dxm) + 1.1f * sinf(X * 0.75f);
                if (Y > top && Y < 62.0f) col = Y < top + 2.0f ? 0xE8E0CC : 0xF6F1E4; /* (the last rows: skin - the head's stud samples them) */
                for (int e = 0; e < 2; e++) {
                    f32 sx = e ? -1.0f : 1.0f, ex = e ? 41.0f : 23.0f;
                    /* the moustache: two grey lobes from under the nose, drooping outwards */
                    /* (a wide, wavy band under the nose - not drooping: that read as a frown) */
                    if (seg_dist(X, Y, 32.0f, 45.0f, 32.0f - sx * 6.0f, 45.6f, &t) < 2.0f ||
                        seg_dist(X, Y, 32.0f - sx * 6.0f, 45.6f, 32.0f - sx * 11.5f, 46.6f, &t) < 2.0f - t * 1.0f) col = 0xB4B4B8;
                    /* laugh lines beside the eyes (orange) */
                    f32 lx = ex - sx * 7.0f;
                    if (seg_dist(X, Y, lx, 28.0f, lx - sx * 2.6f, 27.0f, &t) < 0.55f || seg_dist(X, Y, lx, 30.6f, lx - sx * 2.6f, 31.4f, &t) < 0.55f) col = 0xE8883A;
                    /* bushy brows: white on top, grey under */
                    f32 bx0 = ex + sx * 5.0f, bx1 = ex - sx * 6.5f; /* (inner end high, outer end drooping: kind, not angry) */
                    f32 bd = seg_dist(X, Y, bx0, 21.0f, bx1, 24.0f, &t);
                    if (bd < 2.4f) col = Y > 22.6f - t * 2.0f + 0.8f ? 0xA8A8AC : 0xE4E4E4;
                    /* the eyes */
                    if (blink) { if (seg_dist(X, Y, ex - 3.0f, 29.5f, ex + 3.0f, 29.5f, &t) < 0.9f) col = 0x141414; }
                    else {
                        f32 ddx = X - ex, ddy = Y - 29.5f, gx = X - (ex + 1.0f), gy = Y - 28.3f;
                        if (ddx * ddx + ddy * ddy < 3.2f * 3.2f) col = gx * gx + gy * gy < 1.15f * 1.15f ? 0xFFFFFF : 0x141414;
                    }
                }
                for (int ch = 0; ch < 3; ch++) acc[ch] += ((col >> (16 - ch * 8)) & 255) * 0.25f;
            }
            u8 *q = &px[((63 - y) * 64 + x) * 4];
            q[0] = (u8)acc[0]; q[1] = (u8)acc[1]; q[2] = (u8)acc[2]; q[3] = 255;
        }
    return made[blink & 1] = r_texture_create_rgba(64, 64, px);
}
/* round 58: helmet2 (black) with the visor - its lighter band in the texture - neon green like the nh hat's visor */
static void visor_green(u8 *p, int n) {
    for (int i = 0; i < n; i++, p += 4) {
        int l = (p[0] + p[1] + p[2]) / 3, x = i % 64, y = i / 64; /* (64x64: rows 0-11 = the visor over the forehead, column 0-1 =
                                                                    * the chin guard (stays black); tested with a colour grid) */
        if (y < 12 && x >= 2) { /* the visor: neon green, its shading kept */
            f32 k = 0.75f + 0.25f * (l - 60) / 140.0f;
            k = k > 1.0f ? 1.0f : k < 0.7f ? 0.7f : k;
            p[0] = (u8)(170 * k), p[1] = (u8)(255 * k), p[2] = (u8)(40 * k);
        }
    }
}
/* round 58: leg_bkbl (black legs, blue hips) -> white legs, black hips */
static void legs_wb(u8 *p, int n) {
    for (int i = 0; i < n; i++, p += 4) {
        int blue = p[2] > p[0] + 60;
        int l = (p[0] + p[1] + p[2]) / 3;
        u8 v = blue ? (u8)(22 + l / 12) : (u8)MIN(255, 200 + l);
        p[0] = p[1] = p[2] = v;
    }
}
static void legs_sw(u8 *p, int n) {
    for (int i = 0; i < n; i++, p += 4)
        if (p[0] < 110) p[0] = 0xFF, p[1] = 0xD8, p[2] = 0x3A; /* (the hands' yellow) */
}
u32 peds_legs_swim(void) {
    static u32 t;
    if (!t) t = texcache_get_mapped("menudata/partdb/leg_bkrd.brt", legs_sw);
    return t;
}
u32 peds_legs_white_black(void) {
    static u32 t;
    if (!t) t = texcache_get_mapped("menudata/partdb/leg_bkbl.brt", legs_wb);
    return t;
}
u32 peds_visor_helmet(void) { /* (round 58b: the helmet itself is all black - the green visor is a see-through shell, actor_visor_model) */
    static u32 t;
    (void)visor_green;
    if (!t) t = texcache_get("menudata/partdb/helmet2.brt");
    return t;
}

/* The skeleton's suit (round 47): an all-white figure with black bones - the inverse of LEGO's glow-in-the-dark skeleton
 * minifig (black suit, white bones). rr1's chest 32x32 lies on the torso front with row 0 at the WAIST (row 31 = neck),
 * x across the front; the back, arms and hands sample the column x 0-2 (back ~ (1,15), hands ~ (1,22)) -> kept white.
 * Legs: each leg front shows the whole texture (row 0 = ankle, the left leg mirrored), sides/back/feet sample x 8-15,
 * y 0-7 -> kept white. Ribcage: sternum, 4 pairs of ribs curving down and out, spine + pelvis; legs: thigh bone, knee,
 * shin bone. Vertex colours lifted to white (actor_whiten - before the figure was silver-grey).
 * BRW_TEXDBG=1: a colour grid instead (8x8 cells), 2: + a gradient in x 0-7 (where the back/arms/hands sample). */
static u32 g_skel_tex[2]; /* 18-12: the skeleton's chest and legs (made once - also in the clothes shop / barracks: SKELET) */
static void skeleton_texes(void);
static void skeleton_suit(Actor *k, Arena *a) {
    skeleton_texes();
    actor_retexture_tex(k, a, "rr_chst", g_skel_tex[0]);
    actor_retexture_tex(k, a, "rr_leg", g_skel_tex[1]);
    actor_whiten(k, a);
}
static void skeleton_texes(void) {
    if (g_skel_tex[0]) return;
    static u8 px[32 * 32 * 4];
    const char *dbs = plat_getenv("BRW_TEXDBG");
    int dbg = dbs ? atoi(dbs) : 0;
    static const u32 grid[16] = {0xff0000, 0x00ff00, 0x0000ff, 0xffff00, 0xff00ff, 0x00ffff, 0x800000, 0x008000,
                                 0x000080, 0x808000, 0x800080, 0x008080, 0xff8000, 0x8000ff, 0x00ff80, 0x404040};
    const u32 ink = 0x141414;
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            u32 col = 0xffffff;
            f32 dx = fabsf(x - 16.0f), yy = 31.0f - y; /* yy: 0 = neck, down the chest */
            if (dx < 1.1f && yy >= 3.0f && yy < 20.0f) col = ink;                       /* sternum */
            for (int r = 0; r < 4; r++) { /* ribs: from the sternum out and down, shorter further down */
                f32 ry = 4.5f + r * 3.6f + dx * dx * 0.03f;
                if (dx > 2.2f && dx < 13.0f - r * 1.2f && fabsf(yy - ry) < 0.95f) col = ink;
            }
            if (dx < 1.1f && yy >= 21.0f && yy < 25.0f) col = ink;                      /* spine below the ribs */
            if (yy >= 25.5f && yy < 28.5f && dx < 9.0f - (yy - 25.5f)) col = ink;      /* pelvis */
            if (x < 3) col = 0xffffff;                                                 /* (back, arms, hands) */
            if (dbg) col = grid[(y / 8) * 4 + x / 8];
            if (dbg == 2 && x < 8) col = ((u32)(x * 36) << 16) | ((u32)(y * 8) << 8) | 0x40;
            u8 *q = &px[(y * 32 + x) * 4];
            q[0] = (u8)(col >> 16); q[1] = (u8)(col >> 8); q[2] = (u8)col; q[3] = 255;
        }
    g_skel_tex[0] = r_texture_create_rgba(32, 32, px);
    static u8 lp[32 * 32 * 4];
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            u32 col = 0xffffff;
            f32 dx = fabsf(x - 16.0f);
            if (y >= 19 && y <= 27 && dx < 2.6f) col = ink;                              /* thigh bone */
            if (y >= 26 && y <= 29 && dx < 5.0f) col = ink;                             /* its hip end */
            if (y >= 16 && y <= 18 && dx < 5.5f && dx > 0.9f) col = ink;                /* knee: two knobs */
            if (y >= 10 && y <= 15 && (fabsf(x - 13.0f) < 1.4f || fabsf(x - 19.0f) < 1.4f)) col = ink; /* shin: two bones */
            if (y >= 8 && y <= 10 && dx < 5.0f) col = ink;                              /* ankle */
            if (dbg) col = grid[(y / 8) * 4 + x / 8];
            u8 *q = &lp[(y * 32 + x) * 4];
            q[0] = (u8)(col >> 16); q[1] = (u8)(col >> 8); q[2] = (u8)col; q[3] = 255;
        }
    g_skel_tex[1] = r_texture_create_rgba(32, 32, lp);
}

static void peds_init_kinds(Peds *ps, Arena *a, const char *root);
/* 24-12: the driver builder's own hats and hair (actor_wear_part) for the figures that had none - our head with nothing on
 * it (the old "hair" was rr1's helmet in a hair texture, and that helmet goes with our head). One copy of each part for all
 * kinds (they share it like the caps); the choice goes by the kind's number, not rnd() (the tests stay the same). */
static int kind_bare(const Actor *k) { return g_head && k->head == g_head && !k->cap && k->helmet_over <= 0 && !k->visor; }
static int kind_face(const Actor *k, const char *pre) {
    char p[64];
    snprintf(p, sizeof p, "menudata/partdb/%s_dflt.brt", pre);
    u32 t = texcache_get(p);
    return t && k->head_tex[0] == t;
}
static void kind_wear(Actor *k, Arena *a, const char *root, const char *name) {
    static struct { const char *name; Model *hat, *head; } cache[24];
    static int n;
    int i = 0;
    while (i < n && strcmp(cache[i].name, name)) i++;
    if (i == n) {
        if (n >= 24 || !actor_part_hat_exists(root, name)) return;
        cache[n].name = name, cache[n].hat = actor_part_hat(a, root, name), cache[n].head = actor_part_head(a, root, name);
        n++;
    }
    if (!cache[i].hat) return;
    k->cap = cache[i].hat;
    if (cache[i].head && k->head) k->head = cache[i].head, k->head_capsp = 1;
}
static void kinds_wear_parts(Peds *ps, Arena *a, const char *root) {
    static const char *women[] = {"gh_hair", "gh_hair1", "gh_hair2", "ww_hat"};
    static const char *men[] = {"mh_hair", "mh_hair1", "mh_hair2", "mm_hat", "jt_hat"};
    static const char *wface[] = {"lg", "gs", "gm", "vv", "ww"};
    for (int k = 0; k < ps->nkinds; k++) {
        Actor *ak = &ps->kind[k];
        const char *part = NULL;
        if (!strcmp(g_klabel[k], "winrrcar_guy1_kk_face")) part = "il_hair"; /* (our head on the islander's own figure: head_raw) */
        else if (!kind_bare(ak)) continue;
        else if (k >= g_pir0 && k < g_pir0 + g_npir) part = "bj_hat";
        else if (k >= g_adm0 && k < g_adm0 + g_nadm) part = "al_hat";
        else if (k >= g_kni0 && k < g_kni0 + g_nkni) part = "helmet2";
        else if (k >= g_oct0 && k < g_oct0 + g_noct) part = "mh_hair";
        else if (g_ice0 >= 0 && k > g_ice0 && k < g_ice0 + g_nice) part = "mh_hair1";
        else if (k == g_zom) continue;
        else if (k == g_paed) part = "gh_hair2";
        else if (g_bch0 >= 0 && k == g_bch0) part = "mh_hair";
        else if (g_bch0 >= 0 && k == g_bch0 + 1) part = "gh_hair";
        else if (k == g_gunn) part = "mh_hair1"; /* (white, as his beard) */
        else if (kind_face(ak, "sk") || kind_face(ak, "ap")) continue; /* (the skeletons and the alien stay bald) */
        else {
            int w = 0;
            for (int f = 0; f < 5; f++) w |= kind_face(ak, wface[f]);
            part = w ? women[k % 4] : men[k % 5];
        }
        kind_wear(ak, a, root, part);
        if (TESTENV("BRW_LOGHATS")) LOG("hats: kind %d %s -> %s", k, g_klabel[k], ak->cap ? part : "(none)");
    }
}

void peds_init(Peds *ps, Arena *a, const char *root) {
    actor_share(a); /* round 69: one rr1/guy1 model + skeleton for all the kinds */
    peds_init_kinds(ps, a, root);
    actor_share(NULL);
}

static void peds_init_kinds(Peds *ps, Arena *a, const char *root) {
    memset(ps, 0, sizeof *ps);
    g_head = actor_head_model(a, root);
    const char *fig = TESTENV("BRW_PED_FIG"); /* test: try any figure (menudata path) */
    const char *only = TESTENV("BRW_PED_KIND"); /* test: just this street kind (index) */
    if (fig) {
        ps->test = 1;
        if (actor_init(&ps->kind[0], a, root, fig, "zz_")) ps->nkinds = 1;
        ps->nstreet_kinds = ps->nkinds;
        LOG("pedestrians: test figure %s (%d)", fig, ps->nkinds);
        return;
    }
    const char *legs[3] = {"menudata/circuit4/guy1.brm", "menudata/circuit5/guy1.brm", "menudata/winvvcar/guy1.brm"};
    for (int i = 0; i < (int)(sizeof k_walk / sizeof k_walk[0]); i++) add_kind(ps, a, root, k_walk[i], NULL);
    for (int i = 0; i < (int)(sizeof k_drive / sizeof k_drive[0]); i++) add_kind(ps, a, root, legs[i % 3], k_drive[i]);
    { /* create-a-racer people (menudata/partdb): Rocket Racer's figure with other chests, legs,
       * helmets and faces - a skeleton and townsfolk */
        static const char *cust[][4] = {
            {"menudata/cb_set/white.brt", "menudata/partdb/leg_wht.brt", "menudata/cb_set/white.brt", "menudata/partdb/sk_dflt.brt"},
            {"menudata/partdb/eo_chst.brt", "menudata/partdb/leg_blue.brt", "menudata/partdb/helmet01.brt", "menudata/partdb/lg_dflt.brt"},
            {"menudata/partdb/mj_chst.brt", "menudata/partdb/leg_blck.brt", "menudata/partdb/helmet02.brt", "menudata/partdb/lh_dflt.brt"},
            {"menudata/partdb/gs_chst.brt", "menudata/partdb/leg_grn.brt", "menudata/partdb/helmet03.brt", "menudata/partdb/lm_dflt.brt"},
            {"menudata/partdb/cc_chst.brt", "menudata/partdb/leg_red.brt", "menudata/partdb/helmet2.brt", "menudata/partdb/ls_dflt.brt"},
            {"menudata/partdb/nh_chst.brt", "menudata/partdb/leg_dkgr.brt", "menudata/partdb/helmetvv.brt", "menudata/partdb/wc_dflt.brt"},
        };
        for (int i = 0; i < 6; i++) {
            int k = add_kind(ps, a, root, "menudata/circuit7/rr1.brm", NULL);
            if (k < 0) break;
            if (i == 0) { g_kvoice[k] = VG_SKL; g_skel = k; } /* the skeleton */
            snprintf(g_klabel[k], sizeof g_klabel[0], i == 0 ? "skeleton" : "racer_m_helmet_%d", i);
            actor_retexture(&ps->kind[k], a, "rr_chst", cust[i][0]);
            actor_retexture(&ps->kind[k], a, "rr_leg", cust[i][1]);
            actor_retexture(&ps->kind[k], a, "helmetrr", cust[i][2]);
            actor_retexture(&ps->kind[k], a, "rr_dflt", cust[i][3]);
            actor_retexture(&ps->kind[k], a, "rr_blink", cust[i][3]);
            actor_retexture(&ps->kind[k], a, "rr_happy", cust[i][3]);
            static const char *cf[] = {"sk", "lg", "lh", "lm", "ls", "wc"};
            give_head(&ps->kind[k], cf[i]);
            if (i == 0) skeleton_suit(&ps->kind[k], a);
        }
    }
    { /* ordinary townsfolk: normal faces, hair instead of a helmet, everyday clothes (LEGO Racers' own
       * chests and plain jumpers in brick colours) - they walk the streets and march as demonstrators */
        static const char *face[] = {"lg", "lh", "lm", "ls", "wc", "jt", "gs", "gm", "rr"};
        static const char *hair[] = {"gh_hair", "gh_hair2", "il_hair", "gh_hair1"};
        static const char *legs[] = {"leg_blue", "leg_blck", "leg_brwn", "leg_dgbl", "leg_ltgr", "leg_red", "leg_dkgr", "leg_wht"};
        static const char *chest[] = {"eo_chst", "mj_chst", "jt_chst", "vb_chst", "sb_chst", "gs_chst", "", "", "", "", "", ""};
        static const u32 jumper[] = {0xC91A09, 0x0055BF, 0x237841, 0xF2CD37, 0xF4F4F4, 0x6a3a18};
        g_cit0 = ps->nkinds;
        for (int i = 0; i < 12; i++) {
            int k = add_kind(ps, a, root, "menudata/circuit7/rr1.brm", NULL);
            if (k < 0) break;
            char p[64];
            if (chest[i][0]) {
                snprintf(p, sizeof p, "menudata/partdb/%s.brt", chest[i]);
                actor_retexture(&ps->kind[k], a, "rr_chst", p);
            } else { /* a plain jumper, some with a stripe or a little badge */
                static u8 px[32 * 32 * 4];
                u32 c = jumper[(i - 6) % 6], c2 = jumper[(i + 1) % 6];
                for (int y = 0; y < 32; y++)
                    for (int x = 0; x < 32; x++) {
                        u32 col = c;
                        if ((i & 1) && y >= 13 && y < 17) col = c2;                          /* stripe */
                        if (!(i & 1) && x >= 13 && x < 19 && y >= 9 && y < 15) col = c2;     /* badge */
                        /* (no yellow "neck" up here: these top rows are also the shoulder pads of rr1's arms - a yellow lump
                         * stuck out behind the shoulder) */
                        u8 *q = &px[(y * 32 + x) * 4];
                        q[0] = (u8)(col >> 16); q[1] = (u8)(col >> 8); q[2] = (u8)col; q[3] = 255;
                    }
                actor_retexture_tex(&ps->kind[k], a, "rr_chst", r_texture_create_rgba(32, 32, px));
            }
            snprintf(p, sizeof p, "menudata/partdb/%s.brt", legs[i % 8]);
            actor_retexture(&ps->kind[k], a, "rr_leg", p);
            snprintf(p, sizeof p, "menudata/partdb/%s.brt", hair[i % 4]);
            actor_retexture(&ps->kind[k], a, "helmetrr", p);
            const char *f = face[(i * 5) % 9];
            snprintf(p, sizeof p, "menudata/partdb/%s_dflt.brt", f);
            actor_retexture(&ps->kind[k], a, "rr_dflt", p);
            snprintf(p, sizeof p, "menudata/partdb/%s_blink.brt", f);
            actor_retexture(&ps->kind[k], a, "rr_blink", p);
            snprintf(p, sizeof p, "menudata/partdb/%s_happy.brt", f);
            actor_retexture(&ps->kind[k], a, "rr_happy", p);
            give_head(&ps->kind[k], f);
            snprintf(g_klabel[k], sizeof g_klabel[0], "borger_%s_%s", f, chest[i][0] ? chest[i] : "troeje");
        }
        g_ncit = ps->nkinds - g_cit0;
        if (TESTENV("BRW_PED_KIND")) LOG("citizens: kinds %d..%d", g_cit0, ps->nkinds - 1);
    }
    { /* the demonstrators' signs: a stick and a white board with a silly slogan in blocky letters (both sides) */
        static const char *slogan[][2] = {{"SHARE YOUR", "GOLD!"}, {"STOP", "BRICK HATE"}, {"BRICKS", "FOR ALL"}, {"I CAN'T", "BUILD!"}, {"MY BRICKS", "MY CHOICE"}, {"CANNON-FREE", "HARBOUR NOW"}};
        for (int s = 0; s < (int)(sizeof slogan / sizeof slogan[0]); s++) {
            MeshBuilder mb;
            if (!mb_begin(&mb, a, 10.0f)) break;
            mb_box(&mb, v3(-0.15f, 0, -0.15f), v3(0.15f, 4.9f, 0.15f), 0x8a6038);                 /* stick: just into the board's bottom edge
                                                                                                    * (it went up through the board) */
            mb_box(&mb, v3(-0.12f, 4.6f, -3.7f), v3(0.12f, 8.6f, 3.7f), 0xE8E6DC);                 /* board */
            u32 ink = s & 1 ? 0xA8261C : 0x24508C;
            for (int line = 0; line < 2; line++) { /* (21-12: in the chosen language - block_text) */
                f32 y = line ? 5.45f : 7.25f;
                block_text(&mb, slogan[s][line], v3(0.12f, y, 0), v3(0, 0, -1), v3(1, 0, 0), 0.3f, 0.02f, 6.8f, ink);  /* front */
                block_text(&mb, slogan[s][line], v3(-0.12f, y, 0), v3(0, 0, 1), v3(-1, 0, 0), 0.3f, 0.02f, 6.8f, ink); /* back */
            }
            ps->sign[ps->nsign++] = mb_finish(&mb, "sign");
        }
        { /* round 69e: Skuddi's sign - his QR code (error level M, made with the
           * Python qrcode package) as flat squares (sharp at any distance, scannable from the screen) over a red SUBSCRIBE
           * button with white letters; the same on both sides (each side reads the right way round) */
            static const char *qr[29] = {
    "#######.##....#.###...#######",
    "#.....#..#.##...#..#..#.....#",
    "#.###.#...##..#..####.#.###.#",
    "#.###.#.#.#.#..##..#..#.###.#",
    "#.###.#.#.##..#.###...#.###.#",
    "#.....#.####....##.#..#.....#",
    "#######.#.#.#.#.#.#.#.#######",
    "........#.#.##.#.###.........",
    "#...#.###.#.##.....#######..#",
    ".#.###..#.##.##.#.#..########",
    "####.###.#.....###...#.##...#",
    "...###..##....##.#.##.#.##.##",
    "..#.###.###..###....##.....#.",
    ".#..##.####.#...#...#.#.#####",
    ".#...####..#.###....#...###.#",
    "##...#.......#.#.##.#......##",
    "#..##.#..#.###.#.#.###.#...#.",
    "#.###..##....###.##..#####.##",
    "...#####.####..#......#.#.#.#",
    "..##.#.#....#.#.####..#....##",
    "##.####...#..##.##.#######..#",
    "........##..#..##..##...#...#",
    "#######.#.######.####.#.###.#",
    "#.....#..###.#.######...#...#",
    "#.###.#.##...#.#.#.#######.#.",
    "#.###.#...##..###.#.##.#....#",
    "#.###.#..#.#.#.#####.....####",
    "#.....#..#.#.###.#.##.#.##.##",
    "#######.#..###...#..#..##..#." };
            MeshBuilder mq;
            if (mb_begin(&mq, a, 10.0f)) {
                const f32 PX = 0.13f, QT = 9.47f, W = 2.3f, TP = 0.12f;
                mb_box(&mq, v3(-0.15f, 0, -0.15f), v3(0.15f, 4.7f, 0.15f), 0x8a6038);      /* stick */
                mb_box(&mq, v3(-0.12f, 4.6f, -W), v3(0.12f, 9.85f, W), 0xF8F8F8);         /* white board (the quiet zone round the code) */
                for (int side = 0; side < 2; side++) {
                    f32 x = side ? -0.125f : 0.125f, sg = side ? -1.0f : 1.0f; /* front: +x, the viewer's left = +z; back: mirrored */
#define SQ(z0_, z1_, y0_, y1_, col_) do { f32 za_ = sg * (z0_), zb_ = sg * (z1_); \
        if (side) mb_quad(&mq, v3(x, y0_, za_), v3(x, y0_, zb_), v3(x, y1_, zb_), v3(x, y1_, za_), col_, 1.0f); \
        else mb_quad(&mq, v3(x, y0_, za_), v3(x, y1_, za_), v3(x, y1_, zb_), v3(x, y0_, zb_), col_, 1.0f); } while (0)
                    for (int r = 0; r < 29; r++)
                        for (int c = 0; c < 29;) {
                            if (qr[r][c] != '#') { c++; continue; }
                            int e = c;
                            while (e < 29 && qr[r][e] == '#') e++;
                            f32 zl = 29 * PX * 0.5f - c * PX, zr = 29 * PX * 0.5f - e * PX, yt = QT - r * PX;
                            SQ(zl, zr, yt - PX, yt, 0x101010);
                            c = e;
                        }
                    SQ(2.2f, -2.2f, 4.72f, 5.58f, 0xE01010); /* the red button */
                    x = side ? -0.135f : 0.135f; /* (the letters a hair in front of the button) */
                    const char *t = "SUBSCRIBE";
                    f32 tw = 9 * 4 * TP - TP;
                    for (int k = 0; k < 9; k++) {
                        const char *g = glyph(t[k]);
                        for (int rr = 0; rr < 5; rr++)
                            for (int q = 0; q < 3; q++) {
                                if (g[rr * 3 + q] != '1') continue;
                                f32 zl = tw * 0.5f - (k * 4 + q) * TP, y = 4.85f + (4 - rr) * TP;
                                SQ(zl, zl - TP, y, y + TP, 0xFFFFFF);
                            }
                    }
#undef SQ
                }
                g_qr_sign = mb_finish(&mq, "qrsign");
            }
        }
        MeshBuilder mb; /* round 69: the road blockade's banner - orange with white letters (Just Stop Oil style), both sides */
        if (mb_begin(&mb, a, 10.0f)) {
            mb_box(&mb, v3(-0.08f, 0.15f, -4.2f), v3(0.08f, 2.9f, 4.2f), 0xF07A28);
            block_text(&mb, "STOP REDBEARD", v3(0.08f, 1.5f, 0), v3(0, 0, -1), v3(1, 0, 0), 1.0f, 0.05f, 7.6f, 0xFFFFFF);
            block_text(&mb, "STOP REDBEARD", v3(-0.08f, 1.5f, 0), v3(0, 0, 1), v3(-1, 0, 0), 1.0f, 0.05f, 7.6f, 0xFFFFFF);
            ps->banner = mb_finish(&mb, "banner");
        }
    }
    if (only && atoi(only) < ps->nkinds) { /* test: only this one on the street */
        ps->kind[0] = ps->kind[atoi(only)];
        ps->nkinds = 1;
        ps->test = 1;
    }
    { /* round 47b: two gentlemen in black suits (the sb jacket) with beards - they were pirates, but looked like ordinary people */
        static const char *gent[][4] = {{"sb_chst", "leg_brwn", "gh_hair", "bj"}, {"sb_chst", "leg_dgbl", "gh_hair", "bb"}};
        for (int i = 0; i < 2 && !only; i++) {
            int k = add_kind(ps, a, root, "menudata/circuit7/rr1.brm", NULL);
            if (k < 0) break;
            char p[64];
            snprintf(p, sizeof p, "menudata/partdb/%s.brt", gent[i][0]); actor_retexture(&ps->kind[k], a, "rr_chst", p);
            snprintf(p, sizeof p, "menudata/partdb/%s.brt", gent[i][1]); actor_retexture(&ps->kind[k], a, "rr_leg", p);
            snprintf(p, sizeof p, "menudata/partdb/%s.brt", gent[i][2]); actor_retexture(&ps->kind[k], a, "helmetrr", p);
            snprintf(p, sizeof p, "menudata/partdb/%s_dflt.brt", gent[i][3]);
            actor_retexture(&ps->kind[k], a, "rr_dflt", p);
            actor_retexture(&ps->kind[k], a, "rr_blink", p);
            actor_retexture(&ps->kind[k], a, "rr_happy", p);
            give_head(&ps->kind[k], gent[i][3]);
            snprintf(g_klabel[k], sizeof g_klabel[0], "herre_%s_sb_chst", gent[i][3]);
        }
    }
    ps->nstreet_kinds = ps->nkinds;
    { /* the policeman (classic LEGO Town): Rocket Racer's figure, black jacket with white buttons and a badge, black
       * trousers, white hat, a friendly face */
        int k = add_kind(ps, a, root, "menudata/circuit7/rr1.brm", NULL);
        if (k >= 0) {
            static u8 px[32 * 32 * 4];
            for (int y = 0; y < 32; y++)
                for (int x = 0; x < 32; x++) {
                    u32 col = 0x1b1b1b;
                    if (x >= 15 && x <= 16 && y > 4 && y < 30 && (y % 5) < 2) col = 0xF4F4F4;        /* buttons */
                    if (x >= 20 && x <= 24 && y >= 8 && y <= 12) col = 0xd8dce0;                     /* badge */
                    if (y < 3 && x > 11 && x < 21) col = 0xF2CD37;                                   /* neck */
                    u8 *q = &px[(y * 32 + x) * 4];
                    q[0] = (u8)(col >> 16); q[1] = (u8)(col >> 8); q[2] = (u8)col; q[3] = 255;
                }
            u32 uniform = r_texture_create_rgba(32, 32, px);
            actor_retexture_tex(&ps->kind[k], a, "rr_chst", uniform);
            actor_retexture(&ps->kind[k], a, "rr_leg", "menudata/partdb/leg_blck.brt");
            actor_retexture(&ps->kind[k], a, "helmetrr", "menudata/cb_set/white.brt");
            actor_retexture(&ps->kind[k], a, "rr_dflt", "menudata/partdb/lg_dflt.brt");
            actor_retexture(&ps->kind[k], a, "rr_blink", "menudata/partdb/lg_blink.brt");
            actor_retexture(&ps->kind[k], a, "rr_happy", "menudata/partdb/lg_happy.brt");
            g_kvoice[k] = VG_POL;
            g_cop = k;
            snprintf(g_klabel[k], sizeof g_klabel[0], "officer");
            /* round 48: the same policeman, but with a normal man's minifig head (the classic smile, lh) under the
             * helmet: our head + rr1's helmet kept, scaled up over it (Actor.helmet_over) */
            int k2 = g_head ? add_kind(ps, a, root, "menudata/circuit7/rr1.brm", NULL) : -1;
            if (k2 >= 0) {
                actor_retexture_tex(&ps->kind[k2], a, "rr_chst", uniform);
                actor_retexture(&ps->kind[k2], a, "rr_leg", "menudata/partdb/leg_blck.brt");
                actor_retexture(&ps->kind[k2], a, "helmetrr", "menudata/cb_set/white.brt");
                give_head(&ps->kind[k2], "lh");
                const char *hs = plat_getenv("BRW_HELMET_S");
                ps->kind[k2].helmet_over = hs ? (f32)atof(hs) : 1.03f;
                g_kvoice[k2] = VG_POL;
                g_cop2 = k2;
                snprintf(g_klabel[k2], sizeof g_klabel[0], "officer_helmet_lh");
            }
        }
    }
    { /* 16-12: the ambulance man - white with a red cross, white trousers, a white cap, the classic smile */
        int k = g_head ? add_kind(ps, a, root, "menudata/circuit7/rr1.brm", NULL) : -1;
        if (k >= 0) {
            actor_retexture_tex(&ps->kind[k], a, "rr_chst", peds_body_texture(0xF4F4F4, BODY_CROSS));
            actor_retexture(&ps->kind[k], a, "rr_leg", "menudata/partdb/leg_wht.brt");
            actor_retexture(&ps->kind[k], a, "helmetrr", "menudata/cb_set/white.brt");
            give_head(&ps->kind[k], "lh");
            g_kvoice[k] = VG_STR;
            g_medic = k;
            snprintf(g_klabel[k], sizeof g_klabel[0], "samarit_lh");
        }
        k = g_head ? add_kind(ps, a, root, "menudata/circuit7/rr1.brm", NULL) : -1; /* (the driver: an ordinary figure, all white) */
        if (k >= 0) {
            actor_retexture_tex(&ps->kind[k], a, "rr_chst", peds_body_texture(0xF4F4F4, BODY_PLAIN));
            actor_retexture(&ps->kind[k], a, "rr_leg", "menudata/partdb/leg_wht.brt");
            actor_retexture(&ps->kind[k], a, "helmetrr", "menudata/partdb/gh_hair.brt");
            give_head(&ps->kind[k], "lm");
            g_kvoice[k] = VG_STR;
            g_amb_drv = k;
            snprintf(g_klabel[k], sizeof g_klabel[0], "ambulancefoerer_lm");
        }
    }
    { /* the military's soldier: camouflage all over, a cap, the face with the sunglasses (parts sheet head 17) */
        int k = g_head ? add_kind(ps, a, root, "menudata/circuit7/rr1.brm", NULL) : -1;
        if (k >= 0) {
            actor_retexture_tex(&ps->kind[k], a, "rr_chst", peds_body_texture(0, BODY_CAMO));
            actor_retexture_tex(&ps->kind[k], a, "rr_leg", peds_legs_camo());
            if (!actor_print_all(&ps->kind[k], a, 3)) LOG("soldier: no camouflage on the arms");
            give_head(&ps->kind[k], "ls");
            ps->kind[k].cap = actor_cap_model(a, CAP_CAMO);
            g_kvoice[k] = VG_POL;
            g_soldier = k;
            snprintf(g_klabel[k], sizeof g_klabel[0], "soldier_ls_camo");
        }
    }
    { /* round 47c: the activists - their own figures, used for nothing else (demonstrations and the dynamite activist): T-shirts in
       * bright colours with a heart or a ring on the front, jeans-ish legs, hair */
        static const char *face[] = {"lg", "lh", "lm", "tc", "wc", "jt"}; /* (round 48: aktivist 4 ls -> tc, head ID 25) */
        static const char *hair[] = {"gh_hair2", "il_hair", "gh_hair", "gh_hair2", "il_hair", "gh_hair"};
        static const char *legs[] = {"leg_blue", "leg_dgbl", "leg_brwn", "leg_grn", "leg_blue", "leg_ltgr"};
        static const u32 shirt[] = {0xF4F4F4, 0x4b9f4a, 0xFE8A18, 0xA5CA18, 0x8a5fa8, 0xF2CD37};
        static const u32 mark[] = {0xC91A09, 0xF2CD37, 0x1b1b1b, 0xC91A09, 0xF4F4F4, 0x0055BF};
        g_act0 = ps->nkinds;
        for (int i = 0; i < 6; i++) {
            if (i == 0 || i == 2 || i == 5) continue; /* (round 47g/h: the player deleted aktivist_1_lg, _3_lm and _6_jt) */
            int k = add_kind(ps, a, root, "menudata/circuit7/rr1.brm", NULL);
            if (k < 0) break;
            static u8 px[32 * 32 * 4];
            for (int y = 0; y < 32; y++)
                for (int x = 0; x < 32; x++) {
                    u32 col = shirt[i];
                    f32 dx = (f32)x - 15.5f, dy = (f32)y - 13.0f;
                    if (i & 1) { /* a ring with a line down it */
                        f32 r = sqrtf(dx * dx + dy * dy);
                        if ((r > 6.3f && r < 8.4f) || (fabsf(dx) < 1.0f && r < 7.5f)) col = mark[i];
                    } else { /* a heart */
                        f32 hx = fabsf(dx) / 8.0f, hy = dy / 8.0f + 0.2f; /* (the texture is upside down on the chest) */
                        f32 q = hx * hx + hy * hy - 1.0f;
                        if (q * q * q - hx * hx * hy * hy * hy < 0) col = mark[i];
                    }
                    if (x < 2 && y >= 18 && y <= 26) col = 0xFFD83A; /* the hands: yellow (as peds_body_texture) */
                    u8 *o = &px[(y * 32 + x) * 4];
                    o[0] = (u8)(col >> 16); o[1] = (u8)(col >> 8); o[2] = (u8)col; o[3] = 255;
                }
            /* round 50: aktivist 2 (lh) wears the new body - plain red with a yellow star (parts sheet egne_kroppe) */
            actor_retexture_tex(&ps->kind[k], a, "rr_chst", i == 1 ? peds_body_texture(0xC91A09, BODY_STAR) : r_texture_create_rgba(32, 32, px));
            char p[64];
            snprintf(p, sizeof p, "menudata/partdb/%s.brt", legs[i]); actor_retexture(&ps->kind[k], a, "rr_leg", p);
            snprintf(p, sizeof p, "menudata/partdb/%s.brt", hair[i]); actor_retexture(&ps->kind[k], a, "helmetrr", p);
            snprintf(p, sizeof p, "menudata/partdb/%s_dflt.brt", face[i]);
            actor_retexture(&ps->kind[k], a, "rr_dflt", p);
            snprintf(p, sizeof p, "menudata/partdb/%s_blink.brt", face[i]);
            actor_retexture(&ps->kind[k], a, "rr_blink", p);
            snprintf(p, sizeof p, "menudata/partdb/%s_happy.brt", face[i]);
            actor_retexture(&ps->kind[k], a, "rr_happy", p);
            give_head(&ps->kind[k], face[i]);
            snprintf(g_klabel[k], sizeof g_klabel[0], "activist_%d_%s", i + 1, face[i]);
        }
        /* round 47f, the player's own: "the body" (peds_body_texture) + a face (parts sheet ID 10 = gs, 29 = ww) + legs (ID 77, 78) */
        static const struct { const char *face, *legs, *label; u32 shirt; int print; } own[] = {
            {"il", "leg_grn", "activist_7_il_black_fist", 0x1b1b1b, BODY_FIST}, /* (round 48: gs -> il, head ID 11) */
            {"ww", "leg_ltgr", "activist_8_ww_rainbow", 0, BODY_RAINBOW},
        };
        for (int i = 0; i < 2; i++) {
            int k = add_kind(ps, a, root, "menudata/circuit7/rr1.brm", NULL);
            if (k < 0) break;
            actor_retexture_tex(&ps->kind[k], a, "rr_chst", peds_body_texture(own[i].shirt, own[i].print));
            char p[64];
            snprintf(p, sizeof p, "menudata/partdb/%s.brt", own[i].legs); actor_retexture(&ps->kind[k], a, "rr_leg", p);
            snprintf(p, sizeof p, "menudata/partdb/%s_dflt.brt", own[i].face);
            actor_retexture(&ps->kind[k], a, "rr_dflt", p);
            give_head(&ps->kind[k], own[i].face);
            snprintf(g_klabel[k], sizeof g_klabel[0], "%s", own[i].label);
        }
        g_nact = ps->nkinds - g_act0;
    }
    add_kind(ps, a, root, legs[0], "gb"); /* the governor (22-12: his own - governor.c, not one of the admirals) */
    g_adm0 = ps->nkinds; /* the admiral gang: his red coats (al) */
    add_kind(ps, a, root, legs[0], "al");
    /* round 48, the player's own admirals: lg + al_chst + leg_wht, and an imperial officer (pi063-style body) */
    if (rr1_kind(ps, a, root, "lg", "al_chst", "leg_wht", "admiral_lg_al_chst_leg_wht") >= 0) g_kvoice[ps->nkinds - 1] = VG_ADM;
    if (rr1_kind(ps, a, root, "gb", "al_chst", "leg_wht", "admiral_gb_imperial_officer") >= 0) {
        actor_retexture_tex(&ps->kind[ps->nkinds - 1], a, "rr_chst", peds_body_texture(0x1E50B8, BODY_IMPERIAL));
        g_kvoice[ps->nkinds - 1] = VG_ADM;
    }
    { /* round 49: the governor's hat (hat ID 97: the gb driver's head) on the imperial officer's body (ID 118) + white legs (ID 81) */
        int k = rr1_kind(ps, a, root, "gb", "al_chst", "leg_wht", "admiral_gb_hat_imperial_officer");
        if (k >= 0) {
            actor_retexture_tex(&ps->kind[k], a, "rr_chst", peds_body_texture(0x1E50B8, BODY_IMPERIAL));
            actor_set_driver_head(&ps->kind[k], a, root, "gb");
            g_kvoice[k] = VG_ADM;
        }
    }
    g_nadm = ps->nkinds - g_adm0;
    g_isl0 = ps->nkinds; /* islanders */
    add_kind(ps, a, root, "menudata/circuit2/dummy01.brm", NULL);
    { /* round 47i: the islander with our head + King Kahuka's face (head ID 13 kk) instead of its own (47h: the il chief's head - replaced) */
        int k = add_kind(ps, a, root, "menudata/winrrcar/guy1.brm", NULL);
        if (k >= 0) {
            actor_set_head_any(&ps->kind[k], a, root, "kk");
            snprintf(g_klabel[k], sizeof g_klabel[0], "winrrcar_guy1_kk_face");
        }
    }
    add_kind(ps, a, root, "menudata/circuit2/dummy01.brm", "il");
    add_kind(ps, a, root, "menudata/circuit2/dummy01.brm", "kk");
    add_kind(ps, a, root, "menudata/circuit2/dummy01.brm", "tc");
    g_nisl = ps->nkinds - g_isl0;
    /* the Octan team (LEGO Racers' create-a-racer parts: menudata/partdb): Rocket Racer's
     * figure with an Octan chest, coloured legs and a helmet */
    static const char *oct[3][3] = {{"in_chst", "leg_red", "helmet01"}, {"mm_chst", "leg_blue", "helmet02"},
                                    {"tu_chst", "leg_grn", "helmet03"}};
    g_oct0 = ps->nkinds;
    for (int i = 0; i < 3; i++) {
        int k = add_kind(ps, a, root, "menudata/circuit7/rr1.brm", NULL);
        if (k < 0) continue;
        char p[64];
        snprintf(p, sizeof p, "menudata/partdb/%s.brt", oct[i][0]);
        actor_retexture(&ps->kind[k], a, "rr_chst", p);
        snprintf(p, sizeof p, "menudata/partdb/%s.brt", oct[i][1]);
        actor_retexture(&ps->kind[k], a, "rr_leg", p);
        snprintf(p, sizeof p, "menudata/partdb/%s.brt", oct[i][2]);
        actor_retexture(&ps->kind[k], a, "helmetrr", p);
        snprintf(g_klabel[k], sizeof g_klabel[0], "octan_%s", oct[i][0]);
    }
    { /* round 50: the same three without the helmet - our head with an ordinary face */
        static const char *face[3] = {"lh", "lm", "wc"};
        for (int i = 0; i < 3; i++) {
            char lb[40];
            snprintf(lb, sizeof lb, "octan_%s_%s", oct[i][0], face[i]);
            rr1_kind(ps, a, root, face[i], oct[i][0], oct[i][1], lb);
        }
    }
    g_noct = ps->nkinds - g_oct0;
    g_kni0 = ps->nkinds;
    add_kind(ps, a, root, legs[0], "rk");
    add_kind(ps, a, root, legs[1], "bk");
    add_kind(ps, a, root, legs[0], "bk"); /* (round 47b: no rh - Robin Hood is his own group, and walks the streets) */
    { /* round 47g: a knight = head ID 08 (gb) + the king's chest (ID 61) + red legs (ID 80) */
        int k = rr1_kind(ps, a, root, "gb", "rk_chst", "leg_red", "knight_gb_rk_chst_leg_red");
        if (k >= 0) g_kvoice[k] = VG_RID;
        /* round 47h: the black knight's helmet (hat ID 94: the bk driver's head) + the king's chest (61) + black/red legs (70) */
        k = rr1_kind(ps, a, root, "bk", "rk_chst", "leg_bkrd", "knight_bk_helmet_rk_chst_leg_bkrd");
        if (k >= 0) { actor_set_driver_head(&ps->kind[k], a, root, "bk"); g_kvoice[k] = VG_RID; }
        /* round 47j: a skeleton knight - the black knight's chest (ID 45), the skull face (ID 24), dark grey/black legs (ID 74) */
        k = rr1_kind(ps, a, root, "sk", "bk_chst", "leg_dgbk", "knight_sk_bk_chst_leg_dgbk");
        if (k >= 0) g_kvoice[k] = VG_RID;
    }
    g_nkni = ps->nkinds - g_kni0;
    { /* round 47g: an Ice Planet figure (ID 06 cc + chest ID 46 + legs ID 75) ... */
        int k = rr1_kind(ps, a, root, "cc", "cc_chst", "leg_dgbl", "iceplanet_cc_cc_chst_leg_dgbl");
        if (k >= 0) { g_kvoice[k] = VG_RUM; g_ice0 = k; }
        g_nice = k >= 0;
        if (k >= 0) { /* round 51: the same figure with other faces - lg (ID 14) and the classic LEGO smiley (lh, ID 15) */
            static const char *f2[2] = {"lg", "lh"}, *l2[2] = {"iceplanet_lg_cc_chst_leg_dgbl", "iceplanet_lh_standard_head_cc_chst_leg_dgbl"};
            for (int v = 0; v < 2; v++) {
                int k2 = rr1_kind(ps, a, root, f2[v], "cc_chst", "leg_dgbl", l2[v]);
                if (k2 == g_ice0 + g_nice) { g_kvoice[k2] = VG_RUM; g_nice++; }
            }
        }
    }
    { /* round 47j, the player's space people (the space base, group 15, with the ap/nh/ad/gm drivers on legs) */
        g_spc0 = ps->nkinds;
        /* hair ID 30 (gh_hair) on rr1's own helmet (no head of ours: hair lies on the helmet) + nh's chest (58) + light grey legs (78) */
        int k = add_kind(ps, a, root, "menudata/circuit7/rr1.brm", NULL);
        if (k >= 0) {
            actor_retexture(&ps->kind[k], a, "rr_chst", "menudata/partdb/nh_chst.brt");
            actor_retexture(&ps->kind[k], a, "rr_leg", "menudata/partdb/leg_ltgr.brt");
            actor_retexture(&ps->kind[k], a, "helmetrr", "menudata/partdb/gh_hair.brt");
            actor_retexture(&ps->kind[k], a, "rr_dflt", "menudata/partdb/lg_dflt.brt");
            actor_retexture(&ps->kind[k], a, "rr_blink", "menudata/partdb/lg_dflt.brt");
            actor_retexture(&ps->kind[k], a, "rr_happy", "menudata/partdb/lg_dflt.brt");
            snprintf(g_klabel[k], sizeof g_klabel[0], "rum_gh_hair_nh_chst_leg_ltgr");
            g_kvoice[k] = VG_RUM;
        }
        /* the alien's face (head ID 02 ap) + its chest (ap_chst) + Rocket Racer's legs (ID 86) */
        k = rr1_kind(ps, a, root, "ap", "ap_chst", "rr_leg", "rum_ap_ap_chst_rr_leg");
        if (k >= 0) g_kvoice[k] = VG_RUM;
        g_nspc = ps->nkinds - g_spc0;
    }
    g_pir0 = ps->nkinds; /* the pirate kinds (box-head pirates + the blue-coat captain) */
    { /* pirates from the car builder's parts: a real minifig head (the c_award / wincar figures had long block heads) */
        /* chest, legs, hair, face (the custom head's face) - round 41: 8 kinds, mixed faces (before: 4, all with Redbeard's or the
         * governor's bearded face - the base was full of Redbeard look-alikes) */
        static const char *pir[][5] = { /* (round 41b: cr_chst - Redbeard's own dark coat with the green and gold vest - made them
                                         * look like him: round 47d - gone altogether, the player is Redbeard.
                                         * The others: al red coat + strap, bj blue + brown vest, rh brown leather, sb black/red) */
            /* (round 48: the player deleted the al/bj_chst and rh/rh_chst/peg-leg ones; the jt and bk ones got head ID 04 = bj) */
            {"rh_chst", "leg_red", "gh_hair2", "gb_dflt", "gb"},  {"bj_chst", "leg_brwn", "il_hair", "bj_dflt", "bj"},
            {"rh_chst", "leg_blck", "gh_hair", "bj_dflt", "bj"}}; /* (round 47d: the cr_chst one - Redbeard himself - is gone) */
        /* (round 42: bearded / moustached faces - the smooth citizen faces (lh ls lg wc lm) made them look like random people) */
        for (int i = 0; i < (int)(sizeof pir / sizeof pir[0]); i++) {
            int k = add_kind(ps, a, root, "menudata/circuit7/rr1.brm", NULL);
            if (k < 0) break;
            char p[64];
            snprintf(p, sizeof p, "menudata/partdb/%s.brt", pir[i][0]); actor_retexture(&ps->kind[k], a, "rr_chst", p);
            snprintf(p, sizeof p, "menudata/partdb/%s.brt", pir[i][1]); actor_retexture(&ps->kind[k], a, "rr_leg", p);
            snprintf(p, sizeof p, "menudata/partdb/%s.brt", pir[i][2]); actor_retexture(&ps->kind[k], a, "helmetrr", p);
            snprintf(p, sizeof p, "menudata/partdb/%s.brt", pir[i][3]);
            actor_retexture(&ps->kind[k], a, "rr_dflt", p);
            actor_retexture(&ps->kind[k], a, "rr_blink", p);
            actor_retexture(&ps->kind[k], a, "rr_happy", p);
            give_head(&ps->kind[k], pir[i][4]); /* (only one of them with Redbeard's face now) */
            snprintf(g_klabel[k], sizeof g_klabel[0], "pirate_%s_%s_%s", pir[i][4], pir[i][0], pir[i][1]);
        }
    }
    { /* round 47i: a skull-faced pirate (head ID 24 sk) in the blue coat (chest ID 44) on Redbeard's peg leg (legs ID 117) */
        int k = rr1_kind(ps, a, root, "sk", "bj_chst", "leg_blck", "pirate_sk_bj_chst_pegleg");
        if (k >= 0) actor_graft_legs(&ps->kind[k], a, root, "menudata/circuit1/guy1.brm");
        /* round 47j (made in 47g): the governor's face (ID 08) + Robin Hood's chest (ID 60) + Redbeard's peg leg - a pirate now */
        k = rr1_kind(ps, a, root, "gb", "rh_chst", "leg_bkrd", "pirate_gb_rh_chst_pegleg");
        if (k >= 0) actor_graft_legs(&ps->kind[k], a, root, "menudata/circuit1/guy1.brm");
        /* round 47k: the pirate captain's face (head ID 04 bj) in Redbeard's own coat (chest ID 47 cr_chst) + dark grey legs (ID 76) */
        rr1_kind(ps, a, root, "bj", "cr_chst", "leg_dkgr", "pirate_bj_cr_chst_leg_dkgr");
        /* round 47k: head ID 14 (lg) + Robin Hood's chest (ID 60) + Redbeard's peg leg (ID 117) */
        k = rr1_kind(ps, a, root, "lg", "rh_chst", "leg_bkrd", "pirate_lg_rh_chst_pegleg");
        if (k >= 0) actor_graft_legs(&ps->kind[k], a, root, "menudata/circuit1/guy1.brm");
    }
    add_kind(ps, a, root, "menudata/circuit4/guy1.brm", "bj"); /* (the captain: must stay the last pirate kind) */
    g_npir = ps->nkinds - g_pir0;
    g_bas0 = ps->nkinds; /* Basil the Bat Lord: walking figure + his driver's body on legs */
    add_kind(ps, a, root, "menudata/circuit3/guy1.brm", NULL);
    add_kind(ps, a, root, "menudata/circuit4/guy1.brm", "bb");
    g_nbas = ps->nkinds - g_bas0;
    g_btr0 = ps->nkinds; /* round 58: Blacktron - the Blacktron body, our head with the hard face under the black helmet
       * with the see-through neon-green visor, laser guns; legs: all black / white with black hips (parts ID 124) */
    for (int v = 0; v < 2; v++) {
        int k = add_kind(ps, a, root, "menudata/circuit7/rr1.brm", NULL);
        if (k < 0) break;
        actor_retexture_tex(&ps->kind[k], a, "rr_chst", peds_body_texture(0, BODY_BLACKTRON));
        if (v) actor_retexture_tex(&ps->kind[k], a, "rr_leg", peds_legs_white_black());
        else actor_retexture(&ps->kind[k], a, "rr_leg", "menudata/partdb/leg_blck.brt");
        actor_retexture_tex(&ps->kind[k], a, "helmetrr", peds_visor_helmet());
        give_head(&ps->kind[k], "lh");
        ps->kind[k].head_tex[0] = peds_hard_face(0);
        ps->kind[k].head_tex[1] = peds_hard_face(1);
        ps->kind[k].helmet_over = 1.03f;
        ps->kind[k].visor = actor_visor_model(a);
        g_kvoice[k] = VG_RUM;
        snprintf(g_klabel[k], sizeof g_klabel[0], v ? "blacktron_white_legs" : "blacktron_black_legs");
    }
    g_nbtr = ps->nkinds - g_btr0;
    { /* 19-12: the Blacktron mutant (mutant.c) - the Blacktron body with the green arm side and a second green arm under the
       * first (actor_mutant_model), the white legs with the right one green, our head with his face (a green patch, the pink eye), the
       * black breathing mask and flat-top hair (actor_mask_model) */
        int k = add_kind(ps, a, root, "menudata/circuit7/rr1.brm", NULL);
        if (k >= 0) {
            Actor *ak = &ps->kind[k];
            actor_retexture_tex(ak, a, "rr_chst", peds_body_texture(0, BODY_BLACKTRON_MUT));
            actor_retexture_tex(ak, a, "rr_leg", peds_legs_white_black());
            give_head(ak, "lh");
            ak->head_tex[0] = peds_mutant_face(0);
            ak->head_tex[1] = peds_mutant_face(1);
            ak->cap = actor_mask_model(a);
            Model *mm = actor_mutant_model(ak, a, TESTENV("BRW_MUTANT_SIDE") ? atoi(TESTENV("BRW_MUTANT_SIDE")) : 1, 0x9CD83A, 0x202020, 3);
            if (mm) ak->model = mm;
            g_kvoice[k] = VG_RUM;
            snprintf(g_klabel[k], sizeof g_klabel[0], "blacktron_mutant");
            g_mut = k;
        }
    }
    { /* 20-12: the treasure goblin (goblin.c) - all yellow body and legs, our head with his yellow goblin face */
        int k = add_kind(ps, a, root, "menudata/circuit7/rr1.brm", NULL);
        if (k >= 0) {
            static u8 yel[8 * 8 * 4];
            for (int j = 0; j < 64; j++) yel[j * 4] = 0xFF, yel[j * 4 + 1] = 0xDF, yel[j * 4 + 2] = 0x00, yel[j * 4 + 3] = 255;
            u32 ty = r_texture_create_rgba(8, 8, yel);
            Actor *ak = &ps->kind[k];
            actor_retexture_tex(ak, a, "rr_chst", ty);
            actor_retexture_tex(ak, a, "rr_leg", ty);
            give_head(ak, "lh");
            ak->head_tex[0] = peds_goblin_face(0);
            ak->head_tex[1] = peds_goblin_face(1);
            ak->cap = actor_cap_model(a, 0xFFDF00); /* (a yellow cap) */
            g_kvoice[k] = VG_STR;
            snprintf(g_klabel[k], sizeof g_klabel[0], "treasure_goblin");
            g_gob = k;
        }
    }
    { /* the zombie: our drawn face and torso, plain dark brown legs, bald */
        int k = add_kind(ps, a, root, "menudata/circuit7/rr1.brm", NULL);
        if (k >= 0) {
            Actor *ak = &ps->kind[k];
            actor_retexture_tex(ak, a, "rr_chst", peds_body_texture(0, BODY_ZOMBIE));
            actor_retexture(ak, a, "rr_leg", "menudata/partdb/leg_brwn.brt");
            give_head(ak, "lh");
            ak->head_tex[0] = peds_zombie_face(0);
            ak->head_tex[1] = peds_zombie_face(1);
            g_kvoice[k] = VG_ZOM;
            snprintf(g_klabel[k], sizeof g_klabel[0], "zombie");
            g_zom = k;
        }
    }
    { /* round 69e: Skuddi - like the skeleton, with the Dannebrog cap
       * (parts ID 127); only at his post on the volcano's perch */
        int k = add_kind(ps, a, root, "menudata/circuit7/rr1.brm", NULL);
        if (k >= 0) {
            Actor *ak = &ps->kind[k];
            actor_retexture(ak, a, "rr_chst", "menudata/cb_set/white.brt");
            actor_retexture(ak, a, "rr_leg", "menudata/partdb/leg_wht.brt");
            actor_retexture(ak, a, "helmetrr", "menudata/cb_set/white.brt");
            actor_retexture(ak, a, "rr_dflt", "menudata/partdb/sk_dflt.brt");
            actor_retexture(ak, a, "rr_blink", "menudata/partdb/sk_dflt.brt");
            actor_retexture(ak, a, "rr_happy", "menudata/partdb/sk_dflt.brt");
            give_head(ak, "sk");
            skeleton_suit(ak, a);
            ak->cap = actor_cap_model(a, CAP_DANNEBROG);
            g_kvoice[k] = VG_SKD;
            snprintf(g_klabel[k], sizeof g_klabel[0], "skuddi_skeleton_danish_flag_cap");
            g_skuddi = k;
        }
    }
    { /* 16-12: Ben Gunn - the white-bearded face (peds_beard_face), body ID 60 (rh_chst), legs ID 84 (kk_leg) */
        int k = rr1_kind(ps, a, root, "gb", "rh_chst", "kk_leg", "ben_gunn");
        if (k >= 0) {
            ps->kind[k].head_tex[0] = peds_beard_face(0);
            ps->kind[k].head_tex[1] = peds_beard_face(1);
            static u8 cap[4 * 4 * 4]; /* a blue knit cap, like the player's LEGO Ben Gunn */
            for (int i = 0; i < 16; i++) cap[i * 4] = 0x4a, cap[i * 4 + 1] = 0x7f, cap[i * 4 + 2] = 0xd4, cap[i * 4 + 3] = 255;
            actor_retexture_tex(&ps->kind[k], a, "helmetrr", r_texture_create_rgba(4, 4, cap));
            g_kvoice[k] = VG_GUN;
            g_gunn = k;
        }
    }
    { /* 16-12: Radio Bricks' people - townsfolk in T-shirts with headsets (the host at the mic, the technicians) */
        static const struct { const char *face, *legs; u32 shirt; int print; } rad[3] = {{"lh", "leg_blck", 0x1E50B8, BODY_STAR}, {"ls", "leg_blue", 0xF2CD37, BODY_PLAIN}, {"wc", "leg_grn", 0x2a2a30, BODY_PLAIN}};
        g_rad0 = ps->nkinds;
        for (int i = 0; i < 3; i++) {
            char lb[48];
            snprintf(lb, sizeof lb, "radio_%s_headset", rad[i].face);
            int k = rr1_kind(ps, a, root, rad[i].face, "in_chst", rad[i].legs, lb);
            if (k < 0) continue;
            actor_retexture_tex(&ps->kind[k], a, "rr_chst", peds_body_texture(rad[i].shirt, rad[i].print));
            ps->kind[k].cap = actor_headset_model(a);
            g_kvoice[k] = VG_STR;
        }
        g_nrad = ps->nkinds - g_rad0;
    }
    des_init(ps, a, root); /* round 62: the barracks' designed soldiers */
    g_paed = rr1_kind(ps, a, root, "lg", "ww_chst", "leg_red", "paedagog_lg_ww_chst_leg_red"); /* 19-12 (last: the other IDs stay) */
    if (g_paed >= 0) g_kvoice[g_paed] = VG_STR;
    if (ps->nkinds + 2 <= MAX_PED_KINDS) { /* the bathers: parts sheet 133 + 17 and 130 + 14, bare arms and legs */
        int m = rr1_kind(ps, a, root, "ls", "in_chst", "leg_red", "beach_man"), f = rr1_kind(ps, a, root, "lg", "in_chst", "leg_red", "beach_woman");
        if (m >= 0 && f == m + 1) {
            actor_retexture_tex(&ps->kind[m], a, "rr_chst", peds_body_texture(0xC91A09, BODY_BAREARM));
            actor_retexture_tex(&ps->kind[f], a, "rr_chst", peds_body_texture(0, BODY_SWIM));
            actor_torso_wrap(&ps->kind[f], a, 2.75f);
            actor_retexture_tex(&ps->kind[m], a, "rr_leg", peds_legs_swim());
            actor_retexture_tex(&ps->kind[f], a, "rr_leg", peds_legs_swim());
            g_kvoice[m] = VG_BCM, g_kvoice[f] = VG_BCF;
            g_bch0 = m;
        }
    }
    { /* the noob: a turquoise shirt, purple legs, the simpleton's face and short black hair (parts 170, 133) */
        int k = rr1_kind(ps, a, root, "lh", "in_chst", "leg_red", "noob");
        if (k >= 0) {
            Actor *ak = &ps->kind[k];
            actor_retexture_tex(ak, a, "rr_chst", peds_body_texture(NOOB_SHIRT, BODY_PLAIN));
            actor_retexture_tex(ak, a, "rr_leg", plain_tex(NOOB_LEGS));
            ak->head_tex[0] = peds_derp_face(0), ak->head_tex[1] = peds_derp_face(1);
            actor_wear_part(ak, a, root, "mh_hair");
            g_kvoice[k] = VG_NOOB;
            g_noob = k;
        }
    }
    if (!TESTENV("BRW_NOHATS")) kinds_wear_parts(ps, a, root); /* (test: without, to measure what they cost) */
    for (int k = 0; k < ps->nkinds; k++) actor_animate(&ps->kind[k], 0.0f); /* the feet-on-the-ground fix (a scan over all the
                                                                            * vertices) once per figure, not at every spawn */
    LOG("pedestrians: %d figure kinds (%d on the street, %d admirals, %d islanders, %d octan, %d pirates, %d basil)", ps->nkinds,
        ps->nstreet_kinds, g_nadm, g_nisl, g_noct, g_npir, g_nbas);
}

/* 19-12 (3): Basil the Bat Lord's own figure (a template: copy it to pose and draw it yourself - the toilet mirror's ghost) */
const Actor *peds_basil_kind(const Peds *ps) { return g_bas0 >= 0 && g_nbas > 0 ? &ps->kind[g_bas0] : NULL; }

void peds_clear(Peds *ps) {
    for (int i = 0; i < MAX_PEDS; i++) ps->p[i].active = 0;
    memset(ps->post_ped, 0, sizeof ps->post_ped);
    memset(ps->post_wait, 0, sizeof ps->post_wait);
    memset(ps->angry, 0, sizeof ps->angry);
}

/* 16-12: the dead near c are taken away (the old radio host when a pirate host is bought): bodies still falling and corpses */
int peds_clear_dead_near(Peds *ps, Vec3 c, f32 r) {
    int n = 0;
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped *pd = &ps->p[i];
        Vec3 d = v3_sub(pd->a.pos, c);
        if (pd->active && pd->hp <= 0 && v3_dot(d, d) < r * r) pd->active = 0, n++;
    }
    for (int k = 0; k < ps->ncorpse; k++) {
        Vec3 d = v3_sub(ps->corpse[k].a.pos, c);
        if (v3_dot(d, d) < r * r) ps->corpse[k--] = ps->corpse[--ps->ncorpse], n++;
    }
    return n;
}

static void event(Peds *ps, int type, int ped, Vec3 from, Vec3 to, int hit) {
    PedEvent e = {type, ped, from, to, hit};
    if (ps->nev >= MAX_PED_EVENTS) { /* full (a big fight): what matters (a bang, a death, drops) replaces a shot or a shout -
                                      * a lost PEV_BOOM was a dynamite activist dying without his explosion */
        if (type != PEV_BOOM && type != PEV_DIE && type != PEV_DROP && type != PEV_COIN && type != PEV_HURRA && type != PEV_CONVERT &&
            type != PEV_STAB && type != PEV_PUNCH) return; /* (stab / punch carry damage to Redbeard) */
        for (int k = ps->nev - 1; k >= 0; k--) {
            int t = ps->ev[k].type;
            if (t == PEV_SHOT || t == PEV_SHOUT || t == PEV_RELOAD || t == PEV_CHANT || t == PEV_BONK || t == PEV_FLEE || t == PEV_HURT) {
                ps->ev[k] = e;
                return;
            }
        }
        return;
    }
    ps->ev[ps->nev++] = e;
}

/* deep sea under him (not the space base's cavern, which lies below the sea level): nobody walks or fights down there */
static int in_deep_water(const World *w, Vec3 p) {
    f32 th;
    if (!w->hf[0].nx || p.y > w->sea_level - 0.6f || !world_terrain(w, p.x, p.z, &th, NULL) || th > w->sea_level - 2.4f) return 0;
    return !spacebase_underground(w, p);
}

/* Redbeard's friends (mercenaries, converted pirates, the base's pirates) stay on land (round 38): a step that would take
 * one into water deeper than his knees (and deeper than where he stood) is taken back - they wait on the shore while
 * Redbeard swims. Everybody else may walk into the sea (and drowns there). */
static f32 water_depth(const World *w, Vec3 p) {
    f32 th;
    if (!w->hf[0].nx || !world_terrain(w, p.x, p.z, &th, NULL) || spacebase_underground(w, p)) return 0;
    return w->sea_level - th;
}
static int ally_dry(const World *w, Ped *pd, Vec3 old) {
    int ally = pd->merc || pd->convert || (pd->post && w->posts[pd->post - 1].group == GROUP_PIRATES);
    if (!ally || pd->held || pd->riding) return 0;
    f32 dn = water_depth(w, pd->a.pos);
    int lava = world_in_lava(w, pd->a.pos) && !world_in_lava(w, old); /* (round 69: nor into the lava - they wait at its edge) */
    if (!lava && (dn < 0.8f || dn <= water_depth(w, old))) return 0;
    pd->a.pos.x = old.x, pd->a.pos.z = old.z;
    pd->a.vel.x = pd->a.vel.z = 0;
    if (TESTENV("BRW_LOGWATER")) LOG("ally %d stops at the water (%.0f %.0f, depth %.1f)", (int)pd->merc, old.x, old.z, dn);
    return 1;
}

/* round 69 (mercs walked into the lava / the sea and died): mercs are safe from both - they are put back beside
 * Redbeard if he stands somewhere dry, else on their own last dry spot (kept every 0.5 s while they stand on safe ground) */
static int merc_unsafe(const World *w, Vec3 p) {
    f32 th; /* (17-12: off the world's edge, or fallen far under the ground - after GIGA-Redbeard waded out there) */
    int ter = world_terrain(w, p.x, p.z, &th, NULL); /* (no ground and down at the sea: out past the edge; the ice planet is high up) */
    if (w->hf[0].nx && ((!ter && p.y < w->sea_level + 3.0f) || p.y < w->sea_level - 25.0f) && !world_dungeon(w, p) && !spacebase_underground(w, p)) return 1;
    return in_deep_water(w, p) || world_in_lava(w, p);
}
static void merc_track_safe(const World *w, Ped *pd, f32 dt) {
    pd->safe_t -= dt;
    if (pd->safe_t > 0 || !pd->a.on_ground || pd->riding || merc_unsafe(w, pd->a.pos)) return;
    pd->safe_t = 0.5f;
    if (water_depth(w, pd->a.pos) < 0.5f) pd->safe = pd->a.pos;
}
static void merc_rescue(const World *w, Ped *pd, Vec3 hero, int i) {
    Actor *a = &pd->a;
    Vec3 d = v3_sub(a->pos, hero);
    d.y = 0;
    f32 dl = sqrtf(d.x * d.x + d.z * d.z);
    Vec3 back = dl > 0.5f ? v3_scale(d, 1.0f / dl) : v3(0, 0, 1), side = v3(-back.z, 0, back.x);
    Vec3 at = v3_add(hero, v3_add(v3_scale(side, (i & 1) ? 3.0f : -3.0f), v3(0, 1.5f, 0)));
    if (world_raycast(w, v3_add(hero, v3(0, 1.5f, 0)), at) < 0.98f) at = v3_add(hero, v3(0, 1.5f, 0));
    int ok = !merc_unsafe(w, hero) && water_depth(w, hero) < 0.8f;
    if (!ok) at = pd->safe.x || pd->safe.z ? v3_add(pd->safe, v3(0, 1.0f, 0)) : at;
    if (TESTENV("BRW_LOGWATER")) LOG("merc %d rescued from %s (%.0f %.0f) -> %.0f %.0f", i, world_in_lava(w, a->pos) ? "lava" : "the sea",
                                    a->pos.x, a->pos.z, at.x, at.z);
    a->pos = at;
    a->vel = v3(0, 0, 0);
    a->on_ground = 0;
    pd->vel = v3(0, 0, 0);
    if (pd->state != PED_WALK) { pd->state = PED_WALK; pd->timer = 0; pd->roll = 0; pd->thrown = 0; pd->bounces = 0; }
}

/* in the sea: dead, floating on the surface (the corpse goes after a few seconds) */
static void drown(Peds *ps, int i, const World *w) {
    Ped *pd = &ps->p[i];
    if (pd->hp > 0) {
        peds_npc_src = 1;
        peds_hurt(ps, i, 99, v3(0, 0, 0), 0); /* (the events: the cry, the weapon / purse drop) */
        peds_npc_src = 0;
    }
    pd->hp = 0;
    pd->state = PED_DEAD;
    pd->dead_t = DEAD_TIME;
    pd->drowned = 1;
    pd->held = 0;
    pd->roll = 1.5707963f;
    pd->a.pos.y = w->sea_level - 0.45f;
    pd->a.vel = v3(0, 0, 0);
    pd->vel = v3(0, 0, 0);
    post_gone(ps, pd->post);
}

/* round 72: which dance zone (+ 1) this one is in (0: none) */
static int dance_zone(const Peds *ps, const Ped *pd) {
    for (int z = 0; z < ps->dz_n; z++) {
        Vec3 d = v3_sub(pd->a.pos, ps->dz_c[z]);
        if (d.x * d.x + d.z * d.z < ps->dz_r[z] * ps->dz_r[z] && fabsf(d.y) < MAX(16.0f, ps->dz_r[z]) && (!pd->merc || ps->dz_merc[z])) return z + 1;
    }
    return 0;
}
/* 19-12: the dungeon's enemies are nearly immune to the speaker - only 1 in 4 dances (decided as he comes into the zone,
 * kept while he is in it); the bosses and mini bosses (and the event bosses: their own walk) never. 1: the caller dances him */
static int tough_dances(Ped *pd, int dz) {
    if (!dz || pd->big || pd->shadow) { pd->dance_pick = 0; return 0; }
    if (!pd->dance_pick) pd->dance_pick = (rnd() % 4u) == 0 ? 1 : 2;
    return pd->dance_pick == 1;
}
static void dance_here(Peds *ps, Ped *pd, const World *w, int dz, f32 dt) { /* (the dance zone's dancing - see peds_update) */
    Actor *a = &pd->a;
    if (!a->dance) a->dance = 1 + (int)(rnd() % 4u);
    a->dance_beat = ps->beat;
    a->aim = a->punch = a->cheer = a->hold2 = 0;
    actor_update(a, w, 0, 0, 0, 0, dt);
    Vec3 t = ps->dz_f[dz - 1];
    f32 dy = atan2f(-(t.z - a->pos.z), t.x - a->pos.x) - a->yaw;
    dy = atan2f(sinf(dy), cosf(dy)); /* (-pi..pi) */
    if ((t.x - a->pos.x) * (t.x - a->pos.x) + (t.z - a->pos.z) * (t.z - a->pos.z) > 2.0f * 2.0f) a->yaw += CLAMP(dy, -4.0f * dt, 4.0f * dt);
}

/* the people who sell something (street sellers, shopkeepers, the pirate merchant, the smith, the Octan man, the painter):
 * killed, they are back after SELLER_WAIT seconds wherever Redbeard is (round 37: the paint shop stayed empty) */
#define SELLER_WAIT 120.0f
#define RADIO_GUARD_WAIT 40.0f /* 16-12: the pirate guards outside Radio Bricks' studio (posts[].pad bit 16) are back after this, wherever he is */
static int seller_role(int role) {
    return role == POST_VENDOR || role == POST_SHOPKEEPER || role == POST_MERCHANT || role == POST_SMITH || role == POST_OCTAN ||
           role == POST_PAINTER || role == POST_ICEMERCH || role == POST_RECRUITER || role == POST_TAILOR || role == POST_CARBUILDER || role == POST_CLOCKMAKER || role == POST_WINDMAN || role == POST_PLATER || role == POST_ARTPAINTER ||
           role == POST_ARMORER || role == POST_TEACHER || role == POST_DJ || role == POST_RADIOTECH; /* (18-12: the armour smith, the maths teacher, the DJ, Radio Bricks' men too - the player ran one over) */
}
static int at_stand(const World *w, Vec3 at) { return (w->taco_on && v3_dist2_xz(w->taco_p, at) < 8.0f * 8.0f) || (w->fish_on && v3_dist2_xz(w->fish_p, at) < 8.0f * 8.0f); }
/* whoever serves in a shop, a bar or at a stand (also those who sit, or stand there as customers do) */
static int serves(const World *w, int p) {
    Vec3 at = w->posts[p].pos;
    if (seller_role(w->posts[p].role)) return 1;
    if (w->posts[p].role == POST_CUSTOMER) for (int k = 0; k < w->nice; k++) if (v3_dist2_xz(w->ice_p[k], at) < 9.0f * 9.0f) return 1;
    if (w->posts[p].role == POST_CUSTOMER && at_stand(w, at)) return 1;
    if (w->posts[p].role == POST_SEAT && w->burger_on && v3_dist2_xz(w->burger_p, at) < 6.0f * 6.0f) return 1;
    return 0;
}
/* while Redbeard is in a shop nobody but he himself can hurt whoever serves there */
static Vec3 g_hero_at;
static int g_hero_in; /* under a roof, or in a shop's menu */
static int seller_safe(const Peds *ps, int i) {
    const Ped *pd = &ps->p[i];
    if (!pd->post || pd->zombie || !ps->last_w || !serves(ps->last_w, pd->post - 1)) return 0;
    Vec3 at = ps->last_w->posts[pd->post - 1].pos;
    f32 r = g_hero_in ? 32.0f : 13.0f; /* (across the largest shop / at a counter in the open) */
    return fabsf(at.y - g_hero_at.y) < 8.0f && v3_dist2_xz(at, g_hero_at) < r * r;
}
#define SELLER_HP 10 /* 5 x the others': not killed by accident */
/* a post's person is dead / gone: how long the place stays empty */
static void post_gone(Peds *ps, int post) {
    if (post <= 0 || post > MAX_POSTS) return;
    ps->post_wait[post - 1] = ps->last_w && serves(ps->last_w, post - 1) ? SELLER_WAIT : 300.0f;
    if (ps->last_w && (ps->last_w->posts[post - 1].pad & 16)) ps->post_wait[post - 1] = RADIO_GUARD_WAIT; /* (the pirate radio's guards: soon back) */
}

static f32 dist2(Vec3 a, Vec3 b) {
    f32 dx = a.x - b.x, dz = a.z - b.z, dy = a.y - b.y;
    if (dy > 150.0f || dy < -150.0f) return 1e12f; /* round 51: another level (the Ice Planet over the island) is far away:
                                                    * nobody walks the island's streets for him up there, and vice versa */
    return dx * dx + dz * dz;
}

static int nearest_walk(const World *w, Vec3 p) {
    int best = 0;
    f32 bd = 1e30f;
    for (int i = 0; i < w->nwalk; i++) {
        f32 d = dist2(w->walk[i], p);
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

void peds_rejoin_walk(Peds *ps, const World *w, int i) { ps->p[i].wi = nearest_walk(w, ps->p[i].a.pos); }

static void reset_ped(Ped *pd, const Actor *kind) {
    pd->a = *kind; /* copy: shares model + skeleton, own pose */
    pd->skuddi = 0;
    pd->shield = 0;
    pd->nohurt = 0;
    pd->blind_t = pd->move_t = 0;
    pd->shadow = 0;
    pd->charge = 0, pd->running = 0, pd->run_t = 0;
    pd->medic = 0;
    pd->seated = 0;
    pd->army = 0;
    pd->goblin = 0, pd->gob_t = 0, pd->noob = 0;
    pd->hunt = pd->zombie = pd->zserve = pd->zgoal_on = pd->tq = pd->buy = pd->hothead = pd->bait = pd->burn_npc = 0, pd->zpost = pd->zfoe = 0;
    pd->rise_t = pd->zlook_t = pd->zbite_t = pd->taco_t = pd->fart_t = pd->sick_t = pd->spew_t = pd->imm_t = pd->buy_t = pd->buy_k = 0;
    pd->stun_t = 0;
    pd->mob = pd->guide = pd->nursery = pd->dhelp = 0;
    pd->dmg_mul = 0;
    pd->a.tick_off = 0, pd->a.held_time = 0; /* (its own stop-motion beat - not the template's: a crowd snapped in step) */
    pd->voice = g_kind0 && kind >= g_kind0 && kind < g_kind0 + MAX_PED_KINDS ? g_kvoice[kind - g_kind0] : VG_STR;
    pd->a.vel = v3(0, 0, 0);
    pd->a.on_ground = 1;
    pd->a.aim = pd->a.punch = 0;
    pd->a.on_ladder = 0;
    pd->pace = frnd(0.3f, 0.46f); /* strolling */
    pd->state = PED_WALK;
    pd->roll = pd->roll_v = pd->timer = pd->wait = 0;
    pd->hp = 2;
    pd->hp0 = 0;
    pd->hero_foe_t = pd->help_t = pd->boss_foe_t = 0;
    pd->hero_hit_t = pd->hero_start_t = pd->hit_by_t = 0, pd->hit_by = 0;
    pd->mini = 0;
    pd->big = 0; /* (the copied figure has no draw_scale / draw_wide: normal size again) */
    pd->fade = 0;
    pd->armed = pd->hostile = pd->rich = pd->berserk = pd->post = 0;
    pd->fac = pd->pal = 0;
    pd->bomber = 0;
    pd->racebomb = 0;
    pd->cheese_t = pd->cheese_hurt = 0, pd->gunn = 0;
    pd->icemerc = 0;
    pd->custom = pd->dress = 0;
    pd->bomb_t = 0;
    pd->shoot_t = pd->flee_t = pd->dead_t = pd->shout_t = 0;
    pd->taunt_t = pd->brawl_t = pd->chase_t = pd->reload_t = 0;
    pd->foe = pd->squad = pd->merc = pd->has_goal = pd->riding = pd->freed = pd->band = pd->pcop = pd->raider = pd->form_col = 0;
    pd->form_t = pd->stuck_t = 0;
    pd->stuck_n = 0, pd->follow_t = 0;
    pd->prog_t = pd->detour_t = 0;
    pd->prog_pos = kind->pos;
    pd->demo = pd->sign = pd->block = 0;
    pd->talk = pd->held = pd->thrown = pd->bounces = 0;
    pd->demo_gid = 0;
    pd->argue_t = 0;
    pd->cop = 0;
    pd->convert = 0;
    pd->frozen_t = 0;
    pd->vanish = 0;
    pd->slimed_t = 0;
    pd->burning = 0;
    pd->fire_t = pd->fire_cd = 0;
    pd->slime_cd = 0;
    pd->dance_pick = 0;
    pd->a.tint = 0;
    pd->drowned = 0;
    pd->pester_t = 0;
    pd->a.cheer = 0;
    pd->wi = 0;
    pd->dir = 1;
    pd->active = 1;
}

/* the ultra soldier (round 47k): 1.5x tall, 2x wide/deep (he was 2x / 3x and filled the screen when he walked behind Redbeard) */
#define ULTRA_H 1.5f
#define ULTRA_W 2.0f
/* a big fig (round 47): 2x tall and 3x wide/deep - buff - with 3x the health (hit / talk: peds_hit_mul, peds_loud) */
static void make_big(Ped *pd, int kind) {
    pd->big = kind;
    pd->a.draw_scale = kind == 2 ? ULTRA_H : 2.0f;
    pd->a.draw_wide = kind == 2 ? ULTRA_W / ULTRA_H : 1.5f;
    pd->hp *= 3;
    if (kind == 1) pd->rich = 5; /* (a fat purse) */
}
static void make_mini(Ped *pd) { /* round 66: a mini fig - 60 % tall, 80 % wide, a high little voice */
    pd->mini = 1;
    pd->a.draw_scale = MINI_H;
    pd->a.draw_wide = MINI_W / MINI_H;
}
static int mini_roll(const Peds *ps) { return !ps->test && (rnd() % 200 == 0 || TESTENV("BRW_MINIFIG")); }
static const Peds *g_ps_now; /* (for peds_pitch_mul) */
f32 peds_pitch_mul(int i) { return g_ps_now && i >= 0 && i < MAX_PEDS && g_ps_now->p[i].active && g_ps_now->p[i].mini ? MINI_PITCH : 1.0f; }
static int big_roll(const Peds *ps) { return !ps->test && (rnd() % 300 == 0 || TESTENV("BRW_BIGFIG")); }
f32 peds_hit_mul(const Peds *ps, int i) {
    if (i < 0 || i >= MAX_PEDS) return 1.0f;
    f32 m = ps->p[i].dmg_mul > 0 ? ps->p[i].dmg_mul : 1.0f; /* (19-12: the dungeon's waves) */
    if (!ps->p[i].big) return m;
    return m * ((ps->p[i].big == 2 || peds_loyal(ps, i) || ps->p[i].voice == VG_PIR) ? 3.0f : 2.0f); /* a big pirate: 3x */
}
f32 peds_loud(const Peds *ps, int i) {
    if (i < 0 || i >= MAX_PEDS) return 1.0f;
    f32 act = ps->p[i].demo || ps->p[i].bomber ? 2.0f : 1.0f; /* round 47b: the activists twice as loud */
    return act * (ps->p[i].big == 1 ? 2.0f : ps->p[i].big == 2 ? 1.5f : 1.0f);
}

static int kind_of_driver(const Peds *ps, const char *drv);
/* round 58: a pavement point up on the Ice Planet 40-200 from p (roaming Blacktron's next goal) */
static int in_dome(const World *w, Vec3 p) { /* round 59: inside (or right by) the orange dome - no Blacktron spawns/goals there */
    f32 dx = p.x - w->dome_c.x, dz = p.z - w->dome_c.z;
    return w->dome_r > 0 && p.y > 300.0f && dx * dx + dz * dz < (w->dome_r + 8.0f) * (w->dome_r + 8.0f);
}
static Vec3 planet_spot(const World *w, Vec3 p) {
    for (int t = 0; t < 200 && w->nwalk; t++) {
        Vec3 q = w->walk[rnd() % (u32)w->nwalk];
        f32 d = dist2(q, p);
        if (q.y > 300.0f && d > 40.0f * 40.0f && d < 200.0f * 200.0f && !in_dome(w, q)) return q;
    }
    return p;
}
int peds_blacktron(const Peds *ps, const World *w, int i) {
    if (i < 0 || i >= MAX_PEDS) return 0;
    const Ped *pd = &ps->p[i];
    return pd->raider >= 3 || pd->shadow == 4 || (pd->post && w->posts[pd->post - 1].group == GROUP_BLACKTRON); /* (19-12: the mutant is one of them) */
}
/* round 58d: an Ice Planet person (up on the planet, not Blacktron, not one of Redbeard's own) - never attacks Redbeard or another one */
static int ice_person(const Peds *ps, const World *w, int i) {
    if (i < 0 || i >= MAX_PEDS || !w) return 0;
    const Ped *pd = &ps->p[i];
    return pd->active && pd->a.pos.y > 300.0f && !peds_blacktron(ps, w, i) && !peds_loyal(ps, i) && !pd->merc && !pd->convert && !pd->cop && !pd->pcop;
}
#define ICE_PEDS_MAX 13 /* (street people up there; + the dome's 3 posts = ~40 % fewer than before) */
/* which way along the lane he sets out: 3 in 4 the way that leads nearer Redbeard - so there are people where he is */
static int lane_dir(const World *w, int i, Vec3 hero) {
    int a = i, b = i;
    for (int k = 0; k < 6 && a > 0 && !w->walk_brk[a - 1]; k++) a--;
    for (int k = 0; k < 6 && b + 1 < w->nwalk && !w->walk_brk[b]; k++) b++;
    int to = dist2(w->walk[b], hero) < dist2(w->walk[a], hero) ? 1 : -1;
    return rnd() % 4u ? to : -to;
}
/* a point further along one of the pavements right by him, out of the way (PED_NEAR + 20 off if it goes on that far); -1: none */
static int lane_ahead(const World *w, Vec3 hero, int *dir) {
    int at = -1, seen = 0, d = (rnd() & 1) ? 1 : -1;
    for (int i = 0; i < w->nwalk; i++)
        if (dist2(w->walk[i], hero) < 32.0f * 32.0f && !world_on_beach(w, i) && rnd() % (u32)++seen == 0) at = i;
    for (int side = 0; at >= 0 && side < 2; side++, d = -d) {
        int i = at;
        while (dist2(w->walk[i], hero) < (PED_NEAR + 20.0f) * (PED_NEAR + 20.0f)) {
            int n = i + d;
            if (n < 0 || n >= w->nwalk || w->walk_brk[d > 0 ? i : n]) break;
            i = n;
        }
        if (dist2(w->walk[i], hero) < PED_NEAR * PED_NEAR) continue;
        *dir = -d;
        return i;
    }
    return -1;
}
int peds_spawn_noob(Peds *ps, const World *w, Vec3 hero) {
    int slot = -1, dir = 1, i = -1;
    f32 far = 0;
    if (g_noob < 0 || hero.y < -12.0f || hero.y > 300.0f) return -1;
    for (int k = 0; k < STREET_ON; k++) { /* a free place, else the ordinary walker furthest off */
        if (!ps->p[k].active) { slot = k; break; }
        f32 d = dist2(ps->p[k].a.pos, hero);
        if (d > MAX(far, 90.0f * 90.0f) && peds_calm_walker(ps, k) && !ps->p[k].tq) far = d, slot = k;
    }
    if (slot < 0) return -1;
    for (int t = 0; t < 8 && i < 0; t++) i = lane_ahead(w, hero, &dir);
    for (int t = 0; t < 300 && i < 0; t++) { /* (no pavement where he is) */
        int k = (int)(rnd() % (u32)w->nwalk);
        f32 d = dist2(w->walk[k], hero);
        if (d > PED_NEAR * PED_NEAR && d < 130.0f * 130.0f && !world_on_beach(w, k) && (w->walk[k].y < -12.0f) == (hero.y < -12.0f)) i = k, dir = lane_dir(w, k, hero);
    }
    if (i < 0) return -1;
    Ped *pd = &ps->p[slot];
    reset_ped(pd, &ps->kind[g_noob]);
    pd->active = 1;
    pd->a.pos = w->walk[i], pd->a.yaw = atan2f(-(hero.z - pd->a.pos.z), hero.x - pd->a.pos.x);
    pd->wi = i, pd->dir = dir;
    pd->noob = 1, pd->hp = 4, pd->rich = 1;
    return slot;
}
static void spawn(Peds *ps, Ped *pd, const World *w, Vec3 hero) {
    int hot = -1; /* a crowded place in range that is not full yet: half the spawns go there */
    for (int h = 0; h < w->nhot; h++)
        if (w->hot_n[h] > 0 && dist2(w->hot_c[h], hero) < (PED_FAR + 40.0f) * (PED_FAR + 40.0f)) {
            int there = 0;
            for (int i = 0; i < MAX_STREET; i++)
                there += ps->p[i].active && dist2(ps->p[i].a.pos, w->hot_c[h]) < 30.0f * 30.0f;
            if (there < 11) hot = h;
        }
    /* round 55h: up on the Ice Planet pick only among its own lanes (the last ones in World.walk) - 24 tries over all the
     * island's lanes seldom hit one and the planet stayed nearly empty */
    static const World *iw;
    static int ice_w0, ug_w0, ug_w1;
    if (iw != w) {
        iw = w, ice_w0 = w->nwalk;
        while (ice_w0 > 0 && w->walk[ice_w0 - 1].y > 300.0f) ice_w0--;
        ug_w0 = ug_w1 = 0; /* round 58: the space base's pavement lane (just before the Ice Planet's) */
        for (int k = 0; k < w->nwalk; k++)
            if (w->walk[k].y < -12.0f) {
                if (ug_w1 == 0) ug_w0 = k;
                ug_w1 = k + 1;
            }
    }
    int up = hero.y > 300.0f && ice_w0 < w->nwalk, down = hero.y < -12.0f && ug_w1 > ug_w0;
    if (hero.y < -12.0f && !down) return;
    int close = ps->test || up || down ? 0 : 50; /* (so many tries near him first) */
    int ahead_dir = 0, ahead = close && (rnd() & 1) ? lane_ahead(w, hero, &ahead_dir) : -1; /* half of them along the pavement he is on */
    for (int t = ahead >= 0 ? -1 : 0; t < 24 + close; t++) {
        int i = t < 0 ? ahead : up ? ice_w0 + (int)(rnd() % (u32)(w->nwalk - ice_w0)) : down ? ug_w0 + (int)(rnd() % (u32)(ug_w1 - ug_w0)) : (int)(rnd() % (u32)w->nwalk);
        f32 nr = ps->test ? 6.0f : (up || down) ? 45.0f : PED_NEAR, fr = ps->test ? 30.0f : t < close ? MIN(PED_FAR, PED_NEAR + PED_CLOSE) : PED_FAR;
        if (hot >= 0 && t >= 0 && (t & 1) == 0) {
            i = w->hot_first[hot] + (int)(rnd() % (u32)w->hot_n[hot]);
            nr = 35.0f; /* people pop out of the stalls rather than out of thin air */
        }
        f32 d = dist2(w->walk[i], hero);
        if (d < nr * nr || d > fr * fr) continue;
        if ((w->walk[i].y < -12.0f) != (hero.y < -12.0f)) continue; /* round 58: the space base's pavement only while he is down there (and no street folk over his head) */
        if (nr != 35.0f) { /* spread them out: not where a crowd already stands */
            int near = 0;
            for (int k = 0; k < MAX_STREET; k++) near += ps->p[k].active && dist2(ps->p[k].a.pos, w->walk[i]) < 40.0f * 40.0f;
            if (near >= (up ? 5 : 3)) continue;
        }
        if (g_bch0 >= 0 && !ps->test && world_on_beach(w, i)) { /* the beach: only the bathers stroll here */
            reset_ped(pd, &ps->kind[g_bch0 + (int)(rnd() & 1)]);
            pd->a.pos = w->walk[i];
            pd->a.yaw = frnd(0, 6.28f);
            pd->wi = i;
            pd->dir = (rnd() & 1) ? 1 : -1;
            pd->pace = 0.42f;
            pd->rich = (rnd() % 3u) == 0;
            ps->nspawn++;
            return;
        }
        int kind = ps->test ? (int)(rnd() % (u32)ps->nstreet_kinds) : street_kind(ps);
        if (g_skel >= 0 && !ps->test && rnd() % 12 == 0) kind = g_skel; /* the skeleton takes a walk more often */
        reset_ped(pd, &ps->kind[kind]);
        pd->a.pos = w->walk[i];
        pd->a.yaw = frnd(0, 6.28f);
        pd->wi = i;
        pd->dir = t < 0 ? ahead_dir : lane_dir(w, i, hero);
        if (pd->a.pos.y > 300.0f && g_nbtr && !ps->test && !in_dome(w, pd->a.pos)) { /* round 58: Blacktron roams the Ice Planet (at most 3), out to get everyone */
            int nb = 0;
            for (int k = 0; k < MAX_STREET; k++) nb += ps->p[k].active && ps->p[k].raider == 4;
            if (nb < 4 && (rnd() % 5u == 0 || TESTENV("BRW_BLACKTRON"))) { /* (round 58e: 1/5 and max 4 - 20 % more Blacktron) */
                reset_ped(pd, &ps->kind[g_btr0 + (int)(rnd() % (u32)g_nbtr)]);
                pd->a.pos = w->walk[i];
                pd->a.yaw = frnd(0, 6.28f);
                pd->raider = 4;
                pd->goal = planet_spot(w, pd->a.pos);
                pd->armed = 4;
                pd->hp = 3;
                pd->rich = 1;
                pd->wait = frnd(0, 0.5f);
                if (rnd() % 15u == 0 || TESTENV("BRW_BIGFIG")) make_big(pd, 1); /* round 58e: 1 in 15 is a big fig (3x health, 2x damage) */
                ps->nspawn++;
                return;
            }
        }
        if (pd->a.pos.y > 300.0f && g_nice && !ps->test) {
            int nice = 0; /* round 58e: 40 % fewer Ice Planet people (~30 -> ICE_PEDS_MAX) */
            for (int k = 0; k < MAX_STREET; k++) nice += ps->p[k].active && ps->p[k].a.pos.y > 300.0f && !ps->p[k].raider && k != (int)(pd - ps->p);
            if (nice >= ICE_PEDS_MAX) { pd->active = 0; return; } /* round 55b: up on the Ice Planet only its own people (no gangs,
                                                          * cops, activists ...) */
            if (w->bt_c.y != 0) { /* 19-12: only a couple by the Blacktron base - they fight the mutant, too easy with many */
                Vec3 q = w->walk[i];
                f32 bx = q.x - w->bt_c.x, bz = q.z - w->bt_c.z;
                if (bx * bx + bz * bz < 110.0f * 110.0f) {
                    int nb = 0;
                    for (int k = 0; k < MAX_STREET; k++) {
                        const Ped *o = &ps->p[k];
                        f32 ox = o->a.pos.x - w->bt_c.x, oz = o->a.pos.z - w->bt_c.z;
                        nb += k != (int)(pd - ps->p) && ice_person(ps, w, k) && !o->post && ox * ox + oz * oz < 110.0f * 110.0f;
                    }
                    if (nb >= 2) { pd->active = 0; return; }
                }
            }
            int k = (rnd() % 4u) == 0 ? kind_of_driver(ps, "cc") : g_ice0 + (int)(rnd() % (u32)g_nice);
            reset_ped(pd, &ps->kind[k >= 0 ? k : g_ice0]);
            pd->a.pos = w->walk[i];
            pd->a.yaw = frnd(0, 6.28f);
            pd->wi = i;
            pd->dir = (rnd() & 1) ? 1 : -1;
            pd->rich = (ps->nspawn % 3) == 1;
            ps->nspawn++;
            pd->armed = 6; /* round 55h: the Ice Planet chainsaw (round 58: all of them) */
            return; /* (round 58d: no berserkers up here - the Ice Planet people never attack Redbeard) */
        }
        if (pd->a.pos.y < -12.0f && !ps->test) { /* round 58: down in the space base only space people (peaceful, as its posts) */
            static const char *spc[] = {"ap", "nh", "ad", "gm"};
            u32 r = rnd() % (4u + (u32)g_nspc);
            int k = r < 4 ? kind_of_driver(ps, spc[r]) : g_spc0 + (int)(r - 4);
            if (k >= 0) {
                reset_ped(pd, &ps->kind[k]);
                pd->a.pos = w->walk[i];
                pd->a.yaw = frnd(0, 6.28f);
                pd->wi = i;
                pd->dir = (rnd() & 1) ? 1 : -1;
            }
            pd->rich = (ps->nspawn % 3) == 1;
            ps->nspawn++;
            return;
        }
        u32 n = ps->nspawn++;
        int squads = 0;
        for (int k = 0; k < MAX_STREET; k++) squads += ps->p[k].active && ps->p[k].squad == k + 1;
        if (g_nbas && !ps->test && squads == 0 && (n % 23 == 4 || (TESTENV("BRW_BASIL") && n % 4 == 1))) { /* Basil the Bat Lord's men: 1-3 (every 23rd spawn - was 47) */
            int me = (int)(pd - ps->p), want = (int)(rnd() % 3); /* (+ the leader) */
            reset_ped(pd, &ps->kind[g_bas0 + (int)(rnd() % (u32)g_nbas)]);
            pd->a.pos = w->walk[i];
            pd->wi = i;
            pd->dir = 1;
            pd->armed = 1;
            pd->squad = me + 1;
            pd->pace = 1.0f; /* they walk fast - always on the move */
            for (int k = 0; k < MAX_STREET && want > 0; k++) {
                Ped *f = &ps->p[k];
                if (f->active || k == me) continue;
                reset_ped(f, &ps->kind[g_bas0 + (int)(rnd() % (u32)g_nbas)]);
                f->a.pos = v3_add(w->walk[i], v3(frnd(-5, 5), 0.5f, frnd(-5, 5)));
                f->wi = i;
                f->armed = attack_weapon();
                f->squad = me + 1;
                f->pace = 1.0f;
                want--;
            }
            return;
        }
        int bands = 0, beat = 0; /* a roaming pirate band, police on the beat: at most one of each */
        for (int k = 0; k < MAX_STREET; k++) bands += ps->p[k].active && ps->p[k].band == k + 1, beat += ps->p[k].active && ps->p[k].pcop;
        if (g_npir && !ps->test && bands == 0 && (n % 29 == 7 || (TESTENV("BRW_PIRBAND") && n % 4 == 2))) { /* 3-4 pirates out roaming */
            int me = (int)(pd - ps->p), want = 2 + (int)(rnd() % 2);
            reset_ped(pd, &ps->kind[pirate_kind(ps)]);
            pd->a.pos = w->walk[i];
            pd->wi = i;
            pd->convert = 1; /* (Redbeard's friends: they fight his enemies) */
            pd->armed = 1;
            pd->band = me + 1;
            pd->home = w->walk[i];
            pd->hp = 4;
            for (int k = 0; k < MAX_STREET && want > 0; k++) {
                Ped *f = &ps->p[k];
                if (f->active || k == me) continue;
                reset_ped(f, &ps->kind[pirate_kind(ps)]);
                f->a.pos = v3_add(w->walk[i], v3(frnd(-4, 4), 0.5f, frnd(-4, 4)));
                f->wi = i;
                f->convert = 1;
                f->armed = (rnd() % 3) ? 1 : 3; /* pistols, now and then a sword */
                f->band = me + 1;
                f->home = f->a.pos;
                f->hp = 4;
                want--;
            }
            return;
        }
        if (g_cop >= 0 && !ps->test && beat == 0 && (n % 9 == 5 || (TESTENV("BRW_PCOPS") && n % 4 == 3))) { /* two officers walking
                                                                    * (every 9th spawn while none are about - n%37 was too rare to meet) */
            int me = (int)(pd - ps->p);
            reset_ped(pd, &ps->kind[cop_kind()]);
            pd->a.pos = w->walk[i];
            pd->wi = i;
            pd->pcop = 1;
            pd->armed = 1;
            pd->hp = 3;
            pd->pace = 0.4f;
            for (int k = 0; k < MAX_STREET; k++) {
                Ped *f = &ps->p[k];
                if (f->active || k == me) continue;
                *f = *pd; /* (the same beat, a step behind) */
                f->a.tick_off = 0.37f; /* (round 68: its own stop-motion beat - a copy moved in lockstep) */
                f->a.pos = v3_add(w->walk[i], v3(1.8f, 0, 1.8f));
                break;
            }
            return;
        }
        if (g_nact && w->nlane > 2 && !ps->blk_on && !ps->test && hero.y > -12.0f && hero.y < 300.0f &&
            (n % 151 == 77 || (TESTENV("BRW_BLOCKADE") && n > 2))) { /* round 69: a road blockade (rare) - activists sit across the road */
            int best = -1;
            f32 bd = 1e9f;
            Vec3 at = w->walk[i];
            const char *ba = TESTENV("BRW_BLOCKADE_AT"); /* (test: x,z) */
            if (ba) sscanf(ba, "%f,%f", &at.x, &at.z), at.y = 0;
            for (int k = 0; k < w->nlane; k++) { /* the road point nearest this pavement point (island roads only) */
                Vec3 q = w->lane[k];
                if (q.y < -5.0f || q.y > 300.0f) continue;
                f32 d = ba ? (q.x - at.x) * (q.x - at.x) + (q.z - at.z) * (q.z - at.z) : dist2(q, at);
                if (d < bd) bd = d, best = k;
            }
            int r = -1;
            for (int k = 0; k < w->nlroad; k++)
                if (best >= w->lroad[k].first && best < w->lroad[k].first + w->lroad[k].n) r = k;
            if (best >= 0 && r >= 0 && bd < 40.0f * 40.0f && w->lroad[r].n > 10) {
                int a0 = MAX(w->lroad[r].first, best - 2), a1 = MIN(w->lroad[r].first + w->lroad[r].n - 1, best + 2);
                Vec3 f = v3_sub(w->lane[a1], w->lane[a0]);
                f.y = 0;
                f32 fl = v3_len(f);
                if (fl > 1.0f) {
                    f = v3_scale(f, 1.0f / fl);
                    if ((hero.x - w->lane[best].x) * f.x + (hero.z - w->lane[best].z) * f.z < 0) f = v3_scale(f, -1.0f); /* (round 70: they face the way Redbeard is, not the road's sample order) */
                    Vec3 sd = v3(-f.z, 0, f.x), c = w->lane[best];
                    int me = (int)(pd - ps->p), gid = ps->ndg++ % 8, made = 0;
                    static const f32 off[4] = {-9.5f, -5.5f, 5.5f, 9.5f};
                    ps->dg[gid].left = 0;
                    ps->dg[gid].ok = 1;
                    for (int m = 0; m < 4; m++) {
                        Ped *f2 = m == 0 ? pd : NULL;
                        for (int k = 0; k < MAX_STREET && !f2; k++) {
                            Ped *o = &ps->p[k];
                            if (k == me || (o->active && (o->merc || o->squad || o->has_goal || o->demo || dist2(o->a.pos, hero) < 120.0f * 120.0f))) continue;
                            int used = 0;
                            for (int q = 0; q < MAX_STREET; q++) used |= ps->p[q].active && ps->p[q].block && &ps->p[q] == o;
                            if (!used) f2 = o;
                        }
                        if (!f2) break;
                        reset_ped(f2, &ps->kind[g_act0 + (int)(rnd() % (u32)g_nact)]);
                        f2->block = 1;
                        f2->block_pos = v3_add(c, v3_scale(sd, off[m]));
                        f2->block_yaw = atan2f(-f.z, f.x) + (m & 1 ? 0.15f : -0.15f);
                        f2->a.pos = v3_add(f2->block_pos, v3(0, 0.5f, 0));
                        f2->a.yaw = f2->block_yaw;
                        f2->wi = i;
                        f2->demo = me + 1;
                        f2->demo_gid = gid + 1;
                        f2->armed = (rnd() & 1) ? 12 : 0;
                        f2->shout_t = frnd(2, 4);
                        f2->rich = m == 1;
                        ps->dg[gid].left++;
                        made++;
                    }
                    ps->blk_on = made > 0;
                    ps->blk_c = c, ps->blk_f = f, ps->blk_down = 0, ps->blk_gone = 0;
                    if (TESTENV("BRW_LOGBLOCK")) LOG("blockade: %d activists at %.0f %.1f %.0f (road %d) along %.2f %.2f", made, c.x, c.y, c.z, r, f.x, f.z);
                    if (made) return;
                }
            }
        }
        if (g_ncit && ps->nsign && !ps->test && (n % 87 == 13 || TESTENV("BRW_DEMO"))) { /* demonstrators: 4-5 with signs (rare) */
            int me = (int)(pd - ps->p), want = 3 + (int)(rnd() % 2); /* (+ the leader) */
            int already = 0;
            for (int k = 0; k < MAX_STREET; k++) already += ps->p[k].active && ps->p[k].demo;
            if (already == 0) {
                int gid = ps->ndg++ % 8;
                ps->dg[gid].left = 1;
                ps->dg[gid].ok = 1;
                reset_ped(pd, &ps->kind[cit_kind()]);
                pd->a.pos = w->walk[i];
                pd->wi = i;
                pd->demo = me + 1;
                pd->demo_gid = gid + 1;
                pd->sign = 1 + (int)(rnd() % (u32)ps->nsign);
                pd->armed = (rnd() & 1) || TESTENV("BRW_MOLOTOV") ? 12 : 0; /* round 66: half carry a molotov cocktail, the rest their fists */
                pd->pace = 0.42f;
                pd->shout_t = frnd(3, 6);
                for (int k = 0; k < MAX_STREET && want > 0; k++) {
                    Ped *f = &ps->p[k];
                    if (k == me || (f->active && (f->merc || f->squad || f->has_goal || dist2(f->a.pos, hero) < 120.0f * 120.0f))) continue;
                    reset_ped(f, &ps->kind[cit_kind()]);
                    f->a.pos = v3_add(w->walk[i], v3(frnd(-4, 4), 0.5f, frnd(-4, 4)));
                    f->wi = i;
                    f->demo = me + 1;
                    f->demo_gid = gid + 1;
                    ps->dg[gid].left++;
                    f->rich = (ps->dg[gid].left % 3) == 0; /* every third has a gold coin */
                    f->sign = 1 + (int)(rnd() % (u32)ps->nsign); /* (all of them) */
                    f->armed = (rnd() & 1) || TESTENV("BRW_MOLOTOV") ? 12 : 0;
                    f->pace = 0.42f;
                    want--;
                }
                return;
            }
        }
        if (g_ncit && ps->nsign && !ps->test && (n % 71 == 29 || TESTENV("BRW_BOMBER"))) { /* a lone activist, dynamite belt */
            int already = 0;
            for (int k = 0; k < MAX_STREET; k++) already += ps->p[k].active && ps->p[k].bomber;
            if (already == 0) {
                reset_ped(pd, &ps->kind[cit_kind()]);
                pd->a.pos = w->walk[i];
                pd->wi = i;
                pd->bomber = 1;
                pd->hp = 1; /* one shot and he goes (with his belt) */
                pd->sign = 1 + (int)(rnd() % (u32)ps->nsign);
                pd->pace = 0.42f;
                pd->bomb_t = frnd(3, 6);
                pd->rich = 2;
                return;
            }
        }
        pd->armed = (n % 5) == 0 ? attack_weapon() : 0;
        pd->rich = (n % 3) == 1 ? 1 + (int)(rnd() & 1) : 0; /* every 3rd carries gold */
        pd->berserk = !ps->test && (rnd() % 250 == 0 || TESTENV("BRW_BERSERK")); /* 1 in 250 has lost it */
        if (pd->berserk && !TESTENV("BRW_BERSERK")) /* never more than one at a time */
            for (int k = 0; k < MAX_STREET; k++)
                if (ps->p[k].active && ps->p[k].berserk && &ps->p[k] != pd) pd->berserk = 0;
        if (pd->berserk) pd->armed = attack_weapon(); /* pistol or knife (fists made them hard to hit) */
        if (big_roll(ps)) make_big(pd, 1); /* 1 in 300: a big fig */
        else if (mini_roll(ps)) make_mini(pd); /* round 66: 1 in 200 a mini fig */
        return;
    }
}

static int kind_of_driver(const Peds *ps, const char *drv);
/* man the posts near Redbeard, release the ones far away */
static void update_posts(Peds *ps, const World *w, Vec3 hero, f32 dt) {
    for (int p = 0; p < w->nposts && p < MAX_POSTS; p++) {
        int pi = ps->post_ped[p] - 1;
        f32 d = dist2(w->posts[p].pos, hero);
        if (d > (POST_NEAR + 60.0f) * (POST_NEAR + 60.0f) || serves(w, p) || (w->posts[p].pad & 16) ||
            w->posts[p].group == GROUP_PIRATES) ps->post_wait[p] -= dt; /* (16-12: his pirate friends - in the base, and the ones he
                                                                         * freed who moved in there - are back 5 min after they died, wherever he is) */ /* only while he is
                                                                                     * away (sellers: always) */
        if (pi >= 0) {
            Ped *pd = &ps->p[pi];
            if (!pd->active || pd->post != p + 1) {
                ps->post_ped[p] = 0;
            } else if (d > (POST_NEAR + 60.0f) * (POST_NEAR + 60.0f)) {
                pd->active = 0;
                ps->post_ped[p] = 0;
            }
            continue;
        }
        /* 22-12: distant or waiting posts cannot spawn; skip their requirement scans. */
        if (d > POST_NEAR * POST_NEAR || ps->post_wait[p] > 0) continue;
        if ((w->posts[p].pad & 16) && !w->radio_pirate) continue; /* 16-12: the pirate radio's guards - only once the pirate host is bought */
        if (w->posts[p].pad & 4) { /* a place for a pirate Redbeard has yet to free from a cage */
            int ok = 0;
            for (int c = 0; c < w->ncage; c++) ok |= w->cage_post[c] == p && w->cage_freed[c];
            if (!ok) continue;
        }
        if (w->posts[p].pad & 2) { /* the crew of something Redbeard has to buy first */
            int ok = 0;
            for (int b = 0; b < w->nbuilds; b++) ok |= w->builds[b].post == p && w->builds[b].bought;
            if (!ok) continue;
        }
        if ((w->posts[p].pad & 8) && w->posts[p].group == GROUP_PIRATES && ps->gunn_hired) continue; /* (20-12: Ben Gunn is with Redbeard) */
        {
            int r0 = w->posts[p].role;
            if ((r0 == POST_SHOPKEEPER || r0 == POST_CUSTOMER || r0 == POST_SEAT || r0 == POST_DANCER || r0 == POST_DJ || r0 == POST_RADIOTECH || r0 == POST_ARMORER || r0 == POST_TEACHER) && d > 130.0f * 130.0f) continue; /* many: only the near ones */
            /* nobody pops up out of thin air in front of him (a cleared fort stays cleared) */
            int dun = world_dungeon(w, w->posts[p].pos); /* 16-12: the dungeon's gangs - behind stone walls: only not right next to him */
            if (ps->age > 2.0f && d < (dun ? 40.0f * 40.0f : 95.0f * 95.0f) && r0 == POST_GANG && !(w->posts[p].pad & (8 | 16 | 32 | 64 | 128)) &&
                !(w->posts[p].group == GROUP_PIRATES && ps->post_wait[p] < -0.5f)) continue; /* (16-12: a dead friend's 5 min are up: back even
                                                                                              * with him there) */ /* (14-12: not the
                * friends that always stand there - Robin Hood's men, the witch, Skuddi: he vanished for good when the club filled the slots) */
        }
        int slot = -1;
        for (int i = MAX_STREET; i < POST_END && slot < 0; i++)
            if (!ps->p[i].active) slot = i;
        if (slot < 0) { /* all taken: the calm post person furthest away makes room for this nearer one */
            f32 far = d + 50.0f * 50.0f + 80.0f * sqrtf(d);
            for (int i = MAX_STREET; i < POST_END; i++) {
                Ped *q = &ps->p[i];
                if (!q->active || !q->post || q->hostile || q->state != PED_WALK) continue;
                if (w->posts[q->post - 1].role == POST_GANG && !(world_dungeon(w, w->posts[p].pos) && !(w->posts[q->post - 1].pad & (16 | 32 | 64 | 128)))) continue; /* (16-12:
                    * a dungeon gang man may take the place of a calm gang man further away) */
                f32 qd = dist2(q->a.pos, hero);
                if (qd > far) { far = qd; slot = i; }
            }
            if (slot < 0) {
                if (world_dungeon(w, hero)) continue; /* 16-12: down in the dungeon - try the next posts too (they come later in the list) */
                return;
            }
            ps->post_ped[ps->p[slot].post - 1] = 0;
            ps->p[slot].active = 0;
        }
        Ped *pd = &ps->p[slot];
        int role = w->posts[p].role;
        int grp = w->posts[p].group;
        int fig = role == POST_VENDOR ? g_vendor : street_kind(ps);
        if ((role == POST_SHOPKEEPER || role == POST_OCTAN || role == POST_MECHANIC || role == POST_CARBUILDER || role == POST_PLATER) && g_noct) fig = g_oct0 + (int)(rnd() % (u32)g_noct); /* Octan staff */
        if (role == POST_CUSTOMER && g_noct && (rnd() & 1)) fig = g_oct0 + (int)(rnd() % (u32)g_noct);
        if (role == POST_MERCHANT && g_npir) fig = g_pir0 + g_npir - 1; /* the blue-coat captain (the last pirate kind) sells soldiers */
        if (role == POST_SMITH && g_nisl > 2) fig = g_vendor;
        if (role == POST_ICEMERCH && g_ice0 >= 0) fig = g_ice0; /* round 58g: the Ice Planet figure (figure groups ID 74) */
        if (role == POST_RECRUITER && g_npir) fig = g_pir0; /* round 62: a pirate at the barracks' door */
        if (role == POST_DJ && g_npir) fig = pirate_kind(ps); /* round 72: a pirate DJ in the party house */
        if (role == POST_TEACHER) { /* 16-12: the maths teacher - the skeleton pirate with the peg leg (figure groups ID 82) */
            for (int k = 0; k < ps->nkinds; k++) if (!strcmp(g_klabel[k], "pirate_sk_bj_chst_pegleg")) fig = k;
        }
        if (role == POST_COP && g_cop >= 0) fig = cop_kind(); /* 18-12: the police station's officers */
        if (role == POST_ARMORER && g_nkni > 3) fig = g_kni0 + 3; /* 16-12: a knight (gb face, the king's chest, red legs) is the armour smith */
        if (w->radio_on && p >= w->radio_post && p < w->radio_post + 3 && g_nrad) fig = g_rad0 + (p - w->radio_post) % g_nrad; /* 16-12: Radio Bricks */
        if (w->radio_on && w->radio_out && p >= w->radio_out && p < w->radio_out + 2 && g_nrad) fig = g_rad0 + (p - w->radio_out) % g_nrad; /* (the two outside) */
        if (w->radio_on && w->radio_pirate && p == w->radio_post && g_npir) fig = pirate_kind(ps); /* (the pirate host Redbeard bought) */
        if (grp == 15) { /* the space base: LEGO Racers' space drivers on legs */
            static const char *spc[] = {"ap", "nh", "ad", "gm"}; /* (round 47b: cc = Ice Planet, a group of its own later; 47d: + gm) */
            u32 r = rnd() % (4u + (u32)g_nspc); /* (+ the player's own space people, round 47j) */
            fig = r < 4 ? kind_of_driver(ps, spc[r]) : g_spc0 + (int)(r - 4);
        } else if (grp == 17) { /* the desert island: all friendly (19-12: the desert villains joined the street folk -
            * nobody attacks him in the desert): Johnny Thunder, Pippin Reed, Dr. Kilroy, the pharaoh, Lord Sam Sinister */
            static const char *des[] = {"jt", "gs", "vb", "pm", "sb"};
            fig = kind_of_driver(ps, des[rnd() % 5]);
        } else if (grp == 19 && g_nice && role != POST_ICEMERCH) { /* round 54: the Ice Planet people in the orange dome (peaceful) */
            fig = (rnd() % 4u) == 0 ? kind_of_driver(ps, "cc") : g_ice0 + (int)(rnd() % (u32)g_nice);
        } else if (grp == 18 && g_nbas) { /* Basil's black tower: Basil the Bat Lord's gang, the same men as his squads in the
            * streets (round 47: Sabre Island (13) is the admirals' second base again - LEGO 6265 is an Imperial fort) */
            fig = g_bas0 + (int)(rnd() % (u32)g_nbas);
        }
        if (role == POST_GANG && grp == GROUP_PIRATES && (w->posts[p].pad & 128) && g_skuddi >= 0)
            fig = g_skuddi; /* round 69e: Skuddi on the volcano's perch */
        else if (role == POST_GANG && grp == GROUP_PIRATES && (w->posts[p].pad & 8) && g_gunn >= 0)
            fig = g_gunn; /* 16-12: Ben Gunn on his island */
        else if (role == POST_GANG && grp == GROUP_PIRATES && (w->posts[p].pad & 64))
            fig = kind_of_driver(ps, "ww"); /* round 69: the witch in her tree */
        else if (role == POST_GANG && grp == GROUP_PIRATES && (w->posts[p].pad & 32))
            fig = kind_of_driver(ps, "rh"); /* round 69: Robin Hood's men (his tree) */
        else if (role == POST_GANG && grp == GROUP_PIRATES && g_npir)
            fig = pirate_kind(ps);
        else if (role == POST_GANG && grp == GROUP_ISLANDERS && g_nisl)
            fig = g_isl0 + (int)(rnd() % (u32)g_nisl);
        else if (role == POST_GANG && grp == GROUP_KNIGHTS && g_nkni) { /* the first knight post is the king himself */
            int first = p;
            while (first > 0 && w->posts[first - 1].group == GROUP_KNIGHTS) first--;
            fig = p == first && !world_dungeon(w, w->posts[p].pos) ? g_kni0 : g_kni0 + 1 + (int)(rnd() % (u32)(g_nkni - 1)); /* (no king in the dungeon) */
        }
        else if (role == POST_GANG && g_nadm && grp != 15 && grp != 17 && grp != 18 && grp != GROUP_BLACKTRON)
            fig = g_adm0 + (int)(rnd() % (u32)g_nadm);
        if (role == POST_CUSTOMER && g_bch0 >= 0)
            for (int k = 0; k < w->nice; k++) if (v3_dist2_xz(w->ice_p[k], w->posts[p].pos) < 9.0f * 9.0f) fig = g_bch0; /* the ice cream stands' seller: the man in bathing trunks */
        if (role == POST_SEAT && (w->posts[p].pad & 8) && g_bch0 >= 0) fig = g_bch0 + (int)((u32)p * 2654435761u >> 31); /* a bather */
        reset_ped(pd, &ps->kind[fig % ps->nkinds]);
        pd->a.pos = w->posts[p].pos;
        pd->a.yaw = w->posts[p].yaw;
        pd->post = p + 1;
        if (grp == GROUP_BLACKTRON && role == POST_GANG && g_nbtr) reset_ped(pd, &ps->kind[g_btr0 + (int)(rnd() % (u32)g_nbtr)]), pd->a.pos = w->posts[p].pos, pd->a.yaw = w->posts[p].yaw, pd->post = p + 1;
        pd->armed = w->posts[p].armed ? (grp == GROUP_ISLANDERS ? 2 : (grp == 15 || grp == GROUP_BLACKTRON) ? 4 : 1) : 0; /* 15: space people, laser guns (+ Blacktron) */
        if (grp == GROUP_PIRATES && (w->posts[p].pad & 32) && pd->armed) pd->armed = 2; /* (Robin Hood: the bow, like the islanders) */
        if (grp == GROUP_ISLANDERS && pd->armed == 2 && (p & 1)) pd->armed = 13, pd->shield = 4; /* 21-12: every other islander post a spear
                                                                     * (by the post's number: no rnd() drawn, the island stays the same) */
        if (grp == GROUP_KNIGHTS && role == POST_GANG) pd->shield = fig == g_kni0 ? 2 : 1; /* 21-12: the castle's knights carry
                                                                                     * the knights' shield, the king his own */
        if (grp == 17) pd->armed = 0; /* (19-12: nobody armed in the desert) */
        pd->rich = role == POST_SHOPKEEPER ? 10 : (role == POST_VENDOR || role == POST_SMITH) ? 2 : role == POST_GANG ? (int)(rnd() & 1) : 0; /* (street sellers: 2 gold) */
        if (role == POST_SEAT) pd->a.sit = w->posts[p].armed ? w->posts[p].armed : 1, pd->armed = 0; /* (a seat's "armed" = how: 2 on the ground, 3 on the back) */
        if (role == POST_GANG && !(w->posts[p].pad & 1) && big_roll(ps)) make_big(pd, 1); /* (a big fig in a gang; not the fixed
                                                                                            * guards on walls / tower tops) */
        else if (!(w->posts[p].pad & 1) && role != POST_COP && mini_roll(ps)) make_mini(pd); /* round 66: a mini fig now and then */
        if (role == POST_COP) pd->pcop = 1, pd->hp = 3; /* 18-12: police on the beat who stand at the station: they step in when
                                                      * someone is attacked nearby (peds_hurt) */
        if (ps->angry[w->posts[p].group & 63] > 0 && pd->armed) pd->hostile = 1;
        if (serves(w, p)) pd->hp = SELLER_HP;
        if (ps->post_shut[p] && TESTENV("BRW_LOGZOMBIE")) LOG("zombie: a new seller at post %d", p);
        ps->post_shut[p] = 0;
        ps->post_ped[p] = slot + 1;
        pd->nohurt = (w->radio_on && w->radio_pirate && p == w->radio_post) || (w->posts[p].role == POST_CUSTOMER && at_stand(w, w->posts[p].pos)); /* (the taco seller: all that fire around him) */
        pd->skuddi = grp == GROUP_PIRATES && (w->posts[p].pad & 128) ? 1 : grp == GROUP_PIRATES && (w->posts[p].pad & 8) ? 2 : 0; /* (2: Ben Gunn - the same: fixed, turns to Redbeard, own lines) */
        if (grp == GROUP_PIRATES && !pd->skuddi) pd->a.yaw = frnd(0, 6.28f);
    }
}

/* next point along the lane; at the end of a lane, carry on along another lane that starts or
 * passes close by (the lanes form a network: pavements, crossings, the market, the bases) */
static void advance(Ped *pd, const World *w) {
    int n = pd->wi + pd->dir;
    int blocked = n < 0 || n >= w->nwalk || (pd->dir > 0 ? w->walk_brk[pd->wi] : w->walk_brk[n]) || world_on_beach(w, n) != world_on_beach(w, pd->wi);
    if (!blocked) {
        pd->wi = n;
        return;
    }
    Vec3 p = w->walk[pd->wi];
    int pick = -1, seen = 0;
    for (int i = 0; i < w->nwalk; i++) {
        if (abs(i - pd->wi) < 4) continue;
        if (world_on_beach(w, i) != world_on_beach(w, pd->wi)) continue; /* (the bathers stay on the beach, the others off it) */
        f32 d = dist2(w->walk[i], p);
        if (d < 7.0f * 7.0f && fabsf(w->walk[i].y - p.y) < 3.0f && (rnd() % (u32)(++seen)) == 0) pick = i;
    }
    if (pick >= 0 && (rnd() & 3)) { /* mostly go on, sometimes turn back */
        pd->wi = pick;
        pd->dir = (rnd() & 1) ? 1 : -1;
        return;
    }
    pd->dir = -pd->dir;
    n = pd->wi + pd->dir;
    if (n >= 0 && n < w->nwalk && !(pd->dir > 0 ? w->walk_brk[pd->wi] : w->walk_brk[n]) && world_on_beach(w, n) == world_on_beach(w, pd->wi)) pd->wi = n;
}

int peds_voice(const Peds *ps, int i, int *angry) {
    const Ped *pd = &ps->p[i];
    int v = pd->voice, grp = -1;
    if (pd->post && ps->last_w) {
        const __typeof__(ps->last_w->posts[0]) *po = &ps->last_w->posts[pd->post - 1];
        grp = po->group & 63;
        if (po->role == POST_COP) v = VG_POL; /* (18-12: the police station's officers) */
        else if (po->role == POST_SHOPKEEPER || po->role == POST_CUSTOMER) v = VG_SHP;
        else if (po->group == GROUP_PIRATES && (po->pad & 128)) v = VG_SKD;
        else if (po->group == GROUP_PIRATES && (po->pad & 8)) v = VG_GUN; /* (Ben Gunn, 16-12) */ /* (Skuddi, round 69e) */
        else if (po->group == GROUP_PIRATES && (po->pad & 64)) v = VG_HEX; /* (the witch: her own lines, round 69) */
        else if (po->group == GROUP_PIRATES && (po->pad & 32)) v = VG_ROB; /* (Robin Hood's men: their own lines, round 69) */
        else if (po->group == GROUP_PIRATES) v = VG_PIR;
        else if (po->group == GROUP_ISLANDERS && v != VG_KNG) v = VG_ISL;
        else if (po->role == POST_GANG && (po->group == 0 || po->group == 13)) v = VG_ADM; /* (13: Sabre Island, admirals) */
        else if (po->role == POST_GANG && po->group == 18) v = VG_BAS;
        else if (po->role == POST_GANG && po->group == GROUP_KNIGHTS) v = v == VG_KNG ? VG_KNG : VG_RID;
    } else if (pd->squad) {
        v = VG_BAS;
    } else if (pd->bomber) { /* "I hate Redbeard!" - and when he charges, something wild */
        if (angry) *angry = pd->bomber == 2;
        return VG_BMB;
    } else if (pd->demo) {
        v = VG_DEM;
    } else if (pd->cop || pd->pcop) {
        v = VG_POL;
    } else if (pd->merc || pd->convert) { /* (converted pirates: "arrr", not street talk) */
        v = VG_PIR;
    }
    if (angry) *angry = pd->hostile || pd->brawl_t > 0 || pd->berserk || pd->foe || pd->argue_t > 0 || (grp >= 0 && ps->angry[grp] > 0);
    return v;
}

#define HELP_R 140.0f /* pirate friends this close to Redbeard come running when someone hurts him */
void peds_hero_attacked(Peds *ps, const World *w, int ped, Vec3 hero) {
    if (ped < 0 || ped >= MAX_PEDS || !ps->p[ped].active || peds_loyal(ps, ped)) return;
    Ped *o = &ps->p[ped];
    if (o->hero_hit_t <= 0 || o->hero_start_t > 0) o->hero_start_t = 30.0f; /* 19-12: it started it (he had not hurt it first) */
    if (o->hero_start_t > 0 && !o->pcop && !o->cop) /* police on the beat who see it step in - after the attacker, not Redbeard */
        for (int k = 0; k < MAX_PEDS; k++) {
            Ped *c = &ps->p[k];
            if (!c->active || !c->pcop || k == ped || c->state != PED_WALK || c->foe == ped + 1 || dist2(c->a.pos, o->a.pos) > 45.0f * 45.0f) continue;
            c->foe = ped + 1;
            if (TESTENV("BRW_LOGFOE")) LOG("police %d steps in: after ped %d, who went for Redbeard", k, ped);
        }
    int fresh = o->hero_foe_t < 20.0f;
    o->hero_foe_t = 25.0f;
    if (!fresh) return; /* (called them already) */
    int n = 0;
    for (int k = 0; k < MAX_PEDS; k++) {
        Ped *pd = &ps->p[k];
        if (!pd->active || pd->state != PED_WALK || !pd->armed || pd->merc || !peds_loyal(ps, k) || pd->frozen_t > 0) continue;
        if (pd->post && w && (w->posts[pd->post - 1].pad & 3)) continue; /* (fixed guards / a cannon's crew stay put) */
        if (dist2(pd->a.pos, hero) > HELP_R * HELP_R) continue;
        pd->help_t = 25.0f;
        if (pd->post) pd->foe = ped + 1; /* (the turned pirates pick it themselves: it is their first choice now) */
        n++;
    }
    if (TESTENV("BRW_LOGFOE")) LOG("foe: ped %d hurt Redbeard - %d pirate friends come to help", ped, n);
}

int peds_loyal(const Peds *ps, int i) {
    const Ped *pd = &ps->p[i];
    return pd->merc || pd->convert || (pd->post && ps->last_w && ps->last_w->posts[pd->post - 1].group == GROUP_PIRATES);
}

void peds_convert(Peds *ps, int i) {
    Ped *pd = &ps->p[i];
    if (pd->active && (pd->shadow || pd->goblin)) { peds_hurt(ps, i, 1, v3(0, 0, 0), 0); return; } /* (Shadow Redbeard can't be turned; 20-12 the goblin) */
    if (!pd->active || pd->state == PED_DEAD || pd->convert || pd->merc || pd->nohurt || !g_npir) return;
    if (g_attacker >= 0 && seller_safe(ps, i)) return;
    if (pd->mob && pd->big) return; /* 19-12: the dungeon's bosses and mini bosses can't be turned - too easy */
    Vec3 pos = pd->a.pos;
    if (TESTENV("BRW_AUTOFIRE")) LOG("converted ped %d at %.1f %.1f %.1f", i, pos.x, pos.y, pos.z);
    f32 yaw = pd->a.yaw;
    post_gone(ps, pd->post); /* his post stays empty a while (as if he were gone) */
    if (pd->demo_gid) ps->dg[pd->demo_gid - 1].ok = 0;
    reset_ped(pd, &ps->kind[pirate_kind(ps)]); /* a pirate now: the pirate figure and voice */
    pd->a.pos = pos;
    pd->a.yaw = yaw;
    pd->convert = 1;
    pd->armed = 1;
    pd->home = pos;
    event(ps, PEV_CONVERT, i, pos, pos, 0);
}

void peds_freeze(Peds *ps, int i, f32 t) {
    Ped *pd = &ps->p[i];
    if (pd->active && (pd->shadow || pd->goblin || (pd->mob && pd->big))) { peds_hurt(ps, i, 1, v3(0, 0, 0), 0); return; } /* (Shadow Redbeard, 19-12 the dungeon's
                                                                                * bosses: no ice block (it melts away with him), only a hit) */
    if (!pd->active || pd->state != PED_WALK || pd->merc || pd->convert || pd->skuddi || pd->nohurt) return;
    if ((g_attacker >= 0 || peds_npc_src) && seller_safe(ps, i)) return;
    pd->frozen_t = t;
    pd->a.aim = pd->a.punch = 0;
    pd->a.speed = 0;
    pd->a.vel = v3(0, 0, 0);
}

void peds_ignite(Peds *ps, int i) {
    Ped *pd = &ps->p[i];
    if (!pd->active || pd->state != PED_WALK || pd->slimed_t > 0 || pd->riding || pd->held || pd->skuddi || pd->nohurt) return;
    if ((pd->mob && pd->big) || pd->shadow || pd->goblin) { /* (19-12: the event bosses too - Shadow Redbeard, Basil-Brine) */ /* 19-12: a dungeon boss / mini boss does not burn up - a little fire on him that takes a bit:
                               * 1 when the flame reaches him (at most once a second, the flamethrower shoots 5 a second), then 1 every
                               * 2 s while it burns (4 s after the last flame: peds_update) - ~1.5 a second at most, about as good as punching */
        if (pd->fire_t <= 0 || pd->fire_cd <= 0.0f) {
            peds_hurt(ps, i, 1, v3(0, 0, 0), 0);
            pd->fire_cd = 1.0f;
        }
        pd->fire_t = 4.0f;
        return;
    }
    if ((g_attacker >= 0 || peds_npc_src) && seller_safe(ps, i)) return;
    if (pd->frozen_t > 0) { pd->frozen_t = 0; pd->a.tint = 0; } /* (the ice melts at once) */
    pd->slimed_t = 3.5f; /* (round 52: burns 3.5 s, then dies) */
    pd->burning = 1;
    pd->burn_npc = peds_npc_src != 0;
    pd->slime_turn = 0;
    pd->a.tint = 0xffa060; /* glowing in the fire */
    pd->a.sit = 0;
    pd->a.aim = pd->a.punch = 0;
    event(ps, PEV_SLIME, i, pd->a.pos, pd->a.pos, 1); /* "AAARGH!" */
}

void peds_slime(Peds *ps, int i) {
    Ped *pd = &ps->p[i];
    if (pd->active && (pd->shadow || pd->goblin || (pd->mob && pd->big))) { /* 20-12 (one slime shot killed the Blacktron mutant - the puddle hit him every frame):
                                     * 1 when it hits, then 1 every SLIME_BOSS_EVERY s while he stands in it */
        if (pd->slime_cd <= 0) { pd->slime_cd = SLIME_BOSS_EVERY; peds_hurt(ps, i, 1, v3(0, 0, 0), 0); }
        return;
    }
    if (!pd->active || pd->state != PED_WALK || pd->slimed_t > 0 || pd->frozen_t > 0 || pd->riding || pd->held || pd->skuddi || pd->nohurt) return;
    if ((g_attacker >= 0 || peds_npc_src) && seller_safe(ps, i)) return;
    pd->slimed_t = 2.0f; /* (20-12: 2 s of running about in a panic - was 3-4) */
    pd->slime_turn = 0;
    pd->a.tint = 0x3ce81e; /* slime green from head to toe */
    pd->a.sit = 0;
    pd->a.aim = pd->a.punch = 0;
    event(ps, PEV_SLIME, i, pd->a.pos, pd->a.pos, 0); /* "AAARGH!" */
}

static void knock_flying(Ped *pd, Vec3 dir, f32 push) {
    pd->vel = v3(dir.x * push + frnd(-3, 3), 8.0f + push * 0.4f, dir.z * push + frnd(-3, 3));
    pd->roll_v = frnd(7, 12) * ((rnd() & 1) ? 1 : -1);
    pd->state = PED_FLY;
    pd->timer = 0;
    pd->a.on_ground = 0;
    pd->a.speed = 0;
    pd->a.on_ladder = 0;
    pd->stun_t = 0;
}

void peds_hurt(Peds *ps, int i, int dmg, Vec3 dir, f32 push) {
    Ped *pd = &ps->p[i];
    if (!pd->active || pd->state == PED_DEAD) return;
    if (pd->nohurt) return; /* (17-12: the pirate radio's host) */
    if ((g_attacker >= 0 || peds_npc_src) && seller_safe(ps, i)) return;
    if (pd->army && peds_area_src) { /* 17-12 (the pirate cannon killed the whole army with one shot): a blast takes 1 and
                                      * knocks them only a little */
        if (dmg > blast_mul) dmg = blast_mul;
        if (push > 10.0f) push = 10.0f;
    }
    if (pd->skuddi) return; /* (14-12: Skuddi can't be hurt or knocked off his perch - he must always be there) */
    if (pd->shadow) { /* Shadow Redbeard: a hit takes at most SHADOW_MAX_HIT (the sword, the saw: 3; a blast: below), only a car knocks him over */
        if (dmg > SHADOW_MAX_HIT && !peds_area_src) dmg = SHADOW_MAX_HIT;
        if (g_attacker >= 0 && g_attacker != i && ps->p[g_attacker].active) { /* 18-12: one of his pirates hit him - he may
                                                                             * turn on that one (boss_target) */
            pd->foe = g_attacker + 1;
            pd->boss_foe_t = 10.0f;
        }
        if (peds_area_src) { /* 19-12: a blast - also the pirates' cannon - takes BOSS_AREA_HIT, no tumble */
            if (dmg > BOSS_AREA_HIT * blast_mul) dmg = BOSS_AREA_HIT * blast_mul;
            if (TESTENV("BRW_LOGBLAST")) LOG("blast: takes %d from boss %d, hp %d", dmg, pd->shadow, pd->hp);
            if (push >= 20.0f) push = 19.0f;
        } else if (g_attacker >= 0 && ps->p[g_attacker].zombie) { if (frnd(0, 1) > ZBITE_BOSS) dmg = 0; } /* (the zombies' bites do tell: a horde wears him down) */
        else if (pd->shadow == 4) { if (g_attacker >= 0 && frnd(0, 1) < 0.7f) dmg = 0; } /* 19-12: the mutant and the Ice Planet people
                                                                                     * fight - 3 in 10 of their blows tell */
        else if ((g_attacker >= 0 || peds_npc_src) && frnd(0, 1) > 0.1f) dmg = 0; /* (others - his pirates, the cannon - barely scratch him:
                                                                             * Redbeard has to beat him himself) */
        if (dmg <= 0) return;
        if (pd->hp - dmg > 0) { /* (20-12: a boss is never knocked down by a hit - only the last one) */
            pd->hp -= dmg;
            pd->hero_dmg = g_attacker < 0 && !peds_npc_src;
            if (pd->hero_dmg) pd->hero_foe_t = 25.0f;
            ps->hits++;
            event(ps, PEV_HURT, i, pd->a.pos, pd->a.pos, 0);
            return;
        }
    }
    if (pd->mob && pd->big) { /* 19-12: a dungeon boss / mini boss is not knocked over (the minigun had him tumbling) - a hit
                               * takes at most SHADOW_MAX_HIT (the sword's one stab; a rocket twice that), like the event bosses */
        if (dmg > SHADOW_MAX_HIT * blast_mul) dmg = SHADOW_MAX_HIT * blast_mul;
        if (dmg <= 0) return;
        if (pd->hp - dmg > 0) {
            pd->hp -= dmg;
            pd->hero_dmg = g_attacker < 0 && !peds_npc_src;
            ps->hits++;
            event(ps, PEV_HURT, i, pd->a.pos, pd->a.pos, 0);
            return;
        }
    }
    if (g_attacker >= 0 && g_attacker != i && ps->last_w &&
        ((ice_person(ps, ps->last_w, i) && ice_person(ps, ps->last_w, g_attacker)) ||
         (peds_blacktron(ps, ps->last_w, i) && peds_blacktron(ps, ps->last_w, g_attacker)))) return; /* round 58d: friends never hurt each other */
    /* 20-12: a hit no longer knocks them down to lie a while and get up - only a killing blow, a hard knock (a car, a
     * blast: push 20+), one lying already or riding sends them flying; the rest only stagger (stun_t, below) */
    int fly_now = pd->state == PED_LIE || pd->hp <= 0 || push >= 20.0f || pd->riding;
    if ((pd->state == PED_WALK || pd->state == PED_LIE) && fly_now) {
        knock_flying(pd, dir, push);
        pd->riding = 0; /* (knocked off the car) */
    }
    if (dmg > 0 && pd->frozen_t > 0) { pd->frozen_t = 0; pd->vanish = 1; dmg = 99; } /* the ice block shatters - and him with it */
    if (pd->hp <= 0) return; /* already dying (still flying): only knocked about - no second death, the kill stays whose it was */
    if (dmg > 0 && dmg < 50 && g_attacker >= 0 && !g_flat_dmg) dmg = (int)((f32)dmg * peds_hit_mul(ps, g_attacker) + 0.5f); /* big figs hit harder */
    if (dmg > 0 && dmg < 50 && ps->hp_mul > 1.0f && peds_loyal(ps, i)) { /* the treasures: his pirates are tougher (+10 % each) */
        f32 f = (f32)dmg / ps->hp_mul;
        dmg = (int)f;
        if (frnd(0, 1) < f - (f32)dmg) dmg++;
    }
    int ally_hit = g_attacker >= 0 && peds_loyal(ps, g_attacker) && !g_flat_dmg;
    if (dmg > 0 && dmg < 50 && ((ps->dmg_mul > 1.0f && ((g_attacker < 0 && !peds_npc_src) || ally_hit)) || ally_hit)) {
        /* the treasures: Redbeard and his pirates hit harder (+5 % each); his pirate friends always +10 % (round 49) */
        f32 f = (f32)dmg * MAX(1.0f, ps->dmg_mul) * (ally_hit ? 1.1f : 1.0f);
        dmg = (int)f;
        if (frnd(0, 1) < f - (f32)dmg) dmg++; /* (the fraction as a chance: 2 x 1.2 = 2, one time in five 3) */
    }
    pd->hp -= dmg;
    if (pd->state == PED_WALK) {
        if (pd->hp <= 0) knock_flying(pd, dir, push), pd->riding = 0; /* (the killing blow) */
        else if (!pd->army || dmg > 0) { /* a stagger */
            f32 k = MIN(push, 10.0f) * 0.6f;
            pd->stun_t = 0.3f;
            if (TESTENV("BRW_LOGSTUN")) LOG("stun: ped %d staggers (hp %d, push %.0f)", i, pd->hp, push);
            pd->a.vel = v3(dir.x * k, pd->a.vel.y, dir.z * k);
        }
    }
    ps->hits++;
    pd->hero_dmg = g_attacker < 0 && !peds_npc_src;
    if (pd->hero_dmg && dmg > 0 && !peds_loyal(ps, i)) pd->hero_foe_t = 25.0f; /* his pirate friends join in at once */
    if (pd->hero_dmg && dmg > 0 && (pd->demo || pd->bomber)) /* he went for an activist: his friends go for all the activists around */
        for (int k = 0; k < MAX_PEDS; k++) {
            Ped *o = &ps->p[k];
            if (o->active && o->state == PED_WALK && (o->demo || o->bomber) && dist2(o->a.pos, pd->a.pos) < 200.0f * 200.0f) o->hero_foe_t = 25.0f;
            /* round 66: the march he attacked fights back - molotovs (armed 12) or fists (a brawl) */
            if (o->active && o->state == PED_WALK && o->demo && o->hp > 0 && (o->demo == pd->demo || dist2(o->a.pos, pd->a.pos) < 40.0f * 40.0f)) {
                o->flee_t = 0;
                if (o->block) { /* round 69: the blockade breaks up - they get up; half run, the rest fight back */
                    o->block = 0;
                    o->a.sit = 0;
                    if (k & 1) {
                        o->flee_t = 2.5f;
                        o->demo = 0;
                        continue;
                    }
                }
                if (o->armed) {
                    if (!o->hostile) o->shoot_t = frnd(0.6f, 1.8f);
                    o->hostile = 1;
                    o->chase_t = 0;
                } else if (!o->armed) o->brawl_t = frnd(12.0f, 18.0f);
                if (TESTENV("BRW_LOGDEMO")) LOG("demo: %d fights back (armed %d)", k, o->armed);
            }
        }
    /* 19-12: who started it? Redbeard answering one that went for him, or someone hitting back at whoever hit him
     * first: the police go for the one who STARTED (-1 = Redbeard, -2 = nobody to blame) */
    int culprit = -2;
    if (dmg > 0 && !peds_loyal(ps, i)) {
        if (pd->hero_dmg) culprit = (pd->hero_start_t > 0 || pd->berserk || pd->hostile || pd->brawl_t > 0) ? i : -1; /* (already out for a fight) */
        else if (g_attacker >= 0 && g_attacker != i) {
            const Ped *at = &ps->p[g_attacker];
            culprit = g_attacker;
            if ((at->hit_by == i + 1 && at->hit_by_t > 0) || (peds_loyal(ps, g_attacker) && (pd->hero_start_t > 0 || pd->hostile))) culprit = i;
        }
    }
    if (dmg > 0 && g_attacker >= 0 && g_attacker != i) pd->hit_by = (u8)(g_attacker + 1), pd->hit_by_t = 15.0f;
    if (pd->hero_dmg && dmg > 0) pd->hero_hit_t = 15.0f;
    if (culprit == -1 && pd->hero_dmg && dmg > 0) peds_fac_grudge(ped_fac(ps, ps->last_w, pd)); /* (his disguise is seen through) */
    if (culprit != -2) /* police on the beat who see it step in: after Redbeard (no wanted level - they give up like anyone else), or
                        * after the person who started it */
        for (int k = 0; k < MAX_PEDS; k++) { /* (18-12: MAX_PEDS - the station's officers stand in the post slots) */
            Ped *c = &ps->p[k];
            if (!c->active || !c->pcop || k == culprit || c->state != PED_WALK || dist2(c->a.pos, pd->a.pos) > 45.0f * 45.0f) continue;
            if (culprit == -1) {
                if (!c->hostile) event(ps, PEV_SHOUT, k, c->a.pos, c->a.pos, 0); /* "stop!" */
                c->hostile = 1;
                c->shoot_t = frnd(0.8f, 1.6f);
            } else if (!ps->p[culprit].pcop && !ps->p[culprit].cop) {
                c->foe = culprit + 1;
            }
            if (TESTENV("BRW_LOGFOE")) LOG("police %d (post %d) steps in: %s %d", k, c->post, culprit == -1 ? "after Redbeard" : "after the one who started it, ped", culprit);
        }
    if (pd->hero_dmg && culprit == -1 && pd->post && ps->last_w) { /* robbing a shop: "now I'm calling the guards!" - and they do */
        int role = ps->last_w->posts[pd->post - 1].role;
        int grp = ps->last_w->posts[pd->post - 1].group;
        if ((role == POST_SHOPKEEPER || role == POST_CUSTOMER || role == POST_VENDOR || role == POST_SMITH) && grp != 15)
            ps->call_police = 1; /* (not the space people; the street sellers too) */
    }
    if (pd->bomber) {
        if (pd->hp <= 0) { /* shot / run over: the belt goes off where he falls */
            pd->bomber = 0;
            pd->sign = 0;
            event(ps, PEV_BOOM, i, pd->a.pos, pd->a.pos, 0);
        } else if (pd->bomber == 1 && pd->hero_dmg) { /* only Redbeard HIMSELF sets him off (a pirate friend's shot doesn't) */
            pd->bomber = 2;
            pd->bomb_t = 0;
            pd->shout_t = 0.3f;
            pd->sign = 0; /* drops the sign and runs */
        }
    }
    if (pd->hp <= 0) { /* dead: the weapon and the purse fall out right away (also off walls / into the sea) */
        Actor *a = &pd->a;
        if (pd->demo_gid) { /* the last one of a whole demonstration: HURRA */
            int g = pd->demo_gid - 1;
            pd->demo_gid = 0;
            if (--ps->dg[g].left <= 0 && ps->dg[g].ok) event(ps, PEV_HURRA, i, a->pos, a->pos, pd->hero_dmg ? 2 : -2); /* (-2: not by Redbeard himself) */
        }
        if (pd->post && ps->last_w) {
            post_gone(ps, pd->post); /* back only after 5 min away from the base (sellers: 2 min) */
            ps->kill_grp[ps->last_w->posts[pd->post - 1].group & 63]++;
        }
        if (pd->armed) { /* pistol, bow, sword, laser or chainsaw: Redbeard can pick it up. (Review 11-12: the minigun (ultra) and the
                          * designed soldiers' bazooka..freeze (armed 5, 7-11) dropped the wrong pickup - the slime pistol, the chainsaw -
                          * or nothing meaningful: now they drop nothing) */
            int dh = pd->hothead ? 16 + pd->armed /* (the gun he bought, whichever it is) */ : pd->armed <= 4 ? pd->armed : pd->armed == 6 ? 7 : 0;
            if (dh) event(ps, PEV_DROP, i, a->pos, v3_add(a->pos, v3(cosf(a->yaw) * 2.5f, 0, -sinf(a->yaw) * 2.5f)), dh);
            pd->armed = 0;
        }
        if (pd->rich && (pd->shadow || pd->goblin)) { /* Shadow Redbeard: a ring of single coins round him */
            for (int k = 0; k < pd->rich; k++) {
                f32 an = a->yaw + (f32)k * 6.2831853f / (f32)pd->rich, r = 2.6f + (f32)(k & 1) * 1.6f;
                event(ps, PEV_COIN, i, a->pos, v3_add(a->pos, v3(cosf(an) * r, 0, -sinf(an) * r)), 1);
            }
            pd->rich = 0;
        } else if (pd->rich) {
            event(ps, PEV_COIN, i, a->pos, v3_add(a->pos, v3(-cosf(a->yaw) * 2.2f, 0, sinf(a->yaw) * 2.2f)), pd->rich);
            pd->rich = 0;
        }
        if (pd->big == 1 && (rnd() & 1)) /* a big fig: half of them drop one of the rare guns (5 slime pistol, 6 freeze gun) */
            event(ps, PEV_DROP, i, a->pos, v3_add(a->pos, v3(sinf(a->yaw) * 2.6f, 0, cosf(a->yaw) * 2.6f)), (rnd() & 1) ? 5 : 6);
    } else if (pd->rich && pd->post && ps->last_w && ps->last_w->posts[pd->post - 1].role == POST_SHOPKEEPER) { /* robbery: the till */
        Actor *a = &pd->a;
        event(ps, PEV_COIN, i, a->pos, v3_add(a->pos, v3(-cosf(a->yaw) * 2.2f, 0, sinf(a->yaw) * 2.2f)), pd->rich);
        pd->rich = 0;
    }
    if (TESTENV("BRW_LOGHURT"))
        LOG("hurt ped %d (post %d squad %d merc %d bt %d) by %d%s at %.0f %.0f", i, pd->post, pd->squad, pd->merc, ps->last_w ? peds_blacktron(ps, ps->last_w, i) : -1, g_attacker,
            g_attacker >= 0 ? (ps->p[g_attacker].berserk ? " berserk" : ps->p[g_attacker].raider >= 3 ? " blacktron" : ps->p[g_attacker].post ? " post" : "") : "", pd->a.pos.x, pd->a.pos.z);
    if (g_attacker >= 0 && g_attacker != i) { /* hit by another pedestrian: settle it with him */
        pd->foe = g_attacker + 1;
        if (!pd->pcop) pd->hostile = pd->armed != 0; /* (18-12: not the police - hit in a fight with someone else they stayed
                                                      * 'hostile' when it was over and went for Redbeard, who had done nothing) */
        if (!pd->armed && pd->hp > 0 && !pd->post && !peds_loyal(ps, i)) { /* unarmed: runs from him */
            if (pd->flee_t <= 0) event(ps, PEV_FLEE, i, pd->a.pos, pd->a.pos, 0);
            pd->flee_t = frnd(4, 6);
            pd->a.sit = 0;
        }
        event(ps, pd->hp > 0 ? PEV_HURT : PEV_DIE, i, pd->a.pos, pd->a.pos, 0);
        return;
    }
    if (peds_loyal(ps, i)) { /* Redbeard's own pirates never turn on him */
        event(ps, pd->hp > 0 ? PEV_HURT : PEV_DIE, i, pd->a.pos, pd->a.pos, 0);
        return;
    }
    if (ps->last_w && ice_person(ps, ps->last_w, i)) { /* round 58d: the Ice Planet people never turn on Redbeard - they run */
        pd->hostile = 0;
        if (pd->hp > 0) {
            if (pd->flee_t <= 0) event(ps, PEV_FLEE, i, pd->a.pos, pd->a.pos, 0);
            pd->flee_t = frnd(4, 6);
        }
        event(ps, pd->hp > 0 ? PEV_HURT : PEV_DIE, i, pd->a.pos, pd->a.pos, 0);
        return;
    }
    if (pd->post && ps->last_w) { /* a gang member or a shopkeeper: the whole group turns on Redbeard */
        int g = ps->last_w->posts[pd->post - 1].group & 63;
        if (g == 15) pd->hostile = 1; /* the space people: only the one who was attacked answers back */
        else ps->angry[g] = 90.0f;
    }
    if (pd->hp > 0) {
        int fights = pd->armed && (pd->post || pd->squad || pd->brawl_t > 0 || pd->berserk || pd->hostile || (rnd() % 5) == 0);
        if (!fights && !pd->post) pd->hostile = 0;
        if (fights) {
            pd->hostile = 1; /* shoots back once back on its feet */
            pd->shoot_t = frnd(0.4f, 0.9f);
        } else if (pd->brawl_t <= 0 && (!pd->post || ps->last_w->posts[pd->post - 1].role == POST_SEAT)) {
            if (pd->flee_t <= 0) event(ps, PEV_FLEE, i, pd->a.pos, pd->a.pos, 0); /* aaah! */
            pd->flee_t = frnd(6, 9); /* most ordinary people just run (80 %) */
            pd->a.sit = 0;
        }
    }
    event(ps, pd->hp > 0 ? PEV_HURT : PEV_DIE, i, pd->a.pos, pd->a.pos, 0);
}

/* a random ordinary street person (round 47): never a figure that belongs to a gang or a faction - Basil's walking figure
 * (circuit3) and drivers on legs that ARE someone (bb Basil, bj pirate captain, bk/rh/rk knights, pm/sb desert villains,
 * ad/ap/cc/nh space people) only appear with their own group, so a group always looks like itself */
static int street_kind_ok(int k) {
    static const char *faction[] = {"bb", "bj", "bk", "rk", "pm", "sb", "ad", "ap", "cc", "nh"}; /* (round 47b: rh = Robin Hood walks the streets) */
    if (!strcmp(g_kdrv[k], "rh")) return 1;
    int v = g_kvoice[k], bad = v == VG_BAS || v == VG_PIR || v == VG_RID || v == VG_KNG || v == VG_RUM; /* (circuit3 = VG_BAS) */
    for (int f = 0; f < (int)(sizeof faction / sizeof faction[0]); f++)
        if (!strcmp(g_kdrv[k], faction[f])) bad = 1;
    return !bad;
}
static int street_kind(const Peds *ps) {
    int ok[MAX_PED_KINDS], n = 0;
    for (int k = 0; k < ps->nstreet_kinds && k < MAX_PED_KINDS; k++)
        if (street_kind_ok(k)) ok[n++] = k;
    return n ? ok[rnd() % (u32)n] : (int)(rnd() % (u32)ps->nstreet_kinds);
}

/* which group a loaded figure belongs to (BRW_GROUPSHEET: one picture per figure, a folder per group) */
const char *peds_kind_group(const Peds *ps, int k) {
    (void)ps;
    const char *d = g_kdrv[k];
    if (k == g_cop || k == g_cop2) return "police";
    if (k == g_skel) return "skeleton+citizens+street_people+dungeon_mobs";
    if (k == g_paed) return "nursery";
    if (k == g_noob) return "noob";
    if (g_bch0 >= 0 && (k == g_bch0 || k == g_bch0 + 1)) return "beach";
    if (k == g_mut || k == g_gob) return "event_bosses"; /* (19-12: the Blacktron mutant) */
    if (k == g_gunn) return "ben_gunn"; /* (16-12) */
    if (k == g_skuddi) return "skuddi_ad"; /* (round 69e: Skuddi's LEGO on the volcano's perch) */
    if (!strcmp(d, "cc") || (g_ice0 >= 0 && k >= g_ice0 && k < g_ice0 + g_nice)) return "space_people_ice_planet";
    if (k == g_hatfig) return "new_figures_no_group";
    if (g_btr0 >= 0 && k >= g_btr0 && k < g_btr0 + g_nbtr) return "blacktron";
    if (g_spc0 >= 0 && k >= g_spc0 && k < g_spc0 + g_nspc) return "space_people";
    if (!strcmp(d, "rh")) return "robin_hood+street_people";
    if (!strcmp(d, "gm")) return "space_people+street_people"; /* (Gypsy Moth: in the space base, and on the street) */
    if (g_adm0 >= 0 && k >= g_adm0 && k < g_adm0 + g_nadm) return "admirals";
    if (g_isl0 >= 0 && k >= g_isl0 && k < g_isl0 + g_nisl) return "islanders";
    if (g_oct0 >= 0 && k >= g_oct0 && k < g_oct0 + g_noct) return "octan_shops";
    if (g_kni0 >= 0 && k >= g_kni0 && k < g_kni0 + g_nkni) return k == g_kni0 ? "knights_king" : "knights";
    if (g_pir0 >= 0 && k >= g_pir0 && k < g_pir0 + g_npir) return k == g_pir0 + g_npir - 1 ? "pirates+pirate_captain_seller" : "pirates";
    if (g_bas0 >= 0 && k >= g_bas0 && k < g_bas0 + g_nbas) return "basil_gang";
    if (g_cit0 >= 0 && k >= g_cit0 && k < g_cit0 + g_ncit) return "citizens";
    if (g_act0 >= 0 && k >= g_act0 && k < g_act0 + g_nact) return "activists";
    if (!strcmp(d, "ad") || !strcmp(d, "ap") || !strcmp(d, "cc") || !strcmp(d, "nh")) return "space_people";
    if (!strcmp(d, "pm") || !strcmp(d, "sb") || !strcmp(d, "vb")) return "street_and_desert_people+dungeon_mobs"; /* (19-12: the desert villains
        * are street folk now; pm, sb, vb (+ the skeleton) are also the dungeon's mobs - dungeon.c) */
    if (!strcmp(d, "jt") || !strcmp(d, "gs")) return "street_and_desert_people";
    if (k < ps->nstreet_kinds && street_kind_ok(k)) return "street_people";
    return "drivers_only_seen_leaving_cars";
}
const char *peds_kind_label(const Peds *ps, int k) { (void)ps; return g_klabel[k][0] ? g_klabel[k] : "figure"; }

/* the figure of a racer (the driver of a car): same prefix, else any street figure */
static int kind_of_driver(const Peds *ps, const char *drv) {
    if (drv && !strcmp(drv, "cr")) drv = "bj"; /* Redbeard's racer driven by a pirate */
    for (int k = 0; drv && drv[0] && k < ps->nkinds; k++)
        if (!strcmp(g_kdrv[k], drv)) return k;
    return street_kind(ps);
}

void peds_eject(Peds *ps, Vec3 p, Vec3 dir, const char *driver) {
    if (!ps->nkinds) return;
    int slot = 0;
    f32 far = -1;
    for (int i = 0; i < MAX_STREET; i++) { /* a free slot, else the one furthest away */
        if (!ps->p[i].active) { slot = i; break; }
        if (ps->p[i].shadow) continue;
        f32 d = dist2(ps->p[i].a.pos, p);
        if (d > far) { far = d; slot = i; }
    }
    Ped *pd = &ps->p[slot];
    reset_ped(pd, &ps->kind[kind_of_driver(ps, driver)]);
    pd->a.pos = v3_add(p, v3(0, 2.0f, 0));
    pd->a.yaw = atan2f(-dir.z, dir.x);
    pd->a.on_ground = 0;
    pd->flee_t = frnd(6, 9);
    pd->state = PED_FLY;
    pd->vel = v3(dir.x * 14.0f, 11.0f, dir.z * 14.0f);
    pd->roll_v = frnd(6, 9);
    pd->pace = 0.5f;
    event(ps, PEV_HURT, slot, pd->a.pos, pd->a.pos, 0);
}

/* 21-12: the nearest demonstration that marches together and calmly (the leader and at least one more walking, nobody running
 * away or fighting; not a blockade) - their song (builds.c) plays from the leader */
int peds_demo_march(const Peds *ps, Vec3 me, Vec3 *at) {
    f32 bd = 1e18f;
    int found = 0;
    for (int i = 0; i < MAX_STREET; i++) {
        const Ped *ld = &ps->p[i];
        if (!ld->active || ld->demo != i + 1 || ld->block) continue;
        int calm = 0, wild = 0;
        for (int k = 0; k < MAX_STREET; k++) {
            const Ped *o = &ps->p[k];
            if (!o->active || o->demo != i + 1 || o->state == PED_DEAD) continue;
            if (o->state != PED_WALK || o->flee_t > 0 || o->hostile || o->brawl_t > 0) wild++;
            else calm++;
        }
        if (wild || calm < 2) continue;
        f32 d = dist2(ld->a.pos, me);
        if (d < bd) bd = d, *at = ld->a.pos, found = 1;
    }
    return found;
}

void peds_alarm(Peds *ps, Vec3 p, f32 radius) {
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped *pd = &ps->p[i];
        if (!pd->active || pd->state == PED_DEAD || dist2(pd->a.pos, p) > radius * radius || peds_loyal(ps, i)) continue;
        if (pd->armed) { /* only gangs answer a fight nearby: shop people only fight when their own shop is attacked */
            if (!pd->hostile && pd->post && ps->last_w && ps->last_w->posts[pd->post - 1].role == POST_GANG) {
                pd->hostile = 1;
                pd->shoot_t = frnd(0.8f, 1.6f);
            }
        } else if (pd->flee_t <= 0 && !pd->post) {
            pd->flee_t = frnd(5, 8);
            event(ps, PEV_FLEE, i, pd->a.pos, pd->a.pos, 0);
        }
    }
}

void peds_taunted(Peds *ps, Vec3 hero, f32 radius) {
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped *pd = &ps->p[i];
        if (!pd->active || pd->state != PED_WALK || dist2(pd->a.pos, hero) > radius * radius) continue;
        if (pd->bomber) { /* provoked: here he comes */
            if (pd->bomber == 1) {
                pd->bomber = 2;
                pd->bomb_t = 0;
                pd->shout_t = 0.3f;
                pd->sign = 0;
            }
            continue;
        }
        if (pd->post && ps->last_w) { /* a gang or a shop does not take it lightly */
            if (pd->armed && !peds_loyal(ps, i)) ps->angry[ps->last_w->posts[pd->post - 1].group & 63] = 40.0f;
            continue;
        }
        if (peds_loyal(ps, i) || pd->cop || pd->frozen_t > 0) continue; /* (his own pirates, the police, ice blocks) */
        if (rnd() & 1) { /* "what did you say?!" */
            pd->armed = attack_weapon(); /* a pistol or a knife */
            pd->hostile = 1;
            pd->shoot_t = frnd(0.6f, 1.4f);
            pd->flee_t = 0;
        } else { /* taunt back: arms up, shout */
            pd->taunt_t = frnd(1.2f, 2.0f);
            pd->wait = frnd(0.1f, 0.6f);
            pd->shout_t = 0;
        }
    }
}

int peds_mercs(const Peds *ps) { /* (the ultra soldier does not count: he is bought on his own) */
    int n = 0;
    for (int i = 0; i < MAX_STREET; i++) n += ps->p[i].active && ps->p[i].merc && ps->p[i].big != 2 && !ps->p[i].icemerc && !ps->p[i].custom && !ps->p[i].gunn && !ps->p[i].dhelp && ps->p[i].state != PED_DEAD;
    return n;
}

int peds_hire_gunn(Peds *ps, int from) {
    if (ps->gunn_hired || from < 0 || g_gunn < 0) return -1;
    Ped *src = &ps->p[from];
    Vec3 at = src->a.pos;
    f32 yaw = src->a.yaw;
    int slot = -1;
    f32 far = -1;
    for (int i = 0; i < MAX_STREET; i++) { /* a free street slot, else the street pedestrian furthest away */
        Ped *pd = &ps->p[i];
        if (!pd->active) { slot = i; break; }
        if (pd->shadow || pd->goblin || pd->zombie || pd->army || pd->mob || pd->guide || pd->nursery || pd->merc || pd->post || pd->racebomb) continue;
        f32 d = dist2(pd->a.pos, at);
        if (d > far) { far = d; slot = i; }
    }
    if (slot < 0) return -1;
    if (src->post) ps->post_ped[src->post - 1] = 0;
    src->active = 0; /* (the one on the island goes; the soldier stands where he stood) */
    Ped *pd = &ps->p[slot];
    reset_ped(pd, &ps->kind[g_gunn]);
    pd->active = 1;
    pd->a.pos = at, pd->a.yaw = yaw;
    pd->merc = 1, pd->gunn = 1;
    pd->armed = 0;
    pd->hp = GUNN_HP;
    pd->pace = 0.6f;
    ps->gunn_hired = slot + 1;
    return slot;
}

int peds_hire(Peds *ps, const World *w, Vec3 hero) {
    (void)w;
    if (peds_mercs(ps) >= MERC_MAX || !g_npir) return 0; /* (round 62: 2 at a time) */
    int slot = -1;
    f32 far = -1;
    for (int i = 0; i < MAX_STREET; i++) { /* a free slot, else the street pedestrian furthest away */
        Ped *pd = &ps->p[i];
        if (!pd->active) { slot = i; break; }
        if (pd->shadow || pd->goblin || pd->zombie || pd->army || pd->mob || pd->guide || pd->nursery || pd->merc || pd->post) continue;
        f32 d = dist2(pd->a.pos, hero);
        if (d > far) { far = d; slot = i; }
    }
    if (slot < 0) return 0;
    Ped *pd = &ps->p[slot];
    reset_ped(pd, &ps->kind[pirate_kind(ps)]);
    pd->a.pos = v3_add(hero, v3(frnd(-4, 4), 0.5f, frnd(-4, 4)));
    pd->merc = 1;
    pd->armed = 1;
    pd->hp = 8; /* tougher than ordinary people */
    pd->pace = 0.6f;
    return 1;
}

/* round 58g: an Ice Planet soldier (the cc driver on legs, figure groups ID 12) with the chainsaw, bought in the dome -
 * one at a time (a new one once he is dead) */
int peds_hire_ice(Peds *ps, Vec3 hero) {
    int k = kind_of_driver(ps, "cc");
    if (k < 0) return 0;
    for (int i = 0; i < MAX_STREET; i++)
        if (ps->p[i].active && ps->p[i].icemerc && ps->p[i].state != PED_DEAD) return 0;
    int slot = -1;
    f32 far = -1;
    for (int i = 0; i < MAX_STREET; i++) {
        Ped *pd = &ps->p[i];
        if (!pd->active) { slot = i; break; }
        if (pd->shadow || pd->goblin || pd->zombie || pd->army || pd->mob || pd->guide || pd->nursery || pd->merc || pd->post) continue;
        f32 d = dist2(pd->a.pos, hero);
        if (d > far) { far = d; slot = i; }
    }
    if (slot < 0) return 0;
    Ped *pd = &ps->p[slot];
    reset_ped(pd, &ps->kind[k]);
    pd->a.pos = v3_add(hero, v3(frnd(-4, 4), 0.5f, frnd(-4, 4)));
    pd->merc = 1;
    pd->icemerc = 1;
    pd->armed = 6; /* the chainsaw */
    pd->hp = 8;
    pd->pace = 0.6f;
    return slot + 1;
}

/* the ultra soldier (round 47, the pirate merchant, ULTRA_PRICE): a huge pirate (big fig size) with a minigun - fires a stream
 * of bullets at whoever is after Redbeard, 4x a soldier's health; only one at a time (a new one once he is dead) */
int peds_hire_ultra(Peds *ps, Vec3 hero) {
    if (!g_npir) return 0;
    for (int i = 0; i < MAX_STREET; i++)
        if (ps->p[i].active && ps->p[i].big == 2 && ps->p[i].state != PED_DEAD) return 0;
    int slot = -1;
    f32 far = -1;
    for (int i = 0; i < MAX_STREET; i++) {
        Ped *pd = &ps->p[i];
        if (!pd->active) { slot = i; break; }
        if (pd->shadow || pd->goblin || pd->zombie || pd->army || pd->mob || pd->guide || pd->nursery || pd->merc || pd->post) continue;
        f32 d = dist2(pd->a.pos, hero);
        if (d > far) { far = d; slot = i; }
    }
    if (slot < 0) return 0;
    Ped *pd = &ps->p[slot];
    reset_ped(pd, &ps->kind[pirate_kind(ps)]);
    pd->a.pos = v3_add(hero, v3(frnd(-5, 5), 0.5f, frnd(-5, 5)));
    pd->merc = 1;
    pd->armed = 5; /* 5 = minigun (drawn by combat.c, fires fast in fight()) */
    make_big(pd, 2);
    pd->hp = 32; /* 4x an ordinary soldier (8) */
    pd->pace = 0.6f;
    return 1;
}

/* ---- round 62: Redbeard's own soldiers, designed at the barracks (designer.c draws the menu) --------------------------------
 * rr1 (Rocket Racer's figure) like the townsfolk: hat row = nothing / hair or a helmet over our head / a racer's own head with
 * its hat (then the face row does nothing), face = a partdb face on our head, body = a partdb chest or one of our printed
 * ones, legs = partdb legs, weapon = any of Redbeard's. Each figure lives in its own small arena that is reset when the slot
 * is built again - the preview has one, the soldiers CUSTOM_SLOTS (a dead soldier's figure stays until the corpse is gone). */
#define CUSTOM_SLOTS 6 /* (CUSTOM_MAX + 2 for corpses) */
/* the people who bought clothes (peds_dress) have slots after the soldiers' */
#if defined(__3DS__) && !defined(BRW_N3DS)
#define DRESS_SLOTS 2
#else
#define DRESS_SLOTS 6
#endif
#define DRESS_MEM (28 * 1024) /* (a racer head + hat; never the mutant's body) */
#define FIG_SLOTS (1 + CUSTOM_SLOTS + DRESS_SLOTS)
#define DES_MEM (48 * 1024) /* (a racer head + hat: ~18.7 KB; 19-12: + the mutant's body copy ~19 KB) */
static Actor g_rr1base, *g_des;      /* the plain rr1 figure; g_des[0] = the preview, 1.. = the soldiers */
static Arena g_des_ar[FIG_SLOTS];
static int g_des_ok;
static const char *g_des_root;
static Model *g_des_visor;
static u8 g_prev_sel[DES_ROWS], g_prev_ok;
static const struct { const char *tex, *name; } k_des_hair[] = {
    {"gh_hair", "BROWN HAIR"}, {"gh_hair2", "BLACK HAIR"}, {"gh_hair1", "WHITE HAIR"}, {"mh_hair", "SHORT BLACK HAIR"},
    {"mh_hair1", "SHORT WHITE HAIR"}, {"mh_hair2", "SHORT BROWN HAIR"}, {"il_hair", "ISLANDER HAIR"}, {"ch_hat", "COWBOY HAT"},
    {"mj_hat", "WIZARD HAT"}, {"mm_hat", "MECHANIC'S CAP"}, {"bk_hat", "BLACK KNIGHT HELMET"}, {"helmet01", "HELMET 1"},
    {"helmet02", "HELMET 2"}, {"helmet03", "HELMET 3"}, {"helmetvv", "VOLTAGE HELMET"}, {"helmetrr", "RACING HELMET"}, {"helmet2", "BLACKTRON HELMET"},
    {"#knit", "BLUE BEANIE"}}; /* (#knit, 19-12: Ben Gunn's blue knit cap - des_hair_tex; 24-12: the rest are the driver builder's own
    * parts - actor_part_hat - rr1's helmet in the part's texture only if a part is missing) */
#define NDES_HAIR ((int)(sizeof k_des_hair / sizeof *k_des_hair))
/* round 69: caps (actor_cap_model) - first in the hat lists, red first (the default colour) */
static const struct { u32 rgb; const char *name; } k_des_cap[] = {
    {0xC81E1E, "RED CAP"}, {0x1E50B8, "BLUE CAP"}, {0x2A8A3A, "GREEN CAP"}, {0xF2CD37, "YELLOW CAP"}, {0x222226, "BLACK CAP"},
    {0xF0F0EC, "WHITE CAP"}, {CAP_DANNEBROG, "DANISH FLAG CAP"}, {CAP_HEADSET, "HEADSET"}, {CAP_MUTANT, "MUTANT MOHAWK"}, {CAP_CAMO, "SOLDIER'S CAP"}};
    /* (19-12: Radio Bricks' headset, the Blacktron mutant's mohawk + breathing mask - head space, as the caps) */ /* (17-12: Skuddi's red cap with the Danish flag) */
#define NCAP ((int)(sizeof k_des_cap / sizeof *k_des_cap))
static Model *g_cap[NCAP];
static const struct { const char *pre, *name; } k_des_drv[] = {
    {"gb", "THE ADMIRAL"}, {"al", "THE OFFICER"}, {"bj", "THE CAPTAIN"}, {"cr", "REDBEARD"}, {"bk", "BLACK KNIGHT"}, {"rk", "THE KING"},
    {"rh", "ROBIN HOOD"}, {"kk", "KING KAHUKA"}, {"tc", "THE CHIEF"}, {"il", "THE ISLANDER"}, {"pm", "THE PHARAOH"}, {"ww", "THE WITCH"},
    {"sb", "SAM SINISTER"}, {"jt", "JOHNNY THUNDER"}, {"gs", "PIPPIN REED"}, {"vb", "DR. KILROY"}, {"bb", "BASIL"}, {"gm", "GYPSY MOTH"},
    {"ad", "THE ALIEN"}, {"ap", "THE ASTRONAUT"}, {"nh", "THE SPACE PILOT"}, {"cc", "THE ICE MAN"}, {"rr", "ROCKET RACER"}, {"vv", "VERONICA"}};
#define NDES_DRV ((int)(sizeof k_des_drv / sizeof *k_des_drv))
static const struct { const char *pre, *name; } k_des_face[] = {
    {"lh", "SMILE"}, {"lg", "HAPPY"}, {"lm", "BEARD"}, {"ls", "STUBBLE"}, {"wc", "GLASSES"}, {"cr", "REDBEARD"}, {"bj", "THE CAPTAIN"},
    {"gb", "THE GOVERNOR"}, {"al", "THE OFFICER"}, {"jt", "JOHNNY THUNDER"}, {"gs", "PIPPIN REED"}, {"vb", "DR. KILROY"}, {"bb", "BASIL"},
    {"bk", "BLACK KNIGHT"}, {"rk", "THE KING"}, {"rh", "ROBIN HOOD"}, {"kk", "KING KAHUKA"}, {"tc", "THE CHIEF"}, {"il", "THE ISLANDER"},
    {"pm", "THE PHARAOH"}, {"ww", "THE WITCH"}, {"sb", "SAM SINISTER"}, {"gm", "GYPSY MOTH"}, {"ad", "ALIEN"}, {"ap", "ASTRONAUT"},
    {"nh", "SPACE PILOT"}, {"cc", "ICE MAN"}, {"rr", "ROCKET RACER"}, {"vv", "VERONICA"}, {"sk", "SKELETON"},
    {"#hd", "BLACKTRON"}, {"#bg", "BEN GUNN"}, {"#by", "BABY"}, {"#mu", "MUTANT"}, {"#go", "GOLD GOBLIN"}, {"#zo", "ZOMBIE"}, {"#dp", "NOOB"}}; /* (#: our drawn faces - des_face_tex; 19-12) */
#define NDES_FACE ((int)(sizeof k_des_face / sizeof *k_des_face))
static const struct { const char *pre, *name; } k_des_chest[] = {
    {"bj", "PIRATE CAPTAIN"}, {"cr", "REDBEARD"}, {"rh", "LEATHER JACKET"}, {"sb", "BLACK AND RED"}, {"al", "RED COAT"}, {"gb", "GOVERNOR"},
    {"bk", "BLACK KNIGHT"}, {"rk", "THE KING"}, {"kk", "KING KAHUKA"}, {"tc", "CHIEF"}, {"il", "ISLANDER"}, {"pm", "PHARAOH"}, {"ww", "WITCH"},
    {"jt", "JOHNNY THUNDER"}, {"gs", "PIPPIN REED"}, {"vb", "DR. KILROY"}, {"bb", "BASIL"}, {"gm", "GYPSY MOTH"}, {"ad", "ALIEN"},
    {"ap", "ASTRONAUT"}, {"nh", "SPACE PILOT"}, {"cc", "ICE PLANET"}, {"rr", "ROCKET RACER"}, {"vv", "VERONICA"}, {"in", "OCTAN 1"},
    {"mm", "OCTAN 2"}, {"tu", "OCTAN 3"}, {"eo", "SWEATER 1"}, {"mj", "SWEATER 2"}, {"sk", "SKELETON"}}; /* (sk: skeleton_texes - 18-12) */
#define NDES_CHEST ((int)(sizeof k_des_chest / sizeof *k_des_chest))
static const struct { u32 rgb; int print; const char *name; } k_des_print[] = {
    {0xC81E1E, BODY_PLAIN, "RED SHIRT"}, {0x1E50B8, BODY_PLAIN, "BLUE SHIRT"}, {0x2A8A3A, BODY_PLAIN, "GREEN SHIRT"},
    {0x222226, BODY_PLAIN, "BLACK SHIRT"}, {0xF0F0EC, BODY_PLAIN, "WHITE SHIRT"}, {0xF7D117, BODY_PLAIN, "YELLOW SHIRT"},
    {0xF57C14, BODY_PLAIN, "ORANGE SHIRT"}, {0x58B4F0, BODY_PLAIN, "LIGHT BLUE SHIRT"}, {0x7A2FA8, BODY_PLAIN, "PURPLE SHIRT"},
    {0xF478B4, BODY_PLAIN, "PINK SHIRT"}, {0x8CD028, BODY_PLAIN, "LIME SHIRT"}, {0x6E4020, BODY_PLAIN, "BROWN SHIRT"},
    {0x8A8E94, BODY_PLAIN, "GREY SHIRT"}, {0x222226, BODY_FIST, "FIST@shirt"},
    {0xF0F0EC, BODY_RAINBOW, "RAINBOW"}, {0x1E50B8, BODY_IMPERIAL, "IMPERIAL"}, {0xC81E1E, BODY_STAR, "STAR"},
    {0, BODY_BLACKTRON, "BLACKTRON"}, {0xF4F4F4, BODY_CROSS, "AMBULANCE"}, {0, BODY_BLACKTRON_MUT, "MUTANT"}, {0, BODY_ZOMBIE, "ZOMBIE"}, {0, BODY_CAMO, "SOLDIER"},
    {NOOB_SHIRT, BODY_PLAIN, "NOOB"}}; /* (19-12; MUTANT: + the
    * green arm side and the 2nd arm - actor_mutant_model) */
#define NDES_PRINT ((int)(sizeof k_des_print / sizeof *k_des_print))
static const struct { const char *tex, *name; } k_des_legs[] = {
    {"leg_blck", "BLACK@legs"}, {"leg_blue", "BLUE"}, {"leg_red", "RED@legs"}, {"leg_wht", "WHITE@legs"}, {"leg_grn", "GREEN@legs"}, {"leg_brwn", "BROWN"},
    {"leg_dkgr", "DARK GREEN"}, {"leg_ltgr", "LIGHT GREY"},
    {"#f7d117", "YELLOW@legs"}, {"#f57c14", "ORANGE@legs"}, {"#58b4f0", "LIGHT BLUE@legs"}, {"#7a2fa8", "PURPLE@legs"}, {"#f478b4", "PINK@legs"},
    {"#8cd028", "LIME@legs"}, /* (#rrggbb: one plain colour) */
    {"leg_dgbl", "GREY AND BLUE"}, {"leg_dgbk", "GREY AND BLACK"}, {"leg_bkbl", "BLACK AND BLUE"},
    {"leg_bkrd", "BLACK AND RED"}, {"leg_peg", "PEG LEG"}, {"ad_leg", "ALIEN"}, {"ap_leg", "ASTRONAUT"}, {"kk_leg", "KING KAHUKA"},
    {"pm_legs", "PHARAOH"}, {"rr_leg", "ROCKET RACER"}, {"tc_leg", "CHIEF"}, {"vv_leg", "VERONICA"}, {NULL, "WHITE, BLACK HIPS"}, {"skel", "SKELETON"},
    {"#mut", "MUTANT"}, {"#army", "SOLDIER"}, {"#5c32a0", "NOOB"}}; /* (skel: skeleton_texes; #mut, 19-12: white, black hips, one leg green - actor_mutant_model) */
#define NDES_LEGS ((int)(sizeof k_des_legs / sizeof *k_des_legs))
/* the weapons in the menu -> Ped.armed (7.. round 62: the special guns, only Redbeard's own soldiers carry them) */
static const struct { int armed; const char *name; } k_des_wpn[] = {
    {0, "[FIST] FISTS"}, {3, "[SWORD] SWORD"}, {6, "[SAW] CHAINSAW"}, {1, "[PISTOL] PISTOL"}, {2, "[BOW] BOW"}, {4, "[LASER] LASER"},
    {5, "[MINIGUN] MINIGUN"}, {7, "[BAZOOKA] BAZOOKA"}, {8, "[FIRE] FLAMETHROWER"}, {9, "[MUSKET] PIRATE MUSKET"}, {10, "[SLIME] SLIME GUN"},
    {11, "[ICE] FREEZE GUN"}};
#define NDES_WPN ((int)(sizeof k_des_wpn / sizeof *k_des_wpn))
static const char *k_des_mod[MOD_COUNT] = {"[X] NONE", "[FACE] SMALL HEAD", "[UP] GIANT", "[BOLT] FAST", "[DOWN] MINI", "[BURGER] FAT"};
/* 19-12: our own drawn faces in the face row ("#..": on the plain head, then these textures) */
static const char *des_face_pre(int f) { const char *p = k_des_face[f % NDES_FACE].pre; return p[0] == '#' ? "lh" : p; }
static void des_face_tex(Actor *k, int f) {
    const char *p = k_des_face[f % NDES_FACE].pre;
    if (p[0] != '#') return;
    for (int b = 0; b < 2; b++)
        k->head_tex[b] = p[1] == 'h' ? peds_hard_face(b) : p[1] == 'm' ? peds_mutant_face(b) : p[1] == 'g' ? peds_goblin_face(b) : p[1] == 'z' ? peds_zombie_face(b) : p[1] == 'd' ? peds_derp_face(b) : p[2] == 'g' ? peds_beard_face(b) : peds_baby_face(b);
}
static u32 des_knit_tex(void) { /* Ben Gunn's blue knit cap (as his figure's) */
    static u32 t;
    if (!t) {
        static u8 c[4 * 4 * 4];
        for (int i = 0; i < 16; i++) c[i * 4] = 0x4a, c[i * 4 + 1] = 0x7f, c[i * 4 + 2] = 0xd4, c[i * 4 + 3] = 255;
        t = r_texture_create_rgba(4, 4, c);
    }
    return t;
}
static u32 des_legs_tex(int l) { /* the trousers that are not a file: a plain colour, or white with black hips */
    static u32 t[NDES_LEGS];
    const char *s = k_des_legs[l].tex;
    if (s && !strcmp(s, "#army")) return peds_legs_camo();
    if (!s || s[0] != '#' || s[1] == 'm') return peds_legs_white_black();
    if (!t[l]) {
        u32 c = (u32)strtoul(s + 1, NULL, 16);
        t[l] = plain_tex(c);
    }
    return t[l];
}
static int des_mutant_parts(int body, int legs) { /* which of the mutant's model parts (actor_mutant_model) a design wants */
    int b = body % (NDES_CHEST + NDES_PRINT), l = legs % NDES_LEGS;
    return (b >= NDES_CHEST && k_des_print[b - NDES_CHEST].print == BODY_BLACKTRON_MUT ? 1 : 0) | (k_des_legs[l].tex && !strcmp(k_des_legs[l].tex, "#mut") ? 2 : 0);
}

static int des_camo_parts(int body, int legs) { /* ... and which are camouflage: all the way round (actor_print_all) */
    int b = body % (NDES_CHEST + NDES_PRINT);
    const char *l = k_des_legs[legs % NDES_LEGS].tex;
    return (b >= NDES_CHEST && k_des_print[b - NDES_CHEST].print == BODY_CAMO ? 1 : 0) | (l && !strcmp(l, "#army") ? 2 : 0);
}

/* ---- disguises: Redbeard in a gang's own clothes (hat, top and trousers all of its kind - mixed as he likes, the face does not
 * matter) is taken for one of them: they leave him alone until he hurts one of them (PAL_GRUDGE s) ---- */
#define PAL_GRUDGE 60.0f
static u32 g_hero_as;             /* bits 1 << FAC_*: who takes him for one of their own right now */
static f32 g_grudge[FAC_COUNT];
#define PAL_SLIPS 3.0f            /* a hit or two by mistake is forgiven: this many within ~20 s, and they are after him */
static f32 g_slip[FAC_COUNT], g_slip_cd;
static int g_no_grudge;           /* (burnt / frozen to death: it may have been one of his soldiers) */
static int in_list(const char *list, const char *n) { /* n is one of the space-separated words */
    size_t l = strlen(n);
    for (const char *p = list; (p = strstr(p, n)) != NULL; p += l)
        if ((p == list || p[-1] == ' ') && (p[l] == ' ' || !p[l])) return 1;
    return 0;
}
static const struct { const char *drv, *hair, *chest, *legs; } k_fac_wear[FAC_COUNT] = {
    [FAC_ADMIRAL] = {"gb al", "", "gb al", "leg_wht leg_blue leg_blck leg_bkbl leg_dgbl white_black"},
    [FAC_ISLANDER] = {"kk tc il", "il_hair", "kk tc il", "kk_leg tc_leg leg_brwn leg_grn leg_red"},
    [FAC_BASIL] = {"bb", "", "bb", "leg_blck leg_dgbk leg_bkrd leg_bkbl leg_dkgr leg_red"},
    [FAC_BLACKTRON] = {"", "helmet2", "", "leg_blck leg_dgbk white_black #mut"},
    [FAC_KNIGHT] = {"bk rk", "bk_hat", "bk rk", "leg_red leg_bkrd leg_dgbk leg_blck leg_dkgr leg_bkbl"},
    [FAC_PYRAMID] = {"pm sb vb", "", "pm sb vb sk", "pm_legs skel leg_blck leg_bkrd leg_wht"}};
static const char *k_fac_name[FAC_COUNT] = {"THE ADMIRALS", "THE ISLANDERS", "BASIL'S MEN", "BLACKTRON", "THE KNIGHTS", "THE PYRAMID'S MONSTERS", "THE ZOMBIES"};
int peds_outfit_parts(const u8 sel[OUT_ROWS], int fac) { /* how many of the three (hat, top, trousers) are this gang's */
    int h = sel[OUT_HAT], b = sel[OUT_BODY] % (NDES_CHEST + NDES_PRINT), l = sel[OUT_LEGS] % NDES_LEGS, n = 0;
    if (fac == FAC_ZOMBIE) { /* the face and the ragged top: a zombie, whatever else he wears */
        int face = k_des_face[sel[OUT_FACE] % NDES_FACE].pre[0] == '#' && k_des_face[sel[OUT_FACE] % NDES_FACE].pre[1] == 'z' && h <= NCAP + NDES_HAIR; /* (some hats bring their own head) */
        int top = b >= NDES_CHEST && k_des_print[b - NDES_CHEST].print == BODY_ZOMBIE;
        return face && top ? 3 : face || top ? 2 : 0;
    }
    if (h > NCAP + NDES_HAIR) n += in_list(k_fac_wear[fac].drv, k_des_drv[MIN(h - 1 - NCAP - NDES_HAIR, NDES_DRV - 1)].pre);
    else if (h > NCAP) n += in_list(k_fac_wear[fac].hair, k_des_hair[h - 1 - NCAP].tex);
    else if (h > 0) n += fac == FAC_BLACKTRON && k_des_cap[h - 1].rgb == CAP_MUTANT;
    else n += fac == FAC_PYRAMID && b < NDES_CHEST && !strcmp(k_des_chest[b].pre, "sk"); /* (a skeleton: bare-headed) */
    if (b < NDES_CHEST) n += in_list(k_fac_wear[fac].chest, k_des_chest[b].pre);
    else {
        int pr = k_des_print[b - NDES_CHEST].print;
        n += (fac == FAC_ADMIRAL && pr == BODY_IMPERIAL) || (fac == FAC_BLACKTRON && (pr == BODY_BLACKTRON || pr == BODY_BLACKTRON_MUT));
    }
    return n + in_list(k_fac_wear[fac].legs, k_des_legs[l].tex ? k_des_legs[l].tex : "white_black");
}
const char *peds_fac_name(int fac) { return k_fac_name[fac]; }
int peds_outfit_fac(const u8 sel[OUT_ROWS], int *parts) { /* the gang these clothes are most like, and how many of the 3 parts */
    int best = 0;
    *parts = 0;
    for (int f = 0; f < FAC_COUNT; f++) {
        int n = peds_outfit_parts(sel, f);
        if (n > *parts) *parts = n, best = f;
    }
    return best;
}
int peds_pal_fac(int fac) { return fac >= 0 && (g_hero_as >> fac & 1u) && g_grudge[fac] <= 0; }
void peds_fac_grudge(int fac) {
    if (fac < 0 || g_no_grudge) return;
    if (peds_pal_fac(fac)) {
        if (g_slip_cd > 0) return; /* (one blast: one slip) */
        g_slip_cd = 0.3f;
        if ((g_slip[fac] += 1.0f) < PAL_SLIPS - 0.5f) { LOG("disguise: %s forgive him (%.1f)", k_fac_name[fac], g_slip[fac]); return; }
        g_slip[fac] = 0;
    }
    if (g_grudge[fac] <= 0 && (g_hero_as >> fac & 1u)) LOG("disguise: %s are after him now", k_fac_name[fac]);
    g_grudge[fac] = PAL_GRUDGE;
}
int peds_group_fac(int group) { /* a post / patrol group's gang, or -1 */
    return group == 0 || group == 13 ? FAC_ADMIRAL : group == GROUP_ISLANDERS ? FAC_ISLANDER : group == 18 ? FAC_BASIL
         : group == GROUP_BLACKTRON ? FAC_BLACKTRON : group == GROUP_KNIGHTS ? FAC_KNIGHT : -1;
}
static int ped_fac(const Peds *ps, const World *w, const Ped *pd) {
    (void)ps;
    if (pd->merc || pd->convert || pd->demo || pd->bomber) return -1;
    if (pd->zombie) return FAC_ZOMBIE;
    if (pd->fac) return pd->fac - 1;
    if (pd->shadow) return pd->shadow == 2 ? FAC_BASIL : pd->shadow == 3 ? FAC_ISLANDER : pd->shadow == 4 ? FAC_BLACKTRON : -1;
    if (pd->army) return FAC_KNIGHT;
    if (pd->raider >= 3) return FAC_BLACKTRON;
    if (pd->squad) return FAC_BASIL;
    if (pd->post && w && w->posts[pd->post - 1].role == POST_GANG) return peds_group_fac(w->posts[pd->post - 1].group);
    return -1;
}

int peds_dislikes(const Peds *ps, int i) {
    const Ped *o = &ps->p[i];
    if (!o->active || o->state != PED_WALK || o->hp <= 0 || o->pal || o->guide || o->nursery || o->held || o->riding || peds_loyal(ps, i)) return 0;
    return o->hostile || o->hero_foe_t > 0 || o->pester_t > 0 || o->berserk || o->brawl_t > 0 || o->raider == 1 || PED_EVENT_FOE(o);
}
/* one of the gang whose clothes he wears: a friend like the pirates - goes for whoever is after Redbeard close by (pd->foe) */
#define PAL_HELP_R 60.0f
static void pal_help(Peds *ps, const World *w, int i, Vec3 hero, u32 frame) {
    Ped *pd = &ps->p[i];
    if (pd->foe) { /* (never his pirates, nor another of his friends) */
        const Ped *o = &ps->p[pd->foe - 1];
        if (!o->active || o->state == PED_DEAD || o->hp <= 0 || o->pal || peds_loyal(ps, pd->foe - 1) || dist2(o->a.pos, pd->a.pos) > 120.0f * 120.0f) pd->foe = 0, pd->boss_foe_t = 0;
    }
    if ((frame + (u32)i) % 20 || pd->state != PED_WALK || pd->frozen_t > 0 || pd->slimed_t > 0 || pd->flee_t > 0 || pd->guide || pd->riding) return;
    if (!pd->armed && !pd->shadow && !pd->army) return;
    if (pd->post && seller_role(w->posts[pd->post - 1].role)) return;
    if (dist2(pd->a.pos, hero) > 80.0f * 80.0f) return;
    f32 bd = PAL_HELP_R * PAL_HELP_R;
    int tgt = -1;
    for (int k = 0; k < MAX_PEDS; k++) {
        const Ped *o = &ps->p[k];
        if (k == i || !o->active || o->frozen_t > 0 || o->slimed_t > 0 || !peds_dislikes(ps, k)) continue;
        if (dist2(o->a.pos, hero) > PAL_HELP_R * PAL_HELP_R || fabsf(o->a.pos.y - pd->a.pos.y) > 15.0f) continue;
        f32 d = dist2(o->a.pos, pd->a.pos);
        if (d < bd) bd = d, tgt = k;
    }
    if (tgt < 0) return;
    if (pd->foe != tgt + 1 && TESTENV("BRW_LOGPAL")) LOG("disguise: friend %d goes for ped %d, %.0f away (hp %d)", i, tgt, sqrtf(bd), ps->p[tgt].hp);
    pd->foe = tgt + 1, pd->help_t = MAX(pd->help_t, 8.0f), pd->boss_foe_t = 8.0f;
    pd->talk = 0, pd->wait = 0;
}

int peds_design_count(int row) {
    return row == DES_HAT ? 1 + NCAP + NDES_HAIR + NDES_DRV : row == DES_FACE ? NDES_FACE : row == DES_BODY ? NDES_CHEST + NDES_PRINT
         : row == DES_LEGS ? NDES_LEGS : row == DES_WPN ? NDES_WPN : row == DES_MOD ? MOD_COUNT : 0;
}
/* 17-12 (King Kahuka's mask had an empty head under it): his mask + feathers worn over our head - the face row is free */
static int des_hat_mask(int h) { return h > NCAP + NDES_HAIR && h - 1 - NCAP - NDES_HAIR < NDES_DRV && !strcmp(k_des_drv[h - 1 - NCAP - NDES_HAIR].pre, "kk"); }
/* 20-12: these racers' hats are cut from their heads (actor_driver_hat_only) and sit on our head with the face one
 * picks; Basil's mask too - an eye slit; the closed helmets (black knight, the spacemen, Ice Planet, Rocket Racer, Veronica) stay whole heads */
static int des_hat_split(int h) {
    if (h <= NCAP + NDES_HAIR || h - 1 - NCAP - NDES_HAIR >= NDES_DRV) return 0;
    const char *pre = k_des_drv[h - 1 - NCAP - NDES_HAIR].pre;
    return strstr("gb al bj cr rk rh tc il pm ww sb jt gs vb gm ad bb", pre) != NULL;
}
/* 24-12: a racer's hat for our head - the driver builder's own part (+ its head: actor_wear_part) where there is one,
 * else cut from the racer's head */
static const char *des_split_part(const char *pre) {
    static char n[16];
    snprintf(n, sizeof n, !strcmp(pre, "il") ? "il_hair" : "%s_hat", pre);
    return actor_part_hat_exists(g_des_root, n) ? n : NULL;
}
/* the hair / helmet row's part: the builder's own one, else (NULL) rr1's helmet in its texture */
static const char *des_hair_part(const char *t) {
    return t[0] == '#' || !strcmp(t, "helmet2") || !actor_part_hat_exists(g_des_root, t) ? NULL : t;
}
int peds_design_face_free(int hat) { return hat <= NCAP + NDES_HAIR || des_hat_mask(hat) || des_hat_split(hat); }
const char *peds_design_name(int row, int i, char *buf, int n) {
    const char *s = "";
    if (row == DES_HAT) s = i == 0 ? "NONE" : i <= NCAP ? k_des_cap[i - 1].name : i <= NCAP + NDES_HAIR ? k_des_hair[i - 1 - NCAP].name
                          : k_des_drv[MIN(i - 1 - NCAP - NDES_HAIR, NDES_DRV - 1)].name;
    s = lang_tr(s);
    if (row == DES_HAT && des_hat_mask(i)) { snprintf(buf, (size_t)n, T("%s (MASK)"), s); return buf; }
    if (row == DES_HAT && des_hat_split(i)) { snprintf(buf, (size_t)n, T("%s (HAT)"), s); return buf; }
    if (row == DES_HAT && i > NCAP + NDES_HAIR) { snprintf(buf, (size_t)n, T("%s (HEAD + HAT)"), s); return buf; }
    if (row == DES_FACE) s = k_des_face[i % NDES_FACE].name;
    if (row == DES_BODY) s = i < NDES_CHEST ? k_des_chest[i].name : k_des_print[MIN(i - NDES_CHEST, NDES_PRINT - 1)].name;
    if (row == DES_LEGS) s = k_des_legs[i % NDES_LEGS].name;
    if (row == DES_WPN) s = k_des_wpn[i % NDES_WPN].name;
    if (row == DES_MOD) s = k_des_mod[i % MOD_COUNT];
    snprintf(buf, (size_t)n, "%s", s);
    return buf;
}

static void des_init(Peds *ps, Arena *a, const char *root) {
    (void)ps;
    g_des_root = root;
    if (!actor_init(&g_rr1base, a, root, "menudata/circuit7/rr1.brm", "zz_")) return;
    g_des = (Actor *)arena_alloc(a, sizeof(Actor) * FIG_SLOTS, 16);
    if (!g_des) return;
    memset(g_des, 0, sizeof(Actor) * FIG_SLOTS); /* (the arena isn't zeroed: des_slot_used compares .model) */
    for (int s = 0; s < FIG_SLOTS; s++) {
        size_t sz = s <= CUSTOM_SLOTS ? DES_MEM : DRESS_MEM;
        void *m = arena_alloc(a, sz, 32);
        if (!m) return;
        arena_init(&g_des_ar[s], m, sz, s <= CUSTOM_SLOTS ? "soldier figure" : "new clothes");
    }
    g_des_visor = actor_visor_model(a);
    for (int c = 0; c < NCAP; c++)
        g_cap[c] = k_des_cap[c].rgb == CAP_HEADSET ? actor_headset_model(a) : k_des_cap[c].rgb == CAP_MUTANT ? actor_mask_model(a) : actor_cap_model(a, k_des_cap[c].rgb);
    g_des_ok = 1;
}

/* round 74: before a figure's arena is reused - its models built in there let go of their GPU side (PC: a GL display list
 * each; flipping through the barracks / clothes shop menus leaked ~40 KB a step) */
static void release_figure(Arena *ar, Actor *k, const Actor *base) {
    r_gpu_wait(); /* 19-12 (3): the 3DS GPU may still be drawing the last frame's figure from this arena (froze after ~1.5 h of hats) */
    const Model *ms[3] = {k->model, k->head, k->cap}, *bs[3] = {base->model, base->head, base->cap};
    for (int i = 0; i < 3; i++) /* (a retextured copy shares the base model's GPU side: never let go of that one) */
        if (ms[i] && (const u8 *)ms[i] >= ar->base && (const u8 *)ms[i] < ar->base + ar->size && !(bs[i] && ms[i]->gpu == bs[i]->gpu))
            r_model_release((Model *)ms[i]);
}
/* builds the figure into slot s (0 = the preview) */
static int des_build(int s, const u8 *sel) {
    static u32 body_tex[NDES_PRINT];
    Actor *k = &g_des[s];
    Arena *ar = &g_des_ar[s];
    release_figure(ar, k, &g_rr1base);
    arena_reset_to(ar, 0);
    *k = g_rr1base;
    char p[96];
    int b = sel[DES_BODY] % (NDES_CHEST + NDES_PRINT);
    if (b < NDES_CHEST) {
        if (!strcmp(k_des_chest[b].pre, "sk")) { skeleton_texes(); actor_retexture_tex(k, ar, "rr_chst", g_skel_tex[0]); }
        else {
            snprintf(p, sizeof p, "menudata/partdb/%s_chst.brt", k_des_chest[b].pre);
            actor_retexture(k, ar, "rr_chst", p);
        }
    } else {
        int q = b - NDES_CHEST;
        if (!body_tex[q]) body_tex[q] = peds_body_texture(k_des_print[q].rgb, k_des_print[q].print);
        actor_retexture_tex(k, ar, "rr_chst", body_tex[q]);
    }
    int l = sel[DES_LEGS] % NDES_LEGS;
    if (k_des_legs[l].tex && !strcmp(k_des_legs[l].tex, "skel")) { skeleton_texes(); actor_retexture_tex(k, ar, "rr_leg", g_skel_tex[1]); }
    else if (k_des_legs[l].tex && k_des_legs[l].tex[0] != '#') {
        snprintf(p, sizeof p, "menudata/partdb/%s.brt", k_des_legs[l].tex);
        actor_retexture(k, ar, "rr_leg", p);
    } else actor_retexture_tex(k, ar, "rr_leg", des_legs_tex(l));
    int h = sel[DES_HAT] % (1 + NCAP + NDES_HAIR + NDES_DRV);
    const char *spart = des_hat_split(h) ? des_split_part(k_des_drv[h - 1 - NCAP - NDES_HAIR].pre) : NULL;
    Model *s_mask = spart ? NULL : des_hat_mask(h) ? actor_driver_hat(ar, g_des_root, "kk") /* (in this figure's own arena) */
                  : des_hat_split(h) ? actor_driver_hat_only(ar, g_des_root, k_des_drv[h - 1 - NCAP - NDES_HAIR].pre) : NULL;
    if (spart) { /* (the builder's own part on the face one picks) */
        give_head(k, des_face_pre(sel[DES_FACE]));
        des_face_tex(k, sel[DES_FACE]);
        actor_wear_part(k, ar, g_des_root, spart);
    } else if (s_mask) { /* King Kahuka's mask over our head, the face one picks under it */
        give_head(k, des_face_pre(sel[DES_FACE]));
        des_face_tex(k, sel[DES_FACE]);
        k->cap = s_mask;
    } else if (h > NCAP + NDES_HAIR) {
        if (!actor_set_driver_head(k, ar, g_des_root, k_des_drv[h - 1 - NCAP - NDES_HAIR].pre)) give_head(k, "lh");
    } else if (h > 0 && h <= NCAP) { /* round 69: a cap on our head */
        give_head(k, des_face_pre(sel[DES_FACE]));
        des_face_tex(k, sel[DES_FACE]);
        k->cap = g_cap[h - 1];
    } else {
        give_head(k, des_face_pre(sel[DES_FACE]));
        des_face_tex(k, sel[DES_FACE]);
        if (h > 0) {
            h -= NCAP;
            snprintf(p, sizeof p, "menudata/partdb/%s.brt", k_des_hair[h - 1].tex);
            const char *hp = des_hair_part(k_des_hair[h - 1].tex);
            int part = hp && actor_wear_part(k, ar, g_des_root, hp);
            if (part) {
            } else if (!strcmp(k_des_hair[h - 1].tex, "helmet2")) {
                actor_retexture_tex(k, ar, "helmetrr", peds_visor_helmet());
                k->visor = g_des_visor;
            } else if (!strcmp(k_des_hair[h - 1].tex, "#knit")) actor_retexture_tex(k, ar, "helmetrr", des_knit_tex());
            else actor_retexture(k, ar, "helmetrr", p);
            if (!part) k->helmet_over = 1.03f;
        }
    }
    int cp = s <= CUSTOM_SLOTS ? des_camo_parts(sel[DES_BODY], sel[DES_LEGS]) : 0; /* (DRESS_MEM has no room for it) */
    if (cp) actor_print_all(k, ar, cp);
    int mp = des_mutant_parts(sel[DES_BODY], sel[DES_LEGS]);
    if (mp) { Model *mm = actor_mutant_model(k, ar, 1, 0x9CD83A, 0x202020, mp); if (mm) k->model = mm; } /* 19-12: the mutant's arms / leg */
    k->head_s = sel[DES_MOD] % MOD_COUNT == MOD_SMALLHEAD ? 0.6f : 0.0f; /* round 66 */
    k->feet_fixed = 0;
    actor_animate(k, 0.0f);
    if (TESTENV("BRW_LOGDESIGN")) LOG("design: slot %d built (hat %d face %d body %d legs %d wpn %d), %u of %u bytes", s, sel[0], sel[1], sel[2],
                                      sel[3], sel[4], (unsigned)ar->used, (unsigned)ar->size);
    return 1;
}

Actor *peds_design_preview(Peds *ps, const u8 sel[DES_ROWS]) {
    (void)ps;
    if (!g_des_ok) return NULL;
    if (!g_prev_ok || memcmp(g_prev_sel, sel, DES_ROWS)) {
        Vec3 pos = g_des[0].pos;
        f32 yaw = g_des[0].yaw;
        des_build(0, sel);
        g_des[0].pos = pos, g_des[0].yaw = yaw;
        memcpy(g_prev_sel, sel, DES_ROWS);
        g_prev_ok = 1;
    }
    return &g_des[0];
}

/* ---- round 65: Redbeard's clothes ---- */
#define OUT_MEM (48 * 1024) /* (a racer head + hat ~15 KB; 19-12: + the mutant's body copy) */
static Actor g_hero_base, g_out[2]; /* his plain figure; 0 = the preview, 1 = what he wears */
static Arena g_out_ar[2];
static int g_out_ok, g_out_hat = -1, g_out_own = 0, g_out_face = 0; /* (own: the hat row's RØDSKÆG = his own head and hat) */
static u8 g_out_prev[OUT_ROWS], g_out_prev_ok;
void peds_outfit_init(const Actor *hero, Arena *a) {
    if (!hero->model || !hero->skel || !g_des_root) return;
    g_hero_base = *hero;
    for (int k = 0; k < NDES_DRV; k++) if (!strcmp(k_des_drv[k].pre, "cr")) g_out_own = 1 + NCAP + NDES_HAIR + k;
    for (int k = 0; k < NDES_FACE; k++) if (!strcmp(k_des_face[k].pre, "cr")) g_out_face = k;
    g_out_hat = skel_find_bone(hero->skel, "cr_hat");
    for (int s = 0; s < 2; s++) {
        void *m = arena_alloc(a, OUT_MEM, 32);
        if (!m) return;
        arena_init(&g_out_ar[s], m, OUT_MEM, "redbeard's clothes");
    }
    g_out_ok = 1;
}
int peds_outfit_count(int row) {
    return row == OUT_HAT ? peds_design_count(DES_HAT) : row == OUT_FACE ? NDES_FACE : row == OUT_BODY ? NDES_CHEST + NDES_PRINT
         : row == OUT_LEGS ? NDES_LEGS : row == OUT_PAINT ? CAR_PAINTS : 0; /* (paint: INGEN + the paint shop's 6) */
}
const char *peds_outfit_name(int row, int i, char *buf, int n) {
    if (row == OUT_PAINT) { snprintf(buf, (size_t)n, "%s", i % CAR_PAINTS ? combat_paint_name(i % CAR_PAINTS) : "NONE"); return buf; }
    return peds_design_name(row == OUT_HAT ? DES_HAT : row == OUT_FACE ? DES_FACE : row == OUT_BODY ? DES_BODY : DES_LEGS, i, buf, n);
}
void peds_outfit_default(u8 sel[OUT_ROWS]) {
    sel[OUT_HAT] = (u8)g_out_own; /* (his own head and hat) */
    sel[OUT_FACE] = (u8)g_out_face;
    sel[OUT_BODY] = 0;
    for (int k = 0; k < NDES_CHEST; k++) if (!strcmp(k_des_chest[k].pre, "cr")) sel[OUT_BODY] = (u8)k;
    sel[OUT_PAINT] = 0;
    sel[OUT_LEGS] = 0;
    for (int k = 0; k < NDES_LEGS; k++) if (k_des_legs[k].tex && !strcmp(k_des_legs[k].tex, "leg_peg")) sel[OUT_LEGS] = (u8)k;
}
static void out_build(int s, const u8 *sel) {
    static u32 body_tex[NDES_PRINT];
    Actor *k = &g_out[s];
    Arena *ar = &g_out_ar[s];
    release_figure(ar, k, &g_hero_base);
    arena_reset_to(ar, 0);
    *k = g_hero_base;
    char p[96];
    int b = sel[OUT_BODY] % (NDES_CHEST + NDES_PRINT);
    if (b < NDES_CHEST) {
        if (!strcmp(k_des_chest[b].pre, "sk")) { skeleton_texes(); actor_retexture_tex(k, ar, "cr_chst", g_skel_tex[0]); }
        else {
            snprintf(p, sizeof p, "menudata/partdb/%s_chst.brt", k_des_chest[b].pre);
            actor_retexture(k, ar, "cr_chst", p);
        }
    } else {
        int q = b - NDES_CHEST;
        if (!body_tex[q]) body_tex[q] = peds_body_texture(k_des_print[q].rgb, k_des_print[q].print);
        actor_retexture_tex(k, ar, "cr_chst", body_tex[q]);
    }
    int l = sel[OUT_LEGS] % NDES_LEGS;
    if (k_des_legs[l].tex && !strcmp(k_des_legs[l].tex, "skel")) { skeleton_texes(); actor_retexture_tex(k, ar, "leg_peg", g_skel_tex[1]); }
    else if (k_des_legs[l].tex && k_des_legs[l].tex[0] != '#') {
        snprintf(p, sizeof p, "menudata/partdb/%s.brt", k_des_legs[l].tex);
        actor_retexture(k, ar, "leg_peg", p);
    } else actor_retexture_tex(k, ar, "leg_peg", des_legs_tex(l));
    /* 19-12: hat and face as at the barracks - nothing, a cap, hair / a helmet (on our head with the face chosen), a
     * racer's head with his hat (his own face; King Kahuka's mask: over our head), RØDSKÆG = his own head and hat as they are */
    int h = sel[OUT_HAT] % peds_design_count(DES_HAT);
    const char *face = des_face_pre(sel[OUT_FACE]);
    if (h == g_out_own && sel[OUT_FACE] % NDES_FACE == g_out_face) { /* (as he is) */
    } else if (des_hat_mask(h) || des_hat_split(h)) { /* (20-12: a racer's hat cut from its head - also his own, with another face) */
        if (actor_set_head_any(k, ar, g_des_root, face)) {
            const char *sp = des_hat_mask(h) ? NULL : des_split_part(k_des_drv[h - 1 - NCAP - NDES_HAIR].pre);
            des_face_tex(k, sel[OUT_FACE]);
            if (!(sp && actor_wear_part(k, ar, g_des_root, sp)))
                k->cap = des_hat_mask(h) ? actor_driver_hat(ar, g_des_root, "kk") : actor_driver_hat_only(ar, g_des_root, k_des_drv[h - 1 - NCAP - NDES_HAIR].pre);
        } else k->b_hide = g_out_hat;
    } else if (h > NCAP + NDES_HAIR) {
        if (!actor_set_driver_head(k, ar, g_des_root, k_des_drv[h - 1 - NCAP - NDES_HAIR].pre)) k->b_hide = g_out_hat;
    } else if (!actor_set_head_any(k, ar, g_des_root, face)) {
        k->b_hide = g_out_hat;
    } else if ((des_face_tex(k, sel[OUT_FACE]), h > 0 && h <= NCAP)) {
        k->cap = g_cap[h - 1];
    } else if (h > NCAP) { /* hair or a helmet: rr1's helmet in our head's space, in its texture */
        const char *t = k_des_hair[h - 1 - NCAP].tex;
        const char *hp = des_hair_part(t);
        u32 tx = 0;
        if (hp && actor_wear_part(k, ar, g_des_root, hp)) {
        } else if (!strcmp(t, "helmet2")) { tx = peds_visor_helmet(); k->visor = g_des_visor; }
        else if (!strcmp(t, "#knit")) tx = des_knit_tex();
        else { snprintf(p, sizeof p, "menudata/partdb/%s.brt", t); tx = texcache_get(p); }
        if (!k->cap) k->cap = actor_helmet_model(ar, &g_rr1base, tx);
    }
    int cp = des_camo_parts(sel[OUT_BODY], sel[OUT_LEGS]);
    if (cp) actor_print_all(k, ar, cp);
    int mp = des_mutant_parts(sel[OUT_BODY], sel[OUT_LEGS]);
    if (mp) { Model *mm = actor_mutant_model(k, ar, 0, 0x9CD83A, 0x202020, mp); if (mm) k->model = mm; } /* 19-12: the mutant's arms / leg
        * (his left side: the right leg is his peg leg - green on it was nearly black) */
    k->paint = k_car_paint[sel[OUT_PAINT] % CAR_PAINTS]; /* 20-12: all of him one colour, like Shadow Redbeard (0: INGEN) */
    if (TESTENV("BRW_LOGDESIGN")) LOG("outfit: %d built (hat %d face %d body %d legs %d), %u of %u bytes", s, sel[0], sel[1], sel[2], sel[3], (unsigned)ar->used, (unsigned)ar->size);
}
Actor *peds_outfit_preview(const u8 sel[OUT_ROWS]) {
    if (!g_out_ok) return NULL;
    if (!g_out_prev_ok || memcmp(g_out_prev, sel, OUT_ROWS)) {
        Vec3 pos = g_out[0].pos;
        f32 yaw = g_out[0].yaw;
        out_build(0, sel);
        g_out[0].pos = pos, g_out[0].yaw = yaw;
        memcpy(g_out_prev, sel, OUT_ROWS);
        g_out_prev_ok = 1;
    }
    return &g_out[0];
}
void peds_outfit_wear(Actor *hero, const u8 sel[OUT_ROWS]) {
    g_hero_as = 0;
    for (int f = 0; f < FAC_COUNT; f++) if (peds_outfit_parts(sel, f) == 3) g_hero_as |= 1u << f;
    if (g_hero_as) LOG("disguise: he looks like one of them (mask %x)", g_hero_as);
    if (!g_out_ok) return;
    out_build(1, sel);
    const Actor *k = &g_out[1]; /* (his looks only: where he is and what he does stay) */
    hero->model = k->model;
    hero->own_tex = k->own_tex;
    hero->head = k->head;
    hero->head_tex[0] = k->head_tex[0], hero->head_tex[1] = k->head_tex[1];
    hero->head_hide = k->head_hide;
    hero->head_raw = k->head_raw;
    hero->b_head = k->b_head;
    hero->b_hide = k->b_hide;
    hero->cap = k->cap;
    hero->head_capsp = k->head_capsp;
    hero->paint = k->paint;
    hero->visor = k->visor;
    hero->cap_xf = k->cap_xf, hero->cap_xf_ok = k->cap_xf_ok;
}

int peds_bystander(const Peds *ps, int i) { /* 22-12: a seller (shopkeeper, the barracks' man ...): a friend's blast spares him */
    const Ped *pd = &ps->p[i];
    return pd->post && ps->last_w && seller_role(ps->last_w->posts[pd->post - 1].role) && !pd->hostile;
}

int peds_customs(const Peds *ps) {
    int n = 0;
    for (int i = 0; i < MAX_STREET; i++) n += ps->p[i].active && ps->p[i].custom && ps->p[i].state != PED_DEAD;
    return n;
}

/* is this soldier figure (slot s) still seen anywhere - a living or dying soldier, a corpse? */
static int des_slot_used(const Peds *ps, int s, int alive_only) {
    for (int i = 0; i < MAX_PEDS; i++)
        if (ps->p[i].active && (s > CUSTOM_SLOTS ? ps->p[i].dress : ps->p[i].custom) == s && (!alive_only || ps->p[i].state != PED_DEAD)) return 1;
    for (int c = 0; c < ps->ncorpse && !alive_only; c++)
        if (g_des[s].model && ps->corpse[c].a.model == g_des[s].model) return 1;
    return 0;
}

/* ped i has been in the clothes shop: something at random from every row - hat, face, top, trousers, now and then all of him in one
 * colour too. 0: every slot is in use (then only the colour) */
int peds_dress(Peds *ps, int i, int colour) {
    Ped *pd = &ps->p[i];
    int s = 0;
    if (g_des_ok && !pd->dress && !pd->a.metal_on && pd->a.draw_scale == 0)
        for (int k = CUSTOM_SLOTS + 1; k < FIG_SLOTS && !s; k++) if (!des_slot_used(ps, k, 0)) s = k;
    if (!s) { pd->a.paint = k_car_paint[colour ? colour : 1 + (int)(frnd(0, CAR_PAINTS - 1.01f))]; return 0; }
    static const u8 row[4] = {DES_HAT, DES_FACE, DES_BODY, DES_LEGS};
    u8 sel[DES_ROWS] = {0};
#if defined(__3DS__) || defined(GEKKO)
    /* the textures stay loaded: a handful of each row, drawn once a game, bounds them */
    static u8 pool[4][8], drawn;
    if (!drawn) for (int r = 0; r < 4; r++) for (int k = 0; k < 8; k++) pool[r][k] = (u8)frnd(0, (f32)peds_design_count(row[r]) - 0.01f);
    drawn = 1;
#endif
    for (int r = 0; r < 4; r++)
        for (int n = 0; n < 40; n++) {
#if defined(__3DS__) || defined(GEKKO)
            int v = pool[r][(int)frnd(0, 7.99f)];
#else
            int v = (int)frnd(0, (f32)peds_design_count(row[r]) - 0.01f);
#endif
            sel[row[r]] = (u8)v;
            if (r == 1 && !strcmp(k_des_face[v].pre, "#zo")) sel[DES_FACE] = 0; /* (nobody dresses up as a zombie) */
            else if (r == 2 && v >= NDES_CHEST && k_des_print[v - NDES_CHEST].print == BODY_ZOMBIE) sel[DES_BODY] = 0;
            else if (r >= 2 && des_mutant_parts(r == 2 ? v : 0, r == 3 ? v : 0)) sel[row[r]] = 0;
            else break;
        }
    des_build(s, sel);
    Actor n = g_des[s], *a = &pd->a;
    n.pos = a->pos, n.yaw = a->yaw, n.vel = a->vel, n.speed = a->speed, n.on_ground = a->on_ground, n.walk_phase = a->walk_phase, n.anim_time = a->anim_time;
    n.tick_off = a->tick_off;
    *a = n;
    if (colour) a->paint = k_car_paint[colour];
    pd->dress = (u8)s;
    if (TESTENV("BRW_LOGSHOP")) LOG("shopping: ped %d dressed (slot %d): hat %d face %d top %d trousers %d colour %d, %u of %u bytes", i, s, sel[DES_HAT], sel[DES_FACE], sel[DES_BODY], sel[DES_LEGS], colour,
                                    (unsigned)g_des_ar[s].used, (unsigned)g_des_ar[s].size);
    return 1;
}

int peds_hire_custom(Peds *ps, Vec3 hero, const u8 sel[DES_ROWS]) {
    if (!g_des_ok || peds_customs(ps) >= CUSTOM_MAX) return 0;
    int s = -1;
    for (int k = 1; k <= CUSTOM_SLOTS && s < 0; k++)
        if (!des_slot_used(ps, k, 0)) s = k;
    for (int k = 1; k <= CUSTOM_SLOTS && s < 0; k++) /* all taken by the dead: their bodies go */
        if (!des_slot_used(ps, k, 1)) {
            s = k;
            for (int i = 0; i < MAX_PEDS; i++)
                if (ps->p[i].active && ps->p[i].custom == k) ps->p[i].active = 0;
            for (int c = 0; c < ps->ncorpse; c++)
                if (ps->corpse[c].a.model == g_des[k].model) ps->corpse[c--] = ps->corpse[--ps->ncorpse];
        }
    if (s < 0) return 0;
    int slot = -1;
    f32 far = -1;
    for (int i = 0; i < MAX_STREET; i++) {
        Ped *pd = &ps->p[i];
        if (!pd->active) { slot = i; break; }
        if (pd->shadow || pd->goblin || pd->zombie || pd->army || pd->mob || pd->guide || pd->nursery || pd->merc || pd->post) continue;
        f32 d = dist2(pd->a.pos, hero);
        if (d > far) { far = d; slot = i; }
    }
    if (slot < 0) return 0;
    des_build(s, sel);
    Ped *pd = &ps->p[slot];
    reset_ped(pd, &g_des[s]);
    pd->voice = VG_PIR;
    pd->a.pos = v3_add(hero, v3(frnd(-4, 4), 0.5f, frnd(-4, 4)));
    pd->merc = 1;
    pd->custom = (u8)s;
    pd->armed = k_des_wpn[sel[DES_WPN] % NDES_WPN].armed;
    pd->hp = 8;
    pd->pace = 0.6f;
    switch (sel[DES_MOD] % MOD_COUNT) { /* round 66: the mods */
    case MOD_BIG: make_big(pd, 1); pd->rich = 0; break; /* (3x health, hits harder - peds_hit_mul) */
    case MOD_FAST: pd->a.speed_mul = 1.7f; break;
    case MOD_MINI: make_mini(pd); break;
    case MOD_FAT: pd->a.fat_body = BURGER_FULL_BODY, pd->a.fat_legs = BURGER_FULL_LEGS, pd->a.fat_head = BURGER_FULL_HEAD; break;
    }
    if (TESTENV("BRW_LOGDESIGN")) LOG("design: hired slot %d, mod %d, hp %d, scale %.2f, speed %.2f", s, sel[DES_MOD], pd->hp, pd->a.draw_scale, pd->a.speed_mul);
    return slot + 1;
}

int peds_angry_driver(Peds *ps, Vec3 p, Vec3 dir, const char *driver, int armed) {
    int slot = -1;
    f32 far = 60.0f * 60.0f; /* reuse a street pedestrian well out of sight if no slot is free */
    for (int i = 0; i < MAX_STREET; i++) {
        Ped *pd = &ps->p[i];
        if (!pd->active) { slot = i; break; }
        if (pd->shadow || pd->goblin || pd->zombie || pd->army || pd->mob || pd->guide || pd->nursery || pd->merc || pd->post || pd->has_goal) continue;
        f32 d = dist2(pd->a.pos, p);
        if (d > far) { far = d; slot = i; }
    }
    for (int i = slot; i >= 0; i = -1) {
        Ped *pd = &ps->p[i];
        reset_ped(pd, &ps->kind[kind_of_driver(ps, driver)]);
        pd->a.pos = v3_add(p, v3(dir.x * 3.5f, 0.5f, dir.z * 3.5f));
        if (armed) {
            pd->brawl_t = frnd(9, 14);
            pd->armed = attack_weapon(); /* a pistol or a knife, not fists */
        } else { /* scared: runs off, comes back for the car later */
            pd->flee_t = frnd(5, 8);
            pd->pace = 0.5f;
            event(ps, PEV_FLEE, i, pd->a.pos, pd->a.pos, 0);
        }
        pd->has_goal = 1; /* afterwards: back to the car */
        pd->goal = p;
        return i;
    }
    return -1;
}

int peds_yanked_driver(Peds *ps, Vec3 p, Vec3 dir, const char *driver) {
    int i = peds_angry_driver(ps, p, dir, driver, 0);
    if (i < 0) return -1;
    Ped *pd = &ps->p[i];
    pd->a.pos.y += 1.5f, pd->a.vel = v3(dir.x * 13.0f, 9.0f, dir.z * 13.0f), pd->a.on_ground = 0;
    pd->flee_t = 3.5f;
    return i;
}

int peds_spawn_freed(Peds *ps, Vec3 p, Vec3 home) {
    if (g_pir0 < 0 || !g_npir) return -1;
    int slot = -1;
    f32 far = -1;
    for (int i = 0; i < MAX_STREET; i++) { /* a free slot, else the ordinary pedestrian furthest away */
        Ped *pd = &ps->p[i];
        if (!pd->active) { slot = i; break; }
        if (pd->shadow || pd->goblin || pd->zombie || pd->army || pd->mob || pd->guide || pd->nursery || pd->merc || pd->cop || pd->post || pd->demo || pd->squad || pd->held || pd->freed) continue;
        f32 d = dist2(pd->a.pos, p);
        if (d > far) { far = d; slot = i; }
    }
    if (slot < 0) return -1;
    Ped *pd = &ps->p[slot];
    reset_ped(pd, &ps->kind[pirate_kind(ps)]);
    pd->a.pos = v3_add(p, v3(0, 0.3f, 0));
    pd->convert = 1; /* (one of Redbeard's: loyal) */
    pd->freed = 1;
    pd->goal = home;
    pd->home = p; /* (the cage: out of its open front first) */
    pd->hp = 4;
    pd->a.cheer = 1.0f;
    pd->wait = 1.6f; /* a moment to say thanks before he runs */
    return slot;
}

int peds_spawn_raider(Peds *ps, int faction, Vec3 p, Vec3 goal, int against) {
    int k0 = faction == 0 ? g_adm0 : faction == 1 ? g_isl0 : faction == 3 ? g_btr0 : g_bas0;
    int nk = faction == 0 ? g_nadm : faction == 1 ? g_nisl : faction == 3 ? g_nbtr : g_nbas;
    if (k0 < 0 || nk <= 0) return -1;
    int slot = -1;
    f32 far = -1;
    for (int i = 0; i < MAX_STREET; i++) { /* a free slot, else the ordinary pedestrian furthest away */
        Ped *pd = &ps->p[i];
        if (!pd->active) { slot = i; break; }
        if (pd->shadow || pd->goblin || pd->zombie || pd->army || pd->mob || pd->guide || pd->nursery || pd->merc || pd->cop || pd->post || pd->demo || pd->squad || pd->held || pd->freed || pd->raider || pd->band) continue;
        f32 d = dist2(pd->a.pos, p);
        if (d > far) { far = d; slot = i; }
    }
    if (slot < 0) return -1;
    Ped *pd = &ps->p[slot];
    reset_ped(pd, &ps->kind[k0 + (int)(rnd() % (u32)nk)]);
    pd->a.pos = p;
    pd->raider = against;
    pd->fac = (u8)(1 + (faction == 0 ? FAC_ADMIRAL : faction == 1 ? FAC_ISLANDER : faction == 3 ? FAC_BLACKTRON : FAC_BASIL));
    pd->goal = goal;
    pd->armed = faction == 1 ? 2 : faction == 3 ? 4 : (rnd() % 3) ? 1 : 3; /* islanders: bows; Blacktron: laser guns; the others pistols (now and then a sword) */
    if (faction == 1 && (slot & 1)) pd->armed = 13; /* 21-12: half the islanders a spear (by the slot: no rnd()) */
    pd->shield = pd->armed == 13 ? 4 : faction == 2 && pd->armed == 3 ? 3 : 0; /* (Basil's men with a sword: his shield) */
    pd->hp = 3;
    pd->wait = frnd(0, 0.5f);
    if (faction == 3 && (rnd() % 15u == 0 || TESTENV("BRW_BIGFIG"))) make_big(pd, 1); /* round 58e: 1 in 15 Blacktron is a big fig */
    return slot;
}

int peds_spawn_cop(Peds *ps, Vec3 p, f32 yaw) {
    if (g_cop < 0) return -1;
    int slot = -1;
    f32 far = -1;
    for (int i = 0; i < MAX_STREET; i++) { /* a free slot, else the ordinary pedestrian furthest away */
        Ped *pd = &ps->p[i];
        if (!pd->active) { slot = i; break; }
        if (pd->shadow || pd->goblin || pd->zombie || pd->army || pd->mob || pd->guide || pd->nursery || pd->merc || pd->cop || pd->medic || pd->post || pd->demo || pd->squad || pd->held) continue;
        f32 d = dist2(pd->a.pos, p);
        if (d > far) { far = d; slot = i; }
    }
    if (slot < 0) return -1;
    Ped *pd = &ps->p[slot];
    reset_ped(pd, &ps->kind[cop_kind()]);
    pd->a.pos = v3_add(p, v3(0, 0.5f, 0));
    pd->a.yaw = yaw;
    pd->cop = 1;
    pd->armed = 1;
    pd->hostile = 1;
    pd->hp = 3;
    pd->shoot_t = frnd(1.0f, 2.0f);
    event(ps, PEV_SHOUT, slot, pd->a.pos, pd->a.pos, 0); /* "you're under arrest!" */
    return slot;
}

/* 16-12: the ambulance (ambulance.c) */
static int free_street_slot(Peds *ps, Vec3 p) {
    int slot = -1;
    f32 far = -1;
    for (int i = 0; i < MAX_STREET; i++) { /* a free slot, else the ordinary pedestrian furthest away */
        Ped *pd = &ps->p[i];
        if (!pd->active) return i;
        if (pd->shadow || pd->goblin || pd->zombie || pd->army || pd->mob || pd->guide || pd->nursery || pd->racebomb || pd->merc || pd->cop || pd->medic || pd->post || pd->demo || pd->squad || pd->held || pd->state != PED_WALK) continue;
        f32 d = dist2(pd->a.pos, p);
        if (d > far) { far = d; slot = i; }
    }
    return slot;
}
int peds_spawn_bomber(Peds *ps, Vec3 road, f32 road_yaw, f32 side) {
    if (!g_ncit || !ps->nsign) return -1;
    int slot = free_street_slot(ps, road);
    if (slot < 0) return -1;
    Ped *pd = &ps->p[slot];
    if (pd->active && pd->demo_gid) ps->dg[pd->demo_gid - 1].ok = 0;
    reset_ped(pd, &ps->kind[cit_kind()]);
    pd->active = 1;
    pd->goal = road, pd->goal_yaw = road_yaw;
    Vec3 sd = v3(sinf(road_yaw), 0, cosf(road_yaw));
    pd->a.pos = v3_add(v3_add(road, v3_scale(sd, side)), v3(0, 0.5f, 0));
    pd->bomber = 3, pd->racebomb = 1;
    pd->bomb_t = side > 0 ? -1.0f : 1.0f; /* (walks over to the other side first) */
    pd->hp = 1;
    pd->sign = 1 + (int)(rnd() % (u32)ps->nsign);
    pd->pace = 0.42f;
    pd->rich = 1;
    pd->shout_t = frnd(0.5f, 2.0f);
    return slot;
}
int peds_spawn_amb_driver(Peds *ps, Vec3 p, f32 yaw) {
    int k = g_amb_drv >= 0 ? g_amb_drv : g_medic;
    if (k < 0) return -1;
    int slot = free_street_slot(ps, p);
    if (slot < 0) return -1;
    Ped *pd = &ps->p[slot];
    reset_ped(pd, &ps->kind[k]);
    pd->active = 1;
    pd->a.pos = p;
    pd->a.yaw = yaw;
    pd->a.sit = 1;
    pd->medic = 1;
    pd->seated = 1;
    pd->hp = 3;
    return slot;
}
int peds_spawn_soldier(Peds *ps, Vec3 p, f32 yaw, int hp) {
    if (g_soldier < 0) return -1;
    int slot = free_street_slot(ps, p);
    if (slot < 0) return -1;
    Ped *pd = &ps->p[slot];
    if (pd->active && pd->demo_gid) ps->dg[pd->demo_gid - 1].ok = 0;
    reset_ped(pd, &ps->kind[g_soldier]);
    pd->active = 1;
    pd->a.pos = v3_add(p, v3(0, 0.4f, 0));
    pd->a.yaw = pd->goal_yaw = yaw;
    pd->goal = p;
    pd->cop = 2;
    pd->armed = 5;
    pd->hp = pd->hp0 = hp;
    pd->shoot_t = frnd(0.5f, 1.5f);
    return slot;
}
int peds_spawn_bait(Peds *ps, Vec3 p, f32 yaw, int police) {
    if ((police ? g_cop : g_medic) < 0) return -1;
    int slot = free_street_slot(ps, p);
    if (slot < 0) return -1;
    Ped *pd = &ps->p[slot];
    reset_ped(pd, &ps->kind[police ? cop_kind() : g_medic]);
    pd->active = pd->bait = 1;
    pd->a.pos = v3_add(p, v3(0, 0.5f, 0));
    pd->a.yaw = pd->goal_yaw = yaw;
    pd->goal = p;
    pd->hp = pd->hp0 = 3;
    if (police) pd->cop = 2, pd->armed = 1, pd->shoot_t = frnd(0.2f, 0.8f); /* (like a soldier: at the zombies, not at Redbeard) */
    else pd->medic = pd->has_goal = 1;
    return slot;
}
int peds_spawn_medic(Peds *ps, Vec3 p, f32 yaw) {
    if (g_medic < 0) return -1;
    int slot = free_street_slot(ps, p);
    if (slot < 0) return -1;
    Ped *pd = &ps->p[slot];
    reset_ped(pd, &ps->kind[g_medic]);
    pd->active = 1;
    pd->a.pos = v3_add(p, v3(0, 0.5f, 0));
    pd->a.yaw = yaw;
    pd->medic = 1;
    pd->has_goal = 1;
    pd->goal = p;
    pd->hp = 3;
    return slot;
}
int peds_revive(Peds *ps, const World *w, int c) {
    if (c < 0 || c >= ps->ncorpse || !ps->corpse[c].revive) return -1;
    int slot = free_street_slot(ps, ps->corpse[c].a.pos);
    if (slot < 0) return -1;
    Ped *pd = &ps->p[slot];
    reset_ped(pd, &ps->corpse[c].a);
    pd->active = 1;
    pd->voice = ps->corpse[c].voice;
    pd->a.tint = 0; /* (charred / slimed: clean again) */
    pd->a.metal_on = 0;
    pd->a.alpha = 0;
    pd->a.pos.y += 0.3f;
    pd->wi = nearest_walk(w, pd->a.pos);
    pd->wait = 1.5f; /* (stands a moment, dazed) */
    ps->corpse[c] = ps->corpse[--ps->ncorpse];
    return slot;
}

int peds_grab(Peds *ps, Vec3 at, Vec3 fwd, f32 range) {
    int best = -1;
    f32 bd = range * range;
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped *pd = &ps->p[i];
        if (!pd->active || pd->merc || pd->riding || pd->skuddi || pd->nohurt || pd->shadow || (pd->state != PED_WALK && pd->state != PED_LIE)) continue; /* (14-12: Skuddi stays on his perch) */
        Vec3 d = v3_sub(pd->a.pos, at);
        f32 dd = d.x * d.x + d.z * d.z;
        if (dd > bd || fabsf(d.y) > 3.0f || (dd > 1.0f && (d.x * fwd.x + d.z * fwd.z) < 0.2f * sqrtf(dd))) continue;
        bd = dd;
        best = i;
    }
    if (best < 0) return -1;
    Ped *pd = &ps->p[best];
    pd->held = 1;
    pd->state = PED_FLY;
    pd->talk = pd->demo = pd->block = 0;
    pd->sign = 0;
    pd->a.aim = pd->a.punch = pd->a.cheer = 0;
    pd->roll = 0;
    event(ps, PEV_FLEE, best, pd->a.pos, pd->a.pos, 0); /* "hey, put me down!" */
    if (pd->post && ps->last_w && !peds_loyal(ps, best)) ps->angry[ps->last_w->posts[pd->post - 1].group & 63] = 60.0f;
    return best;
}

int peds_snatch(Peds *ps, int i) {
    Ped *pd = &ps->p[i];
    if (!pd->active || pd->held || pd->hp <= 0 || (pd->state != PED_WALK && pd->state != PED_LIE)) return 0;
    pd->held = 1, pd->state = PED_FLY, pd->hero_dmg = 0;
    pd->talk = pd->demo = pd->block = 0, pd->sign = 0, pd->roll = 0;
    pd->a.aim = pd->a.punch = pd->a.cheer = 0;
    event(ps, PEV_FLEE, i, pd->a.pos, pd->a.pos, 0);
    return 1;
}

void peds_hold(Peds *ps, int i, Vec3 p, f32 yaw) {
    Ped *pd = &ps->p[i];
    pd->a.pos = p;
    pd->a.yaw = yaw + 3.14159f; /* faces Redbeard, kicking */
    pd->vel = v3(0, 0, 0);
}

int peds_blow(Peds *ps, int i, const World *w, Vec3 dir, f32 out, f32 up, f32 dt) {
    Ped *pd = &ps->p[i];
    Actor *a = &pd->a;
    if (!pd->active || (pd->state != PED_WALK && pd->state != PED_LIE) || pd->hp <= 0 || pd->held || pd->riding || pd->seated || pd->frozen_t > 0) return 0;
    if (peds_loyal(ps, i) || pd->voice == VG_PIR || pd->pal || pd->gunn || pd->guide || pd->nursery || pd->skuddi || pd->nohurt || pd->medic || pd->dhelp) return 0;
    if (pd->shadow || pd->goblin || pd->big || pd->army) { /* the bosses, the giants: they lean into it and slide back */
        Vec3 to = v3_add(a->pos, v3_scale(dir, 16.0f * dt)), h = v3(0, 2.0f, 0);
        f32 th;
        GroundHit g;
        if (world_raycast(w, v3_add(a->pos, h), v3_add(v3_add(to, h), v3_scale(dir, 1.5f))) < 0.98f || in_deep_water(w, v3_add(to, v3_scale(dir, 3.0f)))) return 2;
        if (world_ground(w, to.x, to.z, a->pos.y + 2.0f, &g) ? g.y < a->pos.y - 3.0f : world_terrain(w, to.x, to.z, &th, NULL) && th < a->pos.y - 3.0f) return 2; /* (not over an edge) */
        a->pos.x = to.x, a->pos.z = to.z;
        return 2;
    }
    f32 far = out * 2.0f * up / PED_GRAVITY; /* where he would land: not in the sea or the lava */
    for (f32 k = 0.5f; k < 1.8f; k += 0.6f) {
        Vec3 q = v3_add(a->pos, v3_scale(dir, far * k));
        f32 th;
        if (world_terrain(w, q.x, q.z, &th, NULL) && th < a->pos.y - 1.0f) q.y = th;
        if (in_deep_water(w, q) || world_in_lava(w, q)) { out *= 0.1f; break; }
    }
    if (pd->state == PED_LIE) pd->roll = 0;
    pd->vel = v3(dir.x * out, up, dir.z * out);
    pd->roll_v = frnd(7, 12) * ((rnd() & 1) ? 1 : -1);
    pd->state = PED_FLY;
    pd->timer = 0, pd->thrown = 0, pd->bounces = 0, pd->stun_t = 0;
    pd->blown = 1, pd->blow_at = a->pos;
    a->on_ground = 0, a->speed = 0, a->on_ladder = 0, a->sit = 0, a->dance = 0;
    return 1;
}
void peds_throw(Peds *ps, int i, Vec3 vel) {
    Ped *pd = &ps->p[i];
    pd->held = 0;
    pd->state = PED_FLY;
    pd->vel = v3_scale(vel, 1.4f); /* (40 % faster since round 32 - same arc: gravity x1.4^2 below) */
    pd->timer = 0;
    pd->thrown = 1;
    pd->bounces = 0;
    pd->roll_v = frnd(4, 6.5f) * ((rnd() & 1) ? 1 : -1);
    if (!pd->post) pd->flee_t = frnd(6, 9);
}

int peds_near_post(const Peds *ps, const World *w, Vec3 p, int role, f32 range) {
    int best = -1;
    f32 bd = range * range;
    for (int i = MAX_STREET; i < MAX_PEDS; i++) {
        const Ped *pd = &ps->p[i];
        if (!pd->active || !pd->post || pd->state != PED_WALK || pd->hostile) continue;
        if (w->posts[pd->post - 1].role != role) continue;
        f32 d = dist2(pd->a.pos, p);
        if (d < bd && fabsf(pd->a.pos.y - p.y) < 4.0f) { bd = d; best = i; }
    }
    return best;
}

static f32 wrap_pi(f32 a) {
    while (a > 3.14159265f) a -= 6.2831853f;
    while (a < -3.14159265f) a += 6.2831853f;
    return a;
}

static void face(Actor *a, f32 want, f32 dt) { a->yaw += wrap_pi(want - a->yaw) * CLAMP(10.0f * dt, 0, 1); }

/* armed and angry: stand, aim at the target and fire now and then. target_ped = -1: Redbeard */
/* keep at distance `want` from a target (a ring round it), away from the other people there (nobody stands
 * inside anybody else); returns 1 when in place. `run`: hurry. */
static int keep_ring(Peds *ps, int i, const World *w, Vec3 target, f32 want, int run, f32 dt) {
    Ped *pd = &ps->p[i];
    Actor *a = &pd->a;
    f32 dx = target.x - a->pos.x, dz = target.z - a->pos.z, d = sqrtf(dx * dx + dz * dz) + 1e-3f;
    f32 mx = 0, mz = 0;
    if (d > want + 1.0f) { mx = dx / d; mz = dz / d; }          /* closer */
    else if (d < want - 1.0f) { mx = -dx / d * 0.8f; mz = -dz / d * 0.8f; } /* back off */
    for (int k = 0; k < MAX_PEDS; k++) { /* spread out round it */
        const Ped *o = &ps->p[k];
        if (k == i || !o->active || o->state != PED_WALK) continue;
        f32 ox = a->pos.x - o->a.pos.x, oz = a->pos.z - o->a.pos.z, ol = ox * ox + oz * oz;
        if (ol < 3.6f * 3.6f && ol > 1e-4f) {
            ol = sqrtf(ol);
            mx += ox / ol * (3.6f - ol) * 0.6f;
            mz += oz / ol * (3.6f - ol) * 0.6f;
        }
    }
    f32 ml = sqrtf(mx * mx + mz * mz);
    if (ml > 1.0f) { mx /= ml; mz /= ml; }
    if (ml > 0.12f) actor_update(a, w, mx, mz, run && d > want + 6.0f, 0, dt);
    else actor_update(a, w, 0, 0, 0, 0, dt);
    face(a, atan2f(-dz, dx), dt);
    return ml <= 0.12f || fabsf(d - want) < 1.2f;
}

/* round 62: what a soldier's shot does to another person (his designed soldiers carry any of Redbeard's guns) */
/* 19-12 (the whole game): fighters up close struck too often and rushed in too fast - their blows come 40 % slower and
 * they step in at ~72 % of a run (Redbeard's own soldiers as before) */
#define ARMY_MARCH 0.6f   /* Actor.speed_mul in the ranks ... */
#define ARMY_CHARGE 0.79f /* ... and at him: 13 a second (x BOSS_SPEED_K) - Redbeard walks 15 */
#define MELEE_PACE 0.5f /* (19-12 (12): still far too fast - 0.72 -> 0.5: 13.5, under Redbeard's walk 15) */
#define MELEE_UP 5.0f   /* nobody strikes higher (or lower) than this: not at one in the air or on a tower */
#define MELEE_CD 2.0f   /* (19-12 (12): 1.4 -> 2.0 - longer between blows) */
static int melee_armed(const Ped *pd) { return pd->armed == 3 || pd->armed == 6 || pd->armed == 13 || (pd->armed == 0 && pd->merc); } /* (13: the islanders' spear, 21-12) */
#define MG_NPC_COOL 0.1125f /* the ultra soldier's minigun: 19-12 20 % slower than 0.09 */
static void npc_weapon_hit(Peds *ps, int i, int tgt, Vec3 dir, int dmg) {
    switch (ps->p[i].armed) {
    case 7: break;                                  /* bazooka: the blast does it (drive.c, PEV_SHOT) */
    case 8: peds_ignite(ps, tgt); break;            /* flamethrower */
    case 9: peds_convert(ps, tgt); break;           /* the pirate musket: one more pirate */
    case 10: peds_slime(ps, tgt); break;
    case 11: peds_freeze(ps, tgt, ICE_HOLD + ICE_MELT); break;
    case 12: peds_ignite(ps, tgt); break; /* round 66: an activist's molotov */
    case 5: g_flat_dmg = 1; peds_hurt(ps, tgt, 1, dir, 9.0f); g_flat_dmg = 0; break; /* the minigun: 1 a bullet */
    default: peds_hurt(ps, tgt, dmg, dir, 9.0f);
    }
}
static f32 npc_weapon_cool(const Ped *pd) { /* seconds between shots of the special guns (0: the usual) */
    return pd->armed == 12 ? frnd(2.8f, 4.2f) : pd->armed == 7 ? frnd(3.5f, 4.5f) : pd->armed == 8 ? frnd(0.5f, 0.8f) : pd->armed >= 9 ? frnd(2.2f, 3.2f) : 0.0f;
}

static void fight(Peds *ps, int i, const World *w, Vec3 target_pos, int target_ped, Car *car, f32 dt) {
    Ped *pd = &ps->p[i];
    Actor *a = &pd->a;
    f32 dx = target_pos.x - a->pos.x, dz = target_pos.z - a->pos.z, d = sqrtf(dx * dx + dz * dz) + 1e-3f;
    if (d > 200.0f && !pd->berserk) { /* lost him */
        pd->hostile = 0;
        return;
    }
    if ((target_pos.y < -12.0f) != (a->pos.y < -12.0f)) { /* one of them is down in the space base: no shooting through the ground */
        pd->hostile = 0;
        return;
    }
    Vec3 home = pd->post ? w->posts[pd->post - 1].pos : a->pos;
    int laser = pd->armed == 4 && !peds_blacktron(ps, w, (int)(pd - ps->p)); /* the space people: come closer, shoot often and well
                                                   * (round 58: Blacktron shoots lasers at the pistol's pace) */
    f32 range = laser ? 26.0f : pd->armed == 8 ? 16.0f : pd->armed == 12 ? 20.0f : SHOOT_RANGE; /* (the flamethrower: close) */
    int fixed = pd->post && home.y > 0 && (home.y - a->pos.y) > -1.0f && w->posts[pd->post - 1].pad; /* wall guards */
    f32 lr = laser ? 110.0f : 35.0f; /* (the space people may cross their whole cavern) */
    int leash = pd->post && !fixed && dist2(a->pos, home) > lr * lr; /* posts don't run far from their place */
    if (target_ped < 0 && (ps->hero_safe || pd->pal)) { /* 14-12: he is buying something - wait (no shots, no blows) until he comes out */
        a->aim = MAX(0.0f, a->aim - dt * 3);
        a->punch = MAX(0.0f, a->punch - dt * 3);
        actor_update(a, w, 0, 0, 0, 0, dt);
        return;
    }
    if (target_ped < 0 && pd->cop == 1 && car && fabsf(car->speed) < 3.0f) { /* 14-12: he sits still in his car - an officer runs up to
                                                                            drag him out (police.c), no shooting */
        a->aim = MAX(0.0f, a->aim - dt * 3);
        if (d > 4.0f) actor_update(a, w, dx / d, dz / d, 1, 0, dt);
        else { a->yaw = atan2f(-dz, dx); actor_update(a, w, 0, 0, 0, 0, dt); }
        return;
    }
    if (target_ped < 0 && !pd->berserk && !pd->cop) { /* chasing Redbeard: give up after a while or when he got away */
        pd->chase_t += dt;
        if (pd->chase_t > (laser ? 35.0f : 18.0f) || d > 110.0f) {
            pd->hostile = 0;
            pd->chase_t = 0;
            return;
        }
    }
    if (melee_armed(pd)) { /* sword / (round 55h) the Ice Planet chainsaw / (round 62) a designed soldier's fists: walk right up and
                            * strike (slower than Redbeard running: he can get away); the chainsaw reaches further, one cut kills */
        int saw = pd->armed == 6;
        f32 reach = (target_ped < 0 && car ? 4.8f : 3.9f) * (saw ? 1.7f : pd->armed == 0 ? 0.85f : 1.0f);
        a->aim = 0;
        a->punch = MAX(0.0f, a->punch - dt * 3);
        pd->shoot_t -= dt;
        if (d > 12.0f) { /* far: come closer (slower than Redbeard running: he can get away) */
            if (pd->army) pd->shoot_t = MIN(pd->shoot_t, 0.3f + 0.6f * (f32)(i % 6)); /* (the knights strike soon after they get there, one after another) */
            pd->timer += dt;
            keep_ring(ps, i, w, target_pos, 7.0f, peds_loyal(ps, i) && fmodf(pd->timer + (f32)i, 6.0f) < 1.0f, dt); /* (19-12: the
                                                        * enemies' run bursts gone - they came at a full run) */
            return;
        }
        if (pd->shoot_t > 0.35f) { /* between blows: keep a little distance, circle */
            keep_ring(ps, i, w, target_pos, 6.0f + (f32)(i % 3), 0, dt);
            return;
        }
        if (d > reach) { /* ready: step in */
            f32 k = peds_loyal(ps, i) ? 1.0f : MELEE_PACE;
            actor_update(a, w, dx / d * k, dz / d * k, 1, 0, dt);
            face(a, atan2f(-dz, dx), dt);
            return;
        }
        actor_update(a, w, 0, 0, 0, 0, dt);
        face(a, atan2f(-dz, dx), dt);
        if (fabsf(target_pos.y - a->pos.y) > MELEE_UP) return; /* (he waits under him, and gives up in the end) */
        pd->chase_t = MAX(0.0f, pd->chase_t - dt * 2);
        if (pd->shoot_t <= 0) {
            pd->shoot_t = frnd(1.6f, 2.4f) * (peds_loyal(ps, i) ? 1.0f : MELEE_CD); /* strike - then back off again */
            a->punch = 1.0f;
            if (target_ped >= 0) {
                g_attacker = i;
                peds_hurt(ps, target_ped, saw ? 99 : 1, v3_norm(v3(dx, 0, dz)), pd->armed == 0 ? 12.0f : 8.0f);
                g_attacker = -1;
            } else {
                event(ps, PEV_STAB, i, a->pos, target_pos, saw ? 2 : 1); /* (hit 2: the chainsaw) */
            }
        }
        return;
    }
    if ((d > range && !fixed) || leash) { /* walk closer (or go back): slower than Redbeard, short bursts */
        Vec3 to = leash ? home : target_pos;
        f32 tx = to.x - a->pos.x, tz = to.z - a->pos.z, tl = sqrtf(tx * tx + tz * tz) + 1e-3f;
        pd->timer += dt;
        int burst = fmodf(pd->timer + (f32)i, 7.0f) < 1.2f;
        if (!(leash && tl < 2.0f)) actor_update(a, w, tx / tl, tz / tl, burst, 0, dt);
        a->aim = MAX(0.0f, a->aim - dt * 3);
        return;
    }
    if (d < range) pd->chase_t = MAX(0.0f, pd->chase_t - dt * 2);
    if (pd->move_t > 0 && !fixed) { /* 17-12 (the minigun soldier shot at a man behind a wall for minutes): no clear shot - go
        * for him, a little off to one side (round the wall), then try again */
        pd->move_t -= dt;
        f32 tl = sqrtf(dx * dx + dz * dz) + 1e-3f, sd = (i & 1) ? 0.6f : -0.6f;
        f32 mx = dx / tl - dz / tl * sd, mz = dz / tl + dx / tl * sd, ml = sqrtf(mx * mx + mz * mz);
        actor_update(a, w, mx / ml, mz / ml, 1, 0, dt);
        a->aim = MAX(0.0f, a->aim - dt * 3);
        return;
    }
    if (d > SHOOT_RANGE * 1.6f) return; /* wall guard: too far to shoot */
    actor_update(a, w, 0, 0, 0, 0, dt);
    f32 want = atan2f(-dz, dx);
    face(a, want, dt);
    pd->shoot_t -= dt;
    if (pd->reload_t > 0) { /* reloading: the gun goes down to the belt for a moment */
        pd->reload_t -= dt;
        a->aim = MAX(0.0f, a->aim - dt * 5);
        if (pd->reload_t <= 0) event(ps, PEV_RELOAD, i, a->pos, a->pos, 0);
        return;
    }
    a->aim = MIN(1.0f, a->aim + dt * 4);
    if (pd->shoot_t > 0 || a->aim < 0.9f || fabsf(wrap_pi(want - a->yaw)) > 0.3f) return;
    int friend_ = target_ped >= 0 && peds_loyal(ps, i); /* his pirate friends: good shots against his enemies */
    int mg = pd->armed == 5; /* the ultra soldier's minigun: a stream of bullets, no reloading */
    int cop = pd->cop || pd->pcop; /* 19-12 (3: the police lost to a flock of activists): police shoot often, hit surely, twice as hard */
    pd->shoot_t = mg ? MG_NPC_COOL : laser ? frnd(2.2f, 3.6f) : friend_ || cop ? frnd(2.5f, 4.0f) : frnd(3.5f, 6.0f); /* a shot every ~5 s (was ~10 s); lasers / pirates / police: often */
    pd->reload_t = mg ? 0.0f : laser ? 0.5f : frnd(1.0f, 1.6f);
    if (mg && pd->cop == 2 && rnd() % 11 == 0) pd->reload_t = frnd(1.6f, 2.6f); /* (the soldiers: short bursts) */
    if (npc_weapon_cool(pd) > 0) { pd->shoot_t = npc_weapon_cool(pd); pd->reload_t = pd->armed == 8 || pd->armed == 12 ? 0.0f : 0.6f; }
    if (pd->hothead) pd->shoot_t /= HOTHEAD_K, pd->reload_t /= HOTHEAD_K;
    Vec3 muzzle = v3_add(actor_hand(a), v3(cosf(a->yaw) * 1.6f, 0.3f, -sinf(a->yaw) * 1.6f));
    Vec3 target = v3_add(target_pos, v3(0, target_ped < 0 && car ? 3.0f : 2.6f, 0));
    f32 ray = world_raycast(w, muzzle, target);
    int los = ray >= 0.98f;
    f32 chance = (target_ped < 0 && car ? 0.22f : 0.33f) * (1.0f - d / (SHOOT_RANGE * 2.0f)); /* ~1 in 3 close up */
    if (laser) chance = 0.55f * (1.0f - d / (range * 2.5f));
    if (friend_ || (cop && target_ped >= 0)) chance = 0.7f * (1.0f - d / (SHOOT_RANGE * 3.0f)); /* (they missed nearly everything: 10+ shots at one man) */
    if (mg) chance = 0.45f * (1.0f - d / (SHOOT_RANGE * 3.0f)); /* (many bullets, each a little less sure) */
    if (pd->armed >= 7) chance = 0.85f;
    if (pd->armed == 12) chance = 0.6f; /* (a bottle lobbed at his feet: the fire does the rest) */ /* (the special guns: a sure shot, slowly) */
    int hit = los && frnd(0, 1) < chance;
    if (los) pd->blind_t = 0;
    else if ((pd->blind_t += MAX(pd->shoot_t + pd->reload_t, 0.09f)) > 2.0f) { /* (a couple of seconds of shots into a wall) */
        pd->blind_t = 0;
        pd->move_t = 3.0f;
        if (TESTENV("BRW_LOGFIGHT")) LOG("fight: ped %d has no clear shot - moves", i);
    }
    Vec3 to = target;
    if (!hit) to = v3_add(target, v3(frnd(-4, 4), frnd(-1, 3), frnd(-4, 4)));
    if (!los) to = v3_add(muzzle, v3_scale(v3_sub(target, muzzle), MAX(0.05f, ray)));
    if (target_ped >= 0) { /* shooting another pedestrian (berserker, gang war) */
        g_attacker = i;
        if (hit) npc_weapon_hit(ps, i, target_ped, v3_norm(v3(dx, 0, dz)), friend_ || cop ? 2 : 1); /* (a pirate's hit: down he goes) */
        if (pd->armed == 7) to = hit ? target : v3_add(target, v3(frnd(-3, 3), 0, frnd(-3, 3))); /* (the rocket lands by him) */
        if (TESTENV("BRW_LOGFIGHT") && hit) LOG("fight: ped %d hit ped %d (hp now %d)", i, target_ped, ps->p[target_ped].hp);
        g_attacker = -1;
        hit = 0;
    }
    if (TESTENV("BRW_LOGFIGHT")) LOG("fight: ped %d armed %d d %.1f los %d ray %.2f hit %d friend %d target %d", i, pd->armed, d, los, ray, hit, friend_, target_ped);
    event(ps, PEV_SHOT, i, muzzle, to, hit);
    if (pd->berserk && target_ped >= 0 && (rnd() % 6) == 0 && !TESTENV("BRW_BERSERK")) pd->berserk = 0; /* calms down */
}

/* the giant (kaiju.c) is about: whoever has a gun and is near enough stops and shoots at it. 1: that is what he did now */
static int at_giant(Peds *ps, int i, const World *w, Vec3 hero, f32 dt) {
    Ped *pd = &ps->p[i];
    Actor *a = &pd->a;
    if (pd->giant_t > 0) pd->giant_t -= dt;
    if (pd->giant_no > 0) { pd->giant_no -= dt; return 0; }
    if (!pd->armed || pd->armed == 12 || melee_armed(pd) || pd->slimed_t > 0 || pd->frozen_t > 0 || pd->guide || pd->nursery || pd->medic || pd->seated || pd->riding || pd->held ||
        pd->shadow || pd->army || pd->mob || pd->goblin || pd->gunn || pd->zombie || pd->pal || pd->skuddi || pd->freed || pd->block || a->sit) return 0;
    f32 dx = ps->giant_at.x - a->pos.x, dz = ps->giant_at.z - a->pos.z, l = sqrtf(dx * dx + dz * dz) + 1e-3f, d = l - ps->giant_r;
    if (d > 85.0f || fabsf(ps->giant_at.y - a->pos.y) > 50.0f) return 0;
    if (pd->merc && dist2(hero, a->pos) > 50.0f * 50.0f) return 0; /* (first of all he follows Redbeard) */
    pd->flee_t = 0, pd->foe = 0, pd->talk = 0, pd->tq = 0;
    a->punch = a->cheer = a->hold2 = 0, a->dance = 0;
    if (d < 12.0f && !pd->post) { /* it comes too near: back */
        a->aim = 0;
        actor_update(a, w, -dx / l, -dz / l, 1, 0, dt);
        return 1;
    }
    actor_update(a, w, 0, 0, 0, 0, dt);
    f32 want = atan2f(-dz, dx);
    face(a, want, dt);
    pd->shoot_t -= dt;
    a->aim = MIN(1.0f, a->aim + dt * 4);
    if (pd->shoot_t > 0 || a->aim < 0.9f || fabsf(wrap_pi(want - a->yaw)) > 0.3f) return 1;
    int mg = pd->armed == 5;
    f32 own = npc_weapon_cool(pd), side = frnd(-0.5f, 0.5f) * ps->giant_r;
    pd->shoot_t = mg ? MG_NPC_COOL : own > 0 ? own : frnd(1.4f, 2.6f);
    if (mg && rnd() % 14 == 0) pd->shoot_t = frnd(1.2f, 2.2f); /* (short bursts) */
    Vec3 muzzle = v3_add(actor_hand(a), v3(cosf(a->yaw) * 1.6f, 0.3f, -sinf(a->yaw) * 1.6f));
    Vec3 to = v3(ps->giant_at.x - dx / l * ps->giant_r * 0.7f - dz / l * side, ps->giant_at.y + frnd(14.0f, 36.0f), ps->giant_at.z - dz / l * ps->giant_r * 0.7f + dx / l * side);
    if (world_raycast(w, muzzle, to) < 0.97f) { pd->giant_no = frnd(2.0f, 4.0f); return 1; } /* (a house between) */
    event(ps, PEV_SHOT, i, muzzle, to, 0);
    ps->giant_dmg += mg ? 0.05f : pd->armed == 7 ? 5.0f : 0.35f;
    ps->giant_by = i, pd->giant_t = 8.0f;
    return 1;
}

/* berserker: runs at the nearest person (or Redbeard), punches or shoots, shouts all the time */
static void rampage(Peds *ps, int i, const World *w, Vec3 hero, Car *car, f32 dt) {
    Ped *pd = &ps->p[i];
    Actor *a = &pd->a;
    pd->shout_t -= dt;
    if (pd->shout_t <= 0) {
        pd->shout_t = frnd(1.5f, 3.5f);
        event(ps, PEV_SHOUT, i, a->pos, a->pos, 0);
    }
    int tgt = -1;
    /* a brawler (an angry driver) goes for Redbeard's car if he is in one; berserkers leave cars alone */
    Vec3 hp = car ? car->pos : hero;
    int hero_ok = (!car || (pd->brawl_t > 0 && !pd->berserk)) && !ps->hero_safe; /* (not while he shops) */
    f32 best = (hero_ok && dist2(hp, a->pos) < (pd->brawl_t > 0 ? 80.0f : 30.0f) * (pd->brawl_t > 0 ? 80.0f : 30.0f)) ? dist2(hp, a->pos) : 1e30f;
    for (int k = 0; k < MAX_PEDS && pd->berserk; k++) {
        const Ped *o = &ps->p[k];
        if (k == i || !o->active || o->state == PED_DEAD || o->state == PED_FLY) continue;
        f32 d = dist2(o->a.pos, a->pos);
        if (d < best && d < 45.0f * 45.0f) { best = d; tgt = k; }
    }
    a->punch = MAX(0.0f, a->punch - dt * 3);
    if (best > 1e29f) { /* nobody around: storm along the pavement */
        Vec3 t = w->walk[pd->wi];
        f32 dx = t.x - a->pos.x, dz = t.z - a->pos.z, dl = sqrtf(dx * dx + dz * dz) + 1e-3f;
        if (dl < 2.0f) advance(pd, w);
        actor_update(a, w, dx / dl, dz / dl, 1, 0, dt);
        return;
    }
    Vec3 tp = tgt >= 0 ? ps->p[tgt].a.pos : hp;
    if (pd->armed) {
        fight(ps, i, w, tp, tgt, car, dt);
        return;
    }
    f32 dx = tp.x - a->pos.x, dz = tp.z - a->pos.z, dl = sqrtf(dx * dx + dz * dz) + 1e-3f;
    pd->shoot_t -= dt;
    if (pd->shoot_t > 0.35f && dl < 12.0f && !pd->berserk) { /* between punches: keep a little distance, circle round */
        keep_ring(ps, i, w, tp, 5.5f + (f32)(i % 3), 0, dt);
        a->punch = MAX(0.0f, a->punch - dt * 3);
        return;
    }
    if (dl > (tgt < 0 && car ? 4.4f : 3.2f)) { /* a car is wider than a person; arm's length, not inside him */
        f32 k = pd->demo ? 0.7f : MELEE_PACE; /* round 67: an activist's fists come at a walk (they were too hard) */
        actor_update(a, w, dx / dl * k, dz / dl * k, !pd->demo, 0, dt);
    } else {
        actor_update(a, w, 0, 0, 0, 0, dt);
        f32 keep = tgt < 0 && car ? 3.8f : 2.8f;
        if (dl < keep && fabsf(tp.y - a->pos.y) <= MELEE_UP) { /* don't stand inside him / the car */
            a->pos.x = tp.x - dx / dl * keep;
            a->pos.z = tp.z - dz / dl * keep;
            a->vel.x = a->vel.z = 0;
        }
        face(a, atan2f(-dz, dx), dt);
        if (pd->shoot_t <= 0 && fabsf(tp.y - a->pos.y) <= MELEE_UP) { /* punch */
            pd->shoot_t = (pd->berserk ? 1.8f : pd->demo ? frnd(2.4f, 3.4f) : frnd(1.4f, 2.2f)) * (pd->demo ? 1.0f : MELEE_CD); /* punch, then back off */
            if (pd->berserk && tgt >= 0 && (rnd() % 6) == 0 && !TESTENV("BRW_BERSERK")) pd->berserk = 0; /* calms down */
            a->punch = 1.0f;
            if (tgt >= 0) {
                g_attacker = i;
                peds_hurt(ps, tgt, 1, v3(dx / dl, 0, dz / dl), 12.0f);
                g_attacker = -1;
            } else {
                event(ps, PEV_PUNCH, i, a->pos, hero, 1);
            }
        }
    }
}

/* the dynamite activist: marches and chants like the demonstrators; with Redbeard close by he stops and shouts that
 * he hates him; attacked or taunted he charges, shouting, and blows himself up when he reaches him.
 * Returns 1 when it has handled the pedestrian this frame. */
void peds_bomber_blow(Peds *ps, int i) {
    Ped *pd = &ps->p[i];
    if (!pd->active || !pd->bomber || pd->state == PED_DEAD) return;
    pd->bomber = 0;
    event(ps, PEV_BOOM, i, pd->a.pos, pd->a.pos, 0);
    peds_npc_src = 1;
    peds_hurt(ps, i, 99, v3(0, 0, 0), 30.0f);
    peds_npc_src = 0;
}

static int bomber_update(Peds *ps, int i, const World *w, Vec3 hero, Car *car, f32 dt) {
    Ped *pd = &ps->p[i];
    Actor *a = &pd->a;
    f32 dx = hero.x - a->pos.x, dz = hero.z - a->pos.z, d = sqrtf(dx * dx + dz * dz) + 1e-3f;
    if (pd->bomber == 3) { /* 20-12: the race's - to and fro across the road, arms up, shouting; Redbeard close: he charges */
        if (d < 26.0f && fabsf(hero.y - a->pos.y) < 6.0f) { pd->bomber = 2, pd->bomb_t = 0; return 1; }
        Vec3 sd = v3(sinf(pd->goal_yaw), 0, cosf(pd->goal_yaw)); /* (across: goal_yaw is the road's direction as a yaw) */
        Vec3 to = v3_add(pd->goal, v3_scale(sd, pd->bomb_t > 0 ? 11.0f : -11.0f));
        f32 tx = to.x - a->pos.x, tz = to.z - a->pos.z, tl = sqrtf(tx * tx + tz * tz) + 1e-3f;
        if (tl < 1.5f) pd->bomb_t = pd->bomb_t > 0 ? -1.0f : 1.0f;
        actor_update(a, w, tx / tl, tz / tl, 0, 0, dt);
        face(a, atan2f(-tz, tx), dt);
        a->cheer = 0.6f + 0.4f * sinf(ps->age * 6.0f + i);
        pd->shout_t -= dt;
        if (pd->shout_t <= 0 && d < 90.0f) {
            pd->shout_t = frnd(2.0f, 3.5f);
            event(ps, PEV_SHOUT, i, a->pos, a->pos, 0);
        }
        return 1;
    }
    if (pd->bomber == 2) {
        pd->bomb_t += dt;
        if (pd->racebomb && (d > 40.0f || pd->bomb_t > 6.0f)) { /* (the race's: he missed - back across the road) */
            pd->bomber = 3, pd->bomb_t = 1.0f;
            return 0;
        }
        if (d > 120.0f || pd->bomb_t > 40.0f) { /* lost him: back to marching */
            pd->bomber = 1;
            pd->bomb_t = 5.0f;
            return 0;
        }
        actor_update(a, w, dx / d, dz / d, 1, 0, dt);
        face(a, atan2f(-dz, dx), dt);
        a->cheer = 1.0f; /* arms in the air */
        pd->shout_t -= dt;
        if (pd->shout_t <= 0) {
            pd->shout_t = frnd(1.6f, 2.4f);
            event(ps, PEV_SHOUT, i, a->pos, a->pos, 0);
        }
        if (d < (car ? 4.6f : 2.8f) && fabsf(hero.y - a->pos.y) < 5.0f) { /* got him: BOOM */
            pd->bomber = 0;
            event(ps, PEV_BOOM, i, a->pos, a->pos, 1);
            peds_npc_src = 1; /* (his own bang: not a kill for Redbeard - it counted towards the police) */
            peds_hurt(ps, i, 99, v3(-dx / d, 0, -dz / d), 30.0f);
            peds_npc_src = 0;
        }
        return 1;
    }
    if (d < 16.0f && (d < 9.0f || world_raycast(w, v3_add(a->pos, v3(0, 3, 0)), v3_add(hero, v3(0, 3, 0))) >= 0.98f)) {
        actor_update(a, w, 0, 0, 0, 0, dt); /* stops, faces him, shakes his fist */
        face(a, atan2f(-dz, dx), dt);
        a->cheer = 0.5f + 0.5f * sinf(ps->age * 7.0f);
        pd->shout_t -= dt;
        if (pd->shout_t <= 0) {
            pd->shout_t = frnd(2.6f, 4.0f);
            event(ps, PEV_SHOUT, i, a->pos, a->pos, 0);
        }
        return 1;
    }
    a->cheer = 0;
    pd->bomb_t -= dt;
    if (pd->bomb_t <= 0) { /* marching alone: a slogan now and then */
        pd->bomb_t = frnd(7, 11);
        event(ps, PEV_CHANT, i, a->pos, a->pos, 0);
    }
    return 0;
}

/* a boss stuck near Redbeard (Shadow Redbeard, Basil-Brine): the pavement point 15-50 from him that is nearest Redbeard (-1: none) */
static int unstick_spot(const World *w, Vec3 at, Vec3 hero) {
    int best = -1;
    f32 bd = 1e18f;
    for (int q = 0; q < w->nwalk; q++) {
        Vec3 c = w->walk[q];
        f32 ex = c.x - at.x, ez = c.z - at.z, e2 = ex * ex + ez * ez;
        if (e2 < 15.0f * 15.0f || e2 > 50.0f * 50.0f || fabsf(c.y - at.y) > 25.0f) continue;
        f32 hx = c.x - hero.x, hz = c.z - hero.z, h2 = hx * hx + hz * hz;
        if (h2 < 12.0f * 12.0f) continue; /* (not right on top of him) */
        if (h2 < bd) bd = h2, best = q;
    }
    return best;
}

/* 16-12: Shadow Redbeard. Far from Redbeard (or on another level: the Ice Planet, the space base) he just glides along the
 * ground straight at him - nobody sees it, and he never gets stuck behind a house or drowns in the sea; close by he walks for
 * real (walls, the stuck detour) at a quarter of Redbeard's walking speed and strikes with his sword when he is in reach. */
#define SHADOW_STICK 0.48f /* (0.25 of the walking speed: 3.75/s - about 5 minutes across the island; 17-12: 15 % faster; 22-12: 0.29 -> 0.4 -> 0.48) */
#define SHADOW_WALL_CD 9.0f   /* 22-12: a wall of fire at most this often ... */
#define SHADOW_WALL_MIN 7.0f  /* ... when Redbeard is between these far away */
#define SHADOW_WALL_MAX 42.0f
#define SHADOW_NEAR 120.0f
#define SHADOW_REACH 3.6f
#define SHADOW_STUN_R 24.0f     /* the shock waves: tried within this of Redbeard, */
#define SHADOW_STUN_CD 15.0f    /* at most this often, */
#define SHADOW_STUN_FIRST 6.0f
#define SHADOW_STUN_UP 1.5f     /* after gathering power this long */
#define SHADOW_WINDUP 0.7f /* (the sword held up before it comes down) */
/* 18-12: a boss turns on a pirate (or anyone) who hit him, when that one is nearer than Redbeard (or Redbeard is far
 * off) - -1: Redbeard */
static int boss_target(Peds *ps, int i, Vec3 hero, f32 dt) {
    Ped *pd = &ps->p[i];
    if (pd->boss_foe_t <= 0 || !pd->foe) return -1;
    pd->boss_foe_t -= dt;
    int k = pd->foe - 1;
    const Ped *o = &ps->p[k];
    if (k == i || !o->active || o->state == PED_DEAD || o->hp <= 0 || o->riding || o->held) { pd->boss_foe_t = 0; return -1; }
    f32 dk = dist2(o->a.pos, pd->a.pos), dh = dist2(hero, pd->a.pos);
    if (dk > 45.0f * 45.0f || fabsf(o->a.pos.y - pd->a.pos.y) > 10.0f) return -1;
    return dk < dh || pd->pal || dh > 30.0f * 30.0f ? k : -1;
}
static void boss_strike_ped(Peds *ps, int i, int k) { /* his sword on a pirate: down he goes, flying */
    Vec3 f = v3_sub(ps->p[k].a.pos, ps->p[i].a.pos);
    f.y = 0;
    f = v3_norm(f);
    g_attacker = i;
    peds_hurt(ps, k, 99, f, 22.0f);
    g_attacker = -1;
    if (TESTENV("BRW_LOGBOSSFOE")) LOG("boss %d strikes ped %d (post %d, hp now %d)", i, k, ps->p[k].post, ps->p[k].hp);
}

/* an event boss and somebody up on a roof / a platform (or on the way up a ladder): to the ladder that leads there, and up it.
 * 1: it moved him. Out of its reach for a while (a wall in the way): the walk's own way for a bit */
#define LAD_STICK 0.7f /* (actor.c: a ladder is only grabbed from 0.6 up) */
static u32 g_lazy_frame;
static int boss_ladder(Peds *ps, int i, const World *w, Vec3 hero, f32 dt) {
    static f32 try_t[MAX_PEDS], ban_t[MAX_PEDS];
    Actor *a = &ps->p[i].a;
    f32 dy = hero.y - a->pos.y;
    if (a->on_ladder) { /* up - or down again when he has gone down */
        Vec3 o = w->lad_out[a->on_ladder - 1];
        f32 s = dy < -5.0f ? 1.0f : -1.0f;
        try_t[i] = 0;
        a->cheer = 0;
        actor_update(a, w, o.x * s, o.z * s, 0, 0, dt);
        if (!a->on_ladder && TESTENV("BRW_LOGBOSSLAD")) LOG("boss %d off the ladder at %.0f %.1f %.0f", i, a->pos.x, a->pos.y, a->pos.z);
        return 1;
    }
    if ((ban_t[i] -= dt) > 0) return 0;
    if (dy < 4.0f || !a->on_ground) { try_t[i] = MAX(0.0f, try_t[i] - dt); return 0; }
    int best = -1;
    f32 bc = 130.0f;
    for (int l = 0; l < w->nlad; l++) {
        Vec3 b = w->lad_bot[l], t = w->lad_top[l];
        if (w->lad_down[l] || fabsf(b.y - a->pos.y) > 4.0f || t.y < a->pos.y + 3.0f || t.y > hero.y + 8.0f) continue;
        f32 c = v3_dist_xz(a->pos, b) + 1.5f * v3_dist_xz(t, hero) + 3.0f * fabsf(t.y - hero.y);
        if (c < bc) bc = c, best = l;
    }
    if (best < 0) return 0;
    if ((try_t[i] += dt) > 12.0f) { try_t[i] = 0, ban_t[i] = 10.0f; return 0; }
    Vec3 b = w->lad_bot[best], o = w->lad_out[best];
    f32 x = a->pos.x - b.x, z = a->pos.z - b.z, depth = x * o.x + z * o.z, side = -x * o.z + z * o.x, mx, mz;
    if (depth > 0 && depth < 6.0f && fabsf(side) < 1.6f) mx = -o.x, mz = -o.z; /* in front of it: at the rungs */
    else { /* to the spot in front of it (from behind: round its side first) */
        f32 off = depth < 1.0f && fabsf(side) < 5.0f ? (side < 0 ? -6.0f : 6.0f) : 0.0f;
        mx = b.x + o.x * 4.0f - o.z * off - a->pos.x, mz = b.z + o.z * 4.0f + o.x * off - a->pos.z;
        f32 l = sqrtf(mx * mx + mz * mz) + 1e-3f;
        mx /= l, mz /= l;
    }
    if (TESTENV("BRW_LOGBOSSLAD") && (g_lazy_frame % 60) == 0) LOG("boss %d to ladder %d: depth %.1f side %.1f, at %.1f (its foot %.1f), try %.1f", i, best, depth, side, a->pos.y, b.y, try_t[i]);
    actor_update(a, w, mx * LAD_STICK, mz * LAD_STICK, 0, 0, dt);
    if (a->on_ladder && TESTENV("BRW_LOGBOSSLAD")) LOG("boss %d climbs ladder %d (to %.1f, Redbeard at %.1f)", i, best, w->lad_top[best].y, hero.y);
    return 1;
}

static void shadow_walk(Peds *ps, int i, const World *w, Vec3 hero, Car *car, f32 dt) {
    if (ps->time_k > 0.01f && ps->time_k < 1.0f) dt /= ps->time_k; /* (17-12: slow time does not slow him) */
    Ped *pd = &ps->p[i];
    Actor *a = &pd->a;
    a->tint = SHADOW_TINT;
    a->dance = 0, a->sit = 0, a->hold2 = 0, a->aim = 0;
    if (pd->reload_t <= 0) a->cheer = 0;
    pd->hostile = 1; /* (the cannon, his pirates and his soldiers go for him) */
    pd->flee_t = 0, pd->talk = 0, pd->wait = 0;
    pd->armed = 3;
    a->punch = MAX(0.0f, a->punch - dt * 2.0f);
    pd->shoot_t -= dt;
    int tgt = boss_target(ps, i, hero, dt); /* 18-12: a pirate who hit him, nearer than Redbeard */
    if (tgt >= 0) hero = ps->p[tgt].a.pos, car = NULL;
    f32 dx = hero.x - a->pos.x, dz = hero.z - a->pos.z, d = sqrtf(dx * dx + dz * dz) + 1e-3f, dy = hero.y - a->pos.y;
    f32 want = atan2f(-dz, dx);
    if (d > SHADOW_NEAR || fabsf(dy) > 30.0f) { /* far: glide over the ground (not drawn out there) */
        f32 step = 15.0f * SHADOW_STICK * BOSS_SPEED_K * dt; /* (actor.c WALK_SPEED 15) */
        if (d > 2.0f) {
            a->pos.x += dx / d * step;
            a->pos.z += dz / d * step;
        }
        f32 th;
        GroundHit g;
        if (world_ground(w, a->pos.x, a->pos.z, a->pos.y + 6.0f, &g) && g.y > a->pos.y - 8.0f) a->pos.y = g.y; /* (a bridge, a floor) */
        else if (world_terrain(w, a->pos.x, a->pos.z, &th, NULL)) a->pos.y = th;
        a->yaw = want;
        a->on_ladder = 0;
        a->vel = v3(0, 0, 0);
        a->on_ground = 1;
        a->speed = d > 2.0f ? 15.0f * SHADOW_STICK : 0.0f; /* (the legs still walk: PC draws people out to 200) */
        actor_animate(a, dt);
        pd->prog_t = 0, pd->prog_pos = a->pos;
        return;
    }
    face(a, want, dt);
    if (ps->hero_safe && tgt < 0) { /* he is in a shop / a menu: wait */
        actor_update(a, w, 0, 0, 0, 0, dt);
        pd->reload_t = 0, a->cheer = 0;
        return;
    }
    { /* his stun: the arms up, the power gathers round him (Ped.charge: shadow.c draws it), then shock waves run out over the ground -
       * whoever they reach is frozen. He stands still meanwhile, and catches his breath after */
        static f32 stun_cd = SHADOW_STUN_FIRST, stun_up, rest;
        static int stun_i = -1;
        if (stun_i != i) stun_i = i, stun_cd = TESTENV("BRW_SHADOW_STUN") ? 1.0f : SHADOW_STUN_FIRST, stun_up = rest = 0;
        stun_cd -= dt;
        if (stun_up > 0 && !pd->charge) stun_up = 0, stun_cd = 4.0f; /* (knocked over: broken) */
        if (stun_up <= 0 && rest <= 0 && stun_cd <= 0 && pd->reload_t <= 0 && tgt < 0 && d < SHADOW_STUN_R && fabsf(dy) < 6.0f && a->on_ground)
            stun_up = SHADOW_STUN_UP, stun_cd = SHADOW_STUN_CD, pd->charge = 1;
        if (stun_up > 0 || rest > 0) {
            actor_update(a, w, 0, 0, 0, 0, dt);
            a->cheer = stun_up > 0 ? 1.0f : 0.0f;
            rest -= dt;
            if (stun_up > 0 && (stun_up -= dt) <= 0) {
                a->cheer = 0, a->punch = 1.0f, pd->charge = 0, rest = 1.6f;
                ps->shadow_shock = 1, ps->shock_at = a->pos;
            }
            return;
        }
    }
    if (pd->reload_t <= 0 && boss_ladder(ps, i, w, hero, dt)) return;
    f32 k = d > SHADOW_REACH ? SHADOW_STICK : 0.0f; /* walk at him (a quarter of his speed) */
    actor_update(a, w, dx / d * k, dz / d * k, 0, 0, dt);
    { /* 17-12 (shot into a house he stayed stuck in it): not getting nearer for 6 s - he vanishes and turns up on the
       * pavement a little way off, on Redbeard's side */
        static f32 st_t, st_d;
        static int st_i = -1;
        if (st_i != i) st_i = i, st_t = 0, st_d = d;
        if (d < st_d - 3.0f || d < SHADOW_REACH + 4.0f) st_t = 0, st_d = d;
        else if ((st_t += dt) > 6.0f && w->nwalk) {
            int best = unstick_spot(w, a->pos, hero);
            if (best >= 0) {
                LOG("shadow: stuck at %.0f %.1f %.0f for 6 s - on to %.0f %.1f %.0f", a->pos.x, a->pos.y, a->pos.z, w->walk[best].x, w->walk[best].y, w->walk[best].z);
                a->pos = v3_add(w->walk[best], v3(0, 0.3f, 0));
                a->vel = v3(0, 0, 0);
            }
            st_t = 0, st_d = 1e9f;
        }
    }
    int reach = d < SHADOW_REACH + (car ? 1.6f : 0.4f) && fabsf(dy) < 4.0f;
    if (car && d < 9.5f && fabsf(dy) < 5.0f && pd->state == PED_WALK) { /* 17-12 (you could just run him over): a car coming
        * at him - one quick blow before it touches him, and it blows up (drive.c PEV_STAB SHADOW_HIT) */
        face(a, want, 1.0f);
        a->cheer = 0;
        a->punch = 1.0f;
        pd->reload_t = 0;
        pd->shoot_t = 1.8f;
        if (!ps->hero_safe) event(ps, PEV_STAB, i, a->pos, hero, SHADOW_HIT);
        return;
    }
    if (pd->reload_t > 0) { /* the sword goes up over his head first (you can see it coming and step away) ... */
        a->cheer = 1.0f;
        if ((pd->reload_t -= dt) <= 0) { /* ... then down: one blow - if he is still in reach */
            a->cheer = 0;
            a->punch = 1.0f;
            if (d < SHADOW_REACH + (car ? 2.4f : 0.8f) && fabsf(dy) < 4.0f) { if (tgt >= 0) boss_strike_ped(ps, i, tgt); else event(ps, PEV_STAB, i, a->pos, hero, SHADOW_HIT); }
        }
    } else if (pd->shoot_t <= 0 && reach) {
        pd->shoot_t = 1.8f;
        pd->reload_t = SHADOW_WINDUP;
    }
    { /* 22-12: at range a swing of the sword sends a wall of fire at Redbeard (shadow.c): the sword up, a lunge, down */
        static f32 wall_cd = 1.5f, wall_up;
        static int wall_i = -1;
        if (wall_i != i) wall_i = i, wall_cd = 1.5f, wall_up = 0;
        wall_cd -= dt;
        if (wall_up > 0) {
            a->cheer = 1.0f;
            if ((wall_up -= dt) <= 0) {
                a->cheer = 0, a->punch = 1.0f;
                if (pd->state == PED_WALK && !ps->hero_safe) ps->shadow_wall = 1, ps->wall_at = a->pos, ps->wall_to = hero;
            }
        } else if (wall_cd <= 0 && pd->reload_t <= 0 && tgt < 0 && !ps->hero_safe && pd->state == PED_WALK && d > SHADOW_WALL_MIN && d < SHADOW_WALL_MAX &&
                   fabsf(dy) < 6.0f && world_raycast(w, v3_add(a->pos, v3(0, 2.5f, 0)), v3_add(hero, v3(0, 2.5f, 0))) >= 0.98f) {
            wall_cd = SHADOW_WALL_CD, wall_up = 0.6f; /* (the sword held up: you see it coming) */
        }
    }
}

/* 17-12: Basil-Brine (brine.c). He only is a figure near Redbeard (brine.c glides him along as numbers further off).
 * He chases by turns: a walk (half the walking speed), then a run (80 % of the running speed: a running Redbeard still gets away,
 * a walking one does not) - and he runs whenever he sees Redbeard (near, nothing in between). In reach: the sword up over his
 * head, then down (PEV_STAB BRINE_HIT: brine_strike throws Redbeard up and a little away). A car coming at him: one quick blow,
 * the car jumps. While Ped.charge (brine.c: his fire ring) he stands with his arms up, shaking. Slow time slows him too. */
#define BRINE_WALK_K 0.5f
#define BRINE_RUN_K 0.8f
#define BRINE_SEE 60.0f     /* he sees Redbeard this far (and nothing in between) */
#define BRINE_REACH 3.6f
#define BRINE_WINDUP 0.7f   /* (the sword held up before it comes down; 21-12: attacks too fast - 0.55 -> 0.7) */
#define BRINE_BLOW_T 2.1f   /* (between his blows: 21-12 1.6 -> 2.1) */
static f32 g_brine_look;    /* (only one Basil-Brine: the next look round for Redbeard) */
static int g_brine_sees;
static void brine_walk(Peds *ps, int i, const World *w, Vec3 hero, Car *car, f32 dt) {
    Ped *pd = &ps->p[i];
    Actor *a = &pd->a;
    a->dance = 0, a->sit = 0, a->hold2 = 0, a->aim = 0;
    if (pd->reload_t <= 0 && !pd->charge) a->cheer = 0;
    pd->hostile = 1; /* (the cannon, his pirates and his soldiers go for him) */
    pd->flee_t = 0, pd->talk = 0, pd->wait = 0;
    pd->armed = 3;
    a->punch = MAX(0.0f, a->punch - dt * 2.0f);
    pd->shoot_t -= dt;
    int tgt = boss_target(ps, i, hero, dt); /* 18-12: a pirate who hit him, nearer than Redbeard */
    if (tgt >= 0) hero = ps->p[tgt].a.pos, car = NULL;
    f32 dx = hero.x - a->pos.x, dz = hero.z - a->pos.z, d = sqrtf(dx * dx + dz * dz) + 1e-3f, dy = hero.y - a->pos.y;
    f32 want = atan2f(-dz, dx);
    face(a, want, dt);
    if (pd->charge) { /* the fire ring is coming (brine.c): he stands, arms up, shaking - you see it and run */
        pd->reload_t = 0;
        a->cheer = 1.0f;
        actor_update(a, w, 0, 0, 0, 0, dt);
        a->yaw = want + 0.09f * sinf(ps->age * 47.0f);
        return;
    }
    if ((ps->hero_safe || pd->pal) && tgt < 0) { /* he is in a shop / a menu: wait */
        actor_update(a, w, 0, 0, 0, 0, dt);
        pd->reload_t = 0, a->cheer = 0;
        return;
    }
    if ((g_brine_look -= dt) <= 0) { /* does he see Redbeard? (3 times a second) */
        g_brine_look = 0.33f;
        int was = g_brine_sees;
        g_brine_sees = d < BRINE_SEE && fabsf(dy) < 12.0f &&
                       world_raycast(w, v3_add(a->pos, v3(0, 3.0f, 0)), v3_add(hero, v3(0, 2.0f, 0))) >= 1.0f;
        if (TESTENV("BRW_LOGBRINE") && was != g_brine_sees) LOG("brine: %s him (%.1f away)", g_brine_sees ? "sees" : "lost", d);
    }
    if (pd->reload_t <= 0 && boss_ladder(ps, i, w, hero, dt)) return;
    if ((pd->run_t -= dt) <= 0) { /* the next spell: a run after a walk, a walk after a run */
        pd->running = !pd->running;
        pd->run_t = pd->running ? frnd(3.0f, 5.0f) : frnd(5.0f, 8.0f);
        if (TESTENV("BRW_LOGBRINE")) LOG("brine: %s for %.1f s (%.1f away)", pd->running ? "runs" : "walks", pd->run_t, d);
    }
    int run = pd->running || g_brine_sees;
    f32 k = d > BRINE_REACH ? (run ? BRINE_RUN_K : BRINE_WALK_K) : 0.0f;
    actor_update(a, w, dx / d * k, dz / d * k, run, 0, dt);
    { /* stuck (a house between them): not getting nearer for 6 s - on to the pavement a little way off, on Redbeard's side */
        static f32 st_t, st_d;
        static int st_i = -1;
        if (st_i != i) st_i = i, st_t = 0, st_d = d;
        if (d < st_d - 3.0f || d < BRINE_REACH + 4.0f) st_t = 0, st_d = d;
        else if ((st_t += dt) > 6.0f && w->nwalk) {
            int best = unstick_spot(w, a->pos, hero);
            if (best >= 0) {
                LOG("brine: stuck at %.0f %.1f %.0f for 6 s - on to %.0f %.1f %.0f", a->pos.x, a->pos.y, a->pos.z, w->walk[best].x, w->walk[best].y, w->walk[best].z);
                a->pos = v3_add(w->walk[best], v3(0, 0.3f, 0));
                a->vel = v3(0, 0, 0);
            }
            st_t = 0, st_d = 1e9f;
        }
    }
    if (TESTENV("BRW_BRINE_NOSWORD")) return; /* (test: only the fire ring) */
    if (car && d < 7.5f && fabsf(dy) < 5.0f && pd->shoot_t <= 0) { /* a car coming at him: a quick blow, the car jumps (brine_strike) */
        face(a, want, 1.0f);
        a->cheer = 0;
        a->punch = 1.0f;
        pd->reload_t = 0;
        pd->shoot_t = 1.6f;
        event(ps, PEV_STAB, i, a->pos, hero, BRINE_HIT);
        return;
    }
    if (pd->reload_t > 0) { /* the sword goes up over his head first (you can see it coming and step away) ... */
        a->cheer = 1.0f;
        if ((pd->reload_t -= dt) <= 0) { /* ... then down: one blow - if he is still in reach */
            a->cheer = 0;
            a->punch = 1.0f;
            if (d < BRINE_REACH + 0.8f && fabsf(dy) < 4.0f) { if (tgt >= 0) boss_strike_ped(ps, i, tgt); else event(ps, PEV_STAB, i, a->pos, hero, BRINE_HIT); }
        }
    } else if (pd->shoot_t <= 0 && d < BRINE_REACH + 0.4f && fabsf(dy) < 4.0f) {
        pd->shoot_t = BRINE_BLOW_T;
        pd->reload_t = BRINE_WINDUP;
    }
}

/* 21-12, test (BRW_SHOWCASE): a row in front of p facing yaw - an islander with a spear, a knight, the king, Basil - standing still */
void peds_showcase(Peds *ps, Vec3 p, f32 yaw) {
    Vec3 sd = v3(sinf(yaw), 0, cosf(yaw));
    for (int k = 0; k < 4; k++) {
        int s = peds_spawn_army(ps, v3_add(p, v3_scale(sd, (k - 1.5f) * 4.0f)), yaw, 50, k == 2 ? -1 : 0);
        if (s < 0) continue;
        Ped *pd = &ps->p[s];
        Vec3 q = pd->a.pos;
        if (k == 0 && g_isl0 >= 0) pd->a = ps->kind[g_isl0], pd->armed = 13, pd->shield = 4;
        if (k == 3 && g_bas0 >= 0) pd->a = ps->kind[g_bas0], pd->shield = 3;
        pd->a.pos = q, pd->a.yaw = yaw;
    }
}
int peds_spawn_army(Peds *ps, Vec3 p, f32 yaw, int hp, int kind) {
    if (g_kni0 < 0 || g_nkni < 2) return -1;
    int slot = free_street_slot(ps, p);
    if (slot < 0) return -1;
    Ped *pd = &ps->p[slot];
    if (pd->active && pd->demo_gid) ps->dg[pd->demo_gid - 1].ok = 0;
    reset_ped(pd, &ps->kind[kind < 0 ? g_kni0 : g_kni0 + 1 + kind % (g_nkni - 1)]); /* (kind < 0: the king himself, bigger) */
    if (kind < 0) pd->a.draw_scale = 1.35f, pd->a.draw_wide = 1.0f, pd->voice = VG_KNG;
    pd->active = 1;
    pd->army = 1;
    pd->a.speed_mul = ARMY_MARCH;
    if (kind >= 0) pd->voice = VG_RID;
    pd->a.pos = p;
    pd->a.yaw = yaw;
    pd->goal = p;
    pd->goal_yaw = yaw;
    pd->hp = pd->hp0 = hp;
    pd->armed = 3; /* (swords) */
    pd->shield = kind < 0 ? 2 : 1; /* 21-12: the knights' shield, the king's own */
    pd->dmg_mul = 0.6f; /* (19-12 (3): too hard - their blows 40 % softer) */
    pd->hostile = 0;
    return slot;
}

int peds_spawn_mob(Peds *ps, int kind, Vec3 p, f32 yaw, int hp, int armed, int big, f32 dmg) {
    static const char *drv[3] = {"pm", "sb", "vb"};
    /* 21-12, the mine's caves: 4 a knight, 5 Basil, 6 one of Basil's men, 7 an islander, 8 the king */
    int k = kind == 3 ? g_skel : kind == 4 && g_nkni > 1 ? g_kni0 + 1 + (int)(rnd() % (u32)(g_nkni - 1)) : kind == 5 ? g_bas0
          : kind == 6 && g_nbas > 0 ? g_bas0 + (int)(rnd() % (u32)g_nbas) : kind == 7 && g_nisl > 0 ? g_isl0 + (int)(rnd() % (u32)g_nisl)
          : kind == 8 ? g_kni0 : kind >= 4 ? -1 : kind_of_driver(ps, drv[kind % 3]);
    if (k < 0) return -1;
    int slot = free_street_slot(ps, p);
    if (slot < 0) return -1;
    Ped *pd = &ps->p[slot];
    if (pd->active && pd->demo_gid) ps->dg[pd->demo_gid - 1].ok = 0;
    reset_ped(pd, &ps->kind[k]);
    pd->active = 1;
    pd->mob = 1;
    pd->fac = (u8)(1 + (kind < 4 ? FAC_PYRAMID : kind == 7 ? FAC_ISLANDER : kind == 5 || kind == 6 ? FAC_BASIL : FAC_KNIGHT));
    pd->a.pos = p;
    pd->a.yaw = yaw;
    pd->armed = armed;
    if (big) make_big(pd, 1);
    pd->rich = 0; /* (the wave's chest or safe is the reward - also after make_big) */
    pd->hp = pd->hp0 = hp; /* (19-12: as dungeon.c says - big figs' x3 made the boss ~75 punches) */
    pd->dmg_mul = dmg;
    pd->hostile = 1, pd->berserk = 1;
    pd->shoot_t = 1.2f + 0.3f * (f32)(slot % 4); /* (a moment before the first shot / blow) */
    if (armed == 3 || armed == 13) pd->shield = kind == 4 ? 1 : kind == 8 ? 2 : kind == 5 || kind == 6 ? 3 : kind == 7 ? 4 : 0;
    if (kind == 8) pd->a.draw_scale = 1.35f, pd->a.draw_wide = 1.0f;
    return slot;
}
int peds_spawn_fare(Peds *ps, const World *w, int king, Vec3 p, f32 yaw) {
    int k = king ? g_kni0 : g_adm0, slot = free_street_slot(ps, p);
    if (k < 0 || slot < 0) return -1;
    Ped *pd = &ps->p[slot];
    if (pd->active && pd->demo_gid) ps->dg[pd->demo_gid - 1].ok = 0;
    reset_ped(pd, &ps->kind[k]);
    pd->active = 1, pd->nohurt = 1;
    pd->voice = king ? VG_KNG : VG_ADM;
    pd->tq = TQ_TAXI;
    pd->a.pos = pd->goal = p, pd->a.yaw = pd->goal_yaw = yaw;
    peds_rejoin_walk(ps, w, slot);
    return slot;
}
int peds_spawn_guide(Peds *ps, const char *driver, Vec3 p, f32 yaw) {
    int k = kind_of_driver(ps, driver);
    int slot = free_street_slot(ps, p);
    if (k < 0 || slot < 0) return -1;
    Ped *pd = &ps->p[slot];
    if (pd->active && pd->demo_gid) ps->dg[pd->demo_gid - 1].ok = 0;
    reset_ped(pd, &ps->kind[k]);
    pd->active = 1;
    pd->guide = 1;
    pd->nohurt = 1;
    pd->a.pos = p;
    pd->a.yaw = yaw;
    return slot;
}
/* 19-12: Rødskæg Børnehave (kindergarten.c) - kind 0: one of Redbeard's children (his figure, a baby face, 40 % tall), 1: the pedagogue */
int peds_spawn_nursery(Peds *ps, int kind, Vec3 p, f32 yaw) {
    if (kind == 0 ? !g_hero_base.model : g_paed < 0) return -1;
    int slot = free_street_slot(ps, p);
    if (slot < 0) return -1;
    Ped *pd = &ps->p[slot];
    if (pd->active && pd->demo_gid) ps->dg[pd->demo_gid - 1].ok = 0;
    reset_ped(pd, kind == 0 ? &g_hero_base : &ps->kind[g_paed]);
    pd->active = 1;
    pd->nursery = (u8)(kind + 1);
    pd->nohurt = 1;
    pd->a.pos = p, pd->a.yaw = yaw;
    pd->goal = p, pd->goal_yaw = yaw;
    if (kind == 0) {
        for (int e = 0; e < EXPR_COUNT; e++) pd->a.face_tex[e] = peds_baby_face(e == EXPR_BLINK);
        pd->a.draw_scale = 0.4f;
        pd->a.speed_mul = 0.45f;
    }
    return slot;
}
void peds_clear_nursery(Peds *ps) {
    for (int i = 0; i < MAX_STREET; i++)
        if (ps->p[i].active && ps->p[i].nursery) ps->p[i].active = 0, ps->p[i].nursery = 0;
}

void peds_clear_mobs(Peds *ps) {
    for (int i = 0; i < MAX_STREET; i++) {
        Ped *pd = &ps->p[i];
        if (pd->active && (pd->mob || pd->guide)) {
            peds_clear_dead_near(ps, pd->a.pos, 120.0f);
            pd->active = 0, pd->mob = pd->guide = 0;
        }
    }
}

static int boss_slot(Peds *ps, Vec3 p) { /* a street slot for a boss: a free one, else the ordinary pedestrian furthest away */
    int slot = -1;
    f32 far = -1;
    for (int i = 0; i < MAX_STREET; i++) {
        Ped *pd = &ps->p[i];
        if (!pd->active) return i;
        if (pd->shadow || pd->goblin || pd->zombie || pd->army || pd->mob || pd->guide || pd->nursery || pd->merc || pd->cop || pd->post || pd->demo || pd->squad || pd->held || pd->freed || pd->raider || pd->band) continue;
        f32 d = dist2(pd->a.pos, p);
        if (d > far) { far = d; slot = i; }
    }
    return slot;
}

int peds_spawn_brine(Peds *ps, Vec3 p, f32 yaw, int hp) {
    if (g_bas0 < 0 || !g_nbas) return -1;
    int slot = boss_slot(ps, p);
    if (slot < 0) return -1;
    Ped *pd = &ps->p[slot];
    if (pd->active && pd->demo_gid) ps->dg[pd->demo_gid - 1].ok = 0;
    reset_ped(pd, &ps->kind[g_bas0]); /* (Basil the Bat Lord's own walking figure: circuit3's guy1) */
    pd->active = 1;
    pd->shadow = 2;
    pd->voice = VG_BAS;
    pd->a.pos = p;
    pd->a.yaw = yaw;
    pd->hp = hp;
    pd->hp0 = BRINE_HP;
    pd->shield = 3; /* 21-12: Basil's shield */
    pd->armed = 3;
    pd->hostile = 1;
    pd->rich = 10; /* (beaten: 10 gold coins in a ring round him, as Shadow Redbeard's 8) */
    pd->shoot_t = 1.0f;
    pd->running = 0, pd->run_t = frnd(2.0f, 4.0f);
    g_brine_look = 0, g_brine_sees = 0;
    return slot;
}

/* his two glowing eyes: on the face, from the neck bone (the head turns with the neck) - in the figure's space x is forward,
 * y up, z to the side */
#define BRINE_EYE_FWD 0.75f
#define BRINE_EYE_UP 0.95f
#define BRINE_EYE_SIDE 0.22f
int peds_brine_eyes(const Peds *ps, int i, Vec3 eye[2]) {
    const Ped *pd = &ps->p[i];
    const Actor *a = &pd->a;
    if (!pd->active || pd->shadow != 2 || pd->state == PED_DEAD) return 0;
    if (pd->state != PED_WALK) return 0; /* (tumbling / lying: the face is somewhere else - no eyes) */
    Mat4 m = actor_matrix(a);
    int nb = a->b_upright[2];
    Vec3 n = nb >= 0 ? v3(a->bones[nb].m[12], a->bones[nb].m[13], a->bones[nb].m[14]) : v3(0, 3.0f, 0);
    for (int s = 0; s < 2; s++) eye[s] = m4_point(&m, v3_add(n, v3(BRINE_EYE_FWD, BRINE_EYE_UP, s ? BRINE_EYE_SIDE : -BRINE_EYE_SIDE)));
    return 1;
}

/* 19-12: the islanders' chief (chief.c) - walks at Redbeard (a walk, never a run), stands 12-18 off and throws lightning */
#define CHIEF_WALK_K 0.45f
#define CHIEF_KEEP 14.0f   /* he stops this far off */
#define CHIEF_RANGE 42.0f  /* he throws from this far */
#define CHIEF_WINDUP 0.8f  /* arms up, the lightning gathering (you see it coming) */
static f32 g_chief_look;
static int g_chief_sees;
static void chief_walk(Peds *ps, int i, const World *w, Vec3 hero, f32 dt) {
    Ped *pd = &ps->p[i];
    Actor *a = &pd->a;
    a->dance = 0, a->sit = 0, a->hold2 = 0, a->aim = 0;
    pd->hostile = 1;
    pd->flee_t = 0, pd->talk = 0, pd->wait = 0;
    pd->armed = 0;
    a->punch = MAX(0.0f, a->punch - dt * 2.0f);
    pd->shoot_t -= dt;
    int tgt = boss_target(ps, i, hero, dt);
    if (tgt >= 0) hero = ps->p[tgt].a.pos;
    f32 dx = hero.x - a->pos.x, dz = hero.z - a->pos.z, d = sqrtf(dx * dx + dz * dz) + 1e-3f, dy = hero.y - a->pos.y;
    f32 want = atan2f(-dz, dx);
    face(a, want, dt);
    if ((ps->hero_safe || pd->pal) && tgt < 0) { actor_update(a, w, 0, 0, 0, 0, dt); pd->reload_t = 0, a->cheer = 0, pd->charge = 0; return; }
    if (pd->reload_t <= 0 && boss_ladder(ps, i, w, hero, dt)) return;
    if ((g_chief_look -= dt) <= 0) {
        g_chief_look = 0.33f;
        g_chief_sees = d < CHIEF_RANGE && fabsf(dy) < 14.0f && world_raycast(w, v3_add(a->pos, v3(0, 3.0f, 0)), v3_add(hero, v3(0, 2.0f, 0))) >= 1.0f;
    }
    if (pd->reload_t > 0) { /* arms up, the lightning gathering in his hands (chief.c draws it while Ped.charge) ... */
        a->cheer = 1.0f, pd->charge = 1;
        actor_update(a, w, 0, 0, 0, 0, dt);
        if ((pd->reload_t -= dt) <= 0) { /* ... then it flies */
            a->cheer = 0, pd->charge = 0;
            a->punch = 1.0f;
            Vec3 from = v3_add(a->pos, v3(0, 4.2f, 0)), to = v3_add(hero, v3(0, 2.2f, 0));
            if (tgt >= 0) {
                g_attacker = i;
                peds_hurt(ps, tgt, ps->p[tgt].zombie ? 99 : 1, v3_norm(v3(dx, 0, dz)), ps->p[tgt].zombie ? 22.0f : 12.0f);
                g_attacker = -1;
                event(ps, PEV_STAB, i, from, to, CHIEF_BOLT_VIS);
            } else event(ps, PEV_STAB, i, from, to, CHIEF_BOLT);
        }
        return;
    }
    a->cheer = 0, pd->charge = 0;
    if (pd->shoot_t <= 0 && g_chief_sees) { pd->shoot_t = frnd(2.8f, 3.8f); pd->reload_t = CHIEF_WINDUP; return; }
    f32 k = d > CHIEF_KEEP + 4.0f || !g_chief_sees ? CHIEF_WALK_K : 0.0f;
    actor_update(a, w, dx / d * k, dz / d * k, 0, 0, dt);
    { /* stuck: as Basil-Brine */
        static f32 st_t, st_d;
        static int st_i = -1;
        if (st_i != i) st_i = i, st_t = 0, st_d = d;
        if (d < st_d - 3.0f || d < CHIEF_KEEP + 6.0f) st_t = 0, st_d = d;
        else if ((st_t += dt) > 6.0f && w->nwalk) {
            int best = unstick_spot(w, a->pos, hero);
            if (best >= 0) a->pos = v3_add(w->walk[best], v3(0, 0.3f, 0)), a->vel = v3(0, 0, 0);
            st_t = 0, st_d = 1e9f;
        }
    }
}
/* 19-12: the Blacktron mutant - lives by the Blacktron base on the Ice Planet. Comes for Redbeard only when he is near
 * (MUT_SEE) and never further than MUT_LEASH from home (nor off the planet): else he walks home. Slow; only his fist - one blow and
 * Redbeard is down (SHADOW_HIT: armour takes it, GIGA-Redbeard just a bonk, a car is smashed). */
#define MUT_WALK_K 0.3f
#define MUT_SEE 34.0f
#define MUT_LEASH 110.0f
#define MUT_REACH 3.3f
#define MUT_WINDUP 0.55f
static Vec3 g_mut_home;
static void mutant_walk(Peds *ps, int i, const World *w, Vec3 hero, f32 dt) {
    Ped *pd = &ps->p[i];
    Actor *a = &pd->a;
    a->dance = 0, a->sit = 0, a->hold2 = 0, a->aim = 0, a->cheer = 0;
    pd->hostile = 1;
    pd->flee_t = 0, pd->talk = 0, pd->wait = 0;
    pd->armed = 0;
    a->punch = MAX(0.0f, a->punch - dt * 2.5f);
    pd->shoot_t -= dt;
    int tgt = boss_target(ps, i, hero, dt);
    if (tgt >= 0) hero = ps->p[tgt].a.pos;
    f32 dx = hero.x - a->pos.x, dz = hero.z - a->pos.z, d = sqrtf(dx * dx + dz * dz) + 1e-3f, dy = hero.y - a->pos.y;
    f32 hx = hero.x - g_mut_home.x, hz = hero.z - g_mut_home.z;
    int hunt = (tgt >= 0 || !(ps->hero_safe || pd->pal)) && hero.y > 300.0f && d < (tgt >= 0 ? MUT_SEE + 20.0f : MUT_SEE) && fabsf(dy) < 10.0f && hx * hx + hz * hz < MUT_LEASH * MUT_LEASH;
    static f32 look_t;
    if (tgt < 0 && (!hunt || (ps->hero_safe || pd->pal)) && (look_t -= dt) <= 0) { /* 19-12: he goes for the Ice Planet people near him too */
        look_t = 0.5f;
        f32 best = MUT_SEE * MUT_SEE;
        for (int k = 0; k < MAX_STREET; k++) {
            const Ped *o = &ps->p[k];
            if (k == i || o->state == PED_DEAD || o->hp <= 0 || !ice_person(ps, w, k)) continue;
            f32 ox = o->a.pos.x - a->pos.x, oz = o->a.pos.z - a->pos.z, gx = o->a.pos.x - g_mut_home.x, gz = o->a.pos.z - g_mut_home.z;
            if (ox * ox + oz * oz < best && gx * gx + gz * gz < MUT_LEASH * MUT_LEASH && fabsf(o->a.pos.y - a->pos.y) < 10.0f)
                best = ox * ox + oz * oz, pd->foe = k + 1, pd->boss_foe_t = 10.0f;
        }
    }
    if (TESTENV("BRW_LOGMUTANT") && (g_lazy_frame % 30) == 0) LOG("mutant: hunt %d (tgt %d safe %d d %.1f dy %.1f home %.1f)", hunt, tgt, (ps->hero_safe || pd->pal), d, dy, sqrtf(hx * hx + hz * hz));
    if (pd->reload_t > 0) { /* the fist drawn back ... */
        face(a, atan2f(-dz, dx), dt);
        actor_update(a, w, 0, 0, 0, 0, dt);
        if ((pd->reload_t -= dt) <= 0) { /* ... and it lands */
            a->punch = 1.0f;
            if (d < MUT_REACH + 1.2f && fabsf(dy) < 4.0f) {
                if (tgt >= 0) boss_strike_ped(ps, i, tgt);
                else if (hunt) event(ps, PEV_STAB, i, a->pos, hero, SHADOW_HIT);
            }
            if (TESTENV("BRW_LOGMUTANT")) LOG("mutant: a punch %.1f away (target %d, hunting %d)", d, tgt, hunt);
        }
        return;
    }
    if (hunt) {
        face(a, atan2f(-dz, dx), dt);
        if (d < MUT_REACH && pd->shoot_t <= 0) { pd->reload_t = MUT_WINDUP, pd->shoot_t = 1.6f; a->punch = 0.4f; return; }
        f32 k = d > MUT_REACH - 0.6f ? MUT_WALK_K : 0.0f;
        actor_update(a, w, dx / d * k, dz / d * k, 0, 0, dt);
        return;
    }
    f32 ex = g_mut_home.x - a->pos.x, ez = g_mut_home.z - a->pos.z, e = sqrtf(ex * ex + ez * ez) + 1e-3f;
    if (e > 5.0f) { face(a, atan2f(-ez, ex), dt); actor_update(a, w, ex / e * MUT_WALK_K, ez / e * MUT_WALK_K, 0, 0, dt); } /* home again */
    else actor_update(a, w, 0, 0, 0, 0, dt);
}
int peds_spawn_mutant(Peds *ps, Vec3 p, f32 yaw, int hp, Vec3 home) {
    if (g_mut < 0) return -1;
    int slot = boss_slot(ps, p);
    if (slot < 0) return -1;
    Ped *pd = &ps->p[slot];
    if (pd->active && pd->demo_gid) ps->dg[pd->demo_gid - 1].ok = 0;
    reset_ped(pd, &ps->kind[g_mut]);
    pd->active = 1;
    pd->shadow = 4;
    pd->a.pos = p;
    pd->a.yaw = yaw;
    pd->a.draw_scale = 1.15f; /* (a bit bigger than the others) */
    pd->hp = hp;
    pd->hp0 = MUTANT_HP;
    pd->hostile = 1;
    pd->rich = 10; /* (killed: 10 gold coins in a ring) */
    pd->shoot_t = 1.0f;
    g_mut_home = home;
    return slot;
}

/* 20-12: the treasure goblin's mind - potters about near where he came; Redbeard near (or a hit): runs away from him, snarling,
 * round what is in the way (goblin.c goblin_steer; it also makes him vanish after GOBLIN_FLEE s of it) */
static void goblin_walk(Peds *ps, int i, const World *w, Vec3 hero, f32 dt) {
    Ped *pd = &ps->p[i];
    Actor *a = &pd->a;
    a->dance = 0, a->sit = 0, a->hold2 = 0, a->aim = 0, a->punch = 0;
    pd->hostile = 0, pd->flee_t = 0, pd->talk = 0, pd->wait = 0, pd->armed = 0;
    f32 dx = a->pos.x - hero.x, dz = a->pos.z - hero.z, d = sqrtf(dx * dx + dz * dz) + 1e-3f;
    if (pd->goblin == 1 && ((d < 24.0f && fabsf(a->pos.y - hero.y) < 12.0f) || pd->hp < pd->hp0)) {
        pd->goblin = 2, pd->gob_t = 0;
        a->head_tex[0] = peds_goblin_face(2), a->head_tex[1] = peds_goblin_face(3);
    }
    if (pd->goblin == 2) {
        pd->gob_t += dt;
        f32 mx, mz;
        int jump = goblin_steer(w, a, hero, pd->gob_t, dt, &mx, &mz);
        face(a, atan2f(-mz, mx), dt);
        a->jump_mul = 1.3f, a->speed_mul = 1.016f; /* (a shade faster than a running Redbeard - 27: cut him off, corner him or shoot; a car catches him easily) */
        actor_update(a, w, mx, mz, 1, jump, dt);
        return;
    }
    f32 gx = pd->goal.x - a->pos.x, gz = pd->goal.z - a->pos.z, gl = sqrtf(gx * gx + gz * gz);
    if (gl < 1.5f || (pd->gob_t -= dt) <= 0) {
        pd->gob_t = frnd(2.0f, 4.0f);
        f32 an = frnd(0.0f, 6.2831853f), r = frnd(3.0f, 9.0f);
        pd->goal = v3(pd->home.x + cosf(an) * r, a->pos.y, pd->home.z - sinf(an) * r);
        gx = pd->goal.x - a->pos.x, gz = pd->goal.z - a->pos.z, gl = sqrtf(gx * gx + gz * gz);
    }
    face(a, atan2f(-gz, gx), dt);
    a->speed_mul = 0.55f;
    if (gl > 1.0f) actor_update(a, w, gx / gl, gz / gl, 0, 0, dt);
    else actor_update(a, w, 0, 0, 0, 0, dt);
}

/* ---- zombies (zombie.c: how many, the far ones, cars, the voices) ---- */
#define ZOM_EYE_FWD 0.66f
#define ZOM_EYE_SIDE 0.19f
#define ZOM_HP 4          /* twice the others' */
#define ZOM_SEE 60.0f
#define ZOM_WALK 0.36f    /* slow: anyone who runs gets away */
#define ZOM_BASE_R 95.0f  /* they keep out of the pirates' base (all shot there) */
static int in_base(const World *w, Vec3 p, f32 r) { return v3_dist2_xz(w->base_c, p) < r * r && fabsf(p.y - w->base_c.y) < 40.0f; }
static void make_zombie(Peds *ps, Ped *pd) { /* (keeps where he stands) */
    Vec3 pos = pd->a.pos;
    f32 yaw = pd->a.yaw;
    reset_ped(pd, &ps->kind[g_zom]);
    pd->a.pos = pos, pd->a.yaw = yaw;
    pd->active = 1, pd->zombie = 1;
    pd->hp = pd->hp0 = ZOM_HP;
    pd->hostile = pd->berserk = 1; /* (the pirates, the police and the soldiers go for it) */
    pd->home = pos;
    pd->wi = nearest_walk(ps->last_w, pos), pd->dir = (rnd() & 1) ? 1 : -1;
}
int peds_spawn_zombie(Peds *ps, Vec3 p, f32 yaw, f32 rise) {
    if (g_zom < 0 || !ps->last_w) return -1;
    int slot = -1;
    for (int i = POST_END; i < MAX_PEDS && slot < 0; i++) if (!ps->p[i].active) slot = i; /* (their own places first) */
    if (slot < 0) slot = boss_slot(ps, p);
    if (slot < 0) return -1;
    Ped *pd = &ps->p[slot];
    if (pd->active && pd->demo_gid) ps->dg[pd->demo_gid - 1].ok = 0;
    pd->a.pos = p, pd->a.yaw = yaw;
    make_zombie(ps, pd);
    pd->rise_t = rise;
    return slot;
}
/* may this one be bitten at all? (the event bosses too - they bite back, and never become one) */
static int zombie_food(const Peds *ps, int k) {
    const Ped *o = &ps->p[k];
    return o->active && (o->state == PED_WALK || o->state == PED_LIE) && o->hp > 0 && !o->zombie && !o->goblin && !o->mob && !o->guide &&
           !o->nursery && !o->nohurt && !o->skuddi && !o->seated && !o->riding && !o->held && o->frozen_t <= 0 && o->slimed_t <= 0 && !seller_safe(ps, k);
}
/* bitten to death: he gets up again as one of them (never a pirate, a soldier or anyone special); 0: he just dies */
static int zombie_turn(Peds *ps, int k) {
    Ped *pd = &ps->p[k];
    if (peds_loyal(ps, k) || ((pd->cop || pd->medic) && !pd->bait) || pd->shadow || pd->army || pd->big || pd->raider || pd->bomber || ps->nzombie >= ps->zombie_max) return 0;
    int post = pd->post, sv = post && serves(ps->last_w, post - 1);
    event(ps, PEV_DIE, k, pd->a.pos, pd->a.pos, 0);
    if (post) post_gone(ps, post), ps->post_ped[post - 1] = 0;
    if (pd->demo_gid) ps->dg[pd->demo_gid - 1].ok = 0;
    f32 roll = (rnd() & 1) ? 1.5707963f : -1.5707963f;
    make_zombie(ps, pd);
    ps->nzombie++;
    pd->state = PED_LIE, pd->roll = roll, pd->timer = 2.5f;
    if (post) pd->zpost = post, pd->zserve = (u8)sv, pd->home = ps->last_w->posts[post - 1].pos;
    if (sv) ps->post_shut[post - 1] = 1;
    LOG("zombie: ped %d is one now at %.0f %.0f (post %d, shop %d; %d of %d)", k, pd->a.pos.x, pd->a.pos.z, post - 1, sv, ps->nzombie, ps->zombie_max);
    return 1;
}
int peds_shop_shut(const Peds *ps, const World *w, Vec3 p) {
    for (int k = 0; k < w->nposts && k < MAX_POSTS; k++)
        if (ps->post_shut[k] && v3_dist2_xz(w->posts[k].pos, p) < 9.0f * 9.0f && fabsf(w->posts[k].pos.y - p.y) < 6.0f) return 1;
    return 0;
}
static void zombie_walk(Peds *ps, int i, const World *w, Vec3 hero, Car *car, f32 dt) {
    Ped *pd = &ps->p[i];
    Actor *a = &pd->a;
    a->dance = 0, a->sit = 0, a->aim = 0, a->cheer = 0;
    a->hold2 = 0.85f + 0.12f * sinf(ps->age * 1.7f + (f32)i); /* both arms out in front of it */
    a->punch = MAX(0.0f, a->punch - dt * 2.0f);
    a->speed_mul = 1.0f;
    pd->flee_t = 0, pd->talk = 0, pd->wait = 0, pd->armed = 0, pd->foe = 0;
    pd->hostile = pd->berserk = 1;
    pd->zbite_t -= dt;
    if (pd->rise_t > 0) { pd->rise_t -= dt; actor_update(a, w, 0, 0, 0, 0, dt); return; }
    if ((pd->zlook_t -= dt) <= 0) { /* who is nearest (and to be seen)? */
        pd->zlook_t = frnd(0.5f, 0.8f);
        int cand[3] = {0, 0, 0}, was = pd->zfoe;
        f32 cd[3] = {ZOM_SEE * ZOM_SEE, ZOM_SEE * ZOM_SEE, ZOM_SEE * ZOM_SEE};
        int inb = in_base(w, a->pos, ZOM_BASE_R);
        for (int k = -1; k < MAX_PEDS; k++) {
            if (k < 0 ? (ps->hero_safe || car != NULL || peds_pal_fac(FAC_ZOMBIE)) : !zombie_food(ps, k)) continue; /* (dressed as one of them: left alone) */
            Vec3 o = k < 0 ? hero : ps->p[k].a.pos;
            f32 d = dist2(o, a->pos);
            if (d >= cd[2] || fabsf(o.y - a->pos.y) > 7.0f || (!inb && in_base(w, o, ZOM_BASE_R) && d > 14.0f * 14.0f)) continue;
            if (pd->zserve && dist2(o, pd->home) > 30.0f * 30.0f) continue;
            int at = 2;
            while (at > 0 && d < cd[at - 1]) cd[at] = cd[at - 1], cand[at] = cand[at - 1], at--;
            cd[at] = d, cand[at] = k < 0 ? -1 : k + 1;
        }
        pd->zfoe = 0;
        for (int c = 0; c < 3 && !pd->zfoe && cand[c]; c++) {
            Vec3 o = cand[c] < 0 ? hero : ps->p[cand[c] - 1].a.pos;
            if (cd[c] < 5.0f * 5.0f || world_raycast(w, v3_add(a->pos, v3(0, 3.6f, 0)), v3_add(o, v3(0, 3.6f, 0))) > 0.96f) pd->zfoe = cand[c];
        }
        if (pd->zfoe > 0 && pd->zfoe != was && cd[0] < 14.0f * 14.0f) { /* some see it coming and run */
            Ped *o = &ps->p[pd->zfoe - 1];
            if (!o->post && !o->armed && !o->bait && !o->shadow && !o->army && o->flee_t <= 0 && !peds_loyal(ps, pd->zfoe - 1) && !o->tq && (rnd() % 3u) == 0) { o->flee_t = frnd(3, 5); event(ps, PEV_FLEE, pd->zfoe - 1, o->a.pos, o->a.pos, 0); }
        }
    }
    int k = pd->zfoe - 1;
    if (pd->zfoe > 0 && !zombie_food(ps, k)) pd->zfoe = 0;
    if (pd->zfoe < 0 && (ps->hero_safe || car || peds_pal_fac(FAC_ZOMBIE))) pd->zfoe = 0;
    Vec3 to;
    f32 stop = 0.5f, pace = ZOM_WALK;
    if (pd->zfoe) {
        to = pd->zfoe < 0 ? hero : ps->p[k].a.pos;
        f32 dx = to.x - a->pos.x, dz = to.z - a->pos.z, d = sqrtf(dx * dx + dz * dz) + 1e-3f;
        f32 reach = pd->zfoe > 0 && ps->p[k].post && serves(w, ps->p[k].post - 1) ? 5.0f : 2.7f; /* (over the counter) */
        if (d < reach && fabsf(to.y - a->pos.y) < 4.0f) {
            face(a, atan2f(-dz, dx), dt);
            actor_update(a, w, 0, 0, 0, 0, dt);
            pd->prog_t = 0;
            if (pd->zbite_t > 0) return;
            pd->zbite_t = 1.0f;
            a->punch = 1.0f;
            if (pd->zfoe < 0) { event(ps, PEV_STAB, i, a->pos, hero, 1); return; }
            Ped *o = &ps->p[k];
            if (o->hp <= 1 && zombie_turn(ps, k)) { pd->zfoe = 0, pd->zlook_t = 1.0f; return; }
            g_attacker = i;
            peds_hurt(ps, k, 1, v3(0, 0, 0), 0);
            g_attacker = -1;
            if (o->shadow && TESTENV("BRW_LOGZOMBIE")) LOG("zombie: %d bites boss %d (hp %d)", i, o->shadow, o->hp);
            if (o->active && o->hp > 0 && o->state == PED_WALK && !o->armed && !o->shadow && !o->army) o->stun_t = 1.1f, o->flee_t = 0; /* (held fast) */
            return;
        }
        stop = 0;
    } else if (pd->zgoal_on) {
        to = pd->zgoal, stop = 3.0f;
    } else if (pd->zserve) {
        to = pd->home, stop = 5.0f; /* (hangs about his shop) */
    } else { /* along the pavements, like the living - but never into the base */
        to = w->walk[pd->wi];
        if (dist2(to, a->pos) < 3.0f * 3.0f || dist2(to, a->pos) > 60.0f * 60.0f) {
            if (dist2(to, a->pos) > 60.0f * 60.0f) pd->wi = nearest_walk(w, a->pos);
            else advance(pd, w);
            if (in_base(w, w->walk[pd->wi], ZOM_BASE_R) && v3_dist2_xz(w->walk[pd->wi], w->base_c) < v3_dist2_xz(a->pos, w->base_c)) {
                pd->dir = -pd->dir;
                advance(pd, w), advance(pd, w);
            }
            to = w->walk[pd->wi];
        }
    }
    f32 dx = to.x - a->pos.x, dz = to.z - a->pos.z, d = sqrtf(dx * dx + dz * dz) + 1e-3f;
    if (d <= stop) { actor_update(a, w, 0, 0, 0, 0, dt); return; }
    if ((pd->prog_t += dt) > 1.5f) { /* not getting anywhere: round it, to one side and then the other */
        if (dist2(a->pos, pd->prog_pos) < 1.2f * 1.2f) {
            pd->detour_t = 1.6f, pd->detour_side = pd->detour_side == 1 ? -1 : 1, pd->detour_ang = frnd(1.1f, 1.9f) * (f32)pd->detour_side;
            if (!pd->zfoe && !pd->zserve && (rnd() & 1)) advance(pd, w);
        }
        pd->prog_t = 0, pd->prog_pos = a->pos;
    }
    dx /= d, dz /= d;
    if (pd->detour_t > 0) {
        pd->detour_t -= dt;
        f32 c = cosf(pd->detour_ang), s = sinf(pd->detour_ang), x = dx * c - dz * s;
        dz = dx * s + dz * c, dx = x;
    }
    pace *= 0.8f + 0.35f * MAX(0.0f, sinf(ps->age * 2.6f + (f32)i * 1.3f)); /* (it staggers along) */
    face(a, atan2f(-dz, dx), dt);
    actor_update(a, w, dx * pace, dz * pace, 0, 0, dt);
}
int peds_zombie_eyes(const Peds *ps, int i, Vec3 eye[2]) {
    const Ped *pd = &ps->p[i];
    const Actor *a = &pd->a;
    if (!pd->active || !pd->zombie || pd->state != PED_WALK || pd->rise_t > 1.0f || pd->frozen_t > 0 || a->b_head < 0 || !a->skel) return 0;
    Mat4 m = actor_matrix(a), hb = m4_mul(&m, &a->bones[a->b_head]);
    if (pd->rise_t > 0) hb.m[13] -= MIN(1.0f, pd->rise_t / 2.6f) * 5.2f; /* (still coming up: peds_draw) */
    f32 up = (0.05f + 0.64f) * 1.5f;
    for (int s = 0; s < 2; s++) eye[s] = m4_point(&hb, v3(ZOM_EYE_FWD, up, s ? ZOM_EYE_SIDE : -ZOM_EYE_SIDE));
    return 1;
}

/* a flame from a to b: who stands in it burns (not his own pirates, not the people in the shops) */
void peds_spit_fire(Peds *ps, Vec3 a, Vec3 b, int by) {
    Vec3 d = v3_sub(b, a);
    f32 l2 = v3_dot(d, d), l = sqrtf(l2) + 1e-3f;
    int npc0 = peds_npc_src;
    if (by >= 0) peds_npc_src = 1;
    for (int k = 0; k < MAX_PEDS; k++) {
        const Ped *o = &ps->p[k];
        if (k == by || !o->active || o->state != PED_WALK || peds_loyal(ps, k) || o->nursery || o->guide || o->medic || o->cop == 2 || (o->post && ps->last_w && serves(ps->last_w, o->post - 1))) continue;
        Vec3 q = v3_sub(v3_add(o->a.pos, v3(0, 1.8f, 0)), a);
        f32 t = v3_dot(q, d) / l2;
        if (t < 0.05f || t > 1.04f) continue;
        Vec3 off = v3_sub(q, v3_scale(d, t));
        f32 r = 1.3f + t * l * 0.06f;
        if (off.x * off.x + off.z * off.z < r * r && fabsf(off.y) < 3.5f) peds_ignite(ps, k);
    }
    peds_npc_src = npc0;
}
int peds_hero_inside(void) { return g_hero_in; }
void peds_set_giant(Peds *ps, int i, int on) {
    Ped *pd = &ps->p[i];
    if (on && !pd->big) make_big(pd, 1), pd->rich = 0;
    else if (!on && pd->big == 1) pd->big = 0, pd->a.draw_scale = pd->a.draw_wide = 0, pd->hp = MAX(1, pd->hp / 3);
}
void peds_bump(Peds *ps, int by, int k, Vec3 dir, f32 push) { /* no harm done - but he may take it badly */
    g_attacker = by;
    peds_hurt(ps, k, 0, dir, push);
    g_attacker = -1;
}
static int calm(const Peds *ps, int i) {
    const Ped *q = &ps->p[i];
    return i < MAX_STREET && q->active && q->state == PED_WALK && q->hp > 0 && !q->merc && !q->post && !q->squad && !q->hostile && !q->has_goal && !q->raider && !q->freed &&
           !q->shadow && !q->goblin && !q->noob && !q->zombie && !q->army && !q->mob && !q->guide && !q->nursery && !q->medic && !q->cop && !q->pcop && !q->convert && !q->band && !q->block && !q->bomber &&
           !q->berserk && !q->foe && !q->held && !q->riding && !q->seated && !q->skuddi && !q->a.sit && q->flee_t <= 0 && q->brawl_t <= 0 && q->argue_t <= 0 && q->slimed_t <= 0 && q->frozen_t <= 0;
}
int peds_ordinary(const Peds *ps, int i) {
    const Ped *q = &ps->p[i];
    return i < MAX_STREET && q->active && q->state != PED_DEAD && q->hp > 0 && !q->merc && !q->post && !q->squad && !q->has_goal && !q->raider && !q->freed && !q->shadow && !q->goblin && !q->noob &&
           !q->zombie && !q->army && !q->mob && !q->guide && !q->nursery && !q->medic && !q->cop && !q->convert && !q->band && !q->bomber && !q->riding && !q->seated && !q->skuddi;
}
int peds_calm_walker(const Peds *ps, int i) { return !ps->p[i].demo && calm(ps, i); }
int peds_marcher(const Peds *ps, int i) { return ps->p[i].demo && ps->p[i].demo != i + 1 && calm(ps, i); }

int peds_spawn_goblin(Peds *ps, Vec3 p, f32 yaw) {
    if (g_gob < 0) return -1;
    int slot = boss_slot(ps, p);
    if (slot < 0) return -1;
    Ped *pd = &ps->p[slot];
    if (pd->active && pd->demo_gid) ps->dg[pd->demo_gid - 1].ok = 0;
    reset_ped(pd, &ps->kind[g_gob]);
    pd->active = 1;
    pd->goblin = 1, pd->gob_t = 0;
    pd->a.pos = p, pd->a.yaw = yaw;
    pd->home = p, pd->goal = p;
    pd->a.draw_scale = 0.85f; /* (a little fellow) */
    pd->hp = pd->hp0 = GOBLIN_HP;
    pd->rich = 10; /* (caught: 10 gold coins in a ring) */
    return slot;
}

int peds_spawn_chief(Peds *ps, Vec3 p, f32 yaw, int hp) {
    int kind = kind_of_driver(ps, "tc"); /* (figure ID 61: the chief's driver figure on legs) */
    if (kind < 0) return -1;
    int slot = boss_slot(ps, p);
    if (slot < 0) return -1;
    Ped *pd = &ps->p[slot];
    if (pd->active && pd->demo_gid) ps->dg[pd->demo_gid - 1].ok = 0;
    reset_ped(pd, &ps->kind[kind]);
    pd->active = 1;
    pd->shadow = 3;
    pd->a.pos = p;
    pd->a.yaw = yaw;
    pd->hp = hp;
    pd->hp0 = CHIEF_HP;
    pd->hostile = 1;
    pd->rich = 6;
    pd->shoot_t = 2.0f;
    g_chief_look = 0, g_chief_sees = 0;
    return slot;
}

int peds_spawn_shadow(Peds *ps, Vec3 p) {
    if (!g_hero_base.model) return -1;
    int slot = boss_slot(ps, p);
    if (slot < 0) return -1;
    Ped *pd = &ps->p[slot];
    if (pd->active && pd->demo_gid) ps->dg[pd->demo_gid - 1].ok = 0;
    reset_ped(pd, &g_hero_base);
    pd->active = 1;
    pd->shadow = 1;
    pd->voice = VG_PIR;
    pd->a.pos = p;
    pd->a.tint = SHADOW_TINT;
    pd->hp = pd->hp0 = SHADOW_HP;
    pd->armed = 3;
    pd->hostile = 1;
    pd->rich = 8; /* (killed: 8 gold coins, spread out - 16-12) */
    pd->shoot_t = 1.0f;
    return slot;
}

int peds_shadow(const Peds *ps) {
    for (int i = 0; i < MAX_STREET; i++)
        if (ps->p[i].active && ps->p[i].shadow == 1 && ps->p[i].hp > 0) return i; /* (2 = Basil-Brine: brine.c) */
    return -1;
}

static void blockade_over(Peds *ps) { /* the banner is down: it counts as an attack - the sit-in is over */
    for (int k = 0; k < MAX_STREET; k++)
        if (ps->p[k].active && ps->p[k].block) {
            ps->p[k].block = 0, ps->p[k].a.sit = 0;
            if (k & 1) ps->p[k].flee_t = 2.5f, ps->p[k].demo = 0;
            else if (ps->p[k].armed == 12) ps->p[k].hostile = 1, ps->p[k].shoot_t = frnd(0.8f, 2.0f);
            else ps->p[k].brawl_t = frnd(10.0f, 15.0f);
            ps->p[k].hero_foe_t = 25.0f;
        }
}

int peds_sign_at(const Peds *ps, int i, Mat4 *m, struct Model **model) {
    const Ped *pd = &ps->p[i];
    if (!pd->active || pd->skuddi || !pd->sign || pd->sign > ps->nsign || !ps->sign[pd->sign - 1]) return 0;
    Vec3 h = actor_hand(&pd->a);
    f32 cy = cosf(pd->a.yaw), sy = sinf(pd->a.yaw);
    *m = (Mat4){{cy, 0, -sy, 0, 0, 1, 0, 0, sy, 0, cy, 0, h.x, h.y - 1.4f, h.z, 1}};
    *model = (struct Model *)ps->sign[pd->sign - 1];
    return 1;
}

int peds_banner_at(const Peds *ps, Mat4 *mo) {
    if (!ps->blk_on || !ps->banner || ps->blk_gone) return 0;
    GroundHit gh;
    const World *w = ps->last_w;
    f32 gy = w && world_ground(w, ps->blk_c.x, ps->blk_c.z, ps->blk_c.y + 3.0f, &gh) ? gh.y : ps->blk_c.y;
    Vec3 f = ps->blk_f, u = v3(0, 1, 0), sd = v3(-f.z, 0, f.x); /* model: x = facing (along the road), z = across */
    f32 t = ps->blk_down * 1.5f * ps->blk_fall, ct = cosf(t), st = sinf(t);
    Vec3 x = v3_add(v3_scale(f, ct), v3_scale(u, -st)), y = v3_add(v3_scale(u, ct), v3_scale(f, st));
    Vec3 o = v3(ps->blk_c.x, gy + 0.45f, ps->blk_c.z);
    *mo = (Mat4){{x.x, x.y, x.z, 0, y.x, y.y, y.z, 0, sd.x, sd.y, sd.z, 0, o.x, o.y, o.z, 1}};
    return 1;
}

void peds_banner_smashed(Peds *ps) {
    int stood = ps->blk_down <= 0;
    ps->blk_gone = 1, ps->blk_down = 1.0f;
    if (stood) blockade_over(ps);
}

void peds_update(Peds *ps, const World *w, Vec3 hero, Car *car, f32 dt) {
    g_lazy_frame++;
    g_hero_at = hero;
    if (ps->hero_safe) g_hero_in = 1; /* (in a shop's menu) */
    else if (g_lazy_frame % 15 == 0 || !g_hero_in) g_hero_in = !car && world_raycast(w, v3_add(hero, v3(0, 1.0f, 0)), v3_add(hero, v3(0, 22.0f, 0))) < 0.99f;
    if (ps->blk_on) { /* round 69: the blockade - over when nobody sits there any more; a car knocks the banner over */
        int any = 0;
        for (int k = 0; k < MAX_STREET; k++) any |= ps->p[k].active && ps->p[k].block;
        if (!any && dist2(ps->blk_c, hero) > 200.0f * 200.0f) ps->blk_on = 0;
        if (ps->blk_down > 0) ps->blk_down = MIN(1.0f, ps->blk_down + dt * 3.0f);
        else if (car && fabsf(car->speed) > 4.0f) {
            Vec3 d = v3_sub(car->pos, ps->blk_c);
            f32 along = d.x * ps->blk_f.x + d.z * ps->blk_f.z, side = fabsf(d.x * ps->blk_f.z - d.z * ps->blk_f.x);
            if (fabsf(along) < 3.5f && side < 6.0f && fabsf(d.y) < 4.0f) {
                ps->blk_down = 0.01f;
                if (TESTENV("BRW_LOGBLOCK")) LOG("blockade: the banner was knocked over (car speed %.1f)", car->speed);
                ps->blk_fall = car->speed * (car_forward(car).x * ps->blk_f.x + car_forward(car).z * ps->blk_f.z) >= 0 ? 1.0f : -1.0f;
                event(ps, PEV_BONK, -1, ps->blk_c, ps->blk_c, 20);
                blockade_over(ps);
            }
        }
    }
    g_ps_now = ps;
    ps->hero_at = hero;
    if (w != ps->last_w) { /* another world: the lane indices mean nothing there */
        peds_clear(ps);
        ps->last_w = w;
        ps->age = 0;
    }
    ps->age += dt;
    if (!w->nwalk || !ps->nkinds) {
        for (int i = 0; i < MAX_PEDS; i++) ps->p[i].active = 0;
        return;
    }
    for (int g = 0; g < 64; g++) ps->angry[g] -= dt;
    for (int f = 0; f < FAC_COUNT; f++) { if (g_grudge[f] > 0) g_grudge[f] -= dt; g_slip[f] = MAX(0.0f, g_slip[f] - dt * 0.05f); }
    g_slip_cd -= dt;
    if (g_hero_as) for (int g = 0; g < 64; g++) if (peds_pal_fac(peds_group_fac(g))) ps->angry[g] = 0;
    { /* even them out: a calm pedestrian far away in a crowd (or stuck in one place) goes and turns up somewhere else */
        static int rr;
        static Vec3 last[MAX_STREET];
        static f32 still[MAX_STREET];
        rr = (rr + 1) % MAX_STREET;
        Ped *q = &ps->p[rr];
        if (q->active && q->state == PED_WALK && !q->merc && !q->post && !q->squad && !q->demo && !q->hostile && !q->has_goal &&
            !(q->raider && q->raider != 4) && !q->freed && !q->shadow && !q->goblin && !q->zombie && !q->tq && !q->army && !q->mob && !q->guide && !q->nursery && !q->medic && !q->cop) { /* (a raid sets out as a crowd: all six were gone within a second) */
            f32 dh = dist2(q->a.pos, hero);
            still[rr] = dist2(q->a.pos, last[rr]) < 4.0f ? still[rr] + dt * MAX_STREET : 0;
            last[rr] = q->a.pos;
            int crowd = 0;
            for (int k = 0; k < MAX_STREET && dh > 150.0f * 150.0f; k++)
                crowd += k != rr && ps->p[k].active && dist2(ps->p[k].a.pos, q->a.pos) < 35.0f * 35.0f;
            if ((dh > 150.0f * 150.0f && crowd >= 4) || (dh > 110.0f * 110.0f && still[rr] > 25.0f)) {
                q->active = 0; /* respawned by the loop below */
                still[rr] = 0;
            }
        }
    }
    update_posts(ps, w, hero, dt);
    if (TESTENV("BRW_TEST_KILLROLE")) { /* test: kill the person at the nearest post of this role (at 5 s), log whether it is manned (every 10 s) */
        int role = atoi(TESTENV("BRW_TEST_KILLROLE")), bp = -1;
        f32 bd = 1e30f;
        for (int p = 0; p < w->nposts && p < MAX_POSTS; p++)
            if (w->posts[p].role == role && dist2(w->posts[p].pos, hero) < bd) bd = dist2(w->posts[p].pos, hero), bp = p;
        int was = (int)((ps->age - dt) / 10.0f), now_ = (int)(ps->age / 10.0f);
        if (bp >= 0 && ps->age >= 5.0f && ps->age - dt < 5.0f && ps->post_ped[bp] > 0) {
            LOG("killrole: killing ped %d at post %d (%.0f away)", ps->post_ped[bp] - 1, bp, sqrtf(bd));
            peds_hurt(ps, ps->post_ped[bp] - 1, 999, v3(0, 0, 0), 1);
        }
        if (bp >= 0 && was != now_) { int pi = ps->post_ped[bp] - 1;
            LOG("killrole: %.0f s: post %d manned %d (state %d, active %d), wait %.0f", ps->age, bp, pi >= 0, pi >= 0 ? ps->p[pi].state : -1, pi >= 0 ? ps->p[pi].active : -1, ps->post_wait[bp]); }
    }
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped *pd = &ps->p[i];
        if (pd->active && pd->vanish && pd->state != PED_WALK) { pd->active = 0; continue; } /* shattered with the ice */
        pd->pal = 0;
        if (pd->active && g_hero_as && !pd->zombie && peds_pal_fac(ped_fac(ps, w, pd))) /* he looks like one of them: nothing against him */
            pd->pal = 1, pd->hostile = 0, pd->pester_t = 0, pd->hero_foe_t = 0, pal_help(ps, w, i, hero, g_lazy_frame);
        else if (pd->active && pd->foe && ps->p[pd->foe - 1].pal && peds_loyal(ps, i)) pd->foe = 0, pd->help_t = 0; /* (his friends are not at each other) */
        if (pd->active && pd->foe && pd->post && (w->posts[pd->post - 1].pad & 32)) { /* Robin Hood's men: never after an event boss or the
                                                                                        * army (helping Redbeard, hit back, gang hunt) */
            const Ped *o = &ps->p[pd->foe - 1];
            if (o->shadow || o->army) pd->foe = 0, pd->hostile = 0, pd->help_t = 0;
        }
        if (pd->active && pd->armed != 6 && pd->state == PED_WALK && pd->a.pos.y > 300.0f && !(pd->post && seller_role(w->posts[pd->post - 1].role)) && !pd->merc && !pd->convert && !peds_loyal(ps, i) && !pd->demo && !pd->bomber && !peds_blacktron(ps, w, i))
            pd->armed = 6; /* round 55h: up on the Ice Planet the chainsaw is the only weapon (round 58: everybody up there has one) */
        if (pd->active && pd->state == PED_WALK && pd->a.pos.y > 300.0f) { /* round 58d: no fights among friends on the Ice Planet */
            int bt = peds_blacktron(ps, w, i);
            if (!bt && ice_person(ps, w, i)) { /* an Ice Planet person: never after Redbeard, never after another one (Blacktron: yes) */
                pd->hostile = pd->berserk = 0;
                pd->brawl_t = pd->taunt_t = pd->argue_t = 0;
                if (pd->foe && !peds_blacktron(ps, w, pd->foe - 1)) pd->foe = 0;
                if (!pd->foe && pd->armed == 6 && pd->flee_t <= 0 && !(pd->post && seller_role(w->posts[pd->post - 1].role)) &&
                    (((int)(ps->age * 60.0f) + i) % 15) == 0) { /* round 59: they go for a Blacktron close by themselves (not only when hit) */
                    f32 best = 34.0f * 34.0f;
                    for (int k = 0; k < MAX_PEDS; k++) {
                        const Ped *o = &ps->p[k];
                        if (!o->active || o->state != PED_WALK || o->hp <= 0 || !peds_blacktron(ps, w, k)) continue;
                        f32 dd = dist2(o->a.pos, pd->a.pos);
                        if (dd < best && fabsf(o->a.pos.y - pd->a.pos.y) < 8.0f) best = dd, pd->foe = k + 1;
                    }
                }
                if (pd->foe) { pd->talk = 0; pd->wait = 0; } /* (a chat does not keep them from the fight) */
            } else if (bt && pd->foe && peds_blacktron(ps, w, pd->foe - 1)) pd->foe = 0; /* Blacktron never after Blacktron */
        }
        pd->a.hold2 = pd->active && pd->armed == 6 && pd->state == PED_WALK && !pd->frozen_t ? 1.0f : 0.0f; /* (both hands on it) */
        if (pd->active && pd->foe && TESTENV("BRW_LOGICE") && ice_person(ps, w, i) && pd->hp > 0 && (int)ps->age != (int)(ps->age - dt)) {
            const Ped *f = &ps->p[pd->foe - 1];
            LOG("ice %d at %.0f %.0f -> foe %d (%s) %.1f away dy %.1f: v %.1f st %d det %.1f flee %.1f wait %.1f talk %d fst %d shoot %.2f hp %d",
                i, pd->a.pos.x, pd->a.pos.z, pd->foe - 1, peds_blacktron(ps, w, pd->foe - 1) ? "bt" : "-", sqrtf(dist2(f->a.pos, pd->a.pos)),
                f->a.pos.y - pd->a.pos.y, v3_len(v3(pd->a.vel.x, 0, pd->a.vel.z)), pd->state, pd->detour_t, pd->flee_t, pd->wait, pd->talk, f->state, pd->shoot_t, pd->hp);
        }
        if (pd->hero_foe_t > 0) pd->hero_foe_t -= dt;
        if (pd->hero_hit_t > 0) pd->hero_hit_t -= dt;
        if (pd->hero_start_t > 0) pd->hero_start_t -= dt;
        if (pd->hit_by_t > 0) pd->hit_by_t -= dt;
        if (pd->help_t > 0) pd->help_t -= dt;
        int behind = 0; /* far away behind the camera: nobody sees it go - its slot is reused in front of him */
        if (pd->active && i < MAX_STREET && !pd->merc && !pd->demo && !pd->squad && !pd->has_goal && !pd->seated && pd->state == PED_WALK) {
            Vec3 d = v3_sub(pd->a.pos, hero);
            f32 dd = d.x * d.x + d.z * d.z;
            behind = dd > 170.0f * 170.0f && (d.x * g_peds_view.x + d.z * g_peds_view.z) < -0.3f * sqrtf(dd);
        }
        if (pd->active && (pd->cop || (pd->raider && pd->raider != 4) || pd->freed || pd->shadow || pd->zombie || pd->army || pd->mob || pd->guide || pd->nursery || pd->racebomb || pd->goblin || pd->noob)) behind = 0; /* (raids.c sends raiders home itself; a freed pirate runs home) */
        if (i >= STREET_ON && i < MAX_STREET && !pd->active) continue; /* (3DS: fewer street people) */
        if (i < MAX_STREET && !(pd->active && (pd->merc || pd->cop || (pd->raider && pd->raider != 4) || pd->freed || pd->shadow || pd->zombie || pd->medic || pd->army || pd->mob || pd->guide || pd->nursery || pd->racebomb || pd->goblin || pd->noob)) && (!pd->active || behind || dist2(pd->a.pos, hero) > PED_DROP * PED_DROP)) {
            if (pd->active && pd->demo_gid) ps->dg[pd->demo_gid - 1].ok = 0;
            pd->active = 0;
            spawn(ps, pd, w, hero);
            continue;
        }
        if (!pd->active) continue;
        Actor *a = &pd->a;
        /* 18-12 (speed, GTA/Unreal-style update rate by distance): a plain walker far from him - every 2nd frame past 45, every 4th
         * past 90 (spread over the peds by index), with the time saved. Anyone in a fight, following him or placed from outside: always. */
        f32 dt_ = dt;
        if (pd->state == PED_WALK && !pd->hostile && !pd->foe && pd->hero_foe_t <= 0 && !pd->merc && !pd->cop && !pd->raider && !pd->freed
            && !pd->shadow && !pd->army && !pd->mob && !pd->guide && !pd->nursery && !pd->medic && !pd->seated && !pd->held && !pd->riding && !TESTENV("BRW_NOLAZY")) {
            f32 d2_ = dist2(a->pos, hero);
            int every = d2_ > 90.0f * 90.0f ? 4 : d2_ > 45.0f * 45.0f ? 2 : 1;
            if (every > 1 && ((g_lazy_frame + i) % every) != 0 && pd->lazy_dt < 0.1f) { pd->lazy_dt += dt; ps->lazy_skips++; continue; }
            dt_ = dt + pd->lazy_dt;
        }
        pd->lazy_dt = 0;
        f32 dt = dt_;
        if (pd->cheese_t > 0) pd->cheese_t -= dt, dt *= GUNN_SLOW; /* 22-12: in Ben Gunn's cheese: half speed, moving and attacking */
        pd->a.boss_k = pd->shadow == 4 ? BOSS_SPEED_K * 1.725f : pd->army ? BOSS_SPEED_K * ARMY_K : pd->shadow ? BOSS_SPEED_K : 0.0f; /* (the mutant half as fast again) */ /* 20-12: the event bosses 10 % faster */
        if (pd->slime_cd > 0) pd->slime_cd -= dt;
        if (pd->fire_t > 0) { /* 19-12: a boss on fire (peds_ignite): 1 every 2 s while it burns */
            pd->fire_t -= dt, pd->fire_cd -= dt;
            if (pd->state == PED_WALK && pd->fire_cd <= -1.0f) { pd->fire_cd = 1.0f; peds_hurt(ps, i, 1, v3(0, 0, 0), 0); }
            if (!pd->active) continue;
        }
        if (pd->mob && pd->state == PED_WALK && pd->slimed_t <= 0 && pd->frozen_t <= 0) { /* (19-12: burning / slimed / frozen - the usual
                                                                                * handling below; this skipped it: they walked on fire at full health) */ /* 19-12: a dungeon wave's enemy: at him, always */
            pd->flee_t = 0;
            { int dz = dance_zone(ps, pd); if (tough_dances(pd, dz)) { dance_here(ps, pd, w, dz, dt); continue; } } /* (1 in 4 dances) */
            a->dance = 0;
            if (pd->pal) { /* (one of their own: they only look at him) */
                pd->berserk = 0;
                if (pd->foe) { fight(ps, i, w, ps->p[pd->foe - 1].a.pos, pd->foe - 1, NULL, dt); pd->hostile = 0; continue; }
                a->aim = 0;
                face(a, atan2f(-(hero.z - a->pos.z), hero.x - a->pos.x), dt);
                actor_update(a, w, 0, 0, 0, 0, dt);
                continue;
            }
            pd->hostile = 1, pd->berserk = 1, pd->chase_t = 0;
            fight(ps, i, w, hero, -1, car, dt);
            pd->hostile = 1;
            continue;
        }
        if (pd->nursery && pd->state == PED_WALK) { /* 19-12: the kindergarten - to the spot kindergarten.c gives (goal), then face goal_yaw */
            pd->flee_t = 0, pd->hostile = 0;
            a->aim = 0;
            f32 dx = pd->goal.x - a->pos.x, dz = pd->goal.z - a->pos.z, dl = sqrtf(dx * dx + dz * dz) + 1e-3f;
            if (dl < 0.5f) { face(a, pd->goal_yaw, dt); actor_update(a, w, 0, 0, 0, pd->nursery == 3 && a->on_ground && (rnd() & 63) == 0, dt); } /* (3: excited at the glass - hops) */
            else actor_update(a, w, dx / dl * CLAMP(dl / 2.0f, 0.35f, 1.0f), dz / dl * CLAMP(dl / 2.0f, 0.35f, 1.0f), pd->nursery != 2 && dl > 4.0f, 0, dt);
            continue;
        }
        if (pd->guide && pd->state == PED_WALK) { /* 19-12: Johnny Thunder in the dungeon's hall - stands, turns to him */
            pd->flee_t = 0, pd->hostile = 0;
            f32 gx = hero.x - a->pos.x, gz = hero.z - a->pos.z;
            if (gx * gx + gz * gz < 40.0f * 40.0f) face(a, atan2f(-gz, gx), dt);
            a->aim = 0;
            actor_update(a, w, 0, 0, 0, 0, dt);
            continue;
        }
        if (pd->army && pd->state == PED_WALK && pd->flee_t <= 0) { /* 16-12: the knights' army (army.c) */
            pd->a.speed_mul = pd->hostile ? ARMY_CHARGE : ARMY_MARCH;
            if (pd->hostile && !car && boss_ladder(ps, i, w, hero, dt)) continue;
            if (pd->hostile) { /* near him: out of the ranks, at him */
                fight(ps, i, w, hero, -1, car, dt);
                pd->hostile = 1; /* (fight() drops it far away - army.c decides) */
            } else if (pd->foe && (pd->pal || ps->p[pd->foe - 1].zombie)) { /* (friends of the one in the king's clothes; a zombie that bit him) */
                pd->a.speed_mul = ARMY_CHARGE;
                fight(ps, i, w, ps->p[pd->foe - 1].a.pos, pd->foe - 1, NULL, dt);
                pd->hostile = 0;
                if (!pd->pal && (!ps->p[pd->foe - 1].active || ps->p[pd->foe - 1].hp <= 0)) pd->foe = 0;
            } else { /* marching: to his place in the ranks (army.c moves it), at a walk */
                f32 dx = pd->goal.x - a->pos.x, dz = pd->goal.z - a->pos.z, dl = sqrtf(dx * dx + dz * dz) + 1e-3f;
                f32 k = CLAMP(dl / 3.0f, 0.0f, 0.6f);
                if (dl < 0.5f) { face(a, pd->goal_yaw, dt); actor_update(a, w, 0, 0, 0, 0, dt); }
                else actor_update(a, w, dx / dl * k, dz / dl * k, 0, 0, dt);
            }
            continue;
        }
        if (pd->seated && pd->state == PED_WALK) { /* 16-12: the ambulance's driver - in his seat (ambulance.c moves him) */
            a->sit = 1;
            a->vel = v3(0, 0, 0);
            a->speed = 0;
            a->on_ground = 1;
            actor_animate(a, dt);
            continue;
        }
        if (pd->merc && pd->state != PED_DEAD && !pd->held && !pd->riding) { /* round 69: mercs are safe from the sea and the lava */
            merc_track_safe(w, pd, dt);
            if (pd->state != PED_FLY || pd->vel.y < 0)
                if (merc_unsafe(w, a->pos)) { merc_rescue(w, pd, hero, i); continue; }

        }
        if ((pd->state == PED_WALK || pd->state == PED_LIE) && !pd->riding && !pd->shadow && in_deep_water(w, a->pos)) { /* walked/fell into the sea */
            drown(ps, i, w);
            continue;
        }
        if (pd->state != PED_WALK) a->dance = 0; /* (round 72: flying, lying, dead - no dancing) */
        if (pd->state == PED_WALK) {
            /* knocked over by the player's car */
            if (car && !pd->merc && !pd->shadow && fabsf(car->speed) > 6.0f && dist2(car->pos, a->pos) < 4.6f * 4.6f && fabsf(car->pos.y - a->pos.y) < 5.0f) {
                Vec3 f = car_forward(car);
                f32 sp = fabsf(car->speed);
                if (car->speed < 0) f = v3_scale(f, -1.0f);
                peds_hurt(ps, i, sp > 45.0f ? 2 : 1, f, pd->shadow ? MAX(sp * 0.95f, 22.0f) : sp * 0.95f); /* (Shadow Redbeard: always knocked over - not hit again every frame) */
                car->speed *= 0.92f;
                if (ps->test) LOG("ped hit at %.0f %.0f speed %.0f", a->pos.x, a->pos.z, sp);
                continue;
            }
            if (pd->stun_t > 0) { /* 20-12: staggering from a hit - arms flung up, sliding back, no thinking */
                pd->stun_t -= dt;
                a->cheer = 0.7f, a->aim = 0, a->punch = 0, a->hold2 = 0, a->dance = 0, a->sit = 0;
                actor_update(a, w, 0, 0, 0, 0, dt);
                if (pd->stun_t <= 0) a->cheer = 0;
                continue;
            }
            if (pd->goblin) { goblin_walk(ps, i, w, hero, dt); continue; }
            if (pd->zombie && pd->slimed_t <= 0 && pd->frozen_t <= 0) { zombie_walk(ps, i, w, hero, car, dt); continue; }
            if (pd->tq && pd->slimed_t <= 0 && pd->frozen_t <= 0) { /* in the queue at the taco stand (taco.c) */
                if (pd->flee_t > 0 || pd->foe || pd->hostile || pd->hero_foe_t > 0) pd->tq = 0;
                else {
                    f32 gx = pd->goal.x - a->pos.x, gz = pd->goal.z - a->pos.z, gl = sqrtf(gx * gx + gz * gz) + 1e-3f, k = CLAMP(gl / 2.5f, 0.3f, 0.5f);
                    a->aim = a->punch = 0, pd->talk = 0;
                    if (gl < 0.6f) { face(a, pd->goal_yaw, dt); actor_update(a, w, 0, 0, 0, 0, dt); }
                    else actor_update(a, w, gx / gl * k, gz / gl * k, 0, 0, dt);
                    continue;
                }
            }
            if (ps->giant_r > 0 && at_giant(ps, i, w, hero, dt)) continue;
            if (pd->cop == 2 && pd->slimed_t <= 0 && pd->frozen_t <= 0) { /* a soldier: at Redbeard when military.c says so, else beside the tank */
                pd->flee_t = 0, pd->foe = 0;
                if (pd->hostile) { fight(ps, i, w, hero, -1, car, dt); continue; }
                if (pd->hunt) { /* after a zombie: shoots, and steps back from one that is close */
                    const Actor *z = &ps->p[pd->hunt - 1].a;
                    f32 zx = a->pos.x - z->pos.x, zz = a->pos.z - z->pos.z, zl = sqrtf(zx * zx + zz * zz) + 1e-3f;
                    if (zl < 6.0f && a->aim < 0.5f && !pd->bait) { actor_update(a, w, zx / zl, zz / zl, 1, 0, dt); if (zl > 5.0f) a->aim = 0.5f; continue; }
                    fight(ps, i, w, z->pos, pd->hunt - 1, NULL, dt);
                    continue;
                }
                f32 gx = pd->goal.x - a->pos.x, gz = pd->goal.z - a->pos.z, gl = sqrtf(gx * gx + gz * gz) + 1e-3f, k = CLAMP(gl / 4.0f, 0.0f, 1.0f);
                a->aim = MAX(0.0f, a->aim - dt * 3);
                if (gl < 0.8f) { face(a, pd->goal_yaw, dt); actor_update(a, w, 0, 0, 0, 0, dt); }
                else actor_update(a, w, gx / gl * k, gz / gl * k, gl > 9.0f, 0, dt);
                continue;
            }
            if (pd->shadow) { /* Shadow Redbeard / Basil-Brine: their own minds (no dancing, no fleeing, no chatting) */
                if (pd->shadow == 2) brine_walk(ps, i, w, hero, car, dt);
                else if (pd->shadow == 3) chief_walk(ps, i, w, hero, dt);
                else if (pd->shadow == 4) mutant_walk(ps, i, w, hero, dt);
                else shadow_walk(ps, i, w, hero, car, dt);
                continue;
            }
            if (pd->frozen_t > 0) { /* an ice block: no thinking, no moving (stuck in its pose) - Redbeard can push it */
                if ((pd->frozen_t -= dt) <= 0) { /* melted away: dead and gone */
                    int ga = g_attacker;
                    g_attacker = -1;
                    pd->frozen_t = 0.001f; /* (so peds_hurt takes the ice path: vanish) */
                    g_no_grudge = 1;
                    peds_hurt(ps, i, 99, v3(0, 0, 0), 0);
                    g_no_grudge = 0;
                    g_attacker = ga;
                    pd->active = 0;
                    if (TESTENV("BRW_AUTOFIRE")) LOG("frozen ped %d melted away", i);
                    continue;
                }
                Vec3 d = v3_sub(a->pos, hero);
                f32 dl = sqrtf(d.x * d.x + d.z * d.z);
                if (!car && dl < 2.7f && dl > 0.01f && fabsf(d.y) < 3.0f) { /* pushed: it slides away from him */
                    Vec3 np = v3_add(a->pos, v3(d.x / dl * (2.7f - dl), 0, d.z / dl * (2.7f - dl)));
                    GroundHit g;
                    if (world_ground(w, np.x, np.z, np.y + 1.5f, &g) && g.y > np.y - 2.0f) { np.y = g.y; a->pos = np; }
                }
                continue;
            }
            if (pd->slimed_t > 0) { /* slimed: runs to and fro, arms up, screaming - then falls down dead */
                if ((pd->slimed_t -= dt) <= 0) {
                    int ga = g_attacker;
                    g_attacker = -1;
                    if (pd->burning) a->tint = 0x3a3430; /* (burnt black) */
                    g_no_grudge = 1;
                    int npc0 = peds_npc_src;
                    if (pd->burning && pd->burn_npc) peds_npc_src = 1;
                    peds_hurt(ps, i, 99, v3(cosf(a->yaw), 0, -sinf(a->yaw)), 3.0f);
                    g_no_grudge = 0;
                    peds_npc_src = npc0;
                    g_attacker = ga;
                    if (pd->hp > 0) a->tint = 0, a->cheer = 0, pd->burning = 0; /* (Ben Gunn has more health than that: he lives - clean again) */
                    if (TESTENV("BRW_LOGSLIME")) LOG("slimed ped %d died at %.0f %.0f", i, a->pos.x, a->pos.z);
                    continue;
                }
                if ((pd->slime_turn -= dt) <= 0) { /* about turn (and a little to the side) */
                    pd->slime_turn = frnd(0.45f, 0.8f);
                    a->yaw += pd->burning ? frnd(-1.4f, 1.4f) : 3.14159265f + frnd(-0.6f, 0.6f); /* (on fire: zigzagging off) */
                }
                a->cheer = 1.0f;
                actor_update(a, w, cosf(a->yaw), -sinf(a->yaw), 1, 0, dt);
                continue;
            }
            if (ps->club_on && !pd->held && !pd->riding && !pd->merc && !pd->block && !a->sit && !pd->skuddi &&
                !(pd->post && w->posts[pd->post - 1].role == POST_MERCHANT)) { /* round 74: DJ Redbeard's club - the crowd */
                Vec3 d = v3_sub(a->pos, ps->club_c);
                if (fabsf(v3_dot(d, ps->club_ax)) < ps->club_hx && fabsf(v3_dot(d, ps->club_az)) < ps->club_hz && fabsf(d.y) < 12.0f) {
                    a->aim = a->cheer = a->hold2 = 0;
                    if (ps->club_mood > 0) { /* they love it: dancing (and now and then both arms up) */
                        if (!a->dance) a->dance = 1 + (int)(rnd() % 4u);
                        a->dance_beat = ps->club_beat;
                        a->punch = 0;
                    } else {
                        a->dance = 0;
                        f32 ph = ps->club_beat * 0.5f + (f32)i * 0.37f; /* (boo: a fist shaken at the DJ, everyone in their own time) */
                        a->punch = ps->club_mood < 0 ? MAX(0.0f, sinf(ph * 6.2831853f)) : 0.0f;
                    }
                    actor_update(a, w, 0, 0, 0, 0, dt);
                    f32 want = atan2f(-(ps->club_f.z - a->pos.z), ps->club_f.x - a->pos.x), dy = wrap_pi(want - a->yaw);
                    a->yaw += CLAMP(dy, -4.0f * dt, 4.0f * dt);
                    pd->hostile = 0, pd->brawl_t = 0, pd->flee_t = 0, pd->foe = 0;
                    continue;
                }
            }
            { /* round 72: in a dance zone (the party house, Redbeard's speaker) everyone stops whatever they were doing - walking,
               * fleeing, fighting, killing each other - and dances to the music; out of it they carry on */
                int dz = !pd->held && !pd->riding && !pd->block && !a->sit && !pd->skuddi ? dance_zone(ps, pd) : 0;
                if (dz) {
                    if (!a->dance) a->dance = 1 + (int)(rnd() % 4u);
                    a->dance_beat = ps->beat;
                    a->aim = a->punch = a->cheer = a->hold2 = 0;
                    actor_update(a, w, 0, 0, 0, 0, dt);
                    Vec3 t = ps->dz_f[dz - 1];
                    f32 want = pd->post && w->posts[pd->post - 1].role == POST_DJ ? w->posts[pd->post - 1].yaw : atan2f(-(t.z - a->pos.z), t.x - a->pos.x);
                    f32 dy = wrap_pi(want - a->yaw);
                    if (dist2(t, a->pos) > 2.0f * 2.0f || (pd->post && w->posts[pd->post - 1].role == POST_DJ)) a->yaw += CLAMP(dy, -4.0f * dt, 4.0f * dt);
                    continue;
                }
                a->dance = 0;
            }
            if (pd->freed) { /* let out of a cage: cheers, then runs home to the base and moves in there (a post) */
                if ((pd->wait -= dt) > 0) { a->cheer = 1.0f; actor_update(a, w, 0, 0, 0, 0, dt); continue; } /* (thanks!) */
                a->cheer = 0;
                f32 dx = pd->goal.x - a->pos.x, dz = pd->goal.z - a->pos.z, dl = sqrtf(dx * dx + dz * dz) + 1e-3f;
                if (dl < 14.0f) { pd->active = 0; continue; } /* home: from now on one of the base's pirates */
                if (dist2(a->pos, pd->home) < 4.6f * 4.6f && a->pos.z < pd->home.z + 0.5f) { /* still in the cage: out the front (-z) */
                    actor_update(a, w, 0, -1.0f, 1, 0, dt);
                    continue;
                }
                actor_update(a, w, dx / dl, dz / dl, 1, 0, dt); /* (running) */
                continue;
            }
            if (pd->convert) { /* turned pirate by the musket: fights Redbeard's enemies round here, else potters about */
                int tgt = -1;
                f32 bd = pd->help_t > 0 ? HELP_R * HELP_R : 60.0f * 60.0f; /* (called to help Redbeard: further) */
                for (int k = 0; k < MAX_PEDS; k++) {
                    const Ped *o = &ps->p[k];
                    if (k == i || !o->active || o->state != PED_WALK || peds_loyal(ps, k) || o->pal || o->frozen_t > 0) continue;
                    int gang = o->post && w->posts[o->post - 1].role == POST_GANG && w->posts[o->post - 1].group != 17;
                    if (!(o->hostile || o->brawl_t > 0 || o->berserk || o->bomber || o->demo || o->cop || o->squad || o->raider || gang || PED_EVENT_FOE(o) || o->hero_foe_t > 0)) continue;
                    f32 d = dist2(o->a.pos, a->pos) * (o->hero_foe_t > 0 ? 0.25f : 1.0f); /* (the one Redbeard went for first) */
                    if (d < bd) { bd = d; tgt = k; }
                }
                if (tgt >= 0) {
                    fight(ps, i, w, ps->p[tgt].a.pos, tgt, NULL, dt);
                    continue;
                }
                a->aim = MAX(0.0f, a->aim - dt * 3);
                if (pd->band) { /* a roaming band: the leader heads for somewhere new now and then, the others keep with him */
                    Ped *ld = &ps->p[pd->band - 1];
                    if (pd->band - 1 == i) {
                        if ((pd->shout_t -= dt) <= 0 || dist2(pd->vel, a->pos) < 3.0f * 3.0f) {
                            pd->shout_t = frnd(18, 30);
                            for (int t = 0; t < 20; t++) { /* a point on the pavements 40-150 away */
                                Vec3 q = w->walk[rnd() % (u32)w->nwalk];
                                f32 dd = dist2(q, a->pos);
                                if (dd > 40.0f * 40.0f && dd < 150.0f * 150.0f) { pd->vel = q; break; }
                            }
                        }
                        f32 dx = pd->vel.x - a->pos.x, dz = pd->vel.z - a->pos.z, dl = sqrtf(dx * dx + dz * dz) + 1e-3f;
                        actor_update(a, w, dx / dl * 0.55f, dz / dl * 0.55f, 0, 0, dt);
                        continue;
                    }
                    if (!ld->active || ld->state == PED_DEAD || ld->band != pd->band) pd->band = 0, pd->home = a->pos; /* (no leader: stays) */
                    else {
                        f32 sd = (f32)((i * 7) % 5) - 2.0f; /* each his own spot round the leader */
                        Vec3 to = v3_add(ld->a.pos, v3(sd * 1.6f, 0, ((i & 1) ? 2.0f : -2.0f)));
                        f32 dx = to.x - a->pos.x, dz = to.z - a->pos.z, dl = sqrtf(dx * dx + dz * dz) + 1e-3f;
                        if (dl > 1.5f) actor_update(a, w, dx / dl * MIN(1.0f, 0.4f + dl * 0.05f), dz / dl * MIN(1.0f, 0.4f + dl * 0.05f), dl > 14.0f, 0, dt);
                        else actor_update(a, w, 0, 0, 0, 0, dt);
                        continue;
                    }
                }
                pd->shout_t -= dt;
                if (pd->shout_t <= 0) { /* a new spot to wander to, near where he was turned */
                    pd->shout_t = frnd(3, 7);
                    pd->vel = v3(pd->home.x + frnd(-10, 10), pd->home.y, pd->home.z + frnd(-10, 10));
                }
                f32 dx = pd->vel.x - a->pos.x, dz = pd->vel.z - a->pos.z, dl = sqrtf(dx * dx + dz * dz);
                if (dl > 1.5f) actor_update(a, w, dx / dl * 0.5f, dz / dl * 0.5f, 0, 0, dt);
                else actor_update(a, w, 0, 0, 0, 0, dt);
                continue;
            }
            if (pd->bomber && bomber_update(ps, i, w, hero, car, dt)) continue;
            if (pd->berserk || pd->brawl_t > 0) {
                pd->brawl_t -= dt;
                rampage(ps, i, w, hero, car, dt);
                continue;
            }
            if (pd->taunt_t > 0) { /* taunting Redbeard back: face him, arms up, shout once */
                pd->taunt_t -= dt;
                f32 dx = hero.x - a->pos.x, dz = hero.z - a->pos.z;
                actor_update(a, w, 0, 0, 0, 0, dt);
                face(a, atan2f(-dz, dx), dt);
                a->cheer = MIN(1.0f, a->cheer + dt * 6);
                pd->wait -= dt;
                if (pd->wait <= 0 && pd->shout_t == 0) {
                    pd->shout_t = 1;
                    event(ps, PEV_SHOUT, i, a->pos, a->pos, 0);
                }
                if (pd->taunt_t <= 0) {
                    pd->shout_t = 0;
                    a->cheer = 0;
                }
                continue;
            }
            if (pd->merc && !pd->dhelp && world_dungeon(w, hero)) { /* 19-12: in the dungeon only Johnny Thunder helps - the
                * others wait where they are (outside: by the pyramid) until he is back up */
                a->aim = a->punch = 0;
                actor_update(a, w, 0, 0, 0, 0, dt);
                continue;
            }
            if (pd->merc) { /* hired soldier: defend Redbeard, else follow him at a stroll */
                if (pd->big == 2) { /* the ultra soldier: normal size while riding on the car (he would hide the whole car) */
                    a->draw_scale = car ? 1.0f : ULTRA_H;
                    a->draw_wide = car ? 1.0f : ULTRA_W / ULTRA_H;
                }
                int tgt = -1;
                f32 bd = pd->gunn ? 0.0f : 55.0f * 55.0f; /* (Ben Gunn never shoots - he throws brooms: gunn.c) */
                Vec3 me = car ? car->pos : hero;
                for (int k = 0; k < MAX_PEDS && !pd->gunn; k++) {
                    const Ped *o = &ps->p[k];
                    if (k == i || !o->active || o->merc || o->pal || o->state != PED_WALK || o->frozen_t > 0 || o->slimed_t > 0) continue; /* (frozen / slimed / burning: done for) */
                    if (!(o->hostile || o->brawl_t > 0 || o->berserk || PED_EVENT_FOE(o) || (o->hero_foe_t > 0 && !peds_loyal(ps, k)))) continue;
                    f32 d = dist2(o->a.pos, me) * (o->hero_foe_t > 0 ? 0.25f : 1.0f); /* (the one Redbeard went for first) */
                    if (d < bd) { bd = d; tgt = k; }
                }
                if (car) { /* riding on the back of Redbeard's car, squeezed together, shooting from it */
                    int seat = 0;
                    for (int k = 0; k < i; k++) seat += ps->p[k].active && ps->p[k].merc && ps->p[k].state == PED_WALK;
                    Vec3 f = v3(cosf(car->yaw), 0, -sinf(car->yaw)), s = v3(-f.z, 0, f.x);
                    f32 sc = car->scale > 1.0f ? car->scale : 1.0f;
                    f32 back = (-2.6f - (f32)(seat / 2) * 1.5f) * sc, side = ((seat & 1) ? 1.0f : -1.0f) * 0.9f * sc, up = 2.2f * sc;
                    if (ps->ride_back != 0) /* (round 53: the spaceship - seats in its back) */
                        back = ps->ride_back - (f32)(seat / 2) * ps->ride_row, side = ((seat & 1) ? 1.0f : -1.0f) * ps->ride_side, up = ps->ride_up + (f32)(seat / 2) * ps->ride_rise;
                    a->sit = ps->ride_sit;
                    a->pos = v3_add(car->pos, v3_add(v3_scale(f, back), v3_add(v3_scale(s, side), v3(0, up, 0))));
                    a->vel = v3(0, 0, 0);
                    a->on_ground = 1;
                    a->speed = 0;
                    pd->riding = 1;
                    f32 want = car->yaw;
                    if (tgt >= 0) want = atan2f(-(ps->p[tgt].a.pos.z - a->pos.z), ps->p[tgt].a.pos.x - a->pos.x);
                    face(a, want, dt * 2.0f);
                    a->aim = tgt >= 0 && !melee_armed(pd) ? MIN(1.0f, a->aim + dt * 4) : MAX(0.0f, a->aim - dt * 3);
                    pd->shoot_t -= dt;
                    if (tgt >= 0 && pd->shoot_t <= 0 && a->aim > 0.9f && !melee_armed(pd)) { /* (swords and fists: just ride along) */
                        pd->shoot_t = pd->armed == 5 ? MG_NPC_COOL : npc_weapon_cool(pd) > 0 ? npc_weapon_cool(pd) : frnd(1.6f, 2.8f); /* (the ultra soldier: minigun) */
                        Vec3 muzzle = v3_add(actor_hand(a), v3(cosf(a->yaw) * 1.6f, 0.3f, -sinf(a->yaw) * 1.6f));
                        Vec3 to = v3_add(ps->p[tgt].a.pos, v3(0, 2.4f, 0));
                        int hit = world_raycast(w, muzzle, to) >= 0.98f && frnd(0, 1) < 0.4f;
                        if (!hit) to = v3_add(to, v3(frnd(-3, 3), frnd(-1, 2), frnd(-3, 3)));
                        g_attacker = i;
                        if (hit) npc_weapon_hit(ps, i, tgt, v3_norm(v3_sub(to, muzzle)), 1);
                        g_attacker = -1;
                        event(ps, PEV_SHOT, i, muzzle, to, 0);
                    }
                    actor_animate(a, dt);
                    continue;
                }
                if (pd->riding) { /* Redbeard got out: jump off the car */
                    pd->riding = 0;
                    a->sit = 0;
                    a->vel = v3(frnd(-4, 4), 6.0f, frnd(-4, 4));
                    a->on_ground = 0;
                }
                if (tgt >= 0) {
                    static int s_lastfoe[MAX_PEDS];
                    if (ps->p[tgt].hero_foe_t > 0 && s_lastfoe[i] != tgt + 1 && TESTENV("BRW_LOGFOE") && (s_lastfoe[i] = tgt + 1))
                        LOG("foe: merc %d goes for ped %d (Redbeard attacked it), %.0f away", i, tgt, sqrtf(dist2(ps->p[tgt].a.pos, a->pos)));
                    fight(ps, i, w, ps->p[tgt].a.pos, tgt, NULL, dt);
                    continue;
                }
                a->aim = MAX(0.0f, a->aim - dt * 3);
                f32 dx = hero.x - a->pos.x, dz = hero.z - a->pos.z, dl = sqrtf(dx * dx + dz * dz) + 1e-3f;
                /* left behind (they got stuck in fences and trees far back): more than 70 away for 2.5 s, or stuck again and
                 * again more than 25 away -> back beside Redbeard, on his side of the way (a spot he can see from where he stands) */
                pd->follow_t = dl > 70.0f ? pd->follow_t + dt : 0.0f;
                if (!car && (merc_unsafe(w, hero) || water_depth(w, hero) >= 0.8f)) { /* 17-12 (GIGA-Redbeard waded out to sea, the minigun
                    * soldier blinked, flew, was see-through - put beside him in the sea, rescued to the shore, again and again): he waits on land */
                    pd->follow_t = 0;
                    Vec3 nx = v3_add(a->pos, v3(dx / dl * 3.0f, 0, dz / dl * 3.0f));
                    if (dl > 10.0f && water_depth(w, nx) < 0.5f && !merc_unsafe(w, nx)) actor_update(a, w, dx / dl * 0.75f, dz / dl * 0.75f, 0, 0, dt);
                    else { actor_update(a, w, 0, 0, 0, 0, dt); face(a, atan2f(-dz, dx), dt); }
                    continue;
                }
                if (!car && (dl > 220.0f || pd->follow_t > 2.5f || (pd->stuck_n >= 5 && dl > 25.0f))) {
                    Vec3 back = v3(-dx / dl, 0, -dz / dl), side = v3(-back.z, 0, back.x);
                    f32 sd = (i & 1) ? 3.0f : -3.0f;
                    Vec3 at = v3_add(hero, v3_add(v3_scale(back, 6.0f), v3_add(v3_scale(side, sd), v3(0, 1.5f, 0))));
                    if (world_raycast(w, v3_add(hero, v3(0, 1.5f, 0)), at) < 0.98f) at = v3_add(hero, v3(0, 1.5f, 0)); /* (a wall: right by him) */
                    if (TESTENV("BRW_LOGSTUCK")) LOG("merc %d back beside Redbeard (%.0f away, stuck %d)", i, dl, pd->stuck_n);
                    a->pos = at;
                    a->vel = v3(0, 0, 0);
                    a->on_ground = 0;
                    pd->follow_t = 0;
                    pd->stuck_n = 0;
                    pd->detour_t = 0;
                    continue;
                }
                pd->wait -= dt;
                if (pd->wait < -6.0f) pd->wait = frnd(0.5f, 2.0f); /* a little pause now and then */
                f32 keep = 6.0f + (f32)(i % 5) * 2.0f;
                if (dl > keep && pd->wait <= 0) {
                    f32 pace = dl > 30.0f ? 1.0f : 0.75f;
                    actor_update(a, w, dx / dl * pace, dz / dl * pace, dl > 40.0f, 0, dt);
                } else {
                    actor_update(a, w, 0, 0, 0, 0, dt);
                    face(a, atan2f(-dz, dx), dt);
                }
                continue;
            }
            if (pd->raider && !pd->hostile && pd->flee_t <= 0) { /* storming a base (raids.c): pick someone to fight, else march on */
                if ((pd->wait -= dt) <= 0) {
                    pd->wait = 0.5f;
                    int tgt = -1;
                    f32 bd = 150.0f * 150.0f;
                    for (int k = 0; k < MAX_PEDS; k++) {
                        const Ped *o = &ps->p[k];
                        if (k == i || !o->active || o->state != PED_WALK || o->raider || o->frozen_t > 0) continue;
                        int is = pd->pal ? pd->foe == k + 1 : pd->raider == 1 ? peds_loyal(ps, k) && !o->riding
                               : pd->raider >= 3 ? o->a.pos.y > 300.0f && !(o->post && w->posts[o->post - 1].group == GROUP_BLACKTRON) && !o->riding /* Blacktron: everyone on the Ice Planet */
                                                 : o->post && w->posts[o->post - 1].group == 0 && w->posts[o->post - 1].role == POST_GANG;
                        f32 d = dist2(o->a.pos, a->pos);
                        if (is && d < bd) bd = d, tgt = k;
                    }
                    pd->foe = tgt >= 0 ? tgt + 1 : 0;
                    f32 hr = pd->raider >= 3 ? 60.0f : 40.0f;
                    if (!pd->pal && (pd->raider == 1 || pd->raider >= 3) && dist2(hero, a->pos) < hr * hr && (tgt < 0 || dist2(hero, a->pos) < bd)) { /* Redbeard himself */
                        pd->hostile = 1;
                        pd->shoot_t = frnd(0.5f, 1.2f);
                        pd->foe = 0;
                    }
                }
                if (!pd->foe) {
                    f32 dx = pd->goal.x - a->pos.x, dz = pd->goal.z - a->pos.z, dl = sqrtf(dx * dx + dz * dz) + 1e-3f;
                    if (dl <= 8.0f && pd->raider == 4) { /* roaming Blacktron: on to another spot on the planet */
                        pd->goal = planet_spot(w, a->pos);
                        continue;
                    }
                    if (dl > 8.0f) actor_update(a, w, dx / dl * (pd->raider == 4 ? 0.6f : 0.85f), dz / dl * (pd->raider == 4 ? 0.6f : 0.85f), 0, 0, dt);
                    else actor_update(a, w, 0, 0, 0, 0, dt);
                    continue;
                }
            }
            if (pd->has_goal && pd->brawl_t <= 0 && !pd->hostile && pd->flee_t <= 0) { /* walking back (the driver to his car) */
                f32 dx = pd->goal.x - a->pos.x, dz = pd->goal.z - a->pos.z, dl = sqrtf(dx * dx + dz * dz) + 1e-3f;
                if (pd->medic && dl < 1.4f) { /* 16-12: the ambulance man there: stands still, facing the goal's way */
                    actor_update(a, w, 0, 0, 0, 0, dt);
                    continue;
                }
                if (pd->medic) { /* (he hurries) */
                    actor_update(a, w, dx / dl, dz / dl, 1, 0, dt);
                    continue;
                }
                actor_update(a, w, dx / dl * 0.8f, dz / dl * 0.8f, 0, 0, dt);
                continue;
            }
            if (pd->foe) { /* a feud with another pedestrian */
                Ped *f = &ps->p[pd->foe - 1];
                if (!f->active || f->state == PED_DEAD || dist2(f->a.pos, a->pos) > 120.0f * 120.0f ||
                    (pd->post && dist2(f->a.pos, w->posts[pd->post - 1].pos) > (pd->help_t > 0 ? 190.0f * 190.0f : 50.0f * 50.0f))) { /* (a post only fights near its place:
                    * out of its leash it stood tugging between foe and post, turning back and forth) */
                    pd->foe = 0;
                } else if (pd->armed) {
                    static int s_fl;
                    if (pd->help_t > 0 && TESTENV("BRW_LOGFOE") && (++s_fl % 90) == 0)
                        LOG("foe: helper %d -> ped %d, %.0f away (state %d hp %d)", i, pd->foe - 1, sqrtf(dist2(f->a.pos, a->pos)), f->state, f->hp);
                    fight(ps, i, w, f->a.pos, pd->foe - 1, NULL, dt);
                    continue;
                } else {
                    pd->brawl_t = 0;
                }
            }
            if (pd->squad) { /* Basil's squad: stick together, shoot Redbeard on sight */
                Ped *ld = &ps->p[pd->squad - 1];
                int leader = pd->squad - 1 == i;
                if (!leader && (!ld->active || ld->state == PED_DEAD || ld->squad != pd->squad)) { /* the leader is gone: take over */
                    int old = pd->squad; /* (the whole squad follows the new one - before, each became its own leader) */
                    for (int k = 0; k < MAX_PEDS; k++)
                        if (ps->p[k].active && ps->p[k].squad == old) ps->p[k].squad = i + 1;
                    leader = 1;
                }
                pd->wait -= dt;
                if (!pd->pal && !pd->hostile && pd->pester_t <= 0 && pd->wait <= 0) {
                    pd->wait = 0.4f;
                    if (dist2(hero, a->pos) < GANG_SIGHT * GANG_SIGHT &&
                        world_raycast(w, v3_add(a->pos, v3(0, 3, 0)), v3_add(hero, v3(0, 3, 0))) >= 0.98f) {
                        for (int k = 0; k < MAX_STREET; k++) /* the whole squad: in his face first (in a car: straight to the guns) */
                            if (ps->p[k].active && ps->p[k].squad == pd->squad) {
                                if (car) {
                                    ps->p[k].hostile = 1;
                                    ps->p[k].shoot_t = frnd(0.5f, 1.4f);
                                } else {
                                    ps->p[k].pester_t = frnd(10.0f, 16.0f);
                                    ps->p[k].shout_t = frnd(0.5f, 2.5f);
                                }
                                ps->p[k].hero_foe_t = 25.0f; /* (Basil's lot on his tail: his friends go for them at once) */
                            }
                        event(ps, PEV_SHOUT, i, a->pos, a->pos, 0);
                    }
                }
                if (pd->pester_t > 0 && !pd->hostile) { /* pushy: crowd round Redbeard, jeer, block his way */
                    pd->pester_t -= dt;
                    if (pd->pester_t <= 0 || car) {
                        for (int k = 0; k < MAX_STREET; k++)
                            if (ps->p[k].active && ps->p[k].squad == pd->squad) {
                                ps->p[k].hostile = 1;
                                ps->p[k].pester_t = 0;
                                ps->p[k].shoot_t = frnd(0.5f, 1.4f);
                            }
                    } else {
                        f32 dx = hero.x - a->pos.x, dz = hero.z - a->pos.z, dl = sqrtf(dx * dx + dz * dz) + 1e-3f;
                        f32 keep = 6.0f + (f32)(i % 3) * 1.5f; /* round him, not on top of him or each other */
                        a->cheer = MAX(0.0f, a->cheer - dt * 2);
                        (void)dl;
                        keep_ring(ps, i, w, hero, keep, 1, dt);
                        pd->shout_t -= dt;
                        if (pd->shout_t <= 0) {
                            pd->shout_t = frnd(3.0f, 5.5f);
                            a->cheer = 1.0f;
                            event(ps, PEV_SHOUT, i, a->pos, a->pos, 0);
                        }
                        continue;
                    }
                }
                if (pd->hostile) {
                    fight(ps, i, w, hero, -1, car, dt);
                    continue;
                }
                if (!leader) { /* walk behind the leader */
                    Vec3 t = v3_add(ld->a.pos, v3((f32)((i % 3) - 1) * 4.0f, 0, (f32)((i / 3) % 3 - 1) * 4.0f));
                    f32 dx = t.x - a->pos.x, dz = t.z - a->pos.z, dl = sqrtf(dx * dx + dz * dz);
                    if (dl > 30.0f) a->pos = v3_add(t, v3(0, 1, 0)); /* lost: catch up */
                    f32 pace = dl > 3.0f ? MIN(1.0f, dl / 8.0f) : 0.0f;
                    actor_update(a, w, dl > 0.01f ? dx / dl * pace : 0, dl > 0.01f ? dz / dl * pace : 0, dl > 10.0f, 0, dt);
                    continue;
                }
            }
            if (pd->post && w->posts[pd->post - 1].role == POST_SEAT && pd->flee_t <= 0) { /* on the bench */
                const __typeof__(w->posts[0]) *po = &w->posts[pd->post - 1];
                f32 sx = po->pos.x - a->pos.x, sz = po->pos.z - a->pos.z, sl = sqrtf(sx * sx + sz * sz);
                if (sl > 1.5f) { /* back to the bench first */
                    a->sit = 0;
                    actor_update(a, w, sx / sl * 0.6f, sz / sl * 0.6f, 0, 0, dt);
                    continue;
                }
                a->sit = po->armed ? po->armed : 1; /* (2 / 3: on the ground, on the back - the beach) */
                a->pos = po->pos;
                a->pos.y -= po->armed == 3 ? 0.0f : po->armed == 2 ? a->hip_height * 0.58f - 0.7f : SEAT_DROP; /* 16-12: posts are at the seat's top + 0.25, the sitting pose puts the hips 0.58 x hip height
                                        * over pos - without this they floated ~0.8 over every chair (the maths school's pupils) */
                a->yaw = po->yaw;
                if (TESTENV("BRW_LOGSIT")) { static int n; if (++n % 600 == 1) LOG("sit: ped at %.1f %.2f %.1f hip %.2f", a->pos.x, a->pos.y, a->pos.z, a->hip_height); }
                a->vel = v3(0, 0, 0);
                a->speed = 0;
                a->on_ground = 1;
                actor_animate(a, dt);
                continue;
            }
            if (pd->post && w->posts[pd->post - 1].role == POST_SEAT) a->sit = 0; /* jumped up: runs (flee code below) */
            else if (pd->post) { /* standing at a post */
                int pi = pd->post - 1, role = w->posts[pi].role;
                if (ps->angry[w->posts[pi].group & 63] > 0 && pd->armed) pd->hostile = 1;
                pd->wait -= dt;
                if (role == POST_GANG && w->posts[pi].group == GROUP_PIRATES) { /* friendly pirates: hunt other gangs */
                    if (pd->wait <= 0 && !(w->posts[pi].pad & 2)) { /* (a cannon's crew stays with the cannon) */
                        pd->wait = 0.6f;
                        f32 bd = 70.0f * 70.0f;
                        for (int k = 0; k < MAX_PEDS; k++) {
                            const Ped *o = &ps->p[k];
                            /* other gangs, and anyone out to get Redbeard: they go for them, then back to the base */
                            int enemy = o->active && o->state == PED_WALK && k != i && !peds_loyal(ps, k) && !o->pal &&
                                        ((o->post && w->posts[o->post - 1].role == POST_GANG && w->posts[o->post - 1].group != GROUP_PIRATES) ||
                                         o->squad || o->cop || o->berserk || o->bomber || o->demo || o->brawl_t > 0 || o->raider == 1 || /* (activists too) */
                                         (o->hostile && o->armed && !(o->post && w->posts[o->post - 1].group == GROUP_PIRATES)) ||
                                         PED_EVENT_FOE(o) || o->hero_foe_t > 0) && /* (anyone Redbeard attacked; 20-12: the event bosses) */
                                        !((w->posts[pi].pad & 32) && (o->shadow || o->army)); /* 20-12: Robin Hood's men keep out of the bosses' fights */
                            f32 dd = dist2(o->a.pos, a->pos) * (o->hero_foe_t > 0 ? 0.25f : 1.0f);
                            if (enemy && dd < bd && dist2(o->a.pos, w->posts[pi].pos) < 40.0f * 40.0f) {
                                bd = dd;
                                pd->foe = k + 1;
                            }
                        }
                    }
                    ps->angry[GROUP_PIRATES] = 0;
                    if (!pd->foe) pd->hostile = 0; /* always Redbeard's friends */
                } else if (role == POST_GANG && !pd->pal && !pd->hostile && pd->wait <= 0) { /* look out for Redbeard */
                    pd->wait = 0.4f;
                    f32 d = dist2(hero, a->pos);
                    if ((w->posts[pi].group != 18 || fabsf(hero.y - a->pos.y) < 6.0f) && /* Basil's gang: only once he is up there */
                        d < GANG_SIGHT * GANG_SIGHT &&
                        world_raycast(w, v3_add(a->pos, v3(0, 3, 0)), v3_add(hero, v3(0, 3, 0))) >= 0.98f) {
                        pd->hostile = 1;
                        pd->shoot_t = frnd(0.5f, 1.2f);
                        ps->angry[w->posts[pi].group & 63] = 30.0f;
                        event(ps, PEV_SHOUT, i, a->pos, a->pos, 0);
                    }
                }
                static int t_space = -1; /* test: BRW_SPACE_ANGRY=1 = every space person attacks */
                if (t_space < 0) t_space = TESTENV("BRW_SPACE_ANGRY") != NULL;
                if (t_space && w->posts[pi].group == 15 && pd->armed && !pd->hostile) pd->hostile = 1;
                if (pd->hostile && pd->armed) {
                    fight(ps, i, w, hero, -1, car, dt);
                    continue;
                }
                a->aim = MAX(0.0f, a->aim - dt * 3);
                Vec3 home = w->posts[pi].pos;
                if (w->posts[pi].group == GROUP_ISLANDERS || w->posts[pi].group == 17 || role == POST_MECHANIC) { /* islanders (and the desert
                                                                       * people, the Octan mechanics) stroll about */
                    pd->shout_t -= dt;
                    if (pd->shout_t <= 0) {
                        f32 sr = role == POST_MECHANIC ? 7.0f : 12.0f; /* (the mechanics: round their own spot, in or out of the workshop) */
                        pd->shout_t = frnd(3, 7);
                        pd->vel = v3(home.x + frnd(-sr, sr), home.y, home.z + frnd(-sr, sr));
                    }
                    if (pd->vel.x != 0 || pd->vel.z != 0) home = pd->vel;
                }
                f32 dx = home.x - a->pos.x, dz = home.z - a->pos.z, dl = sqrtf(dx * dx + dz * dz);
                if (dl > 1.5f) {
                    actor_update(a, w, dx / dl * 0.6f, dz / dl * 0.6f, 0, 0, dt);
                } else {
                    actor_update(a, w, 0, 0, 0, 0, dt);
                    face(a, w->posts[pi].yaw, dt);
                }
                continue;
            }
            if (pd->hostile && pd->armed) {
                fight(ps, i, w, hero, -1, car, dt);
                continue;
            }
            a->aim = MAX(0.0f, a->aim - dt * 3);
            if (pd->demo && pd->flee_t > 2.5f) pd->flee_t = 2.5f; /* demonstrators: a short scatter, then back into the march */
            if (pd->flee_t > 0) { /* run away from Redbeard, then find the pavement again */
                pd->flee_t -= dt;
                f32 dx = a->pos.x - hero.x, dz = a->pos.z - hero.z, d = sqrtf(dx * dx + dz * dz) + 1e-3f;
                actor_update(a, w, dx / d * 0.6f, dz / d * 0.6f, 0, 0, dt); /* slower than Redbeard: he can catch them */
                if (d > 75.0f) pd->flee_t = 0; /* far enough: calms down, back to what it was doing */
                if (pd->flee_t <= 0) pd->wi = nearest_walk(w, a->pos);
                continue;
            }
            if (pd->block) { /* round 69: the blockade - sit on the road, the first one starts the chants */
                f32 sx = pd->block_pos.x - a->pos.x, sz = pd->block_pos.z - a->pos.z, sl = sqrtf(sx * sx + sz * sz);
                if (sl > 1.5f) { /* (back to its place after a fright) */
                    a->sit = 0;
                    actor_update(a, w, sx / sl * 0.6f, sz / sl * 0.6f, 0, 0, dt);
                    continue;
                }
                GroundHit gh;
                f32 gy = world_ground(w, pd->block_pos.x, pd->block_pos.z, pd->block_pos.y + 3.0f, &gh) ? gh.y : pd->block_pos.y;
                a->sit = 2;
                a->pos = v3(pd->block_pos.x, gy + 0.75f - a->hip_height * 0.58f, pd->block_pos.z);
                a->yaw = pd->block_yaw;
                a->vel = v3(0, 0, 0);
                a->speed = 0;
                a->on_ground = 1;
                a->cheer = fmodf(ps->age * 0.7f + (f32)i * 1.3f, 4.0f) < 0.6f ? 0.5f : 0.0f; /* a fist up now and then */
                actor_animate(a, dt);
                if (pd->demo - 1 == i || !ps->p[pd->demo - 1].active || !ps->p[pd->demo - 1].block) {
                    pd->shout_t -= dt;
                    if (pd->shout_t <= 0) {
                        pd->shout_t = frnd(3.0f, 5.5f);
                        int mem[8], nm = 0;
                        for (int k = 0; k < MAX_STREET && nm < 8; k++)
                            if (ps->p[k].active && ps->p[k].block && ps->p[k].demo == pd->demo) mem[nm++] = k;
                        if (nm) {
                            int k = mem[rnd() % (u32)nm];
                            event(ps, PEV_CHANT, k, ps->p[k].a.pos, ps->p[k].a.pos, 1); /* (hit 1: the blockade's own slogans) */
                        }
                    }
                }
                continue;
            }
            if (pd->demo) { /* demonstrators: march behind the leader, signs up, now and then a chant in chorus */
                Ped *ld = &ps->p[pd->demo - 1];
                int leader = pd->demo - 1 == i;
                if (!leader && (!ld->active || ld->state == PED_DEAD || ld->demo != pd->demo)) {
                    /* the leader is gone: this one takes over (the march - and the signs - go on; before, they all dropped
                     * their signs as soon as the leader was down) */
                    int old = pd->demo;
                    for (int k = 0; k < MAX_PEDS; k++)
                        if (ps->p[k].active && ps->p[k].demo == old) ps->p[k].demo = i + 1;
                    leader = 1;
                }
                if (leader) {
                    a->cheer = pd->sign ? 0.4f : 0.0f;
                    pd->shout_t -= ps->demo_song ? 0.0f : dt; /* (21-12: their song plays - no chants over it) */
                    if (pd->shout_t <= 0) { /* one at a time, in turn, little pauses between (else nobody understands a word) */
                        pd->shout_t = frnd(2.5f, 5.5f);
                        int mem[12], nm = 0;
                        for (int k = 0; k < MAX_STREET && nm < 12; k++)
                            if (ps->p[k].active && ps->p[k].demo == pd->demo && ps->p[k].state == PED_WALK && ps->p[k].flee_t <= 0) mem[nm++] = k;
                        static int turn;
                        if (nm) {
                            int k = mem[turn++ % nm];
                            event(ps, PEV_CHANT, k, ps->p[k].a.pos, ps->p[k].a.pos, 0);
                        }
                    }
                    pd->timer -= dt;
                    if (pd->timer <= 0) { /* the road is on the open side of the pavement: the march spills onto it */
                        pd->timer = 2.0f;
                        Vec3 f = v3(cosf(a->yaw), 0, -sinf(a->yaw)), s = v3(-f.z, 0, f.x), e = v3_add(a->pos, v3(0, 3, 0));
                        f32 r1 = world_raycast(w, e, v3_add(e, v3_scale(s, 10.0f))), r2 = world_raycast(w, e, v3_add(e, v3_scale(s, -10.0f)));
                        pd->road_side = r1 >= r2 ? s : v3_scale(s, -1.0f);
                    }
                } else {
                    a->cheer = pd->sign ? 0.4f : 0.0f;
                    int idx = 0;
                    for (int k = 0; k < i; k++) idx += k != pd->demo - 1 && ps->p[k].active && ps->p[k].demo == pd->demo;
                    Vec3 f = v3(cosf(ld->a.yaw), 0, -sinf(ld->a.yaw));
                    int row = idx / 3 + 1, col = idx % 3;
                    if ((pd->form_t -= dt) <= 0) { /* is there room for its column? (a fence, a slope, the base's edge: walk in line) */
                        pd->form_t = 0.6f;
                        pd->form_col = col;
                        if (col) {
                            Vec3 e = v3_add(ld->a.pos, v3(0, 2.0f, 0));
                            Vec3 q = v3_add(e, v3_add(v3_scale(f, -3.4f * (f32)row), v3_scale(ld->road_side, (f32)col * 3.2f)));
                            GroundHit gh;
                            if (world_raycast(w, e, q) < 0.98f || !world_ground(w, q.x, q.z, q.y + 2.0f, &gh) || fabsf(gh.y - ld->a.pos.y) > 1.4f)
                                pd->form_col = 0;
                        }
                    }
                    col = pd->form_col;
                    Vec3 tg = v3_add(ld->a.pos, v3_add(v3_scale(f, -3.4f * (f32)(col ? row : idx + 1)), v3_scale(ld->road_side, (f32)col * 3.2f)));
                    f32 tx = tg.x - a->pos.x, tz = tg.z - a->pos.z, tl = sqrtf(tx * tx + tz * tz) + 1e-3f;
                    pd->stuck_t = tl > 6.0f && v3_len(v3(a->vel.x, 0, a->vel.z)) < 1.0f ? pd->stuck_t + dt : 0.0f;
                    if (tl > 140.0f || pd->stuck_t > 3.0f) { /* really lost / stuck on something: catch up (else they run back to the group) */
                        Vec3 behind = v3_add(ld->a.pos, v3_scale(f, -3.4f * (f32)(idx + 1)));
                        a->pos = v3_add(pd->stuck_t > 3.0f ? behind : tg, v3(0, 1, 0));
                        pd->stuck_t = 0;
                    }
                    f32 pace = tl > 1.5f ? MIN(1.0f, tl / 5.0f) : 0.0f;
                    actor_update(a, w, tx / tl * pace, tz / tl * pace, tl > 12.0f, 0, dt);
                    if (tl <= 1.5f) face(a, ld->a.yaw, dt);
                    continue;
                }
            }
            if (pd->noob) { /* his own feet (noob.c): zigzag along the pavement, off it after whatever he fancies, then back */
                Vec3 t = w->walk[pd->wi];
                f32 nx, nz, tl = dist2(t, a->pos);
                int storm = noob_storming();
                if (!storm && tl > 45.0f * 45.0f) pd->wi = nearest_walk(w, a->pos);
                else if (!storm && tl < 3.0f * 3.0f) advance(pd, w);
                pd->stuck_t = v3_len(v3(a->vel.x, 0, a->vel.z)) < 1.0f && pd->wait <= 0 ? pd->stuck_t + dt : 0.0f;
                if (pd->stuck_t > 1.5f) pd->stuck_t = 0, pd->dir = -pd->dir, advance(pd, w);
                int run = noob_feet(ps, i, w->walk[pd->wi], &nx, &nz);
                if (pd->wait > 0) pd->wait -= dt, nx = nz = 0;
                noob_pose(a, ps->age);
                actor_update(a, w, nx, nz, run, 0, dt);
                if (a->pos.y < t.y - 15.0f) pd->active = 0;
                continue;
            }
            Vec3 t = w->walk[pd->wi];
            f32 dx = t.x - a->pos.x, dz = t.z - a->pos.z, dl = sqrtf(dx * dx + dz * dz);
            if (dl < 2.0f) {
                advance(pd, w);
                if (rnd() % 400 == 0) pd->wait = frnd(1, 3); /* stop for a chat now and then */
            }
            f32 mx = 0, mz = 0;
            f32 react = ps->siren ? 30.0f : 8.0f + pd->pace * 20.0f; /* some notice the car late (the siren: all of them, early) */
            if (pd->dive_t > 0 && (pd->dive_t -= dt) <= 1.3f) a->cheer = 0; /* (the dive over: arms down) */
            if (car && fabsf(car->speed) > (ps->siren ? 5.0f : 15.0f) && dist2(car->pos, a->pos) < react * react && fabsf(car->pos.y - a->pos.y) < 6.0f) { /* jump out of the way! */
                Vec3 f = car_forward(car), d = v3_sub(a->pos, car->pos);
                if (car->speed < 0) f = v3_scale(f, -1.0f);
                f32 dl2 = sqrtf(d.x * d.x + d.z * d.z) + 1e-3f, ahead = (d.x * f.x + d.z * f.z) / dl2;
                if (ahead > (ps->siren ? 0.35f : 0.6f)) {
                    f32 side = d.x * -f.z + d.z * f.x; /* which side of the car's path we are on */
                    f32 sx = -f.z * (side >= 0 ? 1.0f : -1.0f), sz = f.x * (side >= 0 ? 1.0f : -1.0f);
                    if (ps->siren && fabsf(side) < 12.0f && dl2 < 26.0f && pd->dive_t <= 0 && a->on_ground) {
                        /* 18-12: the police car with its siren - he throws himself aside, a long dive, arms up */
                        a->vel = v3(sx * 16.0f, 7.5f, sz * 16.0f), a->on_ground = 0;
                        pd->dive_t = 2.0f;
                        if (TESTENV("BRW_TEST_SIREN")) LOG("siren: ped %d dives aside (%.2f s)", i, ps->age);
                    }
                    if (ps->siren) { /* (no freezing for the siren: they all get out of the way) */
                        a->cheer = pd->dive_t > 1.3f ? 1.0f : 0.0f;
                        actor_update(a, w, sx, sz, 1, 0, dt);
                        continue;
                    }
                    if (i & 1) /* half of them freeze in panic */
                        actor_update(a, w, 0, 0, 0, 0, dt);
                    else
                        actor_update(a, w, sx, sz, 1, 0, dt);
                    continue;
                }
            }
            if (pd->talk) { /* chatting: face the other one; the chat ends when the time is up or the other one left */
                Ped *o = &ps->p[pd->talk - 1];
                if (pd->wait <= 0 || !o->active || o->state != PED_WALK || o->talk != i + 1 || pd->flee_t > 0) {
                    pd->talk = 0;
                    pd->wait = 0;
                } else {
                    face(a, atan2f(-(o->a.pos.z - a->pos.z), o->a.pos.x - a->pos.x), dt);
                    a->cheer = fmodf(ps->age + (f32)i * 1.7f, 5.0f) < 0.5f ? 0.25f : 0.0f; /* a gesture now and then */
                    if (pd->argue_t > 0) { /* a quarrel: fists in the air, shouting - then it turns deadly */
                        pd->argue_t -= dt;
                        a->cheer = 0.5f + 0.5f * sinf(ps->age * 6.0f + i);
                        pd->shout_t -= dt;
                        if (pd->shout_t <= 0) {
                            pd->shout_t = frnd(2.0f, 3.5f);
                            event(ps, PEV_SHOUT, i, a->pos, a->pos, 0);
                        }
                        if (pd->argue_t <= 0) {
                            int k = pd->talk - 1;
                            pd->talk = o->talk = 0;
                            pd->wait = o->wait = 0;
                            pd->argue_t = o->argue_t = 0;
                            a->cheer = o->a.cheer = 0;
                            if (!pd->armed) pd->armed = attack_weapon();
                            if (!o->armed) o->armed = attack_weapon();
                            pd->foe = k + 1;
                            o->foe = i + 1;
                        }
                    }
                }
            } else if (pd->wait <= 0 && i < MAX_STREET && !pd->demo && !pd->squad && !pd->has_goal && (rnd() % (pd->hothead ? 120u : 300u)) == 0) {
                for (int k = 0; k < MAX_STREET; k++) { /* someone to talk to close by? both stop for ~20 s */
                    Ped *o = &ps->p[k];
                    if (k == i || !o->active || o->state != PED_WALK || o->talk || o->noob || o->demo || o->squad || o->merc || o->hostile ||
                        o->has_goal || o->flee_t > 0 || o->berserk || o->brawl_t > 0 || dist2(o->a.pos, a->pos) > 7.0f * 7.0f) continue;
                    pd->talk = k + 1;
                    o->talk = i + 1;
                    pd->wait = o->wait = frnd(16.0f, 24.0f);
                    if (pd->hothead || o->hothead ? rnd() % 4 != 0 : rnd() % 3 == 0) { /* not a friendly chat: a quarrel */
                        pd->argue_t = frnd(7.0f, 11.0f);
                        o->argue_t = pd->argue_t + 30.0f; /* the first one decides when it turns into a fight */
                        pd->wait = o->wait = pd->argue_t + 1.0f;
                        pd->shout_t = 0.5f;
                        o->shout_t = 1.8f;
                    }
                    break;
                }
            }
            if (pd->wait > 0) {
                pd->wait -= dt;
            } else if (dist2(hero, a->pos) > 3.5f * 3.5f && dl > 0.01f) { /* make way for Redbeard */
                mx = dx / dl * pd->pace;
                mz = dz / dl * pd->pace;
                /* someone coming the other way (or standing) right in front: step to the right and pass them */
                f32 fx = dx / dl, fz = dz / dl, rx = -fz, rz = fx, side = 0;
                for (int k = 0; k < MAX_PEDS; k++) {
                    const Ped *o = &ps->p[k];
                    if (k == i || !o->active || o->state != PED_WALK || o->riding) continue;
                    f32 ox = o->a.pos.x - a->pos.x, oz = o->a.pos.z - a->pos.z;
                    f32 ahead = ox * fx + oz * fz, lat = ox * rx + oz * rz;
                    if (ahead > 0.0f && ahead < 6.0f && fabsf(lat) < 2.2f && fabsf(o->a.pos.y - a->pos.y) < 3.0f)
                        side = MAX(side, (1.0f - ahead / 6.0f) * (lat > 0.6f ? 0.4f : 1.0f)); /* (already beside us on the right: less) */
                }
                if (side > 0) {
                    mx -= rx * side * pd->pace * 1.2f; /* (to our right: -r, as both do it they pass each other) */
                    mz -= rz * side * pd->pace * 1.2f;
                }
            }
            actor_update(a, w, mx, mz, pd->buy == BUY_SPEED, pd->buy == BUY_JUMP && a->on_ground, dt);
            if (a->pos.y < t.y - 15.0f && !pd->shadow) pd->active = 0; /* fell off somewhere: recycle */
        } else if (pd->state == PED_FLY && pd->held) { /* held up in front of Redbeard: kicks its legs */
            pd->timer = 0;
            pd->roll = 0.25f * sinf(ps->age * 9.0f + i);
            a->on_ground = 0;
            actor_animate(a, dt);
        } else if (pd->state == PED_FLY) {
            pd->timer += dt;
            pd->vel.y -= PED_GRAVITY * (pd->thrown == 1 ? 0.82f : 1.0f) * dt; /* thrown: a long, high arc */
            Vec3 old = a->pos;
            a->pos = v3_add(a->pos, v3_scale(pd->vel, dt));
            f32 hsp = sqrtf(pd->vel.x * pd->vel.x + pd->vel.z * pd->vel.z);
            if (hsp > 6.0f) { /* bonk into walls: bounce back */
                Vec3 a0 = v3_add(old, v3(0, 2.0f, 0)), a1 = v3_add(a->pos, v3(0, 2.0f, 0));
                f32 hit = world_raycast(w, a0, a1);
                if (hit < 1.0f) {
                    a->pos.x = old.x + (a->pos.x - old.x) * MAX(0.0f, hit - 0.1f);
                    a->pos.z = old.z + (a->pos.z - old.z) * MAX(0.0f, hit - 0.1f);
                    pd->vel.x *= -0.4f;
                    pd->vel.z *= -0.4f;
                    pd->roll_v *= -1.2f;
                    event(ps, PEV_BONK, i, a->pos, a->pos, (int)hsp);
                    if (pd->thrown == 1 && hsp > 10.0f) { pd->thrown = 2; peds_hurt(ps, i, 1, v3(0, 0, 0), 0); }
                }
            }
            if (pd->thrown && hsp > 9.0f) /* bowling: a thrown person knocks others over */
                for (int k = 0; k < MAX_PEDS; k++) {
                    Ped *o = &ps->p[k];
                    if (k == i || !o->active || o->state != PED_WALK || o->merc || dist2(o->a.pos, a->pos) > 2.6f * 2.6f ||
                        fabsf(o->a.pos.y - a->pos.y) > 4.0f) continue;
                    peds_hurt(ps, k, 1, v3(pd->vel.x / hsp, 0, pd->vel.z / hsp), hsp * 0.6f);
                    pd->vel.x *= 0.6f;
                    pd->vel.z *= 0.6f;
                    event(ps, PEV_BONK, i, a->pos, a->pos, (int)hsp);
                    if (pd->thrown == 1) { pd->thrown = 2; peds_hurt(ps, i, 1, v3(0, 0, 0), 0); }
                }
            pd->roll += pd->roll_v * dt;
            a->yaw += pd->roll_v * 0.3f * dt;
            a->aim = 0;
            GroundHit g;
            if (pd->blown && pd->hp > 0 && pd->vel.y < 0 && (in_deep_water(w, a->pos) || world_in_lava(w, a->pos) || pd->timer > 5.5f)) { /* the tornado drowns nobody */
                a->pos = pd->blow_at;
                pd->vel = v3(0, 0, 0), pd->timer = 0.3f;
            }
            if (pd->vel.y < 0 && !pd->held && !pd->merc && in_deep_water(w, a->pos)) { /* thrown / knocked into the sea: drowned */
                drown(ps, i, w);
                continue;
            }
            if (pd->vel.y < 0 && world_ground(w, a->pos.x, a->pos.z, a->pos.y + 2.0f, &g) && a->pos.y <= g.y) {
                a->pos.y = g.y;
                f32 vy = -pd->vel.y;
                if (vy > 9.0f && pd->bounces < 3 && pd->timer > 0.1f) { /* boing: bounces and tumbles on */
                    pd->bounces++;
                    pd->vel.y = vy * 0.42f;
                    pd->vel.x *= 0.7f;
                    pd->vel.z *= 0.7f;
                    pd->roll_v *= 0.8f;
                    event(ps, PEV_BONK, i, a->pos, a->pos, (int)vy);
                    if (pd->thrown == 1 && (vy > 14.0f || hsp > 14.0f)) { pd->thrown = 2; peds_hurt(ps, i, 1, v3(0, 0, 0), 0); }
                } else if (pd->timer > 0.2f) { /* landed: lie flat for a moment - or for good */
                pd->thrown = 0;
                pd->blown = 0;
                pd->bounces = 0;
                    pd->roll = 1.5707963f * (pd->roll_v > 0 ? 1 : -1);
                    if (pd->hp <= 0) {
                        pd->state = PED_DEAD;
                        pd->dead_t = DEAD_TIME;
                        if (pd->hero_dmg) ps->kills++, ps->zkills += pd->zombie != 0; /* only Redbeard's kills (the police, the radio) */
                        post_gone(ps, pd->post); /* back only after 5 min away from the base */
                    } else {
                        pd->state = PED_LIE;
                        pd->timer = frnd(1.8f, 3.0f);
                    }
                    if (ps->test) LOG("ped landed at %.0f %.0f hp %d", a->pos.x, a->pos.z, pd->hp);
                }
            }
            if (pd->timer > 6.0f && pd->shadow) { /* (Shadow Redbeard never goes: back on his feet on the ground below) */
                f32 th;
                if (world_terrain(w, a->pos.x, a->pos.z, &th, NULL)) a->pos.y = th;
                pd->state = PED_LIE, pd->timer = 1.0f, pd->vel = v3(0, 0, 0), a->vel = v3(0, 0, 0);
            } else if (pd->timer > 6.0f) pd->active = 0; /* flew into the sea or the sky */
            actor_animate(a, dt);
        } else if (pd->state == PED_LIE) {
            pd->timer -= dt;
            if (pd->timer <= 0) { /* back on the feet, back to the pavement */
                pd->state = PED_WALK;
                pd->roll = 0;
                pd->vel = v3(0, 0, 0); /* (vel doubles as a stroll target: the fling velocity sent them towards world ~0,0) */
                pd->shout_t = 0;
                pd->wi = nearest_walk(w, a->pos);
                a->on_ground = 1;
            }
            a->speed = 0;
            actor_animate(a, dt);
        } else { /* dead: after a moment the body becomes a corpse (stays a few minutes), the slot is free */
            pd->dead_t -= dt;
            if (pd->dead_t <= DEAD_TIME - 4.0f) {
                int c = 0;
                if (ps->ncorpse < 24) c = ps->ncorpse++;
                else for (int k = 1; k < 24; k++) if (ps->corpse[k].t < ps->corpse[c].t) c = k; /* the oldest goes */
                ps->corpse[c].a = *a;
                ps->corpse[c].roll = pd->roll;
                ps->corpse[c].t = pd->drowned ? 5.0f : 180.0f; /* (in the sea: floats a moment more, then sinks away) */
                /* 16-12: who the ambulance may bring back - never Shadow Redbeard (nor other special people: soldiers, the big
                 * and the small, the drowned and those gone in the ice, Skuddi; 17-12: Basil-Brine = shadow 2) */
                if (pd->gunn) ps->gunn_hired = 0; /* (20-12: Ben Gunn fell - back on his island later, to be hired again) */
                ps->corpse[c].revive = !(pd->shadow || pd->goblin || pd->noob || pd->zombie || pd->army || pd->mob || pd->guide || pd->nursery || pd->merc || pd->custom || pd->dress || pd->icemerc || pd->big || pd->mini || pd->drowned ||
                                         pd->vanish || pd->skuddi || pd->medic || pd->army || pd->mob || pd->guide || pd->nursery || pd->riding || a->draw_scale > 0);
                if (pd->shadow == 2 && TESTENV("BRW_LOGBRINE")) LOG("brine: his body lies at %.0f %.0f (corpse %d, revive %d)", a->pos.x, a->pos.z, c, ps->corpse[c].revive);
                ps->corpse[c].voice = (u8)pd->voice;
                ps->corpse[c].claimed = 0;
                pd->active = 0;
            }
        }
    }
    u8 sep[MAX_PEDS]; /* 22-12: who can be pushed, found once (not 64 x 63 / 2 times: each Ped is ~6 KB, every look a cache miss) */
    int nsep = 0;
    for (int i = 0; i < MAX_PEDS; i++) {
        const Ped *q = &ps->p[i];
        if (q->active && q->state == PED_WALK && !q->riding && !q->held && !q->a.sit && !q->a.on_ladder) sep[nsep++] = (u8)i;
    }
    for (int si = 0; si < nsep; si++) { /* never inside each other: people on foot that overlap are pushed apart */
        const int i = sep[si];
        Ped *p1 = &ps->p[i];
        for (int sk = si + 1; sk < nsep; sk++) {
            Ped *p2 = &ps->p[sep[sk]];
            f32 dx = p2->a.pos.x - p1->a.pos.x, dz = p2->a.pos.z - p1->a.pos.z, d2 = dx * dx + dz * dz;
            const f32 R = 2.0f;
            if (d2 >= R * R || fabsf(p2->a.pos.y - p1->a.pos.y) > 2.5f) continue;
            f32 d = sqrtf(d2);
            if (d < 1e-3f) { dx = (i & 1) ? 1.0f : -1.0f; dz = 0.3f; d = 1.04f; } /* (exactly on top: any way out) */
            f32 push = (R - d) * 0.5f / d;
            int f1 = p1->frozen_t > 0, f2 = p2->frozen_t > 0; /* (an ice block doesn't move for a walker) */
            f32 w1 = f1 ? 0.0f : f2 ? 2.0f : 1.0f, w2 = f2 ? 0.0f : f1 ? 2.0f : 1.0f;
            p1->a.pos.x -= dx * push * w1; p1->a.pos.z -= dz * push * w1;
            p2->a.pos.x += dx * push * w2; p2->a.pos.z += dz * push * w2;
        }
    }
    for (int c = 0; c < ps->ncorpse; c++) /* taken away after three minutes */
        if ((ps->corpse[c].t -= dt) <= 0) ps->corpse[c--] = ps->corpse[--ps->ncorpse];
    for (int i = 0; i < MAX_PEDS; i++) { /* round 69e: Skuddi turns to Redbeard (and his sign with him) when he is near */
        Ped *pd = &ps->p[i];
        if (!pd->active || !pd->skuddi || pd->state != PED_WALK || pd->flee_t > 0) continue;
        Vec3 d = v3_sub(hero, pd->a.pos);
        if (d.x * d.x + d.z * d.z > 60.0f * 60.0f || d.x * d.x + d.z * d.z < 0.5f) continue;
        static f32 syk_[3] = {99.0f, 99.0f, 99.0f}; /* (his own heading: the post code puts the post's yaw back every frame) */
        f32 *syp = &syk_[pd->skuddi & 1 ? 1 : 2];
        #define sy_ (*syp)
        if (sy_ > 50.0f) sy_ = pd->a.yaw;
        f32 want = atan2f(-d.z, d.x), dy = want - sy_;
        while (dy > 3.14159265f) dy -= 6.2831853f;
        while (dy < -3.14159265f) dy += 6.2831853f;
        sy_ += CLAMP(dy, -3.0f * MAX(dt, 0.016f), 3.0f * MAX(dt, 0.016f));
        pd->a.yaw = sy_;
        #undef sy_
        static int skl_; if (TESTENV("BRW_LOGSKUDDI") && ++skl_ % 60 == 0) LOG("skuddi %d: yaw %.2f want %.2f state %d", i, pd->a.yaw, want, pd->state);
    }
}

int peds_skuddi(const Peds *ps) {
    for (int i = 0; i < MAX_PEDS; i++)
        if (ps->p[i].active && ps->p[i].skuddi == 1) return i;
    return -1;
}
int peds_gunn(const Peds *ps) {
    for (int i = 0; i < MAX_PEDS; i++)
        if (ps->p[i].active && ps->p[i].skuddi == 2) return i;
    return -1;
}

#ifdef BRW_N3DS
#define PED_DRAW 160.0f
#define PED_VIEW_COS 0.6f
#elif defined(__3DS__)
#define PED_DRAW 100.0f
#define PED_VIEW_COS 0.6f /* (round 62: the screen's half width is ~0.77 rad: cos 0.72 - with a margin for the figure) */ /* (3DS: fewer figures drawn - each is several draw calls and CPU skinning) */
#else
#define PED_DRAW 200.0f
#define PED_VIEW_COS 0.0f
#endif
void peds_draw(Peds *ps, Vec3 eye, Vec3 view_dir) {
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped *pd = &ps->p[i];
        if (!pd->active) continue;
        Vec3 d = v3_sub(pd->a.pos, eye);
        f32 dd = v3_dot(d, d);
        if (dd > PED_DRAW * PED_DRAW || world_planet_hides(ps->last_w, eye, pd->a.pos)) continue;
        if (dd > 20.0f * 20.0f && v3_dot(d, view_dir) < PED_VIEW_COS * sqrtf(dd)) continue; /* behind the camera (3DS: or off the side of the screen) */
        if (ps->last_w && ps->last_w->nrooms && !TESTENV("BRW_NOROOMS") && world_room_hides(ps->last_w, eye, pd->a.pos)) { ps->room_hidden++; continue; } /* 18-12: inside a house, we outside (or the other way) */
        if (ps->club_only) {
            Vec3 c = v3_sub(pd->a.pos, ps->club_c);
            if (fabsf(v3_dot(c, ps->club_ax)) > ps->club_hx + 2.0f || fabsf(v3_dot(c, ps->club_az)) > ps->club_hz + 2.0f || fabsf(c.y) > 14.0f) continue;
        }
        f32 sink = pd->frozen_t > 0 && pd->frozen_t < ICE_MELT ? (1.0f - pd->frozen_t / ICE_MELT) * 4.8f : pd->rise_t > 0 ? MIN(1.0f, pd->rise_t / 2.6f) * 5.2f : 0.0f; /* melting; coming up out of the ground */
        pd->a.pos.y -= sink;
        if (pd->state != PED_DEAD && pd->state != PED_LIE) { /* see-through while they stand between the camera and Redbeard (round 62: his
                                                       * soldiers; 19-12 (3): everyone - a flock of activists hid him) */
            f32 FH = pd->big == 2 ? ULTRA_H : pd->big ? 2.0f : 1.0f, FW = pd->big == 2 ? ULTRA_W : pd->big ? 1.5f : 1.0f;
            Vec3 c = v3_add(pd->a.pos, v3(0, 2.2f * FH, 0)), t = v3_add(ps->hero_at, v3(0, 2.0f, 0));
            Vec3 seg = v3_sub(t, eye), rel = v3_sub(c, eye);
            f32 sl = v3_dot(seg, seg), u = sl > 0 ? v3_dot(rel, seg) / sl : 0;
            int block = 0;
            if (u > 0.0f && u < 1.0f && !pd->seated) {
                Vec3 off = v3_sub(rel, v3_scale(seg, u));
                block = v3_dot(off, off) < (2.6f * FW) * (2.6f * FW);
            }
            pd->fade = CLAMP(pd->fade + (block ? 0.12f : -0.08f), 0.0f, 1.0f); /* (eased per frame) */
            pd->a.alpha = pd->fade > 0.01f ? (u8)(255.0f - pd->fade * 165.0f) : 0;
            if (pd->custom && TESTENV("BRW_LOGDESIGN")) { static int n_; if (++n_ % 60 == 0) LOG("custom %d: head %p raw %d helmet_over %.2f hide %d alpha %d fade %.2f model %p", i, (void *)pd->a.head, pd->a.head_raw, pd->a.helmet_over, pd->a.b_hide, pd->a.alpha, pd->fade, (void *)pd->a.model); }
            if (TESTENV("BRW_LOGFADE")) LOG("ultra fade %.2f u %.2f alpha %d", pd->fade, u, pd->a.alpha);
        } else if (pd->fade > 0) pd->fade = 0, pd->a.alpha = 0;
        actor_draw_tilted(&pd->a, pd->roll, (pd->state == PED_LIE || pd->state == PED_DEAD) ? 0.8f : 0.0f);
        pd->a.pos.y += sink;
        const struct Model *sgn = pd->skuddi == 1 ? g_qr_sign : pd->sign && pd->sign <= ps->nsign ? ps->sign[pd->sign - 1] : NULL;
        if (sgn && pd->state == PED_WALK && dd < 140.0f * 140.0f) { /* the protest sign (Skuddi's QR sign), held up */
            Vec3 h = actor_hand(&pd->a);
            f32 cy = cosf(pd->a.yaw), sy = sinf(pd->a.yaw);
            f32 so = pd->skuddi == 1 ? 2.1f : 0.0f, dn = pd->skuddi == 1 ? 3.6f : 1.4f; /* (Skuddi: the big QR board beside him, at eye height) */
            Mat4 m = {{cy, 0, -sy, 0, 0, 1, 0, 0, sy, 0, cy, 0, h.x + sy * so, h.y - dn, h.z + cy * so, 1}};
            r_draw_model(sgn, &m);
        }
    }
    Mat4 bm;
    if (peds_banner_at(ps, &bm) && dist2(ps->blk_c, eye) < 220.0f * 220.0f) r_draw_model(ps->banner, &bm); /* round 69: the blockade's banner across the road */
    for (int c = 0; c < ps->ncorpse; c++) {
        Vec3 d = v3_sub(ps->corpse[c].a.pos, eye);
        f32 dd = v3_dot(d, d);
        if (dd > 150.0f * 150.0f || (dd > 20.0f * 20.0f && v3_dot(d, view_dir) < PED_VIEW_COS * sqrtf(dd))) continue;
        actor_draw_tilted(&ps->corpse[c].a, ps->corpse[c].roll, 0.8f);
    }
}
