/* round 70: the car builder (see carbuild.h).
 * How LEGO Racers' builder works (from its decompilation, used as documentation only): the chassis is a 10 x 6 stud grid; a
 * brick's shape is a grid of cells, each with a top height (plates, | 0x80 = a stud on top) and a bottom height (| 0x80 = it
 * rests on the studs under it, | 0x40 = may sit on a stud of the same height); placing drops the brick onto the highest studs
 * under its resting cells, and it must not cut into anything; rotations in 90 degree steps. Studs are one shared piece
 * ("Cylinder") put on every cell whose top stays free. LR units: 1 = one stud, height in plates; the engine car is
 * (x - 5.15, plates * 0.4, 3 - y) on LEGO Racers' standard chassis wheels (carvis_custom_base) - the plain black plate DACHAS0 is
 * the base, like in LR (Redbeard's own chassis CRchas0 sat at (x - 4.5, 1.4 + plates * 0.4) on his car's wheels). */
#include "carbuild.h"
#include "carvis.h"
#include "keys.h"
#include "icons.h"
#include "../asset/arttex.h"
#include "../asset/meshbuild.h"
#include "../asset/signfont.h"
#include "../render/render.h"
#include "../platform/platform.h"
#include "lang.h"

#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

typedef struct { char name[12]; u16 type; u8 w, d; u32 vfirst, vcount, tfirst, tcount, cfirst; } BplPiece;
typedef struct { s16 pos[3]; s16 uv[2]; s8 n[3]; u8 tex; u8 rgb[3]; u8 flags; u8 pad[2]; } BplVert;
typedef struct { char name[12]; u8 rgb[3]; u8 pad; } BplColor;
_Static_assert(sizeof(BplPiece) == 36, "bpl piece");
_Static_assert(sizeof(BplVert) == 20, "bpl vert");
_Static_assert(sizeof(BplColor) == 16, "bpl colour");

#define MAX_TOP 36        /* plates: how high a car may be built (the chassis' top is 3..6; 22-12: 24 -> 36, tall cars ran out of room) */
#define PLATE 0.4f
#define SAVE_X0 (CB_GRID_W - 16) /* a brick's corner may be out over the side: x -6..9, y -10..5 (4 bits each in the save) */
#define SAVE_Y0 (CB_GRID_D - 16)
#define CAR_OX (-5.15f) /* the plate centred over the standard chassis' wheels (x 2.8 / -3.1) */
#define CAR_OY 0.0f     /* the plate on the axles */
#define CAR_OZ 3.0f
#ifdef __3DS__
#define SLOT_MEM (320u << 10)
#define PREV_MEM (200u << 10)
#else
#define SLOT_MEM (512u << 10)
#define PREV_MEM (320u << 10)
#endif
#define THUMB_MEM (160u << 10)
#define GHOST_MEM (40u << 10)

#define MAX_PIECES 256
static struct {
    int ok;
    Arena *main;
    int np, ncol, ntex;
    const BplPiece *pc;
    const u8 *cells;
    const BplVert *v;
    const u16 *t;
    const BplColor *col;
    u32 tex[32];
    int chas, cyl, chas_col;
    int chs[16], nchs; /* 21-12: every chassis in the library (10 x 6, LR's racers' own), [0] = DACHAS0 */
    u32 body[MAX_PIECES]; /* bricks whose own colour is painted on (no face takes the chosen one): the colour of the block at the bottom, else ~0 */
    int pal[192], npal; /* the bricks you can choose (not the chassis, not the stud) */
} L;

int carbuild_ready(void) { return L.ok; }

/* the fixed colour of the block a piece stands on (the side faces that reach its underside, most of them), if no face of it takes
 * the chosen colour - a backpack, a barrel, a window: choosing a colour did nothing to them */
static u32 body_colour(int p) {
    const BplPiece *pc = &L.pc[p];
    struct { u32 c; f32 a; } k[8] = {{0, 0}};
    int n = 0, best = -1;
    f32 chosen = 0, zmin = 1e9f;
    for (u32 v = 0; v < pc->vcount; v++) zmin = MIN(zmin, L.v[pc->vfirst + v].pos[2] / 256.0f);
    for (u32 t = 0; t < pc->tcount; t++) {
        const BplVert *v[3];
        Vec3 q[3];
        f32 lo = 1e9f;
        for (int i = 0; i < 3; i++) {
            v[i] = &L.v[pc->vfirst + L.t[3 * (pc->tfirst + t) + (u32)i]];
            q[i] = v3(v[i]->pos[0] / 256.0f, v[i]->pos[1] / 256.0f, v[i]->pos[2] / 256.0f);
            lo = MIN(lo, q[i].z);
        }
        f32 ar = 0.5f * v3_len(v3_cross(v3_sub(q[1], q[0]), v3_sub(q[2], q[0])));
        if (v[0]->flags == 1) chosen += ar;
        if (v[0]->flags || v[0]->tex || lo > zmin + 0.1f || abs(v[0]->n[2]) > 38) continue;
        u32 c = (u32)v[0]->rgb[0] << 16 | (u32)v[0]->rgb[1] << 8 | v[0]->rgb[2];
        int i = 0;
        while (i < n && k[i].c != c) i++;
        if (i == n && n < 8) k[n++].c = c;
        if (i < n) k[i].a += ar;
    }
    for (int i = 0; i < n; i++) if (best < 0 || k[i].a > k[best].a) best = i;
    return chosen > 1.0f || best < 0 ? 0xffffffffu : k[best].c;
}

int carbuild_init(Arena *a, const char *root) {
    char path[256];
    snprintf(path, sizeof path, "%s/menudata/piecedb/bricks.bpl", root);
    size_t size = 0;
    const u8 *b = (const u8 *)arena_load_file(a, path, &size);
    L.ok = 0;
    L.main = a;
    if (!b || size < 24 || memcmp(b, "BPL1", 4)) { LOG("car builder: no %s", path); return 0; }
    u16 np, ntex, ncol;
    u32 nv, nt, nc;
    memcpy(&np, b + 4, 2), memcpy(&ntex, b + 6, 2), memcpy(&ncol, b + 8, 2);
    memcpy(&nv, b + 12, 4), memcpy(&nt, b + 16, 4), memcpy(&nc, b + 20, 4);
    size_t o = 24;
    L.col = (const BplColor *)(b + o), o += 16u * ncol;
    const char *texp = (const char *)(b + o);
    o += 48u * ntex;
    L.pc = (const BplPiece *)(b + o), o += 36u * np;
    L.cells = b + o, o += 2u * nc;
    o = (o + 3) & ~(size_t)3;
    L.v = (const BplVert *)(b + o), o += 20u * nv;
    L.t = (const u16 *)(b + o), o += 6u * nt;
    if (o > size) { LOG("car builder: bricks.bpl is cut short"); return 0; }
    L.np = np, L.ncol = ncol, L.ntex = MIN((int)ntex, 32);
    for (int i = 0; i < L.ntex; i++) L.tex[i] = texcache_get(texp + 48 * i);
    L.chas = L.cyl = -1;
    L.npal = 0;
    const char *chn = "DACHAS0"; /* LEGO Racers' plain chassis: a black plate with a steering wheel (on the standard wheels) */
    for (int i = 0; i < np; i++) {
        if (!strncmp(L.pc[i].name, chn, 12)) L.chas = i;
        else if (!strncmp(L.pc[i].name, "Cylinder", 12)) L.cyl = i;
        else if (L.pc[i].type < 0x100 && L.pc[i].w == CB_GRID_W && L.pc[i].d == CB_GRID_D && L.nchs < 15) L.chs[1 + L.nchs++] = i; /* (the other chassis) */
        else if (L.pc[i].type >= 0x1000 && L.npal < (int)(sizeof L.pal / sizeof *L.pal)) L.pal[L.npal++] = i;
    }
    L.chas_col = 0;
    for (int i = 0; i < ncol; i++) if (!strncmp(L.col[i].name, "black", 12)) L.chas_col = i;
    if (L.chas < 0 || L.cyl < 0 || !L.npal) { LOG("car builder: no chassis / stud in the brick library"); return 0; }
    L.chs[0] = L.chas, L.nchs++;
    for (int i = 0; i < MAX_PIECES; i++) L.body[i] = i < np ? body_colour(i) : 0xffffffffu;
    L.ok = 1;
    LOG("car builder: %d bricks, %d colours, %d textures (%u KB)", L.npal, ncol, L.ntex, (unsigned)(size >> 10));
    if (plat_getenv("BRW_LOGBRICKS")) { /* test: the brick library (names, sizes, colours) */
        for (int i = 0; i < ncol; i++) LOG("colour %d: %.12s", i, L.col[i].name);
        for (int i = 0; i < L.npal; i++) LOG("brick %.12s %dx%d type %x", L.pc[L.pal[i]].name, L.pc[L.pal[i]].w, L.pc[L.pal[i]].d, L.pc[L.pal[i]].type);
    }
    return 1;
}

/* ---- the grid (LEGO Racers' placement rules, and more: a brick may go in under another one's part that hangs in the air - a flag, an
 * arch - and parts that rest on nothing may stick out over the car's sides; flags may hang into each other: a pole goes on a stud that
 * only another flag's cloth is over) ---- */
#define MAX_H 63
typedef struct { u64 solid, flag, stud, flat; u8 h; s8 owner; } Cell; /* solid: bit k = plate k..k+1 is filled, flag: ... by a flag; stud: bit k = a stud on a top at k;
    * flat: bit k = an underside at k that takes no stud; h, owner: the highest top and whose it is (brick index, -1 the chassis) */
typedef struct { Cell c[CB_GRID_W][CB_GRID_D]; } Grid;

static void dims(int p, int rot, int *w, int *d) {
    *w = rot & 1 ? L.pc[p].d : L.pc[p].w;
    *d = rot & 1 ? L.pc[p].w : L.pc[p].d;
}
/* the cell of piece p under grid cell (x, y) of the turned piece (the decompilation's ShapeCell::GetCell) */
static const u8 *cell_at(int p, int x, int y, int rot) {
    int w = L.pc[p].w, d = L.pc[p].d, i;
    if (rot & 1) i = rot & 2 ? y * d + (d - x - 1) : x + d * (w - y - 1);
    else i = rot & 2 ? (w - x - 1) * d + (d - y - 1) : x * d + y;
    return L.cells + 2 * (L.pc[p].cfirst + (u32)i);
}
static int low_of(const u8 *c) { int lo = c[1] & 0x3f; return lo > (c[0] & 0x3f) ? 0 : lo; }
static u64 plates(int lo, int hi) { return hi <= lo ? 0 : ((hi >= 64 ? 0 : 1ull << hi) - 1) & ~((1ull << lo) - 1); }

/* where the turned piece's corner may be: every cell that rests on something is over the grid */
static void range(int p, int rot, int *x0, int *x1, int *y0, int *y1) {
    int w, d, ax = 99, bx = -1, ay = 99, by = -1;
    dims(p, rot, &w, &d);
    for (int i = 0; i < w; i++)
        for (int j = 0; j < d; j++)
            if (cell_at(p, i, j, rot)[1] & 0x80) ax = MIN(ax, i), bx = MAX(bx, i), ay = MIN(ay, j), by = MAX(by, j);
    if (bx < 0) ax = ay = 0, bx = w - 1, by = d - 1;
    *x0 = MAX(-ax, SAVE_X0), *x1 = CB_GRID_W - 1 - bx, *y0 = MAX(-ay, SAVE_Y0), *y1 = CB_GRID_D - 1 - by;
}

static int is_flag(int p) { return strstr(L.pc[p].name, "flg") || strstr(L.pc[p].name, "Flag"); }
static int fits_at(const Grid *g, int p, int x, int y, int rot, int w, int d, int h) {
    for (int i = 0; i < w; i++)
        for (int j = 0; j < d; j++) {
            const u8 *c = cell_at(p, i, j, rot);
            if (!((c[0] | c[1]) & 0x3f)) continue;
            int lo = h + low_of(c), hi = h + (c[0] & 0x3f);
            if (hi > MAX_TOP) return 0;
            if (x + i < 0 || y + j < 0 || x + i >= CB_GRID_W || y + j >= CB_GRID_D) continue; /* (out over the side) */
            const Cell *gc = &g->c[x + i][y + j];
            if ((gc->solid | (is_flag(p) ? 0 : gc->flag)) & plates(lo, hi)) return 0;                     /* cuts into something */
            if (!(c[1] & 0xc0) && (gc->stud >> lo & 1)) return 0;         /* a stud in its flat underside */
            if ((c[0] & 0x80) && (gc->flat >> hi & 1)) return 0;          /* its stud in another's flat underside */
        }
    return 1;
}
/* the height (plates) the brick goes to - the highest place where it rests on a stud and cuts into nothing - or -1: none */
static int place_h(const Grid *g, int p, int x, int y, int rot) {
    int w, d, x0, x1, y0, y1;
    dims(p, rot, &w, &d);
    range(p, rot, &x0, &x1, &y0, &y1);
    if (x < x0 || y < y0 || x > x1 || y > y1) return -1;
    u64 cand = 0;
    for (int i = 0; i < w; i++)
        for (int j = 0; j < d; j++) {
            const u8 *c = cell_at(p, i, j, rot);
            if (c[1] & 0x80) cand |= g->c[x + i][y + j].stud >> low_of(c);
        }
    for (int h = MAX_TOP; h >= 0; h--)
        if ((cand >> h & 1) && fits_at(g, p, x, y, rot, w, d, h)) return h;
    return -1;
}
/* where to show a brick that does not fit: on top of everything under it */
static int top_under(const Grid *g, int p, int x, int y, int rot) {
    int w, d, h = 0;
    dims(p, rot, &w, &d);
    for (int i = 0; i < w; i++)
        for (int j = 0; j < d; j++)
            if (x + i >= 0 && x + i < CB_GRID_W && y + j >= 0 && y + j < CB_GRID_D) h = MAX(h, (int)g->c[x + i][y + j].h);
    return h;
}

typedef void (*StudFn)(void *u, int x, int y, int h, int col);
/* stamps a placed brick into the grid (owner -1: the chassis - solid all the way down) */
static void stamp(Grid *g, int p, int x, int y, int rot, int h, int owner) {
    int w, dd;
    dims(p, rot, &w, &dd);
    for (int i = 0; i < w; i++)
        for (int j = 0; j < dd; j++) {
            const u8 *c = cell_at(p, i, j, rot);
            if (!((c[0] | c[1]) & 0x3f) || x + i < 0 || y + j < 0 || x + i >= CB_GRID_W || y + j >= CB_GRID_D) continue;
            Cell *gc = &g->c[x + i][y + j];
            int lo = owner < 0 ? 0 : h + low_of(c), hi = MIN(h + (c[0] & 0x3f), MAX_H);
            if (lo >= hi && hi > 0) lo = hi - 1; /* (a plate thinner than one) */
            if (owner >= 0 && is_flag(p)) gc->flag |= plates(lo, hi);
            else gc->solid |= plates(lo, hi);
            if (!(c[1] & 0x40)) gc->stud &= ~(1ull << lo); /* (a stud right under it: hidden - not under an arch) */
            if (!(c[1] & 0xc0)) gc->flat |= 1ull << lo;
            if (c[0] & 0x80) gc->stud |= 1ull << hi;
            if (hi >= gc->h) gc->h = (u8)hi, gc->owner = (s8)owner;
        }
}

