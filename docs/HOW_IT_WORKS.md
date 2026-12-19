# How it works

## Data: the DS1 WebSocket feed

The DS1 (an ESP32 on the car's OBD/flash connection) serves live data on `ws://<ds1>:9997/`. The same feed drives its own web page.

1. Connect, then send `init` after about 1 s and `ds2start` after about 2 s. After that, send `signal` every 3 s as a keep-alive. `ds2stop` ends the stream.
2. The DS1 replies with a **text** frame: a JSON array describing every channel (`var`, `raster`, `byte_offset`, `byte_size`, `bit_mask`, `bit_offset`, `signed`, `metric_scaler`, `metric_offset`).
3. Then come **binary** frames, about 80–110 per second in total:
   - byte 0 is the raster (group) number
   - bytes 1–4 are a little-endian millisecond timestamp
   - the payload starts at byte 5.

   Raster 1 is the fast group (wheel speeds, pedal, rpm, boost); raster 2 is slower.
4. Decoding (as on the DS1 web page): read `byte_size` bytes little-endian at `byte_offset`, then `& bit_mask`, `>> bit_offset`, fix the sign, then `× metric_scaler + metric_offset`.

Only **one client** can be connected at a time.

## Fault codes

- **At connect:** the reply to `init` includes the DS1's version, its ECU list (`{"ECUS":{"list":["MED17_1_1"]}}`) and its file directory (`{"DIR":[{"Path":…,"Info":…}]}`).
- **Reading:** the DS1 reads codes by running its own script, `run/worm/<ECU>_DTC.csv`, with the live stream stopped (`ds2stop`). Its replies are:
  - `*_z<code>`: an OBD code
  - `*_y<code>`: a VAG-specific code
  - `*text`: a status line
  - `?text[options]`: a question, answered with `answer…`
  - `notbusy`: finished.

  The gauge then sends `ds2start` to resume the live data.
- **Safety:** `run` also starts flashes (`*Flash*.csv`, `.dcsv` with a `.bin`). `safe_script()` in `core.c` allows exactly two paths: `/worm/` + the reported ECU + `_DTC.csv` or `_Reset.csv`. It checks that exact path is in the DS1's own file list, and never answers questions.
- **Clearing:** runs `<ECU>_Reset.csv` the same way, then the read script again with the stream still paused. It needs a star-button hold (or a 3 s stalk hold) plus a confirming press within 10 s, on the Codes page and standing still. All triggers go through `ui_handle()` in `core.c`.
- **Privacy:** the `init` reply also contains the car's VIN. The gauge does not store or show it.

## Network

The DS1 joins the MMI's own WiFi hotspot (`uap0`, 10.173.189.0/24) as a client. The MMI's DHCP server records it in `/ramdisk/dnsmasq.leases`, where the gauge looks it up by its Espressif MAC prefix.

## Program

`ds1gauge` is a QNX 6.5 ARMv7 executable built **without the QNX SDK**:
- clang/lld target `armv7a-none-eabi`
- a small start-up routine (`start.S`) that calls QNX's `_init_libc`
- linked against **stub libraries** that only carry function names. The MMI's real `libc.so.3`, `libsocket.so.3`, `libEGL.so`, `libGLESv2.so` and `libKD.so` are loaded at run time.

`build.sh` creates the stubs and links everything.

**Screen:**
- An NVIDIA KD window on Audi's display layer `"-2"`, 800×480, set up the same way as the MMI's own `loadandshowimage` tool.
- The gauge image is drawn in software into an RGB buffer, uploaded as a texture and drawn with GLES2 at 30 fps.
- Audi's `dmdt` tool switches the visible display context: `sc 0 -9` shows it, `sb 0` goes back.

**Modes** (`plat_qnx.c`):

```
ds1gauge -d <ip|auto> <log> <stopfile> <results> <cfg>   background service (show/hide by trigger)
ds1gauge <ip> <secs> <log> <stopfile> <results> [cfg]     timed test run (screen switched by the caller)
ds1gauge -t                                               "exec ok" check
ds1gauge -h|-i|-r|-c ...                                  boot.sh helpers for the install scripts
```

In service mode it:
- stays connected to the DS1 all the time and only draws while shown
- marks itself as shown with `/tmp/ds1gauge.shown`
- stops cleanly (hiding first) when `/tmp/ds1gauge.stop` appears
- connects without blocking, so a missing DS1 never freezes it.

## Keys add-on (hmi/ and keys.c)

The star button and the MMI knob go through `ds1keys.jar`, a small bundle of our own that runs inside Audi's menu software (`lsd.jxe`, Java on IBM J9 with the Foundation 1.1 class library, i.e. Java 1.4 level).

- **Key filter:** the bundle adds a filter with the menu software's own `EventDispatcherAdmin.addEventFilter()` (Audi's code uses the same hook). Every key event passes through `Gate.enqueue()`; passing it on (`super.enqueue`) gives it to the menu, not passing it on drops it. A release is dropped exactly when its press was.
- **What it keeps:** only while the gauge service is connected and has sent a line within 3 s: the star button (code 50), and while the gauge is shown the MMI knob (code 17, turn and press) and joystick moves. Everything else always goes to the menu. If the gauge service stops or hangs, every key goes back to the menu by itself.
- **Link:** loopback only, `127.0.0.1:31339`, plain text lines. The gauge sends `shown 0|1` on every change and once a second. The bundle sends `key <id> <source> <code> <direction> <clicks> <passed>` for every key event: id 10401 pressed, 10402 released, 10403 turned, 10404 joystick; source 0 MMI, 1 steering wheel; direction 0 right, 1 left.
- **Key codes:** star 50, knob 17, volume knob 16, BACK 15, MENU 59, corner keys 9–12.
- **How it is loaded:** the menu software normally uses start lists built into `lsd.jxe`. Given `-Dlsd.bundles=<file>` and `-Dlastmode.properties=<file>` it reads them from files instead (and falls back to the built-in lists if a file can't be read). The enable script makes copies of Audi's own `bundles.properties` (one line added: `DS1Keys=ds1gauge.keys.Activator`) and `lastmode.properties` (add-on list = the built-in `PostStartup,AppDevelopment` plus `DS1Keys`) in `/mnt/app/ds1gauge/hmi/`, and adds one line to `/eso/hmi/lsd/lsd.sh` before the `j9` start line:
  `VMOPTIONS="$VMOPTIONS -Dlastmode.properties=… -Dlsd.bundles=…"; BOOTCLASSPATH="$BOOTCLASSPATH:/mnt/app/ds1gauge/hmi/ds1keys.jar"`.
  `bootedit.c` makes all three files (`-l`, `-b`, `-j`; `-k` removes the line), and the scripts check size + CRC of every input and output against the known firmware.
- **Start-up safety:** the bundle's `start()` only starts a thread, so the menu software never waits for it. Every call into the menu software is wrapped so an error can't stop a key.
- **Building:** `hmi/build.sh` compiles against our own compile-only stubs of the few Audi/OSGi classes used (`hmi/stubs/`; the output is byte-identical to compiling against the real `lsd.jxe` classes), then `hmi/tools/to_java14.py` converts the classes to Java 1.4 (version 48, no StackMapTable) and refuses anything newer (StringBuilder, boxing, class literals, invokedynamic, ...).
- **Recovery:** `ds1start.sh` checks the SD card for `ds1gauge_restore_lsd` at every boot and copies the saved `lsd.sh.ds1orig` back if it finds it. The uninstaller also puts `lsd.sh` back.
- **Why not Audi's event recorder:** the firmware has a debug event recorder (`xEventRecorder`) that reports keys, but it only watches (it can't keep a key from the menu), it also accepts commands that run shell commands as root, and the firewall blocks its port. It was used for the first key tests only.

