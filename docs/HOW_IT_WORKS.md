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
