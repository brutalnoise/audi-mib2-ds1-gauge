/* DS1 gauge core: utilities, WebSocket client for the DS1 live-data stream,
 * channel layout parser, value decoder and config parsing.
 * Platform-neutral: uses only the plat_* services declared in core.h. */
#include "core.h"

unsigned char fb[FB_W * FB_H * 3] __attribute__((aligned(16)));
Live live;

/* ======================= utilities ======================= */
int u_len(const char *s) { int n = 0; while (s[n]) n++; return n; }
void u_cpy(char *d, const char *s, int max) { int i = 0; while (s[i] && i < max - 1) { d[i] = s[i]; i++; } d[i] = 0; }
void u_app(char *d, int max, const char *s) { int n = u_len(d); u_cpy(d + n, s, max - n); }
void u_appi(char *d, int max, long v) {
    char t[24]; int i = 0, neg = v < 0; unsigned long u = neg ? -v : v;
    do { t[i++] = '0' + (char)(u % 10); u /= 10; } while (u && i < 22);
    if (neg) t[i++] = '-';
    char r[24]; int k = 0; while (i) r[k++] = t[--i]; r[k] = 0;
    u_app(d, max, r);
}
int u_isnan(double v) { return v != v; }
double u_nan(void) { volatile double z = 0.0; return z / z; }
void u_appf(char *d, int max, double v, int dec) {
    if (u_isnan(v)) { u_app(d, max, "--"); return; }
    long p = 1; for (int i = 0; i < dec; i++) p *= 10;
    double a = v < 0 ? -v : v;
    long n = (long)(a * p + 0.5);
    if (v < 0 && n != 0) u_app(d, max, "-");
    u_appi(d, max, n / p);
    if (dec > 0) {
        u_app(d, max, ".");
        char t[16] = ""; u_appi(t, 16, n % p);
        for (int i = u_len(t); i < dec; i++) u_app(d, max, "0");
        u_app(d, max, t);
    }
}
double u_sqrt(double v) {
    if (v <= 0) return 0;
    double x = v > 1 ? v : 1;
    for (int i = 0; i < 30; i++) x = 0.5 * (x + v / x);
    return x;
}
#define PI 3.14159265358979
double u_sin(double a) {
    while (a > PI) a -= 2 * PI;
    while (a < -PI) a += 2 * PI;
    double a2 = a * a;   /* Taylor to x^13: < 1e-6 on [-pi, pi] */
    return a * (1 - a2 / 6 * (1 - a2 / 20 * (1 - a2 / 42 * (1 - a2 / 72 * (1 - a2 / 110 * (1 - a2 / 156))))));
}
double u_cos(double a) { return u_sin(a + PI / 2); }
static double u_atan(double x) {   /* |x| <= 1 */
    double x2 = x * x;
    return x * (0.99997726 + x2 * (-0.33262347 + x2 * (0.19354346 + x2 * (-0.11643287 + x2 * (0.05265332 + x2 * -0.01172120)))));
}
double u_atan2(double y, double x) {
    double ax = x < 0 ? -x : x, ay = y < 0 ? -y : y, r;
    if (ax == 0 && ay == 0) return 0;
    if (ax >= ay) r = u_atan(ay / ax); else r = PI / 2 - u_atan(ax / ay);
    if (x < 0) r = PI - r;
    return y < 0 ? -r : r;
}
static int seq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static void mcpy(unsigned char *d, const unsigned char *s, int n) { for (int i = 0; i < n; i++) d[i] = s[i]; }
static int find(const char *h, int hl, const char *n) {
    int nl = u_len(n);
    for (int i = 0; i + nl <= hl; i++) { int j = 0; while (j < nl && h[i + j] == n[j]) j++; if (j == nl) return i; }
    return -1;
}
static double parse_num(const char *s, int *ok) {
    double v = 0; int neg = 0, any = 0;
    while (*s == ' ' || *s == '\t') s++;
    if (*s == '-') { neg = 1; s++; } else if (*s == '+') s++;
    while (*s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); s++; any = 1; }
    if (*s == '.') { double f = 0.1; s++; while (*s >= '0' && *s <= '9') { v += (*s - '0') * f; f *= 0.1; s++; any = 1; } }
    if (*s == 'e' || *s == 'E') {
        int en = 0, eneg = 0; s++;
        if (*s == '-') { eneg = 1; s++; } else if (*s == '+') s++;
        while (*s >= '0' && *s <= '9') { en = en * 10 + (*s - '0'); s++; }
        while (en-- > 0) v = eneg ? v / 10 : v * 10;
    }
    *ok = any;
    return neg ? -v : v;
}

/* ======================= display units ======================= */
Units units = { 0, 0, 0, 0, 14.7, 100, 100, 200 };
double u_speed(double kmh) { return units.mph ? kmh / 1.609344 : kmh; }
double u_kmh(double d) { return units.mph ? d * 1.609344 : d; }
double u_temp(double c) { return units.fahrenheit ? c * 1.8 + 32 : c; }
double u_boost(double bar) { return units.psi ? bar * 14.5038 : bar; }
double u_lambda(double lam, double eth) {
    if (!units.afr) return lam;
    double st = units.afrStoich;
    if (st <= 0) { double e = u_isnan(eth) ? 0 : eth / 100; if (e < 0) e = 0; if (e > 1) e = 1; st = 14.7 * (1 - e) + 9.77 * e; }
    return lam * st;
}
const char *u_speedName(void) { return units.mph ? "MPH" : "KM/H"; }
double u_power(double hp) { return units.power == 2 ? hp * 0.745700 : (units.power == 1 ? hp * 1.013869 : hp); }
const char *u_powerName(void) { return units.power == 2 ? "KW" : (units.power == 1 ? "PS" : "HP"); }
int pageList[PAGE_KINDS] = { PAGE_GAUGES, PAGE_DYNO, PAGE_RUNS, PAGE_CODES }, nPages = 4;
int clusterList[CLUSTER_MAX] = { CL_OIL, CL_COOLANT, CL_KNOCK, CL_LAMBDA, CL_BATTERY, CL_SLIP }, nCluster = 6, clusterContext = 98;
int clusterLeft = CL_BOOST, clusterRight = CL_IAT;
int clusterRingX = -166, clusterRingY = 266, clusterRingR = 341, clusterRightExtra = 0, clusterBottom = 290, oilLevelMax = 100;
static const char *CL_NAMES[CL_KINDS] = { "boost", "oil", "coolant", "iat", "knock", "lambda", "rpm", "timing", "speed",
                                          "pedal", "ethanol", "power", "oillevel", "slip", "battery" };
