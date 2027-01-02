#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: tool
# owns: reading a bank's file, OFX, CSV or camt.053, without the program or its tables
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: cascade_bank.py; gui/uidef/cascade_money_test.py
"""What a bank's file says, as one shape whatever the bank sends. read(path, dollars) returns
    dict(digits=the last four of the account or "", money="USD" or "", last=the day of its end or None, end=the balance then or None, lines=[dict(day, amount, text, number, ref)])
with the oldest line first. Money that comes in is plus. ref is the bank's own number of a line, or one made from the line itself, so that a file
that is read twice adds nothing. Stdlib only. The file is data from outside: nothing in it is run, and XML with its own definitions is refused.
"""
from __future__ import annotations

import csv
import datetime as dt
import hashlib
import html
import io
import re
import sys
import unicodedata
import xml.etree.ElementTree as ET
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from company_kit.steps import Refused  # noqa: E402

MOST_BYTES, MOST_LINES = 5_000_000, 2000
COLUMNS = {"day": ("date", "posted", "postingdate", "posteddate", "transactiondate", "bookingdate"), "text": ("description", "payee", "name", "details", "memo", "narrative", "transaction"), "amount": ("amount", "transactionamount", "value"),
           "out": ("debit", "withdrawal", "withdrawals", "moneyout", "paidout"), "in": ("credit", "deposit", "deposits", "moneyin", "paidin"), "end": ("balance", "runningbalance", "accountbalance"),
           "number": ("checknumber", "check", "checkno", "chequenumber", "cheque"), "ref": ("reference", "transactionid", "id", "fitid", "referencenumber", "bankreference")}


def clean(text, most):
    """Plain letters that every part of Cascade can store."""
    text = unicodedata.normalize("NFKD", html.unescape(text or "")).encode("ascii", "ignore").decode()
    return " ".join(re.sub(r"[^\w .,/#'()+-]", " ", text).split())[:most].strip()


def money(text, what="An amount"):
    """1,234.56, (12.00), -12.00 and $12.00."""
    t = (text or "").strip().replace("$", "").replace(" ", "").replace("\u2212", "-")
    minus = t.startswith("(") and t.endswith(")") or t.startswith("-") or t.endswith("-")
    t = t.strip("()-+")
    if not re.fullmatch(r"(\d{1,3}(,\d{3})+|\d+)?(\.\d{1,2}0*)?", t) or not re.search(r"\d", t):
        raise Refused(f"{what} in the file cannot be read: {clean(text, 30) or 'it is empty'}")
    v = round(float(t.replace(",", "")), 2)
    return -v if minus and v else v


def day(text):
    """20260401, 20260401120000[-8:PST], 2026-04-01 and 2026-04-01T12:00:00."""
    found = re.match(r"\s*(\d{4})-?(\d\d)-?(\d\d)", text or "")
    try:
        return dt.date(*map(int, found.groups()))
    except (AttributeError, ValueError):
        raise Refused(f"A day in the file cannot be read: {clean(text, 30) or 'it is empty'}") from None


def read_ofx(text, digits):
    tag = lambda part, name: (re.search(rf"<{name}>([^<\r\n]*)", part, re.I) or ["", ""])[1].strip()  # noqa: E731
    parts = re.split(r"<(?:CC)?STMTRS>", text, flags=re.I)[1:]
    if not parts:
        raise Refused("There is no statement in the file")
    mine = [p for p in parts if digits and re.sub(r"\W", "", tag(p, "ACCTID"))[-4:] == digits] or (parts if len(parts) == 1 else [])
    if len(mine) != 1:
        raise Refused("The file is of several accounts, and none of them, or more than one, is this one")
    part, lines = mine[0], []
    for x in re.split(r"<STMTTRN>", part, flags=re.I)[1:]:
        x = re.split(r"</STMTTRN>|</BANKTRANLIST>", x, flags=re.I)[0]
        name, memo = tag(x, "NAME") or tag(x, "PAYEE"), tag(x, "MEMO")
        lines.append(dict(day=day(tag(x, "DTPOSTED")), amount=money(tag(x, "TRNAMT")), text=name if memo in name else f"{name} {memo}", number=tag(x, "CHECKNUM") or tag(x, "REFNUM"), ref=tag(x, "FITID")))
    end = re.search(r"<LEDGERBAL>(.*?)(</LEDGERBAL>|<AVAILBAL>|$)", part, re.I | re.S)
    return dict(digits=re.sub(r"\W", "", tag(part, "ACCTID"))[-4:], money=tag(part, "CURDEF").upper(), last=day(tag(end[1], "DTASOF")) if end and tag(end[1], "DTASOF") else None, end=money(tag(end[1], "BALAMT")) if end else None, lines=lines)


