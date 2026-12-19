/* QNX 6.5 (MIB2 High) platform layer: BSD sockets from libsocket, EGL/GLES2
 * window on Audi's display layer "-2" (setup copied from loadandshowimage),
 * gauge frame uploaded as a texture every frame. Built with clang + lld. */
#include "core.h"

/* ---- libc / libsocket declarations (QNX values) ---- */
typedef struct _FILE FILE;
FILE *fopen(const char *, const char *); int fprintf(FILE *, const char *, ...);
int fclose(FILE *); int fflush(FILE *); int atoi(const char *);
unsigned fread(void *, unsigned, unsigned, FILE *);
struct timespec { long tv_sec; long tv_nsec; };
int clock_gettime(int, struct timespec *);
int nanosleep(const struct timespec *, struct timespec *);
int close(int); int ioctl(int, int, ...);
int access(const char *, int);
int system(const char *); int unlink(const char *); int rename(const char *, const char *);
int printf(const char *, ...);
void (*signal(int, void (*)(int)))(int);
int socket(int, int, int);
int connect(int, const void *, int);
int send(int, const void *, int, int);
int recv(int, void *, int, int);
struct sockaddr_in_bsd { unsigned char len, family; unsigned short port; unsigned int addr; char zero[8]; };
#define FIONBIO 0x8004667e
#define SIGPIPE 13

/* ---- EGL / KD / GLES2 ---- */
typedef void *EGLDisplay, *EGLConfig, *EGLSurface, *EGLContext, *EGLNativeWindowType;
typedef int EGLint; typedef unsigned int EGLBoolean;
EGLDisplay eglGetDisplay(void *); EGLBoolean eglInitialize(EGLDisplay, EGLint *, EGLint *);
EGLBoolean eglChooseConfig(EGLDisplay, const EGLint *, EGLConfig *, EGLint, EGLint *);
EGLSurface eglCreateWindowSurface(EGLDisplay, EGLConfig, EGLNativeWindowType, const EGLint *);
EGLContext eglCreateContext(EGLDisplay, EGLConfig, EGLContext, const EGLint *);
EGLBoolean eglMakeCurrent(EGLDisplay, EGLSurface, EGLSurface, EGLContext);
EGLBoolean eglSwapBuffers(EGLDisplay, EGLSurface); EGLint eglGetError(void);
EGLBoolean eglDestroySurface(EGLDisplay, EGLSurface); EGLBoolean eglDestroyContext(EGLDisplay, EGLContext);
EGLBoolean eglTerminate(EGLDisplay);
typedef void KDWindow;
int kdInitializeNV(void);
KDWindow *kdCreateWindow(EGLDisplay, EGLConfig, void *);
int kdSetWindowPropertycv(KDWindow *, int, const char *);
int kdSetWindowPropertyiv(KDWindow *, int, const int *);
int kdRealizeWindow(KDWindow *, EGLNativeWindowType *);
int kdDestroyWindow(KDWindow *);
void kdTerminateNV(void);
void _exit(int);
typedef unsigned int GLuint; typedef int GLint; typedef unsigned int GLenum; typedef int GLsizei;
void glViewport(int, int, int, int); void glClearColor(float, float, float, float); void glClear(unsigned);
GLuint glCreateShader(GLenum); void glShaderSource(GLuint, GLsizei, const char *const *, const GLint *);
void glCompileShader(GLuint); void glGetShaderiv(GLuint, GLenum, GLint *);
void glGetShaderInfoLog(GLuint, GLsizei, GLsizei *, char *);
GLuint glCreateProgram(void); void glAttachShader(GLuint, GLuint);
void glBindAttribLocation(GLuint, GLuint, const char *); void glLinkProgram(GLuint);
void glGetProgramiv(GLuint, GLenum, GLint *); void glUseProgram(GLuint);
GLint glGetUniformLocation(GLuint, const char *); void glUniform1i(GLint, GLint);
void glGenTextures(GLsizei, GLuint *); void glBindTexture(GLenum, GLuint);
void glTexParameteri(GLenum, GLenum, GLint); void glPixelStorei(GLenum, GLint);
void glTexImage2D(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *);
void glTexSubImage2D(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *);
void glVertexAttribPointer(GLuint, GLint, GLenum, unsigned char, GLsizei, const void *);
void glEnableVertexAttribArray(GLuint); void glDrawArrays(GLenum, GLint, GLsizei);
#define GL_COLOR_BUFFER_BIT 0x4000
#define GL_VERTEX_SHADER 0x8B31
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_TEXTURE_2D 0x0DE1
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_NEAREST 0x2600
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_UNPACK_ALIGNMENT 0x0CF5
#define GL_RGB 0x1907
#define GL_UNSIGNED_BYTE 0x1401
#define GL_FLOAT 0x1406
#define GL_TRIANGLE_STRIP 0x0005

