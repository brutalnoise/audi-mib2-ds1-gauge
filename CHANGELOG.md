# Changelog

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
