/* 21-12: the car crusher (see crusher.h) */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "crusher.h"
#include "carbuild.h"
#include "combat.h"
#include "icons.h"
#include "lang.h"
#include "../asset/meshbuild.h"
#include "../render/render.h"
#include "../platform/platform.h"

#define PLATE_R 5.5f   /* a car this near the plate's middle is on it */
#define NEAR_R 14.0f   /* he is this near (on foot) */
#define T_DOWN 1.4f    /* the press head reaches the car's roof */
#define T_FLAT 2.4f    /* flat */
#define T_GONE 3.4f    /* the car goes, the gold */
#define T_END 4.6f     /* the press back up */
#define HEAD_TOP 12.0f /* the head's underside over the plate at rest */

enum { ST_IDLE, ST_ASK, ST_CRUSH };
static struct {
    int st, ask, car, value;
    f32 t, last_lx;
    int crunched;
    Model *head;
} C;


void crusher_init(Arena *a) {
    memset(&C, 0, sizeof C);
    C.car = -1;
    MeshBuilder mb;
    if (!mb_begin(&mb, a, 8.0f)) return;
    mb_box(&mb, v3(-5.2f, 0, -6.4f), v3(5.2f, 1.6f, 6.4f), 0x5a5e64); /* the heavy plate */
    for (int i = 0; i < 8; i++) { /* yellow and black round its edge */
        f32 x = -5.2f + i * 1.3f;
        mb_box(&mb, v3(x, 0.3f, -6.5f), v3(x + 1.3f, 1.3f, -6.4f), (i & 1) ? 0x1b1b1b : 0xF2CD37);
        mb_box(&mb, v3(x, 0.3f, 6.4f), v3(x + 1.3f, 1.3f, 6.5f), (i & 1) ? 0x1b1b1b : 0xF2CD37);
    }
    mb_box(&mb, v3(-0.6f, 1.6f, -0.6f), v3(0.6f, 14.0f, 0.6f), 0xb8bcc4); /* the piston rod (up into the cylinder) */
    C.head = mb_finish(&mb, "crusher head");
}

int crusher_plate(const World *w, Vec3 p) {
    if (w->crush_c.y == 0) return 0;
    Vec3 d = v3_sub(p, w->crush_c);
    return d.x * d.x + d.z * d.z < PLATE_R * PLATE_R && fabsf(d.y) < 4.0f;
}
int crusher_car(const Play *p) {
    const PlayerState *g = p->pl;
    for (int i = 0; i < g->nparked; i++)
        if (!g->parked[i].burning && g->parked[i].heli == 0 && crusher_plate(p->w, g->parked[i].pos)) return i;
    return -1;
}
int crusher_near(const Play *p) {
    if (C.st != ST_IDLE || p->pl->in_car || !p->have_hero || p->w->crush_c.y == 0) return 0;
    Vec3 d = v3_sub(p->pl->hero.pos, p->w->crush_c);
    return d.x * d.x + d.z * d.z < NEAR_R * NEAR_R && fabsf(d.y) < 5.0f && crusher_car(p) >= 0;
}
static int value_of(const Parked *c) {
    int v = carbuild_slot_of(c->vis) >= 0 ? CB_PRICE / 2 : 1;
    if (c->paint) v += 1;
    if (c->nitro) v += NITRO_PRICE / 2;
    return v;
}
int crusher_busy(void) { return C.st != ST_IDLE; }

void crusher_ask(Play *p) {
    int k = crusher_car(p);
    if (k < 0 || C.st != ST_IDLE) return;
    C.st = ST_ASK, C.ask = 0, C.car = k, C.value = value_of(&p->pl->parked[k]);
    C.last_lx = 0;
    if (p->sfx->confirm) snd_play(p->sfx->confirm, 0.6f, 0.8f, 0, 0);
    LOG("crusher: asked - car %d (vis %d), %d gold", k, p->pl->parked[k].vis, C.value);
}

