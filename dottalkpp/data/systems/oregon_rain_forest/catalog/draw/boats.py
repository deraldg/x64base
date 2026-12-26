"""The six boats, their motors and trailers, as models.

Lengths come from the product names. Every other measure here is an estimate made for drawing, not a plan to build from.
"""
from __future__ import annotations

import numpy as np

from company_kit.pictures.shapes import Model, turn

FT = 0.3048


def curve(*points):
    """A smooth line through (t, value) points."""
    t, v = np.array(points, float).T
    slope = np.gradient(v, t) if len(t) > 2 else np.full(2, (v[1] - v[0]) / (t[1] - t[0]))

    def at(x):
        i = np.clip(np.searchsorted(t, x, side="right") - 1, 0, len(t) - 2)
        h = t[i + 1] - t[i]
        s = (x - t[i]) / h
        return ((1+2*s)*(1-s)**2*v[i] + s*(1-s)**2*h*slope[i] + s*s*(3-2*s)*v[i+1] + s*s*(s-1)*h*slope[i+1])
    return at


class Hull:
    """Shape of a hull, from the stern (t=0) to the bow (t=1): half widths and heights of its edges."""
    def __init__(self, length, sheer_w, sheer_z, chine_w, chine_z, keel_z, sheer_x=None, chine_x=None, bulge=0.0):
        self.length, self.bulge = length, bulge
        self.sheer_w, self.sheer_z, self.chine_w, self.chine_z, self.keel_z = sheer_w, sheer_z, chine_w, chine_z, keel_z
        self.sheer_x = sheer_x or curve((0, 0), (1, length))
        self.chine_x = chine_x or self.sheer_x

    def side(self, t, u, y=1, inset=0.0):
        """A point on the side: u=0 at the bottom edge, u=1 at the rail."""
        t, u = np.broadcast_arrays(np.asarray(t, float), np.asarray(u, float))
        w = self.chine_w(t)*(1-u) + self.sheer_w(t)*u + self.bulge*np.sin(np.pi*u)*np.sin(np.pi*np.clip(t, 0, 1))**0.5
        return np.stack([self.chine_x(t)*(1-u) + self.sheer_x(t)*u, y*np.maximum(w - inset, 0),
                         self.chine_z(t)*(1-u) + self.sheer_z(t)*u], -1)

    def width_at(self, t, z):
        """Half width inside the hull at a height."""
        u = np.clip((z - self.chine_z(t)) / (self.sheer_z(t) - self.chine_z(t)), 0, 1)
        return self.chine_w(t)*(1-u) + self.sheer_w(t)*u

    def waterline(self, level):
        """Where the hull meets the water: places along it and half widths there."""
        t = np.linspace(0, 1, 200)
        low, high = self.chine_z(t), self.sheer_z(t)
        u = np.clip((level - low) / (high - low), 0, 1)
        half = np.where(level > low, self.chine_w(t)*(1-u) + self.sheer_w(t)*u, 0)
        return self.chine_x(t)*(1-u) + self.sheer_x(t)*u, half

    def shell(self, out, inside, bottom=None, stern=True, bow=False, planks=0):
        m, t = Model(), np.linspace(0, 1, 61)
        m.hull = self
        u = np.linspace(0, 1, 11)
        for y in (1, -1):
            p = self.side(t[:, None], u[None, :], y)
            m.grid(p[:, ::-1] if y > 0 else p, out, inside)
        s = np.linspace(1, -1, 13)
        z = self.keel_z(t)[:, None]*(1-abs(s)) + self.chine_z(t)[:, None]*abs(s)
        m.grid(np.stack([np.repeat(self.chine_x(t)[:, None], 13, 1), self.chine_w(t)[:, None]*s, z], -1), bottom or out, inside)
        for end, on in ((0.0, stern), (1.0, bow)):
            if on:
                w = np.array([self.side(end, k, 1) for k in u])
                p = np.stack([w * [1, k, 1] for k in np.linspace(-1, 1, 7)], 1)
                m.grid(p if end == 0 else p[:, ::-1], out, inside)
                low = self.side(end, 0, 1)
                m.flat([low, low * [1, -1, 1], [low[0], 0, self.keel_z(end)]], out)
        return m

    def rails(self, mat, size, squash=(1, 1), stern=True, start=0.0, end=1.0):
        m, t = Model(), np.linspace(start, end, 50)
        for y in (1, -1):
            m.tube(self.side(t, 1.0, y), size, mat, squash=squash)
        if stern:
            a = self.side(0, 1.0, 1)
            m.tube([a, a * [1, -1, 1]], size, mat, squash=squash)
        return m

    def ribs(self, mat, size, places, top=0.97):
        m = Model()
        for t in places:
            for y in (1, -1):
                m.tube(self.side(t, np.linspace(0.05, top, 8), y, inset=size * 1.5 + 0.004), size, mat, n=6)
        return m

    def floor(self, mat, lift, start=0.03, end=0.93):
        t, s = np.linspace(start, end, 40), np.linspace(-1, 1, 9)
        z = self.chine_z(t) + lift
        w = self.width_at(t, z) - 0.012
        return Model().grid(np.stack([np.repeat(self.chine_x(t)[:, None], 9, 1), w[:, None]*s, np.repeat(z[:, None], 9, 1)], -1), mat)

    def bench(self, t, height, depth, mat, thick=0.04, box=None):
        """A seat from side to side; box closes it down to the floor."""
        x, zf = float(self.chine_x(t)), float(self.chine_z(t))
        z = zf + height
        reach = depth / 2 / self.length
        w = 2 * (min(float(self.width_at(k, z - thick)) for k in (t - reach, t + reach)) - 0.02)
        m = Model().box([x, 0, z - thick/2], [depth, w, thick], mat)
        if box:
            wide = 2 * (float(self.width_at(t, zf + height * 0.5)) - 0.03)
            m.box([x, 0, zf + (height - thick) / 2 + 0.02], [depth * 0.9, wide * 0.94, height - thick], box)
        return m


