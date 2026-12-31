#include "car.h"
#include <string.h>

/* Tuning (world units: a car is ~8 units long) */
#define NITRO_SPEED 3.5f /* round 69 (17-12: 5 was too fast) */
#define NITRO_ACCEL 3.0f
#define MAX_SPEED 49.0f /* (68 before round 30, 61 in round 30: -20 % more in round 31) */
#define MAX_REVERSE 30.0f
/* acceleration builds up: slow, heavy pull-away, strongest in the mid range, fading near top speed */
#define ACCEL_START 5.5f
#define ACCEL_MID 24.0f
#define BRAKE 140.0f
#define DRAG 0.6f      /* per second, proportional */
#define ROLL_FRICTION 12.0f
#define STEER_RATE 1.9f /* rad/s at low speed (2.4 until round 32) */
#define GRAVITY 70.0f
/* round 60: off a jump ramp: this vertical speed, forward at least JUMP_FWD (~10 over the lip, ~60 far) */
#define JUMP_UP 38.0f
#define JUMP_FWD 40.0f
#define JUMP_SPEED 32.0f
#define RADIUS 3.2f
#define STEP_UP 3.0f /* how far above the car we look for ground (ramps, curbs) */

void car_spawn(Car *c, const World *w, Vec3 pos, Vec3 fwd) {
    GroundHit g;
    f32 th;
    int roof = 0;
    if (w && pos.y != 0 && world_ground(w, pos.x, pos.z, pos.y + 3.0f, &g) && g.y > pos.y - 4.0f) {
        pos.y = g.y; /* a floor right where it stood (a bridge deck over the water, a car park): not the sea bed below */
    } else if (w && world_terrain_ex(w, pos.x, pos.z, &th, NULL, &roof) && !(roof && pos.y > 0.01f)) {
        pos.y = th; /* procedural terrain: stand on it, however high it is */
        if (th < w->sea_level && world_ground(w, pos.x, pos.z, w->sea_level + 20.0f, &g) && g.y > w->sea_level - 0.5f)
            pos.y = g.y; /* (under the sea: a bridge over it) */
    } else if (w && roof && world_ground(w, pos.x, pos.z, pos.y + 3.0f, &g)) {
        pos.y = g.y; /* in a tunnel: the floor, not the rock above */
    }
    else if (w && world_ground(w, pos.x, pos.z, pos.y + 10.0f, &g))
        pos.y = g.y;
    c->pos = v3_add(pos, v3(0, 0.5f, 0));
    c->yaw = atan2f(-fwd.z, fwd.x);
    c->speed = c->vy = 0;
    c->up = v3(0, 1, 0);
    c->on_ground = 0;
    c->air_time = 0;
    c->ground_vy = 0;
    c->surf = -1;
    c->stuck_t = 0;
    c->blocked = 0;
}

Vec3 car_forward(const Car *c) { return v3(cosf(c->yaw), 0, -sinf(c->yaw)); }

int car_hops(Car *c, Vec3 o) {
    f32 up = c->pos.y - o.y, dx = c->pos.x - o.x, dz = c->pos.z - o.z;
    if (c->on_ground || up < 1.8f) return 0;
    if (up > 3.6f || c->vy > 0 || dx * dx + dz * dz > 5.0f * 5.0f) return 1;
    c->vy = 17.0f; /* off the roof again, and on over it */
    if (fabsf(c->speed) < 16.0f) c->speed = c->speed < 0 ? -16.0f : 16.0f;
    return 2;
}

Mat4 car_matrix(const Car *c) {
    /* columns: model X = forward, model Y = up, model Z = forward x up */
    Vec3 up = c->up;
    Vec3 f = car_forward(c);
    f = v3_norm(v3_sub(f, v3_scale(up, v3_dot(f, up)))); /* tilt with the ground */
    Vec3 s = v3_cross(f, up);
    Mat4 m = {{f.x, f.y, f.z, 0, up.x, up.y, up.z, 0, s.x, s.y, s.z, 0, c->pos.x, c->pos.y, c->pos.z, 1}};
    return m;
}

