# c5screen: design

Date: 2026-12-11. Status: approved in chat.

A small touchscreen UI for the FlashForge Creator 5 running OpenCreator. It is a third
choice next to GrumpyScreen and HelixScreen, not a replacement.

## Goals

1. Low memory: target under 15 MB RSS on the printer, measured, not promised.
2. First-class Creator 5 features: toolchanger and AFC lanes, dryer (including
   auto-dehumidify), maintenance reminders, bed bake.
3. A small codebase we own: C11, LVGL 9, a few vendored single-file libraries.

Not goals: copying FlashForge's look or flows; FlashForge cloud features;
translations in v1 (strings go through one table so they can be added later).

## Hardware facts (from the stock firmware decompile)

- Display: `/dev/fb0`, 480x800 portrait. LVGL software rotation of 90 degrees;
  the UI is laid out at 800x480 landscape.
- Touch: Goodix. Found by scanning `/sys/class/input/event*/device/name` for
  `goodix-ts` (case-insensitive); read through LVGL's evdev driver. The stock
  app does no calibration. `LVGL_EVDEV_DEV` overrides the device, as the
  existing startup scripts set it.
- Klipper API socket: `/tmp/uds`. Moonraker: `127.0.0.1:7125`.

## Architecture

One static binary, `c5screen`, one thread. A single loop polls the Klipper
socket and the Moonraker socket with a short timeout and runs
`lv_timer_handler()`; LVGL's evdev driver reads touch from its own timer. No
locks.

```
src/
  main.c            startup, main loop, signal handling
  hal/              display + touch (fbdev/evdev on Linux, SDL on the Mac)
  net/              klipper.c (unix socket, 0x03-framed JSON), moonraker.c
                    (websocket JSON-RPC), ws.c (websocket framing), http.c
                    (thumbnail fetch), jsonrpc helpers
  state/            store.c: one printer-state struct, LVGL subjects
  ui/               theme, rail, top bar, one file per tab, shared widgets
  util/             log.c (size-capped), strings table
third_party/        lvgl (git submodule, pinned v9 release), cJSON
tests/              unit tests (host), fake_printer.py (replay server)
```

- `hal/`: Linux build uses `lv_linux_fbdev_create()` with rotation 90 and
  `lv_evdev_create()`; the Mac build uses LVGL's SDL driver at 800x480.
  Screen sleep: after `sleep_sec` without touch, blank the framebuffer
  (`FBIOBLANK`); first touch wakes it and is swallowed.
- `net/klipper.c`: non-blocking unix socket, reconnect every 2 s. On connect:
  `info`, `objects/list`, then `objects/subscribe` for the objects below that
  exist. Commands via `gcode/script` with an id and a timeout; the reply or
  error goes to a callback.
- `net/moonraker.c`: websocket to `/websocket`, JSON-RPC 2.0. Used for
  `server.files.list`, `server.files.metadata`, `printer.print.start`,
  `server.files.get_directory`. Thumbnails are fetched over plain HTTP
  (`/server/files/gcodes/<path>`) on demand. Retry with backoff up to 30 s.
- `state/store.c`: the only place that knows JSON field names. Klipper status
  updates are merged into a cJSON tree and copied into typed fields; changed
  fields notify LVGL subjects. Screens observe subjects and never see sockets.
- `ui/`: screens build widgets once and update from subjects.

### Klipper objects subscribed (when present)

`webhooks`, `print_stats`, `virtual_sdcard`, `toolhead`, `gcode_move`,
`extruder`..`extruder3`, `heater_bed`, `heater_generic chamber_heater`, `fan`,
`fan_generic *`, `led chamber_led`, `creator5_toolchanger`, `AFC_lane *`,
`creator5_dryer`, `creator5_maintenance`, `gcode_macro C5_BED_DRY`. Plus
`gcode/subscribe_output`, for `!!` errors and `action:prompt_*` dialogs (the C5
load macros ask "Filament loaded?" this way).

Missing objects hide their tab or tile; nothing is faked.

## Screens

Layout: left rail about 90 px wide with six tabs (icon + label); top bar about
40 px with state (Ready / Printing 42% / Paused / Error), compact nozzle, bed
and chamber temperatures, IP address, and an emergency-stop button that asks
for confirmation. Touch targets at least 60 px. Only lists scroll.

