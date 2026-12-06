/* DS1 gauge core: platform-neutral parts (no libc headers needed). */
#ifndef DS1_CORE_H
#define DS1_CORE_H

#define FB_W 800
#define FB_H 480

/* ---- services the platform layer must provide ---- */
int  plat_connect(const char *ip, int port);          /* handle >=0 or -1 */
int  plat_send(int h, const unsigned char *b, int n);  /* bytes or -1 */
int  plat_recv(int h, unsigned char *b, int n);        /* non-blocking: >0 bytes, 0 none, -1 closed */
void plat_close(int h);
long plat_ms(void);                                    /* monotonic milliseconds */
void plat_log(const char *s);
void plat_append(const char *line);                    /* append one line to the results file */
unsigned plat_rand(void);

/* ---- shared helpers (util in core.c) ---- */
int  u_len(const char *s);
void u_cpy(char *d, const char *s, int max);
void u_app(char *d, int max, const char *s);
void u_appi(char *d, int max, long v);
void u_appf(char *d, int max, double v, int dec);      /* fixed decimals, "--" for NaN */
int  u_isnan(double v);
double u_nan(void);
double u_sqrt(double v);
double u_sin(double a);
double u_cos(double a);
double u_atan2(double y, double x);

/* ---- live values (decoded, NaN when unknown) ---- */
typedef struct {
    double boostBar, rpm, lambda, iat, coolant, oil, ethanol, timing, knock;
    double speedKmh, pedal;
    int ds1Fps, connected;
} Live;
extern Live live;

/* ---- performance results ---- */
typedef struct {
    int state100, state200;                 /* 0 idle, 1 ready, 2 running, 3 done */
    double run100, run200;                  /* running elapsed (s) */
    double last100, best100, last200, best200;
    double whpLive, whpPeak, whpPeakRpm;    /* current/last pull */
    int inPull;
    double massKg, cda, crr, whpFactor;
} Perf;
extern Perf perf;

/* ---- display units (ds1gauge.cfg: units / speed_unit / boost_unit / temp_unit / lambda_unit) ---- */
typedef struct {
    int mph, psi, fahrenheit, afr;
    double afrStoich;                 /* 0 = from ethanol content */
    double t1To, t2From, t2To;        /* timer speeds in the display speed unit */
} Units;
extern Units units;
double u_speed(double kmh);           /* km/h -> display unit */
double u_kmh(double disp);            /* display unit -> km/h */
double u_temp(double c);
double u_boost(double bar);
double u_lambda(double lam, double ethanolPct);
const char *u_speedName(void);        /* "KM/H" / "MPH" */

/* ---- show/hide triggers (daemon mode) ---- */
typedef struct { int key, taps, tapMaxMs, windowMs, blip, hideGear, showSport, hideNoDataS, autoHideMin; } Trig;
extern Trig trig;
int core_take_request(void);       /* 0 none, 1 toggle, 2 show, 3 hide */
int core_gear(void);

/* ---- core API ---- */
extern unsigned char fb[FB_W * FB_H * 3];              /* RGB, top row first */
void core_init(const char *ds1_ip);
void core_config(const char *text);                     /* key=value lines */
void core_poll(void);
int  core_connected(void);
void core_shutdown(void);
void render_init(void);
void render_frame(int screenFps);
/* perf.c */
void perf_init(void);
void perf_sample(double tSec, double kmh, double pedal, double rpm, double boostBar);

#endif
