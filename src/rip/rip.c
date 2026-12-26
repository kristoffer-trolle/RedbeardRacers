/* The ripper in C: tools/ripper/rip.py (--target pc) + tools/head/make_head.py + tools/make_pack.py, the same output byte
 * for byte (checked with tools/dev/rip_check.py). Python's rules are kept on purpose - its int/float types (a negated int 0
 * stays +0), its floor division, round-half-even, the first of equal values in min()/max(), and its exceptions: where the
 * Python ripper gives up on one model, so does this (rp_fail, caught per model like rip.py's try). See the Python files
 * for what the formats mean; this file only follows them. */
#include <math.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#include <unistd.h>
#define MKDIR(p) mkdir(p, 0775)
#endif
#include "rip.h"

typedef uint8_t u8;
typedef int64_t i64;

/* ---------------------------------------------------------------- errors: a Python exception */
static jmp_buf *rp_jb;
static char rp_msg[256];
static void rp_fail(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(rp_msg, sizeof rp_msg, fmt, ap);
    va_end(ap);
    longjmp(*rp_jb, 1);
}

/* ---------------------------------------------------------------- memory: bump arenas */
typedef struct Blk { struct Blk *next; size_t used, cap; double align_; } Blk;
typedef struct { Blk *head; } Arena;
static Arena A_perm, A_tmp; /* (A_tmp: per model / file, reset after it) */
static void *al(Arena *a, size_t n) {
    n = (n + 7) & ~(size_t)7;
    if (!a->head || a->head->used + n > a->head->cap) {
        size_t cap = n > ((size_t)4 << 20) ? n : ((size_t)4 << 20);
        Blk *b = malloc(sizeof(Blk) + cap);
        if (!b) rp_fail("out of memory");
        b->next = a->head, b->used = 0, b->cap = cap;
        a->head = b;
    }
    void *p = (char *)(a->head + 1) + a->head->used;
    a->head->used += n;
    return p;
}
static void arena_free(Arena *a) {
    while (a->head) {
        Blk *n = a->head->next;
        free(a->head);
        a->head = n;
    }
}
typedef struct { void *p; int n, cap; } Vec;
static void *vpush(Arena *a, Vec *v, size_t sz) {
    if (v->n == v->cap) {
        int nc = v->cap ? v->cap * 2 : 16;
        void *np = al(a, (size_t)nc * sz);
        if (v->n) memcpy(np, v->p, (size_t)v->n * sz);
        v->p = np, v->cap = nc;
    }
    return (char *)v->p + (size_t)v->n++ * sz;
}
#define VP(a, v, T) ((T *)vpush(a, &(v), sizeof(T)))
#define VA(v, T) ((T *)(v).p)

static char *sdup(Arena *a, const char *s, size_t n) {
    char *d = al(a, n + 1);
    memcpy(d, s, n);
    d[n] = 0;
    return d;
}
static char lc(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
static char uc(char c) { return c >= 'a' && c <= 'z' ? (char)(c - 32) : c; }
static char *slower(Arena *a, const char *s) {
    size_t n = strlen(s);
    char *d = sdup(a, s, n);
    for (size_t i = 0; i < n; i++) d[i] = lc(d[i]);
    return d;
}
static char *supper(Arena *a, const char *s) {
    size_t n = strlen(s);
    char *d = sdup(a, s, n);
    for (size_t i = 0; i < n; i++) d[i] = uc(d[i]);
    return d;
}
static char *sfmt(Arena *a, const char *fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n < 0 || n >= (int)sizeof buf) rp_fail("path too long");
    return sdup(a, buf, (size_t)n);
}
static int ends(const char *s, const char *e) {
    size_t a = strlen(s), b = strlen(e);
    return a >= b && !strcmp(s + a - b, e);
}
static int ieq(const char *a, const char *b) {
    for (; *a && *b; a++, b++)
        if (lc(*a) != lc(*b)) return 0;
    return *a == *b;
}

/* ---------------------------------------------------------------- output bytes (struct.pack) */
typedef struct { u8 *p; size_t n, cap; } Bytes;
static void bput(Bytes *b, const void *d, size_t n) {
    if (b->n + n > b->cap) {
        size_t c = b->cap ? b->cap * 2 : 4096;
        while (c < b->n + n) c *= 2;
        u8 *np = realloc(b->p, c);
        if (!np) rp_fail("out of memory");
        b->p = np, b->cap = c;
    }
    if (d) memcpy(b->p + b->n, d, n);
    else memset(b->p + b->n, 0, n);
    b->n += n;
}
static void bu8(Bytes *b, i64 v) {
    if (v < 0 || v > 255) rp_fail("ubyte format requires 0 <= number <= 255");
    u8 c = (u8)v;
    bput(b, &c, 1);
}
static void bs8(Bytes *b, i64 v) {
    if (v < -128 || v > 127) rp_fail("byte format requires -128 <= number <= 127");
    u8 c = (u8)(int8_t)v;
    bput(b, &c, 1);
}
static void bu16(Bytes *b, i64 v) {
    if (v < 0 || v > 65535) rp_fail("ushort format requires 0 <= number <= 65535");
    u8 c[2] = {(u8)v, (u8)(v >> 8)};
    bput(b, c, 2);
}
static void bs16(Bytes *b, i64 v) {
    if (v < -32768 || v > 32767) rp_fail("short format requires -32768 <= number <= 32767");
    u8 c[2] = {(u8)v, (u8)((uint16_t)v >> 8)};
    bput(b, c, 2);
}
static void bu32(Bytes *b, i64 v) {
    if (v < 0 || v > 0xffffffffll) rp_fail("argument out of range");
    u8 c[4] = {(u8)v, (u8)(v >> 8), (u8)(v >> 16), (u8)(v >> 24)};
    bput(b, c, 4);
}
static void bf32(Bytes *b, double v) {
    if (isfinite(v) && fabs(v) > 3.4028234663852886e38 && (float)v != (float)v) rp_fail("float too large to pack");
    float f = (float)v;
    if (isfinite(v) && isinf(f)) rp_fail("float too large to pack with f format");
    uint32_t u;
    memcpy(&u, &f, 4);
    bu32(b, u);
}
static void bstr(Bytes *b, const char *s, size_t max, size_t field) { /* struct "Ns": s[:max] NUL-padded to field */
    size_t n = strlen(s);
    if (n > max) n = max;
    bput(b, s, n);
    bput(b, NULL, field - n);
}
static void bpad(Bytes *b, size_t a) { bput(b, NULL, (a - b->n % a) % a); }

static char rp_out[600];
static void mkdirs_for(const char *path) {
    char p[1024];
    snprintf(p, sizeof p, "%s", path);
    for (char *s = p + 1; *s; s++)
        if (*s == '/' || *s == '\\') {
            char c = *s;
            *s = 0;
            MKDIR(p);
            *s = c;
        }
}
static void write_out(const char *rel, const void *d, size_t n) {
    char p[1024];
    snprintf(p, sizeof p, "%s/%s", rp_out, rel);
    mkdirs_for(p);
    FILE *f = fopen(p, "wb");
    if (!f || (n && fwrite(d, 1, n, f) != n) || fclose(f)) rp_fail("cannot write %s", rel);
}
static void write_bytes(const char *rel, Bytes *b) {
    write_out(rel, b->p, b->n);
    free(b->p);
    memset(b, 0, sizeof *b);
}

static RipProgress rp_cb;
static void prog(const char *step, float f) {
    if (rp_cb) rp_cb(step, f);
}

