/* Engine and drivetrain health from the live data, plus car data from the keys add-on.
 *
 * Knock hold: during full throttle (pedal >= 85 %) the worst knock correction above
 * knock_min_rpm is remembered with its rpm, and shown for knock_hold_s after the run.
 * Low-rpm corrections are left out on purpose.
 *
 * Clutch slip: in a gear, engine rpm / road speed is a fixed number. Road speed comes from
 * the wheel sensors, so wheelspin moves both together and does not look like slip; a
 * slipping clutch makes the engine run faster than the wheels and the ratio rises.
 * Each gear's normal ratio is learned while cruising (light throttle, steady speed),
 * starting from the S6 C7.5 ratios; under load the gauge shows how far the ratio is above
 * it, in percent. The gear is the ECU's engaged gear (DS1 channel gangi); without it, the
 * one whose learned ratio is nearest, and under load it may then only change upwards.
 *
 * Car data: "oil <level> <warnings> <oilsystem>" and "gps <state> <speed> <height> <sats>
 * <hdop x10>" lines from the add-on (raw values; GPS is logged for calibration), and
 * "clock <y> <m> <d> <h> <mi> <s> <age ms>" from the car's own clock (dated log files).
 *
 * Turbo check: during each full-throttle pull, boost pressure before the throttle for each
 * bank (pvdg1_w / pvdg2_w, one turbo each) is compared with the ECU's target (pvds_w),
 * above 3000 rpm and once the turbos have had 0.8 s to spool, while at least 0.3 bar is
 * asked for. Per pull: mean deviation per bank (actual - target), maximum wastegate duty
 * (tvldste_w). A bank well below target while the wastegate is closing hard points at that
 * turbo or a leak on its side. The last TURBO_N pulls are kept in turbo.txt (data dir). */
#include "core.h"

Health health;
int knockMinRpm = 3000, knockHoldS = 10, shiftRpm = 6400, shiftStartRpm = 5200;
double slipWarnPct = 3.0;
double turboLowBar = 0.07, turboUnderBar = 0.15, turboBankBar = 0.08;
TurboPull turboHist[TURBO_N]; int turboN;
static double tSum, b1Sum, b2Sum, wgMax, rpmLo, rpmHi; static int tN, b2N; static long tWotStart;
static int clk[6], clkHave; static long clkMs;

/* rpm per km/h in each gear, S6 C7.5 7-speed S tronic on the standard wheels (index = gear) */
/* rpm per km/h in each gear, measured on an S6 C7.5 (DL501): the ECU's speed reads about 1.5 %
 * under GPS, which these include. 1st is from the gearbox ratios (rarely above 25 km/h). */
static const double NOMINAL[8] = { 0, 120.0, 70.3, 46.0, 33.5, 25.6, 20.6, 16.9 };
static double base[8];
static int lastGear = 0; static long tGearChange;
static double slipAvg;
static int wotActive; static long tWotEnd;

