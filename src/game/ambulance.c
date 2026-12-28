/* 16-12: the ambulance (see ambulance.h). 19-12 ("it is a fake car again - it must be a real car, like the police car,
 * and drive like a real NPC car on the roads"): the ambulance is now one of the traffic cars (TrafficCar.amb) - it drives about the
 * roads with the others, keeps its lane, stops for what is in front, and can be hijacked (then a new one turns up later). Called out,
 * it finds its way to the bodies by road (traffic_goto), stops, the ambulance men get out, and afterwards it drives on as traffic. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ambulance.h"
#include "atmos.h"
#include "carbuild.h"
#include "carvis.h"
#include "speech.h"
#include "traffic.h"
#include "../audio/voicebank.h"
#include "../platform/platform.h"

#define AMB_CHANCE 1.0f   /* (19-12: "it never comes" - one killing spree in five; now every time) */
#define AMB_DELAY 12.0f   /* this long after the killing it sets off (if he is still there; 19-12: 25 -> 12) */
#define AMB_STAY 70.0f    /* he must still be this near */
#define AMB_REACH 70.0f   /* the bodies it fetches: this near where it stops */
#define ZAP_T 2.4f        /* a body: kneeling over it this long - "clear!" at the start, the zap ZAP_AT in */
#define ZAP_AT 1.3f
#define DRV_DROP 0.0f     /* (19-12: a sitting figure stands on the seat - at -1.2 he sat in the road, hidden in the body) */
#define DRV_FWD 3.0f      /* (19-12) the driver this far forward of the chassis seat: behind the wheel, not inside the box */
#define DRV_NEAR 170.0f   /* its driver (a figure) is there while it is this near him */

enum { A_IDLE, A_WAIT, A_DRIVE, A_OUT };
static struct {
    int st, vis, kills, stops, med[2], body[2], ch, said[2], drv, ti;
    f32 t, cool_t, respawn_t, look_t, work[2], flash[2];
    Vec3 scene, body_at, pos, fwd;
    Mat4 m;
    VoiceSet *clear, *ok;
    const Sound *zap;
    int t_amb; /* test: BRW_AMBULANCE=1 always comes (8 s after the first kill) */
} A;

void ambulance_init(void) {
    memset(&A, 0, sizeof A);
    A.vis = carbuild_make_ambulance();
    A.ch = -1, A.ti = -1;
    A.med[0] = A.med[1] = A.body[0] = A.body[1] = A.drv = -1;
    A.t_amb = plat_getenv("BRW_AMBULANCE") != NULL;
}
int ambulance_vis(void) { return A.vis; }

static int bodies_near(const Peds *ps, Vec3 c, f32 r) {
    int n = 0;
    for (int k = 0; k < ps->ncorpse; k++)
        if (ps->corpse[k].revive && v3_dist_xz(ps->corpse[k].a.pos, c) < r && fabsf(ps->corpse[k].a.pos.y - c.y) < 12.0f) n++;
    return n;
}

static void drop_driver(Peds *ps) {
    if (A.drv >= 0 && ps->p[A.drv].active && ps->p[A.drv].seated) ps->p[A.drv].active = 0;
    A.drv = -1;
}

static void call_off(Peds *ps, Traffic *t) { /* the call is over (he left, it was wrecked ...): the men gone, on it drives */
    for (int m = 0; m < 2; m++) {
        if (A.med[m] >= 0 && ps->p[A.med[m]].active && ps->p[A.med[m]].medic) ps->p[A.med[m]].active = 0;
        A.med[m] = -1;
    }
    for (int k = 0; k < ps->ncorpse; k++) ps->corpse[k].claimed = 0;
    traffic_goal_off(t, A.ti);
    A.st = A_IDLE;
    A.cool_t = 20.0f; /* (19-12: 40 -> 20) */
}

