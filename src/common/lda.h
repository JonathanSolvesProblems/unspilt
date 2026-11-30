#ifndef UNSPILT_LDA_H
#define UNSPILT_LDA_H

#include <stdint.h>

/* The per-wearer grip decoder written by host/model.py (.ulda). */
typedef struct {
    uint32_t n_ch, n_feat, n_cls, win, step, fs;
    double  *thr;        /* n_ch */
    double  *mean;       /* n_feat */
    double  *scale;      /* n_feat */
    double  *coef;       /* n_cls * n_feat */
    double  *intercept;  /* n_cls */
    int32_t *grip_index; /* n_cls */
} lda_model_t;

/* Returns 0 on success, -1 on a malformed or unreadable file. */
int  lda_load(const char *path, lda_model_t *m);
void lda_free(lda_model_t *m);

/* Posterior of the winning class in *conf; returns its grip index.
 * work must hold n_cls doubles. */
int  lda_decide(const lda_model_t *m, const double *feat, double *conf, double *work);

#endif
