# DS1 Gauge for Audi MIB2 High

Live Dyno Spectrum DS1 data on the factory MMI screen of the Audi C7.5 S6/A6, and on the screen between the dials. It shows boost, lambda, temperatures and knock, times your 0-100 and 100-200 km/h runs, reads and clears fault codes, and estimates wheel horsepower. You control it with the steering-wheel star button and the MMI knob. It's free and open source, and you don't need a bTres or any other extra display.

| Metric | US units |
|---|---|
| ![Metric screen](docs/images/screen.png) | ![US screen](docs/images/screen_us.png) |

| Dyno page | Runs page |
|---|---|
| ![Dyno page](docs/images/dyno.png) | ![Runs page](docs/images/runs.png) |

| Fault codes page | Cluster view (between the dials) |
|---|---|
| ![Fault codes page](docs/images/codes.png) | ![Cluster view](docs/images/cluster.png) |

![Cluster view in the car](docs/images/cluster_car.jpg)

<sub>Screens rendered from simulated test data; the car picture shows the cluster layout on an S6 C7.5 (the street name or "offroad" is the cluster's own overlay). Units are a setting: km/h or mph, bar or psi, °C or °F, lambda or AFR.</sub>

[![Buy me a beer on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/alexander45637)

If you find it useful, you can buy me a beer. It's completely optional, and the project stays free either way.

---

> [!WARNING]
> **Use at your own risk.** The installer changes one file the MMI runs at every boot (`/etc/boot/boot.sh`), and the keys add-on adds one line to the start script of Audi's menu software (`lsd.sh`). Both check that the file is a version they know, keep a backup and verify every write, but a damaged boot file can stop the MMI from starting. **Read the whole page before installing.** This project is not affiliated with Audi, VW Group, Harman or Dyno Spectrum.

## What it does

- **Gauges at 30 fps:** boost (bar) with peak marker, RPM, lambda, intake air, oil and coolant temperatures, knock correction with timing, speed and pedal.
- **Timers:** 0-100 and 100-200 km/h, or 0-60 and 60-130 mph, each with last and best run. Results are saved to a file. The speed ranges can be changed.
- **Units:** metric or US (`units=imperial`), or mixed: km/h or mph, bar or psi, °C or °F, lambda or AFR.
- **Dyno page:** wheel power against rpm for the last and the best pull, with peak, rpm and boost.
- **Runs page:** history of timer runs and pulls with your bests.
- **Turbo check:** every full-throttle pull compares each of the two turbos with the ECU's boost target, with a running record on the dyno page.
- **Health:** clutch slip on the RPM tile, the worst knock of each full-throttle run held for a few seconds, the oil level, and battery voltage with the dip while cranking (cluster).
- **Fault codes page:** reads the engine's stored fault codes through the DS1, standing still. You can clear them with two presses of the MMI knob.
- **CSV logging to the SD card:** one file per drive, named with the date and time from the car's clock, either the gauge values or every DS1 channel, at up to 100 rows per second.
- **Wheel horsepower estimate:** worked out from acceleration, car mass, aero drag and rolling resistance during a full-throttle pull. Live value and peak.
- **Runs in the background:** starts with the MMI at every boot. After installing, you don't need the green menu or an SD card.
- **Cluster view:** the screen between the dials can show your own selection of live values in place of the navigation map: curved, segmented bars along both dial rings (boost and intake air by default), a big value or your own logo in the middle, a shift light along the top, and up to six tiles (temperatures, knock, lambda, battery, clutch slip, …). Hold the star button to switch. Needs the keys add-on.
- **Star button and MMI knob:** the steering-wheel star button shows and hides the gauge; turning the MMI knob changes page and pressing it runs the page's action. While the gauge is shown the hidden menu doesn't react to the knob. MENU or BACK takes you straight back to the menu. It hides by itself about 15 s after the engine stops (the DS1 goes quiet).
- **Off switch:** put an empty file called `ds1gauge_off` on the SD card and it won't start at the next boot.

## Tested on

| | |
|---|---|
| Car | Audi S6 Avant C7.5, 2016 |
| MMI | MIB2 High, firmware **MHI2_ER_AU57x_K3663**, FM2 High |
| Mods | Green menu (GEM) enabled, [M.I.B. – More Incredible Bash](https://github.com/Mr-MIBonk/M.I.B._More-Incredible-Bash) installed |
| DS1 | Joined to the MMI's WiFi hotspot |

Other C7/C7.5 A6/A7/S6/S7/RS6/RS7 cars with MIB2 High will probably work. If your firmware is different, the installer **stops without changing anything**; see [docs/PORTING.md](docs/PORTING.md) to add it. MIB2 Standard and MIB3 are different systems and are not supported.

## What you need

1. **The green menu enabled** (GEM / engineering menu), to run the installer once.
2. **Your DS1 connected to the MMI's WiFi hotspot** (one-time setup, see below).
3. An SD card for the install files, in the MMI's SD slot.

## Connecting the DS1 to the car (one time)

The MMI's own WiFi hotspot is the network; the DS1 joins it as a client. So the WiFi name and password are entered **on the DS1**, not in this project's settings. The gauge then finds the DS1 on the hotspot by itself (`ds1_ip=auto`).

1. **Find the hotspot name and password in the MMI.** In the MMI's connection settings, open the WiFi hotspot settings. The name looks like `Audi_MMI_1234`. Make sure the hotspot is switched on.
2. **Open the DS1's settings page.** Connect a phone to the DS1's own WiFi network and open its web page (usually `http://192.168.4.1`).
3. **Join the car's hotspot.** In the DS1's WiFi or network settings, choose the option to join an existing network (client mode). Enter the MMI hotspot name and password, then save. The exact menu names depend on the DS1 firmware.
4. **Check it.** Restart the car. In the MMI's hotspot settings, the DS1 should appear in the list of connected devices.

The DS1 accepts only one live-data client at a time. While the gauge service is running, the DS1 web page on your phone can't show live data. To use the phone again, use the off switch or uninstall.

Why not the other way round, with the MMI joining the DS1's WiFi? The MMI's WiFi client is used for internet sharing and proved unreliable for this. Changing it from a script can even restart the MMI, so this project never touches the MMI's WiFi settings.

## Install

1. Download `ds1gauge_install.zip` and `ds1keys_enable.zip` from [Releases](../../releases).
2. Extract `ds1gauge_install.zip` to the **root of your M.I.B. SD card**, adding to what's there. You should then have `mod/command.sh` and a `mod/ds1gauge_install/` folder.

   > **Never delete the `mod` folder.** It also holds M.I.B.'s own modules, such as its SSH installer. To start clean, delete only `mod/ds1gauge_install/`.
3. Edit `mod/ds1gauge_install/ds1gauge.cfg`: set `units=imperial` if you want mph/psi/°F, and your car's `mass_kg` (or `mass_lb`). See [docs/SETTINGS.md](docs/SETTINGS.md).
4. Put the card in the MMI, open the green menu and choose **Run individual script** (from M.I.B.).
5. Wait about 15 seconds. Then take the card out and open `mod/ds1gauge_install/install_log.txt` on a computer. The last line should be **INSTALL OK**.
6. **Keys add-on (star button and knob):** extract `ds1keys_enable.zip` to the card root the same way and run **Run individual script** again. `mod/ds1keys/keys_log.txt` should end with **KEYS ENABLE OK**. Then restart the MMI (hold the power knob) and give it 2–3 minutes; the button starts working once the menu software has fully started.
7. With the DS1 connected and the engine running, **press the star button**. The gauges should appear. Press again to hide them. Put the cluster in its map view and **hold the star button** for the cluster view.

**About the add-on:** it is a small piece of our own code (`ds1keys.jar`, source in [`hmi/`](hmi/)) that runs inside Audi's menu software. It adds one key filter there and talks to the gauge over the MMI's internal loopback only (127.0.0.1:31339). While the gauge service is running, the star button belongs to the gauge; while the gauge is on screen, so does the MMI knob. For the cluster view it asks the menu software's display manager to show the gauge's cluster window, the same call Audi's navigation uses for the map, and puts the map back within 3 s if the gauge stops. Every other key, and every key whenever the gauge service isn't running, goes to the menu exactly as before (within 3 s if the gauge stops). To load it, the enable script adds one line to `lsd.sh`, the menu software's start script, pointing it to copies of its own two start lists with the add-on added. Audi's own list files aren't changed. If those copies are ever missing, the menu software falls back to its built-in lists.
- **Undo:** run `ds1keys_undo.zip` the same way, then restart.
- **If the MMI menu doesn't come up properly after enabling:** put an empty file named `ds1gauge_restore_lsd` on the root of the SD card and restart. About a minute after boot the gauge service puts the original `lsd.sh` back (it doesn't need the menu software). Restart once more.
- **Without the add-on** you can use the cruise stalk or throttle blips instead: set `stalk_trigger=1` or `blip_trigger=1` in the settings (see [docs/SETTINGS.md](docs/SETTINGS.md)). The cluster view and knob control need the add-on.

If the log ends with **ABORTED**, nothing harmful was done, and the line above it says why. If you ever see **NOT verified** or **do not reboot**, don't restart the MMI; open an issue and attach the log.

**Updating** (new version or changed settings): extract the new zip, or edit the settings, and run the install script again. It also copies the logs and your saved 0-100 / 100-200 results to `mod/ds1gauge_install/logs/`.

## Uninstall

1. Extract `ds1gauge_uninstall.zip` to the SD card root.
2. Run it the same way from the green menu.
3. Check that `mod/ds1gauge_install/uninstall_log.txt` ends with **UNINSTALL OK**.

This removes the line from `boot.sh` and, if the keys add-on is enabled, puts Audi's original `lsd.sh` back. It then deletes the program and copies your logs and results to the card. To remove only the keys add-on, run `ds1keys_undo.zip` instead.

## Using it

| Action | How |
|---|---|
| Show / hide | Press the star button on the steering wheel |
| Cluster view on / off | Hold the star button about 1 s: the screen between the dials (in its map view) shows boost, temperatures, knock and lambda instead of the map, and the map again |
| Change page | Turn the MMI knob: gauges, dyno, runs, codes (and round again) |
| Back to the MMI menu | Press MENU, BACK or another MMI key: the gauge hides and the menu gets the key |
| Read fault codes | Stand still and turn to the Codes page; the codes are read when it opens |
| Clear fault codes | On the Codes page, standing still: press the knob (it asks **CLEAR ALL FAULT CODES?**), then press it again within 10 s |
| Log to the SD card | Leave a card in the slot. Logging starts with the engine, and REC shows in the header |
| 0-100 / 0-60 timer | Stop completely, then accelerate. Timing starts when the car moves |
| 100-200 / 60-130 timer | Drop a little below the start speed, then accelerate through the range |
| Wheel HP | Full throttle (pedal over 85 %) in a gear. Shows live and peak values |
| Disable without uninstalling | An empty `ds1gauge_off` file on the SD card at boot |

While the gauge service runs, the star button's own function (set in the MMI) is replaced by show / hide.

Timings and horsepower are **estimates from wheel-speed data**. Use them to compare your own runs, not as dyno numbers. Only use the timers where it's legal and safe.

## Settings, customising, porting

- **[docs/SETTINGS.md](docs/SETTINGS.md):** everything in `ds1gauge.cfg`. That covers car mass and drag, the keys and other triggers, auto-hide, hide in reverse and following the S position of the gear lever. It also explains how to find your stalk and gear values.
- **[docs/CUSTOMIZING.md](docs/CUSTOMIZING.md):** add DS1 channels, change the tiles, colours and fonts, add pages, and change the timers. It also covers testing on a PC with the fake DS1.
- **[docs/PORTING.md](docs/PORTING.md):** other firmware, other MIB2 High cars (Audi/VW/Škoda/SEAT/Porsche with M.I.B.), other screen sizes and other ECUs/DS1 channel names.

## How it works

The program is a small native QNX program, built with clang/lld **without the QNX SDK**. It:
- connects to the DS1's WebSocket feed (port 9997)
- decodes the channels with the layout the DS1 sends
- draws the gauges on its own display layer through EGL/OpenGL ES 2
- switches the MMI screen with Audi's `dmdt` tool
- draws the cluster page in a second, cluster-sized window that the keys add-on switches onto the cluster screen.

The keys add-on (`hmi/`) is a small Java bundle that runs inside Audi's menu software: a key filter for the star button and knob, and the cluster switch.

A launcher started from `boot.sh` keeps it running in the background. Details: **[docs/HOW_IT_WORKS.md](docs/HOW_IT_WORKS.md)**.

## Building from source

On Linux with clang and lld (version 15 or newer), a JDK (8 or newer) and python3:

```sh
./make_release.sh     # builds native/ and hmi/, then makes release/ds1gauge_install.zip,
                      # ds1gauge_uninstall.zip, ds1keys_enable.zip and ds1keys_undo.zip
```

`native/build.sh` builds the QNX program alone (`native/build/ds1gauge`), and `hmi/build.sh` the keys add-on (`hmi/build/ds1keys.jar`). The add-on is compiled against small compile-only stubs of the Audi classes it uses (`hmi/stubs/`), so no Audi files are needed, then converted to Java 1.4 class files for the MMI's runtime.

`native/tools/mock_pull.py`, `mock_trigger.py` and `mock_dtc.py` are fake DS1 servers, and `native/tools/test_keys.c` tests the key handling against the add-on on a PC. `tools/pc/` has a browser page and PowerShell scripts for looking at a real DS1 from a laptop. With the recorded data in `test-data/`, they let you test the decoding, timers and triggers on a PC.

## Contributing

Ports to other firmware, new screens and bug reports are welcome. Please open an issue or pull request. For a new firmware, include the line from `install_log.txt` that shows your `boot.sh` size and CRC.

## Credits and licence

- Code: MIT licence, see [LICENSE](LICENSE).
- Font: [Inter](https://rsms.me/inter/) by Rasmus Andersson, SIL Open Font License 1.1.
- Thanks to the M.I.B. project and the MIB2 community for the groundwork on getting into the MMI.
- DS1 is a product of Dyno Spectrum. Audi and MMI are trademarks of AUDI AG. This project contains no Audi files: the installer edits your own MMI's boot script in place, and the keys add-on's enable script adds one line to your own `lsd.sh` and makes copies of your MMI's own start lists on the MMI.
