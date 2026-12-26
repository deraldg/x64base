"""What is printed on the tubs, the cup and the cheese. One river winds around all of them: set side by side, it runs on from tub to tub.

A label is a flat picture of the whole way around. PRINTS says where each one is wrapped, so the renderer can look up the color of any point.
"""
from __future__ import annotations

from functools import lru_cache
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

FONTS = Path(__file__).resolve().parents[1] / "fonts"
WIDE = 4400                     # points all the way around; half of it is the side one sees
CREAM = (250, 249, 243)
# flavor: (ground, river, plants on the bank, words)
LABELS = {
    "plain": ((52, 66, 148), CREAM, "camas", ("plain", "organic whole-milk yogurt", "32 OZ (2 LB) 907 g")),
    "honey": ((238, 169, 32), CREAM, "clover", ("honey", "yogurt made with organic milk", "32 OZ (2 LB) 907 g")),
    "berry": ((122, 34, 82), CREAM, "berries", ("berry", "organic yogurt", "6 OZ 170 g")),
    "strained": ((28, 92, 74), CREAM, "cattails", ("strained", "organic yogurt, thick", "32 OZ (2 LB) 907 g")),
}


def lettering(size):
    return ImageFont.truetype(str(FONTS / "caprasimo-latin.ttf"), int(size))


def small(size, weight=600):
    f = ImageFont.truetype(str(FONTS / "hanken-grotesk-latin.ttf"), int(size))
    f.set_variation_by_axes([weight])
    return f


def middle(d, x, y, text, font, fill, spread=0):
    """Text with its middle at x and its baseline at y. spread: extra room between the letters."""
    wide = sum(d.textlength(c, font=font) + spread for c in text) - spread if spread else d.textlength(text, font=font)
    x -= wide / 2
    if not spread:
        d.text((x, y), text, font=font, fill=fill, anchor="ls")
        return
    for c in text:
        d.text((x, y), c, font=font, fill=fill, anchor="ls")
        x += d.textlength(c, font=font) + spread


def river(x, wide, tall):
    """The middle of the river at x. Two bends to the half one sees, and the same height and slope at both edges of it."""
    a = 2 * np.pi * (x / wide - .25) * 2
    return tall * (.545 + .052 * np.sin(a))


# ------------------------------------------------------------------ what grows on the bank
def camas(d, x, y, s, colors):
    stem, petal = colors
    d.line([(x, y), (x + s * .03, y - s)], fill=stem, width=max(2, int(s * .022)))
    for k in (-1, 1):
        d.line([(x, y), (x + k * s * .10, y - s * .30), (x + k * s * .20, y - s * .46)], fill=stem, width=max(2, int(s * .03)), joint="curve")
    for i, (dx, up, r) in enumerate(((-.13, .56, .105), (.14, .64, .100), (-.09, .76, .088), (.10, .86, .075), (.02, .97, .060))):
        cx, cy = x + dx * s, y - up * s
        for j in range(6):
            a = np.radians(j * 60 + i * 17)
            tip, side = (cx + r * s * np.cos(a), cy + r * s * np.sin(a)), r * s * .22
            m = (cx + r * s * .55 * np.cos(a), cy + r * s * .55 * np.sin(a))
            d.polygon([(cx, cy), (m[0] - side * np.sin(a), m[1] + side * np.cos(a)), tip, (m[0] + side * np.sin(a), m[1] - side * np.cos(a))], fill=petal)


def clover(d, x, y, s, colors):
    stem, petal = colors
    s *= .8
    d.line([(x, y), (x, y - s * .72)], fill=stem, width=max(2, int(s * .03)))
    for a in (200, 270, 340):
        cx, cy = x + s * .12 * np.cos(np.radians(a)), y - s * .30 + s * .12 * np.sin(np.radians(a))
        d.ellipse([cx - s * .10, cy - s * .10, cx + s * .10, cy + s * .10], fill=stem)
    for row, (n, r) in enumerate(((7, .20), (6, .15), (4, .09))):
        for j in range(n):
            cx, cy = x + r * s * (2 * j / (n - 1) - 1), y - s * (.74 + .075 * row) + s * .03 * abs(2 * j / (n - 1) - 1)
            d.ellipse([cx - s * .036, cy - s * .085, cx + s * .036, cy + s * .055], fill=petal)


def berries(d, x, y, s, colors):
    stem, fruit = colors
    d.line([(x, y), (x + s * .06, y - s * .45), (x - s * .02, y - s * .82)], fill=stem, width=max(2, int(s * .03)), joint="curve")
    for dx, up in ((-.16, .42), (.20, .52), (-.12, .68)):
        d.polygon([(x + s * .03, y - up * s), (x + dx * s * .6, y - (up + .11) * s), (x + dx * s * 1.4, y - (up + .06) * s), (x + dx * s * .7, y - (up - .06) * s)], fill=stem)
    for dx, up in ((.13, .74), (-.10, .86), (.09, .93), (.24, .84)):
        r, cx, cy = s * .085, x + dx * s, y - up * s
        d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=fruit)
        d.ellipse([cx - r * .32, cy - r * .55, cx + r * .32, cy + r * .09], fill=stem)


