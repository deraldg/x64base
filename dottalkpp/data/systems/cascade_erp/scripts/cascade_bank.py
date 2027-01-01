#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: tool
# owns: the rules of Cascade V2's bank statements: bringing one in, matching its lines with the books, and finishing it
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: systems/cascade_erp/v2/work/work.py; gui/uidef/cascade_money_test.py
"""Cascade V2's bank statements. It works on the app's own copy, and talks to no bank: a statement is a file that somebody downloaded. The rules:

  BRING IN    a file (cascade_statement.py reads it). Lines that are here already are left out, so files may overlap. What the bank had, plus the new lines,
              must be what the bank has at the end, to the cent. Else a line is missing, and nothing of the file is taken.
  MATCH       a line is matched with entries in the books that have money in or out of the bank. Nothing is matched on a guess:
                our number      the line has the number of our check, or of their payment, and the amount is the same
                the amount      only one line and only one entry have it, and the bank has it within some days of the books
                one day's money one deposit is all that the books have for one day, or all that is open of it
              A check that was cashed for another amount than we wrote is not matched, and is shown.
  SAY WHAT    a line is that the books do not have: a customer's or our own payment, a charge, interest. That writes the papers and the entry, and matches
              the line with them, in one commit. So nobody types an amount again, and the books have what the bank has.
  FINISH      a statement when every line of it is matched, and the bank's balance is what the books have, less what is not at the bank yet. After that,
              its lines and their matches do not change.

What was before an account's first day is taken as settled. An account is in the money of its company's books. Only its last four digits are kept.
"""
from __future__ import annotations

import datetime as dt
import re
from pathlib import Path

import cascade_statement
from cascade_books import Step
from cascade_payments import Payer
from cascade_places import num, whole
from cascade_supply import as_day
from company_kit.steps import Refused

EARLY, LATE = 4, 12                         # the bank has a payment from so many days before the books until so many after
SAMPLE = Path(__file__).resolve().parents[1] / "v2/samples/april-2026.ofx"
KINDS = ("BANK_FEE", "INTEREST", "EXCHANGE")
NO_NAME = {"THE", "AND", "INC", "LLC", "LTD", "CO", "COMPANY", "OF", "SUPPLY", "SYSTEMS", "INDUSTRIAL", "SERVICES", "GROUP"}


