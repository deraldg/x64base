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

No rule is here: each form is a step of scripts/cascade_supply.py. The forms' boxes are in tools/cascade_erp/generate_modules.py.
"""
import sys
from pathlib import Path

ERP = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ERP / "scripts"))
from cascade_supply import Supply  # noqa: E402  (also puts the kit on the path)
from company_kit import app_desk  # noqa: E402
from company_kit.steps import Refused  # noqa: E402


class Desk(app_desk.Desk):
    free_text = ("NAME",)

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

    def steps(self, _today):
        do = self.office
        return {
            "PLAN": lambda: do.plan(self.need("FORECAST", "forecast"), self.date("DAY"), self.number("AHEAD"), self["NAME"]),
            "ORDER": lambda: do.order(self.need("PLANNED", "planned order"), self.date("DAY")),
            "SEND": lambda: do.send(self.need("FROM", "warehouse they leave"), self.need("TO", "warehouse they go to"), [(int(float(i)), q) for i, q in self.goods(3)],
                                    self.day_of("DAY"), self.date("ARRIVE"), self.key("CARRIER"), self.number("FREIGHT")),
            "ARRIVED": lambda: do.arrived(self.need("TRANSFER", "transfer"), self.date("DAY")),
        }


if __name__ == "__main__":
    raise SystemExit(app_desk.main(Desk, Supply, ERP.parents[1]))
