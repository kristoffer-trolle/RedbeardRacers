/* The armour smith - see armor.h */
#include "armor.h"
#include "combat.h"
#include "../audio/audio.h"
#include "../platform/platform.h"
#include "lang.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static struct Model *g_plate;
static int g_bone = -1;
static Sound *g_clang[4];

void armor_set_sounds(Sound *const s[4]) {
    for (int k = 0; k < 4; k++) g_clang[k] = s[k];
}

void armor_init(Actor *hero, Arena *a) {
    if (!g_plate) g_plate = actor_armor_model(hero, a, &g_bone);
    hero->armor = NULL;
    hero->armor_bone = g_bone;
}

int armor_near(const World *w, Vec3 p) {
    if (!w->armor_on) return 0;
    Vec3 d = v3_sub(w->armor_p, p);
    return d.x * d.x + d.z * d.z < 4.5f * 4.5f && fabsf(d.y) < 4.0f;
}

int armor_buy(Play *p) {
    Combat *c = p->cmb;
    if (c->armor >= ARMOR_HP) {
        snprintf(c->msg, sizeof c->msg, "[ARMOR][OK] YOU ARE ALREADY WEARING ARMOUR");
        c->msg_t = 2.5f;
        return 0;
    }
    if (c->gold < ARMOR_PRICE) {
        snprintf(c->msg, sizeof c->msg, T("[GOLD][X] YOU NEED %d MORE GOLD"), ARMOR_PRICE - c->gold);
        c->msg_t = 2.5f;
        return 0;
    }
    c->gold -= ARMOR_PRICE;
    c->armor = ARMOR_HP;
    snprintf(c->msg, sizeof c->msg, "[ARMOR][OK] ARMOUR ON! NOW YOU CAN TAKE A LOT");
    c->msg_t = 3.0f;
    if (p->sfx->hitenv) snd_play(p->sfx->hitenv, 0.9f, 1.8f, 0, 0); /* (a clank) */
    if (TESTENV("BRW_LOGARMOR")) LOG("armor: bought, gold %d, armor %.0f", c->gold, c->armor);
    return 1;
}

void armor_update(Play *p, f32 dt) {
    (void)dt;
    Combat *c = p->cmb;
    if (TESTENV("BRW_ARMOR") && p->frame == 2) c->armor = (f32)atof(TESTENV("BRW_ARMOR")); /* test: start wearing it (this much left) */
    p->pl->hero.armor = c->armor > 0 ? g_plate : NULL;
    p->pl->hero.armor_bone = g_bone;
    if (c->armor_hit) { /* each hit on it: a metal clang (a random one of 4, the pitch varied a little) */
        c->armor_hit = 0;
        Sound *s = g_clang[p->frame & 3]; /* (not play_rnd: the shared sequence stays as it was) */
        if (s) snd_play(s, 1.0f, 0.9f + 0.05f * (f32)(p->frame % 5), 0, 0);
    }
    if (c->armor_broke) { /* it breaks: a big clank */
        c->armor_broke = 0;
        if (p->sfx->hitenv) snd_play(p->sfx->hitenv, 1.2f, 0.7f, 0, 0);
        if (p->sfx->punch) snd_play(p->sfx->punch, 0.9f, 0.6f, 0, 0);
        if (TESTENV("BRW_LOGARMOR")) LOG("armor: broken at frame %d", p->frame);
    }
}
