/* Linux host test harness: real sockets, writes frames as PPM. */
#include <stdio.h>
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
int main(int argc, char **argv) {
    core_init(argv[1]); int secs = atoi(argv[2]);
    core_config(getenv("DS1CFG") ? getenv("DS1CFG") : "mass_kg=2035\ncda=0.70\n");
    render_init();
    long t0 = plat_ms(), next = t0, tr = 0; int frames = 0, snap = 0;
    while (plat_ms() - t0 < secs * 1000L) {
        core_poll();
        if (plat_ms() >= next) {
            long a = plat_ms(); render_frame(30); tr += plat_ms() - a; frames++; next += 33;
            if (argc > 4 && frames % 30 == 0) { char p[64]; snprintf(p, 64, "%s_%02d.ppm", argv[4], snap++); save(p); }
        }
        usleep(2000);
    }
    core_shutdown(); save(argv[3]);
    printf("frames %d, avg render %.2f ms (host)\n", frames, (double)tr / frames); return 0;
}
