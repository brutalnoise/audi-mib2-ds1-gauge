# DS1 Gauge for Audi MIB2 High

Live Dyno Spectrum DS1 data on the factory MMI screen of the Audi C7.5 S6/A6. It shows boost in bar, lambda, temperatures and knock, times your 0-100 and 100-200 km/h runs, and estimates wheel horsepower. It's free and open source, and you don't need a bTres or any other extra display.

| Metric | US units |
|---|---|
| ![Metric screen](docs/images/screen.png) | ![US screen](docs/images/screen_us.png) |

<sub>Screens rendered from simulated test data. Units are a setting: km/h or mph, bar or psi, °C or °F, lambda or AFR.</sub>

[![Buy me a beer on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/alexander45637)

If you find it useful, you can buy me a beer. It's completely optional, and the project stays free either way.

---

> [!WARNING]
> **Use at your own risk.** The installer changes one file the MMI runs at every boot (`/etc/boot/boot.sh`). It checks that the file is a version it knows and verifies every write, but a damaged boot file can stop the MMI from starting. **Read the whole page before installing.** This project is not affiliated with Audi, VW Group, Harman or Dyno Spectrum.

## What it does

- **Gauges at 30 fps:** boost (bar) with peak marker, RPM, lambda, intake air, oil and coolant temperatures, knock correction with timing, speed and pedal.
- **Timers:** 0-100 and 100-200 km/h, or 0-60 and 60-130 mph, each with last and best run. Results are saved to a file. The speed ranges can be changed.
- **Units:** metric or US (`units=imperial`), or mixed: km/h or mph, bar or psi, °C or °F, lambda or AFR.
- **Wheel horsepower estimate:** worked out from acceleration, car mass, aero drag and rolling resistance during a full-throttle pull. Live value and peak.
- **Runs in the background:** starts with the MMI at every boot. After installing, you don't need the green menu or an SD card.
- **Show and hide:**
  - Double-tap the cruise-control stalk.
  - Or blip the throttle 3 times within 4 seconds while standing still.
  - It hides by itself about 15 s after the engine stops (the DS1 goes quiet).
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

1. Download `ds1gauge_install.zip` from [Releases](../../releases).
2. Extract it to the **root of the SD card**. You should then have `mod/command.sh` and a `mod/ds1gauge_install/` folder.
3. Edit `mod/ds1gauge_install/ds1gauge.cfg`: set `units=imperial` if you want mph/psi/°F, and your car's `mass_kg` (or `mass_lb`). See [docs/SETTINGS.md](docs/SETTINGS.md).
4. Put the card in the MMI, open the green menu and choose **Run individual script** (from M.I.B.).
5. Wait about 15 seconds. Then take the card out and open `mod/ds1gauge_install/install_log.txt` on a computer. The last line should be **INSTALL OK**.
6. With the DS1 connected and the engine running, **double-tap the cruise-control stalk**. The gauges should appear. Double-tap again to hide them.

If the log ends with **ABORTED**, nothing harmful was done, and the line above it says why. If you ever see **NOT verified** or **do not reboot**, don't restart the MMI; open an issue and attach the log.

**Updating** (new version or changed settings): extract the new zip, or edit the settings, and run the install script again. It also copies the logs and your saved 0-100 / 100-200 results to `mod/ds1gauge_install/logs/`.

## Uninstall

1. Extract `ds1gauge_uninstall.zip` to the SD card root.
2. Run it the same way from the green menu.
3. Check that `mod/ds1gauge_install/uninstall_log.txt` ends with **UNINSTALL OK**.

This removes the line from `boot.sh`, deletes the program and copies your logs and results to the card.

## Using it

| Action | How |
|---|---|
| Show / hide | Double-tap the cruise stalk (two short taps within 1.5 s) |
| Show / hide while parked | 3 quick throttle blips within 4 s, below 2 km/h |
| 0-100 / 0-60 timer | Stop completely, then accelerate. Timing starts when the car moves |
| 100-200 / 60-130 timer | Drop a little below the start speed, then accelerate through the range |
| Wheel HP | Full throttle (pedal over 85 %) in a gear. Shows live and peak values |
| Disable without uninstalling | An empty `ds1gauge_off` file on the SD card at boot |

Holding the stalk, as you do in normal cruise use, never triggers it. By default any stalk direction counts, so double-tapping +/- while cruising also changes the set speed. You can limit the trigger to one direction with `trigger_key` in the settings.

Timings and horsepower are **estimates from wheel-speed data**. Use them to compare your own runs, not as dyno numbers. Only use the timers where it's legal and safe.

## Settings, customising, porting

- **[docs/SETTINGS.md](docs/SETTINGS.md):** everything in `ds1gauge.cfg`. That covers car mass and drag, the triggers, auto-hide, hide in reverse and following the S position of the gear lever. It also explains how to find your stalk and gear values.
- **[docs/CUSTOMIZING.md](docs/CUSTOMIZING.md):** add DS1 channels, change the tiles, colours and fonts, add pages, and change the timers. It also covers testing on a PC with the fake DS1.
- **[docs/PORTING.md](docs/PORTING.md):** other firmware, other MIB2 High cars (Audi/VW/Škoda/SEAT/Porsche with M.I.B.), other screen sizes and other ECUs/DS1 channel names.

## How it works

The program is a small native QNX program, built with clang/lld **without the QNX SDK**. It:
- connects to the DS1's WebSocket feed (port 9997)
- decodes the channels with the layout the DS1 sends
- draws the gauges on its own display layer through EGL/OpenGL ES 2
- switches the MMI screen with Audi's `dmdt` tool.

A launcher started from `boot.sh` keeps it running in the background. Details: **[docs/HOW_IT_WORKS.md](docs/HOW_IT_WORKS.md)**.

## Building from source

On Linux with clang and lld (version 15 or newer):

```sh
cd native
./build.sh            # -> native/build/ds1gauge (ARMv7 QNX executable)
cd ..
./make_release.sh     # -> release/ds1gauge_install.zip, release/ds1gauge_uninstall.zip
```

`native/tools/mock_pull.py` and `native/tools/mock_trigger.py` are fake DS1 servers. `tools/pc/` has a browser page and PowerShell scripts for looking at a real DS1 from a laptop. With the recorded data in `test-data/`, they let you test the decoding, timers and triggers on a PC.

## Contributing

Ports to other firmware, new screens and bug reports are welcome. Please open an issue or pull request. For a new firmware, include the line from `install_log.txt` that shows your `boot.sh` size and CRC.

## Credits and licence

- Code: MIT licence, see [LICENSE](LICENSE).
- Font: [Inter](https://rsms.me/inter/) by Rasmus Andersson, SIL Open Font License 1.1.
- Thanks to the M.I.B. project and the MIB2 community for the groundwork on getting into the MMI.
- DS1 is a product of Dyno Spectrum. Audi and MMI are trademarks of AUDI AG. This project uses no Audi files; the installer edits your own MMI's boot script in place.
