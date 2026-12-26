"""The list of pictures: which model, seen from where, on what. draw(name) makes one."""
from __future__ import annotations

from collections import namedtuple

import numpy as np

from . import boats, gear, scenery
from company_kit.pictures.render import Camera, Scene
from company_kit.pictures.shapes import Model

FT = boats.FT
TABLE = (0.80, 0.84, 0.82)          # the table under everything that is not on the water
# size: pixels. turn, tilt: where the camera stands, degrees. fill: how much of the frame the model takes.
# shift: how far below the middle the model sits, as a share of the frame's height.
Shot = namedtuple("Shot", "model size turn tilt fill shift view water level ripple back", defaults=(24.0, None, 0.0, 1.0, None))


def standing(**kind):
    """An outboard motor on its own, standing on its lower end."""
    m = boats.outboard(**kind)
    low = min(p[..., 2].min() for p, _a, _b in m.patches)
    return Model().add(m, (0, 0, -low))


BOAT = (1600, 1180)
ITEM = (900, 700)
PICTURES = {
    "cover": Shot(boats.drift_boat, (1700, 2200), -58, 5.5, .80, .185, 34, (.05, .16, .15), .16, .8, scenery.RIVER),
    "drift-boat": Shot(boats.drift_boat, BOAT, -50, 8.5, .84, .17, 36, (.05, .18, .16), .16, .9, scenery.RIVER),
    "lake-boat": Shot(boats.lake_boat, BOAT, -52, 8.5, .74, .17, 36, (.05, .17, .27), .16, .7, scenery.LAKE),
    "bay-skiff": Shot(boats.bay_skiff, BOAT, -50, 8.5, .78, .17, 36, (.11, .21, .23), .24, 1.1, scenery.BAY),
    "jet-sled": Shot(boats.jet_sled, BOAT, -48, 8.5, .78, .17, 36, (.09, .18, .18), .15, 1.1, scenery.BIG_RIVER),
    "double-ender": Shot(boats.double_ender, BOAT, -52, 8.5, .80, .17, 36, (.05, .14, .09), .12, .7, scenery.WOODS),
    "surf-dory": Shot(boats.surf_dory, BOAT, -50, 8.5, .78, .17, 36, (.05, .19, .23), .16, 1.7, scenery.OCEAN),
    "motor-9.9": Shot(lambda: standing(size=.86, tiller=True), ITEM, -122, 10, .86, 0),
    "motor-60": Shot(lambda: standing(size=1.28, shaft=.44), ITEM, -122, 10, .90, 0),
    "motor-115-jet": Shot(lambda: standing(size=1.42, shaft=.40, jet=True), ITEM, -122, 10, .90, 0),
    "trailer-drift-boat": Shot(lambda: boats.trailer(19 * FT, 1.45), ITEM, -52, 20, .90, 0),
    "trailer-lake-boat": Shot(lambda: boats.trailer(17 * FT, 1.40, r=.26), ITEM, -52, 20, .82, 0),
    "trailer-bay-skiff": Shot(lambda: boats.trailer(21 * FT, 1.70, rollers=True, r=.33), ITEM, -52, 20, .92, 0),
    "trailer-jet-sled": Shot(lambda: boats.trailer(22 * FT, 1.85, r=.33), ITEM, -52, 20, .92, 0),
    "anchor-system": Shot(gear.anchor_system, ITEM, -52, 20, .84, 0),
    "storage-seat": Shot(gear.box_seat, ITEM, -36, 20, .84, 0),
    "oar-set": Shot(gear.oar_set, ITEM, -62, 42, .88, 0),
    "fish-box": Shot(gear.fish_box, ITEM, -52, 20, .82, 0),
    "crab-puller": Shot(gear.crab_puller, ITEM, -52, 20, .84, 0),
    "life-vest": Shot(gear.life_vest, ITEM, -22, 12, .84, 0),
    "bottle": Shot(gear.bottle, ITEM, -40, 14, .84, 0),
    "canteen": Shot(gear.canteen, ITEM, -28, 16, .84, 0),
    "dry-bag": Shot(gear.dry_bag, ITEM, -24, 14, .84, 0),
    "first-aid-kit": Shot(gear.first_aid, ITEM, -62, 38, .82, 0),
}


def draw(name, scale=1.0):
    shot = PICTURES[name]
    model = shot.model()
    w, h = (int(n * scale) for n in shot.size)
    points = np.concatenate([p.reshape(-1, 3) for p, _a, _b in model.patches])
    if shot.water:
        points = points[points[:, 2] > shot.level]
    target, away = (points.min(0) + points.max(0)) / 2, 3 * np.linalg.norm(np.ptp(points, 0))
    for _ in range(6):                                      # step back or closer until it fills its share of the frame
        cam = Camera(target, shot.turn, shot.tilt, away, shot.view)
        x, y, _z = cam.project(points, w, h)
        away *= max(np.ptp(x) / w, np.ptp(y) / h) / shot.fill
        target = target + cam.right * ((x.min() + x.max()) / 2 - w / 2) / (w / 2) / cam.zoom * away \
            - cam.up * ((y.min() + y.max()) / 2 - h * (.5 + shot.shift)) / (w / 2) / cam.zoom * away
    scene = Scene(cam, water=shot.water, ground=TABLE, level=shot.level, ripple=shot.ripple, backdrop=shot.back)
    return scene.draw(model, w, h)
