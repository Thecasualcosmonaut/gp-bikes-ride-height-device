# Plan: Ride-height device plugin for GP Bikes (PiBoSo)

Date: 2026-12-17
Workspace: `/home/hermes`
New project: `/home/hermes/rhd-gpb`

## Goal

Ship `rhd.dlo`, a 64-bit GP Bikes plugin that lets the rider arm a rear ride-height
device with F9, latches it when the rear squats under throttle, releases it on front
brake, shows the state as a small on-track HUD square, and lowers the bike by
writing the ride-height value the game keeps in memory.

## Current context / assumptions

- **No existing code.** `/home/hermes` is not a git repository and contains nothing
  related to GP Bikes. Everything is created from scratch in `/home/hermes/rhd-gpb`.
- **What a GP Bikes plugin is.** A 64-bit Windows DLL renamed to `.dlo`, dropped in
  `<GP Bikes>/plugins/`. The game calls exported C functions. For beta22b the
  interface is version 9 and the data version is 12 (`GetModID` returns `"gpbikes"`).
  Source of truth: PiBoSo's `gpb_example.c` and the community transcriptions in
  `mxbmrp3` and `FrostMod`. Callbacks used here:
  - `Startup(char *savePath)` returns the telemetry rate (`0` = 100 Hz, `1` = 50 Hz).
  - `RunInit` / `RunDeinit` bracket one stint on track.
  - `RunTelemetry(void *data, int size, float time, float pos)` is called at the
    requested rate with an `SPluginsBikeData_t` (256 bytes on Win64). Fields used:
    `m_fSpeedometer`, `m_fThrottle`, `m_fFrontBrake`, `m_iCrashed`,
    `m_afSuspLength[1]` (rear shock length, metres).
  - `Draw` returns `SPluginQuad_t` rectangles. Colored quads need no font or sprite,
    so the HUD has no asset dependency. `m_ulColor` is ABGR (`0xAABBGGRR`).
- **No plugin callback can command ride height.** Plugins can read telemetry and
  draw, and that is all. Input plugins only inject controller axes; GP Bikes has no
  live "ride height" control. The physical lowering must therefore be a write to
  the bike's ride-height value inside `gpbikes.exe` (the plugin runs in-process).
  Pitbox's live setup assistant proves such writes work, but its offsets are
  version-specific and closed. So: **default is HUD-only; actuation is switched on
  by a Cheat Engine pointer path in `rhd.ini`**, validated before every write. A bad
  or absent path must never crash the game.
- **Device behaviour modelled** (real MotoGP rear device): rider arms it with a
  button; it latches when the rear is compressed under drive; it stays down until
  the rider brakes hard (front brake), crashes, or leaves the track. No speed-based
  auto-release: the bike is below 1 m/s at the moment of a start, and a speed rule
  would drop the device on the launch.
- **Build environment.** Ubuntu 24.04 VM with `gcc` 13.3, `make`, `git`. No mingw
  cross-compiler installed yet (Task 0 installs `gcc-mingw-w64-x86-64`). GP Bikes is
  not installed on this VM, so automated tests cover the portable C core and the
  Windows side is verified by cross-compilation, export inspection, and a final
  manual in-game checklist.
- **Assumptions to state in the README, not hide:** the calibrated value is a
  `float`; the default `lower_delta = 0.030` assumes it is stored in metres; the
  setup copy read by the physics is reachable through the calibrated pointer path;
  modifying it online may be unwelcome on some servers.
- **Conventions.** C11, `-Wall -Wextra -Werror`, no third-party dependencies.
  Portable modules live in `src/`, Win32-only code is confined to `plugin.c`,
  `win_mem.c`, and `DllMain`. Tests are plain C executables with a 20-line assert
  harness. Every task ends in a commit.

## Architecture / proposed approach

A single `rhd.dlo` is split into a portable core — three-state machine (`OFF` →
`ARMED` → `DOWN`), ini parser, HUD quad builder, memory-write math — that is fully
unit-tested on Linux, and a thin Win32 shell that reads telemetry, polls F9, draws
the quads, and writes one configured float through a Cheat Engine pointer path.
The state machine's only actuation output is a boolean "lowered"; the shell compares
it to what was last written and only touches game memory on a change (plus a cheap
idempotent rewrite every tick while down, in case the game copies the setup value).
Without a configured path the plugin still runs as a HUD/state-machine trainer.

## Step-by-step tasks

All paths are relative to `/home/hermes/rhd-gpb` unless absolute. After every task:
run the listed verification, then commit.

---

### Task 0 — Toolchain and repo skeleton

Run:

```bash
sudo apt-get update && sudo apt-get install -y gcc-mingw-w64-x86-64
mkdir -p /home/hermes/rhd-gpb/{src,tests,packaging}
cd /home/hermes/rhd-gpb
git init -q
git config user.name "RHD Dev"
git config user.email "rhd@localhost"
x86_64-w64-mingw32-gcc --version | head -1
```

Expected: `x86_64-w64-mingw32-gcc (GCC) 13.x.x` (or similar) and exit code 0.

Create `/home/hermes/rhd-gpb/.gitignore`:

```gitignore
build/
dist/
*.o
*.dll
*.dlo
```

Create `/home/hermes/rhd-gpb/Makefile` (final version; later targets simply stay
unused until their files exist):

```make
CC ?= gcc
MINGW ?= x86_64-w64-mingw32-gcc
CFLAGS := -std=c11 -Wall -Wextra -Werror -O2
TEST_LDFLAGS := -lm

PLUGIN_SRC := src/plugin.c src/rhd_logic.c src/rhd_config.c src/rhd_hud.c \
              src/rhd_mem_core.c src/win_mem.c

TESTS := $(patsubst tests/%.c,%,$(wildcard tests/test_*.c))
TEST_BINS := $(addprefix build/,$(TESTS))

.PHONY: all test dist clean
all: dist

build/test_%: tests/test_%.c src/%.c tests/tiny_test.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc -o $@ tests/test_$*.c src/$*.c $(TEST_LDFLAGS)

build/test_gpb_api: tests/test_gpb_api.c src/gpb_api.h tests/tiny_test.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc -o $@ tests/test_gpb_api.c $(TEST_LDFLAGS)

test: $(TEST_BINS)
	@for t in $(TEST_BINS); do echo "== $$t"; ./$$t || exit 1; done

build/rhd.dll: $(PLUGIN_SRC) $(wildcard src/*.h)
	@mkdir -p build
	$(MINGW) $(CFLAGS) -D__USE_MINGW_ANSI_STDIO=1 -Isrc -shared -static-libgcc \
		-o $@ $(PLUGIN_SRC) -lm

dist: build/rhd.dll packaging/rhd.ini
	@mkdir -p dist
	cp build/rhd.dll dist/rhd.dlo
	cp packaging/rhd.ini dist/rhd.ini

clean:
	rm -rf build dist
```

Create `/home/hermes/rhd-gpb/tests/tiny_test.h`:

