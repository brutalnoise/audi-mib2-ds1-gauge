/* Gauge screen renderer: anti-aliased text (Inter font atlases), rounded
 * tiles, round boost gauge in bar. Static parts are drawn once into a cached
 * background; each frame copies it and draws only the changing parts. */
#include "core.h"
#include "fonts.h"

static unsigned char bg[FB_W * FB_H * 3] __attribute__((aligned(16)));
static unsigned char *tgt = fb;               /* current drawing target */

#define C_BG     0x0a0c10
#define C_HEAD   0x0f1218
#define C_TILE   0x161a22
#define C_EDGE   0x232834
#define C_LABEL  0x8b93a5
#define C_WHITE  0xf3f4f6
#define C_DIM    0x5b6272
#define C_RED    0xff4d3d
#define C_ORANGE 0xff9a2e
#define C_BLUE   0x3b8beb
#define C_GREEN  0x3dd68c
#define C_AMBER  0xf2b33d
#define C_TRACK  0x232936

/* ---------------- pixel primitives ---------------- */
static void blend(int x, int y, int rgb, int a) {
    if (x < 0 || y < 0 || x >= FB_W || y >= FB_H || a <= 0) return;
    unsigned char *p = tgt + (y * FB_W + x) * 3;
    if (a >= 255) { p[0] = rgb >> 16; p[1] = rgb >> 8; p[2] = rgb; return; }
    int ia = 255 - a;
    p[0] = (unsigned char)(((rgb >> 16 & 255) * a + p[0] * ia + 127) >> 8);
    p[1] = (unsigned char)(((rgb >> 8 & 255) * a + p[1] * ia + 127) >> 8);
    p[2] = (unsigned char)(((rgb & 255) * a + p[2] * ia + 127) >> 8);
}
static void rect(int x, int y, int w, int h, int rgb) {
    for (int yy = y; yy < y + h; yy++) for (int xx = x; xx < x + w; xx++) blend(xx, yy, rgb, 255);
}
static double clamp01(double v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
static void rrect(int x, int y, int w, int h, double r, int rgb) {     /* anti-aliased rounded rectangle */
    for (int yy = y; yy < y + h; yy++)
        for (int xx = x; xx < x + w; xx++) {
            double px = xx + 0.5, py = yy + 0.5;
            double cx = px < x + r ? x + r : (px > x + w - r ? x + w - r : px);
            double cy = py < y + r ? y + r : (py > y + h - r ? y + h - r : py);
            double dx = px - cx, dy = py - cy;
            double d = u_sqrt(dx * dx + dy * dy);
            blend(xx, yy, rgb, (int)(255 * clamp01(r - d + 0.5)));
        }
}
static void disc(double cx, double cy, double r, int rgb) {
    for (int yy = (int)(cy - r - 1); yy <= (int)(cy + r + 1); yy++)
        for (int xx = (int)(cx - r - 1); xx <= (int)(cx + r + 1); xx++) {
            double dx = xx + 0.5 - cx, dy = yy + 0.5 - cy;
            blend(xx, yy, rgb, (int)(255 * clamp01(r - u_sqrt(dx * dx + dy * dy) + 0.5)));
        }
}

/* ---------------- text ---------------- */
static short gidx[4][256];
static const Font *FONTS[4] = { &F_LABEL, &F_SMALL, &F_VALUE, &F_BIG };
static int fontNo(const Font *f) { for (int i = 0; i < 4; i++) if (FONTS[i] == f) return i; return 0; }
static const Glyph *glyph(const Font *f, unsigned char c) {
    int i = gidx[fontNo(f)][c]; return i < 0 ? 0 : &f->g[i];
}
static int textW(const Font *f, const char *s) {
    int w = 0; for (; *s; s++) { const Glyph *g = glyph(f, (unsigned char)*s); if (g) w += g->adv; } return w;
}
/* align: 0 left, 1 centre, 2 right; y = baseline */
static void text(const Font *f, const char *s, int x, int y, int rgb, int align) {
    if (align == 1) x -= textW(f, s) / 2; else if (align == 2) x -= textW(f, s);
    for (; *s; s++) {
        const Glyph *g = glyph(f, (unsigned char)*s);
        if (!g) continue;
        const unsigned char *a = f->alpha + g->off;
        for (int yy = 0; yy < g->h; yy++)
            for (int xx = 0; xx < g->w; xx++) {
                int al = a[yy * g->w + xx];
                if (al) blend(x + g->xoff + xx, y + g->yoff + yy, rgb, al);
            }
        x += g->adv;
    }
}

/* ---------------- boost ring ---------------- */
#define GX 200
#define GY 206
#define R_OUT 126.0
#define R_IN 106.0
static double B_MIN = -1.0, B_MAX = 2.0;      /* dial range in bar (psi mode: -15..+30 psi) */
#define START_DEG 135.0
#define SWEEP_DEG 270.0
#define RING_MAX 24000
static short ringX[RING_MAX], ringY[RING_MAX];
static unsigned short ringF[RING_MAX];       /* position along sweep, 0..65535 */
static unsigned char ringA[RING_MAX];         /* coverage */
static int ringN = 0;

static double barToFrac(double b) { return clamp01((b - B_MIN) / (B_MAX - B_MIN)); }
static void polar(double frac, double r, double *x, double *y) {
    double a = (START_DEG + frac * SWEEP_DEG) * 3.14159265358979 / 180.0;
    *x = GX + r * u_cos(a); *y = GY + r * u_sin(a);
}
static void build_ring(void) {
    ringN = 0;
    for (int yy = GY - (int)R_OUT - 2; yy <= GY + (int)R_OUT + 2; yy++)
        for (int xx = GX - (int)R_OUT - 2; xx <= GX + (int)R_OUT + 2; xx++) {
            double dx = xx + 0.5 - GX, dy = yy + 0.5 - GY;
            double d = u_sqrt(dx * dx + dy * dy);
            double cov = clamp01(R_OUT - d + 0.5) * clamp01(d - R_IN + 0.5);
            if (cov <= 0) continue;
            double deg = u_atan2(dy, dx) * 180.0 / 3.14159265358979;   /* clockwise on screen */
            double rel = deg - START_DEG; while (rel < 0) rel += 360; while (rel >= 360) rel -= 360;
            if (rel > SWEEP_DEG) continue;
            /* soften the two ends of the arc */
            double endCov = clamp01(rel * R_OUT * 3.14159 / 180 + 0.5) * clamp01((SWEEP_DEG - rel) * R_OUT * 3.14159 / 180 + 0.5);
            cov *= endCov;
            if (ringN < RING_MAX) {
                ringX[ringN] = (short)xx; ringY[ringN] = (short)yy;
                ringF[ringN] = (unsigned short)(rel / SWEEP_DEG * 65535.0);
                ringA[ringN] = (unsigned char)(cov * 255);
                ringN++;
            }
        }
}
static int lerpColor(int a, int b, double t) {
    t = clamp01(t);
    int r = (int)((a >> 16 & 255) + ((b >> 16 & 255) - (a >> 16 & 255)) * t);
    int g = (int)((a >> 8 & 255) + ((b >> 8 & 255) - (a >> 8 & 255)) * t);
    int bl = (int)((a & 255) + ((b & 255) - (a & 255)) * t);
    return r << 16 | g << 8 | bl;
}
static void draw_ring_value(double bar) {
    if (u_isnan(bar)) return;
    unsigned zf = (unsigned)(barToFrac(0) * 65535), vf = (unsigned)(barToFrac(bar) * 65535);
    unsigned lo = zf < vf ? zf : vf, hi = zf < vf ? vf : zf;
    for (int i = 0; i < ringN; i++) {
        unsigned f = ringF[i];
        if (f < lo || f > hi) continue;
        int col = bar < 0 ? C_BLUE : lerpColor(C_ORANGE, C_RED, (f - zf) / (double)(65535 - zf) * 1.5);
        blend(ringX[i], ringY[i], col, ringA[i]);
    }
}
static void tick(double frac, double r0, double r1, int rgb, double width) {
    double x0, y0, x1, y1; polar(frac, r0, &x0, &y0); polar(frac, r1, &x1, &y1);
    int steps = (int)(r1 - r0) * 2 + 1;
    for (int i = 0; i <= steps; i++) { double t = (double)i / steps; disc(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, width / 2, rgb); }
}

/* ---------------- layout ---------------- */
typedef struct { int x, y, w, h; } Box;
static const Box T_GAUGE = { 10, 48, 380, 300 };
static const Box T_GRID[6] = { {400, 48, 190, 92}, {598, 48, 190, 92}, {400, 148, 190, 92}, {598, 148, 190, 92},
                               {400, 248, 190, 92}, {598, 248, 190, 92} };
static const char *GRID_LABEL[6] = { "RPM", "LAMBDA", "INTAKE AIR \xb0" "C", "OIL \xb0" "C", "COOLANT \xb0" "C", "KNOCK" };
static const char *GRID_LABEL_US[6] = { "RPM", "AFR", "INTAKE AIR \xb0" "F", "OIL \xb0" "F", "COOLANT \xb0" "F", "KNOCK" };
static const Box T_BOT[4] = { {10, 356, 190, 116}, {206, 356, 190, 116}, {402, 356, 190, 116}, {598, 356, 190, 116} };
static const char *BOT_LABEL[4] = { "SPEED KM/H", "0-100", "100-200", "WHEEL HP" };

static void tile_bg(Box b, const char *label) {
    rrect(b.x, b.y, b.w, b.h, 12, C_EDGE);
    rrect(b.x + 1, b.y + 1, b.w - 2, b.h - 2, 11, C_TILE);
    if (label) text(&F_LABEL, label, b.x + 14, b.y + 24, C_LABEL, 0);
}

void render_init(void) {
    for (int f = 0; f < 4; f++) {
        for (int c = 0; c < 256; c++) gidx[f][c] = -1;
        for (int i = 0; i < FONTS[f]->count; i++) gidx[f][FONTS[f]->g[i].ch & 255] = (short)i;
    }
    build_ring();
    tgt = bg;
    rect(0, 0, FB_W, FB_H, C_BG);
    rect(0, 0, FB_W, 40, C_HEAD);
    text(&F_SMALL, "DS1", 16, 28, C_WHITE, 0);
    text(&F_LABEL, "LIVE DATA", 16 + textW(&F_SMALL, "DS1") + 10, 27, C_LABEL, 0);
    tile_bg(T_GAUGE, "BOOST");
    for (int i = 0; i < ringN; i++) blend(ringX[i], ringY[i], C_TRACK, ringA[i]);
    if (units.psi) { B_MIN = -15 / 14.5038; B_MAX = 30 / 14.5038; }
    int nt = units.psi ? 9 : 6;                          /* ticks: every 5 psi / 0.5 bar */
    for (int k = 0; k <= nt; k++) {
        double b = units.psi ? (-15 + k * 5) / 14.5038 : B_MIN + k * 0.5, f = barToFrac(b);
        int major = units.psi ? (k % 3) == 0 : (k % 2) == 0;
        tick(f, R_IN - (major ? 14 : 9), R_IN - 4, major ? C_LABEL : C_DIM, major ? 2.4 : 1.6);
        if (major) {
            double lx, ly; polar(f, R_OUT + 16, &lx, &ly);
            const char *lab;
            if (units.psi) lab = k == 0 ? "-15" : (k == 3 ? "0" : (k == 6 ? "+15" : "+30"));
            else lab = b < -0.5 ? "-1" : (b < 0.5 ? "0" : (b < 1.5 ? "+1" : "+2"));
            text(&F_LABEL, lab, (int)lx, (int)ly + 5, C_LABEL, 1);
        }
    }
    text(&F_LABEL, units.psi ? "PSI" : "BAR", GX, GY + 50, C_LABEL, 1);
    for (int i = 0; i < 6; i++) {
        const char *l = GRID_LABEL[i];
        if (i == 1 && units.afr) l = "AFR";
        if (i >= 2 && i <= 4 && units.fahrenheit) l = GRID_LABEL_US[i];
        tile_bg(T_GRID[i], l);
    }
    static char sl[24], t1[24], t2[24];
    sl[0] = 0; u_app(sl, 24, "SPEED "); u_app(sl, 24, u_speedName());
    t1[0] = 0; u_app(t1, 24, "0-"); u_appf(t1, 24, units.t1To, 0);
    t2[0] = 0; u_appf(t2, 24, units.t2From, 0); u_app(t2, 24, "-"); u_appf(t2, 24, units.t2To, 0);
    const char *bl[4] = { sl, t1, t2, BOT_LABEL[3] };
    for (int i = 0; i < 4; i++) tile_bg(T_BOT[i], bl[i]);
    tgt = fb;
}

static void value(Box b, const char *s, int rgb, int baselineFromTop) {
    text(&F_VALUE, s, b.x + b.w - 14, b.y + baselineFromTop, rgb, 2);
}
static void sub(Box b, const char *s, int rgb) { text(&F_LABEL, s, b.x + 14, b.y + b.h - 14, rgb, 0); }
static void badge(Box b, const char *s, int rgb) { text(&F_LABEL, s, b.x + b.w - 14, b.y + 24, rgb, 2); }

static void timer_tile(Box b, int state, double run, double last, double best) {
    char s[32] = "";
    if (state == 2) { u_appf(s, 32, run, 1); value(b, s, C_AMBER, 76); badge(b, "RUNNING", C_AMBER); }
    else {
        u_appf(s, 32, last, 2); value(b, s, u_isnan(last) ? C_DIM : C_WHITE, 76);
        if (state == 1) badge(b, "READY", C_GREEN);
    }
    char t[40] = "BEST "; if (u_isnan(best)) u_app(t, 40, "--"); else { u_appf(t, 40, best, 2); u_app(t, 40, " s"); }
    sub(b, t, C_LABEL);
}

static double peakBoost = -9;

void render_frame(int screenFps) {
    for (int i = 0; i < FB_W * FB_H * 3; i += 4) {     /* fast copy of the cached background */
        *(unsigned *)(fb + i) = *(const unsigned *)(bg + i);
    }
    char s[48];

    /* header status */
    if (live.connected) {
        s[0] = 0; u_appi(s, 48, live.ds1Fps); u_app(s, 48, "/s");
        int w = textW(&F_LABEL, s);
        text(&F_LABEL, s, FB_W - 16, 26, C_LABEL, 2);
        disc(FB_W - 16 - w - 12, 21, 5, C_GREEN);
        char e[24] = "E"; u_appf(e, 24, live.ethanol, 0); u_app(e, 24, "%");
        text(&F_LABEL, e, FB_W - 16 - w - 34, 26, C_LABEL, 2);
    } else {
        text(&F_LABEL, "NO DS1 CONNECTION", FB_W - 16, 26, C_RED, 2);
        disc(FB_W - 16 - textW(&F_LABEL, "NO DS1 CONNECTION") - 12, 21, 5, C_RED);
    }

    /* boost gauge */
    double b = live.boostBar;
    if (!u_isnan(b) && b > peakBoost) peakBoost = b;
    draw_ring_value(b);
    if (peakBoost > -9) tick(barToFrac(peakBoost), R_IN - 2, R_OUT + 2, C_WHITE, 2.0);
    double bd = u_boost(b), pkd = u_boost(peakBoost);
    if (units.psi) { s[0] = 0; u_appf(s, 48, bd, (!u_isnan(bd) && bd < -0.05) ? 0 : 1); }   /* psi: vacuum whole numbers */
    else { s[0] = 0; u_appf(s, 48, b, (!u_isnan(b) && b < -0.005) ? 1 : 2); }            /* vacuum: 1 decimal (fits the dial) */
    text(&F_BIG, s, GX, GY + 26, u_isnan(b) ? C_DIM : C_WHITE, 1);
    char m[40] = "MAX "; if (peakBoost > -9) u_appf(m, 40, pkd, units.psi ? 1 : 2); else u_app(m, 40, "--");
    text(&F_SMALL, m, GX, T_GAUGE.y + T_GAUGE.h - 18, C_AMBER, 1);

    /* grid */
    int lamCol = C_WHITE;
    if (!u_isnan(live.lambda) && live.rpm > 300) lamCol = (live.lambda < 0.75 || live.lambda > 1.05) ? C_AMBER : C_GREEN;
    s[0] = 0; u_appf(s, 48, live.rpm, 0);      value(T_GRID[0], s, C_WHITE, 76);
    s[0] = 0; u_appf(s, 48, u_lambda(live.lambda, live.ethanol), units.afr ? 1 : 2); value(T_GRID[1], s, lamCol, 76);
    /* warnings use the Celsius values; only the text is converted */
    s[0] = 0; u_appf(s, 48, u_temp(live.iat), 0);      value(T_GRID[2], s, live.iat > 60 ? C_AMBER : C_WHITE, 76);
    s[0] = 0; u_appf(s, 48, u_temp(live.oil), 0);      value(T_GRID[3], s, live.oil > 130 ? C_RED : C_WHITE, 76);
    s[0] = 0; u_appf(s, 48, u_temp(live.coolant), 0);  value(T_GRID[4], s, live.coolant > 110 ? C_RED : C_WHITE, 76);
    s[0] = 0; u_appf(s, 48, live.knock, 1);    value(T_GRID[5], s, (!u_isnan(live.knock) && live.knock < -2.9) ? C_RED : C_WHITE, 76);
    char tm[32] = "TIMING "; u_appf(tm, 32, live.timing, 1); u_app(tm, 32, "\xb0");
    badge(T_GRID[5], tm, C_DIM);

    /* bottom row */
    s[0] = 0; u_appf(s, 48, u_speed(live.speedKmh), 0); value(T_BOT[0], s, C_WHITE, 76);
    char pd[32] = "PEDAL "; u_appf(pd, 32, live.pedal, 0); u_app(pd, 32, "%"); sub(T_BOT[0], pd, C_LABEL);
    timer_tile(T_BOT[1], perf.state100, perf.run100, perf.last100, perf.best100);
    timer_tile(T_BOT[2], perf.state200, perf.run200, perf.last200, perf.best200);
    if (perf.inPull && !u_isnan(perf.whpLive)) {
        s[0] = 0; u_appf(s, 48, perf.whpLive, 0); value(T_BOT[3], s, C_AMBER, 76);
        badge(T_BOT[3], "PULL", C_AMBER);
        char p[40] = "PEAK "; u_appf(p, 40, perf.whpPeak, 0); sub(T_BOT[3], p, C_LABEL);
    } else {
        s[0] = 0; u_appf(s, 48, perf.whpPeak, 0); value(T_BOT[3], s, u_isnan(perf.whpPeak) ? C_DIM : C_WHITE, 76);
        if (u_isnan(perf.whpPeak)) sub(T_BOT[3], "FULL-THROTTLE PULL", C_DIM);
        else { char p[40] = "PEAK @ "; u_appf(p, 40, perf.whpPeakRpm, 0); u_app(p, 40, " RPM"); sub(T_BOT[3], p, C_LABEL); }
    }

    if (screenFps > 0) { s[0] = 0; u_appi(s, 48, screenFps); u_app(s, 48, " FPS"); text(&F_LABEL, s, 400, 27, C_DIM, 1); }
}
