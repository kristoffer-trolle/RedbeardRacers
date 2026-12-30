/* Things to buy and build (World.builds, placed by worldgen): the real model is hidden and a see-through "ghost" with
 * a price tag stands there until Redbeard pays. A bought pirate cannon has a gunner (a pirate from the car builder's
 * parts) who turns it towards Redbeard's enemies and fires cannon balls in an arc. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "builds.h"
#include "../asset/shapes.h"
#include "radiostation.h"
#include "party.h"
#include "police.h"
#include "army.h"
#include "save.h"
#include "../asset/meshbuild.h"
#include "../platform/platform.h"
#include "../render/render.h"
#include "lang.h"

#define CANNON_RANGE 170.0f /* further than anyone else shoots */
static const char *k_build_name[BUILD_TYPES] = {"CANNON", "DRAGON", "SINGER", "MINIGUN", "SNIPER", "SPACESHIP", "SPEAKER", "PIRATE HOST", "FENCE", "MINIGUN PIRATE", "MINIGUN PIRATE"};
static const char *k_build_icon[BUILD_TYPES] = {"[CANNON]", "[DRAGON]", "[PIRATE]", "[MINIGUN]", "[MUSKET]", "[HELI]", "[STAR]", "[RADIO]", "[SHIELD]", "[MINIGUN]", "[MINIGUN]"};
static const char *k_build_key[BUILD_TYPES] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL}; /* (a name = kept in the save file; the player wants everything
                                                                    * bought again in every new game - kept through dying, not between games) */
static Actor g_singer; /* the singing pirate on his barrel */
static Model *g_mgun;    /* 20-12: the gantry pirate's minigun (along +x) */
static f32 g_gantry_spin, g_gantry_pitch[MAX_BUILDS]; /* (the barrels turning while it fires; aimed down at the target) */
static int g_singer_ok;
#define SONGS_MAX 8
#define SONG_R 140.0f /* heard within this distance (loud close up, silent beyond; 95 until round 37 - too close) */
static const char *g_root;
static int g_nsongs, g_song_i = -1;
static int g_mode;                 /* 0 nobody, 1 the singer, 2 the music player, 3 the party (round 72), 4 the DJ, 6 Robin's radio, 7 the army's song */
/* round 75: the radio on the table in Robin Hood's tree plays the radio's clips (radio/jingle_<n>.bra) round and round -
 * one whole clip at a time in the song memory like the singer's shanties; heard only up on the platform */
#define RRADIO_R 70.0f
static int g_nrj, g_rj = -1;
/* 21-12: every song here is STREAMED (snd_mus_*, the world's stream) - a piece of the file at a time as it plays.
 * Before: whole songs unpacked into a 3.2 MB song memory */
static int g_wplay;      /* the world stream was started for g_mode (until it ends) */
static double g_wstart, g_wretry;
#define JUKE_R 240.0f /* (round 55: 480, round 55e: halved) */
#define JUKE_PARTS 16 /* (round 54: two songs, 7 parts) */
static int g_jseq, g_jparts;
/* round 72: the party house's song (music/party_<k>.bra, played like the music player's: two halves of the memory) - from the
 * house, and from the speaker on Redbeard's back (PU_SPEAKER, on foot). 136 bpm (measured); its first beat
 * 0.126 s in. The beat is counted from when each part started playing (the parts follow each other sample for sample). */
#define PARTY_R 170.0f
#define PARTY_BPM 136.0f
#define PARTY_T0 0.126f
static int g_pparts;
/* 17-12: the knights' army sings as it marches (21-12: our own song "Ridderhærens Salme", 67 s in 2 parts; before: a 41.8 s loop)
 * - mode 7, heard within ARMY_SONG_R of the ranks while any knight still stands */
#define ARMY_SONG_R 190.0f
static int g_aparts;
/* 21-12: the demonstrators' song "Kapitalist-Pirat" (our own song, music/activist_<k>.bra) - mode 8, from the leader of a march that
 * walks calmly together (peds_demo_march); quieter in rank than the singer and the car radio (on foot only) */
#define DEMO_SONG_R 110.0f
static int g_dparts;
static f32 g_plen;      /* one part's length (s) */
static double g_ppos; /* how far into the part playing (song seconds: round 73, slow time plays it slower) */
static double g_plast; /* (the clock at the last stream_update) */
static int g_ppart = -1; /* which part (-1: none playing) */


static Model *g_ball; /* cannon ball */
static Actor g_gunner; /* the pirate who serves a bought cannon (drawn with it, turns with it) */
static int g_gunner_ok;
static struct { Vec3 p, v, to; f32 t; } g_cb[8]; /* cannon balls in the air */
/* round 43: pirate snipers in the base's watchtowers (BUILD_SNIPER: the rack at the tower's foot, the sniper on the platform) */
#define SNIPER_RANGE 260.0f /* further than the cannon; one shot kills */
#define GANTRY_RANGE 60.0f /* 20-12: the gantry minigun pirate - things that come near */
#define GANTRY_COOL 0.11f  /* (between its bullets) */
#define GANTRY_GUN_Y 2.3f  /* the gun's swivel over the deck (the post in the basket's middle) */
#define SNIPER_RELOAD 2.6f
#define TOWER_H 18.0f /* the watchtower's platform above its foot (buildings.c watchtower) */
static Actor g_sniper;
static int g_sniper_ok;
static Model *g_rifle;
static f32 g_top[MAX_BUILDS]; /* each sniper tower's platform (found on the collision once: 0 = not yet) */
static f32 tower_top(const World *w, int k) {
    if (g_top[k] == 0) {
        GroundHit h;
        Vec3 b = w->builds[k].pos;
        g_top[k] = world_ground(w, b.x + 2.0f, b.z + 2.0f, b.y + TOWER_H + 8.0f, &h) ? h.y : b.y + TOWER_H;
        if (plat_getenv("BRW_BUILD_ALL")) LOG("sniper tower %d: platform at %.1f (foot %.1f)", k, g_top[k], b.y);
    }
    return g_top[k];
}

const char *builds_name(int type) { return type >= 0 && type < BUILD_TYPES ? k_build_name[type] : "?"; }

/* who a pirate cannon shoots at: gangs other than the pirates, Basil's men, the police, berserkers, brawlers,
 * activists, and anyone armed who is out to get Redbeard */
static int cannon_target(const Peds *ps, const World *w, int k) {
    const Ped *o = &ps->p[k];
    if (!o->active || o->state != PED_WALK || o->merc || o->convert || o->pal || o->frozen_t > 0) return 0;
    int pir = o->post && w->posts[o->post - 1].group == 12;
    if (pir) return 0;
    return (o->post && w->posts[o->post - 1].role == POST_GANG) || o->squad || o->cop || o->berserk || o->bomber || o->demo || o->raider == 1 ||
           o->brawl_t > 0 || (o->hostile && o->armed) || PED_EVENT_FOE(o); /* (20-12: + the knights' army) */ /* (19-12: the event bosses too -
                                                        * a cannon ball takes BOSS_AREA_HIT, peds.c) */
}

