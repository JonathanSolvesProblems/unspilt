#include "grip_controller.h"
#include "unspilt.h"

const char *const unspilt_grip_names[GRIP_COUNT] = {
    "rest", "open", "power", "tripod", "pinch", "lateral", "point"
};

void grip_ctrl_init(grip_ctrl_t *g, int k_close, int k_open, double theta_close,
                    double theta_open, int start_grip)
{
    g->k_close = k_close;
    g->k_open = k_open;
    g->theta_close = theta_close;
    g->theta_open = theta_open;
    grip_ctrl_reset(g, start_grip);
}

/* Chosen on the training repetitions only (host/tune.py, results/tuning.json): close after
 * 4 agreeing decisions at 0.6 or more, let go after 6 "open" decisions at 0.6 or more. */
void grip_ctrl_default(grip_ctrl_t *g)
{
    grip_ctrl_init(g, 4, 6, 0.6, 0.6, GRIP_OPEN);
}

void grip_ctrl_reset(grip_ctrl_t *g, int grip)
{
    g->grip = grip;
    g->pending = -1;
    g->count = 0;
}

int grip_ctrl_step(grip_ctrl_t *g, int cls, double conf, int on_time)
{
    if (cls < 0 || !on_time || cls == GRIP_REST || cls >= GRIP_COUNT) {
        g->pending = -1;
        g->count = 0;
        return 0;
    }
    int wanted_ok, need;
    if (g->grip == GRIP_OPEN) {
        wanted_ok = cls != GRIP_OPEN && conf >= g->theta_close;
        need = g->k_close;
    } else {
        wanted_ok = cls == GRIP_OPEN && conf >= g->theta_open;
        need = g->k_open;
    }
    if (!wanted_ok) {
        g->pending = -1;
        g->count = 0;
        return 0;
    }
    if (cls == g->pending) {
        g->count++;
    } else {
        g->pending = cls;
        g->count = 1;
    }
    if (g->count >= need) {
        g->grip = cls;
        g->pending = -1;
        g->count = 0;
        return 1;
    }
    return 0;
}