static void two(char *s, int v) { if (v < 10) u_app(s, 20, "0"); u_appi(s, 20, v); }
static void turbo_line(const TurboPull *p, char *l, int max) {
    u_cpy(l, "T ", max); u_app(l, max, p->when); u_app(l, max, " ");
    u_appf(l, max, p->target, 3); u_app(l, max, " "); u_appf(l, max, p->dev1, 3); u_app(l, max, " ");
    if (u_isnan(p->dev2)) u_app(l, max, "x"); else u_appf(l, max, p->dev2, 3);
    u_app(l, max, " "); u_appf(l, max, p->wgMax, 0); u_app(l, max, " "); u_appf(l, max, p->rpmFrom, 0);
    u_app(l, max, " "); u_appf(l, max, p->rpmTo, 0);
}
static int verdict(const TurboPull *p) {
    double w = p->dev1; if (!u_isnan(p->dev2) && p->dev2 < w) w = p->dev2;
    if (w < -turboUnderBar) return TURBO_UNDER;
    if (w < -turboLowBar) return TURBO_LOW;
    if (!u_isnan(p->dev2) && (p->dev1 - p->dev2 > turboBankBar || p->dev2 - p->dev1 > turboBankBar)) return TURBO_BANKS;
    return TURBO_OK;
}
static void turbo_push(const TurboPull *p) {
    for (int i = TURBO_N - 1; i > 0; i--) turboHist[i] = turboHist[i - 1];
    turboHist[0] = *p; if (turboN < TURBO_N) turboN++;
}
static void turbo_finish(void) {
    TurboPull p;
    double t = tSum / tN;
    p.target = (t - live.ambientHpa) / 1000.0;
    p.dev1 = (b1Sum / tN - t) / 1000.0;
    p.dev2 = b2N >= tN / 2 ? (b2Sum / b2N - t) / 1000.0 : u_nan();
    p.wgMax = wgMax; p.rpmFrom = rpmLo; p.rpmTo = rpmHi;
    int d[6];
    p.when[0] = 0;
    if (core_clock(d)) { u_appi(p.when, 20, d[0]); u_app(p.when, 20, "-"); two(p.when, d[1]); u_app(p.when, 20, "-"); two(p.when, d[2]);
                         u_app(p.when, 20, "_"); two(p.when, d[3]); u_app(p.when, 20, ":"); two(p.when, d[4]); }
    else u_cpy(p.when, "unknown", 20);
    p.verdict = verdict(&p);
    turbo_push(&p);
    char l[120]; turbo_line(&p, l, 120);
    plat_data_append("turbo.txt", l);
    char m[140] = "turbo check: "; u_app(m, 140, l + 2); plat_log(m);
}
/* the saved record: lines "T <when> <target> <dev1> <dev2|x> <wg> <rpm from> <rpm to>", oldest first */
static double fnum(const char **s) {
    while (**s == ' ') (*s)++;
    if (**s == 'x') { (*s)++; return u_nan(); }
    double v = 0, sg = 1, f = 0; if (**s == '-') { sg = -1; (*s)++; }
    while (**s >= '0' && **s <= '9') v = v * 10 + (*(*s)++ - '0');
    if (**s == '.') { (*s)++; double m = 0.1; while (**s >= '0' && **s <= '9') { f += (*(*s)++ - '0') * m; m /= 10; } }
    return sg * (v + f);
}
void health_load(void) {
    static char buf[16384];
    int n = plat_data_read("turbo.txt", buf, sizeof buf);
    if (n <= 0) return;
    const char *p = buf;
    while (*p) {
        const char *e = p; while (*e && *e != '\n') e++;
        if (p[0] == 'T' && p[1] == ' ') {
            TurboPull t; const char *q = p + 2; int k = 0;
            while (*q != ' ' && q < e && k < 19) t.when[k++] = *q++;
            t.when[k] = 0;
            t.target = fnum(&q); t.dev1 = fnum(&q); t.dev2 = fnum(&q); t.wgMax = fnum(&q); t.rpmFrom = fnum(&q); t.rpmTo = fnum(&q);
            t.verdict = verdict(&t);
            turbo_push(&t);
        }
        p = *e ? e + 1 : e;
    }
    char l[64] = "turbo record: "; u_appi(l, 64, turboN); u_app(l, 64, " pulls loaded"); plat_log(l);
}