## Cluster view

The screen between the dials (Audi: KOMO, "Kombi map output") is fed by the MMI: in the cluster's map view, the display manager's cluster display shows context 73 (`DISPLAYABLE_KOMBI_MAP_VIEW`, 800×298) or 75 (route guidance).

- **Our window:** the gauge service creates a second EGL window, 800×298, with displayable id `-7` (the display manager keeps two characters of the id), and declares a context for it once at start: `dmdt dc 98 -7`. A window that is in no active context is not shown anywhere.
- **Switching:** `dmdt sc 1 <context>` is ignored for the cluster display. The menu software switches it with `DSIDisplayManagement.switchContext(context, 4, 9876)` (display 4, session 9876; `GfxStreamController`), and the keys add-on makes the same call: `cluster on 98` / `cluster off` (back to 73) over the link. The add-on gets the display manager as an OSGi service (`org.dsi.ifc.displaymanagement.DSIDisplayManagement`).
- **Safety:** the add-on never declares contexts. Its watchdog switches back to 73 within about 3 s if the gauge stops sending; the gauge switches back when the DS1 goes quiet and when it exits.
- **Visible area:** the dial rings cover the sides of the picture. Seen in the page's own pixels, the ring edge is a circle concentric with the dial (`cluster_ring_x`, `cluster_ring_y`, `cluster_ring_r`), fitted from photos of an S6 C7.5 and a reference layout; the right ring mirrors it (`cluster_right_extra`). The side bars (16 segments, with scale ticks) run along it, and the tiles stop at `cluster_bottom`; values sit above row 257, where the cluster draws the street name over the map view. Tiles, borders and the boost bar follow it (`clE[]` in `render.c`). Defaults are fitted to photos of an S6 C7.5 cluster.
- **Limits:** the cluster shows the picture only in its map view. If the menu software switches the cluster itself (route guidance starting, a view change), it takes over; hold the star button twice to get the gauge back. Switching off always returns to context 73.

