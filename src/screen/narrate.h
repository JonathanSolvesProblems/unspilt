/* The words on Unspilt's own screen: /dev/hand's status line parsed, and the sentences
 * that say what the hand is doing. Pure C, no QNX calls, so tests/test_screen.c checks it
 * on the host. The sentences follow the web view's narrator (web/view.js, say()). */
#ifndef NARRATE_H
#define NARRATE_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    int      valid;               /* 1 when the line parsed */
    char     grip[16];            /* "rest", "open", "power", ... */
    char     last_cls[16];        /* the decoder's last answer, "none" if it never answered */
    double   last_conf;
    uint32_t last_end_sample;
    uint64_t decisions, late, silences, decoder_kills, decoder_starts, cues;
    int      decoder_pid;
    int      holding_alone;
    int      calibrating;
    char     prompt[16];          /* while calibrating: "rest" (relax) or the grip to copy */
    int      recalibrate_suggested;
    uint64_t ms_since_decision;
} hand_status_t;

/* Parse one /dev/hand line. Returns 0 and fills *s, or -1 if the line is not a status. */
int hand_status_parse(const char *line, hand_status_t *s);

/* The grip as the screen names it: "rest" is drawn as the open hand. */
const char *screen_grip(const hand_status_t *s);

enum { CAUSE_NONE = 0, CAUSE_RESTARTED = 1, CAUSE_KILLED = 2, CAUSE_KILLED_RESTARTED = 3 };

typedef struct {
    int      have;                /* a status has been seen */
    hand_status_t prev;
    uint64_t quiet_since_ms;      /* 0 when the decoder is answering */
    uint64_t kills_at_quiet, starts_at_quiet;
    uint64_t back_at_ms;          /* when the decoder answered again (0: never) */
    int      back_cause;          /* CAUSE_* for the silence that just ended */
    int      back_same_grip;      /* the grip did not change across the silence */
    char     grip_before_quiet[16];
    uint64_t grip_since_ms;       /* when the current grip began (0: unknown) */
    char     grip_now[16];
    uint64_t cue_at_ms;           /* when the wearer's motor last buzzed */
    int      cue_holding;         /* that buzz was for a hold, not a recalibration */
    uint64_t starts_seen, kills_seen;
    uint64_t event_ms[16];        /* recent kills (kind 1) and restarts (kind 2), for the strip */
    int      event_kind[16];
    int      n_events;
} narrator_t;

void narrator_init(narrator_t *n);

/* Feed the latest status at time now_ms (any monotonic clock in ms). */
void narrator_update(narrator_t *n, const hand_status_t *s, uint64_t now_ms);

/* The main sentence under the grip name. */
void narrator_say(const narrator_t *n, const hand_status_t *s, uint64_t now_ms, char *out, size_t len);

/* The line under it: what the person was asked to make (replay: asked is a grip index, 255
 * for none, -1 when the source has no labels). */
void narrator_asked(const hand_status_t *s, int asked, char *out, size_t len);

/* The running tally at the foot of the screen. */
void narrator_tally(const hand_status_t *s, char *out, size_t len);

/* 1234567 -> "1,234,567" */
void format_count(uint64_t v, char *out, size_t len);

#endif
