/* round 62: design your own soldier at the barracks (see designer.h) */
#include "designer.h"
#include "burger.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "keys.h"
#include "icons.h"
#include "../render/render.h"
#include "lang.h"

static struct {
    int open, row, mode; /* mode 1 (round 65): the clothes shop - Redbeard's hat, shirt and trousers */
    u8 sel[DES_ROWS], osel[OUT_ROWS];
    f32 rep_t, spin, last_lx, last_ly;
    int stick_free;
} D = {.sel = {0, 0, 0, 0, 3, 0}}; /* (a pistol to start with) */
#define NPARTS (D.mode ? OUT_ROWS : DES_ROWS)
#define ROWS (NPARTS + 2) /* + BUILD / BUY, LEAVE */
#define ROW_BUILD NPARTS
#define ROW_LEAVE (NPARTS + 1)
static int part_count(int r) { return D.mode ? peds_outfit_count(r) : peds_design_count(r); }
static u8 *part_sel(int r) { return D.mode ? &D.osel[r] : &D.sel[r]; }
/* the face row is off when the hat brings its own face (barracks and, 19-12, the clothes shop: the same lists, row 1) */
static int face_off(int r) { return r == DES_FACE && !peds_design_face_free(D.mode ? D.osel[OUT_HAT] : D.sel[DES_HAT]); }

