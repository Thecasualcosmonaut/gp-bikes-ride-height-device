# GP Bikes ride-height device

Implementation plan for a PiBoSo GP Bikes plugin that adds a MotoGP-style rear
ride-height device: arm with a key, latch on rear squat under throttle, release
on front brake, with a small HUD indicator.

See [PLAN.md](PLAN.md) for the full, task-by-task implementation plan.

Task 0 is complete. The build system and test harness are ready. Task 1 adds
button handling for arming and disarming the device.

## Development

Run `make test` with a C11 compiler and GNU Make. It discovers `tests/test_*.c`
and links each test with the matching `src/*.c` file when present. There are
no plugin tests yet.

For the Windows build, install `gcc-mingw-w64-x86-64` on Debian or Ubuntu.
`make dist` will require the plugin sources and settings file from later tasks.