int builds_near(const World *w, Vec3 p) {
    int best = -1;
    f32 bd = 1e9f;
    for (int k = 0; k < w->nbuilds; k++) {
        Vec3 d = v3_sub(w->builds[k].pos, p);
        f32 dd = d.x * d.x + d.z * d.z;
        f32 r = w->builds[k].type == BUILD_MINIGUN ? BUILD_REACH_GUN : 6.5f; /* (the minigun: from the foot of its plank) */
        if (!w->builds[k].bought && dd < r * r && dd < bd && fabsf(d.y) < 5.0f) { bd = dd; best = k; }
    }
    return best;
}

void builds_init(Arena *a, const char *root) {
    {
        MeshBuilder bm;
        mb_begin(&bm, a, 2.0f);
        sh_ball(&bm, v3(0, 0, 0), 0.56f, 0.56f, 9, 0x2E3032);
        g_ball = mb_finish(&bm, "cannon ball");
    }
    memset(g_cb, 0, sizeof g_cb);
    memset(g_top, 0, sizeof g_top);
    g_root = root;
    { /* the shanties: how many there are (each loaded only when he is near the singer) */
        g_nsongs = 0;
        for (g_nrj = 0; g_nrj < 8; g_nrj++) { /* (round 75: the radio clips for Robin's radio) */
            char p[300];
            snprintf(p, sizeof p, "%s/radio/jingle_%d.bra", root, g_nrj);
            if (!snd_there_lang(p)) break;
        }
        g_rj = -1;
        for (int i = 0; i < SONGS_MAX; i++) {
            char p[300];
            snprintf(p, sizeof p, "%s/music/shanty_%d.bra", root, i);
            if (!snd_there_lang(p)) break;
            g_nsongs++;
        }
        g_jparts = 0; /* round 53: the Ice Planet music player's song (parts) */
        for (int i = 0; i < JUKE_PARTS; i++) {
            char p[300];
            snprintf(p, sizeof p, "%s/music/ipjuke_%d.bra", root, i);
            if (!snd_there_lang(p)) break;
            g_jparts++;
        }
        g_pparts = 0;
        for (int i = 0; i < JUKE_PARTS; i++) {
            char p[300];
            snprintf(p, sizeof p, "%s/music/party_%d.bra", root, i);
            FILE *f = snd_there_lang(p) ? snd_fopen(p, NULL, NULL) : NULL;
            if (!f) break;
            if (i == 0) { /* (the header: rate, samples) */
                u32 h[3] = {0, 0, 0};
                if (fread(h, 4, 3, f) == 3) {
                    u32 r = h[1], n = h[2]; /* (in our own endianness: round 75 removed a byte swap that broke this on the Wii) */
                    g_plen = r ? (f32)n / (f32)r : 45.86f;
                }
            }
            fclose(f);
            g_pparts++;
        }
        g_aparts = 0;
        for (int i = 0; i < JUKE_PARTS; i++) {
            char p[300];
            snprintf(p, sizeof p, "%s/music/army_%d.bra", root, i);
            if (!snd_there_lang(p)) break;
            g_aparts++;
        }
        g_dparts = 0;
        for (int i = 0; i < JUKE_PARTS; i++) {
            char p[300];
            snprintf(p, sizeof p, "%s/music/activist_%d.bra", root, i);
            if (!snd_there_lang(p)) break;
            g_dparts++;
        }
        g_ppart = -1;
        g_mode = 0;
        g_wplay = 0;
        LOG("builds: %d shanties, music player %d parts, party %d parts (%.1f s), army song %d parts, activists %d parts", g_nsongs, g_jparts, g_pparts, g_plen, g_aparts, g_dparts);
    }
    g_singer_ok = actor_init(&g_singer, a, root, "menudata/circuit7/rr1.brm", "zz_");
    if (g_singer_ok) { /* a pirate in a striped shirt with Redbeard's crew's face */
        actor_retexture(&g_singer, a, "rr_chst", "menudata/partdb/cr_chst.brt");
        actor_retexture(&g_singer, a, "rr_leg", "menudata/partdb/leg_blue.brt");
        actor_retexture(&g_singer, a, "helmetrr", "menudata/partdb/gh_hair.brt");
        actor_set_head(&g_singer, actor_head_model(a, root), "bj");
    }
    g_gunner_ok = actor_init(&g_gunner, a, root, "menudata/circuit7/rr1.brm", "zz_");
    if (g_gunner_ok) { /* a pirate from the car builder's parts (real head) */
        actor_retexture(&g_gunner, a, "rr_chst", "menudata/partdb/bj_chst.brt");
        actor_retexture(&g_gunner, a, "rr_leg", "menudata/partdb/leg_brwn.brt");
        actor_retexture(&g_gunner, a, "helmetrr", "menudata/partdb/gh_hair2.brt");
        actor_retexture(&g_gunner, a, "rr_dflt", "menudata/partdb/bj_dflt.brt");
        actor_retexture(&g_gunner, a, "rr_blink", "menudata/partdb/bj_dflt.brt");
        actor_retexture(&g_gunner, a, "rr_happy", "menudata/partdb/bj_dflt.brt");
        actor_set_head(&g_gunner, actor_head_model(a, root), "cr"); /* (our minifig head, Redbeard's face) */
    }
    g_sniper_ok = actor_init(&g_sniper, a, root, "menudata/circuit7/rr1.brm", "zz_");
    if (g_sniper_ok) { /* the tower snipers: brown leather, a bandana, a moustache */
        actor_retexture(&g_sniper, a, "rr_chst", "menudata/partdb/rh_chst.brt");
        actor_retexture(&g_sniper, a, "rr_leg", "menudata/partdb/leg_blck.brt");
        actor_retexture(&g_sniper, a, "helmetrr", "menudata/partdb/il_hair.brt");
        actor_retexture(&g_sniper, a, "rr_dflt", "menudata/partdb/rh_dflt.brt");
        actor_retexture(&g_sniper, a, "rr_blink", "menudata/partdb/rh_dflt.brt");
        actor_retexture(&g_sniper, a, "rr_happy", "menudata/partdb/rh_dflt.brt");
        actor_set_head(&g_sniper, actor_head_model(a, root), "rh");
    }
    {
        MeshBuilder rm; /* a long rifle along +x (held in the right hand) */
        mb_begin(&rm, a, 4.0f);
        static const f32 st[5][2] = {{0.6f, -0.08f}, {0.6f, 0.08f}, {-0.3f, 0.1f}, {-1.05f, 0.0f}, {-1.1f, -0.4f}};
        sh_prof(&rm, st, 5, -0.09f, 0.09f, 0x744C28, 0);
        sh_rod(&rm, v3(-0.2f, 0.1f, 0), v3(3.0f, 0.1f, 0), 0.09f, 0.055f, 7, 0x3A3C3E, 0);
        sh_rod(&rm, v3(2.75f, 0.1f, 0), v3(3.05f, 0.1f, 0), 0.09f, 0.09f, 7, 0x2A2C2E, 1);
        sh_rod(&rm, v3(0.1f, 0.3f, 0), v3(1.0f, 0.3f, 0), 0.075f, 0.075f, 7, 0x2A2C2E, 1); /* the scope */
        sh_rod(&rm, v3(1.0f, 0.3f, 0), v3(1.2f, 0.3f, 0), 0.075f, 0.12f, 7, 0x2A2C2E, 0);
        sh_rod(&rm, v3(1.2f, 0.3f, 0), v3(1.205f, 0.3f, 0), 0.09f, 0.09f, 7, 0x6E94A8, 0);
        for (int k = 0; k < 2; k++) sh_rod(&rm, v3(0.3f + 0.5f * k, 0.1f, 0), v3(0.3f + 0.5f * k, 0.28f, 0), 0.04f, 0.04f, 4, 0x2A2C2E, 0);
        g_rifle = mb_finish(&rm, "sniper rifle");
    }
    {
        MeshBuilder gm; /* 20-12: a big minigun along +x, its grip at the origin (the gantry pirate's) */
        mb_begin(&gm, a, 4.0f);
        sh_rod(&gm, v3(-1.1f, 0, 0), v3(0.55f, 0, 0), 0.44f, 0.48f, 9, 0x3A3C3E, 1); /* the body (its swivel at the origin) */
        sh_rod(&gm, v3(0.5f, 0, 0), v3(0.75f, 0, 0), 0.48f, 0.34f, 9, 0x2A2C2E, 0);
        sh_rod(&gm, v3(-0.15f, -0.1f, -0.42f), v3(-0.15f, -0.1f, -0.75f), 0.4f, 0.4f, 9, 0xC79A3A, 1); /* a brass ammo drum on its side */
        for (int sd = -1; sd <= 1; sd += 2) { /* a handle on each side at the back */
            sh_rod(&gm, v3(-1.0f, 0, 0.25f * sd), v3(-1.45f, 0, 0.6f * sd), 0.08f, 0.08f, 5, 0x2A2C2E, 0);
            sh_rod(&gm, v3(-1.45f, -0.22f, 0.6f * sd), v3(-1.5f, 0.3f, 0.6f * sd), 0.11f, 0.11f, 6, 0x5E3F26, 1);
        }
        sh_barrels(&gm, 0.7f, 3.6f, 0, 0.27f, 0.09f, 1.6f, 3.25f);
        g_mgun = mb_finish(&gm, "gantry minigun");
    }
}