void designer_open(void) {
    const char *t = plat_getenv("BRW_DESIGN"); /* test: hat,face,body,legs,weapon chosen already, the BYG line marked */
    if (t) {
        int v[DES_ROWS] = {0};
        sscanf(t, "%d,%d,%d,%d,%d,%d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]);
        for (int r = 0; r < DES_ROWS; r++) D.sel[r] = (u8)(v[r] % peds_design_count(r));
    }
    D.mode = 0;
    D.open = 1;
    D.row = t ? ROW_BUILD : 0;
    D.rep_t = 0;
    D.last_lx = D.last_ly = 0;
    D.stick_free = 0;
}
void designer_open_outfit(const u8 cur[OUT_ROWS]) {
    memcpy(D.osel, cur, OUT_ROWS);
    const char *t = plat_getenv("BRW_OUTFIT"); /* test: hat,face,shirt,trousers chosen already, the BUY line marked */
    if (t) {
        int v[OUT_ROWS] = {0};
        sscanf(t, "%d,%d,%d,%d,%d", &v[0], &v[1], &v[2], &v[3], &v[4]);
        for (int r = 0; r < OUT_ROWS; r++) D.osel[r] = (u8)(v[r] % peds_outfit_count(r));
    }
    D.mode = 1;
    D.open = 1;
    D.row = t ? OUT_ROWS : 0;
    D.rep_t = 0;
    D.last_lx = D.last_ly = 0;
    D.stick_free = 0;
}
int designer_mode(void) { return D.mode; }
const u8 *designer_outfit_sel(void) { return D.osel; }
void designer_close(void) { D.open = 0; }
int designer_is_open(void) { return D.open; }
const u8 *designer_sel(void) { return D.sel; }

int designer_update(const Input *in, f32 dt) {
    if (!D.open) return 0;
    D.spin += dt * 0.8f;
    if (plat_getenv("BRW_DESIGN_SWEEP")) { /* test: every value of every row in turn (and random mixes after that) */
        static int k, r;
        static u32 rng = 12345;
        if (r < NPARTS) {
            if (k < part_count(r)) *part_sel(r) = (u8)k++;
            else { k = 0; r++; }
        } else
            for (int q = 0; q < NPARTS; q++) *part_sel(q) = (u8)(((rng = rng * 1664525u + 1013904223u) >> 16) % (u32)part_count(q));
        return 0;
    }
    /* (16-12: the stick counts only along its main direction - pushed a little diagonally while flipping through the hats, it
     * also went down a row and the next flips changed the shirt) */
    Input tin_;
    if (plat_getenv("BRW_DESIGN_ARC")) { /* test: the stick swung left <-> right round the top of the pad, 1 s each way */
        static int af;
        f32 t = (f32)(af++ % 120) / 60.0f, ang = t < 1.0f ? 3.14159f * t : 3.14159f * (2.0f - t);
        tin_ = *in, tin_.lx = -cosf(ang), tin_.ly = sinf(ang), in = &tin_;
    }
    int sx = fabsf(in->lx) >= fabsf(in->ly), sy = !sx;
    /* 18-12 (flipping through the shirts, the cursor jumped up to the hat): a quick swing of the circle pad from left to
     * right goes round the top of the pad - straight up for a moment. Up/down with the stick now only on a clear push up/down
     * from the middle (the stick back near the middle first); the d-pad as before */
    if (fabsf(in->lx) < 0.3f && fabsf(in->ly) < 0.3f) D.stick_free = 1;
    int vy = D.stick_free && fabsf(in->lx) < 0.4f && fabsf(in->ly) > 0.75f;
    int up = (in->pressed & BTN_UP) || (vy && in->ly > 0);
    int down = (in->pressed & BTN_DOWN) || (vy && in->ly < 0);
    if (vy || (sx && fabsf(in->lx) > 0.5f)) D.stick_free = 0;
    int left = (in->pressed & BTN_LEFT) || (sx && in->lx < -0.5f && D.last_lx >= -0.5f);
    int right = (in->pressed & BTN_RIGHT) || (sx && in->lx > 0.5f && D.last_lx <= 0.5f);
    if ((sx && fabsf(in->lx) > 0.5f) || (in->held & (BTN_LEFT | BTN_RIGHT))) { /* held: flips on by itself */
        D.rep_t += dt;
        if (D.rep_t > 0.45f) {
            D.rep_t -= 0.14f;
            if (in->lx < -0.5f || (in->held & BTN_LEFT)) left = 1;
            else right = 1;
        }
    } else D.rep_t = 0;
    if (sy || fabsf(in->ly) < 0.5f) D.last_ly = in->ly; /* (a diagonal push held: up/down only when it is let go and pushed again) */
    else D.last_ly = in->ly > 0 ? 1.0f : -1.0f;
    D.last_lx = in->lx;
    { static int tf, tr = -2; /* test: flip right on the body row every 8 frames (BRW_DESIGN_FLIP=row) and log any change of row */
      const char *fl = plat_getenv("BRW_DESIGN_FLIP");
      if (fl) { if (tr == -2) D.row = atoi(fl); if (++tf % 8 == 0) right = 1; if (tr != -2 && D.row != tr) LOG("designer: row %d -> %d (frame %d)", tr, D.row, tf); if (tf % 100 == 0) LOG("designer: frame %d row %d sel %d %d %d", tf, D.row, D.osel[0], D.osel[1], D.osel[2]); tr = D.row; } }
    if (up) D.row = (D.row + ROWS - 1) % ROWS;
    if (down) D.row = (D.row + 1) % ROWS;
    if (face_off(D.row)) /* round 67: the hat has its own face - the row is off */
        D.row = up ? DES_HAT : DES_BODY;
    if ((left || right) && D.row < NPARTS) {
        int n = part_count(D.row);
        if (n > 0) *part_sel(D.row) = (u8)((*part_sel(D.row) + (right ? 1 : n - 1)) % n);
    } else if (left || right) D.row = D.row == ROW_BUILD ? ROW_LEAVE : ROW_BUILD;
    { static int tr2 = -1; if (plat_getenv("BRW_DESIGN_FLIP") && tr2 >= 0 && D.row != tr2) LOG("designer: row %d -> %d in the update (up %d down %d)", tr2, D.row, up, down); tr2 = D.row; }
    if (in->pressed & (BTN_X | BTN_A)) {
        if (D.row < NPARTS) {
            D.row++;
            if (face_off(D.row)) D.row++;
        }
        else if (D.row == ROW_BUILD) return 1;
        else D.open = 0;
    }
    if ((in->pressed & BTN_Y) || (plat_ctrl() == CTRL_GC && (in->pressed & BTN_B))) D.open = 0;
    return 0;
}

static f32 g_aspect = 1.78f; /* (14-12: the screen's width/height, set by the HUD - the figure stands by it) */

void designer_draw3d(Peds *ps, Vec3 eye, Vec3 fwd, f32 dt) {
    if (!D.open) return;
    Actor *a = D.mode ? peds_outfit_preview(D.osel) : peds_design_preview(ps, D.sel);
    if (!a) return;
    Vec3 fw = v3_norm(fwd), right = v3_norm(v3(-fw.z, 0, fw.x)), up = v3_cross(right, fw);
    /* half size, close to the camera (nothing stands between the camera and Redbeard), on the right of the screen */
    int mod = D.mode ? 0 : D.sel[DES_MOD] % MOD_COUNT; /* round 66: show the mod (bigger / smaller) */
    a->draw_scale = 0.5f * (mod == MOD_BIG ? 1.5f : mod == MOD_MINI ? MINI_H : 1.0f);
    a->fat_body = mod == MOD_FAT ? BURGER_FULL_BODY : 0.0f, a->fat_legs = mod == MOD_FAT ? BURGER_FULL_LEGS : 0.0f, a->fat_head = mod == MOD_FAT ? BURGER_FULL_HEAD : 0.0f;
    a->draw_wide = mod == MOD_BIG ? 1.5f : mod == MOD_MINI ? MINI_W / MINI_H : 0.0f;
    /* (14-12: halfway out to the right edge whatever the screen - a fixed 3.2 put him at the very edge of the Wii's 4:3 picture) */
    f32 off = mod == MOD_FAT ? 2.1f : 1.0f; /* (the fat one: further out, all of him beside the menu) */
    f32 side = 0.5f * 6.0f * tanf(0.525f) * g_aspect * off * (mod == MOD_FAT ? 1.12f : 1.0f);
    a->pos = v3_add(eye, v3_add(v3_scale(fw, 6.0f * off), v3_add(v3_scale(right, side), v3_scale(up, -1.5f * off))));
    a->yaw = atan2f(fw.z, -fw.x) + 0.5f * sinf(D.spin); /* (facing the camera, turning to and fro) */
    a->speed = 0;
    a->on_ground = 1;
    a->vel = v3(0, 0, 0);
    a->aim = !D.mode && D.sel[DES_WPN] >= 3 ? 0.6f : 0.0f; /* (a gun: held up a little) */
    actor_animate(a, dt);
    r_fog(0);
    r_depth_near(1); /* round 67: in front of everything - the camera pressed against the barracks wall hid it for ~10 s */
    actor_draw(a);
    r_depth_near(0);
    r_fog(1);
}

/* round 69: a text no wider than w (shrunk, never grown) */
static f32 g_room = 1e9f;

void designer_hud(const Peds *ps, int sw, int sh, f32 sc, int gold) {
    if (!D.open) return;
    { /* round 69: the menu is laid out 290 wide - on a small screen (3DS: 400 wide, HUD scale 1.5) it ran off the edges:
       * the whole menu scales to the room left of the figure (and to the height) */
        f32 room = sw * (sw < 640 ? 0.72f : 0.62f) - sw * 0.05f, hroom = sh * 0.84f;
        sc = MIN(sc, room / 290.0f);
        sc = MIN(sc, hroom / (f32)(40 + ROWS * 17 + 12));
        if (sc < 1.0f && room >= 230.0f && hroom >= (f32)(40 + ROWS * 17 + 12)) sc = 1.0f; /* (the pixel font only stays sharp at whole
                                                                                           * sizes: 1.0 and a narrower menu) */
        g_room = room;
        g_aspect = sh > 0 ? (f32)sw / (f32)sh : 1.78f;
    }
        /* round 66: a picture in front of every row (the player can't read yet) */
    static const char *label[DES_ROWS] = {"[HAT] HAT", "[FACE] FACE", "[SHIRT] BODY", "[LEGS] LEGS", "[SWORD] WEAPON", "[MOD] MODS"},
                      *olabel[OUT_ROWS] = {"[HAT] HAT", "[FACE] FACE", "[SHIRT] TOP", "[LEGS] TROUSERS", "[PAINT] COLOUR"};
    /* 14-12: a narrow screen (Wii 4:3): the menu narrower and its rows taller, so it fills the height instead of the width */
    f32 rs = g_aspect < 1.5f ? CLAMP((sh * 0.84f / sc - 52.0f) / (ROWS * 17.0f), 1.0f, 1.5f) : 1.0f;
    f32 lh = 17 * sc * rs, mw = MIN(290 * sc, g_room), mx = sw * 0.05f, my = sh * 0.14f, mh = (40 + ROWS * 17 * rs + 12) * sc;
    if (g_aspect < 1.5f) mw = MIN(mw, sw * 0.52f);
    if (my + mh > sh * 0.98f) my = MAX(2.0f, sh * 0.98f - mh);
    if (mx + mw > sw * 0.62f) mw = sw * 0.62f - mx; /* (the figure stands on the right) */
    r_quad2d(mx - 2 * sc, my - 2 * sc, mw + 4 * sc, mh + 4 * sc, 0, 0, 0, 0, 0, 0xF2CD37a0);
    r_quad2d(mx, my, mw, mh, 0, 0, 0, 0, 0, 0x101010e0);
    {
        const char *ti = D.mode ? "REDBEARD'S CLOTHES SHOP" : "DESIGN YOUR OWN MERCENARY";
        char gt[24];
        snprintf(gt, sizeof gt, "[GOLD] %d", gold);
        font_draw_shadow(ti, mx + 6 * sc, my + 5 * sc, ui_fit_text(ti, mw - icon_text_width(gt, sc) - 18 * sc, sc), 0xF2CD37ff);
    }
    for (int r = 0; r < ROWS; r++) {
        f32 ly = my + 22 * sc + r * lh + (r >= NPARTS ? 6 * sc : 0);
        int on = r == D.row;
        if (on) r_quad2d(mx + 3 * sc, ly - 3 * sc - (lh - 17 * sc) * 0.5f, mw - 6 * sc, lh - 1 * sc, 0, 0, 0, 0, 0, 0xffffff30); /* (text in the middle of a tall row) */
        char t[80], nm[64];
        u32 col = on ? 0xffffffff : 0xc0c0c0ff;
        if (r < NPARTS) {
            int off = face_off(r); /* (greyed out: the hat's own face) */
            if (off) col = 0x606060ff;
            icon_text_draw(D.mode ? olabel[r] : label[r], mx + 6 * sc, ly, sc, off ? 0x606060ff : on ? 0xF2CD37ff : 0xa0a0a0ff);
            if (off) snprintf(nm, sizeof nm, "[X] (THE HAT'S OWN)");
            else if (D.mode) peds_outfit_name(r, D.osel[r], nm, sizeof nm);
            else peds_design_name(r, D.sel[r], nm, sizeof nm);
            int n = 0;
            f32 x = mx + (mw < 280 * sc ? 84 : 92) * sc;
            if (on) { font_draw_shadow("<", x, ly, sc, col); x += font_width("< ", sc); }
            char cnt[16];
            snprintf(cnt, sizeof cnt, "%d/%d", *part_sel(r) + 1, part_count(r));
            f32 cx = mx + mw - font_width(cnt, sc) - 6 * sc;
            snprintf(t, sizeof t, "%s%s", nm, on ? " >" : "");
            icon_text_draw(t, x, ly, ui_fit_text(t, cx - x - 4 * sc, sc), col);
            (void)n;
            font_draw_shadow(cnt, cx, ly, sc, 0x808080ff);
        } else if (r == ROW_BUILD && D.mode) {
            snprintf(t, sizeof t, T("[STAR][GOLD] BUY THE CLOTHES!  %d GOLD"), OUTFIT_PRICE);
            icon_text_draw(t, mx + 6 * sc, ly, ui_fit_text(t, mw - 12 * sc, sc), gold < OUTFIT_PRICE ? (on ? 0xff8080ff : 0x906060ff) : (on ? 0x80ff80ff : 0x60a060ff));
        } else if (r == ROW_BUILD) {
            int full = peds_customs(ps) >= CUSTOM_MAX;
            snprintf(t, sizeof t, full ? T("[BUILD][X] YOU ALREADY HAVE %d") : T("[BUILD][GOLD] BUILD HIM!  %d GOLD"), full ? CUSTOM_MAX : CUSTOM_PRICE);
            icon_text_draw(t, mx + 6 * sc, ly, ui_fit_text(t, mw - 12 * sc, sc), full || gold < CUSTOM_PRICE ? (on ? 0xff8080ff : 0x906060ff) : (on ? 0x80ff80ff : 0x60a060ff));
        } else {
            icon_text_draw("[BACK] LEAVE", mx + 6 * sc, ly, sc, col);
        }
    }
    char t[160];
    key_text(t, sizeof t, sw < 640 ? "[UP][DOWN]  < >  {X} OK  {Y} OUT" : "[UP][DOWN] PICK  < > CHANGE  {X}: OK  {Y}: LEAVE");
    f32 hs = ui_fit_text(t, mw - 12 * sc, sw < 640 ? sc : sc * 0.8f);
    icon_text_draw(t, mx + 6 * sc, my + mh - 11 * sc, hs, 0xa0a0a0ff);
    if (D.mode) { /* whose clothes they are: all three parts = that gang takes him for one of them */
        int fp, ff = peds_outfit_fac(D.osel, &fp);
        if (fp >= 2) {
            snprintf(t, sizeof t, fp == 3 ? T("[SHIRT][OK] FRIEND OF %s") : T("[SHIRT] %s 2/3"), lang_tr(peds_fac_name(ff)));
            f32 fy = MIN(my + mh + 5 * sc, sh - 15 * sc), fs = ui_fit_text(t, mw - 12 * sc, sc);
            r_quad2d(mx, fy - 3 * sc, icon_text_width(t, fs) + 12 * sc, 15 * sc, 0, 0, 0, 0, 0, fp == 3 ? 0x105010e0 : 0x101010e0);
            icon_text_draw(t, mx + 6 * sc, fy, fs, fp == 3 ? 0x80ff80ff : 0xF2CD37ff);
        }
    }
    snprintf(t, sizeof t, "[GOLD] %d", gold);
    icon_text_draw(t, mx + mw - icon_text_width(t, sc) - 6 * sc, my + 5 * sc, sc, 0xF2CD37ff);
}
