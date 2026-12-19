/* CSV logging of the DS1 data to the SD card (DS1_logs/ on the card).
 * One file per drive: a file opens when the engine runs and data comes in, and closes
 * when the DS1 goes away or the engine has been off for 60 s. Rows are written at
 * log_hz from the fast raster. "main" = the values on the gauges in the units the user
 * chose; "all" = every channel the DS1 sends, in its own (metric) units.
 * Without a card nothing is written; the card is looked for again every 10 s. */
#include "core.h"

static int open_ = 0, rows = 0, numbered = 0;
static double tStart = -1, tLastRow = -1, tEngineOff = -1;
static long tNextCardTry = 0;
static char state[40] = "";
static char row[8192];

const char *logger_state(void) { return state; }

static void num(char *r, int max, double v, int dec) {
    if (u_isnan(v)) { u_app(r, max, ","); return; }
    u_app(r, max, ","); u_appf(r, max, v, dec);
}
/* fewest decimals that keep the value (up to 4), for raw channels */
static void numAuto(char *r, int max, double v) {
    if (u_isnan(v)) { u_app(r, max, ","); return; }
    int dec = 0; double a = v < 0 ? -v : v;
    while (dec < 4) {
        double m = 1; for (int i = 0; i < dec; i++) m *= 10;
        double x = a * m; long xi = (long)(x + 0.5);
        if (x - xi < 1e-6 && xi - x < 1e-6) break;
        dec++;
    }
    num(r, max, v, dec);
}

static void two(char *s, int max, int v) { if (v < 10) u_app(s, max, "0"); u_appi(s, max, v); }

static void dated_name(char *name, const int *d) {
    u_cpy(name, "ds1_", 64);
    u_appi(name, 64, d[0]); two(name, 64, d[1]); two(name, 64, d[2]); u_app(name, 64, "_");
    two(name, 64, d[3]); two(name, 64, d[4]); two(name, 64, d[5]);
    u_app(name, 64, logcfg.mode == 2 ? "_all.csv" : ".csv");
}

static int start_file(void) {
    char name[64] = "ds1_";
    int d[6];
    numbered = 0;
    if (core_clock(d)) {
        dated_name(name, d);
    } else {
        numbered = 1;
        /* the MMI's clock is not set (it starts at 1970 at every boot): number the files instead,
         * taking the next number that is free on the card, so a drive never overwrites another */
        int free = 0;
        for (int n = 1; n <= 9999 && !free; n++) {
            u_cpy(name, "ds1_", 64);
            if (n < 1000) u_app(name, 64, "0"); if (n < 100) u_app(name, 64, "0"); if (n < 10) u_app(name, 64, "0");
            u_appi(name, 64, n);
            u_app(name, 64, logcfg.mode == 2 ? "_all.csv" : ".csv");
            if (!plat_sd_exists(name)) free = 1;
        }
        if (!free) return 0;
    }
    if (plat_sd_open(name)) return 0;
    row[0] = 0;
    if (logcfg.mode == 2) {
        u_app(row, sizeof row, "time_s");
        for (int k = 0; k < core_nchan(); k++) { u_app(row, sizeof row, ","); u_app(row, sizeof row, core_chan_name(k)); }
    } else {
        const char *sp = units.mph ? "mph" : "kmh", *t = units.fahrenheit ? "f" : "c";
        u_app(row, sizeof row, "time_s,rpm,boost_"); u_app(row, sizeof row, units.psi ? "psi" : "bar");
        u_app(row, sizeof row, units.afr ? ",afr" : ",lambda");
        u_app(row, sizeof row, ",intake_"); u_app(row, sizeof row, t);
        u_app(row, sizeof row, ",coolant_"); u_app(row, sizeof row, t);
        u_app(row, sizeof row, ",oil_"); u_app(row, sizeof row, t);
        u_app(row, sizeof row, ",ethanol_pct,timing_deg,knock_deg,speed_"); u_app(row, sizeof row, sp);
        u_app(row, sizeof row, ",pedal_pct,gear,wheel_"); u_app(row, sizeof row, units.power == 2 ? "kw" : (units.power == 1 ? "ps" : "hp"));
    }
    /* both modes: derived values and car data from the keys add-on (GPS raw, for calibration) */
    u_app(row, sizeof row, ",slip_gear,slip_pct,oil_level_mmi,oil_status_mmi,oil_level_ecu,gps_speed_raw,gps_height_raw,gps_sats,gps_hdop,battery_v");
    u_app(row, sizeof row, "\n");
    plat_sd_write(row, u_len(row));
    char l[96] = "csv log started: DS1_logs/"; u_app(l, 96, name); plat_log(l);
    open_ = 1; rows = 0; tLastRow = -1;
    u_cpy(state, "REC", 40);
    return 1;
}

