/* bra_adpcm: packs the game's sound files (.bra) as 4-bit ADPCM (our own small codec, see BRA2) - 3.4x smaller on the SD card.
 * The game unpacks them to 16-bit when it loads them (src/audio/sound_load.c, bra_unpack), so the RAM use is unchanged.
 *
 *   bra_adpcm <folder> [<folder> ...]          every mono "BRA1" .bra under the folders -> "BRA2" (in place; BRA2 skipped)
 *   bra_adpcm --test <in.bra> <orig.wav> <adpcm.wav>   writes both as .wav and prints the signal-to-noise ratio
 *   bra_adpcm --wav <in.bra> <out.wav>         any .bra (BRA1 or BRA2) as a 16-bit .wav (tools/ripper/sound.py read_bra)
 *
 * Build: gcc -O2 -o build-test/bra_adpcm.exe tools/bra_adpcm.c
 *
 * BRA1: "BRA1", u32 rate, u32 nsamples, u32 channels, pad to 32, s16 samples (target endian), padded to 32.
 * BRA2: "BRA2", u32 rate, u32 nsamples, u32 channels (1), u32 block (1024) - the header fields in the target endian as
 *       in BRA1 - pad to 32, then blocks of 596 bytes for 1024 samples (3.4x smaller than 16-bit):
 *         s16 h1, s16 h2 (the two samples before the block: every block decodes on its own - the radio / DJ read
 *         windows from the middle), 4 predictor pairs s16 c1, c2 in Q11 (pair 0 = the block's own 2nd-order LPC, then
 *         none, 1st order, 2nd difference), then 64 frames of 16 samples x 9 bytes: a header byte (low 5 bits = step
 *         index, step = round(2^(k/2)); bits 5-6 = predictor pair) + 8 bytes of 4-bit residuals (low nibble first, signed).
 *       Decoding: sample = clamp16(clamp16((c1*h1 + c2*h2) >> 11) + residual * step). All s16 little endian.
 *       The file is padded to 32.
 * Encoder: per frame every predictor and step is tried (rounded residuals, the decoder's arithmetic) and the one with
 * the smallest squared error is kept. Measured 29-36 dB SNR (music, voices) - the plain IMA ADPCM gave 21-31 dB. */
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define BLK 1024

/* ---- codec 2: 16-sample frames, per-frame step (header byte: low 5 bits step index, bits 5-6 predictor), 4 predictor
 * pairs per 1024-sample block (the block's own 2nd-order LPC, none, 1st order, 2nd difference). Block: s16 h1, s16 h2,
 * 4 x (s16 c1, s16 c2) in Q11, then 64 frames x 9 bytes = 596 bytes. ---- */
#define FR 16
#define B2_BYTES (4 + 16 + (BLK / FR) * 9)
static int k_st2[32];
static void st2_init(void) {
    for (int k = 0; k < 32; k++) k_st2[k] = (int)(pow(2.0, k / 2.0) + 0.5);
}
static void wr16(unsigned char *p, int v) { p[0] = (unsigned char)(v & 255), p[1] = (unsigned char)((v >> 8) & 255); }
static int clamp16(int v) { return v < -32768 ? -32768 : v > 32767 ? 32767 : v; }

static void lpc2(const short *x, unsigned n, int *c1, int *c2) {
    double r0 = 0, r1 = 0, r2 = 0;
    for (unsigned i = 0; i < n; i++) {
        r0 += (double)x[i] * x[i];
        if (i >= 1) r1 += (double)x[i] * x[i - 1];
        if (i >= 2) r2 += (double)x[i] * x[i - 2];
    }
    double den = r0 * r0 - r1 * r1, a1 = 0, a2 = 0;
    if (r0 > 0 && fabs(den) > 1e-9 * r0 * r0) a1 = (r1 * r0 - r1 * r2) / den, a2 = (r2 * r0 - r1 * r1) / den;
    if (a1 > 7.9) a1 = 7.9;
    if (a1 < -7.9) a1 = -7.9;
    if (a2 > 7.9) a2 = 7.9;
    if (a2 < -7.9) a2 = -7.9;
    *c1 = (int)lround(a1 * 2048), *c2 = (int)lround(a2 * 2048);
}

