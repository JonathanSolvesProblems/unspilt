/* emgd: the EMG resource manager. Serves /dev/emg.
 *
 * A 1 ms kernel timer pulse drives acquisition: on each tick emgd works out, from
 * CLOCK_MONOTONIC, how many frames are due at the source's sample rate, takes them from
 * the source (replay stream or MCP3208), stamps each with the time it became readable,
 * and puts them in a ring. Clients read whole unspilt_frame_t records; each open has its
 * own position, starting at the newest frame. poll()/select() work: when new frames
 * arrive, emgd triggers the notification lists (io_notify), so the decoder sleeps until
 * there is data instead of polling.
 *
 * Everything runs in one dispatch loop (timer pulses, opens, reads, devctls, notify),
 * so the sample path takes no locks.
 *
 *   emgd -s stream.unsp [-l] [-P]        replay a stream (-l loop, -P start paused)
 *   emgd -a [-A 3208|3008] [-E] [-b bus] [-d dev] [-c ch] [-r rate]   live ADC on SPI
 */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

struct emg_ocb;
struct emg_attr;
#define IOFUNC_OCB_T  struct emg_ocb
#define IOFUNC_ATTR_T struct emg_attr

/* iofunc.h first: it sets RESMGR_OCB_T and RESMGR_HANDLE_T from the two types above, so
 * the resmgr callbacks below take struct emg_ocb * directly. */
#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <sys/siginfo.h>

#include "emg_dcmd.h"
#include "emg_source.h"
#include "unspilt.h"

#define RING 8192u   /* frames: 4 s at 2 kHz */

struct emg_attr {
    iofunc_attr_t   hdr;
    iofunc_notify_t notify[3];
};

struct emg_ocb {
    iofunc_ocb_t hdr;
    uint64_t     next;       /* next frame index this client reads */
    uint64_t     overruns;   /* frames this client missed by falling a full ring behind */
};

static struct emg_attr g_attr;
static emg_source_t    g_src;
static unspilt_frame_t g_ring[RING];
static uint64_t        g_produced;       /* frames written to the ring */
static uint64_t        g_t_start_ns;     /* time frame 0 was due */
static uint64_t        g_last_tick_ns;
static uint64_t        g_late_ticks;
static uint64_t        g_read_errors;    /* ADC transfers that failed (live source) */
static uint32_t        g_running;        /* 0 paused, 1 streaming, 2 finished */

static uint64_t now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

static void start_streaming(void)
{
    /* Continue from where we are: frame g_produced is due now. */
    g_t_start_ns = now_ns() - g_produced * 1000000000ull / g_src.fs;
    g_running = 1;
}

/* ---------- OCB with a per-client read position ---------- */

static IOFUNC_OCB_T *ocb_calloc(resmgr_context_t *ctp, IOFUNC_ATTR_T *attr)
{
    (void)ctp; (void)attr;
    struct emg_ocb *o = calloc(1, sizeof *o);
    if (o) {
        o->next = g_produced;
    }
    return o;
}

static void ocb_free(IOFUNC_OCB_T *ocb)
{
    free(ocb);
}

static iofunc_funcs_t g_ocb_funcs = {
    .nfuncs = _IOFUNC_NFUNCS, .ocb_calloc = ocb_calloc, .ocb_free = ocb_free,
};
static iofunc_mount_t g_mount = { .funcs = &g_ocb_funcs };

/* ---------- I/O handlers ---------- */

static int io_read(resmgr_context_t *ctp, io_read_t *msg, struct emg_ocb *ocb)
{
    int status = iofunc_read_verify(ctp, msg, &ocb->hdr, NULL);
    if (status != EOK) {
        return status;
    }
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) {
        return ENOSYS;
    }
    if (g_produced > RING && ocb->next < g_produced - RING) {
        ocb->overruns += g_produced - RING - ocb->next;
        ocb->next = g_produced - RING;
    }
    uint64_t want = msg->i.nbytes / sizeof(unspilt_frame_t);
    uint64_t avail = g_produced - ocb->next;
    if (want > avail) {
        want = avail;
    }
    size_t i0 = (size_t)(ocb->next % RING);
    size_t n1 = want < RING - i0 ? (size_t)want : RING - i0;
    size_t n2 = (size_t)want - n1;
    iov_t iov[2];
    SETIOV(&iov[0], &g_ring[i0], n1 * sizeof(unspilt_frame_t));
    SETIOV(&iov[1], &g_ring[0], n2 * sizeof(unspilt_frame_t));
    ocb->next += want;
    size_t nbytes = (size_t)want * sizeof(unspilt_frame_t);
    _IO_SET_READ_NBYTES(ctp, nbytes);
    MsgReplyv(ctp->rcvid, (long)nbytes, iov, n2 ? 2 : 1);
    return _RESMGR_NOREPLY;
}

