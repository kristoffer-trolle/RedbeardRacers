#include "arttex.h"
#include "arttex_data.h"
#include "../render/render.h"

static u32 g_art[ART_COUNT];
static u8 g_rgba[128 * 128 * 4]; /* (the biggest picture; only needed while uploading) */

const unsigned char *art_rgb(int id) { return id >= 0 && id < ART_COUNT ? k_art[id].rgb : NULL; }

u32 art_tex(int id) {
    if (id < 0 || id >= ART_COUNT) return 0;
    if (!g_art[id]) {
        int n = k_art[id].w * k_art[id].h;
        for (int k = 0; k < n; k++) {
            g_rgba[k * 4] = k_art[id].rgb[k * 3], g_rgba[k * 4 + 1] = k_art[id].rgb[k * 3 + 1];
            g_rgba[k * 4 + 2] = k_art[id].rgb[k * 3 + 2], g_rgba[k * 4 + 3] = 255;
            if (g_rgba[k * 4] == 255 && g_rgba[k * 4 + 1] == 0 && g_rgba[k * 4 + 2] == 255) /* 19-12 (3): the key colour: see-through */
                g_rgba[k * 4] = g_rgba[k * 4 + 1] = g_rgba[k * 4 + 2] = 128, g_rgba[k * 4 + 3] = 0;
        }
        g_art[id] = r_texture_create_rgba(k_art[id].w, k_art[id].h, g_rgba);
    }
    return g_art[id];
}