class Banker(Payer):
    """The steps of bank statements, beside the others'. The end of the chain: work.py uses this one."""
    T = [*Payer.T, *(f"CASCADE_{t}" for t in ("Bank_Accounts", "Bank_Statements", "Bank_Transactions", "Bank_Matches"))]

    # ---- what they share
    def account(self, n=None):
        found = self.ask("SELECT Bank_Account_ID, Bank_Name, Account_Name, Account_ID, Company_ID, First_Day, Start_Balance, Last_Digits FROM CASCADE_Bank_Accounts WHERE " + (f"Bank_Account_ID = {n}" if n else "Active = 1 ORDER BY Bank_Account_ID"))
        if not found:
            raise Refused("There is no such bank account")
        n, bank, name, ledger, company, first, start, digits = found[0]
        firm = self.firm(whole(company))
        return dict(id=whole(n), name=f"{bank}, {name}", ledger=whole(ledger), firm=firm, first=as_day(first), start=num(start), digits=digits or "", money=firm["money"])

    def bank_lines(self, where):
        """Lines of statements, the oldest first."""
        return [dict(id=whole(n), account=whole(a), statement=whole(s), day=as_day(d), amount=num(v), text=t or "", number=r or "", matched=bool(num(m))) for n, a, s, d, v, t, r, m in self.ask(
            f"SELECT Bank_Txn_ID, Bank_Account_ID, Statement_ID, Txn_Date, Amount, Description, Reference, Matched FROM CASCADE_Bank_Transactions WHERE {where} ORDER BY Txn_Date, Bank_Txn_ID")]

    def in_books(self, at, all_of=False):
        """{(module, reference): an entry with money in or out of an account from its first day on}, those that no line has. all_of: the matched ones too, with the day of their line."""
        taken = {(m, r): as_day(d) for m, r, d in self.ask("SELECT x.Source_Module, x.Source_Ref, t.Txn_Date FROM CASCADE_Bank_Matches x JOIN CASCADE_Bank_Transactions t ON t.Bank_Txn_ID = x.Bank_Txn_ID")}
        out = {}
        for n, m, r, d, text, debit, credit in self.ask(f"SELECT e.Entry_ID, e.Source_Module, e.Source_Ref, e.Entry_Date, e.Description, j.Debit, j.Credit FROM CASCADE_GL_Journal j JOIN CASCADE_GL_Entries e ON e.Source_Module = j.Source_Module AND e.Source_Ref = j.Source_Ref "
                                                        f"WHERE j.Account_ID = {at['ledger']} AND {self.of_firm('e', at)} AND e.Entry_Date >= '{at['first']}' ORDER BY e.Entry_ID"):
            if all_of or (m, r) not in taken:
                e = out.setdefault((m, r), dict(id=whole(n), module=m, ref=r, day=as_day(d), text=text or "", amount=0.0, bank=taken.get((m, r))))
                e["amount"] = round(e["amount"] + num(debit) - num(credit), 2)
        return {k: e for k, e in out.items() if e["amount"]}

    @staticmethod
    def of_firm(alias, at):
        return f"({alias}.Company_ID = {at['firm']['id']}" + (f" OR {alias}.Company_ID = 0)" if at["firm"]["id"] == 1 else ")")

    def our_numbers(self):
        """{the reference of an entry: (the numbers that a bank may show for it, whose it is)}"""
        out = {}
        for sql in ("SELECT p.Entry_Ref, p.Check_Number, v.Vendor_Name FROM CASCADE_AP_Payments p JOIN CASCADE_AP_Invoices i ON i.AP_Invoice_ID = p.AP_Invoice_ID JOIN CASCADE_Vendors v ON v.Vendor_ID = i.Vendor_ID WHERE p.Entry_Ref > ''",
                    "SELECT p.Entry_Ref, p.Reference, c.Customer_Name FROM CASCADE_AR_Payments p JOIN CASCADE_AR_Invoices i ON i.AR_Invoice_ID = p.AR_Invoice_ID JOIN CASCADE_Customers c ON c.Customer_ID = i.Customer_ID WHERE p.Entry_Ref > ''",
                    "SELECT Entry_Ref, Reference, Method FROM CASCADE_Credit_Uses WHERE Entry_Ref > ''"):
            for ref, number, name in self.ask(sql):
                if number:
                    out.setdefault(ref, (set(), name))[0].add(number.upper())
        return out

    def match(self, line, entries, how):
        """The statements that match a line with entries."""
        return [*self.rows("Bank_Matches", [dict(Bank_Txn_ID=line["id"], Source_Module=e["module"], Source_Ref=e["ref"], Amount=e["amount"], How=how) for e in entries]),
                (f"UPDATE CASCADE_Bank_Transactions SET Matched = 1 WHERE Bank_Txn_ID = {line['id']} AND Matched = 0", 1)]

    def bank_line(self, n):
        found = self.bank_lines(f"Bank_Txn_ID = {n}")
        if not found:
            raise Refused("There is no such line")
        return found[0], self.account(found[0]["account"])

    def read_line(self, x, at):
        return f"{x['day']} {x['text'] or 'without a text'}{' ' + x['number'] if x['number'] and x['number'] not in x['text'] else ''}: {self.show(x['amount'], at['money'])}"

    # ---- bringing one in
    def statement(self, account, file, end=None, last=None):
        at = self.account(account)
        path = Path(file.strip().strip('"')) if file.strip() else SAMPLE
        coin = self.coin(at["money"])
        got = cascade_statement.read(path, at["digits"], coin["code"] == "USD")
        if got["digits"] and at["digits"] and got["digits"] != at["digits"]:
            raise Refused(f"The file is of an account that ends in {got['digits']}, and {at['name']} ends in {at['digits']}")
        if got["money"] and got["money"] != coin["code"]:
            raise Refused(f"The file is in {got['money']}, and {at['name']} is in {coin['code']}")
        if got["end"] is not None and end is not None and got["end"] != end:
            raise Refused(f"The file says that the bank has {self.show(got['end'], at['money'])} at the end, and not {self.show(end, at['money'])}")
        end = got["end"] if end is None else end
        if end is None:
            raise Refused("The file does not say what is in the account at the end. Write it in the box")
        old = {r: (d, num(a)) for r, d, a in self.ask(f"SELECT Bank_Ref, Txn_Date, Amount FROM CASCADE_Bank_Transactions WHERE Bank_Account_ID = {at['id']}")}
        before = [x for x in got["lines"] if x["day"] < at["first"]]
        new = [x for x in got["lines"] if x["ref"] not in old and x["day"] >= at["first"]]
        if twice := next((x for n, x in enumerate(new) if x["ref"] in [y["ref"] for y in new[:n]]), None):
            raise Refused(f"The bank's own number {twice['ref']} is there twice, so the lines cannot be told apart")
        if moved := next((x for x in got["lines"] if x["ref"] in old and old[x["ref"]] != (str(x["day"]), x["amount"])), None):
            raise Refused(f"The line {moved['ref']} of {moved['day']} was different in an earlier file. Ask the bank")
        if not new:
            raise Refused("Everything in the file is here already" if got["lines"] else "The file has no lines")
        last = max([x["day"] for x in new] + [d for d in (got["last"] or last,) if d])
        done = self.ask(f"SELECT MAX(To_Date) FROM CASCADE_Bank_Statements WHERE Bank_Account_ID = {at['id']} AND Status = 'DONE'")[0][0]
        if done and (late := next((x for x in new if str(x["day"]) <= done), None)):
            raise Refused(f"The line of {late['day']}, {self.show(late['amount'], at['money'])}, is in days that are finished until {done}, and was not there then. Ask the bank")
        had = round(at["start"] + sum(a for _d, a in old.values()), 2)
        total = round(had + sum(x["amount"] for x in new), 2)
        show = lambda v: self.show(v, at["money"])  # noqa: E731
        if total != end:
            raise Refused(f"The bank had {show(had)}, and with these {len(new)} lines it is {show(total)}, but the bank says {show(end)}. Something of {show(round(end - total, 2))} is missing. Nothing was brought in")
        no = self.number("Bank_Statements", "Statement_Number", "BS", last)
        self.dated(last)
        self.write(("Bank_Statements", "Statement_ID", dict(Statement_Number=no, Bank_Account_ID=at["id"], From_Date=str(new[0]["day"]), To_Date=str(last), Start_Balance=had, End_Balance=end, Line_Count=len(new), File_Name=cascade_statement.clean(path.name, 40), Status="OPEN"), "Statement_Number",
                    lambda n: self.rows("Bank_Transactions", [dict(Bank_Account_ID=at["id"], Statement_ID=n, Txn_Date=str(x["day"]), Description=x["text"], Amount=x["amount"], Matched=0, Reference=x["number"], Bank_Ref=x["ref"]) for x in new])))
        here = len(got["lines"]) - len(new) - len(before)
        said = [f"Statement {no} of {at['name']}: {len(new)} lines, {new[0]['day']} to {last}", f"{show(had)} at the start, and {show(end)} at the end, to the cent"]
        said += [f"{here} lines were here already"] if here else []
        said += [f"{len(before)} lines are of before {at['first']}, the account's first day, and are left out"] if before else []
        return [*said, *([] if self.data.only_try else self.match_all(at["id"]))]

    # ---- matching
    def match_all(self, account):
        at = self.account(account)
        lines, entries, numbers = self.bank_lines(f"Bank_Account_ID = {at['id']} AND Matched = 0"), self.in_books(at), self.our_numbers()
        if not lines:
            return ["Every line is matched"]
        todo, said, odd = [], [], {}

        def takes(x, some, how):
            todo.extend(self.match(x, some, how))
            said.append(f"  {self.read_line(x, at)}, with {', '.join(e['ref'] for e in some)}: {how}")
            lines.remove(x)
            for e in some:
                del entries[e["module"], e["ref"]]
        near = lambda x, e: -EARLY <= (x["day"] - e["day"]).days <= LATE  # noqa: E731
        for x in list(lines):               # our number
            words = {w for w in re.split(r"[^A-Z0-9-]+", f"{x['number']} {x['text']}".upper()) if len(w) > 3}
            its = [e for e in entries.values() if words & numbers.get(e["ref"], (set(),))[0] and (e["amount"] > 0) == (x["amount"] > 0)]
            if len(its) == 1 and its[0]["amount"] == x["amount"]:
                takes(x, its, "our number")
            elif len(its) == 1:
                odd[x["id"]] = f"LOOK AT IT: {', '.join(sorted(words & numbers[its[0]['ref']][0]))} is {self.show(its[0]['amount'], at['money'])} in our books, {its[0]['ref']}"
        wrong = {e["ref"] for e in entries.values() for t in odd.values() if t.endswith(e["ref"])}
        for x in [x for x in lines if x["id"] not in odd]:      # the amount
            its = [e for e in entries.values() if e["amount"] == x["amount"] and near(x, e) and e["ref"] not in wrong]
            if len(its) == 1 and sum(y["amount"] == x["amount"] and near(y, its[0]) for y in lines) == 1:
                takes(x, its, "the same amount")
        for x in [x for x in lines if x["id"] not in odd and x["amount"] > 0]:      # one day's money
            days = {}
            for e in entries.values():
                if e["amount"] > 0 and near(x, e):
                    days.setdefault(e["day"], []).append(e)
            fits = [some for some in days.values() if len(some) > 1 and round(sum(e["amount"] for e in some), 2) == x["amount"]]
            if len(fits) == 1:
                takes(x, fits[0], f"all that came on {fits[0][0]['day']}")
        if todo:
            self.data.write(todo)
        out = [f"{len(said)} line{'s are' if len(said) != 1 else ' is'} matched" + (":" if said else ""), *said]
        if lines:
            out.append(f"{len(lines)} line{'s are' if len(lines) != 1 else ' is'} left for you:")
            out += [f"  {self.read_line(x, at)}. {odd.get(x['id']) or self.hint(x, at, entries)}" for x in lines]
        return out

    def hint(self, x, at, entries):
        """Who or what a line looks like. Only to read: nothing is done with it."""
        same = [e["ref"] for e in entries.values() if e["amount"] == x["amount"]]
        if len(same) > 1:
            return f"{len(same)} entries have this amount: {', '.join(same[:4])}"
        words = lambda t: {w for w in re.findall(r"[A-Z]{3,}", t.upper()) if w not in NO_NAME}  # noqa: E731
        mine, side = words(x["text"]), "customer" if x["amount"] > 0 else "vendor"
        table, key, column = {"customer": ("Customers", "Customer_ID", "Customer_Name"), "vendor": ("Vendors", "Vendor_ID", "Vendor_Name")}[side]
        people = sorted(((len(words(name) & mine) / max(len(words(name)), 1), whole(n), name) for n, name in self.ask(f"SELECT {key}, {column} FROM CASCADE_{table}")), key=lambda p: (-p[0], p[1]))
        sure = people and people[0][0] >= .5 and (len(people) == 1 or people[0][0] > people[1][0])
        if sure:
            bills = [i for i in self.open_ones(side, people[0][1], at["firm"]["id"]) if i["money"] == at["money"]]
            sets = self.just_these(bills, abs(x["amount"]))
            return f"It looks like {people[0][2]}" + (f", for {' and '.join(i['no'] for i in sets[0])}" if len(sets) == 1 else "") + ". Say what it is"
        if x["amount"] < 0 and mine & {"CHARGE", "FEE", "FEES", "CHARGES"}:
            return "It looks like a charge of the bank. Say what it is"
        if mine & {"INTEREST", "DIVIDEND"}:
            return "It looks like interest. Say what it is"
        return "The books do not have it. Say what it is, or match it by hand"

    def books_of(self, line, at, only=None):
        """Matches a line with the next entry that is posted, in its commit, when the money in that is the line's, or only so much of it."""
        want = line["amount"] if only is None else only

        def put(step, module, ref, cash):
            if round(cash, 2) != want:
                raise Refused(f"The bank has {self.show(line['amount'], at['money'])}, and this would be {self.show(cash, at['money'])} in the books")
            step.add("Bank_Matches", Bank_Txn_ID=line["id"], Source_Module=module, Source_Ref=ref, Amount=want, How="said by hand")
            step.change("Bank_Transactions", "Bank_Txn_ID", line["id"], Matched=(0, 1))
        return put

    def open_line(self, n):
        x, at = self.bank_line(n)
        if x["matched"]:
            raise Refused("That line is matched already. Undo that first")
        return x, at

    def what_it_is(self, n, customer=None, vendor=None, numbers=(), amount=None, kind="", method="", keep=False, anyway=False):
        """A line that the books do not have. It writes the papers, with the bank's day and the bank's amount."""
        x, at = self.open_line(n)
        kind, firm = kind.strip().upper(), at["firm"]
        if sum(map(bool, (customer, vendor, kind))) != 1:
            raise Refused("Say one of these: which customer paid, which vendor we paid, or what else it is")
        if any(e["amount"] == x["amount"] and -EARLY <= (x["day"] - e["day"]).days <= LATE for e in self.in_books(at).values()) and not anyway:
            raise Refused("The books have an entry with this amount already. Match the line with it by hand, or tick \"Write it anyway\"")
        self.also = self.books_of(x, at)
        try:
            if kind:
                if kind not in KINDS:
                    raise Refused("It is BANK_FEE, INTEREST or EXCHANGE")
                if (kind, x["amount"] < 0) == ("INTEREST", True):
                    raise Refused("That is money out, and interest we get is money in. Choose the charges")
                if numbers or amount is not None or method or keep:
                    raise Refused("Invoices, an amount and how are for a payment. Leave them empty")
                step, day = Step(), self.dated(x["day"])
                step.company = firm["id"]
                said = [f"{self.show(abs(x['amount']), at['money'])} {'came' if x['amount'] > 0 else 'went'} on {day}", *self.post_all(step, day, "FINANCE", "BK", {"BANK_FEE": "Bank charge", "INTEREST": "Interest", "EXCHANGE": "Exchange difference"}[kind], [("CASH", x["amount"]), (kind, -x["amount"])])]
            elif customer:
                if x["amount"] < 0:
                    raise Refused("That is money out. To pay a customer back, use the credit or the kept money, and match the line with it then")
                reference = x["number"] if re.fullmatch(r"[\w./#-]{1,13}", x["number"]) else ""
                money = self.money_of("customer", customer, firm, numbers)
                if money != at["money"] and amount is None and not numbers:
                    raise Refused("Say which invoices, or how much it was in their own money")
                said = self.paid_many(customer, numbers, x["amount"] if money == at["money"] and amount is None else amount, method, reference, x["day"], keep, firm["id"], x["amount"])
            else:
                if x["amount"] > 0:
                    raise Refused("That is money in. When a vendor pays a credit back, use the credit, and match the line with it then")
                if amount is not None or keep:
                    raise Refused("A vendor's invoices are paid in full here. Leave the amount empty, and choose the invoices")
                number = x["number"] if re.fullmatch(r"[\w./#-]{1,10}", x["number"]) else ""
                numbers = list(numbers)
                if not numbers:             # the only ones that come to this
                    sets = self.just_these([i for i in self.open_ones("vendor", vendor, firm["id"]) if i["money"] == at["money"] and i["dated"] <= x["day"]], -x["amount"])
                    if len(sets) != 1:
                        raise Refused("No open invoices of theirs come to this, or several sets do. Say which ones")
                    numbers = [i["id"] for i in sets[0]]
                said = self.pay_many(vendor, numbers, None, method or ("CHECK" if number.isdigit() else "ACH"), number, x["day"], anyway, firm["id"], -x["amount"])
        finally:
            self.also = None
        return [*said, "The line of the bank is matched with it"]

    def money_of(self, side, who, firm, numbers):
        """The currency of the payment: of the invoices that are named, else the customer's own."""
        bills, some = self.named_ones(side, who, self.called(side, who), firm["id"], None, numbers)
        return (some or bills)[0]["money"] if bills else firm["money"]

    def by_hand(self, n, entries, rest="", anyway=False):
        """A line with entries that somebody chose, and a small difference."""
        x, at = self.open_line(n)
        free = {e["id"]: e for e in self.in_books(at).values()}
        if not entries:
            raise Refused("Say which entries of the books it is")
        if len(set(entries)) < len(entries) or [i for i in entries if i not in free]:
            raise Refused("One of these entries is there twice, is matched already, or has no money in or out of this account")
        some, rest = [free[i] for i in entries], rest.strip().upper()
        left = round(x["amount"] - sum(e["amount"] for e in some), 2)
        show = lambda v: self.show(v, at["money"])  # noqa: E731
        said = [f"{self.read_line(x, at)}, with {', '.join(e['ref'] for e in some)}"]
        if not left:
            if rest:
                raise Refused("There is no difference. Leave that empty")
            self.dated(x["day"])
            self.data.write(self.match(x, some, "by hand"))
            return [*said, "They are the same"]
        if not rest:
            raise Refused(f"The bank has {show(x['amount'])} and the books have {show(round(x['amount'] - left, 2))}. Say what the difference of {show(left)} is, or choose other entries")
        if rest not in KINDS:
            raise Refused("The difference is BANK_FEE, INTEREST or EXCHANGE")
        if abs(left) > .05 * abs(x["amount"]) and not anyway:
            raise Refused(f"A difference of {show(left)} is more than 5 % of the line. Tick \"Match it anyway\" if that is right")
        step, day = Step(), self.dated(x["day"])
        step.company = at["firm"]["id"]
        for e in some:
            step.add("Bank_Matches", Bank_Txn_ID=x["id"], Source_Module=e["module"], Source_Ref=e["ref"], Amount=e["amount"], How="by hand")
        self.also = self.books_of(x, at, left)
        try:
            return [*said, f"The difference of {show(left)} is posted", *self.post_all(step, day, "FINANCE", "BK", "Difference at the bank", [("CASH", left), (rest, -left)])]
        finally:
            self.also = None

    def undo_match(self, n):
        x, at = self.bank_line(n)
        if not x["matched"]:
            raise Refused("That line is not matched")
        if self.ask(f"SELECT Status FROM CASCADE_Bank_Statements WHERE Statement_ID = {x['statement']}")[0][0] == "DONE":
            raise Refused("Its statement is finished, and does not change any more")
        refs = [r for r, in self.ask(f"SELECT Source_Ref FROM CASCADE_Bank_Matches WHERE Bank_Txn_ID = {x['id']}")]
        self.dated(x["day"])
        self.data.write([(f"DELETE FROM CASCADE_Bank_Matches WHERE Bank_Txn_ID = {x['id']}", len(refs)), (f"UPDATE CASCADE_Bank_Transactions SET Matched = 0 WHERE Bank_Txn_ID = {x['id']} AND Matched = 1", 1)])
        return [f"{self.read_line(x, at)} is open again", f"What is in the books stays there: {', '.join(refs)}"]

    # ---- finishing one
    def finish_statement(self, n, day=None):
        found = self.ask(f"SELECT Statement_Number, Bank_Account_ID, To_Date, End_Balance, Status FROM CASCADE_Bank_Statements WHERE Statement_ID = {n} AND Status <> 'DRAFT'")
        if not found or found[0][4] == "DONE":
            raise Refused("That statement is finished already" if found else "There is no such statement")
        no, account, until, end, _state = found[0]
        at, until, end = self.account(whole(account)), as_day(until), num(end)
        day = self.dated(day or until)
        if day < until:
            raise Refused(f"It cannot be finished on {day}, before its last day, {until}")
        if older := self.ask(f"SELECT Statement_Number FROM CASCADE_Bank_Statements WHERE Bank_Account_ID = {at['id']} AND Status = 'OPEN' AND To_Date < '{until}' ORDER BY To_Date"):
            raise Refused(f"Finish {older[0][0]} first")
        show = lambda v: self.show(v, at["money"])  # noqa: E731
        if left := self.bank_lines(f"Statement_ID = {n} AND Matched = 0"):
            raise Refused(f"{len(left)} of its lines {'are' if len(left) > 1 else 'is'} not matched: " + "; ".join(self.read_line(x, at) for x in left[:3]))
        books = round(sum(num(d) - num(c) for d, c in self.ask(f"SELECT j.Debit, j.Credit FROM CASCADE_GL_Journal j JOIN CASCADE_GL_Entries e ON e.Source_Module = j.Source_Module AND e.Source_Ref = j.Source_Ref WHERE j.Account_ID = {at['ledger']} AND {self.of_firm('e', at)} AND e.Entry_Date <= '{until}'")), 2)
        every = self.in_books(at, True).values()
        waits = [e for e in every if e["day"] <= until and (e["bank"] is None or e["bank"] > until)]
        ahead = [e for e in every if e["day"] > until and e["bank"] and e["bank"] <= until]
        out = round(sum(e["amount"] for e in waits), 2)
        should = round(books - out + sum(e["amount"] for e in ahead), 2)
        if should != end:
            raise Refused(f"The bank has {show(end)}, and by the books it should be {show(should)}. {show(round(end - should, 2))} is not explained. Look for an entry of before {at['first']}, the account's first day, that was made later")
        said = [f"Statement {no} of {at['name']} is finished", f"  The books on {until}: {show(books)}"]
        said += [f"  Not at the bank yet, {len(waits)}: {show(out)}"] if waits else []
        said += [f"    {e['ref']} of {e['day']}, {e['text']}: {show(e['amount'])}" + (f", {(until - e['day']).days} days old" if (until - e["day"]) > dt.timedelta(30) else "") for e in waits[:10]]
        said += [f"  At the bank before the books, {len(ahead)}: {show(round(sum(e['amount'] for e in ahead), 2))}"] if ahead else []
        self.data.write([(f"UPDATE CASCADE_Bank_Statements SET Status = 'DONE', Done_Date = '{day}' WHERE Statement_ID = {n} AND Status = 'OPEN'", 1)])
        return [*said, f"  The bank: {show(end)}, and nothing is left over"]