1. Home. Idle: temperature tiles (tap to set), Home all, Light. Printing:
   thumbnail, file name, progress, elapsed and remaining, current tool,
   Pause/Resume, Cancel (confirm), Tune sheet (speed %, flow %, fan %, Z
   babystep).
2. Files: Moonraker list, newest first, thumbnails, folders. Detail view with
   estimated time, filament, tools used; Print.
3. Control: jog X/Y/Z with steps 0.1/1/10/50, home per axis, motors off;
   every heater with presets (PLA, PETG, ABS, Off); fans.
4. Tools: per toolhead / AFC lane: filament, colour, loaded state; select tool,
   load, unload, extrude/retract with amount.
5. Dryer: per chamber temperature and humidity; start (temperature, time),
   stop; auto-dehumidify (start at X %, stop at Y %); fan.
6. More: Maintenance (six items, hours vs interval, Done resets; due items show
   a banner on Home); Bed bake (bed temp, chamber temp, timer); System (sleep
   timeout, Restart / Firmware restart, Moonraker status, versions).

Shared widgets: numeric keypad dialog, confirm dialog, error banner.

## Backend pieces (separate repos; the app hides each feature until it exists)

- Kalico `creator5_dryer`: `M15 C<ch> S<n>` auto-dehumidify limits and
  `M18 C<ch> <0|1>` fan, as G-code commands, plus their state in `get_status`.
  The `M15` argument meaning is confirmed against the stock firmware before
  implementation.
- Kalico `creator5_maintenance`: Klipper module; while `print_stats.state` is
  `printing`, adds elapsed time to each item's counter; persists through
  `save_variables`; `get_status` returns per item hours, interval, due; G-code
  `MAINTENANCE_RESET ITEM=<name>`. Items and intervals from stock: xy_lube 500 h,
  z_lube 1000 h, nozzle 400 h, extruder_clean 2000 h, air_filter 600 h,
  fans_clean 3000 h.
- opencreator-fs macro `C5_BED_DRY BED=<t> CHAMBER=<t> MINUTES=<m>`: heats, waits the
  time with a delayed G-code, turns both off. Exposes remaining time through a
  `gcode_macro` variable.

## Errors

- Klipper socket down, or `webhooks.state` is `shutdown`/`error`: full-screen
  panel with Klipper's message and Firmware restart / Restart buttons.
  Reconnect every 2 s.
- Moonraker down: only Files shows "Moonraker unavailable"; background retry.
- Command timeout or error reply: error banner with the message.
- No framebuffer or touch device: log and exit 1; the startup script restarts
  it after 3 s.
- Log: `/tmp/c5screen.log` (matching GrumpyScreen's `/tmp` log), capped at
  512 KB with one rotation.

## Integration (opencreator-fs, installer)

- `startup/scripts/42-c5screen.sh`, same pattern as `40-grumpyscreen.sh`:
  respects `install.json` `"touchscreen"`, sets `LVGL_EVDEV_DEV`, unbinds the
  framebuffer console, restart loop.
- `oc-switchscreen c5`; installer option. Binary at
  `/usr/data/c5screen/c5screen`.
- Installed from this repo's GitHub releases (`c5screen-mips.tar.gz`), like
  HelixScreen.

## Build

- Host: CMake; `make host` builds the SDL UI and the unit tests for the Mac.
- Printer: docker + Ingenic MIPS r6.0.0 toolchain (`TC_DIR`), `-O2
  -march=mips32r2 -static`, stripped. Debian `gcc-mipsel-linux-gnu` fallback.
- Config: optional `c5screen.cfg` (ini: `sleep_sec`, `klipper_socket`,
  `moonraker_host`, `moonraker_port`), config folder copy wins as with
  GrumpyScreen.

## Testing

- Unit tests on the host for Klipper framing and parsing, websocket framing,
  the store, and G-code command builders.
- `tests/fake_printer.py`: serves a Klipper-style unix socket and a
  Moonraker-style websocket from recorded responses; the SDL build runs
  against it for manual walkthroughs.
- Printer build: qemu-user smoke run (starts, fails cleanly with no fb0).
- On the printer: RSS measurement, touch accuracy, rotation, every tab.
