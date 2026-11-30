"""The grip controller's decision rule, mirrored by src/common/grip_controller.c.

Works the way multi-grip hands are used: from open, the wearer selects a grip by holding
its muscle pattern; once closed, the only way out of a grip is an explicit "open". Closing
needs K_CLOSE agreeing decisions at confidence THETA_CLOSE or above; letting go needs
K_OPEN agreeing "open" decisions at THETA_OPEN or above, because a dropped mug costs more
than a release that comes a moment late. Rest, low confidence, a late answer or no answer
all mean the same thing: keep the current grip.

RawController is the ablation: act on every decision as it arrives.
"""
from __future__ import annotations

from dataclasses import dataclass

REST, OPEN = 0, 1  # indices into GRIP_ORDER


@dataclass
class GripController:
    k_close: int = 2
    k_open: int = 4
    theta_close: float = 0.6
    theta_open: float = 0.7
    grip: int = OPEN
    pending: int = -1
    count: int = 0

    def reset(self, grip: int) -> None:
        self.grip, self.pending, self.count = grip, -1, 0

    def step(self, cls: int | None, conf: float, on_time: bool = True) -> bool:
        """Feed one decision. Returns True if the hand moved."""
        if cls is None or not on_time or cls == REST:
            self.pending, self.count = -1, 0
            return False
        if self.grip == OPEN:
            wanted_ok = cls != OPEN and conf >= self.theta_close
            need = self.k_close
        else:
            wanted_ok = cls == OPEN and conf >= self.theta_open
            need = self.k_open
        if not wanted_ok:
            self.pending, self.count = -1, 0
            return False
        if cls == self.pending:
            self.count += 1
        else:
            self.pending, self.count = cls, 1
        if self.count >= need:
            self.grip, self.pending, self.count = cls, -1, 0
            return True
        return False


@dataclass
class RawController:
    """Ablation: move to whatever the decoder says, every time, except rest."""
    grip: int = OPEN

    def reset(self, grip: int) -> None:
        self.grip = grip

    def step(self, cls: int | None, conf: float, on_time: bool = True) -> bool:
        if cls is None or cls == REST or cls == self.grip:
            return False
        self.grip = cls
        return True
