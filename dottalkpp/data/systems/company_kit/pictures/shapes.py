"""Simple solids and surfaces to model products with.

A Model is a list of patches. A patch is a grid of points, joined into four-sided faces, with one material.
Units are metres: x runs from stern to bow, y from starboard to port, z up.
"""
from __future__ import annotations

import numpy as np


def unit(v):
    v = np.asarray(v, float)
    return v / max(np.linalg.norm(v), 1e-12)


def turn(axis, degrees):
    """Rotation matrix about x, y or z."""
    a, i = np.radians(degrees), "xyz".index(axis)
    j, k = (i + 1) % 3, (i + 2) % 3
    m = np.eye(3)
    m[j, j] = m[k, k] = np.cos(a)
    m[j, k], m[k, j] = -np.sin(a), np.sin(a)
    return m


def round_rect(w, d, r, n=6):
    """Points around a rectangle with round corners, centred on 0,0."""
    r = min(r, w / 2 - 1e-6, d / 2 - 1e-6)
    out = []
    for cx, cy, start in ((w/2-r, d/2-r, 0), (-w/2+r, d/2-r, 90), (-w/2+r, -d/2+r, 180), (w/2-r, -d/2+r, 270)):
        for a in np.radians(np.linspace(start, start + 90, n)):
            out.append((cx + r * np.cos(a), cy + r * np.sin(a)))
    return np.array(out)