def read_camt(text, digits):
    """The bank statement of ISO 20022, which banks outside the USA send."""
    if re.search(r"<!\s*(DOCTYPE|ENTITY)", text, re.I):
        raise Refused("The file brings its own definitions, and no bank's does. It is not read")
    try:
        root = ET.fromstring(text)
    except ET.ParseError:
        raise Refused("The file is not whole") from None
    for x in root.iter():
        x.tag = x.tag.rpartition("}")[2]
    at = lambda x, path: (x.findtext(path) or "").strip()  # noqa: E731
    found = list(root.iter("Stmt"))
    number = lambda s: re.sub(r"\W", "", at(s, "Acct/Id/IBAN") or at(s, "Acct/Id/Othr/Id"))[-4:]  # noqa: E731
    mine = [s for s in found if digits and number(s) == digits] or (found if len(found) == 1 else [])
    if len(mine) != 1:
        raise Refused("There is no statement of this account in the file" if not found else "The file has several statements. Bring them in one by one")
    s, lines = mine[0], []
    signed = lambda x: money(at(x, "Amt")) * (-1 if at(x, "CdtDbtInd") == "DBIT" else 1)  # noqa: E731
    when = lambda x, name: at(x, f"{name}/Dt") or at(x, f"{name}/DtTm")  # noqa: E731
    for x in s.findall("Ntry"):
        if (at(x, "Sts/Cd") or at(x, "Sts")) not in ("BOOK", ""):
            continue                        # the bank has not booked it yet
        d = x.find("NtryDtls/TxDtls")
        text, ref = at(x, "AddtlNtryInf"), at(x, "AcctSvcrRef")
        if d is not None:
            who = at(d, "RltdPties/Dbtr/Nm") or at(d, "RltdPties/Dbtr/Pty/Nm") if at(x, "CdtDbtInd") != "DBIT" else at(d, "RltdPties/Cdtr/Nm") or at(d, "RltdPties/Cdtr/Pty/Nm")
            text, ref = " ".join(t for t in (who, at(d, "RmtInf/Ustrd"), text) if t), ref or at(d, "Refs/AcctSvcrRef")
        lines.append(dict(day=day(when(x, "BookgDt") or when(x, "ValDt")), amount=signed(x), text=text, number="" if d is None else at(d, "Refs/EndToEndId").replace("NOTPROVIDED", ""), ref=ref))
    ends = [b for b in s.findall("Bal") if at(b, "Tp/CdOrPrtry/Cd") == "CLBD"]
    return dict(digits=number(s), money=at(s, "Acct/Ccy") or (ends[0].find("Amt").get("Ccy") if ends else ""), last=day(when(ends[-1], "Dt")) if ends else None, end=signed(ends[-1]) if ends else None, lines=lines)


def days_of(cells, dollars):
    """Days of a column. 04/05/2026 is April 5 in the USA and May 4 elsewhere. One day over 12 says which, and without one only dollars do."""
    if all(re.match(r"\s*\d{4}-?\d\d-?\d\d", c) for c in cells):
        return [day(c) for c in cells]
    found = [re.fullmatch(r"\s*(\d{1,2})[/.-](\d{1,2})[/.-](\d{4}|\d\d)\s*", c) for c in cells]
    if None in found:
        raise Refused(f"A day in the file cannot be read: {clean(cells[found.index(None)], 30) or 'it is empty'}")
    pairs = [(int(f[1]), int(f[2]), int(f[3]) + (2000 if len(f[3]) == 2 else 0)) for f in found]
    first, second = any(a > 12 for a, _b, _y in pairs), any(b > 12 for _a, b, _y in pairs)
    if first and second or not (first or second or dollars):
        raise Refused("Nobody can tell which number of its dates is the month. Write them as 2026-04-30")
    try:
        return [dt.date(y, b, a) if first else dt.date(y, a, b) for a, b, y in pairs]
    except ValueError:
        raise Refused("A day in the file does not exist") from None


