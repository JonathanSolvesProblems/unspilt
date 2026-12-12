/* decoder: reads /dev/emg, decides a grip every step, sends it to handd.
 *
 * This is the "AI" process, and the one allowed to fail. It sleeps in poll() until emgd
 * signals new frames, keeps the last window of samples, and on the 50 ms grid (aligned to
 * the stream, so a restarted decoder lands back on the same grid) computes the features,
 * runs the LDA, and MsgSend()s the decision to handd over the channel handd registered
 * with name_attach(). It never touches the hand directly, and the security policy gives
 * it no way to. When it has sent nothing for UNSPILT_ALIVE_MS (no samples: the stream is
 * paused, finished or stalled) it tells handd it is alive, so handd can tell a starved
 * decoder from a hung one.
 *
 * Faults, for the pre-registered fault runs. --faults plan.txt lists one fault per line,
 * keyed to the stream position where it fires (so a restarted decoder neither repeats
 * nor skips one):
 *   <end_sample> crash              segfault
 *   <end_sample> hang               spin forever (handd's watchdog must notice)
 *   <end_sample> garbage <n>        the next n decisions carry random classes at conf 1.0
 *   <end_sample> late <n> <ms>      the next n decisions are sent ms milliseconds late
 * Fired faults are appended to --fired before they act, and skipped on the next start.
 *
 *   decoder -m model.ulda [-e /dev/emg] [--faults plan.txt] [--fired file] [--seed n]
 */
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <sys/dispatch.h>
#include <sys/neutrino.h>

#include "emg_dcmd.h"
#include "emg_features.h"
#include "faults.h"
#include "lda.h"
#include "unspilt.h"

static uint64_t now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

static int connect_hand(void)
{
    for (int tries = 0; tries < 200; tries++) {
        int coid = name_open(UNSPILT_HAND_NAME, 0);
        if (coid != -1) {
            uint16_t hello = UNSPILT_MSG_HELLO;
            if (MsgSend(coid, &hello, sizeof hello, NULL, 0) == 0) {
                return coid;
            }
            name_close(coid);
        }
        usleep(50000);
    }
    return -1;
}

