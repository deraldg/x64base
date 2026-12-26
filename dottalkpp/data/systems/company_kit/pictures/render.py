"""Draw a Model as a picture: a small renderer with one sun, soft shadows, a sky to reflect, and water or a table.

Every step is plain arithmetic on arrays, so the same model gives the same picture. It works in two passes: first find
which surface each pixel sees, then work out the light on it.
"""
from __future__ import annotations

import numpy as np
from PIL import Image

from .shapes import unit

SMOOTH = 2                      # draw at twice the size, then shrink, so edges come out clean
SUN = unit([0.30, -0.62, 0.95])

# name: (color, how metallic 0..1, how rough 0..1, pattern)
MATERIALS = {
    "alu": ((0.80, 0.82, 0.83), 0.85, 0.42, "brushed"), "alu_in": ((0.70, 0.72, 0.73), 0.55, 0.65, None),
    "alu_rail": ((0.86, 0.87, 0.88), 0.95, 0.25, None), "coat": ((0.46, 0.50, 0.50), 0.0, 0.9, "speckle"),
    "diamond": ((0.74, 0.76, 0.77), 0.8, 0.40, "diamond"), "galv": ((0.66, 0.69, 0.71), 0.65, 0.55, "spangle"),
    "steel": ((0.78, 0.79, 0.80), 1.0, 0.18, None), "brass": ((0.95, 0.66, 0.22), 0.40, 0.40, None),
    "bronze": ((0.72, 0.44, 0.22), 0.8, 0.38, None), "lead": ((0.33, 0.35, 0.37), 0.5, 0.6, None),
    "rubber": ((0.045, 0.048, 0.05), 0.0, 0.75, None), "black": ((0.05, 0.055, 0.06), 0.0, 0.45, None),
    "cowl": ((0.045, 0.13, 0.125), 0.0, 0.16, None), "leg": ((0.13, 0.16, 0.165), 0.1, 0.35, None),
    "orange": ((0.88, 0.25, 0.07), 0.0, 0.5, None), "orange_cloth": ((0.86, 0.25, 0.06), 0.0, 0.85, "cloth"),
    "green_cloth": ((0.10, 0.24, 0.20), 0.0, 0.85, "cloth"), "cushion": ((0.12, 0.20, 0.19), 0.0, 0.7, "cloth"),
    "webbing": ((0.06, 0.065, 0.07), 0.0, 0.8, "cloth"), "rope": ((0.80, 0.72, 0.55), 0.0, 0.9, "rope"),
    "rope_dark": ((0.12, 0.25, 0.23), 0.0, 0.9, "rope"), "white": ((0.90, 0.91, 0.90), 0.0, 0.35, None),
    "fir": ((0.66, 0.37, 0.15), 0.0, 0.22, "wood"), "oak": ((0.55, 0.33, 0.15), 0.0, 0.25, "wood"),
    "fir_in": ((0.72, 0.46, 0.22), 0.0, 0.35, "wood"), "ash": ((0.80, 0.62, 0.38), 0.0, 0.25, "wood"),
    "paint_green": ((0.05, 0.20, 0.16), 0.0, 0.2, None), "paint_cream": ((0.87, 0.83, 0.70), 0.0, 0.25, None),
    "teal": ((0.03, 0.30, 0.30), 0.0, 0.3, None), "first_aid": ((0.02, 0.36, 0.20), 0.0, 0.45, None),
    "red": ((0.62, 0.05, 0.04), 0.0, 0.3, None), "amber": ((0.85, 0.42, 0.04), 0.0, 0.3, None),
    "glass": ((0.03, 0.05, 0.06), 0.3, 0.05, None),
}
NAMES = list(MATERIALS)