static void build_done(World *w, int k) { /* bought: the real thing shows, the ghost goes */
    __typeof__(w->builds[0]) *b = &w->builds[k];
    b->bought = 1;
    w->inst[b->inst].hidden = 0;
    w->inst[b->ghost].hidden = 1;
    if (b->extra >= 0) w->inst[b->extra].hidden = 0;
    if (b->type == BUILD_FENCE) w->inst[b->inst].hidden = 1; /* 22-12: the little fence you buy at goes once the real one stands
                                                              * (it confused: he went there to mend a hole) */
    b->reload = 2.0f;
}

void builds_set(World *w, int k, int bought) {
    if (k < 0 || k >= w->nbuilds || w->builds[k].bought == bought) return;
    if (bought) { build_done(w, k); return; }
    __typeof__(w->builds[0]) *b = &w->builds[k];
    b->bought = 0;
    w->inst[b->inst].hidden = 1;
    w->inst[b->ghost].hidden = 0;
    if (b->extra >= 0) w->inst[b->extra].hidden = 1;
}

int builds_find(const World *w, int type) {
    for (int k = 0; k < w->nbuilds; k++)
        if (w->builds[k].type == type) return k;
    return -1;
}

void builds_buy(Play *p, int k) {
    World *w = p->w;
    Combat *cmb = p->cmb;
    Sfx *sx = p->sfx;
    __typeof__(w->builds[0]) *b = &w->builds[k];
    if (cmb->gold >= b->cost) {
        cmb->gold -= b->cost;
        build_done(w, k);
        if (k_build_key[b->type]) prog_set(k_build_key[b->type]); /* for good: in the save file */
        cmb->msg_t = 3.0f;
        if (b->type == BUILD_SPEAKER) { /* round 72: the power-up is his (chosen at once) */
            cmb->pu_have[PU_SPEAKER] = 1;
            cmb->power = PU_SPEAKER;
            snprintf(cmb->msg, sizeof cmb->msg, "[STAR][OK] SPEAKER ON YOUR BACK! EVERYONE DANCES");
        } else if (b->type == BUILD_DRAGON) snprintf(cmb->msg, sizeof cmb->msg, "[DRAGON][OK] THE DRAGON IS YOURS! CLIMB INTO THE BASKET");
        else if (b->type == BUILD_SHIP) snprintf(cmb->msg, sizeof cmb->msg, "[HELI][OK] THE SPACESHIP IS YOURS! GET IN");
        else if (b->type == BUILD_RADIOHOST) snprintf(cmb->msg, sizeof cmb->msg, "[RADIO][PIRATE][OK] PIRATE RADIO ON AIR!"); /* (radiostation.c does the rest) */
        else if (b->type == BUILD_FENCE) snprintf(cmb->msg, sizeof cmb->msg, "[SHIELD][OK] THE FENCE IS UP! ENEMIES CAN'T GET IN");
        else snprintf(cmb->msg, sizeof cmb->msg, T("%s[OK] %s BUILT!"), k_build_icon[b->type], lang_tr(k_build_name[b->type]));
        if (sx->coin) snd_play(sx->coin, 1.0f, 0.9f, 0, 0);
        if (sx->hitenv) snd_play(sx->hitenv, 0.8f, 0.6f, 0, 0);
    } else {
        cmb->msg_t = 2.5f;
        snprintf(cmb->msg, sizeof cmb->msg, T("[GOLD][X] YOU NEED %d MORE GOLD"), b->cost - cmb->gold);
    }
}

/* The world's music stream is shared by the singing pirate, the music player by the Ice Planet's portal, the party, the DJ, Robin's
 * radio, the army's song and the demonstrators' (one heard at a time): g_mode says who has it now. */
