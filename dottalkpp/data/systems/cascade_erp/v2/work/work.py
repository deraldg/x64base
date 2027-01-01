#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: tool
# owns: what Cascade V2's input forms do, in the app's data copy
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# entry: python -I work.py <request> <answer>
"""The app runs this when a button on an input form is pressed (gui/uidef/uidef_work.hpp says how).

No rule is here: each form is a step of scripts/cascade_supply.py, cascade_purchasing.py, cascade_sales.py or cascade_production.py. The forms' boxes are in tools/cascade_erp/generate_modules.py.
"""
import sys
from pathlib import Path

ERP = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ERP / "scripts"))
from cascade_production import Shop  # noqa: E402  (also puts the kit on the path)
from company_kit import app_desk  # noqa: E402
from company_kit.steps import Refused  # noqa: E402


class Desk(app_desk.Desk):
    free_text = ("NAME", "NUMBER")

    def key(self, name, otherwise=None):
        """The number of a row a box holds."""
        n = self.number(name)
        if n is not None and not (0 < n < 1e15 and n == int(n)):
            raise Refused(f"{self[name]} is not the number of a row")
        return otherwise if n is None else int(n)

    def need(self, name, what):
        found = self.key(name)
        if found is None:
            raise Refused(f"Say which {what}")
        return found

    def day_of(self, name):
        day = self.date(name)
        if day is None:
            raise Refused("Say which day")
        return day

    def some(self):
        """What and how many, from three pairs of boxes."""
        return [(int(float(i)), q) for i, q in self.goods(3)]

    def amount(self, name):
        found = self.number(name)
        if found is None:
            raise Refused("Say how much")
        return found

    def steps(self, _today):
        do = self.office
        return {
            "PLAN": lambda: do.plan(self.need("FORECAST", "forecast"), self.date("DAY"), self.number("AHEAD"), self["NAME"]),
            "ORDER": lambda: do.order(self.need("PLANNED", "planned order"), self.date("DAY")),
            "SEND": lambda: do.send(self.need("FROM", "warehouse they leave"), self.need("TO", "warehouse they go to"), self.some(),
                                    self.day_of("DAY"), self.date("ARRIVE"), self.key("CARRIER"), self.number("FREIGHT")),
            "REQUEST": lambda: do.request(self.need("WHO", "person asks"), self.some(), self.day_of("DAY"), self.date("NEEDED")),
            "APPROVE": lambda: do.approve(self.need("REQUEST", "request"), self.need("WHO", "person approves it"), self.date("DAY")),
            "RECEIVE": lambda: do.receive(self.need("LINE", "line of an order"), self.number("QTY"), self.number("REJECTED", 0.0), self.key("INSPECTOR"), self.key("PLACE"), self.date("DAY")),
            "INVOICE": lambda: do.invoice(self.need("PO", "order"), self["NUMBER"], self.amount("AMOUNT"), self.day_of("DAY")),
            "PAY": lambda: do.pay(self.need("INVOICE", "invoice"), self.number("AMOUNT"), self["METHOD"], self["NUMBER"], self.date("DAY"), bool(self["ANYWAY"])),
            "SELL": lambda: do.sell(self.need("CUSTOMER", "customer"), self.some(), self.day_of("DAY"), self.date("WANTED"), self.key("REP"), bool(self["ANYWAY"])),
            "SHIP": lambda: do.ship(self.need("ORDER", "order"), self.key("LINE"), self.number("QTY"), self.key("PLACE"), self.key("CARRIER"), self["NUMBER"], self.date("DAY")),
            "BILL": lambda: do.bill(self.need("ORDER", "order"), self.date("DAY")),
            "PAID": lambda: do.paid(self.need("INVOICE", "invoice"), self.number("AMOUNT"), self["METHOD"], self["NUMBER"], self.date("DAY")),
            "RUN": lambda: do.run(self.need("ITEM", "item"), self.number("QTY", 0.0), self.day_of("DAY"), self.date("READY"), self.key("SALE")),
            "PARTS": lambda: do.give(self.need("ORDER", "work order"), self.key("PLACE"), self.date("DAY")),
            "WORKED": lambda: do.worked(self.need("STEP", "step"), self.need("WHO", "person did it"), self.number("HOURS", 0.0), self.number("GOOD", 0.0), self.number("SCRAP", 0.0), self.day_of("DAY")),
            "MADE": lambda: do.made(self.need("ORDER", "work order"), self.number("GOOD"), self.number("SCRAP"), self.key("PLACE"), self.date("DAY")),
            "ARRIVED": lambda: do.arrived(self.need("TRANSFER", "transfer"), self.date("DAY")),
        }


if __name__ == "__main__":
    raise SystemExit(app_desk.main(Desk, Shop, ERP.parents[1]))