def noise(p, scale, seed=0):
    """Smooth, repeatable bumps between 0 and 1."""
    q = p * scale + seed * 17.3
    i = np.floor(q)
    f = q - i
    f = f * f * (3 - 2 * f)

    def corner(*o):
        k = i + np.array(o)
        h = np.sin(k[..., 0] * 127.1 + k[..., 1] * 311.7 + k[..., 2] * 74.7) * 43758.5453
        return h - np.floor(h)
    x, y, z = f[..., 0], f[..., 1], f[..., 2]
    low = (corner(0, 0, 0)*(1-x) + corner(1, 0, 0)*x)*(1-y) + (corner(0, 1, 0)*(1-x) + corner(1, 1, 0)*x)*y
    high = (corner(0, 0, 1)*(1-x) + corner(1, 0, 1)*x)*(1-y) + (corner(0, 1, 1)*(1-x) + corner(1, 1, 1)*x)*y
    return low * (1 - z) + high * z


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


class Camera:
    def __init__(self, target, turn, tilt, distance, view=24.0):
        a, b = np.radians(turn), np.radians(tilt)
        self.eye = np.asarray(target, float) + distance * np.array([np.cos(b)*np.cos(a), np.cos(b)*np.sin(a), np.sin(b)])
        self.ahead = unit(np.asarray(target, float) - self.eye)
        self.right = unit(np.cross(self.ahead, [0, 0, 1.0]))
        self.up = np.cross(self.right, self.ahead)
        self.zoom = 1 / np.tan(np.radians(view) / 2)

    def rays(self, w, h):
        x = (np.arange(w) + 0.5 - w / 2) / (w / 2) / self.zoom
        y = (h / 2 - np.arange(h) - 0.5) / (w / 2) / self.zoom
        return self.ahead + x[None, :, None] * self.right + y[:, None, None] * self.up       # length along ahead is 1

    def project(self, p, w, h):
        q = p - self.eye
        z = q @ self.ahead
        return (w/2 + (q @ self.right) / z * self.zoom * w/2, h/2 - (q @ self.up) / z * self.zoom * w/2, z)


class SunCamera:
    """Looks along the sun's rays at a ball of the given size: tells what is in shadow."""
    def __init__(self, center, reach):
        self.center, self.reach = np.asarray(center, float), reach
        self.ahead = -SUN
        self.right = unit(np.cross(self.ahead, [0, 0, 1.0]))
        self.up = np.cross(self.right, self.ahead)

    def project(self, p, w, h):
        q = p - self.center
        return (w/2 + (q @ self.right) / self.reach * w/2, h/2 - (q @ self.up) / self.reach * h/2, q @ self.ahead + 100.0)


def raster(verts, cam, w, h, flat=False, above=None):
    """Which triangle each pixel sees: distance, triangle number (-1 none) and the weights of its corners."""
    x, y, z = cam.project(verts, w, h)
    far = np.full((h, w), np.inf, np.float32)
    tri = np.full((h, w), -1, np.int32)
    bary = np.zeros((h, w, 2), np.float32)
    area = (x[:, 1]-x[:, 0])*(y[:, 2]-y[:, 0]) - (x[:, 2]-x[:, 0])*(y[:, 1]-y[:, 0])
    x0, x1 = np.clip(np.floor(x.min(1)), 0, w).astype(int), np.clip(np.ceil(x.max(1)) + 1, 0, w).astype(int)
    y0, y1 = np.clip(np.floor(y.min(1)), 0, h).astype(int), np.clip(np.ceil(y.max(1)) + 1, 0, h).astype(int)
    for i in np.flatnonzero((abs(area) > 1e-9) & (x1 > x0) & (y1 > y0)):
        px = np.arange(x0[i], x1[i]) + 0.5
        py = (np.arange(y0[i], y1[i]) + 0.5)[:, None]
        (ax, bx, cx), (ay, by, cy) = x[i], y[i]
        b = ((px-ax)*(cy-ay) - (cx-ax)*(py-ay)) / area[i]
        c = ((bx-ax)*(py-ay) - (px-ax)*(by-ay)) / area[i]
        a = 1 - b - c
        hit = (a >= -1e-6) & (b >= -1e-6) & (c >= -1e-6)
        if not hit.any():
            continue
        if flat:
            d = a*z[i, 0] + b*z[i, 1] + c*z[i, 2]
        else:                                               # things shrink with distance, so weigh corners by it
            wa, wb, wc = a/z[i, 0], b/z[i, 1], c/z[i, 2]
            d = 1 / (wa + wb + wc)
            b, c = wb*d, wc*d
        if above is not None:
            height = verts[i, 0, 2]*(1-b-c) + verts[i, 1, 2]*b + verts[i, 2, 2]*c
            hit &= height <= above
        box = (slice(y0[i], y1[i]), slice(x0[i], x1[i]))
        hit &= d < far[box]
        if hit.any():
            far[box] = np.where(hit, d, far[box])
            tri[box] = np.where(hit, i, tri[box])
            bary[box] = np.where(hit[..., None], np.stack([b, c], -1), bary[box])
    return far, tri, bary


