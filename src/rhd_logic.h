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
