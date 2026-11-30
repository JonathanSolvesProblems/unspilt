/* offline_replay: run the decoder and the grip controller over a replay stream in one
 * process, as fast as the CPU allows, and write the decision log host/score.py reads.
 *
 * This is the reference the QNX processes are checked against (same rows, bit for bit
 * on cls/grip, conf within 1e-9), and the "one process" build used in the fault ablation:
 * with --crash-at N the whole program dies at decision N, taking the hand with it.
 *
 *   offline_replay model.ulda stream.unsp out.csv [--crash-at N]
 */
#include "emg_features.h"
#include "grip_controller.h"
#include "lda.h"
#include "unsp_stream.h"
#include "unspilt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    if (argc < 4) {
        fprintf(stderr, "usage: %s model.ulda stream.unsp out.csv [--crash-at N]\n", argv[0]);
        return 2;
    }
    long crash_at = -1;
    for (int i = 4; i + 1 < argc; i++) {
        if (strcmp(argv[i], "--crash-at") == 0) {
            crash_at = strtol(argv[i + 1], NULL, 10);
        }
    }
    lda_model_t m;
    unsp_stream_t s;
    if (lda_load(argv[1], &m) != 0) {
        fprintf(stderr, "cannot load model %s\n", argv[1]);
        return 1;
    }
    if (unsp_load(argv[2], &s) != 0 || s.n_ch != m.n_ch) {
        fprintf(stderr, "cannot load stream %s (or channel count differs from model)\n", argv[2]);
        return 1;
    }
    FILE *out = fopen(argv[3], "w");
    if (!out) {
        perror(argv[3]);
        return 1;
    }
    fprintf(out, "end_sample,cls,conf,on_time,grip,changed\n");

    const int ch = (int)m.n_ch, win = (int)m.win, step = (int)m.step;
    double *x = malloc((size_t)win * ch * sizeof *x);
    double feat[UNSPILT_MAX_CH * EMG_FEATS_PER_CH], work[UNSPILT_MAX_CLS];
    grip_ctrl_t g;
    grip_ctrl_default(&g);
    long prev = -1, k = 0;
    for (long e = win - 1; e < (long)s.n; e += step, k++) {
        if (k == crash_at) {
            fflush(out);
            abort();
        }
        for (long i = e; i > prev && i >= 0; i--) {  /* last harness event in (prev, e] */
            if (s.event[i]) {
                grip_ctrl_reset(&g, s.event[i] - 1);
                break;
            }
        }
        const long start = e - win + 1;
        for (int i = 0; i < win; i++) {
            for (int c = 0; c < ch; c++) {
                x[i * ch + c] = s.samples[(start + i) * ch + c] * s.volts_per_lsb;
            }
        }
        emg_features(x, win, ch, m.thr, feat);
        double conf;
        int cls = lda_decide(&m, feat, &conf, work);
        int changed = grip_ctrl_step(&g, cls, conf, 1);
        fprintf(out, "%ld,%d,%.12f,%d,%d,%d\n", e, cls, conf, 1, g.grip, changed);
        prev = e;
    }
    fclose(out);
    free(x);
    lda_free(&m);
    unsp_free(&s);
    return 0;
}
