/* DJ Redbeard's club (round 74): see dj.h. */
#include "dj.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "builds.h"
#include "icons.h"
#include "keys.h"
#include "speech.h"
#include "../audio/voicebank.h"
#include "../render/render.h"
#include "../asset/meshbuild.h"
#include "atmos.h"

/* the songs: ours first, then LEGO Racers' tunes. bpm + the party score from tools/dev/dj_score.py (0..100) */
typedef struct { const char *file; int parts; f32 bpm; int score; const char *name; } DjSong;
static const DjSong k_songs[] = {
    {"party", 4, 136.0f, 72, "[PIRATE] PIRATE DANCE"},
    {"ipjuke", 4, 95.7f, 79, "[BTRON] BLACKTRON THROUGH THE STORM"},
    {"shanty_0", 0, 103.4f, 55, "[PIRATE] REDBEARD AND THE BARRACUDA"},
    {"shanty_1", 0, 99.4f, 45, "[CHEST] TREASURE ISLAND GOLD"}, /* (21-12: the singer's 2nd shanty, a cappella) */
    {"heist", 0, 95.7f, 65, "[ISLAND] ISLAND HEIST"}, /* (21-12: the loading screen's tune, our own - no lyrics) */
    {"army", 2, 117.5f, 42, "[KNIGHT] THE KNIGHTS' HYMN"}, /* (19-12: the knights' marching song - last of ours: not much of a party) */
    {"taxi_0", 0, 152.0f, 62, "[TAXI] PIRATE TAXI"}, /* (the taxi missions' song) */
    {"alien", 0, 161.5f, 61, "[ALIEN] ALIEN"},     {"amazon", 0, 117.5f, 74, "[SNAKE] AMAZON"},
    {"armor", 0, 107.7f, 75, "[HELMET] ARMOR"},     {"builder", 0, 89.1f, 17, "[BUILD] BUILDER"},
    {"cannon", 0, 99.4f, 85, "[CANNON] CANNON"},    {"docks", 0, 143.6f, 65, "[ANCHOR] DOCKS"},
    {"forest", 0, 89.1f, 41, "[TREE] FOREST"},    {"gold", 0, 112.3f, 62, "[GOLD] GOLD"},
    {"hook", 0, 123.0f, 69, "[HOOK] HOOK"},       {"ice", 0, 83.4f, 39, "[ICE] ICE"},
    {"island", 0, 117.5f, 66, "[ISLAND] ISLAND"},   {"knight", 0, 172.3f, 37, "[SHIELD] KNIGHT"},
    {"luck", 0, 117.5f, 71, "[CLOVER] LUCK"},       {"magma", 0, 161.5f, 53, "[VOLCANO] MAGMA"},
    {"meteor", 0, 112.3f, 61, "[METEOR] METEOR"},   {"moat", 0, 152.0f, 51, "[CASTLE] MOAT"},
    {"parrot", 0, 161.5f, 55, "[PARROT] PARROT"},   {"pyrmid", 0, 117.5f, 76, "[PYRAMID] PYRAMID"},
    {"rocket", 0, 161.5f, 75, "[ROCKET] ROCKET"},   {"royal", 0, 80.7f, 56, "[CROWN] ROYAL"},
    {"rracer", 0, 161.5f, 27, "[FLAG] ROCKET RACER"}, {"skull", 0, 117.5f, 76, "[SKULL] SKULL"},
    {"sphinx", 0, 117.5f, 76, "[SPHINX] SPHINX"},   {"stars", 0, 161.5f, 39, "[STAR] STARS"},
    {"theme", 0, 99.4f, 58, "[NOTE] THEME"},      {"tomb", 0, 152.0f, 71, "[MUMMY] TOMB"},
    {"ufo", 0, 112.3f, 55, "[UFO] UFO"},         {"whip", 0, 143.6f, 51, "[WHIP] WHIP"},
    {"witch", 0, 143.6f, 83, "[WITCH] WITCH"},
};
#define NSONGS ((int)(sizeof k_songs / sizeof *k_songs))
#define DJ_GOOD 60       /* a party score this high: the crowd loves it */
#define DJ_LISTEN 2.5f   /* seconds they listen before they make up their minds */
#define DJ_PAY_T 12.0f   /* cheering this long: +1 gold (once a song) */
#define DJ_ROWS 10       /* rows of the list on the screen */
#define BAN_FIRST 3.0f   /* round 74b: booed this long - the first banana flies at his head */
#define BAN_EVERY 40.0f  /* then one every ... while they boo */
#define BAN_HURT 0.12f   /* of his full health (never the last of it: a banana doesn't kill) */
#define NBAN 4
#define NLC 6            /* light colours */

