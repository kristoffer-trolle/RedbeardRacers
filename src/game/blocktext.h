/* 21-12: words built into a model - the demonstrators' boards, the road blockade's banner, the police car's doors: the 3x5 block
 * letters of the signs (signboard_glyph: A-Z, 0-9, Æ Ø Å ...) or, for a Chinese text, one textured quad (lang_sign_tex).
 * The text is an English key, translated here (lang/<code>.txt). (The buildings' signs: sign_letters in src/world/gen.) */
#ifndef BRW_BLOCKTEXT_H
#define BRW_BLOCKTEXT_H

#include "../asset/meshbuild.h"

/* c: the middle of the text; r: the way it reads (the viewer's right), n: towards the viewer - both unit and along an axis;
 * px: one letter pixel, depth: how far the letters stand out along n; maxw > 0: px shrinks until the text fits.
 * Returns the px used. */
f32 block_text(MeshBuilder *mb, const char *en, Vec3 c, Vec3 r, Vec3 n, f32 px, f32 depth, f32 maxw, u32 ink);

#endif
