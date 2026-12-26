/* A small HTTPS client for the game's update (update.c): GET with redirects, TLS 1.2 (BearSSL, src/vendor/bearssl), every wait with a
 * time limit. The server's certificate is NOT checked: the consoles have no certificate store and their clocks are often wrong. What is
 * fetched is safe because the update list is signed and holds every file's SHA-256 (update.c). Nothing is sent but the GET. */
#ifndef BRW_HTTPS_H
#define BRW_HTTPS_H
#include "../core/base.h"

typedef struct {
    double give_up;       /* plat_time() when the whole request must be over (0: no limit) */
    double idle;          /* seconds without any byte before it gives up */
    u32 from;             /* start at this byte (a broken download goes on) */
    volatile int *cancel; /* set by another thread: stop */
    int (*sink)(void *ctx, const u8 *d, u32 n); /* the body's bytes; 0 = stop */
    void *ctx;
    char err[96];
} HttpReq;

int net_up(double secs, volatile int *cancel); /* the console's network; 0 = no network */
void net_down(void);
int http_get(const char *url, HttpReq *q); /* the HTTP status (200, 206 ...) with the whole body delivered; <= 0: failed (q->err) */
void net_nap(int ms);
int net_thread(void (*fn)(void)); /* runs fn on a thread of its own; 0 = could not */
void net_thread_end(void);        /* reclaims the thread once fn has returned */
#endif
