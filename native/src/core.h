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
void plat_data_append(const char *name, const char *line);   /* append a line to <data dir>/<name> */
int  plat_data_read(const char *name, char *buf, int max);    /* whole file, 0-terminated; bytes read or -1 */
int  plat_logo_read(unsigned char *buf, int max);             /* the cluster logo (logo.bmp); bytes or -1 */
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
    double speedKmh, pedal, oilLevelEcu, battery;                   /* battery: ubsq, volts */
    double boostTgtHpa, boostB1Hpa, boostB2Hpa, wgdc, ambientHpa;   /* pvds_w, pvdg1_w, pvdg2_w, tvldste_w, pu_w */     /* oilLevelEcu: the ECU's Oil_lvl through the DS1 (raw) */
    int ds1Fps, connected;
} Live;
extern Live live;

/* ---- health.c: knock hold, clutch slip, car data from the keys add-on ---- */
typedef struct {
    double knockWorst, knockWorstRpm; int knockShown, wot;   /* worst knock above knock_min_rpm in the last full-throttle run */
    int gear; double slipPct;                                 /* estimated gear, clutch slip in % (NaN = unknown) */
    int oilLevel, oilWarn, oilSystem;                         /* from the menu software; -1 = no data */
    double batRest, batCrank; long tCrank;                                 /* battery: volts before the last start, lowest while cranking (NaN = not seen) */
    double gpsSpeed, gpsHeight, gpsHdop; int gpsSats, gpsState; long tGps;   /* raw GPS values */
} Health;
/* turbo check: one entry per full-throttle pull (deviations in bar, actual - target) */
#define TURBO_N 10
typedef struct { double target, dev1, dev2, wgMax, rpmFrom, rpmTo; int verdict; char when[20]; } TurboPull;
enum { TURBO_OK, TURBO_LOW, TURBO_UNDER, TURBO_BANKS };
extern TurboPull turboHist[TURBO_N]; extern int turboN;   /* newest first */
extern double turboLowBar, turboUnderBar, turboBankBar;
int  core_clock(int *d);               /* real date/time (from the car's clock via the add-on, else the MMI's); 1 = valid */
void health_load(void);                /* read the saved turbo record */
extern Health health;
extern int knockMinRpm, knockHoldS, shiftRpm, shiftStartRpm;
extern double slipWarnPct;
void health_init(void);
void health_sample(void);
int  health_line(const char *l);       /* a car-data line from the add-on; 1 = handled */
const char *health_oil_text(void);

/* ---- performance results ---- */
#define DYNO_BINS 90                        /* 0..9000 rpm in 100 rpm steps */
#define HIST_N 9
typedef struct {
    int state100, state200;                 /* 0 idle, 1 ready, 2 running, 3 done */
    double run100, run200;                  /* running elapsed (s) */
    double last100, best100, last200, best200;
    double whpLive, whpPeak, whpPeakRpm;    /* current/last pull */
    int inPull;
    double massKg, cda, crr, whpFactor;
    /* dyno: max wheel hp per 100-rpm bin (NaN = no data) for the last and the best pull */
    double lastBin[DYNO_BINS], bestBin[DYNO_BINS];
    double lastPeak, lastPeakRpm, lastBoost, lastFrom, lastTo;   /* last finished pull (speeds in km/h) */
    int lastSpinPct;                                              /* share of samples dropped as wheelspin */
    double bestPeak, bestPeakRpm, bestBoost;
    int pulls;                                                     /* finished pulls since start */
    /* run history, newest first: text lines for the RUNS page */
    char hist[HIST_N][64];
    int histBest[HIST_N];                   /* 1 = new best when it happened */
    int histN;
} Perf;
extern Perf perf;

/* ---- display units (ds1gauge.cfg: units / speed_unit / boost_unit / temp_unit / lambda_unit) ---- */
typedef struct {
    int mph, psi, fahrenheit, afr;
    double afrStoich;                 /* 0 = from ethanol content */
    double t1To, t2From, t2To;        /* timer speeds in the display speed unit */
    int power;                        /* 0 hp, 1 PS, 2 kW */
} Units;
extern Units units;
double u_speed(double kmh);           /* km/h -> display unit */
double u_kmh(double disp);            /* display unit -> km/h */
double u_temp(double c);
double u_boost(double bar);
double u_lambda(double lam, double ethanolPct);
const char *u_speedName(void);        /* "KM/H" / "MPH" */
double u_power(double hp);
const char *u_powerName(void);        /* "HP" / "PS" / "KW" */

/* ---- pages (turn the MMI knob to change page) ---- */
enum { PAGE_GAUGES, PAGE_DYNO, PAGE_RUNS, PAGE_CODES, PAGE_KINDS };

