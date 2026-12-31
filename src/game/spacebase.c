/* The space base under the island (game side): three of LEGO Racers' space cars stand parked in the cavern - real
 * cars he can take (they used to drive round in a circle as decoration only). Round 57: the hovering spaceship (dp_def,
 * up on the Ice Planet since round 55g) patrols slowly in a big ring over the whole planet, humming, and shoots laser
 * bolts at enemies it sees (spacebase_ufo_enemy - Blacktron later) as it flies on. It can't be hurt.
 * The cavern itself is built by worldgen (ug_* / space_base). */
#include "spacebase.h"
#include "carvis.h"
#include "spaceship.h"
#include "../platform/platform.h"

static f32 g_ufo_s = -1.0f;
static f32 g_ufo_cool;
static int g_ufo_ch = -1;
#define UFO_RING 0.78f   /* x the planet's radius */
#define UFO_UP 26.0f     /* over the planet's top (round 58: 75 -> 26 - up there the snow storm hid it) */
#define UFO_SPEED 9.1f   /* units/s round the ring (round 58e: 13 -> 9.1, 30 % slower) */
#define UFO_SEE 85.0f    /* it spots enemies this far away (round 58e: 170 -> 85 - it shot Blacktron across the planet) */
#define UFO_COOL 2.2f    /* seconds between its shots (round 58: 0.9 shot every Blacktron raid down at once) */

/* who the patrolling UFO shoots at: on the Ice Planet, people out to hurt Redbeard (attacking, berserk, brawling) -
 * Blacktron (coming) goes here too */
int spacebase_ufo_enemy(const Peds *ps, int i) {
    const Ped *pd = &ps->p[i];
    if (!pd->active || pd->state == PED_DEAD || pd->a.pos.y < 300.0f || peds_loyal(ps, i)) return 0;
    if (pd->raider >= 3) return 1; /* round 58: Blacktron (roaming, storming the base) */
    return pd->hostile || pd->berserk || pd->brawl_t > 0;
}

int spacebase_tunnel(const World *w, Vec3 p, f32 before, f32 *floor_y, f32 *across, Vec3 *side) {
    if (w->ug_r <= 0 || w->ug_cov <= 0) return 0;
    Vec3 ab = v3_sub(w->ug_rb, w->ug_ra), ap = v3_sub(p, w->ug_ra);
    f32 l = sqrtf(ab.x * ab.x + ab.z * ab.z);
    if (l < 1.0f) return 0;
    Vec3 d = v3(ab.x / l, 0, ab.z / l);
    f32 along = ap.x * d.x + ap.z * d.z;
    *side = v3(-d.z, 0, d.x);
    *across = ap.x * side->x + ap.z * side->z;
    *floor_y = w->ug_ra.y + ab.y * CLAMP(along / l, 0.0f, 1.0f);
    return along > w->ug_cov * l - before && along < l && fabsf(*across) < UG_HALF + 1.0f && p.y < *floor_y + UG_TOP && p.y > *floor_y - 6.0f;
}
int spacebase_underground(const World *w, Vec3 p) {
    if (world_dungeon(w, p)) return 1; /* 16-12: the dungeon too (below the sea level: no drowning, no swimming) */
    if (w->ug_r <= 0) return 0;
    Vec3 d = v3_sub(p, w->ug_c);
    if (d.x * d.x + d.z * d.z < (w->ug_r + 4.0f) * (w->ug_r + 4.0f) && p.y < w->ug_c.y + 40.0f) return 1;
    Vec3 ab = v3_sub(w->ug_rb, w->ug_ra), ap = v3_sub(p, w->ug_ra);
    f32 l2 = ab.x * ab.x + ab.z * ab.z, t = l2 > 0 ? (ap.x * ab.x + ap.z * ab.z) / l2 : 0;
    if (t < -0.05f || t > 1.05f) return 0;
    f32 ex = ap.x - ab.x * t, ez = ap.z - ab.z * t;
    return ex * ex + ez * ez < 16.0f * 16.0f && p.y < w->ug_ra.y + 4.0f;
}