int main(int argc, char **argv)
{
    const char *model_path = NULL, *emg_path = "/dev/emg", *plan_path = NULL;
    const char *fired_path = "/data/unspilt/faults.fired";
    unsigned seed = 1;
    static struct option opts[] = {
        { "model", required_argument, 0, 'm' },
        { "emg", required_argument, 0, 'e' },
        { "faults", required_argument, 0, 'f' },
        { "fired", required_argument, 0, 'F' },
        { "seed", required_argument, 0, 's' },
        { 0, 0, 0, 0 }
    };
    int opt;
    while ((opt = getopt_long(argc, argv, "m:e:f:F:s:", opts, NULL)) != -1) {
        switch (opt) {
        case 'm': model_path = optarg; break;
        case 'e': emg_path = optarg; break;
        case 'f': plan_path = optarg; break;
        case 'F': fired_path = optarg; break;
        case 's': seed = (unsigned)strtoul(optarg, NULL, 10); break;
        default:
            fprintf(stderr, "usage: %s -m model.ulda [-e /dev/emg] [--faults plan] [--fired file]\n", argv[0]);
            return 2;
        }
    }
    if (!model_path) {
        fprintf(stderr, "decoder: -m model.ulda is required\n");
        return 2;
    }
    lda_model_t m;
    if (lda_load(model_path, &m) != 0) {
        fprintf(stderr, "decoder: cannot load %s\n", model_path);
        return 1;
    }
    fault_plan_t faults;
    if (faults_load(&faults, plan_path, fired_path) < 0) {
        fprintf(stderr, "decoder: cannot read fault plan %s\n", plan_path);
        return 1;
    }
    srand(seed ^ (unsigned)getpid());

    int fd = open(emg_path, O_RDONLY);
    if (fd < 0) {
        perror(emg_path);
        return 1;
    }
    emg_info_t info;
    if (devctl(fd, DCMD_EMG_INFO, &info, sizeof info, NULL) != EOK) {
        fprintf(stderr, "decoder: %s does not answer DCMD_EMG_INFO\n", emg_path);
        return 1;
    }
    if (info.n_ch != m.n_ch || info.fs != m.fs) {
        fprintf(stderr, "decoder: model wants %u ch at %u Hz, %s gives %u ch at %u Hz\n",
                m.n_ch, m.fs, emg_path, info.n_ch, info.fs);
        return 1;
    }
    int coid = connect_hand();
    if (coid == -1) {
        fprintf(stderr, "decoder: handd (%s) not found\n", UNSPILT_HAND_NAME);
        return 1;
    }
    fprintf(stderr, "decoder: model %s, %u classes, %u-sample window every %u samples, %d planned faults\n",
            model_path, m.n_cls, m.win, m.step, faults.count);

    const uint32_t ch = m.n_ch, win = m.win, step = m.step;
    double *hist = calloc((size_t)win * ch, sizeof *hist);   /* circular, by frame index */
    double *x = malloc((size_t)win * ch * sizeof *x);
    double feat[UNSPILT_MAX_CH * EMG_FEATS_PER_CH], work[UNSPILT_MAX_CLS];
    unspilt_frame_t frames[256];
    uint64_t contiguous = 0, last_index = UINT64_MAX;
    uint8_t pending_event = 0;
    const double vpl = info.volts_per_lsb;
    const uint64_t alive_ns = UNSPILT_ALIVE_MS * 1000000ull;
    uint64_t last_sent_ns = now_ns();

    for (;;) {
        if (now_ns() - last_sent_ns >= alive_ns) {
            uint16_t alive = UNSPILT_MSG_ALIVE;
            if (MsgSend(coid, &alive, sizeof alive, NULL, 0) == -1) {
                fprintf(stderr, "decoder: handd went away (%s); reconnecting\n", strerror(errno));
                name_close(coid);
                coid = connect_hand();
                if (coid == -1) {
                    return 1;
                }
            }
            last_sent_ns = now_ns();
        }
        struct pollfd p = { .fd = fd, .events = POLLIN };
        if (poll(&p, 1, UNSPILT_ALIVE_MS) < 0 && errno != EINTR) {
            perror("poll");
            return 1;
        }
        if (p.revents & (POLLERR | POLLHUP | POLLNVAL)) {
            /* /dev/emg went away: exit, so SLM starts a decoder that opens it afresh,
             * instead of one that only says it is alive. */
            fprintf(stderr, "decoder: /dev/emg went away; exiting\n");
            return 1;
        }
        for (;;) {
            ssize_t got = read(fd, frames, sizeof frames);
            if (got < 0 && errno != EINTR && errno != EAGAIN) {
                perror("decoder: read /dev/emg");
                return 1;
            }
            if (got <= 0) {
                break;
            }
            size_t n = (size_t)got / sizeof frames[0];
            for (size_t f = 0; f < n; f++) {
                const unspilt_frame_t *fr = &frames[f];
                const uint64_t idx = fr->index;
                contiguous = (last_index != UINT64_MAX && idx == last_index + 1) ? contiguous + 1 : 1;
                last_index = idx;
                double *row = hist + (idx % win) * ch;
                for (uint32_t c = 0; c < ch; c++) {
                    row[c] = fr->ch[c] * vpl;
                }
                if (fr->event) {
                    pending_event = fr->event;
                }
                if (contiguous < win || idx + 1 < win || (idx - (win - 1)) % step != 0) {
                    continue;
                }
                /* A window ends here: oldest .. newest. */
                for (uint32_t i = 0; i < win; i++) {
                    memcpy(x + (size_t)i * ch, hist + ((idx - (win - 1) + i) % win) * ch, ch * sizeof *x);
                }
                emg_features(x, (int)win, (int)ch, m.thr, feat);
                unspilt_decision_t d;
                memset(&d, 0, sizeof d);
                d.type = UNSPILT_MSG_DECISION;
                d.cls = lda_decide(&m, feat, &d.conf, work);
                d.end_sample = (uint32_t)idx;
                d.reset_grip = pending_event;
                d.t_ready_ns = fr->t_ready_ns;
                pending_event = 0;

                switch (faults_check(&faults, (uint32_t)idx)) {
                case FAULT_CRASH:
                    fprintf(stderr, "decoder: fault: crash at sample %u\n", (unsigned)idx);
                    *(volatile int *)0 = 1;
                    break;
                case FAULT_HANG:
                    fprintf(stderr, "decoder: fault: hang at sample %u\n", (unsigned)idx);
                    for (;;) {
                    }
                default:
                    break;
                }
                if (faults.garbage_left > 0) {
                    d.cls = (rand() % (GRIP_COUNT + 2)) - 1;   /* includes -1 and out of range */
                    d.conf = 1.0;
                }
                if (faults.late_left > 0) {
                    usleep((useconds_t)faults.late_ms * 1000);
                }
                d.t_sent_ns = now_ns();
                unspilt_decision_reply_t r;
                if (MsgSend(coid, &d, sizeof d, &r, sizeof r) == -1) {
                    fprintf(stderr, "decoder: handd went away (%s); reconnecting\n", strerror(errno));
                    name_close(coid);
                    coid = connect_hand();
                    if (coid == -1) {
                        return 1;
                    }
                }
                last_sent_ns = now_ns();
            }
        }
    }
}
