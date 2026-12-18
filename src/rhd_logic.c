#include "rhd_logic.h"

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
    (void)cfg;
    /* A press during a crash or off track must not arm on return. */
    bool pressed = in->button_down && !r->prev_button;
    r->prev_button = in->button_down;

    if (!in->on_track || in->crashed) {
        enter(r, RHD_STATE_OFF);
        return false;
    }

    if (pressed && r->state == RHD_STATE_OFF)
        enter(r, RHD_STATE_ARMED);
    else if (pressed && r->state == RHD_STATE_ARMED)
        enter(r, RHD_STATE_OFF);

    return r->lowered;
}