void spacebase_update(Play *p, f32 dt) {
    World *w = p->w;
    double now = p->now;
    if (w->ug_r > 0) { /* the space base */
        if (g_ufo_s < 0) /* first time */
            g_ufo_s = w->ufo_inst > 0 ? v3_len(v3(w->inst[w->ufo_inst].xf.m[0], w->inst[w->ufo_inst].xf.m[1], w->inst[w->ufo_inst].xf.m[2])) : 0;
        for (int k = 0; k < w->ndish; k++) { /* round 57: the Ice Planet's satellite dishes turn round */
            f32 yaw = (f32)now * (0.5f + 0.13f * k) + k * 2.1f, sc = w->dish_s[k], c = cosf(yaw) * sc, sn = sinf(yaw) * sc;
            Vec3 o = w->dish_c[k], q = v3_sub(w->dish_p[k], v3((c * o.x + sn * o.z) / sc, 0, (-sn * o.x + c * o.z) / sc));
            Mat4 xf = {{c, 0, -sn, 0, 0, sc, 0, 0, sn, 0, c, 0, q.x, q.y, q.z, 1}};
            w->inst[w->dish_inst[k]].xf = xf;
        }
        if (w->ufo_inst > 0 && g_ufo_s > 0 && w->planet_r > 0) { /* round 57: the spaceship patrols in a ring over the planet */
            f32 R = w->planet_r * UFO_RING, an = (f32)now * (UFO_SPEED / R) + 2.0f;
            Vec3 c = v3(w->planet_c.x + cosf(an) * R, w->planet_c.y + w->planet_r * 0.0f + UFO_UP + 3.0f * sinf((f32)now * 0.7f),
                        w->planet_c.z + sinf(an) * R);
            if (TESTENV("BRW_UFO_AT")) { /* (test: it waits over this point - x,z) */
                f32 x, z;
                if (sscanf(TESTENV("BRW_UFO_AT"), "%f,%f", &x, &z) == 2) c.x = x, c.z = z;
            }
            /* its nose along the flight (the model lies diagonally: the nose at model (-1, 0, 1), the fins at the other end) */
            Vec3 f = v3(-sinf(an), 0, cosf(an));
            f32 yaw = atan2f(-f.z, f.x) + 2.3561945f, cy = cosf(yaw) * g_ufo_s, sy = sinf(yaw) * g_ufo_s;
            Mat4 xf = {{cy, 0, -sy, 0, 0, g_ufo_s, 0, 0, sy, 0, cy, 0, c.x, c.y, c.z, 1}};
            w->inst[w->ufo_inst].xf = xf;
            w->inst[w->ufo_inst].pos = c;
            w->ufo_pos = c;
            /* lasers at the nearest enemy it can see, two bolts from under its wings, while it flies on */
            if ((g_ufo_cool -= dt) <= 0) {
                int best = -1;
                f32 bd = UFO_SEE;
                for (int i = 0; i < MAX_PEDS; i++) {
                    if (!spacebase_ufo_enemy(p->peds, i)) continue;
                    f32 d = v3_len(v3_sub(p->peds->p[i].a.pos, c));
                    if (d < bd && world_raycast(w, v3_sub(c, v3(0, 4.0f, 0)), v3_add(p->peds->p[i].a.pos, v3(0, 2.0f, 0))) >= 0.98f) bd = d, best = i;
                }
                if (best >= 0) {
                    Vec3 t = v3_add(p->peds->p[best].a.pos, v3(0, 2.0f, 0)), sd = v3(f.z, 0, -f.x);
                    for (int g = -1; g <= 1; g += 2) {
                        Vec3 from = v3_add(v3_sub(c, v3(0, 3.0f, 0)), v3_scale(sd, g * 6.0f));
                        ship_bolt(p, from, v3_sub(t, from), 1);
                    }
                    g_ufo_cool = UFO_COOL;
                    if (TESTENV("BRW_LOGUFO")) LOG("ufo: fires at ped %d (%.0f away)", best, bd);
                } else g_ufo_cool = 0.25f;
            }
            /* its sound: the space flyer hum, louder near it */
            const Sound *hum = ship_hum();
            f32 d = v3_len(v3_sub(c, p->eye)), vol = d < 240.0f ? 0.9f * powf(1.0f - d / 240.0f, 1.3f) : 0.0f;
            if (vol > 0.01f && hum) {
                if (g_ufo_ch < 0 || !snd_playing(g_ufo_ch)) g_ufo_ch = snd_play(hum, vol, 0.62f, 0, 1);
                else snd_set(g_ufo_ch, vol, 0.62f, 0);
            } else if (g_ufo_ch >= 0) {
                snd_stop(g_ufo_ch);
                g_ufo_ch = -1;
            }
        }
    }
}

void spacebase_draw(const Play *p) { (void)p; } /* (the parked space cars are drawn with the other parked cars) */

/* the three space cars, parked between the base and the round road near the tunnel (put back when one is missing -
 * after a restart, or when he drove off with it and it was cleared away) */
void spacebase_park_cars(const World *w, PlayerState *pl) {
    static const char *pre[] = {"ap", "cc", "nh"};
    if (w->ug_r <= 0) return;
    /* round 58: side by side at the player's spot (-1644, -277) = C+(38,-25), noses to the middle */
    Vec3 mid = v3(w->ug_c.x + 38.0f, w->ug_c.y + 0.1f, w->ug_c.z - 25.0f);
    Vec3 f = v3_norm(v3(w->ug_c.x - mid.x, 0, w->ug_c.z - mid.z)), sd = v3(f.z, 0, -f.x);
    f32 yaw = atan2f(-f.z, f.x); /* (forward = (cos, 0, -sin)) */
    for (int k = 0; k < 3; k++) {
        int vis = carvis_find(pre[k]);
        if (vis < 0 || pl->nparked >= MAX_PARKED - 1) continue;
        Vec3 pos = v3_add(mid, v3_scale(sd, (f32)(k - 1) * 7.5f));
        int there = 0;
        for (int i = 0; i < pl->nparked; i++) there |= v3_len(v3_sub(pl->parked[i].pos, pos)) < 4.0f;
        if (there) continue;
        pl->parked[pl->nparked++] = (Parked){vis, pos, yaw, 0, 0, 0, 0, 0, {0}, 1};
    }
}