int core_cluster_kind(const char *n) {
    for (int k = 0; k < CL_KINDS; k++) {
        const char *a = CL_NAMES[k], *b = n; while (*a && *a == *b) { a++; b++; }
        if (!*a && (!*b || *b == ',')) return k;
    }
    if (n[0] == 'i' && n[1] == 'n') return CL_IAT;           /* "intake" */
    if (n[0] == 'a' && n[1] == 'f') return CL_LAMBDA;        /* "afr" */
    return -1;
}
LogCfg logcfg = { 1, 20 };

/* value text of 'key' (letters only, lower-cased) or "" */
static void cfg_word(const char *t, const char *key, char *out, int max) {
    out[0] = 0; int kl = u_len(key);
    while (*t) {
        while (*t == ' ' || *t == '\r' || *t == '\n' || *t == '\t') t++;
        int i = 0; while (i < kl && t[i] == key[i]) i++;
        const char *p = t + i;
        while (*p == ' ') p++;
        if (i == kl && *p == '=') {
            p++; while (*p == ' ') p++;
            int o = 0;
            while (*p && *p != '\n' && *p != '\r' && *p != ' ' && *p != '#' && o < max - 1) { char c = *p++; if (c >= 'A' && c <= 'Z') c += 32; out[o++] = c; }
            out[o] = 0;
        }
        while (*t && *t != '\n') t++;
    }
}