def cushion_seat(at, facing=0.0, mat="cushion", back=0.42):
    """A padded seat with a back."""
    m = Model()
    m.box([0, 0, 0.05], [0.42, 0.44, 0.09], mat, r=0.035)
    m.box([-0.21, 0, 0.09 + back / 2], [0.08, 0.42, back], mat, r=0.03, rot=turn("y", -9))
    m.box([-0.262, 0, 0.09 + back / 2], [0.015, 0.34, back * 0.86], "black", r=0.004, rot=turn("y", -9))
    m.box([0, 0, -0.01], [0.36, 0.36, 0.03], "alu_rail")
    return Model().add(m, at, turn("z", facing))


def oar(handle, tip, shaft="ash", blade="ash", grip="black", length_blade=0.62):
    """One oar from handle to blade tip."""
    a, b = np.array(handle, float), np.array(tip, float)
    d = (b - a) / np.linalg.norm(b - a)
    side = np.cross(d, [0, 0, 1.0])
    side /= np.linalg.norm(side)
    flat = np.cross(side, d)
    neck = b - d * length_blade
    m = Model().tube([a, a + d * 0.16], 0.019, grip)
    m.tube([a + d * 0.16, neck + d * 0.05], 0.025, shaft)
    s = np.linspace(0, 1, 16)
    wide = 0.024 + 0.062 * np.clip(np.sin(np.minimum(s * 1.25, 1) * np.pi / 2), 0, 1)
    wide[-1] *= 0.72
    thick = 0.022 * (1 - s) + 0.006
    for up in (1, -1):
        rows = []
        for k in np.linspace(-1, 1, 9):
            rows.append(neck + d * (s[:, None] * length_blade) + np.outer(wide * k, flat) + np.outer(up * thick * (1 - k*k), side))
        m.grid(np.array(rows), blade)
    return m


def oarlock(at, y, mat="steel", block="black"):
    """A block on the rail, a pin, and the open horns that hold the oar."""
    m = Model().box([0, 0, 0.022], [0.26, 0.07, 0.05], block)
    m.tube([[0, 0, 0.03], [0, 0, 0.10]], 0.009, mat)
    a = np.radians(np.linspace(-215, 35, 18))
    m.tube(np.column_stack([0.048 * np.cos(a), np.zeros(18), 0.15 + 0.052 * np.sin(a)]), 0.009, mat, n=8)
    return Model().add(m, at)


