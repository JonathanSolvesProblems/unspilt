/* On-device training of the grip decoder. Mirrors, step by step:
 *   host/model.py train_from_stream()  ->  StandardScaler  ->
 *   LinearDiscriminantAnalysis(solver="lsqr", shrinkage="auto")
 * where scikit-learn's "auto" shrinkage standardises each class's features, applies the
 * Ledoit-Wolf estimate, scales back, and averages the class covariances by class prior.
 * Coefficients solve Cov * w_c = mean_c (Cholesky; the covariance is symmetric positive
 * definite after shrinkage), intercept_c = -0.5 mean_c . w_c + log prior_c. */
#include "lda_train.h"
#include "emg_features.h"
#include "unspilt.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define MAXF (UNSPILT_MAX_CH * EMG_FEATS_PER_CH)

static int cholesky_solve(double *A, int n, double *b)
{
    /* In place: A = L L^T (lower), then solve L L^T x = b, x into b. */
    for (int j = 0; j < n; j++) {
        double d = A[j * n + j];
        for (int k = 0; k < j; k++) {
            d -= A[j * n + k] * A[j * n + k];
        }
        if (d <= 0.0) {
            return -1;
        }
        d = sqrt(d);
        A[j * n + j] = d;
        for (int i = j + 1; i < n; i++) {
            double s = A[i * n + j];
            for (int k = 0; k < j; k++) {
                s -= A[i * n + k] * A[j * n + k];
            }
            A[i * n + j] = s / d;
        }
    }
    for (int i = 0; i < n; i++) {
        double s = b[i];
        for (int k = 0; k < i; k++) {
            s -= A[i * n + k] * b[k];
        }
        b[i] = s / A[i * n + i];
    }
    for (int i = n - 1; i >= 0; i--) {
        double s = b[i];
        for (int k = i + 1; k < n; k++) {
            s -= A[k * n + i] * b[k];
        }
        b[i] = s / A[i * n + i];
    }
    return 0;
}

/* Ledoit-Wolf shrunk covariance of the rows of X (m x p), written into cov (p x p),
 * after per-feature standardisation and scaled back (scikit-learn _cov(..., "auto")). */
static void class_cov_auto(const double *X, int m, int p, double *cov)
{
    double mu_f[MAXF], sd[MAXF];
    for (int j = 0; j < p; j++) {
        double s = 0.0;
        for (int i = 0; i < m; i++) {
            s += X[i * p + j];
        }
        mu_f[j] = s / m;
        double v = 0.0;
        for (int i = 0; i < m; i++) {
            const double d = X[i * p + j] - mu_f[j];
            v += d * d;
        }
        sd[j] = sqrt(v / m);
        if (sd[j] == 0.0) {
            sd[j] = 1.0;
        }
    }
    /* standardised, then centred again (ledoit_wolf with assume_centered=False) */
    double *Z = malloc((size_t)m * p * sizeof *Z);
    double zmean[MAXF] = { 0 };
    for (int i = 0; i < m; i++) {
        for (int j = 0; j < p; j++) {
            Z[i * p + j] = (X[i * p + j] - mu_f[j]) / sd[j];
            zmean[j] += Z[i * p + j];
        }
    }
    for (int j = 0; j < p; j++) {
        zmean[j] /= m;
    }
    for (int i = 0; i < m; i++) {
        for (int j = 0; j < p; j++) {
            Z[i * p + j] -= zmean[j];
        }
    }
    /* empirical covariance S = Z^T Z / m, and the shrinkage intensity */
    double *S = calloc((size_t)p * p, sizeof *S);
    double trace_parts = 0.0, beta_ = 0.0;
    for (int i = 0; i < m; i++) {
        const double *z = Z + (size_t)i * p;
        double row2 = 0.0;
        for (int j = 0; j < p; j++) {
            row2 += z[j] * z[j];
            for (int k = 0; k <= j; k++) {
                S[j * p + k] += z[j] * z[k];
            }
        }
        beta_ += row2 * row2;          /* sum_jk sum_i z_ij^2 z_ik^2 */
        trace_parts += row2;
    }
    double delta_ = 0.0;
    for (int j = 0; j < p; j++) {
        for (int k = 0; k <= j; k++) {
            const double g = S[j * p + k];          /* (Z^T Z)_jk */
            delta_ += (j == k ? 1.0 : 2.0) * g * g;
            S[j * p + k] = g / m;
            S[k * p + j] = g / m;
        }
    }
    const double emp_trace_sum = trace_parts / m;   /* sum_j (Z^T Z)_jj / m */
    const double mu = emp_trace_sum / p;
    delta_ /= (double)m * m;
    double beta = 1.0 / ((double)p * m) * (beta_ / m - delta_);
    double delta = (delta_ - 2.0 * mu * emp_trace_sum + p * mu * mu) / p;
    if (beta > delta) {
        beta = delta;
    }
    const double shrink = beta == 0.0 ? 0.0 : beta / delta;
    for (int j = 0; j < p; j++) {
        for (int k = 0; k < p; k++) {
            double v = (1.0 - shrink) * S[j * p + k] + (j == k ? shrink * mu : 0.0);
            cov[j * p + k] = sd[j] * v * sd[k];
        }
    }
    free(S);
    free(Z);
}