/* ======================= config (key=value lines) ======================= */
void core_config(const char *t) {
    char w[16];
    /* units first: "units" sets all, the single keys override it */
    cfg_word(t, "units", w, 16);
    if (w[0] == 'i' || w[0] == 'u') { units.mph = units.psi = units.fahrenheit = 1; }
    cfg_word(t, "speed_unit", w, 16);  if (w[0]) units.mph = w[0] == 'm';
    cfg_word(t, "boost_unit", w, 16);  if (w[0]) units.psi = w[0] == 'p';
    cfg_word(t, "temp_unit", w, 16);   if (w[0]) units.fahrenheit = w[0] == 'f';
    cfg_word(t, "lambda_unit", w, 16); if (w[0]) units.afr = w[0] == 'a';
    cfg_word(t, "power_unit", w, 16);  if (w[0]) units.power = w[0] == 'k' ? 2 : (w[0] == 'p' ? 1 : 0);
    cfg_word(t, "log", w, 16);         if (w[0]) logcfg.mode = w[0] == 'a' ? 2 : (w[0] == 'm' ? 1 : 0);
    {   /* pages=gauges,dyno,runs (any order, any subset) */
        char pl[64]; cfg_word(t, "pages", pl, 64);
        if (pl[0]) {
            int n = 0; const char *p = pl;
            while (*p && n < PAGE_KINDS) {
                int k = p[0] == 'g' ? PAGE_GAUGES : (p[0] == 'd' ? PAGE_DYNO : (p[0] == 'r' ? PAGE_RUNS : (p[0] == 'c' || p[0] == 'f' ? PAGE_CODES : -1)));
                int dup = 0; for (int i = 0; i < n; i++) if (pageList[i] == k) dup = 1;
                if (k >= 0 && !dup) pageList[n++] = k;
                while (*p && *p != ',') p++;
                if (*p == ',') p++;
            }
            if (n) nPages = n;
        }
    }
    {   char w[32]; cfg_word(t, "cluster_left", w, 32); if (w[0]) clusterLeft = (w[0] == 'n' && w[1] == 'o') ? -1 : core_cluster_kind(w);
        cfg_word(t, "cluster_right", w, 32); if (w[0]) clusterRight = (w[0] == 'n' && w[1] == 'o') ? -1 : core_cluster_kind(w); }
    {   /* cluster=oil,coolant,knock,lambda,oillevel,slip (tiles under the panel; up to 6) */
        char cl[128]; cfg_word(t, "cluster", cl, 128);
        if (cl[0]) {
            int n = 0; const char *p = cl;
            while (*p && n < CLUSTER_MAX) {
                int k = core_cluster_kind(p);
                int dup = 0; for (int i = 0; i < n; i++) if (clusterList[i] == k) dup = 1;
                if (k >= 0 && !dup) clusterList[n++] = k;
                while (*p && *p != ',') p++;
                if (*p == ',') p++;
            }
            if (n) nCluster = n;
        }
    }
    if (units.mph) { units.t1To = 60; units.t2From = 60; units.t2To = 130; }
    while (*t) {
        char key[32]; int k = 0;
        while (*t == ' ' || *t == '\r' || *t == '\n' || *t == '\t') t++;
        if (*t == '#') { while (*t && *t != '\n') t++; continue; }
        while (*t && *t != '=' && *t != '\n' && k < 31) key[k++] = *t++;
        key[k] = 0;
        while (k > 0 && key[k - 1] == ' ') key[--k] = 0;
        if (*t != '=') { while (*t && *t != '\n') t++; continue; }
        t++;
        int ok; double v = parse_num(t, &ok);
        while (*t && *t != '\n') t++;
        if (!ok) continue;
        if (seq(key, "mass_kg") && v > 500 && v < 5000) perf.massKg = v;
        else if (seq(key, "mass_lb") && v > 1100 && v < 11000) perf.massKg = v * 0.45359237;
        else if (seq(key, "afr_stoich") && v >= 0 && v < 30) units.afrStoich = v;
        else if (seq(key, "log_hz") && v >= 1 && v <= 100) logcfg.hz = (int)v;
        else if (seq(key, "timer1_to") && v >= 10 && v < 400) units.t1To = v;
        else if (seq(key, "timer2_from") && v >= 10 && v < 400) units.t2From = v;
        else if (seq(key, "timer2_to") && v >= 20 && v < 450) units.t2To = v;
        else if (seq(key, "cda") && v > 0.1 && v < 3) perf.cda = v;
        else if (seq(key, "crr") && v >= 0 && v < 0.1) perf.crr = v;
        else if (seq(key, "whp_factor") && v > 0.5 && v < 2) perf.whpFactor = v;
        else if (seq(key, "trigger_key")) trig.key = (int)v;
        else if (seq(key, "trigger_taps") && v >= 1 && v <= 5) trig.taps = (int)v;
        else if (seq(key, "tap_max_ms") && v >= 100) trig.tapMaxMs = (int)v;
        else if (seq(key, "tap_window_ms") && v >= 300) trig.windowMs = (int)v;
        else if (seq(key, "blip_trigger")) trig.blip = (int)v;
        else if (seq(key, "hide_gear")) trig.hideGear = (int)v;
        else if (seq(key, "show_sport")) trig.showSport = (int)v;
        else if (seq(key, "hide_no_data_s") && v >= 0) trig.hideNoDataS = (int)v;
        else if (seq(key, "auto_hide_min") && v >= 0) trig.autoHideMin = (int)v;
        else if (seq(key, "stalk_trigger")) trig.stalk = (int)v;
        else if (seq(key, "mmi_keys")) trig.keys = (int)v;
        else if (seq(key, "key_port") && v > 0 && v < 65536) trig.keyPort = (int)v;
        else if (seq(key, "star_hold_ms") && v >= 300 && v <= 3000) trig.starHoldMs = (int)v;
        else if (seq(key, "cluster_context") && v >= 77 && v <= 127) clusterContext = (int)v;
        else if (seq(key, "knock_min_rpm") && v >= 0 && v <= 9000) knockMinRpm = (int)v;
        else if (seq(key, "knock_hold_s") && v >= 0 && v <= 120) knockHoldS = (int)v;
        else if (seq(key, "slip_warn_pct") && v > 0 && v <= 50) slipWarnPct = v;
        else if (seq(key, "turbo_low_bar") && v > 0 && v <= 2) turboLowBar = v;
        else if (seq(key, "turbo_under_bar") && v > 0 && v <= 2) turboUnderBar = v;
        else if (seq(key, "turbo_bank_bar") && v > 0 && v <= 2) turboBankBar = v;
        else if (seq(key, "shift_rpm") && v >= 0 && v <= 9000) shiftRpm = (int)v;
        else if (seq(key, "shift_start_rpm") && v >= 0 && v <= 9000) shiftStartRpm = (int)v;
        else if (seq(key, "cluster_ring_x") && v >= -2000 && v <= 400) clusterRingX = (int)v;
        else if (seq(key, "cluster_ring_y") && v >= -2000 && v <= 2000) clusterRingY = (int)v;
        else if (seq(key, "cluster_ring_r") && v >= 50 && v <= 3000) clusterRingR = (int)v;
        else if (seq(key, "oil_level_max") && v > 0 && v <= 10000) oilLevelMax = (int)v;
        else if (seq(key, "cluster_bottom") && v >= 200 && v <= 298) clusterBottom = (int)v;
        else if (seq(key, "cluster_right_extra") && v >= -50 && v <= 50) clusterRightExtra = (int)v;
        else if (seq(key, "hide_on_mmi_keys")) trig.hideOnMmiKeys = (int)v;
    }
    char l[160] = "config: mass "; u_appf(l, 160, perf.massKg, 0); u_app(l, 160, " kg, CdA ");
    u_appf(l, 160, perf.cda, 2); u_app(l, 160, ", Crr "); u_appf(l, 160, perf.crr, 3);
    u_app(l, 160, ", factor "); u_appf(l, 160, perf.whpFactor, 2);
    plat_log(l);
    char ul[160] = "units: "; u_app(ul, 160, u_speedName()); u_app(ul, 160, units.psi ? ", psi" : ", bar");
    u_app(ul, 160, units.fahrenheit ? ", F" : ", C"); u_app(ul, 160, units.afr ? ", AFR" : ", lambda");
    u_app(ul, 160, ", timers 0-"); u_appf(ul, 160, units.t1To, 0); u_app(ul, 160, " and ");
    u_appf(ul, 160, units.t2From, 0); u_app(ul, 160, "-"); u_appf(ul, 160, units.t2To, 0);
    u_app(ul, 160, ", power "); u_app(ul, 160, u_powerName());
    plat_log(ul);
    char ll[96] = "pages "; u_appi(ll, 96, nPages); u_app(ll, 96, ", csv log ");
    u_app(ll, 96, logcfg.mode == 2 ? "all channels" : (logcfg.mode == 1 ? "main values" : "off"));
    u_app(ll, 96, " at "); u_appi(ll, 96, logcfg.hz); u_app(ll, 96, " Hz");
    plat_log(ll);
    if (units.t2To <= units.t2From) { units.t2To = units.t2From + 50; }
    char kl[120] = "controls: star button + knob "; u_app(kl, 120, trig.keys ? "on, port " : "off"); if (trig.keys) u_appi(kl, 120, trig.keyPort);
    u_app(kl, 120, ", stalk "); u_appi(kl, 120, trig.stalk);
    u_app(kl, 120, ", hide on MMI keys "); u_appi(kl, 120, trig.hideOnMmiKeys);
    plat_log(kl);
    char tl[160] = "trigger: key "; u_appi(tl, 160, trig.key); u_app(tl, 160, ", taps "); u_appi(tl, 160, trig.taps);
    u_app(tl, 160, ", blip "); u_appi(tl, 160, trig.blip); u_app(tl, 160, ", hide_gear "); u_appi(tl, 160, trig.hideGear);
    u_app(tl, 160, ", show_sport "); u_appi(tl, 160, trig.showSport);
    plat_log(tl);
    health_load();
}

/* ======================= channel layout ======================= */
typedef struct { char var[40]; int raster, off, size, mask, shift, sgn; double scale, offset; } Item;
#define MAX_ITEMS 320
static Item items[MAX_ITEMS];
static int nitems = 0;
static int layoutOk_(void);
#define MAX_RASTER 8
#define RASTER_BYTES 1024
static unsigned char raster[MAX_RASTER][RASTER_BYTES];
static int rasterLen[MAX_RASTER];