def pyramid_anchor(at, size=0.17, mat="lead"):
    """A four-sided weight, point down, with a ring."""
    m = Model()
    rows = [[(-r, -r, z), (r, -r, z), (r, r, z), (-r, r, z)] for r, z in
            ((size * 0.30, 0), (size * 0.34, 0.01), (size * 0.62, size * 1.0), (size * 0.60, size * 1.05))]
    m.loft(rows, mat)
    a = np.linspace(0, 2 * np.pi, 20)
    m.tube(np.column_stack([0.028 * np.cos(a), np.zeros(20), size * 1.05 + 0.03 + 0.03 * np.sin(a)]), 0.006, "steel", n=8)
    return Model().add(m, at)


def pulley(at, rot=None, size=0.035):
    m = Model().lathe([(0, -.011), (size, -.011), (size * .72, 0), (size, .011), (0, .011)], [0, 0, 0], [0, 1, 0], "white", n=24)
    for y in (-0.017, 0.017):
        m.box([0, y, size * 0.35], [size * 1.0, 0.005, size * 2.4], "steel", r=0.002)
    return Model().add(m, at, rot)


# -- motors -----------------------------------------------------------------------------------------------------------
def outboard(size=1.0, shaft=0.52, tiller=False, jet=False):
    """An outboard motor with no maker's shape or name. Origin: top of the transom; the propeller is behind, at -x."""
    m = Model()
    rows = []
    for z, w, d, x, r in ((.10, .225, .36, -.20, .07), (.13, .255, .41, -.205, .08), (.22, .285, .47, -.215, .095), (.36, .30, .50, -.225, .105),
                          (.47, .29, .485, -.225, .11), (.545, .255, .43, -.215, .11), (.585, .19, .33, -.205, .085), (.60, .09, .17, -.20, .04)):
        ring = round_ring(d, w, r)
        rows.append(np.column_stack([ring[:, 0] + x, ring[:, 1], np.full(len(ring), z)]))
    m.loft(rows, "cowl")
    band = round_ring(.482, .297, .10)
    m.loft([np.column_stack([band[:, 0] - .217, band[:, 1], np.full(len(band), z)]) for z in (.232, .252)], "orange", caps=False)
    m.box([-.40, 0, .50], [.05, .17, .035], "black", r=.012, rot=turn("y", 25))
    pan = [np.column_stack([round_ring(d, w, .06) + [-.19, 0], np.full(24, z)]) for z, d, w in ((-.02, .20, .13), (.04, .28, .19), (.11, .36, .225))]
    m.loft(pan, "leg")
    foot = -shaft
    m.loft([fin(z, x, long, wide) for z, x, long, wide in ((0, -.19, .22, .12), (foot * .45, -.19, .19, .085), (foot, -.20, .22, .062))], "leg")
    if jet:
        m.box([-.20, 0, foot - .02], [.40, .24, .05], "leg", r=.02)
        m.loft([np.column_stack([round_ring(d, w, r) + [x, 0], np.full(24, z)]) for z, d, w, x, r in
                ((foot - .04, .34, .22, -.20, .08), (foot - .12, .36, .23, -.18, .08), (foot - .20, .42, .22, -.12, .06), (foot - .23, .44, .20, -.10, .05))], "alu_in")
        m.tube([[-.30, 0, foot - .08], [-.44, 0, foot - .09], [-.52, 0, foot - .10]], [.075, .066, .058], "alu_in", n=20)
        m.box([-.56, 0, foot - .06], [.05, .17, .13], "leg", r=.012, rot=turn("y", -20))
    else:
        plate = [(-.02, 0), (-.08, .055), (-.22, .085), (-.40, .095), (-.44, .05)]
        ring = np.array(plate + [(x, -y) for x, y in reversed(plate[1:])])
        m.loft([np.column_stack([ring, np.full(len(ring), foot + z)]) for z in (0, .012)], "leg")
        m.loft([fin(z, x, long, wide) for z, x, long, wide in ((foot, -.21, .20, .05), (foot - .17, -.22, .22, .055))], "leg")
        hub = foot - .20
        s = np.linspace(0, 1, 18)
        r = .052 * np.sin(np.clip(s * 1.9, 0, 1) * np.pi / 2) ** 0.7 * (1 - .12 * s)
        m.lathe([(a, b) for a, b in zip(r, .02 - .33 * s)], [-.02, 0, hub], [1, 0, 0], "leg", n=24)
        m.loft([fin(z, -.20, long, .018) for z, long in ((hub - .03, .20), (hub - .19, .09))], "leg")
        m.lathe([(0, -.46), (.028, -.45), (.040, -.40), (.044, -.33), (0, -.33)], [-.02, 0, hub], [1, 0, 0], "steel", n=20)
        for k in range(3):
            m.add(blade(), [-.41, 0, hub], turn("x", k * 120 + 20))
    for y in (-.075, .075):
        m.box([-.03, y, -.10], [.075, .022, .30], "leg", r=.006)
        m.box([.045, y, .02], [.12, .03, .05], "leg", r=.008)
        m.box([.095, y, -.055], [.025, .03, .16], "leg", r=.006)
    m.tube([[-.05, -.085, .0], [-.05, .085, .0]], .018, "steel")
    if tiller:
        m.tube([[.0, .04, .12], [.20, .06, .145], [.38, .07, .16]], [.028, .022, .020], "leg")
        m.tube([[.38, .07, .16], [.52, .075, .168]], .024, "rubber")
    return Model().add(m, scale=size)


