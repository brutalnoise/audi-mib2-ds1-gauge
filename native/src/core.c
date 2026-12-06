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
    }
    char l[160] = "config: mass "; u_appf(l, 160, perf.massKg, 0); u_app(l, 160, " kg, CdA ");
    u_appf(l, 160, perf.cda, 2); u_app(l, 160, ", Crr "); u_appf(l, 160, perf.crr, 3);
    u_app(l, 160, ", factor "); u_appf(l, 160, perf.whpFactor, 2);
    plat_log(l);
    char ul[160] = "units: "; u_app(ul, 160, u_speedName()); u_app(ul, 160, units.psi ? ", psi" : ", bar");
    u_app(ul, 160, units.fahrenheit ? ", F" : ", C"); u_app(ul, 160, units.afr ? ", AFR" : ", lambda");
    u_app(ul, 160, ", timers 0-"); u_appf(ul, 160, units.t1To, 0); u_app(ul, 160, " and ");
    u_appf(ul, 160, units.t2From, 0); u_app(ul, 160, "-"); u_appf(ul, 160, units.t2To, 0);
    plat_log(ul);
    if (units.t2To <= units.t2From) { units.t2To = units.t2From + 50; }
    char tl[160] = "trigger: key "; u_appi(tl, 160, trig.key); u_app(tl, 160, ", taps "); u_appi(tl, 160, trig.taps);
    u_app(tl, 160, ", blip "); u_appi(tl, 160, trig.blip); u_app(tl, 160, ", hide_gear "); u_appi(tl, 160, trig.hideGear);
    u_app(tl, 160, ", show_sport "); u_appi(tl, 160, trig.showSport);
    plat_log(tl);
}

/* ======================= channel layout ======================= */
typedef struct { char var[40]; int raster, off, size, mask, shift, sgn; double scale, offset; } Item;
#define MAX_ITEMS 320
static Item items[MAX_ITEMS];
static int nitems = 0;
#define MAX_RASTER 8
#define RASTER_BYTES 1024
static unsigned char raster[MAX_RASTER][RASTER_BYTES];
static int rasterLen[MAX_RASTER];

enum { V_PSRG, V_PU, V_RPM, V_L1, V_L2, V_IAT, V_CLT, V_OIL, V_ETH, V_IGN, V_PED,
       V_WFL, V_WFR, V_WRL, V_CRC, V_SPORT, V_GEAR,
       V_K1, V_K2, V_K3, V_K4, V_K5, V_K6, V_K7, V_K8, V_COUNT };
static const char *wanted[V_COUNT] = { "psrg_w", "pu_w", "nmot_w", "lamsoni_w", "lamsoni2_w", "tans", "tmot",
    "toel", "ethanolpercent", "zwist", "wped_w", "VehV_vWhlFrtL", "VehV_vWhlFrtR", "VehV_vWhlRrL",
    "CrC_stKey", "DrvPrgSwt_stSportLvr_mp", "gangi",
    "wkrv", "wkrv_2", "wkrv_3", "wkrv_4", "wkrv_5", "wkrv_6", "wkrv_7", "wkrv_8" };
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
static double val(int w) {
    int k = widx[w]; if (k < 0) return u_nan();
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
    live.iat = val(V_IAT); live.coolant = val(V_CLT); live.oil = val(V_OIL);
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
Trig trig = { -1, 2, 700, 1500, 1, -999, -999, 15, 0 };
static int request = 0;
int core_take_request(void) { int r = request; request = 0; return r; }
int core_gear(void) { return curGear; }
static void req(int r, const char *why) { request = r; char l[80] = "trigger: "; u_app(l, 80, why); plat_log(l); }

/* Stalk: the resting value is learnt (any value held for 3 s). A "tap" is leaving the
 * resting value and coming back within tap_max_ms. trigger_taps taps inside
 * tap_window_ms toggle the gauges. trigger_key < 0 accepts any key. A held key
 * (normal cruise use) never counts. */
static void trigger_update(int ci, int si, int gi) {
    long now = plat_ms();
    static int stable = -999, idle = -999, pressed = 0, taps = 0, lastSport = -999;
    static long tStable, tPress, tFirst;
    if (ci >= 0) {
        if (ci != stable) { stable = ci; tStable = now; }
        if (now - tStable >= 3000 && ci != idle) {
            idle = ci; pressed = 0; taps = 0;
            char l[64] = "stalk rest value "; u_appi(l, 64, idle); plat_log(l);
        }
        if (idle != -999) {
            if (!pressed && ci != idle && (trig.key < 0 || ci == trig.key)) { pressed = 1; tPress = now; }
            else if (pressed && ci == idle) {
                pressed = 0;
                if (now - tPress <= trig.tapMaxMs) {
                    if (taps == 0 || now - tFirst > trig.windowMs) { taps = 1; tFirst = now; } else taps++;
                    if (taps >= trig.taps) { taps = 0; req(1, "stalk taps -> toggle"); }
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
            if (blips >= 3) { blips = 0; req(1, "throttle blips -> toggle"); }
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

/* ======================= WebSocket client ======================= */
static char ds1ip[64];
static int sock = -1, wsState = 0;          /* 0 down, 1 handshaking, 2 open */
static long tConnect, tNextTry, tLastRx, tNextSignal;
static int sentInit, sentStart, layoutOk, reqSent;
static char req_[300];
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
}
static void handle_message(int op, unsigned char *p, int n) {
    if (op == 1) {
        if (n > 0 && p[0] == '[' && find((const char *)p, n, "\"byte_offset\"") >= 0) {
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
    u_cpy(ds1ip, ip, 64);
    for (int w = 0; w < V_COUNT; w++) widx[w] = -1;
    double n = u_nan();
    live.boostBar = live.rpm = live.lambda = live.iat = live.coolant = live.oil = n;
    live.ethanol = live.timing = live.knock = live.speedKmh = live.pedal = n;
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
    if (sentStart && now > tNextSignal) { ws_send_text("signal"); tNextSignal = now + 3000; }
    ws_parse();
    if (wsState == 2 && now - tLastRx > 6000) ws_close("no data for 6 s");
}
void core_shutdown(void) {
    if (wsState == 2) ws_send_text("ds2stop");
    if (sock >= 0) plat_close(sock);
    sock = -1; wsState = 0;
}
