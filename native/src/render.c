/* Gauge screen renderer: anti-aliased text (Inter font atlases), rounded
 * tiles, round boost gauge in bar. Static parts are drawn once into a cached
 * background; each frame copies it and draws only the changing parts. */
#include "core.h"
#include "fonts.h"

static unsigned char bg[FB_W * FB_H * 3] __attribute__((aligned(16)));
static unsigned char bgDyno[FB_W * FB_H * 3] __attribute__((aligned(16)));
static unsigned char bgRuns[FB_W * FB_H * 3] __attribute__((aligned(16)));
static unsigned char bgCodes[FB_W * FB_H * 3] __attribute__((aligned(16)));
static unsigned char bgCluster[FB_W * CL_H * 3] __attribute__((aligned(16)));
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

static int curPage = 0;
static const Box D_GRAPH = { 10, 48, 780, 300 };
static const Box R_LIST = { 10, 48, 780, 300 };
static const Box C_LIST = { 10, 48, 780, 396 };
static const Box D_BOT[3] = { {10, 356, 256, 116}, {272, 356, 256, 116}, {534, 356, 256, 116} };
static void tile_bg(Box b, const char *label) {
    rrect(b.x, b.y, b.w, b.h, 12, C_EDGE);
    rrect(b.x + 1, b.y + 1, b.w - 2, b.h - 2, 11, C_TILE);
    if (label) text(&F_LABEL, label, b.x + 14, b.y + 24, C_LABEL, 0);
}

static double peakBoost = -9;                  /* shared by the gauges page and the cluster */

/* ======================= cluster screen (800 x 298, between the dials) ======================= */
/* The dial rings cover the sides of the picture. The visible edge is modelled as a circle
 * through (cluster_edge_top, row 0) and (cluster_edge_bottom, row 280) with its centre on row
 * 300 (both rings mirror each other; the right one covers cluster_right_extra pixels more).
 * clE[y] = first visible x on row y; tiles and the boost bar follow it. Defaults from photos. */
#define CL_RIGHT_EXTRA clusterRightExtra
static short clE[CL_H];
static int clRows(int *n1) { int n = nCluster - 1; if (n < 0) n = 0; *n1 = n > 3 ? 3 : n; return n > 3 ? 2 : (n > 0 ? 1 : 0); }
/* tile i (0-based, after the large first item): row 1 holds up to 3, row 2 the rest */
static Box clTile(int i) {
    int n1, rows = clRows(&n1), n = nCluster - 1;
    int row = i < n1 ? 0 : 1, k = row ? n - n1 : n1, j = row ? i - n1 : i;
    int y0 = rows == 1 ? 150 : (row ? 218 : 150), y1 = rows == 1 ? 280 : (row ? 280 : 212);
    int xl = clE[y0] < clE[y1 - 1] ? clE[y0] : clE[y1 - 1];      /* the widest point of the row */
    int w = (FB_W - 2 * xl - CL_RIGHT_EXTRA - 8 * (k - 1)) / k;
    Box b = { xl + j * (w + 8), y0, w, y1 - y0 };
    return b;
}
static const Box CL_BIG = { 0, 4, FB_W, 142 };
#define CL_BAR_Y0 104
#define CL_BAR_Y1 116
#define CL_BAR_YM 110
static int clBarL(int y) { return clE[y] + 18; }
static int clBarR(int y) { return FB_W - clE[y] - CL_RIGHT_EXTRA - 18; }
static int clLeft(Box b, int y)  { int e = clE[y]; return (b.x > e ? b.x : e) + 12; }               /* text starts here */
static int clRight(Box b, int y) { int e = FB_W - clE[y] - CL_RIGHT_EXTRA; return (b.x + b.w < e ? b.x + b.w : e) - 12; }  /* text ends here */
static char clLabels[CLUSTER_MAX][32];

