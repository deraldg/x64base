"""Boat options and outdoor gear, as models. Shapes and sizes are our own; nothing copies a maker's product."""
from __future__ import annotations

import numpy as np

from .boats import cushion_seat, oar, pulley, pyramid_anchor
from company_kit.pictures.shapes import Model, round_rect, turn


def ring(at, r, thick, mat, rot=None, n=28):
    a = np.linspace(0, 2 * np.pi, n)
    m = Model().tube(np.column_stack([r*np.cos(a), 0*a, r*np.sin(a)]), thick, mat, n=8)
    return Model().add(m, at, rot)


def coil(at, r, turns, thick, mat, rise=0.0, spread=0.0):
    a = np.linspace(0, 2 * np.pi * turns, int(36 * turns))
    k = np.linspace(0, 1, len(a))
    layer = np.floor(k * turns)
    m = Model().tube(np.column_stack([(r - spread*(layer % 3))*np.cos(a), (r - spread*(layer % 3))*np.sin(a), thick + rise*k + .004*np.sin(a*3 + layer)]), thick, mat, n=8)
    return Model().add(m, at)


def cloth(outline_w, outline_h, bulge, mat, n=22, ripple=0.0):
    """A stuffed panel standing up: half widths along its height, puffed front and back."""
    k = np.linspace(-1, 1, n)
    m = Model()
    for side in (1, -1):
        rows = []
        for w, z in zip(outline_w, outline_h):
            puff = bulge * (1 - abs(k) ** 3.2)
            rows.append(np.column_stack([side * (puff + ripple*np.sin(z*60 + k*3)), k * w, np.full(n, z)]))
        rows = np.array(rows)
        rows[0, :, 0] *= .25
        rows[-1, :, 0] *= .25
        m.grid(rows if side < 0 else rows[:, ::-1], mat)
    return m


def anchor_system():
    m = Model()
    m.tube([[-.42, 0, .30], [.10, 0, .30], [.36, 0, .36]], .021, "alu_rail")
    m.box([-.36, 0, .16], [.05, .05, .28], "alu").box([-.02, 0, .16], [.05, .05, .28], "alu")
    m.box([-.19, 0, .012], [.50, .20, .024], "alu", r=.01)
    for x, y in ((-.40, -.07), (-.40, .07), (.02, -.07), (.02, .07)):
        m.ball([x, y, .026], [.012, .012, .006], "steel", n=8)
    m.add(pulley([.37, 0, .335], size=.034)).add(pulley([-.38, 0, .335], size=.03))
    m.box([-.12, 0, .335], [.12, .045, .05], "black", r=.01)
    m.add(pyramid_anchor([.40, 0, .003], .19))
    m.tube([[.405, 0, .255], [.402, 0, .30], [.37, 0, .372], [.10, 0, .335], [-.12, 0, .345], [-.36, 0, .372], [-.47, -.02, .25], [-.50, -.10, .06], [-.46, -.24, .014], [-.34, -.34, .012]], .0062, "rope", n=8)
    return m.add(coil([-.20, -.36, 0], .135, 7, .0065, "rope", rise=.035, spread=.013))


def box_seat():
    m = Model()
    m.box([0, 0, .20], [.46, .62, .38], "alu", r=.012)
    m.box([0, 0, .40], [.49, .65, .022], "diamond", r=.008)
    for y in (-.18, .18):
        m.box([.237, y, .33], [.014, .05, .075], "steel", r=.004)
        m.tube([[.247, y - .012, .30], [.254, y, .29], [.247, y + .012, .30]], .004, "steel", n=6)
    m.tube([[.235, -.07, .22], [.275, -.06, .22], [.275, .06, .22], [.235, .07, .22]], .009, "black", n=8)
    m.add(cushion_seat([0, 0, .435], 0, back=.46))
    return m


def oar_set():
    m = Model()
    for y in (-.20, .02, .24):                                      # two and a spare
        m.add(oar([-1.45, y - .05, .03], [1.25, y + .04, .035], length_blade=.66))
    return m


