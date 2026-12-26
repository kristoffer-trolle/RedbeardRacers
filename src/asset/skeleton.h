/* Skeleton + keyframe animation (.brs, written by tools/ripper/skeleton.py). */
#ifndef BRW_SKELETON_H
#define BRW_SKELETON_H

#include "../core/arena.h"
#include "../core/vmath.h"

#define MAX_BONES 64

typedef struct { char name[16]; s16 parent; u16 pad; f32 pos[3]; f32 quat[4]; } BrsBone;
typedef struct { char name[16]; u16 first_track, frames, loop, pad; f32 fps; } BrsClip;

typedef struct {
    const BrsBone *bones;
    const BrsClip *clips;
    const u16 (*tracks)[6]; /* rot_key, rot_frame, rot_count, pos_key, pos_frame, pos_count */
    const u16 *frames;
    const f32 (*quats)[4];
    const f32 (*vecs)[3];
    int nbones, nclips, ntracks;
} Skeleton;

typedef struct { Vec3 pos; Quat rot; } BonePose;

Skeleton *skel_load(Arena *a, const char *root, const char *rel);
int skel_find_bone(const Skeleton *s, const char *prefix); /* -1 if none */
int skel_find_clip(const Skeleton *s, const char *name);
void skel_bind(const Skeleton *s, BonePose *out);
/* samples clip at time t (seconds, looping) on top of the bind pose */
void skel_sample(const Skeleton *s, int clip, f32 t, BonePose *out);
/* local poses -> model-space bone matrices */
void skel_world(const Skeleton *s, const BonePose *pose, Mat4 *out);

#endif
