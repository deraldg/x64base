#!/usr/bin/env python3
"""Every guess the creamery rests on, as a page for someone who knows the work and can correct it. The numbers come from the facts files.

    python -I ltc_guesses.py             write ../GUESSES.md
    python -I ltc_guesses.py --check     say whether the page still matches the facts
"""
from __future__ import annotations

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import ltc_company as co  # noqa: E402
import ltc_people as people  # noqa: E402

PAGE = HERE.parent / "GUESSES.md"


def price(part):
    return co.BOUGHT[part][6] / co.BOUGHT[part][7]


def guesses():
    """{subject: [(what, what we said)]}"""
    y, kinds, usual = co.YOGURT, {}, {m: [goods.get(m, 0) for _day, goods in co.STANDING.values()] for m in co.MAKES}
    stores = {name: usual_week for name, usual_week in co.STANDING.items() if y in usual_week[1]}
    for name, (_day, goods) in stores.items():
        kinds.setdefault(co.TRADE_BUYERS[name][0], []).append(goods[y])
    week = sum(p[3] for p in co.PICKUPS)
    days, asked, (least, most) = co.TAKES_BACK[y]
    hours = {m: "; ".join(f"{(n := round(hour * co.VATS[m], 2)):g} hour{'s' * (n != 1)} to {text[0].lower() + text[1:]}" for _erg, text, hour in co.MADE[m][5]) for m in co.MAKES}
    name = {co.YOGURT: "plain", co.HONEY_TUB: "honey", co.BERRY_CUP: "berry cup", co.STRAINED: "strained", co.CHEESE: "aged cheese"}
    milk = {m: co.MADE[m][4][0][1] for m in co.MAKES}
    pay = [rate for (_day, kind, rate, *_), in people.PAY.values() if kind == "HOUR"]
    season = co.STANDING_SEASON
    return {
        "Milk": [
            ("How much milk comes", f"{week:,} pounds a week from {len({p[1] for p in co.PICKUPS})} farms, on Monday, Wednesday and Friday, all year the same"),
            ("How long raw milk may wait in the tank", f"{co.KEEPS[co.MILK]} days"),
            ("Milk in one", f"{milk[y]} pounds in a 32-ounce tub, {milk[co.HONEY_TUB]} with honey, {milk[co.BERRY_CUP]} in a 6-ounce berry cup"),
            ("Whey", f"{co.ALSO_MAKES[co.STRAINED][co.WHEY]:g} pounds for each strained tub and {co.ALSO_MAKES[co.CHEESE][co.WHEY]:g} for each wheel of cheese. A farm fetches it for its pigs every Friday and pays ${100 * co.PRICES[co.WHEY]:.0f} for a hundred pounds"),
            ("Price", "Every farm gets the same, and it does not change in the year"),
        ],
        "Making it": [
            ("What one vat makes", "; ".join(f"{co.VATS[m]:,} {name[m]}" for m in co.MAKES) + ". The berry cups are half a vat, the cheese is wheels of 2 pounds"),
            *((f"Work on one vat, {name[m]}", hours[m]) for m in co.MAKES),
            ("Honey in a tub, berries in a cup", f"{co.MADE[co.HONEY_TUB][4][2][1] * 16:g} ounces of honey; {co.MADE[co.BERRY_CUP][4][2][1] * 16:g} ounce of frozen blueberries"),
            ("What the next vat becomes", f"The yogurt that would run out first, against what the stores want in a usual week. When even that one has {co.LEFTOVER[co.CHEESE]:g} usual week here or on its way, cheese"),
            ("How long the cheese ages", f"{co.AGES[co.CHEESE]} days, in wax, turned by hand. It may leave us for {co.KEEPS[co.CHEESE] - co.AGES[co.CHEESE]} days after that. No weight lost on the shelf"),
            ("Cheese culture and rennet, wax and wrap", f"${price(co.RENNET):.0f} for a vat, ${price(co.WRAP):.2f} for a wheel"),
            ("Culture", f"One pouch for a vat, ${price(co.CULTURE):.0f}, good for {co.KEEPS[co.CULTURE]} days"),
            ("Tub and lid, printed", f"${price(co.TUB) + price(co.LID):.2f} together, and ${price(co.CUP) + price(co.CUP_LID):.2f} for the small cup. The plain ones have a published price; the printing is the guess"),
            ("People", f"{len(people.PEOPLE)}, office and drivers included. Hourly pay from ${min(pay):.2f} to ${max(pay):.2f}, set near published wages"),
        ],
        "What is wasted": [
            ("Lost in filling", f"{co.LOSES[y][0]} to {co.LOSES[y][1]}% of a vat"),
            ("Batches that fail the lab's test", f"About {co.TESTED[y][1]:g} in 100. The whole batch is thrown out"),
            ("Wait for the lab", f"{co.TESTED[y][0]} workdays, and nothing leaves before the answer"),
            ("How old a tub may be when it leaves us", f"{co.KEEPS[y]} days"),
            ("Tubs that expire in a store", f"{days} days after one delivery in {100 / asked:g}, the store wants its money back for {least} to {most}% of the tubs"),
            ("Who pays for those", "We do, in full, off a bill the store has not paid yet. We do not fetch the tubs"),
        ],
        "Selling it": [
            ("Customers", f"{len(stores)}: " + ", ".join(f"{len(v)} {k}{'s' if len(v) > 1 else ''}" for k, v in kinds.items()) + ". No distributor. And one farm that takes the whey"),
            ("A usual week, all stores together", "; ".join(f"{sum(v):,} {name[m]}" for m, v in usual.items())),
            ("Plain tubs a week, by kind of store", "; ".join(f"{min(v)} to {max(v)} for a {k}" if min(v) != max(v) else f"{v[0]} for a {k}" for k, v in kinds.items())),
            ("Honey yogurt on the store's shelf", f"${co.PRICES[co.HONEY_TUB]:.2f} for 32 ounces, ${co.PRICES[co.HONEY_TUB] - co.PRICES[y]:.2f} more than plain"),
            ("The new cheese", f"{sum(co.CHEESE in goods for _day, goods in co.STANDING.values())} stores want it from the middle of April, when the first wheels are old enough"),
            ("Season", f"Stores order most in January and least in July and August, about {100 * (1 - min(season) / max(season)):.0f}% less"),
            ("Delivery", f"Our own truck and {sum('Driver' == p[1] for p in people.PEOPLE.values())} drivers, one visit a week to each customer, as far as Portland and the coast"),
            ("When there isn't enough", "The store gets what there is, and the rest of its order is dropped"),
        ],
        "Money": [
            ("Rent, power, truck, insurance, cleaning", f"${co.OVERHEAD:,} a year, all together"),
            ("Equipment", f"${sum(e[2] for e in co.EQUIPMENT):,}: " + "; ".join(f"{e[0][0].lower() + e[0][1:]} ${e[2]:,}" for e in co.EQUIPMENT) + f". It lasts {co.EQUIPMENT_YEARS} years"),
            ("Bank loan", f"${co.LOAN:,.0f} at {co.LOAN_PERCENT}%, paid off in {co.LOAN_MONTHS // 12} years"),
            ("Health insurance", f"${people.RULES['HEALTH'][3]:.0f} a month for each person"),
            ("Injury insurance", f"{people.RULES['COMP-F'][3]:g}% of pay in the plant and on the truck, {people.RULES['COMP-O'][3]:g}% in the office"),
        ],
    }