static struct {
    int open, sel, top, song, last, mood, paid, rep, nvs;
    f32 t, love, shout, last_ly;
    const Sound *vs[6];
    double vend[6];
    VoiceSet *yay, *boo;
    f32 boo_t, ban_t;
    struct { Vec3 a, b, p, v; f32 t, T, spin, lie; int on; } ban[NBAN]; /* bananas in the air (t < T) or on the floor */
} D = {.song = -1, .last = -1};

static int in_club(const World *w, Vec3 p);
static u32 mix_rgb(u32 a, u32 b, f32 t) {
    u32 r = 0;
    for (int sh = 0; sh < 24; sh += 8) r |= (u32)((f32)((a >> sh) & 255) + ((f32)((b >> sh) & 255) - (f32)((a >> sh) & 255)) * t) << sh;
    return r;
}
/* round 74b: the club's lights - drawn only while a song plays and the camera is in or by the club */
static Model *g_ban, *g_ball, *g_cone[NLC], *g_spot[NLC], *g_glo[NLC], *g_fleck, *g_tiles[3];
static const u32 k_lc[NLC] = {0xff40c0, 0x40e0ff, 0xffe040, 0x50ff70, 0xa060ff, 0xff8030};

static void disc_m(MeshBuilder *mb, u32 c_in, u32 c_out, int seg) { /* a soft disc in the xz-plane, alpha out to the rim (both sides) */
    for (int k = 0; k < seg; k++) {
        f32 a0 = 6.2831853f * k / seg, a1 = 6.2831853f * (k + 1) / seg;
        Vec3 p[4] = {v3(0, 0, 0), v3(cosf(a0), 0, sinf(a0)), v3(cosf(a1), 0, sinf(a1)), v3(0, 0, 0)};
        u32 c[4] = {c_in, c_out, c_out, c_in};
        f32 uv[8] = {0};
        mb_quad4(mb, p, uv, c);
        Vec3 q[4] = {p[3], p[2], p[1], p[0]};
        u32 d[4] = {c_in, c_out, c_out, c_in};
        mb_quad4(mb, q, uv, d);
    }
}

