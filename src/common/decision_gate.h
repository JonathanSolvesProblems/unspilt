#ifndef DECISION_GATE_H
#define DECISION_GATE_H

/* handd's gate: which of the decoder's decisions may move the hand.
 *
 * The decoder is the part that may crash, hang or talk nonsense, so nothing it sends is
 * trusted beyond this file. A decision is on time when it is newer than the last one and it
 * arrived within the deadline of its window's last sample becoming readable. Everything
 * else is treated as "no decision", which keeps the grip (grip_controller.c).
 *
 * Plain C with no QNX calls, so tests/test_gate.c runs it on the host. */
#include <stdint.h>

#include "unspilt.h"

/* If this many decisions in a row arrive in time but carry an older sample number than the
 * newest one seen, the stored number is the wrong one (one corrupt end_sample far in the
 * future, or the 32-bit counter wrapping). The gate then starts a new sequence. At 20
 * decisions a second that is 2 s, during which the hand holds. */
#define GATE_RESYNC 40

typedef struct {
    uint64_t deadline_ns;
    uint32_t last_end;
    int      have_end;
    int      stale_run;
} decision_gate_t;

typedef struct {
    int      cls;        /* the decision's grip, or -1 when its fields cannot be used */
    double   conf;       /* 0 to 1 */
    int      fresh;      /* newer than every decision before it */
    int      on_time;    /* fresh, and inside the deadline: the only kind that may move the hand */
    uint64_t age_ns;     /* now minus t_ready_ns; UINT64_MAX when t_ready_ns is missing or ahead of now */
} gate_result_t;

void gate_init(decision_gate_t *g, uint64_t deadline_ns);

/* A (re)started decoder said hello: its sample numbers start a new sequence. */
void gate_restart(decision_gate_t *g);

gate_result_t gate_check(decision_gate_t *g, const unspilt_decision_t *d, uint64_t now_ns);

#endif
