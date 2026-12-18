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
static double curBin[DYNO_BINS];

/* ---- robust power estimate ----
 * Wheel speed is the only speed we have, and with quattro all four wheels can spin together,
 * so wheelspin cannot be seen by comparing wheels. It shows instead as acceleration far above
 * the recent trend. Samples are dropped (1) during a gear shift and 0.5 s after it (rpm falling),
 * (2) when the acceleration is well above the median of the last 1.5 s, or physically impossible.
 * The peak only counts power held for 0.5 s (the lowest value in that half second). */
#define PH 128
static double pT[PH], pHp[PH], pA[PH]; static int pN, pPos;    /* accepted samples */
static double lastRpm = -1, lastRpmT = -1, shiftUntil = -1;
static int spinSamples, goodSamples;
static double heldPeak, heldPeakRpm;

static double median_recent_a(double now, double win) {
    double v[PH]; int n = 0;
    for (int i = 0; i < pN; i++) { int k = (pPos - 1 - i + PH) % PH; if (now - pT[k] > win) break; v[n++] = pA[k]; }
    if (n < 8) return u_nan();
    for (int i = 1; i < n; i++) { double x = v[i]; int j = i - 1; while (j >= 0 && v[j] > x) { v[j + 1] = v[j]; j--; } v[j + 1] = x; }
    return v[n / 2];
}
/* lowest accepted power in the last 'win' seconds, if the samples cover it without gaps */
static double held_power(double now, double win) {
    double lo = u_nan(), prev = now, first = now; int n = 0;
    for (int i = 0; i < pN; i++) {
        int k = (pPos - 1 - i + PH) % PH;
        if (now - pT[k] > win) break;
        if (prev - pT[k] > 0.12) return u_nan();                      /* gap: a dropped stretch */
        prev = first = pT[k]; n++;
        if (u_isnan(lo) || pHp[k] < lo) lo = pHp[k];
    }
    return (n >= 8 && now - first >= win * 0.8) ? lo : u_nan();
}
int perf_spin_pct(void) { int t = spinSamples + goodSamples; return t ? (spinSamples * 100 + t / 2) / t : 0; }

/* newest first, for the RUNS page */
static void hist_add(const char *text, int best) {
    int n = perf.histN < HIST_N ? perf.histN + 1 : HIST_N;
    for (int i = n - 1; i > 0; i--) { u_cpy(perf.hist[i], perf.hist[i - 1], 64); perf.histBest[i] = perf.histBest[i - 1]; }
    u_cpy(perf.hist[0], text, 64); perf.histBest[0] = best; perf.histN = n;
}