/* the ambulance among the traffic cars (-1: none) */
static int find_amb(const Traffic *t) {
    if (A.ti >= 0 && A.ti < t->n && t->cars[A.ti].amb) return A.ti;
    for (int i = 0; i < t->n; i++) if (t->cars[i].amb) return i;
    return -1;
}
/* one ordinary traffic car far from him becomes the ambulance */
static int make_amb(Play *p) {
    Traffic *t = p->traffic;
    const World *w = p->w;
    for (int i = 0; i < t->n; i++) {
        TrafficCar *c = &t->cars[i];
        if (!c->active || !c->on_lane || c->patrol || c->driver || c->shot || c->burn_t > 0 || c->frozen_t > 0 || c->amb || c->gov || c->tank || c->resc) continue;
        if (c->road == w->ip_lroad || c->model == t->cr_model || v3_dist_xz(c->pos, p->me) < 170.0f) continue;
        c->amb = 1, c->model = A.vis, c->hp = 3;
        LOG("ambulance: traffic car %d is the ambulance (%.0f %.0f)", i, c->pos.x, c->pos.z);
        return i;
    }
    return -1;
}

/* 19-12: he takes the ambulance (drive.c's hijack): its driver jumps out, the car is his; a new one comes along later */
void ambulance_hijacked(Peds *ps, Traffic *t, int ti, Vec3 out) {
    if (ti < 0 || ti >= t->n || !t->cars[ti].amb) return;
    if (A.drv >= 0 && ps->p[A.drv].active) {
        ps->p[A.drv].seated = 0;
        ps->p[A.drv].a.pos = out;
    }
    A.drv = -1;
    if (A.st >= A_DRIVE) call_off(ps, t);
    A.st = A_IDLE;
    TrafficCar *c = &t->cars[ti];
    c->amb = 0, c->goal_on = c->arrived = 0;
    for (int i = 0; i < t->n; i++) /* (the slot comes back later as an ordinary car) */
        if (i != ti && !t->cars[i].amb && !t->cars[i].patrol && t->cars[i].model != t->cr_model) { c->model = t->cars[i].model; break; }
    A.ti = -1;
    A.respawn_t = 60.0f;
    LOG("ambulance: hijacked");
}

