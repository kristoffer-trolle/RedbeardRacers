/* Raids on the bases (raids.h) */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#include "raids.h"
#include "../platform/platform.h"

#define RAIDERS 6 /* (5 until round 58f) */
#define RAID_FIRST 60.0f    /* no raid on the pirates' base in the first minute of a game (2 until round 37) */
#define RAID_EVERY 100.0f   /* a roll this often - wherever he is: due while he was away, it comes when he is back at the base */
#define RAID_CHANCE 0.75f
#define FORT_AWAY 90.0f     /* the fort: stormed when he comes back after this long away (180 until round 37) */
#define FORT_CHANCE 0.8f
#define RAID_LIFE 180.0f    /* raiders still about after 3 minutes go home */
#define ICE_FIRST 45.0f     /* round 58: Blacktron storms the Ice Planet base - not before 45 s up there, */
#define ICE_EVERY 120.0f    /* then a roll every 2 minutes while he is near it */
#define ICE_CHANCE 0.5f

static f32 g_clock, g_next = RAID_FIRST, g_banner_t, g_fort_away = 1e9f, g_life, g_ice_t, g_ice_next = ICE_FIRST;
static const char *g_banner;
static f32 g_bt_t = 3.0f; /* round 59: the Blacktron base's next man out */
#define BT_EVERY 14.0f /* (a new one every 14 s while he is near, up to BT_OUT about) */
#define BT_OUT 5

/* round 61: no warning banners for the raids any more ("the pirates' base is under attack" etc. was a strain and
 * did not change anything) - the raids still come, silently; the texts stay here for the logs */
const char *raids_banner(void) { (void)g_banner; (void)g_banner_t; return NULL; }

/* the centre of a group's posts (the admirals' fort = group 0) */
static int group_centre(const World *w, int grp, Vec3 *c) {
    Vec3 s = v3(0, 0, 0), first = v3(0, 0, 0);
    int n = 0;
    for (int k = 0; k < w->nposts; k++) { /* (only round the group's first post: the admirals also man the imperial ship) */
        if (w->posts[k].group != grp || w->posts[k].role != POST_GANG) continue;
        if (!n) first = w->posts[k].pos;
        if (v3_len(v3_sub(w->posts[k].pos, first)) < 100.0f) s = v3_add(s, w->posts[k].pos), n++;
    }
    if (!n) return 0;
    *c = v3_scale(s, 1.0f / (f32)n);
    return 1;
}

/* RAIDERS of a faction, from outside: a point on the pavements 90-150 from the target, on the side away from Redbeard
 * when it can (they march in) */
static int start_raid(Play *p, Vec3 target, int against, int faction);

/* round 58f: Blacktron storms the Ice Planet base in 4-5 groups of 3-4, each from its own side */
static int start_ice_raid(Play *p, Vec3 target) {
    const World *w = p->w;
    int groups = 4 + (play_rnd(0, 1) < 0.5f), n = 0;
    f32 a0 = play_rnd(0, 6.2831853f);
    for (int g = 0; g < groups; g++) {
        Vec3 from = target;
        int ok = 0;
        for (int t = 0; t < 8000 && !ok; t++) { /* (the second half: wider - behind the mountain there are few pavements) */
            Vec3 q = w->walk[(u32)(play_rnd(0, 1) * (f32)(w->nwalk - 1))];
            if (q.y < 300.0f) continue;
            int wide = t >= 4000;
            f32 dx = q.x - target.x, dz = q.z - target.z, d = sqrtf(dx * dx + dz * dz);
            if (d < (wide ? 60.0f : 90.0f) || d > (wide ? 240.0f : 170.0f)) continue;
            f32 an = atan2f(dz, dx) - (a0 + 6.2831853f * (f32)g / (f32)groups);
            an = atan2f(sinf(an), cosf(an));
            if (fabsf(an) > (wide ? 1.6f : 1.0f) * 3.14159f / (f32)groups) continue; /* (its own slice of the circle) */
            from = q, ok = 1;
        }
        if (!ok) continue;
        int size = 3 + (play_rnd(0, 1) < 0.5f);
        for (int k = 0; k < size; k++) {
            Vec3 at = v3_add(from, v3(play_rnd(-4, 4), 0.3f, play_rnd(-4, 4)));
            n += peds_spawn_raider(p->peds, 3, at, target, 3) >= 0;
        }
        LOG("raid f%d: blacktron group %d (%d) from %.0f %.0f", p->frame, g, size, from.x, from.z);
    }
    if (n) g_life = RAID_LIFE;
    LOG("raid f%d: %d blacktron in %d groups against the Ice Planet base", p->frame, n, groups);
    return n;
}