static int chas_of(const CbDesign *d) { return d && d->chas < L.nchs ? L.chs[d->chas] : L.chas; }
static void grid_reset(Grid *g, int chas) {
    memset(g, 0, sizeof *g);
    for (int x = 0; x < CB_GRID_W; x++)
        for (int y = 0; y < CB_GRID_D; y++) g->c[x][y].owner = -1;
    stamp(g, chas, 0, 0, 0, 0, -1);
}

/* every brick's height worked out again in order; bricks that no longer fit are dropped */
static void settle(CbDesign *d, Grid *g) {
    grid_reset(g, chas_of(d));
    int n = 0;
    for (int i = 0; i < d->n; i++) {
        CbBrick b = d->b[i];
        if (b.piece >= L.np || L.pc[b.piece].type < 0x1000) continue;
        int h = place_h(g, b.piece, b.x, b.y, b.rot & 3);
        if (h < 0) continue;
        b.h = (u8)h, b.rot &= 3;
        b.col = (u8)(b.col % L.ncol);
        d->b[n] = b;
        stamp(g, b.piece, b.x, b.y, b.rot, h, n);
        n++;
    }
    d->n = n;
}

/* ---- geometry ---- */
static const Vec3 k_light = {0.395f, 0.79f, 0.444f}; /* (the ripper's baked sun, normalised) */

static u32 shade(u32 rgb, f32 k, u8 alpha) {
    u32 r = (u32)MIN(255.0f, ((rgb >> 16) & 255) * k), g = (u32)MIN(255.0f, ((rgb >> 8) & 255) * k), b = (u32)MIN(255.0f, (rgb & 255) * k);
    return (u32)alpha << 24 | r << 16 | g << 8 | b;
}
static u32 col_rgb(int c) { const BplColor *k = &L.col[c % L.ncol]; return (u32)k->rgb[0] << 16 | (u32)k->rgb[1] << 8 | k->rgb[2]; }

/* one brick into the builder: grid cell (x, y), turned, h plates up; off = the engine offset of LR's (0, 0, 0); tint != 0: every
 * colour replaced (the red "doesn't fit" ghost) */
static int g_recolour = 1; /* the block an ornament sits on takes the chosen colour (not for the props in the world) */
static int g_army; /* the tank: army colours for the plain ones */
static u32 army_rgb(int c) { return c == 8 ? 0x5C6B36 : c == 6 ? 0x5A4630 : c == 2 ? 0xA3925F : c == 4 ? 0x3E4434 : col_rgb(c); }
static f32 g_zcut; /* 21-12: carbuild_brick_flat - everything under this height (plates) pressed up to it, then down to 0 */
static void emit_piece(MeshBuilder *mb, int p, int col, int x, int y, int rot, int h, Vec3 off, u8 alpha, u32 tint) {
    const BplPiece *pc = &L.pc[p];
    const int recolour = g_recolour;
    f32 w = pc->w, d = pc->d;
    u32 base = g_army ? army_rgb(col) : col_rgb(col);
    for (u32 t = 0; t < pc->tcount; t++) {
        const u16 *tri = L.t + 3 * (pc->tfirst + t);
        Vec3 q[3];
        f32 uv[6];
        u32 rgb[3];
        int tex = 0;
        for (int k = 0; k < 3; k++) {
            const BplVert *v = &L.v[pc->vfirst + tri[k]];
            f32 X = v->pos[0] / 256.0f, Y = v->pos[1] / 256.0f, Z = v->pos[2] / 256.0f;
            if (g_zcut > 0) Z = MAX(Z, g_zcut) - g_zcut;
            f32 nx = v->n[0] / 127.0f, ny = v->n[1] / 127.0f, nz = v->n[2] / 127.0f, RX, RY, NX, NY;
            switch (rot) {
            case 1: RX = Y, RY = w - X, NX = ny, NY = -nx; break;
            case 2: RX = w - X, RY = d - Y, NX = -nx, NY = -ny; break;
            case 3: RX = d - Y, RY = X, NX = -ny, NY = nx; break;
            default: RX = X, RY = Y, NX = nx, NY = ny; break;
            }
            q[k] = v3(RX + x + off.x, (Z + h) * PLATE + off.y, -(RY + y) + off.z);
            Vec3 n = v3(NX, nz, -NY);
            f32 l = MIN(1.0f, 0.45f + MAX(0.0f, n.x * k_light.x + n.y * k_light.y + n.z * k_light.z));
            u32 c = (u32)v->rgb[0] << 16 | (u32)v->rgb[1] << 8 | v->rgb[2];
            if (v->flags || (recolour && !v->tex && c == L.body[p])) c = base;
            if (v->flags == 2) l *= 0.55f; /* (the underside) */
            if (tint) c = tint;
            rgb[k] = shade(c, l, alpha);
            uv[k * 2] = v->uv[0] / 1024.0f, uv[k * 2 + 1] = v->uv[1] / 1024.0f;
            tex = v->tex;
        }
        mb_texture(mb, tex > 0 && tex <= L.ntex && !tint ? L.tex[tex - 1] : 0);
        mb_tri(mb, q, uv, rgb);
    }
}

typedef struct { MeshBuilder *mb; Vec3 off; } StudCtx;
static void stud_fn(void *u, int x, int y, int h, int col) {
    StudCtx *s = (StudCtx *)u;
    emit_piece(s->mb, L.cyl, col, x, y, 0, h, s->off, 255, 0);
}

/* every stud with nothing down on it, in the colour of the brick it is on */
static void studs_showing(const Grid *g, const CbDesign *d, StudFn fn, void *u) {
    for (int x = 0; x < CB_GRID_W; x++)
        for (int y = 0; y < CB_GRID_D; y++)
            {
                const u8 *c = cell_at(chas_of(d), x, y, 0);
                int h = c[0] & 0x3f;
                if ((c[0] & 0x80) && (g->c[x][y].stud >> h & 1)) fn(u, x, y, h, L.chas_col);
            }
    for (int i = 0; i < d->n; i++) { /* (the bricks' own; out over the side too) */
        const CbBrick *b = &d->b[i];
        int w, dd;
        dims(b->piece, b->rot, &w, &dd);
        for (int k = 0; k < w; k++)
            for (int j = 0; j < dd; j++) {
                const u8 *c = cell_at(b->piece, k, j, b->rot);
                int x = b->x + k, y = b->y + j, h = b->h + (c[0] & 0x3f);
                if ((c[0] & 0x80) && (x < 0 || y < 0 || x >= CB_GRID_W || y >= CB_GRID_D || (g->c[x][y].stud >> h & 1))) fn(u, x, y, h, b->col);
            }
    }
}

/* the whole car (design d, its heights already settled) into the arena */
static Model *build_car(Arena *a, const CbDesign *d, const char *name) {
    MeshBuilder mb;
    if (!mb_begin(&mb, a, 16.0f)) return NULL;
    Vec3 off = v3(CAR_OX, CAR_OY, CAR_OZ);
    StudCtx sc = {&mb, off};
    Grid g;
    grid_reset(&g, chas_of(d));
    emit_piece(&mb, chas_of(d), L.chas_col, 0, 0, 0, 0, off, 255, 0);
    for (int i = 0; i < d->n; i++) {
        const CbBrick *b = &d->b[i];
        emit_piece(&mb, b->piece, b->col, b->x, b->y, b->rot, b->h, off, 255, 0);
    }
    for (int i = 0; i < d->n; i++) stamp(&g, d->b[i].piece, d->b[i].x, d->b[i].y, d->b[i].rot, d->b[i].h, i);
    studs_showing(&g, d, stud_fn, &sc);
    return mb_finish(&mb, name);
}

/* export (modelsheet.c, BRW_BRICKSHEET): every piece of the library, one at a time */
int carbuild_npieces(void) { return L.ok ? L.np : 0; }
const char *carbuild_piece_info(int p, int *w, int *d, int *type) {
    static char nm[13];
    snprintf(nm, sizeof nm, "%.12s", L.pc[p].name);
    *w = L.pc[p].w, *d = L.pc[p].d, *type = L.pc[p].type;
    return nm;
}
static Model *piece_model(Arena *a, int p, int col, const char *label) {
    MeshBuilder mb;
    if (!mb_begin(&mb, a, 16.0f)) return NULL;
    g_recolour = 0;
    emit_piece(&mb, p, col, 0, 0, 0, 0, v3(0, 0, 0), 255, 0);
    g_recolour = 1;
    return mb_finish(&mb, label);
}
Model *carbuild_piece_model(Arena *a, int p) {
    int col = 0; /* (a light colour, so the textures show) */
    for (int i = 0; i < L.ncol; i++) if (!strncmp(L.col[i].name, "white", 12) || !strncmp(L.col[i].name, "ltgray", 12)) col = i;
    return piece_model(a, p, col, "brick");
}
/* 21-12: a library brick by name for the world (worldgen.c bpl_prop): its coloured faces in colour col (black, white, biege, ltgray,
 * dkgray, red, brown, yellow, green, blue); NULL when the library or the brick is missing */
Model *carbuild_brick_model(Arena *a, const char *name, const char *col) {
    if (!L.ok) return NULL;
    int p = -1, c = 0;
    for (int i = 0; i < L.np && p < 0; i++) if (!strncmp(L.pc[i].name, name, 12)) p = i;
    for (int i = 0; i < L.ncol; i++) if (!strncmp(L.col[i].name, col, 12)) c = i;
    return p < 0 ? NULL : piece_model(a, p, c, "library brick");
}

/* 21-12 (the pizzas were tall): a library brick with only its top `keep` (0..1) of its height left - flat */
Model *carbuild_brick_flat(Arena *a, const char *name, const char *col, f32 keep) {
    if (!L.ok) return NULL;
    int p = -1, c = 0;
    for (int i = 0; i < L.np && p < 0; i++) if (!strncmp(L.pc[i].name, name, 12)) p = i;
    for (int i = 0; i < L.ncol; i++) if (!strncmp(L.col[i].name, col, 12)) c = i;
    if (p < 0) return NULL;
    f32 zmax = 0;
    for (u32 v = 0; v < L.pc[p].vcount; v++) zmax = MAX(zmax, L.v[L.pc[p].vfirst + v].pos[2] / 256.0f);
    g_zcut = zmax * (1.0f - keep);
    Model *m = piece_model(a, p, c, "library brick, flat");
    g_zcut = 0;
    return m;
}
/* 21-12: part of a library brick, for a weapon/shield in a figure's hand (combat.c): keep 1 = only the brick's own brown faces (the
 * Spear brick's shaft and point, not the yellow/grey holder), 2 = only the faces out past X 1.05 (a shield's plate, not the dark grey
 * block it sits on) - with a plain dark back so it shows from behind. Centred on what is kept, scaled by sc (1 = a stud a unit) */
Model *carbuild_brick_cut(Arena *a, const char *name, const char *col, int keep, f32 sc) {
    if (!L.ok) return NULL;
    int p = -1, c = 0;
    for (int i = 0; i < L.np && p < 0; i++) if (!strncmp(L.pc[i].name, name, 12)) p = i;
    for (int i = 0; i < L.ncol; i++) if (!strncmp(L.col[i].name, col, 12)) c = i;
    if (p < 0) return NULL;
    const BplPiece *pc = &L.pc[p];
    u32 base = col_rgb(c);
    Vec3 lo = v3(1e9f, 1e9f, 1e9f), hi = v3(-1e9f, -1e9f, -1e9f);
    for (int pass = 0; pass < 2; pass++) {
        MeshBuilder mb;
        Vec3 mid = v3_scale(v3_add(lo, hi), 0.5f);
        if (pass && !mb_begin(&mb, a, 8.0f * sc + 1.0f)) return NULL;
        for (u32 t = 0; t < pc->tcount; t++) {
            const u16 *tri = L.t + 3 * (pc->tfirst + t);
            const BplVert *v[3];
            int ok = 1;
            for (int k = 0; k < 3; k++) {
                v[k] = &L.v[pc->vfirst + tri[k]];
                if (keep == 1 && (v[k]->flags || v[k]->rgb[0] != 74 || v[k]->rgb[1] != 33)) ok = 0;
                if (keep == 2 && v[k]->pos[0] < 269) ok = 0; /* (X > 1.05 studs; 256 = 1) */
                if (keep == 3 && (v[k]->flags || v[k]->rgb[0] != 173)) ok = 0; /* (the pickaxe: not its dark grey block) */
            }
            if (!ok) continue;
            Vec3 q[3];
            f32 uv[6];
            u32 rgb[3], back[3];
            for (int k = 0; k < 3; k++) {
                Vec3 o = v3(v[k]->pos[0] / 256.0f, v[k]->pos[2] / 256.0f * PLATE, -v[k]->pos[1] / 256.0f);
                if (keep == 3) /* the pickaxe (sdsrtax1): the grip end (Y 5) at the origin, the handle along +x, the blade along y */
                    o = v3(5.0f - v[k]->pos[1] / 256.0f, (v[k]->pos[2] / 256.0f - 4.5f) * PLATE, v[k]->pos[0] / 256.0f - 0.61f);
                if (!pass) {
                    lo = v3(MIN(lo.x, o.x), MIN(lo.y, o.y), MIN(lo.z, o.z)), hi = v3(MAX(hi.x, o.x), MAX(hi.y, o.y), MAX(hi.z, o.z));
                    continue;
                }
                q[k] = v3_scale(keep == 3 ? o : v3_sub(o, mid), sc);
                Vec3 n = v3(v[k]->n[0] / 127.0f, v[k]->n[2] / 127.0f, -v[k]->n[1] / 127.0f);
                f32 l = MIN(1.0f, 0.45f + MAX(0.0f, n.x * k_light.x + n.y * k_light.y + n.z * k_light.z));
                u32 cc = v[k]->flags ? base : (u32)v[k]->rgb[0] << 16 | (u32)v[k]->rgb[1] << 8 | v[k]->rgb[2];
                if (keep == 3 && v[k]->pos[1] > 384) cc = 0x7a4a26; /* (its handle wooden) */
                rgb[k] = shade(cc, l, 255), back[k] = shade(0x3a3a3a, 0.8f, 255);
                uv[k * 2] = v[k]->uv[0] / 1024.0f, uv[k * 2 + 1] = v[k]->uv[1] / 1024.0f;
            }
            if (!pass) continue;
            int tex = v[0]->tex;
            mb_texture(&mb, tex > 0 && tex <= L.ntex ? L.tex[tex - 1] : 0);
            mb_tri(&mb, q, uv, rgb);
            if (keep == 2) { /* the back */
                Vec3 r[3] = {v3_add(q[2], v3(-0.04f * sc, 0, 0)), v3_add(q[1], v3(-0.04f * sc, 0, 0)), v3_add(q[0], v3(-0.04f * sc, 0, 0))};
                f32 z6[6] = {0};
                mb_texture(&mb, 0);
                mb_tri(&mb, r, z6, back);
            }
        }
        if (pass) return mb_finish(&mb, keep == 1 ? "spear" : keep == 3 ? "pickaxe" : "shield");
    }
    return NULL;
}

