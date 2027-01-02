#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: tool
# owns: who may do which step of Cascade V2, up to how much, and the list of who did what
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: systems/cascade_erp/v2/work/work.py; tools/cascade_erp/generate_modules.py; gui/uidef/cascade_roles_test.py
"""Roles and approval limits of Cascade V2. It works on the app's own copy. The rules:

  WHO YOU ARE   x64base says it (company_kit/members.py): somebody signs in with their password, and every step after it is theirs. So no form asks who approves: it is
                whoever presses the button. Each step asks x64base again.
  TWO LISTS     x64base's own security holds who has which role and what a role may do. The tables here hold it too, with what x64base cannot: the limits, the days of
                the books, and who gave it. Only what both say counts. So a row that somebody writes into these tables by hand gives nobody a right. And x64base lets only
                who gives roles change the limits, and only who is signed in write the others. The
                orders, the ledger, the stock and the pay are protected too, each for the roles whose steps write it (PROTECTED).
  A ROLE        is a name for some rights. A right is a kind of step, such as "Pay". Six of them have a limit: no more than so much at once. A person has one
                role or several, from a day on and maybe until one. Of several limits the highest counts. Who left has none.
  A LIMIT       is in the first company's money, whatever the paper is in. What the same person approved for the same vendor or customer in the 6 days before
                and after counts too, so a large order cut in small ones is still a large one.
  A REFUSAL     says who can do it: who is not off that day, and whose limit is high enough, the lowest first.
  STANDING IN   somebody can have another's roles for some days. Not for what that other person asked for.
  TWO PEOPLE    whoever asked for something, or wrote the request down, does not approve it. Whoever entered an invoice does not pay it. Whoever worked out the pay
                does not approve it. Nobody gives a role to themselves, and one person who may give roles is always left.
  A BOSS        approves the hours and the time off of their own people, and of those below them, without a role for it.
  WHAT WAS DONE each step leaves a row in Step_Log, in the same commit as its papers: who, for whom, which paper, how much, and when it was really written.

The other modules do not know who may do what. Where a step knows its amount it calls allowed(), which does nothing in cascade_supply.py and is filled in here.
"""
from __future__ import annotations

import datetime as dt
import math
import re
import zlib
from collections import defaultdict

from cascade_books import typed
from cascade_money import rounded
from cascade_places import SMALL, num, whole
from cascade_quotes import Quoter
from cascade_supply import as_day
from company_kit.members import hours as hours_until, slug
from company_kit.steps import Refused

