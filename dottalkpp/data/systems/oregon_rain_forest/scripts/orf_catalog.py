#!/usr/bin/env python3
"""Build the sales catalog: catalog/catalog.yaml (words and pages) + orf_company.py (facts) -> catalog/index.html.

    python -I orf_catalog.py                    write catalog/index.html
    python -I orf_catalog.py --check            say if it, or a picture, is out of date
    python -I orf_catalog.py --single FILE      also write one HTML file with the pictures and fonts inside it
    python -I orf_catalog.py --pdf FILE         also print a PDF with Chromium

The PDF is not committed: Chromium stamps the time into it. Chromium is found the way the manual finds it:
$X64BASE_CHROMIUM, or the newest one in the puppeteer cache.
"""
from __future__ import annotations

import argparse
import base64
import html
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

import yaml

sys.path.insert(0, str(Path(__file__).resolve().parent))
import orf_company as co  # noqa: E402
import orf_pictures  # noqa: E402

CATALOG = Path(__file__).resolve().parents[1] / "catalog"
OUT = CATALOG / "index.html"
NUMBERS = "zero one two three four five six seven eight nine ten".split()
TOWN = {code: town for code, _name, town, _state in co.PLANTS}


class Problem(Exception):
    """The manifest and the company's data do not agree."""


def esc(s):
    return html.escape(str(s), quote=False)


def money(x):
    return f"${x:,.0f}" if x == int(x) else f"${x:,.2f}"


def name_of(m):
    return co.MADE[m][3] if m in co.MADE else co.BOUGHT[m][4]


def weight_of(m):
    return co.MADE[m][2] if m in co.MADE else co.BOUGHT[m][3]


def parts_of(m):
    """Quantities of the parts that go straight into something, and of what is in its water kit."""
    out = {}
    for part, q, _scrap in co.MADE[m][5]:
        out[part] = q
        if co.MADE.get(part, ("", ""))[1] == "KITS":
            out.update({p: n for p, n, _s in co.MADE[part][5]})
    return out


def line_of(boat):
    return next(line for line in co.LINES.values() if boat in line["builds"])


def picture(name, alt):
    if not (CATALOG / "images" / f"{name}.jpg").exists():
        raise Problem(f"no picture {name}.jpg")
    return f'<img src="images/{name}.jpg" alt="{html.escape(alt)}">'


def rows(pairs, last=""):
    return "".join(f'<tr{last if i == len(pairs) - 1 else ""}><td>{esc(a)}</td><td class="price">{esc(b)}</td></tr>'
                   for i, (a, b) in enumerate(pairs))


# -- pages ------------------------------------------------------------------------------------------------------------
def cover(p, book):
    return (f'{picture(p["picture"], "A drift boat on a still river below fir-covered hills")}<header><p class="name">{esc(co.COMPANY)}</p>'
            f'<h1>{esc(p["title"])}</h1></header><footer><p>{esc(p["line"])}</p><p class="num">{esc(book["edition"])}</p></footer>')


def boat_price(p):
    return min(co.PRICES[m] for m in p["builds"]) if "builds" in p else p["plan"]["price"]


def choose(p, book):
    cards = []
    for b in (x for x in book["pages"] if x["type"] == "boat"):
        more = "from " if len(b.get("builds", [])) > 1 else ""
        flag = f' {b["plan"]["ribbon"]}.' if "plan" in b else ""
        cards.append(f'<div class="card">{picture(b["picture"], b["title"])}<h2><span>{esc(b["title"])}</span>'
                     f'<span class="price">{more}{money(boat_price(b))}</span></h2><p>{esc(b["water"])}. {esc(b["power"])}.{esc(flag)}</p></div>')
    return f'<h1>{esc(p["title"])}</h1><p class="intro">{esc(p["text"])}</p><div class="rows">{"".join(cards)}</div>'


def included(p):
    """What is built in, with quantities from the BOM."""
    out = []
    for part, words in p["has"].items():
        counts = [parts_of(m).get(part) for m in p["builds"]]
        if None in counts:
            raise Problem(f"{p['title']}: {part} is not in its BOM")
        n = counts[0]
        many = part.startswith(("SF-", "RM-OAR")) and 1 < n <= 10
        out.append(f"{NUMBERS[int(n)].capitalize()} {words[0].lower() + words[1:]}" if many else words)
    return out