void dj_init_models(Arena *a) {
    MeshBuilder mb;
    /* a banana: a yellow curve of boxes along x, brown ends */
    mb_begin(&mb, a, 2.0f);
    for (int k = 0; k < 6; k++) {
        f32 t = (k - 2.5f) / 2.5f, x = t * 0.75f, y = -0.28f * t * t, r = 0.17f * (1.0f - 0.4f * t * t);
        mb_box(&mb, v3(x - 0.14f, y - r, -r), v3(x + 0.14f, y + r, r), 0xF2D230);
    }
    mb_box(&mb, v3(-0.98f, -0.34f, -0.05f), v3(-0.82f, -0.22f, 0.05f), 0x5a3a18);
    mb_box(&mb, v3(0.82f, -0.3f, -0.06f), v3(1.0f, -0.12f, 0.06f), 0x5a3a18);
    g_ban = mb_finish(&mb, "banana");
    /* the mirror ball (turns; the chain goes up to the ceiling) */
    mb_begin(&mb, a, 3.0f);
    {
        enum { SEG = 14, RING = 8 };
        for (int r = 0; r < RING; r++)
            for (int k = 0; k < SEG; k++) {
                f32 t0 = 3.14159265f * r / RING, t1 = 3.14159265f * (r + 1) / RING, p0 = 6.2831853f * k / SEG, p1 = 6.2831853f * (k + 1) / SEG;
                Vec3 a0 = v3(sinf(t0) * cosf(p0), cosf(t0), sinf(t0) * sinf(p0)), a1 = v3(sinf(t0) * cosf(p1), cosf(t0), sinf(t0) * sinf(p1));
                Vec3 b0 = v3(sinf(t1) * cosf(p0), cosf(t1), sinf(t1) * sinf(p0)), b1 = v3(sinf(t1) * cosf(p1), cosf(t1), sinf(t1) * sinf(p1));
                static const u32 mir[4] = {0xf4f4ff, 0x9a9ab0, 0xd0d0e8, 0x70708a};
                mb_quad(&mb, a0, b0, b1, a1, mir[(r * 3 + k) & 3], 1.0f);
            }
        mb_box(&mb, v3(-0.05f, 0.95f, -0.05f), v3(0.05f, 2.2f, 0.05f), 0x8a8a92);
    }
    g_ball = mb_finish(&mb, "dj ball");
    for (int c = 0; c < NLC; c++) {
        /* a light cone: apex at the origin, down -y to a unit ring at y -1, bright at the top, fading out */
        mb_begin(&mb, a, 1.2f);
        mb.alpha_rgb = 1;
        for (int k = 0; k < 10; k++) {
            f32 a0 = 6.2831853f * k / 10, a1 = 6.2831853f * (k + 1) / 10;
            Vec3 p[4] = {v3(0, 0, 0), v3(cosf(a0), -1, sinf(a0)), v3(cosf(a1), -1, sinf(a1)), v3(0, 0, 0)};
            u32 top = 0x3c000000 | k_lc[c], bot = 0x03000000 | k_lc[c];
            u32 cc[4] = {top, bot, bot, top};
            f32 uv[8] = {0};
            mb_quad4(&mb, p, uv, cc);
            Vec3 q[4] = {p[3], p[2], p[1], p[0]};
            u32 cq[4] = {top, bot, bot, top};
            mb_quad4(&mb, q, uv, cq);
        }
        g_cone[c] = mb_finish(&mb, "dj cone");
        mb_begin(&mb, a, 1.2f); /* where it lands: a soft spot */
        mb.alpha_rgb = 1;
        disc_m(&mb, 0x90000000 | k_lc[c], 0x00000000 | k_lc[c], 14);
        g_spot[c] = mb_finish(&mb, "dj spot");
        mb_begin(&mb, a, 1.2f); /* a lamp's glow (billboard) */
        mb.alpha_rgb = 1;
        disc_m(&mb, 0xf0000000 | mix_rgb(k_lc[c], 0xffffff, 0.5f), 0x00000000 | k_lc[c], 12);
        g_glo[c] = mb_finish(&mb, "dj glow");
    }
    mb_begin(&mb, a, 1.2f); /* the mirror ball's flecks */
    mb.alpha_rgb = 1;
    disc_m(&mb, 0xe0ffffff, 0x00e0e8ff, 8);
    g_fleck = mb_finish(&mb, "dj fleck");
    /* the disco floor's tiles in 3 groups (club frame, floor at y 0): one group lights up on each beat */
    for (int gidx = 0; gidx < 3; gidx++) {
        mb_begin(&mb, a, 24.0f);
        mb.alpha_rgb = 1;
        static const u32 tile[6] = {0xff50c0, 0x40c0ff, 0xffe040, 0x60e070, 0xa060ff, 0xff8030};
        const int NX = 14, NZ = 11;
        const f32 X = 22.0f, T = 0.8f, Z0 = -14.0f, Z1 = 20.0f;
        f32 tw = 2 * (X - T) / NX, td = (Z1 - Z0 - 2 * T) / NZ;
        for (int i = 0; i < NX; i++)
            for (int j = 0; j < NZ; j++) {
                if ((i + j) % 3 != gidx) continue;
                f32 x0 = -X + T + i * tw + 0.05f, z0 = Z0 + T + j * td + 0.05f, x1 = x0 + tw - 0.1f, z1 = z0 + td - 0.1f;
                u32 c = 0x78000000u | (((i + j) & 1) ? (u32)tile[(i * 7 + j) % 6] : mix_rgb(tile[(i * 5 + j * 3) % 6], 0xffffff, 0.35f));
                Vec3 p[4] = {v3(x0, 0, z0), v3(x0, 0, z1), v3(x1, 0, z1), v3(x1, 0, z0)};
                u32 cc[4] = {c, c, c, c};
                f32 uv[8] = {0};
                mb_quad4(&mb, p, uv, cc);
            }
        g_tiles[gidx] = mb_finish(&mb, "dj tiles");
    }
}

static void billboard(const Model *m, Vec3 p, Vec3 to_eye, f32 s) { /* the disc (xz) turned to face the camera */
    Vec3 n = v3_norm(to_eye), u = v3_cross(n, v3(0, 1, 0));
    if (v3_len(u) < 1e-3f) u = v3(1, 0, 0);
    u = v3_norm(u);
    Vec3 v = v3_cross(u, n);
    Mat4 mm = {{u.x * s, u.y * s, u.z * s, 0, n.x, n.y, n.z, 0, v.x * s, v.y * s, v.z * s, 0, p.x, p.y, p.z, 1}};
    r_draw_model(m, &mm);
}
static Vec3 club_pt(const World *w, f32 x, f32 y, f32 z) { /* the club frame (y from the floor) -> world */
    const f32 *X = w->dj_xf.m;
    return v3(X[12] + X[0] * x + X[8] * z, w->dj_booth.y - 0.15f + y, X[14] + X[2] * x + X[10] * z);
}

