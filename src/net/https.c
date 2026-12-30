#include "https.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/platform.h"
#include "bearssl.h"

/* ---------------------------------------------------------------- the platforms' sockets and threads */
#if defined(GEKKO)
#include <network.h>
#include <ogc/lwp.h>
#include <ogc/lwp_watchdog.h>
#include <unistd.h>
typedef s32 Sock;
#define BAD_SOCK (-1)
static lwp_t g_th = LWP_THREAD_NULL;
static void (*g_fn)(void);
static void *th_main(void *a) { (void)a; g_fn(); return NULL; }
void net_nap(int ms) { usleep((useconds_t)ms * 1000); }
int net_thread(void (*fn)(void)) {
    g_fn = fn;
    return LWP_CreateThread(&g_th, th_main, NULL, NULL, 48 * 1024, 60) >= 0; /* (just below the main thread, 64) */
}
void net_thread_end(void) {
    if (g_th != LWP_THREAD_NULL) LWP_JoinThread(g_th, NULL);
    g_th = LWP_THREAD_NULL;
}
static volatile s32 g_net_res;
static s32 net_cb(s32 res, void *u) { (void)u; g_net_res = res; return 0; }
int net_up(double secs, volatile int *cancel) { /* (the Wi-Fi is off until a program asks: a few seconds) */
    double end = plat_time() + secs;
    static int asked;
    if (!asked) {
        g_net_res = 1;
        if (net_init_async(net_cb, NULL) < 0) return 0;
        asked = 1;
    }
    while (g_net_res > 0 && plat_time() < end && !*cancel) net_nap(20);
    return g_net_res == 0;
}
void net_down(void) {} /* (left up: closing it while a start is still running hangs the Wii's network) */
static void sock_close(Sock s) { net_close(s); }
static int sock_recv(Sock s, void *d, int n) { /* > 0 bytes, 0 = closed, -1 = nothing yet, -2 = failed */
    s32 r = net_recv(s, d, n, 0);
    return r >= 0 ? r : r == -EAGAIN || r == -EWOULDBLOCK || r == -EINTR ? -1 : -2;
}
static int sock_send(Sock s, const void *d, int n) {
    s32 r = net_send(s, d, n, 0);
    return r >= 0 ? r : r == -EAGAIN || r == -EWOULDBLOCK || r == -EINTR || r == -ENOBUFS ? -1 : -2;
}
static Sock sock_open(const char *host, int port, HttpReq *q, double end) {
    struct hostent *h = net_gethostbyname(host);
    if (!h || !h->h_addr_list || !h->h_addr_list[0]) return BAD_SOCK;
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET, a.sin_len = sizeof a, a.sin_port = htons((u16)port);
    memcpy(&a.sin_addr, h->h_addr_list[0], 4);
    Sock s = net_socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
    if (s < 0) return BAD_SOCK;
    u32 on = 1;
    net_ioctl(s, FIONBIO, &on);
    while (!*q->cancel && plat_time() < end) { /* (its select is not to be trusted: ask again until it is connected) */
        s32 r = net_connect(s, (struct sockaddr *)&a, sizeof a);
        if (r >= 0 || r == -EISCONN) return s;
        if (r != -EINPROGRESS && r != -EALREADY && r != -EAGAIN) break;
        net_nap(10);
    }
    net_close(s);
    return BAD_SOCK;
}
static u32 noise(void) { return (u32)gettime(); }
#else
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET Sock;
#define BAD_SOCK INVALID_SOCKET
#define sock_close closesocket
#define SOCK_WAIT (WSAGetLastError() == WSAEWOULDBLOCK)
static HANDLE g_th;
static void (*g_fn)(void);
static DWORD WINAPI th_main(void *a) { (void)a; g_fn(); return 0; }
void net_nap(int ms) { Sleep((DWORD)ms); }
int net_thread(void (*fn)(void)) {
    g_fn = fn;
    return (g_th = CreateThread(NULL, 0, th_main, NULL, 0, NULL)) != NULL;
}
void net_thread_end(void) {
    if (g_th) WaitForSingleObject(g_th, INFINITE), CloseHandle(g_th);
    g_th = NULL;
}
int net_up(double secs, volatile int *cancel) {
    (void)secs, (void)cancel;
    WSADATA w;
    return WSAStartup(0x0202, &w) == 0;
}
void net_down(void) { WSACleanup(); }
static void sock_nonblock(Sock s) { u_long on = 1; ioctlsocket(s, FIONBIO, &on); }
#else
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int Sock;
#define BAD_SOCK (-1)
#define sock_close close
#define SOCK_WAIT (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
void net_nap(int ms) { usleep((useconds_t)ms * 1000); }
static void sock_nonblock(Sock s) { fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK); }
#if defined(__3DS__)
#include <3ds.h>
#include <arpa/inet.h>
#include <malloc.h>
#define SOC_SIZE 0x80000
static u32 *g_soc;
static Thread g_th;
static void (*g_fn)(void);
static void th_main(void *a) { (void)a; g_fn(); }
int net_thread(void (*fn)(void)) {
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    g_fn = fn;
    return (g_th = threadCreate(th_main, NULL, 48 * 1024, prio + 1, -2, false)) != NULL;
}
void net_thread_end(void) {
    if (g_th) threadJoin(g_th, U64_MAX), threadFree(g_th);
    g_th = NULL;
}
int net_up(double secs, volatile int *cancel) {
    double end = plat_time() + MIN(secs, 6.0);
    u32 wifi = 0;
    if (R_FAILED(acInit())) return 0;
    Result r;
    for (;;) { /* (it may still be joining the access point when the game starts; switched off - state 7 - is known at once) */
        r = ACU_GetWifiStatus(&wifi);
        if ((R_SUCCEEDED(r) && wifi) || OS_SharedConfig->network_state == 7 || plat_time() > end || *cancel || plat_getenv("BRW_UPDATE_URL")) break;
        net_nap(100);
    }
    LOG("update: Wi-Fi %u, state %u, strength %u", (unsigned)wifi, (unsigned)OS_SharedConfig->network_state, (unsigned)osGetWifiStrength());
    acExit();
    if (!plat_getenv("BRW_UPDATE_URL") && (R_FAILED(r) || !wifi)) return 0; /* (the Wi-Fi is off or not in reach: known at once) */
    g_soc = memalign(0x1000, SOC_SIZE);
    if (!g_soc || R_FAILED(socInit(g_soc, SOC_SIZE))) {
        free(g_soc);
        g_soc = NULL;
        return 0;
    }
    return 1;
}
void net_down(void) {
    if (!g_soc) return;
    socExit();
    free(g_soc);
    g_soc = NULL;
}
#else
#include <pthread.h>
static pthread_t g_th;
static int g_th_on;
static void (*g_fn)(void);
static void *th_main(void *a) { (void)a; g_fn(); return NULL; }
int net_thread(void (*fn)(void)) {
    g_fn = fn;
    return g_th_on = pthread_create(&g_th, NULL, th_main, NULL) == 0;
}
void net_thread_end(void) {
    if (g_th_on) pthread_join(g_th, NULL);
    g_th_on = 0;
}
int net_up(double secs, volatile int *cancel) { (void)secs, (void)cancel; return 1; }
void net_down(void) {}
#endif
#endif
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
static int sock_recv(Sock s, void *d, int n) {
    int r = (int)recv(s, d, (size_t)n, 0);
    return r >= 0 ? r : SOCK_WAIT ? -1 : -2;
}
static int sock_send(Sock s, const void *d, int n) {
    int r = (int)send(s, d, (size_t)n, MSG_NOSIGNAL);
    return r >= 0 ? r : SOCK_WAIT ? -1 : -2;
}
#if defined(__3DS__)
/* the real console: a connect that waits (we have a thread of our own) and only then the socket set not to; asking a non-blocking one with
 * select and SO_ERROR failed there at once, and so may the first name look-up just after the start: tried again until time is up */
