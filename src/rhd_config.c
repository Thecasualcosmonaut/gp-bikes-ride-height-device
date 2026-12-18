#include "rhd_config.h"
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

void rhd_settings_default(rhd_settings_t *s)
{
    *s = (rhd_settings_t){
        .lower_delta = 0.030f,
        .engage_compression_m = 0.020f,
        .engage_throttle = 0.50f,
        .release_front_brake = 0.10f,
    };
}

static const char *skip_ws(const char *p, const char *end)
{
    while (p < end && isspace((unsigned char)*p))
        ++p;
    return p;
}

static bool parse_path(const char *p, const char *end, rhd_settings_t *s)
{
    /* Publish the length only after the entire path has been validated. */
    s->path_len = 0;
    if (p == end)
        return true;

    for (int i = 0; i < RHD_MAX_PATH_ENTRIES; ++i) {
        if (p == end || !isdigit((unsigned char)*p))
            return false;
        char *tail;
        errno = 0;
        unsigned long long offset = strtoull(p, &tail, 0);
        if (errno == ERANGE || tail == p)
            return false;
        s->path[i] = offset;
        p = skip_ws(tail, end);
        if (p == end) {
            s->path_len = i + 1;
            return true;
        }
        if (*p != ',')
            return false;
        p = skip_ws(p + 1, end);
    }
    return false;
}

static bool parse_float(const char *p, const char *end, float *out, float min, float max)
{
    if (p == end)
        return false;
    char *tail;
    errno = 0;
    float value = strtof(p, &tail);
    if (errno == ERANGE || !isfinite(value) || tail == p || skip_ws(tail, end) != end)
        return false;
    *out = fminf(max, fmaxf(min, value));
    return true;
}

static bool parse_line(const char *p, const char *end, rhd_settings_t *s)
{
    p = skip_ws(p, end);
    if (p == end || *p == '#' || *p == ';')
        return true;

    const char *eq = memchr(p, '=', end - p);
    if (!eq || eq == p)
        return false;
    const char *key_end = eq;
    while (key_end > p && isspace((unsigned char)key_end[-1]))
        --key_end;
    size_t len = key_end - p;
    const char *value = skip_ws(eq + 1, end);
    if (len == strlen("pointer_path") && memcmp(p, "pointer_path", len) == 0)
        return parse_path(value, end, s);

    const struct {
        const char *name;
        float *field;
        float min, max;
    } options[] = {
        {"lower_delta", &s->lower_delta, 0.001f, 0.100f},
        {"engage_compression_m", &s->engage_compression_m, 0.001f, 0.200f},
        {"engage_throttle", &s->engage_throttle, 0.0f, 1.0f},
        {"release_front_brake", &s->release_front_brake, 0.001f, 1.0f},
    };
    for (size_t i = 0; i < sizeof options / sizeof options[0]; ++i) {
        if (len == strlen(options[i].name) && memcmp(p, options[i].name, len) == 0)
            return parse_float(value, end, options[i].field, options[i].min, options[i].max);
    }
    return true; /* Ignore unknown settings. */
}

bool rhd_config_parse(const char *text, rhd_settings_t *s)
{
    bool ok = true;
    while (*text) {
        const char *end = text + strcspn(text, "\r\n");
        if (!parse_line(text, end, s))
            ok = false;
        text = end + strspn(end, "\r\n");
    }
    return ok;
}