```c
#ifndef TINY_TEST_H
#define TINY_TEST_H
#include <stdio.h>

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(cond) do { \
    g_checks++; \
    if (!(cond)) { \
        g_failures++; \
        fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    } \
} while (0)

#define TEST_SUMMARY() do { \
    printf("%d checks, %d failures\n", g_checks, g_failures); \
    return g_failures ? 1 : 0; \
} while (0)

#endif
```

Verify and commit:

```bash
make test; echo "exit=$?"
```

Expected: no test output (no tests exist yet) and `exit=0`.

```bash
git add .gitignore Makefile tests/tiny_test.h
git commit -q -m "chore: project skeleton and test harness"
```

---

### Task 1 — Logic: OFF/ARMED, arm and disarm on button edges

TDD: write the test first, watch it fail, then implement.

Create `/home/hermes/rhd-gpb/tests/test_rhd_logic.c`:

```c
#include "rhd_logic.h"
#include "tiny_test.h"

static rhd_config_t cfg(void)
{
    rhd_config_t c;
    c.engage_compression_m = 0.020f;
    c.engage_throttle = 0.50f;
    c.release_front_brake = 0.10f;
    return c;
}

static rhd_input_t idle(void)
{
    rhd_input_t i = {0};
    i.on_track = true;
    i.speed_mps = 30.0f;
    i.rear_susp_len_m = 0.100f;
    return i;
}

static void test_starts_off(void)
{
    rhd_t r;
    rhd_init(&r);
    CHECK(r.state == RHD_STATE_OFF);
    CHECK(r.lowered == false);
}

static void test_first_press_arms(void)
{
    rhd_t r;
    rhd_config_t c = cfg();
    rhd_input_t i = idle();
    rhd_init(&r);
    i.button_down = true;
    rhd_tick(&r, &c, &i);
    CHECK(r.state == RHD_STATE_ARMED);
    CHECK(r.lowered == false);
}

static void test_held_button_does_not_toggle(void)
{
    rhd_t r;
    rhd_config_t c = cfg();
    rhd_input_t i = idle();
    rhd_init(&r);
    i.button_down = true;
    for (int k = 0; k < 10; k++)
        rhd_tick(&r, &c, &i);
    CHECK(r.state == RHD_STATE_ARMED);
}

static void test_second_press_disarms(void)
{
    rhd_t r;
    rhd_config_t c = cfg();
    rhd_input_t i = idle();
    rhd_init(&r);
    i.button_down = true;
    rhd_tick(&r, &c, &i);
    i.button_down = false;
    rhd_tick(&r, &c, &i);
    i.button_down = true;
    rhd_tick(&r, &c, &i);
    CHECK(r.state == RHD_STATE_OFF);
}

static void test_press_ignored_off_track(void)
{
    rhd_t r;
    rhd_config_t c = cfg();
    rhd_input_t i = idle();
    rhd_init(&r);
    i.on_track = false;
    i.button_down = true;
    CHECK(rhd_tick(&r, &c, &i) == false);
    CHECK(r.state == RHD_STATE_OFF);
}

int main(void)
{
    test_starts_off();
    test_first_press_arms();
    test_held_button_does_not_toggle();
    test_second_press_disarms();
    test_press_ignored_off_track();
    TEST_SUMMARY();
}
```

Run `make test`. Expected failure: `fatal error: rhd_logic.h: No such file or directory`.

Create `/home/hermes/rhd-gpb/src/rhd_logic.h`:

```c
#ifndef RHD_LOGIC_H
#define RHD_LOGIC_H

#include <stdbool.h>

typedef enum {
    RHD_STATE_OFF = 0,   /* disarmed */
    RHD_STATE_ARMED = 1, /* armed, waiting for the rear to squat */
    RHD_STATE_DOWN = 2   /* device latched, rear lowered */
} rhd_state_t;

typedef struct {
    float engage_compression_m; /* rear shock compression from rest needed to latch */
    float engage_throttle;      /* minimum throttle to latch, 0..1 */
    float release_front_brake;  /* front brake that releases, 0..1 */
} rhd_config_t;

typedef struct {
    bool on_track;
    bool button_down;       /* level; the edge is detected inside rhd_tick */
    bool crashed;
    float throttle;         /* 0..1 */
    float front_brake;      /* 0..1 */
    float speed_mps;
    float rear_susp_len_m;  /* current rear shock length, metres */
} rhd_input_t;

typedef struct {
    rhd_state_t state;
    bool prev_button;
    float rest_len_m;       /* longest rear shock length seen this run */
    bool have_rest;
    bool lowered;           /* last commanded actuation output */
} rhd_t;

void rhd_init(rhd_t *r);
void rhd_reset_run(rhd_t *r);
/* Advances one telemetry tick. Returns the desired "lowered" level. */
bool rhd_tick(rhd_t *r, const rhd_config_t *cfg, const rhd_input_t *in);

#endif
```

Create `/home/hermes/rhd-gpb/src/rhd_logic.c`:

```c
#include "rhd_logic.h"
#include <string.h>

static void enter(rhd_t *r, rhd_state_t s)
{
    r->state = s;
    r->lowered = (s == RHD_STATE_DOWN);
}

void rhd_init(rhd_t *r)
{
    memset(r, 0, sizeof *r);
    enter(r, RHD_STATE_OFF);
}

void rhd_reset_run(rhd_t *r)
{
    memset(r, 0, sizeof *r);
    enter(r, RHD_STATE_OFF);
}

bool rhd_tick(rhd_t *r, const rhd_config_t *cfg, const rhd_input_t *in)
{
    (void)cfg;
    bool pressed = in->button_down && !r->prev_button;
    r->prev_button = in->button_down;

    if (!in->on_track || in->crashed) {
        enter(r, RHD_STATE_OFF);
        return false;
    }

    if (r->state == RHD_STATE_OFF && pressed)
        enter(r, RHD_STATE_ARMED);
    else if (r->state == RHD_STATE_ARMED && pressed)
        enter(r, RHD_STATE_OFF);

    return r->lowered;
}
```

Run `make test`. Expected: `== build/test_rhd_logic` then a line ending in
`0 failures`, exit code 0.

Commit:

```bash
git add src/rhd_logic.h src/rhd_logic.c tests/test_rhd_logic.c
git commit -q -m "feat(logic): arm and disarm the ride-height device"
```

---

### Task 2 — Logic: squat latch, front-brake release, rest-length tracking

Add these tests to `tests/test_rhd_logic.c` (insert before `main`):