def fish_box():
    m = Model()
    outer, inner = round_rect(.92, .46, .05), round_rect(.82, .36, .035)
    rows = [np.column_stack([p * f, np.full(len(p), z)]) for p, f, z in
            ((outer, .93, 0), (outer, .95, .02), (outer, 1, .36), (outer, 1.012, .375), (inner, 1.01, .378), (inner, 1, .36), (inner, .97, .06), (inner, .02, .05))]
    m.loft(rows, "white", caps=False)
    lid = Model()
    lid.box([0, .235, .03], [.96, .47, .055], "white", r=.03)
    lid.box([0, .235, .062], [.80, .33, .012], "white", r=.004)
    m.add(lid, [0, .235, .385], turn("x", 180 - 68) @ np.eye(3))
    for x in (-.25, .25):
        m.tube([[x - .05, .24, .378], [x + .05, .24, .378]], .012, "steel", n=10)
        m.box([x, -.238, .31], [.05, .022, .09], "black", r=.006)
    for x in (-1, 1):
        m.tube([[x*.455, -.09, .27], [x*.50, -.08, .235], [x*.50, .08, .235], [x*.455, .09, .27]], .010, "rope_dark", n=8)
    m.box([0, 0, .012], [.80, .34, .02], "black")
    m.lathe([(0, .0), (.02, .0), (.02, .02), (0, .02)], [.40, -.232, .06], [0, -1, 0], "black", n=20)
    return m


def crab_puller():
    m = Model()
    m.box([0, 0, .012], [.24, .24, .024], "alu", r=.02)
    m.tube([[0, 0, .02], [0, 0, .46], [.05, 0, .56], [.36, 0, .66]], .024, "alu_rail")
    m.add(pulley([.39, 0, .645], size=.052))
    m.add(Model().lathe([(0, -.075), (.075, -.075), (.075, .06), (.062, .075), (0, .075)], [0, -.10, .34], [0, 1, 0], "black", n=36))
    m.lathe([(.03, -.028), (.115, -.026), (.055, 0), (.115, .026), (.03, .028)], [0, .075, .34], [0, 1, 0], "steel", n=44)
    m.lathe([(0, .10), (.026, .10), (.026, .118), (0, .118)], [0, 0, .34], [0, 1, 0], "black", n=20)
    m.box([.0, .0, .34], [.085, .10, .13], "alu", r=.012)
    m.box([.0, -.10, .435], [.07, .05, .04], "red", r=.008)
    for x, y in ((-.09, -.09), (.09, -.09), (-.09, .09), (.09, .09)):
        m.ball([x, y, .026], [.013, .013, .008], "steel", n=8)
    line = [[.445, 0, .20], [.442, 0, .60], [.42, 0, .69], [.37, .01, .69], [.12, .06, .44], [.055, .075, .40], [-.05, .075, .37], [-.045, .075, .30], [.05, .075, .29], [.0, .18, .10], [-.06, .28, .012]]
    m.tube(line, .0055, "rope", n=8)
    m.add(coil([-.17, .30, 0], .10, 6, .006, "rope", rise=.03, spread=.012))
    pot, z0 = Model(), .0                                          # a crab ring on the end of the line
    for r, z in ((.21, .012), (.21, .15), (.13, .185)):
        a = np.linspace(0, 2*np.pi, 44)
        pot.tube(np.column_stack([r*np.cos(a), r*np.sin(a), 0*a + z]), .007, "rubber", n=8)
    for k in range(14):
        a = k * 2*np.pi/14
        c = np.array([np.cos(a), np.sin(a), 0])
        pot.tube([c*.21 + [0, 0, .012], c*.21 + [0, 0, .15], c*.13 + [0, 0, .185]], .0028, "orange", n=6)
    for f in np.linspace(-.18, .18, 9):
        w = np.sqrt(.21**2 - f*f)
        pot.tube([[f, -w, .012], [f, w, .012]], .0022, "orange", n=5).tube([[-w, f, .012], [w, f, .012]], .0022, "orange", n=5)
    for z in (.06, .105):
        a = np.linspace(0, 2*np.pi, 44)
        pot.tube(np.column_stack([.21*np.cos(a), .21*np.sin(a), 0*a + z]), .0028, "orange", n=6)
    m.add(pot, [.445, 0, z0])
    for k in range(3):
        a = k * 2*np.pi/3 + .5
        m.tube([[.445 + .13*np.cos(a), .13*np.sin(a), .185], [.445, 0, .29]], .004, "rope", n=6)
    return m.tube([[.445, 0, .285], [.445, 0, .31]], .009, "orange", n=8)


