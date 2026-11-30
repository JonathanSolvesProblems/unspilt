#ifndef EMG_FEATURES_H
#define EMG_FEATURES_H

#define EMG_FEATS_PER_CH 4

/* Time-domain features for one window, matching host/features.py exactly.
 * x:   n samples of ch channels, interleaved (x[i * ch + c]), in volts
 * thr: per-channel noise threshold for zero crossings and slope sign changes
 * out: ch * 4 values, per channel: log MAV, log waveform length per sample,
 *      zero-crossing rate, slope-sign-change rate */
void emg_features(const double *x, int n, int ch, const double *thr, double *out);

#endif
