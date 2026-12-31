/* Round and slanted shapes for the models built at runtime (weapons, food, treasures, the world's things) - instead of plain boxes */
#ifndef BRW_SHAPES_H
#define BRW_SHAPES_H
#include "meshbuild.h"

/* a round, tapering rod between two points, n sides, a lid at b (and at a: caps 1) */
void sh_rod(MeshBuilder *mb, Vec3 a, Vec3 b, f32 r0, f32 r1, int n, u32 rgb, int caps);
/* a coin round c, its faces to +-z, r its radius, t half its thickness: a raised rim round a flat, sunken middle, ridges round the edge */
void sh_coin(MeshBuilder *mb, Vec3 c, f32 r, f32 t, int n);
/* a turned shape standing at p: radius r0 below to r1 at height h, a lid on top or not */
void sh_turn(MeshBuilder *mb, Vec3 p, int n, f32 r0, f32 r1, f32 h, u32 rgb, int lid);
/* a ball round c, ry high (half) */
void sh_ball(MeshBuilder *mb, Vec3 c, f32 r, f32 ry, int n, u32 rgb);
/* a slab cut to an outline: n convex points x, y anticlockwise, from z0 to z1; flat 1: lying down (the outline's y = -z, thick in y) */
void sh_prof(MeshBuilder *mb, const f32 (*xy)[2], int n, f32 z0, f32 z1, u32 rgb, int flat);
/* a gun's hand grip from the height y down 0.75, leaning back, half as wide as w */
void sh_grip(MeshBuilder *mb, f32 y, f32 w, u32 rgb);
/* six barrels along x round the height y, held by two rings at x a and b */
void sh_barrels(MeshBuilder *mb, f32 x0, f32 x1, f32 y, f32 r, f32 thick, f32 a, f32 b);
void sh_burger(MeshBuilder *mb, Vec3 p, f32 r);             /* its bottom at p */
void sh_ice_cream(MeshBuilder *mb, Vec3 tip, f32 s);        /* a cone 1 s high from its tip, three scoops */

#endif