# code: (name, has it a limit, what it covers)
RIGHTS = {
    "ORDER": ("Approve and order", 1, "Purchase requests, and orders from a supply plan"),
    "PAY": ("Pay", 1, "Vendors, payroll taxes, sales tax, and money back to customers"),
    "PAYDAY": ("Approve a payday", 1, "The pay of a period, before taxes"),
    "CREDIT": ("Approve credits", 1, "What customers get back"),
    "DIFFERENCE": ("Approve stock differences", 1, "Counts and adjustments, at standard cost"),
    "OVER": ("Sell against a warning", 1, "Over a credit limit, or below cost: the whole order or quote"),
    "SELL": ("Sell", 0, "Quotes, orders, and agreeing to take goods back"),
    "SHIP": ("Send goods", 0, "To customers"),
    "BILL": ("Invoice customers", 0, "Invoices"),
    "MONEY_IN": ("Take customers' money", 0, "Payments, and credits used on invoices"),
    "INVOICES": ("Enter vendors' invoices", 0, "Their invoices and credits"),
    "RECEIVE": ("Receive goods", 0, "From vendors, back from customers, and back to vendors"),
    "STOCK": ("Look after stock", 0, "Counts, bins, lots, and goods between warehouses"),
    "PLAN": ("Plan", 0, "Supply plans, production runs, shifts and the shop's schedule"),
    "WORK": ("Work in the shop", 0, "Parts, hours and pieces of work orders"),
    "PEOPLE": ("Look after people", 0, "Hiring, pay, time off, hours, and who leaves"),
    "PAYROLL": ("Work out the pay", 0, "Pay slips, and files for a payroll service"),
    "BANK": ("Match the bank", 0, "Statements and their lines"),
    "TAX": ("Look after sales tax", 0, "Areas, rates and permits"),
    "SETUP": ("Set up companies", 0, "Companies, sites, currencies and exchange rates"),
    "ROLES": ("Give roles", 0, "Roles, limits, and who has them"),
}
# The right each form needs. "" is for everybody who said who they are (the step may ask more), None for everybody at all.
STEPS = {
    "QUOTE": "SELL", "QUOTEYES": "SELL", "QUOTENO": "SELL", "SELL": "SELL", "SHIP": "SHIP", "BILL": "BILL", "PRINT": None, "PAID": "MONEY_IN", "PAIDMANY": "MONEY_IN", "KEPT": "MONEY_IN",
    "AGREE": "SELL", "BACK": "RECEIVE", "CREDIT": "CREDIT", "USECREDIT": "MONEY_IN",
    "REQUEST": "", "APPROVE": "ORDER", "RECEIVE": "RECEIVE", "INVOICE": "INVOICES", "PAY": "PAY", "PAYMANY": "PAY", "SENDBACK": "RECEIVE", "VCREDIT": "INVOICES", "VUSE": "INVOICES",
    "PLAN": "PLAN", "ORDER": "", "SEND": "STOCK", "ARRIVED": "STOCK", "RUN": "PLAN", "PARTS": "WORK", "WORKED": "WORK", "MADE": "WORK",
    "COUNT": "STOCK", "COUNTED": "STOCK", "FINISH": "DIFFERENCE", "ADJUST": "DIFFERENCE", "PUTAWAY": "STOCK", "MOVE": "STOCK", "HOLD": "STOCK",
    "HIRE": "PEOPLE", "CHANGE": "PEOPLE", "TIMEOFF": "", "HOURS": "", "TIMEOK": "", "LEFT": "PEOPLE",
    "PAYWORK": "PAYROLL", "HOURSOUT": "PAYROLL", "RESULTS": "PAYROLL", "PAYDAY": "PAYDAY", "PAYTAX": "PAY", "SLIP": "",
    "CALENDAR": None, "JOBS": "PLAN", "MOVEJOB": "PLAN", "SHIFTS": "PLAN", "OFFSHIFT": "PLAN", "COPYWEEK": "PLAN", "TRAINED": "PEOPLE",
    "COMPANY": "SETUP", "SITE": "SETUP", "STORE": "SETUP", "RATE": "SETUP", "RATES": "SETUP", "MONEY": "SETUP", "BACKUP": "SETUP",
    "STATEMENT": "BANK", "MATCHALL": "BANK", "BANKLINE": "BANK", "BYHAND": "BANK", "UNMATCH": "BANK", "BANKDONE": "BANK", "TAXED": "TAX", "COLLECT": "TAX", "TAXRATE": "TAX", "TAXOVER": "PAY",
    "MEMBERS": None, "WHOAMI": None, "SIGNOUT": None, "SIGNIN": "ROLES", "WAITS": "", "GIVEROLE": "ROLES", "TAKEROLE": "", "STANDIN": "", "ROLE": "ROLES", "LIMIT": "ROLES",
}
# The tables that x64base keeps (USER TABLE PROTECT): changing one takes this right, with any x64base command. Everybody who can sign in has SIGNED_IN
SIGNED_IN = "SIGNED_IN"
LIMITS = {"Role_Rights": "ROLES", "Roles": "ROLES", "Rights": "ROLES", "Kept_Apart": "ROLES", "Person_Roles": SIGNED_IN, "Step_Log": SIGNED_IN}
# A table that steps of several rights write has a right of its own. x64base gives it to each role that has one of those, and nobody sees it in the app
KEEPS = {
    "KEEPS_LEDGER": {"BANK", "BILL", "CREDIT", "DIFFERENCE", "INVOICES", "MONEY_IN", "PAY", "PAYDAY", "RECEIVE", "SHIP", "STOCK", "WORK"},
    "KEEPS_SALES": {"BANK", "BILL", "CREDIT", "MONEY_IN", "RECEIVE", "SELL", "SHIP"},
    "KEEPS_BUYING": {"INVOICES", "ORDER", "RECEIVE"},
    "KEEPS_BILLS": {"BANK", "BILL", "CREDIT", "INVOICES", "MONEY_IN"},
    "KEEPS_DEBTS": {"BANK", "INVOICES", "PAY"},
    "KEEPS_SHOP": {"PLAN", "WORK"},
    "KEEPS_STOCK": {"DIFFERENCE", "RECEIVE", "SHIP", "STOCK", "WORK"},
    "KEEPS_PAY": {"PAY", "PAYDAY", "PAYROLL"},
}
PROTECTED = {
    **LIMITS,
    "GL_Entries": "KEEPS_LEDGER", "GL_Journal": "KEEPS_LEDGER",
    "Sales_Orders": "KEEPS_SALES", "SO_Lines": "KEEPS_SALES", "Shipments": "SHIP", "Shipment_Lines": "SHIP",
    "AR_Invoices": "KEEPS_BILLS", "Invoice_Lines": "KEEPS_BILLS", "AR_Payments": "KEEPS_BILLS", "Receipts": "KEEPS_BILLS", "Customer_Credits": "KEEPS_BILLS", "Credit_Uses": "KEEPS_BILLS",
    "Purchase_Orders": "KEEPS_BUYING", "PO_Lines": "KEEPS_BUYING", "Receiving": "RECEIVE", "AP_Invoices": "KEEPS_DEBTS", "AP_Payments": "KEEPS_DEBTS", "Vendor_Credits": "INVOICES",
    "Work_Orders": "KEEPS_SHOP", "WO_Materials": "KEEPS_SHOP", "WO_Operations": SIGNED_IN,
    "Stock_Levels": "KEEPS_STOCK", "Stock_Places": "KEEPS_STOCK", "Stock_Trail": "KEEPS_STOCK", "Inventory_Movements": "KEEPS_STOCK", "Lots": "KEEPS_STOCK", "Stock_Counts": "KEEPS_STOCK", "Count_Lines": "KEEPS_STOCK",
    "Stock_Transfers": "STOCK", "Transfer_Lines": "STOCK",
    "Employees": "PEOPLE", "Pay_Rates": "PEOPLE", "Pay_Lines": "PAYROLL", "Payroll_Runs": "PAYROLL", "Pay_Periods": "KEEPS_PAY", "Payroll_Taxes": "KEEPS_PAY", "Time_Cards": SIGNED_IN,
}
# Steps write these too, and they are open to everybody, in the app's window and beside it. A step that writes a table in neither list stops: say first who may change it
OPEN = {
    "Companies", "Customers", "Departments", "Sites", "Vendors", "Vendor_Items", "Warehouses", "Exchange_Rates",
    "Bank_Matches", "Bank_Statements", "Bank_Transactions", "Tax_Areas", "Tax_Lines", "Tax_Permits", "Tax_Rates", "Tax_Returns",
    "Purchase_Requests", "Request_Lines", "Quotes", "Quote_Lines", "Returns", "Return_Lines", "Vendor_Returns", "Loads",
    "Supply_Plans", "Planned_Orders", "Shop_Schedule", "People_Shifts", "Leave_Requests", "Job_History", "Training_Records",
}
# The right that says in x64base's list that these tables are protected as they are here. With another PROTECTED it is another one
ALL_KEPT = f"TABLES_{zlib.crc32(repr((sorted(PROTECTED.items()), sorted((k, sorted(r)) for k, r in KEEPS.items()))).encode()):08X}"


def keeps(rights):
    """The rights to tables that come with some rights."""
    return {k for k, writers in KEEPS.items() if writers & set(rights)}


# Two rights that one person should not have together, and why. They are rows of Kept_Apart
APART = [("INVOICES", "PAY", "Could enter an invoice that no vendor sent, and pay it"), ("ORDER", "INVOICES", "Could order from a friend, and enter the invoice"), ("ORDER", "RECEIVE", "Could say that goods came which never did"),
         ("ORDER", "PAY", "Could order something for themselves, and pay it"), ("PAYROLL", "PAYDAY", "Could change a slip, and pay it"), ("PEOPLE", "PAYDAY", "Could hire somebody who does not exist, and pay them"),
         ("MONEY_IN", "CREDIT", "Could keep a customer's money, and hide it with a credit"), ("DIFFERENCE", "SHIP", "Could take goods, and call them lost"), ("BANK", "PAY", "Could pay somebody, and be the only one who looks at the bank"),
         ("ROLES", "PAY", "Could raise their own limit, by way of somebody else")]
NEAR = 6                                    # days before and after in which what somebody approved for the same party counts together
LONGEST = 92                                # days somebody can stand in for another
SOON = 7                                    # days ahead in which something that is due waits already


