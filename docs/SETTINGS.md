# Settings (`ds1gauge.cfg`)

The settings file is a plain text file with one `key=value` per line. Lines starting with `#` are notes.

**To change a setting:**
1. Edit `mod/ds1gauge_install/ds1gauge.cfg` on the SD card.
2. Run the install script again from the green menu.

It copies the file to `/mnt/app/ds1gauge/` and restarts the service. If a value is missing or out of range, the default is used. The service log lists the values it loaded (lines starting `config:` and `trigger:`).

## Units

| Key | Default | Meaning |
|---|---|---|
| `units` | `metric` | `metric` = km/h, bar, °C, timers 0-100 and 100-200 km/h. `imperial` = mph, psi, °F, timers 0-60 and 60-130 mph. |
| `speed_unit` | from `units` | `kmh` or `mph`. Also changes the timers and the speed tile. |
| `boost_unit` | from `units` | `bar` (dial −1…+2 bar) or `psi` (dial −15…+30 psi). |
| `temp_unit` | from `units` | `c` or `f`. |
| `lambda_unit` | `lambda` | `lambda` or `afr` (air/fuel ratio). |
| `power_unit` | `hp` | `hp`, `ps` (metric horsepower) or `kw`. |
| `afr_stoich` | `14.7` | AFR at lambda 1. Use `0` to work it out from the DS1's ethanol reading: 14.7 on E0, about 9.8 on E85 (straight-line blend). |
| `timer1_to` | `100` / `60` | The first timer runs from standstill to this speed, in the speed unit. |
| `timer2_from`, `timer2_to` | `100`,`200` / `60`,`130` | The rolling timer, in the speed unit. It's ready again once you drop 5 km/h (about 3 mph) below `timer2_from`. |

Examples:

```
units=imperial              # full US setup
```
```
units=metric
boost_unit=psi              # metric, but boost in psi
```
```
units=imperial
timer1_to=100               # 0-100 mph and 100-150 mph instead
timer2_from=100
timer2_to=150
```

Warning colours (oil above 130 °C / 266 °F and so on) use the same limits whatever units are shown. Saved results (`ds1_results.txt`) are written in the units chosen.

## Pages

| Key | Default | Meaning |
|---|---|---|
| `pages` | `gauges,dyno,runs,codes` | The pages shown, in order. Any subset works, e.g. `pages=gauges` for the gauges only. |

- **Gauges:** boost dial and live values.
- **Dyno:** wheel power against rpm. It shows the last full-throttle pull (orange) and the best pull since the MMI started (blue), with peak power, the rpm at the peak, max boost and the speed range.
- **Runs:** the latest timer runs and pulls, newest first, with your best times.
- **Codes:** the engine's stored fault codes, read each time you open the page (see below).

Turning the MMI knob steps through the pages (right = next, left = previous) and wraps round. A star press always shows the first page or hides. (With the optional stalk trigger, a double-tap steps through the pages and hides after the last one.)

## Fault codes

Opening the Codes page asks the DS1 to read the engine's fault codes. It uses the DS1's own read-codes script for your ECU (for example `/worm/MED17_1_1_DTC.csv`).

- **Standing still only:** reading pauses the live data for a few seconds, so it only runs below 2 km/h. While moving, the page asks you to stop.
- **What it shows:** up to 24 codes. OBD codes are shown as P-codes; VAG codes are the DS1's VAG-specific numbers. Look them up in the DS1 app or any scan tool.
- **Clearing:** on the Codes page, standing still:
  1. **Press** the MMI knob. The page asks **CLEAR ALL FAULT CODES?**
  2. **Press** it again within 10 seconds to confirm.

  The DS1 runs its own clear script (`<ECU>_Reset.csv`), then the codes are read again so you see the result. Doing nothing for 10 seconds, or turning the knob, cancels. While moving, the press only shows a "stop first" note. (With the optional stalk trigger: hold the stalk 3 s, then double-tap.)
- **What clearing also resets:** clearing codes also resets the ECU's readiness monitors, which some emissions inspections check. Codes for a real fault come back.
- **Safety rule:** the DS1 uses the same `run` command for ECU flashes. The gauge therefore only ever runs two scripts: `/worm/<your ECU>_DTC.csv` (read) and `/worm/<your ECU>_Reset.csv` (clear). Each runs only if the DS1 itself lists that file. It never runs any other file and never answers a DS1 question.
- **Results:** each read is also written to `ds1_results.txt`.

## CSV logging

| Key | Default | Meaning |
|---|---|---|
| `log` | `main` | `main` = the values on the gauges, in your units. `all` = every channel the DS1 sends, in its own metric units. `off` = no logging. |
| `log_hz` | `20` | Rows per second, from 1 to 100. The DS1's fast data comes at about 80–100 per second. |