def round_ring(long, wide, r):
    from company_kit.pictures.shapes import round_rect
    return round_rect(long, wide, r)


def fin(z, x, long, wide, n=12):
    """A slice of something shaped to slip through water, long in x."""
    s = np.linspace(0, 1, n)
    half = wide / 2 * np.sqrt(np.sin(np.pi * s ** 0.72))
    pts = [(x + long/2 - long*a, b, z) for a, b in zip(s, half)] + [(x + long/2 - long*a, -b, z) for a, b in zip(s[::-1][1:-1], half[::-1][1:-1])]
    return np.array(pts)


def blade():
    s, k = np.linspace(0, 1, 10), np.linspace(-1, 1, 7)
    wide = .062 * np.sin(np.pi * (.18 + .74 * s)) ** .7
    pitch = np.radians(62 - 38 * s)
    r = .034 + .095 * s
    return Model().grid([[(w*a*np.cos(p), w*a*np.sin(p) + .012*q, q) for a in k] for w, p, q in zip(wide, pitch, r)], "steel")


# -- boats ------------------------------------------------------------------------------------------------------------
def drift_hull(L=16 * FT):
    return Hull(L, curve((0, .46), (.2, .80), (.5, .96), (.75, .78), (.9, .40), (1, .015)),
                curve((0, .86), (.25, .72), (.5, .66), (.75, .77), (1, 1.12)),
                curve((0, .30), (.2, .56), (.5, .67), (.75, .52), (.9, .24), (1, .012)),
                curve((0, .30), (.25, .09), (.5, .02), (.75, .10), (1, .43)),
                curve((0, .30), (.25, .09), (.5, .02), (.75, .10), (1, .43)),
                curve((0, -.04), (1, L)), curve((0, .20), (1, L - .30)))


def drift_boat():
    h = drift_hull()
    m = h.shell("alu", "coat").add(h.rails("alu_rail", .021)).add(h.ribs("alu_in", .012, np.arange(.12, .92, .1)))
    m.add(h.rails("rubber", .014).add(Model()), (0, 0, .024))
    m.add(h.floor("diamond", .045))
    row = float(h.chine_x(.47))
    z = float(h.chine_z(.47)) + .045
    for y in (-.40, .40):                                          # the rower's seat: a frame laced with rope
        m.box([row, y, z + .17], [.34, .26, .34], "alu", r=.012)
    for x in (-.19, .19):
        m.tube([[row + x, -.55, z + .37], [row + x, .55, z + .37]], .018, "alu_rail")
    for y in np.linspace(-.25, .25, 17):
        m.tube([[row - .20, y, z + .376], [row + .20, y, z + .376]], .0095, "rope", n=6)
    front = float(h.chine_x(.70))
    zf = float(h.chine_z(.70)) + .045
    m.box([front, 0, zf + .17], [.40, 1.10, .32], "alu", r=.012)
    m.box([front, 0, zf + .345], [.44, 1.16, .025], "alu_rail", r=.008)
    for y in (-.27, .27):
        m.add(cushion_seat([front, y, zf + .375], 0))
    m.tube([[row + .62, -.36, z + .08], [row + .62, .36, z + .08]], .02, "alu_rail")          # foot brace
    for y in (1, -1):
        at = h.side(.52, 1.0, y) + [0, 0, .03]
        m.add(oarlock(at, y))
        pivot = at + [0, 0, .15]
        d = np.array([-.60, y * .92, -.10])
        d /= np.linalg.norm(d)
        m.add(oar(pivot - d * .82, pivot + d * 1.95))
    x0 = float(h.sheer_x(0))                                        # anchor on its arm over the stern
    m.tube([[x0 + .30, 0, .80], [x0 - .02, 0, .92], [x0 - .26, 0, .95]], .018, "alu_rail")
    m.add(pulley([x0 - .27, 0, .93], size=.03))
    m.add(pyramid_anchor([x0 - .30, 0, .62], .16))
    m.tube([[x0 - .30, 0, .85], [x0 - .295, 0, .93], [x0 + .1, 0, .90], [x0 + .7, .1, .55]], .006, "rope", n=6)
    return m


