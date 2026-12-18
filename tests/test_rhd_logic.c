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

int main(void)
{
    test_starts_off();
    test_first_press_arms();
    test_held_button_does_not_toggle();
    test_second_press_disarms();
    test_press_ignored_off_track();
    test_crash_disarms_until_fresh_press();
    TEST_SUMMARY();
}
