/* MC PIRAT, the burger bar - see burger.h */
#include "burger.h"
#include "../asset/shapes.h"
#include "combat.h"
#include "dragon.h"
#include "speech.h"
#include "../audio/audio.h"
#include "../render/render.h"
#include "../asset/meshbuild.h"
#include "../platform/platform.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Model *g_bun, *g_ice; /* the burger he eats; the ice cream */
static int g_eat_ice;
static VoiceSet *g_hi, *g_thanks; /* the ice cream seller: "would you like an ice cream?" / "here you are!" */
static f32 g_hi_t;
#define HI_EVERY 25.0f       /* he asks again after so long */
static int say(Play *p, VoiceSet *v) { /* 1: said */
    const Sound *s = v ? vb_pick(v, (u32)(p->now * 977.0) + (u32)p->frame) : NULL;
    if (s) speech_say(p->sfx, s, 1.8f, 1.0f, 0, -1, 1);
    if (TESTENV("BRW_LOGBURGER")) LOG("ice cream seller: %s (%s)", v == g_hi ? "asks" : "thanks", s ? "spoken" : "NO SOUND");
    return s != NULL;
}
static f32 g_eat_t;         /* > 0: eating (counts down from EAT_T) */
static f32 g_fat;           /* burgers in him now (smoothly; 0 = normal) */
static f32 g_fat_to;        /* ... what it grows to */
static f32 g_fat_t;         /* seconds left before he slims down */
#define EAT_T 2.1f
#define BITE_T 0.55f        /* three bites: the burger up to his mouth, a bite, down again, chewing */
#ifdef __3DS__
#define CRUMBS 4
#else
#define CRUMBS 9
#endif
static Model *g_mouth, *g_crumb; /* his mouth wide open; what flies about */

void burger_init(Arena *a) {
    g_eat_t = 0, g_fat = g_fat_to = 0, g_fat_t = 0;
    if (TESTENV("BRW_BURGERS")) { /* test: start having eaten n burgers */
        g_fat = g_fat_to = fminf((f32)atoi(TESTENV("BRW_BURGERS")), (f32)BURGER_MAX);
        g_fat_t = BURGER_TIME;
    }
    g_hi_t = 0;
    g_hi = vb_set("voices_tts/ice_%d.bra", 2);
    g_thanks = vb_set("voices_tts/icey_%d.bra", 1);
    if (g_bun) return;
    MeshBuilder mb;
    if (!mb_begin(&mb, a, 1.0f)) return;
    sh_burger(&mb, v3(0, 0, 0), 0.42f);
    g_bun = mb_finish(&mb, "burger");
    if (!mb_begin(&mb, a, 1.0f)) return;
    mb_box(&mb, v3(-0.05f, -0.24f, -0.3f), v3(0.05f, 0.2f, 0.3f), 0x2a0a08);
    mb_box(&mb, v3(-0.04f, -0.22f, -0.2f), v3(0.07f, -0.08f, 0.2f), 0xb03030);
    mb_box(&mb, v3(-0.04f, 0.1f, -0.26f), v3(0.07f, 0.2f, 0.26f), 0xf0f0e8);
    g_mouth = mb_finish(&mb, "mouth");
    if (!mb_begin(&mb, a, 1.0f)) return;
    mb_box(&mb, v3(-0.07f, -0.07f, -0.07f), v3(0.07f, 0.07f, 0.07f), 0xc08040);
    g_crumb = mb_finish(&mb, "crumb");
    if (!mb_begin(&mb, a, 2.0f)) return; /* an ice cream: a cone (four sides), three scoops */
    sh_ice_cream(&mb, v3(0, -0.55f, 0), 1.0f);
    g_ice = mb_finish(&mb, "ice cream");
}

int burger_near(const World *w, Vec3 p) {
    for (int k = 0; k < w->nice; k++) if (v3_dist2_xz(w->ice_p[k], p) < 4.0f * 4.0f && fabsf(w->ice_p[k].y - p.y) < 4.0f) return 2;
    if (!w->burger_on) return 0;
    Vec3 d = v3_sub(w->burger_p, p);
    return d.x * d.x + d.z * d.z < 4.5f * 4.5f && fabsf(d.y) < 4.0f;
}

