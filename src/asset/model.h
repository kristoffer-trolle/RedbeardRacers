/* BRM model: loaded as one blob, pointers fixed up in place (zero-copy).
 * Layout is written by tools/ripper/model.py in the target's endianness. */
#ifndef BRW_MODEL_H
#define BRW_MODEL_H

#include "../core/arena.h"

#define BRM_SKINNED 1
#define MAT_TEXTURED 1

typedef struct {
    char magic[4];
    u32 nverts, nidx;
    u16 nparts, nmats;
    s8 pos_frac, uv_frac;
    u16 flags;
    f32 bmin[3], bmax[3], radius;
} BrmHeader; /* 48 bytes */

typedef struct { char tex[32]; u8 rgba[4]; u32 flags; } BrmMat;           /* 40 */
typedef struct { u16 mat; u8 bone, pad; u32 first, count; } BrmPart;      /* 12 */
typedef struct { s16 pos[3]; s16 uv[2]; u8 rgba[4]; u16 bone; } BrmVert; /* 16 */

typedef struct Model {
    const BrmHeader *h;
    const BrmMat *mats;
    const BrmPart *parts;
    const BrmVert *verts; /* 32-byte aligned */
    const u16 *idx;       /* 32-byte aligned */
    u32 *tex;             /* render texture handle per material (0 = none) */
    void *gpu;            /* backend data (display lists) */
    const char *name;
} Model;

/* Loads data_root/rel_path into `a`. Textures are resolved through the cache. */
Model *model_load(Arena *a, const char *data_root, const char *rel_path);
Model *model_load_xf(Arena *a, const char *data_root, const char *rel_path, f32 scale, f32 scale_y, f32 lift); /* x/z * scale, y * scale_y + lift */
Model *model_load_head(Arena *a, const char *data_root, const char *rel_path, f32 scale, f32 neck); /* a minifig head, its neck made longer downwards */
void model_sort_parts(Model *m, Arena *a); /* same-texture parts side by side (one draw call a run) - model_load does it */

/* Lowest y of the model's vertices, optionally skinned by model-space bone matrices
 * (bones may be NULL). Used to stand cars on their wheels and figures on their feet. */
struct Mat4;
f32 model_min_y(const Model *m, const void *bones, int nbones);

/* Texture cache: name -> render handle, loads .brt on first use. */
void texcache_init(Arena *a, const char *data_root);
u32 texcache_get(const char *rel_path);
/* the texture recoloured by map (RGBA8 pixels) - a new texture each call */
u32 texcache_get_mapped(const char *rel_path, void (*map)(u8 *rgba, int n));

#endif
