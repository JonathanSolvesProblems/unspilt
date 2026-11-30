"""Train the per-wearer grip decoder and write it in the format src/common/lda.c reads.

Model file (.ulda, little-endian):
  char[4] "ULDA"; u32 version=1; u32 n_ch; u32 n_feat; u32 n_cls; u32 win; u32 step; u32 fs
  f64 thr[n_ch]; f64 mean[n_feat]; f64 scale[n_feat]
  f64 coef[n_cls][n_feat]; f64 intercept[n_cls]
  i32 grip_index[n_cls]   (index into GRIP_ORDER: 0 rest, 1 open, 2 power, ...)
"""
from __future__ import annotations

import struct
from dataclasses import dataclass
from pathlib import Path

import numpy as np
from sklearn.discriminant_analysis import LinearDiscriminantAnalysis
from sklearn.preprocessing import StandardScaler

from features import FEATS_PER_CHANNEL, extract, rest_threshold

MAGIC = b"ULDA"


@dataclass
class Model:
    thr: np.ndarray        # (ch,)
    mean: np.ndarray       # (feat,)
    scale: np.ndarray      # (feat,)
    coef: np.ndarray       # (cls, feat)
    intercept: np.ndarray  # (cls,)
    grip_index: np.ndarray  # (cls,) int
    win: int
    step: int
    fs: int

    @property
    def n_ch(self) -> int:
        return self.thr.size

    def proba(self, X: np.ndarray) -> np.ndarray:
        z = (X - self.mean) / self.scale
        d = z @ self.coef.T + self.intercept
        d = d - d.max(axis=1, keepdims=True)
        e = np.exp(d)
        return e / e.sum(axis=1, keepdims=True)

    def decide(self, X: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
        p = self.proba(X)
        k = np.argmax(p, axis=1)
        return self.grip_index[k], p[np.arange(len(k)), k]

    def save(self, path: Path) -> None:
        n_cls, n_feat = self.coef.shape
        with open(path, "wb") as f:
            f.write(MAGIC)
            f.write(struct.pack("<7I", 1, self.n_ch, n_feat, n_cls, self.win, self.step, self.fs))
            for arr in (self.thr, self.mean, self.scale, self.coef.ravel(), self.intercept):
                f.write(np.asarray(arr, dtype="<f8").tobytes())
            f.write(np.asarray(self.grip_index, dtype="<i4").tobytes())

    @staticmethod
    def load(path: Path) -> "Model":
        b = Path(path).read_bytes()
        assert b[:4] == MAGIC
        ver, n_ch, n_feat, n_cls, win, step, fs = struct.unpack_from("<7I", b, 4)
        off = 32
        def take(n, dt="<f8"):
            nonlocal off
            a = np.frombuffer(b, dtype=dt, count=n, offset=off)
            off += a.nbytes
            return a.copy()
        thr, mean, scale = take(n_ch), take(n_feat), take(n_feat)
        coef = take(n_cls * n_feat).reshape(n_cls, n_feat)
        intercept = take(n_cls)
        gi = take(n_cls, "<i4")
        return Model(thr, mean, scale, coef, intercept, gi, win, step, fs)


def train_from_stream(st, win: int, step: int, rest_seconds: float = 60.0) -> tuple[Model, int]:
    """Train from a calibration stream exactly as src/common/lda_train.c does on the device:
    grid windows whose first and last samples carry the same prompt (255 = ignore), rest
    windows thinned evenly to one class's worth, the noise threshold from the first
    rest_seconds of rest samples. Returns the model and the number of windows used."""
    from features import window_starts as _ws
    emg = st.emg
    truth = st.truth
    starts = _ws(len(truth), win, step)
    ends = starts + win - 1
    y_end = truth[ends].astype(int)
    ok = (y_end != 255) & (y_end < 7) & (truth[starts] == truth[ends])
    sel = np.flatnonzero(ok & (y_end != 0))
    rest = np.flatnonzero(ok & (y_end == 0))
    n_move_cls = len(set(y_end[sel].tolist()))
    keep = len(sel) // max(1, n_move_cls)
    if len(rest) > keep:
        rest = rest[(np.arange(keep, dtype=np.int64) * len(rest)) // keep]
    order = np.sort(np.concatenate([sel, rest]))
    rest_idx = np.flatnonzero(truth == 0)[: int(rest_seconds * st.fs)]
    thr = np.mean(np.abs(np.diff(emg[rest_idx], axis=0)), axis=0)
    m = train(emg, y_end[order], starts[order], win, step, st.fs, None, thr=thr)
    return m, int(len(order))


def train(emg: np.ndarray, y_win: np.ndarray, starts: np.ndarray, win: int, step: int, fs: int,
          rest_emg: np.ndarray | None, thr: np.ndarray | None = None) -> Model:
    """emg: (n, ch); starts: window starts used for training; y_win: grip index per window."""
    if thr is None:
        thr = rest_threshold(rest_emg)
    X = extract(emg, starts, win, thr)
    scaler = StandardScaler().fit(X)
    lda = LinearDiscriminantAnalysis(solver="lsqr", shrinkage="auto").fit(scaler.transform(X), y_win)
    coef = np.atleast_2d(lda.coef_)
    intercept = np.atleast_1d(lda.intercept_)
    if coef.shape[0] == 1:  # two-class case: sklearn stores one row
        coef = np.vstack([-coef, coef]) / 2.0
        intercept = np.array([-intercept[0], intercept[0]]) / 2.0
    scale = np.where(scaler.scale_ > 0, scaler.scale_, 1.0)
    m = Model(thr, scaler.mean_.copy(), scale, coef, intercept, lda.classes_.astype(np.int32), win, step, fs)
    assert X.shape[1] == thr.size * FEATS_PER_CHANNEL
    return m