def page():
    out = ["# What we guessed", "", "Made by `scripts/ltc_guesses.py` from the facts files. Do not edit: change the fact and run it again.", "",
           "Long Tom Creamery is made up. This page is for someone who has worked in a creamery: **which of these numbers would make you laugh, and what would be nearer?** A rough answer is worth more than ours.",
           "The biggest sums with nothing behind them but a guess are rent and power, and the tubs that are wasted."]
    for subject, rows in guesses().items():
        out += ["", f"## {subject}", "", "| What | What we said | Nearer the truth |", "|---|---|---|", *(f"| {what} | {said} | |" for what, said in rows)]
    out += ["", "## Not guesses, but worth a look", "", "These rest on a published figure. The source of each is in `scripts/ltc_company.py`.", "",
            "| What | What we said | Nearer the truth |", "|---|---|---|",
            f"| Organic milk, delivered to us | ${100 * price(co.MILK):.2f} for a hundred pounds. Published for the whole country, not for Oregon | |",
            f"| A tub on the store's shelf | ${co.PRICES[co.YOGURT]:.2f} plain, ${co.PRICES[co.STRAINED]:.2f} strained, ${co.PRICES[co.BERRY_CUP]:.2f} for the berry cup | |",
            f"| A 2-pound wheel of cheese on the store's shelf | ${co.PRICES[co.CHEESE]:.2f}, between a mild organic cheddar and a much older one from the Oregon coast | |",
            f"| Milk in a pound of cheese | {co.MADE[co.CHEESE][4][0][1] / 2:g} pounds. The federal formula for cheddar, for ordinary milk | |",
            f"| Milk in a pound of strained yogurt | {co.MADE[co.STRAINED][4][0][1] / 2:g} pounds, from a plant in New York | |",
            f"| Honey and berries | ${price(co.HONEY):.2f} and ${price(co.BERRIES):.2f} a pound | |",
            f"| What the store keeps | {co.TRADE_DISCOUNT['YOGURT']}%, so we get ${co.PRICES[co.YOGURT] * (100 - co.TRADE_DISCOUNT['YOGURT']) / 100:.2f} for a plain tub | |",
            "", "## Questions we could not answer", "",
            "- Do the farms' cows give more milk in spring, and what does the creamery do with it?",
            "- Is milk tested before it leaves the farm truck, and what happens to a load that fails?",
            "- When yogurt is close to its date, is it sold cheaper, given away or thrown out?",
            "- Who calls the stores when a batch has to come back, and how long does it take to reach them all?",
            "", "Page and guesses: Claude (Anthropic).", ""]
    return "\n".join(out)


def main() -> int:
    text = page()
    if "--check" in sys.argv[1:]:
        ok = PAGE.is_file() and PAGE.read_text(encoding="ascii") == text
        print("GUESSES.md matches the facts" if ok else "GUESSES.md is out of date: run ltc_guesses.py")
        return 0 if ok else 1
    PAGE.write_text(text, encoding="ascii", newline="\n")
    print(f"wrote {PAGE.name}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
