# Changelog

## v1.1.0 - unreleased
- Dyno page: wheel power against rpm for the last and best pull, with peak, rpm, boost and speed range
- Runs page: history of timer runs and pulls, best times
- CSV logging to the SD card (`log=main|all|off`, `log_hz`), one file per drive, REC in the header
- Fault codes page: reads codes with the DS1's own `<ECU>_DTC.csv` script, standing still
- Power estimate: ignores gear shifts and wheelspin spikes, peak must hold for 0.5 s, pulls with wheelspin are flagged and never "best", dyno curve only above 50 km/h. A wet-road run that read 950 whp before now reads correctly (tested with simulated wheelspin).
- **Cluster view** between the dials: hold the star button to show boost (large, with bar and peak), oil, coolant, intake, knock and lambda in place of the nav map; items configurable (`cluster=`), page shape fitted to the dial rings and adjustable (`cluster_edge_top`, `cluster_edge_bottom`, `cluster_right_extra`). Our own 800×298 window, switched in through the menu software's display-manager service by the keys add-on, with a watchdog that restores the map
- **Keys add-on** (`ds1keys_enable.zip`, source in `hmi/`): our own small bundle in Audi's menu software. Star button = show / hide, MMI knob turn = page, knob press = page action; while the gauge is shown the hidden menu doesn't see the knob. MENU / BACK hide the gauge. Loopback-only link (127.0.0.1:31339) with a 3 s fail-safe. Loaded by one verified line in `lsd.sh`; undo script, uninstaller restore and SD-card recovery switch (`ds1gauge_restore_lsd`)
- Cruise-stalk and throttle-blip triggers are now off by default (`stalk_trigger=1`, `blip_trigger=1` to use them without the add-on)
- Clear fault codes: press the MMI knob on the Codes page, then press again to confirm (runs only `<ECU>_Reset.csv`, then reads again)
- Pages setting (`pages=`)
- `power_unit=hp|ps|kw`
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