static void append_result(double from, double to, double secs, int best) {
    char h[64] = ""; u_appf(h, 64, from, 0); u_app(h, 64, "-"); u_appf(h, 64, to, 0);
    u_app(h, 64, units.mph ? " mph   " : " km/h   "); u_appf(h, 64, secs, 2); u_app(h, 64, " s");
    hist_add(h, best);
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
    for (int i = 0; i < DYNO_BINS; i++) perf.lastBin[i] = perf.bestBin[i] = curBin[i] = n;
    perf.lastPeak = perf.lastPeakRpm = perf.lastBoost = perf.lastFrom = perf.lastTo = n;
    perf.bestPeak = perf.bestPeakRpm = perf.bestBoost = n;
    perf.pulls = 0; perf.histN = 0; perf.lastSpinPct = 0;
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
            perf.state100 = 3; append_result(0, units.t1To, r, r == perf.best100);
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
            perf.state200 = 3; append_result(units.t2From, units.t2To, r, r == perf.best200);
        } else if (kmh < max200 - 8 || perf.run200 > 40) perf.state200 = kmh < ARM ? 1 : 0;
        break;
    }

    /* ---------- wheel horsepower during full-throttle pulls ---------- */
    if (!u_isnan(pedal)) {
        if (!perf.inPull && pedal >= 85 && pedalWasLow) {
            perf.inPull = 1; perf.whpPeak = u_nan(); perf.whpPeakRpm = u_nan(); perf.whpLive = u_nan();
            pN = pPos = 0; spinSamples = goodSamples = 0; heldPeak = heldPeakRpm = u_nan(); shiftUntil = -1;
            pullStartKmh = kmh; pullMaxBoost = -9;
            for (int i = 0; i < DYNO_BINS; i++) curBin[i] = u_nan();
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
                    if (perf_spin_pct() > 0) { u_app(l, 200, ", wheelspin "); u_appi(l, 200, perf_spin_pct()); u_app(l, 200, "% of samples dropped"); }
                    plat_append(l); plat_log(l);
                    /* dyno: keep this pull as "last", and as "best" when its peak is the highest */
                    for (int i = 0; i < DYNO_BINS; i++) perf.lastBin[i] = curBin[i];
                    perf.lastPeak = perf.whpPeak; perf.lastPeakRpm = perf.whpPeakRpm; perf.lastBoost = pullMaxBoost;
                    perf.lastFrom = pullStartKmh; perf.lastTo = kmh; perf.pulls++;
                    perf.lastSpinPct = perf_spin_pct();
                    int spun = perf.lastSpinPct > SPIN_WARN_PCT;
                    int best = !spun && !u_isnan(perf.whpPeak) && (u_isnan(perf.bestPeak) || perf.whpPeak > perf.bestPeak);
                    if (best) {
                        for (int i = 0; i < DYNO_BINS; i++) perf.bestBin[i] = curBin[i];
                        perf.bestPeak = perf.whpPeak; perf.bestPeakRpm = perf.whpPeakRpm; perf.bestBoost = pullMaxBoost;
                    }
                    char h[64] = "Pull "; u_appf(h, 64, u_speed(pullStartKmh), 0); u_app(h, 64, "-");
                    u_appf(h, 64, u_speed(kmh), 0); u_app(h, 64, units.mph ? " mph   " : " km/h   "); u_appf(h, 64, u_power(perf.whpPeak), 0);
                    u_app(h, 64, units.power == 2 ? " kW" : (units.power == 1 ? " PS" : " hp")); u_app(h, 64, " @ ");
                    u_appf(h, 64, perf.whpPeakRpm, 0);
                    if (spun) u_app(h, 64, "  SPIN");
                    hist_add(h, best);
                }
            }
            pedalWasLow = 1;
        } else if (pedal >= 85) pedalWasLow = 0;
    }
    /* gear shift: rpm falling fast; drop samples until 0.5 s after it stops falling */
    if (!u_isnan(rpm)) {
        if (lastRpmT >= 0 && t > lastRpmT && (rpm - lastRpm) / (t - lastRpmT) < -1500) shiftUntil = t + 0.5;
        lastRpm = rpm; lastRpmT = t;
    }
    if (perf.inPull) {
        if (!u_isnan(boostBar) && boostBar > pullMaxBoost) pullMaxBoost = boostBar;
        double v = kmh / 3.6;
        double a = accel(t, 0.35, &v);
        if (!u_isnan(a) && kmh > 15 && a > 0.3 && t >= shiftUntil) {
            double med = median_recent_a(t, 1.5);
            /* spike: well above the recent trend, or more than the tyres can do (1.1 g) */
            int spin = a > 10.8 || (!u_isnan(med) && a > med * 1.35 + 0.6);
            if (spin) spinSamples++;
            else {
                goodSamples++;
                double m = perf.massKg;
                double force = m * a + 0.5 * 1.204 * perf.cda * v * v + perf.crr * m * 9.81;
                double hp = force * v / 745.7 * perf.whpFactor;
                pT[pPos] = t; pHp[pPos] = hp; pA[pPos] = a; pPos = (pPos + 1) % PH; if (pN < PH) pN++;
                perf.whpLive = u_isnan(perf.whpLive) ? hp : perf.whpLive * 0.7 + hp * 0.3;
                double held = held_power(t, 0.5);
                if (!u_isnan(held)) {
                    if (u_isnan(heldPeak) || held > heldPeak) { heldPeak = held; heldPeakRpm = rpm; }
                    perf.whpPeak = heldPeak; perf.whpPeakRpm = heldPeakRpm;
                    /* dyno curve: not below 50 km/h, where the tyres (not the engine) limit acceleration */
                    int b = (u_isnan(rpm) || rpm < 1500 || kmh < 50) ? -1 : (int)(rpm / 100);
                    if (b >= 0 && b < DYNO_BINS && (u_isnan(curBin[b]) || held > curBin[b])) curBin[b] = held;
                }
            }
        }
    }
}
