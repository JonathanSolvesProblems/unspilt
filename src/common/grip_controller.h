#ifndef GRIP_CONTROLLER_H
#define GRIP_CONTROLLER_H

/* The hand's decision rule (host/controller.py is the reference).
 *
 * From open, the wearer selects a grip by holding its muscle pattern: k_close agreeing
 * decisions at theta_close or above close the hand into it. Once closed, the only way out
 * is "open", k_open times in a row at theta_open or above. Rest, low confidence, a late
 * decision or no decision all keep the current grip. */
typedef struct {
    int    k_close, k_open;
    double theta_close, theta_open;
    int    grip, pending, count;
} grip_ctrl_t;

void grip_ctrl_init(grip_ctrl_t *g, int k_close, int k_open, double theta_close,
                    double theta_open, int start_grip);
void grip_ctrl_default(grip_ctrl_t *g);
void grip_ctrl_reset(grip_ctrl_t *g, int grip);

/* cls: grip index, or -1 when no decision arrived. Returns 1 if the hand moved. */
int  grip_ctrl_step(grip_ctrl_t *g, int cls, double conf, int on_time);

#endif