void dj_draw(const Play *p) {
    const World *w = p->w;
    if (!w->dj_on || !g_ball) return;
    Vec3 de = v3_sub(w->dj_c, p->eye);
    if (v3_dot(de, de) > 220.0f * 220.0f) return;
    f32 now = (f32)p->now;
    Vec3 bp = club_pt(w, 0, 13.0f - 3.6f, 6.0f);
    { /* the mirror ball turns (always) */
        f32 a = now * 0.8f, ca = cosf(a) * 1.8f, sa = sinf(a) * 1.8f;
        Mat4 m = {{ca, 0, -sa, 0, 0, 1.8f, 0, 0, sa, 0, ca, 0, bp.x, bp.y, bp.z, 1}};
        r_draw_model(g_ball, &m);
    }
    for (int k = 0; k < NBAN; k++) /* the bananas */
        if (D.ban[k].on) {
            f32 sp = D.ban[k].spin, cs = cosf(sp), sn = sinf(sp), s = 1.6f;
            Vec3 q = D.ban[k].p;
            Mat4 m = {{cs * s, sn * s, 0, 0, -sn * s, cs * s, 0, 0, 0, 0, s, 0, q.x, q.y, q.z, 1}};
            r_draw_model(g_ban, &m);
        }
    int st = builds_dj_state();
    if (D.song < 0 || st != 2) return; /* (the lights only while a song plays) */
    f32 beat = p->peds->club_beat, fr = beat - floorf(beat), pulse = expf(-fr * 5.0f);
    int bi = (int)floorf(beat), bar = bi / 4;
    if (D.open) r_tint_screen(0x9a92c8); /* (DJ mode: the club dims so the lights shine) */
    r_fog(0);
    r_depth_write(0);
    r_blend_add(1);
    r_draw_model(g_tiles[bi % 3], &(Mat4){{w->dj_xf.m[0], 0, w->dj_xf.m[2], 0, 0, 1, 0, 0, w->dj_xf.m[8], 0, w->dj_xf.m[10], 0,
                                           w->dj_xf.m[12], w->dj_booth.y - 0.15f + 0.17f, w->dj_xf.m[14], 1}}); /* (the floor blinks) */
    if (D.mood >= 0) { /* (booed: the moving heads go dark - the party dies) */
        /* 6 moving heads under the ceiling: cones sweeping over the crowd, a new pattern every bar, colours on the beat */
        static const f32 hx[6] = {-15.0f, -5.0f, 5.0f, 15.0f, -10.0f, 10.0f}, hz[6] = {-2.0f, -2.0f, -2.0f, -2.0f, 12.0f, 12.0f};
        for (int k = 0; k < 6; k++) {
            Vec3 top = club_pt(w, hx[k], 12.6f, hz[k]);
            f32 ph = now * (0.9f + 0.17f * k) + k * 1.3f + bar * 0.7f;
            f32 tx = hx[k] * 0.6f + sinf(ph) * 9.0f, tz = 8.0f + cosf(ph * 0.8f + k) * 10.0f;
            if (bar & 1) tx = -tx;
            Vec3 bot = club_pt(w, tx, 0.2f, tz), d = v3_sub(bot, top);
            f32 L = v3_len(d), r = 0.9f + 0.1f * L;
            Vec3 ay = v3_scale(d, -1.0f / L), ax = v3_cross(ay, v3(0, 0, 1));
            if (v3_len(ax) < 1e-3f) ax = v3(1, 0, 0);
            ax = v3_norm(ax);
            Vec3 az = v3_cross(ax, ay);
            int c = (k + bi) % NLC;
            Mat4 m = {{ax.x * r, ax.y * r, ax.z * r, 0, ay.x * L, ay.y * L, ay.z * L, 0, az.x * r, az.y * r, az.z * r, 0, top.x, top.y, top.z, 1}};
            r_draw_model(g_cone[c], &m);
            Mat4 sm = {{r * 1.6f, 0, 0, 0, 0, 1, 0, 0, 0, 0, r * 1.6f, 0, bot.x, bot.y, bot.z, 1}};
            r_draw_model(g_spot[c], &sm);
            billboard(g_glo[c], top, v3_sub(p->eye, top), 1.2f + 1.4f * pulse);
        }
    }
    for (int k = 0; k < 14; k++) { /* the ball's flecks run round the floor and the walls */
        f32 an = now * 0.8f + k * 0.4488f, rr = 6.0f + (k % 4) * 4.5f;
        Vec3 q = club_pt(w, cosf(an) * rr, 0.25f + (k & 1) * 0.02f, 6.0f + sinf(an) * rr * 0.9f);
        Mat4 m = {{0.45f, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0.45f, 0, q.x, q.y, q.z, 1}};
        r_draw_model(g_fleck, &m);
    }
    if (pulse > 0.5f) /* a strobe flash from the speakers on the beat */
        for (int k = -1; k <= 1; k += 2) {
            Vec3 q = club_pt(w, k * 10.5f, 11.2f, -11.0f);
            billboard(g_glo[(bi + (k > 0)) % NLC], q, v3_sub(p->eye, q), 2.5f * pulse);
        }
    r_blend_add(0);
    r_depth_write(1);
    r_fog(1);
}

