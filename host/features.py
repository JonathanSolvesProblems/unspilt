"""Time-domain EMG features, written to match src/common/emg_features.c line for line.

Per channel, per window: log mean absolute value, log waveform length per sample,
zero-crossing rate and slope-sign-change rate (Hudgins et al. 1993), the last two with a
per-channel noise threshold learned from the wearer's rest data.
"""
from __future__ import annotations

import numpy as np

EPS = 1e-12
FEATS_PER_CHANNEL = 4


def window_starts(n: int, win: int, step: int) -> np.ndarray:
    if n < win:
        return np.zeros(0, dtype=np.int64)
    return np.arange(0, n - win + 1, step, dtype=np.int64)


def features_for_window(x: np.ndarray, thr: np.ndarray) -> np.ndarray:
    """x: (win, ch) samples; thr: (ch,) noise threshold. Returns (ch * 4,)."""
    n = x.shape[0]
    mav = np.mean(np.abs(x), axis=0)
    d = np.diff(x, axis=0)
    wl = np.sum(np.abs(d), axis=0) / (n - 1)
    a, b = x[:-1], x[1:]
    zc = np.sum((a * b < 0) & (np.abs(a - b) >= thr), axis=0) / (n - 1)
    d1, d2 = d[:-1], d[1:]
    ssc = np.sum((d1 * d2 < 0) & ((np.abs(d1) >= thr) | (np.abs(d2) >= thr)), axis=0) / (n - 2)
    out = np.empty((x.shape[1], FEATS_PER_CHANNEL))
    out[:, 0] = np.log(mav + EPS)
    out[:, 1] = np.log(wl + EPS)
    out[:, 2] = zc
    out[:, 3] = ssc
    return out.ravel()


AR_ORDER = 4


def ar_coeffs(x: np.ndarray, order: int = AR_ORDER) -> np.ndarray:
    """Autoregressive coefficients per channel by Levinson-Durbin on the biased
    autocorrelation (same recursion as the C code). x: (win, ch) -> (ch, order)."""
    n, ch = x.shape
    xc = x - x.mean(axis=0)
    r = np.empty((order + 1, ch))
    for lag in range(order + 1):
        r[lag] = np.sum(xc[: n - lag] * xc[lag:], axis=0) / n
    a = np.zeros((order + 1, ch))
    a[0] = 1.0
    err = r[0].copy()
    live = err > EPS
    safe_err = np.where(live, err, 1.0)
    for i in range(1, order + 1):
        acc = r[i] + np.sum(a[1:i] * r[i - 1:0:-1], axis=0)
        kk = np.where(live, -acc / safe_err, 0.0)
        a_prev = a.copy()
        for j in range(1, i):
            a[j] = a_prev[j] + kk * a_prev[i - j]
        a[i] = kk
        err = err * (1.0 - kk * kk)
        live = live & (err > EPS)
        safe_err = np.where(live, err, 1.0)
    return a[1:].T.copy()


def extract(emg: np.ndarray, starts: np.ndarray, win: int, thr: np.ndarray,
            ar: bool = False) -> np.ndarray:
    """features_for_window (plus AR coefficients if ar) over many windows."""
    ch = emg.shape[1]
    width = ch * (FEATS_PER_CHANNEL + (AR_ORDER if ar else 0))
    out = np.empty((starts.size, width))
    for i, s in enumerate(starts):
        w = emg[s:s + win]
        td = features_for_window(w, thr)
        if ar:
            out[i] = np.concatenate([td, ar_coeffs(w).ravel()])
        else:
            out[i] = td
    return out


def rest_threshold(emg_rest: np.ndarray, k: float = 1.0) -> np.ndarray:
    """Noise threshold per channel: k times the mean absolute sample-to-sample step at rest."""
    return k * np.mean(np.abs(np.diff(emg_rest, axis=0)), axis=0)
