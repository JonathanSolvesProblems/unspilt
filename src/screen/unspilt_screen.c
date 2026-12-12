/* unspilt-screen: Unspilt's own display, on the Pi's HDMI monitor, through QNX Screen.
 *
 *   unspilt-screen [-d assets_dir] [-s subject_number] [-f fps]
 *
 * It shows what the hand itself cannot: the grip it holds, what the person was asked to
 * make (replay), whether the decoder is answering or the hand is holding on its own, the
 * muscle levels around the forearm, and the last six seconds on one clock. It only reads:
 * /dev/hand (handd's status line) and /dev/emg (its own read position, like the decoder's).
 * It is a separate, low-priority process under SLM: if it dies, the hand does not notice,
 * and SLM starts it again. Without handd it says so and waits.
 *
 * The drawing is plain C into a Screen window buffer (src/screen/render.c), the words come
 * from src/screen/narrate.c, and the fonts and paintings from host/screen_assets.py. */
#include <devctl.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

#include <screen/screen.h>

#include "emg_dcmd.h"
#include "narrate.h"
#include "render.h"
#include "unspilt.h"

static volatile sig_atomic_t g_stop;

static void on_signal(int sig)
{
    (void)sig;
    g_stop = 1;
}

static uint64_t now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ull + (uint64_t)ts.tv_nsec / 1000000ull;
}

static int read_hand(hand_status_t *s)
{
    char buf[900];
    int fd = open("/dev/hand", O_RDONLY);
    if (fd < 0) {
        return -1;
    }
    ssize_t n = read(fd, buf, sizeof buf - 1);
    close(fd);
    if (n <= 0) {
        return -1;
    }
    buf[n] = 0;
    return hand_status_parse(buf, s);
}

static const char *board_name(void)
{
    static char name[64];
    struct utsname u;
    if (uname(&u) != 0) return "unknown machine";
    if (strstr(u.machine, "RaspberryPi4")) return "Raspberry Pi 4";
    if (strstr(u.machine, "RaspberryPi5")) return "Raspberry Pi 5";
    snprintf(name, sizeof name, "%.60s", u.machine);
    return name;
}

/* The muscles, per channel: RMS over the last tick, each against its own recent loudest,
 * then the busiest pads glow and the rest stay cool (as web/view.js drawPads does). */
typedef struct {
    int fd;
    emg_info_t info;
    double sumsq[UNSPILT_MAX_CH];
    long n;
    int truth;
    double norm[UNSPILT_MAX_CH];
    double eff_norm;
    uint64_t retry_at;
} emg_t;

static void emg_poll(emg_t *e, uint64_t now)
{
    if (e->fd < 0) {
        if (now < e->retry_at) return;
        e->retry_at = now + 1000;
        e->fd = open("/dev/emg", O_RDONLY);
        if (e->fd < 0) return;
        if (devctl(e->fd, DCMD_EMG_INFO, &e->info, sizeof e->info, NULL) != EOK || !e->info.n_ch) {
            close(e->fd);
            e->fd = -1;
            return;
        }
        if (e->info.n_ch > UNSPILT_MAX_CH) e->info.n_ch = UNSPILT_MAX_CH;
        e->truth = 255;
    }
    unspilt_frame_t fr[128];
    ssize_t r;
    while ((r = read(e->fd, fr, sizeof fr)) > 0) {
        for (size_t i = 0; i < (size_t)r / sizeof fr[0]; i++) {
            for (uint32_t c = 0; c < e->info.n_ch; c++) {
                const double v = fr[i].ch[c] * e->info.volts_per_lsb;
                e->sumsq[c] += v * v;
            }
            e->n++;
            e->truth = fr[i].truth;
        }
    }
    if (r < 0 && errno != EAGAIN && errno != EINTR) {   /* emgd went away */
        close(e->fd);
        e->fd = -1;
        memset(&e->info, 0, sizeof e->info);
    }
}