static const char *cl_label(int k, char *out) {
    out[0] = 0;
    switch (k) {
    case CL_BOOST:   u_app(out, 32, units.psi ? "BOOST PSI" : "BOOST BAR"); break;
    case CL_OIL:     u_app(out, 32, units.fahrenheit ? "OIL \xb0" "F" : "OIL \xb0" "C"); break;
    case CL_COOLANT: u_app(out, 32, units.fahrenheit ? "COOLANT \xb0" "F" : "COOLANT \xb0" "C"); break;
    case CL_IAT:     u_app(out, 32, units.fahrenheit ? "INTAKE \xb0" "F" : "INTAKE \xb0" "C"); break;
    case CL_KNOCK:   u_app(out, 32, "KNOCK \xb0"); break;
    case CL_LAMBDA:  u_app(out, 32, units.afr ? "AFR" : "LAMBDA"); break;
    case CL_RPM:     u_app(out, 32, "RPM"); break;
    case CL_TIMING:  u_app(out, 32, "TIMING \xb0"); break;
    case CL_SPEED:   u_app(out, 32, "SPEED "); u_app(out, 32, u_speedName()); break;
    case CL_PEDAL:   u_app(out, 32, "PEDAL %"); break;
    case CL_ETHANOL: u_app(out, 32, "ETHANOL %"); break;
    case CL_POWER:   u_app(out, 32, "WHEEL "); u_app(out, 32, u_powerName()); break;
    }
    return out;
}

/* value text and colour for one item (warnings use the metric values, as on the main page) */
static void cl_value(int k, char *s, int *col) {
    s[0] = 0; *col = C_WHITE;
    double v = 0; int dec = 0;
    switch (k) {
    case CL_BOOST:   v = live.boostBar;
                     if (units.psi) { v = u_boost(v); dec = (!u_isnan(v) && v < -0.05) ? 0 : 1; } else dec = (!u_isnan(v) && v < -0.005) ? 1 : 2;
                     break;
    case CL_OIL:     v = u_temp(live.oil); if (live.oil > 130) *col = C_RED; break;
    case CL_COOLANT: v = u_temp(live.coolant); if (live.coolant > 110) *col = C_RED; break;
    case CL_IAT:     v = u_temp(live.iat); if (live.iat > 60) *col = C_AMBER; break;
    case CL_KNOCK:   v = live.knock; dec = 1; if (!u_isnan(v) && v < -2.9) *col = C_RED; break;
    case CL_LAMBDA:  v = u_lambda(live.lambda, live.ethanol); dec = units.afr ? 1 : 2;
                     if (!u_isnan(live.lambda) && live.rpm > 300) *col = (live.lambda < 0.75 || live.lambda > 1.05) ? C_AMBER : C_GREEN;
                     break;
    case CL_RPM:     v = live.rpm; break;
    case CL_TIMING:  v = live.timing; dec = 1; break;
    case CL_SPEED:   v = u_speed(live.speedKmh); break;
    case CL_PEDAL:   v = live.pedal; break;
    case CL_ETHANOL: v = live.ethanol; break;
    case CL_POWER:   v = perf.inPull ? perf.whpLive : perf.whpPeak; if (perf.inPull) *col = C_AMBER; break;
    }
    u_appf(s, 24, v, dec);
    if (u_isnan(v)) *col = C_DIM;
}

