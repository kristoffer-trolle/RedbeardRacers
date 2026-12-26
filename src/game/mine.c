/* 21-12: the mine (see mine.h) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mine.h"
#include "safe.h"
#include "atmos.h"
#include "lang.h"
#include "../asset/arttex.h"
#include "../asset/meshbuild.h"
#include "../render/render.h"
#include "../platform/platform.h"

#define CH 16                 /* a chunk: CH x CH cells, one model */
#define NCX (MINE_W / CH)
#define NCZ (MINE_D / CH)
#define NSLOT 9               /* chunks built at once (the 3 x 3 round him: the fog ends before the next ring) */
#ifdef __3DS__
#define SLOT_MEM (16u << 10) /* (a chunk is ~2-5 KB, measured 21-12; a much-dug one more) */
#else
#define SLOT_MEM (32u << 10)
#endif
#define MAX_CAVE 127 /* (cells hold C_CAVE | its number: at most 127) */
#define MAX_TNT 16
#define HITS 3                /* blows for a block (TNT, a chest: 2) */
#define FADE_OUT 0.3f
#define FADE_IN 0.45f
#define C_AIR 0
#define C_BLOCK 1
#define C_GOLD 2
#define C_WPN 3
#define C_TNT 4
#define C_CHEST 5 /* 22-12: a money safe (solid, not broken by blows or TNT: {X} and a sum - safe.c) */
#define C_LIT 6 /* TNT, lit: still solid, drawn by itself (hopping, blinking) */
#define C_CAVE 0x80

enum { CAVE_KNIGHTS, CAVE_BASIL, CAVE_ISLANDERS, CAVE_SKELETONS, CAVE_BIG, CAVE_TREASURE, CAVE_KINDS };
enum { ACT_NONE, ACT_IN, ACT_OUT, ACT_DIED };

static struct {
    u8 *g;
    int ok, in, act, fading;
    f32 fade;
    struct { Arena a; u8 *mem; Model *m; int c; } slot[NSLOT]; /* c: the chunk it holds (-1 none) */
    u8 dirty[NCX * NCZ];
    struct { u8 x0, z0, x1, z1, kind, open, sx, sz; f32 safe_t; } cave[MAX_CAVE]; /* (sx, sz: its safe's cell; safe_t: empty - full again at 0) */
    int ncave;
    int hx, hz, hits;              /* the block being hit and how often */
    struct { int x, z; f32 t; } tnt[MAX_TNT]; /* lit TNT: blows up when t runs out */
    u32 rng;
    u32 t_stone, t_floor, t_tnt;
    Model *tntm;                   /* 21-12: a lit TNT block (it hops and blinks white) */
    const Sound *fuse;
    const Sound *clang[2];         /* 21-12: swords clashing from the nearest cave now and then - a clue where it is */
    f32 hint_t, hint2_t, hint_pan, hint_vol;
    Model *bit;                    /* a little piece of a block (flies off it) */
    Model *flash;                  /* 21-12: a hit block blinks white */
    int fx, fz; f32 flash_t;
    int built_first;
} M;

static u32 rnd_(void) { M.rng = M.rng * 1664525u + 1013904223u; return M.rng >> 8; }
static u8 *cell(int x, int z) { return x >= 0 && z >= 0 && x < MINE_W && z < MINE_D ? &M.g[z * MINE_W + x] : NULL; }
static int solid(int x, int z) { u8 *c = cell(x, z); return !c || (*c && *c <= MINE_SOLID); }
static Vec3 cell_mid(int x, int z) { return v3(MINE_X0 + (x + 0.5f) * MINE_CS, MINE_Y0, MINE_Z0 + (z + 0.5f) * MINE_CS); }
static void dirty_at(int x, int z) { /* the cell's chunk and, on a chunk's edge, the one beside it */
    for (int dz = -1; dz <= 1; dz++)
        for (int dx = -1; dx <= 1; dx++) {
            int cx = (x + dx) / CH, cz = (z + dz) / CH;
            if (x + dx >= 0 && z + dz >= 0 && cx < NCX && cz < NCZ) M.dirty[cz * NCX + cx] = 1;
        }
}