def cattails(d, x, y, s, colors):
    stem, head = colors
    for dx, up in ((-.12, .82), (.02, 1.0), (.14, .72)):
        d.line([(x + dx * s * .3, y), (x + dx * s, y - up * s)], fill=stem, width=max(2, int(s * .025)))
        d.rounded_rectangle([x + dx * s - s * .032, y - up * s + s * .06, x + dx * s + s * .032, y - up * s + s * .30], radius=s * .032, fill=head)
    for k in (-1, 1):
        d.line([(x, y), (x + k * s * .12, y - s * .36), (x + k * s * .26, y - s * .58)], fill=stem, width=max(2, int(s * .04)), joint="curve")


PLANTS = {"camas": (camas, ((126, 160, 120), (176, 186, 240))), "clover": (clover, ((104, 116, 40), (255, 244, 214))),
          "berries": (berries, ((150, 170, 120), (236, 160, 200))), "cattails": (cattails, ((150, 190, 130), (226, 178, 96)))}


@lru_cache(None)
def label(flavor, shape):
    """The label as numbers. shape: its height as a share of the way around."""
    ground, water, plant, (name, what, size) = LABELS[flavor]
    wide, tall = WIDE, int(WIDE * shape)
    im = Image.new("RGB", (wide, tall), ground)
    d = ImageDraw.Draw(im)
    x = np.arange(0, wide + 8, 8)
    y = river(x, wide, tall)
    draw_plant, colors = PLANTS[plant]
    sizes = np.random.default_rng(1959).uniform(.75, 1.0, 40)
    for i, at in enumerate(np.linspace(.02, .98, 25)):              # none behind the name
        if min(abs(at - c) for c in (.5, 0, 1)) > .162:
            draw_plant(d, at * wide, river(at * wide, wide, tall) - tall * .03, tall * .26 * sizes[i], colors)
    half = tall * (.050 + .012 * np.sin(4 * np.pi * x / wide * 2))
    d.polygon([*zip(x, y - half), *zip(x[::-1], (y + half)[::-1])], fill=water)
    line = tuple(int(.72 * c + .28 * w) for c, w in zip(ground, water))
    d.line([*zip(x, y + half * 1.75)], fill=line, width=int(tall * .012), joint="curve")
    for c in (.5, 0, 1):                                            # front and back
        at = c * wide
        middle(d, at, tall * .295, "Long Tom", lettering(tall * .190), water)
        middle(d, at, tall * .385, "CREAMERY", small(tall * .052, 700), water, spread=tall * .030)
        middle(d, at, tall * .800, name, lettering(tall * .185), water)
        middle(d, at, tall * .880, what, small(tall * .050, 600), water)
        middle(d, at, tall * .950, size, small(tall * .036, 600), water)
    return linear(im)


@lru_cache(None)
def round_label(kind):
    """What lies flat on top: the paper on a cheese, or a lid. The middle of the picture is the middle of the circle."""
    n = 1400
    im = Image.new("RGB", (n, n), CREAM)
    d = ImageDraw.Draw(im)
    ink = (52, 66, 148) if kind == "cheese" else LABELS[kind][0]
    if kind != "cheese":
        im.paste(ink, (0, 0, n, n))
    fill = ink if kind == "cheese" else CREAM
    d.ellipse([n * .045, n * .045, n * .955, n * .955], outline=fill, width=int(n * .012))
    x = np.linspace(n * .09, n * .91, 90)
    y = n * (.545 + .035 * np.sin((x / n - .5) * 4 * np.pi))
    d.polygon([*zip(x, y - n * .028), *zip(x[::-1], (y + n * .028)[::-1])], fill=fill)
    middle(d, n / 2, n * .43, "Long Tom", lettering(n * .165), fill)
    middle(d, n / 2, n * .28, "CREAMERY", small(n * .042, 700), fill, spread=n * .024)
    middle(d, n / 2, n * .725, "aged cheese" if kind == "cheese" else LABELS[kind][3][0], lettering(n * .115), fill)
    middle(d, n / 2, n * .80, "organic, aged 90 days" if kind == "cheese" else "Veneta, Oregon", small(n * .046, 600), fill)
    if kind == "cheese":
        middle(d, n / 2, n * .86, "2 LB 907 g", small(n * .036, 600), fill)
    return linear(im)


def linear(im):
    return (np.asarray(im, np.float32) / 255) ** 2.05


def look_up(art, u, v):
    """Colors at places in a picture, 0 to 1 across and 0 to 1 up, blended between points."""
    h, w = art.shape[:2]
    x, y = np.clip(u, 0, 1) * (w - 1), (1 - np.clip(v, 0, 1)) * (h - 1)
    i, j = np.minimum(x.astype(int), w - 2), np.minimum(y.astype(int), h - 2)
    fx, fy = (x - i)[..., None], (y - j)[..., None]
    return (art[j, i] * (1 - fx) + art[j, i + 1] * fx) * (1 - fy) + (art[j + 1, i] * (1 - fx) + art[j + 1, i + 1] * fx) * fy