static void cl_tile_bg(Box b, const char *label) {
    rrect(b.x, b.y, b.w, b.h, 12, C_EDGE);
    rrect(b.x + 1, b.y + 1, b.w - 2, b.h - 2, 11, C_TILE);
    if (label) text(&F_LABEL, label, clLeft(b, b.y + 24), b.y + 24, C_LABEL, 0);
}
static void cluster_bg(void) {
    {   /* fit the circle: f(R) = sqrt(R^2 - 20^2) - sqrt(R^2 - 300^2) = bottom - top */
        double want = clusterEdgeBottom - clusterEdgeTop, lo = 301, hi = 100000, R = 0;
        if (want > 0.5 && want < 280) {
            for (int it = 0; it < 80; it++) {
                double m = (lo + hi) / 2, f = u_sqrt(m * m - 400) - u_sqrt(m * m - 90000);
                if (f > want) lo = m; else hi = m;
            }
            R = (lo + hi) / 2;
        }
        double cx = clusterEdgeBottom - (R > 0 ? u_sqrt(R * R - 400) : 0);
        for (int y = 0; y < CL_H; y++) {
            double dy = y - 300.0;
            double e = R > 0 ? cx + u_sqrt(R * R - dy * dy) : clusterEdgeTop + (clusterEdgeBottom - clusterEdgeTop) * y / 280.0;
            clE[y] = (short)(e < 0 ? 0 : (e > 330 ? 330 : e + 0.5));
        }
    }
    tgt = bgCluster;
    rect(0, 0, FB_W, CL_H, C_BG);
    if (nCluster > 0) cl_tile_bg(CL_BIG, cl_label(clusterList[0], clLabels[0]));
    for (int i = 1; i < nCluster; i++) cl_tile_bg(clTile(i - 1), cl_label(clusterList[i], clLabels[i]));
    /* cut everything to the space between the rings, with a border along the curve */
    for (int y = 0; y < CL_H; y++) {
        int e = clE[y];
        int inTile = 0;                                   /* is there a tile on this row at the edge? */
        unsigned char *row = bgCluster + y * FB_W * 3;
        if (e > 0 && e < FB_W / 2) inTile = row[(e + 2) * 3] != (unsigned char)(C_BG >> 16) || row[(e + 2) * 3 + 1] != (unsigned char)(C_BG >> 8);
        rect(0, y, e, 1, C_BG);
        int er = e + CL_RIGHT_EXTRA;
        rect(FB_W - er, y, er, 1, C_BG);
        if (inTile) { rect(e, y, 1, 1, C_EDGE); rect(FB_W - er - 1, y, 1, 1, C_EDGE); }
    }
    if (nCluster > 0 && clusterList[0] == CL_BOOST) {           /* boost bar: full width, ends follow the rings */
        for (int y = CL_BAR_Y0; y < CL_BAR_Y1; y++) rect(clBarL(y), y, clBarR(y) - clBarL(y), 1, C_TRACK);
        int l = clBarL(CL_BAR_YM), r = clBarR(CL_BAR_YM), nt = units.psi ? 9 : 6;
        for (int k = 0; k <= nt; k++) {
            int major = units.psi ? (k % 3) == 0 : (k % 2) == 0;
            rect(l + (r - l) * k / nt, CL_BAR_Y1 + 3, 1, major ? 6 : 3, major ? C_LABEL : C_DIM);
        }
        text(&F_LABEL, units.psi ? "-15" : "-1", l, CL_BAR_Y1 + 23, C_LABEL, 0);
        text(&F_LABEL, "0", l + (int)((r - l) * barToFrac(0) + 0.5), CL_BAR_Y1 + 23, C_LABEL, 1);
        text(&F_LABEL, units.psi ? "+30" : "+2", r, CL_BAR_Y1 + 23, C_LABEL, 2);
    }
}