## Car data from the menu software (CarData.java)

The keys add-on also subscribes, read-only, to two of the menu software's own services and passes them to the gauge as text lines:
- **Oil level:** `DSICarVehicleStates`, attribute `OILLEVELDATA` (2) → `oil <level> <warnings> <oilsystem>`.
- **Car clock:** `DSICarTimeUnitsLanguage`, attributes `CLOCKDATE` (2) and `CLOCKTIME` (3) → `clock <y> <m> <d> <h> <mi> <s> <age ms>`, resent with its age when the gauge connects. The MMI's own system clock is not set (it starts at 1970), so this is what dates the log files and the turbo record.
- **GPS:** `DSINavigation`, attribute `SOPOSPOSITION` (28) → `gps <state> <speed> <height> <satellites> <hdop×10>`. The position itself is not passed on. The values are raw (units as the navigation delivers them) and are logged for calibration; GPS-based timing and slope correction build on them.

The listeners are `java.lang.reflect.Proxy` objects (the menu software uses `Proxy` itself), so the add-on needs no Audi types: interfaces are looked up by name and the data objects read by field name. `setNotification` is the same call the menu software's own screens use.

## Health (health.c)

- **Knock hold:** worst knock correction (most negative of `wkrv`…`wkrv_8`) above `knock_min_rpm` during full throttle, held for `knock_hold_s` after the run.
- **Clutch slip:** rpm / road speed against the learned ratio of the ECU's gear (`gangi`; nominal S6 ratios as the starting point), smoothed, ignored for 0.6 s around a shift.
- **Turbo check:** per pull, mean `pvdg1_w` / `pvdg2_w` minus `pvds_w` (target) with `pu_w` for the target in bar, max `tvldste_w`; kept in `turbo.txt` next to the results file and loaded at start.
- Slip, knock, oil level and raw GPS are written to every CSV row (`slip_gear`, `slip_pct`, `oil_level_mmi`, `oil_status_mmi`, `oil_level_ecu`, `gps_*`).

## Start-up chain

```
/etc/boot/boot.sh
  └─ ( waitfor /mnt/app/ds1gauge/ds1start.sh 180 && sh ds1start.sh ) &     # one inserted line
       └─ ds1start.sh: wait 60 s, check off switch, run ds1gauge -d …
            └─ if it exits: restore the screen if it was shown, retry up to 5 times
```

| Location | Contents |
|---|---|
| `/mnt/app/ds1gauge/` | `ds1gauge`, `ds1start.sh`, `ds1gauge.cfg` |
| `/mnt/ota/ds1gauge/` | `ds1gauge_log.txt` (kept below 200 KB, one `.old` copy), `service.txt`, `ds1_results.txt` |
| `/mnt/system/etc/boot/boot.sh.ds1orig` | Backup of the original boot script, made at install |

## Install safety

- `boot.sh` is identified by size + CRC32 against `known_boot.txt`.
- The new file is built by `ds1gauge -i`. This only inserts the block, and checks that removing it again gives the original byte for byte. It is syntax-checked with `sh -n`, written next to the original and then renamed over it, and re-checked afterwards.
- If any check fails, the original is put back and the installer stops.
- Uninstall uses `ds1gauge -r`, which removes exactly that block and nothing else.