```c
static void arm(rhd_t *r, const rhd_config_t *c)
{
    rhd_input_t i = idle();
    i.button_down = true;
    rhd_tick(r, c, &i);
    i.button_down = false;
    rhd_tick(r, c, &i);
}

static void test_latches_with_squat_and_throttle(void)
{
    rhd_t r;
    rhd_config_t c = cfg();
    rhd_input_t i = idle();
    rhd_init(&r);
    arm(&r, &c);
    i.throttle = 0.80f;
    i.rear_susp_len_m = 0.069f; /* 31 mm below the 0.100 rest length */
    CHECK(rhd_tick(&r, &c, &i) == true);
    CHECK(r.state == RHD_STATE_DOWN);
}

static void test_does_not_latch_on_low_throttle(void)
{
    rhd_t r;
    rhd_config_t c = cfg();
    rhd_input_t i = idle();
    rhd_init(&r);
    arm(&r, &c);
    i.throttle = 0.40f;
    i.rear_susp_len_m = 0.069f;
    CHECK(rhd_tick(&r, &c, &i) == false);
    CHECK(r.state == RHD_STATE_ARMED);
}

static void test_does_not_latch_without_squat(void)
{
    rhd_t r;
    rhd_config_t c = cfg();
    rhd_input_t i = idle();
    rhd_init(&r);
    arm(&r, &c);
    i.throttle = 0.80f;
    i.rear_susp_len_m = 0.100f;
    CHECK(rhd_tick(&r, &c, &i) == false);
    CHECK(r.state == RHD_STATE_ARMED);
}

static void test_rest_length_follows_new_maximum(void)
{
    rhd_t r;
    rhd_config_t c = cfg();
    rhd_input_t i = idle();
    rhd_init(&r);
    arm(&r, &c);
    i.throttle = 0.80f;
    i.rear_susp_len_m = 0.110f; /* new rest */
    rhd_tick(&r, &c, &i);
    i.rear_susp_len_m = 0.100f; /* only 10 mm squat now */
    CHECK(rhd_tick(&r, &c, &i) == false);
    i.rear_susp_len_m = 0.089f; /* 21 mm squat >= 20 mm */
    CHECK(rhd_tick(&r, &c, &i) == true);
    CHECK(r.state == RHD_STATE_DOWN);
}

static void test_front_brake_releases(void)
{
    rhd_t r;
    rhd_config_t c = cfg();
    rhd_input_t i = idle();
    rhd_init(&r);
    arm(&r, &c);
    i.throttle = 0.80f;
    i.rear_susp_len_m = 0.069f;
    rhd_tick(&r, &c, &i);
    i.front_brake = 0.20f;
    CHECK(rhd_tick(&r, &c, &i) == false);
    CHECK(r.state == RHD_STATE_OFF);
}

static void test_small_front_brake_keeps_it_down(void)
{
    rhd_t r;
    rhd_config_t c = cfg();
    rhd_input_t i = idle();
    rhd_init(&r);
    arm(&r, &c);
    i.throttle = 0.80f;
    i.rear_susp_len_m = 0.069f;
    rhd_tick(&r, &c, &i);
    i.front_brake = 0.05f;
    CHECK(rhd_tick(&r, &c, &i) == true);
    CHECK(r.state == RHD_STATE_DOWN);
}

static void test_crash_releases(void)
{
    rhd_t r;
    rhd_config_t c = cfg();
    rhd_input_t i = idle();
    rhd_init(&r);
    arm(&r, &c);
    i.throttle = 0.80f;
    i.rear_susp_len_m = 0.069f;
    rhd_tick(&r, &c, &i);
    i.crashed = true;
    CHECK(rhd_tick(&r, &c, &i) == false);
    CHECK(r.state == RHD_STATE_OFF);
}

static void test_needs_fresh_press_after_release(void)
{
    rhd_t r;
    rhd_config_t c = cfg();
    rhd_input_t i = idle();
    rhd_init(&r);
    arm(&r, &c);
    i.throttle = 0.80f;
    i.rear_susp_len_m = 0.069f;
    rhd_tick(&r, &c, &i);
    i.front_brake = 0.20f;
    rhd_tick(&r, &c, &i);
    i.front_brake = 0.0f;
    CHECK(rhd_tick(&r, &c, &i) == false);
    CHECK(r.state == RHD_STATE_OFF);
    i.button_down = true;
    rhd_tick(&r, &c, &i);
    CHECK(r.state == RHD_STATE_ARMED);
}

static void test_reset_clears_rest_and_state(void)
{
    rhd_t r;
    rhd_config_t c = cfg();
    rhd_input_t i = idle();
    rhd_init(&r);
    arm(&r, &c);
    i.throttle = 0.80f;
    i.rear_susp_len_m = 0.069f;
    rhd_tick(&r, &c, &i);
    rhd_reset_run(&r);
    CHECK(r.state == RHD_STATE_OFF);
    CHECK(r.have_rest == false);
    i.button_down = false;
    i.rear_susp_len_m = 0.080f;
    rhd_tick(&r, &c, &i);
    CHECK(r.rest_len_m == 0.080f);
}
```

Add those nine calls to `main` before `TEST_SUMMARY()`:

```c
    test_latches_with_squat_and_throttle();
    test_does_not_latch_on_low_throttle();
    test_does_not_latch_without_squat();
    test_rest_length_follows_new_maximum();
    test_front_brake_releases();
    test_small_front_brake_keeps_it_down();
    test_crash_releases();
    test_needs_fresh_press_after_release();
    test_reset_clears_rest_and_state();
```

Run `make test`. Expected: one or more `CHECK failed` lines for the new tests
(`test_latches_with_squat_and_throttle` etc.) and a non-zero exit.

Replace `rhd_tick` in `/home/hermes/rhd-gpb/src/rhd_logic.c` with the full version:

```c
bool rhd_tick(rhd_t *r, const rhd_config_t *cfg, const rhd_input_t *in)
{
    bool pressed = in->button_down && !r->prev_button;
    r->prev_button = in->button_down;

    if (!in->on_track || in->crashed) {
        enter(r, RHD_STATE_OFF);
        return false;
    }

    if (in->rear_susp_len_m > 0.0f &&
        (!r->have_rest || in->rear_susp_len_m > r->rest_len_m)) {
        r->rest_len_m = in->rear_susp_len_m;
        r->have_rest = true;
    }

    switch (r->state) {
    case RHD_STATE_OFF:
        if (pressed)
            enter(r, RHD_STATE_ARMED);
        break;
    case RHD_STATE_ARMED: {
        if (pressed) {
            enter(r, RHD_STATE_OFF);
            break;
        }
        float compression = r->rest_len_m - in->rear_susp_len_m;
        if (r->have_rest &&
            compression >= cfg->engage_compression_m &&
            in->throttle >= cfg->engage_throttle) {
            enter(r, RHD_STATE_DOWN);
        }
        break;
    }
    case RHD_STATE_DOWN:
        if (in->front_brake >= cfg->release_front_brake)
            enter(r, RHD_STATE_OFF);
        break;
    }

    return r->lowered;
}
```

Run `make test`. Expected: `== build/test_rhd_logic` followed by a line ending in
`0 failures`, exit 0.

Commit:

```bash
git add src/rhd_logic.c tests/test_rhd_logic.c
git commit -q -m "feat(logic): latch on rear squat and release on front brake"
```

---

### Task 3 — Settings parser

Create `/home/hermes/rhd-gpb/tests/test_rhd_config.c`:

```c
#include "rhd_config.h"
#include "tiny_test.h"

static void test_defaults(void)
{
    rhd_settings_t s;
    rhd_settings_default(&s);
    CHECK(s.lower_delta == 0.030f);
    CHECK(s.engage_compression_m == 0.020f);
    CHECK(s.engage_throttle == 0.50f);
    CHECK(s.release_front_brake == 0.10f);
    CHECK(s.path_len == 0);
}

static void test_parses_values_and_path(void)
{
    rhd_settings_t s;
    rhd_settings_default(&s);
    const char *text =
        "# comment\n"
        "lower_delta = 0.02\n"
        "engage_compression_m = 0.015\n"
        "engage_throttle = 0.7\n"
        "release_front_brake = 0.2\n"
        "pointer_path = 0x1000, 0x20,0x8\n";
    CHECK(rhd_config_parse(text, &s) == true);
    CHECK(s.lower_delta == 0.020f);
    CHECK(s.engage_compression_m == 0.015f);
    CHECK(s.engage_throttle == 0.70f);
    CHECK(s.release_front_brake == 0.20f);
    CHECK(s.path_len == 3);
    CHECK(s.path[0] == 0x1000ULL);
    CHECK(s.path[1] == 0x20ULL);
    CHECK(s.path[2] == 0x8ULL);
}

static void test_empty_path_is_hud_only(void)
{
    rhd_settings_t s;
    rhd_settings_default(&s);
    CHECK(rhd_config_parse("pointer_path =\n", &s) == true);
    CHECK(s.path_len == 0);
}

static void test_unknown_key_is_ignored(void)
{
    rhd_settings_t s;
    rhd_settings_default(&s);
    CHECK(rhd_config_parse("key_that_does_not_exist = 42\n", &s) == true);
    CHECK(s.lower_delta == 0.030f);
}

static void test_values_are_clamped(void)
{
    rhd_settings_t s;
    rhd_settings_default(&s);
    CHECK(rhd_config_parse("engage_throttle = 2.0\nlower_delta = 0\n", &s) == true);
    CHECK(s.engage_throttle == 1.0f);
    CHECK(s.lower_delta == 0.001f);
}

static void test_malformed_line_keeps_good_ones(void)
{
    rhd_settings_t s;
    rhd_settings_default(&s);
    CHECK(rhd_config_parse("lower_delta = 0.02\nengage_throttle = nope\n", &s) == false);
    CHECK(s.lower_delta == 0.020f);
    CHECK(s.engage_throttle == 0.50f);
}

static void test_bad_path_is_rejected(void)
{
    rhd_settings_t s;
    rhd_settings_default(&s);
    CHECK(rhd_config_parse("pointer_path = 0x10, zz\n", &s) == false);
    CHECK(s.path_len == 0);
}

int main(void)
{
    test_defaults();
    test_parses_values_and_path();
    test_empty_path_is_hud_only();
    test_unknown_key_is_ignored();
    test_values_are_clamped();
    test_malformed_line_keeps_good_ones();
    test_bad_path_is_rejected();
    TEST_SUMMARY();
}
```

Run `make test`. Expected failure: `fatal error: rhd_config.h: No such file or directory`.

Create `/home/hermes/rhd-gpb/src/rhd_config.h`:

```c
#ifndef RHD_CONFIG_H
#define RHD_CONFIG_H

#include <stdbool.h>

#define RHD_MAX_PATH_ENTRIES 12

typedef struct {
    float lower_delta;          /* subtracted from the stored value while lowered */
    float engage_compression_m; /* metres of rear shock compression from rest */
    float engage_throttle;      /* 0..1 */
    float release_front_brake;  /* 0..1 */
    unsigned long long path[RHD_MAX_PATH_ENTRIES];
    int path_len;               /* 0 = HUD-only, no memory writes */
} rhd_settings_t;

void rhd_settings_default(rhd_settings_t *s);
/* Parses "key = value" lines. Returns false if any line was malformed; valid
   lines still apply. Unknown keys are ignored. */
bool rhd_config_parse(const char *text, rhd_settings_t *s);

#endif
```

Create `/home/hermes/rhd-gpb/src/rhd_config.c`:

```c
#include "rhd_config.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static const char *skip_ws(const char *p)
{
    while (*p && isspace((unsigned char)*p))
        p++;
    return p;
}

static void trim_right(char *s)
{
    size_t n = strlen(s);
    while (n > 0 && isspace((unsigned char)s[n - 1]))
        s[--n] = 0;
}

static float clampf(float v, float lo, float hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

void rhd_settings_default(rhd_settings_t *s)
{
    memset(s, 0, sizeof *s);
    s->lower_delta = 0.030f;
    s->engage_compression_m = 0.020f;
    s->engage_throttle = 0.50f;
    s->release_front_brake = 0.10f;
    s->path_len = 0;
}

static bool parse_path(const char *val, rhd_settings_t *s)
{
    s->path_len = 0;
    const char *p = val;
    if (*p == 0)
        return true;
    int n = 0;
    while (n < RHD_MAX_PATH_ENTRIES) {
        char *end = NULL;
        unsigned long long v = strtoull(p, &end, 0);
        if (end == p)
            return false;
        s->path[n++] = v;
        p = skip_ws(end);
        if (*p == ',') {
            p = skip_ws(p + 1);
            if (*p == 0)
                return false;
            continue;
        }
        if (*p == 0) {
            s->path_len = n;
            return true;
        }
        return false;
    }
    return false;
}

bool rhd_config_parse(const char *text, rhd_settings_t *s)
{
    char line[512];
    bool ok = true;
    const char *p = text;

    while (*p) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        if (len >= sizeof line)
            len = sizeof line - 1;
        memcpy(line, p, len);
        line[len] = 0;
        trim_right(line);
        p = nl ? nl + 1 : p + strlen(p);

        char *l = (char *)skip_ws(line);
        if (*l == 0 || *l == '#' || *l == ';')
            continue;
        char *eq = strchr(l, '=');
        if (!eq) {
            ok = false;
            continue;
        }
        *eq = 0;
        trim_right(l);
        char *val = (char *)skip_ws(eq + 1);

        if (strcmp(l, "pointer_path") == 0) {
            if (!parse_path(val, s))
                ok = false;
            continue;
        }

        char *end = NULL;
        float v = strtof(val, &end);
        if (end == val) {
            ok = false;
            continue;
        }
        if (strcmp(l, "lower_delta") == 0)
            s->lower_delta = clampf(v, 0.001f, 0.100f);
        else if (strcmp(l, "engage_compression_m") == 0)
            s->engage_compression_m = clampf(v, 0.001f, 0.200f);
        else if (strcmp(l, "engage_throttle") == 0)
            s->engage_throttle = clampf(v, 0.0f, 1.0f);
        else if (strcmp(l, "release_front_brake") == 0)
            s->release_front_brake = clampf(v, 0.001f, 1.0f);
    }
    return ok;
}
```

Run `make test`. Expected:

```
== build/test_rhd_config
... checks, 0 failures
== build/test_rhd_logic
... checks, 0 failures
```

(order is alphabetical) and exit 0.

Commit:

```bash
git add src/rhd_config.h src/rhd_config.c tests/test_rhd_config.c
git commit -q -m "feat(config): parse ride-height device ini settings"
```

---

### Task 4 — GP Bikes API header and layout test

Create `/home/hermes/rhd-gpb/tests/test_gpb_api.c`:

```c
#include "gpb_api.h"
#include "tiny_test.h"

int main(void)
{
    CHECK(sizeof(SPluginsBikeData_t) == 256);
    CHECK(sizeof(SPluginQuad_t) >= 40); /* 40 on Win64, 48 on LP64 hosts */
    TEST_SUMMARY();
}
```