/* ---------------------------------------------------------------- the grid */
static void generate(void) {
    M.rng = 0x6d696e65u; /* (the same mine every game) */
    for (int i = 0; i < MINE_W * MINE_D; i++) {
        u32 r = rnd_() % 1000;
        M.g[i] = r < 67 ? C_GOLD : r < 134 ? C_WPN : r < 141 ? C_TNT : C_BLOCK; /* (21-12: 1 in 15 gold, 1 in 15 a weapon, a few TNT) */
    }
    for (int z = 0; z < 6; z++) /* where he lands: a room by the back wall (room for the camera) */
        for (int x = MINE_W / 2 - 4; x <= MINE_W / 2 + 4; x++) *cell(x, z) = C_AIR;
    M.ncave = 0;
    for (int tries = 0; tries < 20000 && M.ncave < MAX_CAVE; tries++) { /* (21-12: more and bigger - rooms to walk round in;
                                                                          * 22-12: more of them - a safe in every one) */
        int rx = 2 + (int)(rnd_() % 5), rz = 2 + (int)(rnd_() % 5);
        if (tries == 0) rx = rz = 3;
        int cx = 4 + rx + (int)(rnd_() % (u32)(MINE_W - 8 - 2 * rx)), cz = 10 + rz + (int)(rnd_() % (u32)(MINE_D - 14 - 2 * rz));
        if (tries == 0) cx = MINE_W / 2 + 1, cz = 6 + 3 + rz; /* (the first: just past the landing room's front wall - found at once) */
        int clash = 0;
        for (int k = 0; k < M.ncave && !clash; k++) /* (apart from the others by a wall of at least 2 blocks) */
            clash = cx - rx - 2 <= M.cave[k].x1 && cx + rx + 2 >= M.cave[k].x0 && cz - rz - 2 <= M.cave[k].z1 && cz + rz + 2 >= M.cave[k].z0;
        if (clash) continue;
        int n = M.ncave++, depth = cz * 100 / MINE_D; /* (deeper in: harder) */
        u32 r = rnd_() % 100;
        if (tries == 0) r = 40; /* (the first: knights) */
        int kind = r < 8 ? CAVE_TREASURE : r < (u32)(8 + depth / 5) ? CAVE_BIG : r < 38 ? CAVE_KNIGHTS : r < 55 ? CAVE_BASIL : r < 75 ? CAVE_ISLANDERS : CAVE_SKELETONS;
        M.cave[n].x0 = (u8)(cx - rx), M.cave[n].x1 = (u8)(cx + rx), M.cave[n].z0 = (u8)(cz - rz), M.cave[n].z1 = (u8)(cz + rz);
        M.cave[n].kind = (u8)kind, M.cave[n].open = 0;
        for (int z = cz - rz; z <= cz + rz; z++) /* an ellipse of air */
            for (int x = cx - rx; x <= cx + rx; x++) {
                f32 ex = (f32)(x - cx) / (rx + 0.5f), ez = (f32)(z - cz) / (rz + 0.5f);
                if (ex * ex + ez * ez <= 1.0f) *cell(x, z) = (u8)(C_CAVE | n);
            }
        { /* 22-12: a money safe in every cave, by its far side */
            int sz = cz + rz - 1 > cz ? cz + rz - 1 : cz;
            *cell(cx, sz) = C_CHEST;
            M.cave[n].sx = (u8)cx, M.cave[n].sz = (u8)sz, M.cave[n].safe_t = 0;
        }
    }
    LOG("mine: %d x %d blocks, %d caves", MINE_W, MINE_D, M.ncave);
}