static void encode2(const short *x, unsigned n, unsigned char *out, short *recon) {
    int h1 = 0, h2 = 0;
    short buf[BLK];
    for (unsigned b = 0; b * BLK < n; b++) {
        unsigned s0 = b * BLK;
        for (unsigned j = 0; j < BLK; j++) buf[j] = s0 + j < n ? x[s0 + j] : 0;
        unsigned m = n - s0 < BLK ? n - s0 : BLK;
        int cp[4][2] = {{0, 0}, {0, 0}, {2048, 0}, {4096, -2048}};
        lpc2(buf, m, &cp[0][0], &cp[0][1]);
        unsigned char *o = out + (size_t)b * B2_BYTES;
        wr16(o, h1), wr16(o + 2, h2);
        for (int k = 0; k < 4; k++) wr16(o + 4 + k * 4, cp[k][0]), wr16(o + 6 + k * 4, cp[k][1]);
        for (int f = 0; f < BLK / FR; f++) {
            const short *v = buf + f * FR;
            long long best = -1;
            int bp = 0, bs = 0;
            unsigned char bn[FR];
            for (int pi = 0; pi < 4; pi++)
                for (int si = 0; si < 32; si++) {
                    int a = h1, c = h2, st = k_st2[si];
                    long long e = 0;
                    unsigned char nb[FR];
                    for (int t = 0; t < FR; t++) {
                        int pr = clamp16((cp[pi][0] * a + cp[pi][1] * c) >> 11);
                        int d = v[t] - pr;
                        int q = d >= 0 ? (d + st / 2) / st : -((-d + st / 2) / st);
                        if (q < -8) q = -8;
                        if (q > 7) q = 7;
                        int r = clamp16(pr + q * st);
                        e += (long long)(v[t] - r) * (v[t] - r);
                        if (best >= 0 && e >= best) break;
                        nb[t] = (unsigned char)(q & 15);
                        c = a, a = r;
                    }
                    if (best < 0 || e < best) best = e, bp = pi, bs = si, memcpy(bn, nb, FR);
                }
            unsigned char *fo = o + 20 + f * 9;
            fo[0] = (unsigned char)(bs | bp << 5);
            for (int t = 0; t < FR; t += 2) fo[1 + t / 2] = (unsigned char)(bn[t] | bn[t + 1] << 4);
            int st = k_st2[bs];
            for (int t = 0; t < FR; t++) { /* (the decoder's own arithmetic) */
                int q = bn[t] & 8 ? (int)bn[t] - 16 : bn[t];
                int r = clamp16(clamp16((cp[bp][0] * h1 + cp[bp][1] * h2) >> 11) + q * st);
                h2 = h1, h1 = r;
                if (recon && s0 + f * FR + t < n) recon[s0 + f * FR + t] = (short)r;
            }
        }
    }
}

static unsigned rd32(const unsigned char *p, int be) {
    return be ? (unsigned)p[0] << 24 | (unsigned)p[1] << 16 | (unsigned)p[2] << 8 | p[3]
              : (unsigned)p[3] << 24 | (unsigned)p[2] << 16 | (unsigned)p[1] << 8 | p[0];
}
static void wr32(unsigned char *p, unsigned v, int be) {
    for (int i = 0; i < 4; i++) p[be ? 3 - i : i] = (unsigned char)(v >> (8 * i));
}

static unsigned char *load(const char *path, long *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *size = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *d = malloc((size_t)*size + 1);
    if (d && fread(d, 1, (size_t)*size, f) != (size_t)*size) free(d), d = NULL;
    fclose(f);
    return d;
}

/* reads a BRA1 mono file: samples (native), rate, endian. 0 = not one */
static short *read_bra1(const unsigned char *d, long size, unsigned *n, unsigned *rate, int *be) {
    if (size < 32 || memcmp(d, "BRA1", 4)) return NULL;
    unsigned r = rd32(d + 4, 0);
    *be = !(r >= 4000 && r <= 96000);
    *rate = rd32(d + 4, *be);
    *n = rd32(d + 8, *be);
    if (rd32(d + 12, *be) != 1) return NULL;
    if (32 + (long)*n * 2 > size) *n = (unsigned)((size - 32) / 2);
    short *x = malloc((size_t)*n * 2 + 2);
    for (unsigned i = 0; i < *n; i++) {
        const unsigned char *p = d + 32 + (size_t)i * 2;
        x[i] = (short)(*be ? p[0] << 8 | p[1] : p[1] << 8 | p[0]);
    }
    return x;
}

static long g_in, g_out;
static int g_files;

static void convert(const char *path) {
    long size;
    unsigned char *d = load(path, &size);
    if (!d) return;
    unsigned n, rate;
    int be;
    short *x = read_bra1(d, size, &n, &rate, &be);
    if (!x) {
        free(d);
        return;
    }
    unsigned nb = (n + BLK - 1) / BLK;
    size_t body = (size_t)nb * B2_BYTES, total = (32 + body + 31) & ~(size_t)31;
    unsigned char *o = calloc(1, total);
    memcpy(o, "BRA2", 4);
    wr32(o + 4, rate, be), wr32(o + 8, n, be), wr32(o + 12, 1, be), wr32(o + 16, BLK, be);
    encode2(x, n, o + 32, NULL);
    char tmp[1024];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (f && fwrite(o, 1, total, f) == total && fclose(f) == 0) {
        remove(path);
        rename(tmp, path);
        g_in += size, g_out += (long)total, g_files++;
    } else if (f) fclose(f);
    free(o), free(x), free(d);
}

