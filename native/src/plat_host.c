/* Linux host test harness: real sockets, writes frames as PPM. */
#include <stdio.h>
#include <utime.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include "core.h"
int plat_connect(const char *ip, int port) {
    int s = socket(AF_INET, SOCK_STREAM, 0); if (s < 0) return -1;
    struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(port);
    inet_pton(AF_INET, ip, &a.sin_addr);
    if (connect(s, (struct sockaddr *)&a, sizeof a) < 0) { close(s); return -1; }
    fcntl(s, F_SETFL, O_NONBLOCK); return s;
}
int plat_connect_local(const char *ip, int port) { return plat_connect(ip, port); }
int plat_send(int h, const unsigned char *b, int n) { return (int)send(h, b, n, 0); }
int plat_recv(int h, unsigned char *b, int n) {
    int r = (int)recv(h, b, n, 0);
    if (r > 0) return r;
    if (r == 0) return -1;
    return (errno == EAGAIN || errno == EWOULDBLOCK) ? 0 : -1;
}
void plat_close(int h) { close(h); }
long plat_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }
void plat_log(const char *s) { printf("%ld %s\n", plat_ms() % 1000000, s); fflush(stdout); }
void plat_append(const char *l) { FILE *f = fopen("/tmp/ds1_results.txt", "a"); if (f) { fprintf(f, "%s\n", l); fclose(f); } }
unsigned plat_rand(void) { return (unsigned)rand(); }
static void save(const char *path) { FILE *f = fopen(path, "wb"); fprintf(f, "P6\n%d %d\n255\n", FB_W, FB_H); fwrite(fb, 1, sizeof fb, f); fclose(f); }
/* SD card = ./DS1_logs on the PC */
#include <sys/stat.h>
static FILE *sdf;
static char sdPath[160];
void plat_data_append(const char *name, const char *l) { FILE *f = fopen(name, "a"); if (f) { fprintf(f, "%s\n", l); fclose(f); } }
int plat_data_read(const char *name, char *buf, int max) { FILE *f = fopen(name, "r"); if (!f) return -1; int n = (int)fread(buf, 1, max - 1, f); fclose(f); buf[n < 0 ? 0 : n] = 0; return n; }
int plat_logo_read(unsigned char *buf, int max) { FILE *f = fopen("logo.bmp", "rb"); if (!f) return -1; int n = (int)fread(buf, 1, max, f); fclose(f); return n; }
int plat_sd_exists(const char *name) { char p[160]; snprintf(p, sizeof p, "DS1_logs/%s", name); return access(p, 0) == 0; }
int plat_sd_open(const char *name) {
    mkdir("DS1_logs", 0777);
    char p[160]; snprintf(p, sizeof p, "DS1_logs/%s", name);
    sdf = fopen(p, "w"); if (sdf) snprintf(sdPath, sizeof sdPath, "%s", p); return sdf ? 0 : -1;
}
void plat_sd_write(const char *s, int n) { if (sdf) fwrite(s, 1, n, sdf); }
void plat_sd_flush(void) { if (sdf) fflush(sdf); }
void plat_sd_close(void) { if (sdf) fclose(sdf); sdf = 0; }
int plat_sd_rename(const char *name) {
    if (!sdf) return -1;
    char n[160]; snprintf(n, sizeof n, "DS1_logs/%s", name);
    fclose(sdf); int ok = rename(sdPath, n) == 0; if (ok) snprintf(sdPath, sizeof sdPath, "%s", n);
    sdf = fopen(sdPath, "a"); return ok && sdf ? 0 : -1;
}
void plat_sd_stamp(long e) { if (sdPath[0] && e > 0) { struct utimbuf u; u.actime = u.modtime = (time_t)e; utime(sdPath, &u); } }
int plat_clock(int *d) {
    if (getenv("DS1NOCLOCK")) return 0;               /* behave like the MMI (clock not set) */
    time_t t = time(0); struct tm *tm = localtime(&t);
    d[0] = tm->tm_year + 1900; d[1] = tm->tm_mon + 1; d[2] = tm->tm_mday; d[3] = tm->tm_hour; d[4] = tm->tm_min; d[5] = tm->tm_sec;
    return 1;
}

int main(int argc, char **argv) {
    core_init(argv[1]); int secs = atoi(argv[2]);
    core_config(getenv("DS1CFG") ? getenv("DS1CFG") : "mass_kg=2035\ncda=0.70\n");
    render_init();
    long t0 = plat_ms(), next = t0, tr = 0; int frames = 0, snap = 0;
    while (plat_ms() - t0 < secs * 1000L) {
        core_poll();
        static int asked = 0;
        if (!asked && getenv("DS1DTC") && plat_ms() - t0 > 4000) { asked = 1; core_dtc_read(); }
        static int armed = 0, conf = 0;     /* DS1CLEAR: arm at 9 s, confirm at 11 s (what the stalk does on the car) */
        if (getenv("DS1CLEAR") && !armed && plat_ms() - t0 > 9000) { armed = 1; printf("arm -> %d\n", core_dtc_arm()); }
        if (getenv("DS1CLEAR") && !conf && plat_ms() - t0 > 11000) { conf = 1; printf("confirm -> %d\n", core_dtc_confirm()); }
        if (getenv("DS1CLEAR") && plat_ms() - t0 > 10000 && plat_ms() - t0 < 10040) { render_page(3, 30); save("/tmp/armed.ppm"); }
        if (plat_ms() >= next) {
            long a = plat_ms(); render_page(getenv("DS1PAGE") ? atoi(getenv("DS1PAGE")) : 0, 30); tr += plat_ms() - a; frames++; next += 33;
            if (argc > 4 && frames % 30 == 0) { char p[64]; snprintf(p, 64, "%s_%02d.ppm", argv[4], snap++); save(p); }
        }
        usleep(2000);
    }
    core_shutdown(); save(argv[3]);
    printf("frames %d, avg render %.2f ms (host)\n", frames, (double)tr / frames); return 0;
}
