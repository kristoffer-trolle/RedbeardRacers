/* the save file (save.h) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "save.h"
#include "../platform/platform.h"
#if !defined(GEKKO) && !defined(__3DS__)
#include <SDL2/SDL.h>
#endif

static const char *save_path(void) {
    const char *e = plat_getenv("BRW_SAVE");
    if (e && *e) return e;
    if (plat_getenv("BRW_SHOT")) return NULL; /* test runs leave the player's save alone */
#ifdef GEKKO
    return "sd:/apps/brw/save.txt";
#elif defined(__3DS__)
    return "sdmc:/3ds/brw/save.txt";
#else
    static char path[512];
    if (!path[0]) {
        char *base = SDL_GetBasePath();
        snprintf(path, sizeof path, "%sbrw_save.txt", base ? base : "");
        if (base) SDL_free(base);
    }
    return path;
#endif
}

static int finite3(Vec3 p) { return isfinite(p.x) && isfinite(p.y) && isfinite(p.z) && fabsf(p.x) < 1e5f && fabsf(p.y) < 1e4f && fabsf(p.z) < 1e5f; }

int save_read(SaveData *s) {
    memset(s, 0, sizeof *s);
    const char *p = save_path();
    FILE *f = p ? fopen(p, "rb") : NULL;
    if (!f) return 0;
    static char line[800];
    int ver = 0;
    if (fgets(line, sizeof line, f) && sscanf(line, "BRWSAVE %d", &ver) == 1 && ver >= 1 && ver <= SAVE_VERSION) {
        while (fgets(line, sizeof line, f)) {
            SaveCar c;
            char pre[32];
            int v, paint = 0, nitro = 0, nf;
            char plate[32] = "";
            char name[32];
            memset(&c, 0, sizeof c);
            if (sscanf(line, "heli_paid %d", &v) == 1) s->heli_paid = v != 0;
            else if (sscanf(line, "statue %d", &v) == 1) s->statue = v < 0 ? 0 : v > 1000 ? 1000 : v; /* (20-12) */
            else if (sscanf(line, "math %d", &v) == 1) s->math = CLAMP(v, 0, 40);
            else if (sscanf(line, "bank %d", &v) == 1) s->bank = v < 0 ? 0 : v > 999999 ? 999999 : v; /* (19-12) */
            else if (!strncmp(line, "sign ", 5) && (line[5] == '1' || line[5] == '2') && line[6] == ' ') { /* (round 71; the game checks the letters) */
                char *t = line + 7;
                t[strcspn(t, "\r\n")] = 0;
                snprintf(s->sign[line[5] - '1'], sizeof s->sign[0], "%.47s", t);
            }
            else if (!strncmp(line, "bill ", 5) && (line[5] == '1' || line[5] == '2') && (line[6] == ' ' || line[6] == '\n' || line[6] == '\r')) { /* (16-12) */
                char *t = line[6] == ' ' ? line + 7 : line + 6;
                t[strcspn(t, "\r\n")] = 0;
                snprintf(s->bill[line[5] - '1'], sizeof s->bill[0], "%.47s", t);
                s->bill_set = 1;
            }
            else if (!strncmp(line, "paint ", 6)) { /* (18-12) */
                int r = atoi(line + 6);
                const char *t = strchr(line + 6, ' ');
                if (r >= 0 && r < 32 && t) { snprintf(s->paint[r], sizeof s->paint[0], "%.64s", t + 1); s->paint[r][strcspn(s->paint[r], "\r\n")] = 0; s->paint_set = 1; }
            }
            else if (!strncmp(line, "art ", 4)) {
                int sl, r, at = 0;
                if (sscanf(line + 4, "%d %d %n", &sl, &r, &at) == 2 && at > 0 && sl >= 0 && sl < 4 && r >= 0 && r < 32 && strspn(line + 4 + at, "0123456789abcdef") == 64) {
                    const char *t = line + 4 + at;
                    for (int x = 0; x < 64; x++) {
                        int h = t[x] <= '9' ? t[x] - '0' : t[x] - 'a' + 10;
                        if (x & 1) s->art[sl][r][x >> 1] |= (u8)h;
                        else s->art[sl][r][x >> 1] = (u8)(h << 4);
                    }
                    s->art_set |= 1 << sl;
                }
            }
            else if (!strncmp(line, "design ", 7) && s->ndesign < SAVE_MAX_DESIGNS) {
                int sl, at = 0;
                if (sscanf(line + 7, "%d %n", &sl, &at) == 1 && at > 0 && sl >= 0 && sl < 16) {
                    char *e = line + 7 + at;
                    size_t n = strcspn(e, "\r\n ");
                    if (n < sizeof s->designs[0].hex) {
                        s->designs[s->ndesign].slot = sl;
                        memcpy(s->designs[s->ndesign].hex, e, n);
                        s->designs[s->ndesign].hex[n] = 0;
                        s->ndesign++;
                    }
                }
            }
            else if ((nf = sscanf(line, "car %31s %f %f %f %f %d %d %d %31s", pre, &c.pos.x, &c.pos.y, &c.pos.z, &c.yaw, &v, &paint, &nitro, plate)) >= 6) {
                if (strlen(pre) >= sizeof c.prefix || !finite3(c.pos) || !isfinite(c.yaw) || s->ncars >= SAVE_MAX_CARS) continue;
                strcpy(c.prefix, pre);
                c.heli = v == 2 || v == 3 ? v : v != 0; /* (2: the dragon, 3: the Ice Planet spaceship) */
                c.paint = nf >= 7 && ((paint >= 0 && paint < 16) || (paint >= 32 && paint < 36)) ? paint : 0; /* (version 1: no paint) */
                c.nitro = nf >= 8 && nitro == 1; /* (version 3) */
                if (nf == 9 && strcmp(plate, "-") && strlen(plate) < sizeof c.plate) { /* (version 7: the plate; the game checks the letters) */
                    for (char *q = plate; *q; q++) if (*q == '_') *q = ' ';
                    strcpy(c.plate, plate);
                }
                s->cars[s->ncars++] = c;
            } else if (sscanf(line, "bought %20s", name) == 1 || sscanf(line, "flag %20s", name) == 1) {
                char fl[48];
                snprintf(fl, sizeof fl, "%s %.20s", line[0] == 'b' ? "bought" : "flag", name);
                save_set(s, fl);
            } /* (anything else: a newer version's line - skipped) */
        }
    } else {
        LOG("save: %s is not a save file (version %d) - ignored", p, ver);
        fclose(f);
        return 0;
    }
    fclose(f);
    LOG("save: read %s (%d vehicles, heli paid %d)", p, s->ncars, s->heli_paid);
    return 1;
}

