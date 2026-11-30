/* Pre-registered fault plan for the decoder (see decoder.c). Portable C, host-tested. */
#ifndef DECODER_FAULTS_H
#define DECODER_FAULTS_H

#include <stdint.h>

enum { FAULT_NONE = 0, FAULT_CRASH, FAULT_HANG, FAULT_GARBAGE, FAULT_LATE };

typedef struct {
    uint32_t end_sample;
    int      kind;
    int      n;        /* garbage/late: decisions affected */
    int      ms;       /* late: delay */
    int      fired;
} fault_t;

typedef struct {
    fault_t  f[256];
    int      count;
    const char *fired_path;
    /* active effects */
    int      garbage_left;
    int      late_left, late_ms;
} fault_plan_t;

/* Load plan and mark faults already listed in fired_path. Returns number of faults or -1. */
int  faults_load(fault_plan_t *p, const char *plan_path, const char *fired_path);
/* Called once per decision before sending. Returns the fault kind that fires now
 * (FAULT_CRASH / FAULT_HANG need the caller to act), records it as fired first, and
 * updates garbage/late counters. */
int  faults_check(fault_plan_t *p, uint32_t end_sample);

#endif
