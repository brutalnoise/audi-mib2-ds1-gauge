/* Performance timers (0-100, 100-200 km/h) and wheel-horsepower estimate.
 * Fed from every fast-raster DS1 frame (~80 per second) with the DS1's own
 * millisecond timestamp, so timing does not depend on the screen frame rate.
 * Speed crossings are interpolated between samples. */
#include "core.h"

Perf perf;

#define HIST 64
static double hT[HIST], hV[HIST];     /* time (s), speed (m/s) */
static int hN = 0, hPos = 0;
static double lastT = -1, lastKmh = 0, stillSince = -1;
static double t100, max100, t200, max200;
static int pedalWasLow = 1;
static double pullStartKmh, pullMaxBoost;

static void append_result(double from, double to, double secs) {
    char l[200] = ""; u_appf(l, 200, from, 0); u_app(l, 200, "-"); u_appf(l, 200, to, 0); u_app(l, 200, " ");
    u_app(l, 200, units.mph ? "mph " : "km/h ");
    u_appf(l, 200, secs, 2); u_app(l, 200, " s");
    if (!u_isnan(perf.whpPeak) && perf.whpPeak > 0) { u_app(l, 200, ", peak "); u_appf(l, 200, perf.whpPeak, 0); u_app(l, 200, " whp"); }
    u_app(l, 200, ", mass "); u_appf(l, 200, perf.massKg, 0); u_app(l, 200, " kg");
    plat_append(l); plat_log(l);
}

void perf_init(void) {
    double n = u_nan();
    perf.state100 = perf.state200 = 0;
    perf.run100 = perf.run200 = 0;
    perf.last100 = perf.best100 = perf.last200 = perf.best200 = n;
    perf.whpLive = perf.whpPeak = perf.whpPeakRpm = n;
    perf.inPull = 0;
    perf.massKg = 2035;      /* S6 Avant C7.5 kerb weight ~1960 kg + 75 kg driver; edit in ds1gauge.cfg */
    perf.cda = 0.70;         /* drag coefficient x frontal area, m^2 (estimate) */
    perf.crr = 0.012;        /* rolling resistance coefficient */
    perf.whpFactor = 1.0;
    hN = hPos = 0; lastT = -1;
}

/* time when speed crossed 'target' between previous and current sample */
static double cross(double t0, double v0, double t1, double v1, double target) {
    if (v1 == v0) return t1;
    double f = (target - v0) / (v1 - v0);
    if (f < 0) f = 0; if (f > 1) f = 1;
    return t0 + f * (t1 - t0);
}

/* least-squares acceleration (m/s^2) over the last 'win' seconds; *vmid gets
 * the mean speed of the same window so power uses matching speed (no lag bias) */
static double accel(double now, double win, double *vmid) {
    double st = 0, sv = 0, stt = 0, stv = 0; int n = 0;
    for (int i = 0; i < hN; i++) {
        int k = (hPos - 1 - i + HIST) % HIST;
        double dt = hT[k] - now;
        if (dt < -win) break;
        st += dt; sv += hV[k]; stt += dt * dt; stv += dt * hV[k]; n++;
    }
    if (n < 6) return u_nan();
    *vmid = sv / n;
    double den = n * stt - st * st;
    if (den <= 1e-9) return u_nan();
    return (n * stv - st * sv) / den;
}