static Sock sock_open(const char *host, int port, HttpReq *q, double end) {
    for (int k = 0; !*q->cancel && (k == 0 || plat_time() < end); k++) {
        if (k) net_nap(300);
        struct hostent *h = gethostbyname(host);
        if (!h || !h->h_addr_list || !h->h_addr_list[0]) {
            if (k < 4) LOG("net: %s: no address (h_errno %d)", host, h_errno);
            continue;
        }
        struct in_addr list[4];
        int n = 0;
        while (n < 4 && h->h_addr_list[n]) memcpy(&list[n], h->h_addr_list[n], 4), n++;
        for (int i = 0; i < n && !*q->cancel; i++) {
            struct sockaddr_in a;
            memset(&a, 0, sizeof a);
            a.sin_family = AF_INET, a.sin_port = htons((u16)port), a.sin_addr = list[i];
            Sock s = socket(AF_INET, SOCK_STREAM, 0);
            if (s < 0) {
                if (k < 4) LOG("net: no socket (errno %d)", errno);
                break;
            }
            if (connect(s, (struct sockaddr *)&a, sizeof a) == 0 || errno == EISCONN) {
                sock_nonblock(s);
                return s;
            }
            if (k < 4) LOG("net: %s, address %d of %d: errno %d", host, i + 1, n, errno);
            sock_close(s);
        }
    }
    return BAD_SOCK;
}
#else
static Sock sock_open(const char *host, int port, HttpReq *q, double end) {
    struct addrinfo hint, *list = NULL;
    char ps[12];
    memset(&hint, 0, sizeof hint);
    hint.ai_family = AF_INET, hint.ai_socktype = SOCK_STREAM;
    snprintf(ps, sizeof ps, "%d", port);
    if (getaddrinfo(host, ps, &hint, &list) || !list) return BAD_SOCK;
    Sock got = BAD_SOCK;
    for (struct addrinfo *p = list; p && got == BAD_SOCK && !*q->cancel && plat_time() < end; p = p->ai_next) {
        Sock s = socket(AF_INET, SOCK_STREAM, 0);
        if (s == BAD_SOCK) break;
        sock_nonblock(s);
        if (connect(s, p->ai_addr, (int)p->ai_addrlen) == 0) { got = s; break; }
        double stop = MIN(end, plat_time() + 4.0); /* (then the next address) */
        while (!*q->cancel && plat_time() < stop) {
            fd_set w, x;
            struct timeval tv = {0, 50000};
            FD_ZERO(&w);
            FD_ZERO(&x);
            FD_SET(s, &w);
            FD_SET(s, &x);
            int r = select((int)s + 1, NULL, &w, &x, &tv);
            if (r == 0) continue;
            int e = 0;
            socklen_t el = sizeof e;
            if (r > 0 && FD_ISSET(s, &w) && getsockopt(s, SOL_SOCKET, SO_ERROR, (char *)&e, &el) == 0 && e == 0) got = s;
            break;
        }
        if (got == BAD_SOCK) sock_close(s);
    }
    freeaddrinfo(list);
    return got;
}
#endif
static u32 noise(void) {
    double t = plat_time();
    u32 h[2];
    memcpy(h, &t, 8);
#if defined(__3DS__)
    return (u32)svcGetSystemTick() ^ h[0];
#else
    return h[0] ^ h[1] * 2654435761u;
#endif
}
#endif