/* the writing itself runs as a background job (round 45: on the Wii's SD card a write + rename can take a moment) */
static char g_sbuf[28672], g_stmp[600];
static const char *g_spath;
static int g_sn, g_sfails, g_scars;
static void write_job(void *arg) {
    (void)arg;
    /* written to a temporary file and renamed over the old one: a power cut halfway leaves the old save intact */
    FILE *f = fopen(g_stmp, "wb");
    int ok = f && fwrite(g_sbuf, 1, (size_t)g_sn, f) == (size_t)g_sn;
    if (f) ok &= fclose(f) == 0;
    if (ok) { remove(g_spath); ok = rename(g_stmp, g_spath) == 0; }
    if (!ok) { LOG("save: cannot write %s", g_spath); g_sfails++; return; }
    g_sfails = 0;
    LOG("save: wrote %s (%d vehicles)", g_spath, g_scars);
}

int save_write(const SaveData *s) {
    const char *p = save_path();
    if (!p) return 0;
    if (g_sfails >= 3) return 0; /* (read-only folder / no SD card: stop trying instead of logging every second) */
    if (plat_bg_busy()) return 0; /* (another background job: next time) */
    char *buf = g_sbuf;
    int n = snprintf(buf, sizeof g_sbuf, "BRWSAVE %d\nheli_paid %d\nbank %d\nstatue %d\nmath %d\n", SAVE_VERSION, s->heli_paid ? 1 : 0, s->bank, s->statue, s->math);
    for (int l = 0; l < 2 && n < (int)sizeof g_sbuf; l++)
        if (s->sign[l][0]) n += snprintf(buf + n, sizeof g_sbuf - n, "sign %d %s\n", l + 1, s->sign[l]);
    for (int l = 0; l < 2 && s->bill_set && n < (int)sizeof g_sbuf; l++) n += snprintf(buf + n, sizeof g_sbuf - n, "bill %d %s\n", l + 1, s->bill[l]);
    for (int r = 0; r < 32 && s->paint_set && n < (int)sizeof g_sbuf; r++) n += snprintf(buf + n, sizeof g_sbuf - n, "paint %d %s\n", r, s->paint[r]);
    for (int k = 0; k < 4 * 32 && n < (int)sizeof g_sbuf - 80; k++) {
        if (!(s->art_set >> (k >> 5) & 1)) continue;
        n += snprintf(buf + n, sizeof g_sbuf - n, "art %d %d ", k >> 5, k & 31);
        for (int x = 0; x < 32; x++) n += snprintf(buf + n, sizeof g_sbuf - n, "%02x", s->art[k >> 5][k & 31][x]);
        n += snprintf(buf + n, sizeof g_sbuf - n, "\n");
    }
    for (int i = 0; i < s->ndesign && n < (int)sizeof g_sbuf; i++)
        n += snprintf(buf + n, sizeof g_sbuf - n, "design %d %s\n", s->designs[i].slot, s->designs[i].hex);
    for (int i = 0; i < s->ncars && i < SAVE_MAX_CARS && n < (int)sizeof g_sbuf; i++)
    {
        char pl[32];
        snprintf(pl, sizeof pl, "%s", s->cars[i].plate[0] ? s->cars[i].plate : "-");
        for (char *q = pl; *q; q++) if (*q == ' ') *q = '_';
        n += snprintf(buf + n, sizeof g_sbuf - n, "car %s %.2f %.2f %.2f %.3f %d %d %d %s\n", s->cars[i].prefix, s->cars[i].pos.x,
                      s->cars[i].pos.y, s->cars[i].pos.z, s->cars[i].yaw, s->cars[i].heli >= 2 && s->cars[i].heli <= 3 ? s->cars[i].heli : s->cars[i].heli ? 1 : 0, s->cars[i].paint, s->cars[i].nitro ? 1 : 0, pl);
    }
    for (int i = 0; i < s->nflags && n < (int)sizeof g_sbuf; i++) n += snprintf(buf + n, sizeof g_sbuf - n, "%s\n", s->flags[i]);
    if (n >= (int)sizeof g_sbuf) n = (int)sizeof g_sbuf - 1;
    g_sn = n;
    g_spath = p;
    g_scars = s->ncars;
    snprintf(g_stmp, sizeof g_stmp, "%s.tmp", p);
    return plat_bg_run(write_job, NULL);
}

