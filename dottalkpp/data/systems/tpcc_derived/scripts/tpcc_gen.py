#!/usr/bin/env python3
"""TPC-C-derived initial population for x64base (own generator, public TPC-C spec rules).

The 9 tables and their row counts follow TPC-C specification clause 4.3.3.1 (population rules):
per warehouse 100,000 stock rows and 10 districts; per district 3,000 customers, 3,000 history rows,
3,000 orders (o_id 2101..3000 undelivered, in new_order) and about 30,000 order lines; 100,000 items
in all. Random strings, NURand last names and the "ORIGINAL" marker follow the same clause.

Two choices differ from a TPC-run on purpose, so the data is reproducible byte for byte:
  * one seeded generator (Python random.Random), so the same --seed gives the same feeds and the
    contract records each feed's sha256;
  * every date-time is a fixed load time (LOAD_TS), not the wall clock.

Results from this bundle are "TPC-C-derived" and are NOT TPC-C results (those need an audited run
under the TPC EULA). The metric is "new orders per minute (TPC-C-derived)", never tpmC.
"""
from __future__ import annotations

import random

LOAD_TS = "2026-01-01 00:00:00"
SYLLABLES = ["BAR", "OUGHT", "ABLE", "PRI", "PRES", "ESE", "ANTI", "CALLY", "ATION", "EING"]
ALNUM = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789"

# (column, type): I integer, N<p>.<s> decimal, C<n> text, T date-time text (C19); "?" = nullable.
TABLES = {
    "warehouse": ["w_id I", "w_name C10", "w_street_1 C20", "w_street_2 C20", "w_city C20", "w_state C2",
                  "w_zip C9", "w_tax N4.4", "w_ytd N12.2"],
    "district": ["d_id I", "d_w_id I", "d_name C10", "d_street_1 C20", "d_street_2 C20", "d_city C20",
                 "d_state C2", "d_zip C9", "d_tax N4.4", "d_ytd N12.2", "d_next_o_id I"],
    "customer": ["c_id I", "c_d_id I", "c_w_id I", "c_first C16", "c_middle C2", "c_last C16",
                 "c_street_1 C20", "c_street_2 C20", "c_city C20", "c_state C2", "c_zip C9", "c_phone C16",
                 "c_since T", "c_credit C2", "c_credit_lim N12.2", "c_discount N4.4", "c_balance N12.2",
                 "c_ytd_payment N12.2", "c_payment_cnt I", "c_delivery_cnt I", "c_data C500"],
    "history": ["h_c_id I", "h_c_d_id I", "h_c_w_id I", "h_d_id I", "h_w_id I", "h_date T", "h_amount N6.2",
                "h_data C24"],
    "new_order": ["no_o_id I", "no_d_id I", "no_w_id I"],
    "orders": ["o_id I", "o_d_id I", "o_w_id I", "o_c_id I", "o_entry_d T", "o_carrier_id I?", "o_ol_cnt I",
               "o_all_local I"],
    "order_line": ["ol_o_id I", "ol_d_id I", "ol_w_id I", "ol_number I", "ol_i_id I", "ol_supply_w_id I",
                   "ol_delivery_d T?", "ol_quantity I", "ol_amount N6.2", "ol_dist_info C24"],
    "item": ["i_id I", "i_im_id I", "i_name C24", "i_price N5.2", "i_data C50"],
    "stock": ["s_i_id I", "s_w_id I", "s_quantity I"] + [f"s_dist_{d:02d} C24" for d in range(1, 11)]
             + ["s_ytd I", "s_order_cnt I", "s_remote_cnt I", "s_data C50"],
}


