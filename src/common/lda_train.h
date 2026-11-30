/* Train the grip decoder on the device: shrinkage LDA, the same estimator as
 * scikit-learn's LinearDiscriminantAnalysis(solver="lsqr", shrinkage="auto") applied to
 * standardised features (host/model.py), so a model calibrated on the hand matches one
 * trained on the laptop. */
#ifndef LDA_TRAIN_H
#define LDA_TRAIN_H

#include <stdint.h>

#include "lda.h"
#include "unsp_stream.h"

typedef struct {
    uint32_t win, step;      /* samples */
    double   rest_seconds;   /* rest used for the noise threshold (60 s, or what exists) */
} lda_train_cfg_t;

/* Build a model from a calibration stream: truth[] holds the grip index the wearer was
 * prompted for (0 rest, 255 ignore). Windows on the step grid that lie inside one prompt
 * are used; rest windows are thinned evenly to about one class's worth. Returns 0 on
 * success. The model is allocated; free with lda_free(). */
int lda_train_stream(const unsp_stream_t *s, const lda_train_cfg_t *cfg, lda_model_t *out,
                     uint32_t *n_windows_used);

#endif
