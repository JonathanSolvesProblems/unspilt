/* Host preview of Unspilt's own screen: drives the same narrator and renderer as the Pi
 * (src/screen/) through scripted moments and writes each frame as a PPM image.
 *
 *   screen_preview <assets dir> <out dir>        e.g. build/screen build/host
 *
 * Moments: hold, other (decoder disagrees while holding), hang (silent, then killed), cue
 * (the wearer's buzz), back (new decoder answering), crash, calibrate, idle. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "narrate.h"
#include "render.h"

typedef struct {
    const char *name;
    uint64_t now;            /* the frame's moment */
    uint64_t grip_at;        /* the hand closes on `grip` here */
    const char *grip;
    const char *said;        /* what the decoder says once closed */
    double conf;
    uint64_t silent_at;      /* decoder stops answering (0: never) */
    uint64_t killed_at;      /* handd kills it */
    uint64_t restart_at;     /* a new decoder starts here (a scripted frame for the preview, not a measurement) */
    uint64_t cue_at;
    int calibrating;
    int running;
} moment_t;

static const moment_t MOMENTS[] = {
    { "hold",      8000, 3000, "lateral", "lateral", 0.93, 0, 0, 0, 0, 0, 1 },
    { "other",     8000, 3000, "power",   "pinch",   0.71, 0, 0, 0, 0, 0, 1 },
    { "hang",      7300, 3000, "power",   "power",   0.91, 6500, 6950, 0, 0, 0, 1 },
    { "cue",       6800, 3000, "power",   "power",   0.91, 6500, 0, 0, 6700, 0, 1 },
    { "back",      8200, 3000, "power",   "power",   0.91, 6500, 6950, 7400, 0, 0, 1 },
    { "crash",     7300, 3000, "tripod",  "tripod",  0.88, 7000, 0, 7020, 0, 0, 1 },
    { "calibrate", 8000, 3000, "power",   "power",   0.90, 0, 0, 0, 0, 1, 1 },
    { "idle",      8000, 3000, "open",    "open",    0.90, 0, 0, 0, 0, 0, 0 },
};

static void write_ppm(const char *path, const uint32_t *px)
{
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(1); }
    fprintf(f, "P6\n%d %d\n255\n", SCR_W, SCR_H);
    unsigned char *row = malloc(SCR_W * 3);
    for (int j = 0; j < SCR_H; j++) {
        for (int i = 0; i < SCR_W; i++) {
            const uint32_t p = px[(size_t)j * SCR_W + i];
            row[i * 3] = (unsigned char)(p >> 16);
            row[i * 3 + 1] = (unsigned char)(p >> 8);
            row[i * 3 + 2] = (unsigned char)p;
        }
        fwrite(row, 1, SCR_W * 3, f);
    }
    free(row);
    fclose(f);
}

static void run(scr_t *s, const moment_t *mo, uint32_t *px, const char *out_dir)
{
    static scr_model_t m;
    memset(&m, 0, sizeof m);
    narrator_init(&m.narr);
    m.running = mo->running;
    m.n_ch = 12;
    snprintf(m.source, sizeof m.source, "Live on QNX 8.0, Raspberry Pi 4. Amputee 3's recorded arm "
             "(Ninapro DB3), replayed through /dev/emg.");
    hand_status_t st;
    memset(&st, 0, sizeof st);
    st.valid = 1;
    snprintf(st.grip, sizeof st.grip, "open");
    snprintf(st.last_cls, sizeof st.last_cls, "none");
    uint64_t decisions = 1900, starts = 1, kills = 0, silences = 2, cues = 0;
    uint64_t last_dec = 0;
    int quiet = 0;
    for (uint64_t t = 1000; t <= mo->now; t += 50) {
        const int silent = mo->silent_at && t >= mo->silent_at && !(mo->restart_at && t >= mo->restart_at + 50);
        if (mo->killed_at && t >= mo->killed_at && kills == 0) kills = 1;
        if (mo->restart_at && t >= mo->restart_at && starts == 1) starts = 2;
        if (mo->cue_at && t >= mo->cue_at && cues == 0) cues = 1;
        if (!silent) {
            decisions++;
            last_dec = t;
            const int closed = t >= mo->grip_at;
            snprintf(st.grip, sizeof st.grip, "%s", closed ? mo->grip : "open");
            snprintf(st.last_cls, sizeof st.last_cls, "%s", closed ? mo->said : (t > mo->grip_at - 400 ? mo->grip : "rest"));
            st.last_conf = closed ? mo->conf : (t > mo->grip_at - 400 ? 0.45 : 0.82);
            st.last_end_sample = (uint32_t)(t * 2);
            if (quiet) { quiet = 0; }
        } else if (!quiet) {
            quiet = 1;
            silences++;
        }
        st.decisions = decisions;
        st.decoder_starts = starts;
        st.decoder_kills = kills;
        st.silences = silences;
        st.cues = cues;
        st.holding_alone = silent && t - last_dec > 25;
        st.ms_since_decision = t - last_dec;
        st.calibrating = mo->calibrating;
        const uint64_t q0 = m.narr.quiet_since_ms;
        narrator_update(&m.narr, &st, t);
        if (q0 && !m.narr.quiet_since_ms) scr_push_quiet(&m, q0, t);
        if (!silent) {
            scr_push_decision(&m, t, (float)st.last_conf, strcmp(screen_grip(&st), "open") != 0, screen_grip(&st));
        }
        const double eff = t >= mo->grip_at - 300 && t < mo->grip_at + 2500 ? 0.75 : 0.18 + 0.05 * ((t / 50) % 3);
        scr_push_effort(&m, t, (float)eff);
    }
    m.now = mo->now;
    m.status = st;
    m.asked = mo->now >= mo->grip_at - 500 ? (!strcmp(mo->grip, "lateral") ? 5 : !strcmp(mo->grip, "tripod") ? 3 : 2) : 0;
    const float lv[12] = { 0.1f, 0.2f, 0.9f, 0.7f, 0.2f, 0.05f, 0.1f, 0.3f, 0.6f, 0.2f, 0.1f, 0.05f };
    memcpy(m.level, lv, sizeof lv);
    scr_draw(s, &m, px, SCR_W);
    char path[512];
    snprintf(path, sizeof path, "%s/screen-%s.ppm", out_dir, mo->name);
    write_ppm(path, px);
    printf("%s\n", path);
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: screen_preview <assets dir> <out dir> [moment]\n");
        return 2;
    }
    scr_t *s = scr_open(argv[1]);
    if (!s) return 1;
    uint32_t *px = malloc((size_t)SCR_W * SCR_H * 4);
    for (size_t k = 0; k < sizeof MOMENTS / sizeof MOMENTS[0]; k++) {
        if (argc > 3 && strcmp(argv[3], MOMENTS[k].name)) continue;
        run(s, &MOMENTS[k], px, argv[2]);
    }
    free(px);
    scr_close(s);
    return 0;
}
