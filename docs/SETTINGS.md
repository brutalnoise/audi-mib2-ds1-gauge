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

## Car data (wheel horsepower estimate)

| Key | Default | Meaning |
|---|---|---|
| `mass_kg` | `2035` | Total moving mass: car + driver + fuel + load. The S6 Avant C7.5 is about 1960 kg kerb weight + 75 kg driver. |
| `mass_lb` | – | The same in pounds (e.g. `4486`). Use one or the other. |
| `cda` | `0.70` | Drag area, Cd × frontal area in m². About 0.65–0.75 for a C7 A6/S6. |
| `crr` | `0.012` | Rolling resistance coefficient. |
| `whp_factor` | `1.00` | Multiplies the result. Use it to calibrate against a dyno sheet, e.g. `0.95`. |

Wheel hp = (mass × acceleration + aero drag + rolling resistance) × speed. Acceleration is worked out from wheel-speed data over about 0.35 s. Wrong mass is the biggest source of error: 100 kg off gives about 5 % off.

## DS1 connection

| Key | Default | Meaning |
|---|---|---|
| `ds1_ip` | `auto` | `auto` finds the DS1 in the MMI hotspot's DHCP list (it looks for Espressif MAC addresses `34:94:54:…`). Or give a fixed IP, e.g. `ds1_ip=10.173.189.12`. |

The DS1 accepts only one client at a time. While the service is running, the DS1 web page on a phone or laptop can't connect to it. That's expected.

## Show / hide

| Key | Default | Meaning |
|---|---|---|
| `trigger_key` | `-1` | Which cruise-stalk value counts as a tap. `-1` = any direction. Set one value to restrict it (see below). |
| `trigger_taps` | `2` | Number of taps needed (1–5). |
| `tap_max_ms` | `700` | A tap must be shorter than this. Longer presses (normal cruise use) never count. |
| `tap_window_ms` | `1500` | All taps must happen within this time. |
| `blip_trigger` | `1` | `1` = three throttle blips over 60 % within 4 s, below 2 km/h, also toggle. `0` = off. |
| `hide_no_data_s` | `15` | Hide when the DS1 has sent nothing for this many seconds (engine off). `0` = never. |
| `auto_hide_min` | `0` | Hide after this many minutes on screen. `0` = never. |
| `hide_gear` | `-999` | Hide when the gear channel (`gangi`) equals this value, e.g. your reverse value. `-999` = off. |
| `show_sport` | `-999` | Show while the S-position channel equals this value, and hide when it changes away. `-999` = off. |

### Finding your stalk, gear and S values

The service logs every change of the stalk, S-position and gear channels. Lines look like `inputs: stalk=8 sport=0 gear=0`. It also logs the stalk's resting value (`stalk rest value 0`).

1. Engine running, gauges installed. Move the stalk in each direction one at a time, a few seconds apart, and note the order. Do the same with the gear lever (P, R, N, D, S).
2. Run the install script again. It copies the logs to `mod/ds1gauge_install/logs/ds1gauge_log.txt`.
3. Match the values to your movements. A good choice for `trigger_key` is **cancel** (push away / pull toward you, depending on the stalk). Cancelling cruise twice is always harmless.