void render_cluster(void) {
    for (int i = 0; i < FB_W * CL_H * 3; i += 4) *(unsigned *)(fb + i) = *(const unsigned *)(bgCluster + i);
    char s[32]; int col;
    if (nCluster <= 0) return;
    int k0 = clusterList[0];
    cl_value(k0, s, &col);
    text(&F_BIG, s, 400, k0 == CL_BOOST ? 92 : 118, col, 1);
    if (k0 == CL_BOOST) {
        double b = live.boostBar;
        if (!u_isnan(b) && b > peakBoost) peakBoost = b;
        if (!u_isnan(b)) {                                 /* fill from 0: vacuum left (blue), boost right */
            int l0 = clBarL(CL_BAR_YM), r0 = clBarR(CL_BAR_YM);
            int xz = l0 + (int)((r0 - l0) * barToFrac(0) + 0.5), xv = l0 + (int)((r0 - l0) * barToFrac(b) + 0.5);
            int fc = b < 0 ? C_BLUE : lerpColor(C_GREEN, C_AMBER, clamp01(b / B_MAX));
            int xa = xv < xz ? xv : xz, xb = xv < xz ? xz : xv;
            for (int y = CL_BAR_Y0; y < CL_BAR_Y1; y++) {
                int a2 = xa < clBarL(y) ? clBarL(y) : xa, b2 = xb > clBarR(y) ? clBarR(y) : xb;
                if (b2 > a2) rect(a2, y, b2 - a2, 1, fc);
            }
        }
        if (peakBoost > -9) {
            int l = clBarL(CL_BAR_YM), r = clBarR(CL_BAR_YM);
            rect(l + (int)((r - l) * barToFrac(peakBoost) + 0.5) - 1, CL_BAR_Y0 - 5, 3, CL_BAR_Y1 - CL_BAR_Y0 + 10, C_WHITE);
        }
        char m[32] = "MAX "; if (peakBoost > -9) u_appf(m, 32, u_boost(peakBoost), units.psi ? 1 : 2); else u_app(m, 32, "--");
        text(&F_LABEL, m, clRight(CL_BIG, CL_BIG.y + 24), CL_BIG.y + 24, C_AMBER, 2);
    }
    for (int i = 1; i < nCluster; i++) {
        Box b = clTile(i - 1);
        cl_value(clusterList[i], s, &col);
        int base = b.h > 100 ? b.y + b.h / 2 + 30 : b.y + 58;
        text(&F_VALUE, s, clRight(b, base - 20), base, col, 2);
    }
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
    /* dyno page */
    tgt = bgDyno;
    rect(0, 0, FB_W, FB_H, C_BG);
    rect(0, 0, FB_W, 40, C_HEAD);
    text(&F_SMALL, "DS1", 16, 28, C_WHITE, 0);
    text(&F_LABEL, "DYNO", 16 + textW(&F_SMALL, "DS1") + 10, 27, C_LABEL, 0);
    static char pl[32]; pl[0] = 0; u_app(pl, 32, "WHEEL "); u_app(pl, 32, u_powerName()); u_app(pl, 32, " / RPM");
    tile_bg(D_GRAPH, pl);
    tile_bg(D_BOT[0], "LAST PULL"); tile_bg(D_BOT[1], "BEST PULL"); tile_bg(D_BOT[2], "LAST PULL BOOST");
    /* runs page */
    tgt = bgRuns;
    rect(0, 0, FB_W, FB_H, C_BG);
    rect(0, 0, FB_W, 40, C_HEAD);
    text(&F_SMALL, "DS1", 16, 28, C_WHITE, 0);
    text(&F_LABEL, "RUNS", 16 + textW(&F_SMALL, "DS1") + 10, 27, C_LABEL, 0);
    tile_bg(R_LIST, "LATEST RUNS AND PULLS");
    static char b1[24], b2[24], b3[24];
    b1[0] = 0; u_app(b1, 24, "BEST 0-"); u_appf(b1, 24, units.t1To, 0);
    b2[0] = 0; u_app(b2, 24, "BEST "); u_appf(b2, 24, units.t2From, 0); u_app(b2, 24, "-"); u_appf(b2, 24, units.t2To, 0);
    b3[0] = 0; u_app(b3, 24, "BEST WHEEL "); u_app(b3, 24, u_powerName());
    tile_bg(D_BOT[0], b1); tile_bg(D_BOT[1], b2); tile_bg(D_BOT[2], b3);
    /* codes page */
    tgt = bgCodes;
    rect(0, 0, FB_W, FB_H, C_BG);
    rect(0, 0, FB_W, 40, C_HEAD);
    text(&F_SMALL, "DS1", 16, 28, C_WHITE, 0);
    text(&F_LABEL, "FAULT CODES", 16 + textW(&F_SMALL, "DS1") + 10, 27, C_LABEL, 0);
    tile_bg(C_LIST, "ENGINE FAULT CODES");
    text(&F_LABEL, trig.keys ? "To clear: stand still, press the MMI knob, then press it again within 10 s to confirm."
                             : "To clear: stand still, hold the cruise stalk 3 s, then double-tap it within 10 s.", 24, FB_H - 16, C_DIM, 0);
    cluster_bg();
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


static void header_status(void) {
    char s[48];
    int x = FB_W - 16;
    if (live.connected) {
        s[0] = 0; u_appi(s, 48, live.ds1Fps); u_app(s, 48, "/s");
        int w = textW(&F_LABEL, s);
        text(&F_LABEL, s, x, 26, C_LABEL, 2);
        disc(x - w - 12, 21, 5, C_GREEN);
        x -= w + 26;
        char e[24] = "E"; u_appf(e, 24, live.ethanol, 0); u_app(e, 24, "%");
        text(&F_LABEL, e, x - 8, 26, C_LABEL, 2);
        x -= textW(&F_LABEL, e) + 22;
    } else {
        text(&F_LABEL, "NO DS1 CONNECTION", x, 26, C_RED, 2);
        disc(x - textW(&F_LABEL, "NO DS1 CONNECTION") - 12, 21, 5, C_RED);
        x -= textW(&F_LABEL, "NO DS1 CONNECTION") + 30;
    }
    const char *ls = logger_state();
    if (ls[0] == 'R') { text(&F_LABEL, "REC", x - 8, 26, C_RED, 2); disc(x - 8 - textW(&F_LABEL, "REC") - 10, 21, 4, C_RED); }
    else if (ls[0]) text(&F_LABEL, ls, x - 8, 26, C_DIM, 2);
    /* page dots */
    if (nPages > 1) for (int i = 0; i < nPages; i++) disc(196 + i * 16, 21, 3.5, i == curPage ? C_WHITE : C_DIM);
}

void render_frame(int screenFps) {
    for (int i = 0; i < FB_W * FB_H * 3; i += 4) {     /* fast copy of the cached background */
        *(unsigned *)(fb + i) = *(const unsigned *)(bg + i);
    }
    char s[48];
    header_status();
    (void)screenFps;
    s[0] = 0;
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


/* ======================= dyno and runs pages ======================= */
static void copy_bg(const unsigned char *src) {
    for (int i = 0; i < FB_W * FB_H * 3; i += 4) *(unsigned *)(fb + i) = *(const unsigned *)(src + i);
}
/* anti-aliased thick line: discs stamped along the segment */
static void line(double x0, double y0, double x1, double y1, double w, int rgb) {
    double dx = x1 - x0, dy = y1 - y0, len = u_sqrt(dx * dx + dy * dy);
    int n = (int)(len * 1.5) + 1;
    for (int i = 0; i <= n; i++) { double f = (double)i / n; disc(x0 + dx * f, y0 + dy * f, w / 2, rgb); }
}
static void hline(int x0, int x1, int y, int rgb) { rect(x0, y, x1 - x0, 1, rgb); }
static void vline(int x, int y0, int y1, int rgb) { rect(x, y0, 1, y1 - y0, rgb); }
static void power_tile(Box b, double hp, double rpm, int rgb) {
    char s[32] = ""; u_appf(s, 32, u_power(hp), 0); value(b, s, u_isnan(hp) ? C_DIM : rgb, 76);
    char t[40] = ""; if (!u_isnan(rpm)) { u_app(t, 40, "@ "); u_appf(t, 40, rpm, 0); u_app(t, 40, " RPM"); }
    sub(b, t, C_LABEL);
}
static void curve(const double *bin, int lo, int hi, double x0, double x1, double y0, double y1, double top, double w, int rgb) {
    double px = -1, py = -1; int gap = 0;
    for (int i = lo; i < hi && i < DYNO_BINS; i++) {
        if (u_isnan(bin[i])) { if (++gap > 3) px = -1; continue; }
        gap = 0;
        double x = x0 + (i * 100.0 + 50 - lo * 100.0) / ((hi - lo) * 100.0) * (x1 - x0);
        double y = y1 - clamp01(u_power(bin[i]) / top) * (y1 - y0);
        if (px >= 0) line(px, py, x, y, w, rgb); else disc(x, y, w / 2, rgb);
        px = x; py = y;
    }
}
static void render_dyno(void) {
    copy_bg(bgDyno);
    header_status();
    Box g = D_GRAPH;
    double x0 = g.x + 64, x1 = g.x + g.w - 24, y0 = g.y + 48, y1 = g.y + g.h - 40;
    /* scale from the data: rpm range in 1000s, power in round steps */
    int lo = DYNO_BINS, hi = 0; double mx = 0;
    for (int i = 0; i < DYNO_BINS; i++) {
        double a = perf.lastBin[i], b = perf.bestBin[i];
        if (!u_isnan(a) || !u_isnan(b)) { if (i < lo) lo = i; if (i > hi) hi = i; }
        if (!u_isnan(a) && u_power(a) > mx) mx = u_power(a);
        if (!u_isnan(b) && u_power(b) > mx) mx = u_power(b);
    }
    int have = hi >= lo;
    if (!have) { lo = 10; hi = 70; mx = 400; }
    lo = (lo / 10) * 10; hi = ((hi + 10) / 10) * 10;
    if (hi - lo < 30) { lo = hi - 30; if (lo < 10) { lo = 10; hi = 40; } }   /* at least 3000 rpm wide */
    if (hi > DYNO_BINS) hi = DYNO_BINS;
    double step = mx > 600 ? 200 : (mx > 250 ? 100 : 50);
    double top = step; while (top < mx * 1.08) top += step;
    /* grid */
    char s[48];
    for (double v = 0; v <= top + 0.1; v += step) {
        int y = (int)(y1 - v / top * (y1 - y0));
        hline((int)x0, (int)x1, y, v == 0 ? C_EDGE : C_TRACK);
        s[0] = 0; u_appf(s, 48, v, 0); text(&F_LABEL, s, (int)x0 - 10, y + 5, C_LABEL, 2);
    }
    for (int r = lo; r <= hi; r += 10) {
        int x = (int)(x0 + (double)(r - lo) / (hi - lo) * (x1 - x0));
        vline(x, (int)y0, (int)y1, C_TRACK);
        s[0] = 0; u_appi(s, 48, r * 100); text(&F_LABEL, s, x, (int)y1 + 22, C_LABEL, 1);
    }
    if (!have) {
        text(&F_SMALL, "No pull yet", (int)((x0 + x1) / 2), (int)((y0 + y1) / 2) - 6, C_WHITE, 1);
        text(&F_LABEL, "Full throttle (pedal over 85 %) through the rev range in one gear",
             (int)((x0 + x1) / 2), (int)((y0 + y1) / 2) + 22, C_LABEL, 1);
    } else {
        if (perf.pulls > 1) curve(perf.bestBin, lo, hi, x0, x1, y0, y1, top, 3.0, C_BLUE);
        curve(perf.lastBin, lo, hi, x0, x1, y0, y1, top, 3.5, C_ORANGE);
        /* live pull: draw nothing extra; the curve appears when the pull ends */
    }
    /* legend */
    int lx = g.x + g.w - 16;
    if (perf.pulls > 1) {
        s[0] = 0; u_app(s, 48, "BEST "); u_appf(s, 48, u_power(perf.bestPeak), 0);
        text(&F_LABEL, s, lx, g.y + 24, C_BLUE, 2); lx -= textW(&F_LABEL, s) + 12; disc(lx, g.y + 19, 4, C_BLUE); lx -= 20;
    }
    if (perf.pulls > 0) {
        s[0] = 0; u_app(s, 48, "LAST "); u_appf(s, 48, u_power(perf.lastPeak), 0);
        text(&F_LABEL, s, lx, g.y + 24, C_ORANGE, 2); lx -= textW(&F_LABEL, s) + 12; disc(lx, g.y + 19, 4, C_ORANGE);
    }
    if (perf.inPull) badge((Box){ g.x, g.y, g.w / 2 + 60, g.h }, "PULL", C_AMBER);
    else if (perf.pulls > 0 && perf.lastSpinPct > SPIN_WARN_PCT)
        text(&F_LABEL, "WHEELSPIN - NOT USED AS BEST", g.x + 14 + textW(&F_LABEL, "WHEEL HP / RPM") + 18, g.y + 24, C_AMBER, 0);
    /* tiles */
    power_tile(D_BOT[0], perf.lastPeak, perf.lastPeakRpm, C_ORANGE);
    power_tile(D_BOT[1], perf.bestPeak, perf.bestPeakRpm, C_BLUE);
    Box b = D_BOT[2];
    s[0] = 0; u_appf(s, 48, u_boost(perf.lastBoost), units.psi ? 1 : 2); value(b, s, u_isnan(perf.lastBoost) ? C_DIM : C_WHITE, 76);
    char t[48] = "";
    if (!u_isnan(perf.lastFrom)) {
        u_appf(t, 48, u_speed(perf.lastFrom), 0); u_app(t, 48, "-"); u_appf(t, 48, u_speed(perf.lastTo), 0);
        u_app(t, 48, " "); u_app(t, 48, u_speedName()); u_app(t, 48, units.psi ? ", PSI" : ", BAR");
    }
    sub(b, t, C_LABEL);
}
static void render_runs(void) {
    copy_bg(bgRuns);
    header_status();
    Box g = R_LIST;
    if (perf.histN == 0) {
        text(&F_SMALL, "No runs yet", g.x + g.w / 2, g.y + g.h / 2 - 6, C_WHITE, 1);
        text(&F_LABEL, "Timer runs and full-throttle pulls appear here", g.x + g.w / 2, g.y + g.h / 2 + 22, C_LABEL, 1);
    }
    for (int i = 0; i < perf.histN; i++) {
        int y = g.y + 68 + i * 32;
        if (y > g.y + g.h - 12) break;
        text(&F_SMALL, perf.hist[i], g.x + 18, y, i == 0 ? C_WHITE : C_LABEL, 0);
        if (perf.histBest[i]) text(&F_LABEL, "NEW BEST", g.x + g.w - 18, y - 2, C_GREEN, 2);
        if (i < perf.histN - 1) hline(g.x + 14, g.x + g.w - 14, y + 13, C_TRACK);
    }
    char s[32];
    s[0] = 0; u_appf(s, 32, perf.best100, 2); value(D_BOT[0], s, u_isnan(perf.best100) ? C_DIM : C_WHITE, 76);
    sub(D_BOT[0], u_isnan(perf.last100) ? "" : "SECONDS", C_LABEL);
    s[0] = 0; u_appf(s, 32, perf.best200, 2); value(D_BOT[1], s, u_isnan(perf.best200) ? C_DIM : C_WHITE, 76);
    sub(D_BOT[1], u_isnan(perf.last200) ? "" : "SECONDS", C_LABEL);
    power_tile(D_BOT[2], perf.bestPeak, perf.bestPeakRpm, C_WHITE);
}
static void render_codes(void) {
    copy_bg(bgCodes);
    header_status();
    Box g = C_LIST;
    char s[96];
    if (dtc.ecu[0]) { s[0] = 0; u_app(s, 96, "ECU "); u_app(s, 96, dtc.ecu); text(&F_LABEL, s, g.x + g.w - 16, g.y + 24, C_LABEL, 2); }
    int cx = g.x + g.w / 2, cy = g.y + g.h / 2;
    const char *big = 0, *small = 0; int col = C_WHITE;
    if (dtc.armed) {
        long left = 10 - (plat_ms() - dtc.tArm) / 1000; if (left < 0) left = 0;
        rrect(g.x + 40, cy - 70, g.w - 80, 130, 12, 0x3a1414);
        text(&F_VALUE, "CLEAR ALL FAULT CODES?", cx, cy - 12, C_RED, 1);
        s[0] = 0; u_app(s, 96, trig.keys ? "Press the knob again to confirm  (" : "Double-tap the cruise stalk to confirm  ("); u_appi(s, 96, (int)left); u_app(s, 96, " s)");
        text(&F_SMALL, s, cx, cy + 30, C_WHITE, 1);
        return;
    }
    switch (dtc.state) {
    case DTC_NONE:     big = "Opening this page reads the codes"; small = "Standing still, DS1 connected"; break;
    case DTC_MOVING:   big = "Stop the car to read fault codes"; small = "Reading pauses the live data for a few seconds"; col = C_AMBER; break;
    case DTC_NOSCRIPT: big = "No read-codes script for this ECU"; small = "The DS1 does not list one in its files"; col = C_AMBER; break;
    case DTC_FAILED:   big = "Reading failed"; small = dtc.status; col = C_RED; break;
    case DTC_STOPPING: case DTC_READING: {
        big = dtc.op == 1 ? "Clearing fault codes..." : "Reading fault codes...";
        static char el[64]; el[0] = 0; u_appi(el, 64, (int)((plat_ms() - dtc.tStart) / 1000)); u_app(el, 64, " s   ");
        u_app(el, 64, dtc.status); small = el; break; }
    case DTC_DONE:
        if (dtc.n == 0) { big = dtc.cleared ? "Codes cleared - none reported now" : "No fault codes reported"; small = dtc.status; col = C_GREEN; }
        break;
    }
    if (big) {
        text(&F_SMALL, big, cx, cy - 6, col, 1);
        if (small && small[0]) text(&F_LABEL, small, cx, cy + 22, C_LABEL, 1);
        if (dtc.question[0]) { s[0] = 0; u_app(s, 96, "DS1 asks: "); u_app(s, 96, dtc.question); text(&F_LABEL, s, cx, cy + 50, C_AMBER, 1); }
        return;
    }
    /* list: two columns of codes */
    s[0] = 0; u_appi(s, 96, dtc.n); u_app(s, 96, dtc.n == 1 ? " CODE" : " CODES"); u_app(s, 96, dtc.n >= DTC_MAX ? " (FIRST 24)" : "");
    if (dtc.cleared) u_app(s, 96, " AFTER CLEARING");
    text(&F_LABEL, s, g.x + 14 + textW(&F_LABEL, "ENGINE FAULT CODES") + 16, g.y + 24, C_AMBER, 0);
    for (int i = 0; i < dtc.n; i++) {
        int colx = i < 12 ? g.x + 24 : g.x + g.w / 2 + 12, row = i % 12;
        int y = g.y + 66 + row * 28;
        text(&F_SMALL, dtc.code[i], colx, y, C_WHITE, 0);
        text(&F_LABEL, dtc.vag[i] ? "VAG" : "OBD", colx + g.w / 2 - 60, y - 2, C_DIM, 2);
    }
}

void render_page(int page, int screenFps) {
    int k = pageList[page < 0 || page >= nPages ? 0 : page];
    curPage = page;
    if (k == PAGE_DYNO) render_dyno();
    else if (k == PAGE_RUNS) render_runs();
    else if (k == PAGE_CODES) render_codes();
    else render_frame(screenFps);
}
