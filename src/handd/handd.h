#ifndef HANDD_H
#define HANDD_H

#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>

#include "hand_output.h"

/* What /dev/hand reports. Written by the control thread under status_lock (a QNX mutex,
 * which has priority inheritance by default, so a low-priority reader holding it is
 * boosted rather than stalling the control loop). */
typedef struct {
    int      grip;
    int      last_cls;
    double   last_conf;
    uint32_t last_end_sample;
    uint64_t decisions;
    uint64_t late;            /* decisions that arrived after the deadline or out of order */
    uint64_t moves;
    uint64_t silences;        /* times the decoder went quiet for longer than the watchdog */
    uint64_t decoder_kills;   /* hung decoders handd killed so SLM would restart them */
    uint64_t decoder_hellos;  /* decoder (re)starts seen */
    int      decoder_pid;
    int      holding_alone;   /* 1 while the decoder is silent and the hand holds by itself */
    int      calibrating;     /* 1 while calibrate is showing prompts on the hand */
    int      prompt;          /* the prompt shown while calibrating (GRIP_REST: relax), else -1 */
    double   conf_ema;        /* slow average of decision confidence (fit drift) */
    uint64_t start_ns;
    uint64_t last_rx_ns;      /* last decision (or hello) */
    uint64_t last_alive_ns;   /* last message of any kind from the decoder */
    uint64_t max_age_ns;     /* oldest decision accepted on time, since start */
    uint64_t cues;            /* times the wearer's cue fired (cue.c) */
    unsigned output_errors;   /* servo writes the board did not acknowledge (retried every 50 ms) */
    const char *output;
} hand_status_t;

extern hand_status_t   g_status;
extern pthread_mutex_t g_status_lock;

/* The fit has drifted: after a minute of decisions (at 20 a second), the slow confidence
 * average is under one half. /dev/hand reports it and the cue buzzes for it. */
static inline int hand_recal_suggested(const hand_status_t *s)
{
    return s->decisions > 600 && s->conf_ema < 0.5;
}

/* One decision as handled, for the log. Single producer (control thread), single
 * consumer (logger thread). */
typedef struct {
    uint32_t end_sample;
    int32_t  cls;
    double   conf;
    int32_t  on_time, grip, changed;
    uint64_t age_ns;          /* receipt time minus the window's last sample being readable */
    uint64_t rx_ns;
    int32_t  kind;            /* 0 decision, 1 silence began, 2 decoder killed, 3 decoder hello,
                                 4 harness reset */
} hand_log_t;

#define LOG_RING 4096
extern hand_log_t        g_log[LOG_RING];
extern _Atomic uint32_t  g_log_head, g_log_tail;

void log_push(const hand_log_t *row);
void *logger_thread(void *path);
void *status_thread(void *arg);
void *cue_thread(void *gpio_pin);   /* arg: (intptr_t) GPIO number, or -1 to count only */

uint64_t now_ns(void);

#endif