void logger_end(const char *why) {
    if (!open_) return;
    plat_sd_close();
    { int d[6]; if (core_clock(d)) plat_sd_stamp(core_epoch(d)); }   /* "date modified" on the card */
    char l[96] = "csv log closed ("; u_app(l, 96, why); u_app(l, 96, "), rows "); u_appi(l, 96, rows); plat_log(l);
    open_ = 0; state[0] = 0;
}

void logger_sample(double t) {
    if (logcfg.mode == 0) return;
    int running = !u_isnan(live.rpm) && live.rpm > 300;
    if (!open_) {
        if (!running) return;
        long now = plat_ms();
        if (now < tNextCardTry) return;
        if (!start_file()) { tNextCardTry = now + 10000; u_cpy(state, "NO CARD", 40); return; }
        tStart = t; tEngineOff = -1;
    }
    /* engine off for 60 s -> end of the drive */
    if (running) tEngineOff = -1;
    else { if (tEngineOff < 0) tEngineOff = t; else if (t - tEngineOff > 60) { logger_end("engine off"); return; } }
    if (t < tStart) tStart = t;                    /* DS1 clock restarted */
    /* the car's clock arrived after the file was started (the add-on starts a few minutes
     * after boot): give the file its dated name, from the time the drive started */
    if (numbered) {
        int d[6];
        if (core_clock(d)) {
            numbered = 0;
            core_from_epoch(core_epoch(d) - (long)(t - tStart + 0.5), d);
            char name[64]; dated_name(name, d);
            if (!plat_sd_exists(name) && plat_sd_rename(name) == 0) { char l[96] = "csv log renamed: DS1_logs/"; u_app(l, 96, name); plat_log(l); }
        }
    }
    if (tLastRow >= 0 && t - tLastRow < 1.0 / logcfg.hz - 0.002) return;
    tLastRow = t;
    row[0] = 0; u_appf(row, sizeof row, t - tStart, 3);
    if (logcfg.mode == 2) {
        for (int k = 0; k < core_nchan(); k++) numAuto(row, sizeof row, core_chan_val(k));
    } else {
        num(row, sizeof row, live.rpm, 0);
        num(row, sizeof row, u_boost(live.boostBar), units.psi ? 1 : 3);
        num(row, sizeof row, u_lambda(live.lambda, live.ethanol), units.afr ? 2 : 3);
        num(row, sizeof row, u_temp(live.iat), 1);
        num(row, sizeof row, u_temp(live.coolant), 1);
        num(row, sizeof row, u_temp(live.oil), 1);
        num(row, sizeof row, live.ethanol, 0);
        num(row, sizeof row, live.timing, 2);
        num(row, sizeof row, live.knock, 2);
        num(row, sizeof row, u_speed(live.speedKmh), 1);
        num(row, sizeof row, live.pedal, 1);
        num(row, sizeof row, core_gear() < 0 ? u_nan() : core_gear(), 0);
        num(row, sizeof row, perf.inPull ? u_power(perf.whpLive) : u_nan(), 0);
    }
    int gpsFresh = health.tGps && plat_ms() - health.tGps < 2000;
    num(row, sizeof row, health.gear ? health.gear : u_nan(), 0);
    num(row, sizeof row, health.slipPct, 2);
    num(row, sizeof row, health.oilLevel < 0 ? u_nan() : health.oilLevel, 0);
    num(row, sizeof row, health.oilWarn < 0 ? u_nan() : health.oilWarn, 0);
    num(row, sizeof row, live.oilLevelEcu, 2);
    num(row, sizeof row, gpsFresh ? health.gpsSpeed : u_nan(), 0);
    num(row, sizeof row, gpsFresh ? health.gpsHeight : u_nan(), 0);
    num(row, sizeof row, gpsFresh ? health.gpsSats : u_nan(), 0);
    num(row, sizeof row, gpsFresh ? health.gpsHdop : u_nan(), 1);
    num(row, sizeof row, live.battery, 1);
    u_app(row, sizeof row, "\n");
    plat_sd_write(row, u_len(row));
    rows++;
    if (rows % logcfg.hz == 0) plat_sd_flush();     /* about once a second */
}