enum { V_PSRG, V_PU, V_RPM, V_L1, V_L2, V_IAT, V_CLT, V_OIL, V_ETH, V_IGN, V_PED,
       V_WFL, V_WFR, V_WRL, V_CRC, V_SPORT, V_GEAR,
       V_K1, V_K2, V_K3, V_K4, V_K5, V_K6, V_K7, V_K8, V_OILLVL, V_PVDS, V_PB1, V_PB2, V_WGDC, V_BATT, V_COUNT };
static const char *wanted[V_COUNT] = { "psrg_w", "pu_w", "nmot_w", "lamsoni_w", "lamsoni2_w", "tans", "tmot",
    "toel", "ethanolpercent", "zwist", "wped_w", "VehV_vWhlFrtL", "VehV_vWhlFrtR", "VehV_vWhlRrL",
    "CrC_stKey", "DrvPrgSwt_stSportLvr_mp", "gangi",
    "wkrv", "wkrv_2", "wkrv_3", "wkrv_4", "wkrv_5", "wkrv_6", "wkrv_7", "wkrv_8", "Oil_lvl",
    "pvds_w", "pvdg1_w", "pvdg2_w", "tvldste_w", "ubsq" };
static int widx[V_COUNT];

static int field(const char *obj, int ol, const char *key, char *out, int max) {
    char k[48] = "\""; u_app(k, 48, key); u_app(k, 48, "\":");
    int i = find(obj, ol, k); if (i < 0) return 0;
    i += u_len(k);
    int o = 0;
    if (obj[i] == '"') { i++; while (i < ol && obj[i] != '"' && o < max - 1) out[o++] = obj[i++]; }
    else { while (i < ol && obj[i] != ',' && obj[i] != '}' && obj[i] != ']' && o < max - 1) out[o++] = obj[i++]; }
    out[o] = 0;
    return 1;
}
static void parse_layout(const char *js, int n) {
    nitems = 0;
    int i = 0;
    while (i < n && nitems < MAX_ITEMS) {
        while (i < n && js[i] != '{') i++;
        int e = i; while (e < n && js[e] != '}') e++;
        if (e >= n) break;
        const char *o = js + i; int ol = e - i + 1;
        i = e + 1;
        char v[48]; int ok;
        if (!field(o, ol, "byte_offset", v, 48)) continue;
        Item *it = &items[nitems];
        if (!field(o, ol, "var", it->var, 40)) continue;
        field(o, ol, "raster", v, 48);        it->raster = (int)parse_num(v, &ok);
        field(o, ol, "byte_offset", v, 48);   it->off = (int)parse_num(v, &ok);
        field(o, ol, "byte_size", v, 48);     it->size = (int)parse_num(v, &ok);
        field(o, ol, "bit_mask", v, 48);      it->mask = (int)(unsigned int)parse_num(v, &ok);
        field(o, ol, "bit_offset", v, 48);    it->shift = (int)parse_num(v, &ok);
        field(o, ol, "signed", v, 48);        it->sgn = !(v[0] == '0' && v[1] == 0);
        field(o, ol, "metric_scaler", v, 48); it->scale = parse_num(v, &ok);
        field(o, ol, "metric_offset", v, 48); it->offset = parse_num(v, &ok);
        if (it->raster < 0 || it->raster >= MAX_RASTER) continue;
        nitems++;
    }
    for (int w = 0; w < V_COUNT; w++) {
        widx[w] = -1;
        for (int k = 0; k < nitems; k++) if (seq(items[k].var, wanted[w])) { widx[w] = k; break; }
    }
}
/* same arithmetic as the DS1 web page's decode() */
static double item_val(int k);
static double val(int w) { int k = widx[w]; return k < 0 ? u_nan() : item_val(k); }
int core_nchan(void) { return layoutOk_() ? nitems : 0; }
const char *core_chan_name(int k) { return items[k].var; }
double core_chan_val(int k) { return item_val(k); }
static double item_val(int k) {
    Item *it = &items[k];
    if (it->off + it->size > rasterLen[it->raster]) return u_nan();
    const unsigned char *d = raster[it->raster];
    int r = 0;
    for (int i = 0; i < it->size; i++) r += d[it->off + i] << (i << 3);
    r &= it->mask;
    r >>= it->shift;
    if (it->sgn) {
        if (it->size == 1 && r >= 128) r -= 256;
        else if (it->size == 2 && r >= 32768) r -= 65536;
    }
    return r * it->scale + it->offset;
}

static void trigger_update(int ci, int si, int gi);
static int curGear;
static void update_live(void) {
    live.boostBar = (val(V_PSRG) - val(V_PU)) / 1000.0;      /* hPa -> bar (gauge) */
    live.rpm = val(V_RPM);
    double l1 = val(V_L1), l2 = val(V_L2);
    double lam = u_isnan(l2) ? l1 : (l1 > l2 ? l1 : l2);      /* leaner bank */
    if (!u_isnan(lam) && lam > 1.99) lam = 1.99;
    live.lambda = lam;
    live.iat = val(V_IAT); live.coolant = val(V_CLT); live.oil = val(V_OIL); live.oilLevelEcu = val(V_OILLVL);
    live.boostTgtHpa = val(V_PVDS); live.boostB1Hpa = val(V_PB1); live.boostB2Hpa = val(V_PB2); live.wgdc = val(V_WGDC); live.ambientHpa = val(V_PU); live.battery = val(V_BATT);
    live.ethanol = val(V_ETH); live.timing = val(V_IGN); live.pedal = val(V_PED);
    double k = u_nan();
    for (int i = V_K1; i <= V_K8; i++) { double v = val(i); if (!u_isnan(v) && (u_isnan(k) || v < k)) k = v; }
    live.knock = k;
    /* vehicle speed: mean of the three wheel speeds in the fast raster */
    double s = 0; int n = 0;
    for (int i = V_WFL; i <= V_WRL; i++) { double v = val(i); if (!u_isnan(v)) { s += v; n++; } }
    live.speedKmh = n ? s / n : u_nan();
    /* control inputs: log every change (used to design the show/hide trigger) */
    static int lastC = -999, lastS = -999, lastG = -999;
    double c = val(V_CRC), sp = val(V_SPORT), g = val(V_GEAR);
    int ci = u_isnan(c) ? -1 : (int)c, si = u_isnan(sp) ? -1 : (int)sp, gi = u_isnan(g) ? -1 : (int)g;
    if (ci != lastC || si != lastS || gi != lastG) {
        char l[96] = "inputs: stalk="; u_appi(l, 96, ci); u_app(l, 96, " sport="); u_appi(l, 96, si);
        u_app(l, 96, " gear="); u_appi(l, 96, gi); plat_log(l);
        lastC = ci; lastS = si; lastG = gi;
    }
    curGear = gi;
    trigger_update(ci, si, gi);
}