class Scene:
    """water: color of the water, or None for a table. ground: color of the table. level: height of either."""
    def __init__(self, camera, water=None, ground=(0.80, 0.84, 0.83), level=0.0, ripple=1.0, trees=0.55, backdrop=None):
        self.cam, self.water, self.ground, self.level = camera, water, np.array(ground), level
        self.ripple, self.trees, self.backdrop = ripple, trees, backdrop

    def below(self):
        """The water as a surface above it reflects it: paler and grayer than the water itself."""
        w = np.array(self.water)
        return (0.35 * w + 0.65 * w.mean()) * 1.5

    # -- light ------------------------------------------------------------------------------------
    def sky(self, d, rough):
        """What a surface sees when it reflects toward d: bright overhead, a dark line of trees, the ground below."""
        z = d[..., 2:3]
        soft = 0.03 + rough * 0.5
        up = np.array([0.86, 0.93, 1.0]) * (0.62 + 0.55 * np.clip(z, 0, 1)) 
        low = self.below() * 0.95 + 0.06 if self.water is not None else self.ground * 0.62
        base = low + (up - low) * step(-soft, soft, z)
        band = np.exp(-((z - 0.10) / (0.09 + rough * 0.25)) ** 2) * self.trees * (1 - rough * 0.6)
        base = base * (1 - band) + np.array([0.10, 0.17, 0.15]) * band
        glow = np.clip((d * SUN).sum(-1, keepdims=True), 0, 1)
        return base + (glow ** (4 + 220 * (1 - rough) ** 3)) * (0.35 + 1.6 * (1 - rough) ** 2)

    def ambient(self, n):
        z = n[..., 2:3] * 0.5 + 0.5
        low = self.below() * 0.5 + 0.08 if self.water is not None else self.ground * 0.42
        return low * (1 - z) + np.array([0.60, 0.66, 0.72]) * z

    def pattern(self, name, p, n, color):
        """Surface detail worked out from the point in space: (color, normal)."""
        if name == "wood":
            grain = noise(p * [1.2, 14, 14], 6.0) * 0.6 + noise(p * [0.8, 45, 45], 5.0, 3) * 0.4
            color = color * (0.70 + 0.55 * grain[..., None])
        elif name == "speckle":
            color = color * (0.82 + 0.36 * noise(p, 160.0)[..., None])
        elif name == "brushed":
            color = color * (0.955 + 0.09 * noise(p * [0.25, 0.25, 3.0], 70.0)[..., None])
        elif name == "spangle":
            color = color * (0.88 + 0.24 * noise(p, 45.0)[..., None])
        elif name == "cloth":
            color = color * (0.86 + 0.28 * noise(p, 420.0)[..., None])
        elif name == "rope":
            twist = np.sin((p[..., 0] + p[..., 1] + p[..., 2] * 1.7) * 420.0)
            color = color * (0.80 + 0.22 * twist[..., None])
        elif name == "diamond":
            u, v = (p[..., 0] + p[..., 1]) / 0.052, (p[..., 0] - p[..., 1]) / 0.052
            cell = (np.floor(u) + np.floor(v)) % 2
            fu, fv = u - np.floor(u) - 0.5, v - np.floor(v) - 0.5
            a, b = np.where(cell > 0, fu, fv), np.where(cell > 0, fv, fu)
            bump = np.clip(1 - (a / 0.42) ** 2 - (b / 0.13) ** 2, 0, 1)
            tilt = np.where(bump > 0, b, 0) * 3.2
            sign = np.where(cell > 0, -1.0, 1.0)
            n = n + np.stack([tilt, tilt * sign, np.zeros_like(tilt)], -1) * (abs(n[..., 2:3]) > 0.7)
            n = n / np.linalg.norm(n, axis=-1, keepdims=True)
            color = color * (0.86 + 0.24 * bump[..., None])
        return color, n

    def shade(self, p, n, view, ids, lit, open_sky):
        out = np.zeros_like(p)
        for k in np.unique(ids):
            pick = ids == k
            color, metal, rough, pat = MATERIALS[NAMES[k]]
            pp, nn, vv = p[pick], n[pick], view[pick]
            color, nn = self.pattern(pat, pp, nn, np.broadcast_to(np.array(color), pp.shape))
            facing = np.clip(-(nn * vv).sum(-1, keepdims=True), 0, 1)
            bounce = vv + 2 * facing * nn
            sun = np.clip((nn * SUN).sum(-1, keepdims=True), 0, 1) * lit[pick][:, None]
            air = open_sky[pick][:, None]
            matte = color * (self.ambient(nn) * air + np.array([1.0, 0.96, 0.88]) * 0.95 * sun)
            toward = np.clip((nn * SUN).sum(-1, keepdims=True) * 4, 0, 1)
            mirror = self.sky(bounce, rough) * (0.35 + 0.65 * air) * (1 - 0.30 * toward * (1 - lit[pick][:, None]))
            edge = (0.04 + 0.96 * (1 - facing) ** 5) * (1 - rough * 0.85)
            out[pick] = matte * (1 - metal) * (1 - edge) + mirror * (metal * color + (1 - metal) * edge)
        return out

    # -- picture ----------------------------------------------------------------------------------
    def draw(self, model, width, height):
        w, h = width * SMOOTH, height * SMOOTH
        verts, norms, outside, inside = model.triangles()
        mat = np.array([[NAMES.index(a), NAMES.index(b)] for a, b in zip(outside, inside)])
        lo, hi = verts.min((0, 1)), verts.max((0, 1))
        sun = SunCamera((lo + hi) / 2, np.linalg.norm(hi - lo) / 2 * 1.02)
        size = 1600
        depth, _, _ = raster(verts, sun, size, size, flat=True)

        def lit(p, spread):
            """Share of the sun that reaches a point: look for something nearer the sun, at 24 places around it."""
            x, y, z = sun.project(p, size, size)
            total = np.zeros(p.shape[:-1], np.float32)
            for i in range(24):
                r, a = spread * np.sqrt((i + 0.5) / 24) * size / (2 * sun.reach), i * 2.39996
                xi = np.clip(x + r * np.cos(a), 0, size - 1).astype(int)
                yi = np.clip(y + r * np.sin(a), 0, size - 1).astype(int)
                off = (x < 0) | (x >= size) | (y < 0) | (y >= size)
                total += (depth[yi, xi] > z - 0.004 - spread * 0.9) | off
            return total / 24

        rays = self.cam.rays(w, h)
        long = np.linalg.norm(rays, axis=-1, keepdims=True)
        view = rays / long

        def surface(verts_seen, above=None):
            far, tri, bary = raster(verts_seen, self.cam, w, h, above=above)
            hit = tri >= 0
            t, b = tri[hit], bary[hit]
            weights = np.column_stack([1 - b.sum(1), b])[:, :, None]
            p = (verts[t] * weights).sum(1)
            n = (norms[t] * weights).sum(1)
            return far, hit, t, p, n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)

        def lighted(hit, t, p, n, v, near):
            back = (n * v).sum(1) > 0
            n = np.where(back[:, None], -n, n)
            return self.shade(p, n, v, np.where(back, mat[t, 1], mat[t, 0]), lit(p + n * 0.004, 0.02), near)

        far, hit, t, p, n = surface(verts)
        near = self.crowding(far)[hit]
        picture = self.background(view)
        # the water or the table
        with np.errstate(divide="ignore", invalid="ignore"):
            reach = (self.level - self.cam.eye[2]) / rays[..., 2]
        floor = (rays[..., 2] < -1e-4) & (reach < far)
        if self.water is not None and model.hull is not None:               # no water inside the boat
            at = self.cam.eye + rays * np.where(floor, reach, 0)[..., None]
            x, half = model.hull.waterline(self.level)
            floor &= abs(at[..., 1]) > np.interp(at[..., 0], x, half, left=0, right=0) - 0.03
        q = self.cam.eye + rays[floor] * reach[floor][:, None]
        if self.water is not None:
            flip = verts * [1, 1, -1] + [0, 0, 2 * self.level]
            _, hit2, t2, p2, n2 = surface(flip, above=self.level)
            mirror = np.zeros((h, w, 4), np.float32)
            v2 = view[hit2] * [1, 1, -1]
            mirror[hit2] = np.column_stack([lighted(hit2, t2, p2, n2, v2, np.full(len(p2), 0.8)), np.ones(len(p2))])
            picture[floor] = self.lake(q, view[floor], reach[floor], np.argwhere(floor), mirror, lit)
        else:
            shade = lit(q, 0.10 * sun.reach) * 0.55 + lit(q, 0.03 * sun.reach) * 0.45
            contact = self.contact(q, verts)
            tone = self.ground * (0.50 + 0.50 * shade)[:, None] * contact[:, None]
            haze = step(2.2, 7.5, np.linalg.norm(q - (lo + hi) / 2, axis=1) / sun.reach)[:, None]
            picture[floor] = tone * (1 - haze) + self.ground * haze
        seen = hit & ~floor
        colors = np.zeros((h, w, 3))
        colors[hit] = lighted(hit, t, p, n, view[hit], near)
        picture[seen] = colors[seen]
        return self.finish(picture, width, height)

    def crowding(self, far):
        """Corners and undersides get less light: compare each pixel's distance with its neighbors'."""
        d = np.where(np.isfinite(far), far, 1e6)
        total = np.zeros_like(d)
        for i in range(20):
            r, a = 3 + 34 * SMOOTH * (i / 20) ** 1.3, i * 2.39996
            other = np.roll(d, (int(r * np.sin(a)), int(r * np.cos(a))), (0, 1))
            gap = d - other
            total += np.where((gap > 0.012) & (gap < 0.45), 1.0, 0) * (1 - np.clip(gap / 0.45, 0, 1) * 0.6)
        return np.clip(1 - total / 20 * 1.05, 0.22, 1)

    def contact(self, q, verts):
        """A soft dark patch where something nearly touches the table."""
        low = verts.reshape(-1, 3)
        low = low[low[:, 2] < self.level + 0.05 * np.ptp(low[:, 2])]
        if not len(low):
            return np.ones(len(q))
        cell = max(np.ptp(verts[..., 0]), np.ptp(verts[..., 1])) / 90
        lo = low.min(0)[:2] - 12 * cell
        shape = (np.ptp(low[:, :2], axis=0) / cell).astype(int) + 26
        map_ = np.zeros(shape)
        i = ((low[:, :2] - lo) / cell).astype(int)
        map_[i[:, 0], i[:, 1]] = 1
        for _ in range(5):
            map_ = (map_ + np.roll(map_, 1, 0) + np.roll(map_, -1, 0) + np.roll(map_, 1, 1) + np.roll(map_, -1, 1)) / 5
        j = np.clip((q[:, :2] - lo) / cell, 0, np.array(shape) - 1.001)
        k, f = j.astype(int), j - j.astype(int)
        g = lambda a, b: map_[np.minimum(k[:, 0] + a, shape[0]-1), np.minimum(k[:, 1] + b, shape[1]-1)]  # noqa: E731
        m = (g(0, 0)*(1-f[:, 0]) + g(1, 0)*f[:, 0])*(1-f[:, 1]) + (g(0, 1)*(1-f[:, 0]) + g(1, 1)*f[:, 0])*f[:, 1]
        return 1 - np.clip(m * 1.1, 0, 0.45)

    def waves(self, q):
        """How the water's surface leans at each point."""
        lean = np.zeros((len(q), 2))
        for i, (length, height) in enumerate(((3.7, .0130), (2.1, .0070), (1.2, .0036), (0.67, .0016), (0.36, .0008), (0.19, .00028), (0.11, .00014))):
            for j in range(3):
                a = 0.5 + i * 1.9 + j * 2.1
                d = np.array([np.cos(a), np.sin(a)])
                k = 2 * np.pi / length
                bend = 0.8 * np.sin(q[:, 0] * 0.9 / length + j) + 0.8 * np.cos(q[:, 1] * 1.1 / length - i)
                lean += height * k * np.cos(q[:, :2] @ d * k + i * 1.3 + j * 2.7 + bend)[:, None] * d * 0.55
        return lean * self.ripple

    def lake(self, q, view, reach, where, mirror, lit):
        lean = self.waves(q)
        calm = 1 / (1 + (reach / 26)[:, None] ** 2)                       # far waves blur together
        n = np.column_stack([-lean * calm, np.ones(len(q))])
        n /= np.linalg.norm(n, axis=1, keepdims=True)
        facing = np.clip(-(n * view).sum(1, keepdims=True), 0, 1)
        bounce = view + 2 * facing * n
        bounce[:, 2] = abs(bounce[:, 2])
        shine = 0.05 + 0.95 * (1 - facing) ** 4
        h, w = mirror.shape[:2]
        push = lean * calm * w * 0.075
        y = np.clip(where[:, 0] + push[:, 0] + push[:, 1], 0, h - 1).astype(int)
        x = np.clip(where[:, 1] + (push[:, 0] - push[:, 1]) * 0.8, 0, w - 1).astype(int)
        image = mirror[y, x]
        sky = self.sky(bounce, 0.08) if self.backdrop is None else self.backdrop(bounce)
        above = sky * (1 - image[:, 3:]) + image[:, :3] * image[:, 3:]
        shadow = lit(q, 0.05)[:, None]
        body = np.array(self.water) * (0.62 + 0.38 * shadow) * (0.9 + 3.0 * np.clip(lean.sum(1, keepdims=True), -0.12, 0.12))
        return body * (1 - shine) + above * shine * (0.8 + 0.2 * shadow) + image[:, :3] * image[:, 3:] * 0.16

    def background(self, view):
        if self.backdrop is not None:
            return self.backdrop(view)
        base = self.water if self.water is not None else self.ground
        return np.broadcast_to(np.array(base, float), view.shape).copy()

    def finish(self, picture, width, height):
        small = np.clip(picture, 0, None).reshape(height, SMOOTH, width, SMOOTH, 3).mean((1, 3))
        tone = small * (1 + small / 2.6) / (1 + small * 0.62)               # hold the highlights
        out = np.clip(tone * 1.06, 0, 1) ** (1 / 1.9)
        out = out + 0.16 * (out * out * (3 - 2 * out) - out) - 0.012            # a little more contrast
        return Image.fromarray((np.clip(out, 0, 1) * 255 + 0.5).astype(np.uint8))