def read_csv(text, dollars):
    """A bank's own list. Its first lines may say other things, so the head is the first line that names a day and an amount."""
    try:
        rows = [r for r in csv.reader(io.StringIO(text), csv.Sniffer().sniff(text[:4000], ",;\t")) if any(c.strip() for c in r)]
    except csv.Error:
        rows = [r for r in csv.reader(io.StringIO(text)) if any(c.strip() for c in r)]
    for at, head in enumerate(rows[:20]):
        names = [re.sub(r"[^a-z]", "", h.lower()) for h in head]
        cols = {what: next((names.index(n) for n in some if n in names), None) for what, some in COLUMNS.items()}
        if cols["day"] is not None and (cols["amount"] is not None or None not in (cols["in"], cols["out"])):
            break
    else:
        raise Refused("No line of the file names a date and an amount, or money in and money out")
    body = [r + [""] * (len(head) - len(r)) for r in rows[at + 1:]]
    body = [r for r in body if r[cols["day"]].strip()]
    if not body:
        raise Refused("The file has no lines")
    cell = lambda r, what: "" if cols[what] is None else r[cols[what]].strip()  # noqa: E731
    lines = []
    for r, d in zip(body, days_of([r[cols["day"]] for r in body], dollars)):
        v = money(cell(r, "amount")) if cols["amount"] is not None else round((abs(money(cell(r, "in"))) if cell(r, "in") else 0.0) - (abs(money(cell(r, "out"))) if cell(r, "out") else 0.0), 2)
        lines.append(dict(day=d, amount=v, text=cell(r, "text"), number=cell(r, "number"), ref=cell(r, "ref"), end=money(cell(r, "end"), "A balance") if cell(r, "end") else None))
    follows = lambda some: all(a["end"] is None or b["end"] is None or abs(a["end"] + b["amount"] - b["end"]) < .005 for a, b in zip(some, some[1:])) and all(a["day"] <= b["day"] for a, b in zip(some, some[1:]))  # noqa: E731
    if not follows(lines):                  # many banks put the newest line first
        if follows(lines[::-1]):
            lines.reverse()
        elif cols["end"] is not None:
            raise Refused("The balances in the file do not follow from its amounts, so lines are missing or are in no order")
        else:
            lines.sort(key=lambda x: x["day"])
    end = lines[-1]["end"]
    for x in lines:
        del x["end"]
    return dict(digits="", money="", last=None, end=end, lines=lines)


def read(path, digits="", dollars=True):
    path = Path(path)
    if not path.is_file():
        raise Refused(f"There is no file {path.name}")
    if path.stat().st_size > MOST_BYTES:
        raise Refused("The file is too large for a bank statement")
    raw = path.read_bytes()
    text = next(t for t in (_as(raw, c) for c in ("utf-8-sig", "cp1252", "latin-1")) if t is not None)
    head = text[:3000].upper()
    got = read_ofx(text, digits) if "<OFX>" in head or "OFXHEADER" in head else read_camt(text, digits) if "<DOCUMENT" in head or "CAMT.053" in head else read_csv(text, dollars)
    if len(got["lines"]) > MOST_LINES:
        raise Refused(f"The file has {len(got['lines'])} lines. Bring in at most {MOST_LINES} at once")
    got["lines"].sort(key=lambda x: x["day"])
    seen = {}
    for x in got["lines"]:
        x["text"], x["number"], x["ref"] = clean(x["text"], 60), clean(x["number"], 20), clean(x["ref"], 40)
        if not x["ref"]:
            same = (x["day"], x["amount"], x["text"], x["number"])
            seen[same] = seen.get(same, 0) + 1  # two alike on a day are two lines
            x["ref"] = "L" + hashlib.sha256(repr((*map(str, same), seen[same])).encode()).hexdigest()[:20]
    got["lines"] = [x for x in got["lines"] if x["amount"]]
    return got


def _as(raw, code):
    try:
        return raw.decode(code)
    except UnicodeDecodeError:
        return None