void crusher_update(Play *p, const Input *in, f32 dt) {
    PlayerState *g = p->pl;
    if (C.st == ST_ASK) {
        if (C.car < 0 || C.car >= g->nparked || !crusher_plate(p->w, g->parked[C.car].pos)) { C.st = ST_IDLE; return; }
        int left = (in->pressed & BTN_LEFT) || (in->lx < -0.5f && C.last_lx >= -0.5f);
        int right = (in->pressed & BTN_RIGHT) || (in->lx > 0.5f && C.last_lx <= 0.5f);
        C.last_lx = in->lx;
        if (left || right) C.ask ^= 1;
        int ok = (in->pressed & (BTN_X | BTN_A)) != 0, back = (in->pressed & (BTN_Y | BTN_BACK)) != 0;
        if (TESTENV("BRW_CRUSH") && p->frame > 60) ok = 1, C.ask = 1; /* test: yes */
        if (back || (ok && !C.ask)) { C.st = ST_IDLE; if (p->sfx->cancel) snd_play(p->sfx->cancel, 0.8f, 1.0f, 0, 0); return; }
        if (ok) {
            C.st = ST_CRUSH, C.t = 0, C.crunched = 0;
            Actor *h = &g->hero; /* to the control box, facing the press */
            h->pos = p->w->crush_stand, h->vel = v3(0, 0, 0);
            Vec3 d = v3_sub(p->w->crush_c, h->pos);
            h->yaw = atan2f(-d.z, d.x);
            g->cam_snap = 1;
            if (p->sfx->confirm) snd_play(p->sfx->confirm, 0.8f, 1.0f, 0, 0);
            LOG("crusher: crushing car %d", C.car);
        }
        return;
    }
    if (C.st != ST_CRUSH) return;
    C.t += dt;
    g->hero.vel.x = g->hero.vel.z = 0;
    if (C.t > T_DOWN && !C.crunched) {
        C.crunched = 1;
        if (p->sfx->boom) snd_play(p->sfx->boom, 0.7f, 0.6f, 0, 0);
        combat_kick(p->cmb, 0.5f, 0.7f, 0.5f);
    }
    if (C.t > T_GONE && C.car >= 0) { /* the car goes (its built-car slot no longer used: free) - the gold */
        if (C.car < g->nparked) {
            for (int i = C.car; i + 1 < g->nparked; i++) g->parked[i] = g->parked[i + 1];
            g->nparked--;
        }
        C.car = -1;
        p->cmb->gold += C.value;
        snprintf(p->cmb->msg, sizeof p->cmb->msg, T("[CAR][GOLD] THE CAR IS SCRAPPED: +%d GOLD"), C.value);
        p->cmb->msg_t = 3.5f;
        if (p->sfx->coin) snd_play(p->sfx->coin, 1.0f, 1.0f, 0, 0);
        LOG("crusher: scrapped, +%d gold", C.value);
    }
    if (C.t > T_END) C.st = ST_IDLE;
}

static f32 head_y(void) { /* the head's underside over the plate */
    if (C.st != ST_CRUSH) return HEAD_TOP;
    f32 t = C.t, flat = 0.9f;
    if (t < T_DOWN) return HEAD_TOP - (HEAD_TOP - 3.2f) * (t / T_DOWN) * (t / T_DOWN);
    if (t < T_FLAT) return 3.2f - (3.2f - flat) * (t - T_DOWN) / (T_FLAT - T_DOWN);
    if (t < T_GONE) return flat;
    return flat + (HEAD_TOP - flat) * MIN(1.0f, (t - T_GONE) / (T_END - T_GONE));
}
f32 crusher_squash(int k) {
    if (C.st != ST_CRUSH || k != C.car) return 1.0f;
    f32 y = head_y();
    return CLAMP(y / 3.2f, 0.18f, 1.0f);
}
void crusher_draw(const Play *p) {
    const World *w = p->w;
    if (!C.head || w->crush_c.y == 0) return;
    Vec3 d = v3_sub(w->crush_c, p->eye);
    if (d.x * d.x + d.z * d.z > 250.0f * 250.0f) return;
    Mat4 m = yaw_matrix(v3_add(w->crush_c, v3(0, head_y(), 0)), w->crush_yaw - 1.5707963f);
    r_draw_model(C.head, &m);
}

