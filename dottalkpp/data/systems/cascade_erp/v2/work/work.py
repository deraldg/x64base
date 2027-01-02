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

No rule is here: each form is a step of scripts/cascade_supply.py, cascade_purchasing.py, cascade_sales.py, cascade_production.py, cascade_materials.py, cascade_people.py, cascade_payroll.py, cascade_scheduling.py, cascade_company.py, cascade_returns.py, cascade_tax.py, cascade_payments.py, cascade_bank.py, cascade_quotes.py, cascade_papers.py or cascade_rights.py. The forms' boxes are in tools/cascade_erp/generate_modules.py.
"""
import csv
import os
import re
import shutil
import sys
from pathlib import Path

ERP = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ERP / "scripts"))
from cascade_rights import ALL_KEPT, KEEPS, LIMITS, PROTECTED, RIGHTS, SIGNED_IN, STEPS, Keyholder, keeps  # noqa: E402  (also puts the kit on the path)
from cascade_pay_rules import week_of  # noqa: E402
from company_kit import app_desk, backup, members  # noqa: E402
from company_kit.app_desk import table, usd  # noqa: E402
from company_kit.steps import Refused  # noqa: E402


class Desk(app_desk.Desk):
    firm, motto, small = "Cascade", "A made-up company, for learning", ""
    free_text = ("NAME", "NUMBER", "FIRST", "LAST", "JOB", "WHY", "FILE", "COURSE", "START", "CODE", "CITY", "TAXNO", "PERMIT", "OFTEN", "NOTE", "THEIRNO", "FOLDER")

    @staticmethod
    def member_list(data):
        return data / "members"

    def __init__(self, office, asked, papers):
        super().__init__(office, asked, papers)
        office.folder = papers.parent / "payroll"       # where files for a payroll service are
        self.room = self.member_list(papers.parent)     # this app's own member list, in x64base's tables
        self.house = self.list_at(self.room, SECRET=self.secrets.get("UIDEF_SECRET", ""))

    def list_at(self, room, **secrets):
        house = members.Members("cascade", os.environ.get("UIDEF_ENGINE", ""), ERP.parents[1], room, secrets)
        self.office.data.beside.append(house)
        return house

    def ask_who(self):
        """x64base says who this is, at every step."""
        if not self.house.there():
            raise Refused("Nobody can sign in yet. Choose \"Set up sign-in\" in the Roles menu first")
        who = re.fullmatch(rf"(?:{re.escape(members.OWNER)}/)?{re.escape(self.house.member('e'))}(\d+)", self.who)
        if who:
            self.house.sign_in(self.who)
            self.look_at_locks()
            self.office.me, self.office.house, self.office.by_owner = int(who[1]), self.house, "/" in self.who

    def look_at_locks(self):
        """The limits count only while x64base keeps the tables they are in, and no step writes to an open copy of the others (PROTECTED in cascade_rights.py)."""
        if not self.locked():
            raise Refused("x64base does not protect all tables of this app yet. Its owner has to sign in to this app once")
        self.none_is_open(self.house, PROTECTED)

    def none_is_open(self, house, tables):
        if found := house.not_protected({self.office.data.dbf / f"CASCADE_{t}.dbf": right for t, right in tables.items()}):
            raise Refused(f"The table {found[0].stem} is not the one that x64base protects, so nobody knows whether what is in it is right. Put it back from a backup")

    def locked(self, mark=ALL_KEPT):
        return (self.house.role("person"), self.house.right(mark)) in self.house.show()[0]

    def lock(self, house):
        """As the owner. What it does last says that all of it is done, so a cut-off one is done again."""
        if (house.role("person"), house.right(SIGNED_IN)) in house.show()[0]:       # an older version protected these. One that is open now was put there by somebody
            self.none_is_open(house, LIMITS)
        for right in (SIGNED_IN, ALL_KEPT, *KEEPS):
            house.add_right(right)
        can = house.show()[0]
        for role in sorted({r for r, _right in can}):
            had, now = ({x for x in names if (role, house.right(x)) in can} for names in (RIGHTS, KEEPS))
            for k in sorted(keeps(had) ^ now):
                house.allow(role.rpartition(".")[2], k, k not in now)
        for table, right in PROTECTED.items():
            house.protect(self.office.data.dbf / f"CASCADE_{table}.dbf", right)
        for right in (SIGNED_IN, ALL_KEPT):
            house.allow("person", right)

    def do(self, form):
        """Nobody does a step that they may not do (cascade_rights.py), and the answer says whose step it was."""
        with open(Path(__file__).with_name("CASCADE_App_Work.csv"), encoding="utf-8", newline="") as f:
            title = next((r["Caption"] for r in csv.DictReader(f) if r["Form_ID"] == form and not r["Field"]), form)
        if form not in STEPS:
            raise Refused(f"Nobody said who may do the step {form}")
        if STEPS[form] is not None:
            self.ask_who()
        self.office.enter(form, title, self.date("DAY") or self.date("FROM" if form in ("TIMEOFF", "SHIFTS", "OFFSHIFT", "STANDIN") else "UNTIL"))
        said = super().do(form)
        if self.office.me is None or STEPS[form] is None or form == "WAITS":
            return said
        return [*said, "", "Done by " + self.office.who_is(self.office.me) + (f", for {self.office.who_is(self.office.stands)}" if self.office.stands else "")]

    def new_one(self, name):
        """A new password, typed twice. Empty when there is none."""
        new = self.secrets.get(name, "")
        if new != self.secrets.get(name + "2", ""):
            raise Refused("The new password is not the same in both boxes. Type it again")
        return members.good_password(new) if new else ""

    def i_am(self, who, day, owner):
        """Signs somebody in: with their password, with a setup code and a new password, or as x64base's owner who acts as them."""
        if not self.house.there():
            raise Refused("Nobody can sign in yet. Choose \"Set up sign-in\" in the Roles menu first")
        new, try_it = self.new_one("NEW"), self.office.data.only_try
        house = self.list_at(self.room, SECRET=self.secrets.get("PASSWORD", ""), NEW=new)
        person = house.member(f"e{who}")
        me, box = f"{members.OWNER}/{person}" if owner else person, "PASSWORD"
        if owner and new:
            raise Refused("The owner's password is not changed here")
        if new and not try_it:
            if not house.redeem(person, self.secrets.get("PASSWORD", "")):
                house.sign_in(person)
                house.new_password(person)
            box = "NEW"
            house.sign_in(person, "NEW")
        elif not new:
            house.sign_in(me)
        if owner and not try_it and not self.locked():      # a list from before x64base protected tables
            house.tell(f"USER AS {members.OWNER}", "acting as", "back to")
            self.lock(house)
            house.sign_in(me)
            self.house = house      # the other one read the list before this
        self.look_at_locks()
        self.office.house = house
        said = self.office.i_am(who, day)
        if try_it:
            return ["Only tried. You are not signed in by this, and no password was changed.", "", *said]
        return [*(["Your new password works from now on", ""] if new else []), *(["You are x64base's owner, and act as somebody else. The step log says so", ""] if owner else []), *said, f"SIGNEDIN {box} {me}"]

    def sign_out(self):
        return ["Nobody is signed in any more", *([] if self.office.data.only_try else ["SIGNEDIN"])]

    def first_time(self, who):
        """Makes the member list beside where it will be, so that a half-made one is never used."""
        if self.house.there():
            raise Refused("It is set up already. Choose \"Sign in\"")
        mine, owners = self.new_one("PASSWORD"), self.new_one("OWNERS")
        if mine == owners:
            raise Refused("Choose another password for the owner than your own")
        new = self.room.with_name("members.new")

        def begin(rights, roles, people, held):
            shutil.rmtree(new, ignore_errors=True)
            new.mkdir(parents=True)
            house = self.list_at(new, NEW=mine, OWNER=owners)
            house.begin(rights, roles)
            for n in people:
                house.add(house.member(f"e{n}"))
            for n, role, hours, instead in sorted(held, key=lambda h: bool(h[3])):
                if instead:
                    house.lend(role, house.member(f"e{n}"), min(hours, members.LONGEST_LOAN), house.member(f"e{instead}"))
                else:
                    house.give(role, house.member(f"e{n}"), hours)
            house.new_password(house.member(f"e{who}"))
            house.close()
            new.rename(self.room)

        said = self.office.first_sign_in(who, begin)
        if not self.office.data.only_try:
            house = self.list_at(self.room, SECRET=owners)
            house.sign_in(members.OWNER)
            self.lock(house)
        return said if self.office.data.only_try else [*said, f"SIGNEDIN PASSWORD {self.house.member(f'e{who}')}"]

    def back_up(self, to):
        """The tables and the member list in one file (company_kit/backup.py). No other step of the app runs meanwhile."""
        data = self.papers.parent
        folder = Path(to) if to else data.parent / "backups"
        if not folder.is_absolute():
            raise Refused("Write the whole path of the folder, from the disk on")
        if self.office.data.only_try:
            return [f"It would save the tables and the member list in {folder}"]
        path, made = backup.take(data, folder, "cascade")
        self.office.note(paper=path.name[:24], note=f"{made['tables']} tables")
        self.office.data.write(self.office.rows("Step_Log", self.office.log_rows("")))      # after it, so the log in the backup does not know it
        return [f"Saved in {path}", backup.in_words(made), "It holds everybody's pay and the hashes of the passwords, so keep it where nobody else can look. Putting it back: the README, \"Backing up\""]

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

    def those(self, *names):
        """The rows that several boxes hold."""
        return [n for n in map(self.key, names) if n is not None]

    def amount(self, name):
        found = self.number(name)
        if found is None:
            raise Refused("Say how much")
        return found

    def slip(self, n):
        """A pay slip as a page to print, and its lines here."""
        head, lines, filing = self.office.slip_of(n)
        hours = lambda x: f"{x['hours']:,.2f}" if x["hours"] else ""  # noqa: E731
        row = lambda x: (x["text"] + (f", on {x['for']}" if x["for"] else ""), f"{x['rule']['name']} ({x['rule']['law'].capitalize()})" if x["rule"] and x["kind"] == "PREMIUM" else "", hours(x), f"{x['rate']:,.2f}" if x["kind"] in ("WORK", "PREMIUM", "OFF") else "", usd(x["amount"]))  # noqa: E731
        part = lambda *kinds: [row(x) for x in lines if x["kind"] in kinds]  # noqa: E731
        pays, held, top = part("WORK", "PREMIUM", "SALARY", "OFF", "SVC WORK"), part("HELD", "SVC HELD"), part("COMPANY", "SVC COMPANY")
        cut = lambda rows: [(a, e) for a, _b, _c, _d, e in rows]  # noqa: E731
        name = f"{head['given']} {head['family']}"
        state = "" if head["state"] == "PAID" else "<p><b>Not paid yet. It can still change.</b>"
        body = (f"<p>{app_desk.html.escape(name)}, {app_desk.html.escape(head['job'])}<br>{head['first']} to {head['last']}, payday {head['payday']}<br>Taxes as {filing['filing'].lower()}, Oregon allowances: {filing['allowances']}</p>{state}"
                "<h2>Pay</h2>" + table(("What", "Why", "Hours", "Rate", "Dollars"), [*pays, ("Pay before taxes", "", "", "", usd(float(head["gross"])))])
                + "<h2>Held back</h2>" + table(("What", "Dollars"), [*cut(held), ("To take home", usd(float(head["net"])))]) + "<h2>What the company pays on top</h2>" + table(("What", "Dollars"), cut(top)))
        self.page(f"slip-{head['no']}", f"Pay slip {head['no']}", body, "Cascade is a made-up company, and this is not a real pay slip. Not tax advice.")
        return [f"{name}, {head['first']} to {head['last']}: {usd(float(head['gross']))}, and {usd(float(head['net']))} to take home", *(f"  {a}{': ' + c + ' hours' if c else ''}{' at ' + d if c and d else ''}, {e}" for a, _b, c, d, e in pays),
                "Held back:", *(f"  {a}: {e}" for a, e in cut(held))]

    def week(self, day, lines):
        """The calendar of a week as a page, and what a step says of it. A step that is only tried is drawn as it would be."""
        sunday, got = week_of(day), getattr(self.office, "shown", None)
        self.page(f"calendar-{sunday}", f"The week of {sunday}", self.office.week_page(day, got, getattr(self.office, "marked", None)), "Cascade is a made-up company.")
        return lines

    def jobs(self, lines):
        return self.week(self.date("DAY") or self.office.shown["start"], lines)

    def prices(self):
        """{item: the price somebody agreed}, from the boxes beside the goods."""
        out = {}
        for i in "123":
            if (price := self.number(f"PRICE{i}")) is not None:
                if not self[f"PART{i}"]:
                    raise Refused(f"Say what the price of {price:,g} is for, and how many")
                out[int(float(self[f"PART{i}"]))] = price
        return out

    def print_out(self, kind, n):
        """A paper for a customer, as a page to print."""
        name, title, body, self.firm, self.motto, what = self.office.paper(kind, n)
        self.page(name, title, body, what)
        return [f"{title} is open as a page. Print it from there, or save it as a PDF"]

    def printed(self, lines):
        """What a step said, and the paper it just wrote. A step that is only tried has none."""
        kind, n = self.office.to_print or ("", 0)
        return [*lines, "", *self.print_out(kind, n)] if n and not self.office.data.only_try else lines

    def chosen(self, **papers):
        some = [(kind, n) for kind, n in papers.items() if n is not None]
        if len(some) != 1:
            raise Refused("Choose one: a quote, an invoice or a packing slip")
        return some[0]

    def steps(self, _today):
        do = self.office
        return {
            "PLAN": lambda: do.plan(self.need("FORECAST", "forecast"), self.date("DAY"), self.number("AHEAD"), self["NAME"]),
            "ORDER": lambda: do.order(self.need("PLANNED", "planned order"), self.date("DAY")),
            "SEND": lambda: do.send(self.need("FROM", "warehouse they leave"), self.need("TO", "warehouse they go to"), self.some(),
                                    self.day_of("DAY"), self.date("ARRIVE"), self.key("CARRIER"), self.number("FREIGHT")),
            "REQUEST": lambda: do.request(self.key("WHO", do.me), self.some(), self.day_of("DAY"), self.date("NEEDED"), self.key("FIRM")),
            "APPROVE": lambda: do.approve(self.need("REQUEST", "request"), do.me, self.date("DAY")),
            "RECEIVE": lambda: do.receive(self.need("LINE", "line of an order"), self.number("QTY"), self.number("REJECTED", 0.0), self.key("INSPECTOR"), self.key("PLACE"), self.date("DAY")),
            "INVOICE": lambda: do.invoice(self.need("PO", "order"), self["NUMBER"], self.amount("AMOUNT"), self.day_of("DAY")),
            "PAY": lambda: do.pay(self.need("INVOICE", "invoice"), self.number("AMOUNT"), self["METHOD"], self["NUMBER"], self.date("DAY"), bool(self["ANYWAY"])),
            "QUOTE": lambda: self.printed(do.quote(self.key("CUSTOMER"), self.some(), self.prices(), self.day_of("DAY"), self.date("UNTIL"), self.key("REP"), self.key("FIRM"), self.key("OLD"), self["NOTE"], bool(self["ANYWAY"]))),
            "QUOTEYES": lambda: do.said_yes(self.need("QUOTE", "quote"), [self.number(f"TAKE{i}") for i in "123"], self.day_of("DAY"), self.date("WANTED"), self["THEIRNO"], bool(self["ANYWAY"])),
            "QUOTENO": lambda: do.said_no(self.need("QUOTE", "quote"), self.need("WHY", "reason"), self.day_of("DAY")),
            "PRINT": lambda: self.print_out(*self.chosen(quote=self.key("QUOTE"), invoice=self.key("INVOICE"), shipment=self.key("SHIPMENT"))),
            "SELL": lambda: do.sell(self.need("CUSTOMER", "customer"), self.some(), self.day_of("DAY"), self.date("WANTED"), self.key("REP"), bool(self["ANYWAY"]), self.key("FIRM"), self["THEIRNO"]),
            "SHIP": lambda: self.printed(do.ship(self.need("ORDER", "order"), self.key("LINE"), self.number("QTY"), self.key("PLACE"), self.key("CARRIER"), self["NUMBER"], self.date("DAY"))),
            "BILL": lambda: self.printed(do.bill(self.need("ORDER", "order"), self.date("DAY"))),
            "PAID": lambda: do.paid(self.need("INVOICE", "invoice"), self.number("AMOUNT"), self["METHOD"], self["NUMBER"], self.date("DAY")),
            "RUN": lambda: do.run(self.need("ITEM", "item"), self.number("QTY", 0.0), self.day_of("DAY"), self.date("READY"), self.key("SALE")),
            "PARTS": lambda: do.give(self.need("ORDER", "work order"), self.key("PLACE"), self.date("DAY")),
            "WORKED": lambda: do.worked(self.need("STEP", "step"), self.need("WHO", "person did it"), self.number("HOURS", 0.0), self.number("GOOD", 0.0), self.number("SCRAP", 0.0), self.day_of("DAY")),
            "MADE": lambda: do.made(self.need("ORDER", "work order"), self.number("GOOD"), self.number("SCRAP"), self.key("PLACE"), self.date("DAY")),
            "COUNT": lambda: do.count(self.need("PLACE", "warehouse"), self.day_of("DAY")),
            "COUNTED": lambda: do.counted(self.need("COUNT", "count"), self.key("LINE"), self.key("ITEM"), self.key("BIN"), self.amount("QTY"), self.need("WHO", "person counted"), self.key("WHY"), self.date("DAY")),
            "FINISH": lambda: do.finish(self.need("COUNT", "count"), do.me, bool(self["LEAVE"]), self.date("DAY")),
            "ADJUST": lambda: do.adjust(self.need("ITEM", "item"), self.key("PLACE"), self.key("SPOT"), self.amount("CHANGE"), self.need("WHY", "reason"), do.me, self.day_of("DAY")),
            "PUTAWAY": lambda: do.put_away(self.need("ITEM", "item"), self.key("PLACE"), self.number("QTY"), self.key("BIN"), self.key("LOT"), self["NUMBER"], self.date("MADE"), self.date("EXPIRES"), self.day_of("DAY")),
            "MOVE": lambda: do.move(self.need("SPOT", "goods"), self.need("BIN", "bin"), self.number("QTY"), self.day_of("DAY")),
            "HOLD": lambda: do.hold(self.need("LOT", "lot"), bool(self["RELEASE"])),
            "HIRE": lambda: do.hire(self["FIRST"], self["LAST"], self.need("DEPT", "department"), self["JOB"], self["KIND"], self.amount("RATE"), self["FILING"], self.number("ALLOW", 0.0), self.key("BOSS"), do.me, self.day_of("DAY")),
            "CHANGE": lambda: do.change(self.need("WHO", "person"), self.day_of("DAY"), self["JOB"], self.key("DEPT"), self.key("BOSS"), self.number("RATE"), self["KIND"], self["FILING"], self.number("ALLOW"), self["WHY"], do.me),
            "TIMEOFF": lambda: do.time_off(self.need("WHO", "person"), self["KIND"], self.day_of("FROM"), self.date("TO"), self.number("HOURS", 8.0), do.me, bool(self["ANYWAY"])),
            "HOURS": lambda: do.hours(self.need("WHO", "person"), self.day_of("DAY"), self.amount("HOURS"), self.key("CARD")),
            "TIMEOK": lambda: do.approve_time(do.me, self.day_of("UNTIL"), self.key("WHO")),
            "LEFT": lambda: do.leave(self.need("WHO", "person"), self.day_of("DAY"), self["WHY"], self.key("BOSS"), do.me),
            "PAYWORK": lambda: do.work_out(self.need("PERIOD", "period"), bool(self["SKIP"])),
            "HOURSOUT": lambda: do.hours_out(self.need("PERIOD", "period"), self.need("SERVICE", "service")),
            "RESULTS": lambda: do.results(self.need("PERIOD", "period"), self["FILE"]),
            "PAYDAY": lambda: do.pay_people(self.need("PERIOD", "period"), do.me, bool(self["ANYWAY"])),
            "PAYTAX": lambda: do.pay_tax(self.need("TAX", "tax"), self.date("DAY")),
            "SLIP": lambda: self.slip(self.need("SLIP", "slip")),
            "JOBS": lambda: self.jobs(do.schedule(self.day_of("DAY"))),
            "MOVEJOB": lambda: self.jobs(do.move_job(self.need("STEP", "step"), self.date("DAY"), self["START"], bool(self["BACK"]))),
            "SHIFTS": lambda: do.plan_shifts(self.need("WHO", "person"), self.need("CENTER", "work center"), self.day_of("FROM"), self.date("TO"), self["START"], self.number("HOURS", 8.0), bool(self["AGREED"])),
            "OFFSHIFT": lambda: do.take_off(self.need("WHO", "person"), self.day_of("FROM"), self.date("TO"), self.key("CENTER")),
            "COPYWEEK": lambda: do.copy_week(self.day_of("DAY"), self.day_of("TO")),
            "TRAINED": lambda: do.trained(self.need("WHO", "person"), self["COURSE"], self.need("CENTER", "work center"), self.day_of("DAY"), self.date("UNTIL")),
            "CALENDAR": lambda: self.week(self.day_of("DAY"), [f"The week of {week_of(self.day_of('DAY'))} is open as a page"]),
            "COMPANY": lambda: do.add_company(self["CODE"], self["NAME"], self.need("CURRENCY", "currency"), self["TAXNO"]),
            "SITE": lambda: do.add_site(self.need("FIRM", "company"), self["CODE"], self["NAME"], self["CITY"]),
            "STORE": lambda: do.add_warehouse(self.need("SITE", "site"), self["CODE"], self["NAME"], self.key("WHO")),
            "RATE": lambda: do.add_rate(self.need("CURRENCY", "currency"), self.day_of("DAY"), self.amount("RATE"), bool(self["ANYWAY"])),
            "RATES": lambda: do.bring_rates(self["FILE"], self.date("DAY"), bool(self["ANYWAY"])),
            "MONEY": lambda: do.use_money(self.key("CUSTOMER"), self.key("VENDOR"), self.need("CURRENCY", "currency"), self.day_of("DAY")),
            "AGREE": lambda: do.agree(self.some(), self.need("WHY", "reason"), self.day_of("DAY"), bool(self["INSTEAD"])),
            "BACK": lambda: do.came_back(self.need("LINE", "goods"), self.number("QTY"), self.number("GOOD", 0.0), self.number("SCRAP", 0.0), self.need("WHO", "person looked at them"), self.key("PLACE"), self.key("LOT"), self.date("DAY"), bool(self["LAST"])),
            "CREDIT": lambda: do.credit(self.key("RETURN"), self.key("ORDER"), self.number("AMOUNT"), self.number("FEE"), self["WHY"], do.me, self.date("DAY")),
            "USECREDIT": lambda: do.use_credit("customer", self.need("CREDIT", "credit"), self.key("INVOICE"), self.number("AMOUNT"), self["METHOD"], self["NUMBER"], self.day_of("DAY")),
            "SENDBACK": lambda: do.send_back(self.need("LINE", "line of an order"), self.number("QTY"), bool(self["REJECTED"]), self.key("SPOT"), self.key("PLACE"), self.need("WHY", "reason"), bool(self["INSTEAD"]), self.day_of("DAY")),
            "VCREDIT": lambda: do.vendor_credit(self.need("PO", "order"), self.key("RETURN"), self["NUMBER"], self.amount("AMOUNT"), self.day_of("DAY")),
            "VUSE": lambda: do.use_credit("vendor", self.need("CREDIT", "credit"), self.key("INVOICE"), self.number("AMOUNT"), self["METHOD"], self["NUMBER"], self.day_of("DAY")),
            "PAIDMANY": lambda: do.paid_many(self.need("CUSTOMER", "customer"), self.those("BILL1", "BILL2", "BILL3"), self.number("AMOUNT"), self["METHOD"], self["NUMBER"], self.day_of("DAY"), bool(self["KEEP"]), self.key("FIRM"), self.number("BANKAMT")),
            "KEPT": lambda: do.use_kept(self.need("KEPT", "money"), self.key("INVOICE"), self.number("AMOUNT"), self["METHOD"], self["NUMBER"], self.day_of("DAY")),
            "PAYMANY": lambda: do.pay_many(self.need("VENDOR", "vendor"), self.those("BILL1", "BILL2", "BILL3"), self.date("UNTIL"), self["METHOD"], self["NUMBER"], self.date("DAY"), bool(self["ANYWAY"]), self.key("FIRM"), self.number("BANKAMT")),
            "COLLECT": lambda: do.start_collecting(self.need("OFFICE", "tax office"), self.key("FIRM"), self.day_of("DAY"), self["NUMBER"], self["OFTEN"]),
            "TAXED": lambda: do.tax_customer(self.need("CUSTOMER", "customer"), self.key("AREA"), self["PERMIT"], self.date("UNTIL"), bool(self["EXEMPT"])),
            "TAXRATE": lambda: do.tax_rate(self.need("AREA", "area"), self["TAX"], self.number("RATE"), self.date("DAY"), self.date("UNTIL")),
            "TAXOVER": lambda: do.pay_sales_tax(self.need("OFFICE", "tax office"), self.key("FIRM"), self.day_of("UNTIL"), self.date("DAY")),
            "STATEMENT": lambda: do.statement(self.need("ACCOUNT", "account"), self["FILE"], self.number("END"), self.date("DAY")),
            "MATCHALL": lambda: do.match_all(self.need("ACCOUNT", "account")),
            "BANKLINE": lambda: do.what_it_is(self.need("LINE", "line"), self.key("CUSTOMER"), self.key("VENDOR"), self.those("BILL1", "BILL2") if self["CUSTOMER"] else self.those("DUE1", "DUE2"), self.number("AMOUNT"), self["KIND"], "", bool(self["KEEP"]), bool(self["ANYWAY"])),
            "BYHAND": lambda: do.by_hand(self.need("LINE", "line"), self.those("ENTRY1", "ENTRY2", "ENTRY3"), self["KIND"], bool(self["ANYWAY"])),
            "UNMATCH": lambda: do.undo_match(self.need("LINE", "line")),
            "BANKDONE": lambda: do.finish_statement(self.need("STATEMENT", "statement"), self.date("DAY")),
            "ARRIVED": lambda: do.arrived(self.need("TRANSFER", "transfer"), self.date("DAY")),
            "WHOAMI": lambda: self.i_am(self.need("WHO", "person you are"), self.date("DAY"), bool(self["OWNER"])),
            "MEMBERS": lambda: self.first_time(self.need("WHO", "person you are")),
            "SIGNOUT": lambda: self.sign_out(),
            "SIGNIN": lambda: do.sign_in_for(self.need("WHO", "person gets it")),
            "WAITS": lambda: do.waits(self.date("DAY")),
            "GIVEROLE": lambda: do.give_role(self.need("WHO", "person gets it"), self.need("ROLE", "role"), self.day_of("DAY"), self.date("UNTIL")),
            "TAKEROLE": lambda: do.take_role(self.need("HELD", "role, and whose")),
            "STANDIN": lambda: do.stand_in(self.key("WHO"), self.need("OTHER", "person stands in"), self.day_of("FROM"), self.day_of("TO")),
            "BACKUP": lambda: self.back_up(self["FOLDER"]),
            "ROLE": lambda: do.add_role(self["CODE"], self["NAME"]),
            "LIMIT": lambda: do.set_limit(self.need("ROLE", "role"), self.need("RIGHT", "right"), self.number("AMOUNT"), bool(self["FREE"]), bool(self["AWAY"])),
        }


if __name__ == "__main__":
    raise SystemExit(app_desk.main(Desk, Keyholder, ERP.parents[1]))
