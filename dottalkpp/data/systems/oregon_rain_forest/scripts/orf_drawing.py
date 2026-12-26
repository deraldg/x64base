"""Draws tables as boxes and finds a clear path for the lines between them. Used by orf_diagrams.py.

Everything sits on a 10-unit grid. A line leaves the field that holds the link and arrives at the table it points to.
Two lines never share a stretch; they may cross.
"""
from __future__ import annotations

import heapq
import html

G = 10                      # grid
ROW, HEAD, STUB, GUTTER, LABEL = 20, 50, 3, 130, 50
FIR, INK, SOFT, LINE, FLAG, PAPER = "#17392f", "#1d2925", "#51625b", "#b3beb9", "#b8430f", "#f6f8f7"
KINDS = {"master": ("#17392f", "What we know: people, parts, places"), "transaction": ("#235a78", "What happened: one row for each event"),
         "config": ("#66736d", "Settings: short lists that rarely change")}


class Problem(Exception):
    """The layout and the tables do not agree, or a line has no way through."""


def esc(s):
    return html.escape(str(s), quote=True)


def wide(s, size):
    """About how wide a text is, a little on the safe side."""
    return sum(.3 if c in "iljtf.,:;' ()" else .84 if c in "MWmw_" else .67 if c.isupper() or c.isdigit() else .54 for c in str(s)) * size


def text(x, y, s, size=13, fill=INK, weight=400, anchor="start", extra=""):
    return f'<text x="{x:g}" y="{y:g}" font-size="{size:g}" fill="{fill}" font-weight="{weight}" text-anchor="{anchor}"{extra}>{esc(s)}</text>'


def rect(x, y, w, h, fill="#fff", stroke="none", extra=""):
    return f'<rect x="{x:g}" y="{y:g}" width="{w:g}" height="{h:g}" fill="{fill}" stroke="{stroke}"{extra}/>'


def line(points, stroke=INK, width=1.5, extra=""):
    return f'<polyline points="{" ".join(f"{x:g},{y:g}" for x, y in points)}" fill="none" stroke="{stroke}" stroke-width="{width:g}"{extra}/>'


def wrap(s, most):
    out = [""]
    for word in str(s).split():
        if out[-1] and len(out[-1]) + 1 + len(word) > most:
            out.append(word)
        else:
            out[-1] = (out[-1] + " " + word).strip()
    return out


