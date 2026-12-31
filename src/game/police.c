/* The police: Redbeard kills 20 people (or robs a shop) and two police cars come after him. They drive along the
 * roads (path finding on the road graph), stop when he stands still and the officers get out and shoot; drive off
 * and they get back in and follow with the siren going. Blow them up or get away and it is over. */
#include <stdio.h>
#include <string.h>

#include "police.h"
#include "blocktext.h"
#include "speech.h"
#include "../asset/meshbuild.h"
#include "../platform/platform.h"
#include "../render/render.h"
#include "atmos.h"
#include "carbuild.h"
#include "carvis.h"
#define POLICE_LOSE 330.0f /* he got away: this far from a police car (and its officers) - 220 until round 38 (+50 %) */

#define NPOL POLICE_CARS
typedef struct { Car car; int active, hp, state, cop[2], wp; f32 burn_t; f32 shout_t, stuck_t, lost_t, empty_t, path_t, roll; } PoliceCar; /* state 0 driving, 1 out shooting */
static PoliceCar P[NPOL];
static f32 g_wanted_t; /* seconds since the police came ("POLITI!" shows for 20 s) */
static int g_wanted, g_kills_base;
static Model *g_polcar;
static int g_polvis = -1; /* 14-12: the police car is a brick car (carbuild_make_police) - it can be stolen and driven */
static f32 g_pull_t;     /* he sits still in his car next to an officer: dragged out after a moment */
static int t_police; /* test: BRW_POLICE=1 calls them at once (and logs) */