static int io_notify(resmgr_context_t *ctp, io_notify_t *msg, struct emg_ocb *ocb)
{
    int trig = g_produced > ocb->next ? _NOTIFY_COND_INPUT : 0;
    return iofunc_notify(ctp, msg, ocb->hdr.attr->notify, trig, NULL, NULL);
}

static int io_close_ocb(resmgr_context_t *ctp, void *reserved, struct emg_ocb *ocb)
{
    iofunc_notify_remove(ctp, ocb->hdr.attr->notify);
    return iofunc_close_ocb_default(ctp, reserved, &ocb->hdr);
}

static int io_devctl(resmgr_context_t *ctp, io_devctl_t *msg, struct emg_ocb *ocb)
{
    int status = iofunc_devctl_default(ctp, msg, &ocb->hdr);
    if (status != _RESMGR_DEFAULT) {
        return status;
    }
    void *data = _DEVCTL_DATA(msg->i);
    size_t out_len = 0;
    switch (msg->i.dcmd) {
    case DCMD_EMG_INFO: {
        emg_info_t *info = data;
        memset(info, 0, sizeof *info);
        info->n_ch = g_src.n_ch;
        info->fs = g_src.fs;
        info->volts_per_lsb = g_src.volts_per_lsb;
        info->source = g_src.kind;
        info->running = g_running;
        info->frames_total = g_produced;
        info->stream_len = g_src.length;
        info->late_ticks = g_late_ticks;
        out_len = sizeof *info;
        break;
    }
    case DCMD_EMG_START:
    case DCMD_EMG_PAUSE:
        if (!(ocb->hdr.ioflag & _IO_FLAG_WR)) {
            return EPERM;   /* only a client that opened /dev/emg for writing may steer it */
        }
        if (msg->i.dcmd == DCMD_EMG_START && g_running == 0) {
            start_streaming();
        } else if (msg->i.dcmd == DCMD_EMG_PAUSE && g_running == 1) {
            g_running = 0;
        }
        break;
    default:
        return ENOTTY;
    }
    memset(&msg->o, 0, sizeof msg->o);
    msg->o.nbytes = (uint32_t)out_len;
    return _RESMGR_PTR(ctp, &msg->o, sizeof msg->o + out_len);
}

/* ---------- acquisition: one kernel timer pulse per millisecond ---------- */

static int on_tick(message_context_t *ctp, int code, unsigned flags, void *handle)
{
    (void)ctp; (void)code; (void)flags; (void)handle;
    const uint64_t t = now_ns();
    if (g_last_tick_ns && t - g_last_tick_ns > 2000000ull) {
        g_late_ticks++;
    }
    g_last_tick_ns = t;
    if (g_running != 1) {
        return 0;
    }
    const uint64_t due = (t - g_t_start_ns) * g_src.fs / 1000000000ull + 1;
    uint64_t made = 0;
    while (g_produced < due) {
        unspilt_frame_t *f = &g_ring[g_produced % RING];
        if (g_src.read_frame(&g_src, g_produced, f) != 0) {
            if (g_src.kind == EMG_SOURCE_MCP3208) {
                /* The ADC did not answer this once. Carry on from now instead of ending the
                 * session: the next tick tries again, and while it keeps failing the decoder
                 * gets no samples, says so to handd, and the hand holds. */
                if (g_read_errors++ % 1000 == 0) {
                    fprintf(stderr, "emgd: the ADC did not answer (%llu times so far); trying again\n",
                            (unsigned long long)g_read_errors);
                }
                g_t_start_ns = t - g_produced * 1000000000ull / g_src.fs;
            } else {
                g_running = 2;   /* replay finished */
            }
            break;
        }
        f->t_ready_ns = t;
        g_produced++;
        made++;
    }
    if (made) {
        iofunc_notify_trigger(g_attr.notify, 1, IOFUNC_NOTIFY_INPUT);
    }
    return 0;
}

