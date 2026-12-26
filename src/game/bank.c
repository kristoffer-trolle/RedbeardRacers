/* 19-12: Rødskæg Bank - the account (see bank.h) */
#include <math.h>
#include <stdio.h>

#include "bank.h"
#include "../platform/platform.h"
#include "lang.h"

#define BANK_MAX 999999

static int g_bank;

int bank_balance(void) { return g_bank; }
void bank_set(int gold) { g_bank = gold < 0 ? 0 : gold > BANK_MAX ? BANK_MAX : gold; }

int bank_near(const World *w, Vec3 p) {
    if (!w->bank_on) return -1;
    for (int k = 0; k < 2; k++) {
        /* 19-12 (the player could not hit the spot): the whole counter and the clerk behind it - a box 10 wide (the counter is 8),
         * from 4.6 in front of the counter to 5.6 behind it (past the clerk on his stool) */
        f32 dx = p.x - w->bank_c[k].x, dz = p.z - w->bank_c[k].z;
        f32 lx = dx * w->bank_ax.x + dz * w->bank_ax.z, lz = -dx * w->bank_ax.z + dz * w->bank_ax.x;
        if (fabsf(lx) < 5.0f && fabsf(lz) < 5.6f && fabsf(p.y - w->bank_c[k].y) < 3.0f) return k;
    }
    return -1;
}

int bank_use(Play *p, int k) {
    Combat *c = p->cmb;
    int n;
    if (k == 0) { /* pay in: all he carries */
        n = c->gold;
        if (n > BANK_MAX - g_bank) n = BANK_MAX - g_bank;
        if (n <= 0) {
            c->msg_t = 2.5f;
            snprintf(c->msg, sizeof c->msg, "[GOLD][X] YOU HAVE NO GOLD WITH YOU");
            return 0;
        }
        c->gold -= n, g_bank += n;
        c->msg_t = 3.0f;
        snprintf(c->msg, sizeof c->msg, T("[GOLD][DOWN][CHEST] %d GOLD IN THE BANK! (NOW %d)"), n, g_bank);
    } else { /* take out: all of it */
        n = g_bank;
        if (n <= 0) {
            c->msg_t = 2.5f;
            snprintf(c->msg, sizeof c->msg, "[CHEST][X] THERE IS NO GOLD IN THE BANK");
            return 0;
        }
        g_bank = 0, c->gold += n;
        c->msg_t = 3.0f;
        snprintf(c->msg, sizeof c->msg, T("[CHEST][UP][GOLD] YOU TOOK OUT %d GOLD!"), n);
    }
    LOG("bank: %s %d gold - carried %d, in the bank %d", k ? "out" : "in", n, c->gold, g_bank);
    return 1;
}