Run `make test`. Expected failure: `fatal error: gpb_api.h: No such file or directory`.

Create `/home/hermes/rhd-gpb/src/gpb_api.h`:

```c
#ifndef GPB_API_H
#define GPB_API_H

/* GP Bikes plugin interface structs, transcribed from PiBoSo's gpb_example.c
   (data version 12, interface version 9). Field order and types must match the
   Win64 ABI exactly; do not reorder or substitute types. */

typedef struct {
    int m_iRPM;
    float m_fEngineTemperature;
    float m_fWaterTemperature;
    int m_iGear;
    float m_fFuel;
    float m_fSpeedometer;
    float m_fPosX, m_fPosY, m_fPosZ;
    float m_fVelocityX, m_fVelocityY, m_fVelocityZ;
    float m_fAccelerationX, m_fAccelerationY, m_fAccelerationZ;
    float m_aafRot[3][3];
    float m_fYaw, m_fPitch, m_fRoll;
    float m_fYawVelocity, m_fPitchVelocity, m_fRollVelocity;
    float m_fPitchRel, m_fRollRel;
    float m_afSuspLength[2];
    float m_afSuspVelocity[2];
    int m_iCrashed;
    float m_fSteer;
    float m_fInputThrottle;
    float m_fThrottle;
    float m_fFrontBrake;
    float m_fRearBrake;
    float m_fClutch;
    float m_afWheelSpeed[2];
    int m_aiWheelMaterial[2];
    float m_aafTreadTemperature[2][3];
    float m_afBrakePressure[2];
    float m_fSteerTorque;
    int m_iPitLimiter;
    int m_iECUMode;
    char m_szEngineMapping[3];
    int m_iTractionControl;
    int m_iEngineBraking;
    int m_iAntiWheeling;
    int m_iECUState;
    float m_fRiderLRLean;
} SPluginsBikeData_t;

typedef struct {
    float m_aafPos[4][2]; /* 0,0 top-left .. 1,1 bottom-right */
    int m_iSprite;        /* 1-based sprite index, 0 = solid color */
    unsigned long m_ulColor; /* ABGR on Win64 (32-bit unsigned long) */
} SPluginQuad_t;

_Static_assert(sizeof(SPluginsBikeData_t) == 256,
               "GP Bikes telemetry layout changed");

#endif
```

Run `make test`. Expected:

```
== build/test_gpb_api
2 checks, 0 failures
```

Commit:

```bash
git add src/gpb_api.h tests/test_gpb_api.c
git commit -q -m "feat(api): transcribe GP Bikes telemetry and quad structs"
```

---

### Task 5 — HUD quad builder

Create `/home/hermes/rhd-gpb/tests/test_rhd_hud.c`:

```c
#include "rhd_hud.h"
#include "tiny_test.h"

int main(void)
{
    SPluginQuad_t q[4];
    int n = 0;

    rhd_hud_build(RHD_STATE_OFF, true, q, &n);
    CHECK(n == 1);
    CHECK(q[0].m_iSprite == 0);
    CHECK(q[0].m_ulColor == 0xFF808080UL);

    rhd_hud_build(RHD_STATE_ARMED, true, q, &n);
    CHECK(n == 1);
    CHECK(q[0].m_ulColor == 0xFF00B0FFUL);

    rhd_hud_build(RHD_STATE_DOWN, true, q, &n);
    CHECK(n == 1);
    CHECK(q[0].m_ulColor == 0xFF00C800UL);

    rhd_hud_build(RHD_STATE_DOWN, false, q, &n);
    CHECK(n == 2);
    CHECK(q[1].m_ulColor == 0xFF0000C8UL);

    for (int i = 0; i < 4; i++) {
        CHECK(q[0].m_aafPos[i][0] >= 0.0f && q[0].m_aafPos[i][0] <= 1.0f);
        CHECK(q[0].m_aafPos[i][1] >= 0.0f && q[0].m_aafPos[i][1] <= 1.0f);
    }
    TEST_SUMMARY();
}
```

Run `make test`. Expected failure: `fatal error: rhd_hud.h: No such file or directory`.

Create `/home/hermes/rhd-gpb/src/rhd_hud.h`:

```c
#ifndef RHD_HUD_H
#define RHD_HUD_H

#include <stdbool.h>
#include "gpb_api.h"
#include "rhd_logic.h"

/* Fills out[] with 1..2 quads (state square, plus a red dot when no actuation is
   configured) and stores the count in *count. */
void rhd_hud_build(rhd_state_t state, bool actuation_enabled,
                   SPluginQuad_t *out, int *count);

#endif
```

Create `/home/hermes/rhd-gpb/src/rhd_hud.c`:

```c
#include "rhd_hud.h"

static unsigned long state_color(rhd_state_t s)
{
    switch (s) {
    case RHD_STATE_ARMED:
        return 0xFF00B0FFUL; /* amber, ABGR */
    case RHD_STATE_DOWN:
        return 0xFF00C800UL; /* green, ABGR */
    case RHD_STATE_OFF:
    default:
        return 0xFF808080UL; /* grey, ABGR */
    }
}

static void quad(SPluginQuad_t *q, float x, float y, float w, float h,
                 unsigned long color)
{
    q->m_iSprite = 0;
    q->m_ulColor = color;
    q->m_aafPos[0][0] = x;     q->m_aafPos[0][1] = y;
    q->m_aafPos[1][0] = x;     q->m_aafPos[1][1] = y + h;
    q->m_aafPos[2][0] = x + w; q->m_aafPos[2][1] = y + h;
    q->m_aafPos[3][0] = x + w; q->m_aafPos[3][1] = y;
}

void rhd_hud_build(rhd_state_t state, bool actuation_enabled,
                   SPluginQuad_t *out, int *count)
{
    int n = 0;
    quad(&out[n++], 0.008f, 0.008f, 0.012f, 0.020f, state_color(state));
    if (!actuation_enabled)
        quad(&out[n++], 0.015f, 0.023f, 0.005f, 0.005f, 0xFF0000C8UL); /* red dot */
    *count = n;
}
```

Run `make test`. Expected:

```
== build/test_gpb_api
2 checks, 0 failures
== build/test_rhd_config
... checks, 0 failures
== build/test_rhd_hud
... checks, 0 failures
== build/test_rhd_logic
... checks, 0 failures
```

(the list is alphabetical) and exit 0.

Commit:

```bash
git add src/rhd_hud.h src/rhd_hud.c tests/test_rhd_hud.c
git commit -q -m "feat(hud): quad-only state indicator"
```

---

### Task 6 — Portable memory-write math

Create `/home/hermes/rhd-gpb/tests/test_rhd_mem_core.c`:

```c
#include "rhd_mem_core.h"
#include "tiny_test.h"
#include <math.h>

int main(void)
{
    unsigned char buf[16];

    CHECK(rhd_mem_plausible(0.05f) == true);
    CHECK(rhd_mem_plausible(-0.2f) == true);
    CHECK(rhd_mem_plausible(0.0f) == true);
    CHECK(rhd_mem_plausible(NAN) == false);
    CHECK(rhd_mem_plausible(INFINITY) == false);
    CHECK(rhd_mem_plausible(10.5f) == false);

    CHECK(fabsf(rhd_mem_value(0.050f, 0.030f, true) - 0.020f) < 1e-6f);
    CHECK(fabsf(rhd_mem_value(0.050f, 0.030f, false) - 0.050f) < 1e-6f);

    CHECK(rhd_mem_ptr(buf, 4) == buf + 4);
    CHECK(rhd_mem_ptr(buf, 0) == buf);
    TEST_SUMMARY();
}
```

Run `make test`. Expected failure: `fatal error: rhd_mem_core.h: No such file or directory`.

Create `/home/hermes/rhd-gpb/src/rhd_mem_core.h`:

```c
#ifndef RHD_MEM_CORE_H
#define RHD_MEM_CORE_H

#include <stdbool.h>

/* Sanity bound for a target float: rejects garbage pointers that resolve to
   huge/NaN values. Real setup values are small numbers in whatever unit the
   game stores them. */
bool rhd_mem_plausible(float value);

/* Value to store: original while raised, original - delta while lowered. */
float rhd_mem_value(float original, float delta, bool lowered);

/* base + offset with no pointer dereference. */
void *rhd_mem_ptr(void *base, unsigned long long offset);

#endif
```

Create `/home/hermes/rhd-gpb/src/rhd_mem_core.c`:

```c
#include "rhd_mem_core.h"
#include <math.h>
#include <stdint.h>

bool rhd_mem_plausible(float value)
{
    return isfinite(value) && fabsf(value) <= 10.0f;
}

float rhd_mem_value(float original, float delta, bool lowered)
{
    return lowered ? original - delta : original;
}

void *rhd_mem_ptr(void *base, unsigned long long offset)
{
    return (void *)((uintptr_t)base + (uintptr_t)offset);
}
```

Run `make test`. Expected: every binary ends in `0 failures`, exit 0.

Commit:

```bash
git add src/rhd_mem_core.h src/rhd_mem_core.c tests/test_rhd_mem_core.c
git commit -q -m "feat(mem): portable pointer and value math for actuation"
```

---

### Task 7 — Win32 memory module (pointer path resolve, guarded write)

Create `/home/hermes/rhd-gpb/src/win_mem.h`:

```c
#ifndef WIN_MEM_H
#define WIN_MEM_H

#include <stdbool.h>
#include "rhd_config.h"

typedef struct {
    float *address;   /* NULL until resolved */
    float original;   /* value read at resolve time */
    bool resolved;
} rhd_mem_t;

void rhd_mem_init(rhd_mem_t *m);
/* Walks settings->path from the host exe base, validates the final address,
   and captures the original float. Returns false on any failure. */
bool rhd_mem_resolve(rhd_mem_t *m, const rhd_settings_t *cfg);
/* Writes original (lowered=false) or original - delta (lowered=true). */
bool rhd_mem_set(rhd_mem_t *m, bool lowered, float delta);

#endif
```

Create `/home/hermes/rhd-gpb/src/win_mem.c`:

```c
#include <windows.h>
#include <stdint.h>
#include "win_mem.h"
#include "rhd_mem_core.h"

static bool readable(const void *p, size_t size)
{
    MEMORY_BASIC_INFORMATION mbi;
    if (VirtualQuery(p, &mbi, sizeof mbi) != sizeof mbi)
        return false;
    if (mbi.State != MEM_COMMIT)
        return false;
    if (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS))
        return false;
    if (!(mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
                         PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE |
                         PAGE_EXECUTE_WRITECOPY)))
        return false;
    size_t off = (size_t)((const char *)p - (const char *)mbi.BaseAddress);
    return off + size <= mbi.RegionSize;
}

static bool writable(const void *p, size_t size)
{
    MEMORY_BASIC_INFORMATION mbi;
    if (!readable(p, size))
        return false;
    if (VirtualQuery(p, &mbi, sizeof mbi) != sizeof mbi)
        return false;
    return (mbi.Protect & (PAGE_READWRITE | PAGE_WRITECOPY |
                           PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
}

void rhd_mem_init(rhd_mem_t *m)
{
    m->address = NULL;
    m->original = 0.0f;
    m->resolved = false;
}

bool rhd_mem_resolve(rhd_mem_t *m, const rhd_settings_t *cfg)
{
    rhd_mem_init(m);
    if (cfg->path_len < 1)
        return false;

    uintptr_t base = (uintptr_t)GetModuleHandleW(NULL);
    if (base == 0)
        return false;
    uintptr_t p = (uintptr_t)rhd_mem_ptr((void *)base, cfg->path[0]);

    for (int i = 1; i < cfg->path_len; i++) {
        if (!readable((const void *)p, sizeof(uintptr_t)))
            return false;
        uintptr_t next = *(const uintptr_t *)p;
        if (next == 0)
            return false;
        p = (uintptr_t)rhd_mem_ptr((void *)next, cfg->path[i]);
    }

    if (!writable((const void *)p, sizeof(float)))
        return false;
    float v = *(const float *)p;
    if (!rhd_mem_plausible(v))
        return false;

    m->address = (float *)p;
    m->original = v;
    m->resolved = true;
    return true;
}

bool rhd_mem_set(rhd_mem_t *m, bool lowered, float delta)
{
    if (!m->resolved || m->address == NULL)
        return false;
    *(volatile float *)m->address = rhd_mem_value(m->original, delta, lowered);
    return true;
}
```

Verify it compiles for Windows:

```bash
mkdir -p build
x86_64-w64-mingw32-gcc -std=c11 -Wall -Wextra -Werror -Isrc -c src/win_mem.c -o build/win_mem.o && echo OK
```

Expected: `OK` and exit 0.

Commit:

```bash
git add src/win_mem.h src/win_mem.c
git commit -q -m "feat(mem): resolve and write ride height through a pointer path"
```

---

### Task 8 — Plugin shell and DLL build

Create `/home/hermes/rhd-gpb/src/plugin.c` (complete):

