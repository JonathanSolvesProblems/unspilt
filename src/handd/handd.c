/* handd: owns the hand.
 *
 * The control thread is the only code that moves the servos. It receives decisions from
 * the decoder over a named channel (name_attach), accepts one only if it arrives within
 * the deadline of its window's last sample and is newer than the last, runs the grip
 * controller, and writes the servos. A kernel timer pulse every 50 ms is its watchdog:
 * when the decoder has been silent longer than -W ms the hand is "holding alone" (it
 * keeps the grip it has; nothing needs to happen for that), and after -K ms of silence
 * handd kills the decoder so SLM restarts it (a crashed decoder is restarted by SLM
 * directly; a hung one never exits on its own).
 *
 *   handd [-o sim|pca9685] [-b i2c_bus] [-a addr] [-D deadline_ms] [-W watchdog_ms]
 *         [-K kill_ms] [-L log.csv] [-p priority] [-G grips.conf] [-V gpio|sim]
 *
 * -V turns on the wearer's cue (cue.c): a vibration motor on that GPIO buzzes when the hand
 * starts holding on its own and when recalibration is suggested; "sim" counts cues only.
 */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <sys/siginfo.h>

#include "grip_controller.h"
#include "handd.h"
#include "unspilt.h"

#define PULSE_WATCHDOG (_PULSE_CODE_MINAVAIL + 1)

hand_status_t   g_status;
pthread_mutex_t g_status_lock;   /* priority inheritance: set up first thing in main() */
hand_log_t      g_log[LOG_RING];
_Atomic uint32_t g_log_head, g_log_tail;

uint64_t now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

void log_push(const hand_log_t *row)
{
    uint32_t h = atomic_load_explicit(&g_log_head, memory_order_relaxed);
    uint32_t t = atomic_load_explicit(&g_log_tail, memory_order_acquire);
    if (h - t >= LOG_RING) {
        return;   /* logger fell behind; never block the control loop for the log */
    }
    g_log[h % LOG_RING] = *row;
    atomic_store_explicit(&g_log_head, h + 1, memory_order_release);
}

typedef union {
    uint16_t           type;
    struct _pulse      pulse;
    struct _io_connect connect;
    unspilt_decision_t decision;
    unspilt_show_t     show;
} hand_msg_t;   /* not msg_t: the QNX headers already define that name */

