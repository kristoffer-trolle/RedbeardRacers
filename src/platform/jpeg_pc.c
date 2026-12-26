/* PC only (CMakeLists; never the Wii / 3DS builds): the loading slideshow's pictures are JPEG on the PC (BRL2 fmt 3,
 * tools/dev/loadscreens.py - 16 MB of raw RGB before, 2.8 MB now). Decoder: stb_image (public domain / MIT,
 * src/vendor/stb_image.h), JPEG only. */
#include <stdlib.h>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#include "../vendor/stb_image.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

/* JPEG bytes -> w*h RGB (malloc'ed: free() it), NULL if it is not a JPEG of that size */
unsigned char *plat_jpeg_rgb(const unsigned char *jpg, int len, int w, int h) {
    int x, y, n;
    unsigned char *px = stbi_load_from_memory(jpg, len, &x, &y, &n, 3);
    if (px && (x != w || y != h)) stbi_image_free(px), px = NULL;
    return px;
}