def vee_hull(L, beam, depth, vee, bow_up, stern=0.94, chine=0.80, full=0.5):
    b = beam / 2
    return Hull(L, curve((0, b*stern), (.3, b), (.6, b*.97), (.82, b*.70), (.94, b*.34), (1, .02)),
                curve((0, depth), (.4, depth*1.01), (.75, depth*1.10), (1, depth + bow_up)),
                curve((0, b*chine), (.4, b*chine), (.65, b*chine*.88), (.85, b*full*.72), (.95, b*.17), (1, .008)),
                curve((0, vee), (.5, vee*1.15), (.75, vee*1.9), (.9, depth*.62), (1, depth*.93)),
                curve((0, 0), (.6, 0), (.8, .025), (.93, depth*.30), (1, depth*.80)),
                curve((0, 0), (1, L)), curve((0, .02), (1, L - .10)), bulge=.02)


def lake_boat():
    h = vee_hull(14 * FT, 1.55, .58, .07, .16)
    m = h.shell("alu", "coat").add(h.rails("alu_rail", .022)).add(h.ribs("alu_in", .011, np.arange(.1, .85, .12)))
    m.add(h.floor("diamond", .06, end=.84))
    for t in (.22, .52):
        m.add(h.bench(t, .36, .34, "alu", box="alu"))
        for y in (-.30, .30):
            m.add(cushion_seat([float(h.chine_x(t)), y, float(h.chine_z(t)) + .385], 0, back=.34))
    m.add(bow_deck(h, .80, "alu"))
    m.add(outboard(.86, tiller=True), [-.03, 0, .57])
    m.add(cleat(), [float(h.sheer_x(.93)), 0, float(h.sheer_z(.93)) + .015])
    return m


def bow_deck(h, start, mat, drop=0.02, end=.985):
    t, s = np.linspace(start, end, 16), np.linspace(-1, 1, 7)
    w = np.maximum(h.width_at(t, h.sheer_z(t) - drop) - .012 - .1 * drop, 0.002)
    return Model().grid(np.stack([np.repeat(h.sheer_x(t)[:, None], 7, 1), w[:, None]*s, np.repeat((h.sheer_z(t) - drop)[:, None], 7, 1) + .025*(1-s*s)], -1), mat)


def cleat(mat="alu_rail", size=1.0):
    m = Model().tube([[-.09, 0, .045], [-.05, 0, .038], [.05, 0, .038], [.09, 0, .045]], [.007, .011, .011, .007], mat)
    for x in (-.03, .03):
        m.tube([[x, 0, 0], [x, 0, .036]], .01, mat)
    m.box([0, 0, .004], [.10, .035, .008], mat, r=.003)
    return Model().add(m, scale=size)


def console(at, side=1):
    m = Model()
    outline = [(-.16, 0), (.26, 0), (.26, .46), (.10, .70), (-.16, .60)]
    m.loft([[(x, y, z) for x, z in outline] for y in (-.24, .24)], "alu")
    m.box([-.045, 0, .655], [.24, .44, .015], "black", rot=turn("y", -21))
    glass = [(.10, -.23, .69), (.10, .23, .69), (-.01, .19, .98), (-.01, -.19, .98)]
    m.grid([[glass[0], glass[1]], [glass[3], glass[2]]], "glass")
    m.tube([glass[0], glass[3], glass[2], glass[1]], .010, "alu_rail")
    a = np.linspace(0, 2*np.pi, 32)
    tilt = turn("y", 62)
    m.tube(np.column_stack([.16*np.cos(a), .16*np.sin(a), 0*a]) @ tilt.T + [-.25, 0, .57], .013, "black", n=8)
    for k in range(3):
        b = k * 2 * np.pi / 3
        m.tube([[-.25, 0, .57], np.array([.16*np.cos(b), .16*np.sin(b), 0]) @ tilt.T + [-.25, 0, .57]], .009, "steel", n=6)
    m.tube([[-.25, 0, .57], [-.15, 0, .52]], .022, "black")
    return Model().add(m, at)