/* ---------------------------------------------------------------- the chunks */
static const u32 k_tone[4] = {0xd8c8ae, 0xc2b296, 0xb8ae9c, 0xcab8a0};
static void face(MeshBuilder *mb, int dir, f32 x0, f32 z0, f32 x1, f32 z1, f32 y0, f32 y1, u32 rgb, f32 sh) {
    switch (dir) { /* (the same corners and turns as mb_box: seen from outside) */
    case 0: mb_quad_uv(mb, v3(x1, y0, z0), v3(x1, y1, z0), v3(x1, y1, z1), v3(x1, y0, z1), 0, 3, 1, 0, rgb, sh); break; /* +x */
    case 1: mb_quad_uv(mb, v3(x0, y0, z1), v3(x0, y1, z1), v3(x0, y1, z0), v3(x0, y0, z0), 0, 3, 1, 0, rgb, sh); break; /* -x */
    case 2: mb_quad_uv(mb, v3(x1, y0, z1), v3(x1, y1, z1), v3(x0, y1, z1), v3(x0, y0, z1), 0, 3, 1, 0, rgb, sh); break; /* +z */
    default: mb_quad_uv(mb, v3(x0, y0, z0), v3(x0, y1, z0), v3(x1, y1, z0), v3(x1, y0, z0), 0, 3, 1, 0, rgb, sh); break; /* -z */
    }
}
static Model *build_chunk(Arena *a, int ch) {
    int cx = ch % NCX, cz = ch / NCX;
    const f32 half = CH * MINE_CS * 0.5f, H = MINE_H;
    MeshBuilder mb;
    if (!mb_begin(&mb, a, half + 2.0f)) return NULL;
    /* the floor and the ceiling: one quad each */
    mb_texture(&mb, M.t_floor);
    mb_quad_uv(&mb, v3(-half, 0, -half), v3(-half, 0, half), v3(half, 0, half), v3(half, 0, -half), 0, 0, 16, 16, 0x8a7a66, 1.0f);
    mb_texture(&mb, 0);
    mb_quad(&mb, v3(-half, H, half), v3(-half, H, -half), v3(half, H, -half), v3(half, H, half), 0x2a221a, 1.0f);
    /* the blocks' sides facing air: one textured quad each (three stones stacked) */
    mb_texture(&mb, M.t_stone);
    static const int ddx[4] = {1, -1, 0, 0}, ddz[4] = {0, 0, 1, -1};
    static const f32 k_sh[4] = {0.92f, 0.78f, 1.0f, 0.7f};
    for (int z = cz * CH; z < cz * CH + CH; z++)
        for (int x = cx * CH; x < cx * CH + CH; x++) {
            u8 c = *cell(x, z);
            if (c == C_LIT || c == C_TNT) continue; /* (TNT: its own texture, below; lit: drawn by itself) */
            if (!c || c > MINE_SOLID || c == C_CHEST) { /* air: the mine's own walls round its edge (outside the grid) */
                f32 ax = (x - cx * CH) * MINE_CS - half, az = (z - cz * CH) * MINE_CS - half;
                for (int d = 0; d < 4; d++)
                    if (!cell(x + ddx[d], z + ddz[d])) {
                        f32 nx = ax + ddx[d] * MINE_CS, nz = az + ddz[d] * MINE_CS;
                        face(&mb, d ^ 1, nx, nz, nx + MINE_CS, nz + MINE_CS, 0, H, 0x7c8aa6, k_sh[d ^ 1]); /* (bluish grey: the end) */
                    }
                continue;
            }
            f32 x0 = (x - cx * CH) * MINE_CS - half, z0 = (z - cz * CH) * MINE_CS - half;
            u32 rgb = k_tone[(x * 7 + z * 13) & 3];
            for (int d = 0; d < 4; d++)
                if (!solid(x + ddx[d], z + ddz[d])) face(&mb, d, x0, z0, x0 + MINE_CS, z0 + MINE_CS, 0, H, rgb, k_sh[d]);
        }
    mb_texture(&mb, M.t_tnt); /* TNT: its own picture (tools/art/tnt_block.png) */
    for (int z = cz * CH; z < cz * CH + CH; z++)
        for (int x = cx * CH; x < cx * CH + CH; x++) {
            if (*cell(x, z) != C_TNT) continue;
            f32 x0 = (x - cx * CH) * MINE_CS - half, z0 = (z - cz * CH) * MINE_CS - half;
            for (int d = 0; d < 4; d++)
                if (!solid(x + ddx[d], z + ddz[d])) face(&mb, d, x0, z0, x0 + MINE_CS, z0 + MINE_CS, 0, H, 0xffffff, k_sh[d]);
        }
    mb_texture(&mb, 0);
    /* (22-12: the safes are drawn by themselves - mine_draw - open or shut) */
    return mb_finish(&mb, "mine chunk");
}
static int want(int ch, Vec3 me) { /* within the 3 x 3 round him */
    int cx = (int)floorf((me.x - MINE_X0) / (CH * MINE_CS)), cz = (int)floorf((me.z - MINE_Z0) / (CH * MINE_CS));
    return abs(ch % NCX - cx) <= 1 && abs(ch / NCX - cz) <= 1;
}
static void chunks_update(Vec3 me, int max_builds) {
    int cx = (int)floorf((me.x - MINE_X0) / (CH * MINE_CS)), cz = (int)floorf((me.z - MINE_Z0) / (CH * MINE_CS));
    for (int dz = -1; dz <= 1 && max_builds > 0; dz++)
        for (int dx = -1; dx <= 1 && max_builds > 0; dx++) {
            int x = cx + dx, z = cz + dz;
            if (x < 0 || z < 0 || x >= NCX || z >= NCZ) continue;
            int ch = z * NCX + x, s = -1;
            for (int k = 0; k < NSLOT; k++) if (M.slot[k].c == ch) s = k;
            if (s >= 0 && !M.dirty[ch]) continue;
            if (s < 0) /* a free slot, or one holding a chunk no longer wanted */
                for (int k = 0; k < NSLOT && s < 0; k++) if (M.slot[k].c < 0 || !want(M.slot[k].c, me)) s = k;
            if (s < 0) continue;
            if (M.slot[s].m) r_model_release(M.slot[s].m), M.slot[s].m = NULL;
            r_gpu_wait(); /* (the 3DS GPU may still be drawing last frame's model from this arena) */
            arena_reset_to(&M.slot[s].a, 0);
            M.slot[s].m = build_chunk(&M.slot[s].a, ch);
            M.slot[s].c = ch, M.dirty[ch] = 0;
            if (!M.slot[s].m) LOG("mine: chunk %d did not fit (%u KB)", ch, SLOT_MEM >> 10);
            else if (TESTENV("BRW_MINE")) LOG("mine: chunk %d built, %u bytes", ch, (unsigned)M.slot[s].a.used);
            max_builds--;
        }
}