def boat(p, _book):
    planned = p.get("plan")
    facts = [("Water", p["water"]), ("Power", p["power"])]
    if planned:
        points, fits, goods = p["points"], p["fits"], []
        price = f'{money(planned["price"])}<small>{esc(planned["note"].split(". ")[0].rstrip("."))}</small>'
        facts.append(("Built in", planned["plant"]))
    else:
        builds, line = p["builds"], line_of(p["builds"][0])
        points, goods, fits = included(p), list(line["goods"]), list(line["options"])
        if len(builds) == 1:
            price = f'{money(co.PRICES[builds[0]])}<small>Item {esc(builds[0])}</small>'
        else:
            price = '<span class="two">' + "".join(
                f'<span>{money(co.PRICES[m])}<small>{esc(n)}, {esc(m)}</small></span>' for m, n in zip(builds, p["build_names"])) + "</span>"
        facts += [("Weight", f"about {weight_of(builds[0]):,.0f} lb, boat only"), ("Built in", TOWN[line["plant"]])]
    body = [f'<p>{esc(p["text"])}</p>', "<dl>" + "".join(f"<dt>{esc(a)}</dt><dd>{esc(b)}</dd>" for a, b in facts) + "</dl>"]
    if planned:
        body.append(f'<p style="margin-top:.13in"><em>{esc(planned["note"])}</em></p>')
    side = [f'<h3>Comes with</h3><ul>{"".join(f"<li>{esc(x)}</li>" for x in points)}</ul>']
    if goods:
        ready = [(name_of(g), money(co.PRICES[g])) for g in goods]
        low = boat_price(p) + sum(co.PRICES[g] for g in goods)
        label = "Boat, trailer and motor" if any(g in (co.LAKE_MOTOR, co.SKIFF_MOTOR) for g in goods) else "Boat and trailer"
        ready.append((label, ("from " if len(p["builds"]) > 1 else "") + money(low)))
        side.append(f'<h3>Ready to go</h3><table>{rows(ready, " class=total")}</table>')
    if fits and "compare" not in p:
        (side if planned else body).append(
            f'<h3 style="margin-top:.16in">Options that fit</h3><table>{rows([(name_of(m), money(co.PRICES[m])) for m in fits])}</table>')
    if "compare" in p:
        body.append(compare(p))
        side.append(f'<p style="margin-top:.14in">Options that fit: {esc(", ".join(name_of(m).lower() for m in fits))}. See the options page.</p>')
    ribbon = f'<p class="ribbon">{esc(planned["ribbon"])}</p>' if planned else ""
    return (f'<div class="hero">{picture(p["picture"], p["title"])}{ribbon}<p class="shown">{esc(p["shown"])}</p></div>'
            f'<div class="top"><div><h1>{esc(p["title"])}</h1><p class="lead">{esc(p["lead"])}</p></div><div class="price">{price}</div></div>'
            f'<div class="cols"><div>{"".join(body)}</div><div>{"".join(side)}</div></div>')


def compare(p):
    """How two builds of one boat differ: each cell names the part that makes it true."""
    out = [f'<tr><th></th>{"".join(f"<th>{esc(n)}</th>" for n in p["build_names"])}</tr>']
    for label, *cells in p["compare"]:
        tds = []
        for m, cell in zip(p["builds"], cells):
            (part, words), = cell.items()
            if part not in parts_of(m):
                raise Problem(f"{m}: {part} is not in its BOM")
            tds.append(f"<td>{esc(words.format(n=NUMBERS[int(parts_of(m)[part])].capitalize()))}</td>")
        out.append(f"<tr><td>{esc(label)}</td>{''.join(tds)}</tr>")
    return f'<table style="margin-top:.13in">{"".join(out)}</table>'


def items(p, _book):
    out = []
    for i, (m, it) in enumerate(p["items"].items()):
        out.append(f'<div class="item{" big" if i < 2 else ""}">{picture(it["picture"], name_of(m))}<h3><span>{esc(name_of(m))}</span>'
                   f'<span class="price">{money(co.PRICES[m])}</span></h3><p>{esc(it["text"])}</p>'
                   f'<p class="item-no">{esc(m)}, {weight_of(m):g} lb</p></div>')
    return f'<h1>{esc(p["title"])}</h1><p class="intro">{esc(p["text"])}</p><div class="grid">{"".join(out)}</div>'


