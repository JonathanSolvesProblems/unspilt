/* handd's gate (src/common/decision_gate.c): what a decision needs to be allowed to move the
 * hand, and that no single bad field from the decoder can wedge it. */
#include "decision_gate.h"

#include <math.h>
#include <stdio.h>

static int failures;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL %s (line %d)\n", what, __LINE__); failures++; } \
                            else printf("ok   %s\n", what); } while (0)

#define MS 1000000ull

static unspilt_decision_t dec(uint32_t end, uint64_t ready, int cls, double conf)
{
    unspilt_decision_t d = { .type = UNSPILT_MSG_DECISION, .cls = cls, .conf = conf,
                             .end_sample = end, .t_ready_ns = ready };
    return d;
}

int main(void)
{
    decision_gate_t g;
    gate_init(&g, 25 * MS);
    uint64_t t = 1000 * MS;

    unspilt_decision_t d = dec(299, t - 3 * MS, GRIP_POWER, 0.9);
    gate_result_t r = gate_check(&g, &d, t);
    CHECK(r.fresh && r.on_time && r.cls == GRIP_POWER && r.conf == 0.9 && r.age_ns == 3 * MS,
          "a new decision 3 ms after its last sample is on time");

    d = dec(399, t - 25 * MS, GRIP_POWER, 0.9);
    CHECK(gate_check(&g, &d, t).on_time, "exactly at the 25 ms deadline is on time");
    d = dec(499, t - 25 * MS - 1, GRIP_POWER, 0.9);
    r = gate_check(&g, &d, t);
    CHECK(r.fresh && !r.on_time, "one nanosecond past the deadline is late");

    d = dec(499, t - 1 * MS, GRIP_POWER, 0.9);
    r = gate_check(&g, &d, t);
    CHECK(!r.fresh && !r.on_time, "the same sample number again is refused");
    d = dec(450, t - 1 * MS, GRIP_POWER, 0.9);
    CHECK(!gate_check(&g, &d, t).on_time, "an older sample number is refused");

    d = dec(599, 0, GRIP_POWER, 0.9);
    r = gate_check(&g, &d, t);
    CHECK(!r.on_time && r.age_ns == UINT64_MAX, "no timestamp is late");
    d = dec(699, t + 5 * MS, GRIP_POWER, 0.9);
    r = gate_check(&g, &d, t);
    CHECK(!r.on_time && r.age_ns == UINT64_MAX, "a timestamp from the future is late");

    d = dec(799, t - 1 * MS, GRIP_POWER, NAN);
    r = gate_check(&g, &d, t);
    CHECK(r.cls == -1 && r.conf == 0, "a confidence that is not a number is no decision");
    d = dec(899, t - 1 * MS, GRIP_POWER, INFINITY);
    r = gate_check(&g, &d, t);
    CHECK(r.cls == -1 && r.conf == 0, "nor is an infinite one");
    d = dec(999, t - 1 * MS, GRIP_POWER, 7.5);
    CHECK(gate_check(&g, &d, t).conf == 1.0, "a confidence above 1 is clipped to 1");
    d = dec(1099, t - 1 * MS, GRIP_POWER, -2.0);
    CHECK(gate_check(&g, &d, t).conf == 0.0, "and one below 0 to 0");

    /* One corrupt sample number far in the future must not lock the hand for good. */
    d = dec(4000000000u, t - 1 * MS, GRIP_POWER, 0.9);
    CHECK(gate_check(&g, &d, t).on_time, "a huge sample number is accepted once (it is newer)");
    int refused = 0, on_time_at = -1;
    for (int i = 0; i < GATE_RESYNC + 1; i++) {
        t += 50 * MS;
        d = dec(1199 + 100 * (uint32_t)i, t - 1 * MS, GRIP_OPEN, 0.9);
        r = gate_check(&g, &d, t);
        if (r.on_time) {
            on_time_at = i;
            break;
        }
        refused++;
    }
    CHECK(refused == GATE_RESYNC && on_time_at == GATE_RESYNC,
          "after it, the real sequence is refused for GATE_RESYNC decisions, then accepted again");

    /* Late decisions do not count towards that: a slow decoder is not a new sequence. */
    gate_init(&g, 25 * MS);
    d = dec(5000, t - 1 * MS, GRIP_POWER, 0.9);
    gate_check(&g, &d, t);
    for (int i = 0; i < 3 * GATE_RESYNC; i++) {
        d = dec(100 + (uint32_t)i, t - 300 * MS, GRIP_OPEN, 0.9);
        gate_check(&g, &d, t);
    }
    d = dec(4000, t - 1 * MS, GRIP_OPEN, 0.9);
    CHECK(!gate_check(&g, &d, t).on_time, "old numbers that are also late never restart the sequence");

    /* A restarted decoder starts again from a low sample number. */
    gate_restart(&g);
    d = dec(299, t - 1 * MS, GRIP_POWER, 0.9);
    CHECK(gate_check(&g, &d, t).on_time, "after the decoder's hello, a low sample number is accepted");

    printf("%s: %d failure(s)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