/* ---------------------------------------------------------------- raw deflate (zlib.decompressobj(-15).decompress) */
typedef struct {
    const u8 *in;
    size_t inlen, inpos;
    unsigned bitbuf, bitcnt;
    u8 *out;
    size_t outlen, outcap;
    jmp_buf eof;
} Inf;
typedef struct { short count[16], symbol[288]; } Huff;
static int inf_bits(Inf *s, int need) {
    unsigned v = s->bitbuf;
    while (s->bitcnt < (unsigned)need) {
        if (s->inpos == s->inlen) longjmp(s->eof, 1); /* (the input ends: what came out so far is the result) */
        v |= (unsigned)s->in[s->inpos++] << s->bitcnt;
        s->bitcnt += 8;
    }
    s->bitbuf = v >> need;
    s->bitcnt -= (unsigned)need;
    return (int)(v & ((1u << need) - 1));
}
static void inf_put(Inf *s, u8 c) {
    if (s->outlen == s->outcap) {
        size_t nc = s->outcap ? s->outcap * 2 : 65536;
        u8 *np = realloc(s->out, nc);
        if (!np) rp_fail("out of memory");
        s->out = np, s->outcap = nc;
    }
    s->out[s->outlen++] = c;
}
static int huff_make(Huff *h, const short *len, int n) {
    short offs[16];
    memset(h->count, 0, sizeof h->count);
    for (int s = 0; s < n; s++) h->count[len[s]]++;
    if (h->count[0] == n) return 0;
    int left = 1;
    for (int l = 1; l < 16; l++) {
        left <<= 1;
        left -= h->count[l];
        if (left < 0) return -1;
    }
    offs[1] = 0;
    for (int l = 1; l < 15; l++) offs[l + 1] = (short)(offs[l] + h->count[l]);
    for (int s = 0; s < n; s++)
        if (len[s]) h->symbol[offs[len[s]]++] = (short)s;
    return left;
}
static int huff_dec(Inf *s, const Huff *h) {
    int code = 0, first = 0, index = 0;
    for (int l = 1; l < 16; l++) {
        code |= inf_bits(s, 1);
        int count = h->count[l];
        if (code - count < first) return h->symbol[index + (code - first)];
        index += count, first += count;
        first <<= 1, code <<= 1;
    }
    rp_fail("invalid code");
    return 0;
}
static const short k_lbase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const short k_lext[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static const short k_dbase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
static const short k_dext[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
static void inf_codes(Inf *s, const Huff *lh, const Huff *dh) {
    for (;;) {
        int sym = huff_dec(s, lh);
        if (sym < 256) inf_put(s, (u8)sym);
        else if (sym == 256) return;
        else {
            sym -= 257;
            if (sym >= 29) rp_fail("invalid literal/length code");
            int len = k_lbase[sym] + inf_bits(s, k_lext[sym]);
            int ds = huff_dec(s, dh);
            if (ds >= 30) rp_fail("invalid distance code");
            size_t dist = (size_t)(k_dbase[ds] + inf_bits(s, k_dext[ds]));
            if (dist > s->outlen) rp_fail("invalid distance too far back");
            while (len--) inf_put(s, s->out[s->outlen - dist]);
        }
    }
}
/* -> malloc'ed output (n); a stream cut short gives what it had */
static u8 *inflate_raw(const u8 *in, size_t inlen, size_t *n) {
    static Inf s; /* (static: the jmp_buf survives) */
    memset(&s, 0, sizeof s);
    s.in = in, s.inlen = inlen;
    if (!setjmp(s.eof)) {
        int last;
        do {
            last = inf_bits(&s, 1);
            int type = inf_bits(&s, 2);
            if (type == 0) {
                s.bitbuf = 0, s.bitcnt = 0;
                if (s.inpos + 4 > s.inlen) longjmp(s.eof, 1);
                unsigned len = s.in[s.inpos] | (unsigned)s.in[s.inpos + 1] << 8;
                unsigned nl = s.in[s.inpos + 2] | (unsigned)s.in[s.inpos + 3] << 8;
                s.inpos += 4;
                if (len != (~nl & 0xffff)) rp_fail("invalid stored block lengths");
                while (len--) {
                    if (s.inpos == s.inlen) longjmp(s.eof, 1);
                    inf_put(&s, s.in[s.inpos++]);
                }
            } else if (type == 1) {
                static Huff fl, fd;
                static int made;
                if (!made) {
                    short l[288];
                    int i = 0;
                    for (; i < 144; i++) l[i] = 8;
                    for (; i < 256; i++) l[i] = 9;
                    for (; i < 280; i++) l[i] = 7;
                    for (; i < 288; i++) l[i] = 8;
                    huff_make(&fl, l, 288);
                    for (i = 0; i < 30; i++) l[i] = 5;
                    huff_make(&fd, l, 30);
                    made = 1;
                }
                inf_codes(&s, &fl, &fd);
            } else if (type == 2) {
                static const short ord[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
                short l[320];
                Huff lh, dh;
                int nlen = inf_bits(&s, 5) + 257, ndist = inf_bits(&s, 5) + 1, ncode = inf_bits(&s, 4) + 4;
                if (nlen > 286 || ndist > 30) rp_fail("too many length or distance symbols");
                int i = 0;
                for (; i < ncode; i++) l[ord[i]] = (short)inf_bits(&s, 3);
                for (; i < 19; i++) l[ord[i]] = 0;
                if (huff_make(&lh, l, 19) != 0) rp_fail("invalid code lengths set");
                i = 0;
                while (i < nlen + ndist) {
                    int sym = huff_dec(&s, &lh), len = 0, rep;
                    if (sym < 16) {
                        l[i++] = (short)sym;
                        continue;
                    }
                    if (sym == 16) {
                        if (!i) rp_fail("invalid bit length repeat");
                        len = l[i - 1], rep = 3 + inf_bits(&s, 2);
                    } else if (sym == 17) rep = 3 + inf_bits(&s, 3);
                    else rep = 11 + inf_bits(&s, 7);
                    if (i + rep > nlen + ndist) rp_fail("invalid bit length repeat");
                    while (rep--) l[i++] = (short)len;
                }
                int e = huff_make(&lh, l, nlen);
                if (e < 0 || (e > 0 && nlen - lh.count[0] != 1)) rp_fail("invalid literal/lengths set");
                e = huff_make(&dh, l + nlen, ndist);
                if (e < 0 || (e > 0 && ndist - dh.count[0] != 1)) rp_fail("invalid distances set");
                inf_codes(&s, &lh, &dh);
            } else rp_fail("invalid block type");
        } while (!last);
    }
    *n = s.outlen;
    return s.out;
}

/* ---------------------------------------------------------------- the disc: .iso, InstallShield cab (iscab.py) */
typedef struct { char name[128], dir[128]; unsigned flags, size, csize, offset; } CabFile;
typedef struct {
    u8 *h;
    size_t hn;
    FILE *f;
    long long base; /* (where the cab starts in f: an .iso holds it) */
    CabFile *files;
    int n;
} Cab;
static unsigned hu32(const u8 *h, size_t hn, size_t o) {
    if (o + 4 > hn) rp_fail("unpack_from requires a buffer of at least %u bytes", (unsigned)(o + 4));
    return h[o] | (unsigned)h[o + 1] << 8 | (unsigned)h[o + 2] << 16 | (unsigned)h[o + 3] << 24;
}
static unsigned hu16(const u8 *h, size_t hn, size_t o) {
    if (o + 2 > hn) rp_fail("unpack_from requires a buffer of at least %u bytes", (unsigned)(o + 2));
    return h[o] | (unsigned)h[o + 1] << 8;
}
static void hcstr(const u8 *h, size_t hn, size_t o, char *out, size_t on) {
    size_t e = o;
    while (e < hn && h[e]) e++;
    if (e >= hn) rp_fail("subsection not found");
    snprintf(out, on, "%.*s", (int)(e - o), (const char *)h + o);
}
static void cab_open(Cab *c) {
    const u8 *h = c->h;
    size_t hn = c->hn;
    if (hn < 4 || memcmp(h, "ISc(", 4)) rp_fail("not an InstallShield header");
    unsigned cd = hu32(h, hn, 0x0C);
    size_t ft = (size_t)cd + hu32(h, hn, cd + 0x0C);
    unsigned dirs = hu32(h, hn, cd + 0x1C), files = hu32(h, hn, cd + 0x28);
    c->files = calloc(files ? files : 1, sizeof(CabFile));
    c->n = (int)files;
    for (unsigned i = 0; i < files; i++) {
        size_t o = ft + hu32(h, hn, ft + 4 * (size_t)(dirs + i));
        CabFile *f = &c->files[i];
        unsigned name = hu32(h, hn, o), di = hu32(h, hn, o + 4);
        f->flags = hu16(h, hn, o + 8), f->size = hu32(h, hn, o + 10), f->csize = hu32(h, hn, o + 14);
        f->offset = hu32(h, hn, o + 18 + 0x14);
        hcstr(h, hn, ft + name, f->name, sizeof f->name);
        if (di >= dirs) rp_fail("tuple index out of range");
        hcstr(h, hn, ft + hu32(h, hn, ft + 4 * (size_t)di), f->dir, sizeof f->dir);
    }
}
/* a file's bytes (malloc'ed) */
static u8 *cab_read(Cab *c, const CabFile *f, size_t *n) {
    if (f->flags & 3) rp_fail("split/obfuscated files not supported: %s", f->name);
#ifdef _WIN32
    if (_fseeki64(c->f, c->base + f->offset, SEEK_SET)) rp_fail("seek");
#else
    if (fseeko(c->f, (off_t)(c->base + f->offset), SEEK_SET)) rp_fail("seek");
#endif
    if (!(f->flags & 4)) {
        u8 *d = malloc(f->size ? f->size : 1);
        if (!d || fread(d, 1, f->size, c->f) != f->size) rp_fail("cab cut short");
        *n = f->size;
        return d;
    }
    u8 *out = malloc((size_t)f->size + 1), *chunk = malloc(65536);
    size_t got = 0;
    long long left = f->csize;
    while (left > 0) {
        u8 b2[2];
        if (fread(b2, 1, 2, c->f) != 2) rp_fail("unpack requires a buffer of 2 bytes");
        unsigned k = b2[0] | (unsigned)b2[1] << 8;
        size_t r = fread(chunk, 1, k, c->f);
        size_t on;
        u8 *o = inflate_raw(chunk, r, &on);
        if (got + on > f->size) rp_fail("size mismatch for %s", f->name);
        memcpy(out + got, o, on);
        got += on;
        free(o);
        left -= (long long)k + 2;
        prog("disc", 0);
    }
    free(chunk);
    if (got != f->size) rp_fail("size mismatch for %s: %u != %u", f->name, (unsigned)got, f->size);
    *n = got;
    return out;
}
/* the cab: from a folder (data1.hdr + data1.cab, any case) or an .iso's root folder (rip.iso_extract) */
static int open_disc(const char *src, Cab *c) {
    memset(c, 0, sizeof *c);
    size_t l = strlen(src);
    if (l > 4 && ieq(src + l - 4, ".iso")) {
        FILE *f = fopen(src, "rb");
        if (!f) return 0;
        u8 pvd[2048];
        if (fseek(f, 16 * 2048, SEEK_SET) || fread(pvd, 1, 2048, f) != 2048 || memcmp(pvd + 1, "CD001", 5)) {
            fclose(f);
            rp_fail("not an ISO 9660 disc image: %s", src);
        }
        unsigned lba = hu32(pvd, 2048, 156 + 2), size = hu32(pvd, 2048, 156 + 10);
        u8 *d = malloc(size + 1);
        if (fseek(f, (long)lba * 2048, SEEK_SET) || fread(d, 1, size, f) != size) rp_fail("the disc image is cut short");
        long long cab_at = -1, hdr_at = -1;
        unsigned hdr_n = 0;
        for (size_t p = 0; p < size;) {
            unsigned n = d[p];
            if (!n) {
                p = (p / 2048 + 1) * 2048;
                continue;
            }
            if (p + 33 > size) break;
            char name[64];
            int nl = d[p + 32];
            snprintf(name, sizeof name, "%.*s", nl, (const char *)d + p + 33);
            char *semi = strchr(name, ';');
            if (semi) *semi = 0;
            if (!(d[p + 25] & 2)) {
                unsigned flba = hu32(d, size, p + 2), fsz = hu32(d, size, p + 10);
                if (ieq(name, "DATA1.CAB")) cab_at = (long long)flba * 2048;
                if (ieq(name, "DATA1.HDR")) hdr_at = (long long)flba * 2048, hdr_n = fsz;
            }
            p += n;
        }
        free(d);
        if (cab_at < 0 || hdr_at < 0) rp_fail("not found on the disc image: DATA1.CAB, DATA1.HDR");
        c->h = malloc(hdr_n + 1);
        c->hn = hdr_n;
        if (fseek(f, (long)hdr_at, SEEK_SET) || fread(c->h, 1, hdr_n, f) != hdr_n) rp_fail("the disc image is cut short");
        c->f = f, c->base = cab_at;
    } else {
        DIR *dd = opendir(src);
        if (!dd) return 0;
        char hp[1024] = "", cp[1024] = "";
        struct dirent *e;
        while ((e = readdir(dd))) {
            if (ieq(e->d_name, "data1.hdr")) snprintf(hp, sizeof hp, "%s/%s", src, e->d_name);
            if (ieq(e->d_name, "data1.cab")) snprintf(cp, sizeof cp, "%s/%s", src, e->d_name);
        }
        closedir(dd);
        if (!hp[0] || !cp[0]) return 0;
        FILE *hf = fopen(hp, "rb");
        if (!hf) return 0;
        fseek(hf, 0, SEEK_END);
        long hn = ftell(hf);
        fseek(hf, 0, SEEK_SET);
        c->h = malloc((size_t)hn + 1);
        c->hn = (size_t)hn;
        if (fread(c->h, 1, (size_t)hn, hf) != (size_t)hn) rp_fail("cannot read data1.hdr");
        fclose(hf);
        c->f = fopen(cp, "rb");
        if (!c->f) return 0;
    }
    cab_open(c);
    return 1;
}
static void cab_close(Cab *c) {
    if (c->f) fclose(c->f);
    free(c->h), free(c->files);
    memset(c, 0, sizeof *c);
}

/* ---------------------------------------------------------------- LEGO.JAM (jam.py): an index of every file */
typedef struct { const char *rel, *up; const u8 *d; unsigned n; int order; } JFile;
static Vec rp_files; /* JFile, sorted by (rel, NAME) as Python sorts (dir, NAME) tuples */
static const u8 *rp_jam;
static size_t rp_jamn;
static void jam_walk(size_t off, const char *prefix, int depth) {
    if (depth > 32) rp_fail("JAM too deep");
    unsigned n = hu32(rp_jam, rp_jamn, off);
    off += 4;
    for (unsigned i = 0; i < n; i++, off += 20) {
        if (off + 20 > rp_jamn) rp_fail("JAM cut short");
        char name[13];
        memcpy(name, rp_jam + off, 12), name[12] = 0;
        unsigned fo = hu32(rp_jam, rp_jamn, off + 12), sz = hu32(rp_jam, rp_jamn, off + 16);
        if ((size_t)fo + sz > rp_jamn) rp_fail("JAM file outside the archive");
        JFile *f = VP(&A_perm, rp_files, JFile);
        f->rel = prefix[0] ? sdup(&A_perm, prefix, strlen(prefix) - 1) : ".";
        f->up = supper(&A_perm, name);
        f->d = rp_jam + fo, f->n = sz, f->order = rp_files.n;
    }
    unsigned nd = hu32(rp_jam, rp_jamn, off);
    off += 4;
    for (unsigned i = 0; i < nd; i++, off += 16) {
        if (off + 16 > rp_jamn) rp_fail("JAM cut short");
        char name[13];
        memcpy(name, rp_jam + off, 12), name[12] = 0;
        jam_walk(hu32(rp_jam, rp_jamn, off + 12), sfmt(&A_perm, "%s%s/", prefix, name), depth + 1);
    }
}
static int jf_cmp(const void *a, const void *b) {
    const JFile *x = a, *y = b;
    int c = strcmp(x->rel, y->rel);
    if (!c) c = strcmp(x->up, y->up);
    return c ? c : x->order - y->order;
}
static void jam_index(void) {
    if (rp_jamn < 4 || memcmp(rp_jam, "LJAM", 4)) rp_fail("not a JAM archive");
    jam_walk(4, "", 0);
    qsort(rp_files.p, (size_t)rp_files.n, sizeof(JFile), jf_cmp);
    /* (two entries for one file: the last one written wins, as on the disk) */
    JFile *f = VA(rp_files, JFile);
    int k = 0;
    for (int i = 0; i < rp_files.n; i++) {
        if (k && !strcmp(f[k - 1].rel, f[i].rel) && !strcmp(f[k - 1].up, f[i].up)) f[k - 1] = f[i];
        else f[k++] = f[i];
    }
    rp_files.n = k;
}
static const JFile *jfind(const char *rel, const char *up) {
    int lo = 0, hi = rp_files.n - 1;
    JFile *f = VA(rp_files, JFile);
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        int c = strcmp(f[m].rel, rel);
        if (!c) c = strcmp(f[m].up, up);
        if (!c) return &f[m];
        if (c < 0) lo = m + 1;
        else hi = m - 1;
    }
    return NULL;
}

/* ---------------------------------------------------------------- lrbin.py: the token files */
enum { VS = 1, VF, VI, VK };
typedef struct { u8 t; i64 i; double f; const char *s; } Val;
enum { E_STR, E_F32, E_INT, E_KEY, E_COUNT, E_OPEN, E_CLOSE, E_ARR, E_REC, E_RECS };
typedef struct { u8 k; int v0, nv, nrec; } Ev;
typedef struct { Ev *ev; int nev; Val *val; int nval; } Prs;

static int tok_val(int t, int *sz, int *sgn) { /* lrbin.VAL: 1 = an int, 2 = a float, 0 = not one */
    switch (t) {
    case 0x03: *sz = 4, *sgn = 1; return 2;
    case 0x04: *sz = 4, *sgn = 1; return 1;
    case 0x0B: case 0x0C: *sz = 1, *sgn = 0; return 1;
    case 0x0D: *sz = 2, *sgn = 1; return 1;
    case 0x0E: *sz = 2, *sgn = 0; return 1;
    }
    return 0;
}
static double qfloat(int t) { return t == 0x0F ? 1.0 / 4096 : t == 0x10 ? 1.0 / 32 : 1.0; }
static int is_q(int t) { return t == 0x0F || t == 0x10 || t == 0x11; }
static i64 rd_int(const u8 *d, size_t n, size_t p, int sz, int sgn) {
    if (p + (size_t)sz > n) rp_fail("unpack_from requires a buffer of at least %u bytes", (unsigned)(p + (size_t)sz));
    uint32_t v = 0;
    for (int i = 0; i < sz; i++) v |= (uint32_t)d[p + (size_t)i] << (8 * i);
    if (!sgn) return v;
    if (sz == 1) return (int8_t)v;
    if (sz == 2) return (int16_t)v;
    return (int32_t)v;
}
static double rd_f32(const u8 *d, size_t n, size_t p) {
    uint32_t u = (uint32_t)rd_int(d, n, p, 4, 0);
    float f;
    memcpy(&f, &u, 4);
    return f;
}
static u8 at(const u8 *d, size_t n, size_t p) {
    if (p >= n) rp_fail("index out of range");
    return d[p];
}
static const char *rd_str(Arena *a, const u8 *d, size_t n, size_t *p) {
    size_t e = *p;
    while (e < n && d[e]) e++;
    if (e >= n) rp_fail("subsection not found");
    const char *s = sdup(a, (const char *)d + *p, e - *p);
    *p = e + 1;
    return s;
}
static Val mkv(u8 t) {
    Val v;
    memset(&v, 0, sizeof v);
    v.t = t;
    return v;
}
static Prs parse(Arena *a, const u8 *d, size_t n) {
    static u8 st_def[256][256];
    static int st_len[256];
    for (int i = 0; i < 256; i++) st_len[i] = -1;
    Vec ev = {0}, val = {0};
    size_t p = 0;
#define EV(kind) (*VP(a, ev, Ev) = (Ev){(kind), val.n, 0, 0}, &VA(ev, Ev)[ev.n - 1])
#define PUSH(v) (*VP(a, val, Val) = (v))
    while (p < n) {
        int t = d[p++], sz, sgn, kind;
        if (t == 0x02) {
            Ev *e = EV(E_STR);
            Val v = mkv(VS);
            v.s = rd_str(a, d, n, &p);
            PUSH(v), e->nv = 1;
        } else if ((kind = tok_val(t, &sz, &sgn))) {
            Ev *e = EV(kind == 2 ? E_F32 : E_INT);
            Val v = mkv(kind == 2 ? VF : VI);
            if (kind == 2) v.f = rd_f32(d, n, p);
            else v.i = rd_int(d, n, p, sz, sgn);
            p += (size_t)sz;
            PUSH(v), e->nv = 1;
        } else if (is_q(t)) {
            Ev *e = EV(E_F32);
            Val v = mkv(VF);
            v.f = (double)rd_int(d, n, p, 2, 1) * qfloat(t);
            p += 2;
            PUSH(v), e->nv = 1;
        } else if (t == 0x12) {
            Ev *e = EV(E_F32);
            Val v = mkv(VF);
            v.f = at(d, n, p) / 127.0;
            p += 1;
            PUSH(v), e->nv = 1;
        } else if (t == 0x13) {
            Ev *e = EV(E_KEY);
            Val v = mkv(VK);
            v.i = 0x100 + rd_int(d, n, p, 2, 0);
            p += 2;
            PUSH(v), e->nv = 1;
        } else if (t == 0x15) {
            Ev *e = EV(E_COUNT);
            Val v = mkv(VI);
            v.i = rd_int(d, n, p, 4, 1);
            p += 4;
            PUSH(v), e->nv = 1;
        } else if (t == 0x05) (void)EV(E_OPEN);
        else if (t == 0x06) (void)EV(E_CLOSE);
        else if (t == 0x07) {
            int ct = at(d, n, p);
            int k2 = tok_val(ct, &sz, &sgn);
            if (!k2 || ct == 0x03) rp_fail("bad [count]");
            if (at(d, n, p + 1 + (size_t)sz) != 0x08) rp_fail("bad [count]");
            Ev *e = EV(E_COUNT);
            Val v = mkv(VI);
            v.i = rd_int(d, n, p + 1, sz, sgn);
            PUSH(v), e->nv = 1;
            p += 2 + (size_t)sz;
        } else if (t == 0x14) {
            int cnt = (int)rd_int(d, n, p, 2, 0);
            int sid = at(d, n, p + 2);
            p += 3;
            if (sid == 0x05 || sid == 0x06) {
                for (int i = 0; i < cnt; i++) (void)EV(sid == 0x05 ? E_OPEN : E_CLOSE);
            } else if (sid == 0x02) {
                Ev *e = EV(E_ARR);
                int v0 = val.n;
                for (int i = 0; i < cnt; i++) {
                    Val v = mkv(VS);
                    v.s = rd_str(a, d, n, &p);
                    PUSH(v);
                }
                e = &VA(ev, Ev)[ev.n - 1];
                e->v0 = v0, e->nv = cnt;
            } else if (is_q(sid) || sid == 0x12) {
                Ev *e = EV(E_ARR);
                int vs = sid == 0x12 ? 1 : 2;
                if (p + (size_t)cnt * (size_t)vs > n) rp_fail("unpack_from requires a bigger buffer");
                for (int i = 0; i < cnt; i++) {
                    Val v = mkv(VF);
                    if (sid == 0x12) v.f = (double)d[p + (size_t)i] * (1 / 127.0);
                    else v.f = (double)rd_int(d, n, p + (size_t)i * 2, 2, 1) * qfloat(sid);
                    PUSH(v);
                }
                e = &VA(ev, Ev)[ev.n - 1];
                e->nv = cnt;
                p += (size_t)cnt * (size_t)vs;
            } else if ((kind = tok_val(sid, &sz, &sgn))) {
                Ev *e = EV(E_ARR);
                if (p + (size_t)cnt * (size_t)sz > n) rp_fail("unpack_from requires a bigger buffer");
                for (int i = 0; i < cnt; i++) {
                    Val v = mkv(kind == 2 ? VF : VI);
                    if (kind == 2) v.f = rd_f32(d, n, p + (size_t)i * 4);
                    else v.i = rd_int(d, n, p + (size_t)i * (size_t)sz, sz, sgn);
                    PUSH(v);
                }
                e = &VA(ev, Ev)[ev.n - 1];
                e->nv = cnt;
                p += (size_t)cnt * (size_t)sz;
            } else if (st_len[sid] >= 0) {
                Ev *e = EV(E_RECS);
                int v0 = val.n;
                for (int r = 0; r < cnt; r++)
                    for (int j = 0; j < st_len[sid]; j++) {
                            int ty = st_def[sid][j];
                            Val v;
                            if (is_q(ty)) v = mkv(VF), v.f = (double)rd_int(d, n, p, 2, 1) * qfloat(ty), p += 2;
                            else if (ty == 0x12) v = mkv(VF), v.f = at(d, n, p) / 127.0, p += 1;
                            else if ((kind = tok_val(ty, &sz, &sgn))) {
                                v = mkv(kind == 2 ? VF : VI);
                                if (kind == 2) v.f = rd_f32(d, n, p);
                                else v.i = rd_int(d, n, p, sz, sgn);
                                p += (size_t)sz;
                            } else if (ty == 0x02) v = mkv(VS), v.s = rd_str(a, d, n, &p);
                            else v = mkv(VK), v.i = ty;
                            PUSH(v);
                        }
                e = &VA(ev, Ev)[ev.n - 1];
                e->v0 = v0, e->nv = val.n - v0, e->nrec = cnt;
            } else rp_fail("repeat of undefined struct");
        } else if (t == 0x16) {
            int sid = at(d, n, p), nf = at(d, n, p + 1);
            int k = 0;
            for (int i = 0; i < nf && p + 2 + (size_t)i < n; i++) st_def[sid][k++] = d[p + 2 + (size_t)i];
            st_len[sid] = k;
            p += 2 + (size_t)nf;
        } else if (t >= 0x17) {
            if (st_len[t] >= 0) {
                Ev *e = EV(E_REC);
                int v0 = val.n;
                for (int j = 0; j < st_len[t]; j++) {
                    int ty = st_def[t][j];
                    Val v;
                    if (is_q(ty)) v = mkv(VF), v.f = (double)rd_int(d, n, p, 2, 1) * qfloat(ty), p += 2;
                    else if (ty == 0x12) v = mkv(VF), v.f = at(d, n, p) / 127.0, p += 1;
                    else if ((kind = tok_val(ty, &sz, &sgn))) {
                        v = mkv(kind == 2 ? VF : VI);
                        if (kind == 2) v.f = rd_f32(d, n, p);
                        else v.i = rd_int(d, n, p, sz, sgn);
                        p += (size_t)sz;
                    } else if (ty == 0x02) v = mkv(VS), v.s = rd_str(a, d, n, &p);
                    else v = mkv(VK), v.i = ty;
                    PUSH(v);
                }
                e = &VA(ev, Ev)[ev.n - 1];
                e->v0 = v0, e->nv = val.n - v0, e->nrec = 1;
            } else {
                Ev *e = EV(E_KEY);
                Val v = mkv(VK);
                v.i = t;
                PUSH(v), e->nv = 1;
            }
        } else rp_fail("unknown token %#x", t);
    }
#undef EV
#undef PUSH
    Prs r = {VA(ev, Ev), ev.n, VA(val, Val), val.n};
    return r;
}
/* lrbin.flatten of events [e0, e1) */
static Val *flatten(Arena *a, const Prs *P, int e0, int e1, int *n) {
    int tot = 0;
    for (int i = e0; i < e1; i++)
        if (P->ev[i].k != E_COUNT && P->ev[i].k != E_OPEN && P->ev[i].k != E_CLOSE) tot += P->ev[i].nv;
    Val *o = al(a, sizeof(Val) * (size_t)(tot + 1));
    int k = 0;
    for (int i = e0; i < e1; i++) {
        const Ev *e = &P->ev[i];
        if (e->k == E_COUNT || e->k == E_OPEN || e->k == E_CLOSE) continue;
        memcpy(o + k, P->val + e->v0, sizeof(Val) * (size_t)e->nv);
        k += e->nv;
    }
    *n = k;
    return o;
}
typedef struct { i64 key; int has_cnt; i64 cnt; Val *inl; int ninl; int b0, b1; } Block;
static Block *blocks(Arena *a, const Prs *P, int *nb) {
    Vec out = {0};
    int i = 0, n = P->nev;
    while (i < n) {
        const Ev *e = &P->ev[i];
        if (e->k != E_KEY) rp_fail("expected key at top level");
        Block *b = VP(a, out, Block);
        memset(b, 0, sizeof *b);
        b->key = P->val[e->v0].i;
        i++;
        if (i < n && P->ev[i].k == E_COUNT) b->has_cnt = 1, b->cnt = P->val[P->ev[i].v0].i, i++;
        int i0 = i;
        while (i < n && P->ev[i].k != E_KEY && P->ev[i].k != E_OPEN) i++;
        b->inl = flatten(a, P, i0, i, &b->ninl);
        b->b0 = b->b1 = i;
        if (i < n && P->ev[i].k == E_OPEN) {
            int depth = 1;
            i++;
            b->b0 = i;
            while (depth) {
                if (i >= n) rp_fail("list index out of range");
                if (P->ev[i].k == E_OPEN) depth++;
                else if (P->ev[i].k == E_CLOSE) depth--;
                if (!depth) b->b1 = i;
                i++;
            }
        }
    }
    *nb = out.n;
    return VA(out, Block);
}
static const Block *blk(const Block *b, int n, i64 key) { /* (dict of blocks: the last one wins) */
    for (int i = n - 1; i >= 0; i--)
        if (b[i].key == key) return &b[i];
    return NULL;
}
/* Python values */
static int iskey(const Val *v, i64 k) { return v->t == VK && v->i == k; }
static int isnum(const Val *v) { return v->t == VI || v->t == VF; }
static double num(const Val *v) {
    if (v->t == VI) return (double)v->i;
    if (v->t == VF) return v->f;
    rp_fail("unsupported operand type");
    return 0;
}
static i64 toint(const Val *v) {
    if (v->t == VI) return v->i;
    if (v->t == VF) {
        if (!isfinite(v->f)) rp_fail("cannot convert float to integer");
        return (i64)v->f;
    }
    rp_fail("int() argument must be a number");
    return 0;
}
static double negn(const Val *v) { /* -v as a number: an int 0 stays +0 */
    if (v->t == VI) return (double)(-v->i);
    return -num(v);
}
static i64 floordiv(i64 a, i64 b) {
    i64 q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) q--;
    return q;
}
static i64 pyidx(i64 i, i64 n) { /* a Python index (negative from the end); fails out of range */
    if (i < 0) i += n;
    if (i < 0 || i >= n) rp_fail("list index out of range");
    return i;
}

/* ---------------------------------------------------------------- model.py: materials, texture flags */
typedef struct { const char *name; int amb[4], dif[4]; const char *tex; int alpha, blend, flip; } Mat;
static Mat *mat_find(Vec *v, const char *name) {
    for (int i = 0; i < v->n; i++)
        if (!strcmp(VA(*v, Mat)[i].name, name)) return &VA(*v, Mat)[i];
    return NULL;
}
static void mat_default(Mat *m, const char *name) {
    memset(m, 0, sizeof *m);
    m->name = name;
    for (int i = 0; i < 4; i++) m->amb[i] = m->dif[i] = 255;
    m->alpha = 255;
}
static Vec read_materials(Arena *a, const u8 *d, size_t n) {
    Vec mats = {0};
    if (!n) return mats;
    Prs P = parse(a, d, n);
    int nv;
    Val *v = flatten(a, &P, 0, P.nev, &nv);
    Mat *cur = NULL;
    int i = 0;
    while (i < nv) {
        Val *x = &v[i], *nx = i + 1 < nv ? &v[i + 1] : NULL;
        if (iskey(x, 0x27) && nx && nx->t == VS) {
            cur = mat_find(&mats, nx->s);
            if (!cur) cur = VP(a, mats, Mat), mat_default(cur, nx->s);
            i += 2;
        } else if (!cur || x->t != VK) i++;
        else if ((x->i == 0x28 || x->i == 0x29) && i + 4 < nv) {
            int *dst = x->i == 0x28 ? cur->amb : cur->dif;
            for (int k = 0; k < 4; k++) dst[k] = (int)(toint(&v[i + 1 + k]) & 255);
            i += 5;
        } else if (x->i == 0x2C && nx && nx->t == VS) cur->tex = nx->s, i += 2;
        else if (x->i == 0x38) cur->blend = 1, i++;
        else if ((x->i == 0x46 || x->i == 0x4D || x->i == 0x4E || x->i == 0x4F || x->i == 0x50) && nx && isnum(nx))
            cur->alpha = (int)(toint(nx) & 255), i += 2;
        else if (x->i == 0x47) cur->flip = 1, i++;
        else i++;
    }
    return mats;
}
typedef struct { const char *rel, *name; int has_key, key[3], flip; } TexInfo;
static Vec rp_ti; /* TexInfo, in the order read: the last one of a (folder, name) wins */
static void read_textures(Arena *a, const char *rel, const u8 *d, size_t n, Vec *out) {
    if (!n) return;
    Prs P = parse(&A_tmp, d, n);
    int nv;
    Val *v = flatten(&A_tmp, &P, 0, P.nev, &nv);
    TexInfo *cur = NULL;
    for (int i = 0; i < nv; i++) {
        if (iskey(&v[i], 0x27) && i + 1 < nv && v[i + 1].t == VS) {
            cur = VP(a, *out, TexInfo);
            memset(cur, 0, sizeof *cur);
            cur->rel = rel, cur->name = slower(a, v[i + 1].s);
        } else if (cur && cur->name[0] && iskey(&v[i], 0x28)) cur->flip = 1;
        else if (cur && cur->name[0] && iskey(&v[i], 0x2C) && i + 3 < nv) {
            for (int k = 0; k < 3; k++) cur->key[k] = (int)(toint(&v[i + 1 + k]) & 255);
            cur->has_key = 1;
        }
    }
}
static const TexInfo *ti_get(const Vec *ti, const char *rel, const char *name) {
    for (int i = ti->n - 1; i >= 0; i--) {
        const TexInfo *t = &VA(*ti, TexInfo)[i];
        if ((!rel || !strcmp(t->rel, rel)) && !strcmp(t->name, name)) return t;
    }
    return NULL;
}

/* ---------------------------------------------------------------- texture.py */
static int decompress_block(const u8 *src, size_t n, size_t raw_len, Bytes *out) { /* 0 ok, 1 TextureError */
    size_t start = out->n;
    if (n) bput(out, src, 1);
    size_t i = 1;
    while (i < n) {
        u8 c = src[i++];
        for (int bit = 7; bit >= 0; bit--) {
            if (!((c >> bit) & 1)) {
                bput(out, &src[(size_t)pyidx((i64)i++, (i64)n)], 1);
                continue;
            }
            u8 t = at(src, n, i), lo = at(src, n, i + 1);
            i += 2;
            size_t off = (size_t)(t >> 4) << 8 | lo;
            if (!off) return out->n - start != raw_len;
            int k = t & 15;
            size_t ln = k ? (size_t)(18 - k) : (size_t)at(src, n, i++) + 18;
            for (size_t j = 0; j < ln; j++) {
                if (off > out->n - start) rp_fail("bytearray index out of range");
                u8 b = out->p[out->n - off];
                bput(out, &b, 1);
            }
        }
    }
    return 1; /* (no terminator) */
}
/* -> 0 ok (rgba malloc'ed), 1 TextureError */
static int decode_bmp(const u8 *b, size_t n, int *pw, int *ph, u8 **prgba) {
    if (n >= 2 && b[0] == 'B' && b[1] == 'M') return 1;
    int bits = at(b, n, 0) & 0x3C, ncol = at(b, n, 1) + 1;
    int w = (int)rd_int(b, n, 2, 2, 0), h = (int)rd_int(b, n, 4, 2, 0);
    if (bits != 4 && bits != 8 && bits != 24 && bits != 32) return 1;
    size_t p = 6;
    u8 pal[256][3];
    int npal = 0;
    if (bits <= 8 && !(b[0] & 0x80)) {
        for (int i = 0; i < ncol; i++) {
            pal[i][0] = at(b, n, p + (size_t)i * 3 + 2), pal[i][1] = at(b, n, p + (size_t)i * 3 + 1), pal[i][2] = at(b, n, p + (size_t)i * 3);
        }
        npal = ncol;
        p += (size_t)ncol * 3;
    }
    Bytes raw = {0};
    while (p + 4 <= n) {
        size_t rl = (size_t)rd_int(b, n, p, 2, 0), ln = (size_t)rd_int(b, n, p + 2, 2, 0);
        p += 4;
        size_t cl = p + ln <= n ? ln : (p <= n ? n - p : 0);
        if (ln >= rl) bput(&raw, b + p, cl);
        else if (decompress_block(b + p, cl, rl, &raw)) {
            free(raw.p);
            return 1;
        }
        p += ln;
    }
    size_t row = ((size_t)w * (size_t)bits + 7) / 8;
    if (raw.n < row * (size_t)h) {
        free(raw.p);
        return 1;
    }
    u8 *out = malloc((size_t)w * (size_t)h * 4 + 1);
    if (bits >= 24) {
        size_t bpp = (size_t)bits / 8;
        for (size_t i = 0; i < (size_t)w * (size_t)h; i++) {
            size_t q = (i / (size_t)w) * row + (i % (size_t)w) * bpp;
            if (q + bpp > raw.n) rp_fail("index out of range");
            out[i * 4] = raw.p[q + 2], out[i * 4 + 1] = raw.p[q + 1], out[i * 4 + 2] = raw.p[q];
            out[i * 4 + 3] = bpp == 4 ? raw.p[q + 3] : 255;
        }
    } else {
        for (size_t i = 0; i < (size_t)w * (size_t)h; i++) {
            int ci;
            if (bits == 8) ci = raw.p[i];
            else {
                size_t x = i % (size_t)w, y = i / (size_t)w;
                u8 byte = raw.p[y * row + (x >> 1)];
                ci = (x & 1) == 0 ? byte >> 4 : byte & 15;
            }
            if (ci < ncol) {
                if (ci >= npal) rp_fail("list index out of range");
                out[i * 4] = pal[ci][0], out[i * 4 + 1] = pal[ci][1], out[i * 4 + 2] = pal[ci][2];
            } else out[i * 4] = 255, out[i * 4 + 1] = 0, out[i * 4 + 2] = 255;
            out[i * 4 + 3] = 255;
        }
    }
    free(raw.p);
    *pw = w, *ph = h, *prgba = out;
    return 0;
}
static void colorkey(u8 *rgba, size_t px, const int *k) {
    for (size_t i = 0; i < px; i++)
        if (rgba[i * 4] == k[0] && rgba[i * 4 + 1] == k[1] && rgba[i * 4 + 2] == k[2]) rgba[i * 4 + 3] = 0;
}
static void flip_rows(u8 *rgba, int w, int h) {
    size_t row = (size_t)w * 4;
    u8 *tmp = malloc(row + 1);
    for (int y = 0; y < h / 2; y++) {
        memcpy(tmp, rgba + (size_t)y * row, row);
        memcpy(rgba + (size_t)y * row, rgba + (size_t)(h - 1 - y) * row, row);
        memcpy(rgba + (size_t)(h - 1 - y) * row, tmp, row);
    }
    free(tmp);
}
static void write_brt(const char *rel, int w, int h, const u8 *rgba) {
    Bytes b = {0};
    int flags = 0;
    for (size_t i = 0; i < (size_t)w * (size_t)h; i++)
        if (rgba[i * 4 + 3] < 255) {
            flags = 1;
            break;
        }
    bput(&b, "BRT1", 4);
    bu16(&b, w), bu16(&b, h), bu8(&b, 0), bu8(&b, flags), bu16(&b, 0);
    bput(&b, rgba, (size_t)w * (size_t)h * 4);
    write_bytes(rel, &b);
}

/* the textures made so far: dst_rel -> 1 done, 2 failed (rip.py's tex_done / tex_fail) */
#define TEXSET 16384
static const char *rp_texk[TEXSET];
static u8 rp_texv[TEXSET];
static unsigned shash(const char *s) {
    unsigned h = 2166136261u;
    for (; *s; s++) h = (h ^ (u8)*s) * 16777619u;
    return h;
}
static u8 *tex_state(const char *k, int add) {
    unsigned i = shash(k) & (TEXSET - 1);
    for (int n = 0; n < TEXSET; n++, i = (i + 1) & (TEXSET - 1)) {
        if (!rp_texk[i]) {
            if (!add) return NULL;
            rp_texk[i] = sdup(&A_perm, k, strlen(k));
            return &rp_texv[i];
        }
        if (!strcmp(rp_texk[i], k)) return &rp_texv[i];
    }
    rp_fail("too many textures");
    return NULL;
}
static int rp_ntex, rp_ntexfail;
/* rip.resolve_tex(rel_dir, info_dir)(name) */
static const char *resolve_tex(const char *rel_dir, const char *info_dir, const char *name) {
    const char *key = sfmt(&A_tmp, "%s.BMP", supper(&A_tmp, name));
    const char *dirs[3] = {rel_dir, "GAMEDATA/COMMON", "MENUDATA"};
    for (int k = 0; k < 3; k++) {
        const JFile *src = jfind(dirs[k], key);
        if (!src) continue;
        const char *dst = sfmt(&A_tmp, "%s.brt", slower(&A_tmp, sfmt(&A_tmp, "%s/%s", dirs[k], name)));
        u8 *st = tex_state(dst, 0);
        if (!st || !*st) {
            int w, h;
            u8 *rgba;
            if (decode_bmp(src->d, src->n, &w, &h, &rgba)) {
                *tex_state(dst, 1) = 2, rp_ntexfail++;
            } else {
                const char *ln = slower(&A_tmp, name);
                const TexInfo *in = ti_get(&rp_ti, info_dir ? info_dir : rel_dir, ln);
                if (!in) in = ti_get(&rp_ti, rel_dir, ln);
                if (!in) in = ti_get(&rp_ti, dirs[k], ln);
                if (in ? in->has_key : 0) colorkey(rgba, (size_t)w * (size_t)h, in->key);
                if (in ? in->flip : 1) flip_rows(rgba, w, h);
                write_brt(dst, w, h, rgba);
                free(rgba);
                *tex_state(dst, 1) = 1, rp_ntex++;
            }
            st = tex_state(dst, 0);
        }
        return *st == 1 ? sdup(&A_perm, dst, strlen(dst)) : NULL;
    }
    return NULL;
}

/* ---------------------------------------------------------------- model.py: GDB -> BRM */
typedef struct { double p[3], uv[2]; i64 c[4]; i64 bone; } MV;
typedef struct { i64 mat, bone, first, count; } MP;
typedef struct { const char *tex; i64 rgba[4]; int flags, flip; } MM;
typedef struct { MV *v; int nv; i64 *idx; int ni; MP *p; int np; MM *m; int nm; Val scale; int skinned; int dropped; } Model;
#define MAT_TEXTURED 1
#define MAT_ALPHA 2
static double L_n[3]; /* model.LIGHT normalised */
#define AMBIENT 0.45
static void norm3(const double *v, double *o) {
    double l = sqrt(0 + v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (l == 0) l = 1.0;
    o[0] = v[0] / l, o[1] = v[1] / l, o[2] = v[2] / l;
}
static double light_k(const double *nn) {
    double n[3];
    norm3(nn, n);
    double d = n[0] * L_n[0] + n[1] * L_n[1] + n[2] * L_n[2];
    double m = d > 0.0 ? d : 0.0;
    double k = AMBIENT + m;
    return k < 1.0 ? k : 1.0;
}
static void convert_model(const u8 *g, size_t gn, const u8 *md, size_t mdn, const char *rel, Model *M) {
    Arena *a = &A_tmp;
    memset(M, 0, sizeof *M);
    Prs P = parse(a, g, gn);
    int nb;
    Block *bl = blocks(a, &P, &nb);
    const Block *bm = blk(bl, nb, 0x27), *bs = blk(bl, nb, 0x33);
    Vec matnames = {0};
    if (bm) {
        int n;
        Val *v = flatten(a, &P, bm->b0, bm->b1, &n);
        for (int i = 0; i < n; i++)
            if (v[i].t == VS) *VP(a, matnames, const char *) = v[i].s;
    }
    Val scale = mkv(VF);
    scale.f = 1.0;
    if (bs) {
        if (bs->ninl < 1) rp_fail("list index out of range");
        scale = bs->inl[0];
    }
    static const int vkeys[4] = {0x34, 0x28, 0x29, 0x2A}, strides[4] = {3, 5, 8, 9};
    const Block *bv = NULL;
    int stride = 0;
    for (int k = 0; k < 4 && !bv; k++)
        if ((bv = blk(bl, nb, vkeys[k]))) stride = strides[k];
    if (!bv) rp_fail("no vertex block");
    if (!bv->has_cnt) rp_fail("unsupported operand type(s) for *: 'NoneType' and 'int'");
    i64 vcount = bv->cnt;
    int nvals;
    Val *vals = flatten(a, &P, bv->b0, bv->b1, &nvals);
    if ((i64)nvals != vcount * stride) rp_fail("vertex stream %d != %d*%d", nvals, (int)vcount, stride);
    const Block *bt = blk(bl, nb, 0x2D);
    if (!bt) rp_fail("KeyError 45");
    int ntv;
    Val *tv = flatten(a, &P, bt->b0, bt->b1, &ntv);
    i64 *tris = al(a, sizeof(i64) * (size_t)(ntv + 1));
    for (int i = 0; i < ntv; i++) tris[i] = toint(&tv[i]);
    Vec mdefs = read_materials(a, md, mdn);

    Vec mats = {0};
    for (int i = 0; i < matnames.n; i++) {
        const char *nm = VA(matnames, const char *)[i];
        Mat def, *m = mat_find(&mdefs, nm);
        if (!m) mat_default(&def, nm), m = &def;
        const char *tex = m->tex && m->tex[0] ? resolve_tex(rel, NULL, m->tex) : NULL;
        MM *o = VP(a, mats, MM);
        o->rgba[0] = m->dif[0], o->rgba[1] = m->dif[1], o->rgba[2] = m->dif[2];
        o->rgba[3] = floordiv((i64)m->dif[3] * m->alpha, 255);
        o->flags = (tex ? MAT_TEXTURED : 0) | (m->blend || o->rgba[3] < 255 ? MAT_ALPHA : 0);
        o->flip = m->flip, o->tex = tex ? tex : "";
    }
    int nmats = mats.n;
    MM *mt = VA(mats, MM);

    Vec parts = {0}, idx = {0};
    const Block *bp = blk(bl, nb, 0x2E);
    int npv = 0;
    Val *pv = bp ? flatten(a, &P, bp->b0, bp->b1, &npv) : NULL;
    i64 cache[64];
    for (int i = 0; i < 64; i++) cache[i] = -1;
    i64 mat = 0, bone = 0;
    Vec stack = {0};
    int dropped = 0;
    i64 *vmat = al(a, sizeof(i64) * (size_t)(vcount + 1)), *vbone = al(a, sizeof(i64) * (size_t)(vcount + 1));
    memset(vmat, 0, sizeof(i64) * (size_t)(vcount + 1)), memset(vbone, 0, sizeof(i64) * (size_t)(vcount + 1));
    int i = 0;
#define PV(j) (&pv[pyidx((i64)(j), npv)])
    while (i < npv) {
        i64 k = pv[i].t == VK ? pv[i].i : -1;
        if (k == 0x27) mat = toint(PV(i + 1)), i += 2;
        else if (k == 0x32) bone = toint(PV(i + 1)), i += 2;
        else if (k == 0x2F) *VP(a, stack, i64) = bone, bone = toint(PV(i + 1)), i += 2;
        else if (k == 0x30) bone = stack.n ? VA(stack, i64)[--stack.n] : 0, i++;
        else if (k == 0x31) {
            if (i + 4 > npv) rp_fail("not enough values to unpack");
            i64 slot = toint(&pv[i + 1]), vs = toint(&pv[i + 2]), vc = toint(&pv[i + 3]);
            for (i64 j = 0; j < vc; j++)
                if (slot + j < 64 && vs + j < vcount) {
                    cache[pyidx(slot + j, 64)] = vs + j;
                    vmat[pyidx(vs + j, vcount)] = mat;
                    vbone[pyidx(vs + j, vcount)] = bone;
                }
            i += 4;
        } else if (k == 0x2D) {
            i64 s = toint(PV(i + 1)), c = toint(PV(i + 2));
            i64 first = idx.n;
            int flip = 0;
            if (mat < nmats) flip = mt[pyidx(mat, nmats)].flip;
            /* tris[3*s : 3*(s+c)] */
            i64 a0 = 3 * s, a1 = 3 * (s + c), tn = ntv;
            if (a0 < 0) a0 += tn;
            if (a0 < 0) a0 = 0;
            if (a0 > tn) a0 = tn;
            if (a1 < 0) a1 += tn;
            if (a1 < 0) a1 = 0;
            if (a1 > tn) a1 = tn;
            if (a1 < a0) a1 = a0;
            for (i64 q = 0; q < (a1 - a0) - 2; q += 3) {
                i64 abc[3];
                int none = 0;
                for (int z = 0; z < 3; z++) {
                    i64 t = tris[a0 + q + z];
                    abc[z] = t < 64 ? cache[pyidx(t, 64)] : -1;
                    if (abc[z] < 0) none = 1;
                }
                if (none) {
                    dropped++;
                    continue;
                }
                *VP(a, idx, i64) = abc[0];
                *VP(a, idx, i64) = flip ? abc[2] : abc[1];
                *VP(a, idx, i64) = flip ? abc[1] : abc[2];
            }
            MP *pp = VP(a, parts, MP);
            pp->mat = mat, pp->bone = bone, pp->first = first, pp->count = idx.n - first;
            i += 3;
        } else rp_fail("unknown 2E command");
    }
#undef PV
    if (!npv) {
        for (int t = 0; t < ntv; t++)
            if (tris[t] < vcount) *VP(a, idx, i64) = tris[t];
        MP *pp = VP(a, parts, MP);
        pp->mat = 0, pp->bone = 0, pp->first = 0, pp->count = idx.n;
    }
    MV *verts = al(a, sizeof(MV) * (size_t)(vcount + 1));
    double sc = num(&scale);
    for (i64 j = 0; j < vcount; j++) {
        Val *v = &vals[j * stride];
        MV *o = &verts[j];
        o->p[0] = num(&v[0]) * sc, o->p[1] = num(&v[2]) * sc, o->p[2] = negn(&v[1]) * sc;
        double u = 0, t = 0;
        if (stride >= 5) u = num(&v[3]), t = num(&v[4]);
        static const MM def = {"", {255, 255, 255, 255}, 0, 0};
        const MM *m = vmat[j] < nmats ? &mt[pyidx(vmat[j], nmats)] : &def;
        if (stride == 8) {
            double nn[3] = {num(&v[5]), num(&v[7]), negn(&v[6])};
            double k = light_k(nn);
            o->c[0] = (i64)(m->rgba[0] * k), o->c[1] = (i64)(m->rgba[1] * k), o->c[2] = (i64)(m->rgba[2] * k), o->c[3] = m->rgba[3];
        } else if (stride == 9) {
            for (int z = 0; z < 4; z++) o->c[z] = floordiv((toint(&v[5 + z]) & 255) * m->rgba[z], 255);
        } else
            for (int z = 0; z < 4; z++) o->c[z] = m->rgba[z];
        if (!(m->flags & MAT_TEXTURED)) u = t = 0.0;
        o->uv[0] = u, o->uv[1] = t;
        o->bone = vbone[j];
    }
    int skinned = 0;
    if (bp)
        for (i64 j = 0; j < vcount; j++) skinned |= vbone[j] != 0;
    M->v = verts, M->nv = (int)vcount, M->idx = VA(idx, i64), M->ni = idx.n, M->p = VA(parts, MP), M->np = parts.n;
    M->m = mt, M->nm = nmats, M->scale = scale, M->skinned = skinned, M->dropped = dropped;
}
static int frac_bits(double maxabs, int cap) {
    if (maxabs <= 0) return cap;
    double f = floor(log2(32767.0 / maxabs));
    if (!isfinite(f)) rp_fail("cannot convert float infinity to integer");
    i64 v = (i64)f;
    if (v > cap) v = cap;
    return v < 0 ? 0 : (int)v;
}
static i64 qv(double v, double s) {
    double r = v * s;
    if (!isfinite(r)) rp_fail("cannot convert float to integer");
    r = nearbyint(r);
    return r > 32767 ? 32767 : r < -32768 ? -32768 : (i64)r;
}
static void write_brm(const Model *m, Bytes *b) {
    if (m->nv > 65535) rp_fail("too many vertices for u16 indices");
    double pmax = 1.0, umax = 1.0;
    int first = 1;
    for (int i = 0; i < m->nv; i++)
        for (int k = 0; k < 3; k++) {
            double a = fabs(m->v[i].p[k]);
            if (first || a > pmax) pmax = a, first = 0;
        }
    first = 1;
    for (int i = 0; i < m->nv; i++)
        for (int k = 0; k < 2; k++) {
            double a = fabs(m->v[i].uv[k]);
            if (first || a > umax) umax = a, first = 0;
        }
    int pf = frac_bits(pmax, 14), uf = frac_bits(umax, 14);
    double ps = (double)(1 << pf), us = (double)(1 << uf);
    double bmin[3] = {0, 0, 0}, bmax[3] = {0, 0, 0}, radius = 0.0;
    for (int k = 0; k < 3; k++)
        for (int i = 0; i < m->nv; i++) {
            double x = m->v[i].p[k];
            if (!i || x < bmin[k]) bmin[k] = x;
            if (!i || x > bmax[k]) bmax[k] = x;
        }
    for (int i = 0; i < m->nv; i++) {
        const double *p = m->v[i].p;
        double r = sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
        if (!i || r > radius) radius = r;
    }
    bput(b, "BRM1", 4);
    bu32(b, m->nv), bu32(b, m->ni), bu16(b, m->np), bu16(b, m->nm);
    bs8(b, pf), bs8(b, uf), bu16(b, m->skinned ? 1 : 0);
    for (int k = 0; k < 3; k++) bf32(b, bmin[k]);
    for (int k = 0; k < 3; k++) bf32(b, bmax[k]);
    bf32(b, radius);
    for (int i = 0; i < m->nm; i++) {
        bstr(b, m->m[i].tex, 31, 32);
        for (int k = 0; k < 4; k++) bu8(b, m->m[i].rgba[k]);
        bu32(b, m->m[i].flags);
    }
    for (int i = 0; i < m->np; i++) {
        bu16(b, m->p[i].mat), bu8(b, m->p[i].bone & 255), bu8(b, 0), bu32(b, m->p[i].first), bu32(b, m->p[i].count);
    }
    bpad(b, 32);
    for (int i = 0; i < m->nv; i++) {
        const MV *v = &m->v[i];
        bs16(b, qv(v->p[0], ps)), bs16(b, qv(v->p[1], ps)), bs16(b, qv(v->p[2], ps));
        bs16(b, qv(v->uv[0], us)), bs16(b, qv(v->uv[1], us));
        for (int k = 0; k < 4; k++) bu8(b, v->c[k]);
        bu16(b, v->bone);
    }
    bpad(b, 32);
    for (int i = 0; i < m->ni; i++) bu16(b, m->idx[i]);
    bpad(b, 32);
}

/* ---------------------------------------------------------------- skeleton.py: SDB + ADB -> BRS */
typedef struct { const char *name, *parent; Val pos[4], quat[4]; int npos, nquat; i64 pidx; } Bone;
static Vec read_sdb(Arena *a, const u8 *d, size_t n) {
    Prs P = parse(a, d, n);
    int nv;
    Val *v = flatten(a, &P, 0, P.nev, &nv);
    Vec bones = {0};
    Bone *cur = NULL;
    int i = 0;
    while (i < nv) {
        if (iskey(&v[i], 0x27) && i + 1 < nv && v[i + 1].t == VS) {
            cur = VP(a, bones, Bone);
            memset(cur, 0, sizeof *cur);
            cur->name = v[i + 1].s;
            cur->npos = 3, cur->nquat = 4;
            for (int k = 0; k < 3; k++) cur->pos[k] = mkv(VI);
            for (int k = 0; k < 4; k++) cur->quat[k] = mkv(VI);
            cur->quat[3].i = 1;
            i += 2;
        } else if (cur && iskey(&v[i], 0x28)) {
            cur->npos = 0;
            for (int k = i + 1; k < i + 4 && k < nv; k++) cur->pos[cur->npos++] = v[k];
            i += 4;
        } else if (cur && iskey(&v[i], 0x29)) {
            cur->nquat = 0;
            for (int k = i + 1; k < i + 5 && k < nv; k++) cur->quat[cur->nquat++] = v[k];
            i += 5;
        } else if (cur && iskey(&v[i], 0x2A) && v[pyidx(i + 1, nv)].t == VS) cur->parent = v[i + 1].s, i += 2;
        else i++;
    }
    Bone *b = VA(bones, Bone);
    for (int j = 0; j < bones.n; j++) {
        b[j].pidx = -1;
        if (b[j].parent) {
            const char *pl = slower(a, b[j].parent);
            for (int k = 0; k < bones.n; k++)
                if (!strcmp(slower(a, b[k].name), pl)) {
                    b[j].pidx = k;
                    break;
                }
        }
    }
    return bones;
}
typedef struct { const char *name; Val first, frames, loop, fps; } Clip;
typedef struct { Val *vecs, *quats; int nvec, nquat; i64 *frames; int nframes; i64 *tracks; int ntracks; Clip *clips; int nclips; } Anim;
static void read_adb(Arena *a, const u8 *d, size_t n, Anim *A) {
    memset(A, 0, sizeof *A);
    Prs P = parse(a, d, n);
    int nb;
    Block *bl = blocks(a, &P, &nb);
    /* the pools: key 28/29/2A at depth 0 in the 27 block, then their values */
    Vec pool[3] = {{0}, {0}, {0}};
    int have[3] = {0, 0, 0};
    const Block *b27 = blk(bl, nb, 0x27);
    if (b27) {
        Vec *cur = NULL;
        int depth = 0, cur_ok = 0;
        for (int i = b27->b0; i < b27->b1; i++) {
            const Ev *e = &P.ev[i];
            if (e->k == E_KEY && !depth) {
                i64 k = P.val[e->v0].i;
                int slot = k == 0x28 ? 0 : k == 0x29 ? 1 : k == 0x2A ? 2 : -1;
                static Vec junk;
                memset(&junk, 0, sizeof junk);
                if (slot >= 0) memset(&pool[slot], 0, sizeof pool[slot]), have[slot] = 1, cur = &pool[slot];
                else cur = &junk;
                cur_ok = 1;
            } else if (e->k == E_OPEN) depth++;
            else if (e->k == E_CLOSE) depth--;
            else if (cur_ok && depth > 0 && e->k != E_COUNT)
                for (int j = 0; j < e->nv; j++) *VP(a, *cur, Val) = P.val[e->v0 + j];
        }
    }
    Val *vv = VA(pool[0], Val), *qq = VA(pool[1], Val);
    (void)have;
    A->vecs = vv, A->nvec = pool[0].n >= 3 ? (pool[0].n - 3) / 3 + 1 : 0;
    A->quats = qq, A->nquat = pool[1].n >= 4 ? (pool[1].n - 4) / 4 + 1 : 0;
    A->nframes = pool[2].n;
    A->frames = al(a, sizeof(i64) * (size_t)(pool[2].n + 1));
    for (int i = 0; i < pool[2].n; i++) A->frames[i] = toint(&VA(pool[2], Val)[i]);
    const Block *b2b = blk(bl, nb, 0x2B);
    if (b2b) {
        int nt;
        Val *t = flatten(a, &P, b2b->b0, b2b->b1, &nt);
        A->tracks = al(a, sizeof(i64) * (size_t)(nt + 1));
        for (int i = 0; i < nt; i++) A->tracks[i] = toint(&t[i]);
        A->ntracks = nt >= 6 ? (nt - 6) / 6 + 1 : 0;
    }
    const Block *b2c = blk(bl, nb, 0x2C);
    if (b2c) {
        int nv;
        Val *v = flatten(a, &P, b2c->b0, b2c->b1, &nv);
        Vec clips = {0};
        Clip *cur = NULL;
        for (int i = 0; i < nv; i++) {
            if (iskey(&v[i], 0x2C) && i + 1 < nv && v[i + 1].t == VS) {
                cur = VP(a, clips, Clip);
                cur->name = v[i + 1].s;
                cur->first = mkv(VI), cur->frames = mkv(VI), cur->loop = mkv(VI), cur->fps = mkv(VF);
                cur->frames.i = 1, cur->loop.i = 1, cur->fps.f = 30.0;
            } else if (cur && v[i].t == VK && i + 1 < nv && v[i + 1].t != VK) {
                i64 k = v[i].i;
                if (k == 0x2B) cur->first = v[i + 1];
                else if (k == 0x2D) cur->frames = v[i + 1];
                else if (k == 0x2E) cur->loop = v[i + 1];
                else if (k == 0x2F) cur->fps = v[i + 1];
            }
        }
        A->clips = VA(clips, Clip), A->nclips = clips.n;
    }
}
static void v_engine(const Val *v, int n, double s, Bytes *b) {
    if (n < 3) rp_fail("tuple index out of range");
    bf32(b, num(&v[0]) * s), bf32(b, num(&v[2]) * s), bf32(b, negn(&v[1]) * s);
}
static void q_engine(const Val *q, int n, Bytes *b) {
    if (n < 4) rp_fail("tuple index out of range");
    bf32(b, num(&q[0])), bf32(b, num(&q[2])), bf32(b, negn(&q[1])), bf32(b, num(&q[3]));
}
static void write_brs(const Vec *bones, const Anim *A, double scale, Bytes *b) {
    bput(b, "BRS1", 4);
    bu16(b, bones->n), bu16(b, A ? A->nclips : 0), bu16(b, A ? A->ntracks : 0), bu16(b, A ? A->nframes : 0);
    bu16(b, A ? A->nquat : 0), bu16(b, A ? A->nvec : 0);
    for (int i = 0; i < bones->n; i++) {
        const Bone *x = &VA(*bones, Bone)[i];
        bstr(b, x->name, 15, 16);
        if (x->pidx < -32768 || x->pidx > 32767) rp_fail("short format");
        bs16(b, x->pidx), bu16(b, 0);
        v_engine(x->pos, x->npos, scale, b);
        q_engine(x->quat, x->nquat, b);
    }
    if (!A) {
        return;
    }
    for (int i = 0; i < A->nclips; i++) {
        const Clip *c = &A->clips[i];
        bstr(b, c->name, 15, 16);
        bu16(b, toint(&c->first)), bu16(b, toint(&c->frames)), bu16(b, toint(&c->loop)), bu16(b, 0);
        bf32(b, num(&c->fps));
    }
    for (int i = 0; i < A->ntracks * 6; i++) bu16(b, A->tracks[i] & 0xFFFF);
    for (int i = 0; i < A->nframes; i++) bu16(b, A->frames[i]);
    if (A->nframes & 1) bu16(b, 0);
    for (int i = 0; i < A->nquat; i++) q_engine(&A->quats[i * 4], 4, b);
    for (int i = 0; i < A->nvec; i++) v_engine(&A->vecs[i * 3], 3, scale, b);
}

/* ---------------------------------------------------------------- sound.py: ALP ADPCM -> BRA1 */
static const int k_step[89] = {7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88,
                               97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658,
                               724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660,
                               4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818,
                               18500, 20350, 22385, 24623, 27086, 29794, 32767};
static const int k_index[16] = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};
typedef struct { int rate, ch; int *s[8]; size_t n[8]; } Snd;
/* 0 ok, 1 not ALP (rip.py skips the file) */
static int decode_alp(const u8 *d, size_t n, Snd *o) {
    memset(o, 0, sizeof *o);
    if (n < 4 || memcmp(d, "ALP ", 4)) return 1;
    if (n < 8) return 1;
    size_t start = (size_t)rd_int(d, n, 4, 4, 0) + 8;
    if (n <= 15) return 1;
    int ch = d[15] ? d[15] : 1;
    if (start >= 0x14) {
        if (20 > n) return 1;
        o->rate = (int)rd_int(d, n, 16, 4, 0);
    } else o->rate = 22050;
    if (ch > 8) rp_fail("too many channels");
    o->ch = ch;
    size_t bytes = start < n ? n - start : 0;
    for (int c = 0; c < ch; c++) o->s[c] = malloc(sizeof(int) * (bytes / (size_t)ch * 2 + 4));
    int pred[8] = {0}, idx[8] = {0};
    for (size_t k = 0; k < bytes; k++) {
        int c = (int)(k % (size_t)ch);
        int p = pred[c], i = idx[c];
        u8 b = d[start + k];
        for (int h = 0; h < 2; h++) {
            int nib = h ? b & 15 : b >> 4;
            int dd = ((nib & 7) * k_step[i]) >> 2;
            p = nib & 8 ? p - dd : p + dd;
            p = p < -32768 ? -32768 : p > 32767 ? 32767 : p;
            i += k_index[nib];
            i = i < 0 ? 0 : i > 88 ? 88 : i;
            o->s[c][o->n[c]++] = p;
        }
        pred[c] = p, idx[c] = i;
    }
    return 0;
}
static void snd_free(Snd *s) {
    for (int c = 0; c < 8; c++) free(s->s[c]);
}
static void write_bra(int rate, int **ch, size_t *chn, int nch, int remove_dc, Bytes *b) {
    size_t n = chn[0];
    i64 mean[8] = {0};
    if (remove_dc)
        for (int c = 0; c < nch; c++) {
            i64 sum = 0;
            for (size_t i = 0; i < chn[c]; i++) sum += ch[c][i];
            mean[c] = floordiv(sum, chn[c] ? (i64)chn[c] : 1);
        }
    bput(b, "BRA1", 4);
    bu32(b, rate), bu32(b, (i64)n), bu32(b, nch);
    bput(b, NULL, 16);
    for (size_t i = 0; i < n; i++)
        for (int c = 0; c < nch; c++) {
            if (i >= chn[c]) rp_fail("list index out of range");
            i64 x = ch[c][i] - mean[c];
            x = x < -32768 ? -32768 : x > 32767 ? 32767 : x;
            bs16(b, x);
        }
    bpad(b, 32);
}

/* ---------------------------------------------------------------- gcb.py: the driver builder's hats */
typedef struct { Val x, y, z, u, v; double nx, ny, nz; } GV;
typedef struct { const char *mat; i64 *t; int n; } GGroup;
typedef struct { const char *name; double scale; Vec groups; } GModel;
typedef struct { GV *v; int nv; Vec models; Vec order; } Gcb;
static void gcb_rec(Arena *a, Vec *verts, const Val *r, int n) {
    if (n < 8) rp_fail("not enough values to unpack");
    GV *g = VP(a, *verts, GV);
    g->x = r[0], g->y = r[1], g->z = r[2], g->u = r[3], g->v = r[4];
    double nn[3];
    for (int k = 0; k < 3; k++) {
        i64 c = toint(&r[5 + k]);
        nn[k] = (double)(c > 127 ? c - 256 : c) / 127.0;
    }
    g->nx = nn[0], g->ny = nn[1], g->nz = nn[2];
}
static GModel *gcb_model(Gcb *G, const char *name) {
    for (int i = G->models.n - 1; i >= 0; i--)
        if (!strcmp(VA(G->models, GModel)[i].name, name)) return &VA(G->models, GModel)[i];
    return NULL;
}
static void gcb_read(Arena *a, const u8 *d, size_t dn, Gcb *G) {
    memset(G, 0, sizeof *G);
    Prs P = parse(a, d, dn);
    Vec verts = {0};
    int i = 0, n = P.nev;
#define EVK(j) (P.ev[j].k)
#define EVV(j) (&P.val[P.ev[j].v0])
    while (i < n && !(EVK(i) == E_KEY && EVV(i)->i == 0x28)) i++;
    i++;
    int depth = 0;
    while (i < n) {
        int k = EVK(i);
        if (k == E_OPEN) depth++;
        else if (k == E_CLOSE) {
            depth--;
            if (!depth) {
                i++;
                break;
            }
        } else if (k == E_RECS) {
            int rl = P.ev[i].nrec ? P.ev[i].nv / P.ev[i].nrec : 0;
            for (int r = 0; r < P.ev[i].nrec; r++) gcb_rec(a, &verts, EVV(i) + r * rl, rl);
        } else if (k == E_REC) gcb_rec(a, &verts, EVV(i), P.ev[i].nv);
        i++;
    }
    G->v = VA(verts, GV), G->nv = verts.n;
    GModel *cur = NULL;
    const char *mat = NULL;
    while (i < n) {
        int k = EVK(i);
        if (k == E_KEY && EVV(i)->i == 0x2C && i + 1 < n && EVK(i + 1) == E_STR) {
            const char *nm = slower(a, EVV(i + 1)->s);
            GModel *m = gcb_model(G, nm);
            if (!m) m = VP(a, G->models, GModel), m->name = nm;
            memset(&m->groups, 0, sizeof m->groups);
            m->scale = 1.0;
            cur = m;
            *VP(a, G->order, const char *) = nm;
            i += 2;
            continue;
        }
        if (cur && k == E_KEY && EVV(i)->i == 0x2D && i + 1 < n && EVK(i + 1) == E_F32) {
            cur->scale = EVV(i + 1)->f;
            i += 2;
            continue;
        }
        if (cur && k == E_KEY && EVV(i)->i == 0x27 && i + 1 < n && EVK(i + 1) == E_STR) {
            mat = slower(a, EVV(i + 1)->s);
            i += 2;
            continue;
        }
        if (cur && k == E_KEY && EVV(i)->i == 0x2A && mat) {
            int j = i + 1, dd = 0;
            Vec tri = {0};
            while (j < n) {
                int kk = EVK(j);
                if (kk == E_OPEN) dd++;
                else if (kk == E_CLOSE) {
                    dd--;
                    if (!dd) break;
                } else if (dd > 0 && (kk == E_RECS || kk == E_REC || kk == E_ARR || kk == E_INT))
                    for (int z = 0; z < P.ev[j].nv; z++) *VP(a, tri, i64) = toint(EVV(j) + z);
                j++;
            }
            GGroup *g = VP(a, cur->groups, GGroup);
            g->mat = mat, g->t = VA(tri, i64), g->n = tri.n;
            mat = NULL;
            i = j + 1;
            continue;
        }
        i++;
    }
#undef EVK
#undef EVV
}
#define FACE_TEX "menudata/winrrcar/lh_dflt.brt"
enum { GT_HATS, GT_NONE };
static const char *gcb_tex(int mode, const char *n) {
    if (mode == GT_NONE) return NULL;
    if (!strcmp(slower(&A_tmp, n), "il_hair")) return resolve_tex("GAMEDATA/COMMON", "MENUDATA/PARTDB", n);
    return resolve_tex("MENUDATA/PARTDB", NULL, n);
}
/* skip: "face" groups left out (1) or none (0); only_face: only them */
static void gcb_convert(const Gcb *G, const GModel *mdl, Vec *mdefs, int texmode, int skip_face, int only_face, double scale, Model *M) {
    Arena *a = &A_tmp;
    memset(M, 0, sizeof *M);
    double s = mdl->scale;
    Vec ov = {0}, idx = {0}, parts = {0}, mats = {0};
    for (int gi = 0; gi < mdl->groups.n; gi++) {
        const GGroup *g = &VA(mdl->groups, GGroup)[gi];
        int face = !strcmp(g->mat, "face");
        if ((skip_face && face) || (only_face && !face) || g->n < 3) continue;
        Mat def, *m = mat_find(mdefs, g->mat);
        if (!m) mat_default(&def, g->mat), m = &def;
        const char *tex = m->tex && m->tex[0] ? gcb_tex(texmode, m->tex) : NULL;
        i64 r = m->dif[0], gg = m->dif[1], bb = m->dif[2], aa = m->dif[3];
        if (face) tex = FACE_TEX, r = gg = bb = aa = 255;
        aa = floordiv(aa * m->alpha, 255);
        int flags = (tex ? MAT_TEXTURED : 0) | (m->blend || aa < 255 ? MAT_ALPHA : 0);
        int mi = mats.n;
        MM *mm = VP(a, mats, MM);
        mm->tex = tex ? tex : "", mm->rgba[0] = r, mm->rgba[1] = gg, mm->rgba[2] = bb, mm->rgba[3] = aa, mm->flags = flags, mm->flip = 0;
        i64 first = idx.n;
        int nv = G->nv;
        int *remap = al(a, sizeof(int) * (size_t)(2 * nv + 1));
        for (int z = 0; z < 2 * nv + 1; z++) remap[z] = -1;
        for (int q = 0; q < g->n / 3 * 3; q++) {
            i64 t = g->t[q];
            if (t < -nv || t >= nv) rp_fail("list index out of range");
            int key = (int)(t + nv);
            if (remap[key] < 0) {
                const GV *v = &G->v[pyidx(t, nv)];
                double nn[3] = {v->nx, v->nz, -v->ny};
                double k = light_k(nn);
                MV *o = VP(a, ov, MV);
                o->c[0] = (i64)(r * k), o->c[1] = (i64)(gg * k), o->c[2] = (i64)(bb * k), o->c[3] = aa;
                if (tex) o->uv[0] = num(&v->u) / 4096.0, o->uv[1] = num(&v->v) / 4096.0;
                else o->uv[0] = o->uv[1] = 0.0;
                o->p[0] = num(&v->x) * s * scale, o->p[1] = num(&v->z) * s * scale, o->p[2] = negn(&v->y) * s * scale;
                o->bone = 0;
                remap[key] = ov.n - 1;
            }
            *VP(a, idx, i64) = remap[key];
        }
        MP *pp = VP(a, parts, MP);
        pp->mat = mi, pp->bone = 0, pp->first = first, pp->count = idx.n - first;
    }
    M->v = VA(ov, MV), M->nv = ov.n, M->idx = VA(idx, i64), M->ni = idx.n, M->p = VA(parts, MP), M->np = parts.n;
    M->m = VA(mats, MM), M->nm = mats.n;
    M->scale = mkv(VF), M->scale.f = s;
}
static GModel head_tris(Arena *a, const Gcb *G, const GModel *m, double zmax) {
    GModel o;
    memset(&o, 0, sizeof o);
    o.name = m->name, o.scale = m->scale;
    for (int gi = 0; gi < m->groups.n; gi++) {
        const GGroup *g = &VA(m->groups, GGroup)[gi];
        Vec keep = {0};
        for (int q = 0; q < g->n - 2; q += 3) {
            int ok = 1;
            for (int z = 0; z < 3; z++) ok &= num(&G->v[pyidx(g->t[q + z], G->nv)].z) * m->scale <= zmax;
            if (ok)
                for (int z = 0; z < 3; z++) *VP(a, keep, i64) = g->t[q + z];
        }
        GGroup *ng = VP(a, o.groups, GGroup);
        ng->mat = g->mat, ng->t = VA(keep, i64), ng->n = keep.n;
    }
    return o;
}

/* ---------------------------------------------------------------- pieces.py: the car builder's bricks */
static Val *pc_flat(Arena *a, const Prs *P, i64 key, int *n) {
    Vec o = {0};
    int on = 0;
    for (int i = 0; i < P->nev; i++) {
        const Ev *e = &P->ev[i];
        if (e->k == E_KEY) {
            on = P->val[e->v0].i == key;
            continue;
        }
        if (!on) continue;
        if (e->k == E_ARR || e->k == E_INT || e->k == E_STR)
            for (int j = 0; j < e->nv; j++) *VP(a, o, Val) = P->val[e->v0 + j];
    }
    *n = o.n;
    return VA(o, Val);
}
typedef struct { i64 pi, ni, ti, mat; } CornerKey;
typedef struct { i64 v[3]; } Tri;
static Vec pc_texs; /* const char * */
static const JFile *pc_dir_file(const char *up) { return jfind("MENUDATA/PIECEDB", up); }
static int tex_slot(Arena *a, const char *name, Vec *tinfo) {
    if (!name || !name[0]) return 0;
    const JFile *src = pc_dir_file(sfmt(a, "%s.BMP", supper(a, name)));
    if (!src) return 0;
    const char *rel = sfmt(&A_perm, "menudata/piecedb/%s.brt", slower(a, name));
    for (int i = 0; i < pc_texs.n; i++)
        if (!strcmp(VA(pc_texs, const char *)[i], rel)) return i + 1;
    int w, h;
    u8 *rgba;
    if (decode_bmp(src->d, src->n, &w, &h, &rgba)) rp_fail("TextureError");
    const TexInfo *in = ti_get(tinfo, NULL, slower(a, name));
    if (in ? in->has_key : 0) colorkey(rgba, (size_t)w * (size_t)h, in->key);
    if (in ? in->flip : 1) flip_rows(rgba, w, h);
    write_brt(rel, w, h, rgba);
    free(rgba);
    *VP(&A_perm, pc_texs, const char *) = rel;
    return pc_texs.n;
}
static int pieces_convert(int *out_np, int *out_nv, int *out_nt, int *out_ntex) {
    Arena *a = &A_tmp;
    const JFile *leb = pc_dir_file("LPIECEHI.LEB");
    if (!leb) return 0;
    const JFile *fm = pc_dir_file("LPIECEHI.MDB"), *ft = pc_dir_file("LPIECEHI.TDB"), *fc = pc_dir_file("L_COLORS.LEB");
    if (!fm || !ft || !fc) rp_fail("KeyError (piecedb)");
    Prs P = parse(a, leb->d, leb->n);
    int nP, nI, nV, nN, nT, nS;
    Val *Pv = pc_flat(a, &P, 0x27, &nP), *Iv = pc_flat(a, &P, 0x28, &nI), *Vv = pc_flat(a, &P, 0x29, &nV);
    Val *Nv = pc_flat(a, &P, 0x2A, &nN), *Tv = pc_flat(a, &P, 0x2B, &nT), *Sv = pc_flat(a, &P, 0x2C, &nS);
    typedef struct { const char *name; i64 type, so, cnt, off; } Piece;
    Vec pieces = {0};
    int k = 0;
    while (k + 4 < nP) {
        if (Pv[k].t == VS && Pv[k + 1].t != VS) {
            Piece *p = VP(a, pieces, Piece);
            p->name = Pv[k].s, p->type = toint(&Pv[k + 1]), p->so = toint(&Pv[k + 2]), p->cnt = toint(&Pv[k + 3]), p->off = toint(&Pv[k + 4]);
            k += 5;
        } else k++;
    }
    int npos = nV >= 3 ? (nV - 3) / 3 + 1 : 0, nnrm = nN >= 3 ? (nN - 3) / 3 + 1 : 0, nuv = nT >= 2 ? (nT - 2) / 2 + 1 : 0;
    int ncell = nS >= 2 ? (nS - 2) / 2 + 1 : 0;
    i64 *nrm = al(a, sizeof(i64) * (size_t)(nnrm * 3 + 1));
    for (int i = 0; i < nnrm * 3; i++) {
        i64 x = toint(&Nv[i]);
        nrm[i] = x < 128 ? x : x - 256;
    }
    i64 *cells = al(a, sizeof(i64) * (size_t)(ncell * 2 + 1));
    for (int i = 0; i < ncell * 2; i++) cells[i] = toint(&Sv[i]) & 255;
    Vec mats = read_materials(a, fm->d, fm->n);
    Vec tinfo = {0};
    read_textures(a, "", ft->d, ft->n, &tinfo);
    Prs PC = parse(a, fc->d, fc->n);
    Vec colnames = {0};
    for (int i = 0; i < PC.nev; i++)
        if (PC.ev[i].k == E_ARR)
            for (int j = 0; j < PC.ev[i].nv; j++)
                if (PC.val[PC.ev[i].v0 + j].t == VS) *VP(a, colnames, const char *) = PC.val[PC.ev[i].v0 + j].s;
    Bytes vout = {0}, tout = {0}, pout = {0}, cout = {0};
    int nvout = 0, ntout = 0, ncout = 0;
    memset(&pc_texs, 0, sizeof pc_texs);
    Mat *M = VA(mats, Mat);
    for (int pi_ = 0; pi_ < pieces.n; pi_++) {
        Piece *pc = &VA(pieces, Piece)[pi_];
        i64 so = pyidx(pc->so, ncell);
        i64 w = cells[so * 2], d = cells[so * 2 + 1];
        /* pc = cells[so+1 : so+1+w*d] */
        i64 c0 = pc->so + 1, c1 = pc->so + 1 + w * d;
        if (c0 < 0) c0 += ncell;
        if (c0 < 0) c0 = 0;
        if (c0 > ncell) c0 = ncell;
        if (c1 < 0) c1 += ncell;
        if (c1 < 0) c1 = 0;
        if (c1 > ncell) c1 = ncell;
        if (c1 < c0) c1 = c0;
        Vec vmap = {0}; /* CornerKey */
        Vec tris = {0}; /* Tri */
        i64 c = pc->off, nidx = 0;
        int has_t = 0, has_n = 0, have_prev = 0;
        i64 prev[4] = {0, 0, 0, 0};
#define IV(j) toint(&Iv[pyidx((j), nI)])
#define CORNER(PI, NI, TI, MAT, OUT)                                                                                  \
    do {                                                                                                               \
        CornerKey ck = {(PI), (NI), (TI), (MAT)};                                                                     \
        int f_ = -1;                                                                                                   \
        for (int z = 0; z < vmap.n; z++) {                                                                             \
            CornerKey *e = &VA(vmap, CornerKey)[z];                                                                    \
            if (e->pi == ck.pi && e->ni == ck.ni && e->ti == ck.ti && e->mat == ck.mat) { f_ = z; break; }             \
        }                                                                                                              \
        if (f_ < 0) {                                                                                                  \
            i64 pp_ = pyidx(ck.pi, npos);                                                                              \
            i64 x = toint(&Vv[pp_ * 3]), y = toint(&Vv[pp_ * 3 + 1]), zz = toint(&Vv[pp_ * 3 + 2]);                   \
            i64 u = 0, v = 0;                                                                                          \
            if (ck.ti != -999999 && ck.ti < nuv) { i64 t_ = pyidx(ck.ti, nuv); u = toint(&Tv[t_ * 2]); v = toint(&Tv[t_ * 2 + 1]); } \
            i64 n3[3] = {0, 0, 127};                                                                                   \
            if (ck.ni >= 0 && ck.ni < nnrm) n3[0] = nrm[ck.ni * 3], n3[1] = nrm[ck.ni * 3 + 1], n3[2] = nrm[ck.ni * 3 + 2]; \
            i64 tex, rgb[3], fl;                                                                                       \
            if (ck.mat < 3) {                                                                                          \
                tex = ck.mat == 2 && ck.ti != -999999 ? tex_slot(a, "adnubint", &tinfo) : 0;                          \
                rgb[0] = rgb[1] = rgb[2] = 255, fl = ck.mat + 1;                                                       \
            } else {                                                                                                   \
                const Mat *md_ = ck.mat < mats.n ? &M[ck.mat] : NULL;                                                  \
                tex = ck.ti != -999999 && md_ ? tex_slot(a, md_->tex, &tinfo) : 0;                                     \
                if (md_) rgb[0] = md_->dif[0], rgb[1] = md_->dif[1], rgb[2] = md_->dif[2];                             \
                else rgb[0] = rgb[1] = rgb[2] = 255;                                                                   \
                fl = 0;                                                                                                \
            }                                                                                                          \
            *VP(a, vmap, CornerKey) = ck;                                                                              \
            f_ = vmap.n - 1;                                                                                           \
            bs16(&vout, x), bs16(&vout, y), bs16(&vout, zz), bs16(&vout, u), bs16(&vout, v);                          \
            bs8(&vout, n3[0]), bs8(&vout, n3[1]), bs8(&vout, n3[2]);                                                   \
            bu8(&vout, tex), bu8(&vout, rgb[0]), bu8(&vout, rgb[1]), bu8(&vout, rgb[2]), bu8(&vout, fl);              \
            bput(&vout, NULL, 2);                                                                                      \
            nvout++;                                                                                                   \
        }                                                                                                              \
        (OUT) = f_;                                                                                                    \
    } while (0)
        for (i64 q = 0; q < pc->cnt; q++) {
            i64 cmd = IV(c);
            c++;
            if ((cmd & 0x3000) == 0x2000) {
                i64 pi = IV(c);
                c++;
                if (has_n) nidx = IV(c), c++;
                i64 ti = -999999;
                if (has_t) ti = IV(c), c++;
                if (!have_prev) rp_fail("cannot unpack non-iterable NoneType object");
                i64 o;
                CORNER(pi, nidx, ti, prev[3], o);
                i64 *t = VP(a, tris, Tri)->v;
                t[0] = prev[1], t[1] = o, t[2] = prev[2];
            } else {
                has_t = (cmd & 0x3000) == 0x1000;
                has_n = (int)((cmd >> 14) & 1);
                int shared = (int)((cmd >> 15) & 1);
                i64 mat = cmd & 0x7FF, vs[3];
                for (int z = 0; z < 3; z++) {
                    i64 pi = IV(c);
                    c++;
                    if (!shared && (has_n || z == 0)) nidx = IV(c), c++;
                    i64 ti = -999999;
                    if (has_t) ti = IV(c), c++;
                    CORNER(pi, nidx, ti, mat, vs[z]);
                }
                prev[0] = vs[0], prev[1] = vs[1], prev[2] = vs[2], prev[3] = mat, have_prev = 1;
                i64 *t = VP(a, tris, Tri)->v;
                t[0] = vs[0], t[1] = vs[1], t[2] = vs[2];
            }
        }
#undef CORNER
#undef IV
        bstr(&pout, pc->name, 12, 12);
        bu16(&pout, pc->type), bu8(&pout, w), bu8(&pout, d);
        bu32(&pout, nvout - vmap.n), bu32(&pout, vmap.n), bu32(&pout, ntout), bu32(&pout, tris.n), bu32(&pout, ncout);
        for (int z = 0; z < tris.n; z++)
            for (int e = 0; e < 3; e++) bu16(&tout, VA(tris, Tri)[z].v[e]);
        ntout += tris.n;
        for (i64 z = c0; z < c1; z++) bu8(&cout, cells[z * 2]), bu8(&cout, cells[z * 2 + 1]);
        ncout += (int)(c1 - c0);
    }
    Bytes b = {0};
    bput(&b, "BPL1", 4);
    bu16(&b, pieces.n), bu16(&b, pc_texs.n), bu16(&b, colnames.n), bu16(&b, 0);
    bu32(&b, nvout), bu32(&b, ntout), bu32(&b, ncout);
    for (int i = 0; i < colnames.n; i++) {
        const char *cn = VA(colnames, const char *)[i];
        Mat *m = mat_find(&mats, cn);
        if (!m) m = mat_find(&mats, !strcmp(cn, "biege") ? "beige" : cn);
        bstr(&b, cn, 12, 12);
        if (m) bu8(&b, m->dif[0]), bu8(&b, m->dif[1]), bu8(&b, m->dif[2]);
        else bu8(&b, 200), bu8(&b, 200), bu8(&b, 200);
        bu8(&b, 0);
    }
    for (int i = 0; i < pc_texs.n; i++) bstr(&b, VA(pc_texs, const char *)[i], 47, 48);
    bput(&b, pout.p, pout.n);
    bput(&b, cout.p, cout.n);
    bpad(&b, 4);
    bput(&b, vout.p, vout.n);
    bput(&b, tout.p, tout.n);
    free(pout.p), free(cout.p), free(vout.p), free(tout.p);
    write_bytes("menudata/piecedb/bricks.bpl", &b);
    *out_np = pieces.n, *out_nv = nvout, *out_nt = ntout, *out_ntex = pc_texs.n;
    return 1;
}

/* ---------------------------------------------------------------- cars.py */
typedef struct { const char *name; Val mount[3]; int nmount; Val radius; int has_w; Val w[12]; } Chassis;
static void fmt3(Bytes *b, const Val *v) { /* "%.3f" */
    char s[64];
    snprintf(s, sizeof s, "%.3f", num(v));
    bput(b, s, strlen(s));
}
static void fmt3d(Bytes *b, double v) {
    char s[64];
    snprintf(s, sizeof s, "%.3f", v);
    bput(b, s, strlen(s));
}
static void write_cars(Vec *index) {
    Arena *a = &A_tmp;
    const JFile *cmb = jfind("GAMEDATA/COMMON", "CHASSIS.CMB"), *ddb = jfind("GAMEDATA/COMMON", "DRIVERS.DDB");
    if (!cmb || !ddb) return;
    /* prefixes: sorted set of the gamedata/common/<p>cm.brm models */
    Vec pre = {0};
    for (int i = 0; i < index->n; i++) {
        const char *p = VA(*index, const char *)[i];
        if (strncmp(p, "gamedata/common/", 16) || !ends(p, "cm.brm")) continue;
        const char *base = strrchr(p, '/') + 1;
        const char *x = sdup(a, base, strlen(base) >= 6 ? strlen(base) - 6 : 0);
        int dup = 0;
        for (int k = 0; k < pre.n; k++) dup |= !strcmp(VA(pre, const char *)[k], x);
        if (!dup) *VP(a, pre, const char *) = x;
    }
    for (int i = 1; i < pre.n; i++) /* (insertion sort) */
        for (int k = i; k > 0 && strcmp(VA(pre, const char *)[k - 1], VA(pre, const char *)[k]) > 0; k--) {
            const char *t = VA(pre, const char *)[k];
            VA(pre, const char *)[k] = VA(pre, const char *)[k - 1], VA(pre, const char *)[k - 1] = t;
        }
    /* read_chassis */
    Prs P = parse(a, cmb->d, cmb->n);
    int nv;
    Val *v = flatten(a, &P, 0, P.nev, &nv);
    Vec ch = {0};
    Chassis *cur = NULL;
    for (int i = 0; i < nv; i++) {
        if (iskey(&v[i], 0x27) && i + 1 < nv && v[i + 1].t == VS) {
            const char *nm = slower(a, v[i + 1].s);
            Chassis *c = NULL;
            for (int k = 0; k < ch.n; k++)
                if (!strcmp(VA(ch, Chassis)[k].name, nm)) c = &VA(ch, Chassis)[k];
            if (!c) c = VP(a, ch, Chassis);
            memset(c, 0, sizeof *c);
            c->name = nm, c->nmount = 3;
            for (int k = 0; k < 3; k++) c->mount[k] = mkv(VI);
            c->radius = mkv(VF), c->radius.f = 1.0;
            cur = c;
        } else if (cur && iskey(&v[i], 0x2B) && i + 3 < nv && v[i + 1].t != VK) {
            cur->nmount = 3;
            for (int k = 0; k < 3; k++) cur->mount[k] = v[i + 1 + k];
        } else if (cur && iskey(&v[i], 0x30) && i + 1 < nv && v[i + 1].t != VK) {
            cur->radius = v[i + 1];
            Val w[12];
            int nw = 0;
            for (int k = i + 3; k < i + 15 && k < nv; k++)
                if (v[k].t != VK) {
                    if (nw < 12) w[nw] = v[k];
                    nw++;
                }
            if (nw == 12) {
                cur->has_w = 1;
                memcpy(cur->w, w, sizeof w);
            }
        }
    }
    /* read_drivers: car -> the first driver's pelvis */
    Prs PD = parse(a, ddb->d, ddb->n);
    Val *dv = flatten(a, &PD, 0, PD.nev, &nv);
    typedef struct { const char *car, *pelvis; } Drv;
    Vec drv = {0};
    int have = 0;
    const char *pelvis = NULL;
    for (int i = 0; i < nv; i++) {
        if (iskey(&dv[i], 0x27) && i + 1 < nv && dv[i + 1].t == VS) have = 1, pelvis = NULL;
        else if (have && iskey(&dv[i], 0x29) && dv[pyidx(i + 1, nv)].t == VS) pelvis = slower(a, dv[i + 1].s);
        else if (have && iskey(&dv[i], 0x2B) && dv[pyidx(i + 1, nv)].t == VS) {
            const char *car = slower(a, dv[i + 1].s);
            int dup = 0;
            for (int k = 0; k < drv.n; k++) dup |= !strcmp(VA(drv, Drv)[k].car, car);
            if (!dup) VP(a, drv, Drv)->car = car, VA(drv, Drv)[drv.n - 1].pelvis = pelvis;
        }
    }
    Bytes b = {0};
    for (int i = 0; i < pre.n; i++) {
        const char *p = VA(pre, const char *)[i];
        const Chassis *c = NULL;
        const char *names[3] = {sfmt(a, "%schas0", p), sfmt(a, "%scha0", p), sfmt(a, "%s_chas0", p)};
        for (int k = 0; k < 3 && !c; k++)
            for (int z = 0; z < ch.n; z++)
                if (!strcmp(VA(ch, Chassis)[z].name, names[k])) c = &VA(ch, Chassis)[z];
        if (!c) continue;
        const char *dp = NULL;
        int found = 0;
        for (int k = 0; k < drv.n; k++)
            if (!strcmp(VA(drv, Drv)[k].car, p)) dp = VA(drv, Drv)[k].pelvis, found = 1;
        bput(&b, p, strlen(p)), bput(&b, " ", 1);
        fmt3(&b, &c->mount[0]), bput(&b, " ", 1), fmt3(&b, &c->mount[2]), bput(&b, " ", 1), fmt3d(&b, negn(&c->mount[1]));
        bput(&b, " ", 1), fmt3(&b, &c->radius), bput(&b, " ", 1);
        const char *dm = found && dp ? sfmt(a, "gamedata/common/%s.brm", dp) : "-";
        bput(&b, dm, strlen(dm)), bput(&b, " ", 1);
        for (int k = 0; k < 4; k++) {
            if (k) bput(&b, " ", 1);
            if (c->has_w) fmt3(&b, &c->w[k * 3]), bput(&b, " ", 1), fmt3(&b, &c->w[k * 3 + 2]), bput(&b, " ", 1), fmt3d(&b, negn(&c->w[k * 3 + 1]));
            else bput(&b, "0.000 0.000 0.000", 17);
        }
        bput(&b, "\n", 1);
    }
    if (!b.n) bput(&b, "\n", 1);
    write_bytes("cars.txt", &b);
}

/* ---------------------------------------------------------------- rip.py main */
static const char *k_music[] = {"hook", "parrot", "skull", "cannon", "docks", "gold", "builder", "theme", "knight", "royal", "armor",
                                "moat", "alien", "amazon", "forest", "ice", "island", "luck", "magma", "meteor", "pyrmid", "rocket",
                                "sphinx", "stars", "tomb", "ufo", "whip", "witch", "rracer"};
#define NMUSIC ((int)(sizeof k_music / sizeof k_music[0]))

static void do_try_model(const JFile *f, Vec *index, int *fails) {
    Arena *a = &A_tmp;
    const char *rel = f->rel;
    const char *base = sdup(a, f->up, strlen(f->up) - 4);
    const JFile *mdb = jfind(rel, sfmt(a, "%s.MDB", base));
    if (!mdb) mdb = jfind(rel, "COMBINED.MDB");
    jmp_buf jb, *old = rp_jb;
    rp_jb = &jb;
    if (!setjmp(jb)) {
        Model m;
        convert_model(f->d, f->n, mdb ? mdb->d : NULL, mdb ? mdb->n : 0, rel, &m);
        const char *dst = slower(a, sfmt(a, "%s/%s", rel, base));
        Bytes b = {0};
        write_brm(&m, &b);
        write_bytes(sfmt(a, "%s.brm", dst), &b);
        *VP(&A_perm, *index, const char *) = sfmt(&A_perm, "%s.brm", dst);
        if (m.skinned) {
            const JFile *sdb = jfind(rel, sfmt(a, "%s.SDB", base));
            const char *sdb_dir = rel;
            if (!sdb && ends(base, "PELVIS")) sdb = jfind("GAMEDATA/COMMON", "PELVIS.SDB"), sdb_dir = "GAMEDATA/COMMON";
            if (sdb) {
                const char *sbase = sdup(a, sdb->up, strlen(sdb->up) - 4);
                const JFile *adb = jfind(sdb_dir, sfmt(a, "%s.ADB", sbase));
                Vec bones = read_sdb(a, sdb->d, sdb->n);
                Anim an;
                if (adb) read_adb(a, adb->d, adb->n, &an);
                Bytes sb = {0};
                write_brs(&bones, adb ? &an : NULL, num(&m.scale), &sb);
                write_bytes(sfmt(a, "%s.brs", dst), &sb);
            }
        }
    } else {
        (*fails)++;
        printf("model fail %s %s %s\n", rel, f->up, rp_msg);
    }
    rp_jb = old;
}

static void rip_body(Cab *cab) {
    /* LEGO.JAM from the cab */
    size_t jn = 0;
    u8 *jam = NULL;
    for (int i = 0; i < cab->n && !jam; i++) {
        CabFile *f = &cab->files[i];
        if ((f->flags & 8) || !f->name[0]) continue;
        char rel[300];
        snprintf(rel, sizeof rel, f->dir[0] ? "%s\\%s" : "%s%s", f->dir, f->name);
        char low[300];
        for (int k = 0; rel[k] || (low[k] = 0, 0); k++) low[k] = lc(rel[k]), low[k + 1] = 0;
        if (strstr(low, "lego.jam")) jam = cab_read(cab, f, &jn);
    }
    if (!jam) rp_fail("LEGO.JAM not found in the cab");
    rp_jam = jam, rp_jamn = jn;
    jam_index();
    JFile *F = VA(rp_files, JFile);
    int NF = rp_files.n;
    prog("sounds", 0);

    /* sound effects */
    int nsnd = 0;
    for (int i = 0; i < NF; i++) {
        if (!ends(F[i].up, ".PCM")) continue;
        Snd s;
        if (decode_alp(F[i].d, F[i].n, &s)) {
            printf("pcm %s %s not ALP\n", F[i].rel, F[i].up);
            continue;
        }
        const char *nl = slower(&A_tmp, F[i].up);
        const char *dst = sfmt(&A_tmp, "%s/%.*s.bra", slower(&A_tmp, F[i].rel), (int)strlen(nl) - 4, nl);
        static const char *loops[] = {"ENGINE.PCM", "IDLE.PCM", "EENGINE.PCM", "SURF.PCM", "SURF1.PCM", "RIVER.PCM", "WATFALL.PCM"};
        int loop = 0;
        for (int k = 0; k < 7; k++) loop |= !strcmp(F[i].up, loops[k]);
        Bytes b = {0};
        write_bra(s.rate, s.s, s.n, s.ch, loop, &b);
        write_bytes(dst, &b);
        snd_free(&s);
        nsnd++;
        prog("sounds", (float)i / (float)NF);
    }
    printf("sounds %d\n", nsnd);
    arena_free(&A_tmp);

    /* music: the tunes in the cab -> mono */
    for (int m = 0; m < NMUSIC; m++) {
        prog("music", (float)m / NMUSIC);
        char want[32];
        snprintf(want, sizeof want, "%s.tun", k_music[m]);
        CabFile *hit = NULL;
        for (int i = 0; i < cab->n; i++) {
            CabFile *f = &cab->files[i];
            if ((f->flags & 8) || !f->name[0]) continue;
            if (ieq(f->name, want)) hit = f;
        }
        if (!hit) {
            printf("music missing %s\n", k_music[m]);
            continue;
        }
        size_t n;
        u8 *d = cab_read(cab, hit, &n);
        Snd s;
        if (decode_alp(d, n, &s)) rp_fail("not ALP: %s", want);
        int *mono = malloc(sizeof(int) * (s.n[0] + 1));
        for (size_t i = 0; i < s.n[0]; i++) {
            i64 sum = 0;
            for (int c = 0; c < s.ch; c++) {
                if (i >= s.n[c]) rp_fail("list index out of range");
                sum += s.s[c][i];
            }
            mono[i] = (int)floordiv(sum, s.ch);
        }
        Bytes b = {0};
        size_t mn = s.n[0];
        write_bra(s.rate, &mono, &mn, 1, 0, &b);
        write_bytes(sfmt(&A_tmp, "music/%s.bra", k_music[m]), &b);
        free(mono), free(d);
        snd_free(&s);
    }
    printf("music %d\n", NMUSIC);
    arena_free(&A_tmp);

    /* texture flags from every TDB */
    for (int i = 0; i < NF; i++) {
        if (!ends(F[i].up, ".TDB")) continue;
        jmp_buf jb, *old = rp_jb;
        rp_jb = &jb;
        if (!setjmp(jb)) {
            Vec one = {0};
            read_textures(&A_perm, F[i].rel, F[i].d, F[i].n, &one);
            for (int k = 0; k < one.n; k++) *VP(&A_perm, rp_ti, TexInfo) = VA(one, TexInfo)[k];
        } else printf("tdb %s %s %s\n", F[i].rel, F[i].up, rp_msg);
        rp_jb = old;
        arena_free(&A_tmp);
    }

    /* the create-a-racer parts' textures */
    for (int i = 0; i < NF; i++)
        if (!strcmp(F[i].rel, "MENUDATA/PARTDB") && ends(F[i].up, ".BMP")) {
            char nm[64];
            snprintf(nm, sizeof nm, "%.*s", (int)strlen(F[i].up) - 4, F[i].up);
            resolve_tex("MENUDATA/PARTDB", NULL, slower(&A_tmp, nm));
            arena_free(&A_tmp);
        }
    prog("hats", 0);

    /* the driver builder's hats, hair and helmets */
    const JFile *gsrc = jfind("MENUDATA/PARTDB/GAMEPART", "ICB_CHAR.GCB"), *bmdb = jfind("MENUDATA/PARTDB", "BODYPART.MDB");
    if (gsrc && bmdb) {
        Gcb G;
        gcb_read(&A_perm, gsrc->d, gsrc->n, &G);
        Vec gm = read_materials(&A_perm, bmdb->d, bmdb->n);
        int nh = 0;
        GModel *head = gcb_model(&G, "head"), neck;
        if (head) neck = head_tris(&A_perm, &G, head, 0.21);
        for (int o = 0; o < G.order.n; o++) {
            const char *name = VA(G.order, const char *)[o];
            const GModel *mdl = gcb_model(&G, name);
            const char *hd = sfmt(&A_perm, "menudata/partdb/hats/%s", name);
            Model m;
            gcb_convert(&G, mdl, &gm, GT_HATS, strcmp(name, "head") != 0, 0, 1.0, &m);
            if (m.ni) {
                Bytes b = {0};
                write_brm(&m, &b);
                write_bytes(sfmt(&A_tmp, "%s.brm", hd), &b);
                nh++;
            }
            if (strcmp(name, "head")) {
                Model h;
                gcb_convert(&G, mdl, &gm, GT_HATS, 0, 1, 1.0, &h);
                if (!h.ni && head) gcb_convert(&G, &neck, &gm, GT_HATS, 0, 1, 1.0, &h);
                if (h.ni) {
                    Bytes b = {0};
                    write_brm(&h, &b);
                    write_bytes(sfmt(&A_tmp, "%s_head.brm", hd), &b);
                }
            }
            arena_free(&A_tmp);
            prog("hats", (float)o / (float)G.order.n);
        }
        printf("driver builder hats/hair %d\n", nh);
    }

    /* the car builder's bricks */
    int np, nv, nt, ntex;
    if (pieces_convert(&np, &nv, &nt, &ntex)) printf("bricks (pieces, verts, tris, textures) (%d, %d, %d, %d)\n", np, nv, nt, ntex);
    arena_free(&A_tmp);

    /* every model */
    Vec index = {0};
    int fails = 0;
    for (int i = 0; i < NF; i++) {
        if (!ends(F[i].up, ".GDB")) continue;
        do_try_model(&F[i], &index, &fails);
        arena_free(&A_tmp);
        prog("models", (float)i / (float)NF);
    }
    Bytes b = {0};
    for (int i = 0; i < index.n; i++) {
        const char *s = VA(index, const char *)[i];
        bput(&b, s, strlen(s)), bput(&b, "\n", 1);
    }
    if (!index.n) bput(&b, "\n", 1);
    write_bytes("models.txt", &b);
    write_cars(&index);
    arena_free(&A_tmp);
    printf("models ok %d failed %d | textures ok %d failed %d\n", index.n, fails, rp_ntex, rp_ntexfail);

    /* make_head.py: LEGO Racers' own head (the driver builder's bare head, 1/1.5) -> custom/head.brm */
    if (gsrc && bmdb) {
        Gcb G;
        gcb_read(&A_tmp, gsrc->d, gsrc->n, &G);
        Vec mats = read_materials(&A_tmp, bmdb->d, bmdb->n);
        GModel *head = gcb_model(&G, "head");
        if (!head) rp_fail("no head in the driver builder");
        Model m;
        gcb_convert(&G, head, &mats, GT_NONE, 0, 1, 1.0 / 1.5, &m);
        if (!m.ni) rp_fail("the head is empty");
        Bytes hb = {0};
        write_brm(&m, &hb);
        write_bytes("custom/head.brm", &hb);
        arena_free(&A_tmp);
    } else rp_fail("the driver builder's parts are missing");
}

int rip_disc(const char *src, const char *out, RipProgress cb, char *err, int errn) {
    static const double light[3] = {0.4, 0.8, 0.45};
    norm3(light, L_n);
    rp_cb = cb;
    snprintf(rp_out, sizeof rp_out, "%s", out);
    MKDIR(out);
    memset(&rp_files, 0, sizeof rp_files), memset(&rp_ti, 0, sizeof rp_ti);
    memset(rp_texk, 0, sizeof rp_texk), memset(rp_texv, 0, sizeof rp_texv);
    rp_ntex = rp_ntexfail = 0;
    static Cab cab;
    memset(&cab, 0, sizeof cab);
    jmp_buf jb;
    rp_jb = &jb;
    int ok = 0;
    if (!setjmp(jb)) {
        if (!open_disc(src, &cab)) rp_fail("no data1.cab + data1.hdr in %s", src);
        rip_body(&cab);
        ok = 1;
    } else snprintf(err, (size_t)errn, "%s", rp_msg);
    rp_jb = NULL;
    cab_close(&cab);
    free((void *)rp_jam), rp_jam = NULL;
    arena_free(&A_tmp), arena_free(&A_perm);
    memset(&rp_files, 0, sizeof rp_files), memset(&rp_ti, 0, sizeof rp_ti);
    return ok ? 0 : 1;
}

/* ---------------------------------------------------------------- tools/bra_adpcm.c: BRA1 -> BRA2 */
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#endif
#define main bra_adpcm_tool_main
#define load bra_adpcm_load
#define convert bra_adpcm_convert
#define walk bra_adpcm_walk
#include "../../tools/bra_adpcm.c"
#undef main
#undef load
#undef convert
#undef walk
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
void rip_adpcm(const char *dir) {
    st2_init();
    bra_adpcm_walk(dir);
}

/* ---------------------------------------------------------------- make_pack.py */
#define PK_NAME 48
typedef struct { char rel[PK_NAME]; int root; long long size; } PkFile;
static Vec pk_files;
static const char *pk_used;
static int used_has(const char *rel) {
    if (!pk_used) return 1;
    size_t l = strlen(rel);
    for (const char *p = pk_used; *p;) {
        const char *e = p;
        while (*e && *e != '\n' && *e != '\r') e++;
        const char *a = p, *b = e; /* (strip) */
        while (a < b && (*a == ' ' || *a == '\t')) a++;
        while (b > a && (b[-1] == ' ' || b[-1] == '\t')) b--;
        if (b > a) {
            /* used | {no_lang(u)} */
            if ((size_t)(b - a) == l && !memcmp(a, rel, l)) return 1;
            const char *dot = NULL;
            for (const char *q = b - 1; q > a; q--)
                if (*q == '.') {
                    dot = q;
                    break;
                }
            int ok_ext = dot && dot + 1 < b;
            for (const char *q = dot ? dot + 1 : b; ok_ext && q < b; q++)
                ok_ext = (*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || (*q >= '0' && *q <= '9');
            if (ok_ext && dot - a >= 3 && dot[-3] == '_' &&
                (!memcmp(dot - 2, "da", 2) || !memcmp(dot - 2, "en", 2) || !memcmp(dot - 2, "zh", 2))) {
                size_t n1 = (size_t)(dot - 3 - a), n2 = (size_t)(b - dot);
                if (n1 + n2 == l && !memcmp(a, rel, n1) && !memcmp(dot, rel + n1, n2)) return 1;
            }
        }
        p = e;
        while (*p == '\n' || *p == '\r') p++;
    }
    return 0;
}
static void no_lang(const char *rel, char *out, size_t on) {
    snprintf(out, on, "%s", rel);
    char *dot = strrchr(out, '.');
    if (!dot || !dot[1]) return;
    for (char *q = dot + 1; *q; q++)
        if (!((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || (*q >= '0' && *q <= '9'))) return;
    if (dot - out >= 3 && dot[-3] == '_' && (!strncmp(dot - 2, "da", 2) || !strncmp(dot - 2, "en", 2) || !strncmp(dot - 2, "zh", 2)))
        memmove(dot - 3, dot, strlen(dot) + 1);
}
static void pk_walk(const char *root, int ri, const char *rel) {
    char p[1024];
    snprintf(p, sizeof p, "%s%s%s", root, rel[0] ? "/" : "", rel);
    DIR *d = opendir(p);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char r[600], f[1700];
        snprintf(r, sizeof r, "%s%s%s", rel, rel[0] ? "/" : "", e->d_name);
        snprintf(f, sizeof f, "%s/%s", root, r);
        struct stat st;
        if (stat(f, &st)) continue;
        if (S_ISDIR(st.st_mode)) {
            if (!rel[0] && (!strcmp(e->d_name, "music") || !strcmp(e->d_name, "radio") || !strcmp(e->d_name, "load"))) continue;
            pk_walk(root, ri, r);
            continue;
        }
        if (!strcmp(r, "pack.bin") || !strcmp(r, "pack.tmp") || (!strncmp(r, "loading", 7) && ends(r, ".img"))) continue;
        char nl[600];
        no_lang(r, nl, sizeof nl);
        if (pk_used && !used_has(r) && !used_has(nl) && strncmp(r, "menudata/partdb/", 16) && strncmp(r, "voices_tts/", 11) &&
            strncmp(r, "lang/", 5) && !ends(r, ".txt"))
            continue;
        if (strlen(r) >= PK_NAME) rp_fail("path too long for the pack: %s", r);
        PkFile *pf = NULL;
        for (int i = 0; i < pk_files.n; i++)
            if (!strcmp(VA(pk_files, PkFile)[i].rel, r)) pf = &VA(pk_files, PkFile)[i];
        if (!pf) pf = VP(&A_perm, pk_files, PkFile);
        snprintf(pf->rel, sizeof pf->rel, "%s", r);
        pf->root = ri, pf->size = st.st_size;
    }
    closedir(d);
}
static int pk_cmp(const void *a, const void *b) { return strcmp(((const PkFile *)a)->rel, ((const PkFile *)b)->rel); }

int rip_pack(const char *const *roots, int nroots, const char *used, const char *out, RipProgress cb, char *err, int errn) {
    jmp_buf jb;
    rp_jb = &jb;
    FILE *o = NULL;
    char tmp[1024], fin[1024];
    snprintf(tmp, sizeof tmp, "%s/pack.tmp", out);
    snprintf(fin, sizeof fin, "%s/pack.bin", out);
    int ok = 0;
    if (!setjmp(jb)) {
        memset(&pk_files, 0, sizeof pk_files);
        pk_used = used;
        for (int r = 0; r < nroots; r++) pk_walk(roots[r], r, "");
        qsort(pk_files.p, (size_t)pk_files.n, sizeof(PkFile), pk_cmp);
        PkFile *F = VA(pk_files, PkFile);
        long long off = 8 + (long long)pk_files.n * (8 + PK_NAME);
        off = (off + 31) & ~31ll;
        Bytes head = {0};
        bput(&head, "BRP1", 4);
        bu32(&head, pk_files.n);
        long long *at = al(&A_perm, sizeof(long long) * (size_t)(pk_files.n + 1));
        for (int i = 0; i < pk_files.n; i++) {
            bu32(&head, off), bu32(&head, F[i].size);
            bstr(&head, F[i].rel, PK_NAME, PK_NAME);
            at[i] = off;
            off = (off + F[i].size + 31) & ~31ll;
        }
        o = fopen(tmp, "wb");
        if (!o || fwrite(head.p, 1, head.n, o) != head.n) rp_fail("cannot write %s", tmp);
        long long pos = (long long)head.n;
        free(head.p);
        static u8 buf[1 << 18], zero[32];
        for (int i = 0; i < pk_files.n; i++) {
            while (pos < at[i]) {
                size_t k = (size_t)(at[i] - pos) < sizeof zero ? (size_t)(at[i] - pos) : sizeof zero;
                fwrite(zero, 1, k, o);
                pos += (long long)k;
            }
            char p[1200];
            snprintf(p, sizeof p, "%s/%s", roots[F[i].root], F[i].rel);
            FILE *f = fopen(p, "rb");
            if (!f) rp_fail("cannot read %s", p);
            size_t k;
            long long got = 0;
            while ((k = fread(buf, 1, sizeof buf, f)) > 0) {
                if (fwrite(buf, 1, k, o) != k) rp_fail("cannot write %s", tmp);
                got += (long long)k;
            }
            fclose(f);
            if (got != F[i].size) rp_fail("%s changed while packing", F[i].rel);
            pos += got;
            if (cb) cb("pack", (float)i / (float)pk_files.n);
        }
        if (fclose(o)) {
            o = NULL;
            rp_fail("cannot write %s", tmp);
        }
        o = NULL;
        remove(fin);
        if (rename(tmp, fin)) rp_fail("cannot rename %s", tmp);
        printf("%s: %d files, %.1f MB\n", fin, pk_files.n, (double)off / 1048576.0);
        ok = 1;
    } else snprintf(err, (size_t)errn, "%s", rp_msg);
    if (o) fclose(o);
    rp_jb = NULL;
    arena_free(&A_perm);
    memset(&pk_files, 0, sizeof pk_files);
    return ok ? 0 : 1;
}