/* ---- fault codes (read-only; the DS1 runs its own read-codes script) ---- */
#define DTC_MAX 24
enum { DTC_NONE, DTC_STOPPING, DTC_READING, DTC_DONE, DTC_FAILED, DTC_NOSCRIPT, DTC_MOVING };
typedef struct {
    int state, n;
    char ecu[32], script[96];
    char code[DTC_MAX][40];
    int vag[DTC_MAX];                 /* 1 = VAG-specific code (*_y), 0 = OBD code (*_z) */
    char status[96], question[96];
    long tStart, tDone;
    int op;                           /* 0 read, 1 clear (followed by a read) */
    int armed; long tArm;             /* clear armed by a knob press; confirmed by a second press */
    int cleared; long tCleared;       /* last clear finished */
} Dtc;
extern Dtc dtc;
void core_dtc_read(void);             /* start a read (only standing still) */
int  core_dtc_arm(void);              /* knob press on the Codes page: ask for confirmation */
int  core_dtc_confirm(void);          /* second knob press while armed: clear, then read again */
extern int pageList[PAGE_KINDS], nPages;

/* ---- cluster screen (between the dials): items in order; the first one is shown large ---- */
enum { CL_BOOST, CL_OIL, CL_COOLANT, CL_IAT, CL_KNOCK, CL_LAMBDA, CL_RPM, CL_TIMING, CL_SPEED, CL_PEDAL,
       CL_ETHANOL, CL_POWER, CL_OILLEVEL, CL_SLIP, CL_BATTERY, CL_KINDS };
#define CLUSTER_MAX 6
extern int clusterList[CLUSTER_MAX], nCluster, clusterContext;
extern int clusterLeft, clusterRight;   /* items of the curved side bars (CL_*, -1 = none) */
extern int clusterRingX, clusterRingY, clusterRingR, clusterRightExtra, clusterBottom;   /* visible area between the dial rings */   /* visible area between the dial rings */
extern int oilLevelMax;                 /* oil level value that fills the graph */
int core_cluster_kind(const char *name);   /* "oil" -> CL_OIL, -1 unknown */

/* ---- CSV logging (logger.c; files on the SD card) ---- */
typedef struct { int mode, hz; } LogCfg;          /* mode 0 off, 1 main values, 2 every channel */
extern LogCfg logcfg;
void logger_sample(double tSec);                  /* after each fast-raster frame */
void logger_end(const char *why);                 /* DS1 gone: close the file */
const char *logger_state(void);                   /* short text for the header */
int  core_nchan(void);
const char *core_chan_name(int k);
double core_chan_val(int k);
/* platform: SD card files */
int  plat_sd_open(const char *name);              /* opens <SD>/DS1_logs/<name> for writing; 0 ok */
int  plat_sd_exists(const char *name);   /* DS1_logs/<name> exists on a card */
void plat_sd_write(const char *s, int n);
void plat_sd_flush(void);
void plat_sd_close(void);
int  plat_sd_rename(const char *name);            /* the open log gets this name (closed, renamed, reopened); 0 ok */
void plat_sd_stamp(long epoch);                   /* "date modified" of the last log file (local wall time as seconds) */
long core_epoch(const int *ymdhms);              /* wall time -> seconds since 1970 (no time zone) */
void core_from_epoch(long e, int *ymdhms);
int  plat_clock(int *ymdhms);                     /* local date/time; 0 if the clock looks unset */

/* ---- show/hide triggers (daemon mode) ---- */
typedef struct { int key, taps, tapMaxMs, windowMs, blip, hideGear, showSport, hideNoDataS, autoHideMin;
                 int stalk, keys, keyPort, hideOnMmiKeys, starHoldMs; } Trig;
extern Trig trig;
/* requests: 0 none, 1 stalk taps (next page / hide), 2 show, 3 hide, 4 show/hide, 5 stalk held 3 s,
 *           6 star press, 7 knob right, 8 knob left, 9 knob press, 10 another MMI key (MENU, BACK, ...) */
enum { REQ_NONE, REQ_STALK_TAPS, REQ_SHOW, REQ_HIDE, REQ_TOGGLE, REQ_STALK_HOLD,
       REQ_STAR, REQ_KNOB_NEXT, REQ_KNOB_PREV, REQ_KNOB_PRESS, REQ_MMI_KEY, REQ_STAR_HOLD };
int core_take_request(void);
void core_request(int r, const char *why);
/* what the screen should do after a request (ui_handle) */
typedef struct { int shown, page; } Ui;
enum { UI_NONE, UI_SHOW, UI_HIDE, UI_PAGE, UI_CLUSTER };      /* UI_CLUSTER: toggle the cluster view */
int ui_handle(Ui *u, int r);       /* updates u->page; the caller switches the screen for UI_SHOW / UI_HIDE */
/* keys.c: star button and MMI knob through the ds1keys add-on in the menu software */
void keys_poll(void);
void keys_set_shown(int on);          /* tells the add-on whether to keep the knob for the gauge */
void keys_set_cluster(int on);        /* asks the add-on to show our context on the cluster, or the map again */
int  keys_connected(void);
int  plat_connect_local(const char *ip, int port);      /* like plat_connect, without the DS1 address lookup */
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
void render_page(int page, int screenFps);
#define CL_H 298                      /* cluster screen height (width FB_W) */
void render_cluster(void);           /* draws the cluster page into the top CL_H rows of fb */
/* perf.c */
void perf_init(void);
void perf_sample(double tSec, double kmh, double pedal, double rpm, double boostBar);
int perf_spin_pct(void);                    /* wheelspin share of the current/last pull, % */
#define SPIN_WARN_PCT 4                     /* above this a pull is flagged and never "best" */

#endif