/* ---- the built cars ---- */
static struct { Arena a; u8 *mem; CbDesign d; int on; } g_slot[CB_SLOTS];

int carbuild_make(int slot, const CbDesign *src) {
    if (!L.ok || slot < 0 || slot >= CB_SLOTS || slot >= CARVIS_NCUSTOM) return -1;
    if (!g_slot[slot].mem) {
        g_slot[slot].mem = (u8 *)arena_alloc(L.main, SLOT_MEM, 32);
        if (!g_slot[slot].mem) { LOG("car builder: no room for car slot %d", slot); return -1; }
        arena_init(&g_slot[slot].a, g_slot[slot].mem, SLOT_MEM, "built car");
    }
    carvis_custom_clear(slot);
    r_gpu_wait(); /* (19-12 (3): the 3DS GPU may still be drawing the old model from this arena) */
    arena_reset_to(&g_slot[slot].a, 0);
    g_slot[slot].d = *src;
    Grid g;
    settle(&g_slot[slot].d, &g);
    char nm[16];
    snprintf(nm, sizeof nm, "built car %d", slot);
    Model *m = build_car(&g_slot[slot].a, &g_slot[slot].d, nm);
    int vis = m ? carvis_custom_set(slot, m, &g_slot[slot].a) : -1;
    if (vis >= 0) carvis_custom_wheels(slot, g_slot[slot].d.wheel);
    g_slot[slot].on = vis >= 0;
    LOG("car builder: car %d built - %d bricks, %u verts, %u KB of %u", slot, g_slot[slot].d.n, m ? m->h->nverts : 0,
        (unsigned)(arena_mark(&g_slot[slot].a) >> 10), SLOT_MEM >> 10);
    return vis;
}
/* ---- 29-12: the vehicles made by hand: shapes a brick has not got (sloped screens, wheel arches, bevels) + the library's studs and
 * chassis + little printed pictures (tools/dev/pixart.py). x is forward, 1 = a stud; lit like the bricks. ---- */
static f32 face_light(Vec3 n) { return MIN(1.0f, 0.45f + MAX(0.0f, n.x * k_light.x + n.y * k_light.y + n.z * k_light.z)); }
/* a flat convex shape, any order round it; out: roughly the way it faces */
static void kit_face(MeshBuilder *mb, const Vec3 *p, int n, Vec3 out, u32 rgb) {
    Vec3 nn = v3_norm(v3_cross(v3_sub(p[1], p[0]), v3_sub(p[2], p[0])));
    if (v3_dot(nn, out) < 0) nn = v3_scale(nn, -1.0f);
    u32 c = shade(rgb, face_light(nn), 255), cc[3] = {c, c, c};
    f32 uv[6] = {0};
    mb_texture(mb, 0);
    for (int k = 2; k < n; k++) {
        Vec3 t[3] = {p[0], p[k - 1], p[k]};
        mb_tri(mb, t, uv, cc);
    }
}
/* a side view (x, y; convex, up to 10 corners) pulled out from z0 to z1; the top narrower by `in` on each side at its highest corners */
static void kit_prism(MeshBuilder *mb, const f32 (*pr)[2], int n, f32 z0, f32 z1, f32 in, u32 rgb) {
    Vec3 a[10], b[10], m = v3(0, 0, (z0 + z1) * 0.5f);
    f32 lo = 1e9f, hi = -1e9f;
    for (int k = 0; k < n; k++) lo = MIN(lo, pr[k][1]), hi = MAX(hi, pr[k][1]), m.x += pr[k][0] / (f32)n, m.y += pr[k][1] / (f32)n;
    for (int k = 0; k < n; k++) {
        f32 t = in * (pr[k][1] - lo) / MAX(hi - lo, 0.01f);
        a[k] = v3(pr[k][0], pr[k][1], z0 + t), b[k] = v3(pr[k][0], pr[k][1], z1 - t);
    }
    kit_face(mb, a, n, v3(0, 0, -1), rgb), kit_face(mb, b, n, v3(0, 0, 1), rgb);
    for (int k = 0; k < n; k++) {
        int j = (k + 1) % n;
        Vec3 q[4] = {a[k], a[j], b[j], b[k]}, c = v3_scale(v3_add(a[k], b[j]), 0.5f);
        kit_face(mb, q, 4, v3_sub(c, m), rgb);
    }
}
static void kit_box(MeshBuilder *mb, f32 x0, f32 y0, f32 z0, f32 x1, f32 y1, f32 z1, u32 rgb) {
    const f32 pr[4][2] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};
    kit_prism(mb, pr, 4, z0, z1, 0, rgb);
}
static void kit_pic(MeshBuilder *mb, int art, const Vec3 p[4], f32 light) { /* bottom left, top left, top right, bottom right as seen */
    u32 t = art_tex(art), c = shade(0xffffff, light, 255), cc[4] = {c, c, c, c};
    static const f32 uv[8] = {0, 1, 0, 0, 1, 0, 1, 1};
    if (!t) return;
    mb_texture(mb, t);
    mb_quad4(mb, p, uv, cc);
    mb_texture(mb, 0);
}
/* on a side (s = +-1: z): x from the reader's left to right, the picture's / text's middle */
static void kit_side_pic(MeshBuilder *mb, int art, f32 x, f32 y, f32 z, f32 s, f32 w, f32 h) {
    f32 r = s > 0 ? 1.0f : -1.0f;
    Vec3 p[4] = {v3(x - r * w * 0.5f, y - h * 0.5f, z), v3(x - r * w * 0.5f, y + h * 0.5f, z), v3(x + r * w * 0.5f, y + h * 0.5f, z), v3(x + r * w * 0.5f, y - h * 0.5f, z)};
    kit_pic(mb, art, p, s > 0 ? 0.95f : 0.85f);
}
static void kit_studs(MeshBuilder *mb, int col, f32 x0, f32 z0, int nx, int nz, f32 y) {
    for (int i = 0; i < nx; i++)
        for (int j = 0; j < nz; j++) emit_piece(mb, L.cyl, col, 0, 0, 0, 0, v3(x0 + (f32)i, y, z0 + (f32)j + 1.0f), 255, 0);
}
static void kit_arch(MeshBuilder *mb, f32 x, f32 s, f32 r, u32 rgb) { /* a mudguard over the wheel at x on side s: three flat bends */
    const f32 z0 = s * 2.0f, z1 = s * 3.35f, y = 1.25f;
    static const f32 q[4][2] = {{-1.25f, -0.15f}, {-0.75f, 0.75f}, {0.75f, 0.75f}, {1.25f, -0.15f}};
    for (int k = 0; k < 3; k++) {
        Vec3 a = v3(x + q[k][0] * r, y + q[k][1] * r, z0), b = v3(x + q[k + 1][0] * r, y + q[k + 1][1] * r, z0), c = b, d = a;
        c.z = d.z = z1;
        Vec3 t[4] = {a, b, c, d}, e[4] = {d, c, v3_add(c, v3(0, 0.3f, 0)), v3_add(d, v3(0, 0.3f, 0))};
        for (int i = 0; i < 4; i++) t[i].y += 0.3f;
        kit_face(mb, t, 4, v3((q[k][0] + q[k + 1][0]) * 0.5f, 1.0f, 0), rgb);
        kit_face(mb, e, 4, v3(0, 0, s), rgb);
    }
}
static void kit_screen(MeshBuilder *mb, f32 xb, f32 yb, f32 xt, f32 yt, f32 hz, f32 hzt, u32 frame) { /* a windscreen: blue glass, corner posts, side panes */
    Vec3 p[4] = {v3(xb, yb, hz), v3(xt, yt, hzt), v3(xt, yt, -hzt), v3(xb, yb, -hz)};
    kit_pic(mb, ART_GLASS, p, 1.0f);
    for (int s = -1; s <= 1; s += 2) {
        Vec3 g[4] = {v3(xb - 1.5f, yb, s * hz), v3(xt - 0.5f, yt, s * hzt), v3(xt, yt, s * hzt), v3(xb, yb, s * hz)};
        kit_pic(mb, ART_GLASS, g, 0.85f);
        Vec3 f[4] = {v3(xb + 0.06f, yb, s * hz * 1.01f), v3(xt + 0.06f, yt, s * hzt * 1.01f), v3(xt + 0.06f, yt, s * (hzt - 0.28f)), v3(xb + 0.06f, yb, s * (hz - 0.28f))};
        kit_face(mb, f, 4, v3(1, 0.3f, 0), frame);
        Vec3 h[4] = {v3(xb, yb, s * hz * 1.012f), v3(xt, yt, s * hzt * 1.012f), v3(xt - 0.28f, yt, s * hzt * 1.012f), v3(xb - 0.28f, yb, s * hz * 1.012f)};
        kit_face(mb, h, 4, v3(0, 0, s), frame);
    }
    kit_box(mb, xt - 0.5f, yt, -hzt - 0.05f, xt + 0.15f, yt + 0.25f, hzt + 0.05f, frame);
}
static void kit_beacons(MeshBuilder *mb, f32 x, f32 y, f32 hz) { /* a grey bar across with a blue lamp at each end */
    kit_box(mb, x - 0.45f, y, -hz, x + 0.45f, y + 0.25f, hz, 0x9A9C9A);
    for (int s = -1; s <= 1; s += 2) {
        const f32 pr[4][2] = {{x - 0.45f, y + 0.25f}, {x + 0.45f, y + 0.25f}, {x + 0.3f, y + 0.95f}, {x - 0.3f, y + 0.95f}};
        kit_prism(mb, pr, 4, s > 0 ? hz - 1.2f : -hz, s > 0 ? hz : -hz + 1.2f, 0.15f, 0x2F6FD0);
    }
    kit_box(mb, x - 0.35f, y + 0.25f, -0.5f, x + 0.35f, y + 0.7f, 0.5f, 0x3A3C3E); /* the horn */
}
static void kit_ends(MeshBuilder *mb, f32 xf, f32 yf, f32 xr, f32 yr, f32 hz) { /* the printed front and back, 3 high from yf / yr */
    Vec3 f[4] = {v3(xf, yf, hz), v3(xf, yf + 1.9f, hz), v3(xf, yf + 1.9f, -hz), v3(xf, yf, -hz)};
    Vec3 b[4] = {v3(xr, yr, -hz), v3(xr, yr + 1.9f, -hz), v3(xr, yr + 1.9f, hz), v3(xr, yr, hz)};
    kit_pic(mb, ART_CAR_FRONT, f, 1.0f), kit_pic(mb, ART_CAR_BACK, b, 0.8f);
}
#define KIT_WHITE 0xE8E6DC
#define KIT_BLACK 0x232325
static void kit_chassis(MeshBuilder *mb) { emit_piece(mb, L.chas, L.chas_col, 0, 0, 0, 0, v3(CAR_OX, CAR_OY, CAR_OZ), 255, 0); }

