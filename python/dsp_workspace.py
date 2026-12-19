"""Reusable internal sample arrays; never expose them as public output."""
import numpy as np


class DSPWorkspace:
    def __init__(self):
        self.work = np.empty(0)
        self.noise = np.empty(0)

    def oversampled(self, n):
        if len(self.work) < n:
            self.work = np.empty(n)
        return self.work[:n]

    def buffers(self, out, factor, rng):
        n = len(out)*factor
        if len(self.noise) < n:
            self.noise = np.empty(n)
        noise = self.noise[:n]
        rng.random(out=noise)
        noise *= 2.
        noise -= 1.
        if factor == 1:
            return out, noise
        if len(self.work) < n:
            self.work = np.empty(n)
        return self.work[:n], noise