/* ---------------------------------------------------------------- init */
void mine_init(Arena *a, World *w, const char *root) {
    memset(&M, 0, sizeof M);
    w->mine = NULL;
    if (w->mine_lad_top < 0 || w->mine_lad_in < 0 || !w->nlad) return;
    M.g = (u8 *)arena_alloc(a, MINE_W * MINE_D, 4);
    for (int k = 0; k < NSLOT; k++) {
        M.slot[k].mem = (u8 *)arena_alloc(a, SLOT_MEM, 32);
        if (!M.slot[k].mem) M.g = NULL;
        else arena_init(&M.slot[k].a, M.slot[k].mem, SLOT_MEM, "mine chunk");
        M.slot[k].c = -1;
    }
    if (!M.g) { LOG("mine: no room"); return; }
    generate();
    M.t_stone = art_tex(ART_MINE);
    M.t_tnt = art_tex(ART_TNT);
    M.fuse = snd_load(a, root, "sfx/fuse.bra");
    M.clang[0] = snd_load(a, root, "sfx/armor1.bra");
    M.clang[1] = snd_load(a, root, "sfx/armor3.bra");
    M.hint_t = 4.0f;
    M.t_floor = texcache_get("gamedata/racec2r0/ktgravl.brt");
    MeshBuilder mb;
    if (mb_begin(&mb, a, 1.0f)) {
        mb_box(&mb, v3(-0.35f, -0.35f, -0.35f), v3(0.35f, 0.35f, 0.35f), 0xb8a890);
        M.bit = mb_finish(&mb, "mine bit");
    }
    if (mb_begin(&mb, a, MINE_H + 1.0f)) { /* (a white box a hair bigger than a block) */
        const f32 e = MINE_CS * 0.5f + 0.06f;
        mb_box(&mb, v3(-e, 0.02f, -e), v3(e, MINE_H - 0.02f, e), 0xffffff);
        M.flash = mb_finish(&mb, "mine flash");
    }
    if (mb_begin(&mb, a, MINE_H + 1.0f)) { /* (a lit TNT block: the whole column, its picture three times up) */
        const f32 e = MINE_CS * 0.5f;
        mb_texture(&mb, M.t_tnt);
        mb_box_tiled(&mb, v3(-e, 0, -e), v3(e, MINE_H, e), 0xffffff, MINE_CS);
        M.tntm = mb_finish(&mb, "mine tnt");
    }
    w->mine = M.g;
    M.ok = 1;
}
int mine_safe_near(const Play *p) { /* 22-12: by a full safe in a cave he has reached */
    if (!M.ok || !M.in) return -1;
    Vec3 h = p->pl->hero.pos;
    for (int k = 0; k < M.ncave; k++) {
        if (!M.cave[k].open || M.cave[k].safe_t > 0) continue;
        Vec3 d = v3_sub(cell_mid(M.cave[k].sx, M.cave[k].sz), h);
        if (d.x * d.x + d.z * d.z < 5.5f * 5.5f) return k;
    }
    return -1;
}
void mine_safe_open(Play *p, int k) {
    (void)p;
    if (k >= 0 && k < M.ncave) M.cave[k].safe_t = SAFE_BACK;
}

/* (21-12: the mine stays as it is dug for the whole game - in through death and up and down the ladder;
 * a new game, a new mine. Nothing on the disk) */

/* ---------------------------------------------------------------- in and out */
static void say(Play *p, const char *msg, f32 t) {
    snprintf(p->cmb->msg, sizeof p->cmb->msg, "%s", msg);
    p->cmb->msg_t = t;
}
static void do_act(Play *p) {
    Combat *c = p->cmb;
    if (M.act == ACT_IN) {
        M.in = 1;
        play_move_hero(p, v3(MINE_X0 + (MINE_W / 2 + 0.5f) * MINE_CS, MINE_Y0 + 0.2f, MINE_Z0 + 2.2f * MINE_CS), -1.5707963f); /* (facing in) */
        c->amm[WPN_PICK] = 1, c->weapon = WPN_PICK; /* (his weapons come along, the pickaxe in his hand) */
        if (TESTENV("BRW_MINE_SAW")) c->amm[WPN_SAW] = 1, c->weapon = WPN_SAW; /* (test: digging with the chainsaw) */
        chunks_update(p->pl->hero.pos, 9);
        say(p, T("[BUILD] THE MINE! HIT THE BLOCKS WITH THE PICKAXE"), 4.0f);
        LOG("mine: down (%d caves)", M.ncave);
    } else {
        int died = M.act == ACT_DIED;
        M.in = 0;
        c->amm[WPN_PICK] = 0;
        if (c->weapon == WPN_PICK) c->weapon = c->amm[WPN_KNIFE] > 0 ? WPN_KNIFE : WPN_FIST;
        peds_clear_mobs(p->peds);
        for (int k = 0; k < M.ncave; k++) /* (a cave whose enemies were left: they are there again next time) */
            if (M.cave[k].open == 1) M.cave[k].open = 0;
        for (int k = 0; k < MAX_TNT; k++) /* (lit ones left behind: unlit again) */
            if (M.tnt[k].t > 0) M.tnt[k].t = 0, *cell(M.tnt[k].x, M.tnt[k].z) = C_TNT, dirty_at(M.tnt[k].x, M.tnt[k].z);
        play_move_hero(p, p->w->mine_out, 1.5707963f);

        LOG("mine: %s", died ? "knocked out - up by the pit" : "up the ladder");
    }
    M.act = ACT_NONE;
}
static void go(int act) {
    if (M.fading) return;
    M.act = act, M.fading = 1;
}
int mine_died(Play *p) {
    if (!M.in) return 0;
    M.act = ACT_DIED;
    do_act(p);
    M.fading = 2, M.fade = 1.0f;
    return 1;
}