/* ---------------------------------------------------------------- one connection */
/* the certificate: only its public key is read (see https.h for why nothing is checked) */
typedef struct {
    const br_x509_class *vtable;
    br_x509_decoder_context dec;
    int nth;
} AnyCert;
static void ac_start_chain(const br_x509_class **c, const char *name) { (void)name; ((AnyCert *)(void *)c)->nth = 0; }
static void ac_start_cert(const br_x509_class **c, uint32_t len) {
    AnyCert *a = (AnyCert *)(void *)c;
    (void)len;
    if (a->nth == 0) br_x509_decoder_init(&a->dec, NULL, NULL);
}
static void ac_append(const br_x509_class **c, const unsigned char *b, size_t n) {
    AnyCert *a = (AnyCert *)(void *)c;
    if (a->nth == 0) br_x509_decoder_push(&a->dec, b, n);
}
static void ac_end_cert(const br_x509_class **c) { ((AnyCert *)(void *)c)->nth++; }
static unsigned ac_end_chain(const br_x509_class **c) {
    AnyCert *a = (AnyCert *)(void *)c;
    return a->nth > 0 && br_x509_decoder_get_pkey(&a->dec) ? 0 : BR_ERR_X509_BAD_SERVER_NAME;
}
static const br_x509_pkey *ac_pkey(const br_x509_class *const *c, unsigned *usages) {
    if (usages) *usages = BR_KEYTYPE_KEYX | BR_KEYTYPE_SIGN;
    return br_x509_decoder_get_pkey(&((AnyCert *)(void *)c)->dec);
}
static const br_x509_class k_anycert = {sizeof(AnyCert), ac_start_chain, ac_start_cert, ac_append, ac_end_cert, ac_end_chain, ac_pkey};