static void world_stop(void) {
    if (g_wplay) snd_mus_stop(SND_MUS_WORLD);
    g_wplay = 0;
    g_ppart = -1;
}
static void world_take(int mode) {
    if (g_mode == mode) return;
    world_stop();
    g_mode = mode;
    g_jseq = -1000;
}
static int world_alive(double now) { return g_wplay && (snd_mus_playing(SND_MUS_WORLD) || now - g_wstart < 0.3); }
static int world_start(double now, const char *path, f32 vol, f32 pitch, f32 len_s) { /* 0: no audio / missing - again in 2 s */
    if (now < g_wretry) return 0;
    g_wplay = snd_mus_play(SND_MUS_WORLD, path, vol, pitch, 0, len_s);
    g_wstart = now;
    if (!g_wplay) g_wretry = now + 2.0;
    return g_wplay;
}

/* a song in parts, round and round (the Ice Planet's music player: mode 2; the party: mode 3; the army 7; the demonstrators 8) -
 * the parts streamed one after the other; 1 = it has the stream. on: someone is near enough to hear it */
static int stream_update(Play *p, int mode, const char *name, int parts, f32 part_s, int on, f32 vol) {
    if (!on) {
        if (g_mode == mode) world_stop(), g_mode = 0;
        return 0;
    }
    world_take(mode);
    if (g_jseq < -1) g_jseq = (int)(p->now / part_s) % parts - 1; /* (coming near: where the song "is" now) */
    f32 k = p->pl->slow_k > 0 ? p->pl->slow_k : 1.0f; /* round 73: slow time - the song plays slower (and deeper) */
    f32 rdt = (f32)CLAMP(p->now - g_plast, 0.0, 0.1);
    g_plast = p->now;
    if (world_alive(p->now)) {
        snd_mus_set(SND_MUS_WORLD, vol, k);
        g_ppos += rdt * k;
        return 1;
    }
    g_ppart = -1;
    int part = ((g_jseq + 1) % parts + parts) % parts;
    char path[200];
    snprintf(path, sizeof path, "%s/music/%s_%d.bra", g_root, name, part);
    if (world_start(p->now, path, vol, k, 0)) {
        g_jseq++;
        g_ppart = part, g_ppos = 0;
        if (TESTENV("BRW_LOGJUKE")) LOG("%s: part %d (seq %d), vol %.2f", name, part, g_jseq, vol);
    }
    return 1;
}

/* the music player: plays its song round and round while Redbeard is near (louder the closer) */
static int jukebox_update(Play *p) {
    const World *w = p->w;
    f32 d = w->music_at.y != 0 && g_jparts && p->me.y > 300.0f ? v3_len(v3_sub(w->music_at, p->me)) : 1e9f; /* (only up at the planet) */
    f32 vol = d < JUKE_R ? 0.75f * powf(1.0f - d / JUKE_R, 1.2f) : 0.0f; /* (round 55e: half as loud) */
    if (p->pl->in_car) vol = 0; /* (round 55: in a vehicle its radio plays the other Ice Planet song) */
    return stream_update(p, 2, "ipjuke", g_jparts, 60.0f, d <= JUKE_R + 15.0f, vol);
}

/* round 72: the party song - from the house (louder the closer) and from the speaker on his back (on foot) */
static int party_music(Play *p) {
    const World *w = p->w;
    if (!g_pparts || !w->party_on) return 0;
    f32 d = party_playing(w) ? v3_len(v3_sub(w->party_c, p->me)) : 1e9f; /* (both speakers smashed: silent) */
    int pack = p->cmb->power == PU_SPEAKER && !p->pl->in_car && p->have_hero && p->cmb->dead_t <= 0;
    f32 vol = d < PARTY_R ? 1.3f * powf(1.0f - d / PARTY_R, 1.2f) : 0.0f;
    if (pack) vol = MAX(vol, 0.9f);
    return stream_update(p, 3, "party", g_pparts, g_plen > 1 ? g_plen : 45.86f, pack || d <= PARTY_R + 15.0f, vol);
}

/* 17-12: the knights' song - from the middle of the marching ranks (louder the closer), until the last knight falls */
static int army_music(Play *p) {
    Vec3 at;
    if (!g_aparts) return 0;
    f32 d = army_song(&at) ? v3_len(v3_sub(at, p->me)) : 1e9f;
    f32 vol = d < ARMY_SONG_R ? 1.3f * powf(1.0f - d / ARMY_SONG_R, 1.1f) : 0.0f;
    return stream_update(p, 7, "army", g_aparts, 33.6f, d <= ARMY_SONG_R + 15.0f, vol);
}

/* 21-12: the demonstrators' song - from the nearest calm march (louder the closer); allow = 0: something higher plays */
static int demo_music(Play *p, int allow) {
    static Vec3 at;
    static double seen = -100.0; /* (a member out of step for a moment - a bump, a short scare - doesn't restart the song: 4 s grace) */
    Vec3 q;
    if (allow && g_dparts && peds_demo_march(p->peds, p->me, &q)) at = q, seen = p->now;
    f32 d = allow && g_dparts && !p->pl->in_car && p->now - seen < 4.0 ? v3_len(v3_sub(at, p->me)) : 1e9f;
    f32 vol = d < DEMO_SONG_R ? 1.2f * powf(1.0f - d / DEMO_SONG_R, 1.1f) : 0.0f;
    if (TESTENV("BRW_LOGDEMO") && p->frame % 60 == 0) LOG("demo song: march %.0f away (at %.0f %.0f), vol %.2f (allow %d)", d, d < 1e8f ? at.x : 0.0f, d < 1e8f ? at.z : 0.0f, vol, allow);
    int r = stream_update(p, 8, "activist", g_dparts, 60.0f, d <= DEMO_SONG_R + 15.0f, vol);
    p->peds->demo_song = r && g_mode == 8 && vol > 0.05f;
    return r;
}

f32 builds_party_beat(double now, f32 k) {
    static double last = -1, free_beat;
    f32 d = last < 0 ? 0.0f : (f32)CLAMP(now - last, 0.0, 0.1);
    last = now;
    free_beat += d * (k > 0 ? k : 1.0f) * (PARTY_BPM / 60.0); /* (nothing playing: the same tempo anyway - slowed in slow time) */
    if (g_mode == 3 && g_ppart >= 0 && g_wplay) return (f32)((g_ppart * g_plen + g_ppos - PARTY_T0) * (PARTY_BPM / 60.0));
    return (f32)free_beat;
}