- **Where:** files go into a `DS1_logs` folder on the SD card in slot 1, or slot 2 if slot 1 is empty. The card is remounted writable for this.
- **When:** a new file starts when the engine runs, named after the MMI's date and time, e.g. `ds1_20261207_153012.csv`. It closes when the DS1 goes quiet or the engine has been off for 60 s.
- **Without a card:** nothing is written. The service checks for a card every 10 seconds, and **REC** shows in the header while it records.
- **File size:** `main` at 20 Hz is about 80 KB a minute. `all` at 100 Hz can be several MB a minute.
- **Removing the card:** wait a couple of seconds after REC disappears (engine off for 60 s, or ignition off). Taking it out while recording can lose the last second of the file.

## Car data (wheel horsepower estimate)

| Key | Default | Meaning |
|---|---|---|
| `mass_kg` | `2035` | Total moving mass: car + driver + fuel + load. The S6 Avant C7.5 is about 1960 kg kerb weight + 75 kg driver. |
| `mass_lb` | – | The same in pounds (e.g. `4486`). Use one or the other. |
| `cda` | `0.70` | Drag area, Cd × frontal area in m². About 0.65–0.75 for a C7 A6/S6. |
| `crr` | `0.012` | Rolling resistance coefficient. |
| `whp_factor` | `1.00` | Multiplies the result. Use it to calibrate against a dyno sheet, e.g. `0.95`. |

Wheel hp = (mass × acceleration + aero drag + rolling resistance) × speed. Acceleration is worked out from wheel-speed data over about 0.35 s. Wrong mass is the biggest source of error: 100 kg off gives about 5 % off.

The estimate guards against the usual errors:
- **Gear shifts:** samples during a shift, and for 0.5 s after it, are ignored.
- **Wheelspin:** samples where the acceleration jumps well above the recent trend are ignored. With quattro all four wheels can spin together, so this is the only way to see it. A pull with more than 4 % of samples dropped for wheelspin is marked **WHEELSPIN** and is never used as the best pull.
- **Peaks:** a value has to hold for 0.5 s to count as the peak, so single spikes can't set it. This makes the peak read about 1–2 % low, which is the safe side.
- **Dyno curve:** only from 50 km/h up. Below that the tyres, not the engine, limit acceleration.
- **Assumptions:** a flat road and dry tyres. Uphill reads low, downhill reads high. For comparable numbers, use the same flat stretch of road.

## DS1 connection

| Key | Default | Meaning |
|---|---|---|
| `ds1_ip` | `auto` | `auto` finds the DS1 in the MMI hotspot's DHCP list (it looks for Espressif MAC addresses `34:94:54:…`). Or give a fixed IP, e.g. `ds1_ip=10.173.189.12`. |

The DS1 accepts only one client at a time. While the service is running, the DS1 web page on a phone or laptop can't connect to it. That's expected.

## Show / hide

### Star button and MMI knob (needs the keys add-on, `ds1keys_enable.zip`)

| Key | Default | Meaning |
|---|---|---|
| `mmi_keys` | `1` | `1` = use the keys add-on: star = show / hide, knob turn = page, knob press = page action. `0` = off (the add-on then passes every key to the menu). |
| `hide_on_mmi_keys` | `1` | `1` = MENU, BACK, the corner keys and other MMI keys hide the gauge (the menu still gets the key). `0` = only the star button hides it. The volume knob and steering-wheel keys never hide it. |
| `star_hold_ms` | `800` | How long the star button must be held to switch the cluster view (300–3000). |
| `cluster_left` | `boost` | Curved, segmented bar along the left (rev counter) ring, filling from the bottom: `boost`, `iat`, `oil`, `coolant`, `lambda`, `rpm`, `knock`, `pedal`, `speed`, `timing`, `ethanol`, `slip`, `power` or `none`. Its value shows in the panel's top-left corner. |
| `cluster_right` | `iat` | Same along the right (speedometer) ring; value top right. |
| `cluster` | `oil,coolant,knock,lambda,battery,slip` | Tiles under the panel, in order, up to 6 of: `boost`, `oil`, `coolant`, `iat`, `knock`, `lambda`, `rpm`, `timing`, `speed`, `pedal`, `ethanol`, `power`, `oillevel`, `slip`, `battery`. `battery` shows volts (green while charging, 13.0–15.0 V); for a minute after each start its label shows the lowest voltage while cranking (above 10 V healthy, below 9.6 V weak). |
| *(logo)* | — | Put your own image as `logo.bmp` in `mod/ds1gauge_install/` and run the installer: it is shown in the middle of the cluster panel, scaled to fit 300 × 100. Uncompressed 24-bit BMP (pure black counts as transparent) or 32-bit BMP with transparency. Without a logo the middle shows the left bar's value large. |
| `cluster_ring_x`, `cluster_ring_y`, `cluster_ring_r` | `-166`, `266`, `341` | Cluster page shape: in the page's own pixels (800 × 298) the left dial ring's edge is a circle with this centre and radius; the side bars and tiles follow it. Measured for an S6 C7.5. |
| `cluster_right_extra` | `0` | How many pixels more the right ring covers than the left one. |
| `cluster_bottom` | `290` | The tiles run down to this row. The cluster draws the street name over the middle of rows 257–298, so the values are placed above it. |
| `shift_start_rpm` | `5200` | Shift light on the cluster page: the lights start here (green → amber → red). |
| `shift_rpm` | `6400` | All lights red and flashing from here. `0` turns the shift light off. |
| `cluster_context` | `98` | Display-manager context number for the cluster view (77–127). Leave as is unless it clashes with something. |
| `key_port` | `31339` | Port of the add-on's loopback link. Leave as is. |