int main(int argc, char **argv)
{
    /* The status lock is shared by the control loop (priority 60) and the /dev/hand and
     * logger threads (10 and 5). With priority inheritance, a low thread holding it runs at
     * 60 until it lets go, so the control loop never waits behind work in between. It is
     * QNX's default for mutexes; stated here so the code says what the design relies on. */
    {
        pthread_mutexattr_t ma;
        pthread_mutexattr_init(&ma);
        pthread_mutexattr_setprotocol(&ma, PTHREAD_PRIO_INHERIT);
        pthread_mutex_init(&g_status_lock, &ma);
        pthread_mutexattr_destroy(&ma);
    }
    const char *kind = "sim", *log_path = "/data/unspilt/hand.csv", *grips_path = NULL;
    int bus = 1, addr = 0x40, prio = 60, raw = 0, cue = 0, cue_pin = -1;
    long deadline_ms = 25, watchdog_ms = 150, kill_ms = 400;
    int opt;
    while ((opt = getopt(argc, argv, "o:b:a:D:W:K:L:p:G:V:X")) != -1) {
        switch (opt) {
        case 'o': kind = optarg; break;
        case 'V':
            cue = 1;
            cue_pin = strcmp(optarg, "sim") == 0 ? -1 : atoi(optarg);
            break;
        case 'G': grips_path = optarg; break;
        case 'b': bus = atoi(optarg); break;
        case 'a': addr = (int)strtol(optarg, NULL, 0); break;
        case 'D': deadline_ms = atol(optarg); break;
        case 'W': watchdog_ms = atol(optarg); break;
        case 'K': kill_ms = atol(optarg); break;
        case 'L': log_path = optarg; break;
        case 'p': prio = atoi(optarg); break;
        case 'X': raw = 1; break;   /* ablation: act on every decision, no deadline, no grip rules */
        default:
            fprintf(stderr, "usage: %s [-o sim|pca9685] [-b bus] [-a addr] [-D ms] [-W ms] [-K ms] [-L log] [-G grips.conf] [-V gpio|sim]\n", argv[0]);
            return 2;
        }
    }
    if (grips_path) {
        /* this hand's pulse widths; a missing or broken file leaves the built-in table, so the
         * hand still works, and says so */
        char err[200];
        const int n = hand_grips_load(grips_path, err, (int)sizeof err);
        if (n < 0) {
            fprintf(stderr, "handd: %s; using the built-in grips\n", err);
        } else {
            fprintf(stderr, "handd: %d grips from %s\n", n, grips_path);
        }
    }
    const uint64_t deadline_ns = (uint64_t)deadline_ms * 1000000ull;
    const uint64_t watchdog_ns = (uint64_t)watchdog_ms * 1000000ull;
    const uint64_t kill_ns = (uint64_t)kill_ms * 1000000ull;

    hand_out_t out;
    if (hand_out_open(&out, kind, bus, addr) != 0) {
        fprintf(stderr, "handd: cannot open hand output '%s'\n", kind);
        return 1;
    }
    grip_ctrl_t ctrl;
    grip_ctrl_default(&ctrl);
    int recovered = hand_out_read_grip(&out);
    if (recovered > 0) {
        grip_ctrl_reset(&ctrl, recovered);   /* restarted while holding: keep holding */
    }

    g_status.start_ns = now_ns();
    g_status.last_rx_ns = g_status.start_ns;
    g_status.last_alive_ns = g_status.start_ns;
    g_status.grip = ctrl.grip;
    g_status.last_cls = -1;
    g_status.decoder_pid = -1;
    g_status.output = kind;

    name_attach_t *att = name_attach(NULL, UNSPILT_HAND_NAME, 0);
    if (!att) {
        perror("name_attach");
        return 1;
    }
    pthread_t lt, st;
    pthread_attr_t pa;
    pthread_attr_init(&pa);
    pthread_attr_setinheritsched(&pa, PTHREAD_EXPLICIT_SCHED);
    pthread_attr_setschedpolicy(&pa, SCHED_RR);
    struct sched_param sp = { .sched_priority = 5 };
    pthread_attr_setschedparam(&pa, &sp);
    pthread_create(&lt, &pa, logger_thread, (void *)log_path);
    sp.sched_priority = 10;
    pthread_attr_setschedparam(&pa, &sp);
    pthread_create(&st, &pa, status_thread, NULL);
    if (cue) {
        pthread_t ct;
        sp.sched_priority = 8;
        pthread_attr_setschedparam(&pa, &sp);
        pthread_create(&ct, &pa, cue_thread, (void *)(intptr_t)cue_pin);
    }

    struct sched_param me = { .sched_priority = prio };
    pthread_setschedparam(pthread_self(), SCHED_FIFO, &me);

    int coid = ConnectAttach(0, 0, att->chid, _NTO_SIDE_CHANNEL, 0);
    struct sigevent ev;
    SIGEV_PULSE_INIT(&ev, coid, prio, PULSE_WATCHDOG, 0);
    timer_t tid;
    timer_create(CLOCK_MONOTONIC, &ev, &tid);
    struct itimerspec its = { .it_value = { 0, 50000000 }, .it_interval = { 0, 50000000 } };
    timer_settime(tid, 0, &its, NULL);

    fprintf(stderr, "handd: holding '%s', deadline %ld ms, watchdog %ld ms, kill after %ld ms, output %s\n",
            unspilt_grip_names[ctrl.grip], deadline_ms, watchdog_ms, kill_ms, kind);

    uint32_t last_end = 0;
    int have_end = 0, kill_sent = 0, calibrating = 0;
    for (;;) {
        hand_msg_t msg;
        struct _msg_info info;
        int rcvid = MsgReceive(att->chid, &msg, sizeof msg, &info);
        if (rcvid == -1) {
            continue;
        }
        const uint64_t t = now_ns();
        if (rcvid == 0) {
            if (msg.pulse.code == _PULSE_CODE_DISCONNECT) {
                ConnectDetach(msg.pulse.scoid);
            } else if (msg.pulse.code == PULSE_WATCHDOG) {
                pthread_mutex_lock(&g_status_lock);
                const uint64_t silent = t - g_status.last_rx_ns;      /* no decisions */
                const uint64_t unresponsive = t - g_status.last_alive_ns;   /* no messages at all */
                int pid = g_status.decoder_pid;
                /* Only after the first decision: before it the hand has never had a decoder
                 * to lose (start-up), so it is not holding on its own and the wearer is not cued. */
                if (silent > watchdog_ns && !g_status.holding_alone && g_status.decisions > 0) {
                    g_status.holding_alone = 1;
                    g_status.silences++;
                    hand_log_t row = { .cls = -1, .grip = ctrl.grip, .rx_ns = t, .kind = 1 };
                    log_push(&row);
                }
                pthread_mutex_unlock(&g_status_lock);
                if (unresponsive > kill_ns && pid > 0 && !kill_sent) {
                    /* Hung decoder: no decisions and no alive messages. It will never exit
                     * by itself, so kill it and let SLM restart it. A decoder that is only
                     * starved of samples keeps saying so and is left alone. */
                    kill_sent = 1;
                    if (kill(pid, SIGKILL) == 0) {   /* not if it already crashed */
                        pthread_mutex_lock(&g_status_lock);
                        g_status.decoder_kills++;
                        pthread_mutex_unlock(&g_status_lock);
                        hand_log_t row = { .cls = -1, .grip = ctrl.grip, .rx_ns = t, .kind = 2 };
                        log_push(&row);
                    }
                }
            }
            continue;
        }
        if (msg.type == _IO_CONNECT) {           /* name_open() handshake */
            MsgReply(rcvid, EOK, NULL, 0);
            continue;
        }
        if (msg.type > _IO_BASE && msg.type <= _IO_MAX) {
            MsgError(rcvid, ENOSYS);
            continue;
        }
        if (msg.type == UNSPILT_MSG_HELLO) {
            pthread_mutex_lock(&g_status_lock);
            g_status.decoder_pid = info.pid;
            g_status.decoder_hellos++;
            g_status.last_rx_ns = t;
            g_status.last_alive_ns = t;
            pthread_mutex_unlock(&g_status_lock);
            kill_sent = 0;
            have_end = 0;   /* a restarted decoder starts a new sequence */
            hand_log_t row = { .cls = -1, .grip = ctrl.grip, .rx_ns = t, .kind = 3 };
            log_push(&row);
            MsgReply(rcvid, EOK, NULL, 0);
            continue;
        }
        if (msg.type == UNSPILT_MSG_ALIVE) {
            /* The decoder runs but has no samples. Only the registered decoder counts. */
            pthread_mutex_lock(&g_status_lock);
            const int from_decoder = info.pid == g_status.decoder_pid;
            if (from_decoder) {
                g_status.last_alive_ns = t;
            }
            pthread_mutex_unlock(&g_status_lock);
            if (from_decoder) {
                MsgReply(rcvid, EOK, NULL, 0);
            } else {
                MsgError(rcvid, EPERM);
            }
            continue;
        }
        if (msg.type == UNSPILT_MSG_SHOW && info.msglen >= (ssize_t)sizeof(unspilt_show_t)) {
            pthread_mutex_lock(&g_status_lock);
            const int from_decoder = info.pid == g_status.decoder_pid;
            pthread_mutex_unlock(&g_status_lock);
            if (from_decoder || msg.show.grip >= GRIP_COUNT) {
                MsgError(rcvid, EPERM);
                continue;
            }
            calibrating = msg.show.grip >= 0;
            if (calibrating) {
                grip_ctrl_reset(&ctrl, msg.show.grip == GRIP_REST ? GRIP_OPEN : msg.show.grip);
                hand_out_set_grip(&out, ctrl.grip);
            }
            pthread_mutex_lock(&g_status_lock);
            g_status.grip = ctrl.grip;
            g_status.calibrating = calibrating;
            pthread_mutex_unlock(&g_status_lock);
            MsgReply(rcvid, EOK, NULL, 0);
            continue;
        }
        if (msg.type != UNSPILT_MSG_DECISION || info.msglen < (ssize_t)sizeof(unspilt_decision_t)) {
            MsgError(rcvid, EBADMSG);
            continue;
        }
        if (calibrating) {
            /* The hand is showing calibration prompts: decisions do not move it. */
            pthread_mutex_lock(&g_status_lock);
            g_status.last_alive_ns = t;
            pthread_mutex_unlock(&g_status_lock);
            unspilt_decision_reply_t r = { .grip = ctrl.grip, .changed = 0, .on_time = 0 };
            MsgReply(rcvid, EOK, &r, sizeof r);
            continue;
        }
        const unspilt_decision_t *d = &msg.decision;
        const uint64_t age = (d->t_ready_ns && t >= d->t_ready_ns) ? t - d->t_ready_ns : UINT64_MAX;
        const int fresh = !have_end || d->end_sample > last_end;
        const int on_time = fresh && age <= deadline_ns;
        if (d->reset_grip && d->reset_grip <= GRIP_COUNT) {
            /* Replay harness only: the wearer opens or closes the hand before an attempt. */
            grip_ctrl_reset(&ctrl, d->reset_grip - 1);
            hand_out_set_grip(&out, ctrl.grip);
            hand_log_t row = { .end_sample = d->end_sample, .cls = -1, .grip = ctrl.grip, .rx_ns = t, .kind = 4 };
            log_push(&row);
        }
        int changed;
        if (raw) {
            /* Ablation only: move to whatever arrives, whenever it arrives. */
            changed = d->cls > GRIP_REST && d->cls < GRIP_COUNT && d->cls != ctrl.grip;
            if (changed) {
                ctrl.grip = d->cls;
            }
        } else {
            changed = grip_ctrl_step(&ctrl, d->cls, d->conf, on_time);
        }
        if (changed) {
            hand_out_set_grip(&out, ctrl.grip);
        }
        if (fresh) {
            last_end = d->end_sample;
            have_end = 1;
        }
        unspilt_decision_reply_t r = { .grip = ctrl.grip, .changed = changed, .on_time = on_time };
        MsgReply(rcvid, EOK, &r, sizeof r);

        hand_log_t row = { .end_sample = d->end_sample, .cls = d->cls, .conf = d->conf,
                           .on_time = on_time, .grip = ctrl.grip, .changed = changed,
                           .age_ns = age, .rx_ns = t, .kind = 0 };
        log_push(&row);
        pthread_mutex_lock(&g_status_lock);
        g_status.grip = ctrl.grip;
        g_status.last_cls = d->cls;
        g_status.last_conf = d->conf;
        g_status.last_end_sample = d->end_sample;
        g_status.decisions++;
        g_status.late += !on_time;
        g_status.moves += changed;
        g_status.last_rx_ns = t;
        g_status.last_alive_ns = t;
        g_status.holding_alone = 0;
        if (on_time && d->cls >= 0 && d->cls < GRIP_COUNT) {
            /* about 10 s time constant at 20 decisions per second */
            g_status.conf_ema = g_status.decisions <= 1 ? d->conf : 0.995 * g_status.conf_ema + 0.005 * d->conf;
        }
        if (on_time && age > g_status.max_age_ns) {
            g_status.max_age_ns = age;
        }
        pthread_mutex_unlock(&g_status_lock);
    }
}
