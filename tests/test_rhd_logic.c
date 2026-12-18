#include "rhd_logic.h"
#include "tiny_test.h"
#include <math.h>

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
    for (int k = 0; k < 10; k++) {
        CHECK(!rhd_tick(&r, &c, &i));
        CHECK(r.state == RHD_STATE_ARMED);
    }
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
    CHECK(r.state == RHD_STATE_ARMED);
    i.button_down = true;
    CHECK(!rhd_tick(&r, &c, &i));
    CHECK(r.state == RHD_STATE_OFF);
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
    i.on_track = true;
    rhd_tick(&r, &c, &i);
    CHECK(r.state == RHD_STATE_OFF);
}

static void test_crash_disarms_until_fresh_press(void)
{
    rhd_t r;
    rhd_config_t c = cfg();
    rhd_input_t i = idle();
    rhd_init(&r);
    i.button_down = true;
    rhd_tick(&r, &c, &i);
    i.crashed = true;
    CHECK(!rhd_tick(&r, &c, &i));
    CHECK(r.state == RHD_STATE_OFF);
    i.crashed = false;
    rhd_tick(&r, &c, &i);
    CHECK(r.state == RHD_STATE_OFF);
    i.button_down = false;
    rhd_tick(&r, &c, &i);
    i.button_down = true;
    rhd_tick(&r, &c, &i);
    CHECK(r.state == RHD_STATE_ARMED);
}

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

static rhd_input_t latch(rhd_t *r, const rhd_config_t *c)
{
    rhd_input_t i = idle();
    rhd_init(r);
    arm(r, c);
    i.throttle = 0.80f;
    i.rear_susp_len_m = 0.069f;
    CHECK(rhd_tick(r, c, &i));
    return i;
}

static void test_front_brake_releases(void)
{
    rhd_t r;
    rhd_config_t c = cfg();
    rhd_input_t i = latch(&r, &c);
    i.front_brake = c.release_front_brake;
    CHECK(rhd_tick(&r, &c, &i) == false);
    CHECK(r.state == RHD_STATE_OFF);
}

static void test_small_front_brake_keeps_it_down(void)
{
    rhd_t r;
    rhd_config_t c = cfg();
    rhd_input_t i = latch(&r, &c);
    i.front_brake = 0.05f;
    CHECK(rhd_tick(&r, &c, &i) == true);
    CHECK(r.state == RHD_STATE_DOWN);
}

static void test_crash_releases(void)
{
    rhd_t r;
    rhd_config_t c = cfg();
    rhd_input_t i = latch(&r, &c);
    i.crashed = true;
    CHECK(rhd_tick(&r, &c, &i) == false);
    CHECK(r.state == RHD_STATE_OFF);
}

static void test_needs_fresh_press_after_release(void)
{
    rhd_t r;
    rhd_config_t c = cfg();
    rhd_input_t i = latch(&r, &c);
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
    latch(&r, &c);
    rhd_reset_run(&r);
    CHECK(!r.lowered);
    CHECK(r.state == RHD_STATE_OFF);
    CHECK(r.have_rest == false);
    rhd_input_t i = idle();
    i.rear_susp_len_m = 0.080f;
    rhd_tick(&r, &c, &i);
    CHECK(r.rest_len_m == 0.080f);
}

static void test_standing_start_and_rebound(void)
{
    rhd_t r;
    rhd_config_t c = cfg();
    rhd_input_t i = idle();
    rhd_init(&r);
    i.speed_mps = 0.0f;
    i.button_down = true;
    rhd_tick(&r, &c, &i);
    i.button_down = false;
    i.rear_susp_len_m = 0.080f;
    i.throttle = c.engage_throttle;
    CHECK(rhd_tick(&r, &c, &i));
    i.throttle = 0.0f;
    i.rear_susp_len_m = 0.100f;
    CHECK(rhd_tick(&r, &c, &i));
    CHECK(r.state == RHD_STATE_DOWN);
    i.on_track = false;
    CHECK(!rhd_tick(&r, &c, &i));
    CHECK(r.state == RHD_STATE_OFF);
}

static void test_invalid_lengths_cannot_trigger_squat(void)
{
    rhd_t r;
    rhd_config_t c = cfg();
    rhd_input_t i = idle();
    rhd_init(&r);
    arm(&r, &c);
    i.throttle = 1.0f;
    const float invalid[] = { 0.0f, -0.01f, NAN, INFINITY };
    for (size_t k = 0; k < sizeof invalid / sizeof invalid[0]; k++) {
        i.rear_susp_len_m = invalid[k];
        CHECK(!rhd_tick(&r, &c, &i));
        CHECK(r.state == RHD_STATE_ARMED);
        CHECK(r.rest_len_m == 0.100f);
    }
}

static void test_braking_blocks_latch(void)
{
    rhd_t r;
    rhd_config_t c = cfg();
    rhd_input_t i = idle();
    rhd_init(&r);
    arm(&r, &c);
    i.throttle = 0.80f;
    i.rear_susp_len_m = 0.069f;
    i.front_brake = c.release_front_brake;
    CHECK(!rhd_tick(&r, &c, &i));
    CHECK(r.state == RHD_STATE_ARMED);
    i.front_brake = 0.0f;
    CHECK(rhd_tick(&r, &c, &i));
}

int main(void)
{
    test_starts_off();
    test_first_press_arms();
    test_held_button_does_not_toggle();
    test_second_press_disarms();
    test_press_ignored_off_track();
    test_crash_disarms_until_fresh_press();
    test_latches_with_squat_and_throttle();
    test_does_not_latch_on_low_throttle();
    test_does_not_latch_without_squat();
    test_rest_length_follows_new_maximum();
    test_front_brake_releases();
    test_small_front_brake_keeps_it_down();
    test_crash_releases();
    test_needs_fresh_press_after_release();
    test_reset_clears_rest_and_state();
    test_standing_start_and_rebound();
    test_invalid_lengths_cannot_trigger_squat();
    test_braking_blocks_latch();
    TEST_SUMMARY();
}