static void tile(f32 x, f32 y, f32 w, f32 h, const char *ic1, const char *ic2, const char *word, u32 bg, int on, f32 sc) {
    r_quad2d(x, y, w, h, 0, 0, 0, 0, 0, on ? (bg | 0xff) : ((bg & 0xffffff00) | 0xa0));
    f32 px = MIN(h * 0.55f, w * 0.42f) / 10.0f, iw = px * 22, ix = x + (w - iw) * 0.5f, iy = y + h * 0.1f;
    icon_draw(icon_of(ic1), ix, iy, px);
    icon_draw(icon_of(ic2), ix + px * 12, iy, px);
    f32 s = ui_fit_text(word, w - 6 * sc, sc * (on ? 1.3f : 1.1f));
    icon_text_draw(word, x + (w - icon_text_width(word, s)) * 0.5f, y + h - 12 * s, s, 0xffffffff);
    ui_frame2d(x, y, w, h, (on ? 3.0f : 1.0f) * sc, on ? 0xF2CD37ff : 0xffffff50);
}
void crusher_hud(const Play *p, int sw, int sh, f32 sc) {
    if (C.st != ST_ASK) return;
    r_quad2d(0, 0, (f32)sw, (f32)sh, 0, 0, 0, 0, 0, 0x00000090);
    f32 bw = MIN(sw * 0.86f, 520 * sc), bh = MIN(sh * 0.7f, 300 * sc), bx = (sw - bw) * 0.5f, by = (sh - bh) * 0.5f;
    int blink = fmodf(p->now, 0.8f) < 0.4f;
    r_quad2d(bx, by, bw, bh, 0, 0, 0, 0, 0, 0x501010f0);
    ui_frame2d(bx, by, bw, bh, 4 * sc, blink ? 0xF2CD37ff : 0xd02020ff);
    f32 px = bh * 0.11f / 10.0f; /* warning signs along the top and the bottom */
    int nw = (int)(bw / (px * 14));
    for (int i = 0; i < nw; i++) {
        f32 x = bx + (bw - nw * px * 14) * 0.5f + i * px * 14 + px * 2;
        icon_draw(icon_of("WARN"), x, by + px * 3, px);
        icon_draw(icon_of("WARN"), x, by + bh - px * 13, px);
    }
    f32 bp = bh * 0.2f / 10.0f, mid = by + bh * 0.2f; /* the car, flattened: warning - car - gold */
    icon_draw(icon_of("WARN"), sw * 0.5f - bp * 27, mid, bp);
    icon_draw(icon_of("CAR"), sw * 0.5f - bp * 5, mid, bp);
    icon_draw(icon_of("GOLD"), sw * 0.5f + bp * 17, mid, bp);
    char q[160];
    snprintf(q, sizeof q, T("SCRAP THE CAR? YOU GET %d GOLD - THE CAR WILL BE GONE!"), C.value);
    f32 qs = ui_fit_text(q, bw - 20 * sc, sc * 1.6f);
    icon_text_draw(q, sw * 0.5f - icon_text_width(q, qs) * 0.5f, mid + bp * 11, qs, 0xffffffff);
    f32 btw = bw * 0.38f, bth = bh * 0.26f, byy = by + bh - bth - px * 16;
    tile(sw * 0.5f - btw - bw * 0.04f, byy, btw, bth, "OK", "CAR", T("NO, KEEP IT"), 0x206020ff, C.ask == 0, sc);
    tile(sw * 0.5f + bw * 0.04f, byy, btw, bth, "GOLD", "WARN", T("YES, SCRAP IT"), 0x902020ff, C.ask == 1, sc);
}