/* ---------------------------------------------------------------- the caves */
static void open_cave(Play *p, int k) {
    if (M.cave[k].open == 2) return;
    int first = !M.cave[k].open;
    M.cave[k].open = 2; /* (2: reached; its people come once a trip - ACT_OUT puts 1 back to 0) */
    for (int z = M.cave[k].z0; z <= M.cave[k].z1; z++)
        for (int x = M.cave[k].x0; x <= M.cave[k].x1; x++)
            if (*cell(x, z) == (C_CAVE | k)) *cell(x, z) = C_AIR;
    int kind = M.cave[k].kind, depth = M.cave[k].z0 * 4 / MINE_D; /* 0..3 */
    int n = kind == CAVE_TREASURE ? 1 + (int)(rnd_() % 2) : kind == CAVE_BIG ? 1 : 2 + (int)(rnd_() % 2) + depth / 2; /* (22-12: every cave's
                                                                                                         * safe has a guard or more) */
    int sp = 0;
    for (int i = 0; i < n; i++) {
        int x = M.cave[k].x0 + (int)(rnd_() % (u32)(M.cave[k].x1 - M.cave[k].x0 + 1));
        int z = M.cave[k].z0 + (int)(rnd_() % (u32)(M.cave[k].z1 - M.cave[k].z0 + 1));
        if (solid(x, z)) { i--; if (++sp > 40) break; continue; }
        Vec3 at = v3_add(cell_mid(x, z), v3(0, 0.3f, 0));
        int kd, armed = 3, hp = 4 + depth * 2, big = 0;
        switch (kind) {
        case CAVE_KNIGHTS: kd = 4; break;
        case CAVE_BASIL: kd = i == 0 ? 5 : 6, hp += i == 0 ? 6 : 0; break; /* (Basil himself first, then his men) */
        case CAVE_ISLANDERS: kd = 7, armed = (i & 1) ? 13 : 2; break;
        case CAVE_SKELETONS: case CAVE_TREASURE: kd = 3; break;
        default: kd = (rnd_() & 1) ? 8 : 5, big = 1, hp = 14 + depth * 4; break; /* a mini boss: the king or Basil, big */
        }
        int s = peds_spawn_mob(p->peds, kd, at, (f32)(rnd_() % 628) / 100.0f, hp, armed, big, 1.0f + 0.15f * depth);
        if (s >= 0 && big) p->peds->p[s].rich = 5;
        else if (s >= 0 && (rnd_() % 3) == 0) p->peds->p[s].rich = 1;
    }
    say(p, T("[WARN] A CAVE - LOOK OUT!"), 3.0f);
    if (first) LOG("mine: cave %d (kind %d) reached - %d enemies", k, kind, n);
}

