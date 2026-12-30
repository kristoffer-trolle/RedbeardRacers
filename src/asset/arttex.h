#ifndef ARTTEX_H
#define ARTTEX_H
#include "../core/base.h"
/* 19-12: our own textures (tools/art -> tools/dev/arttex.py), compiled in. Materials are light grey: tinted by the vertex colour. */
enum { ART_TILES, ART_PLASTER, ART_CONCRETE, ART_RUBBER, ART_METAL, ART_BRICKS,
       ART_KIDS, ART_GYM, ART_BOOKS, ART_WANTED, ART_BURGER, ART_VAULT,
       /* 19-12 (2): the town's walls (tinted by the house colour), a plain surface for flat-coloured buildings, roof tiles */
       ART_W_BRICK1, ART_W_BRICK2, ART_W_BRICK3, ART_W_QUOINS, ART_W_TIMBER, ART_W_STONE, ART_W_BOARDS, ART_W_BRICKW, ART_W_PLANKS,
       ART_SURF_PLASTER, ART_SURF_PANELS, ART_ROOF,
       /* 19-12 (3): signs, windows, the islanders (ART_* with a magenta key in tools/dev/arttex.py: see-through outside the shape) */
       ART_VAULT2, ART_SIGN_UP, ART_SIGN_DOWN, ART_COIN, ART_WC, ART_DISCO, ART_WEAPONS, ART_WIN1, ART_WIN2, ART_WIN3, ART_CLOTHES,
       ART_BURGERS, ART_SMITH, ART_THATCH, ART_SHIELD, ART_MINE, ART_TNT, ART_SAND, ART_CARPAINT, ART_BODY_SWIM, ART_FISH,
       /* 29-12: vehicles, shop fronts, fences */
       ART_GLASS, ART_AID, ART_DOOR, ART_FENCE, ART_SHOPWIN, ART_HOUSEWIN, ART_CAMO, ART_TRACK, ART_TRACKSIDE,
       ART_LEAVES, ART_BUSH, ART_BARK,
       /* 30-12: several pictures in one (worldgen.c k_pic) - plain surfaces (meshbuild.h PLAIN_*), things wrapped round, things cut out */
       ART_PLAIN, ART_WRAPS, ART_THINGS, ART_COUNT };
const unsigned char *art_rgb(int id); /* its pixels (rows as uploaded, 3 bytes each) */
u32 art_tex(int id); /* render handle, made on first use (0 = failed) */
#endif
