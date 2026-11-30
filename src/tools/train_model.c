/* train_model: fit the grip decoder from a calibration stream, on the device.
 *
 *   train_model calibration.unsp out.ulda [win_samples step_samples]
 *
 * The calibration stream holds the wearer's prompted grips (truth = prompted grip,
 * 0 rest, 255 ignore), recorded by calibrate (or exported from Ninapro by
 * host/export.py for the equivalence check against scikit-learn). */
#include "lda.h"
#include "lda_train.h"
#include "unsp_stream.h"
#include "unspilt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int save(const char *path, const lda_model_t *m)
{
    FILE *f = fopen(path, "wb");
    if (!f) {
        return -1;
    }
    uint32_t hdr[7] = { 1, m->n_ch, m->n_feat, m->n_cls, m->win, m->step, m->fs };
    int ok = fwrite("ULDA", 1, 4, f) == 4 && fwrite(hdr, sizeof hdr, 1, f) == 1 &&
             fwrite(m->thr, sizeof(double), m->n_ch, f) == m->n_ch &&
             fwrite(m->mean, sizeof(double), m->n_feat, f) == m->n_feat &&
             fwrite(m->scale, sizeof(double), m->n_feat, f) == m->n_feat &&
             fwrite(m->coef, sizeof(double), (size_t)m->n_cls * m->n_feat, f) == (size_t)m->n_cls * m->n_feat &&
             fwrite(m->intercept, sizeof(double), m->n_cls, f) == m->n_cls &&
             fwrite(m->grip_index, sizeof(int32_t), m->n_cls, f) == m->n_cls;
    return fclose(f) == 0 && ok ? 0 : -1;
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: %s calibration.unsp out.ulda [win step]\n", argv[0]);
        return 2;
    }
    unsp_stream_t s;
    if (unsp_load(argv[1], &s) != 0) {
        fprintf(stderr, "train_model: cannot read %s\n", argv[1]);
        return 1;
    }
    lda_train_cfg_t cfg = { .win = s.fs * 150 / 1000, .step = s.fs * 50 / 1000, .rest_seconds = 60.0 };
    if (argc >= 5) {
        cfg.win = (uint32_t)atoi(argv[3]);
        cfg.step = (uint32_t)atoi(argv[4]);
    }
    lda_model_t m;
    uint32_t used = 0;
    if (lda_train_stream(&s, &cfg, &m, &used) != 0) {
        fprintf(stderr, "train_model: training failed (too little data for a class?)\n");
        return 1;
    }
    if (save(argv[2], &m) != 0) {
        perror(argv[2]);
        return 1;
    }
    printf("train_model: %u classes from %u windows -> %s\n", m.n_cls, used, argv[2]);
    lda_free(&m);
    unsp_free(&s);
    return 0;
}
