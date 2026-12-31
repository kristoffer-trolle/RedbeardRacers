/* The parrot (see parrot.h) */
#include "parrot.h"
#include "../platform/platform.h"

#define NEAR_R 28.0f
#define HEAR_R 160.0f

static struct { Sound *cry; f32 wait; int gone, near; } B;

void parrot_init(Arena *a, const char *root) {
    B.cry = snd_load(a, root, "sfx/parrot.bra");
    B.wait = 0, B.gone = B.near = 0;
}
static void cry(Play *p, Vec3 at, f32 pitch, const char *why) {
    f32 v = 1.0f - v3_len(v3_sub(at, p->me)) / HEAR_R;
    if (B.cry && v > 0) snd_play(B.cry, MIN(1.0f, 0.2f + v), pitch, play_pan_of(p, at), 0);
    if (TESTENV("BRW_LOGPARROT")) LOG("parrot: squawks (%s) at %.1f %.1f %.1f (f%d)", why, at.x, at.y, at.z, p->frame);
}
void parrot_update(Play *p, f32 dt) {
    const World *w = p->w;
    int b = w->parrot - 1;
    if (b < 0) return;
    Vec3 at = w->brk[b].p;
    int gone = w->inst[w->brk[b].inst].hidden;
    B.wait -= dt;
    if (gone && !B.gone) cry(p, at, 1.12f, "hit");
    B.gone = gone;
    int near = v3_len(v3_sub(at, p->me)) < NEAR_R;
    if (near && !gone && B.wait <= 0) cry(p, at, play_rnd(0.95f, 1.05f), "somebody near"), B.wait = play_rnd(5.0f, 9.0f);
}
