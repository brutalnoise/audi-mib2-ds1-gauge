# Porting to other firmware and cars

This was built and tested on one car: Audi S6 Avant C7.5, MIB2 High, firmware **MHI2_ER_AU57x_K3663**. It should carry over to other **MIB2 High** units that [M.I.B.](https://github.com/Mr-MIBonk/M.I.B._More-Incredible-Bash) supports (Audi, VW, Škoda, SEAT, Porsche, Bentley, Lamborghini). The parts that may differ are listed below, from most to least likely.

Work through them **in order**. Steps 1–3 don't change anything on the MMI.

## 1. Firmware: `boot.sh` must be a known version

For safety, the installer only edits `/etc/boot/boot.sh` if its size and CRC are listed in `mod/ds1gauge_install/known_boot.txt`. On any other firmware it stops with:

```
ABORTED: boot.sh (1311 1a2b3c4d) is not in known_boot.txt - nothing changed.
A copy is in mod/ds1gauge_install/your_boot.sh
```

**What to check in `your_boot.sh`** (open it in a text editor):
1. It's a normal shell script, and it **contains exactly one line** `sh /etc/boot/startup.sh`. The service line is inserted just before it. If that line is missing, the installer can't hook in: the tool reports `start line not found` and you need to adapt `ANCHOR` in `native/src/bootedit.c`.
2. Nothing in it looks broken or already modified by another tool.

If both are true, add one line to `known_boot.txt`, using the numbers from the log:

```
1311 1a2b3c4d MHI2_US_VWG13_P4xxx
```

Then run the installer again. Please share the line (open an issue or pull request) so others with that firmware can install directly.

**Why the line goes *before* `startup.sh`:** on the tested firmware, `boot.sh` never gets past that line, because `startup.sh` keeps running. A line added at the end would never run. The inserted line is a background job (`( waitfor … && sh ds1start.sh ) &`), so it doesn't delay booting. It waits up to 180 s for `/mnt/app/ds1gauge/ds1start.sh` to appear, then gives up quietly.

### The keys add-on on other firmware

`ds1keys_enable` checks three of Audi's files by size + CRC (`lsd.sh`, `lastmode.properties`, `bundles.properties` in `/eso/hmi/lsd/`) and only knows K3663. On other firmware it stops with "not the known version - nothing changed". To add yours:

1. Copy the three files to a PC (SSH, or a small dump script).
2. Check that `lsd.sh` starts the menu software with a line beginning `on -p 12 /ifs/jre/bin/j9 ` (the add-on line goes just before it), that `lastmode.properties` has exactly one `Addon=` and one `SWDLAddon=` line, and that `bundles.properties` holds the same bundles as the one built into `lsd.jxe` (it does on K3663).
3. Build the host tool from `native/src/bootedit.c` (`gcc -DHOST -o be bootedit.c` after adding a `main`, or use the `-h -j -l -b` modes of the MMI binary) and run `-h` on the originals and `-j` / `-l` / `-b` on them. Put the before and after values into `ORIG`/`NEW`, `LM_ORIG`/`LM_NEW` and `BU_ORIG`/`BU_NEW` in `mmi/keys_enable/mod/command.sh` (and `ORIG`/`NEW` in `keys_undo` and `LS_ORIG` in the uninstaller).
4. Check the built-in add-on list of your `lsd.jxe` (`AppStatusSourceGenerated`); if it isn't `PostStartup,AppDevelopment`, change `ADDON_LINE` / `SWDL_LINE` in `bootedit.c`.

The key codes (star 50, knob 17) are the same constants in Audi's `KeyEvent` class across MIB2 High firmware, but check them in `/tmp/ds1keys_log.txt` and the gauge log if a key does nothing.

## 2. Paths and tools on the MMI

The scripts use these paths; check they exist on your unit (for example with M.I.B.'s shell or a small dump script):

| Path | Used for |
|---|---|
| `/net/mmx/mnt/app` | Program install location (made writable with `mount -uw`, like M.I.B. does) |
| `/net/mmx/mnt/system/etc/boot/boot.sh` | Boot hook |
| `/mnt/ota` | Writable storage for logs and results |
| `/eso/bin/apps/dmdt` | Switches the screen: `dmdt sc 0 -9` shows our layer, `dmdt sb 0` goes back |
| `/ramdisk/dnsmasq.leases` | Finds the DS1's IP address (otherwise set `ds1_ip`) |
| `/fs/sda0` | SD slot 1 (off switch, install files) |

If a path differs, change it in `mmi/install/mod/command.sh`, `mmi/uninstall/mod/command.sh` and `mmi/install/mod/ds1gauge_install/ds1start.sh`. For the `dmdt` path and arguments, also change `plat_qnx.c` (`#define DMDT`).

## 3. Screen size and display layer

The window is 800×480 on display layer `"-2"`. This setup is copied from Audi's own `loadandshowimage` tool on this unit (see `plat_qnx.c`). Units with other screen sizes need:
- `FB_W` / `FB_H` changed in `core.h`
- `render.c` changed to match (all positions are pixel boxes)
- the window size property `0x42` set to match.

If the window is created but never appears, your unit may use a different display context number. Experiment with `dmdt` from a shell, and change `sc 0 -9` to match.

Test this **before installing the service**. Copy `ds1gauge` to `/tmp` from a green-menu script and run it in timed mode, then switch the screen yourself:

```sh
/tmp/ds1gauge <ds1-ip> 60 /fs/sda0/test_log.txt /tmp/stop /tmp/results.txt   # timed 60 s run
LD_LIBRARY_PATH=/eso/lib:/armle/lib:/root/lib-target IPL_CONFIG_DIR=/etc/eso/production /eso/bin/apps/dmdt sc 0 -9
# ... after the run, always:
LD_LIBRARY_PATH=/eso/lib:/armle/lib:/root/lib-target IPL_CONFIG_DIR=/etc/eso/production /eso/bin/apps/dmdt sb 0
```

`ds1gauge -t` just prints `exec ok`. Use it to check the program can run on your unit at all. The program needs QNX 6.5 on ARMv7 with `libEGL.so`, `libGLESv2.so` and `libKD.so` (NVIDIA Tegra), which every MIB2 High has.

## 4. Engine / ECU: DS1 channel names

The gauges use these DS1 variables (MED17, 4.0 TFSI):

| Gauge | DS1 variable(s) |
|---|---|
| Boost | `psrg_w` − `pu_w` (hPa → bar) |
| RPM | `nmot_w` |
| Lambda | `lamsoni_w`, `lamsoni2_w` (leaner bank shown) |
| Intake / coolant / oil | `tans`, `tmot`, `toel` |
| Ethanol | `ethanolpercent` |
| Timing / knock | `zwist`, `wkrv` … `wkrv_8` (worst cylinder) |
| Pedal | `wped_w` |
| Speed | `VehV_vWhlFrtL`, `VehV_vWhlFrtR`, `VehV_vWhlRrL` (mean) |
| Triggers | `CrC_stKey` (cruise stalk), `DrvPrgSwt_stSportLvr_mp` (S position), `gangi` (gear) |

On other ECUs (e.g. Simos on 2.0/3.0 TFSI, or other DS1 setups) the names may differ. A missing channel just shows `--`. To map different names, change `wanted[]` in `core.c` (same order as the `enum`). If your car has no `CrC_stKey`, use `blip_trigger=1` or `show_sport`, or add a trigger on another channel in `trigger_update()`.

Speed comes from the wheel-speed channels, so the timers and power estimate need them. Choosing the right channels for 4WD and RWD cars doesn't matter much, because all wheels report.

## 5. Car data

Set `mass_kg` (and `cda` if you know it) for the car; see [SETTINGS.md](SETTINGS.md). Take the kerb weight from your registration document, then add the driver and fuel.

## Sharing a port

Open a pull request with:
- the `known_boot.txt` line (size, CRC, firmware name)
- for the keys add-on: the size + CRC values of `lsd.sh`, `lastmode.properties` and `bundles.properties` before and after
- any path, screen or channel changes, behind `#ifdef` or a setting where possible, so one build keeps working for everyone
- what you tested: install, reboot, show/hide, uninstall.