static double *rest_threshold(const unsp_stream_t *s, double rest_seconds)
{
    const uint32_t ch = s->n_ch;
    double *thr = calloc(ch, sizeof *thr);
    const uint64_t want = (uint64_t)(rest_seconds * s->fs);
    uint64_t used = 0;
    long prev = -1;
    uint64_t diffs = 0;
    for (uint32_t i = 0; i < s->n && used < want; i++) {
        if (s->truth[i] != 0) {
            continue;
        }
        if (prev >= 0) {
            for (uint32_t c = 0; c < ch; c++) {
                double a = s->samples[(size_t)prev * ch + c] * s->volts_per_lsb;
                double b = s->samples[(size_t)i * ch + c] * s->volts_per_lsb;
                thr[c] += fabs(b - a);
            }
            diffs++;
        }
        prev = (long)i;
        used++;
    }
    for (uint32_t c = 0; c < ch; c++) {
        thr[c] = diffs ? thr[c] / diffs : 0.0;
    }
    return thr;
}

int lda_train_stream(const unsp_stream_t *s, const lda_train_cfg_t *cfg, lda_model_t *out,
                     uint32_t *n_windows_used)
{
    memset(out, 0, sizeof *out);
    const uint32_t ch = s->n_ch, win = cfg->win, step = cfg->step;
    const int p = (int)(ch * EMG_FEATS_PER_CH);
    if (s->n < win || ch == 0 || ch > UNSPILT_MAX_CH) {
        return -1;
    }
    /* windows on the grid that lie inside one prompt */
    const uint32_t n_all = (s->n - win) / step + 1;
    uint32_t *sel = malloc(n_all * sizeof *sel);
    uint32_t *rest = malloc(n_all * sizeof *rest);
    uint32_t n_sel = 0, n_rest = 0;
    int seen[GRIP_COUNT] = { 0 };
    for (uint32_t w = 0; w < n_all; w++) {
        const uint32_t st = w * step, en = st + win - 1;
        const uint8_t y = s->truth[en];
        if (y == 255 || y >= GRIP_COUNT || s->truth[st] != y) {
            continue;
        }
        if (y == 0) {
            rest[n_rest++] = w;
        } else {
            sel[n_sel++] = w;
        }
        seen[y] = 1;
    }
    int n_move_cls = 0;
    for (int g = 1; g < GRIP_COUNT; g++) {
        n_move_cls += seen[g];
    }
    uint32_t keep_rest = n_sel / (uint32_t)(n_move_cls > 0 ? n_move_cls : 1);
    if (n_rest > keep_rest) {
        for (uint32_t k = 0; k < keep_rest; k++) {
            rest[k] = rest[(uint64_t)k * n_rest / keep_rest];
        }
        n_rest = keep_rest;
    }
    /* merge in window order */
    uint32_t n = n_sel + n_rest;
    uint32_t *order = malloc(n * sizeof *order);
    for (uint32_t i = 0, a = 0, b = 0; i < n; i++) {
        order[i] = (b >= n_rest || (a < n_sel && sel[a] < rest[b])) ? sel[a++] : rest[b++];
    }
    free(sel);
    free(rest);

    double *thr = rest_threshold(s, cfg->rest_seconds);
    double *X = malloc((size_t)n * p * sizeof *X);
    uint8_t *y = malloc(n);
    double *x = malloc((size_t)win * ch * sizeof *x);
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t st = order[i] * step;
        for (uint32_t t = 0; t < win; t++) {
            for (uint32_t c = 0; c < ch; c++) {
                x[t * ch + c] = s->samples[(size_t)(st + t) * ch + c] * s->volts_per_lsb;
            }
        }
        emg_features(x, (int)win, (int)ch, thr, X + (size_t)i * p);
        y[i] = s->truth[st + win - 1];
    }
    free(x);
    free(order);

    /* StandardScaler */
    double *mean = calloc(p, sizeof *mean), *scale = calloc(p, sizeof *scale);
    for (int j = 0; j < p; j++) {
        double sm = 0.0;
        for (uint32_t i = 0; i < n; i++) {
            sm += X[(size_t)i * p + j];
        }
        mean[j] = sm / n;
        double v = 0.0;
        for (uint32_t i = 0; i < n; i++) {
            const double d = X[(size_t)i * p + j] - mean[j];
            v += d * d;
        }
        scale[j] = sqrt(v / n);
        if (scale[j] == 0.0) {
            scale[j] = 1.0;
        }
    }
    for (uint32_t i = 0; i < n; i++) {
        for (int j = 0; j < p; j++) {
            X[(size_t)i * p + j] = (X[(size_t)i * p + j] - mean[j]) / scale[j];
        }
    }

    /* classes in ascending grip order */
    int cls[GRIP_COUNT], n_cls = 0;
    for (int g = 0; g < GRIP_COUNT; g++) {
        if (seen[g]) {
            cls[n_cls++] = g;
        }
    }
    double *cov = calloc((size_t)p * p, sizeof *cov);
    double *ccov = malloc((size_t)p * p * sizeof *ccov);
    double *means = calloc((size_t)n_cls * p, sizeof *means);
    double priors[GRIP_COUNT];
    double *Xc = malloc((size_t)n * p * sizeof *Xc);
    for (int k = 0; k < n_cls; k++) {
        int m = 0;
        for (uint32_t i = 0; i < n; i++) {
            if (y[i] == cls[k]) {
                memcpy(Xc + (size_t)m * p, X + (size_t)i * p, p * sizeof *Xc);
                for (int j = 0; j < p; j++) {
                    means[k * p + j] += X[(size_t)i * p + j];
                }
                m++;
            }
        }
        for (int j = 0; j < p; j++) {
            means[k * p + j] /= m;
        }
        priors[k] = (double)m / n;
        class_cov_auto(Xc, m, p, ccov);
        for (int j = 0; j < p * p; j++) {
            cov[j] += priors[k] * ccov[j];
        }
    }
    free(Xc);
    free(ccov);
    free(X);
    free(y);

    out->n_ch = ch;
    out->n_feat = (uint32_t)p;
    out->n_cls = (uint32_t)n_cls;
    out->win = win;
    out->step = step;
    out->fs = s->fs;
    out->thr = thr;
    out->mean = mean;
    out->scale = scale;
    out->coef = calloc((size_t)n_cls * p, sizeof *out->coef);
    out->intercept = calloc(n_cls, sizeof *out->intercept);
    out->grip_index = calloc(n_cls, sizeof *out->grip_index);
    double *A = malloc((size_t)p * p * sizeof *A);
    int rc = 0;
    for (int k = 0; k < n_cls && rc == 0; k++) {
        memcpy(A, cov, (size_t)p * p * sizeof *A);
        double *w = out->coef + (size_t)k * p;
        memcpy(w, means + (size_t)k * p, p * sizeof *w);
        rc = cholesky_solve(A, p, w);
        double dot = 0.0;
        for (int j = 0; j < p; j++) {
            dot += means[k * p + j] * w[j];
        }
        out->intercept[k] = -0.5 * dot + log(priors[k]);
        out->grip_index[k] = cls[k];
    }
    free(A);
    free(cov);
    free(means);
    if (n_windows_used) {
        *n_windows_used = n;
    }
    if (rc != 0) {
        lda_free(out);
        return -1;
    }
    return 0;
}