static float emg_levels(emg_t *e, scr_model_t *m)
{
    const int n = (int)e->info.n_ch;
    m->n_ch = n;
    if (!n || !e->n) {
        memset(m->level, 0, sizeof m->level);
        return 0.f;
    }
    double uv[UNSPILT_MAX_CH], rel[UNSPILT_MAX_CH], sum = 0, lo = 1, hi = 0;
    for (int c = 0; c < n; c++) {
        uv[c] = sqrt(e->sumsq[c] / (double)e->n) * 1e6;
        sum += uv[c];
        double nm = e->norm[c] * 0.9995;
        e->norm[c] = uv[c] > nm ? uv[c] : nm > 1 ? nm : 1;
        rel[c] = uv[c] / e->norm[c] > 1 ? 1 : uv[c] / e->norm[c];
        if (rel[c] < lo) lo = rel[c];
        if (rel[c] > hi) hi = rel[c];
    }
    const double span = hi - lo > 0.08 ? hi - lo : 0.08, loud = hi * 1.4 > 1 ? 1 : hi * 1.4;
    for (int c = 0; c < n; c++) {
        m->level[c] = (float)(pow((rel[c] - lo) / span, 1.6) * loud);
    }
    memset(e->sumsq, 0, sizeof e->sumsq);
    e->n = 0;
    /* the arm's effort against its own recent peak (which fades over about ten seconds, so one
     * strong grip does not flatten the rest), square-rooted so a light grip still shows */
    const double s = sum / n, en = e->eff_norm * 0.997;
    e->eff_norm = s > en ? s : en > 1 ? en : 1;
    return (float)sqrt(s / e->eff_norm > 1 ? 1 : s / e->eff_norm);
}

/* Recording for the demo video. Writing "seconds [div [step]]" to REC_GO starts it: for that
 * many seconds (30 if unreadable), every step-th frame that was drawn (default every 2nd) is
 * appended to REC_RAW, at half size (div 2, the default) or full size (div 1). Each record is a
 * 16-byte header (uint64 ms, uint32 width, uint32 height), then R, G, B bytes. Both files are
 * in RAM (/dev/shmem), so the recording cannot slow the SD card; scripts/screen_rec.py on the
 * host turns the file into a video. The frames are the ones posted to the display, not a redraw. */
#define REC_GO "/dev/shmem/unspilt-screen.rec"
#define REC_RAW "/dev/shmem/unspilt-screen.raw"

typedef struct {
    int fd;
    uint64_t until_ms, last_check_ms;
    unsigned n, step;
    int div;
    uint8_t *buf;
} rec_t;

