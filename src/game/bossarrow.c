/* the event bosses' edge arrows (see bossarrow.h) */
#include "bossarrow.h"
#include "brine.h"
#include "army.h"
#include "chief.h"
#include "kaiju.h"
#include "shadow.h"
#include "peds.h"
#include "speech.h"
#include "../audio/audio.h"
#include "../platform/platform.h"
#include "../render/render.h"
#include <math.h>

/* an arrow of little squares (only axis-aligned quads in the 2D pass): a short shaft and a chevron, tip at (x, y) pointing (dx, dy) */
static void arrow(f32 x, f32 y, f32 dx, f32 dy, f32 sc, u32 rgb) {
    const f32 L = 11.0f * sc, q = 2.6f * sc;
    f32 px = -dy, py = dx; /* (across) */
    for (int pass = 0; pass < 2; pass++) { /* a dark outline under, the colour on top */
        f32 s = pass ? q : q + 2.0f * sc;
        u32 c = pass ? (rgb << 8) | 0xff : 0x000000c0;
        for (int i = 0; i <= 6; i++) { /* the shaft */
            f32 t = L * i / 6.0f;
            r_quad2d(x - dx * t - s * 0.5f, y - dy * t - s * 0.5f, s, s, 0, 0, 0, 0, 0, c);
        }
        for (int i = 1; i <= 4; i++) { /* the chevron's two arms */
            f32 t = L * 0.55f * i / 4.0f;
            for (int sd = -1; sd <= 1; sd += 2)
                r_quad2d(x - dx * t + px * t * sd - s * 0.5f, y - dy * t + py * t * sd - s * 0.5f, s, s, 0, 0, 0, 0, 0, c);
        }
    }
}

static void point_at(const Play *p, Vec3 at, int sw, int sh, f32 sc, u32 rgb) {
    Vec3 d = v3_sub(at, p->eye);
    f32 fx = p->cam_fwd.x, fz = p->cam_fwd.z, fl = sqrtf(fx * fx + fz * fz);
    if (fl < 1e-4f) return;
    fx /= fl, fz /= fl;
    f32 ahead = d.x * fx + d.z * fz, right = d.x * -fz + d.z * fx;
    f32 dl = sqrtf(ahead * ahead + right * right);
    if (dl < 1e-3f) return;
    f32 dx = right / dl, dy = -ahead / dl; /* (on the screen: right is +x, ahead is up) */
    f32 m = 22.0f * sc, hx = sw * 0.5f - m, hy = sh * 0.5f - m;
    f32 k = fminf(hx / fmaxf(fabsf(dx), 1e-3f), hy / fmaxf(fabsf(dy), 1e-3f)); /* (out to the edge of the box) */
    arrow(sw * 0.5f + dx * k, sh * 0.5f + dy * k, dx, dy, sc, rgb);
}

void bossarrow_hud(const Play *p, int sw, int sh, f32 sc) {
    Vec3 at;
    if (brine_where(&at)) point_at(p, at, sw, sh, sc, 0xa040ff);
    int si = peds_shadow(p->peds);
    if (si >= 0 && p->peds->p[si].active && p->peds->p[si].hp > 0) point_at(p, p->peds->p[si].a.pos, sw, sh, sc, 0xff2020);
    if (army_song(&at)) point_at(p, at, sw, sh, sc, 0x3080ff);
    if (kaiju_where(&at)) point_at(p, at, sw, sh, sc, 0x40c040);
    if (chief_where(&at)) point_at(p, at, sw, sh, sc, 0xffd820); /* (19-12: the islanders' chief - yellow) */
}

#define WAIT_R 60.0f     /* a boss this near is waiting for him */
#define WAIT_FIRST 2.5f  /* the first line this long after he got there (or Redbeard went in) ... */
#define WAIT_EVERY 30.0f /* ... and then again */
void bosswait_update(Play *p, f32 dt) {
    static f32 left = WAIT_FIRST;
    static int last;
    Peds *ps = p->peds;
    Sfx *x = p->sfx;
    int who = -1;
    f32 bd = WAIT_R;
    if (peds_hero_inside() && !p->pl->in_car && p->cmb->dead_t <= 0)
        for (int i = 0; i < MAX_PEDS; i++) { /* the nearest of them (the army: its king, else any knight) */
            const Ped *o = &ps->p[i];
            if (!o->active || o->state != PED_WALK || o->hp <= 0 || o->pal || !(o->shadow || o->army)) continue;
            f32 d = v3_dist_xz(o->a.pos, p->me);
            if (d < bd && fabsf(o->a.pos.y - p->me.y) < 25.0f) bd = d, who = i;
        }
    if (who < 0) { left = WAIT_FIRST, last = 0; return; }
    const Ped *o = &ps->p[who];
    int kind = o->shadow ? o->shadow : 9;
    if (kind != last) last = kind, left = MIN(left, WAIT_FIRST);
    if ((left -= dt) > 0) return;
    left = WAIT_EVERY;
    Vec3 at = o->a.pos;
    f32 vol = 3.0f * MAX(0.45f, 1.0f - bd / WAIT_R);
    int said = 0;
    if (kind == 2) said = brine_say_waiting(p, at, vol);
    else if (kind == 1) {
        int n = x->ncr_n + x->ncr_p, k = (int)play_rnd(0.0f, (f32)n - 0.01f);
        if (n) said = snd_play(k < x->ncr_n ? x->cr_n[k] : x->cr_p[k - x->ncr_n], vol, SHADOW_PITCH, play_pan_of(p, at), 0) >= 0;
    } else {
        int ang, vg = peds_voice(ps, who, &ang);
        if (!x->nvo[vg][ang]) ang = !ang;
        const Sound *s = x->nvo[vg][ang] ? vb_pick(x->vo[vg][ang], (u32)(p->now * 977.0)) : NULL;
        if (s) speech_say(x, s, vol, 0.85f, play_pan_of(p, at), who, 1), said = 1;
        else if (x->nvo[vg][ang]) vb_urgent(x->vo[vg][ang]);
        else said = 1; /* (no voice at all) */
    }
    if (!said) left = 0.4f; /* (the line is being read in: in a moment) */
    if (said && TESTENV("BRW_LOGWAIT")) LOG("boss waits outside: ped %d (kind %d) says a line, %.0f away", who, kind, bd);
}