def life_vest():
    m = Model()
    z = np.linspace(0, .56, 30)
    for y in (-1, 1):                                               # two front panels, each in stuffed sections
        for lo, hi, w0, w1 in ((0, .155, .128, .130), (.16, .315, .130, .124), (.32, .45, .122, .095)):
            k = np.linspace(0, 1, 12)
            p = cloth(w0 + (w1 - w0)*k - .012*(2*k - 1)**8, lo + (hi - lo)*k, .036, "orange_cloth")
            m.add(p, [.105, y*.136, 0], turn("z", y*14))
    k = np.linspace(0, 1, 26)
    wide = np.interp(k, [0, .55, .72, .9, 1], [.26, .26, .20, .19, .10])
    m.add(cloth(wide, .58*k, .035, "orange_cloth"), [-.10, 0, 0])
    for y in (-1, 1):                                               # shoulders
        a = np.linspace(0, np.pi, 14)
        path = np.column_stack([.0 + .10*np.cos(a), np.full(14, y*.135), .45 + .115*np.sin(a)])
        path[:, 1] += y * .02 * np.cos(a)
        m.tube(path, .062, "orange_cloth", squash=(1.0, .42), n=16)
        sweep = np.radians(np.linspace(-72, 72, 14))
        for h in (.055, .24):                                       # straps around the sides
            m.tube(np.column_stack([.0 - .145*np.sin(sweep), y*(.215 + .055*np.cos(sweep)), np.full(14, h)]), .021, "webbing", squash=(.16, 1), n=8)
    for h in (.075, .235, .385):
        m.box([.155, 0, h], [.008, .37 if h < .3 else .25, .026], "webbing", r=.002)
        m.box([.163, 0, h], [.018, .062, .040], "black", r=.006)
        m.box([.170, 0, h], [.010, .022, .026], "leg", r=.004)
    m.box([.158, -.14, .325], [.004, .10, .018], "white", r=.001).box([.158, .14, .325], [.004, .10, .018], "white", r=.001)
    return m


def bottle():
    m = Model()
    m.lathe([(0, 0), (.034, 0), (.037, .003), (.037, .012)], [0, 0, 0], [0, 0, 1], "steel", n=56)
    m.lathe([(.0375, .012), (.0375, .175), (.0365, .19), (.031, .207), (.0245, .216), (.0235, .221)], [0, 0, 0], [0, 0, 1], "teal", n=56)
    m.lathe([(.0235, .219), (.0235, .226)], [0, 0, 0], [0, 0, 1], "steel", n=56)
    m.lathe([(.0265, .226), (.0272, .229), (.0272, .256), (.0255, .260), (0, .2605)], [0, 0, 0], [0, 0, 1], "black", n=56)
    for k in range(28):
        a = k * 2*np.pi/28
        m.tube([[.0272*np.cos(a), .0272*np.sin(a), .231], [.0272*np.cos(a), .0272*np.sin(a), .254]], .0011, "black", n=5)
    a = np.radians(np.linspace(0, 180, 20))
    m.tube(np.column_stack([0*a, .021*np.cos(a), .258 + .026*np.sin(a)]), .0035, "black", n=10)
    cup = Model().lathe([(0, .002), (.030, 0), (.033, .003), (.036, .052), (.0352, .053), (.0325, .005), (0, .004)], [0, 0, 0], [0, 0, 1], "steel", n=48)
    return m.add(cup, [.055, -.075, 0])