void ambulance_update(Play *p, f32 dt) {
    Peds *ps = p->peds;
    Sfx *sx = p->sfx;
    Traffic *t = p->traffic;
    Vec3 me = p->me;
    if (A.vis < 0 || !t) return;
    if (A.cool_t > 0) A.cool_t -= dt;
    if (A.respawn_t > 0) A.respawn_t -= dt;
    A.ti = find_amb(t);
    if (A.ti < 0 && A.respawn_t <= 0 && (A.look_t -= dt) <= 0) { /* always one about (a new one after he took it) */
        A.look_t = 3.0f;
        A.ti = make_amb(p);
    }
    int alive = A.ti >= 0 && t->cars[A.ti].active;
    if (alive) {
        const TrafficCar *c = &t->cars[A.ti];
        A.m = traffic_matrix(c), A.pos = c->pos, A.fwd = c->fwd;
        if (TESTENV("BRW_AMB_LOOK") && p->frame >= (int)atof(TESTENV("BRW_AMB_LOOK"))) { /* test: he stands in front of it, looking at the driver */
            Vec3 sd = v3(-c->fwd.z, 0, c->fwd.x);
            p->pl->hero.pos = v3_add(c->pos, v3_add(v3_scale(sd, 5.0f), v3_scale(c->fwd, 16.0f)));
            p->pl->hero.yaw = atan2f(c->fwd.z, c->fwd.x);
        }
    } else if (A.st >= A_DRIVE) {
        LOG("ambulance: wrecked / gone on its way");
        call_off(ps, t);
    }
    if (A.t_amb && p->frame == 60) { /* test: Redbeard kills the 4 people nearest him */
        LOG("ambulance test: frame 60 at %.0f %.0f", me.x, me.z);
        for (int n = 0; n < 4; n++) {
            int best = -1;
            f32 bd = 150.0f;
            for (int i = 0; i < MAX_STREET; i++) {
                const Ped *q = &ps->p[i];
                if (!q->active || q->state != PED_WALK || q->merc || q->shadow || q->skuddi || q->medic) continue;
                f32 d = v3_dist_xz(q->a.pos, me);
                if (d < bd) bd = d, best = i;
            }
            if (best < 0) break;
            ps->p[best].hero_dmg = 1;
            peds_hurt(ps, best, 99, v3(1, 0, 0), 2.0f);
            LOG("ambulance test: killed ped %d (%.0f away)", best, bd);
        }
    }
    int newkill = ps->kills > A.kills;
    A.kills = ps->kills;
    switch (A.st) {
    case A_IDLE:
        if (newkill && A.cool_t <= 0 && !world_dungeon(p->w, me)) { /* (never down in the dungeon) */
            A.cool_t = 30.0f; /* (one roll for a whole killing spree) */
            if (A.t_amb || play_rnd(0, 1) < AMB_CHANCE) {
                A.st = A_WAIT;
                A.t = A.t_amb ? 8.0f : AMB_DELAY;
                A.scene = me;
                if (A.t_amb) LOG("ambulance: called at %.0f %.0f", me.x, me.z);
            }
        }
        break;
    case A_WAIT:
        if (newkill && v3_dist_xz(me, A.scene) < 30.0f) A.scene = me;
        if ((A.t -= dt) > 0) break;
        { /* the bodies: round the one nearest him (he shot them from afar, perhaps) */
            int bk = -1;
            f32 bd = 140.0f;
            for (int k = 0; k < ps->ncorpse; k++) {
                f32 d = v3_dist_xz(ps->corpse[k].a.pos, me);
                if (ps->corpse[k].revive && d < bd) bd = d, bk = k;
            }
            A.body_at = bk >= 0 ? ps->corpse[bk].a.pos : me;
        }
        if (A.ti < 0) A.ti = make_amb(p);
        if (v3_dist_xz(me, A.scene) > AMB_STAY || !bodies_near(ps, A.body_at, AMB_REACH) || A.ti < 0) {
            LOG("ambulance: not coming (he left %d / bodies %d / ambulance %d)", v3_dist_xz(me, A.scene) > AMB_STAY, bodies_near(ps, A.body_at, AMB_REACH), A.ti);
            A.st = A_IDLE;
            break;
        }
        if (!t->cars[A.ti].active || v3_dist_xz(t->cars[A.ti].pos, me) > 300.0f) /* (far off: it comes from round the corner) */
            traffic_place_near(t, p->w, A.ti, me, A.t_amb ? 60.0f : 110.0f, 240.0f, p->cam_fwd);
        if (!traffic_goto(t, p->w, A.ti, A.body_at)) {
            LOG("ambulance: not coming (no road near the bodies)");
            A.st = A_IDLE;
            break;
        }
        A.st = A_DRIVE;
        A.t = 0, A.stops = 0;
        /* (20-12: no "AMBULANCEN KOMMER!" - the siren says it) */
        LOG("ambulance: on its way from %.0f %.0f to %.0f %.0f", t->cars[A.ti].pos.x, t->cars[A.ti].pos.z, t->goal[0].x, t->goal[0].z);
        break;
    case A_DRIVE: {
        A.t += dt;
        if (v3_dist_xz(me, A.body_at) > 300.0f || A.t > 150.0f) { LOG("ambulance: gave up (he left / %.0f s)", A.t); call_off(ps, t); break; }
        if (alive && t->cars[A.ti].arrived) { /* there: the ambulance men get out */
            Vec3 f = A.fwd, s = v3_cross(f, v3(0, 1, 0));
            for (int m = 0; m < 2; m++) {
                A.med[m] = peds_spawn_medic(ps, v3_add(A.pos, v3_scale(s, m ? 3.2f : -3.2f)), atan2f(-f.z, f.x));
                A.body[m] = -1, A.work[m] = 0, A.said[m] = 0;
            }
            LOG("ambulance: there after %.1f s, %d bodies", A.t, bodies_near(ps, A.pos, AMB_REACH));
            A.st = A_OUT;
            A.t = 0;
        }
        break;
    }
    case A_OUT: {
        A.t += dt;
                int busy = 0;
        for (int m = 0; m < 2; m++) {
            int i = A.med[m];
            if (i < 0) continue;
            Ped *pd = &ps->p[i];
            if (!pd->active || !pd->medic || pd->state == PED_DEAD) { A.med[m] = -1; continue; } /* (he got hurt: no more help from him) */
            if (pd->state != PED_WALK) { busy = 1; continue; }
            busy = 1;
            if (A.body[m] < 0 || A.body[m] >= ps->ncorpse || ps->corpse[A.body[m]].claimed != m + 1) { /* the nearest body nobody is seeing to */
                A.body[m] = -1;
                for (int k = 0; k < ps->ncorpse && A.body[m] < 0; k++) /* (his body moved in the list: the same one) */
                    if (ps->corpse[k].claimed == m + 1) A.body[m] = k;
                if (A.body[m] >= 0) goto have;
                f32 bd = 1e9f;
                for (int k = 0; k < ps->ncorpse; k++) {
                    if (!ps->corpse[k].revive || ps->corpse[k].claimed) continue;
                    f32 d = v3_dist_xz(ps->corpse[k].a.pos, pd->a.pos);
                    if (v3_dist_xz(ps->corpse[k].a.pos, A.pos) < AMB_REACH && fabsf(ps->corpse[k].a.pos.y - A.pos.y) < 12.0f && d < bd) {
                        bd = d;
                        A.body[m] = k;
                    }
                }
                A.work[m] = 0, A.said[m] = 0;
                if (A.body[m] >= 0) ps->corpse[A.body[m]].claimed = (u8)(m + 1);
            }
        have:
            if (A.body[m] < 0) { /* all done: back to the ambulance */
                Vec3 s = v3_cross(A.fwd, v3(0, 1, 0));
                pd->goal = v3_add(A.pos, v3_scale(s, m ? 3.2f : -3.2f));
                if (v3_dist_xz(pd->a.pos, pd->goal) < 2.0f) { pd->active = 0; A.med[m] = -1; } /* (in he gets) */
                continue;
            }
            Vec3 bp = ps->corpse[A.body[m]].a.pos;
            Vec3 tw = v3_sub(pd->a.pos, bp);
            f32 tl = sqrtf(tw.x * tw.x + tw.z * tw.z) + 1e-3f;
            pd->goal = v3_add(bp, v3(tw.x / tl * 1.3f, 0, tw.z / tl * 1.3f)); /* beside the body */
            if (v3_dist_xz(pd->a.pos, pd->goal) < 1.5f) { /* at the body: "clear!" ... ZAP ... he lives */
                pd->a.yaw = atan2f(-(bp.z - pd->a.pos.z), bp.x - pd->a.pos.x);
                pd->a.aim = 0.8f; /* (the arms out: the paddles) */
                A.work[m] += dt;
                if (!A.said[m]) {
                    A.said[m] = 1;
                    if (A.clear) speech_say(sx, vb_pick(A.clear, (u32)(p->now * 13) + m), 1.4f, 1.0f, 0, i, 1);
                }
                if (A.said[m] == 1 && A.work[m] >= ZAP_AT) {
                    A.said[m] = 2;
                    A.flash[m] = 0.25f;
                    if (A.zap) {
                        f32 d = v3_dist_xz(bp, me), v = CLAMP(1.2f - d / 90.0f, 0.15f, 1.0f);
                        snd_play(A.zap, v, 1.0f, 0, 0);
                    }
                }
                if (A.work[m] >= ZAP_T) {
                    pd->a.aim = 0;
                    int k = A.body[m], np = ps->ncorpse;
                    int who = peds_revive(ps, p->w, k);
                    if (who >= 0) {
                        if (A.ok && speech_free(sx)) speech_say(sx, vb_pick(A.ok, (u32)(p->now * 7)), 1.2f, 1.0f, 0, i, 0);
                        if (A.t_amb) LOG("ambulance: ped %d lives again (%d bodies left)", who, ps->ncorpse);
                        /* (the last corpse moved into slot k: whoever was going to it follows) */
                        for (int o = 0; o < 2; o++) if (A.body[o] == np - 1) A.body[o] = k;
                    } else {
                        ps->corpse[k].revive = 0; /* (no room for him: leave him) */
                    }
                    A.body[m] = -1;
                }
            }
        }
        if (!busy || A.med[0] + A.med[1] == -2 || A.t > 80.0f) { /* both back in (or gone): off it drives, away from him */
            for (int m = 0; m < 2; m++)
                if (A.med[m] >= 0) { ps->p[A.med[m]].active = 0; A.med[m] = -1; }
            for (int k = 0; k < ps->ncorpse; k++) ps->corpse[k].claimed = 0;
            int bk = -1; /* more bodies about (he killed all over the place): on to the next one */
            f32 bd = 140.0f;
            for (int k = 0; k < ps->ncorpse && A.stops < 4; k++) {
                f32 d = v3_dist_xz(ps->corpse[k].a.pos, A.pos);
                if (ps->corpse[k].revive && d < bd && v3_dist_xz(ps->corpse[k].a.pos, me) < 160.0f) bd = d, bk = k;
            }
            if (bk >= 0 && traffic_goto(p->traffic, p->w, A.ti, ps->corpse[bk].a.pos)) {
                A.stops++;
                A.body_at = ps->corpse[bk].a.pos;
                A.st = A_DRIVE;
                A.t = 0;
                LOG("ambulance: on to more bodies at %.0f %.0f", A.body_at.x, A.body_at.z);
                break;
            }
            traffic_goal_off(p->traffic, A.ti); /* on it drives, an ordinary car in the traffic again */
            A.st = A_IDLE;
            A.cool_t = 20.0f; /* (19-12: 40 -> 20) */
            LOG("ambulance: done, driving off");
        }
        break;
    }
    }
    { /* the driver at the wheel (a white figure) while it is near him */
        const CarVis *cv = carvis_get(A.vis);
        int want = alive && cv && v3_dist_xz(A.pos, me) < DRV_NEAR;
        if (A.drv >= 0) {
            Ped *dp = &ps->p[A.drv];
            if (!dp->active || !dp->seated || dp->state != PED_WALK) {
                if (dp->active && dp->seated && dp->state != PED_WALK) dp->seated = 0; /* (shot: falls out of it) */
                if (A.t_amb) LOG("ambulance: driver %d left his seat (active %d seated %d state %d hp %d)", A.drv, dp->active, dp->seated, dp->state, dp->hp);
                A.drv = -1;
            } else if (!want) drop_driver(ps);
        }
        if (want && A.drv < 0 && (A.look_t -= dt) <= 0) {
            A.look_t = 1.0f;
            A.drv = peds_spawn_amb_driver(ps, A.pos, atan2f(-A.fwd.z, A.fwd.x));
            if (A.t_amb) LOG("ambulance: driver in his seat (slot %d)", A.drv);
        }
        if (A.drv >= 0) {
            Ped *dp = &ps->p[A.drv];
            dp->a.pos = v3_add(v3_add(carvis_seat(cv, &A.m), v3(0, DRV_DROP, 0)), v3_scale(A.fwd, DRV_FWD)); /* (19-12: the brick car's seat (from the
                                                                                                   * chassis) lay inside the white box - forward, behind the wheel) */
            dp->a.yaw = atan2f(-A.fwd.z, A.fwd.x);
        }
    }
    /* the siren: on the way there */
    int siren = A.st == A_DRIVE && alive && sx->siren;
    if (siren) {
        f32 d = v3_dist_xz(A.pos, me), v = 0.45f * MAX(0.0f, 1.0f - d / 220.0f);
        if (A.ch < 0 || !snd_playing(A.ch)) A.ch = snd_play(sx->siren, v, 0.8f, 0, 1);
        snd_set(A.ch, v, 0.8f, 0);
    } else if (A.ch >= 0) {
        snd_stop(A.ch);
        A.ch = -1;
    }
    for (int m = 0; m < 2; m++) if (A.flash[m] > 0) A.flash[m] -= dt;
}