/* round 74: DJ Redbeard's songs (dj.c picks them) - mode 4. A song in parts (party_<k>, ipjuke_<k>, ...) is streamed part by part,
 * a single file (LEGO Racers' tunes, the shanties) whole. Played once (not round and round), at most DJ_MAX_S seconds; walking away
 * from the club ends it. */
#define DJ_MAX_S 150.0f
#define DJ_R 200.0f
static char g_dj_name[24];
static int g_dj_parts, g_dj_win, g_dj_state; /* state: 0 none, 1 starting, 2 playing, 3 over */
static double g_dj_base; /* the song's seconds in the parts already played */
static f32 g_dj_cur;

void builds_dj_song(const char *name, int parts) {
    if (g_mode == 4) world_stop(), g_mode = 0; /* (whatever was playing stops) */
    g_dj_state = 0;
    g_dj_name[0] = 0;
    if (!name) return;
    snprintf(g_dj_name, sizeof g_dj_name, "%s", name);
    g_dj_win = parts <= 0;
    g_dj_parts = g_dj_win ? 1 : MIN(parts, 16);
    g_dj_state = 1;
    g_dj_base = 0;
    g_dj_cur = 0;
    if (TESTENV("BRW_LOGDJ")) LOG("dj song %s: %d parts (%s)", name, g_dj_parts, g_dj_win ? "one file" : "files");
}
int builds_dj_state(void) { return g_dj_state; }
f32 builds_dj_time(void) { return (f32)(g_dj_base + (g_mode == 4 && g_ppart >= 0 ? g_ppos : 0.0)); }

static int dj_stream(Play *p) {
    const World *w = p->w;
    if (!g_dj_name[0] || !w->dj_on) return 0;
    f32 d = v3_len(v3_sub(w->dj_c, p->me));
    if (d > DJ_R + 15.0f) { builds_dj_song(NULL, 0); return 0; }
    world_take(4);
    if (g_jseq < -1) g_jseq = -1;
    f32 vol = d < DJ_R ? 1.4f * powf(1.0f - d / DJ_R, 1.1f) : 0.0f;
    f32 k = p->pl->slow_k > 0 ? p->pl->slow_k : 1.0f; /* (slow time: slower and deeper, like the party) */
    f32 rdt = (f32)CLAMP(p->now - g_plast, 0.0, 0.1);
    g_plast = p->now;
    if (g_dj_state == 3) return 1;
    if (g_ppart >= 0 && (g_wplay ? world_alive(p->now) : g_ppos < g_dj_cur) && g_dj_base + g_ppos < DJ_MAX_S) { /* (no audio: the clock runs) */
        if (g_wplay) snd_mus_set(SND_MUS_WORLD, vol, k);
        g_ppos += rdt * k;
        return 1;
    }
    if (g_ppart >= 0) g_dj_base += g_ppos, g_ppart = -1; /* (a part is over) */
    if (g_jseq + 1 >= g_dj_parts || g_dj_base >= DJ_MAX_S - 0.5) { /* the song is over */
        world_stop();
        if (TESTENV("BRW_LOGDJ")) LOG("dj song %s over after %.1f s", g_dj_name, g_dj_base);
        g_dj_state = 3;
        return 1;
    }
    char path[200];
    if (g_dj_win) snprintf(path, sizeof path, "%s/music/%s.bra", g_root, g_dj_name);
    else snprintf(path, sizeof path, "%s/music/%s_%d.bra", g_root, g_dj_name, g_jseq + 1);
    f32 L = snd_mus_len(path);
    g_wretry = 0; /* (silent or not, the part runs: dj.c times its show by it) */
    world_start(p->now, path, vol, k, g_dj_win ? DJ_MAX_S : 0);
    g_jseq++;
    g_ppart = g_jseq, g_ppos = 0;
    g_dj_cur = L > 0 ? MIN(L, DJ_MAX_S) : 30.0f;
    g_dj_state = 2;
    if (TESTENV("BRW_LOGDJ")) LOG("dj song %s: part %d of %d (%.1f s), %s", g_dj_name, g_jseq, g_dj_parts, g_dj_cur, g_wplay ? "playing" : "silent");
    return 1;
}

/* round 75: Robin Hood's radio - 1 = it has the stream (he is near it) */
static int robin_radio(Play *p) {
    const World *w = p->w;
    f32 d = w->robin_radio_on && g_nrj && !radiost_dead() ? v3_len(v3_sub(w->robin_radio, p->me)) : 1e9f; /* (16-12: Radio Bricks off the air - only a hiss) */
    if (d > RRADIO_R + 10.0f) {
        if (g_mode == 6) world_stop(), g_mode = 0;
        return 0;
    }
    world_take(6);
    f32 vol = d < RRADIO_R ? 1.3f * powf(1.0f - d / RRADIO_R, 1.2f) : 0.0f;
    if (world_alive(p->now)) {
        snd_mus_set(SND_MUS_WORLD, vol, 1.0f);
        return 1;
    }
    g_wplay = 0;
    static int pk;
    char path[200];
    g_rj = (g_rj + 1) % g_nrj; /* the next clip */
    snprintf(path, sizeof path, "%s/radio/jingle_%d.bra", g_root, g_rj);
    if (radiost_pirate()) { /* 16-12: pirate radio - the pirate clip and the singer's shanty, by turns */
        if ((pk & 1) && g_nsongs) /* (21-12: all the singer's shanties in turn) */
            snprintf(path, sizeof path, "%s/music/shanty_%d.bra", g_root, (pk / 2) % g_nsongs);
        else snprintf(path, sizeof path, "%s/radio/pirate_0.bra", g_root);
    }
    if (world_start(p->now, path, vol, 1.0f, 0)) pk++;
    else g_rj = (g_rj + g_nrj - 1) % g_nrj; /* (the same clip when it can play) */
    if (TESTENV("BRW_LOGRADIO") && g_wplay) LOG("robin radio: %s, %.0f away", path, d);
    return 1;
}