int burger_buy(Play *p, int ice) {
    Combat *c = p->cmb;
    if (g_eat_t > 0) return 0; /* (one at a time) */
    if (c->gold < BURGER_PRICE) {
        snprintf(c->msg, sizeof c->msg, "[GOLD][X] NOT ENOUGH GOLD");
        c->msg_t = 2.5f;
        return 0;
    }
    c->gold -= BURGER_PRICE;
    g_eat_t = EAT_T, g_eat_ice = ice;
    g_fat_to = fminf(floorf(g_fat_to + 0.5f) + 1.0f, (f32)BURGER_MAX);
    g_fat_t = BURGER_TIME;
    snprintf(c->msg, sizeof c->msg, g_fat_to >= BURGER_MAX ? (ice ? "[CONE][OK] YUM YUM! NOW YOU ARE MEGA FAT!" : "[BURGER][OK] YUM YUM! NOW YOU ARE MEGA FAT!") : ice ? "[CONE][OK] YUM YUM!" : "[BURGER][OK] YUM YUM!");
    c->msg_t = 2.5f;
    if (ice) say(p, g_thanks), g_hi_t = HI_EVERY;
    if (TESTENV("BRW_LOGBURGER")) LOG("burger: bought, gold %d, %.0f burgers (belly %.2f)", c->gold, g_fat_to, fminf(1.0f + BURGER_BELLY * g_fat_to, BURGER_FAT_MAX));
    return 1;
}

void burger_update(Play *p, f32 dt) {
    if (TESTENV("BRW_TEST_ICE") && p->w->nice > 0) { /* test: at the stand no. n - buys there at frame 200 */
        int k = atoi(TESTENV("BRW_TEST_ICE")) % p->w->nice;
        if (p->frame == 5) p->pl->hero.pos = v3_add(p->w->ice_p[k], v3(0, 0.5f, 0)), p->cmb->gold = 5;
        if (p->frame == 200) burger_buy(p, burger_near(p->w, p->me) == 2);
    }
    if (TESTENV("BRW_TEST_BURGER") && p->frame == atoi(TESTENV("BRW_TEST_BURGER"))) p->cmb->gold = 5, burger_buy(p, strchr(TESTENV("BRW_TEST_BURGER"), 'i') != NULL); /* test: eats from this frame, wherever he is ("36i": an ice cream) */
    g_hi_t -= dt;
    if (g_hi_t <= 0 && !p->pl->in_car)
        for (int k = 0; k < p->w->nice; k++)
            if (v3_dist2_xz(p->w->ice_p[k], p->me) < 13.0f * 13.0f && speech_free(p->sfx)) { g_hi_t = say(p, g_hi) ? HI_EVERY : 0.5f; vb_urgent(g_thanks); break; } /* (no line in memory yet: again in a moment) */
    if (g_eat_t > 0) {
        f32 t0 = g_eat_t;
        g_eat_t -= dt;
        for (int b = 1; b <= 3; b++) { /* three bites: a crunch each */
            f32 at = EAT_T - b * BITE_T;
            if (t0 > at && g_eat_t <= at && p->sfx->punch) snd_play(p->sfx->punch, 0.45f, 1.9f + 0.1f * b, 0, 0);
        }
        if (t0 > 0.15f && g_eat_t <= 0.15f && dragon_fart()) snd_play(dragon_fart(), 1.4f, play_rnd(0.9f, 1.1f), 0, 0); /* (16-12: and a fart) */
        if (g_eat_t <= 0) g_eat_t = 0;
    }
    if (g_fat_t > 0 && (g_fat_t -= dt) <= 0) g_fat_to = 0; /* (ten minutes after the last burger: slim again) */
    f32 k = g_fat_to > g_fat ? 1.2f : 0.25f; /* (puffs up after each bite fast, slims down slowly) */
    if (g_eat_t > 0 && g_fat_to > g_fat) k = 0; /* (grows when he has swallowed it) */
    g_fat += (g_fat_to - g_fat) * fminf(1.0f, k * dt * 3.0f);
    if (fabsf(g_fat - g_fat_to) < 0.005f) g_fat = g_fat_to;
}

f32 burger_wide(void) { return fminf(1.0f + BURGER_BELLY * g_fat, BURGER_FAT_MAX); }

static f32 lift_now(void) { /* 0..1: how near his mouth the burger is */
    f32 t = EAT_T - g_eat_t;
    if (t > 3 * BITE_T + 0.1f) return 0;
    f32 q = fmodf(t, BITE_T) / BITE_T; /* (the bite at the end of each) */
    f32 l = q < 0.12f && t > BITE_T ? 1.0f - q / 0.12f : q < 0.45f ? 0.0f : fminf(1.0f, (q - 0.45f) / 0.35f);
    return l * l * (3.0f - 2.0f * l);
}

