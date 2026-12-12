/* /dev/hand: a read-only status resource manager in its own low-priority thread.
 * `cat /dev/hand` prints one JSON line; the web view and the test harness read it. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <sys/iofunc.h>   /* before dispatch.h, so the resmgr callbacks take iofunc_ocb_t * */
#include <sys/dispatch.h>
#include <sys/slog2.h>

#include "handd.h"
#include "unspilt.h"

static int format_status(char *buf, size_t len)
{
    hand_status_t s;
    pthread_mutex_lock(&g_status_lock);
    s = g_status;
    pthread_mutex_unlock(&g_status_lock);
    const uint64_t t = now_ns();
    return snprintf(buf, len,
        "{\"grip\":\"%s\",\"grip_index\":%d,\"last_cls\":\"%s\",\"last_conf\":%.3f,"
        "\"last_end_sample\":%u,\"decisions\":%llu,\"late\":%llu,\"moves\":%llu,"
        "\"silences\":%llu,\"decoder_kills\":%llu,\"decoder_starts\":%llu,\"decoder_pid\":%d,"
        "\"holding_alone\":%s,\"ms_since_decision\":%llu,"
        "\"calibrating\":%s,\"prompt\":\"%s\",\"confidence_avg\":%.3f,\"recalibrate_suggested\":%s,"
        "\"cues\":%llu,\"uptime_ms\":%llu,\"output_errors\":%u,\"output\":\"%s\"}\n",
        unspilt_grip_names[s.grip], s.grip,
        s.last_cls >= 0 && s.last_cls < GRIP_COUNT ? unspilt_grip_names[s.last_cls] : "none",
        s.last_conf, s.last_end_sample, (unsigned long long)s.decisions,
        (unsigned long long)s.late, (unsigned long long)s.moves, (unsigned long long)s.silences,
        (unsigned long long)s.decoder_kills, (unsigned long long)s.decoder_hellos, s.decoder_pid,
        s.holding_alone ? "true" : "false",
        (unsigned long long)((t - s.last_rx_ns) / 1000000ull),
        s.calibrating ? "true" : "false",
        s.calibrating && s.prompt >= 0 && s.prompt < GRIP_COUNT ? unspilt_grip_names[s.prompt] : "none",
        s.conf_ema,
        hand_recal_suggested(&s) ? "true" : "false", (unsigned long long)s.cues,
        (unsigned long long)((t - s.start_ns) / 1000000ull), s.output_errors, s.output);
}

static int io_read(resmgr_context_t *ctp, io_read_t *msg, iofunc_ocb_t *ocb)
{
    int status = iofunc_read_verify(ctp, msg, ocb, NULL);
    if (status != EOK) {
        return status;
    }
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) {
        return ENOSYS;
    }
    char buf[800];
    int len = format_status(buf, sizeof buf);
    if (len < 0) {
        return EIO;
    }
    if (len > (int)sizeof buf - 1) {
        len = (int)sizeof buf - 1;
    }
    /* One line per open: the first read returns it, the next returns end of file. */
    if (ocb->offset >= len) {
        _IO_SET_READ_NBYTES(ctp, 0);
        return _RESMGR_NPARTS(0);
    }
    size_t n = (size_t)(len - ocb->offset);
    if (n > msg->i.nbytes) {
        n = msg->i.nbytes;
    }
    MsgReply(ctp->rcvid, (long)n, buf + ocb->offset, n);
    ocb->offset += (off_t)n;
    return _RESMGR_NOREPLY;
}

void *status_thread(void *arg)
{
    (void)arg;
    dispatch_t *dpp = dispatch_create();
    static resmgr_connect_funcs_t cf;
    static resmgr_io_funcs_t iof;
    static iofunc_attr_t attr;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &cf, _RESMGR_IO_NFUNCS, &iof);
    iof.read = io_read;
    iofunc_attr_init(&attr, S_IFCHR | 0444, NULL, NULL);
    resmgr_attr_t ra;
    memset(&ra, 0, sizeof ra);
    ra.nparts_max = 1;
    ra.msg_max_size = 1024;
    if (resmgr_attach(dpp, &ra, "/dev/hand", _FTYPE_ANY, 0, &cf, &iof, &attr) == -1) {
        perror("handd: resmgr_attach /dev/hand");
        return NULL;
    }
    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    for (;;) {
        dispatch_context_t *c = dispatch_block(ctp);
        if (c) {
            ctp = c;
            dispatch_handler(ctp);
        }
    }
    return NULL;
}

/* The safety events also go to slog2, QNX's system log, so `slog2info -b unspilt_hand`
 * shows them next to the system's own messages. Without slogger2 they are skipped. */
static slog2_buffer_t slog_open(void)
{
    slog2_buffer_set_config_t cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.num_buffers = 1;
    cfg.buffer_set_name = "unspilt_hand";
    cfg.verbosity_level = SLOG2_INFO;
    cfg.buffer_config[0].buffer_name = "events";
    cfg.buffer_config[0].num_pages = 4;
    slog2_buffer_t b[1];
    return slog2_register(&cfg, b, SLOG2_QUIET) == 0 ? b[0] : NULL;
}

static void slog_event(slog2_buffer_t s, const hand_log_t *r)
{
    if (!s) {
        return;
    }
    const char *g = r->grip >= 0 && r->grip < GRIP_COUNT ? unspilt_grip_names[r->grip] : "?";
    switch (r->kind) {
    case 1: slog2f(s, 1, SLOG2_WARNING, "decoder silent: holding %s on its own", g); break;
    case 2: slog2f(s, 2, SLOG2_WARNING, "decoder hung: killed it so SLM restarts it; holding %s", g); break;
    case 3: slog2f(s, 3, SLOG2_INFO, "decoder connected; holding %s", g); break;
    default: break;   /* 4: the replay harness resetting the hand between attempts */
    }
}

/* Drains the control thread's log ring to CSV every 100 ms. */
void *logger_thread(void *arg)
{
    const char *path = arg;
    FILE *f = fopen(path, "w");
    if (!f) {
        perror(path);
        return NULL;
    }
    slog2_buffer_t slog = slog_open();
    fprintf(f, "end_sample,cls,conf,on_time,grip,changed,age_us,rx_ms,kind\n");
    fflush(f);
    for (;;) {
        uint32_t t = atomic_load_explicit(&g_log_tail, memory_order_relaxed);
        uint32_t h = atomic_load_explicit(&g_log_head, memory_order_acquire);
        if (t == h) {
            usleep(100000);
            continue;
        }
        while (t != h) {
            const hand_log_t *r = &g_log[t % LOG_RING];
            if (r->kind == 0) {
                fprintf(f, "%u,%d,%.12f,%d,%d,%d,%llu,%llu,0\n", r->end_sample, r->cls, r->conf,
                        r->on_time, r->grip, r->changed,
                        r->age_ns == UINT64_MAX ? 0ull : (unsigned long long)(r->age_ns / 1000ull),
                        (unsigned long long)(r->rx_ns / 1000000ull));
            } else {
                /* events go in the same file, marked so the scorer skips them */
                fprintf(f, "#event,%d,grip=%d,end_sample=%u,rx_ms=%llu\n", r->kind, r->grip,
                        r->end_sample, (unsigned long long)(r->rx_ns / 1000000ull));
                slog_event(slog, r);
            }
            t++;
        }
        atomic_store_explicit(&g_log_tail, t, memory_order_release);
        fflush(f);
    }
    return NULL;
}