/* a white police jeep: black doors with the star and POLICE, a sloped bonnet and windscreen, a roll bar with the blue lamps behind the driver */
static void police_shape(MeshBuilder *mb) {
    kit_chassis(mb);
    static const f32 hood[5][2] = {{2.3f, 1.2f}, {4.95f, 1.2f}, {4.95f, 2.55f}, {4.3f, 2.95f}, {2.3f, 3.2f}};
    static const f32 tail[5][2] = {{-5.15f, 1.2f}, {-1.5f, 1.2f}, {-1.5f, 3.4f}, {-4.75f, 3.4f}, {-5.15f, 2.9f}};
    kit_prism(mb, hood, 5, -2.7f, 2.7f, 0.1f, KIT_WHITE);
    kit_prism(mb, tail, 5, -2.7f, 2.7f, 0.1f, KIT_WHITE);
    kit_studs(mb, 1, -4.5f, -2.0f, 1, 4, 3.4f);
    for (int s = -1; s <= 1; s += 2) {
        f32 z = s * 2.7f;
        kit_box(mb, -1.5f, 0.75f, MIN(z, z - s * 0.6f), 2.3f, 3.2f, MAX(z, z - s * 0.6f), KIT_BLACK); /* the door */
        kit_box(mb, -1.6f, 0.5f, s > 0 ? 2.3f : -3.0f, 1.45f, 0.8f, s > 0 ? 3.0f : -2.3f, 0x4A4D50); /* the step */
        kit_side_pic(mb, ART_BADGE, 0.4f, 2.0f, z + s * 0.03f, s, 1.9f, 1.9f);
        kit_arch(mb, 2.8f, s, 1.35f, KIT_BLACK), kit_arch(mb, -3.1f, s, 1.35f, KIT_BLACK);
        sign_text(mb, SF_SANS, lang_has_cjk(lang_tr("POLICE")) ? "POLICE" : lang_tr("POLICE"), v3(-3.35f, 2.95f, z + s * 0.02f), v3(s, 0, 0), v3(0, 1, 0), 0.5f, 2.7f, KIT_BLACK);
        kit_box(mb, -1.95f, 3.4f, s * 2.2f - 0.2f, -1.55f, 5.3f, s * 2.2f + 0.2f, KIT_BLACK); /* the roll bar */
    }
    kit_box(mb, -2.0f, 5.1f, -2.4f, -1.5f, 5.4f, 2.4f, KIT_BLACK);
    kit_beacons(mb, -1.75f, 5.4f, 2.2f);
    kit_screen(mb, 3.0f, 3.1f, 2.35f, 5.0f, 2.5f, 2.2f, KIT_WHITE);
    kit_ends(mb, 4.98f, 0.65f, -5.18f, 0.9f, 2.65f);
    kit_box(mb, -5.3f, 1.4f, 1.0f, -4.9f, 1.8f, 1.4f, 0x8C8E8C);
    kit_box(mb, -4.9f, 3.4f, 2.2f, -4.75f, 7.2f, 2.35f, KIT_BLACK); /* the aerial */
}
/* the ambulance: a tall van - a box body with bevelled roof edges, a sloped windscreen, a red line all round, the blue lamps on the roof */
static void ambulance_shape(MeshBuilder *mb) {
    kit_chassis(mb);
    static const f32 hood[5][2] = {{2.4f, 1.2f}, {4.95f, 1.2f}, {4.95f, 2.6f}, {4.5f, 3.0f}, {2.4f, 3.3f}};
    static const f32 box[4][2] = {{-5.15f, 1.0f}, {-0.6f, 1.0f}, {-0.6f, 6.2f}, {-5.15f, 6.2f}};
    static const f32 roof[4][2] = {{-5.15f, 6.2f}, {2.3f, 6.2f}, {1.9f, 6.75f}, {-4.9f, 6.75f}};
    kit_prism(mb, hood, 5, -2.7f, 2.7f, 0.1f, KIT_WHITE);
    kit_prism(mb, box, 4, -2.9f, 2.9f, 0, KIT_WHITE);
    kit_prism(mb, roof, 4, -2.9f, 2.9f, 0.4f, KIT_WHITE);
    kit_studs(mb, 1, -4.6f, -2.0f, 2, 4, 6.75f);
    for (int s = -1; s <= 1; s += 2) {
        f32 z = s * 2.9f, o = s * 0.03f;
        kit_box(mb, -0.6f, 0.75f, MIN(z, z - s * 0.6f), 2.4f, 3.3f, MAX(z, z - s * 0.6f), KIT_WHITE); /* the door, a post behind it */
        kit_box(mb, 0.0f - 0.6f, 3.3f, MIN(z, z - s * 0.4f), -0.2f, 6.2f, MAX(z, z - s * 0.4f), KIT_WHITE);
        Vec3 st[4] = {v3(-5.15f, 2.65f, z + o), v3(-5.15f, 3.15f, z + o), v3(2.4f, 3.15f, z + o), v3(2.4f, 2.65f, z + o)};
        kit_face(mb, st, 4, v3(0, 0, s), 0xA8261C);
        kit_side_pic(mb, ART_AID, -2.0f, 4.65f, z + o, s, 1.9f, 1.9f);
        kit_side_pic(mb, ART_GLASS, -4.0f, 4.85f, z + o, s, 1.4f, 1.4f);
        kit_box(mb, 0.0f, 2.2f, s > 0 ? z : z - 0.1f, 0.5f, 2.4f, s > 0 ? z + 0.1f : z, KIT_BLACK); /* the handle */
        kit_box(mb, 2.5f, 3.5f, s > 0 ? 2.9f : -3.5f, 2.7f, 4.3f, s > 0 ? 3.5f : -2.9f, KIT_BLACK); /* the mirror */
        kit_arch(mb, 2.8f, s, 1.35f, 0x4A4D50), kit_arch(mb, -3.1f, s, 1.35f, 0x4A4D50);
        kit_box(mb, -1.6f, 0.5f, s > 0 ? 2.4f : -3.0f, 1.45f, 0.8f, s > 0 ? 3.0f : -2.4f, 0x4A4D50);
    }
    Vec3 bk[4] = {v3(-5.18f, 3.6f, -2.0f), v3(-5.18f, 5.6f, -2.0f), v3(-5.18f, 5.6f, 2.0f), v3(-5.18f, 3.6f, 2.0f)};
    kit_pic(mb, ART_GLASS, bk, 0.8f);
    kit_screen(mb, 3.3f, 3.15f, 2.2f, 6.0f, 2.7f, 2.6f, KIT_WHITE);
    kit_ends(mb, 4.98f, 0.65f, -5.18f, 0.9f, 2.65f);
    kit_beacons(mb, 0.9f, 6.75f, 2.2f);
}
#define POLICE_MEM (160u << 10)
static int make_kit(Arena *pa, u8 **mem, const char *label, void (*shape)(MeshBuilder *), int slot, const char *prefix) {
    if (!L.ok) return -1;
    if (!*mem) {
        *mem = (u8 *)arena_alloc(L.main, POLICE_MEM, 32);
        if (!*mem) return -1;
        arena_init(pa, *mem, POLICE_MEM, label);
    }
    MeshBuilder mb;
    if (!mb_begin(&mb, pa, 12.0f)) return -1;
    shape(&mb);
    Model *m = mb_finish(&mb, label);
    int vis = m ? carvis_custom_named(slot, m, pa, prefix, 1.2f, 1.2f, 1.0f) : -1;
    if (vis >= 0) carvis_custom_wheels(slot, 2); /* (black tyres, grey hubs) */
    LOG("%s: %u verts, %d parts, %u KB of %u, vis %d", label, m ? m->h->nverts : 0, m ? m->h->nparts : 0, (unsigned)(arena_mark(pa) >> 10), POLICE_MEM >> 10, vis);
    return vis;
}
int carbuild_make_police(void) {
    static Arena pa;
    static u8 *mem;
    return make_kit(&pa, &mem, "police car", police_shape, CARVIS_POLICE_SLOT, "po");
}
int carbuild_make_ambulance(void) {
    static Arena pa;
    static u8 *mem;
    return make_kit(&pa, &mem, "ambulance", ambulance_shape, CARVIS_AMBULANCE_SLOT, "am");
}

/* The tank: olive hull and turret with sloped plates, studs on the deck, the tracks and the gun drawn round them. */
#define TANK_OLIVE 0x5C6440
#define TANK_DARK 0x434A34
static void tank_hull(MeshBuilder *mb) {
    static const f32 low[4][2] = {{-5.4f, 0.8f}, {4.9f, 0.8f}, {6.0f, 2.0f}, {-5.9f, 2.0f}};
    static const f32 up[5][2] = {{-6.0f, 2.0f}, {6.1f, 2.0f}, {6.1f, 2.3f}, {3.6f, 3.2f}, {-6.0f, 3.2f}};
    static const f32 skirt[6][2] = {{-6.2f, 1.75f}, {-5.7f, 1.35f}, {5.2f, 1.35f}, {6.2f, 1.9f}, {6.2f, 2.35f}, {-6.2f, 2.35f}};
    kit_prism(mb, low, 4, -2.0f, 2.0f, 0, TANK_DARK);
    kit_prism(mb, up, 5, -3.6f, 3.6f, 0.5f, TANK_OLIVE);
    for (int s = -1; s <= 1; s += 2) {
        kit_prism(mb, skirt, 6, s > 0 ? 3.55f : -4.1f, s > 0 ? 4.1f : -3.55f, 0, TANK_OLIVE); /* side plates, the joints in them */
        for (int k = 0; k < 4; k++) kit_box(mb, -4.0f + 2.4f * (f32)k, 1.4f, s * 4.13f - 0.04f, -3.85f + 2.4f * (f32)k, 2.3f, s * 4.13f + 0.04f, TANK_DARK);
        kit_box(mb, 4.6f, 2.75f, s * 2.6f - 0.4f, 5.3f, 3.35f, s * 2.6f + 0.4f, TANK_DARK); /* the lamps in their boxes */
        kit_box(mb, 5.3f, 2.85f, s * 2.6f - 0.28f, 5.36f, 3.25f, s * 2.6f + 0.28f, 0xF0E6A8);
        kit_box(mb, -6.4f, 2.3f, s * 2.2f - 0.7f, -5.0f, 3.6f, s * 2.2f + 0.7f, TANK_DARK); /* fuel cans behind */
        kit_box(mb, -6.45f, 2.9f, s * 2.2f - 0.72f, -4.95f, 3.05f, s * 2.2f + 0.72f, 0x8C8E8C);
        kit_box(mb, 5.7f, 1.5f, s * 1.2f - 0.15f, 6.4f, 1.9f, s * 1.2f + 0.15f, 0x8C8E8C); /* tow hooks */
        kit_studs(mb, 8, -4.0f, s > 0 ? 2.0f : -3.0f, 6, 1, 3.2f);
    }
    kit_box(mb, 3.9f, 2.7f, -0.9f, 4.5f, 3.3f, 0.9f, TANK_DARK); /* the driver's slit */
    kit_box(mb, 4.5f, 2.95f, -0.6f, 4.55f, 3.12f, 0.6f, 0x1B1B1B);
    for (int k = 0; k < 3; k++) kit_box(mb, 4.75f + 0.12f * (f32)k, 2.45f - 0.06f * (f32)k, -1.7f + 1.2f * (f32)k, 5.6f, 2.75f - 0.06f * (f32)k, -0.7f + 1.2f * (f32)k, k & 1 ? TANK_DARK : 0x6B6248); /* spare track links */
    kit_box(mb, -2.6f, 3.2f, 3.0f, 1.6f, 3.4f, 3.2f, 0x8A6A3A); /* a spade and a tow rope along the sides */
    kit_box(mb, 1.6f, 3.2f, 2.85f, 2.5f, 3.35f, 3.35f, 0x8C8E8C);
    kit_box(mb, -4.4f, 3.2f, -3.25f, 2.0f, 3.42f, -3.05f, 0xA09878);
    for (int k = 0; k < 4; k++) kit_box(mb, -4.6f + 0.4f * (f32)k, 3.2f, -1.3f, -4.4f + 0.4f * (f32)k, 3.35f, 1.3f, 0x2A2C26); /* the engine's grille */
}
static void tank_turret(MeshBuilder *mb) { /* round its own middle: a flat eight-cornered pot with sloped sides */
    static const f32 b[8][2] = {{2.5f, -1.0f}, {2.5f, 1.0f}, {1.0f, 2.4f}, {-1.8f, 2.4f}, {-3.0f, 1.5f}, {-3.0f, -1.5f}, {-1.8f, -2.4f}, {1.0f, -2.4f}};
    Vec3 lo[8], hi[8];
    for (int k = 0; k < 8; k++) lo[k] = v3(b[k][0], 0, b[k][1]), hi[k] = v3(b[k][0] * 0.74f - 0.2f, 1.6f, b[k][1] * 0.74f);
    for (int k = 0; k < 8; k++) {
        int j = (k + 1) & 7;
        Vec3 q[4] = {lo[k], hi[k], hi[j], lo[j]};
        kit_face(mb, q, 4, v3(b[k][0] + b[j][0], 1.0f, b[k][1] + b[j][1]), TANK_OLIVE);
    }
    kit_face(mb, hi, 8, v3(0, 1, 0), TANK_OLIVE);
    for (int h = 0; h < 2; h++) { /* the hatch and its lid */
        Vec3 c[8], d[8];
        for (int k = 0; k < 8; k++) {
            f32 a = 0.7853982f * (f32)k, r = h ? 0.7f : 0.95f;
            c[k] = v3(-1.0f + cosf(a) * r, 1.6f + 0.35f * (f32)h, -0.7f + sinf(a) * r), d[k] = v3_add(c[k], v3(0, h ? 0.15f : 0.35f, 0));
        }
        for (int k = 0; k < 8; k++) {
            Vec3 q[4] = {c[k], d[k], d[(k + 1) & 7], c[(k + 1) & 7]};
            kit_face(mb, q, 4, v3_sub(c[k], v3(-1.0f, 1.6f, -0.7f)), TANK_DARK);
        }
        kit_face(mb, d, 8, v3(0, 1, 0), h ? TANK_OLIVE : TANK_DARK);
    }
    kit_studs(mb, 8, -0.9f, 0.4f, 2, 1, 1.6f);
    kit_box(mb, 1.5f, 0.25f, -0.8f, 2.7f, 1.3f, 0.8f, TANK_DARK); /* the gun's shield */
    kit_box(mb, -3.6f, 0.4f, -1.4f, -2.7f, 1.2f, 1.4f, TANK_DARK); /* the box behind */
    kit_box(mb, -2.3f, 1.6f, 1.2f, -2.18f, 6.0f, 1.32f, 0x1B1B1B); /* the aerial */
}
static void tank_disc(MeshBuilder *mb, Vec3 c, f32 r, f32 out, u32 rgb) { /* an eight-sided road wheel on the side out (+-1) */
    for (int k = 0; k < 8; k++) {
        f32 a = 0.7853982f * (f32)k, b = a + 0.7853982f;
        Vec3 p = v3_add(c, v3(cosf(a) * r, sinf(a) * r, 0)), q = v3_add(c, v3(cosf(b) * r, sinf(b) * r, 0));
        Vec3 t[3] = {c, out > 0 ? p : q, out > 0 ? q : p};
        f32 uv[6] = {0};
        u32 col[3] = {shade(rgb, 1.0f, 255), shade(rgb, 0.7f, 255), shade(rgb, 0.7f, 255)};
        mb_tri(mb, t, uv, col);
    }
}
static void tank_track(MeshBuilder *mb, f32 z0, f32 z1) {
    static const f32 pr[6][2] = {{-6.0f, 1.2f}, {-4.9f, 0.0f}, {4.6f, 0.0f}, {6.1f, 1.3f}, {5.6f, 2.0f}, {-5.8f, 2.0f}};
    f32 uv[8] = {0};
    for (int i = 0; i < 6; i++) { /* the band, a link light and a link dark */
        const f32 *a = pr[i], *b = pr[(i + 1) % 6];
        f32 l = sqrtf((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1]));
        int n = i == 4 ? 1 : MAX(1, (int)(l / 0.8f));
        for (int k = 0; k < n; k++) {
            f32 s = (f32)k / n, e = (f32)(k + 1) / n;
            f32 x0 = a[0] + (b[0] - a[0]) * s, y0 = a[1] + (b[1] - a[1]) * s, x1 = a[0] + (b[0] - a[0]) * e, y1 = a[1] + (b[1] - a[1]) * e;
            u32 c = shade(k & 1 ? 0x2a2a2a : 0x484848, 1.0f, 255), cc[4] = {c, c, c, c};
            Vec3 q[4] = {v3(x0, y0, z0), v3(x1, y1, z0), v3(x1, y1, z1), v3(x0, y0, z1)};
            mb_quad4(mb, q, uv, cc);
        }
    }
    for (int s = 0; s < 2; s++) /* the sides */
        for (int k = 1; k < 5; k++) {
            f32 z = s ? z1 : z0;
            Vec3 a = v3(pr[0][0], pr[0][1], z), b = v3(pr[k][0], pr[k][1], z), c = v3(pr[k + 1][0], pr[k + 1][1], z);
            Vec3 t[3] = {a, s ? b : c, s ? c : b};
            u32 cc[3] = {shade(0x262626, 1.0f, 255), shade(0x262626, 1.0f, 255), shade(0x262626, 1.0f, 255)};
            mb_tri(mb, t, uv, cc);
        }
    f32 side = z1 > 0 ? 1.0f : -1.0f, z = (z1 > 0 ? z1 : z0) + side * 0.06f;
    for (int k = 0; k < 5; k++) {
        tank_disc(mb, v3(-4.5f + 2.2f * (f32)k, 0.98f, z), 0.86f, side, TANK_OLIVE);
        tank_disc(mb, v3(-4.5f + 2.2f * (f32)k, 0.98f, z + side * 0.05f), 0.34f, side, 0x9a9a92);
    }
}
static void tank_barrel(MeshBuilder *mb, f32 x0, f32 x1, f32 y, f32 r, u32 rgb) {
    f32 uv[8] = {0};
    for (int k = 0; k < 8; k++) {
        f32 a = 0.7853982f * (f32)k, b = a + 0.7853982f;
        Vec3 q[4] = {v3(x0, y + sinf(a) * r, cosf(a) * r), v3(x1, y + sinf(a) * r, cosf(a) * r), v3(x1, y + sinf(b) * r, cosf(b) * r), v3(x0, y + sinf(b) * r, cosf(b) * r)};
        u32 ca = shade(rgb, 0.72f + 0.28f * sinf(a), 255), cb = shade(rgb, 0.72f + 0.28f * sinf(b), 255), c[4] = {ca, ca, cb, cb};
        mb_quad4(mb, q, uv, c);
        Vec3 e[3] = {v3(x1, y, 0), q[2], q[1]};
        u32 ce[3] = {shade(0x101010, 1, 255), shade(rgb, 0.8f, 255), shade(rgb, 0.8f, 255)};
        mb_tri(mb, e, uv, ce);
    }
}
#define TANK_MEM (240u << 10)
int carbuild_make_tank(void) {
    static Arena pa;
    static u8 *mem;
    if (!L.ok) return -1;
    if (!mem) {
        mem = (u8 *)arena_alloc(L.main, TANK_MEM, 32);
        if (!mem) return -1;
        arena_init(&pa, mem, TANK_MEM, "tank");
    }
    MeshBuilder mb;
    if (!mb_begin(&mb, &pa, 12.0f)) return -1;
    g_army = 1;
    tank_hull(&mb);
    mb_texture(&mb, 0);
    tank_track(&mb, 2.0f, 3.9f), tank_track(&mb, -3.9f, -2.0f);
    g_army = 0;
    Model *hull = mb_finish(&mb, "tank"), *tur = NULL;
    if (mb_begin(&mb, &pa, 12.0f)) {
        g_army = 1;
        tank_turret(&mb);
        g_army = 0;
        mb_texture(&mb, 0);
        tank_barrel(&mb, 1.6f, 7.6f, 0.75f, 0.34f, TANK_OLIVE);
        tank_barrel(&mb, 7.4f, 8.6f, 0.75f, 0.5f, TANK_DARK);
        tur = mb_finish(&mb, "tank turret");
    }
    int vis = hull && tur ? carvis_custom_named(CARVIS_TANK_SLOT, hull, &pa, "tk", 0.6f, 0.8f, 5.0f) : -1;
    if (vis >= 0) carvis_custom_turret(CARVIS_TANK_SLOT, tur, v3(-0.5f, 3.2f, 0));
    LOG("tank: %u + %u verts, %u KB of %u, vis %d", hull ? hull->h->nverts : 0, tur ? tur->h->nverts : 0, (unsigned)(arena_mark(&pa) >> 10), TANK_MEM >> 10, vis);
    return vis;
}

