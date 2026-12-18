#include "rhd_logic.h"
#include <math.h>

static void enter(rhd_t *r, rhd_state_t state)
{
    r->state = state;
    r->lowered = (state == RHD_STATE_DOWN);
}

void rhd_init(rhd_t *r)
{
    *r = (rhd_t){ .state = RHD_STATE_OFF };
}

void rhd_reset_run(rhd_t *r)
{
    rhd_init(r);
}

bool rhd_tick(rhd_t *r, const rhd_config_t *cfg, const rhd_input_t *in)
{
    /* A press during a crash or off track must not arm on return. */
    bool pressed = in->button_down && !r->prev_button;
    r->prev_button = in->button_down;

    if (!in->on_track || in->crashed) {
        enter(r, RHD_STATE_OFF);
        return false;
    }

    float length = in->rear_susp_len_m;
    bool valid_length = isfinite(length) && length > 0.0f;
    if (valid_length && (!r->have_rest || length > r->rest_len_m)) {
        r->rest_len_m = length;
        r->have_rest = true;
    }

    switch (r->state) {
    case RHD_STATE_OFF:
        if (pressed)
            enter(r, RHD_STATE_ARMED);
        break;
    case RHD_STATE_ARMED:
        if (pressed) {
            enter(r, RHD_STATE_OFF);
        } else if (valid_length &&
                   r->rest_len_m - length >= cfg->engage_compression_m &&
                   in->throttle >= cfg->engage_throttle &&
                   in->front_brake < cfg->release_front_brake) {
            enter(r, RHD_STATE_DOWN);
        }
        break;
    case RHD_STATE_DOWN:
        if (in->front_brake >= cfg->release_front_brake)
            enter(r, RHD_STATE_OFF);
        break;
    }

    return r->lowered;
}