```c
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <wchar.h>

#include "gpb_api.h"
#include "rhd_logic.h"
#include "rhd_config.h"
#include "rhd_hud.h"
#include "win_mem.h"

static wchar_t g_dlo_dir[MAX_PATH];
static char g_log_path[MAX_PATH * 2];
static rhd_settings_t g_cfg;
static rhd_t g_rhd;
static rhd_mem_t g_mem;
static bool g_track = false;
static bool g_actuation = false;
static bool g_mem_lowered = false;

static void rhd_log(const char *fmt, ...)
{
    if (g_log_path[0] == 0)
        return;
    FILE *f = fopen(g_log_path, "a");
    if (!f)
        return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DWORD n = GetModuleFileNameW(hinst, g_dlo_dir, MAX_PATH);
        if (n > 0 && n < MAX_PATH) {
            wchar_t *slash = wcsrchr(g_dlo_dir, L'\\');
            if (slash)
                *slash = 0;
        }
        DisableThreadLibraryCalls(hinst);
    }
    return TRUE;
}

static void load_config(void)
{
    rhd_settings_default(&g_cfg);
    if (g_dlo_dir[0] == 0)
        return;
    wchar_t ini[MAX_PATH];
    swprintf(ini, MAX_PATH, L"%s\\rhd.ini", g_dlo_dir);
    FILE *f = _wfopen(ini, L"rb");
    if (!f)
        return;
    char buf[4096];
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = 0;
    if (!rhd_config_parse(buf, &g_cfg))
        rhd_log("config: malformed line ignored");
}

__declspec(dllexport) char *GetModID(void)
{
    return "gpbikes";
}

__declspec(dllexport) int GetModDataVersion(void)
{
    return 12;
}

__declspec(dllexport) int GetInterfaceVersion(void)
{
    return 9;
}

__declspec(dllexport) int Startup(char *_szSavePath)
{
    rhd_init(&g_rhd);
    rhd_mem_init(&g_mem);
    g_log_path[0] = 0;
    if (_szSavePath && _szSavePath[0])
        snprintf(g_log_path, sizeof g_log_path, "%s\\rhd.log", _szSavePath);
    load_config();
    rhd_log("startup: path_len=%d lower_delta=%.4f comp=%.4f thr=%.2f brake=%.2f",
            g_cfg.path_len, g_cfg.lower_delta, g_cfg.engage_compression_m,
            g_cfg.engage_throttle, g_cfg.release_front_brake);
    return 0; /* request 100 Hz telemetry */
}

__declspec(dllexport) void Shutdown(void)
{
    if (g_mem_lowered && g_actuation)
        rhd_mem_set(&g_mem, false, g_cfg.lower_delta);
    g_mem_lowered = false;
    rhd_log("shutdown");
}

__declspec(dllexport) void RunInit(void *_pData, int _iDataSize)
{
    (void)_pData;
    (void)_iDataSize;
    g_track = true;
    g_mem_lowered = false;
    rhd_reset_run(&g_rhd);
    g_actuation = g_cfg.path_len > 0 && rhd_mem_resolve(&g_mem, &g_cfg);
    rhd_log("run init: actuation=%s", g_actuation ? "on" : "off (HUD only)");
}

__declspec(dllexport) void RunDeinit(void)
{
    if (g_mem_lowered && g_actuation)
        rhd_mem_set(&g_mem, false, g_cfg.lower_delta);
    g_mem_lowered = false;
    g_track = false;
    rhd_reset_run(&g_rhd);
    rhd_log("run deinit");
}

__declspec(dllexport) void RunTelemetry(void *_pData, int _iDataSize,
                                       float _fTime, float _fPos)
{
    (void)_fTime;
    (void)_fPos;
    if (!g_track || !_pData || _iDataSize < (int)sizeof(SPluginsBikeData_t))
        return;

    const SPluginsBikeData_t *d = (const SPluginsBikeData_t *)_pData;
    rhd_input_t in = {0};
    in.on_track = g_track;
    in.button_down = (GetAsyncKeyState(VK_F9) & 0x8000) != 0;
    in.crashed = d->m_iCrashed != 0;
    in.throttle = d->m_fThrottle;
    in.front_brake = d->m_fFrontBrake;
    in.speed_mps = d->m_fSpeedometer;
    in.rear_susp_len_m = d->m_afSuspLength[1];

    rhd_config_t lc;
    lc.engage_compression_m = g_cfg.engage_compression_m;
    lc.engage_throttle = g_cfg.engage_throttle;
    lc.release_front_brake = g_cfg.release_front_brake;

    rhd_state_t before = g_rhd.state;
    bool want = rhd_tick(&g_rhd, &lc, &in);

    if (g_rhd.state != before) {
        static const char *names[] = { "OFF", "ARMED", "DOWN" };
        rhd_log("state %s -> %s (speed %.1f thr %.2f brake %.2f rear %.4f)",
                names[before], names[g_rhd.state], in.speed_mps, in.throttle,
                in.front_brake, in.rear_susp_len_m);
    }

    if (g_actuation) {
        if (want) {
            /* Rewrite every tick while down: the game may copy the setup value. */
            if (rhd_mem_set(&g_mem, true, g_cfg.lower_delta))
                g_mem_lowered = true;
        } else if (g_mem_lowered) {
            rhd_mem_set(&g_mem, false, g_cfg.lower_delta);
            g_mem_lowered = false;
        }
    }
}

__declspec(dllexport) int DrawInit(int *_piNumSprites, char **_pszSpriteName,
                                   int *_piNumFonts, char **_pszFontName)
{
    (void)_pszSpriteName;
    (void)_pszFontName;
    if (_piNumSprites)
        *_piNumSprites = 0;
    if (_piNumFonts)
        *_piNumFonts = 0;
    return 0;
}

__declspec(dllexport) void Draw(int _iState, int *_piNumQuads, void **_ppQuad,
                                int *_piNumString, void **_ppString)
{
    static SPluginQuad_t quads[2];
    int n = 0;
    if (g_track && _iState == 0)
        rhd_hud_build(g_rhd.state, g_actuation, quads, &n);
    if (_piNumQuads)
        *_piNumQuads = n;
    if (_ppQuad)
        *_ppQuad = quads;
    if (_piNumString)
        *_piNumString = 0;
    if (_ppString)
        *_ppString = 0;
}
```

Verify:

```bash
make build/rhd.dll && file build/rhd.dll
```

Expected: `build/rhd.dll` exists and `file` prints
`PE32+ executable (DLL) (console) x86-64, for MS Windows`.

Check exports:

```bash
x86_64-w64-mingw32-objdump -p build/rhd.dll | \
  grep -E '\b(GetModID|GetModDataVersion|GetInterfaceVersion|Startup|Shutdown|RunInit|RunDeinit|RunTelemetry|DrawInit|Draw)\b'
```

Expected: ten lines, each with one of those names in the export table.

Also re-run `make test` to confirm the portable suite is still green.

Commit:

```bash
git add src/plugin.c
git commit -q -m "feat(plugin): GP Bikes shell with HUD and telemetry-driven logic"
```

---

### Task 9 — Packaging: ini, README, dist target

Create `/home/hermes/rhd-gpb/packaging/rhd.ini`:

```ini
# GP Bikes ride-height device (rhd.dlo). Copy next to rhd.dlo in <GP Bikes>/plugins/.
#
# Value subtracted from the stored ride-height value while the device is latched.
# Default assumes the game stores the value in metres (30 mm drop).
lower_delta = 0.030
#
# Latch when the rear shock has compressed this far from the longest length seen
# this stint (metres of telemetry shock length) with at least this throttle.
engage_compression_m = 0.020
engage_throttle = 0.50
#
# Release automatically when the front brake reaches this (0..1).
release_front_brake = 0.10
#
# Cheat Engine pointer path: exe-relative offset first, then pointer offsets.
# The last value is the offset of the float itself. Examples:
#   pointer_path = 0x1A2B3C0                 (direct exe-relative address)
#   pointer_path = 0x1A2B3C0, 0x48, 0x10    (one pointer + final offset)
# Empty = HUD-only: nothing is written to the game.
pointer_path =
```

Create `/home/hermes/rhd-gpb/README.md` with these sections (short paragraphs, no
filler):