/* ======================= show/hide triggers ======================= */
Trig trig = { -1, 2, 700, 1500, 0, -999, -999, 15, 0,   0, 1, 31339, 1, 800 };
static int request = 0;
int core_take_request(void) { int r = request; request = 0; return r; }
int core_gear(void) { return curGear; }
static void req(int r, const char *why) { request = r; char l[80] = "trigger: "; u_app(l, 80, why); plat_log(l); }
void core_request(int r, const char *why) { req(r, why); }

/* One place that decides what a request does, for every trigger source.
 * Star button: show / hide. MMI knob (kept from the menu while the gauge is shown):
 * turn = next / previous page, press = page action - on the Codes page the first press
 * arms "clear codes" (standing still) and a second press within 10 s clears.
 * Any other MMI key (MENU, BACK, ...) hides the gauge; the menu gets that key as normal. */
int ui_handle(Ui *u, int r) {
    int onCodes = u->shown && pageList[u->page] == PAGE_CODES;
    switch (r) {
    case REQ_STAR_HOLD:
        return UI_CLUSTER;
    case REQ_STAR:
        if (!u->shown) { u->page = 0; return UI_SHOW; }
        dtc.armed = 0; return UI_HIDE;
    case REQ_KNOB_NEXT:
    case REQ_KNOB_PREV:
        if (!u->shown) return UI_NONE;
        dtc.armed = 0;
        u->page = (u->page + (r == REQ_KNOB_NEXT ? 1 : nPages - 1)) % nPages; return UI_PAGE;
    case REQ_KNOB_PRESS:
        if (!onCodes) return UI_NONE;                      /* other pages: no action yet */
        if (dtc.armed) core_dtc_confirm(); else core_dtc_arm();
        return UI_NONE;
    case REQ_MMI_KEY:
        if (!u->shown || !trig.hideOnMmiKeys) return UI_NONE;
        dtc.armed = 0; return UI_HIDE;
    case REQ_STALK_HOLD:
        if (onCodes) core_dtc_arm();
        return UI_NONE;
    case REQ_STALK_TAPS:
        if (onCodes && dtc.armed) { core_dtc_confirm(); return UI_NONE; }
        if (!u->shown) { u->page = 0; return UI_SHOW; }
        if (u->page + 1 < nPages) { u->page++; return UI_PAGE; }
        dtc.armed = 0; return UI_HIDE;
    case REQ_TOGGLE:
        if (!u->shown) { u->page = 0; return UI_SHOW; }
        dtc.armed = 0; return UI_HIDE;
    case REQ_SHOW:
        if (!u->shown) { u->page = 0; return UI_SHOW; }
        return UI_NONE;
    case REQ_HIDE:
        if (!u->shown) return UI_NONE;
        dtc.armed = 0; return UI_HIDE;
    }
    return UI_NONE;
}

/* Stalk: the resting value is learnt (any value held for 3 s). A "tap" is leaving the
 * resting value and coming back within tap_max_ms. trigger_taps taps inside
 * tap_window_ms toggle the gauges. trigger_key < 0 accepts any key. A held key
 * (normal cruise use) never counts. */
static void trigger_update(int ci, int si, int gi) {
    long now = plat_ms();
    static int stable = -999, idle = -999, pressed = 0, taps = 0, lastSport = -999, holdSent = 0;
    static long tStable, tPress, tFirst;
    if (trig.stalk && ci >= 0) {
        if (ci != stable) { stable = ci; tStable = now; }
        /* resting value: learnt after 3 s at start; later a new one needs 6 s, so a 3 s hold is a "hold" */
        if (now - tStable >= (idle == -999 ? 3000 : 6000) && ci != idle) {
            idle = ci; pressed = 0; taps = 0; holdSent = 0;
            char l[64] = "stalk rest value "; u_appi(l, 64, idle); plat_log(l);
        }
        if (idle != -999) {
            if (!pressed && ci != idle && (trig.key < 0 || ci == trig.key)) { pressed = 1; tPress = now; holdSent = 0; }
            else if (pressed && ci != idle && !holdSent && now - tPress >= 3000) { holdSent = 1; taps = 0; req(5, "stalk held 3 s"); }
            else if (pressed && ci == idle) {
                pressed = 0;
                if (holdSent) { holdSent = 0; taps = 0; }
                else if (now - tPress <= trig.tapMaxMs) {
                    if (taps == 0 || now - tFirst > trig.windowMs) { taps = 1; tFirst = now; } else taps++;
                    if (taps >= trig.taps) { taps = 0; req(1, "stalk taps -> next page / hide"); }
                } else taps = 0;
            }
        }
    }
    /* throttle blips while standing still: 3 quick blips over 60 % within 4 s */
    if (trig.blip && !u_isnan(live.speedKmh) && live.speedKmh < 2 && !u_isnan(live.pedal)) {
        static int up = 0, blips = 0; static long tB;
        if (!up && live.pedal > 60) {
            up = 1;
            if (blips == 0 || now - tB > 4000) { blips = 1; tB = now; } else blips++;
            if (blips >= 3) { blips = 0; req(4, "throttle blips -> show/hide"); }
        } else if (up && live.pedal < 20) up = 0;
    }
    /* optional: follow the S position of the gear lever */
    if (trig.showSport != -999 && si >= 0 && si != lastSport) {
        if (lastSport != -999) { if (si == trig.showSport) req(2, "lever in S -> show"); else if (lastSport == trig.showSport) req(3, "lever out of S -> hide"); }
        lastSport = si;
    }
    /* optional: hide in reverse */
    if (trig.hideGear != -999 && gi == trig.hideGear) { static long tLast; if (now - tLast > 1000) { tLast = now; request = 3; } }
}