/* the crowd throws bananas at a DJ they boo: flies in an arc at his head, a bonk, a little health (never the last) */
static void throw_banana(Play *p) {
    const World *w = p->w;
    Peds *ps = p->peds;
    int pick = -1, n = 0;
    for (int i = 0; i < MAX_PEDS; i++) {
        const Ped *pd = &ps->p[i];
        if (!pd->active || pd->state != PED_WALK || pd->merc || !in_club(w, pd->a.pos)) continue;
        f32 dd = v3_len(v3_sub(pd->a.pos, p->pl->hero.pos));
        if (dd < 7.0f || dd > 24.0f) continue; /* (close enough to be seen, out in front) */
        if ((u32)play_rnd(0, 1000.0f) % (u32)(++n) == 0) pick = i;
    }
    if (pick < 0) return;
    int k = 0;
    for (int j = 0; j < NBAN; j++) if (!D.ban[j].on || D.ban[j].lie < D.ban[k].lie) { k = j; if (!D.ban[j].on) break; }
    Vec3 a = v3_add(ps->p[pick].a.pos, v3(0, 3.0f, 0)), b = v3_add(p->pl->hero.pos, v3(0, 3.5f, 0));
    f32 T = CLAMP(v3_len(v3_sub(b, a)) / 16.0f, 0.8f, 1.6f);
    D.ban[k].on = 1, D.ban[k].a = a, D.ban[k].b = b, D.ban[k].p = a, D.ban[k].t = 0, D.ban[k].T = T, D.ban[k].lie = 8.0f;
    D.ban[k].spin = 0;
    ps->p[pick].a.punch = 1.0f;
    if (p->sfx->swish) snd_play(p->sfx->swish, 0.6f, 1.3f, 0, 0);
    if (TESTENV("BRW_LOGDJ")) LOG("dj: banana from ped %d (%.1f s in the air) frame %d", pick, T, p->frame);
}

static void bananas_update(Play *p, f32 dt) {
    for (int k = 0; k < NBAN; k++) {
        if (!D.ban[k].on) continue;
        if (D.ban[k].t < D.ban[k].T) {
            D.ban[k].t += dt;
            f32 u = MIN(1.0f, D.ban[k].t / D.ban[k].T);
            D.ban[k].p = v3_add(v3_lerp(D.ban[k].a, D.ban[k].b, u), v3(0, 4.0f * D.ban[k].T * u * (1.0f - u) * 2.5f, 0));
            D.ban[k].spin += dt * 14.0f;
            if (u >= 1.0f) { /* bonk */
                Combat *c = p->cmb;
                f32 dmg = BAN_HURT * combat_max_hp(c);
                c->hp = MAX(MIN(c->hp, 1.0f), c->hp - dmg); /* (never the last bit: a banana doesn't kill) */
                c->hurt_t = 0.35f;
                combat_kick(c, 0.3f, 0.5f, 0.15f);
                c->msg_t = 2.5f;
                snprintf(c->msg, sizeof c->msg, "[BANANA] OUCH! A BANANA!");
                if (p->sfx->punch) snd_play(p->sfx->punch, 0.9f, 1.4f, 0, 0);
                if (p->sfx->ncr_n) snd_play(p->sfx->cr_n[(u32)play_rnd(0, 100.0f) % (u32)p->sfx->ncr_n], 1.0f, 1.0f, 0, 0);
                D.ban[k].v = v3((f32)play_rnd(-3.0f, 3.0f), 4.0f, (f32)play_rnd(-3.0f, 3.0f));
                if (TESTENV("BRW_LOGDJ")) LOG("dj: banana hit, hp %.1f of %.1f", c->hp, combat_max_hp(c));
            }
        } else { /* bounces off him onto the floor and lies there a while */
            GroundHit g;
            Vec3 q = D.ban[k].p;
            f32 gy = world_ground(p->w, q.x, q.z, q.y + 0.5f, &g) ? g.y + 0.25f : q.y;
            if (q.y > gy + 0.01f || D.ban[k].v.y > 0) {
                D.ban[k].v.y -= 30.0f * dt;
                D.ban[k].p = v3_add(q, v3_scale(D.ban[k].v, dt));
                D.ban[k].spin += dt * 8.0f;
                if (D.ban[k].p.y < gy) D.ban[k].p.y = gy, D.ban[k].v = v3(0, 0, 0);
            }
            if ((D.ban[k].lie -= dt) <= 0) D.ban[k].on = 0;
        }
    }
}