def bay_skiff(salt=False):
    h = vee_hull(17 * FT, 2.0, .80, .13, .24, chine=.82, full=.62)
    m = h.shell("alu", "coat").add(h.rails("alu_rail", .028)).add(h.ribs("alu_in", .014, np.arange(.1, .85, .11)))
    m.add(h.floor("diamond", .07, end=.84)).add(bow_deck(h, .80, "diamond", drop=.12))
    z = float(h.chine_z(.3)) + .07
    m.add(h.bench(.20, .40, .40, "alu", box="alu"))
    m.add(cushion_seat([float(h.chine_x(.20)), -.42, z + .37], 0))
    m.add(cushion_seat([float(h.chine_x(.20)), .42, z + .37], 0))
    m.add(console([2.05, -.45, z]))
    m.add(h.bench(.66, .36, .36, "alu", box="alu"))
    for y in (1, -1):                                              # grab rails on the bow
        t = np.linspace(.66, .93, 14)
        rise = np.interp(t, [.66, .69, .90, .93], [0, .17, .17, 0])
        m.tube(h.side(t, 1.0, y, inset=.01) + np.column_stack([0*t, 0*t, rise]), .012, "steel")
        for k in (.745, .83):
            p = h.side(k, 1.0, y, inset=.01)
            m.tube([p, p + [0, 0, .17]], .010, "steel")
    m.add(cleat(size=1.3), [float(h.sheer_x(.90)), 0, float(h.sheer_z(.90)) - .09])
    m.add(outboard(1.28, shaft=.44), [-.04, 0, .79])
    return m


def jet_sled():
    L, b = 18 * FT, 1.05
    h = Hull(L, curve((0, b*.97), (.4, b), (.7, b*.99), (.9, b*.86), (1, b*.60)), curve((0, .72), (.5, .73), (.8, .80), (1, .96)),
             curve((0, b*.78), (.5, b*.78), (.75, b*.76), (.92, b*.64), (1, b*.46)), curve((0, .06), (.6, .065), (.78, .13), (.92, .42), (1, .78)),
             curve((0, 0), (.6, 0), (.78, .06), (.92, .35), (1, .74)), curve((0, 0), (1, L)), curve((0, .02), (1, L - .06)))
    m = h.shell("paint_green", "coat", bottom="alu", bow=True).add(h.rails("alu_rail", .030)).add(h.ribs("alu_in", .014, np.arange(.08, .85, .1)))
    a = h.side(1, 1.0, 1)
    m.tube([a, a * [1, -1, 1]], .030, "alu_rail")
    m.add(h.floor("diamond", .07, end=.76))
    t, s = np.linspace(.76, 1, 14), np.linspace(-1, 1, 7)
    m.grid(np.stack([np.repeat(h.sheer_x(t)[:, None], 7, 1), (h.width_at(t, h.sheer_z(t) - .09) - .02)[:, None]*s, np.repeat((h.sheer_z(t) - .09)[:, None], 7, 1)], -1), "diamond")
    z = float(h.chine_z(.3)) + .07
    m.add(console([2.55, -.50, z]))
    for x, y in ((1.75, -.50), (1.75, .50), (3.05, .50)):
        m.box([x, y, z + .17], [.42, .44, .34], "alu", r=.012)
        m.add(cushion_seat([x, y, z + .37], 0))
    m.box([.42, 0, z + .18], [.46, 1.20, .36], "diamond", r=.015)
    m.add(outboard(1.42, shaft=.40, jet=True), [-.04, 0, .74])
    for y in (1, -1):
        m.add(cleat(size=1.3), [float(h.sheer_x(.88)), y * .55, float(h.sheer_z(.88)) - .08])
    return m