/* the singing pirate: a shanty at a time while Redbeard is near (louder the closer), then the next */
static void singer_update(Play *p) {
    const World *w = p->w;
    p->peds->demo_song = 0; /* (21-12: set again by demo_music when the marchers' song is heard) */
    if (army_music(p)) return; /* (the army first: it comes to him, wherever he is) */
    if (jukebox_update(p)) return;
    if (dj_stream(p)) return; /* round 74 */
    if (party_music(p)) return;
    if (robin_radio(p)) return;
    int k = -1;
    for (int i = 0; i < w->nbuilds; i++)
        if (w->builds[i].bought && w->builds[i].type == BUILD_SINGER) k = i;
    f32 d = k >= 0 ? v3_len(v3_sub(w->builds[k].pos, p->me)) : 1e9f;
    if (d > SONG_R + 15.0f || !g_nsongs) { /* far away: the song stops */
        if (g_mode == 1) world_stop(), g_mode = 0;
        demo_music(p, 1); /* 21-12: the demonstrators' song, when nothing else is heard */
        return;
    }
    demo_music(p, 0);
    world_take(1);
    f32 vol = d < SONG_R ? 1.5f * powf(1.0f - d / SONG_R, 1.2f) : 0.0f;
    if (world_alive(p->now)) {
        snd_mus_set(SND_MUS_WORLD, vol, 1.0f);
        return;
    }
    g_wplay = 0;
    char path[200];
    int i = (g_song_i + 1) % g_nsongs; /* the next one */
    snprintf(path, sizeof path, "%s/music/shanty_%d.bra", g_root, i);
    if (world_start(p->now, path, vol, 1.0f, 0)) {
        g_song_i = i;
        if (TESTENV("BRW_BUILD_ALL")) LOG("singer: shanty %d, %.0f away", g_song_i, d);
    }
}

static int builds_singing(void) { return g_mode == 1 && g_wplay && snd_mus_playing(SND_MUS_WORLD); }
int builds_music_playing(void) { return g_mode == 2 && g_wplay && snd_mus_playing(SND_MUS_WORLD); }