/* ======================= fault codes (read-only) =======================
 * The DS1 reads codes by running one of its own scripts: "run/worm/<ECU>_DTC.csv".
 * The same "run" command also starts ECU flashes, so this code only ever sends
 * run + a path that (1) is exactly /worm/<ECU>_DTC.csv for the ECU the DS1 reports,
 * and (2) the DS1 itself lists in its file directory. Nothing else is ever run. */
Dtc dtc;
static void ws_send_text(const char *s);
static int dirHasScript = 0, dirHasReset = 0;
static char resetScript[96];

static void dtc_copy(char *d, int max, const char *p, int n) { int k = 0; while (k < n && k < max - 1) { d[k] = p[k]; k++; } d[k] = 0; }
static int safe_script(const char *s) {
    char want[96] = "/worm/"; u_app(want, 96, dtc.ecu); u_app(want, 96, "_DTC.csv");
    char rst[96] = "/worm/"; u_app(rst, 96, dtc.ecu); u_app(rst, 96, "_Reset.csv");
    /* the ONLY two scripts this code may ever run */
    int ok = (seq(s, want) && dirHasScript) || (seq(s, rst) && dirHasReset);
    if (!dtc.ecu[0] || !ok) return 0;
    for (const char *c = s; *c; c++) if (*c == ',' || (c[0] == '.' && c[1] == '.')) return 0;
    return 1;
}
static void dtc_resume(void) { ws_send_text("ds2start"); }

static void dtc_text(const char *p, int n) {
    /* init replies: ECU list and file directory */
    int k = find(p, n, "\"ECUS\"");
    if (k >= 0) {
        int a = find(p + k, n - k, "\"list\":[\"");
        if (a >= 0) {
            const char *q = p + k + a + 9; int m = 0;
            while (q + m < p + n && q[m] != '"' && m < 31) m++;
            dtc_copy(dtc.ecu, 32, q, m);
            char l[64] = "ECU: "; u_app(l, 64, dtc.ecu); plat_log(l);
        }
        return;
    }
    if (find(p, n, "\"DIR\"") >= 0) {
        if (dtc.ecu[0]) {
            char want[120] = "\"Path\":\"/worm/"; u_app(want, 120, dtc.ecu); u_app(want, 120, "_DTC.csv\"");
            dirHasScript = find(p, n, want) >= 0;
            if (dirHasScript) { u_cpy(dtc.script, "/worm/", 96); u_app(dtc.script, 96, dtc.ecu); u_app(dtc.script, 96, "_DTC.csv"); }
            plat_log(dirHasScript ? "DS1 has a read-codes script" : "DS1 has no read-codes script for this ECU");
            char wr[120] = "\"Path\":\"/worm/"; u_app(wr, 120, dtc.ecu); u_app(wr, 120, "_Reset.csv\"");
            dirHasReset = find(p, n, wr) >= 0;
            if (dirHasReset) { u_cpy(resetScript, "/worm/", 96); u_app(resetScript, 96, dtc.ecu); u_app(resetScript, 96, "_Reset.csv"); }
            plat_log(dirHasReset ? "DS1 has a clear-codes script" : "DS1 has no clear-codes script for this ECU");
        }
        return;
    }
    if (dtc.state != DTC_READING) return;
    if (n >= 7 && p[0] == 'n' && find(p, n, "notbusy") == 0) {
        if (dtc.op == 1) {                       /* clear finished: read again to show the result */
            char l[160] = "fault codes cleared (DS1 finished the clear script)";
            if (dtc.status[0]) { u_app(l, 160, ": "); u_app(l, 160, dtc.status); }
            plat_log(l); plat_append(l);
            dtc.cleared = 1; dtc.tCleared = plat_ms();
            dtc.op = 0; dtc.n = 0; dtc.status[0] = dtc.question[0] = 0;
            dtc.state = DTC_STOPPING; dtc.tStart = plat_ms() - 300;   /* stream still stopped: read in 0.5 s */
            return;
        }
        dtc.state = DTC_DONE; dtc.tDone = plat_ms(); dtc_resume();
        char l[200] = "fault codes read: "; u_appi(l, 200, dtc.n);
        for (int i = 0; i < dtc.n; i++) { u_app(l, 200, " "); u_app(l, 200, dtc.code[i]); }
        plat_log(l); plat_append(l);
        return;
    }
    if (dtc.op == 0 && p[0] == '*' && n > 3 && p[1] == '_' && (p[2] == 'z' || p[2] == 'y')) {
        if (dtc.n < DTC_MAX) { dtc_copy(dtc.code[dtc.n], 40, p + 3, n - 3); dtc.vag[dtc.n] = p[2] == 'y'; dtc.n++; }
        return;
    }
    if (p[0] == '*') { int s = p[1] == '[' ? 2 : 1; dtc_copy(dtc.status, 96, p + s, n - s); return; }
    if (p[0] == '?') {                           /* never answered from here: the DS1 times out by itself */
        int b = 1, e = 1; while (e < n && p[e] != '[') e++;
        dtc_copy(dtc.question, 96, p + b, e - b);
        plat_log("DS1 asked a question during the code read - not answered");
    }
}

void core_dtc_read(void) {
    if (dtc.state == DTC_STOPPING || dtc.state == DTC_READING) return;
    if (!layoutOk_()) { dtc.state = DTC_FAILED; u_cpy(dtc.status, "DS1 not connected", 96); return; }
    if (u_isnan(live.speedKmh) || live.speedKmh > 2) { dtc.state = DTC_MOVING; return; }
    if (!safe_script(dtc.script)) { dtc.state = DTC_NOSCRIPT; return; }
    dtc.n = 0; dtc.status[0] = dtc.question[0] = 0; dtc.op = 0; dtc.armed = 0; dtc.cleared = 0;
    ws_send_text("ds2stop");                    /* the DS1 runs scripts with the live stream paused */
    dtc.state = DTC_STOPPING; dtc.tStart = plat_ms();
    plat_log("fault code read: live data paused");
}