def double_ender():
    L = 14 * FT
    h = Hull(L, curve((0, .012), (.12, .36), (.3, .68), (.5, .80), (.7, .68), (.88, .36), (1, .012)),
             curve((0, .98), (.25, .70), (.5, .60), (.75, .70), (1, .98)), curve((0, .010), (.12, .22), (.3, .46), (.5, .56), (.7, .46), (.88, .22), (1, .010)),
             curve((0, .38), (.25, .08), (.5, .015), (.75, .08), (1, .38)), curve((0, .38), (.25, .08), (.5, .015), (.75, .08), (1, .38)),
             curve((0, 0), (1, L)), curve((0, .26), (1, L - .26)))
    m = h.shell("fir", "fir_in", bottom="paint_green", stern=False).add(h.rails("ash", .022, squash=(1.1, 1.3), stern=False))
    m.add(h.ribs("oak", .014, np.arange(.14, .9, .09)))
    m.add(h.floor("fir_in", .05, .12, .88))
    for t, high in ((.48, .33), (.74, .30), (.24, .30)):
        m.add(h.bench(t, high, .26, "fir", .028))
    for end in (0.0, 1.0):                                          # stem posts with a brass band and eye
        k = np.linspace(0, 1.06, 12)
        p = h.side(end, k, 1) * [1, 0, 1]
        m.tube(p, .022, "oak", n=8)
        out = .021 if end else -.021
        m.tube(p[:-1] + [out, 0, 0], .008, "brass", n=8)
        ring = np.linspace(0, 2 * np.pi, 20)
        at = h.side(end, .72, 1) * [1, 0, 1]
        m.tube(np.column_stack([out*2.6 + .026*np.cos(ring), 0*ring, .026*np.sin(ring)]) + at, .006, "brass", n=8)
    for y in (1, -1):
        at = h.side(.55, 1.0, y) + [0, 0, .025]
        m.add(oarlock(at, y, "brass", "oak"))
        pivot = at + [0, 0, .15]
        d = np.array([-.62, y * .92, -.13])
        d /= np.linalg.norm(d)
        m.add(oar(pivot - d * .72, pivot + d * 1.75, grip="ash"))
    p = h.side(.80, .62, -1)                                       # the builder's plate
    q, r = h.side(.83, .62, -1), h.side(.80, .74, -1)
    out = np.array([0.0, -.006, 0.0])
    m.grid([[p + out, q + out], [r + out, r + q - p + out]], "brass")
    return m


def surf_dory():
    L = 20 * FT
    h = Hull(L, curve((0, .74), (.25, .98), (.5, 1.02), (.75, .78), (.9, .40), (1, .015)), curve((0, .80), (.4, .78), (.7, .93), (1, 1.42)),
             curve((0, .54), (.25, .70), (.5, .72), (.75, .50), (.9, .20), (1, .012)), curve((0, .02), (.4, 0), (.7, .08), (.88, .28), (1, .56)),
             curve((0, .02), (.4, 0), (.7, .08), (.88, .28), (1, .56)), curve((0, -.10), (1, L)), curve((0, .02), (1, L - .52)))
    m = h.shell("paint_cream", "fir_in", bottom="paint_green").add(h.rails("oak", .028, squash=(1.1, 1.4)))
    m.add(h.ribs("oak", .018, np.arange(.1, .92, .085))).add(h.floor("fir_in", .06, .04, .86))
    t = np.linspace(0, 1, 50)                                       # a painted band under the rail
    for y in (1, -1):
        p = h.side(t[:, None], np.linspace(.80, .965, 4)[None, :], y) + [0, y * .006, 0]
        m.grid(p[:, ::-1] if y > 0 else p, "teal")
    for k, high in ((.22, .40), (.47, .38), (.68, .36)):
        m.add(h.bench(k, high, .30, "fir", .035))
    for y in (1, -1):
        at = h.side(.56, 1.0, y) + [0, 0, .032]
        m.add(oarlock(at, y, "bronze", "oak"))
    m.add(oar([1.4, .46, .47], [4.55, .30, .62], grip="ash")).add(oar([1.4, -.46, .47], [4.55, -.30, .62], grip="ash"))
    m.tube([h.side(1, .1, 1) * [1, 0, 1], h.side(1, 1.04, 1) * [1, 0, 1]], .028, "oak", n=8)
    m.add(outboard(1.12, shaft=.46, tiller=True), [-.13, 0, .82])
    m.box([.62, .30, .20], [.42, .30, .26], "red", r=.03)           # fuel tank
    return m