typedef struct {
    Sock s;
    int tls;
    br_ssl_client_context cc;
    AnyCert cert;
    u8 iobuf[BR_SSL_BUFSIZE_INPUT + 1024]; /* (a whole TLS record in; what goes out is small) */
    HttpReq *q;
    double last;
} Conn;

static int waited(Conn *c) { /* nothing moved: a short nap; 0 = time is up / stopped */
    double now = plat_time();
    if (*c->q->cancel) return snprintf(c->q->err, sizeof c->q->err, "stopped"), 0;
    if (now - c->last > c->q->idle || (c->q->give_up > 0 && now > c->q->give_up)) return snprintf(c->q->err, sizeof c->q->err, "no answer in time"), 0;
    net_nap(4);
    return 1;
}
/* runs the TLS engine until `want` (BR_SSL_SENDAPP / RECVAPP) is possible: 1; 0 = closed or failed */
static int tls_run(Conn *c, unsigned want) {
    br_ssl_engine_context *e = &c->cc.eng;
    for (;;) {
        unsigned st = br_ssl_engine_current_state(e);
        if (st & BR_SSL_CLOSED) {
            int err = br_ssl_engine_last_error(e);
            if (err) snprintf(c->q->err, sizeof c->q->err, "TLS error %d", err);
            return 0;
        }
        size_t n;
        if (st & BR_SSL_SENDREC) {
            u8 *b = br_ssl_engine_sendrec_buf(e, &n);
            int k = sock_send(c->s, b, (int)MIN(n, (size_t)8192));
            if (k > 0) { br_ssl_engine_sendrec_ack(e, (size_t)k), c->last = plat_time(); continue; }
            if (k == -2) return snprintf(c->q->err, sizeof c->q->err, "the connection broke (send)"), 0;
            if (!waited(c)) return 0;
            continue;
        }
        if (st & want) return 1;
        if (st & BR_SSL_RECVREC) {
            u8 *b = br_ssl_engine_recvrec_buf(e, &n);
            int k = sock_recv(c->s, b, (int)MIN(n, (size_t)8192));
            if (k > 0) { br_ssl_engine_recvrec_ack(e, (size_t)k), c->last = plat_time(); continue; }
            if (k == 0 || k == -2) return snprintf(c->q->err, sizeof c->q->err, "the connection broke"), 0;
            if (!waited(c)) return 0;
            continue;
        }
        return snprintf(c->q->err, sizeof c->q->err, "TLS state %u", st), 0;
    }
}
static int conn_send(Conn *c, const char *d, int n) {
    while (n > 0) {
        int k;
        if (c->tls) {
            size_t room;
            if (!tls_run(c, BR_SSL_SENDAPP)) return 0;
            u8 *b = br_ssl_engine_sendapp_buf(&c->cc.eng, &room);
            k = (int)MIN((size_t)n, room);
            memcpy(b, d, (size_t)k);
            br_ssl_engine_sendapp_ack(&c->cc.eng, (size_t)k);
        } else if ((k = sock_send(c->s, d, n)) < 0) {
            if (k == -2 || !waited(c)) return 0;
            continue;
        }
        d += k, n -= k;
    }
    if (c->tls) br_ssl_engine_flush(&c->cc.eng, 0);
    return 1;
}
/* some bytes into d; 0 = the end or an error */
static int conn_recv(Conn *c, u8 *d, int n) {
    if (c->tls) {
        size_t have;
        if (!tls_run(c, BR_SSL_RECVAPP)) return 0;
        u8 *b = br_ssl_engine_recvapp_buf(&c->cc.eng, &have);
        int k = (int)MIN((size_t)n, have);
        memcpy(d, b, (size_t)k);
        br_ssl_engine_recvapp_ack(&c->cc.eng, (size_t)k);
        return k;
    }
    for (;;) {
        int k = sock_recv(c->s, d, n);
        if (k > 0) c->last = plat_time();
        if (k >= 0) return k;
        if (k == -2 || !waited(c)) return 0;
    }
}
static void tls_start(Conn *c, const char *host) {
    static const uint16_t suites[] = {BR_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256, BR_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256,
                                      BR_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256, BR_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256};
    br_ssl_engine_context *e = &c->cc.eng;
    br_ssl_client_zero(&c->cc);
    br_ssl_engine_set_versions(e, BR_TLS12, BR_TLS12);
    br_ssl_engine_set_suites(e, suites, ARRAY_LEN(suites));
    br_ssl_engine_set_default_rsavrfy(e);
    br_ssl_engine_set_default_ecdsa(e);
    br_ssl_engine_set_hash(e, br_sha256_ID, &br_sha256_vtable);
    br_ssl_engine_set_hash(e, br_sha384_ID, &br_sha384_vtable);
    br_ssl_engine_set_hash(e, br_sha512_ID, &br_sha512_vtable);
    br_ssl_engine_set_prf_sha256(e, &br_tls12_sha256_prf);
    br_ssl_engine_set_default_aes_gcm(e);
    br_ssl_engine_set_default_chapol(e);
    c->cert.vtable = &k_anycert;
    br_ssl_engine_set_x509(e, &c->cert.vtable);
    br_ssl_engine_set_buffers_bidi(e, c->iobuf, BR_SSL_BUFSIZE_INPUT, c->iobuf + BR_SSL_BUFSIZE_INPUT, sizeof c->iobuf - BR_SSL_BUFSIZE_INPUT);
    u32 seed[16];
    for (int i = 0; i < 16; i++) {
        seed[i] = noise() ^ (u32)(uintptr_t)&seed[i];
        if ((i & 3) == 3) net_nap(1); /* (nothing secret is sent: the clock's jitter is random enough) */
    }
    br_ssl_engine_inject_entropy(e, seed, sizeof seed);
    br_ssl_client_reset(&c->cc, host, 0);
}