static int dtc_idle(void) { return dtc.state != DTC_STOPPING && dtc.state != DTC_READING; }
int core_dtc_arm(void) {
    if (!dtc_idle() || !layoutOk_()) return 0;
    if (u_isnan(live.speedKmh) || live.speedKmh > 2) { dtc.state = DTC_MOVING; return 0; }
    if (!safe_script(resetScript)) { u_cpy(dtc.status, "No clear-codes script on the DS1", 96); return 0; }
    dtc.armed = 1; dtc.tArm = plat_ms();
    plat_log("clear codes armed - waiting for the confirm press");
    return 1;
}
int core_dtc_confirm(void) {
    if (!dtc.armed) return 0;
    dtc.armed = 0;
    if (plat_ms() - dtc.tArm > 10000) return 0;
    if (!dtc_idle() || !layoutOk_() || u_isnan(live.speedKmh) || live.speedKmh > 2) return 1;   /* consumed, nothing done */
    if (!safe_script(resetScript)) return 1;
    dtc.n = 0; dtc.status[0] = dtc.question[0] = 0; dtc.op = 1; dtc.cleared = 0;
    ws_send_text("ds2stop");
    dtc.state = DTC_STOPPING; dtc.tStart = plat_ms();
    plat_log("clear codes confirmed: live data paused");
    return 1;
}

static void dtc_poll(long now) {
    if (dtc.armed && now - dtc.tArm > 10000) { dtc.armed = 0; plat_log("clear codes not confirmed (10 s)"); }
    if (dtc.state == DTC_STOPPING && now - dtc.tStart > 800) {
        const char *sc = dtc.op == 1 ? resetScript : dtc.script;
        if (!safe_script(sc)) { dtc.state = DTC_FAILED; dtc_resume(); return; }
        char cmd[110] = "run"; u_app(cmd, 110, sc);
        ws_send_text(cmd);
        dtc.state = DTC_READING; dtc.tStart = now;
        u_cpy(dtc.status, dtc.op == 1 ? "Clearing fault codes..." : "Reading fault codes...", 96);
    } else if (dtc.state == DTC_READING && now - dtc.tStart > 45000) {
        dtc.state = DTC_FAILED; u_cpy(dtc.status, dtc.op == 1 ? "Clear: no answer from the DS1 (timeout)" : "No answer from the DS1 (timeout)", 96);
        plat_log("fault code read timed out"); dtc_resume();
    }
}

/* ======================= WebSocket client ======================= */
static char ds1ip[64];
static int sock = -1, wsState = 0;          /* 0 down, 1 handshaking, 2 open */
static long tConnect, tNextTry, tLastRx, tNextSignal;
static int sentInit, sentStart, layoutOk, reqSent;
static char req_[300];
static int layoutOk_(void) { return layoutOk; }
static int framesThisSec; static long tFpsStart;
#define RXBUF 131072
static unsigned char rx[RXBUF]; static int rxn = 0;
static unsigned char msg[RXBUF]; static int msgn = 0, msgop = 0;

static void ws_send_text(const char *t) {
    int n = u_len(t);
    unsigned char f[256]; int o = 0;
    if (n > 120) return;
    f[o++] = 0x81; f[o++] = 0x80 | n;
    unsigned m = plat_rand();
    unsigned char mk[4] = { (unsigned char)m, (unsigned char)(m >> 8), (unsigned char)(m >> 16), (unsigned char)(m >> 24) };
    for (int i = 0; i < 4; i++) f[o++] = mk[i];
    for (int i = 0; i < n; i++) f[o++] = (unsigned char)t[i] ^ mk[i & 3];
    plat_send(sock, f, o);
}
static void ws_send_pong(const unsigned char *p, int n) {
    unsigned char f[140]; int o = 0;
    if (n > 125) n = 125;
    f[o++] = 0x8A; f[o++] = 0x80 | n;
    for (int i = 0; i < 4; i++) f[o++] = 0;
    for (int i = 0; i < n; i++) f[o++] = p[i];
    plat_send(sock, f, o);
}
static void ws_close(const char *why) {
    if (sock >= 0) plat_close(sock);
    sock = -1; wsState = 0; rxn = 0; msgn = 0; layoutOk = 0; live.connected = 0;
    tNextTry = plat_ms() + 2000;
    char l[128] = "DS1 disconnected: "; u_app(l, 128, why); plat_log(l);
    if (dtc.state == DTC_STOPPING || dtc.state == DTC_READING) { dtc.state = DTC_FAILED; u_cpy(dtc.status, "DS1 disconnected", 96); }
    logger_end("DS1 disconnected");
}
static void dtc_text(const char *p, int n);
static void handle_message(int op, unsigned char *p, int n) {
    if (op == 1) {
        if (n > 0 && p[0] != '[') dtc_text((const char *)p, n);
        else if (n > 0 && (find((const char *)p, n, "\"ECUS\"") >= 0 || find((const char *)p, n, "\"DIR\"") >= 0))
            dtc_text((const char *)p, n);
        else if (n > 0 && p[0] == '[' && find((const char *)p, n, "\"byte_offset\"") >= 0) {
            parse_layout((const char *)p, n);
            layoutOk = 1; live.connected = 1;
            char l[96] = "channel layout: "; u_appi(l, 96, nitems); plat_log(l);
        }
    } else if (op == 2 && n > 12) {
        int r = p[0];
        if (r < MAX_RASTER) {
            int len = n - 5; if (len > RASTER_BYTES) len = RASTER_BYTES;
            mcpy(raster[r], p + 5, len); rasterLen[r] = len;
            if (layoutOk) {
                update_live();
                if (r == 1) {   /* fast raster: feed the performance timers with the DS1 timestamp */
                    unsigned ts = p[1] | (p[2] << 8) | (p[3] << 16) | ((unsigned)p[4] << 24);
                    perf_sample(ts / 1000.0, live.speedKmh, live.pedal, live.rpm, live.boostBar);
                    health_sample();
                    logger_sample(ts / 1000.0);
                }
            }
        }
        framesThisSec++;
    }
}
static void ws_parse(void) {
    int pos = 0;
    while (1) {
        if (rxn - pos < 2) break;
        unsigned char b0 = rx[pos], b1 = rx[pos + 1];
        int hdr = 2; long len = b1 & 0x7f;
        if (len == 126) { if (rxn - pos < 4) break; len = (rx[pos + 2] << 8) | rx[pos + 3]; hdr = 4; }
        else if (len == 127) { if (rxn - pos < 10) break; len = 0; for (int i = 0; i < 8; i++) len = (len << 8) | rx[pos + 2 + i]; hdr = 10; }
        int masked = (b1 & 0x80) != 0;
        if (masked) hdr += 4;
        if (len > RXBUF - 16 || len < 0) { ws_close("frame too large"); return; }
        if (rxn - pos < hdr + len) break;
        unsigned char *p = rx + pos + hdr;
        if (masked) { unsigned char *mk = rx + pos + hdr - 4; for (long i = 0; i < len; i++) p[i] ^= mk[i & 3]; }
        int op = b0 & 0x0f, fin = (b0 & 0x80) != 0;
        if (op == 9) ws_send_pong(p, (int)len);
        else if (op == 8) { ws_close("server closed"); return; }
        else if (op != 10) {
            if (op != 0) { msgop = op; msgn = 0; }
            if (msgn + len <= RXBUF) { mcpy(msg + msgn, p, (int)len); msgn += (int)len; }
            if (fin) { handle_message(msgop, msg, msgn); msgn = 0; }
        }
        pos += hdr + (int)len;
    }
    if (pos > 0) { for (int i = pos; i < rxn; i++) rx[i - pos] = rx[i]; rxn -= pos; }
}