def shop_steps(m):
    """The Ergs one boat passes through, hull first: (Erg, work, hours)."""
    plant = co.MADE_AT[m][0]
    hull = line_of(m)["hull"]
    return [(co.erg_name(code, plant), text, hours) for x in (hull, m) for code, text, hours in co.MADE[x][6]]


def order(p, _book):
    fill = dict(deposit=co.DEPOSIT_PERCENT, deposit_example=money(co.PRICES[p["boat"]] * co.DEPOSIT_PERCENT / 100), shipping=f"${co.SHIPPING:.2f}")
    steps = "".join(f"<li><h3>{esc(a)}</h3><p>{esc(b.format(**fill))}</p></li>" for a, b in p["steps"])
    ergs = shop_steps(p["boat"])
    work = "".join(f'<tr><td>{esc(e)}</td><td>{esc(t)}</td><td class="price">{h:g}</td></tr>' for e, t, h in ergs)
    offices = [co.OFFICES[c] for c in (co.BEND, co.MEDFORD_COUNTER, co.PORTLAND_COUNTER, co.SHOWS)]
    return (f'<h1>{esc(p["title"])}</h1><ol>{steps}</ol>'
            f'<h2>One {esc(name_of(p["boat"]).split(",")[0])}, from plate to water</h2><table class="ergs"><tr><th>Erg</th><th>Work</th>'
            f'<th class="price">Hours</th></tr>{work}<tr><td></td><td>Hull and boat, without the seats</td><td class="price">{sum(h for *_x, h in ergs):g}</td></tr></table>'
            f'<div class="split"><div><h2>Where</h2><p>{esc(". ".join(offices))}.</p></div>'
            f'<div><h2>Gear by parcel</h2><p>{esc(p["gear"].format(**fill))}</p></div><div><h2>For the trade</h2><p>{esc(p["trade"])}</p></div></div>')


def prices(p, book):
    groups = [("Boats", [(m, name_of(m), money(co.PRICES[m])) for m in co.BOATS]
               + [("", f'{b["title"]}, {b["plan"]["ribbon"].lower()}', money(b["plan"]["price"])) for b in book["pages"] if "plan" in b])]
    groups += [(q["title"], [(m, name_of(m), money(co.PRICES[m])) for m in q["items"]]) for q in book["pages"] if q["type"] == "items"]
    body = "".join(f'<h2>{esc(title)}</h2><table>' + "".join(
        f'<tr><td class="item-no">{esc(m)}</td><td>{esc(n)}</td><td class="price">{x}</td></tr>' for m, n, x in lines) + "</table>" for title, lines in groups)
    return f'<h1>{esc(p["title"])}</h1><p class="intro">{esc(p["text"])}</p>{body}'


def back(p, book):
    credit = "".join(f"<li>{esc(c)}</li>" for c in book["credits"])
    return (f'<h1>{esc(p["title"])}</h1>'
            '<h2>A teaching company</h2><p>Oregon Rain Forest LLC is fictional. It was made to teach how a business runs on a database, and nothing '
            'in this catalog can be bought. The people and companies it deals with are made up too.</p>'
            '<h2>The numbers</h2><p>Names, parts, weights and prices come straight from the company\'s data, so the catalog and the order desk '
            'cannot disagree. Every weight, hour and price there is an estimate. The jet sled and the two wooden boats are planned: their prices are from the company plan.</p>'
            '<h2>The pictures</h2><p>There are no photographs here. Each picture is a model drawn by a script. Only the lengths come from the '
            'products. The other sizes are the artist\'s estimate and are not plans to build from.</p>'
            f'<h2>Credits</h2><ul>{credit}<li>Lettering: National Park and Source Serif 4, both under the SIL Open Font License.</li></ul>'
            '<h2>Made with x64base</h2><p>Part of the x64base teaching materials, under GPL-3.0. To rebuild it, run scripts/orf_pictures.py and then scripts/orf_catalog.py.</p>')


