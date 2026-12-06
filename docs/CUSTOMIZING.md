# Customising and extending

Everything is in `native/src/`. The code is plain C with no libraries apart from the MMI's own libc, EGL and GLES2, so changes are quick to make and test.

| File | What it does |
|---|---|
| `core.c` | DS1 WebSocket client, channel decoding, settings parser, show/hide triggers |
| `perf.c` | 0-100 / 100-200 timers and the wheel-hp estimate |
| `render.c` | Draws the whole screen into an 800×480 RGB buffer (`fb`) |
| `fonts.c` | Generated glyph images (Inter font). Don't edit by hand; see below |
| `plat_qnx.c` | QNX side: sockets, EGL window, screen switching, service loop, logs |
| `plat_host.c` | Linux test harness: same core, writes screenshots as `.ppm` files |
| `bootedit.c` | `boot.sh` check/edit helper used by the install scripts |

## Build and test loop

```sh
cd native
./build.sh                                   # ARM/QNX binary -> build/ds1gauge

# PC preview: fake DS1 + host build that saves screenshots
python3 tools/mock_pull.py ../test-data/layout.json ../test-data/frames.txt 430 &
gcc -O2 -Isrc -o /tmp/ds1host src/plat_host.c src/core.c src/perf.c src/render.c src/fonts.c -lm
/tmp/ds1host 127.0.0.1 30 /tmp/final.ppm /tmp/snap   # 30 s run, a snapshot every second
```

`mock_pull.py` simulates a full-throttle run with a given wheel power. `mock_trigger.py` sends scripted stalk taps and throttle blips. Convert the `.ppm` files with any image viewer, or with `python3 -c "from PIL import Image; Image.open('/tmp/final.ppm').save('/tmp/final.png')"`.

To try a build on the car, copy `build/ds1gauge` into `mod/ds1gauge_install/` on the SD card and run the install script.

## Adding a DS1 channel

The DS1 sends a list of all its channels when it connects. The fields are: `var`, `raster`, `byte_offset`, `byte_size`, `bit_mask`, `bit_offset`, `signed`, `metric_scaler` and `metric_offset`. You can see the list in `test-data/layout.json`, or on the DS1's own web page. The code only needs the `var` name.

1. In `core.c`, add an entry to the `enum { V_PSRG, … V_COUNT }` list. Add the DS1 variable name at the **same position** in `wanted[]`.
2. Add a field for it in the `Live` struct in `core.h`. Fill it in `update_live()`, e.g. `live.fuelPressure = val(V_FUELP);`. `val()` returns NaN when the channel isn't present, and the drawing code shows `--` for NaN.
3. Show it in `render.c` (below).

Which channels exist depends on your DS1 setup and ECU (MED17 on the 4.0 TFSI, Simos on other engines, and so on). Check your own layout: open `tools/pc/ds1_live_test.html` in a browser on a laptop connected to the DS1 (stop the service first, because the DS1 allows one client). Or run `tools/pc/ds1_probe.ps1` in Windows PowerShell to save it to a file.

## Changing the screen

The layout is a set of boxes `{x, y, width, height}` at the top of `render.c`:

```c
static const Box T_GAUGE = { 10, 48, 380, 300 };             /* big boost dial */
static const Box T_GRID[6] = { ... };                        /* 2×3 small tiles */
static const char *GRID_LABEL[6] = { "RPM", "LAMBDA", ... };
static const Box T_BOT[4] = { ... };                         /* bottom row */
```

- **Static parts** (tile backgrounds, labels, dial ticks) are drawn once in `render_init()` into a cached background.
- **Values** are drawn every frame in `render_frame()`, e.g. `value(T_GRID[0], s, C_WHITE, 76)`.
- **Swap a tile:** change its label in `GRID_LABEL` and the value line in `render_frame()`.
- **Colours** are the `C_…` hex values at the top. Warning colours are chosen in `render_frame()`, e.g. oil turns red above 130 °C.
- **Boost dial range:** `B_MIN` / `B_MAX`. The ticks and labels follow.
- **Text helpers:** `text(font, string, x, y, colour, align)` with fonts `F_LABEL` (15 px), `F_SMALL` (22 px), `F_VALUE` (44 px) and `F_BIG` (80 px, digits only). `align` is 0 = left, 1 = centre, 2 = right.

**Keep it fast.** A frame has about 33 ms, and the drawing runs on one 900 MHz core. Draw complex shapes into the background in `render_init()`. Only redraw what changes.

### Fonts

`tools/mkfonts.py` turns font files into `src/fonts.c`. Edit the `FONTS` list (font file, pixel size, characters) and run it with Python and Pillow:

```sh
python3 tools/mkfonts.py > src/fonts.c
```

Keep the licence of any font you add. Inter's is in `LICENSE-Inter.txt`.

### Several pages

`render_frame()` draws one page. For more pages:
- add a `page` variable and call a different draw function for each value
- switch pages with a new trigger in `core.c`, e.g. a third stalk tap. `trigger_update()` returns its requests through `core_take_request()`, and the request codes are listed in `core.h`.

## Changing the timers or the power estimate

All of it is in `perf.c`:
- the 0-100 start: speed crosses 0.3 km/h from standstill
- the 100-200 arming: below 95 km/h
- when a run is aborted
- when a pull starts and ends (pedal ≥ 85 % / < 60 %)
- the 0.35 s fitting window for acceleration

Every finished run is appended to `ds1_results.txt`.

## Units

The conversions are in `core.c` (`u_speed`, `u_temp`, `u_boost`, `u_lambda`). Internally everything stays in km/h, bar, °C and lambda: warnings, timers and the power estimate all work in those units. Convert only when drawing text, with the `u_…` helpers, so a new tile automatically follows the user's unit settings.

## Settings for your own feature

Add a line to `core_config()` in `core.c`, e.g. `else if (seq(key, "my_option")) myOption = (int)v;`. Then document it in `ds1gauge.cfg` and `docs/SETTINGS.md`. For word values (like `units=imperial`), use `cfg_word()`, as the unit settings do. `ds1_ip` is read by the launcher script.
