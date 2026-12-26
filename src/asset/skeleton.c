#include "skeleton.h"

#include <string.h>

typedef struct { char magic[4]; u16 nbones, nclips, ntracks, nframes, nquats, nvecs; } BrsHeader;

Skeleton *skel_load(Arena *a, const char *root, const char *rel) {
    char path[256];
    snprintf(path, sizeof path, "%s/%s", root, rel);
    size_t mark = arena_mark(a), size = 0;
    u8 *blob = (u8 *)arena_load_file(a, path, &size);
    if (!blob || size < sizeof(BrsHeader) || memcmp(blob, "BRS1", 4)) {
        arena_reset_to(a, mark);
        return NULL;
    }
    const BrsHeader *h = (const BrsHeader *)blob;
    Skeleton *s = (Skeleton *)arena_alloc(a, sizeof *s, 8);
    if (!s) { /* (21-12: a full arena - the 3DS - crashed here) */
        arena_reset_to(a, mark);
        return NULL;
    }
    size_t off = sizeof *h;
    s->nbones = MIN(h->nbones, MAX_BONES);
    s->nclips = h->nclips;
    s->ntracks = h->ntracks;
    s->bones = (const BrsBone *)(blob + off);
    off += sizeof(BrsBone) * h->nbones;
    s->clips = (const BrsClip *)(blob + off);
    off += sizeof(BrsClip) * h->nclips;
    s->tracks = (const u16(*)[6])(blob + off);
    off += 12 * h->ntracks;
    s->frames = (const u16 *)(blob + off);
    off += 2 * (h->nframes + (h->nframes & 1));
    s->quats = (const f32(*)[4])(blob + off);
    off += 16 * h->nquats;
    s->vecs = (const f32(*)[3])(blob + off);
    off += 12 * h->nvecs;
    if (off > size) {
        arena_reset_to(a, mark);
        return NULL;
    }
    return s;
}

int skel_find_bone(const Skeleton *s, const char *prefix) {
    size_t n = strlen(prefix);
    for (int i = 0; i < s->nbones; i++)
        if (!strncmp(s->bones[i].name, prefix, n)) return i;
    return -1;
}

int skel_find_clip(const Skeleton *s, const char *name) {
    for (int i = 0; i < s->nclips; i++)
        if (!strcmp(s->clips[i].name, name)) return i;
    return -1;
}

void skel_bind(const Skeleton *s, BonePose *out) {
    for (int i = 0; i < s->nbones; i++) {
        const BrsBone *b = &s->bones[i];
        out[i].pos = v3(b->pos[0], b->pos[1], b->pos[2]);
        out[i].rot = (Quat){b->quat[0], b->quat[1], b->quat[2], b->quat[3]};
    }
}

/* key search: frames[f0..f0+n) are ascending key frame numbers */
static int find_key(const u16 *frames, int n, f32 f, f32 *t) {
    if (n <= 1 || f <= frames[0]) {
        *t = 0;
        return 0;
    }
    for (int j = 0; j < n - 1; j++)
        if (f < frames[j + 1]) {
            *t = (f - frames[j]) / (f32)MAX(1, frames[j + 1] - frames[j]);
            return j;
        }
    *t = 0;
    return n - 1;
}

void skel_sample(const Skeleton *s, int clip, f32 t, BonePose *out) {
    skel_bind(s, out);
    if (clip < 0 || clip >= s->nclips) return;
    const BrsClip *c = &s->clips[clip];
    f32 len = (f32)MAX(1, c->frames);
    f32 f = fmodf(t * c->fps, len);
    for (int i = 0; i < s->nbones; i++) {
        int ti = c->first_track + i;
        if (ti >= s->ntracks) break;
        const u16 *tr = s->tracks[ti];
        f32 k;
        if (tr[2]) {
            int j = find_key(s->frames + tr[1], tr[2], f, &k);
            const f32 *a = s->quats[tr[0] + j], *b = s->quats[tr[0] + MIN(j + 1, tr[2] - 1)];
            out[i].rot = q_nlerp((Quat){a[0], a[1], a[2], a[3]}, (Quat){b[0], b[1], b[2], b[3]}, k);
        }
        if (tr[5]) {
            int j = find_key(s->frames + tr[4], tr[5], f, &k);
            const f32 *a = s->vecs[tr[3] + j], *b = s->vecs[tr[3] + MIN(j + 1, tr[5] - 1)];
            out[i].pos = v3(a[0] + (b[0] - a[0]) * k, a[1] + (b[1] - a[1]) * k, a[2] + (b[2] - a[2]) * k);
        }
    }
}

void skel_world(const Skeleton *s, const BonePose *pose, Mat4 *out) {
    for (int i = 0; i < s->nbones; i++) {
        Mat4 local = m4_from_qt(pose[i].rot, pose[i].pos);
        int p = s->bones[i].parent;
        out[i] = (p >= 0 && p < i) ? m4_mul(&out[p], &local) : local; /* SDB lists parents first */
    }
}