/* ---------------------------------------------------------------- blows */
static void bits(Play *p, Vec3 at, Vec3 f, int n) {
    if (!M.bit) return;
    PlayerState *pl = p->pl;
    for (int i = 0; i < n; i++) {
        int s = pl->ndeb < 24 ? pl->ndeb++ : (int)(rnd_() % 24);
        pl->deb[s].m = M.bit;
        pl->deb[s].xf = m4_identity();
        pl->deb[s].p = v3_add(at, v3((f32)(rnd_() % 100) / 50.0f - 1.0f, 1.0f + (f32)(rnd_() % 100) / 25.0f, (f32)(rnd_() % 100) / 50.0f - 1.0f));
        pl->deb[s].v = v3(-f.x * 6.0f + (f32)(rnd_() % 100) / 12.0f - 4.0f, 6.0f + (f32)(rnd_() % 60) / 10.0f, -f.z * 6.0f + (f32)(rnd_() % 100) / 12.0f - 4.0f);
        pl->deb[s].spin = 6.0f;
        pl->deb[s].t = 1.0f;
    }
}
static void blast(Play *p, int bx, int bz);
static void take(Play *p, int x, int z, Vec3 f) { /* the block goes */
    u8 *c = cell(x, z);
    if (!c || !*c || *c > MINE_SOLID || *c == C_CHEST) return; /* (22-12: a safe stays - TNT and all) */
    u8 what = *c;
    Combat *cb = p->cmb;
    Vec3 mid = cell_mid(x, z);
    if (what == C_TNT || what == C_LIT) { /* lit: the fuse hisses, it hops and blinks - then it blows up. Run! */
        if (what == C_LIT) return;
        for (int k = 0; k < MAX_TNT; k++)
            if (M.tnt[k].t <= 0) { M.tnt[k].x = x, M.tnt[k].z = z, M.tnt[k].t = 2.2f; break; }
        *c = C_LIT;
        dirty_at(x, z);
        if (M.fuse) snd_play(M.fuse, 1.0f, 1.0f, 0, 0);
        say(p, T("[FIRE] TNT! RUN!"), 2.5f);
        return;
    }
    *c = C_AIR;
    dirty_at(x, z);
    bits(p, mid, f, 6);
    if (what == C_GOLD) {
        int n = 1 + (int)(rnd_() % 2);
        combat_drop_gold(cb, v3_add(mid, v3(0, 0.5f, 0)), n);
        say(p, T("[GOLD] GOLD IN THE BLOCK!"), 2.5f);
    } else if (what == C_WPN) {
        static const int k_w[][2] = {{WPN_PISTOL, 4}, {WPN_BOW, 8}, {WPN_LASER, 10}, {WPN_SLIME, 5}, {WPN_FREEZE, 6}, {WPN_MUSKET, 4}, {WPN_BAZOOKA, 3}, {WPN_FLAME, 25}};
        int k = (int)(rnd_() % 8);
        combat_drop_weapon(cb, v3_add(mid, v3(0, 0.5f, 0)), k_w[k][0], k_w[k][1]);
    }
    static const int ddx[4] = {1, -1, 0, 0}, ddz[4] = {0, 0, 1, -1};
    for (int d = 0; d < 4; d++) { /* broke into a cave? */
        u8 *n = cell(x + ddx[d], z + ddz[d]);
        if (n && *n >= C_CAVE) open_cave(p, *n & 0x7f);
    }
}
static void blast(Play *p, int bx, int bz) {
    Vec3 mid = cell_mid(bx, bz);
    *cell(bx, bz) = C_AIR;
    dirty_at(bx, bz);
    for (int z = bz - 2; z <= bz + 2; z++)
        for (int x = bx - 2; x <= bx + 2; x++) {
            u8 *c = cell(x, z);
            if (!c || !*c || *c > MINE_SOLID || (x - bx) * (x - bx) + (z - bz) * (z - bz) > 5) continue;
            if (*c == C_TNT) { /* (the next one goes off too, a moment later) */
                for (int k = 0; k < MAX_TNT; k++)
                    if (M.tnt[k].t <= 0) { M.tnt[k].x = x, M.tnt[k].z = z, M.tnt[k].t = 0.35f; break; }
                *c = C_LIT, dirty_at(x, z);
                continue;
            }
            if (*c == C_LIT) continue;
            take(p, x, z, v3(0, 0, 0));
        }
    bits(p, mid, v3(0, 0, 0), 10);
    if (p->sfx->boom) snd_play(p->sfx->boom, 1.0f, 0.9f, 0, 0);
    Vec3 me = p->pl->hero.pos;
    f32 d = v3_len(v3_sub(me, mid));
    combat_kick(p->cmb, MAX(0.2f, 1.2f - d / 30.0f), 0.8f, 0.4f);
    if (d < 9.0f && !p->pl->in_car) {
        f32 dmg = combat_max_hp(p->cmb) * 0.6f * (1.0f - d / 12.0f); /* (21-12: a lot - but never the last of it) */
        if (dmg > p->cmb->hp - 1.0f) dmg = MAX(0.0f, p->cmb->hp - 1.0f);
        if (dmg > 0) combat_damage(p->cmb, dmg);
        p->pl->hero.vel = v3_add(p->pl->hero.vel, v3((me.x - mid.x) / (d + 0.1f) * 14.0f, 9.0f, (me.z - mid.z) / (d + 0.1f) * 14.0f));
        p->pl->hero.on_ground = 0;
    }
    for (int i = 0; i < MAX_PEDS; i++) { /* the enemies near it */
        Ped *pd = &p->peds->p[i];
        if (!pd->active || pd->state == PED_DEAD) continue;
        Vec3 e = v3_sub(pd->a.pos, mid);
        f32 l = sqrtf(e.x * e.x + e.z * e.z);
        if (l < 9.0f && fabsf(e.y) < 6.0f) peds_hurt(p->peds, i, 6, l > 0.1f ? v3(e.x / l, 0, e.z / l) : v3(0, 0, 1), 20.0f);
    }
}
static void strike(Play *p, Vec3 f) {
    Actor *h = &p->pl->hero;
    Vec3 at = v3_add(h->pos, v3_scale(f, MINE_CS * 0.7f));
    int x = (int)floorf((at.x - MINE_X0) / MINE_CS), z = (int)floorf((at.z - MINE_Z0) / MINE_CS);
    u8 *c = cell(x, z);
    if (!c || !*c || *c > MINE_SOLID || *c == C_CHEST) return; /* (air - or the mine's edge, or a safe: nothing to hit) */
    for (int k = 0; k < MAX_TNT; k++) if (M.tnt[k].t > 0 && M.tnt[k].x == x && M.tnt[k].z == z) return; /* (lit already) */
    if (x != M.hx || z != M.hz) M.hx = x, M.hz = z, M.hits = 0;
    M.hits++;
    M.fx = x, M.fz = z, M.flash_t = 0.09f; /* (blinks white) */
    if (TESTENV("BRW_MINE_DIG") && p->frame < 400) LOG("mine: hit %d %d (%d, %s)", x, z, M.hits, p->cmb->weapon == WPN_SAW ? "chainsaw" : "pickaxe");
    Vec3 face = v3_add(h->pos, v3(f.x * 1.6f, 2.4f, f.z * 1.6f));
    bits(p, face, f, 2);
    combat_kick(p->cmb, 0.12f, 0.3f, 0.06f);
    if (p->sfx->hitenv) snd_play(p->sfx->hitenv, 0.7f, 1.3f + 0.1f * M.hits, 0, 0);
    int saw = p->cmb->weapon == WPN_SAW; /* (21-12: the chainsaw digs too, a little better - 2 cuts a block, 1 a TNT / chest) */
    if (M.hits >= (*c == C_BLOCK || *c == C_GOLD || *c == C_WPN ? HITS - saw : 2 - saw)) {
        M.hits = 0, M.hx = -1;
        take(p, x, z, f);
    }
}