static void usage(const char *p)
{
    fprintf(stderr,
            "usage: %s -s stream.unsp [-l] [-P]\n"
            "       %s -a [-A 3208|3008] [-E] [-b spi_bus] [-d spi_dev] [-c channels] [-r rate_hz]\n"
            "  -E  the sensors output an envelope (Muscle Sensor V3 type): keep the level\n", p, p);
    exit(2);
}

int main(int argc, char **argv)
{
    const char *stream = NULL;
    int live = 0, loop = 0, paused = 0, bus = 0, dev = 0, prio = 50;
    uint32_t n_ch = 8, rate = 1000;
    int opt;
    while ((opt = getopt(argc, argv, "s:laPA:Eb:d:c:r:p:")) != -1) {
        switch (opt) {
        case 'E': setenv("UNSPILT_EMG_ENVELOPE", "1", 1); break;
        case 'A':  /* which ADC: 3208 (12-bit, default) or 3008 (10-bit, same pins) */
            if (strcmp(optarg, "3008") == 0) {
                setenv("UNSPILT_MCP3008", "1", 1);
            } else if (strcmp(optarg, "3208") == 0) {
                unsetenv("UNSPILT_MCP3008");
            } else {
                usage(argv[0]);
            }
            break;
        case 's': stream = optarg; break;
        case 'l': loop = 1; break;
        case 'a': live = 1; break;
        case 'P': paused = 1; break;
        case 'b': bus = atoi(optarg); break;
        case 'd': dev = atoi(optarg); break;
        case 'c': n_ch = (uint32_t)atoi(optarg); break;
        case 'r': rate = (uint32_t)atoi(optarg); break;
        case 'p': prio = atoi(optarg); break;
        default: usage(argv[0]);
        }
    }
    if (live == (stream != NULL)) {
        usage(argv[0]);
    }
    if (stream ? emg_source_replay_open(&g_src, stream, loop) != 0
               : emg_source_mcp3208_open(&g_src, bus, dev, n_ch, rate, 3.3) != 0) {
        fprintf(stderr, "emgd: cannot open the %s source\n",
                stream ? stream : getenv("UNSPILT_MCP3008") ? "MCP3008" : "MCP3208");
        return 1;
    }

    dispatch_t *dpp = dispatch_create();
    if (!dpp) {
        perror("dispatch_create");
        return 1;
    }
    static resmgr_connect_funcs_t connect_funcs;
    static resmgr_io_funcs_t io_funcs;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_funcs, _RESMGR_IO_NFUNCS, &io_funcs);
    io_funcs.read = io_read;
    io_funcs.notify = io_notify;
    io_funcs.close_ocb = io_close_ocb;
    io_funcs.devctl = io_devctl;

    iofunc_attr_init(&g_attr.hdr, S_IFCHR | 0644, NULL, NULL);
    IOFUNC_NOTIFY_INIT(g_attr.notify);
    g_attr.hdr.mount = &g_mount;

    resmgr_attr_t rattr;
    memset(&rattr, 0, sizeof rattr);
    rattr.nparts_max = 2;
    rattr.msg_max_size = 2048;
    if (resmgr_attach(dpp, &rattr, "/dev/emg", _FTYPE_ANY, 0, &connect_funcs, &io_funcs, &g_attr) == -1) {
        perror("resmgr_attach /dev/emg");
        return 1;
    }

    int code = pulse_attach(dpp, MSG_FLAG_ALLOC_PULSE, 0, on_tick, NULL);
    int coid = message_connect(dpp, MSG_FLAG_SIDE_CHANNEL);
    if (code < 0 || coid < 0) {
        perror("pulse_attach/message_connect");
        return 1;
    }
    struct sigevent ev;
    SIGEV_PULSE_INIT(&ev, coid, prio, code, 0);
    timer_t tid;
    if (timer_create(CLOCK_MONOTONIC, &ev, &tid) == -1) {
        perror("timer_create");
        return 1;
    }
    struct itimerspec its = { .it_value = { 0, 1000000 }, .it_interval = { 0, 1000000 } };
    timer_settime(tid, 0, &its, NULL);

    if (!paused) {
        start_streaming();
    }
    fprintf(stderr, "emgd: /dev/emg ready, %u channels at %u Hz from %s%s\n", g_src.n_ch, g_src.fs,
            stream ? stream : getenv("UNSPILT_MCP3008") ? "MCP3008" : "MCP3208", paused ? " (paused)" : "");

    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    for (;;) {
        dispatch_context_t *c = dispatch_block(ctp);
        if (c) {
            ctp = c;
            dispatch_handler(ctp);
        }
    }
    return 0;
}