```markdown
# GP Bikes ride-height device (rhd.dlo)

A PiBoSo GP Bikes plugin that adds a MotoGP-style rear ride-height device:
F9 arms it, it latches when the rear squats under throttle, and it releases on
the front brake (or a crash / end of stint). A small square in the top-left
shows OFF (grey), ARMED (amber), DOWN (green); a red dot means actuation is not
configured and the plugin is HUD-only.

## Build and test

    make test        # portable C core (logic, ini, HUD, memory math)
    make dist        # dist/rhd.dlo + dist/rhd.ini (needs x86_64-w64-mingw32-gcc)

## Install

Copy `dist/rhd.dlo` and `dist/rhd.ini` into `<GP Bikes>/plugins/`, start the
game, and enter a test session. The plugin logs to `rhd.log` in the save path
the game passes to plugins (the per-profile folder; `run init: actuation=off
(HUD only)` is the expected first line).

## Enable the physical drop

By default nothing is written to the game. To make the device actually lower
the bike, calibrate the pointer path to the rear ride-height float stored by
GP Bikes (see below), put it in `rhd.ini`, and restart. The log must say
`run init: actuation=on`; the plugin re-checks readability and a sanity bound
before every write and falls back to HUD-only if either fails.

Calibration (one-time, per game build):

1. In the garage, set rear ride height to a known value.
2. Cheat Engine: attach to `gpbikes.exe`, scan for that value as Float.
3. Change ride height one step, scan again (Changed value), repeat until one
   address remains.
4. Right-click the address, "Pointer scan for this address". Keep a result
   that survives a game restart. A result like `"gpbikes.exe"+01A2B3C0 -> 48
   -> 10` becomes `pointer_path = 0x1A2B3C0, 0x48, 0x10`.
5. If the stored value is not in metres, set `lower_delta` in the same unit
   (it must be a float; an integer-index setup needs a code change).

## Limits

- The pointer path is tied to the GP Bikes build; a game update may need
  recalibration. A wrong path is rejected, not written.
- The game must read the setup float live; if it copies the value at session
  start the drop will not appear (the log still shows DOWN).
- Modifying the value online may be considered a cheat by some servers.
```

Verify:

```bash
make dist && ls -l dist
```

Expected: `dist/rhd.ini` and `dist/rhd.dlo`, the latter a non-empty file of the same
size as `build/rhd.dll`.

Commit:

```bash
git add packaging/rhd.ini README.md
git commit -q -m "docs: package ini, install notes and calibration guide"
```

---

### Task 10 — Manual in-game validation (needs Windows + GP Bikes)

This task cannot run on this VM; it is the acceptance test for the Windows layer.
Do not mark it done on a compile alone.

1. Copy `dist/rhd.dlo` and the unedited `dist/rhd.ini` into `<GP Bikes>/plugins/`,
   launch, enter a test session. Check the plugin's `rhd.log` contains
   `startup:` and `run init: actuation=off (HUD only)`.
2. HUD-only flow: top-left square is grey; tap F9 → amber; tap F9 again → grey.
   Arm (amber), open throttle from a standstill or hard out of a slow corner until
   the square turns green (DOWN); tap front brake → grey. Crash while green: next
   frame is grey. No crash, no freeze.
3. Calibrate the pointer path per README on the same bike and session. Put it in
   `plugins/rhd.ini`, restart, re-enter the track. Log must contain
   `run init: actuation=on`; if it says `off`, the path failed validation and no
   memory was touched.
4. Live check: repeat the arm → latch → brake cycle and confirm the bike's rear
   visibly sits lower while green and returns on release (watch the tail/geometry
   in third-person or replay). Also confirm `m_afSuspLength[1]` settles lower while
   DOWN, because the geometry change should show in suspension length.
5. Record the working `pointer_path` and `lower_delta` in the README (or a
   `packaging/rhd.ini.example` per bike if you keep more than one) and commit.

## Tests / validation

Automated, runnable in this workspace:

| Check | Command | Expected |
| --- | --- | --- |
| Portable suite | `make test` | every `build/test_*` prints `<n> checks, 0 failures`, exit 0 |
| Telemetry layout | included in suite (`test_gpb_api`) | `SPluginsBikeData_t` is 256 bytes |
| Windows build | `make build/rhd.dll` | `file` reports PE32+ x86-64 DLL |
| Exports | `objdump -p` grep from Task 8 | all ten callback names present |
| Package | `make dist` | `dist/rhd.dlo`, `dist/rhd.ini` present |

TDD rule for Tasks 1–6: test file first, run `make test` and see the specific
failure named in the task, add the minimal implementation, rerun to green, commit.
Each task ends with a commit; never bundle two tasks into one commit.

Manual, on the gaming PC: Task 10 steps 1–5. The plugin is not considered
"working" until step 4 shows the bike physically lower while DOWN; until then it
is a working state machine and HUD.

## Risks, tradeoffs, and open questions

- **Actuation is not an official API.** Writing the setup float is the only way to
  move the bike. The pointer path is build-specific and could break after a game
  update; `rhd_mem_resolve` validates readability, writability, and a `|value| <= 10`
  bound and otherwise disables writes, so a stale path degrades to HUD-only. A
  crash from a bad write is still possible if the path resolves to a plausible
  float that is not ride height; calibrate with a fresh save and test in a single
  session first.
- **What the float is.** GP Bikes may store the setup as metres, as a setting
  index, or as an int. The plugin assumes float. If calibration shows an integer,
  change `rhd_mem_set` to write an int (small, isolated change) and adjust the
  parser type; the Cheat Engine scan type tells you which.
- **Copied at session start.** If the physics copies the setup struct at RunInit,
  changing the setup field will not move the bike. The per-tick rewrite covers the
  case where the game re-copies from the setup struct each frame, but not a
  one-time copy into a separate physics struct. If that happens, recalibrate to
  the physics copy (scan for the value that actually changes the stance) or fall
  back to v2 with a hook.
- **Online use.** Server admins may treat a live setup value change as a cheat or
  as an unintended physics edge. The HUD-only mode is safe; document the question.
- **F9 choice.** F5–F8 are already taken by common GP Bikes plugins (ProjectGPB2
  menu F5, Pitbox HUD F6, Pitbox setup assistant F8). F9 is read via
  `GetAsyncKeyState` at 100 Hz, so it can conflict with another tool using F9;
  the key is a one-line change in `plugin.c` and can move to ini later.
- **Draw without assets.** `DrawInit` reports zero sprites and fonts and returns 0.
  If a future game build refuses to call `Draw` in that case, the fallback is one
  bundled 8x8 white sprite and quads textured with it.
- **No release angle/timing model.** v1 releases only on front brake, crash, or
  stint end. Rear-brake release, lean-angle rules, and automatic re-arm are
  deliberately out (YAGNI) and can be added as tests + logic branches later.
- **Open questions:** exact unit of the stored ride-height value in beta22b; whether
  the setup value is a stable pointer path across bike changes within a session
  (the plugin re-resolves on every `RunInit`, so a new stint re-captures the
  original); whether "lowered" should also be reflected in the HUD for HUD-only
  mode (currently yes, green shows the state even when nothing is written).