void builds_update(Play *p, f32 dt) {
    World *w = p->w;
    Combat *cmb = p->cmb;
    Peds *peds = p->peds;
    Traffic *traffic = p->traffic;
    Sfx *sx = p->sfx;
    Vec3 me = p->me;
    int frame_no = p->frame;
    if (frame_no == 5 && (plat_getenv("BRW_BUILD_ALL") || plat_getenv("BRW_SITES")))
        for (int k = 0; k < w->nbuilds; k++) {
            LOG("build %d (%s, %d gold) at %.0f %.1f %.0f", k, k_build_name[w->builds[k].type], w->builds[k].cost, w->builds[k].pos.x, w->builds[k].pos.y, w->builds[k].pos.z);
            if (plat_getenv("BRW_BUILD_ALL")) build_done(w, k); /* test: everything bought */
        }
    for (int k = 0; k < w->nbuilds; k++) /* bought in an earlier game (the save file) */
        if (!w->builds[k].bought && k_build_key[w->builds[k].type] && prog_has(k_build_key[w->builds[k].type])) build_done(w, k);
    singer_update(p);
    for (int k = 0; k < w->nbuilds; k++) { /* bought pirate cannons: the crew turns it and fires at Redbeard's enemies */
        __typeof__(w->builds[0]) *b = &w->builds[k];
        if (!b->bought || b->type != BUILD_CANNON) continue;
        if (v3_len(v3_sub(b->pos, me)) > 400.0f) continue;
        b->reload -= dt;
        int tgt = -1;
        Vec3 tp = v3(0, 0, 0);
        f32 bd = CANNON_RANGE * CANNON_RANGE;
        for (int i = 0; i < MAX_PEDS; i++) { /* people */
            if (!cannon_target(peds, w, i)) continue;
            Vec3 d = v3_sub(peds->p[i].a.pos, b->pos);
            f32 dd = d.x * d.x + d.z * d.z;
            if (dd < bd && dd > 8.0f * 8.0f) { bd = dd; tgt = i; tp = peds->p[i].a.pos; }
        }
        for (int k2 = 0; k2 < POLICE_CARS; k2++) { /* police cars */
            Vec3 pp;
            if (!police_car(k2, &pp)) continue;
            Vec3 d = v3_sub(pp, b->pos);
            f32 dd = d.x * d.x + d.z * d.z;
            if (dd < bd && dd > 8.0f * 8.0f) { bd = dd; tgt = 1000 + k2; tp = pp; }
        }
        for (int k2 = 0; k2 < traffic->n; k2++) { /* the gangs' patrol cars */
            const TrafficCar *tc = &traffic->cars[k2];
            if (!tc->active || !tc->patrol) continue;
            Vec3 d = v3_sub(tc->pos, b->pos);
            f32 dd = d.x * d.x + d.z * d.z;
            if (dd < bd && dd > 8.0f * 8.0f) { bd = dd; tgt = 2000 + k2; tp = tc->pos; }
        }
        if (tgt < 0) continue;
        Vec3 d = v3_sub(tp, b->pos);
        f32 want = atan2f(-d.z, d.x), turn = want - b->aim;
        while (turn > 3.14159265f) turn -= 6.2831853f;
        while (turn < -3.14159265f) turn += 6.2831853f;
        b->aim += CLAMP(turn, -1.6f * dt, 1.6f * dt);
        {
            f32 c = cosf(b->aim), s = sinf(b->aim);
            Mat4 xf = {{c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, b->pos.x, b->pos.y, b->pos.z, 1}};
            w->inst[b->inst].xf = xf;
        }
        if (b->reload > 0 || fabsf(turn) > 0.12f) continue;
        for (int q = 0; q < 8; q++) {
            if (g_cb[q].t > 0) continue;
            f32 dist = sqrtf(bd), T = 0.5f + dist / 60.0f, G = 30.0f;
            Vec3 mz = v3_add(b->pos, v3(cosf(b->aim) * 3.7f, 2.1f, -sinf(b->aim) * 3.7f));
            Vec3 to = v3_add(tp, v3(0, 1.0f, 0));
            g_cb[q].p = mz;
            g_cb[q].to = to;
            g_cb[q].v = v3((to.x - mz.x) / T, (to.y - mz.y + 0.5f * G * T * T) / T, (to.z - mz.z) / T);
            g_cb[q].t = T;
            b->reload = 3.2f;
            combat_explode_big(cmb, mz, 0.35f); /* muzzle flash and smoke */
            if (TESTENV("BRW_BUILD_ALL")) LOG("cannon %d fires at ped %d (%.0f away)", k, tgt, dist);
            f32 dl = v3_len(v3_sub(mz, me));
            if (sx->shot && dl < 200.0f) snd_play(sx->shot, 1.0f - dl / 200.0f, 0.7f, 0, 0);
            break;
        }
    }
    for (int k = 0; k < w->nbuilds; k++) { /* bought tower snipers: one shot, one kill, far out */
        __typeof__(w->builds[0]) *b = &w->builds[k];
        if (!b->bought || b->type != BUILD_SNIPER || v3_len(v3_sub(b->pos, me)) > 450.0f) continue;
        b->reload -= dt;
        Vec3 eyep = v3(b->pos.x + 2.0f, tower_top(w, k) + 3.6f, b->pos.z + 2.0f);
        int tgt = -1;
        f32 bd = SNIPER_RANGE * SNIPER_RANGE;
        for (int i = 0; i < MAX_PEDS; i++) {
            if (!cannon_target(peds, w, i)) continue;
            Vec3 d = v3_sub(peds->p[i].a.pos, b->pos);
            f32 dd = d.x * d.x + d.z * d.z;
            if (dd < bd) { bd = dd; tgt = i; }
        }
        if (tgt < 0) continue;
        Vec3 tp = v3_add(peds->p[tgt].a.pos, v3(0, 2.2f, 0)), d = v3_sub(tp, b->pos);
        f32 want = atan2f(-d.z, d.x), turn = want - b->aim;
        while (turn > 3.14159265f) turn -= 6.2831853f;
        while (turn < -3.14159265f) turn += 6.2831853f;
        b->aim += CLAMP(turn, -2.5f * dt, 2.5f * dt);
        if (b->reload > 0 || fabsf(turn) > 0.08f) continue;
        Vec3 mz = v3_add(eyep, v3(cosf(b->aim) * 2.5f, -0.6f, -sinf(b->aim) * 2.5f));
        if (world_raycast(w, mz, tp) < 0.98f) { b->reload = 0.4f; continue; } /* no clear shot: look again soon */
        b->reload = SNIPER_RELOAD;
        combat_tracer(cmb, mz, tp);
        peds_npc_src = 1;
        peds_hurt(peds, tgt, 99, v3_norm(v3(d.x, 0, d.z)), 20.0f);
        peds_npc_src = 0;
        f32 dl = v3_len(v3_sub(mz, me));
        if (sx->shot && dl < 260.0f) snd_play(sx->shot, 0.9f * (1.0f - dl / 260.0f), 0.55f, 0, 0); /* a deep crack */
        if (TESTENV("BRW_BUILD_ALL")) LOG("sniper %d shoots ped %d (%.0f away)", k, tgt, sqrtf(bd));
    }
    for (int k = 0; k < w->nbuilds; k++) { /* 20-12: the gantry's minigun pirate - sprays anything hostile that comes near */
        __typeof__(w->builds[0]) *b = &w->builds[k];
        if (!b->bought || (b->type != BUILD_GANTRY && b->type != BUILD_NEST)) continue;
        Vec3 top = b->type == BUILD_GANTRY ? w->gantry_top : b->pos; /* (20-12: the sandbag nest - on the ground) */
        if (v3_len(v3_sub(top, me)) > 400.0f) continue;
        Vec3 gp = v3_add(top, v3(0, GANTRY_GUN_Y, 0)); /* (the gun on its swivel post) */
        b->reload -= dt;
        int tgt = -1;
        f32 rg = TESTENV("BRW_GANTRY_RANGE") ? (f32)atof(TESTENV("BRW_GANTRY_RANGE")) : GANTRY_RANGE, bd = rg * rg; /* (test: further) */
        for (int i = 0; i < MAX_PEDS; i++) {
            if (!cannon_target(peds, w, i)) continue;
            Vec3 d = v3_sub(peds->p[i].a.pos, gp);
            f32 dd = d.x * d.x + d.z * d.z;
            if (dd < bd) { bd = dd; tgt = i; }
        }
        if (tgt < 0) { g_gantry_pitch[k] *= 1.0f - MIN(1.0f, dt * 3.0f); continue; }
        Vec3 tp = v3_add(peds->p[tgt].a.pos, v3(0, 2.0f, 0)), d = v3_sub(tp, gp);
        f32 want = atan2f(-d.z, d.x), turn = want - b->aim, hd = sqrtf(d.x * d.x + d.z * d.z);
        while (turn > 3.14159265f) turn -= 6.2831853f;
        while (turn < -3.14159265f) turn += 6.2831853f;
        b->aim += CLAMP(turn, -3.0f * dt, 3.0f * dt);
        g_gantry_pitch[k] = atan2f(d.y, hd + 1e-3f);
        if (b->reload > 0 || fabsf(turn) > 0.25f) continue;
        b->reload = GANTRY_COOL;
        g_gantry_spin += 1.0f;
        f32 ca = cosf(b->aim), sa = -sinf(b->aim), cp = cosf(g_gantry_pitch[k]);
        Vec3 mz = v3_add(gp, v3(ca * cp * 3.6f, sinf(g_gantry_pitch[k]) * 3.6f, sa * cp * 3.6f)); /* (out past the basket) */
        int hit = world_raycast(w, mz, tp) >= 0.98f && play_rnd(0, 1) < 0.55f;
        Vec3 to = hit ? tp : v3_add(tp, v3(play_rnd(-2.5f, 2.5f), play_rnd(-1.5f, 1.0f), play_rnd(-2.5f, 2.5f)));
        combat_tracer(cmb, mz, to);
        if (hit) {
            peds_npc_src = 1;
            peds_hurt(peds, tgt, 1, v3_norm(v3(d.x, 0, d.z)), 6.0f); /* (1 a bullet, like the ultra soldier's minigun) */
            peds_npc_src = 0;
        }
        f32 dl = v3_len(v3_sub(mz, me));
        if (sx->shot && dl < 200.0f && ((int)g_gantry_spin & 1)) snd_play(sx->shot, 0.6f * (1.0f - dl / 200.0f), 1.5f, 0, 0);
        if (TESTENV("BRW_BUILD_ALL") && ((int)g_gantry_spin % 20) == 1) LOG("gantry minigun fires at ped %d (%.0f away)", tgt, sqrtf(bd));
    }
    for (int q = 0; q < 8; q++) { /* cannon balls: fly in an arc, burst where they land */
        if (g_cb[q].t <= 0) continue;
        g_cb[q].v.y -= 30.0f * dt;
        g_cb[q].p = v3_add(g_cb[q].p, v3_scale(g_cb[q].v, dt));
        g_cb[q].t -= dt;
        if (g_cb[q].t > 0) continue;
        Vec3 c = g_cb[q].to;
        combat_explode_big(cmb, c, 0.9f);
        f32 dl = v3_len(v3_sub(c, me));
        if (sx->boom && dl < 220.0f) snd_play(sx->boom, 0.9f * (1.0f - dl / 220.0f), 1.1f, 0, 0);
        peds_npc_src = 1; /* the pirates' doing, not a police matter */
        for (int i = 0; i < MAX_PEDS; i++) {
            Ped *pd = &peds->p[i];
            Vec3 d = v3_sub(pd->a.pos, c);
            f32 l2 = sqrtf(d.x * d.x + d.z * d.z) + 1e-3f;
            if (!pd->active || pd->state == PED_DEAD || pd->merc || l2 > 9.0f) continue;
            if (pd->post && w->posts[pd->post - 1].group == 12) continue; /* never their own */
            peds_area_src = 1;
            peds_hurt(peds, i, 99, v3(d.x / l2, 0, d.z / l2), 32.0f); /* one shot kills (17-12: the knights' army: 1) */
            peds_area_src = 0;
        }
        peds_npc_src = 0;
        for (int k2 = 0; k2 < traffic->n; k2++)
            if (traffic->cars[k2].active && v3_len(v3_sub(traffic->cars[k2].pos, c)) < 8.0f) traffic_wreck(&traffic->cars[k2]);
        police_blast(c, 8.0f);
        smash_signs(peds, c, c, 8.0f, v3(0, 0.5f, 0), 25.0f);
        for (int bb = 0; bb < w->nbrk; bb++) {
            Vec3 d = v3_sub(w->brk[bb].p, c);
            if (v3_len(d) < 6.0f) smash_prop(w, bb, v3_norm(v3(d.x, 0.5f, d.z)), 25.0f);
        }
    }
}

