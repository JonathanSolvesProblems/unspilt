/* calibrate: fit the hand to its wearer, on the device, in about two minutes.
 *
 * The hand shows each grip; the wearer makes the same grip with their residual limb and
 * holds it. Between grips the hand opens and the wearer relaxes. The first moments after
 * each prompt are not used (people need a moment to react). Afterwards calibrate trains
 * the decoder on the device (lda_train.c, the same estimator as the laptop) and reports
 * a fit check: how often a model trained without the last repetition is right on it.
 *
 *   calibrate -o /data/unspilt/calib/today.unsp -m /data/unspilt/model.ulda
 *             [-r repetitions] [-t hold_ms] [-z rest_ms] [-R react_ms]
 *             [-g power,point,open]   (teach only these grips; default all six)
 */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <sys/dispatch.h>
#include <sys/neutrino.h>

#include "emg_dcmd.h"
#include "emg_features.h"
#include "lda.h"
#include "lda_train.h"
#include "unsp_stream.h"
#include "unspilt.h"

typedef struct {
    uint32_t samples;
    int label;        /* grip index taught, 0 rest */
    int show;         /* grip shown on the hand */
    int rep;
} segment_t;

/* The grips taught, in order. -g picks a subset (a forearm with few sensors separates a few
 * grips better than all six); the model maps each class to its grip, so the decoder needs
 * nothing else to know. */
static int TEACH[GRIP_COUNT] = { GRIP_POWER, GRIP_TRIPOD, GRIP_PINCH, GRIP_LATERAL, GRIP_POINT, GRIP_OPEN };
static int N_TEACH = 6;

/* "power,point,open" -> TEACH; returns 0, or -1 on an unknown, repeated or rest grip. */
static int parse_grips(char *list)
{
    int n = 0;
    for (char *tok = strtok(list, ","); tok; tok = strtok(NULL, ",")) {
        int g = -1;
        for (int i = GRIP_OPEN; i < GRIP_COUNT; i++) {
            if (strcmp(tok, unspilt_grip_names[i]) == 0) {
                g = i;
            }
        }
        for (int k = 0; k < n; k++) {
            if (TEACH[k] == g) {
                g = -1;
            }
        }
        if (g < 0 || n == GRIP_COUNT - 1) {
            fprintf(stderr, "calibrate: -g takes grip names from open, power, tripod, pinch, lateral, point, each once (not \"%s\")\n", tok);
            return -1;
        }
        TEACH[n++] = g;
    }
    if (n < 1) {
        return -1;
    }
    N_TEACH = n;
    return 0;
}

static int show(int coid, int grip)
{
    unspilt_show_t m = { .type = UNSPILT_MSG_SHOW, .grip = grip };
    if (coid < 0) {
        return 0;
    }
    const int rc = (int)MsgSend(coid, &m, sizeof m, NULL, 0);
    static int told;
    if (rc == -1 && errno == EPERM && !told) {
        /* handd shows prompts only when it was started with -C (start_live.sh does) */
        told = 1;
        fprintf(stderr, "calibrate: handd refused to show the prompts on the hand (it runs without -C); "
                        "recording anyway\n");
    }
    return rc;
}

static int save_model(const char *path, const lda_model_t *m)
{
    FILE *f = fopen(path, "wb");
    if (!f) {
        return -1;
    }
    uint32_t hdr[7] = { 1, m->n_ch, m->n_feat, m->n_cls, m->win, m->step, m->fs };
    fwrite("ULDA", 1, 4, f);
    fwrite(hdr, sizeof hdr, 1, f);
    fwrite(m->thr, sizeof(double), m->n_ch, f);
    fwrite(m->mean, sizeof(double), m->n_feat, f);
    fwrite(m->scale, sizeof(double), m->n_feat, f);
    fwrite(m->coef, sizeof(double), (size_t)m->n_cls * m->n_feat, f);
    fwrite(m->intercept, sizeof(double), m->n_cls, f);
    fwrite(m->grip_index, sizeof(int32_t), m->n_cls, f);
    return fclose(f);
}

/* Share of grip windows in the last repetition the model gets right, after training on
 * the others; *rest gets the same share for the relax windows (-1 if there were none). */