/* ---- real time: the car's clock (from the add-on) moved on by the time since it arrived ---- */
static int dim(int y, int m) { static const int D[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
    return m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 29 : D[(m - 1) % 12]; }
int core_clock(int *d) {
    if (!clkHave) return plat_clock(d);
    long add = (plat_ms() - clkMs) / 1000;
    int y = clk[0], mo = clk[1], da = clk[2];
    long sec = clk[3] * 3600L + clk[4] * 60 + clk[5] + add;
    while (sec >= 86400) { sec -= 86400; if (++da > dim(y, mo)) { da = 1; if (++mo > 12) { mo = 1; y++; } } }
    d[0] = y; d[1] = mo; d[2] = da; d[3] = (int)(sec / 3600); d[4] = (int)(sec / 60 % 60); d[5] = (int)(sec % 60);
    return 1;
}

/* civil date <-> days since 1970-01-01 (H. Hinnant's algorithm) */
long core_epoch(const int *d) {
    int y = d[0] - (d[1] <= 2); long era = (y >= 0 ? y : y - 399) / 400;
    long yoe = y - era * 400, doy = (153L * (d[1] + (d[1] > 2 ? -3 : 9)) + 2) / 5 + d[2] - 1;
    long days = era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
    return days * 86400 + d[3] * 3600L + d[4] * 60 + d[5];
}
void core_from_epoch(long e, int *d) {
    long z = e / 86400 + 719468, s = e % 86400;
    long era = z / 146097, doe = z - era * 146097, yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long y = yoe + era * 400, doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    int m = (int)(mp < 10 ? mp + 3 : mp - 9);
    d[0] = (int)(y + (m <= 2)); d[1] = m; d[2] = (int)(doy - (153 * mp + 2) / 5 + 1);
    d[3] = (int)(s / 3600); d[4] = (int)(s / 60 % 60); d[5] = (int)(s % 60);
}

void health_init(void) {
    for (int g = 0; g < 8; g++) base[g] = NOMINAL[g];
    health.gear = 0; health.slipPct = u_nan(); health.knockWorst = u_nan(); health.knockShown = 0;
    health.oilLevel = -1; health.oilWarn = -1; health.oilSystem = 0;
    health.batRest = health.batCrank = u_nan();
    health.gpsSpeed = health.gpsHeight = u_nan(); health.gpsSats = -1; health.gpsState = -1;
}

static int nearest_gear(double r, int minGear) {
    int best = 0; double bd = 1e9;
    for (int g = minGear < 1 ? 1 : minGear; g <= 7; g++) {
        double d = r / base[g] - 1; if (d < 0) d = -d;
        if (d < bd) { bd = d; best = g; }
    }
    return bd < 0.15 ? best : 0;
}

void health_sample(void) {
    long now = plat_ms();
    double rpm = live.rpm, v = live.speedKmh, pedal = live.pedal;
    /* ---- knock hold ---- */
    int wot = !u_isnan(pedal) && pedal >= 85;
    if (wot && !wotActive) {
        wotActive = 1; health.knockWorst = u_nan(); health.knockWorstRpm = 0; health.knockShown = 1;
        tWotStart = now; tSum = b1Sum = b2Sum = 0; tN = b2N = 0; wgMax = 0; rpmLo = 99999; rpmHi = 0;
    }
    if (wotActive && now - tWotStart > 800 && !u_isnan(rpm) && rpm >= 3000 && !u_isnan(live.boostTgtHpa) && !u_isnan(live.boostB1Hpa)
        && !u_isnan(live.ambientHpa) && live.boostTgtHpa - live.ambientHpa >= 300) {
        tSum += live.boostTgtHpa; b1Sum += live.boostB1Hpa; tN++;
        if (!u_isnan(live.boostB2Hpa)) { b2Sum += live.boostB2Hpa; b2N++; }
        if (!u_isnan(live.wgdc) && live.wgdc > wgMax) wgMax = live.wgdc;
        if (rpm < rpmLo) rpmLo = rpm; if (rpm > rpmHi) rpmHi = rpm;
    }
    if (wotActive) {
        if (!u_isnan(rpm) && rpm >= knockMinRpm && !u_isnan(live.knock)) {
            if (u_isnan(health.knockWorst) || live.knock < health.knockWorst) { health.knockWorst = live.knock; health.knockWorstRpm = rpm; }
        }
        if (u_isnan(pedal) || pedal < 60) {
            wotActive = 0; tWotEnd = now;
            if (tN >= 10) turbo_finish();
            if (!u_isnan(health.knockWorst)) {
                char l[80] = "full throttle: worst knock "; u_appf(l, 80, health.knockWorst, 1);
                u_app(l, 80, " deg at "); u_appf(l, 80, health.knockWorstRpm, 0); u_app(l, 80, " rpm"); plat_log(l);
            }
        }
    }
    if (!wotActive && health.knockShown && now - tWotEnd > knockHoldS * 1000L) health.knockShown = 0;
    health.wot = wotActive;
    /* ---- battery: resting voltage before a start and the dip while cranking (the starter's
     * load shows a weak battery best: above about 10 V is healthy, below 9.6 V is weak).
     * The DS1 sends the voltage in its slow raster, so the dip is approximate. ---- */
    {
        static int phase = 0; static double rest, low; static long tRun;
        double b = live.battery;
        if (!u_isnan(b) && b > 5 && b < 20) {
            if (u_isnan(rpm) || rpm < 40) {                                 /* ignition on, engine off */
                rest = phase == 1 ? rest + (b - rest) * 0.2 : b; phase = 1; low = b;
            } else if (phase == 1 || phase == 2) {                          /* cranking, then running */
                if (phase == 1) { phase = 2; tRun = 0; }
                if (b < low) low = b;
                if (rpm > 600) { if (!tRun) tRun = now; } else tRun = 0;
                if (tRun && now - tRun > 2000) {
                    phase = 3; health.batRest = rest; health.batCrank = low; health.tCrank = now;
                    char l[80] = "engine start: battery "; u_appf(l, 80, rest, 1); u_app(l, 80, " V at rest, ");
                    u_appf(l, 80, low, 1); u_app(l, 80, " V while cranking"); plat_log(l);
                }
            }
        }
    }
    /* ---- clutch slip ---- */
    if (u_isnan(rpm) || u_isnan(v) || v < 25 || rpm < 1000) { health.gear = 0; health.slipPct = u_nan(); lastGear = 0; return; }
    double r = rpm / v;
    int load = !u_isnan(pedal) && pedal >= 50;
    int ge = core_gear(), g;
    /* the ECU's gear (gangi) only where the ratio agrees with it: it says 6 in 7th, and changes
     * before the clutches have swapped; otherwise the gear whose ratio is nearest */
    double dg = ge >= 1 && ge <= 7 ? r / base[ge] - 1 : 1; if (dg < 0) dg = -dg;
    if (dg < 0.08) g = ge;
    else {
        g = nearest_gear(r, 1);
        if (load && lastGear && (g == 0 || g < lastGear)) {
            /* under load a lower ratio is either a slipping clutch (close to the gear's ratio)
             * or a kickdown under way (the revs flare between two gears): only the first counts */
            double dl = r / base[lastGear] - 1; if (dl < 0) dl = -dl;
            if (dl < 0.08) g = lastGear;
            else { tGearChange = now; return; }                                /* shifting: keep the last reading */
        }
    }
    if (g == 0) { health.gear = 0; health.slipPct = u_nan(); return; }
    if (g != lastGear) { lastGear = g; tGearChange = now; slipAvg = 0; }
    health.gear = g;
    double dn = r / NOMINAL[g] - 1; if (dn < 0) dn = -dn;
    if (!u_isnan(pedal) && pedal < 35 && rpm > 1200 && rpm < 4000 && now - tGearChange > 2000 && dn < 0.04)
        base[g] += (r - base[g]) * 0.01;                                       /* learn while cruising (tyre wear, size) */
    double s = (r / base[g] - 1) * 100;
    if (now - tGearChange < 600) s = 0;                                        /* the shift itself */
    slipAvg += (s - slipAvg) * 0.08;                                  /* ~0.6 s: a kickdown flare is not slip */
    health.slipPct = slipAvg;
    if (load && slipAvg > slipWarnPct) {
        static long tLog;
        if (now - tLog > 3000) {
            tLog = now; char l[80] = "clutch slip "; u_appf(l, 80, slipAvg, 1); u_app(l, 80, " % in gear "); u_appi(l, 80, g);
            u_app(l, 80, " at "); u_appf(l, 80, rpm, 0); u_app(l, 80, " rpm"); plat_log(l);
        }
    }
}

/* lines from the keys add-on */
static int num(const char **s) {
    while (**s == ' ') (*s)++;
    int v = 0, neg = 0; if (**s == '-') { neg = 1; (*s)++; }
    while (**s >= '0' && **s <= '9') v = v * 10 + (*(*s)++ - '0');
    return neg ? -v : v;
}
int health_line(const char *l) {
    if (l[0] == 'o' && l[1] == 'i' && l[2] == 'l' && l[3] == ' ') {
        const char *p = l + 4;
        int lv = num(&p), w = num(&p), sys = num(&p);
        if (lv != health.oilLevel || w != health.oilWarn) {
            char m[64] = "oil level "; u_appi(m, 64, lv); u_app(m, 64, ", status "); u_appi(m, 64, w); plat_log(m);
        }
        health.oilLevel = lv; health.oilWarn = w; health.oilSystem = sys;
        return 1;
    }
    if (l[0] == 'c' && l[1] == 'l' && l[2] == 'o' && l[3] == 'c' && l[4] == 'k' && l[5] == ' ') {
        const char *p = l + 6; int v[7];
        for (int i = 0; i < 7; i++) v[i] = num(&p);
        if (v[0] > 2000 && v[1] >= 1 && v[1] <= 12 && v[2] >= 1 && v[2] <= 31 && v[3] < 24 && v[4] < 60 && v[5] < 60) {
            int first = !clkHave;
            for (int i = 0; i < 6; i++) clk[i] = v[i];
            clkMs = plat_ms() - (v[6] > 0 ? v[6] : 0); clkHave = 1;
            if (first) { char m[64] = "car clock: "; u_appi(m, 64, v[0]); u_app(m, 64, "-"); u_appi(m, 64, v[1]); u_app(m, 64, "-");
                         u_appi(m, 64, v[2]); u_app(m, 64, " "); u_appi(m, 64, v[3]); u_app(m, 64, ":"); u_appi(m, 64, v[4]); plat_log(m); }
        }
        return 1;
    }
    if (l[0] == 'g' && l[1] == 'p' && l[2] == 's' && l[3] == ' ') {
        const char *p = l + 4;
        health.gpsState = num(&p); health.gpsSpeed = num(&p); health.gpsHeight = num(&p);
        health.gpsSats = num(&p); health.gpsHdop = num(&p) / 10.0; health.tGps = plat_ms();
        return 1;
    }
    return 0;
}

/* oil level status as a short word for the gauges ("" = show the level) */
const char *health_oil_text(void) {
    switch (health.oilWarn) {
    case 0: return "MIN";
    case 1: return "LOW";
    case 2: return "OVERFILLED";
    case 3: case 11: return "SENSOR ERROR";
    case 5: return "CHECK OIL";
    case 6: return "NOT LEVEL";
    case 7: return "NOT WARM";
    case 8: return "ENG. RUNNING";
    case 10: return "N/A";
    default: return "";
    }
}
