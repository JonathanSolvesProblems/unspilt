#include "decision_gate.h"

#include <math.h>

void gate_init(decision_gate_t *g, uint64_t deadline_ns)
{
    g->deadline_ns = deadline_ns;
    gate_restart(g);
}

void gate_restart(decision_gate_t *g)
{
    g->last_end = 0;
    g->have_end = 0;
    g->stale_run = 0;
}

gate_result_t gate_check(decision_gate_t *g, const unspilt_decision_t *d, uint64_t now_ns)
{
    gate_result_t r;
    r.age_ns = (d->t_ready_ns && now_ns >= d->t_ready_ns) ? now_ns - d->t_ready_ns : UINT64_MAX;
    r.fresh = !g->have_end || d->end_sample > g->last_end;
    r.on_time = r.fresh && r.age_ns <= g->deadline_ns;

    /* A confidence that is not a number is no decision at all; one outside 0 to 1 is clipped,
     * so it cannot spoil the slow average /dev/hand reports. */
    if (isfinite(d->conf)) {
        r.cls = d->cls;
        r.conf = d->conf < 0 ? 0 : d->conf > 1 ? 1 : d->conf;
    } else {
        r.cls = -1;
        r.conf = 0;
    }

    if (r.fresh) {
        g->last_end = d->end_sample;
        g->have_end = 1;
        g->stale_run = 0;
    } else if (r.age_ns <= g->deadline_ns && ++g->stale_run >= GATE_RESYNC) {
        gate_restart(g);   /* the next decision starts a new sequence */
    }
    return r;
}