const CbDesign *carbuild_design(int slot) { return slot >= 0 && slot < CB_SLOTS && g_slot[slot].on ? &g_slot[slot].d : NULL; }
int carbuild_slot_of(int vis) { int s = vis - CARVIS_CUSTOM; return s >= 0 && s < CB_SLOTS && g_slot[s].on ? s : -1; }

static const char k_hex[] = "0123456789abcdef";
int carbuild_encode(const CbDesign *d, char *out, int cap) {
    int n = 0;
    if (d->chas && d->chas < L.nchs && cap > 4) { /* 21-12: "k" + the chassis' type (2 hex) first - none: the plain one (old saves) */
        u32 ty = L.pc[L.chs[d->chas]].type;
        out[n++] = 'k', out[n++] = k_hex[(ty >> 4) & 15], out[n++] = k_hex[ty & 15];
    }
    if (d->wheel && d->wheel < carvis_nwheels() && n + 4 < cap) /* 22-12: "w" + the wheel set (2 hex) - none: the standard wheels (old saves) */
        out[n++] = 'w', out[n++] = k_hex[(d->wheel >> 4) & 15], out[n++] = k_hex[d->wheel & 15];
    const int head = n;
    for (int i = 0; i < d->n && n + 11 < cap; i++) {
        const CbBrick *b = &d->b[i];
        u32 ty = L.ok ? L.pc[b->piece].type : 0;
        u8 v[5] = {(u8)(ty >> 8), (u8)ty, (u8)(b->col << 4 | (b->rot & 3)), (u8)((b->x & 15) << 4 | (b->y & 15)), b->h};
        for (int k = 0; k < 5; k++) out[n++] = k_hex[v[k] >> 4], out[n++] = k_hex[v[k] & 15];
    }
    if (n == head && n + 1 < cap) out[n++] = '-'; /* (an empty chassis) */
    out[n < cap ? n : cap - 1] = 0;
    return n;
}
static int hexv(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
int carbuild_decode(const char *s, CbDesign *d) {
    memset(d, 0, sizeof *d);
    if (!L.ok || !s) return 0;
    if (s[0] == 'k' && hexv(s[1]) >= 0 && hexv(s[2]) >= 0) { /* 21-12: the chassis */
        u32 ty = (u32)(hexv(s[1]) << 4 | hexv(s[2]));
        for (int i = 1; i < L.nchs; i++) if (L.pc[L.chs[i]].type == ty) d->chas = (u8)i;
        s += 3;
    }
    if (s[0] == 'w' && hexv(s[1]) >= 0 && hexv(s[2]) >= 0) { /* 22-12: the wheels */
        int wv = hexv(s[1]) << 4 | hexv(s[2]);
        d->wheel = (u8)(wv < carvis_nwheels() ? wv : 0);
        s += 3;
    }
    while (d->n < CB_MAX_BRICKS) {
        u8 v[5];
        int k;
        for (k = 0; k < 10; k++) { int h = hexv(s[k]); if (h < 0) break; if (k & 1) v[k / 2] = (u8)(v[k / 2] << 4 | h); else v[k / 2] = (u8)h; }
        if (k < 10) break;
        s += 10;
        u32 ty = (u32)v[0] << 8 | v[1];
        int p = -1;
        for (int i = 0; i < L.np; i++) if (L.pc[i].type == ty) p = i;
        if (p < 0) continue;
        int x = v[3] >> 4, y = v[3] & 15; /* (past the grid = that much out over the other side) */
        d->b[d->n++] = (CbBrick){(u8)p, (u8)(v[2] >> 4), (s8)(x >= CB_GRID_W ? x - 16 : x), (s8)(y >= CB_GRID_D ? y - 16 : y), (u8)(v[2] & 3), v[4]};
    }
    Grid g;
    settle(d, &g);
    return 1;
}

/* ---- the menu (round 76: made for a five-year-old who cannot read) ----
 * The car screen: the car big in the middle, a bar along the bottom (VÆLG KLODS / KØB / ANNULLER, left/right + {X}) and under it
 * the keys with a picture of what they do. VÆLG KLODS → the brick screen (every brick; the last two are SLET (take bricks off) and
 * a red cross = back) → the colour screen → back on the car screen with the brick in the hand: move it, {X} puts it on (again and
 * again), {TAUNT} turns it, {Y} done. SLET: move onto a brick (it shows red), {X} takes it off. ANNULLER asks twice, with warning
 * signs (he lost his cars by cancelling); the bricks are kept as a draft until a car is built (carbuild_forget_draft). */
enum { S_CAR, S_PICK, S_COLOR, S_PLACE, S_DEL, S_ASK1, S_ASK2, S_CHAS, S_WHEEL }; /* (S_CHAS, 21-12: pick the chassis first; S_WHEEL, 22-12: then the wheels) */
#define NTHUMB 24 /* (a whole page of 15 + the colour screen's, with room to spare) */
enum { BAR_PICK, BAR_DEL, BAR_BUY, BAR_CANCEL, NBAR }; /* (14-12: SLET KLODS is its own item, not on the brick screen) */
#define PICK_COLS 5
#define PICK_ROWS 3
#define CAR_NY -0.34f     /* on the screen (-1 .. 1): the ground under the car - low down, there is room for a tall one ... */
#define CAR_NY_BAR -0.10f /* ... and over the row of tiles */
static struct {
    int open, st, bar, pick, col, rot, x, y, ev, ask, draft;
    CbDesign d;
    Grid g;
    f32 wh_t, up, dist, ny; /* the wheel screen: since these wheels came on, how far the body is lifted off them (0..1); how far off the car is seen */
    f32 spin, view, rep_t, last_lx, last_ly, flash;
    Arena pa, ta, ga; /* the preview car, the little bricks, the ghost brick */
    u8 *pmem, *tmem, *gmem;
    Model *car, *ghost;
    int dirty, gkey, piece;
    struct { int p, c; Model *m; } th[NTHUMB];
    int nth;
} M;

static int have_mem(void) {
    if (!M.pmem) {
        M.pmem = (u8 *)arena_alloc(L.main, PREV_MEM, 32);
        M.tmem = (u8 *)arena_alloc(L.main, THUMB_MEM, 32);
        M.gmem = (u8 *)arena_alloc(L.main, GHOST_MEM, 32);
        if (!M.pmem || !M.tmem || !M.gmem) { M.pmem = NULL; return 0; }
        arena_init(&M.pa, M.pmem, PREV_MEM, "builder preview");
        arena_init(&M.ta, M.tmem, THUMB_MEM, "builder bricks");
        arena_init(&M.ga, M.gmem, GHOST_MEM, "builder ghost");
    }
    return 1;
}

static int npick(void);
static void thumbs_prepare(void);
void carbuild_open(void) {
    if (!L.ok || !have_mem()) return;
    if (!M.draft) memset(&M.d, 0, sizeof M.d), M.col = 5 % L.ncol, M.pick = 0; /* (a draft: the bricks from last time are still on) */
    M.open = 1, M.st = L.nchs > 1 && !plat_getenv("BRW_CARBUILD") ? S_CHAS : S_CAR, M.bar = BAR_PICK, M.rot = 0, M.x = 4, M.y = 2, M.ev = 0, M.draft = 1;
    M.dirty = 1, M.gkey = -1, M.view = 0;
    M.wh_t = 9.0f, M.up = 0, M.dist = 0, M.ny = CAR_NY;
    M.rep_t = M.last_lx = M.last_ly = 0;
    const char *t = plat_getenv("BRW_CARBUILD"); /* test: bricks placed already: piece-list index,colour,x,y,rot;... */
    if (t) M.d.n = 0;
    while (t && *t && M.d.n < CB_MAX_BRICKS) {
        int pi, c, x, y, r, n = 0;
        if (sscanf(t, "%d,%d,%d,%d,%d%n", &pi, &c, &x, &y, &r, &n) != 5) break;
        M.d.b[M.d.n++] = (CbBrick){(u8)L.pal[pi % L.npal], (u8)c, (s8)x, (s8)y, (u8)(r & 3), 0};
        t += n;
        while (*t == ';' || *t == ' ') t++;
    }
    if (plat_getenv("BRW_CB_WHEEL")) M.d.wheel = (u8)(atoi(plat_getenv("BRW_CB_WHEEL")) % carvis_nwheels()); /* test: these wheels */
    if (plat_getenv("BRW_CB_CHAS")) M.d.chas = (u8)(atoi(plat_getenv("BRW_CB_CHAS")) % L.nchs); /* test: this chassis (BRW_CB_STATE=0: on the car screen) */
    if (plat_getenv("BRW_CB_STATE")) M.st = atoi(plat_getenv("BRW_CB_STATE"));
    if (plat_getenv("BRW_CB_GHOST")) { /* test: this brick in the hand (piece-list index,x,y,rot), with BRW_CB_STATE=3 */
        int q[4] = {0, 4, 2, 0};
        sscanf(plat_getenv("BRW_CB_GHOST"), "%d,%d,%d,%d", &q[0], &q[1], &q[2], &q[3]);
        M.piece = L.pal[CLAMP(q[0], 0, L.npal - 1)], M.x = q[1], M.y = q[2], M.rot = q[3] & 3;
    }
    settle(&M.d, &M.g);
    if (plat_getenv("BRW_CB_PICK")) M.pick = atoi(plat_getenv("BRW_CB_PICK")) % npick(); /* test: the brick screen starts here */
    if (plat_getenv("BRW_CBPROBE")) { /* test: where can piece-list index n go (rot 0..3) */
        int p = L.pal[atoi(plat_getenv("BRW_CBPROBE")) % L.npal];
        for (int r = 0; r < 4; r++) {
            char row[256];
            int k = 0;
            int x0, x1, y0, y1;
            range(p, r, &x0, &x1, &y0, &y1);
            k += snprintf(row, sizeof row, "x %d.. y %d..: ", x0, y0);
            for (int x = x0; x <= x1; x++)
                for (int y = y0; y <= y1; y++) k += snprintf(row + k, sizeof row - (size_t)k, "%c", place_h(&M.g, p, x, y, r) >= 0 ? '#' : '.'), k += y == y1 ? snprintf(row + k, sizeof row - (size_t)k, " ") : 0;
            LOG("cb probe %.8s rot %d: %s", L.pc[p].name, r, row);
        }
    }
}
void carbuild_forget_draft(void) { M.draft = 0; }
static void release_thumbs(void) {
    for (int i = 0; i < M.nth; i++) r_model_release(M.th[i].m);
    M.nth = 0;
    r_gpu_wait(); /* (19-12 (3): the 3DS GPU may still be drawing the old model from this arena) */
    arena_reset_to(&M.ta, 0);
}
void carbuild_close(void) {
    if (!M.open) return;
    M.open = 0;
    if (M.car) r_model_release(M.car), M.car = NULL;
    if (M.ghost) r_model_release(M.ghost), M.ghost = NULL;
    release_thumbs();
}
int carbuild_is_open(void) { return M.open; }
const CbDesign *carbuild_current(void) { return &M.d; }
int carbuild_event(void) { int e = M.ev; M.ev = 0; return e; }

static int npick(void) { return L.npal + 1; } /* every brick, back */
#define PICK_BACK (L.npal)

static void clamp_cursor(void) {
    int x0 = 0, x1 = CB_GRID_W - 1, y0 = 0, y1 = CB_GRID_D - 1;
    if (M.st == S_PLACE) range(M.piece, M.rot, &x0, &x1, &y0, &y1);
    M.x = CLAMP(M.x, x0, x1);
    M.y = CLAMP(M.y, y0, y1);
}

/* into place mode: if the brick cannot go where the cursor is (the chassis' steering column, other bricks), the nearest spot
 * where it fits */
static void snap_free(void) {
    int p = M.piece, bx = M.x, by = M.y, best = 1 << 30;
    if (place_h(&M.g, p, M.x, M.y, M.rot) >= 0) return;
    int x0, x1, y0, y1;
    range(p, M.rot, &x0, &x1, &y0, &y1);
    for (int x = x0; x <= x1; x++)
        for (int y = y0; y <= y1; y++) {
            int dd = (x - M.x) * (x - M.x) + (y - M.y) * (y - M.y);
            if (dd < best && place_h(&M.g, p, x, y, M.rot) >= 0) best = dd, bx = x, by = y;
        }
    M.x = bx, M.y = by;
}
/* place mode: one step in a direction jumps to the next spot (that way) where the brick fits - straight ahead first, then a
 * little to the side - so the ghost never gets stuck on a red spot (round 76: the front of the chassis has a row without studs,
 * and the parrot "could not go to the front") */
static void step_fit(int dx, int dy) {
    int x0, x1, y0, y1;
    range(M.piece, M.rot, &x0, &x1, &y0, &y1);
    for (int k = 1; k < CB_GRID_W; k++) {
        int px = M.x + dx * k, py = M.y + dy * k;
        if (px < x0 || py < y0 || px > x1 || py > y1) break; /* (off the grid that way) */
        for (int o = 0; o <= 2 * CB_GRID_W; o++) {
            int off = o & 1 ? (o + 1) / 2 : -(o / 2), x = px + (dx ? 0 : off), y = py + (dy ? 0 : off);
            if (x < x0 || y < y0 || x > x1 || y > y1) continue;
            if (place_h(&M.g, M.piece, x, y, M.rot) >= 0) { M.x = x, M.y = y; return; }
        }
    }
    /* 22-12: nowhere it fits that way - still one step (red), so the cursor is never stuck (a car built full: it could not move at all) */
    int x = M.x + dx, y = M.y + dy;
    if (x >= x0 && y >= y0 && x <= x1 && y <= y1) M.x = x, M.y = y, M.ev = 3;
    else M.ev = 2, M.flash = 0.25f; /* (the edge of the grid) */
}

/* SLET: the brick on top at the cursor (-1: none / the chassis) */
static int del_target(void) { return M.x >= 0 && M.x < CB_GRID_W && M.y >= 0 && M.y < CB_GRID_D ? M.g.c[M.x][M.y].owner : -1; }

int carbuild_update(const Input *in, f32 dt) {
    if (!M.open) return 0;
    M.spin += dt;
    M.flash = MAX(0.0f, M.flash - dt);
    int still = M.st == S_PLACE || M.st == S_DEL;
    M.view += ((still ? 0.0f : 0.6f * sinf(M.spin * 0.5f)) - M.view) * MIN(1.0f, dt * 4.0f); /* (still while placing: the arrows match) */
    int up = (in->pressed & BTN_UP) || (in->ly > 0.5f && M.last_ly <= 0.5f);
    int down = (in->pressed & BTN_DOWN) || (in->ly < -0.5f && M.last_ly >= -0.5f);
    int left = (in->pressed & BTN_LEFT) || (in->lx < -0.5f && M.last_lx >= -0.5f);
    int right = (in->pressed & BTN_RIGHT) || (in->lx > 0.5f && M.last_lx <= 0.5f);
    if (fabsf(in->lx) > 0.5f || fabsf(in->ly) > 0.5f || (in->held & (BTN_LEFT | BTN_RIGHT | BTN_UP | BTN_DOWN))) { /* held: repeats */
        M.rep_t += dt;
        if (M.rep_t > 0.4f) {
            M.rep_t -= 0.14f;
            if (in->lx < -0.5f || (in->held & BTN_LEFT)) left = 1;
            else if (in->lx > 0.5f || (in->held & BTN_RIGHT)) right = 1;
            else if (in->ly > 0.5f || (in->held & BTN_UP)) up = 1;
            else down = 1;
        }
    } else M.rep_t = 0;
    M.last_lx = in->lx, M.last_ly = in->ly;
    int ok = (in->pressed & (BTN_X | BTN_A)) != 0, back = (in->pressed & BTN_Y) || (plat_ctrl() == CTRL_GC && (in->pressed & BTN_B));
    int res = 0;
    switch (M.st) {
    case S_CHAS: /* 21-12: the chassis - the big car turns, left/right another one (no new memory: the preview) */
        if (left || right) {
            M.d.chas = (u8)((M.d.chas + (right ? 1 : L.nchs - 1)) % L.nchs);
            settle(&M.d, &M.g);
            M.dirty = 1, M.ev = 3;
        }
        if (ok) M.st = carvis_nwheels() > 1 ? S_WHEEL : S_CAR, M.ev = 1, M.wh_t = 0;
        if (back) {
            if (M.d.n == 0) { carbuild_close(); return 2; }
            M.st = S_CAR, M.ev = 3;
        }
        break;
    case S_WHEEL: /* 22-12: the wheels - left/right another set (only drawn: nothing to build) */
        if (left || right) M.d.wheel = (u8)((M.d.wheel + (right ? 1 : carvis_nwheels() - 1)) % carvis_nwheels()), M.ev = 3, M.wh_t = 0;
        if (ok) M.st = S_CAR, M.ev = 1;
        if (back) M.st = S_CHAS, M.ev = 3;
        break;
    case S_CAR:
        if (left) M.bar = (M.bar + NBAR - 1) % NBAR, M.ev = 3;
        if (right) M.bar = (M.bar + 1) % NBAR, M.ev = 3;
        if (ok) {
            if (M.bar == BAR_PICK) M.st = S_PICK, M.ev = 3;
            else if (M.bar == BAR_DEL) {
                if (!M.d.n) M.ev = 2, M.flash = 0.4f; /* (no bricks to take off) */
                else {
                    M.st = S_DEL, M.view = 0, M.ev = 3;
                    const CbBrick *lb = &M.d.b[M.d.n - 1]; /* (the cursor starts on the last brick put on) */
                    int w, d;
                    dims(lb->piece, lb->rot, &w, &d);
                    M.x = lb->x + (w - 1) / 2, M.y = lb->y + (d - 1) / 2;
                    clamp_cursor();
                }
            }
            else if (M.bar == BAR_BUY) res = 1;
            else if (M.d.n == 0) { carbuild_close(); return 2; } /* (nothing built: nothing to lose) */
            else M.st = S_ASK1, M.ask = 0, M.ev = 4;
        }
        if (back) {
            if (M.d.n == 0) { carbuild_close(); return 2; }
            M.st = S_ASK1, M.ask = 0, M.ev = 4;
        }
        break;
    case S_PICK: {
        int n = npick();
        if (left) M.pick = (M.pick + n - 1) % n, M.ev = 3;
        if (right) M.pick = (M.pick + 1) % n, M.ev = 3;
        if (up) M.pick = M.pick >= PICK_COLS ? M.pick - PICK_COLS : M.pick, M.ev = 3;
        if (down) M.pick = MIN(n - 1, M.pick + PICK_COLS), M.ev = 3;
        if (ok) {
            if (M.pick == PICK_BACK) M.st = S_CAR;
            else M.st = S_COLOR, M.piece = L.pal[M.pick];
            M.ev = 3;
        }
        if (back) M.st = S_CAR, M.ev = 3;
        break;
    }
    case S_COLOR: /* the colours in a row, the last one a cross (back to the bricks) */
        if (left) M.col = (M.col + L.ncol) % (L.ncol + 1), M.ev = 3;
        if (right) M.col = (M.col + 1) % (L.ncol + 1), M.ev = 3;
        if (ok) {
            if (M.col >= L.ncol) M.col = 0, M.st = S_PICK;
            else M.st = S_PLACE, M.rot = 0, M.view = 0, clamp_cursor(), snap_free();
            M.ev = 3;
        }
        if (back) M.st = S_PICK, M.col %= L.ncol, M.ev = 3;
        break;
    case S_PLACE: {
        int p = M.piece;
        if (left) step_fit(-1, 0);
        if (right) step_fit(1, 0);
        if (up) step_fit(0, 1); /* (away from the camera: the car's left side) */
        if (down) step_fit(0, -1);
        if ((in->pressed & BTN_R) || ((in->pressed & BTN_TAUNT) && !(in->pressed & BTN_Y))) M.rot /* (22-12: the 3DS's Y is both TAUNT and
                                     * Y - it turned the brick AND left: turn there is {R}) */ = (M.rot + 1) & 3, clamp_cursor(), snap_free();
        clamp_cursor();
        if (ok) {
            int h = place_h(&M.g, p, M.x, M.y, M.rot);
            if (h >= 0 && M.d.n < CB_MAX_BRICKS) {
                M.d.b[M.d.n] = (CbBrick){(u8)p, (u8)M.col, (s8)M.x, (s8)M.y, (u8)M.rot, (u8)h};
                stamp(&M.g, p, M.x, M.y, M.rot, h, M.d.n);
                M.d.n++;
                M.dirty = 1, M.ev = 1;
            } else M.ev = 2, M.flash = 0.4f;
        }
        if (back) M.st = S_CAR, M.bar = BAR_DEL, M.ev = 3;
        break;
    }
    case S_DEL:
        if (left) M.x--;
        if (right) M.x++;
        if (up) M.y++;
        if (down) M.y--;
        clamp_cursor();
        if (ok) {
            int k = del_target();
            if (k >= 0 && k < M.d.n) {
                memmove(&M.d.b[k], &M.d.b[k + 1], sizeof M.d.b[0] * (size_t)(M.d.n - k - 1));
                M.d.n--;
                M.dirty = 1, M.ev = -1;
            } else M.ev = 2, M.flash = 0.4f;
        }
        if (back) M.st = S_CAR, M.bar = BAR_PICK, M.ev = 3;
        break;
    case S_ASK1:
    case S_ASK2: /* 0 = stay (always where the cursor starts), 1 = leave */
        if (left || right) M.ask ^= 1, M.ev = 3;
        if (back) M.st = S_CAR, M.ev = 3;
        else if (ok) {
            if (!M.ask) M.st = S_CAR, M.ev = 3;
            else if (M.st == S_ASK1) M.st = S_ASK2, M.ask = 0, M.ev = 4;
            else { M.draft = 0; carbuild_close(); return 2; }
        }
        break;
    }
    {
        static int last = -1;
        if (M.st != last && plat_getenv("BRW_LOGCB")) LOG("cb state %d (bar %d, pick %d, colour %d, ask %d, bricks %d)", M.st, M.bar, M.pick, M.col, M.ask, M.d.n);
        last = M.st;
    }
    if (M.dirty) { /* the preview car built again (here, not mid-drawing) */
        settle(&M.d, &M.g);
        if (M.car) r_model_release(M.car);
        r_gpu_wait(); /* (19-12 (3): the 3DS GPU may still be drawing the old model from this arena) */
        arena_reset_to(&M.pa, 0);
        M.car = build_car(&M.pa, &M.d, "builder preview");
        if (plat_getenv("BRW_LOGCHAS")) { /* test: every chassis' size, and the save text round trip */
            for (int c = 0; c < L.nchs; c++) {
                CbDesign t = M.d, u;
                t.chas = (u8)c;
                char hx[700];
                carbuild_encode(&t, hx, (int)sizeof hx);
                carbuild_decode(hx, &u);
                LOG("chassis %d %.12s: %d tris, save '%.12s' -> %d", c, L.pc[L.chs[c]].name, (int)L.pc[L.chs[c]].tcount, hx, u.chas);
            }
        }
        M.dirty = 0, M.gkey = -1;
    }
    int gp = -1, gcol = 0, grot = 0, fits = 1;
    if (M.st == S_PLACE) gp = M.piece, gcol = M.col, grot = M.rot, fits = place_h(&M.g, gp, M.x, M.y, M.rot) >= 0 && M.d.n < CB_MAX_BRICKS;
    else if (M.st == S_DEL && del_target() >= 0) { const CbBrick *b = &M.d.b[del_target()]; gp = b->piece, gcol = b->col, grot = b->rot, fits = 0; }
    if (gp >= 0) { /* the ghost brick (see-through; red when it doesn't fit / is about to go) */
        int key = ((gp * 16 + gcol) * 4 + grot) * 2 + fits;
        if (key != M.gkey) {
            if (M.ghost) r_model_release(M.ghost);
            r_gpu_wait(); /* (19-12 (3): the 3DS GPU may still be drawing the old model from this arena) */
            arena_reset_to(&M.ga, 0);
            MeshBuilder mb;
            M.ghost = NULL;
            if (mb_begin(&mb, &M.ga, 16.0f)) {
                mb.alpha_rgb = 1;
                emit_piece(&mb, gp, gcol, 0, 0, grot, 0, v3(0, 0, 0), 150, fits ? 0 : 0xff3030);
                M.ghost = mb_finish(&mb, "builder ghost");
            }
            M.gkey = key;
        }
    }
    thumbs_prepare();
    return res;
}

/* 14-12: the little bricks are made ONLY in carbuild_update (between frames). They used to be made while drawing, and when the
   cache was full it was emptied mid-frame: the Wii/3DS GPU still had to read the bricks drawn earlier in that frame from the
   arena that was just overwritten -> the Wii froze the second time the brick screen was opened. Drawing only looks them up. */
static Model *thumb(int p, int c) {
    for (int i = 0; i < M.nth; i++) if (M.th[i].p == p && M.th[i].c == c) return M.th[i].m;
    return NULL;
}
static Model *thumb_make(int p, int c) {
    Model *m = thumb(p, c);
    if (m || M.nth >= NTHUMB) return m;
    MeshBuilder mb;
    if (!mb_begin(&mb, &M.ta, 16.0f)) return NULL;
    emit_piece(&mb, p, c, 0, 0, 0, 0, v3(0, 0, 0), 255, 0);
    m = mb_finish(&mb, "builder brick");
    if (m) M.th[M.nth].p = p, M.th[M.nth].c = c, M.th[M.nth].m = m, M.nth++;
    return m;
}
static int pick_first_row(void);
static void thumbs_prepare(void) { /* the bricks the next frame will draw */
    int want[PICK_COLS * PICK_ROWS][2], n = 0, c = M.col % L.ncol;
    if (M.st == S_PICK) {
        int f0 = pick_first_row() * PICK_COLS;
        for (int k = 0; k < PICK_COLS * PICK_ROWS && f0 + k < L.npal; k++) want[n][0] = L.pal[f0 + k], want[n][1] = c, n++;
    } else if (M.st == S_COLOR) want[n][0] = M.piece, want[n][1] = c, n++;
    int miss = 0;
    for (int i = 0; i < n; i++) miss += !thumb(want[i][0], want[i][1]);
    if (!miss) return;
    if (M.nth + miss > NTHUMB) release_thumbs(); /* (safe here: the last frame is finished) */
    for (int pass = 0; pass < 2; pass++) {
        int bad = 0;
        for (int i = 0; i < n; i++) bad |= !thumb_make(want[i][0], want[i][1]);
        if (!bad) return;
        release_thumbs(); /* (the arena was full: start it again with only these) */
    }
}

/* screen positions (NDC, y up), the same for the 3D bricks and the HUD's frames */
static int pick_first_row(void) {
    int rows = (npick() + PICK_COLS - 1) / PICK_COLS;
    return CLAMP(M.pick / PICK_COLS - 1, 0, MAX(0, rows - PICK_ROWS));
}
static void pick_cell(int k, f32 *x, f32 *y) { /* k = 0 .. PICK_COLS*PICK_ROWS-1 on the page */
    *x = -0.72f + (k % PICK_COLS) * (1.44f / (PICK_COLS - 1));
    *y = 0.40f - (k / PICK_COLS) * 0.40f;
}
#define CAR_TOP 0.80f /* ... and its top stays under this (further off, if it has to be) */
#define BODY_UP 2.4f
#define BIG_NY 0.18f /* the colour screen's big brick */

static void draw_brick_at(Model *tm, int p, Vec3 eye, Vec3 fw, Vec3 R, Vec3 U, f32 th, f32 aspect, f32 nx, f32 ny, f32 size, f32 a) {
    f32 D = 9.0f, w = L.pc[p].w, d = L.pc[p].d, hh = (tm->h->bmax[1] - tm->h->bmin[1]);
    f32 s = size / MAX(MAX(w, d), MAX(hh, 1.0f)), ca = cosf(a) * s, sa = sinf(a) * s;
    Vec3 c = v3_add(eye, v3_add(v3_scale(fw, D), v3_add(v3_scale(R, nx * D * th * aspect), v3_scale(U, ny * D * th))));
    f32 t = 0.4f, ct = cosf(t), st = sinf(t);
    Vec3 Y = v3_sub(v3_scale(U, ct), v3_scale(fw, st)), Zb = v3_scale(v3_add(v3_scale(fw, ct), v3_scale(U, st)), -1.0f);
    Vec3 X = v3_add(v3_scale(R, ca), v3_scale(Zb, sa)), Z = v3_sub(v3_scale(Zb, ca), v3_scale(R, sa));
    Y = v3_scale(Y, s);
    Vec3 mid = v3(w * 0.5f, (tm->h->bmin[1] + tm->h->bmax[1]) * 0.5f, -d * 0.5f); /* (LR's brick spans x 0..w, z -d..0) */
    Vec3 o = v3_sub(c, v3_add(v3_add(v3_scale(X, mid.x), v3_scale(Y, mid.y)), v3_scale(Z, mid.z)));
    Mat4 m = {{X.x, X.y, X.z, 0, Y.x, Y.y, Y.z, 0, Z.x, Z.y, Z.z, 0, o.x, o.y, o.z, 1}};
    r_draw_model(tm, &m);
}

void carbuild_draw3d(Vec3 eye, Vec3 fwd, f32 fovy, f32 aspect, f32 dt) {
    if (!M.open) return;
    const CarVis *cr = carvis_get(carvis_find(carvis_custom_base())), *drv = carvis_get(carvis_find("cr"));
    static CarVis pv; /* 22-12: the standard car with the chosen wheels (the body sits higher on bigger ones) */
    if (cr) pv = *cr, carvis_wheels_onto(&pv, M.d.wheel), cr = &pv;
    Vec3 fw = v3_norm(fwd), R = v3_norm(v3_cross(fw, v3(0, 1, 0))), U = v3_cross(R, fw);
    f32 th = tanf(fovy * 0.5f);
    r_fog(0);
    r_depth_near(1);
    { /* a dark see-through backdrop over the whole screen - the world stays faintly visible */
        static Model *bd;
        if (!bd && L.main) {
            MeshBuilder mb;
            if (mb_begin(&mb, L.main, 1.0f)) {
                mb.alpha_rgb = 1;
                mb_quad(&mb, v3(-0.5f, -0.5f, 0), v3(-0.5f, 0.5f, 0), v3(0.5f, 0.5f, 0), v3(0.5f, -0.5f, 0), 0xD0101820, 1.0f);
                bd = mb_finish(&mb, "builder backdrop");
            }
        }
        if (bd) {
            f32 D = 30.0f;
            Vec3 c = v3_add(eye, v3_scale(fw, D));
            Vec3 X = v3_scale(R, 2.04f * D * th * aspect), Y = v3_scale(U, 2.04f * D * th);
            Mat4 m = {{X.x, X.y, X.z, 0, Y.x, Y.y, Y.z, 0, fw.x, fw.y, fw.z, 0, c.x, c.y, c.z, 1}};
            r_draw_model(bd, &m);
        }
    }
    if (M.st == S_PICK) { /* every brick in a grid, turning (the chosen one faster and bigger) */
        int f0 = pick_first_row() * PICK_COLS;
        for (int k = 0; k < PICK_COLS * PICK_ROWS && f0 + k < L.npal; k++) {
            int it = f0 + k, p = L.pal[it];
            Model *tm = thumb(p, M.col % L.ncol);
            if (!tm) continue;
            f32 nx, ny;
            pick_cell(k, &nx, &ny);
            draw_brick_at(tm, p, eye, fw, R, U, th, aspect, nx, ny + 0.02f, it == M.pick ? 1.55f : 1.2f, M.spin * (it == M.pick ? 1.2f : 0.4f) + k);
        }
    } else if (M.st == S_COLOR) { /* the chosen brick big in the chosen colour */
        Model *tm = thumb(M.piece, M.col % L.ncol);
        if (tm) draw_brick_at(tm, M.piece, eye, fw, R, U, th, aspect, 0, BIG_NY, 3.6f, M.spin * 0.8f);
    } else { /* the car in the middle: seen from above at a slant, its front to the right; turning to and fro */
        M.wh_t += dt;
        int bar = M.st == S_CAR || M.st == S_ASK1 || M.st == S_ASK2;
        M.ny += ((bar ? CAR_NY_BAR : CAR_NY) - M.ny) * MIN(1.0f, dt * 6.0f);
        M.up += ((M.st == S_WHEEL ? 1.0f : 0.0f) - M.up) * MIN(1.0f, dt * 9.0f);
        f32 t = 0.78f - 0.40f * M.up; /* (the wheels: seen more from the side) */
        int hi = 13; /* (the driver) */
        for (int x = 0; x < CB_GRID_W; x++) for (int y = 0; y < CB_GRID_D; y++) hi = MAX(hi, (int)M.g.c[x][y].h);
        f32 H = (f32)(hi + (M.st == S_PLACE ? 5 : 1)) * PLATE + 2.2f + BODY_UP * M.up, want = MAX(15.0f, H * (cosf(t) + CAR_TOP * th * sinf(t)) / (th * (CAR_TOP - M.ny)));
        M.dist = M.dist <= 0 ? want : M.dist + (want - M.dist) * MIN(1.0f, dt * 6.0f);
        f32 D = M.dist, ct = cosf(t), st = sinf(t), cy = cosf(M.view), sy = sinf(M.view);
        Vec3 c = v3_add(eye, v3_add(v3_scale(fw, D), v3_scale(U, M.ny * D * th)));
        Vec3 Y = v3_sub(v3_scale(U, ct), v3_scale(fw, st)), Zb = v3_scale(v3_add(v3_scale(fw, ct), v3_scale(U, st)), -1.0f);
        Vec3 X = v3_add(v3_scale(R, cy), v3_scale(Zb, sy)), Z = v3_sub(v3_scale(Zb, cy), v3_scale(R, sy));
        Vec3 o = c;
        Mat4 m = {{X.x, X.y, X.z, 0, Y.x, Y.y, Y.z, 0, Z.x, Z.y, Z.z, 0, o.x, o.y, o.z, 1}};
        if (cr && M.car && M.up > 0.02f) { /* the wheels are being picked: the body lifted off them, the wheels turning, new ones pop up big */
            f32 pop = M.wh_t < 0.14f ? 0.3f + 1.15f * M.wh_t / 0.14f : 1.0f + 0.45f * MAX(0.0f, 1.0f - (M.wh_t - 0.14f) / 0.22f);
            f32 k = 1.0f + (pop * (1.06f + 0.06f * sinf(M.spin * 5.0f)) - 1.0f) * M.up;
            carvis_draw_wheels(cr, &m, -M.spin * 3.0f, k);
            pv.wheels = NULL, pv.wheel_skel = NULL;
            Mat4 lf = m4_translate(v3(0, (BODY_UP + 0.12f * sinf(M.spin * 2.5f)) * M.up, 0)), bm = m4_mul(&m, &lf);
            carvis_draw_ex(cr, M.car, drv, NULL, &bm);
        } else if (cr && M.car) carvis_draw_ex(cr, M.car, drv, NULL, &m);
        if (cr && M.st == S_DEL) { /* SLET: where the cursor is - a red square on top and a red point hanging over it */
            static Model *cur;
            if (!cur && L.main) {
                MeshBuilder mb;
                if (mb_begin(&mb, L.main, 4.0f)) {
                    mb.alpha_rgb = 1;
                    u32 c = 0xC0FF2020;
                    mb_quad(&mb, v3(0, 0, 0), v3(0, 0, -1), v3(1, 0, -1), v3(1, 0, 0), c, 1.0f);
                    Vec3 tip = v3(0.5f, 0.35f, -0.5f), q[4] = {v3(0.15f, 2.2f, -0.15f), v3(0.85f, 2.2f, -0.15f), v3(0.85f, 2.2f, -0.85f), v3(0.15f, 2.2f, -0.85f)};
                    for (int i = 0; i < 4; i++) mb_quad(&mb, tip, q[i], q[(i + 1) & 3], tip, 0xFFFF3030, i & 1 ? 0.75f : 1.0f);
                    cur = mb_finish(&mb, "builder cursor");
                }
            }
            if (cur) {
                Mat4 bm = carvis_body_xf(cr, &m), at = m4_translate(v3(M.x + CAR_OX, M.g.c[M.x][M.y].h * PLATE + CAR_OY + 0.04f, -M.y + CAR_OZ)), gm = m4_mul(&bm, &at);
                r_draw_model(cur, &gm);
            }
        }
        if (cr && M.ghost && (M.st == S_PLACE || (M.st == S_DEL && del_target() >= 0))) {
            Mat4 bm = carvis_body_xf(cr, &m), at;
            if (M.st == S_PLACE) {
                int p = M.piece, h = place_h(&M.g, p, M.x, M.y, M.rot);
                if (h < 0) h = top_under(&M.g, p, M.x, M.y, M.rot);
                if (plat_getenv("BRW_LOGCB")) LOG("cb ghost: %.8s %dx%d at %d,%d rot %d h %d (fits %d) bricks %d", L.pc[p].name, L.pc[p].w, L.pc[p].d, M.x, M.y, M.rot, h,
                                                 place_h(&M.g, p, M.x, M.y, M.rot), M.d.n);
                at = m4_translate(v3(M.x + CAR_OX, h * PLATE + CAR_OY + 0.02f, -M.y + CAR_OZ));
            } else { /* SLET: the brick itself in red, a little bigger (no flicker against the real one), pulsing */
                const CbBrick *b = &M.d.b[del_target()];
                f32 k = 1.06f + 0.03f * sinf(M.spin * 10.0f);
                const f32 *b0 = M.ghost->h->bmin, *b1 = M.ghost->h->bmax; /* (scaled about its own middle) */
                Vec3 mid = v3((b0[0] + b1[0]) * 0.5f, (b0[1] + b1[1]) * 0.5f, (b0[2] + b1[2]) * 0.5f);
                Mat4 sc = {{k, 0, 0, 0, 0, k, 0, 0, 0, 0, k, 0, mid.x * (1 - k), mid.y * (1 - k), mid.z * (1 - k), 1}};
                Mat4 tr = m4_translate(v3(b->x + CAR_OX, b->h * PLATE + CAR_OY, -b->y + CAR_OZ));
                at = m4_mul(&tr, &sc);
            }
            if (M.flash <= 0 || ((int)(M.flash * 20) & 1)) {
                Mat4 gm = m4_mul(&bm, &at);
                r_draw_model(M.ghost, &gm);
            }
        }
    }
    r_depth_near(0);
    r_fog(1);
}

/* a big tile: a picture (or two) over a word; on = the cursor is on it */
static void tile(f32 x, f32 y, f32 w, f32 h, const char *ic1, const char *ic2, const char *word, u32 bg, u32 tc, int on, f32 sc) {
    r_quad2d(x, y, w, h, 0, 0, 0, 0, 0, on ? (bg | 0xff) : ((bg & 0xffffff00) | 0xa0));
    f32 px = MIN(h * 0.55f, w * (ic2 ? 0.42f : 0.8f)) / 10.0f;
    int n = ic2 ? 2 : 1;
    f32 iw = px * 10 * n + (n - 1) * px * 2, ix = x + (w - iw) * 0.5f, iy = y + h * 0.1f;
    icon_draw(icon_of(ic1), ix, iy, px);
    if (ic2) icon_draw(icon_of(ic2), ix + px * 12, iy, px);
    if (word) {
        f32 s = ui_fit_text(word, w - 6 * sc, sc * (on ? 1.3f : 1.1f));
        icon_text_draw(word, x + (w - icon_text_width(word, s)) * 0.5f, y + h - 12 * s, s, tc);
    }
    ui_frame2d(x, y, w, h, (on ? 3.0f : 1.0f) * sc, on ? 0xF2CD37ff : 0xffffff50);
}
/* the key line at the bottom: each key with a picture of what it does */
static void keys_line(int sw, int sh, f32 sc, const char *fmt) {
    char t[200];
    key_text(t, sizeof t, fmt);
    f32 bh = 18 * sc;
    r_quad2d(0, sh - bh, (f32)sw, bh, 0, 0, 0, 0, 0, 0x000000d0);
    f32 s = ui_fit_text(t, sw - 12 * sc, sc * 1.15f);
    icon_text_draw(t, (sw - icon_text_width(t, s)) * 0.5f, sh - bh + 6 * sc, s, 0xffffffff);
}

void carbuild_hud(int sw, int sh, f32 sc, int gold) {
    if (!M.open) return;
    char t[128];
    int narrow = sw < 640;
    /* top: bricks used + gold (no words needed) */
    r_quad2d(0, 0, (f32)sw, 20 * sc, 0, 0, 0, 0, 0, 0x101010c0);
    const char *ti = M.st == S_CHAS ? "[CAR] PICK A CHASSIS" : M.st == S_WHEEL ? "[WHEEL] PICK THE WHEELS" : M.st == S_PICK ? "[BRICK] PICK A BRICK" : M.st == S_COLOR ? "[BRICK] PICK A COLOUR" : M.st == S_PLACE ? "[BRICK] PUT THE BRICK ON THE CAR"
                   : M.st == S_DEL ? "[TRASH] TAKE A BRICK OFF" : "[CAR][BRICK] BUILD YOUR CAR";
    icon_text_draw(ti, 8 * sc, 6 * sc, ui_fit_text(ti, sw * 0.55f, sc * 1.2f), 0xF2CD37ff);
    snprintf(t, sizeof t, "[BRICK] %d   [GOLD] %d", M.d.n, gold);
    icon_text_draw(t, sw - icon_text_width(t, sc * 1.2f) - 8 * sc, 6 * sc, sc * 1.2f, 0xffffffff);
    f32 kb = 18 * sc; /* (the key line's height) */
    if (M.st == S_PICK) {
        int f0 = pick_first_row() * PICK_COLS;
        f32 cw = sw * 0.17f, ch = sh * 0.2f * 0.92f;
        for (int k = 0; k < PICK_COLS * PICK_ROWS && f0 + k < npick(); k++) {
            int it = f0 + k, on = it == M.pick;
            f32 nx, ny;
            pick_cell(k, &nx, &ny);
            f32 cx = (nx + 1) * 0.5f * sw, cy = (1 - ny) * 0.5f * sh, x = cx - cw * 0.5f, y = cy - ch * 0.5f;
            if (it == PICK_BACK) tile(x, y, cw, ch, "BACK", NULL, "BACK", 0x2c4a6cff, 0xffffffff, on, sc);
            else {
                if (on) r_quad2d(x, y, cw, ch, 0, 0, 0, 0, 0, 0x30406060);
                ui_frame2d(x, y, cw, ch, (on ? 3.0f : 1.0f) * sc, on ? 0xF2CD37ff : 0xffffff40);
            }
        }
        int rows = (npick() + PICK_COLS - 1) / PICK_COLS, r0 = pick_first_row();
        if (r0 > 0) icon_text_draw("[UP]", sw * 0.5f - 6 * sc, sh * 0.5f * (1 - 0.40f) - ch * 0.5f - 15 * sc, sc * 1.3f, 0xffffffd0);
        if (r0 + PICK_ROWS < rows) icon_text_draw("[DOWN]", sw * 0.5f - 6 * sc, sh * 0.5f * (1 + 0.40f) + ch * 0.5f + 4 * sc, sc * 1.3f, 0xffffffd0);
        keys_line(sw, sh, sc, narrow ? "{MOVE} [LEFT][RIGHT][UP][DOWN] MOVE   {X} [OK] PICK   {Y} [BACK] BACK"
                                     : "{MOVE} [LEFT][RIGHT][UP][DOWN] MOVE    {X} [OK] PICK THE BRICK    {Y} [BACK] BACK");
        return;
    }
    if (M.st == S_COLOR) { /* the colours as big squares in a row, a red cross at the end */
        int n = L.ncol + 1;
        f32 sq = MIN(sw * 0.8f / n, sh * 0.16f), gap = sq * 0.18f, x0 = (sw - n * sq - (n - 1) * gap) * 0.5f, y0 = sh * 0.70f;
        for (int i = 0; i < n; i++) {
            f32 x = x0 + i * (sq + gap);
            int on = i == M.col;
            if (on) r_quad2d(x - 4 * sc, y0 - 4 * sc, sq + 8 * sc, sq + 8 * sc, 0, 0, 0, 0, 0, 0xF2CD37ff);
            if (i < L.ncol) r_quad2d(x, y0, sq, sq, 0, 0, 0, 0, 0, col_rgb(i) << 8 | 0xff);
            else {
                r_quad2d(x, y0, sq, sq, 0, 0, 0, 0, 0, 0x2c4a6cff);
                icon_draw(icon_of("BACK"), x + sq * 0.1f, y0 + sq * 0.1f, sq * 0.08f);
            }
        }
        keys_line(sw, sh, sc, narrow ? "{MOVE} [LEFT][RIGHT] COLOUR   {X} [OK] PICK   {Y} [BACK] BACK"
                                     : "{MOVE} [LEFT][RIGHT] CHANGE COLOUR    {X} [OK] PICK THE COLOUR    {Y} [BACK] BACK");
        return;
    }
    if (M.st == S_CHAS) { /* big arrows each side, the number of the chassis */
        f32 px = sh * 0.012f, iy = sh * 0.45f;
        icon_draw(icon_of("LEFT"), sw * 0.06f, iy, px);
        icon_draw(icon_of("RIGHT"), sw * 0.94f - px * 10, iy, px);
        snprintf(t, sizeof t, "%d / %d", M.d.chas + 1, L.nchs);
        icon_text_draw(t, (sw - icon_text_width(t, sc * 1.6f)) * 0.5f, sh - kb - 26 * sc, sc * 1.6f, 0xffffffff);
        keys_line(sw, sh, sc, narrow ? "{MOVE} [LEFT][RIGHT] CHASSIS   {X} [OK] PICK" : "{MOVE} [LEFT][RIGHT] CHANGE CHASSIS    {X} [OK] PICK THE CHASSIS");
        return;
    }
    if (M.st == S_WHEEL) { /* 22-12: like the chassis */
        f32 px = sh * 0.012f, iy = sh * 0.45f;
        icon_draw(icon_of("LEFT"), sw * 0.06f, iy, px);
        icon_draw(icon_of("RIGHT"), sw * 0.94f - px * 10, iy, px);
        snprintf(t, sizeof t, "[WHEEL] %d / %d", M.d.wheel + 1, carvis_nwheels());
        icon_text_draw(t, (sw - icon_text_width(t, sc * 1.6f)) * 0.5f, sh - kb - 26 * sc, sc * 1.6f, 0xffffffff);
        keys_line(sw, sh, sc, narrow ? "{MOVE} [LEFT][RIGHT] WHEELS   {X} [OK] PICK   {Y} [BACK] BACK" : "{MOVE} [LEFT][RIGHT] CHANGE WHEELS    {X} [OK] PICK THE WHEELS    {Y} [BACK] BACK");
        return;
    }
    if (M.st == S_PLACE) {
        keys_line(sw, sh, sc, narrow ? "{MOVE} [LEFT][RIGHT][UP][DOWN]  {X} [OK][BRICK] PUT ON  {TURN} [TURN]  {Y} [OK] DONE"
                                     : "{MOVE} [LEFT][RIGHT][UP][DOWN] MOVE    {X} [OK][BRICK] PUT ON    {TURN} [TURN] TURN    {Y} [OK] DONE");
        return;
    }
    if (M.st == S_DEL) {
        keys_line(sw, sh, sc, narrow ? "{MOVE} [LEFT][RIGHT][UP][DOWN]  {X} [TRASH] TAKE OFF  {Y} [OK] DONE"
                                     : "{MOVE} [LEFT][RIGHT][UP][DOWN] MOVE    {X} [TRASH] TAKE THE BRICK OFF    {Y} [OK] DONE");
        return;
    }
    /* the car screen: the bar along the bottom */
    {
        f32 tw = MIN(sw * 0.22f, 180 * sc), th = MIN(sh * 0.2f, 70 * sc), gap = sw * 0.02f, x0 = (sw - NBAR * tw - (NBAR - 1) * gap) * 0.5f, y0 = sh - kb - th - 8 * sc;
        static const char *k_word[NBAR] = {"PICK BRICK", "DELETE BRICK", "BUY", "CANCEL"};
        for (int i = 0; i < NBAR; i++) {
            f32 x = x0 + i * (tw + gap);
            int on = i == M.bar && M.st == S_CAR;
            if (i == BAR_PICK) tile(x, y0, tw, th, "BRICK", NULL, k_word[i], 0x1c3c70ff, 0xffffffff, on, sc);
            else if (i == BAR_DEL) tile(x, y0, tw, th, "BRICK", "TRASH", k_word[i], 0x603010ff, M.d.n ? 0xffffffff : 0x909090ff, on, sc);
            else if (i == BAR_BUY) {
                snprintf(t, sizeof t, T("BUY %d [GOLD]"), CB_PRICE);
                tile(x, y0, tw, th, "GOLD", "CAR", t, 0x205020ff, gold >= CB_PRICE ? 0xffffffff : 0xff8080ff, on, sc);
            } else tile(x, y0, tw, th, "X", NULL, k_word[i], 0x701818ff, 0xffffffff, on, sc);
        }
        keys_line(sw, sh, sc, narrow ? "{MOVE} [LEFT][RIGHT] MOVE   {X} [OK] PICK" : "{MOVE} [LEFT][RIGHT] MOVE    {X} [OK] PICK");
    }
    if (M.st == S_ASK1 || M.st == S_ASK2) { /* the warning: dark over everything, a red box full of warning signs */
        r_quad2d(0, 0, (f32)sw, (f32)sh, 0, 0, 0, 0, 0, 0x000000b0);
        f32 bw = MIN(sw * 0.86f, 520 * sc), bh = MIN(sh * 0.74f, 260 * sc), bx = (sw - bw) * 0.5f, by = (sh - bh) * 0.42f;
        int blink = ((int)(M.spin * 3.0f)) & 1;
        r_quad2d(bx, by, bw, bh, 0, 0, 0, 0, 0, M.st == S_ASK2 ? 0x801010f0 : 0x5a1010f0);
        ui_frame2d(bx, by, bw, bh, 4 * sc, blink ? 0xF2CD37ff : 0xd02020ff);
        f32 px = bh * 0.11f / 10.0f; /* warning signs all round the edge */
        int nw = (int)(bw / (px * 14));
        for (int i = 0; i < nw; i++) {
            f32 x = bx + (bw - nw * px * 14) * 0.5f + i * px * 14 + px * 2;
            icon_draw(icon_of("WARN"), x, by + px * 3, px);
            icon_draw(icon_of("WARN"), x, by + bh - px * 13, px);
        }
        f32 bp = bh * 0.2f / 10.0f, mid = by + bh * 0.2f; /* the car with a big cross and warning signs either side */
        icon_draw(icon_of("WARN"), sw * 0.5f - bp * 27, mid, bp);
        icon_draw(icon_of("CAR"), sw * 0.5f - bp * 5, mid, bp);
        if (blink || M.st == S_ASK2) icon_draw(icon_of("X"), sw * 0.5f - bp * 5, mid, bp);
        icon_draw(icon_of("WARN"), sw * 0.5f + bp * 17, mid, bp);
        const char *q = M.st == S_ASK1 ? "DO YOU WANT TO LEAVE? THE CAR WILL BE GONE!" : "ARE YOU REALLY SURE? THE CAR WILL BE GONE!";
        f32 qs = ui_fit_text(q, bw - 20 * sc, sc * 1.6f);
        icon_text_draw(q, sw * 0.5f - icon_text_width(q, qs) * 0.5f, mid + bp * 11, qs, 0xffffffff);
        f32 btw = bw * 0.38f, bth = bh * 0.26f, byy = by + bh - bth - px * 16;
        tile(sw * 0.5f - btw - bw * 0.04f, byy, btw, bth, "OK", "CAR", "NO, STAY HERE", 0x206020ff, 0xffffffff, M.ask == 0, sc);
        tile(sw * 0.5f + bw * 0.04f, byy, btw, bth, "X", "WARN", "YES, LEAVE", 0x902020ff, 0xffffffff, M.ask == 1, sc);
    }
}

/* ---- the workshop's glass door (an up-and-over door: shut it is a wall, open it lies flat under the ceiling) ---- */
static Model *g_door;
void carbuild_door_draw(const World *w, f32 open) {
    if (w->gdoor_hw <= 0) return;
    f32 hw = w->gdoor_hw, H = w->gdoor_h;
    if (!g_door && L.main) {
        MeshBuilder mb;
        if (mb_begin(&mb, L.main, hw + 2.0f)) {
            mb.alpha_rgb = 1;
            const u32 fr = 0xFFF4F4F4, gl = 0x60A8D8F0, rd = 0xFFC91A09;
            const int NC = 4, NR = 4;
            const f32 b = 0.32f, t = 0.18f;
            for (int r = 0; r <= NR; r++) { /* rails */
                f32 y = -H + H * r / NR;
                mb_box(&mb, v3(-hw, y - b * 0.5f, -t), v3(hw, y + b * 0.5f, t), r == 1 ? rd : fr);
            }
            for (int c = 0; c <= NC; c++) { /* stiles */
                f32 x = -hw + 2 * hw * c / NC;
                mb_box(&mb, v3(x - b * 0.5f, -H, -t), v3(x + b * 0.5f, 0, t), fr);
            }
            for (int r = 0; r < NR; r++) /* the glass panes (both sides) */
                for (int c = 0; c < NC; c++) {
                    f32 x0 = -hw + 2 * hw * c / NC, x1 = -hw + 2 * hw * (c + 1) / NC, y0 = -H + H * r / NR, y1 = -H + H * (r + 1) / NR;
                    if (r == 0) { mb_quad(&mb, v3(x0, y0, 0), v3(x0, y1, 0), v3(x1, y1, 0), v3(x1, y0, 0), 0xFFD8D8D8, 1.0f);
                                  mb_quad(&mb, v3(x1, y0, 0), v3(x1, y1, 0), v3(x0, y1, 0), v3(x0, y0, 0), 0xFFD8D8D8, 0.8f); continue; } /* (a solid bottom panel) */
                    mb_quad(&mb, v3(x0, y0, 0), v3(x0, y1, 0), v3(x1, y1, 0), v3(x1, y0, 0), gl, 1.0f);
                    mb_quad(&mb, v3(x1, y0, 0), v3(x1, y1, 0), v3(x0, y1, 0), v3(x0, y0, 0), gl, 1.0f);
                }
            g_door = mb_finish(&mb, "garage door");
        }
    }
    if (!g_door) return;
    f32 a = 1.5707963f * CLAMP(open, 0.0f, 1.0f), ca = cosf(a), sa = sinf(a);
    Vec3 u = w->gar_u, z = v3(-u.z, 0, u.x);
    Vec3 Y = v3_add(v3_scale(v3(0, 1, 0), ca), v3_scale(z, -sa)), Z = v3_add(v3_scale(v3(0, 1, 0), sa), v3_scale(z, ca));
    Mat4 m = {{u.x, u.y, u.z, 0, Y.x, Y.y, Y.z, 0, Z.x, Z.y, Z.z, 0, w->gdoor_o.x, w->gdoor_o.y, w->gdoor_o.z, 1}};
    r_draw_model(g_door, &m);
}
