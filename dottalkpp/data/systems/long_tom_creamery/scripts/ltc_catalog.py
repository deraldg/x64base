#!/usr/bin/env python3
"""Build the catalog for stores: catalog/catalog.yaml (words and pages) + ltc_company.py (facts) -> catalog/index.html.

    python -I ltc_catalog.py                    write catalog/index.html
    python -I ltc_catalog.py --check            say if it, or a picture, is out of date
    python -I ltc_catalog.py --single FILE      also write one HTML file with the pictures and fonts inside it
    python -I ltc_catalog.py --pdf FILE         also print a PDF with Chromium

The PDF is not committed: Chromium stamps the time into it. The kit's catalog.py says how Chromium is found.
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from company_kit import Problem  # noqa: E402
from company_kit.catalog import Catalog, esc, money  # noqa: E402
import ltc_company as co  # noqa: E402
from ltc_pictures import CATALOG, PICTURES  # noqa: E402

DAYS = "Monday Tuesday Wednesday Thursday Friday".split()
# The river of the labels crosses every page at the same height at both edges, so it runs on from page to page
RIVER = ('<svg class="river" viewBox="0 0 850 60" preserveAspectRatio="none" aria-hidden="true"><path class="water" d="M0 24 C140 2 285 2 425 24 S710 46 850 24 V60 H0 Z"/>'
         '<path class="line" d="M0 17 C140 -5 285 -5 425 17 S710 39 850 17"/></svg>')


def cents(x):
    return f"${x:,.2f}"


def to_us(m):
    """What a store pays for one, as the generator rounds it."""
    return round(co.PRICES[m] * (1 - co.TRADE_DISCOUNT[co.MADE[m][1]] / 100) + 1e-9, 2)


def name_of(m):
    return co.MADE[m][2]


def short(m, book):
    return next(p["title"] for p in book["pages"] if p.get("part") == m)


def size_of(m):
    return name_of(m).rsplit(", ", 1)[1]


def in_one(m, part):
    amount = next((q for x, q, _s in co.MADE[m][4] if x == part), None)
    if amount is None:
        raise Problem(f"{m}: {part} is not in its recipe")
    return amount


def keeps(m):
    return "a year" if co.KEEPS[m] == 365 else f"{co.KEEPS[m]} days"


# -- pages ------------------------------------------------------------------------------------------------------------
def cover(p, book):
    return (f'{BOOK.picture(p["picture"], "Three tubs of yogurt, a cup and a wheel of cheese, with one white river running around all of them")}<header><p class="name">{esc(co.COMPANY)}</p>'
            f'<h1>{esc(p["title"])}</h1></header><footer><p>{esc(p["line"])}</p><p class="num">{esc(book["edition"])}</p></footer>')


def shelf(p, book):
    rows = []
    for m in co.MAKES:
        q = next(x for x in book["pages"] if x.get("part") == m)
        rows.append(f'<tr class="{q["picture"]}"><td class="pic">{BOOK.picture(q["picture"], q["title"])}</td><td><h2>{esc(q["title"])}</h2><p>{esc(size_of(m))}. {esc(q["lead"])}</p></td>'
                    f'<td class="price">{cents(to_us(m))}</td><td class="price soft">{cents(co.PRICES[m])}</td><td class="price soft">{cents(co.PRICES[m] - to_us(m))}</td></tr>')
    return (f'<h1>{esc(p["title"])}</h1><p class="intro">{esc(p["text"])}</p><table><tr><th></th><th></th><th class="price">You pay</th><th class="price">On your shelf</th><th class="price">You keep</th></tr>'
            f'{"".join(rows)}</table>')


def product(p, _book):
    m = p["part"]
    fill = {"milk": f"{in_one(m, co.MILK):g}", "honey": f"{in_one(co.HONEY_TUB, co.HONEY) * 16:g}", "berries": f"{in_one(co.BERRY_CUP, co.BERRIES) * 16:g}"}
    inside = [words.format(**fill) for part, words in p["has"].items() if in_one(m, part)]
    wait = f"at least {co.AGES[m]} days" if m in co.AGES else f"{co.TESTED[m][0]} working days, for the lab"
    facts = [("Size", size_of(m)), ("A case", f"{co.STANDING_PACK}"), ("From one vat", f"{co.VATS[m]:,}"), ("Waits before it is sold", wait), ("Leaves us within", f"{keeps(m)} of the vat")]
    return (f'<div class="hero {p["picture"]}">{BOOK.picture(p["picture"], p["title"])}{RIVER}</div>'
            f'<div class="top"><div><h1>{esc(p["title"])}</h1><p class="lead">{esc(p["lead"])}</p></div>'
            f'<div class="price">{cents(to_us(m))}<small>to you. {cents(co.PRICES[m])} on your shelf</small></div></div>'
            f'<div class="cols"><div><p>{esc(p["text"])}</p><p class="use">{esc(p["use"])}</p></div>'
            f'<div><h3>In it</h3><ul>{"".join(f"<li>{esc(x)}</li>" for x in inside)}</ul><dl>{"".join(f"<dt>{esc(a)}</dt><dd>{esc(b)}</dd>" for a, b in facts)}</dl></div></div>'
            f'<p class="item-no">Item {esc(m)}</p>')


def truck_days():
    """{weekday: towns}, from the standing orders."""
    out = {}
    for who, (day, goods) in co.STANDING.items():
        if co.WHEY not in goods:
            out.setdefault(day, set()).add(co.TRADE_BUYERS[who][1])
    return sorted(out.items())


def week(p, _book):
    terms = sorted({int(x[4][2:]) for x in co.TRADE_BUYERS.values()})
    fill = dict(pack=co.STANDING_PACK, ahead=co.STANDING_AHEAD, terms_low=terms[0], terms_high=terms[-1], whey=cents(co.PRICES[co.WHEY] * 100))
    steps = "".join(f"<li><h3>{esc(a)}</h3><p>{esc(b.format(**fill))}</p></li>" for a, b in p["steps"])
    days = "".join(f"<tr><td>{DAYS[d]}</td><td>{esc(', '.join(sorted(towns)))}</td></tr>" for d, towns in truck_days())
    return f'<h1>{esc(p["title"])}</h1><ol>{steps}</ol><div class="bank">{RIVER}<h2>{esc(p["truck"])}</h2><table>{days}</table><p>{esc(p["whey"].format(**fill))}</p></div>'


def number(p, _book):
    fill = dict(lab=co.TESTED[co.YOGURT][0], keeps=co.KEEPS[co.YOGURT], aged=co.AGES[co.CHEESE], milk_price=money(co.BOUGHT[co.MILK][6]))
    steps = "".join(f"<li><h3>{esc(a.format(**fill))}</h3><p>{esc(b.format(**fill))}</p></li>" for a, b in p["steps"])
    farms = "".join(f"<li><strong>{esc(co.SUPPLIERS[key][0])}</strong> {esc(co.SUPPLIERS[key][1])}</li>" for key in dict.fromkeys(farm for _d, farm, _w, _n in co.PICKUPS))
    return (f'<h1>{esc(p["title"])}</h1><p class="intro">{esc(p["text"])}</p><ol>{steps}</ol><div class="bank">{RIVER}<h2>{esc(p["farms"])}</h2><ul class="farms">{farms}</ul>'
            f'<p>{esc(p["farm_text"].format(**fill))}</p></div>')


def prices(p, book):
    rows = "".join(f'<tr><td class="item-no">{esc(m)}</td><td>{esc(name_of(m))}</td><td class="price">{cents(to_us(m))}</td><td class="price">{cents(to_us(m) * co.STANDING_PACK)}</td><td class="blank"></td><td class="blank"></td></tr>'
                   for m in co.MAKES)
    lines = "".join(f"<div><span>{x}</span></div>" for x in ("Store", "Town", "Who orders", "Truck day"))
    return (f'<h1>{esc(p["title"])}</h1><p class="intro">{esc(p["text"].format(pack=co.STANDING_PACK))}</p><table><tr><th>Item</th><th></th><th class="price">One</th><th class="price">A case</th><th class="blank">Cases, every week</th>'
            f'<th class="blank">Cases, this week</th></tr>{rows}</table><div class="lines">{lines}</div><p class="note">This is a teaching company. The sheet shows what a real one asks for, and there is nobody to send it to.</p>')


def back(p, book):
    credit = "".join(f"<li>{esc(c)}</li>" for c in book["credits"])
    return (f'<h1>{esc(p["title"])}</h1><h2>A teaching company</h2><p>Long Tom Creamery is made up. It was invented to teach how a business that sells food runs on a database, and nothing in this catalog can be bought. '
            'Its farms, its stores, its people and Clara Belle Hazelwood, who owns it, are made up too. It has nothing to do with any real creamery. The river is real.</p>'
            '<h2>The numbers</h2><p>Names, prices, recipes, truck days and waiting times come straight from the company\'s data, so the catalog and the order desk cannot disagree. Many of them are guesses. GUESSES.md, beside this catalog\'s folder, lists every one.</p>'
            '<h2>The pictures</h2><p>There are no photographs here. Each picture is a model drawn by a script, and so are the labels on it. A real label would also need a list of ingredients, nutrition facts and a certifier\'s name.</p>'
            f'<h2>Credits</h2><ul>{credit}</ul>'
            '<h2>Made with x64base</h2><p>Part of the x64base teaching materials, under GPL-3.0. To rebuild it, run scripts/ltc_pictures.py and then scripts/ltc_catalog.py. '
            'PSAP, the creamery\'s ERP service, is made up as well, and is not affiliated with or endorsed by SAP SE.</p>')


def placed(p):
    return [p["part"]] if "part" in p else [co.WHEY] if "whey" in p else []


PAGES = {"cover": cover, "shelf": shelf, "product": product, "week": week, "number": number, "prices": prices, "back": back}
BOOK = Catalog(CATALOG, co.COMPANY, PAGES, placed, co.PRICES, PICTURES, "scripts/ltc_catalog.py from catalog.yaml and ltc_company.py")


if __name__ == "__main__":
    sys.exit(BOOK.main(__doc__, "ltc_catalog.py"))
