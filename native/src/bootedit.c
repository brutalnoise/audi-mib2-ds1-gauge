/* Boot-script helpers used by the install/uninstall scripts, so the release does
 * not need to ship any of Audi's files:
 *   -h <file>          print "<size> <crc32>" of a file
 *   -i <in> <out>      write <in> with the ds1gauge start line inserted before
 *                      "sh /etc/boot/startup.sh", then re-read <out> and check that
 *                      removing the line gives back <in> byte for byte
 *   -r <in> <out>      write <in> with the ds1gauge line removed, checked the same way
 *   -c <a> <b>         byte compare
 * Exit 0 = done and verified, 1 = differs/verify failed, 2 = I/O error, 3 = not applicable. */
#ifdef HOST
#include <stdio.h>
#else
typedef struct _FILE FILE;
FILE *fopen(const char *, const char *); int fclose(FILE *); int printf(const char *, ...);
unsigned fread(void *, unsigned, unsigned, FILE *); unsigned fwrite(const void *, unsigned, unsigned, FILE *);
#endif

static const char BLOCK[] =
    "## ds1gauge: starts the DS1 gauge service once /mnt/app is mounted (the uninstall script removes this)\n"
    "( waitfor /mnt/app/ds1gauge/ds1start.sh 180 >/dev/null 2>&1 && sh /mnt/app/ds1gauge/ds1start.sh ) >/dev/null 2>&1 &\n\n";
static const char ANCHOR[] = "sh /etc/boot/startup.sh\n";
#define MAXF 65536
static unsigned char A[MAXF], B[MAXF], C[MAXF];

static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static int load(const char *p, unsigned char *b) {
    FILE *f = fopen(p, "rb"); if (!f) return -1;
    int n = (int)fread(b, 1, MAXF, f); fclose(f);
    return n >= MAXF ? -1 : n;
}
static int save(const char *p, const unsigned char *b, int n) {
    FILE *f = fopen(p, "wb"); if (!f) return -1;
    int w = (int)fwrite(b, 1, (unsigned)n, f); fclose(f);
    return w == n ? 0 : -1;
}
static int findb(const unsigned char *h, int hn, const char *s, int from) {
    int sn = slen(s);
    for (int i = from; i + sn <= hn; i++) {
        int j = 0; while (j < sn && h[i + j] == (unsigned char)s[j]) j++;
        if (j == sn) return i;
    }
    return -1;
}
static int countb(const unsigned char *h, int hn, const char *s) { int c = 0, i = 0; while ((i = findb(h, hn, s, i)) >= 0) { c++; i++; } return c; }
static unsigned crc32(const unsigned char *b, int n) {
    unsigned c = 0xffffffffu;
    for (int i = 0; i < n; i++) { c ^= b[i]; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1))); }
    return ~c;
}
static int same(const unsigned char *x, int xn, const unsigned char *y, int yn) {
    if (xn != yn) return 0; for (int i = 0; i < xn; i++) if (x[i] != y[i]) return 0; return 1;
}
/* remove BLOCK from src into dst; returns new length or -1 if BLOCK is not there exactly once */
static int strip(const unsigned char *s, int n, unsigned char *d) {
    if (countb(s, n, BLOCK) != 1) return -1;
    int p = findb(s, n, BLOCK, 0), bl = slen(BLOCK), o = 0;
    for (int i = 0; i < n; i++) { if (i == p) { i += bl - 1; continue; } d[o++] = s[i]; }
    return o;
}
int bootedit(int argc, char **argv) {
    char m = argv[1][1];
    if (m == 'h' && argc > 2) {
        int n = load(argv[2], A); if (n < 0) { printf("cannot read %s\n", argv[2]); return 2; }
        printf("%d %08x\n", n, crc32(A, n)); return 0;
    }
    if (argc < 4) return 2;
    int n = load(argv[2], A); if (n < 0) { printf("cannot read %s\n", argv[2]); return 2; }
    int o_r = 0;
    if (m == 'c') {
        int k = load(argv[3], B); if (k < 0) { printf("cannot read %s\n", argv[3]); return 2; }
        if (same(A, n, B, k)) { printf("same (%d bytes)\n", n); return 0; }
        printf("different\n"); return 1;
    }
    if (m == 'i') {
        if (findb(A, n, "ds1gauge", 0) >= 0) { printf("already contains ds1gauge\n"); return 3; }
        /* anchor must be present exactly once, at the start of a line */
        if (countb(A, n, ANCHOR) != 1) { printf("start line not found exactly once\n"); return 3; }
        int p = findb(A, n, ANCHOR, 0);
        if (p > 0 && A[p - 1] != '\n') { printf("start line not at line start\n"); return 3; }
        int bl = slen(BLOCK), o = 0;
        if (n + bl >= MAXF) return 2;
        for (int i = 0; i < p; i++) B[o++] = A[i];
        for (int i = 0; i < bl; i++) B[o++] = (unsigned char)BLOCK[i];
        for (int i = p; i < n; i++) B[o++] = A[i];
        if (save(argv[3], B, o)) { printf("cannot write %s\n", argv[3]); return 2; }
    } else if (m == 'r') {
        o_r = strip(A, n, B);
        int o = o_r;
        if (o < 0) { printf("ds1gauge line not found exactly once\n"); return 3; }
        if (findb(B, o, "ds1gauge", 0) >= 0) { printf("other ds1gauge text left - not touching it\n"); return 3; }
        if (save(argv[3], B, o)) { printf("cannot write %s\n", argv[3]); return 2; }
    } else return 2;
    /* verify what is on disk now */
    int k = load(argv[3], C); if (k < 0) { printf("cannot re-read %s\n", argv[3]); return 1; }
    if (m == 'i') { int o = strip(C, k, B); if (o < 0 || !same(B, o, A, n)) { printf("VERIFY FAILED\n"); return 1; } }
    else if (!same(C, k, B, o_r) || findb(C, k, "ds1gauge", 0) >= 0 || n - k != slen(BLOCK)) { printf("VERIFY FAILED\n"); return 1; }
    printf("ok, verified (%d -> %d bytes, crc %08x)\n", n, k, crc32(C, k));
    return 0;
}
#ifdef HOST
int main(int argc, char **argv) { if (argc < 3 || argv[1][0] != '-') return 2; return bootedit(argc, argv); }
#endif