void dj_init(void) {
    D.yay = vb_set("voices_tts/djy_%d.bra", 16);
    D.boo = vb_set("voices_tts/djb_%d.bra", 16);
    LOG("dj: %d songs, %d cheers, %d boos", NSONGS, vb_count(D.yay), vb_count(D.boo));
}

static int in_club(const World *w, Vec3 p) {
    Vec3 d = v3_sub(p, w->dj_c), ax = v3(w->dj_xf.m[0], 0, w->dj_xf.m[2]), az = v3(w->dj_xf.m[8], 0, w->dj_xf.m[10]);
    return fabsf(v3_dot(d, ax)) < w->dj_hx && fabsf(v3_dot(d, az)) < w->dj_hz && fabsf(d.y) < 12.0f;
}

static void start_song(int i) {
    builds_dj_song(k_songs[i].file, k_songs[i].parts);
    D.rep = i == D.last; /* (the same song again: boring - they boo) */
    D.song = i, D.last = i;
    D.t = D.love = 0;
    D.paid = 0;
    D.mood = 0;
    if (TESTENV("BRW_LOGDJ")) LOG("dj: plays %s (score %d%s)", k_songs[i].file, k_songs[i].score, D.rep ? ", again" : "");
}

void dj_tick(Play *p, f32 dt) {
    World *w = p->w;
    Peds *ps = p->peds;
    ps->club_on = 0;
    ps->club_only = D.open;
    for (int k = 0; k < D.nvs; k++) /* the shouts that have finished: their memory back to the voice bank */
        if (p->now >= D.vend[k]) { vb_done(D.vs[k]); D.vs[k] = D.vs[--D.nvs]; D.vend[k] = D.vend[D.nvs]; k--; }
    if (!w->dj_on || v3_len(v3_sub(w->dj_c, p->me)) > 260.0f) {
        D.song = -1, D.mood = 0;
        return;
    }
    ps->club_on = 1;
    ps->club_c = w->dj_c;
    ps->club_ax = v3(w->dj_xf.m[0], 0, w->dj_xf.m[2]);
    ps->club_az = v3(w->dj_xf.m[8], 0, w->dj_xf.m[10]);
    ps->club_hx = w->dj_hx, ps->club_hz = w->dj_hz;
    ps->club_f = w->dj_booth;
    int st = builds_dj_state();
    if (D.song >= 0 && st == 0) D.song = -1; /* (stopped: he walked off) */
    if (D.song < 0 || st != 2) D.mood = 0;
    else {
        D.t += dt;
        D.mood = D.t < DJ_LISTEN ? 0 : (k_songs[D.song].score >= DJ_GOOD && !D.rep) ? 1 : -1;
    }
    ps->club_mood = D.mood;
    bananas_update(p, dt);
    if (D.mood < 0 && D.open) { /* round 74b: booed - bananas */
        D.boo_t += dt;
        if (D.boo_t >= BAN_FIRST && (D.ban_t -= dt) <= 0) {
            throw_banana(p);
            D.ban_t = BAN_EVERY;
        }
    } else D.boo_t = 0, D.ban_t = 0;
    ps->club_beat = D.song >= 0 ? builds_dj_time() * k_songs[D.song].bpm / 60.0f : 0.0f;
    if (D.mood > 0 && !D.paid && (D.love += dt) >= DJ_PAY_T) { /* they have cheered long enough: a gold coin */
        D.paid = 1;
        p->cmb->gold++;
        p->cmb->msg_t = 3.0f;
        snprintf(p->cmb->msg, sizeof p->cmb->msg, "[GOLD][HEART] +1 GOLD! THE CROWD LOVES YOUR MUSIC!");
        if (p->sfx->coin) snd_play(p->sfx->coin, 0.9f, 1.0f, 0, 0);
        if (TESTENV("BRW_LOGDJ")) LOG("dj: +1 gold (%d)", p->cmb->gold);
    }
    if (D.mood != 0 && (D.shout -= dt) <= 0 && D.nvs < 6) { /* someone in the crowd shouts: JUHUU! / BUHH! */
        D.shout = play_rnd(0.6f, 1.5f);
        int pick = -1, n = 0;
        for (int i = 0; i < MAX_PEDS; i++) {
            const Ped *pd = &ps->p[i];
            if (!pd->active || pd->state != PED_WALK || pd->merc || !in_club(w, pd->a.pos)) continue;
            if ((u32)play_rnd(0, 1000.0f) % (u32)(++n) == 0) pick = i; /* (one at random) */
        }
        const Sound *s = pick >= 0 ? vb_pick(D.mood > 0 ? D.yay : D.boo, (u32)play_rnd(0, 65535.0f)) : NULL;
        if (s) {
            Vec3 at = ps->p[pick].a.pos;
            f32 d = v3_len(v3_sub(at, p->eye)), vol = 2.6f * powf(MAX(0.0f, 1.0f - d / 90.0f), 1.3f);
            Vec3 r = v3(p->cam_fwd.z, 0, -p->cam_fwd.x), dd = v3_sub(at, p->eye);
            f32 pan = CLAMP(v3_dot(dd, r) / (d + 1.0f), -0.8f, 0.8f), k = p->pl->slow_k > 0 ? p->pl->slow_k : 1.0f;
            snd_play(s, vol, play_rnd(0.92f, 1.12f) * (0.45f + 0.55f * k), pan, 0);
            D.vs[D.nvs] = s, D.vend[D.nvs++] = p->now + (s->rate ? (double)s->n / s->rate : 2.0) / (0.45 + 0.55 * k) + 0.3;
            if (TESTENV("BRW_LOGDJ")) LOG("dj: %s from ped %d (%.0f away)", D.mood > 0 ? "cheer" : "boo", pick, d);
        }
    }
}

