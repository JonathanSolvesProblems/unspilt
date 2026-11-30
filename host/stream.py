"""Replay streams: the held-out part of a recording, in the format emgd and the C tests read.

Stream file (.unsp, little-endian):
  char[4] "UNSP"; u32 version=1; u32 n_ch; u32 fs; u32 n; f64 volts_per_lsb
  i16 samples[n][n_ch]            (interleaved)
  u8  truth[n]                    (grip index the wearer was asked for; 0 rest; 255 other)
  u8  event[n]                    (0, or 1 + start grip at an attempt start: the test
                                   harness puts the hand in that grip, as the wearer would
                                   by opening or closing it before the next attempt)
  u8  rep[n]                      (Ninapro repetition number, 0 in rest)
"""
from __future__ import annotations

import struct
from dataclasses import dataclass
from pathlib import Path

import numpy as np

MAGIC = b"UNSP"
OTHER = 255


@dataclass
class Stream:
    q: np.ndarray        # (n, ch) int16
    volts_per_lsb: float
    fs: int
    truth: np.ndarray    # (n,) uint8
    event: np.ndarray    # (n,) uint8
    rep: np.ndarray      # (n,) uint8

    @property
    def emg(self) -> np.ndarray:
        return self.q.astype(np.float64) * self.volts_per_lsb

    def save(self, path: Path) -> None:
        n, ch = self.q.shape
        with open(path, "wb") as f:
            f.write(MAGIC)
            f.write(struct.pack("<4Id", 1, ch, self.fs, n, self.volts_per_lsb))
            f.write(np.ascontiguousarray(self.q, dtype="<i2").tobytes())
            for a in (self.truth, self.event, self.rep):
                f.write(np.asarray(a, dtype=np.uint8).tobytes())

    @staticmethod
    def load(path: Path) -> "Stream":
        b = Path(path).read_bytes()
        assert b[:4] == MAGIC
        ver, ch, fs, n, vpl = struct.unpack_from("<4Id", b, 4)
        off = 4 + 24
        q = np.frombuffer(b, dtype="<i2", count=n * ch, offset=off).reshape(n, ch).copy()
        off += n * ch * 2
        tr = np.frombuffer(b, np.uint8, n, off).copy(); off += n
        ev = np.frombuffer(b, np.uint8, n, off).copy(); off += n
        rp = np.frombuffer(b, np.uint8, n, off).copy()
        return Stream(q, vpl, fs, tr, ev, rp)


def quantize(emg: np.ndarray) -> tuple[np.ndarray, float]:
    vpl = float(np.max(np.abs(emg))) / 32000.0
    return np.round(emg / vpl).astype(np.int16), vpl