class Model:
    def __init__(self):
        self.patches = []       # (points [rows, columns, 3], material outside, material inside)
        self.hull = None        # set for boats, so the renderer can keep water out of them

    # -- building ---------------------------------------------------------------------------------
    def grid(self, points, mat, inside=None):
        self.patches.append((np.asarray(points, float), mat, inside or mat))
        return self

    def add(self, other, move=(0, 0, 0), rot=None, scale=1.0):
        rot = np.eye(3) if rot is None else rot
        for p, a, b in other.patches:
            self.patches.append((p * scale @ rot.T + np.asarray(move, float), a, b))
        return self

    def mirror_y(self, other):
        for p, a, b in other.patches:
            self.patches.append(((p * [1, -1, 1])[::-1], a, b))
        return self

    def flat(self, outline, mat):
        """A flat face inside an outline that has no hollows."""
        o = np.asarray(outline, float)
        o = np.vstack([o, o[:1]])
        return self.grid([np.repeat(o.mean(0)[None], len(o), 0), o], mat)

    def loft(self, rings, mat, caps=True, closed=True, inside=None):
        rings = np.asarray(rings, float)
        if closed:
            rings = np.concatenate([rings, rings[:, :1]], 1)
        self.grid(rings, mat, inside)
        if caps:
            self.flat(rings[0, ::-1], mat)
            self.flat(rings[-1], mat)
        return self

    def box(self, center, size, mat, r=0.0, rot=None):
        """A box; r rounds the four upright edges and softens top and bottom."""
        w, d, h = size
        if r <= 0:
            r = min(size) * 0.04
        rings = []
        for z, shrink in ((-h/2, r), (-h/2 + r*0.3, r*0.3), (-h/2 + r, 0), (h/2 - r, 0), (h/2 - r*0.3, r*0.3), (h/2, r)):
            ring = round_rect(w - 2*shrink, d - 2*shrink, max(r - shrink * 0.5, r * 0.4))
            rings.append(np.column_stack([ring, np.full(len(ring), z)]))
        rot = np.eye(3) if rot is None else rot
        return self.loft(np.array(rings) @ rot.T + np.asarray(center, float), mat)

    def tube(self, path, radius, mat, n=12, caps=True, squash=(1.0, 1.0)):
        """A round bar along a path. radius may be one number or one per point."""
        path = np.asarray(path, float)
        radius = np.broadcast_to(radius, len(path))
        rings, up = [], None
        for i, p in enumerate(path):
            d = unit(path[min(i + 1, len(path) - 1)] - path[max(i - 1, 0)])
            if up is None:
                up = np.array([0, 0, 1.0]) if abs(d[2]) < 0.9 else np.array([1.0, 0, 0])
            side = unit(np.cross(d, up))
            up = unit(np.cross(side, d))
            a = np.linspace(0, 2 * np.pi, n, endpoint=False)
            rings.append(p + radius[i] * (np.outer(np.cos(a) * squash[0], side) + np.outer(np.sin(a) * squash[1], up)))
        return self.loft(rings, mat, caps)

    def lathe(self, profile, center, axis, mat, n=40, squash=1.0):
        """Spin a profile of (radius, height) points about an axis through center."""
        axis = unit(axis)
        a0 = unit(np.cross(axis, [0, 0, 1.0] if abs(axis[2]) < 0.9 else [1.0, 0, 0]))
        a1 = np.cross(axis, a0)
        t = np.linspace(0, 2 * np.pi, n + 1)
        rings = [np.asarray(center) + h * axis + r * (np.outer(np.cos(t), a0) + squash * np.outer(np.sin(t), a1))
                 for r, h in profile]
        return self.grid(rings, mat)

    def ball(self, center, size, mat, n=20):
        t = np.linspace(0, np.pi, n)
        u = np.linspace(0, 2 * np.pi, 2 * n)
        s = np.stack([np.outer(np.sin(t), np.cos(u)), np.outer(np.sin(t), np.sin(u)), -np.outer(np.cos(t), np.ones_like(u))], -1)
        return self.grid(s * np.asarray(size, float) + np.asarray(center, float), mat)

    # -- for the renderer -------------------------------------------------------------------------
    def triangles(self):
        """Corners [n,3,3], normals [n,3,3], outside material [n], inside material [n]."""
        verts, norms, outside, inside = [], [], [], []
        for p, mo, mi in self.patches:
            du = np.gradient(p, axis=0) if p.shape[0] > 2 else np.broadcast_to(p[-1:] - p[:1], p.shape)
            dv = np.gradient(p, axis=1) if p.shape[1] > 2 else np.broadcast_to(p[:, -1:] - p[:, :1], p.shape)
            closed = np.allclose(p[:, 0], p[:, -1], atol=1e-7)
            if closed and p.shape[1] > 3:
                ends = (p[:, 1] - p[:, -2]) / 2
                dv = np.array(dv)
                dv[:, 0] = dv[:, -1] = ends
            n = np.cross(du, dv)
            size = np.linalg.norm(n, axis=-1, keepdims=True)
            a, b, c, d = p[:-1, :-1], p[1:, :-1], p[1:, 1:], p[:-1, 1:]
            face = np.cross(b - a + c - d, d - a + c - b)
            face = face / np.maximum(np.linalg.norm(face, axis=-1, keepdims=True), 1e-12)
            n = np.where(size > 1e-10, n / np.maximum(size, 1e-12), 0)
            na, nb, nc, nd = n[:-1, :-1], n[1:, :-1], n[1:, 1:], n[:-1, 1:]

            def soft(m):        # a sharp edge keeps its face's own direction
                ok = (m * face).sum(-1, keepdims=True) > 0.72
                return np.where(ok, m, face)
            for q, m in (((a, b, c), (na, nb, nc)), ((a, c, d), (na, nc, nd))):
                v = np.stack(q, -2).reshape(-1, 3, 3)
                w = np.stack([soft(x) for x in m], -2).reshape(-1, 3, 3)
                keep = np.linalg.norm(np.cross(v[:, 1] - v[:, 0], v[:, 2] - v[:, 0]), axis=1) > 1e-12
                verts.append(v[keep]), norms.append(w[keep])
                outside += [mo] * int(keep.sum())
                inside += [mi] * int(keep.sum())
        return np.concatenate(verts), np.concatenate(norms), outside, inside
