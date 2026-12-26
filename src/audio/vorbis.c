/* PC only: "BRA3" sounds = Ogg Vorbis (tools/pc_vorbis.py: the PC's songs, radio and voices, ~3x smaller than BRA2).
 * The consoles never see BRA3 (their data stays BRA2: the decoding would cost their CPU) and do not build this file.
 * Decoder: stb_vorbis (public domain / MIT, src/vendor/stb_vorbis.c). It allocates its own small state when a file is
 * opened - on the PC only, so never on the consoles' frame path. */
#include <string.h>

#include "audio.h"

#if BRW_VORBIS
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-value"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wshadow"
#endif
#define STB_VORBIS_NO_PUSHDATA_API
#include "../vendor/stb_vorbis.c"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

void *vorb_open_file(FILE *f, u32 len) {
    int err = 0;
    return stb_vorbis_open_file_section(f, 0, &err, NULL, len);
}
int vorb_read(void *v, s16 *out, int n) { return stb_vorbis_get_samples_short_interleaved((stb_vorbis *)v, 1, out, n); }
int vorb_seek(void *v, u32 sample) { return stb_vorbis_seek((stb_vorbis *)v, sample); }
void vorb_close(void *v) {
    if (v) stb_vorbis_close((stb_vorbis *)v);
}

/* a whole sound in memory -> n samples at out (mono; the rest zero if the stream is shorter). 1 = ok */
int vorb_decode(const u8 *ogg, u32 len, s16 *out, u32 n) {
    int err = 0;
    stb_vorbis *v = stb_vorbis_open_memory(ogg, (int)len, &err, NULL);
    if (!v) return 0;
    u32 got = 0;
    while (got < n) {
        int k = stb_vorbis_get_samples_short_interleaved(v, 1, out + got, (int)MIN(n - got, 65536u));
        if (k <= 0) break;
        got += (u32)k;
    }
    stb_vorbis_close(v);
    memset(out + got, 0, (size_t)(n - got) * 2);
    return got > 0;
}
#endif