static double fit_check(const unsp_stream_t *s, const lda_train_cfg_t *cfg, int last_rep, double *rest)
{
    *rest = -1.0;
    unsp_stream_t tr = *s;
    tr.truth = malloc(s->n);
    memcpy(tr.truth, s->truth, s->n);
    for (uint32_t i = 0; i < s->n; i++) {
        if (s->rep[i] == last_rep) {
            tr.truth[i] = 255;
        }
    }
    lda_model_t m;
    if (lda_train_stream(&tr, cfg, &m, NULL) != 0) {
        free(tr.truth);
        return -1.0;
    }
    free(tr.truth);
    const uint32_t ch = s->n_ch, win = cfg->win;
    double *x = malloc((size_t)win * ch * sizeof *x);
    double feat[UNSPILT_MAX_CH * EMG_FEATS_PER_CH], work[UNSPILT_MAX_CLS];
    long right = 0, total = 0, rest_right = 0, rest_total = 0;
    for (uint32_t st = 0; st + win <= s->n; st += cfg->step) {
        const uint32_t en = st + win - 1;
        const uint8_t y = s->truth[en];
        if (s->rep[en] != last_rep || y == 255 || s->truth[st] != y) {
            continue;
        }
        for (uint32_t t = 0; t < win; t++) {
            for (uint32_t c = 0; c < ch; c++) {
                x[t * ch + c] = s->samples[(size_t)(st + t) * ch + c] * s->volts_per_lsb;
            }
        }
        emg_features(x, (int)win, (int)ch, m.thr, feat);
        double conf;
        const int ok = lda_decide(&m, feat, &conf, work) == y;
        if (y == 0) {
            rest_right += ok;
            rest_total++;
        } else {
            right += ok;
            total++;
        }
    }
    free(x);
    lda_free(&m);
    if (rest_total) {
        *rest = (double)rest_right / rest_total;
    }
    return total ? (double)right / total : -1.0;
}

