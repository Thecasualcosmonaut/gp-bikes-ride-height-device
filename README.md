# GP Bikes ride-height device

Implementation plan for a PiBoSo GP Bikes plugin that adds a MotoGP-style rear
ride-height device: arm with a key, latch on rear squat under throttle, release
on front brake, with a small HUD indicator.

See [PLAN.md](PLAN.md) for the full, task-by-task implementation plan.

Tasks 0–4 are complete. The portable logic starts OFF. Press once to arm
and again to cancel. While ARMED, it measures rear squat from the longest
valid shock length seen during the run. It latches DOWN when both squat
and throttle reach their thresholds and front braking is below the release
threshold.

The latch holds through rebound, closed throttle and standing starts.
Reaching the front-brake threshold, crashing or leaving the track releases
the device. A fresh press is required to arm again.

## Settings

The portable parser accepts `key = value` lines. These are the defaults.

```ini
lower_delta = 0.030
engage_compression_m = 0.020
engage_throttle = 0.50
release_front_brake = 0.10
pointer_path =
```

The defaults require 20 mm of rear shock compression and 50% throttle
to latch. The device releases at 10% front brake. The planned drop assumes
the game stores height in metres. An empty or invalid `pointer_path` selects
HUD-only mode.

Lines beginning with `#` or `;` are comments. Unknown keys are ignored.
The parser clamps numeric settings to their allowed ranges and reports
malformed lines while keeping valid settings.

## GP Bikes interface

The layout tests target [PiBoSo's output plugin example](https://www.gp-bikes.com/downloads/gpb_example.c)
for data version 12 and interface version 9. On Windows x64 the telemetry
record occupies 256 bytes and each HUD quad occupies 40 bytes. The tests
also check the offsets of the inputs used by the device.

Task 5 builds the HUD quads. Loading `rhd.ini` from disk, polling F9 and
reading game telemetry come in Task 8.

## Development

Run `make test` with a C11 compiler and GNU Make. It discovers `tests/test_*.c`
and links each test with the matching `src/*.c` file when present.

For the Windows build, install `gcc-mingw-w64-x86-64` on Debian or Ubuntu.
`make dist` will require the plugin sources and settings file from later tasks.
