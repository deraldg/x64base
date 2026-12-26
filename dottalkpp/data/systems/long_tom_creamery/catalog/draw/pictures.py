"""The list of pictures: which model, seen from where, on what. draw(name) makes one."""
from __future__ import annotations

from collections import namedtuple

import numpy as np

from company_kit.pictures.render import Camera

from . import food

# size: pixels. turn, tilt: where the camera stands, degrees. fill: how much of the frame the model takes. shift: how far below the middle
# it sits, as a share of the height. ground: the color it stands on, which the page around it takes over
Shot = namedtuple("Shot", "model size turn tilt fill shift ground view", defaults=(22.0,))
PAGE = (1700, 1160)
PICTURES = {
    "cover": Shot(food.family, (1700, 2200), -90, 25, .84, .14, (.60, .68, .86)),
    "plain": Shot(food.plain, PAGE, -88, 15, .80, .02, (.60, .68, .86)),
    "honey": Shot(food.honey, PAGE, -88, 15, .80, .02, (.93, .80, .46)),
    "berry": Shot(food.berry, PAGE, -88, 17, .80, .02, (.86, .68, .78)),
    "strained": Shot(food.strained, PAGE, -88, 15, .80, .02, (.62, .78, .70)),
    "cheese": Shot(food.cheese, PAGE, -88, 27, .80, .02, (.86, .83, .74)),
}


def draw(name, scale=1.0):
    shot = PICTURES[name]
    model = shot.model()
    w, h = (int(n * scale) for n in shot.size)
    points = np.concatenate([p.reshape(-1, 3) for p, _a, _b in model.patches])
    target, away = (points.min(0) + points.max(0)) / 2, 3 * np.linalg.norm(np.ptp(points, 0))
    for _ in range(6):                                              # step back or closer until it fills its share of the frame
        cam = Camera(target, shot.turn, shot.tilt, away, shot.view)
        x, y, _z = cam.project(points, w, h)
        away *= max(np.ptp(x) / w, np.ptp(y) / h) / shot.fill
        target = target + cam.right * ((x.min() + x.max()) / 2 - w / 2) / (w / 2) / cam.zoom * away \
            - cam.up * ((y.min() + y.max()) / 2 - h * (.5 + shot.shift)) / (w / 2) / cam.zoom * away
    return food.Shop(cam, ground=shot.ground, trees=0.0).draw(model, w, h)