static void rec_frame(rec_t *r, const uint32_t *frame, uint64_t t)
{
    if (r->fd < 0) {
        if (t - r->last_check_ms < 500) return;
        r->last_check_ms = t;
        FILE *f = fopen(REC_GO, "r");
        if (!f) return;
        int secs = 30, div = 2, step = 2;
        const int got = fscanf(f, "%d %d %d", &secs, &div, &step);
        fclose(f);
        unlink(REC_GO);
        if (got < 1 || secs < 1 || secs > 120) secs = 30;
        if (got < 2 || (div != 1 && div != 2)) div = 2;
        if (got < 3 || step < 1 || step > 20) step = 2;
        /* At most 1.5 GB of RAM in /dev/shmem, whatever was asked for. */
        const uint64_t per_s = (uint64_t)(SCR_W / div) * (SCR_H / div) * 3u * 20u / (unsigned)step;
        const uint64_t cap_s = (3ull << 29) / (per_s ? per_s : 1);
        if ((uint64_t)secs > cap_s) secs = cap_s ? (int)cap_s : 1;
        r->fd = open(REC_RAW, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (r->fd < 0) return;
        if (!r->buf) r->buf = malloc((size_t)SCR_W * SCR_H * 3);
        r->until_ms = t + (uint64_t)secs * 1000u;
        r->n = 0;
        r->div = div;
        r->step = (unsigned)step;
    }
    if (t >= r->until_ms || !r->buf) {
        close(r->fd);
        r->fd = -1;
        return;
    }
    if (r->n++ % r->step) return;
    uint8_t *o = r->buf;
    if (r->div == 1) {
        const size_t count = (size_t)SCR_W * SCR_H;
        for (size_t i = 0; i < count; i++) {
            const uint32_t p = frame[i];
            *o++ = (uint8_t)(p >> 16);
            *o++ = (uint8_t)(p >> 8);
            *o++ = (uint8_t)p;
        }
    } else {
        for (int y = 0; y < SCR_H; y += 2) {
            const uint32_t *a = frame + (size_t)y * SCR_W, *b = a + SCR_W;
            for (int x = 0; x < SCR_W; x += 2) {
                const uint32_t p = a[x], q = a[x + 1], u = b[x], v = b[x + 1];
                *o++ = (uint8_t)((((p >> 16) & 255) + ((q >> 16) & 255) + ((u >> 16) & 255) + ((v >> 16) & 255) + 2) / 4);
                *o++ = (uint8_t)((((p >> 8) & 255) + ((q >> 8) & 255) + ((u >> 8) & 255) + ((v >> 8) & 255) + 2) / 4);
                *o++ = (uint8_t)(((p & 255) + (q & 255) + (u & 255) + (v & 255) + 2) / 4);
            }
        }
    }
    const uint32_t w = (uint32_t)(SCR_W / r->div), h = (uint32_t)(SCR_H / r->div);
    const size_t bytes = (size_t)w * h * 3;
    uint8_t head[16];
    memcpy(head, &t, 8);
    memcpy(head + 8, &w, 4);
    memcpy(head + 12, &h, 4);
    if (write(r->fd, head, sizeof head) != (ssize_t)sizeof head
        || write(r->fd, r->buf, bytes) != (ssize_t)bytes) {
        close(r->fd);                      /* out of memory for the file: stop quietly */
        r->fd = -1;
    }
}

int main(int argc, char **argv)
{
    const char *dir = "/data/unspilt/screen";
    const char *subject = NULL;
    int fps = 20;
    int opt;
    while ((opt = getopt(argc, argv, "d:s:f:")) != -1) {
        if (opt == 'd') dir = optarg;
        else if (opt == 's') subject = optarg;
        else if (opt == 'f') fps = atoi(optarg) > 0 ? atoi(optarg) : 20;
        else {
            fprintf(stderr, "usage: unspilt-screen [-d assets_dir] [-s subject_number] [-f fps]\n");
            return 2;
        }
    }
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    signal(SIGHUP, on_signal);
    signal(SIGPIPE, SIG_IGN);

    /* Under SLM a quick exit would be restarted again and again, using up the restart budget
     * the decoder's restarts need, so a missing asset or display waits instead of exiting. */
    scr_t *scr = scr_open(dir);
    if (!scr) {
        fprintf(stderr, "unspilt-screen: run host/screen_assets.py and deploy again; waiting\n");
        while (!g_stop) pause();
        return 1;
    }

    screen_context_t ctx;
    while (screen_create_context(&ctx, SCREEN_APPLICATION_CONTEXT)) {
        perror("unspilt-screen: screen_create_context (retrying)");
        sleep(2);
        if (g_stop) return 1;
    }
    int disp_size[2] = { SCR_W, SCR_H };
    int ndisp = 0;
    screen_get_context_property_iv(ctx, SCREEN_PROPERTY_DISPLAY_COUNT, &ndisp);
    if (ndisp > 0) {
        screen_display_t *d = calloc((size_t)ndisp, sizeof *d);
        screen_get_context_property_pv(ctx, SCREEN_PROPERTY_DISPLAYS, (void **)d);
        screen_get_display_property_iv(d[0], SCREEN_PROPERTY_SIZE, disp_size);
        free(d);
    }
    screen_window_t win;
    if (screen_create_window(&win, ctx)) {
        perror("unspilt-screen: screen_create_window");
        return 1;
    }
    int fmt = SCREEN_FORMAT_RGBX8888;
    int usage = SCREEN_USAGE_WRITE | SCREEN_USAGE_NATIVE;
    int buf_size[2] = { SCR_W, SCR_H };
    int zorder = 100;
    const char *id = "unspilt-screen";
    screen_set_window_property_iv(win, SCREEN_PROPERTY_FORMAT, &fmt);
    screen_set_window_property_iv(win, SCREEN_PROPERTY_USAGE, &usage);
    screen_set_window_property_iv(win, SCREEN_PROPERTY_BUFFER_SIZE, buf_size);
    screen_set_window_property_iv(win, SCREEN_PROPERTY_SOURCE_SIZE, buf_size);
    screen_set_window_property_iv(win, SCREEN_PROPERTY_SIZE, disp_size);   /* Screen scales it */
    screen_set_window_property_iv(win, SCREEN_PROPERTY_ZORDER, &zorder);
    screen_set_window_property_cv(win, SCREEN_PROPERTY_ID_STRING, (int)strlen(id), id);
    if (screen_create_window_buffers(win, 2)) {
        perror("unspilt-screen: screen_create_window_buffers");
        return 1;
    }
    screen_event_t ev;
    screen_create_event(&ev);
    fprintf(stderr, "unspilt-screen: %dx%d display, drawing at %d per second\n", disp_size[0], disp_size[1], fps);

    uint32_t *frame = malloc((size_t)SCR_W * SCR_H * 4);
    static scr_model_t m;
    memset(&m, 0, sizeof m);
    narrator_init(&m.narr);
    emg_t emg;
    memset(&emg, 0, sizeof emg);
    emg.fd = -1;
    emg.truth = 255;
    const char *board = board_name();
    rec_t rec = { .fd = -1 };
    uint32_t last_end = 0;
    uint64_t last_decisions = 0;
    const uint64_t period = 1000u / (unsigned)fps;
    uint64_t next = now_ms();

    while (!g_stop) {
        const uint64_t t = now_ms();
        hand_status_t st;
        const int running = read_hand(&st) == 0;
        if (running && !m.running) {
            memset(&m, 0, sizeof m);       /* a new run: clear the last run's history */
            narrator_init(&m.narr);
            last_end = 0;
            last_decisions = 0;
        }
        m.running = running;
        m.now = t;
        if (running) {
            const uint64_t q0 = m.narr.quiet_since_ms;
            narrator_update(&m.narr, &st, t);
            if (q0 && !m.narr.quiet_since_ms) scr_push_quiet(&m, q0, t);
            if (st.decisions != last_decisions && st.last_end_sample != last_end) {
                scr_push_decision(&m, t, (float)st.last_conf, strcmp(screen_grip(&st), "open") != 0, screen_grip(&st));
            }
            last_decisions = st.decisions;
            last_end = st.last_end_sample;
            m.status = st;
        }
        emg_poll(&emg, t);
        const float effort = emg_levels(&emg, &m);
        if (running && emg.fd >= 0) scr_push_effort(&m, t, effort);
        m.asked = emg.fd >= 0 && emg.info.source == EMG_SOURCE_REPLAY ? emg.truth : -1;
        if (emg.fd >= 0 && emg.info.source == EMG_SOURCE_REPLAY) {
            char who[48];
            if (subject) snprintf(who, sizeof who, "Amputee %s's", subject);
            else snprintf(who, sizeof who, "An amputee's");
            snprintf(m.source, sizeof m.source, "Live on QNX 8.0, %s. %s recorded arm (Ninapro DB3), "
                     "replayed through /dev/emg.", board, who);
        } else if (emg.fd >= 0 && emg.info.source == EMG_SOURCE_MCP3208) {
            snprintf(m.source, sizeof m.source, "Live on QNX 8.0, %s. %u sensors on the wearer's forearm, "
                     "read through /dev/emg.", board, emg.info.n_ch);
        } else {
            snprintf(m.source, sizeof m.source, "QNX 8.0 on the %s.", board);
        }

        screen_buffer_t bufs[2];
        if (screen_get_window_property_pv(win, SCREEN_PROPERTY_RENDER_BUFFERS, (void **)bufs) == 0) {
            void *ptr = NULL;
            int stride = 0;
            screen_get_buffer_property_pv(bufs[0], SCREEN_PROPERTY_POINTER, &ptr);
            screen_get_buffer_property_iv(bufs[0], SCREEN_PROPERTY_STRIDE, &stride);
            if (ptr && stride >= SCR_W * 4) {
                /* draw in ordinary cached memory, then one copy into Screen's buffer: the
                 * drawing reads what it blends over, and reads from the display buffer are slow */
                scr_draw(scr, &m, frame, SCR_W);
                rec_frame(&rec, frame, t);
                for (int j = 0; j < SCR_H; j++) {
                    memcpy((char *)ptr + (size_t)j * (size_t)stride, frame + (size_t)j * SCR_W, SCR_W * 4);
                }
                int rect[4] = { 0, 0, SCR_W, SCR_H };
                screen_post_window(win, bufs[0], 1, rect, 0);
            }
        }
        while (screen_get_event(ctx, ev, 0) == 0) {    /* nothing to act on; keep the queue empty */
            int type = SCREEN_EVENT_NONE;
            screen_get_event_property_iv(ev, SCREEN_PROPERTY_TYPE, &type);
            if (type == SCREEN_EVENT_NONE) break;
        }
        next += period;
        const uint64_t after = now_ms();
        if (next > after) {
            usleep((useconds_t)((next - after) * 1000u));
        } else {
            next = after;                  /* running late: do not try to catch up */
        }
    }
    screen_destroy_event(ev);
    screen_destroy_window(win);           /* the launcher underneath shows again */
    screen_destroy_context(ctx);
    scr_close(scr);
    free(frame);
    return 0;
}