def canteen():
    m = Model()
    t = np.linspace(0, np.pi, 26)
    prof = [(.094*np.sin(a)**.55, -.036*np.cos(a)) for a in t]
    m.lathe(prof, [0, 0, .096], [1, 0, 0], "green_cloth", n=60)
    m.lathe([(.0955, -.006), (.0975, 0), (.0955, .006)], [0, 0, .096], [1, 0, 0], "webbing", n=60)
    m.lathe([(.017, 0), (.0155, .014), (.0155, .024)], [0, 0, .186], [0, 0, 1], "steel", n=32)
    m.lathe([(.0195, .0), (.0195, .020), (.017, .024), (0, .024)], [0, 0, .206], [0, 0, 1], "black", n=32)
    for k in range(12):
        a = np.pi + k * 2*np.pi/12
        m.ball([.037 + 0*a, .040*np.cos(a), .096 + .040*np.sin(a)], [.0015, .002, .002], "rope", n=5)
    s = np.linspace(0, 1, 40)
    path = np.column_stack([.01 - .12*np.sin(np.pi*s)*.9, .098 - .02*np.sin(2*np.pi*s) - .197*s*1.0, .13 + .19*np.sin(np.pi*s)**.8 - 0*s])
    lay = np.array([[.0, .097, .12], [-.02, .115, .13], [-.05, .15, .10], [-.06, .19, .03], [-.03, .22, .006], [.04, .215, .005], [.10, .16, .005], [.13, .06, .005], [.12, -.06, .005], [.08, -.15, .005], [.02, -.18, .008], [-.01, -.15, .05], [-.005, -.112, .10], [0, -.097, .12]])
    k = np.linspace(0, 1, len(lay))
    fine = np.column_stack([np.interp(np.linspace(0, 1, 90), k, lay[:, i]) for i in range(3)])
    for _ in range(12):
        fine[1:-1] = (fine[:-2] + 2*fine[1:-1] + fine[2:]) / 4
    del path
    m.tube(fine, .011, "webbing", squash=(1, .16), n=10)
    for y in (-1, 1):
        m.add(ring([0, y*.100, .118], .011, .0022, "steel", turn("z", 0)))
    return m


def dry_bag():
    m = Model()
    a = np.linspace(0, 2*np.pi, 61)
    rows = []
    for z, rx, ry, sway in ((0, .02, .02, 0), (.004, .105, .108, 0), (.015, .118, .121, 0), (.10, .120, .124, .002), (.22, .118, .124, .003), (.31, .110, .126, .004), (.37, .085, .134, .006), (.41, .048, .146, .008), (.44, .020, .154, .01), (.455, .012, .156, .01)):
        wob = 1 + .018*np.sin(5*a + z*20)*np.sin(np.pi*min(z/.45, 1)) + .012*np.sin(9*a - z*33)*min(z/.2, 1)
        rows.append(np.column_stack([rx*np.cos(a)*wob + sway, ry*np.sin(a)*wob, np.full(61, z)]))
    m.grid(rows, "orange")
    t = np.linspace(0, 2*np.pi*2.6, 60)                             # the rolled top
    r = .006 + .0042*t/(2*np.pi)*2.0
    m.loft([np.column_stack([.012 + r*np.cos(t), np.full(60, y), .468 + r*np.sin(t)]) for y in (-.157, .157)], "orange", closed=False, caps=False)
    m.box([.012, 0, .468], [.030, .322, .034], "orange", r=.012)
    m.box([.012, 0, .492], [.024, .33, .006], "webbing", r=.002)
    for y in (-1, 1):                                               # ends folded down and clipped
        m.tube([[.012, y*.16, .478], [.020, y*.176, .43], [.028, y*.150, .36]], .012, "webbing", squash=(.2, 1), n=8)
        m.box([.026, y*.162, .395], [.018, .012, .05], "black", r=.004)
    m.box([.124, 0, .20], [.008, .10, .055], "white", r=.002)
    return m


def first_aid():
    m = Model()
    m.box([0, 0, .045], [.27, .19, .084], "first_aid", r=.026)
    m.loft([np.column_stack([round_rect(.274, .194, .03), np.full(24, z)]) for z in (.043, .049)], "black", caps=False)
    lid = .0875
    m.box([0, 0, lid], [.030, .100, .003], "white", r=.0012).box([0, 0, lid], [.100, .030, .003], "white", r=.0012)
    for x in (-.075, .075):
        m.box([x, -.098, .048], [.034, .012, .036], "white", r=.004)
    m.tube([[-.035, -.095, .040], [-.032, -.118, .036], [.032, -.118, .036], [.035, -.095, .040]], .005, "black", n=8)
    roll = Model().lathe([(.009, -.024), (.022, -.024), (.0225, -.022), (.0225, .022), (.022, .024), (.009, .024)], [0, 0, .0225], [0, 1, 0], "white", n=36)
    m.add(roll, [.20, -.075, 0], turn("z", 25))
    m.add(Model().lathe([(.009, 0), (.026, 0), (.0265, .001), (.0265, .018), (.026, .019), (.009, .019)], [0, 0, 0], [0, 0, 1], "rope", n=36), [.185, .01, 0])
    m.box([.19, .085, .004], [.055, .045, .007], "white", r=.002, rot=turn("z", 18))
    return m
