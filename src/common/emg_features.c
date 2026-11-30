#include "emg_features.h"

#include <math.h>

#define EPS 1e-12

void emg_features(const double *x, int n, int ch, const double *thr, double *out)
{
    for (int c = 0; c < ch; c++) {
        double sum_abs = 0.0, wl = 0.0;
        int zc = 0, ssc = 0;
        const double t = thr[c];
        for (int i = 0; i < n; i++) {
            sum_abs += fabs(x[i * ch + c]);
        }
        for (int i = 0; i + 1 < n; i++) {
            const double a = x[i * ch + c];
            const double b = x[(i + 1) * ch + c];
            const double d = b - a;
            wl += fabs(d);
            if (a * b < 0.0 && fabs(a - b) >= t) {
                zc++;
            }
        }
        for (int j = 1; j + 1 < n; j++) {
            const double d1 = x[j * ch + c] - x[(j - 1) * ch + c];
            const double d2 = x[(j + 1) * ch + c] - x[j * ch + c];
            if (d1 * d2 < 0.0 && (fabs(d1) >= t || fabs(d2) >= t)) {
                ssc++;
            }
        }
        double *o = out + c * EMG_FEATS_PER_CH;
        o[0] = log(sum_abs / n + EPS);
        o[1] = log(wl / (n - 1) + EPS);
        o[2] = (double)zc / (n - 1);
        o[3] = (double)ssc / (n - 2);
    }
}