/* ---------------------------------------------------------------- the frame */
void mine_update(Play *p, f32 dt) {
    if (!M.ok) return;
    World *w = p->w;
    Actor *h = &p->pl->hero;
    if (TESTENV("BRW_MINE_PIT") && p->frame == 20 && !M.in) /* test: by the pit, facing the ladder (then BRW_STICK=0,-1,30,..) */
        h->pos = v3(w->mine_top.x + 2.6f, w->mine_top.y + 0.3f, w->mine_top.z), h->yaw = 3.1415927f, p->pl->cam_snap = 1;
    if (TESTENV("BRW_MINE_TNT") && p->frame == 22 && M.in) { /* test: TNT straight in front of him, gold and a weapon either side */
        *cell(MINE_W / 2, 6) = C_TNT, *cell(MINE_W / 2 - 1, 6) = C_GOLD, *cell(MINE_W / 2 + 1, 6) = C_WPN, *cell(MINE_W / 2, 7) = C_GOLD;
        dirty_at(MINE_W / 2, 6);
        h->pos = v3_add(cell_mid(MINE_W / 2, 5), v3(0, 0.2f, -1.0f)), h->yaw = -1.5707963f;
    }
    if (TESTENV("BRW_MINE_UP") && p->frame == 30 && M.in) h->yaw = 1.5707963f, p->pl->cam_snap = 1; /* test: turned to the ladder out */
    if (TESTENV("BRW_MINE") && p->frame == 20 && !M.in) M.act = ACT_IN, do_act(p); /* test: straight down */
    if (M.fading == 1) {
        M.fade += dt / FADE_OUT;
        h->vel.x = h->vel.z = 0;
        if (M.fade >= 1.0f) { M.fade = 1.0f; do_act(p); M.fading = 2; }
    } else if (M.fading == 2) {
        M.fade -= dt / FADE_IN;
        if (M.fade <= 0) M.fade = 0, M.fading = 0;
    }
    if (M.flash_t > 0) M.flash_t -= dt;
    for (int k = 0; k < M.ncave; k++) if (M.cave[k].safe_t > 0) M.cave[k].safe_t -= dt; /* 22-12: the safes fill up again (20 min) */
    if (TESTENV("BRW_MINE_SAFE") && p->frame == 26 && M.in && M.ncave) { /* test: in front of the first cave's safe, facing it */
        int x = M.cave[0].sx, z = M.cave[0].sz;
        for (int zz = M.cave[0].z0; zz <= M.cave[0].z1; zz++) for (int xx = M.cave[0].x0; xx <= M.cave[0].x1; xx++) if (*cell(xx, zz) == (C_CAVE | 0)) *cell(xx, zz) = C_AIR;
        for (int zz = 5; zz < M.cave[0].z0; zz++) if (*cell(x, zz) <= MINE_SOLID && *cell(x, zz) != C_CHEST) *cell(x, zz) = C_AIR, dirty_at(x, zz);
        M.cave[0].open = 2;
        h->pos = v3_add(cell_mid(x, z - 1), v3(0, 0.2f, -0.5f)), h->yaw = -1.5707963f, p->pl->cam_snap = 1;
        LOG("mine test: by the safe of cave 0 at %d %d", x, z);
    }
    if (TESTENV("BRW_MINE_HPLOG") && p->frame % 20 == 0) LOG("mine hp: frame %u hp %.1f pos %.1f %.1f %.1f burn %.2f", (unsigned)p->frame, p->cmb->hp, h->pos.x, h->pos.y, h->pos.z, p->pl->burn_t);
    if (M.in) {
        for (int k = 0; k < MAX_TNT; k++) /* the lit TNT */
            if (M.tnt[k].t > 0 && (M.tnt[k].t -= dt) <= 0) blast(p, M.tnt[k].x, M.tnt[k].z);
        if (p->cmb->mine_hit && (p->cmb->weapon == WPN_PICK || p->cmb->weapon == WPN_SAW) && !p->pl->in_car) strike(p, p->cmb->mine_f);
        if (TESTENV("BRW_MINE_CAVE") && p->frame == 25) { /* test: in front of cave n's south side, facing it */
            int k = atoi(TESTENV("BRW_MINE_CAVE")) % M.ncave, x = (M.cave[k].x0 + M.cave[k].x1) / 2, z = M.cave[k].z0 - 3;
            for (int zz = z - 1; zz <= z + 1; zz++) for (int xx = x - 1; xx <= x + 1; xx++) if (cell(xx, zz) && *cell(xx, zz) <= MINE_SOLID) *cell(xx, zz) = C_AIR, dirty_at(xx, zz);
            h->pos = v3_add(cell_mid(x, z), v3(0, 0.2f, 0)), h->yaw = -1.5707963f;
            LOG("mine test: by cave %d (kind %d) at %d %d", k, M.cave[k].kind, x, z);
        }
        if (TESTENV("BRW_MINE_DIG") && p->frame > 30 && p->frame % 4 == 0 && p->frame < 30 + 4 * atoi(TESTENV("BRW_MINE_DIG"))) { /* test: dig on */
            Vec3 f = v3(cosf(h->yaw), 0, -sinf(h->yaw));
            strike(p, f);
            Vec3 to = v3_add(h->pos, v3_scale(f, 0.9f));
            if (!world_mine_solid(w, to.x + f.x * 1.2f, to.z + f.z * 1.2f)) h->pos = to;
        }
        chunks_update(h->pos, M.fading ? 9 : 2);
        if ((M.hint_t -= dt) <= 0) { /* the nearest cave not yet broken into: a clash of swords from its side (louder nearer) */
            M.hint_t = 7.0f + (f32)(rnd_() % 50) / 10.0f;
            int best = -1;
            f32 bd = 95.0f * 95.0f;
            Vec3 bc = v3(0, 0, 0);
            for (int k = 0; k < M.ncave; k++) {
                if (M.cave[k].open == 2 || M.cave[k].kind == CAVE_TREASURE) continue;
                Vec3 c = cell_mid((M.cave[k].x0 + M.cave[k].x1) / 2, (M.cave[k].z0 + M.cave[k].z1) / 2);
                f32 d2 = (c.x - h->pos.x) * (c.x - h->pos.x) + (c.z - h->pos.z) * (c.z - h->pos.z);
                if (d2 < bd) bd = d2, best = k, bc = c;
            }
            if (best >= 0 && M.clang[0]) {
                Vec3 d = v3_sub(bc, p->eye), fw = p->cam_fwd;
                f32 dl = sqrtf(d.x * d.x + d.z * d.z) + 1e-3f, fl = sqrtf(fw.x * fw.x + fw.z * fw.z) + 1e-3f;
                M.hint_pan = CLAMP((d.x * -fw.z + d.z * fw.x) / (dl * fl), -1.0f, 1.0f) * 0.9f; /* (camera right = (-fwd.z, fwd.x)) */
                M.hint_vol = 0.25f + 0.6f * (1.0f - sqrtf(bd) / 95.0f);
                snd_play(M.clang[0], M.hint_vol, 0.85f, M.hint_pan, 0);
                M.hint2_t = 0.28f;
                if (TESTENV("BRW_MINE")) LOG("mine: clue from cave %d, %.0f away, pan %.2f", best, sqrtf(bd), M.hint_pan);
            }
        }
        if (M.hint2_t > 0 && (M.hint2_t -= dt) <= 0 && M.clang[1]) snd_play(M.clang[1], M.hint_vol * 0.9f, 0.8f, M.hint_pan, 0); /* (the blow back) */
    }
    p->cmb->mine_hit = 0;
    if (M.fading || !p->have_hero || p->pl->in_car) return;
    if (!M.in) {
        if (h->on_ladder == w->mine_lad_top + 1 && h->pos.y < w->mine_top.y - 2.5f) go(ACT_IN); /* down the pit */
    } else if (h->on_ladder == w->mine_lad_in + 1 && h->pos.y > MINE_Y0 + 7.5f) go(ACT_OUT); /* up the ladder by the back wall */
}