Without the add-on the service retries quietly every 5 s and logs once that the add-on isn't there. The log line `keys: connected to the ds1keys add-on` confirms it works; the add-on's own log is `/tmp/ds1keys_log.txt` on the MMI.

### Other triggers (off by default; for MMIs without the keys add-on)

| Key | Default | Meaning |
|---|---|---|
| `stalk_trigger` | `0` | `1` = cruise-stalk taps show the gauge and step through the pages (settings below). |
| `trigger_key` | `-1` | Which cruise-stalk value counts as a tap. `-1` = any direction. Set one value to restrict it (see below). |
| `trigger_taps` | `2` | Number of taps needed (1–5). |
| `tap_max_ms` | `700` | A tap must be shorter than this. Longer presses (normal cruise use) never count. |
| `tap_window_ms` | `1500` | All taps must happen within this time. |
| `blip_trigger` | `0` | `1` = three throttle blips over 60 % within 4 s, below 2 km/h, show or hide the gauges. `0` = off. |
| `hide_no_data_s` | `15` | Hide when the DS1 has sent nothing for this many seconds (engine off). `0` = never. |
| `auto_hide_min` | `0` | Hide after this many minutes on screen. `0` = never. |
| `hide_gear` | `-999` | Hide when the gear channel (`gangi`) equals this value, e.g. your reverse value. `-999` = off. |
| `show_sport` | `-999` | Show while the S-position channel equals this value, and hide when it changes away. `-999` = off. |

### Finding your stalk, gear and S values

The service logs every change of the stalk, S-position and gear channels. Lines look like `inputs: stalk=8 sport=0 gear=0`. It also logs the stalk's resting value (`stalk rest value 0`).

1. Engine running, gauges installed. Move the stalk in each direction one at a time, a few seconds apart, and note the order. Do the same with the gear lever (P, R, N, D, S).
2. Run the install script again. It copies the logs to `mod/ds1gauge_install/logs/ds1gauge_log.txt`.
3. Match the values to your movements. A good choice for `trigger_key` is **cancel** (push away / pull toward you, depending on the stalk). Cancelling cruise twice is always harmless.

## Health: knock hold, clutch slip, oil level

| Key | Default | Meaning |
|---|---|---|
| `knock_min_rpm` | `3000` | After a full-throttle run (pedal ≥ 85 %), the knock tile shows the worst knock correction of that run and its rpm, e.g. `-3.8 @5664`. Corrections below this rpm are left out, since low-rpm corrections are usually harmless. Green under 1.5°, amber to 2.9°, red beyond. |
| `knock_hold_s` | `10` | How long that value stays after the run (the TIMING badge comes back afterwards). |
| `oil_level_max` | `100` | The oil level value from the car that fills the oil level graph (horizontal, MIN to MAX). |
| `turbo_low_bar` | `0.07` | Turbo check: a bank this far below the boost target (bar, averaged over the pull) shows **BOOST LOW**. |
| `turbo_under_bar` | `0.15` | … this far below shows **UNDERBOOST**. |
| `turbo_bank_bar` | `0.08` | The two turbos more than this apart shows **BANKS DIFFER**. |
| `slip_warn_pct` | `3` | The RPM tile shows the gear and clutch slip (`G4  SLIP 0.3%`); red when slip is above this under load (pedal ≥ 50 %). |

**Clutch slip** is engine rpm compared with road speed in the current gear (the ECU's `gangi`). Road speed comes from the wheel sensors, so wheelspin moves both together and doesn't look like slip. Each gear's normal ratio is learned while cruising (light throttle, steady speed), so give it a few minutes of normal driving after each restart before trusting small numbers.

**Oil level** comes from the menu software (with the keys add-on: level and status such as `ENG. RUNNING`, `CHECK OIL`) and from the ECU through the DS1 (`Oil_lvl`, raw). Audi measures oil level with a warm engine; while it runs the MMI may only show the last measured value.

**Turbo check (dyno page, TURBO tile).** During each full-throttle pull, the boost of each turbo (`pvdg1_w`, `pvdg2_w`: pressure before the throttle, bank 1 / bank 2) is compared with the ECU's target (`pvds_w`), above 3000 rpm, after 0.8 s to spool, and only while at least 0.3 bar is asked for. The tile shows the weaker bank's average deviation, the verdict, both banks and the highest wastegate duty (`tvldste_w`), plus bars for the last 10 pulls (oldest left). A bank well below target while the wastegate is near 100 % points at that turbo or a boost leak on its side. Each pull is added to `/mnt/ota/ds1gauge/turbo.txt` with date and time, so the record survives restarts.

**Dated log files.** With the keys add-on, the gauge gets the car's own clock from the menu software and names logs `ds1_YYYYMMDD_HHMMSS.csv`. Without it (or before the clock has arrived) files are numbered `ds1_0001.csv`, `ds1_0002.csv`, …; they never overwrite each other.
