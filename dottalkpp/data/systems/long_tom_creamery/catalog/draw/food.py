"""The tubs, the cup, the cheese, and what goes in them, as models. Shapes and sizes are our own; nothing copies a maker's package. Meters."""
from __future__ import annotations

import numpy as np

from company_kit.pictures import render
from company_kit.pictures.shapes import Model, turn, unit

from . import labels

TUB, CUP = (.0465, .0580, .132), (.0290, .0375, .066)           # radius at the bottom, at the top, height
WHEEL = (.0680, .058)                                             # two pounds
FRONT = -90.0                                                      # the way the camera looks at a label, degrees
render.MATERIALS.update({
    "yogurt": ((.93, .92, .885), 0.0, .42, None), "yogurt_berry": ((.80, .50, .62), 0.0, .42, None), "yogurt_honey": ((.92, .87, .75), 0.0, .42, None),
    "paper": ((.90, .90, .87), 0.0, .7, None), "lid": ((.90, .91, .90), 0.0, .35, None), "stone": ((.80, .83, .85), 0.0, .30, None), "stone_in": ((.86, .87, .86), 0.0, .25, None),
    "honey": ((.80, .40, .045), 0.0, .10, None), "wood_spoon": ((.70, .47, .25), 0.0, .45, "wood"), "blueberry": ((.075, .095, .23), 0.0, .55, None),
    "crown": ((.035, .045, .11), 0.0, .7, None), "wax": ((.055, .075, .29), 0.0, .28, None), "cheese": ((.86, .66, .30), 0.0, .55, None),
    "board": ((.52, .33, .18), 0.0, .5, "wood")})
PRINTS = {}             # material: (kind of print, its picture, middle x, middle y, bottom or None, height or radius, front)


def printed(*what):
    """A material of its own for each thing with a label, because the label depends on where the thing stands."""
    name = f"print{len(PRINTS)}"
    PRINTS[name] = what
    render.MATERIALS[name] = ((1, 1, 1), 0.0, .38, name)
    if name not in render.NAMES:
        render.NAMES.append(name)
    return name


for _name in render.MATERIALS:
    if _name not in render.NAMES:
        render.NAMES.append(_name)


class Shop(render.Scene):
    """The kit's scene, which also knows what is printed where."""
    def pattern(self, name, p, n, color):
        if name not in PRINTS:
            return super().pattern(name, p, n, color)
        kind, art, x, y, low, size, front = PRINTS[name]
        dx, dy = p[..., 0] - x, p[..., 1] - y
        if kind == "around":
            u = ((np.degrees(np.arctan2(dy, dx)) - front) / 360 + .5) % 1.0
            return labels.look_up(art, u, (p[..., 2] - low) / size), n
        a = np.radians(front + 90)
        across, up = dx * np.cos(a) + dy * np.sin(a), -dx * np.sin(a) + dy * np.cos(a)
        return labels.look_up(art, across / size / 2 + .5, up / size / 2 + .5), n


def vessel(flavor, at, front=FRONT, shape=TUB, lid=True, fill=None, top=0.92):
    """A tub or a cup standing at (x, y). fill: a material to see inside when the lid is off."""
    low, high, tall = shape
    x, y = at
    m = Model()
    z0, z1 = tall * .035, tall * .945
    side = printed("around", labels.label(flavor, (z1 - z0) / (2 * np.pi * (low + high) / 2)), x, y, z0, z1 - z0, front)
    r = lambda z: low + (high - low) * z / tall  # noqa: E731
    up = [0, 0, 1]
    m.lathe([(0, .0005), (low, .0005), (r(z0), z0)], [x, y, 0], up, "paper", n=96)
    m.lathe([(r(z), z) for z in np.linspace(z0, z1, 12)], [x, y, 0], up, side, n=120)
    if lid:
        art = printed("on top", labels.round_label(flavor), x, y, None, high * .90, front)
        e = high * 1.045
        m.lathe([(r(z1), z1), (e, z1), (e * 1.004, z1 + tall * .004), (e, tall * 1.018), (e * .985, tall * 1.028), (high * .955, tall * 1.028), (high * .935, tall * 1.012), (high * .90, tall * 1.010)],
                [x, y, 0], up, "lid", n=120)
        m.lathe([(high * .90, tall * 1.010), (high * .45, tall * 1.010), (0, tall * 1.010)], [x, y, 0], up, art, n=96)
    else:
        a = np.linspace(0, 2 * np.pi, 97)
        m.lathe([(r(z1), z1), (r(tall), tall * .985)], [x, y, 0], up, "paper", n=120)
        m.tube(np.column_stack([x + high * np.cos(a), y + high * np.sin(a), 0 * a + tall * .99]), high * .030, "paper", n=10, caps=False)
        m.lathe([(high * .985, tall * .98), (r(tall * top) * .975, tall * top)], [x, y, 0], up, "paper", n=96)
        m.add(swirl(high * .965 * r(tall * top) / high, high * .10, fill or "yogurt"), [x, y, tall * top])
    return m