# -- trailers ---------------------------------------------------------------------------------------------------------
def wheel(at, r=.29, wide=.19):
    m = Model().lathe([(r*.62, -wide/2), (r*.90, -wide/2), (r*.98, -wide*.36), (r, -wide*.2), (r, wide*.2), (r*.98, wide*.36), (r*.90, wide/2), (r*.62, wide/2)],
                      [0, 0, 0], [0, 1, 0], "rubber", n=48)
    for s in (1, -1):
        m.lathe([(0, s*wide*.30), (r*.17, s*wide*.30), (r*.20, s*wide*.18), (r*.46, s*wide*.22), (r*.55, s*wide*.42), (r*.64, s*wide*.46)], [0, 0, 0], [0, 1, 0], "galv", n=48)
        for k in range(5):
            a = k * 2 * np.pi / 5
            m.ball([r*.31*np.cos(a), s*wide*.23, r*.31*np.sin(a)], [.012, .012, .012], "steel", n=6)
    return Model().add(m, at)


def trailer(length, width, rollers=False, r=.29):
    """A single-axle boat trailer. The hitch is at +x."""
    m, z = Model(), .47
    half, axle, neck = width / 2, length * .36, length * .66
    for y in (1, -1):
        m.tube([[0, y*half, z], [neck, y*half, z], [length*.86, y*.06, z], [length, y*.03, z]], .042, "galv", n=4 * 3)
        m.box([axle, y*(half + .10), z - .06], [.62, .05, .035], "galv")                          # spring
        m.tube([[axle, y*half*.4, r], [axle, y*(half + .16), r]], .028, "galv")
        m.add(wheel([axle, y*(half + .26), r], r))
        a = np.radians(np.linspace(8, 172, 22))
        arc = np.column_stack([axle + (r + .085)*np.cos(a), 0*a, r + (r + .075)*np.sin(a)])
        m.grid(np.stack([arc + [0, y*(half + .13), 0], arc + [0, y*(half + .40), 0]], 1), "galv")
        for e in (0, -1):
            m.box(arc[e] + [0, y*(half + .265), 0], [.10, .27, .012], "galv", r=.004)
        m.box([-.03, y*(half + .10), z], [.04, .24, .10], "black", r=.01)
        m.box([-.055, y*(half + .10), z], [.02, .21, .08], "red", r=.008)
        m.ball([axle + r + .10, y*(half + .41), r + .22], [.03, .012, .02], "amber", n=8)
    m.tube([[axle, -half, r], [axle, half, r]], .03, "galv")
    for x in (.04, length*.24, length*.48, neck):
        m.box([x, 0, z - .03], [.07, 2*half, .06], "galv", r=.008)
    if rollers:
        for x in (.04, length*.24, length*.48, neck):
            m.lathe([(.02, -.11), (.055, -.10), (.040, 0), (.055, .10), (.02, .11)], [x, 0, z + .09], [0, 1, 0], "orange", n=24)
            for y in (-.125, .125):
                m.box([x, y, z + .05], [.05, .012, .13], "galv", r=.003)
        spread = (half * .92,)
    else:
        spread = (half * .58,)
    for y in spread:
        for s in (1, -1):
            m.box([length*.31, s*y, z + .115], [length*.60, .085, .055], "green_cloth", r=.012)
            for x in (.10, length*.30, length*.56):
                m.box([x, s*y, z + .04], [.05, .05, .11], "galv", r=.006)
    post = length * .82
    m.tube([[post, 0, z], [post - .10, 0, z + .62]], .036, "galv")
    m.box([post - .10, 0, z + .66], [.14, .14, .12], "black", r=.02)
    m.lathe([(0, -.055), (.05, -.055), (.03, -.04), (.03, .04), (.05, .055), (0, .055)], [post - .10, 0, z + .76], [0, 1, 0], "orange", n=24)
    m.tube([[post - .10, .07, z + .66], [post - .10, .13, z + .66], [post - .02, .13, z + .80], [post - .02, .20, z + .80]], .010, "steel", n=8)
    m.lathe([(0, 0), (.09, 0), (.09, .05), (0, .05)], [length*.93, .11, .10], [0, 1, 0], "rubber", n=24)
    m.tube([[length*.93, .13, .12], [length*.93, .13, .80]], .026, "galv")
    m.tube([[length*.93, .13, .80], [length*.93, .13, .84], [length*.93 - .10, .13, .84]], .010, "steel", n=8)
    m.box([length + .03, 0, z + .01], [.16, .085, .07], "galv", r=.02)
    m.ball([length + .10, 0, z + .01], [.055, .05, .05], "galv", n=12)
    return m
