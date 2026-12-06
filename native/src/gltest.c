/* Native OpenGL ES 2 test for MIB2 High: one window on display layer "-2",
 * redrawn continuously for N seconds, frame rate logged. Built with clang/lld.
 * Window/EGL setup copied from Audi's /eso/bin/apps/loadandshowimage. */
typedef struct _FILE FILE;
FILE *fopen(const char *, const char *); int fprintf(FILE *, const char *, ...);
int fclose(FILE *); int fflush(FILE *); int atoi(const char *);
struct timespec { long tv_sec; long tv_nsec; };
int clock_gettime(int, struct timespec *);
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
void glViewport(int, int, int, int); void glClearColor(float, float, float, float);
void glClear(unsigned); void glEnable(unsigned); void glDisable(unsigned);
void glScissor(int, int, int, int);
#define GL_COLOR_BUFFER_BIT 0x4000
#define GL_SCISSOR_TEST 0x0C11

static FILE *lg;
static long now_ms(void) { struct timespec t; clock_gettime(2 /*CLOCK_MONOTONIC*/, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }
static void rect(int x, int y, int w, int h, float r, float g, float b) {
    glScissor(x, 480 - y - h, w, h); glClearColor(r, g, b, 1.0f); glClear(GL_COLOR_BUFFER_BIT);
}

int main(int argc, char **argv) {
    int secs = argc > 1 ? atoi(argv[1]) : 20;
    lg = fopen(argc > 2 ? argv[2] : "/tmp/gltest.txt", "a");
    if (!lg) return 2;
    fprintf(lg, "gltest start, %d s\n", secs); fflush(lg);
    static const EGLint cfgAttr[] = {0x3024,1, 0x3023,1, 0x3022,1, 0x3025,16, 0x3032,0, 0x3031,0, 0x3040,4, 0x3038};
    static const EGLint ctxAttr[] = {0x3098, 2, 0x3038};
    kdInitializeNV();
    EGLDisplay d = eglGetDisplay(0);
    if (!d || !eglInitialize(d, 0, 0)) { fprintf(lg, "egl init failed %x\n", eglGetError()); fclose(lg); return 3; }
    EGLConfig cfg; EGLint n = 0;
    if (!eglChooseConfig(d, cfgAttr, &cfg, 1, &n) || n == 0) { fprintf(lg, "no config\n"); fclose(lg); return 4; }
    KDWindow *w = kdCreateWindow(d, cfg, 0);
    if (!w) { fprintf(lg, "kdCreateWindow failed\n"); fclose(lg); return 5; }
    int size[2] = {800, 480};
    int rc1 = kdSetWindowPropertycv(w, 0x45, "-2");
    int rc2 = kdSetWindowPropertyiv(w, 0x42, size);
    EGLNativeWindowType nw = 0;
    int rc3 = kdRealizeWindow(w, &nw);
    fprintf(lg, "window props %d %d realize %d\n", rc1, rc2, rc3); fflush(lg);
    if (rc3) { kdDestroyWindow(w); fclose(lg); return 6; }
    EGLSurface s = eglCreateWindowSurface(d, cfg, nw, 0);
    EGLContext c = s ? eglCreateContext(d, cfg, 0, ctxAttr) : 0;
    if (!s || !c || !eglMakeCurrent(d, s, s, c)) { fprintf(lg, "surface/context failed %x\n", eglGetError()); fclose(lg); return 7; }
    fprintf(lg, "GL ready\n"); fflush(lg);

    glViewport(0, 0, 800, 480);
    glEnable(GL_SCISSOR_TEST);
    long t0 = now_ms(), last = t0; int frames = 0, total = 0;
    while (now_ms() - t0 < secs * 1000L) {
        long t = now_ms() - t0;
        float phase = (float)(t % 2000) / 2000.0f;            /* 0..1 every 2 s */
        float tri = phase < 0.5f ? phase * 2.0f : 2.0f - phase * 2.0f;
        rect(0, 0, 800, 480, 0.05f, 0.05f, 0.07f);           /* background */
        rect(0, 0, 800, 44, 0.08f, 0.09f, 0.11f);            /* header */
        rect(40, 120, 720, 60, 0.06f, 0.06f, 0.08f);         /* bar track */
        rect(40, 120, (int)(720.0f * tri), 60, 0.91f, 0.27f, 0.24f);   /* moving bar */
        rect(40 + (int)(700.0f * tri), 260, 20, 120, 0.24f, 0.56f, 0.91f); /* sliding block */
        int boxes = (total / 30) % 10;                        /* counter boxes */
        for (int i = 0; i <= boxes; i++) rect(40 + i * 72, 420, 60, 40, 0.24f, 0.81f, 0.43f);
        eglSwapBuffers(d, s);
        frames++; total++;
        long nowt = now_ms();
        if (nowt - last >= 1000) { fprintf(lg, "fps %d\n", frames); fflush(lg); frames = 0; last = nowt; }
    }
    fprintf(lg, "done, frames %d\n", total); fflush(lg);
    eglMakeCurrent(d, 0, 0, 0);
    eglDestroyContext(d, c); eglDestroySurface(d, s);
    kdDestroyWindow(w);
    eglTerminate(d);
    fprintf(lg, "cleaned up\n"); fclose(lg);
    return 0;
}
