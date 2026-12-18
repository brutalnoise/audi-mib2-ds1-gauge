/* Small read-only network helpers for the probe scripts (no curl/wget on the MMI):
 *   -g <ip> <port> <path> <outfile>          HTTP GET, saves the raw reply (headers + body)
 *   -w <ip> <secs> <outfile> <cmd> [cmd...]  WebSocket to the DS1 (port 9997): sends each
 *                                            text command 1.5 s apart, records every reply
 *   -n <ip> <port> <secs> [line...]          plain TCP: sends each line (1 s apart), prints
 *                                            everything received to the screen for <secs>
 * Exit 0 = something received. Uses the platform socket functions (non-blocking). */
#include "core.h"
#ifdef HOST
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#else
struct timespec { long tv_sec; long tv_nsec; };
int nanosleep(const struct timespec *, struct timespec *);
int atoi(const char *);
typedef struct _FILE FILE;
FILE *fopen(const char *, const char *); int fclose(FILE *); int printf(const char *, ...);
unsigned fwrite(const void *, unsigned, unsigned, FILE *); int fflush(FILE *);
#endif

static void nap(void) { struct timespec t = {0, 5000000}; nanosleep(&t, 0); }

/* send all bytes, waiting while the TCP connect is still in progress */
static int send_all(int s, const unsigned char *b, int n, long deadline) {
    int o = 0;
    while (o < n) {
        int r = plat_send(s, b + o, n - o);
        if (r > 0) o += r; else { if (plat_ms() > deadline) return -1; nap(); }
    }
    return 0;
}

static int http_get(char **a) {
    const char *ip = a[0], *path = a[2], *out = a[3]; int port = atoi(a[1]);
    int s = plat_connect(ip, port);
    if (s < 0) { printf("connect failed\n"); return 2; }
    char req[512] = "GET "; u_app(req, 512, path); u_app(req, 512, " HTTP/1.0\r\nHost: "); u_app(req, 512, ip);
    u_app(req, 512, "\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n");
    long dl = plat_ms() + 8000;
    if (send_all(s, (const unsigned char *)req, u_len(req), dl)) { printf("no connection\n"); plat_close(s); return 2; }
    FILE *f = fopen(out, "wb"); if (!f) { plat_close(s); return 2; }
    static unsigned char buf[8192]; long total = 0, last = plat_ms();
    dl = plat_ms() + 20000;
    for (;;) {
        int r = plat_recv(s, buf, sizeof buf);
        if (r > 0) { fwrite(buf, 1, (unsigned)r, f); total += r; last = plat_ms(); }
        else if (r < 0) break;                               /* server closed: done */
        else { if (plat_ms() > dl || plat_ms() - last > 5000) break; nap(); }
    }
    fclose(f); plat_close(s);
    printf("http %s%s: %ld bytes\n", ip, path, total);
    return total > 0 ? 0 : 1;
}

/* masked client text frame */
static int ws_text(int s, const char *t, long dl) {
    unsigned char f[300]; int n = u_len(t); if (n > 250) n = 250;
    unsigned m = plat_rand();
    f[0] = 0x81; f[1] = 0x80 | (unsigned char)n;
    for (int i = 0; i < 4; i++) f[2 + i] = (unsigned char)(m >> (8 * i));
    for (int i = 0; i < n; i++) f[6 + i] = (unsigned char)t[i] ^ f[2 + (i & 3)];
    return send_all(s, f, 6 + n, dl);
}