def swirl(radius, rise, mat, turns=2.3, seed=0.0):
    """The top of a soft thing that a spoon went around in."""
    r, a = np.linspace(0, 1, 40), np.linspace(0, 2 * np.pi, 121)
    R, A = np.meshgrid(r, a, indexing="ij")
    wave = np.cos(turns * 2 * np.pi * R - A + seed)
    soft = np.clip(R * 5, 0, 1) * np.clip((1 - R) * 5, 0, 1)
    z = rise * (.55 * (1 - R ** 2) + .32 * wave * soft + .08 * np.sin(3 * A + 4 * R) * soft)
    return Model().grid(np.stack([radius * R * np.cos(A), radius * R * np.sin(A), z], -1), mat)


def bowl(at, r=.066, mat="stone", fill="yogurt", rise=.017):
    x, y = at
    outer = [(0, .003), (r * .42, .003), (r * .44, 0), (r * .50, 0), (r * .52, .005), (r * .74, r * .14), (r * .92, r * .36), (r, r * .62)]
    inner = [(r * 1.0, r * .62), (r * .985, r * .645), (r * .96, r * .63), (r * .90, r * .44)]
    m = Model().lathe(outer, [x, y, 0], [0, 0, 1], mat, n=96).lathe(inner, [x, y, 0], [0, 0, 1], "stone_in", n=96)
    return m.add(swirl(r * .905, rise, fill, turns=1.8, seed=1.0), [x, y, r * .47])


def spoon(start, way, length=.15, mat="wood_spoon", tilt=0.0):
    """Lies or leans: from its bowl at start, along way (degrees)."""
    m = Model()
    k = np.concatenate([[0, .004, .015], np.linspace(.04, .96, 24), [.985, .996, 1]])
    wide = np.interp(k, [0, .004, .015, .05, .14, .24, .32, .42, .96, .985, .996, 1], [.0004, .0045, .0085, .0135, .018, .014, .006, .0046, .0064, .0056, .0036, .0004])
    m.loft([np.column_stack([np.full(24, t * length), w * np.cos(np.linspace(0, 2 * np.pi, 24, endpoint=False)),
                             .0045 + .0035 * np.sin(np.linspace(0, 2 * np.pi, 24, endpoint=False))]) for t, w in zip(k, wide)], mat)
    return Model().add(m, start, turn("z", way) @ turn("y", -tilt))


def blueberry(at, r, seed):
    m = Model().ball([0, 0, 0], [r, r, r * .90], "blueberry", n=18)
    a = np.linspace(0, 2 * np.pi, 21)
    crown = r * (.30 + .10 * (np.arange(21) % 4 > 1))
    m.tube(np.column_stack([crown * np.cos(a), crown * np.sin(a), np.full(21, r * .87)]), r * .07, "crown", n=6, caps=False)
    m.lathe([(0, .82 * r), (r * .27, .86 * r)], [0, 0, 0], [0, 0, 1], "crown", n=16)
    spin = np.random.default_rng(seed)
    return Model().add(m, at, turn("z", spin.uniform(0, 360)) @ turn("x", spin.uniform(-70, 40)))


def scatter(places, r=.0072, seed=3, low=0.0):
    pick, m = np.random.default_rng(seed), Model()
    for i, (x, y) in enumerate(places):
        s = r * pick.uniform(.85, 1.12)
        m.add(blueberry([x, y, low + s * .90], s, seed * 100 + i))
    return m


# ------------------------------------------------------------------ one picture each
def plain():
    m = vessel("plain", (0, 0))
    m.add(bowl((.128, -.030), rise=.011))
    return m.add(spoon([.165, -.115, 0], 172, .15))


def honey():
    m = vessel("honey", (0, 0))
    x, y, r = .118, -.012, .036
    m.lathe([(0, .002), (r * .96, .002), (r, .006), (r, .052), (r * .94, .060)], [x, y, 0], [0, 0, 1], "honey", n=72)          # a jar, nearly full
    m.lathe([(r * .94, .060), (r * .90, .066), (r * .97, .068), (r * .97, .074), (r * .90, .075), (r * .88, .062)], [x, y, 0], [0, 0, 1], "stone_in", n=72)
    m.lathe([(r * .90, .063), (0, .0635)], [x, y, 0], [0, 0, 1], "honey", n=48)
    way = unit([.42, -.10, .80])                                    # the dipper leans in the jar
    foot = np.array([x - .010, y, .050])
    m.tube([foot, foot + way * .135], .0034, "wood_spoon", n=12)
    m.ball(foot + way * .135, [.0052, .0052, .0052], "wood_spoon", n=12)
    b = np.array([.075, -.098, 0])                                  # and a second one lies in what it dripped
    a = np.linspace(0, 2 * np.pi, 80)
    edge = .021 * (1 + .16 * np.sin(2 * a + .6) + .10 * np.sin(3 * a))
    m.loft([np.column_stack([b[0] + f * 1.35 * edge * np.cos(a), b[1] + f * edge * np.sin(a), np.full(80, z)]) for f, z in ((1, .0004), (.985, .0022), (.93, .0032), (.5, .0036), (.02, .0037))],
           "honey", caps=False)
    along = unit([1, .16, .06])
    for i in range(7):
        c = b + [-.010, 0, .0135] + along * (i * .0056)
        r2 = .0112 * np.sin(np.pi * (i + 1.3) / 8.4) ** .5
        m.lathe([(0, -.0018), (r2 * .92, -.0018), (r2, 0), (r2 * .92, .0018), (0, .0018)], c, along, "wood_spoon", n=36)
    return m.tube([b + [-.012, 0, .0135], b + [-.010, 0, .0135] + along * .15], .0034, "wood_spoon", n=12)