class Rand:
    """The spec's random helpers over one seeded stream."""

    def __init__(self, seed: int):
        self.r = random.Random(seed)

    def num(self, lo: int, hi: int) -> int:
        return self.r.randint(lo, hi)

    def astr(self, lo: int, hi: int) -> str:
        return "".join(self.r.choice(ALNUM) for _ in range(self.r.randint(lo, hi)))

    def nstr(self, lo: int, hi: int) -> str:
        return "".join(self.r.choice("0123456789") for _ in range(self.r.randint(lo, hi)))

    def money(self, lo_cents: int, hi_cents: int) -> str:
        return cents(self.r.randint(lo_cents, hi_cents))

    def rate(self, lo: int, hi: int) -> str:  # 4-place fraction from ten-thousandths
        return f"{self.r.randint(lo, hi) / 10000:.4f}"

    def nurand(self, a: int, x: int, y: int, c: int) -> int:
        return (((self.r.randint(0, a) | self.r.randint(x, y)) + c) % (y - x + 1)) + x

    def original(self, lo: int, hi: int) -> str:
        """a-string; 10% of them hold ORIGINAL at a random position (clause 4.3.3.1)."""
        s = self.astr(lo, hi)
        if self.r.randint(1, 10) == 1:
            p = self.r.randint(0, len(s) - 8)
            s = s[:p] + "ORIGINAL" + s[p + 8:]
        return s

    def zip(self) -> str:
        return self.nstr(4, 4) + "11111"

    def address(self):
        return [self.astr(10, 20), self.astr(10, 20), self.astr(10, 20), self.astr(2, 2).upper(), self.zip()]


def cents(c: int) -> str:
    sign = "-" if c < 0 else ""
    c = abs(c)
    return f"{sign}{c // 100}.{c % 100:02d}"


def last_name(n: int) -> str:
    return SYLLABLES[n // 100] + SYLLABLES[(n // 10) % 10] + SYLLABLES[n % 10]


def c_constants(seed: int) -> dict:
    """The run-time NURand C values. C_LAST_RUN differs from C_LAST_LOAD by 65..119, not 96 or 112
    (clause 2.1.6.1), so run-time last names are not exactly the loaded distribution."""
    r = random.Random(seed ^ 0x7C7C)
    c_load = r.randint(0, 255)
    while True:
        c_run = r.randint(0, 255)
        d = abs(c_run - c_load)
        if 65 <= d <= 119 and d not in (96, 112):
            break
    return {"C_LAST_LOAD": c_load, "C_LAST_RUN": c_run, "C_ID": r.randint(0, 1023), "OL_I_ID": r.randint(0, 8191)}


def generate(warehouses: int, seed: int, items: int = 100000, cust_per_d: int = 3000):
    """Yield (table, row) in load order. items/cust_per_d are for smoke tests only (--mini); a
    TPC-C-shaped population keeps the defaults."""
    R = Rand(seed)
    C = c_constants(seed)
    undelivered_from = cust_per_d * 7 // 10 + 1  # 2101 at full size
    for i in range(1, items + 1):
        yield "item", [i, R.num(1, 10000), R.astr(14, 24), R.money(100, 10000), R.original(26, 50)]
    for w in range(1, warehouses + 1):
        yield "warehouse", [w, R.astr(6, 10)] + R.address() + [R.rate(0, 2000), f"{cust_per_d * 100}.00"]
        for i in range(1, items + 1):
            yield "stock", ([i, w, R.num(10, 100)] + [R.astr(24, 24) for _ in range(10)]
                            + [0, 0, 0, R.original(26, 50)])
        for d in range(1, 11):
            yield "district", ([d, w, R.astr(6, 10)] + R.address()
                               + [R.rate(0, 2000), f"{cust_per_d * 10}.00", cust_per_d + 1])
            for c in range(1, cust_per_d + 1):
                last = last_name(c - 1 if c <= 1000 else R.nurand(255, 0, 999, C["C_LAST_LOAD"]))
                credit = "BC" if R.num(1, 10) == 1 else "GC"
                yield "customer", ([c, d, w, R.astr(8, 16), "OE", last] + R.address()
                                   + [R.nstr(16, 16), LOAD_TS, credit, "50000.00", R.rate(0, 5000), "-10.00",
                                      "10.00", 1, 0, R.astr(300, 500)])
                yield "history", [c, d, w, d, w, LOAD_TS, "10.00", R.astr(12, 24)]
            perm = list(range(1, cust_per_d + 1))
            R.r.shuffle(perm)
            for o in range(1, cust_per_d + 1):
                delivered = o < undelivered_from
                ol_cnt = R.num(5, 15)
                yield "orders", [o, d, w, perm[o - 1], LOAD_TS, R.num(1, 10) if delivered else None, ol_cnt, 1]
                for n in range(1, ol_cnt + 1):
                    yield "order_line", [o, d, w, n, R.num(1, items), w, LOAD_TS if delivered else None, 5,
                                         "0.00" if delivered else R.money(1, 999999), R.astr(24, 24)]
                if not delivered:
                    yield "new_order", [o, d, w]