int dj_near(const World *w, Vec3 hero) {
    if (!w->dj_on) return 0;
    /* 14-12: in front of the booth, behind it (where the DJ stands) and along its sides - the
       nearest point on the line booth -> front, within 6 (it was only 4.5 round the front) */
    Vec3 a = w->dj_booth, b = w->dj_front;
    f32 ux = b.x - a.x, uz = b.z - a.z, L2 = ux * ux + uz * uz;
    f32 t = L2 > 1e-4f ? ((hero.x - a.x) * ux + (hero.z - a.z) * uz) / L2 : 0;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    f32 dx = hero.x - (a.x + ux * t), dz = hero.z - (a.z + uz * t);
    f32 dy = hero.y - (a.y + (b.y - a.y) * t);
    return dx * dx + dz * dz < 6.0f * 6.0f && fabsf(dy) < 3.0f;
}

static f32 out_yaw(const World *w) { return atan2f(-w->dj_xf.m[10], w->dj_xf.m[8]); } /* (facing the crowd: the frame's z) */

void dj_open(Play *p) {
    D.open = 1;
    D.sel = D.song >= 0 ? D.song : 0;
    D.top = MAX(0, D.sel - DJ_ROWS / 2);
    D.last_ly = 0;
    p->pl->hero.pos = p->w->dj_booth;
    p->pl->hero.vel = v3(0, 0, 0);
    p->pl->hero.yaw = out_yaw(p->w);
    if (p->sfx->confirm) snd_play(p->sfx->confirm, 0.6f, 1.0f, 0, 0);
    if (TESTENV("BRW_LOGDJ")) LOG("dj: open at frame %d", p->frame);
}
void dj_close(Play *p) {
    if (!D.open) return;
    D.open = 0;
    p->pl->hero.pos = p->w->dj_front;
    p->pl->hero.dance = 0;
    p->pl->hero.yaw = out_yaw(p->w);
}
int dj_is_open(void) { return D.open; }

void dj_input(Play *p, Input *in, f32 dt) {
    (void)dt;
    if (!D.open) return;
    int up = (in->pressed & BTN_UP) || (in->ly > 0.5f && D.last_ly <= 0.5f);
    int down = (in->pressed & BTN_DOWN) || (in->ly < -0.5f && D.last_ly >= -0.5f);
    D.last_ly = in->ly;
    if (TESTENV("BRW_TEST_DJ")) { /* test: pick the song the hook names (or the party song), then another after it is over */
        static int done;
        const char *t = TESTENV("BRW_TEST_DJ");
        if (!done && p->frame > 40) {
            for (int i = 0; i < NSONGS; i++) if (!strcmp(k_songs[i].file, t)) D.sel = i;
            in->pressed |= BTN_X;
            done = 1;
        }
    }
    if (up) D.sel = (D.sel + NSONGS - 1) % NSONGS;
    if (down) D.sel = (D.sel + 1) % NSONGS;
    if ((up || down) && p->sfx->confirm) snd_play(p->sfx->confirm, 0.25f, 1.8f, 0, 0);
    if (D.sel < D.top) D.top = D.sel;
    if (D.sel >= D.top + DJ_ROWS) D.top = D.sel - DJ_ROWS + 1;
    if (in->pressed & (BTN_X | BTN_A)) {
        start_song(D.sel);
        if (p->sfx->confirm) snd_play(p->sfx->confirm, 0.7f, 1.2f, 0, 0);
    }
    if ((in->pressed & BTN_Y) || (plat_ctrl() == CTRL_GC && (in->pressed & BTN_B))) {
        dj_close(p);
        if (p->sfx->cancel) snd_play(p->sfx->cancel, 0.5f, 1.2f, 0, 0);
    }
    if (D.open) { /* DJ Redbeard behind the decks: dances when they love it */
        Actor *h = &p->pl->hero;
        h->pos.x = p->w->dj_booth.x, h->pos.z = p->w->dj_booth.z;
        h->yaw = out_yaw(p->w);
        h->dance = D.mood > 0 ? 3 : 0;
        h->dance_beat = p->peds->club_beat;
        h->cheer = D.mood == 0 && D.song >= 0 && builds_dj_state() == 1 ? 1.0f : 0.0f;
    }
    in->lx = in->ly = in->rx = in->ry = 0;
    in->pressed &= ~(BTN_X | BTN_A | BTN_FIRE | BTN_Y | BTN_B | BTN_UP | BTN_DOWN | BTN_LEFT | BTN_RIGHT | BTN_L | BTN_WPN_PREV | BTN_PU | BTN_PU_PREV | BTN_TAUNT | BTN_R);
    in->held &= ~(BTN_FIRE | BTN_A | BTN_B);
}