static int ws_cmds(int argc, char **a) {
    const char *ip = a[0], *out = a[2]; int secs = atoi(a[1]);
    int s = plat_connect(ip, 9997);
    if (s < 0) { printf("connect failed\n"); return 2; }
    char req[300] = "GET / HTTP/1.1\r\nHost: "; u_app(req, 300, ip);
    u_app(req, 300, ":9997\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                    "Sec-WebSocket-Key: ZHMxZ2F1Z2UtcHJvYmUtMQ==\r\nSec-WebSocket-Version: 13\r\n\r\n");
    long dl = plat_ms() + 8000;
    if (send_all(s, (const unsigned char *)req, u_len(req), dl)) { printf("no connection\n"); plat_close(s); return 2; }
    FILE *f = fopen(out, "wb"); if (!f) { plat_close(s); return 2; }
    static unsigned char rx[65536]; int rn = 0, hs = 0, frames = 0, next = 3;
    long t0 = plat_ms(), tCmd = t0 + 1000;
    while (plat_ms() - t0 < secs * 1000L) {
        if (hs && next < argc && plat_ms() >= tCmd) {         /* next command */
            ws_text(s, a[next], plat_ms() + 3000);
            char l[300] = "\n>>> "; u_app(l, 300, a[next]); u_app(l, 300, "\n"); fwrite(l, 1, u_len(l), f);
            next++; tCmd = plat_ms() + 1500;
        }
        int r = plat_recv(s, rx + rn, (int)sizeof rx - rn);
        if (r < 0) { fwrite("\n[closed by DS1]\n", 1, 17, f); break; }
        if (r == 0) { nap(); continue; }
        rn += r;
        if (!hs) {                                            /* skip the HTTP 101 reply */
            for (int i = 3; i < rn; i++) if (rx[i-3] == '\r' && rx[i-2] == '\n' && rx[i-1] == '\r' && rx[i] == '\n') {
                hs = 1; fwrite(rx, 1, (unsigned)(i + 1), f);
                for (int k = i + 1; k < rn; k++) rx[k - i - 1] = rx[k];
                rn -= i + 1; tCmd = plat_ms() + 1000; break;
            }
            if (!hs) continue;
        }
        for (;;) {                                            /* parse server frames */
            if (rn < 2) break;
            int op = rx[0] & 15, h = 2; long len = rx[1] & 127;
            if (len == 126) { if (rn < 4) break; len = (rx[2] << 8) | rx[3]; h = 4; }
            else if (len == 127) { if (rn < 10) break; len = 0; for (int i = 6; i < 10; i++) len = (len << 8) | rx[i]; h = 10; }
            if (len > (long)sizeof rx - 16) { fwrite("\n[frame too big]\n", 1, 17, f); rn = 0; break; }
            if (rn < h + len) break;
            frames++;
            if (op == 1) { fwrite("\n<<< ", 1, 5, f); fwrite(rx + h, 1, (unsigned)len, f); }
            else if (op == 2) { if (frames % 200 == 1) { char l[64] = "\n<<< [binary frame "; u_appi(l, 64, (int)len); u_app(l, 64, " bytes]"); fwrite(l, 1, u_len(l), f); } }
            else if (op == 9) { unsigned char p[2] = {0x8a, 0x80}; unsigned char m[4] = {0,0,0,0}; plat_send(s, p, 2); plat_send(s, m, 4); }
            else if (op == 8) { fwrite("\n[close frame]\n", 1, 15, f); }
            fflush(f);
            for (int k = h + len; k < rn; k++) rx[k - h - len] = rx[k];
            rn -= h + len;
        }
    }
    ws_text(s, "ds2stop", plat_ms() + 1000);
    fclose(f); plat_close(s);
    printf("ws %s: %d frames\n", ip, frames);
    return frames > 0 ? 0 : 1;
}

/* plain line-based TCP client, output to stdout */
static int tcp_lines(int argc, char **a) {
    const char *ip = a[0]; int port = atoi(a[1]), secs = atoi(a[2]);
    int s = plat_connect(ip, port);
    if (s < 0) { printf("connect failed\n"); return 2; }
    static unsigned char buf[4096]; long t0 = plat_ms(), tNext = t0 + 500, got = 0; int next = 3, connected = 0;
    while (plat_ms() - t0 < secs * 1000L) {
        if (next < argc && plat_ms() >= tNext) {
            char l[300]; u_cpy(l, a[next], 290); u_app(l, 300, "\n");
            if (send_all(s, (const unsigned char *)l, u_len(l), plat_ms() + 5000)) { printf("[no connection on port %s]\n", a[1]); plat_close(s); return 2; }
            connected = 1; printf(">>> %s\n", a[next]); next++; tNext = plat_ms() + 1000;
        }
        int r = plat_recv(s, buf, sizeof buf - 1);
        if (r < 0) { printf("\n[closed by the other side]\n"); break; }
        if (r == 0) { nap(); continue; }
        connected = 1; buf[r] = 0; printf("%s", (char *)buf); got += r;
    }
    plat_close(s);
    printf("\n[%ld bytes received%s]\n", got, connected ? "" : ", never connected");
    return got > 0 ? 0 : 1;
}

int nettools(int argc, char **argv) {
    if (argv[1][1] == 'n' && argc >= 5) return tcp_lines(argc - 2, argv + 2);
    if (argv[1][1] == 'g' && argc >= 6) return http_get(argv + 2);
    if (argv[1][1] == 'w' && argc >= 6) return ws_cmds(argc - 2, argv + 2);
    return 2;
}