/* ---------------------------------------------------------------- GET */
static int parse_url(const char *u, int *tls, char *host, size_t hn, int *port, const char **path) {
    *tls = !strncmp(u, "https://", 8);
    if (!*tls && strncmp(u, "http://", 7)) return 0;
    u += *tls ? 8 : 7;
    size_t n = strcspn(u, "/:");
    if (!n || n >= hn) return 0;
    memcpy(host, u, n), host[n] = 0;
    *port = u[n] == ':' ? atoi(u + n + 1) : *tls ? 443 : 80;
    *path = strchr(u, '/');
    return *path != NULL;
}
static int ieq(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) if ((a[i] | 32) != (b[i] | 32)) return 0;
    return 1;
}
#define HDR_MAX 8192
#define URL_MAX 2048
typedef struct { Conn c; char url[URL_MAX], req[URL_MAX + 300]; u8 buf[HDR_MAX + 1]; } Get;

/* one request; a redirect: its address in g->url and 1 in *again */
static int get_once(Get *g, HttpReq *q, int *again) {
    char host[128];
    const char *path;
    int port;
    Conn *c = &g->c;
    *again = 0;
    if (!parse_url(g->url, &c->tls, host, sizeof host, &port, &path)) return snprintf(q->err, sizeof q->err, "bad address"), 0;
    c->q = q;
    double t = plat_time(), end = t + q->idle;
    if (q->give_up > 0) end = MIN(end, q->give_up);
    c->s = sock_open(host, port, q, end);
    if (c->s == BAD_SOCK) return snprintf(q->err, sizeof q->err, "no connection to %.60s", host), 0;
    c->last = plat_time();
    if (c->tls) tls_start(c, host);
    char ps[12] = "";
    if (port != (c->tls ? 443 : 80)) snprintf(ps, sizeof ps, ":%d", port);
    int n = snprintf(g->req, sizeof g->req, "GET %s HTTP/1.1\r\nHost: %s%s\r\nUser-Agent: brw-update\r\nAccept: */*\r\nConnection: close\r\n", path, host, ps);
    if (q->from) n += snprintf(g->req + n, sizeof g->req - (size_t)n, "Range: bytes=%u-\r\n", (unsigned)q->from);
    n += snprintf(g->req + n, sizeof g->req - (size_t)n, "\r\n");
    int status = 0, have = 0;
    char *body = NULL;
    if (n < (int)sizeof g->req && conn_send(c, g->req, n)) {
        while (have < HDR_MAX && !body) {
            int k = conn_recv(c, g->buf + have, HDR_MAX - have);
            if (k <= 0) break;
            have += k;
            g->buf[have] = 0;
            body = strstr((char *)g->buf, "\r\n\r\n");
        }
        if (body && !strncmp((char *)g->buf, "HTTP/1.", 7)) status = atoi((char *)g->buf + 9);
        else if (!q->err[0]) snprintf(q->err, sizeof q->err, "no HTTP answer");
    }
    if (status) {
        s64 len = -1;
        int chunked = 0;
        const char *loc = NULL;
        *body = 0, body += 4;
        for (char *l = strstr((char *)g->buf, "\r\n"); l; l = strstr(l, "\r\n")) {
            l += 2;
            if (ieq(l, "content-length:", 15)) len = atoll(l + 15);
            else if (ieq(l, "transfer-encoding:", 18)) chunked = strstr(l, "chunked") != NULL;
            else if (ieq(l, "location:", 9)) loc = l + 9;
        }
        if (status >= 300 && status < 400 && loc) {
            while (*loc == ' ') loc++;
            size_t ln = strcspn(loc, "\r\n");
            if (ln < sizeof g->url && !strncmp(loc, "http", 4)) memmove(g->url, loc, ln), g->url[ln] = 0, *again = 1;
            else snprintf(q->err, sizeof q->err, "bad redirect"), status = 0;
        } else if (status == 200 || status == 206) {
            if (chunked || (q->from && status != 206)) snprintf(q->err, sizeof q->err, "an answer of a kind not used here"), status = 0;
            s64 got = have - (body - (char *)g->buf);
            int ok = status != 0;
            if (ok && got > 0) ok = q->sink(q->ctx, (u8 *)body, (u32)got);
            while (ok && (len < 0 || got < len)) {
                int k = conn_recv(c, g->buf, HDR_MAX);
                if (k <= 0) { ok = len < 0; break; }
                got += k;
                ok = q->sink(q->ctx, g->buf, (u32)k);
            }
            if (!ok) {
                if (!q->err[0]) snprintf(q->err, sizeof q->err, "the download broke off");
                status = 0;
            }
        } else {
            snprintf(q->err, sizeof q->err, "HTTP %d", status);
            status = -status;
        }
    }
    sock_close(c->s);
    LOG("net: %.60s: %d in %.2f s %s", host, status, plat_time() - t, status > 0 ? "" : q->err);
    return status;
}
int http_get(const char *url, HttpReq *q) {
    Get *g = malloc(sizeof *g);
    int r = 0, again = 1;
    q->err[0] = 0;
    if (!g) return 0;
    snprintf(g->url, sizeof g->url, "%s", url);
    for (int hop = 0; hop < 6 && again; hop++) r = get_once(g, q, &again);
    free(g);
    return again ? 0 : r;
}
