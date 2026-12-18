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
    CHECK(rhd_config_parse("pointer_path = 0x1234", &s));
    CHECK(s.path_len == 1);
    CHECK(rhd_config_parse("pointer_path =\n", &s) == true);
    CHECK(s.path_len == 0);
}

static void test_unknown_key_is_ignored(void)
{
    rhd_settings_t s;
    rhd_settings_default(&s);
    CHECK(rhd_config_parse("key_that_does_not_exist = 42\nfuture_mode = auto\n", &s));
    CHECK(s.lower_delta == 0.030f);
}

static void test_values_are_clamped(void)
{
    rhd_settings_t s;
    rhd_settings_default(&s);
    CHECK(rhd_config_parse("engage_throttle = 2.0\nlower_delta = 0\n", &s) == true);
    CHECK(s.engage_throttle == 1.0f);
    CHECK(s.lower_delta == 0.001f);
    CHECK(rhd_config_parse("engage_compression_m = 1\nrelease_front_brake = 0\n", &s));
    CHECK(s.engage_compression_m == 0.200f);
    CHECK(s.release_front_brake == 0.001f);
    CHECK(rhd_config_parse("lower_delta = 1\nengage_compression_m = -1\n"
                           "engage_throttle = -1\nrelease_front_brake = 2", &s));
    CHECK(s.lower_delta == 0.100f);
    CHECK(s.engage_compression_m == 0.001f);
    CHECK(s.engage_throttle == 0.0f);
    CHECK(s.release_front_brake == 1.0f);
}

static void test_malformed_line_keeps_good_ones(void)
{
    rhd_settings_t s;
    rhd_settings_default(&s);
    CHECK(rhd_config_parse("lower_delta = 0.02\nengage_throttle = nope\n", &s) == false);
    CHECK(s.lower_delta == 0.020f);
    CHECK(s.engage_throttle == 0.50f);
}

static void test_windows_lines_and_whitespace(void)
{
    rhd_settings_t s;
    rhd_settings_default(&s);
    CHECK(rhd_config_parse("  ; comment\r\n\t# more\r\n\r\n"
                           "  engage_throttle\t= 0.75 \r\n"
                           "pointer_path= 0x100000000 , 32\t", &s));
    CHECK(s.engage_throttle == 0.75f);
    CHECK(s.path_len == 2);
    CHECK(s.path[0] == 0x100000000ULL);
    CHECK(s.path[1] == 32);
}

static void test_invalid_lines_do_not_change_values(void)
{
    const char *invalid[] = {
        "missing separator", " = 2", "lower_delta = ", "lower_delta = NaN",
        "lower_delta = -inf", "lower_delta = 1e999", "lower_delta = 0.01mm"
    };
    rhd_settings_t s;
    rhd_settings_default(&s);
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        CHECK(!rhd_config_parse(invalid[i], &s));
        CHECK(s.lower_delta == 0.030f);
    }
    CHECK(!rhd_config_parse("engage_throttle =\nrelease_front_brake = 0.3", &s));
    CHECK(s.engage_throttle == 0.50f);
    CHECK(s.release_front_brake == 0.30f);
}

static void test_bad_path_is_rejected(void)
{
    const char *invalid[] = {
        "pointer_path = 0x10, zz\n", "pointer_path = 1,", "pointer_path = 1,,2",
        "pointer_path = 0x10, -1", "pointer_path = 0x10000000000000000",
        "pointer_path = 1,2,3,4,5,6,7,8,9,10,11,12,13"
    };
    rhd_settings_t s;
    rhd_settings_default(&s);
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        CHECK(rhd_config_parse("pointer_path = 1,2,3,4,5,6,7,8,9,10,11,12", &s));
        CHECK(s.path_len == RHD_MAX_PATH_ENTRIES);
        CHECK(!rhd_config_parse(invalid[i], &s));
        CHECK(s.path_len == 0);
    }
}

static void test_long_line_is_not_silently_truncated(void)
{
    char text[640];
    snprintf(text, sizeof text, "pointer_path = 42%550s, bad\nengage_throttle = 0.6", "");
    rhd_settings_t s;
    rhd_settings_default(&s);
    CHECK(!rhd_config_parse(text, &s));
    CHECK(s.path_len == 0);
    CHECK(s.engage_throttle == 0.60f);
}

int main(void)
{
    test_defaults();
    test_parses_values_and_path();
    test_empty_path_is_hud_only();
    test_unknown_key_is_ignored();
    test_values_are_clamped();
    test_malformed_line_keeps_good_ones();
    test_windows_lines_and_whitespace();
    test_invalid_lines_do_not_change_values();
    test_bad_path_is_rejected();
    test_long_line_is_not_silently_truncated();
    TEST_SUMMARY();
}
