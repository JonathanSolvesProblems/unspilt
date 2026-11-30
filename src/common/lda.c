#include "lda.h"
#include "unspilt.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int read_exact(FILE *f, void *p, size_t n)
{
    return fread(p, 1, n, f) == n ? 0 : -1;
}

static double *read_f64(FILE *f, size_t n)
{
    double *p = malloc(n * sizeof *p);
    if (p && read_exact(f, p, n * sizeof *p) != 0) {
        free(p);
        p = NULL;
    }
    return p;
}

int lda_load(const char *path, lda_model_t *m)
{
    memset(m, 0, sizeof *m);
    FILE *f = fopen(path, "rb");
    if (!f) {
        return -1;
    }
    char magic[4];
    uint32_t hdr[7];
    int rc = -1;
    if (read_exact(f, magic, 4) || memcmp(magic, "ULDA", 4) || read_exact(f, hdr, sizeof hdr)) {
        goto out;
    }
    if (hdr[0] != 1) {
        goto out;
    }
    m->n_ch = hdr[1];
    m->n_feat = hdr[2];
    m->n_cls = hdr[3];
    m->win = hdr[4];
    m->step = hdr[5];
    m->fs = hdr[6];
    if (m->n_ch == 0 || m->n_ch > UNSPILT_MAX_CH || m->n_cls < 2 || m->n_cls > UNSPILT_MAX_CLS ||
        m->n_feat != m->n_ch * 4 || m->win < 3 || m->win > UNSPILT_MAX_WIN || m->step == 0) {
        goto out;
    }
    m->thr = read_f64(f, m->n_ch);
    m->mean = read_f64(f, m->n_feat);
    m->scale = read_f64(f, m->n_feat);
    m->coef = read_f64(f, (size_t)m->n_cls * m->n_feat);
    m->intercept = read_f64(f, m->n_cls);
    m->grip_index = malloc(m->n_cls * sizeof *m->grip_index);
    if (!m->thr || !m->mean || !m->scale || !m->coef || !m->intercept || !m->grip_index ||
        read_exact(f, m->grip_index, m->n_cls * sizeof *m->grip_index)) {
        goto out;
    }
    for (uint32_t k = 0; k < m->n_cls; k++) {
        if (m->grip_index[k] < 0 || m->grip_index[k] >= GRIP_COUNT) {
            goto out;
        }
    }
    rc = 0;
out:
    fclose(f);
    if (rc != 0) {
        lda_free(m);
    }
    return rc;
}

void lda_free(lda_model_t *m)
{
    free(m->thr);
    free(m->mean);
    free(m->scale);
    free(m->coef);
    free(m->intercept);
    free(m->grip_index);
    memset(m, 0, sizeof *m);
}

int lda_decide(const lda_model_t *m, const double *feat, double *conf, double *work)
{
    double best = -INFINITY;
    uint32_t arg = 0;
    for (uint32_t k = 0; k < m->n_cls; k++) {
        const double *w = m->coef + (size_t)k * m->n_feat;
        double d = m->intercept[k];
        for (uint32_t j = 0; j < m->n_feat; j++) {
            d += w[j] * ((feat[j] - m->mean[j]) / m->scale[j]);
        }
        work[k] = d;
        if (d > best) {
            best = d;
            arg = k;
        }
    }
    double sum = 0.0;
    for (uint32_t k = 0; k < m->n_cls; k++) {
        sum += exp(work[k] - best);
    }
    *conf = 1.0 / sum;
    return m->grip_index[arg];
}