void builds_draw(const Play *p, f32 dt) {
    const World *w = p->w;
    Vec3 eye = p->eye;
    double now = p->now;
    for (int k = 0; k < w->nbuilds && combat_markers_on(); k++) { /* things to buy: an arrow and a price tag (turned to the camera) */
        const __typeof__(w->builds[0]) *b = &w->builds[k];
        Vec3 d = v3_sub(b->pos, eye);
        f32 dl = sqrtf(d.x * d.x + d.z * d.z);
        if (b->bought || dl > 220.0f || dl < 0.1f || !b->tag || world_planet_hides(w, eye, b->pos)) continue;
        f32 up = b->type == BUILD_RADIOHOST ? 2.6f : 0.0f; /* (over the sitting host's hat) */
        combat_marker(v3_add(b->pos, v3(0, 2.0f + up, 0)), (f32)now);
        f32 s = d.x / dl, c = d.z / dl, bob = 0.3f * sinf((f32)now * 3.0f);
        Mat4 m = {{c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, b->pos.x, b->pos.y + 4.6f + up * 0.7f + bob, b->pos.z, 1}};
        r_draw_model(b->tag, &m);
    }
    for (int k = 0; k < w->nbuilds && g_gunner_ok; k++) { /* the gunner behind each bought cannon, loading it */
        const __typeof__(w->builds[0]) *b = &w->builds[k];
        Vec3 d = v3_sub(b->pos, eye);
        if (!b->bought || b->type != BUILD_CANNON || v3_dot(d, d) > 300.0f * 300.0f) continue;
        f32 ca = cosf(b->aim), sa = -sinf(b->aim);
        g_gunner.pos = v3(b->pos.x - ca * 3.4f, b->pos.y, b->pos.z - sa * 3.4f);
        g_gunner.yaw = b->aim;
        g_gunner.punch = b->reload > 0.6f && b->reload < 2.4f ? 0.5f + 0.5f * sinf((f32)now * 9.0f) : 0.0f; /* ramming the next ball in */
        actor_animate(&g_gunner, dt);
        actor_draw(&g_gunner);
    }
    for (int k = 0; k < w->nbuilds && g_sniper_ok; k++) { /* the tower snipers, rifle up */
        const __typeof__(w->builds[0]) *b = &w->builds[k];
        Vec3 d = v3_sub(b->pos, eye);
        if (!b->bought || b->type != BUILD_SNIPER || v3_dot(d, d) > 350.0f * 350.0f) continue;
        g_sniper.pos = v3(b->pos.x + 2.0f, tower_top(w, k) + 0.3f, b->pos.z + 2.0f); /* (beside the power-up) */
        g_sniper.yaw = b->aim;
        g_sniper.aim = 1.0f;
        if (TESTENV("BRW_BUILD_ALL") && p->frame % 60 == 0) LOG("sniper drawn at %.0f %.1f %.0f ok %d", g_sniper.pos.x, g_sniper.pos.y, g_sniper.pos.z, g_sniper_ok);
        actor_animate(&g_sniper, dt);
        actor_draw(&g_sniper);
        if (g_rifle) {
            Vec3 h = actor_hand(&g_sniper);
            f32 c = cosf(b->aim), s = sinf(b->aim);
            Mat4 m = {{c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, h.x, h.y, h.z, 1}};
            r_draw_model(g_rifle, &m);
        }
    }
    for (int k = 0; k < w->nbuilds && g_gunner_ok; k++) { /* 20-12: the minigun pirate on the gantry's deck */
        const __typeof__(w->builds[0]) *b = &w->builds[k];
        if (!b->bought || (b->type != BUILD_GANTRY && b->type != BUILD_NEST)) continue;
        Vec3 top = b->type == BUILD_GANTRY ? w->gantry_top : b->pos, d = v3_sub(top, eye);
        if (v3_dot(d, d) > 350.0f * 350.0f) continue;
        f32 c = cosf(b->aim), s = sinf(b->aim), cp = cosf(g_gantry_pitch[k]), sp = sinf(g_gantry_pitch[k]);
        g_gunner.pos = v3(top.x - c * 1.25f, top.y, top.z + s * 1.25f); /* (behind the gun, both hands on it) */
        g_gunner.yaw = b->aim;
        g_gunner.aim = 0;
        g_gunner.hold2 = 1.0f; /* (both arms forward, as on the chainsaw's grips) */
        g_gunner.punch = 0;
        actor_animate(&g_gunner, dt);
        actor_draw(&g_gunner);
        g_gunner.hold2 = 0;
        if (g_mgun) { /* the big minigun on its swivel: +x along the aim, tipped by the pitch */
            Vec3 h = v3_add(top, v3(0, GANTRY_GUN_Y, 0));
            Mat4 m = {{c * cp, sp, -s * cp, 0, -c * sp, cp, s * sp, 0, s, 0, c, 0, h.x, h.y, h.z, 1}};
            r_draw_model(g_mgun, &m);
        }
    }
    for (int k = 0; k < w->nbuilds && g_singer_ok; k++) { /* the singer on his barrel: arms up and swaying */
        const __typeof__(w->builds[0]) *b = &w->builds[k];
        Vec3 d = v3_sub(b->pos, eye);
        if (!b->bought || b->type != BUILD_SINGER || v3_dot(d, d) > 250.0f * 250.0f) continue;
        g_singer.pos = v3_add(b->pos, v3(0, 1.3f, 0));
        g_singer.yaw = b->yaw + 0.35f * sinf((f32)now * 1.3f);
        g_singer.cheer = builds_singing() ? 0.55f + 0.45f * sinf((f32)now * 3.1f) : 0.0f;
        actor_animate(&g_singer, dt);
        actor_draw(&g_singer);
    }
    for (int k = 0; k < 8 && g_ball; k++)
        if (g_cb[k].t > 0) {
            Mat4 m = m4_translate(g_cb[k].p);
            r_draw_model(g_ball, &m);
        }
}
