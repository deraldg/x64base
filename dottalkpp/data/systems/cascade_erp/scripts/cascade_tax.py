#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: tool
# owns: the rules of Cascade V2's sales tax: where we collect it, what a sale is taxed, why not, and paying it over
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: cascade_sales.py; cascade_returns.py; systems/cascade_erp/v2/work/work.py; gui/uidef/cascade_money_test.py
"""Cascade V2's sales tax. Cascade is in Oregon, which has none, so what is taxed is where the customer is. The rules:

  AN AREA     is a place with its own rates, such as Seattle. Each customer is in one. Each of its rates goes to one office: both of Seattle's to Washington,
              and in British Columbia one to Canada and one to the province.
  WE COLLECT  only for an office we are registered with, from a day on, company by company. Until then a sale there has no tax, and is counted: an office
              has a limit, and who sells more than that there must register. An invoice says how near that is.
  A RATE      is the newest one of the invoice's day. An area says until when somebody looked its rates up. After that day no tax is worked out until
              somebody looks again, and an old rate is never used in silence.
  NOT TAXED   is who is exempt, and who buys to sell again and gave us a permit that is still good. Not every tax lets a reseller off: Canada's does not.
  EACH LINE   of tax says its rate, or why there is none. An order has an estimate, and the invoice works it out again on its own day.
  A CREDIT    takes back its share of the tax of its order's invoices, at the rates those had. What we keep of the goods keeps its tax.
  PAID OVER   for one office and company, for all days until one. An invoice that is written later for a day in a period that is paid goes in the next one.

What one office gets of an invoice is rounded once, and not rate by rate. This is no tax advice: an accountant must confirm the rates and the rules.
"""
from __future__ import annotations

import calendar
import datetime as dt

from cascade_books import Step, typed
from cascade_money import rounded
from cascade_places import num, whole
from company_kit.steps import Refused, as_day, literal

NEAR = 0.8                                  # how much of an office's limit is near it