PAGES = {"cover": cover, "choose": choose, "boat": boat, "items": items, "order": order, "prices": prices, "back": back}


def build():
    book = yaml.safe_load((CATALOG / "catalog.yaml").read_text(encoding="utf-8"))
    placed = {m for p in book["pages"] for m in [*p.get("builds", []), *p.get("items", {})]}
    if set(co.PRICES) != placed:
        raise Problem("priced in the data but not in the catalog, or the other way round: " + ", ".join(sorted(set(co.PRICES) ^ placed)))
    out = []
    for n, p in enumerate(book["pages"], 1):
        foot = "" if p["type"] == "cover" else f'<div class="foot"><span>{esc(co.COMPANY)}, a fictional company</span><span>{n}</span></div>'
        kind = p["type"] + (" planned" if "plan" in p else "")
        out.append(f'<section class="page {kind}" id="p{n}">{PAGES[p["type"]](p, book)}{foot}</section>')
    return ('<!DOCTYPE html>\n<!-- Generated by scripts/orf_catalog.py from catalog.yaml and orf_company.py. Do not edit. Status: review-needed. -->\n'
            f'<html lang="en">\n<head>\n<meta charset="utf-8">\n<meta name="viewport" content="width=880">\n<title>{esc(co.COMPANY)} catalog {esc(book["edition"])}</title>\n'
            '<link rel="stylesheet" href="catalog.css">\n</head>\n<body>\n' + "\n".join(out) + "\n</body>\n</html>\n")


def single(page):
    """The same page with the style, fonts and pictures inside it."""
    def data(path, kind):
        return f"data:{kind};base64," + base64.b64encode((CATALOG / path).read_bytes()).decode()
    css = re.sub(r'url\("(fonts/[^"]+)"\)', lambda m: f'url("{data(m[1], "font/woff2")}")', (CATALOG / "catalog.css").read_text(encoding="utf-8"))
    page = page.replace('<link rel="stylesheet" href="catalog.css">', f"<style>\n{css}</style>")
    return re.sub(r'src="(images/[^"]+)"', lambda m: f'src="{data(m[1], "image/jpeg")}"', page)


def find_chromium():
    if os.environ.get("X64BASE_CHROMIUM"):
        return os.environ["X64BASE_CHROMIUM"]
    cache = Path.home() / ".cache" / "puppeteer"
    found = [p for kind in ("chromium", "chrome") for p in cache.glob(f"{kind}/*/chrome-*/chrome*") if p.name in ("chrome", "chrome.exe")]
    if not found:
        raise Problem('Chromium was not found. Install it with: npx @puppeteer/browsers install chromium@latest --path "$HOME/.cache/puppeteer", or set X64BASE_CHROMIUM')
    return str(max(found, key=lambda p: p.stat().st_mtime))


def print_pdf(target):
    target = Path(target).resolve()
    target.parent.mkdir(parents=True, exist_ok=True)
    target.unlink(missing_ok=True)
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as profile:
        args = [find_chromium(), "--headless", "--disable-gpu", f"--user-data-dir={profile}", "--no-pdf-header-footer", f"--print-to-pdf={target}", OUT.as_uri()]
        if hasattr(os, "geteuid") and os.geteuid() == 0:
            args.insert(1, "--no-sandbox")
        subprocess.run(args, check=True, timeout=180, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    if not target.exists():
        raise Problem(f"Chromium did not write {target}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--single", metavar="FILE")
    ap.add_argument("--pdf", metavar="FILE")
    a = ap.parse_args()
    try:
        page = build()
        if a.check:
            wrong = orf_pictures.check()
            if not OUT.exists() or OUT.read_text(encoding="utf-8") != page:
                wrong.append("catalog/index.html is out of date: run orf_catalog.py")
            print("\n".join(wrong) or "sales catalog: up to date")
            return 1 if wrong else 0
        OUT.write_text(page, encoding="utf-8", newline="\n")
        print("wrote", OUT)
        if a.single:
            Path(a.single).write_text(single(page), encoding="utf-8", newline="\n")
            print("wrote", a.single)
        if a.pdf:
            print_pdf(a.pdf)
            print("wrote", a.pdf)
    except Problem as e:
        print("STOP:", e)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