int save_has(const SaveData *s, const char *flag) {
    for (int i = 0; i < s->nflags; i++)
        if (!strcmp(s->flags[i], flag)) return 1;
    return 0;
}

void save_set(SaveData *s, const char *flag) {
    if (save_has(s, flag) || s->nflags >= SAVE_MAX_FLAGS) return;
    snprintf(s->flags[s->nflags++], sizeof s->flags[0], "%s", flag);
}

static SaveData g_prog; /* (only its flags are used) */
int prog_has(const char *flag) { return save_has(&g_prog, flag); }
void prog_set(const char *flag) { save_set(&g_prog, flag); }
void prog_load(const SaveData *s) {
    g_prog.nflags = 0;
    for (int i = 0; i < s->nflags; i++)
        if (strncmp(s->flags[i], "bought ", 7)) save_set(&g_prog, s->flags[i]); /* (buildings are no longer kept: bought every game) */
}
void prog_store(SaveData *s) {
    for (int i = 0; i < g_prog.nflags; i++) save_set(s, g_prog.flags[i]);
}

int save_same(const SaveData *a, const SaveData *b) {
    if (a->heli_paid != b->heli_paid || a->bank != b->bank || a->statue != b->statue || a->math != b->math || a->ncars != b->ncars || a->nflags != b->nflags || a->ndesign != b->ndesign) return 0;
    if (strcmp(a->sign[0], b->sign[0]) || strcmp(a->sign[1], b->sign[1])) return 0;
    if (a->bill_set != b->bill_set || strcmp(a->bill[0], b->bill[0]) || strcmp(a->bill[1], b->bill[1])) return 0;
    if (a->paint_set != b->paint_set || a->art_set != b->art_set || memcmp(a->art, b->art, sizeof a->art)) return 0;
    for (int r = 0; r < 32 && a->paint_set; r++) if (strcmp(a->paint[r], b->paint[r])) return 0;
    for (int i = 0; i < a->ndesign; i++)
        if (a->designs[i].slot != b->designs[i].slot || strcmp(a->designs[i].hex, b->designs[i].hex)) return 0;
    for (int i = 0; i < a->nflags; i++)
        if (strcmp(a->flags[i], b->flags[i])) return 0;
    for (int i = 0; i < a->ncars; i++) {
        const SaveCar *x = &a->cars[i], *y = &b->cars[i];
        if (strcmp(x->prefix, y->prefix) || x->heli != y->heli || x->paint != y->paint || x->nitro != y->nitro || strcmp(x->plate, y->plate) || fabsf(x->yaw - y->yaw) > 0.01f || v3_len(v3_sub(x->pos, y->pos)) > 0.1f) return 0;
    }
    return 1;
}