static void walk(const char *dir) {
    DIR *dd = opendir(dir);
    if (!dd) return;
    struct dirent *e;
    while ((e = readdir(dd))) {
        if (e->d_name[0] == '.') continue;
        char p[1024];
        snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        struct stat st;
        if (stat(p, &st)) continue;
        if (S_ISDIR(st.st_mode)) walk(p);
        else {
            size_t l = strlen(p);
            if (l > 4 && !strcmp(p + l - 4, ".bra")) convert(p);
        }
    }
    closedir(dd);
}

static void wav(const char *path, const short *x, unsigned n, unsigned rate) {
    FILE *f = fopen(path, "wb");
    if (!f) return;
    unsigned char h[44] = "RIFF";
    wr32(h + 4, 36 + n * 2, 0);
    memcpy(h + 8, "WAVEfmt ", 8);
    wr32(h + 16, 16, 0);
    h[20] = 1, h[22] = 1;
    wr32(h + 24, rate, 0), wr32(h + 28, rate * 2, 0);
    h[32] = 2, h[34] = 16;
    memcpy(h + 36, "data", 4);
    wr32(h + 40, n * 2, 0);
    fwrite(h, 1, 44, f);
    for (unsigned i = 0; i < n; i++) {
        unsigned char b[2] = {(unsigned char)(x[i] & 255), (unsigned char)((x[i] >> 8) & 255)};
        fwrite(b, 1, 2, f);
    }
    fclose(f);
}

/* the game's decoder (src/audio/sound_load.c bra_block) */
static short *decode2(const unsigned char *d, long size, unsigned *n, unsigned *rate) {
    unsigned r = rd32(d + 4, 0);
    int be = !(r >= 4000 && r <= 96000);
    *rate = rd32(d + 4, be), *n = rd32(d + 8, be);
    unsigned nb = (unsigned)((size - 32) / B2_BYTES);
    if (*n > nb * BLK) *n = nb * BLK;
    short *x = malloc((size_t)nb * BLK * 2 + 2);
    for (unsigned b = 0; b < nb; b++) {
        const unsigned char *in = d + 32 + (size_t)b * B2_BYTES;
        int h1 = (short)(in[0] | in[1] << 8), h2 = (short)(in[2] | in[3] << 8), cp[4][2];
        for (int k = 0; k < 4; k++) cp[k][0] = (short)(in[4 + k * 4] | in[5 + k * 4] << 8), cp[k][1] = (short)(in[6 + k * 4] | in[7 + k * 4] << 8);
        short *o = x + (size_t)b * BLK;
        for (int f = 0; f < BLK / FR; f++) {
            const unsigned char *fr = in + 20 + f * 9;
            int st = k_st2[fr[0] & 31], c1 = cp[(fr[0] >> 5) & 3][0], c2 = cp[(fr[0] >> 5) & 3][1];
            for (int t = 0; t < FR; t++) {
                int q = (fr[1 + t / 2] >> (t & 1 ? 4 : 0)) & 15;
                if (q & 8) q -= 16;
                int v = clamp16(clamp16((c1 * h1 + c2 * h2) >> 11) + q * st);
                h2 = h1, h1 = v;
                *o++ = (short)v;
            }
        }
    }
    return x;
}

int main(int argc, char **argv) {
    st2_init();
    if (argc == 4 && !strcmp(argv[1], "--wav")) {
        long size;
        unsigned char *d = load(argv[2], &size);
        unsigned n, rate;
        int be;
        short *x = NULL;
        if (d && size >= 32 && !memcmp(d, "BRA2", 4)) x = decode2(d, size, &n, &rate);
        else if (d) x = read_bra1(d, size, &n, &rate, &be);
        if (!x) return fprintf(stderr, "not a mono .bra: %s\n", argv[2]), 1;
        wav(argv[3], x, n, rate);
        return 0;
    }
    if (argc == 5 && !strcmp(argv[1], "--test")) {
        long size;
        unsigned char *d = load(argv[2], &size);
        unsigned n, rate;
        int be;
        short *x = d ? read_bra1(d, size, &n, &rate, &be) : NULL;
        if (!x) return fprintf(stderr, "not a mono BRA1: %s\n", argv[2]), 1;
        unsigned nb = (n + BLK - 1) / BLK;
        unsigned char *o = calloc(nb, B2_BYTES);
        short *r = calloc(n + 1, 2);
        encode2(x, n, o, r);
        double sig = 0, err = 0;
        for (unsigned i = 0; i < n; i++) sig += (double)x[i] * x[i], err += (double)(x[i] - r[i]) * (x[i] - r[i]);
        printf("%s: %u Hz, %.1f s, SNR %.1f dB\n", argv[2], rate, n / (double)rate, 10 * log10(sig / (err + 1)));
        wav(argv[3], x, n, rate);
        wav(argv[4], r, n, rate);
        return 0;
    }
    if (argc < 2) return fprintf(stderr, "usage: bra_adpcm <folder>... | --test in.bra orig.wav adpcm.wav\n"), 1;
    for (int i = 1; i < argc; i++) walk(argv[i]);
    printf("%d files: %.1f MB -> %.1f MB\n", g_files, g_in / 1048576.0, g_out / 1048576.0);
    return 0;
}
