#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: tool
# owns: whose books a step of Cascade V2 is in, and what one kind of money is worth in another on a day
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: cascade_supply.py; cascade_purchasing.py; cascade_sales.py; cascade_materials.py; cascade_production.py; cascade_company.py
"""Companies and currencies, as every module of Cascade V2 needs them. The rules:

  WHOSE STEP IT IS  nobody is asked. A warehouse is at a site, and a site is of a company, so goods say whose they are. An order says which of our
                    companies it is of, and everything after it follows the order. What names no company is the first company's.
  TWO KINDS OF MONEY  a paper is in the customer's or the vendor's own money. The books of a company are in the company's money. Standard costs, the
                    price lists and credit limits are in the first company's money, which is called ours here.
  A RATE            is what 1 of a currency (100 or 1000 of some, Rate_For says) is worth in our money on a day. A day without a rate has the newest one
                    before it, unless that is more than a week old: then the step is refused, and not done with an old rate.
  TWO OTHERS        against each other go through our money, so there is one list of rates and it cannot disagree with itself.
  A PAPER KEEPS     the rate it was written with, and what it was worth in the books then. Another rate later changes neither.
"""
from __future__ import annotations

import datetime as dt
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from cascade_places import num, whole  # noqa: E402
from company_kit.steps import Refused  # noqa: E402

OURS = 1                                    # the first company. Its money is the one that rates, costs, price lists and credit limits are in
WEEK = 7                                    # days a rate may be old


def rounded(v, decimals=2):
    """Half a cent goes up, and below zero down."""
    return round(v + (1e-9 if v >= 0 else -1e-9), decimals)


class Money:
    """It needs self.ask."""
    T = [f"CASCADE_{t}" for t in ("Companies", "Sites", "Currencies", "Exchange_Rates")]
    _coins = None

    # ---- currencies
    def coins(self):
        if self._coins is None:
            self._coins = {whole(n): dict(id=whole(n), code=code, name=name, decimals=whole(d) or 0, per=whole(per) or 1) for n, code, name, d, per in self.ask(
                "SELECT Currency_ID, Currency_Code, Currency_Name, Decimals, Rate_For FROM CASCADE_Currencies")}
        return self._coins

    def coin(self, n=None):
        """A currency. None or 0 is ours: a row somebody typed in a list may not say."""
        n = n or self.firm()["money"]
        if n not in self.coins():
            raise Refused(f"There is no currency {n}")
        return self.coins()[n]

    def show(self, v, money):
        """An amount, to be read."""
        c = self.coin(money)
        sign = "-" if round(v, 2) < 0 else ""
        return f"{sign}${abs(v):,.{c['decimals']}f}" if c["code"] == "USD" else f"{sign}{c['code']} {abs(v):,.{c['decimals']}f}"

    def amount_in(self, v, money):
        """Refuses an amount with more decimals than its currency has."""
        if round(v, self.coin(money)["decimals"]) != v:
            raise Refused(f"{v!r} has more than two decimals" if self.coin(money)["decimals"] else f"{self.coin(money)['name']} has no cents, so {v!r} cannot be")

    # ---- companies
    def firm(self, n=None):
        found = self.ask(f"SELECT Company_Name, Currency_ID FROM CASCADE_Companies WHERE Company_ID = {n or OURS}")
        if not found:
            raise Refused(f"There is no company {n or OURS}")
        return dict(id=n or OURS, name=found[0][0], money=whole(found[0][1]))

    def firms_of(self):
        """{warehouse: its company}"""
        return {whole(w): whole(c) or OURS for w, c in self.ask("SELECT w.Warehouse_ID, COALESCE(s.Company_ID, 0) AS C FROM CASCADE_Warehouses w LEFT JOIN CASCADE_Sites s ON s.Site_ID = w.Site_ID")}

    def firm_at(self, warehouse):
        return self.firm(self.firms_of().get(warehouse))

    def own(self, firm, warehouse, name, what):
        """Refuses a warehouse of another company."""
        if (other := self.firms_of().get(warehouse, OURS)) != firm["id"]:
            raise Refused(f"{name} is a warehouse of {self.firm(other)['name']}, and {what} is {firm['name']}'s. Send the goods from one to the other first")

    # ---- rates
    def listed(self, money, day):
        """What Rate_For of a currency are worth in our money on a day."""
        c = self.coin(money)
        if c["id"] == self.firm()["money"]:
            return float(c["per"])
        found = self.ask(f"SELECT Rate_Date, Exchange_Rate FROM CASCADE_Exchange_Rates WHERE Currency_ID = {c['id']} AND Rate_Date = (SELECT MAX(Rate_Date) FROM CASCADE_Exchange_Rates WHERE Currency_ID = {c['id']} AND Rate_Date <= '{day}')")
        if not found or num(found[0][1]) <= 0:
            raise Refused(f"Nobody wrote down what {c['code']} was worth on {day} or before. Do that first, in Company setup")
        if (dt.date.fromisoformat(str(day)) - dt.date.fromisoformat(found[0][0])).days > WEEK:
            raise Refused(f"The newest rate of {c['code']} before {day} is of {found[0][0]}, and that is too old. Write down a newer one first, in Company setup")
        return num(found[0][1])

    def rate(self, money, firm, day):
        """What Rate_For of a currency are worth in a company's own money on a day."""
        c, own = self.coin(money), self.coin(firm["money"])
        if c["id"] == own["id"]:
            return float(c["per"])
        return round(self.listed(c["id"], day) / (self.listed(own["id"], day) / own["per"]), 6)

    def worth(self, amount, money, rate, firm=None):
        """An amount of a currency, in a company's money at a rate. Without a company: not rounded to cents, as the cost of one piece."""
        v = amount * ((rate or self.coin(money)["per"]) / self.coin(money)["per"])
        return rounded(v, self.coin(firm["money"])["decimals"]) if firm else round(v, 6)

    def cost_in(self, cost, firm, day):
        """A standard cost, in a company's own money."""
        ours = self.firm()["money"]
        return cost if firm["money"] == ours else self.worth(cost, ours, self.rate(ours, firm, day))

    def said_rate(self, money, firm, rate):
        """How a paper was put into the company's money, as a line to read, or none."""
        c = self.coin(money)
        return [] if c["id"] == firm["money"] else [f"At {rate:g} {self.coin(firm['money'])['code']} for {c['per']} {c['code']}"]