int main(int argc, char **argv)
{
    const char *out_stream = "/data/unspilt/calib/latest.unsp";
    const char *out_model = "/data/unspilt/model.ulda";
    int reps = 2;
    long hold_ms = 3000, rest_ms = 2000, react_ms = 600;
    int opt;
    while ((opt = getopt(argc, argv, "o:m:r:t:z:R:g:")) != -1) {
        switch (opt) {
        case 'o': out_stream = optarg; break;
        case 'm': out_model = optarg; break;
        case 'r': reps = atoi(optarg); break;
        case 't': hold_ms = atol(optarg); break;
        case 'z': rest_ms = atol(optarg); break;
        case 'R': react_ms = atol(optarg); break;
        case 'g':
            if (parse_grips(optarg) != 0) {
                return 2;
            }
            break;
        default:
            fprintf(stderr, "usage: %s [-o calib.unsp] [-m model.ulda] [-r reps] [-t hold_ms] [-z rest_ms]"
                            " [-R react_ms] [-g power,point,open]\n", argv[0]);
            return 2;
        }
    }
    if (reps < 1 || reps * N_TEACH * 2 + 1 > 64) {
        fprintf(stderr, "calibrate: %d repetitions of %d grips is too long a session\n", reps, N_TEACH);
        return 2;
    }
    int fd = open("/dev/emg", O_RDONLY);
    emg_info_t info;
    if (fd < 0 || devctl(fd, DCMD_EMG_INFO, &info, sizeof info, NULL) != EOK) {
        fprintf(stderr, "calibrate: /dev/emg is not available\n");
        return 1;
    }
    int coid = name_open(UNSPILT_HAND_NAME, 0);   /* the hand shows the prompts if handd is up */
    if (coid < 0) {
        fprintf(stderr, "calibrate: no hand to show the prompts on (handd is not running); recording anyway, "
                        "so follow the printed prompts\n");
    }

    /* the schedule, in samples */
    const uint32_t fs = info.fs;
    segment_t seg[64];
    int ns = 0;
    for (int r = 1; r <= reps; r++) {
        for (int k = 0; k < N_TEACH; k++) {
            seg[ns++] = (segment_t){ (uint32_t)(rest_ms * fs / 1000), 0, GRIP_REST, r };
            seg[ns++] = (segment_t){ (uint32_t)(hold_ms * fs / 1000), TEACH[k], TEACH[k], r };
        }
    }
    seg[ns++] = (segment_t){ (uint32_t)(rest_ms * fs / 1000), 0, GRIP_REST, reps };
    uint32_t total = 0;
    for (int i = 0; i < ns; i++) {
        total += seg[i].samples;
    }
    const uint32_t react = (uint32_t)(react_ms * fs / 1000);

    unsp_stream_t s = { .n_ch = info.n_ch, .fs = fs, .n = total, .volts_per_lsb = info.volts_per_lsb };
    s.samples = calloc((size_t)total * s.n_ch, sizeof *s.samples);
    s.truth = malloc(total);
    s.event = calloc(total, 1);
    s.rep = malloc(total);

    printf("calibrate: %d grips x %d, about %u s. Follow the hand.\n", N_TEACH, reps, total / fs);
    uint32_t got = 0;
    int cur = -1;
    uint32_t seg_start = 0, seg_end = 0;
    unspilt_frame_t frames[256];
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    time_t last_data = ts.tv_sec;
    while (got < total) {
        struct pollfd p = { .fd = fd, .events = POLLIN };
        const int pr = poll(&p, 1, 500);
        ssize_t r = 0;
        if (pr > 0) {
            r = read(fd, frames, sizeof frames);
        }
        clock_gettime(CLOCK_MONOTONIC, &ts);
        if (r <= 0) {
            /* emgd gone or the ADC silent: stop rather than wait forever with the hand on a prompt */
            if (ts.tv_sec - last_data >= 5) {
                fprintf(stderr, "calibrate: no samples from /dev/emg for 5 s (emgd stopped, or the ADC is "
                                "not answering); nothing was trained\n");
                show(coid, -1);
                return 1;
            }
            if (r < 0 || pr < 0) {
                usleep(50000);
            }
            continue;
        }
        last_data = ts.tv_sec;
        for (size_t f = 0; f < (size_t)r / sizeof frames[0] && got < total; f++, got++) {
            while (got >= seg_end) {
                cur++;
                seg_start = seg_end;
                seg_end += seg[cur].samples;
                show(coid, seg[cur].show);
                if (seg[cur].label) {
                    printf("  %s, hold (%d of %d)\n", unspilt_grip_names[seg[cur].label], seg[cur].rep, reps);
                } else {
                    printf("  relax\n");
                }
                fflush(stdout);
            }
            memcpy(&s.samples[(size_t)got * s.n_ch], frames[f].ch, s.n_ch * sizeof(int16_t));
            s.truth[got] = (got - seg_start < react) ? 255 : (uint8_t)seg[cur].label;
            s.rep[got] = (uint8_t)seg[cur].rep;
        }
    }
    show(coid, -1);
    if (unsp_save(out_stream, &s) != 0) {
        fprintf(stderr, "calibrate: cannot write %s (%s)\n", out_stream, strerror(errno));
    }

    lda_train_cfg_t cfg = { .win = fs * 150 / 1000, .step = fs * 50 / 1000, .rest_seconds = 60.0 };
    if (reps >= 2) {
        double rest;
        const double fc = fit_check(&s, &cfg, reps, &rest);
        if (fc < 0) {
            printf("fit check: could not train on the first repetitions alone (a grip with no usable windows?)\n");
        } else {
            printf("fit check: %.0f%% of grip windows right on the repetition the model did not see", fc * 100.0);
            if (rest >= 0) {
                printf(", %.0f%% of relax windows", rest * 100.0);
            }
            printf("\n");
            if (fc < 0.6 || (rest >= 0 && rest < 0.6)) {
                printf("fit check: LOW. Check the electrodes, relax fully when told to, and calibrate again\n");
            }
        }
    }
    lda_model_t m;
    uint32_t used = 0;
    if (lda_train_stream(&s, &cfg, &m, &used) != 0 || save_model(out_model, &m) != 0) {
        fprintf(stderr, "calibrate: training failed; the old model stays in place\n");
        return 1;
    }
    printf("calibrate: model with %u grips from %u windows -> %s\n", m.n_cls, used, out_model);
    lda_free(&m);
    unsp_free(&s);
    return 0;
}