void car_update(Car *c, const World *w, const CarInput *in, f32 dt) {
    f32 bm = (c->boost > 0 ? c->boost : 1.0f) * (c->pad_mul > 0 ? c->pad_mul : 1.0f), ks = c->k_speed > 0 ? c->k_speed : 1.0f, ka = c->k_accel > 0 ? c->k_accel : 1.0f;
    if (c->nitro) ks *= NITRO_SPEED, ka *= NITRO_ACCEL; /* round 69: the nitro turbo (five times as fast) */
    f32 max_speed = MAX_SPEED * ks * bm;
    /* longitudinal: gas and brake / reverse also work in the air (a jump, off a ramp) - unrealistic, but the player
     * expects the car to answer; rolling friction, handbrake and jumping only on the ground */
    if (in->throttle > 0.05f) {
        f32 s = CLAMP(c->speed / (MAX_SPEED * ks * 0.66f), 0.0f, 1.0f);
        f32 accel = ACCEL_START + (ACCEL_MID - ACCEL_START) * s * (2.0f - s); /* ease-out curve */
        f32 knee = max_speed * 0.74f; /* (relative to the top speed: it was 50 with a top of 68) */
        accel *= 1.0f - 0.6f * CLAMP((c->speed - knee) / (max_speed - knee), 0.0f, 1.0f);
        accel *= bm * ka;
        c->speed += (c->speed < 0 ? BRAKE : accel) * in->throttle * dt;
    } else if (in->throttle < -0.05f) {
        c->speed += (c->speed > 0 ? BRAKE : ACCEL_MID * 0.5f) * in->throttle * dt;
    } else if (c->on_ground) {
        f32 f = ROLL_FRICTION * dt;
        c->speed = fabsf(c->speed) < f ? 0 : c->speed - (c->speed > 0 ? f : -f);
    }
    if (c->on_ground) {
        if (in->brake) c->speed *= 1.0f - CLAMP(3.0f * dt, 0, 1);
        if (in->jump) {
            c->vy = JUMP_SPEED * (c->jump_boost > 0 ? c->jump_boost : 1.0f);
            c->on_ground = 0;
        }
    }
    c->speed -= c->speed * DRAG * dt * 0.1f;
    c->speed = CLAMP(c->speed, -MAX_REVERSE, max_speed);

    /* steering: full at low speed, softer at top speed, reversed when backing up */
    f32 sf = fabsf(c->speed);
    if (sf > 0.5f) {
        f32 k = STEER_RATE * CLAMP(sf / 15.0f, 0.0f, 1.0f) * (1.0f - 0.45f * sf / max_speed); /* (the boosted top: speed power-up still steers) */
        if (in->brake) k *= 1.6f; /* handbrake turn */
        c->yaw -= in->steer * k * dt * (c->speed < 0 ? -1.0f : 1.0f) * (c->on_ground ? 1.0f : 0.4f);
    }

    /* move */
    Vec3 fwd = car_forward(c);
    Vec3 old = c->pos;
    c->vy -= GRAVITY * dt;
    c->pos = v3_add(c->pos, v3(fwd.x * c->speed * dt, c->vy * dt, fwd.z * c->speed * dt));

    /* walls: sphere around the car body */
    Vec3 body = v3_add(c->pos, v3(0, RADIUS + 0.5f, 0)), pn;
    int touching = c->blocked;
    c->blocked = 0;
    if (world_push_sphere(w, &body, RADIUS, 0.7f, &pn)) {
        touching = 1;
        c->pos = v3_sub(body, v3(0, RADIUS + 0.5f, 0));
        pn.y = 0;
        pn = v3_norm(pn);
        f32 into = -v3_dot(fwd, pn);
        if (into > 0.3f && fabsf(c->speed) > 10.0f) c->bump = MAX(c->bump, fabsf(c->speed) * into);
        if (into > 0) c->speed *= 1.0f - into * CLAMP(9.0f * dt, 0.0f, 1.0f); /* scrape along, slow down quickly but softly */
    }

    /* floor */
    GroundHit g;
    int was_ground = c->on_ground;
    c->on_ground = 0;
    if (world_ground(w, c->pos.x, c->pos.z, c->pos.y + STEP_UP, &g)) {
        f32 snap = was_ground ? 1.2f : 0.0f; /* stick to the road over small bumps */
        if (c->pos.y <= g.y + snap && c->vy <= 0.5f) {
            /* how fast the ground lifted us this step: on a ramp this becomes the launch speed */
            /* a sudden step (curb, kerb of a lot) is not a ramp: only smooth slopes count */
            f32 rise = g.y - old.y, run = fabsf(c->speed) * dt + 1e-4f;
            f32 gvy = (dt > 0 && rise / run < 1.2f) ? rise / dt : 0.0f;
            c->ground_vy = was_ground ? c->ground_vy + (gvy - c->ground_vy) * 0.5f : 0;
            c->pos.y = g.y;
            c->vy = 0;
            c->on_ground = 1;
            c->surf = g.surf;
            c->up = v3_norm(v3_add(v3_scale(c->up, 0.8f), v3_scale(g.n, 0.2f)));
            /* gravity along the slope: steep hills slow you down (and roll you back), never a dead stop */
            { /* g * sin(slope) along the car; gentle road gradients (< 0.1) hardly count */
                f32 sl = fwd.x * g.n.x + fwd.z * g.n.z, m = MAX(0.0f, fabsf(sl) - 0.15f);
                /* driving UP a hill (gas towards the top): fun over realism - most of the pull is gone and a climbing
                 * boost helps from a standstill, so even steep hills are climbed in a few seconds (flat roads unchanged) */
                int up_fwd = in->throttle > 0.3f && sl < -0.02f, up_rev = in->throttle < -0.3f && sl > 0.02f;
                if (up_fwd || up_rev) {
                    m *= 0.2f;
                    if (fabsf(c->speed) < 40.0f)
                        c->speed += (up_fwd ? 1.0f : -0.6f) * 26.0f * MIN(1.0f, fabsf(sl) * 3.0f) * fabsf(in->throttle) * dt;
                }
                c->speed += GRAVITY * (sl < 0 ? -m : m) * dt;
            }
        }
    } else if (was_ground && c->pos.y > old.y - 0.01f) {
        /* no floor ahead at all (edge of the world): keep the old position */
    }
    if (was_ground && !c->on_ground && c->ground_vy > 4.0f) {
        c->vy = c->ground_vy * 1.1f; /* fly off the end of a ramp */
        c->ground_vy = 0;
    }
    if (was_ground && !c->on_ground && c->surf >= 0 && c->surf < w->nsurf && !strcmp(w->surf_names[c->surf], "jump") && c->speed > 12.0f)
    { /* round 60: off the jump ramp's top (surface "jump"): a big flying leap - up, and forward at least JUMP_FWD */
        c->vy = MAX(c->vy, JUMP_UP); /* (always the full leap - a small child drives up slowly too) */
        if (c->speed < JUMP_FWD) c->speed = JUMP_FWD;
    }
    /* stuck: gas held, hardly moving and really pressed against something (a wall, a house, another car - not just a
     * slow start or a hill): after a moment a short extra push in the direction he wants, until it moves normally */
    if (c->on_ground && fabsf(in->throttle) > 0.5f && fabsf(c->speed) < 3.0f && touching) c->stuck_t += dt;
    else if (fabsf(c->speed) > 8.0f || fabsf(in->throttle) < 0.2f) c->stuck_t = 0;
    if (c->stuck_t > 0.35f && fabsf(c->speed) < 18.0f) {
        c->speed += (in->throttle > 0 ? 1.0f : -1.0f) * 45.0f * dt;
        if (touching) { /* and a little away from what holds it */
            Vec3 f = car_forward(c);
            c->pos = v3_add(c->pos, v3_scale(f, (in->throttle > 0 ? 1.0f : -1.0f) * 1.5f * dt));
        }
        if (c->stuck_t > 2.5f) c->stuck_t = 0; /* (give up for a moment - no endless shove) */
    }
    if (c->on_ground)
        c->air_time = 0;
    else {
        c->air_time += dt;
        c->up = v3_norm(v3_add(v3_scale(c->up, 0.97f), v3(0, 0.03f, 0)));
    }
}