/* ---- platform services ---- */
static FILE *lg;
static const char *logPath = "/tmp/ds1gauge.txt";
static long logBytes = 0;
#define LOG_MAX 200000
static const char *resultsPath = "/tmp/ds1_results.txt";
void plat_append(const char *l) { FILE *f = fopen(resultsPath, "a"); if (f) { fprintf(f, "%s\n", l); fclose(f); } }
/* data files live next to the results file (e.g. /mnt/ota/ds1gauge/) */
static void data_path(const char *name, char *p, int max) {
    u_cpy(p, resultsPath, max);
    int k = u_len(p); while (k > 0 && p[k - 1] != '/') k--;
    p[k] = 0; u_app(p, max, name);
}
void plat_data_append(const char *name, const char *l) {
    char p[160]; data_path(name, p, 160);
    FILE *f = fopen(p, "a"); if (f) { fprintf(f, "%s\n", l); fclose(f); }
}
int plat_logo_read(unsigned char *buf, int max) {
    FILE *f = fopen("/mnt/app/ds1gauge/logo.bmp", "r"); if (!f) return -1;
    int n = (int)fread(buf, 1, max, f); fclose(f); return n;
}
int plat_data_read(const char *name, char *buf, int max) {
    char p[160]; data_path(name, p, 160);
    FILE *f = fopen(p, "r"); if (!f) return -1;
    int n = (int)fread(buf, 1, max - 1, f); fclose(f);
    if (n < 0) n = 0; buf[n] = 0;
    return n;
}
void plat_log(const char *s) {
    if (!lg) return;
    if (logBytes > LOG_MAX) {               /* keep one old log, never grow without limit */
        static char old[200]; u_cpy(old, logPath, 190); u_app(old, 200, ".old");
        fclose(lg); unlink(old); rename(logPath, old);
        lg = fopen(logPath, "a"); logBytes = 0; if (!lg) return;
    }
    logBytes += fprintf(lg, "%ld %s\n", plat_ms() % 1000000, s); fflush(lg);
}
long plat_ms(void) { struct timespec t; clock_gettime(2, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }
static unsigned rs = 12345;
unsigned plat_rand(void) { rs = rs * 1103515245u + 12345u + (unsigned)plat_ms(); return rs >> 8 | rs << 24; }

static int seq_(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static unsigned parse_ip(const char *s) {
    unsigned a[4] = {0, 0, 0, 0}; int k = 0;
    for (; *s && k < 4; s++) { if (*s == '.') k++; else if (*s >= '0' && *s <= '9') a[k] = a[k] * 10 + (*s - '0'); }
    return a[0] | a[1] << 8 | a[2] << 16 | a[3] << 24;     /* network byte order in memory */
}
/* DS1 address: the MMI hotspot's DHCP leases (Espressif MAC 34:94:54), else the given IP */
static int autoIp = 0;
static void resolve_ds1(const char *dflt, char *out) {
    u_cpy(out, dflt, 32);
    if (!autoIp) return;
    static char buf[4096]; FILE *f = fopen("/ramdisk/dnsmasq.leases", "r");
    if (!f) return;
    unsigned n = fread(buf, 1, sizeof buf - 1, f); fclose(f); buf[n] = 0;
    char *p = buf;
    while (*p) {                               /* "<expiry> <mac> <ip> <host> <id>" */
        char *e = p; while (*e && *e != '\n') e++;
        char *m = p; while (m < e && *m != ' ') m++;
        if (m + 10 < e && m[1]=='3'&&m[2]=='4'&&m[3]==':'&&m[4]=='9'&&m[5]=='4'&&m[6]==':'&&m[7]=='5'&&m[8]=='4') {
            char *a = m + 1; while (a < e && *a != ' ') a++;
            a++; int k = 0; while (a < e && *a != ' ' && k < 31) out[k++] = *a++;
            out[k] = 0;
        }
        p = *e ? e + 1 : e;
    }
}
static int tcp_open(const char *use, int port);
int plat_connect(const char *ip, int port) {
    static char last[32];
    char use[32]; resolve_ds1(ip, use);
    if (!seq_(use, last)) { char l[64] = "DS1 address "; u_app(l, 64, use); plat_log(l); u_cpy(last, use, 32); }
    return tcp_open(use, port);
}
int plat_connect_local(const char *ip, int port) { return tcp_open(ip, port); }
static int tcp_open(const char *use, int port) {
    int s = socket(2 /*AF_INET*/, 1 /*SOCK_STREAM*/, 0);
    if (s < 0) { plat_log("socket() failed"); return -1; }
    struct sockaddr_in_bsd a;
    for (int i = 0; i < 8; i++) a.zero[i] = 0;
    a.len = sizeof a; a.family = 2;
    a.port = (unsigned short)(((port & 0xff) << 8) | ((port >> 8) & 0xff));
    a.addr = parse_ip(use);
    int on = 1; ioctl(s, FIONBIO, &on);       /* never block the screen while the DS1 is away */
    connect(s, &a, sizeof a);                 /* EINPROGRESS: core retries the send until it goes */
    return s;
}
int plat_send(int h, const unsigned char *b, int n) { return send(h, b, n, 0); }
int plat_recv(int h, unsigned char *b, int n) {
    int r = recv(h, b, n, 0);
    if (r > 0) return r;
    if (r == 0) return -1;      /* orderly close */
    return 0;                   /* would block (or error: caught by the 6 s no-data timeout) */
}
void plat_close(int h) { close(h); }

/* ---- GL helpers ---- */
static GLuint shader(GLenum type, const char *src) {
    GLuint sh = glCreateShader(type); glShaderSource(sh, 1, &src, 0); glCompileShader(sh);
    GLint ok = 0; glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) { char l[256]; l[0] = 0; glGetShaderInfoLog(sh, 255, 0, l); plat_log("shader error:"); plat_log(l); }
    return sh;
}

int bootedit(int argc, char **argv);
int nettools(int argc, char **argv);
int mkdir(const char *, unsigned); long time(long *); int *localtime(const long *);
unsigned fwrite(const void *, unsigned, unsigned, FILE *);

/* ---- SD card files (CSV logs) ---- */
static FILE *sdf;
static char sdPath[128];
struct utimbuf { long actime; long modtime; };
int utime(const char *, const struct utimbuf *); int rename(const char *, const char *);
int plat_sd_exists(const char *name) {
    static const char *cards[2] = { "/fs/sda0", "/fs/sdb0" };
    for (int i = 0; i < 2; i++) {
        char d[96]; u_cpy(d, cards[i], 96); u_app(d, 96, "/DS1_logs/"); u_app(d, 96, name);
        if (access(d, 0) == 0) return 1;
    }
    return 0;
}
int plat_sd_open(const char *name) {
    static const char *cards[2] = { "/fs/sda0", "/fs/sdb0" };
    static int remounted[2];
    for (int i = 0; i < 2; i++) {
        if (access(cards[i], 0) != 0) { remounted[i] = 0; continue; }
        if (!remounted[i]) {            /* cards are mounted read-only by default */
            char c[64] = "mount -uw "; u_app(c, 64, cards[i]); u_app(c, 64, " >/dev/null 2>&1");
            system(c); remounted[i] = 1;
        }
        char d[96]; u_cpy(d, cards[i], 96); u_app(d, 96, "/DS1_logs");
        mkdir(d, 0777);
        u_app(d, 96, "/"); u_app(d, 96, name);
        sdf = fopen(d, "w");
        if (sdf) { u_cpy(sdPath, d, 128); return 0; }
    }
    return -1;
}
void plat_sd_write(const char *s, int n) { if (sdf && fwrite(s, 1, (unsigned)n, sdf) != (unsigned)n) { fclose(sdf); sdf = 0; plat_log("csv write failed (card removed?)"); } }
void plat_sd_flush(void) { if (sdf) fflush(sdf); }
void plat_sd_close(void) { if (sdf) { fclose(sdf); sdf = 0; } }
int plat_sd_rename(const char *name) {
    if (!sdf || !sdPath[0]) return -1;
    char n[128]; u_cpy(n, sdPath, 128);
    int i = u_len(n); while (i > 0 && n[i - 1] != '/') i--;
    n[i] = 0; u_app(n, 128, name);
    fclose(sdf);
    int ok = rename(sdPath, n) == 0;
    if (ok) u_cpy(sdPath, n, 128);
    sdf = fopen(sdPath, "a");
    return ok && sdf ? 0 : -1;
}
void plat_sd_stamp(long e) { if (sdPath[0] && e > 0) { struct utimbuf u; u.actime = u.modtime = e; utime(sdPath, &u); } }
int plat_clock(int *d) {
    long t = time(0); int *tm = localtime(&t);      /* struct tm: sec min hour mday mon year ... */
    if (!tm || tm[5] + 1900 < 2020) return 0;
    d[0] = tm[5] + 1900; d[1] = tm[4] + 1; d[2] = tm[3]; d[3] = tm[2]; d[4] = tm[1]; d[5] = tm[0];
    return 1;
}
/* ---- screen switching (daemon mode) ---- */
#define DMDT "LD_LIBRARY_PATH=/eso/lib:/armle/lib:/root/lib-target IPL_CONFIG_DIR=/etc/eso/production /eso/bin/apps/dmdt "
#define SHOWN_FLAG "/tmp/ds1gauge.shown"
static int shown = 0;
static void set_shown(int on, const char *why) {
    if (on == shown) return;
    char l[96]; u_cpy(l, on ? "show (" : "hide (", 96); u_app(l, 96, why); u_app(l, 96, ")"); plat_log(l);
    if (on) { FILE *f = fopen(SHOWN_FLAG, "w"); if (f) fclose(f); system(DMDT "sc 0 -9 >/dev/null 2>&1"); }
    else { system(DMDT "sb 0 >/dev/null 2>&1"); unlink(SHOWN_FLAG); }
    shown = on;
}

/* Usage:
 *   ds1gauge <ip> <secs> <log> <stopfile> <results> <cfg>      timed run (GEM test, screen switched by the script)
 *   ds1gauge -d <ip|auto> <log> <stopfile> <results> <cfg>     background service, star button (and optional triggers)
 *   ds1gauge -t                                                 prints "exec ok" and exits
 *   ds1gauge -K <ip> <secs> <window id> <height>                cluster test: timed run in a window with its own
 *                                                               displayable id and size (e.g. -77, 298); the
 *                                                               script declares and switches the context */
int main(int argc, char **argv) {
    if (argc > 1 && argv[1][0] == '-' && argv[1][1] == 't') { printf("ds1gauge exec ok\n"); return 0; }
    if (argc > 2 && argv[1][0] == '-' && (argv[1][1] == 'c' || argv[1][1] == 'h' || argv[1][1] == 'i' || argv[1][1] == 'r' || argv[1][1] == 'j' || argv[1][1] == 'k' || argv[1][1] == 'l' || argv[1][1] == 'b'))
        return bootedit(argc, argv);            /* boot-script helpers for the install scripts */
    if (argc > 2 && argv[1][0] == '-' && (argv[1][1] == 'g' || argv[1][1] == 'w' || argv[1][1] == 'n')) {
        lg = 0; return nettools(argc, argv);    /* read-only HTTP / WebSocket probes */
    }
    const char *winId = "-2"; int winH = FB_H;
    if (argc > 5 && argv[1][0] == '-' && argv[1][1] == 'K') {
        winId = argv[4]; winH = atoi(argv[5]);
        if (winH < 100 || winH > FB_H) winH = 298;
        argv[1] = argv[2]; argv[2] = argv[3]; argc = 3;        /* then a normal timed run: <ip> <secs> */
    }
    int daemon = argc > 1 && argv[1][0] == '-' && argv[1][1] == 'd';
    int a = daemon ? 2 : 1;
    const char *ip = argc > a ? argv[a] : "10.173.189.12";
    if (daemon && ip[0] == 'a') { autoIp = 1; ip = "10.173.189.12"; }
    int secs = 60;
    if (!daemon) { secs = argc > 2 ? atoi(argv[2]) : 60; a = 2; }
    if (argc > a + 1) logPath = argv[a + 1];
    lg = fopen(logPath, "a");
    const char *stopFile = argc > a + 2 ? argv[a + 2] : "/tmp/ds1gauge.stop";
    if (argc > a + 3) resultsPath = argv[a + 3];
    const char *cfgPath = argc > a + 4 ? argv[a + 4] : 0;
    signal(SIGPIPE, (void (*)(int))1 /* SIG_IGN */);
    plat_log(daemon ? "ds1gauge service start" : "ds1gauge native start");

    static const EGLint cfgAttr[] = {0x3024,1, 0x3023,1, 0x3022,1, 0x3025,16, 0x3032,0, 0x3031,0, 0x3040,4, 0x3038};
    static const EGLint ctxAttr[] = {0x3098, 2, 0x3038};
    kdInitializeNV();
    EGLDisplay d = eglGetDisplay(0);
    if (!d || !eglInitialize(d, 0, 0)) { plat_log("egl init failed"); return 3; }
    EGLConfig cfg; EGLint n = 0;
    if (!eglChooseConfig(d, cfgAttr, &cfg, 1, &n) || n == 0) { plat_log("no egl config"); return 4; }
    KDWindow *w = kdCreateWindow(d, cfg, 0);
    if (!w) { plat_log("kdCreateWindow failed"); return 5; }
    int size[2] = {FB_W, winH};
    kdSetWindowPropertycv(w, 0x45, winId);
    kdSetWindowPropertyiv(w, 0x42, size);
    EGLNativeWindowType nw = 0;
    if (kdRealizeWindow(w, &nw)) { plat_log("kdRealizeWindow failed"); kdDestroyWindow(w); return 6; }
    EGLSurface s = eglCreateWindowSurface(d, cfg, nw, 0);
    EGLContext c = s ? eglCreateContext(d, cfg, 0, ctxAttr) : 0;
    if (!s || !c || !eglMakeCurrent(d, s, s, c)) { plat_log("egl surface/context failed"); return 7; }

    const char *vs = "attribute vec2 p; attribute vec2 t; varying vec2 v;"
                     "void main(){ v = t; gl_Position = vec4(p, 0.0, 1.0); }";
    const char *fs = "precision mediump float; varying vec2 v; uniform sampler2D tex;"
                     "void main(){ gl_FragColor = texture2D(tex, v); }";
    GLuint prog = glCreateProgram();
    glAttachShader(prog, shader(GL_VERTEX_SHADER, vs));
    glAttachShader(prog, shader(GL_FRAGMENT_SHADER, fs));
    glBindAttribLocation(prog, 0, "p"); glBindAttribLocation(prog, 1, "t");
    glLinkProgram(prog);
    GLint linked = 0; glGetProgramiv(prog, GL_LINK_STATUS, &linked);
    if (!linked) { plat_log("program link failed"); return 8; }
    glUseProgram(prog);
    glUniform1i(glGetUniformLocation(prog, "tex"), 0);
    static const float quad[] = { -1,-1, 0,1,   1,-1, 1,1,   -1,1, 0,0,   1,1, 1,0 };
    glVertexAttribPointer(0, 2, GL_FLOAT, 0, 16, quad);
    glVertexAttribPointer(1, 2, GL_FLOAT, 0, 16, quad + 2);
    glEnableVertexAttribArray(0); glEnableVertexAttribArray(1);
    GLuint tex; glGenTextures(1, &tex); glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    core_init(ip);
    if (cfgPath) {
        static char cfgText[16384]; FILE *cf = fopen(cfgPath, "r");
        if (cf) { unsigned k = fread(cfgText, 1, sizeof cfgText - 1, cf); cfgText[k] = 0; fclose(cf); core_config(cfgText); }
        else plat_log("no config file, using defaults");
    }
    render_init();
    render_frame(0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, FB_W, FB_H, 0, GL_RGB, GL_UNSIGNED_BYTE, fb);
    glViewport(0, 0, FB_W, winH);
    plat_log("GL ready");

    /* cluster screen: a second, cluster-sized window (displayable -7, not in any context until the
     * keys add-on switches the cluster to our context). The context is declared once here. */
    static const float quadCl[] = { -1,-1, 0,(float)CL_H / FB_H,   1,-1, 1,(float)CL_H / FB_H,   -1,1, 0,0,   1,1, 1,0 };
    KDWindow *w2 = 0; EGLSurface s2 = 0;
    if (daemon && trig.keys) {
        w2 = kdCreateWindow(d, cfg, 0);
        int size2[2] = {FB_W, CL_H};
        EGLNativeWindowType nw2 = 0;
        if (w2) { kdSetWindowPropertycv(w2, 0x45, "-7"); kdSetWindowPropertyiv(w2, 0x42, size2); }
        if (w2 && !kdRealizeWindow(w2, &nw2)) s2 = eglCreateWindowSurface(d, cfg, nw2, 0);
        if (s2) {
            char cmd[200] = DMDT "dc "; u_appi(cmd, 200, clusterContext); u_app(cmd, 200, " -7 >/dev/null 2>&1");
            system(cmd);
            char l[64] = "cluster window ready, context "; u_appi(l, 64, clusterContext); plat_log(l);
        } else plat_log("cluster window failed - cluster view off");
    }
    int clusterOn = 0; long nextCluster = 0;
    unlink(SHOWN_FLAG);

    long t0 = plat_ms(), tFps = t0, nextFrame = t0, tShown = 0, tLastData = t0, tStopCheck = 0;
    int frames = 0, fps = 0, total = 0, page = 0;
    while (daemon || plat_ms() - t0 < secs * 1000L) {
        long now = plat_ms();
        if (now - tStopCheck >= 500) {
            tStopCheck = now;
            if (access(stopFile, 0) == 0) { plat_log("stop file found"); break; }
        }
        core_poll();
        now = plat_ms();
        int drawNow = !daemon || shown;
        if (daemon) {
            keys_set_shown(shown); keys_poll();
            int r = core_take_request();
            if (core_connected()) tLastData = now;
            Ui u = { shown, page };
            int act = r ? ui_handle(&u, r) : UI_NONE;
            if (act == UI_PAGE) {
                page = u.page; nextFrame = now; plat_log("page");
                if (pageList[page] == PAGE_CODES) core_dtc_read();
            } else if (act == UI_SHOW) {
                page = u.page;                             /* fresh frame first, then switch the screen */
                if (pageList[page] == PAGE_CODES) core_dtc_read();
                render_page(page, fps);
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, FB_W, FB_H, GL_RGB, GL_UNSIGNED_BYTE, fb);
                glDrawArrays(GL_TRIANGLE_STRIP, 0, 4); eglSwapBuffers(d, s);
                set_shown(1, "trigger"); tShown = now; nextFrame = now + 33;
            } else if (act == UI_HIDE) set_shown(0, r == REQ_MMI_KEY ? "MMI key" : "trigger");
            else if (act == UI_CLUSTER) {
                if (clusterOn) { clusterOn = 0; keys_set_cluster(0); }
                else if (s2 && keys_connected()) { clusterOn = 1; nextCluster = now; keys_set_cluster(1); }
                else plat_log("cluster: not available (keys add-on not connected)");
            }
            if (clusterOn && trig.hideNoDataS > 0 && now - tLastData > trig.hideNoDataS * 1000L) { clusterOn = 0; keys_set_cluster(0); plat_log("cluster: no DS1 data"); }
            if (clusterOn && now >= nextCluster) {          /* cluster page at about 15 fps */
                eglMakeCurrent(d, s2, s2, c);
                glViewport(0, 0, FB_W, CL_H);
                render_cluster();
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, FB_W, CL_H, GL_RGB, GL_UNSIGNED_BYTE, fb);
                glVertexAttribPointer(0, 2, GL_FLOAT, 0, 16, quadCl);
                glVertexAttribPointer(1, 2, GL_FLOAT, 0, 16, quadCl + 2);
                glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
                eglSwapBuffers(d, s2);
                eglMakeCurrent(d, s, s, c);
                glViewport(0, 0, FB_W, FB_H);
                glVertexAttribPointer(0, 2, GL_FLOAT, 0, 16, quad);
                glVertexAttribPointer(1, 2, GL_FLOAT, 0, 16, quad + 2);
                nextCluster += 66; if (nextCluster < now) nextCluster = now + 66;
            }
            if (shown && trig.hideNoDataS > 0 && now - tLastData > trig.hideNoDataS * 1000L) set_shown(0, "no DS1 data");
            if (shown && trig.autoHideMin > 0 && now - tShown > trig.autoHideMin * 60000L) set_shown(0, "auto-hide time");
            drawNow = shown;
        }
        if (drawNow && now >= nextFrame) {
            render_page(page, fps);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, FB_W, FB_H, GL_RGB, GL_UNSIGNED_BYTE, fb);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
            eglSwapBuffers(d, s);
            frames++; total++;
            nextFrame += 33; if (nextFrame < now) nextFrame = now + 33;
        } else {
            struct timespec ts = {0, (drawNow || clusterOn) ? 3000000 : 10000000}; nanosleep(&ts, 0);
        }
        if (now - tFps >= 1000) {
            fps = frames; frames = 0; tFps = now;
            if (!daemon && (total < 400 || (total % 300) < 31)) {
                char l[64] = "screen fps "; u_appi(l, 64, fps); u_app(l, 64, core_connected() ? ", ds1 ok" : ", ds1 not connected"); plat_log(l);
            }
        }
    }
    logger_end("exit");
    if (daemon) set_shown(0, "exit");
    if (clusterOn) { keys_set_cluster(0); keys_poll(); }     /* map back (the add-on also does this if we stop) */
    if (s2) eglDestroySurface(d, s2);
    if (w2) kdDestroyWindow(w2);
    core_shutdown();
    eglMakeCurrent(d, 0, 0, 0);
    eglDestroyContext(d, c); eglDestroySurface(d, s);
    kdDestroyWindow(w);
    eglTerminate(d);
    kdTerminateNV();                 /* same as Audi's viewer: stop KD threads */
    plat_log("clean exit");
    if (lg) fclose(lg);
    _exit(0);                        /* skip library exit handlers */
    return 0;
}