static int start_raid(Play *p, Vec3 target, int against, int faction) {
    const World *w = p->w;
    Vec3 from = target;
    f32 best = -1.0f;
    int tries = target.y > 300.0f ? 3000 : 60; /* (the Ice Planet's pavements are a tenth of them all: more tries) */
    for (int t = 0; t < tries; t++) {
        Vec3 q = w->walk[(u32)(play_rnd(0, 1) * (f32)(w->nwalk - 1))];
        if ((q.y > 300.0f) != (target.y > 300.0f)) continue;
        f32 d = v3_len(v3_sub(q, target));
        if (d < 90.0f || d > 150.0f) continue;
        f32 score = v3_len(v3_sub(q, p->me));
        if (score > best) best = score, from = q;
    }
    if (best < 0) return 0;
    int n = 0;
    for (int k = 0; k < RAIDERS; k++) {
        Vec3 at = v3_add(from, v3(play_rnd(-5, 5), 0.3f, play_rnd(-5, 5)));
        n += peds_spawn_raider(p->peds, faction, at, target, against) >= 0;
    }
    g_life = RAID_LIFE;
    LOG("raid f%d: %d %s against %s from %.0f %.0f", p->frame, n, faction == 0 ? "admirals" : faction == 1 ? "islanders" : faction == 3 ? "blacktron" : "basil men",
        against == 1 ? "the pirates' base" : against == 3 ? "the Ice Planet base" : "the admirals' fort", from.x, from.z);
    return n;
}

