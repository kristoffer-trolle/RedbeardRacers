#include <stdio.h>
/* Redbeard Racers entry point: platform + memory + renderer setup, then a game mode.
 * BRW_MODE=viewer selects the model viewer; default is drive mode.
 * BRW_SHOT=<file.tga> [BRW_SHOT_FRAME=n] takes a screenshot and quits (automatic tests). */
#include <stdlib.h>
#include <string.h>

#include "lang.h"
#include "../asset/model.h"
#include "../audio/audio.h"
#include "../net/update.h"
#include "../platform/platform.h"
#include "../render/render.h"
#include "game.h"
#ifdef BRW_STEAM
#include "../platform/steam_pc.h"
#endif

#define MEM_TOTAL (44u << 20) /* one arena for everything (~10 MB of it spoken lines); Wii MEM2 has ~52 MB for us */

static Arena g_mem;

int g_skip_title; /* 19-12: "brw.exe -skipToGame" = straight into the game, no title screen */

int main(int argc, char **argv) {
    for (int i = 1; i < argc && argv; i++) {
        const char *s = argv[i];
        while (*s == '-' || *s == '/') s++;
        if (!strcmp(s, "skipToGame") || !strcmp(s, "skiptogame") || !strcmp(s, "SkipToGame")) g_skip_title = 1;
    }
    if (!plat_init("Redbeard Racers", 1280, 720)) return 1;
    u32 total = MEM_TOTAL;
    size_t avail = plat_big_avail();
    if (avail < (4u << 20)) { /* (round 68: guard - avail - 512 KB below would wrap round) */
        LOG("main arena: only %u KB free - not enough", (unsigned)(avail >> 10));
        return 1;
    }
    if (total + (512u << 10) > avail) total = (u32)(avail - (512u << 10)) & ~31u; /* what the console really has (Wii) */
    LOG("main arena: %u KB", (unsigned)(total >> 10));
    void *mem = plat_big_alloc(total);
    if (!mem) return 1;
    arena_init(&g_mem, mem, total, "main");
    int w, h;
    plat_size(&w, &h);
    r_init(w, h);
    font_init();
    update_run(argc > 0 && argv ? argv[0] : NULL); /* (first of all: is there a new version?) */
    lang_choose(); /* 21-12: the language menu - before the loading screen, nothing read from the data first */
    update_end();
#ifdef BRW_STEAM
    steam_pictures();
#endif
    snprintf(g_plat_lang, sizeof g_plat_lang, "%s", lang_code()); /* (the loading picture's word: loading_<code>.img) */
#ifdef __ANDROID__ /* (its data may be made here, the first time) */
    plat_loading_start();
    arena_pack_open(&g_mem, plat_data_root());
#else /* (the packs' indices stay in memory for the whole game; the loading pictures and their song are in own.bin) */
    arena_pack_open(&g_mem, plat_data_root());
    plat_loading_start();
#endif
    snd_intro_start(plat_data_root()); /* 16-12: the loading screen's song (streamed, looped until the first frame) */
    lang_load(&g_mem, plat_data_root()); /* (the chosen language's texts, before the first T()) */
    GameCtx g = {&g_mem, plat_data_root(), plat_getenv("BRW_SHOT"), 70};
    const char *sf = plat_getenv("BRW_SHOT_FRAME");
    if (sf && atoi(sf) > 10) g.shot_frame = atoi(sf);
    texcache_init(&g_mem, g.root);
    const char *mode = plat_getenv("BRW_MODE");
    int rc = (mode && !strcmp(mode, "viewer")) ? viewer_run(&g) : drive_run(&g);
#ifdef __3DS__
    { void plat_mem_log(const char *when); plat_mem_log("at the end"); }
#endif
    LOG("memory peak %u KB / %u KB", (unsigned)(g_mem.peak >> 10), (unsigned)(g_mem.size >> 10));
    plat_shutdown();
    return rc;
}