def berry():
    m = vessel("berry", (0, 0), shape=CUP)
    m.add(vessel("berry", (.092, .012), shape=CUP, lid=False, fill="yogurt_berry", front=-86))
    m.add(scatter([(.086, .004), (.099, .016), (.090, .020), (.103, .003)], r=.0066, seed=5, low=.0635))
    return m.add(scatter([(.040, -.048), (.056, -.052), (.049, -.063), (.071, -.044), (-.047, -.036), (-.040, -.050), (.118, -.040), (.132, -.030), (.014, -.066)]))


def strained():
    m = vessel("strained", (0, 0))
    m.add(bowl((.128, -.030), rise=.034))
    return m.add(spoon([.132, -.040, .046], 20, .16, tilt=33))


def wheel(at=(0, 0), cut=0.0, front=FRONT, base=0.0):
    """A cheese in dark blue wax. cut: how many degrees are taken out of it, on the side one sees."""
    r, h = WHEEL
    x, y = at
    m = Model()
    a = np.radians(np.linspace(cut / 2, 360 - cut / 2, 120) + front + 38) if cut else np.linspace(0, 2 * np.pi, 121)
    profile = [(r * .90, 0), (r * .975, h * .05), (r, h * .16), (r, h * .84), (r * .975, h * .95), (r * .90, h)]
    m.grid([np.column_stack([x + q * np.cos(a), y + q * np.sin(a), np.full(len(a), base + z)]) for q, z in profile], "wax")
    m.grid([np.column_stack([x + q * np.cos(a), y + q * np.sin(a), np.full(len(a), base + h)]) for q in (r * .90, r * .80)], "wax")
    art = printed("on top", labels.round_label("cheese"), x, y, None, r * .80, front)
    m.grid([np.column_stack([x + q * np.cos(a), y + q * np.sin(a), np.full(len(a), base + h + .0004)]) for q in (r * .80, r * .4, 0)], art)
    if cut:
        for end in (a[0], a[-1]):
            m.add(cut_face(r, h, end), [x, y, base])
    return m


def cut_face(r, h, a):
    """The inside: cheese up to the wax."""
    way = np.array([np.cos(a), np.sin(a), 0])
    edge = [(0, 0), (.90, 0), (.975, .05), (1, .16), (1, .84), (.975, .95), (.90, 1), (0, 1)]
    ring = lambda f: np.array([way * r * q * f + [0, 0, h * (.5 + (z - .5) * f2(f))] for q, z in edge])  # noqa: E731
    f2 = lambda f: 1 - (1 - f) * 1.3  # noqa: E731
    off = np.cross(way, [0, 0, 1]) * .0002
    m = Model().flat(ring(1.0), "wax")
    for k in (1, -1):
        m.flat(ring(.965) + off * k, "cheese")
    return m


def wedge(at, turn_to, angle=42):
    r, h = WHEEL
    a = np.radians(np.linspace(-angle / 2, angle / 2, 24))
    m = Model()
    profile = [(r * .90, 0), (r * .975, h * .05), (r, h * .16), (r, h * .84), (r * .975, h * .95), (r * .90, h)]
    m.grid([np.column_stack([q * np.cos(a), q * np.sin(a), np.full(24, z)]) for q, z in profile], "wax")
    for z in (0, h):
        m.flat(np.vstack([[[0, 0, z]], np.column_stack([r * .90 * np.cos(a), r * .90 * np.sin(a), np.full(24, z)])]), "wax")
    for end in (a[0], a[-1]):
        m.add(cut_face(r, h, end))
    return Model().add(m, at, turn("z", turn_to))


def cheese():
    m = Model().box([.035, -.005, .009], [.29, .185, .018], "board", r=.012)
    m.add(wheel((0, 0), cut=44, base=.018))
    return m.add(wedge([.085, -.032, .018], 9))


def family():
    """All five in a row, for the cover: the river runs on from one to the next."""
    m = Model()
    for i, flavor in enumerate(("strained", "plain", "honey")):
        m.add(vessel(flavor, (.126 * (i - 1), 0)))
    m.add(vessel("berry", (-.088, -.180), shape=CUP))
    m.add(wheel((.068, -.200)))
    return m.add(scatter([(-.026, -.196), (-.034, -.216), (-.018, -.226), (-.146, -.186), (-.152, -.208)], r=.0072))