void mine_draw(const Play *p) {
    if (!M.ok || !world_mine(p->w, p->eye)) return;
    for (int k = 0; k < NSLOT; k++) {
        if (!M.slot[k].m || M.slot[k].c < 0) continue;
        int cx = M.slot[k].c % NCX, cz = M.slot[k].c / NCX;
        Vec3 o = v3(MINE_X0 + (cx + 0.5f) * CH * MINE_CS, MINE_Y0, MINE_Z0 + (cz + 0.5f) * CH * MINE_CS);
        Vec3 d = v3_sub(o, p->eye);
        if (d.x * d.x + d.z * d.z > 130.0f * 130.0f) continue;
        Mat4 m = m4_translate(o);
        r_draw_model(M.slot[k].m, &m);
    }
    for (int k = 0; k < M.ncave; k++) { /* 22-12: the safes in the caves he has reached (door towards the cave's middle) */
        if (!M.cave[k].open) continue;
        Vec3 sp = cell_mid(M.cave[k].sx, M.cave[k].sz), d = v3_sub(sp, p->eye);
        if (d.x * d.x + d.z * d.z > 110.0f * 110.0f) continue;
        safe_draw(sp, 1.5707963f, 1.2f, M.cave[k].safe_t > 0); /* (the safe is by the cave's +z side: its door to -z) */
        if (M.cave[k].safe_t <= 0) combat_marker(v3_add(sp, v3(0, 1.8f, 0)), (f32)p->now);
    }
    if (M.flash && M.flash_t > 0) {
        Mat4 m = m4_translate(cell_mid(M.fx, M.fz));
        r_draw_model(M.flash, &m);
    }
    for (int k = 0; k < MAX_TNT; k++) { /* lit TNT: it hops, blinks white, glows */
        if (M.tnt[k].t <= 0) continue;
        f32 t = M.tnt[k].t, hop = fabsf(sinf(t * 9.0f)) * 1.2f;
        int white = fmodf(t, 0.4f) < 0.12f;
        Mat4 m = m4_translate(v3_add(cell_mid(M.tnt[k].x, M.tnt[k].z), v3(0, hop, 0)));
        if (white && M.flash) r_draw_model(M.flash, &m);
        else if (M.tntm) r_draw_model(M.tntm, &m);
        if (white) atmos_glow(v3_add(cell_mid(M.tnt[k].x, M.tnt[k].z), v3(0, MINE_H * 0.5f, 0)), 4.0f, 1.0f);
    }
    atmos_glow(v3_add(p->pl->hero.pos, v3(0, 5.0f, 0)), 3.0f, 0.35f); /* (a little light round him) */
}

void mine_hud(const Play *p, int sw, int sh, f32 sc) {
    (void)p, (void)sc;
    if (M.fade > 0) r_quad2d(0, 0, (f32)sw, (f32)sh, 0, 0, 0, 0, 0, (u32)(M.fade * 255.0f) & 0xff);
}