void burger_pose(Actor *hero) {
    int on = g_fat > 0.005f;
    hero->fat_body = on ? burger_wide() : 0.0f;
    hero->fat_legs = on ? 1.0f + BURGER_LEGS * g_fat : 0.0f;
    hero->fat_head = on ? 1.0f + BURGER_HEAD * g_fat : 0.0f;
    hero->arm_in = 0;
    if (g_eat_t > 0) { /* up to the mouth, a bite, down again, chewing */
        f32 l = lift_now();
        hero->aim = 0.8f + 0.45f * l, hero->arm_in = 0.01f + 0.6f * l;
        hero->expr = l > 0.6f ? EXPR_HAPPY : ((int)(g_eat_t * 11.0f) & 1) ? EXPR_ANGRY : EXPR_DEFAULT, hero->expr_timer = 0.3f, hero->blink_timer = 1.0f;
    }
}

static void eat_draw(const Actor *hero) {
    f32 l = lift_now(), t = EAT_T - g_eat_t, sc = hero->draw_scale > 0 ? hero->draw_scale : 1.0f, hk = hero->fat_head > 1.0f ? hero->fat_head : 1.0f;
    int bites = (int)(t / BITE_T);
    Vec3 f = v3(cosf(hero->yaw), 0, -sinf(hero->yaw)), head = actor_face_at(hero), mouth = v3_add(head, v3(f.x * 0.66f * sc * hk, 0.5f * sc, f.z * 0.66f * sc * hk));
    if (TESTENV("BRW_LOGBURGER")) LOG("burger: lift %.2f head %.2f %.2f %.2f hand y %.2f feet %.2f", l, head.x, head.y, head.z, actor_hand(hero).y, hero->pos.y);
    Mat4 m = {{f.x * sc, 0, f.z * sc, 0, 0, sc * (0.4f + 0.9f * l), 0, 0, -f.z * sc, 0, f.x * sc, 0, mouth.x, mouth.y, mouth.z, 1}};
    if (g_mouth && l > 0.25f) r_draw_model(g_mouth, &m); /* wide open */
    if (bites < 3 && g_bun) {
        Vec3 h = v3_add(actor_hand(hero), v3(0, 0.25f, 0)), at = v3_add(mouth, v3(f.x * 0.42f, -0.05f, f.z * 0.42f));
        Vec3 p = v3_add(h, v3_scale(v3_sub(at, h), l));
        f32 s = sc * (1.15f - 0.28f * bites);
        Mat4 b = {{f.x * s, 0, f.z * s, 0, 0, s, 0, 0, -f.z * s, 0, f.x * s, 0, p.x, p.y, p.z, 1}};
        r_draw_model(g_bun, &b);
    }
    f32 c = t - bites * BITE_T; /* crumbs fly after each bite */
    if (bites >= 1 && bites <= 3 && c < 0.5f && g_crumb)
        for (int i = 0; i < CRUMBS; i++) {
            f32 a = i * 2.4f + bites, v = 1.6f + 0.25f * (i % 4);
            Mat4 q = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, mouth.x + f.x * 0.3f + cosf(a) * v * c, mouth.y + (2.2f + 0.3f * (i % 3)) * c - 9.0f * c * c, mouth.z + f.z * 0.3f + sinf(a) * v * c, 1}};
            r_draw_model(g_crumb, &q);
        }
}

void burger_draw(const Actor *hero) {
    if (g_eat_t > 0 && !g_eat_ice) eat_draw(hero);
    else if (g_eat_t > 0) burger_in_hand(hero, g_eat_ice, g_eat_t / EAT_T);
}
void burger_in_hand(const Actor *hero, int ice, f32 left) { /* left: 1 -> 0 as it is eaten */
    if (!g_bun) return;
    f32 s = 0.35f + 0.65f * ceilf(left * 3.0f) / 3.0f; /* (smaller after each bite) */
    f32 sc = (hero->draw_scale > 0 ? hero->draw_scale : 1.0f) * s;
    Vec3 h = actor_hand(hero);
    f32 cy = cosf(hero->yaw), sy = sinf(hero->yaw);
    Mat4 m = {{cy * sc, 0, -sy * sc, 0, 0, sc, 0, 0, sy * sc, 0, cy * sc, 0, h.x - cy * 0.2f, h.y + 0.25f, h.z + sy * 0.2f, 1}};
    r_draw_model(ice && g_ice ? g_ice : g_bun, &m);
}
