/* Builds BRM-compatible models at runtime (the generated island, debug shapes).
 * Geometry is vertex-colored with "baked" face shading, one untextured part. */
#ifndef BRW_MESHBUILD_H
#define BRW_MESHBUILD_H

#include "model.h"
#include "../core/vmath.h"

typedef struct {
    Arena *a;
    BrmVert *v;
    u16 *idx;
    int nv, ni, maxv, maxi;
    f32 scale; /* 2^pos_frac */
    f32 uv_scale; /* 2^uv_frac (fixed 8: tiles up to +-127) */
    int bucket;   /* current texture slot */
    u32 texs[16]; /* texture per slot (slot 0 = untextured) */
    int ntex;
    s8 frac;
    int alpha_rgb; /* 1: colours are 0xAARRGGBB (alpha in the top byte), for blob shadows / glows */
    Vec3 bmin, bmax;
} MeshBuilder;

/* extent: largest absolute coordinate that will be used (chooses fixed-point precision).
 * Only one builder may be active at a time (shared scratch buffer). */
int mb_begin(MeshBuilder *mb, Arena *a, f32 extent);
void mb_quad(MeshBuilder *mb, Vec3 p0, Vec3 p1, Vec3 p2, Vec3 p3, u32 rgb, f32 shade);
/* textured quad: uv (u0,v0) at p0 .. (u1,v1) at p2; uses the current texture */
void mb_quad_uv(MeshBuilder *mb, Vec3 p0, Vec3 p1, Vec3 p2, Vec3 p3, f32 u0, f32 v0, f32 u1, f32 v1,
                u32 rgb, f32 shade);
/* textured quad with its own colour per corner (smooth terrain shading); uv per corner */
void mb_quad4(MeshBuilder *mb, const Vec3 p[4], const f32 uv[8], const u32 rgb[4]);
/* one triangle with a colour and uv per corner (uses the current texture) - round 70: the car builder's bricks */
void mb_tri(MeshBuilder *mb, const Vec3 p[3], const f32 uv[6], const u32 rgb[3]);
/* switch texture for following geometry (starts a new part when it changes) */
void mb_texture(MeshBuilder *mb, u32 tex);
/* box with world-scale tiling UVs (tile = world units per texture repeat) */
void mb_box_tiled(MeshBuilder *mb, Vec3 mn, Vec3 mx, u32 rgb, f32 tile);
/* Axis-aligned box; faces: shaded per direction (baked sun). bottom face omitted. */
void mb_box(MeshBuilder *mb, Vec3 mn, Vec3 mx, u32 rgb);
/* LEGO brick look: box + studs on top (stud pitch `pitch`, only if few enough) */
void mb_brick(MeshBuilder *mb, Vec3 mn, Vec3 mx, u32 rgb, f32 pitch);
/* plain (untextured) faces share one picture with four quiet surfaces - wood, worn paint, metal / stone, cloth - chosen by the face's
 * colour, tinted by it: as many draw calls as without (0 = off). mb_plain_kind: this surface for what follows (-1: by the colour) */
enum { PLAIN_WOOD, PLAIN_PAINT, PLAIN_STONE, PLAIN_CLOTH };
void mb_plain(u32 tex);
void mb_plain_kind(int kind);
Model *mb_finish(MeshBuilder *mb, const char *name);

#endif
