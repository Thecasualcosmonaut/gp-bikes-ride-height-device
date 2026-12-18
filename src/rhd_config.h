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
/* Apply a NUL-terminated string to previously initialized settings.
   Malformed lines return false overall. Valid lines still apply, unknown
   keys are ignored, and an empty or invalid pointer_path clears path_len. */
bool rhd_config_parse(const char *text, rhd_settings_t *s);

#endif
