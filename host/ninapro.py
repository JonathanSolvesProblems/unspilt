"""Load Ninapro DB3 (11 transradial amputees, Delsys Trigno, 12 channels at 2 kHz).

Atzori et al., "Electromyography data for non-invasive naturally-controlled robotic hand
prostheses", Scientific Data 1, 140053 (2014). Files: https://ninapro.hevs.ch/instructions/DB3.html
"""
from __future__ import annotations

import io
import zipfile
from dataclasses import dataclass
from pathlib import Path

import numpy as np
import scipy.io

FS = 2000  # Hz, Delsys Trigno as stored in DB3

# The grips a multi-grip hand offers, mapped to Ninapro movement numbers
# (DB2/DB3 numbering: exercise B is 1-17, exercise C is 18-40).
GRIPS = {
    0: "rest",
    5: "open",       # B5  abduction of all fingers
    18: "power",     # C18 large diameter grasp (a mug)
    30: "tripod",    # C30 tripod grasp
    32: "pinch",     # C32 tip pinch grasp
    34: "lateral",   # C34 lateral (key) grasp
    7: "point",      # B7  pointing index
}
GRIP_ORDER = [0, 5, 18, 30, 32, 34, 7]
GRIP_NAMES = [GRIPS[m] for m in GRIP_ORDER]

# Atzori et al. protocol: train on repetitions 1, 3, 4, 6; test on 2 and 5.
TRAIN_REPS = (1, 3, 4, 6)
TEST_REPS = (2, 5)


@dataclass
class Recording:
    subject: int
    emg: np.ndarray        # (n, channels) float64, volts
    label: np.ndarray      # (n,) movement number per sample (restimulus; 0 = rest)
    rep: np.ndarray        # (n,) repetition number per sample (rerepetition; 0 = rest)
    channels: int


def _load_mat_from_zip(zf: zipfile.ZipFile, name: str) -> dict:
    with zf.open(name) as fh:
        return scipy.io.loadmat(io.BytesIO(fh.read()))


def load_subject(zip_path: Path, subject: int) -> Recording:
    """Concatenate exercises 1 and 2 (B and C) of one subject."""
    emgs, labels, reps = [], [], []
    with zipfile.ZipFile(zip_path) as zf:
        names = sorted(n for n in zf.namelist()
                       if n.lower().endswith(".mat") and not n.startswith("__MACOSX"))
        for ex in ("E1", "E2"):
            match = [n for n in names if f"_{ex}_" in n.upper()]
            if not match:
                raise FileNotFoundError(f"{zip_path}: no {ex} file in {names}")
            m = _load_mat_from_zip(zf, match[0])
            emg = np.asarray(m["emg"], dtype=np.float64)
            lab = np.asarray(m["restimulus"]).ravel().astype(np.int32)
            rep = np.asarray(m["rerepetition"]).ravel().astype(np.int32)
            emgs.append(emg)
            labels.append(lab)
            reps.append(rep)
    emg = np.concatenate(emgs)
    # Some DB3 subjects have fewer usable electrodes (stump size); those columns are zero.
    live = np.flatnonzero(np.abs(emg).sum(axis=0) > 0)
    return Recording(subject, emg[:, live], np.concatenate(labels), np.concatenate(reps), live.size)