int ambulance_at(Vec3 *at) { (void)at; return 0; } /* (19-12: it is in the traffic now - the others see it there) */

void ambulance_set_zap(const Sound *s) {
    A.zap = s;
    A.clear = vb_set("voices_tts/amb_%d.bra", 4);
    A.ok = vb_set("voices_tts/ambok_%d.bra", 4);
}

void ambulance_draw(const Play *p) { (void)p; } /* (the car: traffic_draw; the lights: ambulance_glow) */

void ambulance_glow(const Play *p) {
    const CarVis *cv = carvis_get(A.vis);
    if (!cv) return;
    if (A.st == A_DRIVE || A.st == A_OUT) { /* the blue lights flash by turns */
        Mat4 bm = carvis_body_xf(cv, &A.m);
        int k = fmodf((f32)p->now * 5.0f, 1.0f) < 0.5f;
        atmos_glow(m4_point(&bm, v3(-3.65f, 5.6f, k ? 1.0f : -1.0f)), 2.4f, 1.0f);
    }
    for (int i = 0; i < 2; i++) /* the defibrillator's flash */
        if (A.flash[i] > 0 && A.med[i] >= 0) {
            const Ped *pd = &p->peds->p[A.med[i]];
            Vec3 f = v3(cosf(pd->a.yaw), 0, -sinf(pd->a.yaw));
            atmos_glow(v3_add(pd->a.pos, v3(f.x * 1.0f, 0.9f, f.z * 1.0f)), 3.5f * A.flash[i] / 0.25f, 1.0f);
        }
}