static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

void core_init(const char *ip) {
    health_init();
    u_cpy(ds1ip, ip, 64);
    for (int w = 0; w < V_COUNT; w++) widx[w] = -1;
    double n = u_nan();
    live.boostBar = live.rpm = live.lambda = live.iat = live.coolant = live.oil = n;
    live.ethanol = live.timing = live.knock = live.speedKmh = live.pedal = live.oilLevelEcu = live.battery = n;
    live.boostTgtHpa = live.boostB1Hpa = live.boostB2Hpa = live.wgdc = live.ambientHpa = n;
    tNextTry = 0; tFpsStart = plat_ms();
    perf_init();
}
int core_connected(void) { return wsState == 2 && layoutOk; }

void core_poll(void) {
    long now = plat_ms();
    if (now - tFpsStart >= 1000) { live.ds1Fps = framesThisSec; framesThisSec = 0; tFpsStart = now; }
    if (wsState == 0) {
        if (now < tNextTry) return;
        sock = plat_connect(ds1ip, 9997);
        if (sock < 0) { tNextTry = now + 2000; return; }
        char req[300] = "GET / HTTP/1.1\r\nHost: ";
        u_app(req, 300, ds1ip); u_app(req, 300, ":9997\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: ");
        char key[25]; unsigned char kb[16];
        for (int i = 0; i < 16; i++) kb[i] = (unsigned char)plat_rand();
        int o = 0;
        for (int i = 0; i < 16; i += 3) {
            int b = kb[i] << 16; if (i + 1 < 16) b |= kb[i + 1] << 8; if (i + 2 < 16) b |= kb[i + 2];
            key[o++] = B64[(b >> 18) & 63]; key[o++] = B64[(b >> 12) & 63];
            key[o++] = i + 1 < 16 ? B64[(b >> 6) & 63] : '=';
            key[o++] = i + 2 < 16 ? B64[b & 63] : '=';
        }
        key[o] = 0;
        u_app(req, 300, key); u_app(req, 300, "\r\nSec-WebSocket-Version: 13\r\nOrigin: http://"); u_app(req, 300, ds1ip); u_app(req, 300, "\r\n\r\n");
        u_cpy(req_, req, 300);
        reqSent = plat_send(sock, (const unsigned char *)req_, u_len(req_)) > 0;
        wsState = 1; tConnect = now; tLastRx = now; rxn = 0;
        sentInit = sentStart = 0;
        return;
    }
    if (wsState == 1 && !reqSent) {          /* TCP connect still in progress */
        reqSent = plat_send(sock, (const unsigned char *)req_, u_len(req_)) > 0;
        if (!reqSent) { if (now - tConnect > 5000) ws_close("connect timeout"); return; }
        tConnect = now;
    }
    while (rxn < RXBUF) {
        int r = plat_recv(sock, rx + rxn, RXBUF - rxn);
        if (r < 0) { ws_close("connection lost"); return; }
        if (r == 0) break;
        rxn += r; tLastRx = now;
    }
    if (wsState == 1) {
        int e = find((const char *)rx, rxn, "\r\n\r\n");
        if (e >= 0) {
            if (find((const char *)rx, e, " 101") < 0) { ws_close("upgrade refused"); return; }
            int hl = e + 4; for (int i = hl; i < rxn; i++) rx[i - hl] = rx[i]; rxn -= hl;
            wsState = 2; tConnect = now; plat_log("DS1 connected");
        } else if (now - tConnect > 5000) { ws_close("handshake timeout"); return; }
        else return;
    }
    if (!sentInit && now - tConnect > 1000) { ws_send_text("init"); sentInit = 1; }
    if (!sentStart && now - tConnect > 2000) { ws_send_text("ds2start"); sentStart = 1; tNextSignal = now + 3000; }
    if (sentStart) dtc_poll(now);
    if (sentStart && now > tNextSignal) { ws_send_text("signal"); tNextSignal = now + 3000; }
    ws_parse();
    if (wsState == 2 && now - tLastRx > 6000) ws_close("no data for 6 s");
}
void core_shutdown(void) {
    if (wsState == 2) ws_send_text("ds2stop");
    if (sock >= 0) plat_close(sock);
    sock = -1; wsState = 0;
}
