#ifndef SIGNFONT_H
#define SIGNFONT_H
#include "meshbuild.h"
/* Real lettering on signs: a low-res picture of two open fonts (tools/dev/signfont.py), one textured quad per letter (one draw call for
 * every sign in a model). Latin only (UTF-8; small letters become capitals) - Chinese: lang_sign_tex.
 * c: the middle of the text, r: the reader's right (unit), up (unit), h: the capitals' height, maxw: the text is squeezed a little and
 * then made smaller to fit (0: no limit). Returns the width. */
enum { SF_SLAB, SF_SANS }; /* shops; police, vehicles */
f32 sign_text(MeshBuilder *mb, int font, const char *utf8, Vec3 c, Vec3 r, Vec3 up, f32 h, f32 maxw, u32 ink);
#endif