class Taxes:
    """It needs self.ask and what Supply, Money and Office have."""
    T = [f"CASCADE_{t}" for t in ("Tax_Offices", "Tax_Areas", "Tax_Rates", "Tax_Permits", "Tax_Lines", "Tax_Returns")]

    # ---- what a sale is taxed
    def office_of(self, n):
        found = self.ask(f"SELECT Office_Name, Limit_Amount, Limit_Per, Currency_ID, Due_Day FROM CASCADE_Tax_Offices WHERE Tax_Office_ID = {n}")
        if not found:
            raise Refused("There is no such tax office")
        return dict(id=n, name=found[0][0], limit=num(found[0][1]), per=found[0][2], money=whole(found[0][3]), due=whole(found[0][4]) or 0)

    def permits(self, firm):
        """{office: the first day a company collects for it}"""
        return {whole(o): as_day(d) for o, d in self.ask(f"SELECT Tax_Office_ID, From_Date FROM CASCADE_Tax_Permits WHERE Company_ID = {firm['id']}")}

    def taxes_of(self, customer, firm, day):
        """(the area's name, [each tax of it, and why it is not asked]) for a sale of a day."""
        area, exempt, permit, until = self.ask(f"SELECT Tax_Area_ID, Tax_Exempt, Permit_Number, Permit_Until FROM CASCADE_Customers WHERE Customer_ID = {customer}")[0]
        mine, area = self.permits(firm), whole(area)
        if not area:
            if mine:
                raise Refused("Nobody said where this customer is taxed. Do that first, in Bank and sales tax: Say how a customer is taxed")
            return "", []
        name, looked = self.ask(f"SELECT Area_Name, Checked_Until FROM CASCADE_Tax_Areas WHERE Tax_Area_ID = {area}")[0]
        newest = {}
        for n, office, tax, rate, resale, _from in self.ask(f"SELECT Tax_Rate_ID, Tax_Office_ID, Tax_Name, Rate, Resale_Free, From_Date FROM CASCADE_Tax_Rates WHERE Tax_Area_ID = {area} AND From_Date <= '{day}' ORDER BY From_Date, Tax_Rate_ID"):
            newest[tax] = dict(id=whole(n), office=whole(office), name=tax, rate=num(rate), resale=bool(num(resale)), area=area)
        for t in newest.values():
            if t["office"] not in mine or day < mine[t["office"]]:
                t["why"] = f"{firm['name']} does not collect it"
            elif num(exempt):
                t["why"] = "The customer is exempt"
            elif permit and t["resale"] and (not until or str(day) <= until):
                t["why"] = f"Buys to sell again, permit {permit}"
            else:
                t["why"] = ""
                if looked and str(day) > looked:
                    raise Refused(f"The tax rates of {name} were looked up until {looked}. Look whether they changed, and say so in Bank and sales tax: Write down a tax rate")
        return name, sorted(newest.values(), key=lambda t: (t["office"], t["id"]))

    def tax_rows(self, taxes, amount, money, rate, firm, day):
        """(the tax of an amount, the same in the books, a row for each tax) in the amount's own money."""
        decimals, rows = self.coin(money)["decimals"], []
        for office in dict.fromkeys(t["office"] for t in taxes):
            some = [t for t in taxes if t["office"] == office]
            left = rounded(amount * sum(t["rate"] for t in some if not t["why"]) / 100, decimals)
            last = [t for t in some if not t["why"]][-1:]
            for t in some:
                tax = 0.0 if t["why"] else left if t is last[0] else min(left, rounded(amount * t["rate"] / 100, decimals))
                left = round(left - tax, 2)
                base = 0.0 if t["why"] else amount
                rows.append(dict(Tax_Office_ID=office, Tax_Area_ID=t["area"], Tax_Rate_ID=t["id"], Tax_Name=t["name"], Rate=t["rate"], Tax_Date=str(day), Goods_Amount=amount, Taxed_Amount=base, Tax_Amount=tax, Company_ID=firm["id"],
                                 Books_Goods=self.worth(amount, money, rate, firm), Books_Taxed=self.worth(base, money, rate, firm), Books_Tax=self.worth(tax, money, rate, firm), Why=t["why"], Tax_Return_ID=0))
        return *(round(sum(r[f] for r in rows), 2) for f in ("Tax_Amount", "Books_Tax")), rows

    def tax_said(self, area, rows, money):
        """What is taxed, or why not, as lines to read."""
        said = [f"  {r['Tax_Name']}, {r['Rate']:g} %: {self.show(r['Tax_Amount'], money)}" for r in rows if not r["Why"]]
        for why in dict.fromkeys(r["Why"] for r in rows if r["Why"]):
            said.append(f"  No tax of {', '.join(r['Tax_Name'] for r in rows if r['Why'] == why)}: {why[:1].lower() + why[1:] if why[:4] in ('The ', 'Buys') else why}")
        return [f"Sales tax in {area}:", *said] if said else []

    def tax_back(self, order, goods, before, money, rate, firm, day):
        """The same for a credit: what it takes back of its order's tax. goods: the credit before tax; before: what was invoiced and not given back until now, before tax."""
        got, decimals = {}, self.coin(money)["decimals"]
        for source in ("t JOIN CASCADE_AR_Invoices p ON p.AR_Invoice_ID = t.AR_Invoice_ID WHERE", "t JOIN CASCADE_Customer_Credits p ON p.Credit_ID = t.Credit_ID WHERE"):
            for n, office, area, name, pct, why, base, taxed, tax in self.ask("SELECT t.Tax_Rate_ID, t.Tax_Office_ID, t.Tax_Area_ID, t.Tax_Name, t.Rate, t.Why, t.Goods_Amount, t.Taxed_Amount, t.Tax_Amount FROM CASCADE_Tax_Lines "
                                                                              f"{source} p.SO_ID = {order} AND p.Status <> 'DRAFT' ORDER BY t.Tax_Line_ID"):
                at = got.setdefault((whole(n), why or ""), dict(office=whole(office), area=whole(area), name=name, rate=num(pct), sums=[0.0, 0.0, 0.0]))
                at["sums"] = [round(a + num(b), 2) for a, b in zip(at["sums"], (base, taxed, tax))]
        rows = []
        for (n, why), at in got.items():
            base, taxed, tax = at["sums"] if goods == before else [rounded(v * goods / before, decimals) for v in at["sums"]]
            if base or tax:
                rows.append(dict(Tax_Office_ID=at["office"], Tax_Area_ID=at["area"], Tax_Rate_ID=n, Tax_Name=at["name"], Rate=at["rate"], Tax_Date=str(day), Goods_Amount=-base, Taxed_Amount=-taxed, Tax_Amount=-tax, Company_ID=firm["id"],
                                 Books_Goods=-self.worth(base, money, rate, firm), Books_Taxed=-self.worth(taxed, money, rate, firm), Books_Tax=-self.worth(tax, money, rate, firm), Why=why, Tax_Return_ID=0))
        return *(round(-sum(r[f] for r in rows), 2) for f in ("Tax_Amount", "Books_Tax")), rows

    # ---- how near a limit we are
    def sold_there(self, office, firm, day):
        """What a company sold in an office's area in the time that the office's limit is for, in the office's money."""
        papers = {(whole(a) or 0, whole(c) or 0): (as_day(d), num(v)) for a, c, d, v in self.ask(
            f"SELECT AR_Invoice_ID, Credit_ID, Tax_Date, Books_Goods FROM CASCADE_Tax_Lines WHERE Tax_Office_ID = {office['id']} AND Company_ID = {firm['id']}")}      # a paper has a line for each tax, and counts once
        if office["per"] == "YEAR":         # the calendar year, or the one before it
            total = max(sum(v for d, v in papers.values() if d.year == y) for y in (day.year, day.year - 1))
        else:
            total = sum(v for d, v in papers.values() if day - dt.timedelta(365) < d <= day)
        return self.worth(total, firm["money"], self.rate(firm["money"], dict(money=office["money"]), day), dict(money=office["money"]))

    def limit_said(self, rows, firm, day, more):
        """A line for each office we do not collect for, with what we sold there. more: this sale, in the books' money."""
        out, mine = [], self.permits(firm)
        for n in dict.fromkeys(r["Tax_Office_ID"] for r in rows):
            office = self.office_of(n)
            if n in mine or not office["limit"]:
                continue
            try:
                sold = self.sold_there(office, firm, day) + self.worth(more, firm["money"], self.rate(firm["money"], dict(money=office["money"]), day), dict(money=office["money"]))
            except Refused:                 # no rate between the two: the sale must not wait for that
                out.append(f"Nobody can say how near the limit of {office['name']} this is, without a newer exchange rate")
                continue
            text = f"{self.show(sold, office['money'])} sold there in {'a year' if office['per'] == 'YEAR' else '12 months'}, and from {self.show(office['limit'], office['money'])} on we must collect for {office['name']}"
            out.append(text if sold < NEAR * office["limit"] else ("NEAR THE LIMIT: " if sold < office["limit"] else "OVER THE LIMIT, so register there now: ") + text)
        return out

    # ---- its forms
    def start_collecting(self, office, company, day, number, often):
        office, firm = self.office_of(office), self.firm(company)
        number, often = typed(number.strip(), "The number they gave us"), often.strip().upper() or "MONTHLY"
        if often not in ("MONTHLY", "QUARTERLY"):
            raise Refused("It is paid over MONTHLY or QUARTERLY")
        if len(number) > 20:
            raise Refused("The number they gave us can be 20 letters long")
        if office["id"] in self.permits(firm):
            raise Refused(f"{firm['name']} collects for {office['name']} already")
        late = self.ask(f"SELECT MAX(Tax_Date) FROM CASCADE_Tax_Lines WHERE Tax_Office_ID = {office['id']} AND Company_ID = {firm['id']} AND Tax_Date >= '{day}'")[0][0]
        self.dated(day)
        self.data.write(self.rows("Tax_Permits", [dict(Company_ID=firm["id"], Tax_Office_ID=office["id"], From_Date=str(day), Permit_Number=number, How_Often=often)]))
        said = [f"{firm['name']} collects sales tax for {office['name']} from {day} on, and pays it over {often.lower()}"]
        if late:
            said.append(f"Look at the invoices from {day} to {late}: they went out without this tax, and do not change")
        return said

    def tax_customer(self, customer, area, permit, until, exempt):
        found = self.ask(f"SELECT Customer_Name, Tax_Area_ID, Permit_Number, Permit_Until, Tax_Exempt FROM CASCADE_Customers WHERE Customer_ID = {customer}")
        if not found:
            raise Refused("There is no such customer")
        name, was, *_ = found[0]
        area, permit = area or whole(was), typed(permit.strip(), "The permit")
        where = self.ask(f"SELECT Area_Name FROM CASCADE_Tax_Areas WHERE Tax_Area_ID = {area or 0}")
        if not where:
            raise Refused("Say which area the customer is in")
        if len(permit) > 20:
            raise Refused("The permit's number can be 20 letters long")
        if until and not permit:
            raise Refused("Say which permit is good until then")
        self.dated(None)
        self.data.write([(f"UPDATE CASCADE_Customers SET Tax_Area_ID = {area}, Permit_Number = {literal(permit)}, Permit_Until = {literal(str(until or ''))}, Tax_Exempt = {int(exempt)} WHERE Customer_ID = {customer}", 1)])
        free = [n for n, r in self.ask(f"SELECT Tax_Name, Resale_Free FROM CASCADE_Tax_Rates WHERE Tax_Area_ID = {area} ORDER BY Tax_Rate_ID") if not num(r)]
        said = [f"{name} is taxed in {where[0][0]}"]
        if exempt:
            said.append("They are exempt, so they pay no sales tax. Keep the paper that says so")
        if permit:
            said.append(f"They buy to sell again, with permit {permit}" + (f", good until {until}. After that day they are taxed" if until else ". Nobody said until when it is good"))
            if free:
                said.append(f"{', '.join(dict.fromkeys(free))} is asked all the same")
        return said

    def tax_rate(self, area, name, rate, day, until):
        found = self.ask(f"SELECT Area_Name, Checked_Until FROM CASCADE_Tax_Areas WHERE Tax_Area_ID = {area}")
        if not found:
            raise Refused("There is no such area")
        where, looked = found[0]
        todo, said, name = [], [], typed(name.strip(), "The name of the tax")
        if (rate is None) != (not name) or (rate is not None and day is None):
            raise Refused("For a new rate say which tax, how much, and from when. Leave all three empty when nothing changed")
        if rate is not None:
            old = self.ask(f"SELECT Tax_Rate_ID, Tax_Office_ID, Rate, Resale_Free, From_Date FROM CASCADE_Tax_Rates WHERE Tax_Area_ID = {area} AND Tax_Name = {literal(name)} ORDER BY From_Date DESC, Tax_Rate_ID DESC")
            if not old:
                raise Refused(f"{where} has no tax called {name}. Choose one that is there")
            if not 0 <= rate <= 30 or round(rate, 4) != rate:
                raise Refused("A rate is a percent, such as 6.5")
            if str(day) <= old[0][4]:
                raise Refused(f"{name} has a rate from {old[0][4]} already, and the new one must be from a later day")
            last = self.ask(f"SELECT MAX(Tax_Date) FROM CASCADE_Tax_Lines WHERE Tax_Area_ID = {area} AND Tax_Name = {literal(name)} AND Tax_Date >= '{day}' AND Tax_Amount > 0")[0][0]
            todo += self.rows("Tax_Rates", [dict(Tax_Area_ID=area, Tax_Office_ID=whole(old[0][1]), Tax_Name=name, Rate=rate, Resale_Free=int(num(old[0][3])), From_Date=str(day), Source="Written down by hand")])
            said.append(f"{name} is {rate:g} % from {day} on, and was {num(old[0][2]):g} %")
            if last:
                said.append(f"Look at the invoices from {day} to {last}: they have the old rate, and do not change")
        if until is not None:
            if looked and str(until) <= looked:
                raise Refused(f"Its rates were looked up until {looked} already")
            todo.append((f"UPDATE CASCADE_Tax_Areas SET Checked_Until = '{until}' WHERE Tax_Area_ID = {area}", 1))
            said.append(f"The rates of {where} are good until {until}. After that day somebody must look again")
        if not todo:
            raise Refused("Say a new rate, or until when you looked the rates up")
        self.dated(None)
        self.data.write(todo)
        return said

    def due_day(self, office, until):
        """When tax must be there: a day of the next month, or its last one. Not on a weekend. It knows no holidays."""
        year, month = until.year + until.month // 12, until.month % 12 + 1
        last = calendar.monthrange(year, month)[1]
        day = dt.date(year, month, min(office["due"] or last, last))
        return day + dt.timedelta({5: 2, 6: 1}.get(day.weekday(), 0))

    def pay_sales_tax(self, office, company, until, day=None):
        office, firm = self.office_of(office), self.firm(company)
        start = self.permits(firm).get(office["id"])
        if start is None:
            raise Refused(f"{firm['name']} does not collect for {office['name']}")
        before = self.ask(f"SELECT MAX(To_Date) FROM CASCADE_Tax_Returns WHERE Tax_Office_ID = {office['id']} AND Company_ID = {firm['id']} AND Status = 'PAID'")[0][0]
        first = as_day(before) + dt.timedelta(1) if before else start
        if until < first:
            raise Refused(f"{office['name']} is paid until {before}" if before else f"{firm['name']} collects for {office['name']} from {start} on")
        due = self.due_day(office, until)
        day = self.dated(day or due)
        if day <= until:
            raise Refused(f"The days until {until} are not over on {day}")
        rows = self.ask("SELECT Tax_Line_ID, AR_Invoice_ID, Credit_ID, Tax_Area_ID, Tax_Name, Rate, Tax_Date, Books_Goods, Books_Taxed, Books_Tax, Tax_Return_ID FROM CASCADE_Tax_Lines "
                        f"WHERE Tax_Office_ID = {office['id']} AND Company_ID = {firm['id']} AND Tax_Return_ID = 0 AND Tax_Date >= '{start}' AND Tax_Date <= '{until}' ORDER BY Tax_Line_ID")
        places, papers, each = {whole(n): a for n, a in self.ask("SELECT Tax_Area_ID, Area_Name FROM CASCADE_Tax_Areas")}, {}, {}
        for _n, a, c, area, name, rate, _d, goods, taxed, tax, _r in rows:
            at = papers.setdefault((whole(a) or 0, whole(c) or 0), [0.0, 0.0])
            at[0], at[1] = num(goods), max(at[1], num(taxed), key=abs)
            x = each.setdefault((places[whole(area)], name, num(rate)), [0.0, 0.0])
            x[0], x[1] = x[0] + num(taxed), x[1] + num(tax)
        sales, taxed, tax = (round(sum(v), 2) for v in ([p[0] for p in papers.values()], [p[1] for p in papers.values()], [num(r[9]) for r in rows]))
        money = lambda v: self.show(v, firm["money"])  # noqa: E731
        if tax < 0:
            raise Refused(f"Credits took back {money(-tax)} more tax than these days had. Take a later day, so that the next sales are in it")
        no = self.number("Tax_Returns", "Return_Number", "TX", day)
        self.allowed("PAY", day, [("", tax, firm["money"])], no)
        late = sum(as_day(r[6]) < first for r in rows)
        said = [f"{no}: sales tax of {firm['name']} for {office['name']}, {first} to {until}", f"Sales {money(sales)}, not taxed {money(round(sales - taxed, 2))}, taxed {money(taxed)}", *(f"  {place}, {name}, {rate:g} %: {money(t)} on {money(b)}" for (place, name, rate), (b, t) in sorted(each.items()) if round(b, 2) or round(t, 2)),
                f"{money(tax)} is paid over on {day}" if tax else "There is nothing to pay. They may still want a return that says so", f"It is due on {due}" if day <= due else f"IT WAS DUE ON {due}"]
        if late:
            said.append(f"{late} line{'s are' if late > 1 else ' is'} of days that were paid before, and written later")

        def rest(n):
            step = Step()
            step.company = firm["id"]
            for r in rows:
                step.change("Tax_Lines", "Tax_Line_ID", whole(r[0]), Tax_Return_ID=(0, n or 1))
            if n:
                step.change("Tax_Returns", "Tax_Return_ID", n, Status=("DRAFT", "PAID"))
            return self.post_all(step, day, "FINANCE", "TX", f"Sales tax {no}", [("SALES_TAX", tax), ("CASH", -tax)])
        return said + self.under("Tax_Returns", "Tax_Return_ID", dict(Return_Number=no, Tax_Office_ID=office["id"], Company_ID=firm["id"], From_Date=str(first), To_Date=str(until), Sales_Amount=sales, Taxed_Amount=taxed, Tax_Amount=tax,
                                                                       Due_Date=str(due), Paid_Date=str(day)), "Return_Number", rest)
