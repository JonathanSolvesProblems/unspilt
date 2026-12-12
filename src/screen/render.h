/* Drawing Unspilt's own screen into a 32-bit pixel buffer. Pure C (no QNX calls), so the
 * same code draws the Pi's HDMI display (unspilt_screen.c, through QNX Screen) and the host
 * preview (src/tools/screen_preview.c) that renders the same frames to an image file. */
#ifndef RENDER_H
#define RENDER_H

#include <stdint.h>

#include "narrate.h"

#define SCR_W 1920
#define SCR_H 1080
#define SCR_MAX_CH 16
#define SCR_HIST 256              /* decisions kept for the strip (6 s at 20 per second is 120) */
#define SCR_EFFORT 256
#define SCR_QUIET 16
#define SCR_WINDOW_MS 6000

typedef struct {
    uint64_t t;
    float    conf;
    int8_t   held;                /* the hand's grip after this decision is not open */
    char     grip[12];
} scr_decision_t;

/* Everything the screen shows, gathered by the caller. Times are ms on one clock. */
typedef struct {
    uint64_t now;
    int      running;             /* /dev/hand answered */
    hand_status_t status;
    narrator_t narr;
    int      asked;               /* replay label (grip index, 255 none), -1 without labels */
    char     source[256];         /* the line under the wordmark */
    int      n_ch;
    float    level[SCR_MAX_CH];   /* 0..1, each muscle against the others */
    scr_decision_t dec[SCR_HIST];
    int      n_dec;
    uint64_t eff_t[SCR_EFFORT];
    float    eff[SCR_EFFORT];
    int      n_eff;
    uint64_t quiet_from[SCR_QUIET], quiet_to[SCR_QUIET];   /* finished silences */
    int      n_quiet;
} scr_model_t;

typedef struct scr scr_t;

/* Load the fonts and paintings from dir (fonts/, art/). Returns NULL with a message on stderr. */
scr_t *scr_open(const char *dir);

/* Draw the frame into px (stride in pixels, 0xAARRGGBB words). */
void scr_draw(scr_t *s, const scr_model_t *m, uint32_t *px, int stride);

void scr_close(scr_t *s);

/* Helpers for the callers' histories. */
void scr_push_decision(scr_model_t *m, uint64_t t, float conf, int held, const char *grip);
void scr_push_effort(scr_model_t *m, uint64_t t, float effort);
void scr_push_quiet(scr_model_t *m, uint64_t from, uint64_t to);

#endif
