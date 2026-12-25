"""What is behind the boats: sky, mist, and rows of hills with firs on them. A backdrop turns a direction into a color."""
from __future__ import annotations

import numpy as np


def _wave(a, seed, pieces):
    """A repeatable wavy line around the horizon, about -1 to 1."""
    out = np.zeros_like(a)
    for i in range(pieces):
        f = 3 * 1.83 ** i
        out += np.sin(a * f + seed * (i + 1.7) + 1.3 * np.sin(a * f * 0.37 + seed * i)) / 1.6 ** i
    return out / 2.2


def _pick(n, seed):
    h = np.sin(n * 127.1 + seed * 311.7) * 43758.5453
    return h - np.floor(h)


def _firs(a, seed, width, height):
    """Tops of a row of firs: pointed, uneven, with some gaps."""
    top = np.zeros_like(a)
    for row in range(3):
        k = a / width + row * 0.37
        n = np.floor(k)
        across = abs(k - n - 0.5 - 0.3 * (_pick(n, seed + row) - 0.5)) * 2
        tall = 0.35 + 0.65 * _pick(n, seed + row + 9)
        rough = 0.10 * abs(np.sin(across * 26))                      # branches
        top = np.maximum(top, tall * (1 - across * 1.25 - rough * across))
    return np.clip(top, 0, 1) * height


class Backdrop:
    """layers, far to near: (height of the hill, unevenness, fir width, fir height, color, seed), angles in degrees."""
    def __init__(self, high, low, layers, mist=(0.86, 0.90, 0.90), stacks=()):
        self.high, self.low, self.mist = (np.array(c, float) for c in (high, low, mist))
        self.layers, self.stacks = layers, stacks

    def __call__(self, d):
        up = np.degrees(np.arcsin(np.clip(d[..., 2], -1, 1)))
        a = np.arctan2(d[..., 1], d[..., 0])
        k = np.clip(up / 30, 0, 1)[..., None] ** 0.7
        out = self.low * (1 - k) + self.high * k
        cloud = np.clip(_wave(a + up * 0.09, 4.0, 5) + 0.5 * _wave(up * 0.35 + a, 8.0, 4) + 0.1, 0, 1)[..., None]
        out = out * (1 - 0.35 * cloud) + 0.35 * cloud * np.array([1.0, 1.0, 0.99])
        for hill, uneven, width, height, color, seed in self.layers:
            line = hill + uneven * _wave(a, seed, 4) + _firs(a, seed, np.radians(width), height)
            cover = np.clip((line - up) / 0.05 + 0.5, 0, 1)[..., None]
            deep = np.clip(up / max(hill, 0.1), 0, 1)[..., None]       # mist gathers at the foot of each hill
            thin = min(1.0, 1.7 * float(np.mean(color)))                 # less of it on the nearest
            tone = np.array(color) * (1 - 0.55 * thin * (1 - deep)) + self.mist * 0.55 * thin * (1 - deep)
            out = out * (1 - cover) + tone * cover
        for where, wide, tall, color in self.stacks:                   # a rock standing in the sea
            x = (np.degrees(a) - where) / wide
            line = tall * np.clip(1 - abs(x) ** 2.6, 0, 1) * (1 + 0.10 * _wave(a * 9, 3.0, 5))
            cover = np.clip((line - up) / 0.05 + 0.5, 0, 1)[..., None] * (abs(x) < 1)[..., None]
            tone = np.array(color) * (0.8 + 0.5 * _wave(a * 40 + 0.10 * np.sin(up * 9), 5.0, 6)[..., None] * 0.25)
            out = out * (1 - cover) + tone * cover
        return out


FAR, MID, NEAR = (0.52, 0.62, 0.65), (0.27, 0.38, 0.38), (0.075, 0.135, 0.115)
RIVER = Backdrop((0.50, 0.66, 0.80), (0.86, 0.90, 0.90),
                 [(7.5, 1.6, .22, .5, FAR, 2.0), (4.4, 1.3, .42, 1.0, MID, 5.0), (1.3, .5, .85, 2.7, NEAR, 7.0)])
LAKE = Backdrop((0.36, 0.57, 0.80), (0.84, 0.90, 0.94),
                [(5.6, 2.6, .10, .12, (0.60, 0.68, 0.76), 3.0), (3.0, .9, .22, .5, (0.36, 0.47, 0.52), 6.0), (.8, .3, .50, 1.5, (0.10, 0.18, 0.16), 9.0)])
BAY = Backdrop((0.46, 0.60, 0.72), (0.88, 0.90, 0.89),
               [(2.8, .8, .16, .25, (0.58, 0.66, 0.70), 4.0), (1.3, .5, .28, .55, (0.34, 0.44, 0.45), 8.0)])
BIG_RIVER = Backdrop((0.45, 0.60, 0.74), (0.90, 0.89, 0.84),
                     [(6.2, 1.9, .16, .3, (0.60, 0.65, 0.66), 7.0), (3.4, .8, .3, .7, (0.33, 0.42, 0.39), 3.0), (.7, .4, .60, 1.7, (0.12, 0.18, 0.13), 1.0)])
WOODS = Backdrop((0.50, 0.62, 0.70), (0.88, 0.90, 0.86),
                 [(5.5, 1.2, .3, .8, (0.45, 0.54, 0.50), 1.0), (2.4, .7, .9, 3.2, (0.17, 0.25, 0.19), 4.0), (.9, .3, 1.3, 3.8, (0.07, 0.12, 0.085), 6.0)])
OCEAN = Backdrop((0.42, 0.60, 0.78), (0.90, 0.92, 0.90), [], stacks=[(127, 4.6, 3.7, (0.30, 0.33, 0.33)), (118.5, 1.5, 1.7, (0.36, 0.40, 0.40))])