void raids_update(Play *p, f32 dt) {
    const World *w = p->w;
    Peds *ps = p->peds;
    g_clock += dt;
    g_banner_t -= dt;
    int raiders = 0;
    for (int i = 0; i < MAX_PEDS; i++) raiders += ps->p[i].active && ps->p[i].raider && ps->p[i].raider != 4 && ps->p[i].state != PED_DEAD; /* (4: roaming Blacktron) */
    if (TESTENV("BRW_RAID") && p->frame % 120 == 0) LOG("raid f%d: %d raiders about", p->frame, raiders);
    if (TESTENV("BRW_RAID") && p->frame % 30 == 0)
        for (int i = 0; i < MAX_PEDS; i++)
            if (ps->p[i].raider) LOG("  raider %d: act %d state %d hp %d at %.0f %.0f %.0f foe %d hostile %d armed %d", i, ps->p[i].active, ps->p[i].state, ps->p[i].hp,
                                     ps->p[i].a.pos.x, ps->p[i].a.pos.y, ps->p[i].a.pos.z, ps->p[i].foe, ps->p[i].hostile, ps->p[i].armed);
    if (raiders && (g_life -= dt) <= 0) /* over: whoever is left goes home */
        for (int i = 0; i < MAX_PEDS; i++)
            if (ps->p[i].active && ps->p[i].raider && ps->p[i].raider != 4 && v3_len(v3_sub(ps->p[i].a.pos, p->me)) > 60.0f) ps->p[i].active = 0;
    int test = TESTENV("BRW_RAID") ? atoi(TESTENV("BRW_RAID")) : 0; /* test: 1 = the pirates' base now, 2 = the fort now */

    /* the pirates' base */
    if (w->pirate_home.y != 0) {
        f32 d = v3_len(v3_sub(p->me, w->pirate_home));
        if (test == 1 && p->frame == 30) g_next = 0, g_clock = RAID_FIRST;
        const char *ev = TESTENV("BRW_RAID_EVERY"); /* test: a roll every n seconds, the first after n */
        f32 every = ev ? (f32)atof(ev) : RAID_EVERY;
        if (ev && p->frame == 2) g_clock = RAID_FIRST, g_next = every;
        if (g_clock >= RAID_FIRST && !raiders) {
            if (g_next > 0) g_next -= dt;
            if (g_next <= 0 && d < 150.0f) {
                g_next = every;
                if ((test == 1 || play_rnd(0, 1) < RAID_CHANCE) && start_raid(p, w->pirate_home, 1, (int)play_rnd(0, 2.99f))) {
                    g_banner = "[SKULL] THE PIRATE HIDEOUT IS UNDER ATTACK! [SKULL]";
                    g_banner_t = 5.0f;
                }
            }
        }
    }
    /* round 58: Blacktron storms the Ice Planet base (the orange dome) now and then while he is up there near it - a warning first */
    if (w->dome_r > 0) {
        f32 d = v3_len(v3_sub(p->me, w->dome_c));
        int near = p->me.y > 300.0f && d < 260.0f;
        if (near) g_ice_t += dt;
        if (test == 3 && p->frame == 30) g_ice_t = ICE_FIRST, g_ice_next = 0;
        if (near && g_ice_t >= ICE_FIRST && !raiders && (g_ice_next -= dt) <= 0) {
            g_ice_next = ICE_EVERY;
            if ((test == 3 || play_rnd(0, 1) < ICE_CHANCE) && start_ice_raid(p, w->dome_c)) {
                g_banner = "[SKULL] BLACKTRON IS ATTACKING THE ICE PLANET BASE!";
                g_banner_t = 5.0f;
            }
        }
    }
    /* round 59: the Blacktron base on the Ice Planet sends its men out of the gate between the shields while he is near */
    if (w->bt_c.y != 0) {
        f32 d = v3_len(v3_sub(p->me, w->bt_c));
        if (p->me.y > 300.0f && d < 240.0f) {
            if ((g_bt_t -= dt) <= 0) {
                g_bt_t = BT_EVERY;
                int n = 0;
                for (int i = 0; i < MAX_PEDS; i++)
                    n += ps->p[i].active && ps->p[i].raider == 4 && ps->p[i].state != PED_DEAD && v3_len(v3_sub(ps->p[i].a.pos, w->bt_c)) < 170.0f;
                if (n < BT_OUT) {
                    Vec3 fw = v3(w->bt_xf.m[8], 0, w->bt_xf.m[10]), sd = v3(w->bt_xf.m[0], 0, w->bt_xf.m[2]);
                    Vec3 goal = v3_add(w->bt_c, v3_add(v3_scale(fw, play_rnd(45.0f, 90.0f)), v3_scale(sd, play_rnd(-50.0f, 50.0f))));
                    int s = peds_spawn_raider(ps, 3, w->bt_gate, goal, 4);
                    if (s >= 0) {
                        ps->p[s].rich = 1;
                        ps->p[s].a.yaw = atan2f(-fw.z, fw.x);
                    }
                    if (TESTENV("BRW_LOGBT")) LOG("blacktron base: %d out, new one in slot %d", n, s);
                }
            }
        } else g_bt_t = 3.0f; /* (the first comes out soon after he gets there) */
    }
    /* the admirals' fort: when he gets there after being away 3 minutes, half the time it is under attack */
    Vec3 fort;
    if (group_centre(w, 0, &fort)) {
        f32 d = v3_len(v3_sub(p->me, fort));
        if (d > 300.0f) g_fort_away += dt;
        if (test == 2 && p->frame == 30) g_fort_away = 1e9f;
        int under = p->me.y < -12.0f; /* round 59: down in the space base (under the ground) he is not "at" the fort */
        if (d < 220.0f && !under && g_fort_away > FORT_AWAY && !raiders) {
            g_fort_away = 0;
            if ((test == 2 || play_rnd(0, 1) < FORT_CHANCE) && start_raid(p, fort, 2, 1 + (int)play_rnd(0, 1.99f))) {
                g_banner = "[SKULL] THE ADMIRAL'S FORT IS UNDER ATTACK!";
                g_banner_t = 4.0f;
            }
        } else if (d < 220.0f && !under) g_fort_away = 0;
    }
}
