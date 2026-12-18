# GP Bikes ride-height device

Implementation plan for a PiBoSo GP Bikes plugin that adds a MotoGP-style rear
ride-height device: arm with a key, latch on rear squat under throttle, release
on front brake, with a small HUD indicator.

See [PLAN.md](PLAN.md) for the full, task-by-task implementation plan.

Tasks 0–2 are complete. The portable logic starts OFF. Press once to arm
and again to cancel. While ARMED, it measures rear squat from the longest
valid shock length seen during the run. It latches DOWN when both squat
and throttle reach their thresholds and front braking is below the release
threshold.

The latch holds through rebound, closed throttle and standing starts.
Reaching the front-brake threshold, crashing or leaving the track releases
the device. A fresh press is required to arm again.

Task 3 adds settings parsing. The Windows plugin will supply F9 input and
game telemetry in Task 8.

## Development

Run `make test` with a C11 compiler and GNU Make. It discovers `tests/test_*.c`
and links each test with the matching `src/*.c` file when present.

For the Windows build, install `gcc-mingw-w64-x86-64` on Debian or Ubuntu.
`make dist` will require the plugin sources and settings file from later tasks.
