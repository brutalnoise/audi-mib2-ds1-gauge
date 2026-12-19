# Changelog

## v1.2.0 - 2026-12-19
Update: run `ds1gauge_install.zip`, then `ds1keys_enable.zip` once more (the add-on now also reads the car's clock, oil level and GPS speed). Your `ds1gauge.cfg` is replaced with the new defaults.

**Cluster view**
- New layout: curved, segmented bars along both dial rings with scale ticks (default boost left, intake air right; `cluster_left`, `cluster_right`), a big boost value or your own logo in the middle (`logo.bmp` on the SD card when installing), segmented shift lights along the top (`shift_start_rpm`, `shift_rpm`)
- Shape measured from the S6 C7.5 cluster: the ring edge is a circle concentric with the dial (`cluster_ring_x/y/r`, `cluster_right_extra`); the bars stay clear of the bezel and reach into the top corners
- The tiles run to the bottom, with the values kept above the street name / "offroad" the cluster draws over the map (`cluster_bottom`)
- New tiles: `battery` (volts, green while charging; for a minute after each start it shows the lowest voltage while cranking), `slip` (clutch slip), `oillevel`. Default tiles: oil, coolant, knock, lambda, battery, slip

**Health**
- **Turbo check** on the dyno page: each full-throttle pull compares both turbos' boost (bank 1 / bank 2) with the ECU's target, with max wastegate duty, a verdict (OK / BOOST LOW / UNDERBOOST / BANKS DIFFER) and bars for the last 10 pulls; the record is kept with dates in `turbo.txt`
- **Knock hold:** after a full-throttle run the knock tile shows that run's worst correction above 3000 rpm and its rpm for 10 s (`knock_min_rpm`, `knock_hold_s`); low-rpm part-throttle knock is ignored
- **Clutch slip** on the RPM tile (`G4  SLIP 0.3%`), red above `slip_warn_pct` under load. Uses gear ratios measured on an S6 C7.5 and checks the ECU's gear against the ratio (it reports 6 in 7th); kickdowns are not counted as slip
- **Oil level** on the oil tile, from the menu software (keys add-on) and the ECU (`Oil_lvl`)
- **Battery voltage** (`ubsq`) on the cluster, in the logs, and the cranking dip at each start in the gauge log

**Logging**
- Log files are named from the car's clock (`ds1_YYYYMMDD_HHMMSS.csv`, or `_all.csv`), renamed to the drive's start time if the clock arrives after the drive started, with the right "date modified" on the card. Without a clock they are numbered (`ds1_0001.csv`) and never overwrite each other
- New columns in both modes: gear and slip, oil level (menu software and ECU), raw GPS speed/height/satellites/HDOP, battery voltage

**Keys add-on**
- Reads the car's clock, oil level and GPS speed/height from the menu software (read-only; no position is passed on). The date and time are accepted in either order

## v1.1.0
- Dyno page: wheel power against rpm for the last and best pull, with peak, rpm, boost and speed range
- Runs page: history of timer runs and pulls, best times
- CSV logging to the SD card (`log=main|all|off`, `log_hz`), one file per drive, REC in the header
- Fault codes page: reads codes with the DS1's own `<ECU>_DTC.csv` script, standing still
- Clear fault codes: press the MMI knob on the Codes page, then press again to confirm (runs only `<ECU>_Reset.csv`, then reads again)
- Power estimate: ignores gear shifts and wheelspin spikes, peak must hold for 0.5 s, pulls with wheelspin are flagged and never "best", dyno curve only above 50 km/h. A wet-road run that read 950 whp before now reads correctly (tested with simulated wheelspin).
- **Keys add-on** (`ds1keys_enable.zip`, source in `hmi/`): our own small bundle in Audi's menu software. Star button = show / hide, MMI knob turn = page, knob press = page action; while the gauge is shown the hidden menu doesn't see the knob. MENU / BACK hide the gauge. Loopback-only link (127.0.0.1:31339) with a 3 s fail-safe. Loaded by one verified line in `lsd.sh`; undo script, uninstaller restore and SD-card recovery switch (`ds1gauge_restore_lsd`)
- **Cluster view** between the dials: hold the star button to show boost, oil, coolant, intake, knock and lambda in place of the nav map; items configurable (`cluster=`). Our own 800×298 window, switched in through the menu software's display-manager service by the keys add-on, with a watchdog that restores the map
- Cruise-stalk and throttle-blip triggers are now off by default (`stalk_trigger=1`, `blip_trigger=1` to use them without the add-on)
- Pages setting (`pages=`), `power_unit=hp|ps|kw`
- Install scripts: the file compare works for files of any size

## v1.0.0 - 2026-12-06
First public release.
- Live DS1 gauges on the MMI screen at 30 fps: boost (bar), RPM, lambda, intake air, oil, coolant, knock/timing, speed, pedal
- 0-100 and 100-200 km/h timers (best and last run) and a wheel-horsepower estimate from speed, mass and drag
- Runs as a background service that starts with the MMI - no green menu or SD card needed after installing
- Show/hide with a double-tap of the cruise-control stalk, or 3 throttle blips while standing still
- Hides itself when the DS1 stops sending data (engine off)
- Metric or US units (km/h/mph, bar/psi, °C/°F, lambda/AFR) and configurable timer ranges
- Settings file, SD-card off switch, verified install and uninstall scripts
- Tested on: Audi S6 Avant C7.5 (2016), MHI2_ER_AU57x_K3663, FM2 High