void perf_sample(double t, double kmh, double pedal, double rpm, double boostBar) {
    if (u_isnan(kmh)) return;
    if (lastT >= 0 && (t < lastT - 1.0 || t - lastT > 2.0)) { hN = 0; lastT = -1; }   /* timestamp reset / gap */
    double prevT = lastT, prevKmh = lastKmh;
    hT[hPos] = t; hV[hPos] = kmh / 3.6; hPos = (hPos + 1) % HIST; if (hN < HIST) hN++;
    lastT = t; lastKmh = kmh;
    if (prevT < 0) return;

    /* timer targets in km/h (set in the display unit: 0-100 / 100-200 km/h or 0-60 / 60-130 mph) */
    double T1 = u_kmh(units.t1To), T2a = u_kmh(units.t2From), T2b = u_kmh(units.t2To), ARM = T2a - 5;

    /* ---------- timer 1: standstill to T1 ---------- */
    if (kmh < 0.5) { if (stillSince < 0) stillSince = t; } else stillSince = -1;
    int still = stillSince >= 0 && t - stillSince > 0.3;
    switch (perf.state100) {
    case 0: case 3: if (still) perf.state100 = 1; break;
    case 1:
        if (kmh >= 0.8) { t100 = cross(prevT, prevKmh, t, kmh, 0.3); max100 = kmh; perf.state100 = 2; perf.run100 = t - t100; }
        break;
    case 2:
        if (kmh > max100) max100 = kmh;
        perf.run100 = t - t100;
        if (kmh >= T1) {
            double r = cross(prevT, prevKmh, t, kmh, T1) - t100;
            perf.last100 = r;
            if (u_isnan(perf.best100) || r < perf.best100) perf.best100 = r;
            perf.state100 = 3; append_result(0, units.t1To, r);
        } else if (kmh < max100 - 8 || perf.run100 > 20) perf.state100 = still ? 1 : 0;
        break;
    }

    /* ---------- timer 2: T2a to T2b ---------- */
    switch (perf.state200) {
    case 0: case 3: if (kmh < ARM) perf.state200 = 1; break;
    case 1:
        if (prevKmh < T2a && kmh >= T2a) { t200 = cross(prevT, prevKmh, t, kmh, T2a); max200 = kmh; perf.state200 = 2; perf.run200 = t - t200; }
        break;
    case 2:
        if (kmh > max200) max200 = kmh;
        perf.run200 = t - t200;
        if (kmh >= T2b) {
            double r = cross(prevT, prevKmh, t, kmh, T2b) - t200;
            perf.last200 = r;
            if (u_isnan(perf.best200) || r < perf.best200) perf.best200 = r;
            perf.state200 = 3; append_result(units.t2From, units.t2To, r);
        } else if (kmh < max200 - 8 || perf.run200 > 40) perf.state200 = kmh < ARM ? 1 : 0;
        break;
    }

    /* ---------- wheel horsepower during full-throttle pulls ---------- */
    if (!u_isnan(pedal)) {
        if (!perf.inPull && pedal >= 85 && pedalWasLow) {
            perf.inPull = 1; perf.whpPeak = u_nan(); perf.whpPeakRpm = u_nan(); perf.whpLive = u_nan();
            pullStartKmh = kmh; pullMaxBoost = -9;
        }
        if (pedal < 60) {
            if (perf.inPull) {
                perf.inPull = 0; perf.whpLive = u_nan();
                if (!u_isnan(perf.whpPeak) && kmh - pullStartKmh > 15) {
                    char l[200] = "pull "; u_appf(l, 200, u_speed(pullStartKmh), 0); u_app(l, 200, "-");
                    u_appf(l, 200, u_speed(kmh), 0); u_app(l, 200, units.mph ? " mph: peak " : " km/h: peak "); u_appf(l, 200, perf.whpPeak, 0);
                    u_app(l, 200, " whp @ "); u_appf(l, 200, perf.whpPeakRpm, 0); u_app(l, 200, " rpm, max boost ");
                    u_appf(l, 200, u_boost(pullMaxBoost), units.psi ? 1 : 2); u_app(l, 200, units.psi ? " psi, mass " : " bar, mass ");
                    u_appf(l, 200, perf.massKg, 0); u_app(l, 200, " kg");
                    plat_append(l); plat_log(l);
                }
            }
            pedalWasLow = 1;
        } else if (pedal >= 85) pedalWasLow = 0;
    }
    if (perf.inPull) {
        if (!u_isnan(boostBar) && boostBar > pullMaxBoost) pullMaxBoost = boostBar;
        double v = kmh / 3.6;
        double a = accel(t, 0.35, &v);
        if (!u_isnan(a) && kmh > 15 && a > 0.3) {
            double m = perf.massKg;
            double force = m * a + 0.5 * 1.204 * perf.cda * v * v + perf.crr * m * 9.81;
            double hp = force * v / 745.7 * perf.whpFactor;
            perf.whpLive = u_isnan(perf.whpLive) ? hp : perf.whpLive * 0.7 + hp * 0.3;
            if (u_isnan(perf.whpPeak) || perf.whpLive > perf.whpPeak) { perf.whpPeak = perf.whpLive; perf.whpPeakRpm = rpm; }
        }
    }
}