def up(n):
    return int(-(-n // G) * G)


class Box:
    """One table. rows: (field, type, words, is it part of the key, is it a link, note about a table on another sheet)."""

    def __init__(self, name, title, kind, rows, count="", foot=(), private=False):
        self.name, self.title, self.kind, self.count, self.private = name, title, kind, count, private
        self.rows, self.at, y = [], {}, HEAD + 6
        self.fw = max(wide(r[0], 13) for r in rows) + 14
        self.tw = max([wide(r[1], 12) for r in rows]) + 14 if any(r[1] for r in rows) else 0
        most = 40
        for r in rows:
            words = wrap(r[2], most) if r[2] else [""]
            self.rows.append((y, r, words))
            self.at[r[0]] = y + ROW // 2
            y += ROW * len(words)
        self.foot = [w for f in foot for w in wrap(f, 58)]
        self.foot_y = y + 6
        self.h = up(y + (6 + 17 * len(self.foot) + 8 if self.foot else 4))
        body = max(LABEL + self.fw + self.tw + wide(ws[0] if len(ws) == 1 else max(ws, key=len), 12) + (wide(r[5], 12) + 22 if r[5] else 8)
                   for _y, r, ws in self.rows)
        self.w = up(max(body, wide(name, 19) + wide(count, 12) + 46 + (62 if private else 0), wide(title, 12.5) + 28,
                        max([wide(f, 11.5) for f in self.foot] or [0]) + 28, 230))
        self.x = self.y = 0

    def svg(self):
        x, y, w = self.x, self.y, self.w
        color = KINDS[self.kind][0]
        o = [f'<g><title>{esc(self.name)}: {esc(self.title)}</title>', rect(x + 4, y + 5, w, self.h, "#c9d1cd"), rect(x, y, w, self.h, "#fff", color, ' stroke-width="1.5"'),
             rect(x, y, w, HEAD, color), text(x + 12, y + 23, self.name, 19, "#fff", 800), text(x + 12, y + 41, self.title, 12.5, "#e4ebe8")]
        if self.count:
            o.append(text(x + w - 12, y + 22, self.count, 12, "#fff", 600, "end"))
        if self.private:
            px = x + 24 + wide(self.name, 19)
            o += [rect(px, y + 8, 56, 18, FLAG), text(px + 28, y + 21, "Private", 12, "#fff", 600, "middle")]
        last_key = [ry + ROW * len(ws) for ry, r, ws in self.rows if r[3]]
        for ry, (field, typ, _s, key, link, note), words in self.rows:
            base = y + ry + 14
            if key:
                o.append(rect(x + .75, y + ry, w - 1.5, ROW * len(words), "#e9efec"))
            if key:
                o.append(text(x + 8, base, "PK", 10, color, 800))
            if link:
                o.append(text(x + 27, base, "FK", 10, FLAG, 800))
            o.append(text(x + LABEL, base, field, 13, INK, 800 if key else 600))
            if typ:
                o.append(text(x + LABEL + self.fw, base, typ, 12, SOFT))
            for i, s in enumerate(words):
                o.append(text(x + LABEL + self.fw + self.tw, base + i * (ROW - 4), s, 12, SOFT))
            if note:
                o.append(text(x + w - 10, base, note, 12, FLAG, 600, "end"))
        if last_key and max(last_key) < self.foot_y - 6:
            o.append(line([(x, y + max(last_key)), (x + w, y + max(last_key))], LINE, 1))
        if self.foot:
            o.append(line([(x + 10, y + self.foot_y), (x + w - 10, y + self.foot_y)], LINE, 1))
            for i, f in enumerate(self.foot):
                o.append(text(x + 12, y + self.foot_y + 16 + 17 * i, f, 11.5, SOFT))
        return "".join(o) + "</g>"


def place(columns, boxes, top, left=110, gap=80, gutter=GUTTER):
    """Columns from left to right, tables from top to bottom. Shorter columns are spread to the height of the tallest."""
    tall = max(sum(boxes[n].h for n in c) + gap * (len(c) - 1) for c in columns)
    x = left
    for c in columns:
        w = max(boxes[n].w for n in c)
        free = tall - sum(boxes[n].h for n in c)
        space = up(min(free / max(len(c) - 1, 1), 170)) if len(c) > 1 else 0
        y = top + up((free - space * (len(c) - 1)) / 2)
        for n in c:
            boxes[n].x, boxes[n].y, boxes[n].w = x, y, w
            y += boxes[n].h + space
        x += w + gutter
    return x - gutter + left, top + tall


class Router:
    def __init__(self, boxes, w, h, top):
        self.boxes, self.W, self.H, self.top = boxes, w // G, h // G, top // G
        self.blocked, self.near, self.used, self.ports = set(), {}, {}, set()
        for b in boxes.values():
            x0, x1, y0, y1 = b.x // G, (b.x + b.w) // G, b.y // G, (b.y + b.h) // G
            for x in range(x0 - 3, x1 + 4):
                for y in range(y0 - 3, y1 + 4):
                    if x0 - 1 <= x <= x1 + 1 and y0 - 1 <= y <= y1 + 1:
                        self.blocked.add((x, y))
                    else:
                        self.near[x, y] = 3

    def ends(self, box, want, exact):
        """Places on both sides of a table where a line can start: cost by its distance from the wanted row."""
        out = []
        for side, x in ((-1, box.x // G), (1, (box.x + box.w) // G)):
            for y in range(box.y // G + 1, (box.y + box.h) // G):
                off = abs(y - want)
                if (exact and off) or any((box.name, side, y + d) in self.ports for d in (-1, 0, 1)):
                    continue
                out.append((x, y, side, off * .8))
        return out

    def route(self, child, child_row, parent, parent_row):
        starts = self.ends(child, child_row, True) or self.ends(child, child_row, False)
        goals = {(x + STUB * s, y): (x, y, s, c) for x, y, s, c in self.ends(parent, parent_row, False)
                 if parent is not child or abs(y - child_row) >= 5}
        heap, best, back, n = [], {}, {}, 0
        for x, y, side, c in starts:
            node = (x + STUB * side, y, 0)
            if self.free(node[0], y, 0):
                best[node] = c
                back[node] = (None, (x, y, side))
                heapq.heappush(heap, (c, n, node))
                n += 1
        lowest = {}
        while heap:
            cost, _, node = heapq.heappop(heap)
            if node == "end":
                end = lowest["from"]
                return self.finish(child, parent, end, goals[end[:2]], back)
            if cost > best[node]:
                continue
            x, y, d = node
            if d == 0 and (x, y) in goals:
                total = cost + goals[x, y][3]
                if total < lowest.get("cost", 1e9):
                    lowest = {"cost": total, "from": node}
                    n += 1
                    heapq.heappush(heap, (total, n, "end"))
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                nx, ny, nd = x + dx, y + dy, 0 if dx else 1
                if not self.free(nx, ny, nd) or (nd != d and not self.free(x, y, nd)):
                    continue
                step = 1 + (14 if nd != d else 0) + self.near.get((nx, ny), 0)
                step += 7 if (1 - nd) in self.used.get((nx, ny), ()) else 0
                step += 4 * sum(nd in self.used.get(p, ()) for p in (((nx, ny - 1), (nx, ny + 1)) if nd == 0 else ((nx - 1, ny), (nx + 1, ny))))
                new, key = cost + step, (nx, ny, nd)
                if new < best.get(key, 1e9):
                    best[key] = new
                    back[key] = (node, None)
                    n += 1
                    heapq.heappush(heap, (new, n, key))
        raise Problem(f"no way through from {child.name} to {parent.name}: change the layout")

    def free(self, x, y, d):
        return 6 <= x < self.W - 5 and self.top <= y < self.H and (x, y) not in self.blocked and d not in self.used.get((x, y), ())

    def finish(self, child, parent, node, goal, back):
        cells, start = [], None
        while node:
            cells.append(node[:2])
            node, first = back[node]
            start = first or start
        cells.reverse()
        for name, (x, y, side) in ((child.name, start), (parent.name, goal[:3])):
            self.ports.add((name, side, y))
            for i in range(STUB + 1):
                self.used.setdefault((x + i * side, y), set()).update((0, 1))
        for a, b in zip(cells, cells[1:]):
            for c in (a, b):
                self.used.setdefault(c, set()).add(0 if a[1] == b[1] else 1)
        cells = [start[:2]] + cells + [goal[:2]]
        for a, b, c in zip(cells, cells[1:], cells[2:]):       # a corner takes the whole cell
            if a[0] != c[0] and a[1] != c[1]:
                self.used.setdefault(b, set()).update((0, 1))
        points = [cells[0]] + [b for a, b, c in zip(cells, cells[1:], cells[2:]) if a != b and not (a[0] == b[0] == c[0] or a[1] == b[1] == c[1])] + [cells[-1]]
        return [(x * G, y * G) for x, y in points], start[2], goal[2]


def link_svg(points, side1, side2, one_child, may_be_empty, declared):
    """Crow's foot at the table that holds the link, one or two bars at the table it points to."""
    (x, y), (px, py) = points[0], points[-1]
    dash = "" if declared else ' stroke-dasharray="7 5"'
    o = [line(points, "#fff", 5), line(points, INK, 1.5, dash + ' stroke-linejoin="round"')]
    if one_child:
        o.append(line([(x + 9 * side1, y - 7), (x + 9 * side1, y + 7)], INK, 1.6))
    else:
        o.append(line([(x, y - 7), (x + 13 * side1, y), (x, y + 7)], INK, 1.6))
    o.append(f'<circle cx="{x + 18 * side1:g}" cy="{y:g}" r="4.5" fill="#fff" stroke="{INK}" stroke-width="1.5"/>')
    o.append(line([(px + 9 * side2, py - 7), (px + 9 * side2, py + 7)], INK, 1.6))
    if may_be_empty:
        o.append(f'<circle cx="{px + 18 * side2:g}" cy="{py:g}" r="4.5" fill="#fff" stroke="{INK}" stroke-width="1.5"/>')
    else:
        o.append(line([(px + 15 * side2, py - 7), (px + 15 * side2, py + 7)], INK, 1.6))
    return "".join(o)