class Keyholder(Quoter):
    """Asks, before a step, whether the one who does it may. And the steps that say who may."""
    T = [*Quoter.T, *(f"CASCADE_{t}" for t in ("Roles", "Rights", "Role_Rights", "Person_Roles", "Kept_Apart", "Step_Log"))]
    me, form, title = None, "", ""          # who presses the button, and which one. Without a form nobody is asked anything
    house, by_owner = None, False           # x64base's member list of this app. Without it nobody has a right. by_owner: its owner acts as me

    def __init__(self, data):
        super().__init__(data)
        self.noted, self.logged, self.stands, self.later, self.grants_of = [], False, None, None, {}
        write = data.write
        data.write = lambda statements: write(self.only_its_own(self.with_log(statements)))
        data.log_rows, data.writes = self.log_rows, self.writes

    # ---- the list of who did what
    def log_rows(self, words):
        """The rows of Step_Log for this step, once. words: what it writes, to find the number of its paper in."""
        self.sure()
        if self.logged or self.me is None or STEPS.get(self.form) is None:
            return []
        self.logged = True
        found = re.search(r"\b[A-Z]{2}-\d{6}\b", words)
        rows = self.noted or [dict()]
        return [dict(Step_Date=str(self.entry.day if getattr(self, "entry", None) else self.newest_day()), Employee_ID=self.me, For_Employee_ID=self.stands or 0, Form_ID=self.form, What=self.title[:40],
                     Paper=(r.get("paper") or (found[0] if found else ""))[:24], Right_Code=r.get("right") or STEPS[self.form] or "", Party=r.get("party", ""), Amount=r.get("amount", 0.0), Note=(("x64base's owner did this. " if self.by_owner else "") + r.get("note", ""))[:90],
                     Written_At=f"{dt.datetime.now():%Y-%m-%d %H:%M:%S}") for r in rows]

    def writes(self, tables):
        """Before a step writes: PROTECTED has to know it, or whoever has only that right could not do it. The tests do every step as the president, who has all."""
        if unknown := sorted(set(tables) - set(PROTECTED) - OPEN):
            raise RuntimeError(f"cascade_rights.py does not say who may change the table {unknown[0]}, which the step {self.form} writes: PROTECTED or OPEN")
        right = STEPS.get(self.form)
        if self.me is None or not right:
            return
        for table in set(tables) - OPEN:
            keeper = PROTECTED[table]
            if keeper not in (right, SIGNED_IN) and right not in KEEPS.get(keeper, ()):
                raise RuntimeError(f"cascade_rights.py does not say that the step {self.form}, with the right {right}, writes the table {table}")

    def only_its_own(self, statements):
        self.writes({m[1] for q, _n in statements if (m := re.match(r"(?:INSERT INTO|UPDATE|DELETE FROM) CASCADE_(\w+)", q))})
        return statements

    def with_log(self, statements):
        """A paper that is only a DRAFT yet, or is taken away again, is not a step."""
        self.sure()
        if all("'DRAFT'" in q and q.startswith(("INSERT INTO", "DELETE FROM")) for q, _n in statements):
            return statements
        return [*statements, *self.rows("Step_Log", self.log_rows(" ".join(q for q, _n in statements)))]

    def note(self, paper="", party="", amount=0.0, right="", note=""):
        self.noted.append(dict(paper=paper, party=party, amount=amount, right=right, note=note))

    # ---- who may
    def newest_day(self):
        return as_day(self.ask("SELECT MAX(Entry_Date) FROM CASCADE_GL_Entries")[0][0])

    def who_is(self, n):
        found = self.ask(f"SELECT First_Name, Last_Name FROM CASCADE_Employees WHERE Employee_ID = {n}")
        return f"{found[0][0]} {found[0][1]}" if found else f"person {n}"

    def member(self, n):
        return self.house.member(f"e{n}")

    def both_say(self, who, role, instead=None, right=None):
        """Does x64base say so too? role: its short name."""
        if self.house is None:
            return False
        may, has, lent = self.house.show()
        key = self.house.role(role)
        return ((self.member(who), key, self.member(instead)) in lent if instead else (self.member(who), key) in has) and (right is None or (key, self.house.right(right)) in may)

    def tell(self, what, *about):
        """A change in x64base's list, before the one here. When the second one fails, the first gives nobody a right."""
        if self.house is not None and not self.data.only_try:
            getattr(self.house, what)(*about)

    def grants(self, day):
        """[(person, right, up to how much, whom they stand in for or None)] on a day, of people who work here. Only what x64base says too."""
        if day not in self.grants_of:
            self.grants_of[day] = [(whole(e), code, math.inf if num(free) or not num(has) else num(most), whole(instead) or None) for e, code, free, has, most, instead, role in self.ask(
                "SELECT p.Employee_ID, r.Right_Code, x.No_Limit, r.Has_Limit, x.Limit_Amount, p.For_Employee_ID, o.Role_Code FROM CASCADE_Person_Roles p JOIN CASCADE_Roles o ON o.Role_ID = p.Role_ID JOIN CASCADE_Role_Rights x ON x.Role_ID = p.Role_ID JOIN CASCADE_Rights r ON r.Right_ID = x.Right_ID "
                f"JOIN CASCADE_Employees e ON e.Employee_ID = p.Employee_ID WHERE p.Active = 1 AND e.Status = 'ACTIVE' AND p.From_Date <= '{day}' AND (p.To_Date = '' OR p.To_Date IS NULL OR p.To_Date >= '{day}')") if self.both_say(whole(e), role, whole(instead) or None, code)]
        return self.grants_of[day]

    def limits(self, who, day, asked_by=()):
        """{right: (up to how much, whom they stand in for or None)}. asked_by: people whose own rights do not count, because it is for them."""
        out = {}
        for e, code, most, instead in self.grants(day):
            if e == who and instead not in asked_by and (code not in out or (most, instead is None) > (out[code][0], out[code][1] is None)):
                out[code] = (most, instead)
        return out

    def who_can(self, right, amount, day, but=()):
        """A sentence: who may do that on a day."""
        off = {whole(e) for e, in self.ask(f"SELECT Employee_ID FROM CASCADE_Leave_Requests WHERE Status = 'APPROVED' AND From_Date <= '{day}' AND To_Date >= '{day}'")}
        able = sorted((most, self.who_is(e), e) for e in {g[0] for g in self.grants(day)} if e not in but and (most := self.limits(e, day, but).get(right, (-1, None))[0]) >= amount - .004)
        here = [(m, n) for m, n, e in able if e not in off]
        if here:
            first = [n + (f" (up to {self.show(m, self.firm()['money'])})" if m < math.inf else "") for m, n in here[:3]]
            return f"{first[0] if len(first) == 1 else ', '.join(first[:-1]) + ' or ' + first[-1]} can"
        if able:
            return f"Only {' or '.join(n for _m, n, _e in able)} can, and {'is' if len(able) == 1 else 'are'} off on {day}. Somebody has to stand in"
        return "Nobody can. Somebody who gives roles has to give one for it"

    def may(self, right, day, amount=0.0, parties=(), but=()):
        """Refuses when whoever presses the button may not. What it found goes in the list of who did what."""
        mine, name, called = self.limits(self.me, day, but), self.who_is(self.me), RIGHTS[right][0]
        if right not in mine:
            raise Refused(f"{name} may not do this. It needs the right \"{called}\". {self.who_can(right, amount, day, (*but, self.me))}")
        most, instead = mine[right]
        before = [(p, num(a)) for p, a in self.ask(f"SELECT Paper, Amount FROM CASCADE_Step_Log WHERE Employee_ID = {self.me} AND Right_Code = '{right}' AND Amount > 0 AND Step_Date >= '{day - dt.timedelta(NEAR)}' AND Step_Date <= '{day + dt.timedelta(NEAR)}' "
                                                  f"AND Party IN ({', '.join(repr(p) for p in parties)})")] if parties and most < math.inf else []
        together = round(amount + sum(a for _p, a in before), 2)
        if together > most + .004:
            usd = lambda v: self.show(v, self.firm()["money"])  # noqa: E731
            what = f"This is {usd(amount)}" + (f", and {usd(together)} together with {', '.join(p for p, _a in before)} for the same one in those days" if before else "")
            raise Refused(f"{what}. {name} may \"{called}\" up to {usd(most)}. {self.who_can(right, together, day, (*but, self.me))}")
        if not self.house.can(self.member(self.me), right):
            raise Refused(f"{name} may not do this: x64base says no to the right \"{called}\"")
        self.stands = instead

    def allowed(self, right, day, asks=(), paper="", but=()):
        """A step knows its amounts: [(whom it is for, how much, in which currency)]. but: who asked for it, and so may not say yes."""
        if self.me is None:
            return
        rows = [(party, rounded(a * self.listed(money, day) / self.coin(money)["per"])) for party, a, money in asks]
        if right == "PAY" and self.also:    # the bank paid it already, and a refusal would only keep it out of the books
            for party, a in rows:
                self.note(paper, party, a, right, "The bank paid it already. Nobody was asked")
            return
        self.may(right, day, round(sum(a for _p, a in rows), 2), sorted({p for p, _a in rows if p}), but)
        for party, a in rows:
            self.note(paper, party, a, right)

    def two_people(self, forms, paper, did, right, day, party=""):
        """Refuses when whoever presses the button did an earlier step of the same paper."""
        if self.me is None:
            return
        if self.me in {whole(e) for e, in self.ask(f"SELECT Employee_ID FROM CASCADE_Step_Log WHERE Form_ID IN ({', '.join(map(repr, forms))}) AND Paper = '{paper[:24].replace(chr(39), chr(39) * 2)}'" + (f" AND Party = '{party}'" if party else ""))}:
            raise Refused(f"{self.who_is(self.me)} {did}, so somebody else must do this. {self.who_can(right, 0, day, (self.me,))}")

    def bosses(self, who):
        """Everybody somebody reports to, upwards."""
        up, out = {whole(e): whole(b) for e, b in self.ask("SELECT Employee_ID, Reports_To FROM CASCADE_Employees")}, []
        while (who := up.get(who)) and who not in out:
            out.append(who)
        return out

    def may_approve(self, by, who, day):
        return self.me is None or "PEOPLE" in self.limits(by, day) or by in self.bosses(who)

    def boss_or(self, who, day, what):
        if not self.may_approve(self.me, who, day):
            over = self.bosses(who)
            raise Refused(f"{self.who_is(self.me)} may not {what} {self.who_is(who)}. " + (f"Their boss, {self.who_is(over[0])}, can, and so can whoever looks after people" if over else self.who_can("PEOPLE", 0, day)))

    def enter(self, form, title, day):
        """Before the step of a form."""
        self.form, self.title, right = form, title, STEPS[form]
        if right is None:
            return
        if self.me is None or not self.ask(f"SELECT Employee_ID FROM CASCADE_Employees WHERE Employee_ID = {self.me} AND Status = 'ACTIVE'"):
            self.me = None
            raise Refused("The app does not know who you are. Choose \"Sign in\" in the Roles menu first")
        if right and not day and self.ask("SELECT p.Person_Role_ID FROM CASCADE_Person_Roles p JOIN CASCADE_Role_Rights x ON x.Role_ID = p.Role_ID JOIN CASCADE_Rights r ON r.Right_ID = x.Right_ID "
                                          f"WHERE p.Employee_ID = {self.me} AND p.Active = 1 AND r.Right_Code = '{right}'"):
            self.later = right              # the step finds its day itself, and dated() asks then
        elif right:
            self.may(right, day or self.newest_day())

    def dated(self, day):
        day = super().dated(day)
        self.sure(day)
        return day

    def sure(self, day=None):
        """Asks what enter() left for later. At the latest before the first thing is written."""
        if self.later:
            right, self.later = self.later, None
            self.may(right, day or self.newest_day())

    # ---- steps of others that ask more
    def order(self, planned, day=None):
        """What we make needs the right to plan. What we buy needs the right to order, when the amount is known."""
        way = self.ask(f"SELECT Make_Or_Buy FROM CASCADE_Planned_Orders WHERE Planned_Order_ID = {planned}")
        if self.me is not None and way and way[0][0] == "MAKE":
            self.may("PLAN", day or self.newest_day())
        return super().order(planned, day)

    def time_off(self, who, kind, first, last, hours, by, anyway=False):
        if self.me is not None:
            self.boss_or(who, first, "give time off to")
            if anyway:
                self.may("PEOPLE", first)
        said, left = super().time_off(who, kind, first, last, hours, by, anyway), []
        if self.me is not None:
            for right, (most, instead) in self.limits(who, first).items():
                others = max((self.limits(e, first)[right][0] for e in {g[0] for g in self.grants(first) if g[1] == right} - {who}), default=-1)
                if others < most and instead is None:
                    left.append(f"  {RIGHTS[right][0]}" + (f", over {self.show(others, self.firm()['money'])}" if others > 0 else ""))
            if left:
                said += [f"While {self.who_is(who)} is off, nobody else may do this. Let somebody stand in:", *left]
        return said

    def hours(self, who, day, hours, card=None):
        if self.me is not None and who != self.me and "WORK" not in self.limits(self.me, day):
            self.boss_or(who, day, "write down hours of")
        return super().hours(who, day, hours, card)

    def slip_of(self, n):
        found = self.ask(f"SELECT Employee_ID FROM CASCADE_Payroll_Runs WHERE Payroll_ID = {n}")
        if self.me is not None and found and whole(found[0][0]) != self.me and not {"PEOPLE", "PAYROLL", "PAYDAY"} & set(self.limits(self.me, self.newest_day())):
            raise Refused(f"That is somebody else's pay. {self.who_is(self.me)} can read their own slips")
        return super().slip_of(n)

    # ---- who I am
    def i_am(self, who, day=None):
        name, day = self.person(who, "Whoever you are"), day or self.newest_day()
        self.me = who
        roles = self.ask("SELECT r.Role_Name, p.From_Date, p.To_Date, p.For_Employee_ID, r.Role_Code FROM CASCADE_Person_Roles p JOIN CASCADE_Roles r ON r.Role_ID = p.Role_ID "
                         f"WHERE p.Employee_ID = {who} AND p.Active = 1 AND (p.To_Date = '' OR p.To_Date IS NULL OR p.To_Date >= '{day}') ORDER BY p.Person_Role_ID")
        mine = self.limits(who, day)
        said = [f"You are {name}. Every step from now on is yours, until you sign out or close the app", "", f"On {day} you may:" if mine else "You have no role. You can ask for something to be bought, and write down your own hours"]
        for code, (title, has, covers) in RIGHTS.items():
            if code in mine:
                most, instead = mine[code]
                said.append(f"  {title}" + ("" if not has else ", without a limit" if most == math.inf else f", up to {self.show(most, self.firm()['money'])}") + (f", for {self.who_is(instead)}" if instead else "") + f": {covers[0].lower() + covers[1:]}")
        return [*said, "", *(f"{r}" + (f", for {self.who_is(whole(f))}" if whole(f) else "") + (f", from {a}" if a > str(day) else "") + (f", until {b}" if b else "") + ("" if self.both_say(who, c, whole(f) or None) else ". x64base does not have that, so it does not count") for r, a, b, f, c in roles)]

    def sign_in_for(self, who):
        """A setup code, with which somebody chooses their own password."""
        name = self.person(who, "Whoever gets it")
        self.dated(self.newest_day())
        if who == self.me:
            raise Refused("You have one. To change your password, choose \"Sign in\" and fill in the boxes for a new one")
        self.note(note=f"A setup code for {name}"[:90])
        if self.data.only_try:
            return [f"{name} would get a setup code. An old password of theirs would end"]
        self.house.add(self.member(who))
        code = self.house.invite(self.member(who))
        self.data.write(self.rows("Step_Log", self.log_rows("")))
        return [f"The setup code for {name}:  {code}", "", "Give it to them yourself. It is shown only now, and good for 72 hours, once", "They choose \"Sign in\", type it as their password, and choose a password of their own", "An old password of theirs does not work any more"]

    def first_sign_in(self, who, begin):
        """Puts x64base's list in place, from the roles that the tables here hold now. begin(rights, roles, people, held) makes it."""
        name = self.person(who, "Whoever gives roles")
        if self.ask("SELECT Step_Log_ID FROM CASCADE_Step_Log WHERE Form_ID = 'MEMBERS'"):
            raise Refused("There was a member list before, and it is gone. Put the folder \"members\" back from a copy. Nobody starts a new one over it")
        day = self.newest_day()
        rows = [(whole(e), code, until or "", whole(f)) for e, code, until, f, _n in self.ask("SELECT p.Employee_ID, r.Role_Code, p.To_Date, p.For_Employee_ID, p.Person_Role_ID FROM CASCADE_Person_Roles p JOIN CASCADE_Roles r ON r.Role_ID = p.Role_ID JOIN CASCADE_Employees e "
                f"ON e.Employee_ID = p.Employee_ID WHERE p.Active = 1 AND e.Status = 'ACTIVE' AND (p.To_Date = '' OR p.To_Date IS NULL OR p.To_Date >= '{day}') ORDER BY p.Person_Role_ID")]
        roles = {code: (words, []) for code, words in self.ask("SELECT Role_Code, Role_Name FROM CASCADE_Roles ORDER BY Role_ID")}
        for code, right, _n in self.ask("SELECT r.Role_Code, g.Right_Code, x.Role_Right_ID FROM CASCADE_Role_Rights x JOIN CASCADE_Roles r ON r.Role_ID = x.Role_ID JOIN CASCADE_Rights g ON g.Right_ID = x.Right_ID ORDER BY x.Role_Right_ID"):
            roles[code][1].append(right)
        if not any(e == who and "ROLES" in roles[code][1] and not until and not f for e, code, until, f in rows):
            raise Refused(f"{name} does not give roles. Whoever sets this up has to be somebody who does, such as whoever runs the company")
        if not self.data.only_try:
            begin([*((r, r == "ROLES") for r in RIGHTS), *((k, False) for k in KEEPS)], {code: (words, [*can, *sorted(keeps(can))]) for code, (words, can) in roles.items()}, [whole(e) for e, in self.ask("SELECT Employee_ID FROM CASCADE_Employees WHERE Status = 'ACTIVE' ORDER BY Employee_ID")],
                  [(e, code, hours_until(day, as_day(until)) if until else 0, f) for e, code, until, f in rows])
        self.data.write(self.rows("Step_Log", [dict(Step_Date=str(day), Employee_ID=who, For_Employee_ID=0, Form_ID="MEMBERS", What=self.title[:40], Paper="", Right_Code="", Party="", Amount=0.0, Note="x64base's member list for this app",
                                                    Written_At=f"{dt.datetime.now():%Y-%m-%d %H:%M:%S}")]))
        return [f"x64base keeps who can sign in to this app now, {len(rows)} roles that they have, and what each role may do", f"You are {name}. For everybody else, choose \"Give somebody a sign-in\"",
                "Keep the owner's password somewhere safe. It is the only way in when nobody can give roles any more"]

    def waits(self, day=None):
        """What waits for somebody's yes, in all modules: what I can do first, and for the rest who can."""
        day, usd, ours = self.dated(day or self.newest_day()), lambda v: self.show(v, self.firm()["money"]), self.firm()["money"]
        found, items = [], self.items()         # (what, right, amount, who may not)
        inside = lambda v, money: rounded(v * self.listed(money, day) / self.coin(money)["per"])  # noqa: E731
        typists = defaultdict(set)
        for e, form, paper, party in self.ask("SELECT Employee_ID, Form_ID, Paper, Party FROM CASCADE_Step_Log WHERE Form_ID IN ('REQUEST', 'INVOICE', 'PAYWORK')"):
            typists[form, paper, (party or "") if form == "INVOICE" else ""].add(whole(e))
        for n, no, asker, name in self.ask("SELECT r.Request_ID, r.Request_Number, r.Employee_ID, e.First_Name || ' ' || e.Last_Name AS Name FROM CASCADE_Purchase_Requests r JOIN CASCADE_Employees e ON e.Employee_ID = r.Employee_ID "
                                          f"WHERE r.Status = 'OPEN' AND r.Request_Date <= '{day}' ORDER BY r.Request_ID"):
            total = sum(inside(max(num(q), it["least"]) * it["price"], it["money"]) for i, q in self.ask(f"SELECT Item_ID, Qty_Requested FROM CASCADE_Request_Lines WHERE Request_ID = {whole(n)}") if (it := items.get(whole(i))) and it["vendor"] is not None)
            found.append((f"Purchase request {no} of {name}", "ORDER", round(total, 2), {whole(asker)} | typists["REQUEST", no, ""]))
        for n, no, order in self.ask(f"SELECT Return_ID, Return_Number, SO_ID FROM CASCADE_Returns WHERE Status IN ('PART', 'HERE') AND Return_Date <= '{day}' ORDER BY Return_ID"):
            if goods := self.owed(whole(n), whole(order)):
                found.append((f"A credit for return {no}", "CREDIT", inside(goods, self.sale(whole(order))["money"]), {whole(e) for e, in self.ask(f"SELECT Employee_ID FROM CASCADE_Return_Lines WHERE Return_ID = {whole(n)} AND Qty_Back > 0")}))
        for n, in self.ask(f"SELECT Count_ID FROM CASCADE_Stock_Counts WHERE Status = 'COUNTING' AND Count_Date <= '{day}' ORDER BY Count_ID"):
            no, _where, _began, lines = self.counting(whole(n))
            if lines and all(x["day"] for x in lines):
                wrong = [x for x in lines if abs(x["found"] - x["was"]) > SMALL]
                found.append((f"Stock count {no}, all counted", "DIFFERENCE", round(sum(abs(x["found"] - x["was"]) * self.thing(x["item"])[1] for x in wrong), 2), {x["who"] for x in wrong}))
        for n, name, payday in self.ask(f"SELECT Pay_Period_ID, Period_Name, Pay_Date FROM CASCADE_Pay_Periods WHERE Status IN ('WORKED', 'BACK') ORDER BY Pay_Period_ID"):
            total = num(self.ask(f"SELECT SUM(r.Gross_Pay) FROM CASCADE_Payroll_Runs r JOIN CASCADE_Pay_Periods p ON p.Period_Start = r.Period_Start WHERE p.Pay_Period_ID = {whole(n)}")[0][0])
            found.append((f"The pay of {name}, payday {payday}", "PAYDAY", round(total, 2), typists["PAYWORK", name, ""]))
        soon = day + dt.timedelta(SOON)
        for no, vendor, name, due, total, paid, money, po in self.ask("SELECT i.Invoice_Number, i.Vendor_ID, v.Vendor_Name, i.Due_Date, i.Total_Amount, i.Amount_Paid, i.Currency_ID, i.PO_ID FROM CASCADE_AP_Invoices i JOIN CASCADE_Vendors v ON v.Vendor_ID = i.Vendor_ID "
                                                                     f"WHERE i.Status <> 'PAID' AND i.Due_Date <= '{soon}' AND i.Invoice_Date <= '{day}' ORDER BY i.Due_Date, i.AP_Invoice_ID"):
            left = round(num(total) - num(paid), 2)
            odd = ". Look at it first: it asks for more than the goods we kept" if whole(po) and self.too_much(whole(po), left) else ""
            found.append((f"{name}'s invoice {no}, {'due' if due >= str(day) else 'LATE, it was due'} {due}{odd}", "PAY", inside(left, whole(money) or ours), typists["INVOICE", no, f"V{whole(vendor)}"]))
        for what, amount, due, name in self.ask(f"SELECT t.Tax_Name, t.Amount, t.Due_Date, p.Period_Name FROM CASCADE_Payroll_Taxes t JOIN CASCADE_Pay_Periods p ON p.Pay_Period_ID = t.Pay_Period_ID WHERE (t.Paid_Date = '' OR t.Paid_Date IS NULL) AND t.Due_Date <= '{soon}' ORDER BY t.Due_Date"):
            found.append((f"{what} for {name}, {'due' if due >= str(day) else 'LATE, it was due'} {due}", "PAY", num(amount), set()))
        mine, others = [], []
        cards = defaultdict(list)
        for e, h in self.ask(f"SELECT Employee_ID, Hours_Regular + Hours_OT AS H FROM CASCADE_Time_Cards WHERE Approved = 0 AND Work_Date <= '{day}' ORDER BY Employee_ID"):
            cards[whole(e)].append(num(h))
        for e, hours in cards.items():
            line = f"  {len(hours)} time card{'s' if len(hours) > 1 else ''} of {self.who_is(e)}, {sum(hours):g} hours"
            if e != self.me and self.may_approve(self.me, e, day):
                mine.append(line)
            else:
                over = self.bosses(e)
                others.append(line + ". " + (f"{self.who_is(over[0])} can" if over else self.who_can("PEOPLE", 0, day, (e,))))
        for what, right, amount, but in found:
            line = f"  {what}" + (f": {usd(amount)}" if amount else "")
            if self.me not in but and self.limits(self.me, day, but).get(right, (-1, None))[0] >= amount - .004:
                mine.append(line)
            else:
                others.append(f"{line}. {self.who_can(right, amount, day, but)}")
        return [f"On {day}, for {self.who_is(self.me)}:", *(mine or ["  Nothing waits for you"]), *(["", "For others:", *others] if others else [])]

    # ---- giving roles
    def code_of(self, role):
        return self.ask(f"SELECT Role_Code FROM CASCADE_Roles WHERE Role_ID = {role}")[0][0]

    def role(self, n):
        found = self.ask(f"SELECT Role_Name FROM CASCADE_Roles WHERE Role_ID = {n}")
        if not found:
            raise Refused("There is no such role")
        return found[0][0]

    def holds_one(self, who, role, day):
        """Rows, whether x64base has them too or not."""
        return [whole(n) for n, in self.ask(f"SELECT Person_Role_ID FROM CASCADE_Person_Roles WHERE Employee_ID = {who} AND Role_ID = {role} AND Active = 1 AND For_Employee_ID = 0 AND (To_Date = '' OR To_Date IS NULL OR To_Date >= '{day}')")]

    def together(self, who, more):
        """What somebody could do alone with new rights, as lines to read. more: {right}"""
        had = {g[1] for g in self.grants(self.entry.day) if g[0] == who}
        now = had | more
        bad = [f"  {RIGHTS[a][0]}, and {RIGHTS[b][0][0].lower() + RIGHTS[b][0][1:]}: {why[0].lower() + why[1:]}" for a, b, why in self.ask("SELECT a.Right_Code, b.Right_Code AS Other_Code, k.Why FROM CASCADE_Kept_Apart k JOIN CASCADE_Rights a ON a.Right_ID = k.Right_ID JOIN CASCADE_Rights b ON b.Right_ID = k.Other_Right_ID ORDER BY k.Kept_Apart_ID")
               if {a, b} <= now and not {a, b} <= had]
        return [f"Look at this: {self.who_is(who)} can do two things now that two people should do:", *bad] if bad else []

    def rights_of(self, role):
        return {code for code, in self.ask(f"SELECT r.Right_Code FROM CASCADE_Role_Rights x JOIN CASCADE_Rights r ON r.Right_ID = x.Right_ID WHERE x.Role_ID = {role}")}

    def one_left(self, lost_row=None, lost_role=None):
        """Refuses when nobody would be left who can give roles for good."""
        left = self.ask("SELECT p.Person_Role_ID, p.Role_ID, p.Employee_ID, o.Role_Code FROM CASCADE_Person_Roles p JOIN CASCADE_Roles o ON o.Role_ID = p.Role_ID JOIN CASCADE_Role_Rights x ON x.Role_ID = p.Role_ID JOIN CASCADE_Rights r ON r.Right_ID = x.Right_ID JOIN CASCADE_Employees e ON e.Employee_ID = p.Employee_ID "
                        "WHERE r.Right_Code = 'ROLES' AND p.Active = 1 AND p.For_Employee_ID = 0 AND (p.To_Date = '' OR p.To_Date IS NULL) AND e.Status = 'ACTIVE'")
        if not [n for n, r, e, c in left if whole(n) != lost_row and whole(r) != lost_role and self.both_say(whole(e), c, None, "ROLES")]:
            raise Refused("Then nobody could give roles any more. Give that right to somebody else first")

    def give_role(self, who, role, day, until=None):
        name, title = self.person(who, "Whoever gets it"), self.role(role)
        self.dated(day)
        if who == self.me:
            raise Refused(f"Nobody gives a role to themselves. {self.who_can('ROLES', 0, day, (who,))}")
        if until and until < day:
            raise Refused(f"It cannot end on {until}, before it starts on {day}")
        code, held = self.code_of(role), self.holds_one(who, role, day)
        if held and self.both_say(who, code):
            raise Refused(f"{name} has that role already")
        warn = self.together(who, self.rights_of(role))
        self.note(note=f"{title}, to {name}"[:90])
        self.tell("add", self.member(who))
        self.tell("give", code, self.member(who), hours_until(day, until) if until else 0)
        self.data.write([(f"UPDATE CASCADE_Person_Roles SET Active = 0 WHERE Person_Role_ID = {n}", 1) for n in held] + self.rows("Person_Roles", [dict(Employee_ID=who, Role_ID=role, From_Date=str(day), To_Date=str(until or ""), For_Employee_ID=0, By_Employee_ID=self.me, Active=1)]))
        return [f"{name} has the role \"{title}\" from {day}" + (f" until {until}" if until else " on"), *warn]

    def take_role(self, row):
        found = self.ask(f"SELECT p.Employee_ID, p.Role_ID, p.For_Employee_ID, r.Role_Name FROM CASCADE_Person_Roles p JOIN CASCADE_Roles r ON r.Role_ID = p.Role_ID WHERE p.Person_Role_ID = {row} AND p.Active = 1")
        if not found:
            raise Refused("Nobody has that role any more")
        who, role, instead, title = whole(found[0][0]), whole(found[0][1]), whole(found[0][2]), found[0][3]
        self.dated(self.newest_day())
        if not (instead and instead == self.me):        # who let somebody stand in can end it
            self.may("ROLES", self.entry.day)
        if not instead and "ROLES" in self.rights_of(role):
            self.one_left(lost_row=row)
        self.note(note=f"{title}, from {self.who_is(who)}"[:90])
        self.tell("take", self.code_of(role), self.member(who), bool(instead))
        self.data.write([(f"UPDATE CASCADE_Person_Roles SET Active = 0 WHERE Person_Role_ID = {row} AND Active = 1", 1)])
        return [f"{self.who_is(who)} does not have the role \"{title}\"" + (f" for {self.who_is(instead)}" if instead else "") + " any more, for no day", "What they did with it stays in the list"]

    def stand_in(self, who, by, first, last):
        """by has the roles of who for some days."""
        who = who or self.me
        name, other = self.person(who, "Whoever is away"), self.person(by, "Whoever stands in")
        self.dated(first)
        if who != self.me:
            self.may("ROLES", first)
        if who == by:
            raise Refused("Somebody else has to stand in")
        if by == self.me:
            raise Refused(f"Nobody gives a role to themselves. {name} or somebody else who gives roles has to do it")
        if not first <= last <= first + dt.timedelta(LONGEST):
            raise Refused(f"Somebody can stand in for {LONGEST} days at most. For longer, give them the role")
        roles = self.ask(f"SELECT p.Role_ID, r.Role_Name, p.To_Date, p.From_Date, r.Role_Code FROM CASCADE_Person_Roles p JOIN CASCADE_Roles r ON r.Role_ID = p.Role_ID WHERE p.Employee_ID = {who} AND p.Active = 1 AND p.For_Employee_ID = 0 AND p.From_Date <= '{last}' "
                         f"AND (p.To_Date = '' OR p.To_Date IS NULL OR p.To_Date >= '{first}') ORDER BY p.Person_Role_ID")
        roles = [r[:4] for r in roles if self.both_say(who, r[4])]
        if not roles:
            raise Refused(f"{name} has no role in those days")
        if self.ask(f"SELECT Person_Role_ID FROM CASCADE_Person_Roles WHERE Employee_ID = {by} AND For_Employee_ID = {who} AND Active = 1 AND From_Date <= '{last}' AND To_Date >= '{first}'"):
            raise Refused(f"{other} stands in for {name} on some of those days already")
        if off := self.ask(f"SELECT From_Date, To_Date FROM CASCADE_Leave_Requests WHERE Employee_ID = {by} AND Status = 'APPROVED' AND From_Date <= '{last}' AND To_Date >= '{first}'"):
            raise Refused(f"{other} is off too, from {off[0][0]} to {off[0][1]}")
        warn = self.together(by, set().union(*(self.rights_of(whole(r)) for r, *_ in roles)))
        self.note(note=f"{other} for {name}, until {last}"[:90])
        for r, _t, b, _a in roles:
            self.tell("lend", self.code_of(whole(r)), self.member(by), hours_until(first, min(last, as_day(b)) if b else last), self.member(who))
        self.data.write(self.rows("Person_Roles", [dict(Employee_ID=by, Role_ID=whole(r), From_Date=max(str(first), a), To_Date=min(str(last), b or str(last)), For_Employee_ID=who, By_Employee_ID=self.me, Active=1) for r, _t, b, a in roles]))
        return [f"{other} stands in for {name} from {first} to {last}:", *(f"  {t}" for _r, t, *_ in roles), f"But not for what {name} asks for. It ends by itself", *warn]

    def add_role(self, code, name):
        code, name = typed(code.strip().upper(), "A short name"), typed(name.strip(), "A name")
        if not code or not name or len(code) > 12 or len(name) > 40:
            raise Refused("Write a short name of at most 12 letters, and a name of at most 40")
        if not re.fullmatch(r"[A-Z0-9][A-Z0-9 _-]*", code) or slug(code) in {"person", *(slug(c) for c, in self.ask("SELECT Role_Code FROM CASCADE_Roles WHERE Role_Code <> '" + code + "'"))}:
            raise Refused("Write a short name of letters and figures that is not like another role's")
        if any(code == c or name.upper() == n.upper() for c, n in self.ask("SELECT Role_Code, Role_Name FROM CASCADE_Roles")):
            raise Refused("There is a role with that name already")
        self.dated(self.newest_day())
        self.note(note=name)
        self.tell("add_role", code, name)
        self.data.write(self.rows("Roles", [dict(Role_Code=code, Role_Name=name)]))
        return [f"The role \"{name}\" is there. It may do nothing yet. Add its rights with \"Change what a role may do\""]

    def allow(self, role, right, on):
        """In x64base: the right, and the tables that come with it. The tables first and last, and worked out from what x64base has now: what was cut off half way is finished the next time."""
        if self.house is None:
            return
        name, can = self.house.role(role), self.house.show()[0]
        had, kept = ({x for x in names if (name, self.house.right(x)) in can} for names in (RIGHTS, KEEPS))
        wanted = keeps(had | {right} if on else had - {right})
        for k in sorted(wanted - kept):
            self.tell("allow", role, k)
        self.tell("allow", role, right, on)
        for k in sorted(kept - wanted):
            self.tell("allow", role, k, False)

    def set_limit(self, role, right, amount=None, free=False, away=False):
        """What a role may do, and up to how much."""
        title, usd = self.role(role), lambda v: self.show(v, self.firm()["money"])
        day = self.dated(self.newest_day())
        found = self.ask(f"SELECT Right_Code, Right_Name, Has_Limit FROM CASCADE_Rights WHERE Right_ID = {right}")
        if not found:
            raise Refused("There is no such right")
        code, called, has = found[0][0], found[0][1], num(found[0][2])
        row = self.ask(f"SELECT Role_Right_ID, No_Limit, Limit_Amount FROM CASCADE_Role_Rights WHERE Role_ID = {role} AND Right_ID = {right}")
        short = self.code_of(role)
        both = self.house is not None and (self.house.role(short), self.house.right(code)) in self.house.show()[0]
        was = None if not row or not both else math.inf if num(row[0][1]) or not has else num(row[0][2])
        says = lambda v: "no" if v is None else "yes" if not has else "without a limit" if v == math.inf else f"up to {usd(v)}"  # noqa: E731
        if away + free + (amount is not None) > 1 or has and not (away or free or amount is not None):
            raise Refused("Say one of these: up to how much, without a limit, or not any more")
        if not has and (amount is not None or free):
            raise Refused(f"\"{called}\" has no limit. Leave that empty")
        if amount is not None and not (0 < amount < 1e9 and round(amount, 2) == amount):
            raise Refused("A limit is more than 0. To take the right away, tick \"Not any more\"")
        now = None if away else amount if amount is not None else math.inf
        finish = bool(away and row)             # also when x64base's list has lost the right already: taking it away was cut off, and its tables may be left
        if now == was and not finish:
            raise Refused(f"That is what \"{title}\" has already")
        if (-1 if now is None else now) > (-1 if was is None else was) and self.holds_one(self.me, role, day):
            raise Refused(f"{self.who_is(self.me)} has that role, and nobody gives more to themselves. {self.who_can('ROLES', 0, day, (self.me,))}")
        if code == "ROLES" and now is None:
            self.one_left(lost_role=role)
        holders = [whole(e) for e, in self.ask(f"SELECT DISTINCT p.Employee_ID FROM CASCADE_Person_Roles p JOIN CASCADE_Employees e ON e.Employee_ID = p.Employee_ID WHERE p.Role_ID = {role} AND p.Active = 1 AND e.Status = 'ACTIVE' AND (p.To_Date = '' OR p.To_Date IS NULL OR p.To_Date >= '{day}')")]
        warn = [x for e in holders for x in self.together(e, {code})] if now is not None else []
        self.note(note=f"{title}, {code}: {says(now)}, was {says(was)}"[:90])
        if finish or (now is None) != (was is None):
            self.allow(short, code, now is not None)
        if now is None:
            todo = [(f"DELETE FROM CASCADE_Role_Rights WHERE Role_Right_ID = {whole(row[0][0])}", 1)]
        elif row:
            todo = [(f"UPDATE CASCADE_Role_Rights SET No_Limit = {int(now == math.inf)}, Limit_Amount = {0.0 if now == math.inf else now!r} WHERE Role_Right_ID = {whole(row[0][0])}", 1)]
        else:
            todo = self.rows("Role_Rights", [dict(Role_ID=role, Right_ID=right, No_Limit=int(now == math.inf), Limit_Amount=0.0 if now == math.inf else now)])
        self.data.write(todo)
        return [f"\"{title}\", {called}: {says(now)}, was: {says(was)}", *([f"That is for {', '.join(map(self.who_is, holders))}"] if holders else ["Nobody has this role yet"]), *warn]