void dj_view(const World *w, Vec3 *eye, Vec3 *target) {
    if (!D.open) return;
    *eye = w->dj_eye;
    *target = w->dj_look;
}


void dj_hud(int sw, int sh, f32 sc, int gold) {
    if (!D.open) return;
    sc = MIN(sc, sh * 0.62f / (f32)(30 + DJ_ROWS * 12 + 6)); /* (small: the crowd should be seen) */
    f32 lh = 12 * sc, mw = MIN(230 * sc, sw * 0.42f), mx = sw * 0.02f, my = sh * 0.09f, mh = (30 + DJ_ROWS * 12 + 6) * sc;
    r_quad2d(mx - 2 * sc, my - 2 * sc, mw + 4 * sc, mh + 4 * sc, 0, 0, 0, 0, 0, 0xff40c0b0);
    r_quad2d(mx, my, mw, mh, 0, 0, 0, 0, 0, 0x100818e0);
    {
        char gt[24];
        snprintf(gt, sizeof gt, "[GOLD] %d", gold);
        const char *ti = "[STAR] DJ REDBEARD";
        icon_text_draw(ti, mx + 6 * sc, my + 5 * sc, ui_fit_text(ti, mw - icon_text_width(gt, sc) - 18 * sc, sc), 0xffe040ff);
        icon_text_draw(gt, mx + mw - icon_text_width(gt, sc) - 6 * sc, my + 5 * sc, sc, 0xffe040ff);
    }
    for (int r = 0; r < DJ_ROWS && D.top + r < NSONGS; r++) {
        int i = D.top + r;
        f32 ly = my + 19 * sc + r * lh;
        if (i == D.sel) r_quad2d(mx + 3 * sc, ly - 2 * sc, mw - 6 * sc, lh, 0, 0, 0, 0, 0, 0xffffff30);
        u32 col = i == D.sel ? 0xffffffff : 0xb0b0c0ff;
        if (i == D.song && builds_dj_state() != 3) col = 0x40e0ffff; /* (playing now) */
        char t[80];
        snprintf(t, sizeof t, "%s%s", i == D.song && builds_dj_state() != 3 ? "> " : "", k_songs[i].name);
        icon_text_draw(t, mx + 8 * sc, ly, ui_fit_text(t, mw - 16 * sc, sc), col);
    }
    if (D.top > 0) font_draw_shadow("^", mx + mw - 12 * sc, my + 19 * sc, sc, 0xffffffff);
    if (D.top + DJ_ROWS < NSONGS) font_draw_shadow("v", mx + mw - 12 * sc, my + 19 * sc + (DJ_ROWS - 1) * lh, sc, 0xffffffff);
    { /* the crowd's mood, big: a heart or a cross (the player can't read) */
        const char *m = D.mood > 0 ? "[HEART][HEART] THE CROWD LOVES IT!" : D.mood < 0 ? "[X][X] BOOOO! CHANGE THE SONG!" : D.song >= 0 && builds_dj_state() == 3 ? "[STAR] PICK THE NEXT SONG!" : NULL;
        if (m) {
            f32 s2 = ui_fit_text(m, sw * 0.55f, sc * 1.4f);
            icon_text_draw(m, (sw - icon_text_width(m, s2)) * 0.5f + sw * 0.2f, sh * 0.8f, s2, D.mood > 0 ? 0xff80d0ff : D.mood < 0 ? 0xff6040ff : 0xffe040ff);
        }
    }
    char kt[160];
    key_text(kt, sizeof kt, "{UPDOWN} PICK   {X} PLAY   {Y} LEAVE");
    icon_text_draw(kt, (sw - icon_text_width(kt, sc)) * 0.5f, sh * 0.9f, ui_fit_text(kt, sw * 0.95f, sc), 0xffffffff);
}
