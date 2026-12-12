"""CLOUD / TEST-ONLY stand-in for EGenLoader's flat files (ruling E11).

Writes the 33 TPC-E tables as pipe-delimited flat files with made-up values, shaped like the
specification's tables and keeping their foreign keys, so the bundle can be built and tested
without EGen. Nothing here comes from EGen or its input files, and the numbers it produces are
never reported as a result. Real runs use EGenLoader output on Grimwood (ruling E2).
"""
from __future__ import annotations

import datetime as dt
import random
from pathlib import Path

from tpce_schema import TABLES, flat_cols

START = dt.datetime(2005, 1, 3, 9, 0, 0)       # first trading day of the stand-in (a Monday)
TRADES_PER_CUSTOMER_DAY = 57.6                  # 17,280 trades per customer over 300 days (spec scaling)


def camel(table):
    return "".join(p.capitalize() for p in table.split("_"))


def business_days(start, n):
    d, out = start, []
    while len(out) < n:
        if d.weekday() < 5:
            out.append(d)
        d += dt.timedelta(days=1)
    return out


def fmt(v):
    if v is None:
        return ""
    if isinstance(v, bool):
        return "1" if v else "0"
    if isinstance(v, dt.datetime):
        return v.strftime("%Y-%m-%d %H:%M:%S.") + f"{v.microsecond // 1000:03d}"
    if isinstance(v, dt.date):
        return v.isoformat()
    if isinstance(v, float):
        return f"{v:.2f}"
    return str(v)