/* path finding on the road graph (World.rnode/rlink): the node nearest to p */
int police_road_nearest(const World *w, Vec3 p) {
    int best = -1;
    f32 bd = 1e18f;
    for (int i = 0; i < w->nrnode; i++) {
        f32 dx = w->rnode[i].x - p.x, dz = w->rnode[i].z - p.z, d = dx * dx + dz * dz;
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

int police_road_next(const World *w, int a, int b) {
    static short par[1024], q[1024];
    int n = w->nrnode;
    if (a < 0 || b < 0 || n > 1024) return -1;
    if (a == b) return b;
    for (int i = 0; i < n; i++) par[i] = -1;
    int qh = 0, qt = 0;
    q[qt++] = (short)a;
    par[a] = (short)a;
    while (qh < qt && par[b] < 0) {
        int u = q[qh++];
        for (int k = 0; k < w->rnlink[u]; k++) {
            int v = w->rlink[u][k];
            if (par[v] < 0) { par[v] = (short)u; q[qt++] = (short)v; }
        }
    }
    if (par[b] < 0) return -1;
    int path[1024], np = 0; /* b back to a */
    for (int v = b; v != a && np < 1024; v = par[v]) path[np++] = v;
    return path[MAX(0, np - 3)]; /* 2-3 nodes along from a (path[np-1] is the first step) */
}

static Model *make_police_car(Arena *a) { /* white body, black doors with POLICE, blue windscreen, blue light on the roof */
    MeshBuilder mb;
    if (!mb_begin(&mb, a, 8.0f)) return NULL;
    mb_box(&mb, v3(-4.0f, 0.7f, -2.0f), v3(4.0f, 1.3f, 2.0f), 0x1b1b1b);           /* chassis */
    mb_box(&mb, v3(-4.3f, 1.3f, -2.2f), v3(4.3f, 2.7f, 2.2f), 0xF4F4F4);           /* body */
    mb_box(&mb, v3(2.2f, 2.7f, -2.2f), v3(4.3f, 3.0f, 2.2f), 0xF4F4F4);            /* bonnet */
    for (int s = -1; s <= 1; s += 2) {
        mb_box(&mb, v3(-1.8f, 1.4f, s * 2.2f - (s > 0 ? 0 : 0.08f)), v3(1.8f, 2.6f, s * 2.2f + (s > 0 ? 0.08f : 0)), 0x1b1b1b); /* door */
        /* white letters, read from outside (21-12: in the chosen language - block_text) */
        block_text(&mb, "POLICE", v3(0, 1.7f + 2.5f * 0.13f, s * 2.27f), v3((f32)s, 0, 0), v3(0, 0, (f32)s), 0.13f, 0.02f, 3.4f, 0xE8E6DC);
    }
    mb_box(&mb, v3(0.7f, 2.7f, -2.0f), v3(1.0f, 4.1f, 2.0f), 0x9ec4f0);            /* windscreen */
    mb_box(&mb, v3(-2.6f, 2.7f, -2.1f), v3(-2.3f, 4.1f, 2.1f), 0xF4F4F4);          /* roll bar */
    mb_box(&mb, v3(-2.6f, 4.1f, -2.1f), v3(1.0f, 4.4f, 2.1f), 0xF4F4F4);           /* roof */
    mb_box(&mb, v3(-1.2f, 4.4f, -0.6f), v3(-0.2f, 5.2f, 0.6f), 0x2060ff);          /* the blue light */
    mb_box(&mb, v3(4.3f, 1.6f, -1.9f), v3(4.45f, 2.2f, -1.1f), 0xF2CD37);          /* headlights */
    mb_box(&mb, v3(4.3f, 1.6f, 1.1f), v3(4.45f, 2.2f, 1.9f), 0xF2CD37);
    for (int k = 0; k < 4; k++) { /* wheels with white hubs */
        f32 x = (k & 1) ? 2.7f : -2.7f, z = (k & 2) ? 2.0f : -2.0f, zo = (k & 2) ? 0.9f : -0.9f;
        mb_box(&mb, v3(x - 0.85f, 0.0f, z - (k & 2 ? 0 : 0.9f)), v3(x + 0.85f, 1.7f, z + (k & 2 ? 0.9f : 0)), 0x1b1b1b);
        mb_box(&mb, v3(x - 0.35f, 0.5f, z + zo - 0.05f), v3(x + 0.35f, 1.2f, z + zo + 0.05f), 0xF4F4F4);
    }
    return mb_finish(&mb, "police car");
}

void police_init(Arena *a) {
    memset(P, 0, sizeof P);
    g_wanted = 0;
    g_wanted_t = 0;
    g_kills_base = 0;
    g_polvis = carbuild_make_police();
    g_polcar = g_polvis >= 0 ? NULL : make_police_car(a); /* (no brick library: the old box) */
    g_pull_t = 0;
    t_police = plat_getenv("BRW_POLICE") != NULL;
}

int police_update(Play *p, f32 dt) {
    World *w = p->w;
    Combat *cmb = p->cmb;
    Peds *peds = p->peds;
    Traffic *traffic = p->traffic;
    PlayerState *pl = p->pl;
    Sfx *sx = p->sfx;
    Vec3 me = p->me, cf = p->cam_fwd;
    int frame_no = p->frame, blown = 0;
    { /* the police: 20 dead and two police cars come; stand still and the officers get out and shoot,
       * drive and they follow with the siren going. Blow them up / get away and it's over. */
        { /* 19-12: never "the police are after you" for what happens down in the dungeon - its kills don't count */
            static int last_kills;
            if (world_dungeon(w, me)) g_kills_base += peds->kills - last_kills, peds->call_police = 0;
            last_kills = peds->kills;
        }
        int kills = peds->kills - g_kills_base;
        if (g_wanted) peds->call_police = 0; /* already on their way */
        if (!g_wanted && (kills >= 20 || peds->call_police || (t_police && frame_no == 40))) {
            peds->call_police = 0;
            int n = 0;
            for (int tries = 0; tries < 200 && n < NPOL; tries++) { /* where a traffic car is, 120-260 away: on a road */
                int k = (int)((tries * 7919u + (u32)frame_no) % (u32)(traffic->n ? traffic->n : 1));
                if (!traffic->n || !traffic->cars[k].active || traffic->cars[k].patrol || traffic->cars[k].tank) continue;
                f32 d = v3_len(v3_sub(traffic->cars[k].pos, me));
                if (d < (t_police ? 40.0f : 120.0f) || d > 260.0f) continue;
                memset(&P[n], 0, sizeof P[n]);
                car_spawn(&P[n].car, w, traffic->cars[k].pos, traffic->cars[k].fwd);
                traffic->cars[k].active = 0;
                P[n].active = 1;
                P[n].hp = 2; /* (3 until round 41) */
                P[n].burn_t = 0;
                P[n].cop[0] = P[n].cop[1] = -1;
                n++;
            }
            if (n) {
                g_wanted = 1;
                g_wanted_t = 0;
                /* (20-12: no "POLITIET ER EFTER DIG!" - the siren says it) */
                LOG("police: %d cars", n);
            }
        }
        int alive = 0;
        f32 near_siren = 1e9f;
        static f32 cops_out_t; /* officers on foot (or down): the siren stops after 10 s */
        int any_out = 0;
        for (int k = 0; k < NPOL; k++)
            if (P[k].active && (P[k].state == 1 || P[k].cop[0] == -2 || P[k].cop[1] == -2)) any_out = 1;
        cops_out_t = any_out ? cops_out_t + dt : 0;
        for (int k = 0; k < NPOL && g_wanted; k++) {
            PoliceCar *pc = &P[k];
            if (!pc->active) continue;
            if (pc->burn_t > 0 && (pc->burn_t -= dt) <= 0) pc->hp = 0; /* on fire (the flamethrower): the bang */
            if (pc->hp <= 0) { /* blown up */
                pc->active = 0;
                combat_explode(cmb, pc->car.pos);
                snd_play(sx->boom, 1.0f, 0.8f, 0, 0);
                blown++;
                continue;
            }
            alive++;
            Vec3 d = v3_sub(me, pc->car.pos);
            f32 dl = sqrtf(d.x * d.x + d.z * d.z) + 1e-3f;
            int still = pl->in_car ? fabsf(pl->car.speed) < 4.0f : 1;
            for (int c = 0; c < 2; c++) /* officers who died */
                if (pc->cop[c] >= 0 && (!peds->p[pc->cop[c]].active || !peds->p[pc->cop[c]].cop || peds->p[pc->cop[c]].state == PED_DEAD)) pc->cop[c] = -2;
            if (pc->state == 0) {
                CarInput ci = {0};
                Vec3 f = car_forward(&pc->car), r = v3(-f.z, 0, f.x);
                /* along the roads (path finding on the road graph) - straight at him when close; the second car
                 * pulls up beside the first, not on top of it */
                Vec3 wp = (k & 1) ? v3_add(me, v3(-d.z / dl * 9.0f, 0, d.x / dl * 9.0f)) : me;
                if (w->nrnode && dl > 35.0f) {
                    pc->path_t -= dt;
                    if (pc->path_t <= 0) {
                        pc->path_t = 0.5f;
                        int a = police_road_nearest(w, pc->car.pos);
                        Vec3 da = v3_sub(w->rnode[a], pc->car.pos);
                        /* off the road: get onto it first; on it: the next nodes towards him */
                        pc->wp = da.x * da.x + da.z * da.z > 22.0f * 22.0f ? a : police_road_next(w, a, police_road_nearest(w, me));
                    }
                    if (pc->wp >= 0) wp = w->rnode[pc->wp];
                    Vec3 dd = v3_sub(wp, pc->car.pos);
                    if (dd.x * dd.x + dd.z * dd.z < 8.0f * 8.0f) pc->path_t = 0; /* there: the next ones */
                }
                Vec3 dw = v3_sub(wp, pc->car.pos);
                f32 dwl = sqrtf(dw.x * dw.x + dw.z * dw.z) + 1e-3f;
                f32 side = (dw.x * r.x + dw.z * r.z) / dwl, ahead = (dw.x * f.x + dw.z * f.z) / dwl;
                ci.steer = CLAMP(side * 2.5f, -1.0f, 1.0f);
                if (ahead < -0.2f) ci.steer = side >= 0 ? 1.0f : -1.0f;
                ci.throttle = dl > 18.0f ? (dl > 60.0f ? 1.0f : 0.7f) : 0.0f;
                ci.brake = dl < 14.0f;
                pc->stuck_t = fabsf(pc->car.speed) < 2.0f && ci.throttle > 0 ? pc->stuck_t + dt : 0;
                if (pc->stuck_t > 1.5f) { ci.throttle = -1.0f; ci.steer = -ci.steer; } /* reverse out of it */
                if (pc->stuck_t > 3.0f) { pc->stuck_t = 0; pc->lost_t += 3.0f; }
                pc->lost_t = MAX(0.0f, pc->lost_t - dt * 0.5f);
                if (pc->lost_t > 7.0f || dl > POLICE_LOSE + 30.0f) { /* hopelessly stuck / far behind: turns up on a road nearer him */
                    for (int k2 = 0; k2 < traffic->n; k2++) {
                        TrafficCar *tc = &traffic->cars[k2];
                        Vec3 e = v3_sub(tc->pos, me);
                        f32 el = sqrtf(e.x * e.x + e.z * e.z);
                        if (!tc->active || tc->patrol || tc->tank || el < 50.0f || el > 160.0f || (e.x * cf.x + e.z * cf.z) > 0) continue;
                        car_spawn(&pc->car, w, tc->pos, tc->fwd);
                        tc->active = 0;
                        pc->lost_t = 0;
                        break;
                    }
                }
                for (int s = 0; s < 2; s++) car_update(&pc->car, w, &ci, dt * 0.5f);
                pc->roll -= pc->car.speed * dt / 1.6f; /* (the wheels turn) */
                for (int k2 = 0; k2 < NPOL; k2++) { /* police cars never stand inside each other */
                    if (k2 == k || !P[k2].active) continue;
                    Vec3 e = v3_sub(pc->car.pos, P[k2].car.pos);
                    f32 el = sqrtf(e.x * e.x + e.z * e.z);
                    if (el < 8.0f) {
                        Vec3 push = el > 0.01f ? v3(e.x / el, 0, e.z / el) : v3(-d.z / dl, 0, d.x / dl);
                        pc->car.pos = v3_add(pc->car.pos, v3_scale(push, 8.0f - el));
                    }
                }
                near_siren = MIN(near_siren, dl);
                if (still && dl < 24.0f && (pc->cop[0] != -2 || pc->cop[1] != -2)) { /* he stopped: out they come */
                    pc->state = 1;
                    Vec3 s = v3_cross(car_forward(&pc->car), v3(0, 1, 0));
                    for (int c = 0; c < 2; c++)
                        if (pc->cop[c] != -2) {
                            pc->cop[c] = peds_spawn_cop(peds, v3_add(pc->car.pos, v3_scale(s, c ? 3.5f : -3.5f)), atan2f(-d.z, d.x));
                            if (pc->cop[c] < 0) pc->cop[c] = -2; /* (no free slot: counts as nobody - else the car hung in state 1) */
                        }
                }
            } else { /* the officers are out: back in when he drives off */
                pc->car.speed = 0;
                if (pl->in_car && !pl->heli && fabsf(pl->car.speed) < 3.0f) { /* 14-12: he sits still (or creeps) in a car: an officer drags him out */
                    int at = 0;
                    for (int c = 0; c < 2; c++)
                        if (pc->cop[c] >= 0 && peds->p[pc->cop[c]].state == PED_WALK && v3_len(v3_sub(peds->p[pc->cop[c]].a.pos, pl->car.pos)) < 9.0f) at = 1;
                    if (at) {
                        g_pull_t += dt;
                        if (g_pull_t > 1.2f) {
                            g_pull_t = 0;
                            pl->pulled_out = 1;
                            if (t_police) LOG("police: pulled him out of his car at frame %d", frame_no);
                        }
                    }
                }
                if (pl->in_car && !still && dl > 40.0f) {
                    for (int c = 0; c < 2; c++)
                        if (pc->cop[c] >= 0) { peds->p[pc->cop[c]].active = 0; pc->cop[c] = -1; }
                    pc->state = 0;
                }
                pc->shout_t -= dt;
                if (pc->shout_t <= 0) {
                    pc->shout_t = 4.0f + (f32)(frame_no % 5);
                    for (int c = 0; c < 2; c++)
                        if (pc->cop[c] >= 0 && sx->nvo[VG_POL][1] && v3_len(v3_sub(peds->p[pc->cop[c]].a.pos, me)) < 45.0f &&
                            speech_free(sx)) {
                            speech_say(sx, vb_pick(sx->vo[VG_POL][1], (u32)frame_no), 2.6f, 1.0f, 0, pc->cop[c], 0);
                            break;
                        }
                }
            }
            if (pl->in_car) { /* ramming a police car */
                Vec3 dd = v3_sub(pl->car.pos, pc->car.pos);
                f32 l = sqrtf(dd.x * dd.x + dd.z * dd.z);
                if (l < 7.5f && l > 0.01f && fabsf(dd.y) < 8.0f && !car_hops(&pl->car, pc->car.pos)) {
                    if (fabsf(pl->car.speed) > 20.0f) { pc->hp -= 2; pl->car.bump = MAX(pl->car.bump, fabsf(pl->car.speed)); pl->car.bump_car = 1; }
                    pl->car.pos = v3_add(pl->car.pos, v3_scale(dd, (7.5f - l) / l));
                    pl->car.speed *= 0.5f;
                }
            }
            for (int b = 0; b < 6; b++) /* explosions nearby */
                if (cmb->fx[b].t > 0 && cmb->fx[b].t < dt * 1.5f && cmb->fx[b].s >= 0.5f && v3_len(v3_sub(cmb->fx[b].p, pc->car.pos)) < 12.0f)
                    pc->hp -= 3; /* (real bangs only - not the dragon's little flame balls) */
            if (pc->cop[0] == -2 && pc->cop[1] == -2) pc->empty_t += dt; /* both officers down: the car is towed away later */
            int cops_near = 0;
            for (int c = 0; c < 2; c++)
                if (pc->cop[c] >= 0 && v3_len(v3_sub(peds->p[pc->cop[c]].a.pos, me)) < POLICE_LOSE - 30.0f) cops_near = 1;
            if (pc->empty_t > 25.0f || (dl > POLICE_LOSE && !cops_near)) { /* gone: empty for a while, or he got far away */
                for (int c = 0; c < 2; c++)
                    if (pc->cop[c] >= 0) { peds->p[pc->cop[c]].active = 0; pc->cop[c] = -1; }
                pc->active = 0;
            }
            if (t_police && frame_no % 60 == 0)
                LOG("police %d: %.0f %.1f %.0f speed %.0f dist %.0f state %d hp %d cops %d %d", k, pc->car.pos.x, pc->car.pos.y, pc->car.pos.z,
                    pc->car.speed, dl, pc->state, pc->hp, pc->cop[0], pc->cop[1]);
        }
        if (!pl->in_car) g_pull_t = 0;
        if (g_wanted) g_wanted_t += dt;
        for (int i = 0; i < MAX_STREET; i++) /* officers left far behind go home */
            if (peds->p[i].active && peds->p[i].cop == 1 && v3_len(v3_sub(peds->p[i].a.pos, me)) > POLICE_LOSE) peds->p[i].active = 0;
        if (g_wanted && !alive) { /* all police cars gone: free again */
            int cops = 0;
            for (int i = 0; i < MAX_STREET; i++) cops += peds->p[i].active && peds->p[i].cop == 1 && peds->p[i].state != PED_DEAD;
            if (!cops) {
                g_wanted = 0;
                g_kills_base = peds->kills;
                cmb->msg_t = 3.0f;
                snprintf(cmb->msg, sizeof cmb->msg, "[POLICE][X] YOU GOT AWAY FROM THE POLICE!");
            }
        }
        if (sx->siren && near_siren < 200.0f && cops_out_t < 10.0f) { /* da-du da-du, louder the closer they are */
            f32 v = 0.55f * (1.0f - near_siren / 200.0f);
            if (sx->ch_siren < 0 || !snd_playing(sx->ch_siren)) sx->ch_siren = snd_play(sx->siren, v, 1.0f, 0, 1);
            snd_set(sx->ch_siren, v, 1.0f, 0);
        } else if (sx->ch_siren >= 0) {
            snd_stop(sx->ch_siren);
            sx->ch_siren = -1;
        }
    }
    return blown;
}

void blue_lamps(const CarVis *cv, const Mat4 *car, f32 t) {
    if (!cv || !cv->nlamp) return;
    f32 c = fmodf(t * 1.6f, 1.0f), h = fmodf(c * 6.0f, 1.0f); /* two quick flashes on one side, then two on the other */
    if (fmodf(c, 0.5f) > 0.36f || h > 0.62f) return;
    Mat4 body = carvis_body_xf(cv, car);
    for (int i = c < 0.5f ? 0 : 1; i < cv->nlamp; i += 2) atmos_glow_blue(m4_point(&body, cv->lamp[i]), 3.6f);
}
void police_lamps(const Play *p) {
    const CarVis *cv = g_polvis >= 0 ? carvis_get(g_polvis) : NULL;
    for (int k = 0; k < NPOL && g_wanted && cv; k++) {
        if (!P[k].active) continue;
        Mat4 m = car_matrix(&P[k].car);
        blue_lamps(cv, &m, (f32)p->now + k * 0.3f);
    }
}
void police_draw(const Play *p) {
    double now = p->now;
    const CarVis *cv = g_polvis >= 0 ? carvis_get(g_polvis) : NULL;
    for (int k = 0; k < NPOL && g_wanted && (g_polcar || cv); k++) {
        if (!P[k].active) continue;
        Mat4 m = car_matrix(&P[k].car);
        if (cv) { /* the brick car (no driver in the seat: the officers are figures of their own) */
            carvis_spin(P[k].roll);
            carvis_draw_ex(cv, NULL, NULL, NULL, &m);
            carvis_spin(0);
        } else {
            r_draw_model(g_polcar, &m);
            if (fmodf((f32)now * 4.0f + k, 1.0f) < 0.5f) { /* the blue light flashes */
                Vec3 lp = m4_point(&m, v3(-0.7f, 5.4f, 0));
                atmos_glow_blue(lp, 2.2f);
            }
        }
        if (P[k].burn_t > 0) combat_flames(P[k].car.pos, (f32)now);
    }
}

int police_banner(void) { return g_wanted && g_wanted_t < 20.0f; }

int police_near(Vec3 p, f32 r) {
    for (int k = 0; k < NPOL; k++)
        if (P[k].active && v3_len(v3_sub(P[k].car.pos, p)) < r) return 1;
    return 0;
}

void police_push(const World *w, Vec3 c, f32 r, f32 dt) {
    for (int k = 0; k < NPOL; k++) {
        if (!P[k].active || P[k].hp <= 0) continue;
        Car *q = &P[k].car;
        Vec3 d = v3_sub(q->pos, c);
        f32 dl = sqrtf(d.x * d.x + d.z * d.z) + 1e-3f;
        if (dl > r || fabsf(d.y) > 6.0f) continue;
        Vec3 o = v3(d.x / dl, 0, d.z / dl), a = v3_add(q->pos, v3(0, 2.0f, 0));
        q->speed *= expf(-6.0f * dt), q->yaw += 3.0f * dt;
        if (q->on_ground) q->vy = 7.0f;
        if (world_raycast(w, a, v3_add(a, v3_scale(o, 4.0f))) >= 0.98f) q->pos.x += o.x * 26.0f * dt, q->pos.z += o.z * 26.0f * dt;
    }
}

void police_blast(Vec3 c, f32 r) {
    for (int k = 0; k < NPOL; k++)
        if (P[k].active && v3_len(v3_sub(P[k].car.pos, c)) < r) P[k].hp = 0;
}

int police_car(int k, Vec3 *pos) {
    if (k < 0 || k >= NPOL || !P[k].active) return 0;
    *pos = P[k].car.pos;
    return 1;
}

int police_scorch(Vec3 c, f32 r) { /* the lava: police cars in it burn */
    int n = 0;
    for (int k = 0; k < NPOL; k++)
        if (P[k].active && P[k].hp > 0 && P[k].burn_t <= 0 && v3_dist_xz(P[k].car.pos, c) < r && fabsf(P[k].car.pos.y - c.y) < 8.0f) P[k].burn_t = 1.6f, n++;
    return n;
}
void police_ignite(Vec3 a, Vec3 b) { /* the flamethrower's fire from a to b: police cars on it burn, then blow up */
    Vec3 d = v3_sub(b, a);
    f32 L = v3_len(d) + 1e-3f;
    for (int k = 0; k < NPOL; k++) {
        if (!P[k].active || P[k].hp <= 0 || P[k].burn_t > 0) continue;
        Vec3 q = v3_sub(v3_add(P[k].car.pos, v3(0, 2, 0)), a);
        f32 t = v3_dot(q, d) / L;
        if (t > -1.0f && t < L + 2.0f && v3_len(v3_sub(q, v3_scale(d, t / L))) < 3.6f + t * 0.07f) P[k].burn_t = 4.0f;
    }
}

void police_hit(int k, int dmg) {
    if (k >= 0 && k < NPOL && P[k].active) P[k].hp -= dmg;
}

int police_vis(void) { return g_polvis; }
int police_take(Vec3 hero, f32 range, Car *out) { /* (only a car standing still - the officers out, or left empty) */
    if (g_polvis < 0) return 0;
    int best = -1;
    f32 bd = range * range;
    for (int k = 0; k < NPOL; k++) {
        if (!P[k].active || P[k].burn_t > 0 || P[k].hp <= 0 || (P[k].state == 0 && (P[k].cop[0] != -2 || P[k].cop[1] != -2))) continue; /* (officers inside: not his) */
        Vec3 d = v3_sub(P[k].car.pos, hero);
        f32 dd = d.x * d.x + d.z * d.z;
        if (dd < bd && fabsf(d.y) < 4.0f) bd = dd, best = k;
    }
    if (best < 0) return 0;
    if (!out) return 1; /* (just asking: the hint) */
    *out = P[best].car;
    P[best].active = 0; /* (its officers stay on foot - still after him) */
    LOG("police: he took police car %d", best);
    return 1;
}