def generate(out: Path, customers: int = 200, days: int = 2, seed: int = 11) -> dict:
    r = random.Random(seed)
    out.mkdir(parents=True, exist_ok=True)
    T = {t: [] for t in TABLES}
    T["status_type"] = [("CMPT", "Completed"), ("ACTV", "Active"), ("SBMT", "Submitted"), ("PNDG", "Pending"),
                        ("CNCL", "Canceled")]
    T["trade_type"] = [("TLB", "Limit-Buy", False, False), ("TLS", "Limit-Sell", True, False),
                       ("TMB", "Market-Buy", False, True), ("TMS", "Market-Sell", True, True),
                       ("TSL", "Stop-Loss", True, False)]
    T["sector"] = [(f"S{i}", f"Sector {i}") for i in range(10)]
    T["industry"] = [(f"I{i:01d}" if i < 10 else f"{chr(65 + i - 10)}{i % 10}", f"Industry {i}", f"S{i % 10}")
                     for i in range(30)]
    T["zip_code"] = [(f"{10000 + i}", f"Town {i}", f"Division {i % 7}") for i in range(60)]
    T["taxrate"] = [(f"X{i:02d}", f"Tax {i}", round(r.uniform(0, 0.1), 5)) for i in range(20)]
    T["exchange"] = []
    ad = [0]

    def address():
        ad[0] += 1
        T["address"].append((ad[0], f"{r.randint(1, 999)} Main St", None if r.random() < 0.7 else "Suite 2",
                             r.choice(T["zip_code"])[0], "USA"))
        return ad[0]
    for i, ex in enumerate(["NYSE", "NASDAQ", "AMEX", "PCX"]):
        T["exchange"].append((ex, f"{ex} exchange", 0, 930, 1600, f"Exchange {i}", address()))
    T["charge"] = [(tt[0], tier, round(r.uniform(1, 10), 2)) for tt in T["trade_type"] for tier in (1, 2, 3)]
    T["commission_rate"] = [(tier, tt[0], ex[0], lo, lo + 99 if lo < 800 else 999999, round(r.uniform(0.1, 0.5), 2))
                            for tier in (1, 2, 3) for tt in T["trade_type"] for ex in T["exchange"]
                            for lo in (0, 100, 900)]
    ncomp = max(50, customers // 2)
    for c in range(1, ncomp + 1):
        ind = r.choice(T["industry"])
        T["company"].append((4300000000 + c, "ACTV", f"Company {c} Inc", ind[0], r.choice(["AAA", "BB", "C", "NR"]),
                             f"CEO {c}", address(), f"Makes thing {c}", dt.date(1950 + c % 50, 1 + c % 12, 1 + c % 28)))
    comps = [c[0] for c in T["company"]]
    for co in comps:
        for other in r.sample(comps, 3):
            if other != co:
                T["company_competitor"].append((co, other, r.choice(T["industry"])[0]))
        for q in range(20):
            y, qt = 2000 + q // 4, q % 4 + 1
            rev = round(r.uniform(1e6, 1e9), 2)
            T["financial"].append((co, y, qt, dt.date(y, 3 * qt - 2, 1), rev, round(rev * 0.1, 2),
                                   round(r.uniform(0, 5), 2), round(r.uniform(0, 5), 2), round(r.uniform(0, 1), 2),
                                   round(rev * 0.2, 2), round(rev * 3, 2), round(rev, 2), r.randint(10**6, 10**9),
                                   r.randint(10**6, 10**9)))
    sym = 0
    for co in comps:
        for _ in range(r.choice((1, 1, 2))):
            sym += 1
            s = f"SYM{sym:04d}"
            T["security"].append((s, "COMMON", "ACTV", f"{s} common of {co}", r.choice(T["exchange"])[0], co,
                                  r.randint(10**6, 10**10), dt.date(1990, 1, 1), dt.date(1991, 1, 1),
                                  round(r.uniform(5, 50), 2), 99.0, dt.date(2004, 6, 1), 1.0, dt.date(2004, 2, 1),
                                  round(r.uniform(0, 3), 2), round(r.uniform(0, 9), 2)))
    syms = [s[0] for s in T["security"]]
    dm_days = business_days(START.date() - dt.timedelta(days=90), 60)
    price = {}
    for s in syms:
        p = r.uniform(10, 90)
        for d in dm_days:
            p = max(1.0, p * r.uniform(0.97, 1.03))
            T["daily_market"].append((d, s, round(p, 2), round(p * 1.02, 2), round(p * 0.98, 2), r.randint(1000, 10**7)))
        price[s] = round(p, 2)
    ni = 0
    for co in comps:
        for _ in range(2):
            ni += 1
            T["news_item"].append((ni, f"Headline {ni}", f"Summary of item {ni}", "x" * 10,
                                   START - dt.timedelta(days=r.randint(1, 300)), f"Source {ni % 5}",
                                   None if ni % 3 == 0 else f"Author {ni % 9}"))
            T["news_xref"].append((ni, co))
    nbrok = max(2, customers // 100)
    T["broker"] = [(4300000000 + b, "ACTV", f"Broker {b}", 0, 0.0) for b in range(1, nbrok + 1)]
    accounts = {}
    ca = 43000000000
    for c in range(1, customers + 1):
        cid = 4300000000 + c
        T["customer"].append((cid, f"{c:03d}-TX-{c:05d}", "ACTV", f"Last{c % 50}", f"First{c}",
                              None if c % 4 == 0 else "M", r.choice(("M", "F")), 1 + c % 3,
                              dt.date(1940 + c % 50, 1 + c % 12, 1 + c % 28), address(), "1", "212", f"555{c:04d}",
                              None, None, None, None, None, None, None, None, None, f"c{c}@example.com", None))
        T["customer_taxrate"].append((r.choice(T["taxrate"])[0], cid))
        accounts[cid] = []
        for _ in range(r.randint(1, 8)):
            ca += 1
            accounts[cid].append(ca)
            T["customer_account"].append((ca, r.choice(T["broker"])[0], cid, f"Account {ca}", r.randint(0, 2),
                                          round(r.uniform(-1000, 100000), 2)))
            for _ in range(r.randint(1, 3)):
                T["account_permission"].append((ca, "0000", f"TAX{ca % 99999:05d}", f"Last{ca % 50}", f"First{ca % 70}"))
        T["watch_list"].append((cid, cid))
        for s in r.sample(syms, min(len(syms), 10)):
            T["watch_item"].append((cid, s))
    all_acc = [a for v in accounts.values() for a in v]
    ntr = int(customers * days * TRADES_PER_CUSTOMER_DAY)
    span = days * 8 * 3600
    tdays = business_days(START.date(), days)
    hs = {}
    tid = 200000000000000
    times = sorted(r.randrange(span * 1000) for _ in range(ntr))
    for i, ms in enumerate(times):
        tid += 1
        day = tdays[(ms // 1000) // (8 * 3600)]
        when = dt.datetime.combine(day, dt.time(9)) + dt.timedelta(milliseconds=ms % (8 * 3600 * 1000))
        tt = r.choice(T["trade_type"])
        s, acc, qty = r.choice(syms), r.choice(all_acc), r.choice((100, 200, 400, 800))
        done = i < ntr - max(1, ntr // 100)
        st = "CMPT" if done else r.choice(("SBMT", "PNDG"))
        cash = r.random() < 0.8
        px = round(price[s] * r.uniform(0.95, 1.05), 2)
        T["trade"].append((tid, when, st, tt[0], cash, s, qty, px, acc, f"Exec {acc % 97}", px if done else None,
                           round(r.uniform(1, 10), 2), round(r.uniform(1, 20), 2), round(r.uniform(0, 5), 2),
                           r.random() < 0.5))
        T["trade_history"].append((tid, when, "SBMT"))
        if done:
            T["trade_history"].append((tid, when + dt.timedelta(seconds=r.randint(1, 30)), "CMPT"))
            T["settlement"].append((tid, "Cash Account" if cash else "Margin", (when + dt.timedelta(days=3)).date(),
                                    round(px * qty, 2)))
            if cash:
                T["cash_transaction"].append((tid, when, round(px * qty, 2), f"{tt[1]} {qty} shares of {s}"))
            sign = -1 if tt[2] else 1
            before = hs.get((acc, s), 0)
            T["holding_history"].append((tid, tid, before, before + sign * qty))
            hs[(acc, s)] = before + sign * qty
            if not tt[2]:
                T["holding"].append((tid, acc, s, when, px, qty))
    T["holding_summary"] = [(a, s, q) for (a, s), q in sorted(hs.items()) if q != 0]
    for s in syms:
        T["last_trade"].append((s, START + dt.timedelta(days=days), price[s], round(price[s] * 0.99, 2),
                                r.randint(1000, 10**6)))
    counts = {}
    for t, rows in T.items():
        with (out / f"{camel(t)}.txt").open("w", encoding="utf-8", newline="\n") as fh:
            for row in rows:
                assert len(row) == len(flat_cols(t)), (t, len(row), len(flat_cols(t)))
                fh.write("|".join(fmt(v) for v in row) + "\n")
        counts[t] = len(rows)
    return counts
