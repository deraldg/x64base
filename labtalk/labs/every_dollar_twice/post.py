"""Post a balanced pay run in the books, for the lesson Every Dollar Twice. A simulation: made-up soldiers, accounts and money.

  python post.py

It reads what the pay program handed on (pay_soldiers.csv, pay_changes.csv, pay_forms.csv) and the posting rules
(posting.csv), and writes entries.csv and entry_lines.csv for pay_books.dts to load. Each pay change becomes one
entry with two lines, a plus and a minus. Nothing is written if a form or a soldier's pay does not come out right.
"""
import csv
import pathlib
import shutil
import sys
from decimal import Decimal

HERE = pathlib.Path(__file__).resolve().parent
DATA = HERE.parents[2] / "dottalkpp/data"
PAY, BOOKS = DATA / "projects/cobol/data", DATA / "tmp/pay_history/books"
OWED, BEFORE, FIRST_DAY = "225000", "620000", "1983-02-01"


def table(path):
    with open(path, encoding="ascii", newline="") as file:
        return list(csv.DictReader(file))


def check_forms(forms, changes):
    """The clerk's own count and total of each paper form, against the lines that came through."""
    for form in forms:
        amounts = [Decimal(c["AMOUNT"]) for c in changes if c["FORM"] == form["FORM"]]
        if len(amounts) != int(form["LINES"]) or sum(amounts) != Decimal(form["TOTAL"]):
            raise ValueError(f"form {form['FORM']}: the clerk wrote {form['LINES']} lines, {form['TOTAL']}; here are {len(amounts)}, {sum(amounts)}")
    strays = {c["FORM"] for c in changes} - {f["FORM"] for f in forms}
    if strays:
        raise ValueError(f"no paper form for {', '.join(sorted(strays))}")


def post(soldiers, changes, rules):
    """The entries, and their lines: entry, line, account, amount, soldier. Each entry adds up to zero."""
    entries, lines = [["OPENING", FIRST_DAY, "OPENING", "PAY MASTER", "POST.PY"]], []
    for s in soldiers:
        pay = Decimal(s["OLD_PAY"])
        lines += [["OPENING", len(lines) + 1, BEFORE, pay, s["NUMBER"]], ["OPENING", len(lines) + 2, OWED, -pay, s["NUMBER"]]]
    for c in changes:
        entry, amount = f"{c['FORM']}-{c['LINE']}", Decimal(c["AMOUNT"])
        entries.append([entry, c["STARTS"], "PAYCHANGE", c["INSTR"], "POST.PY"])
        lines += [[entry, 1, rules[c["INSTR"]]["PLUS"], amount, c["NUMBER"]], [entry, 2, rules[c["INSTR"]]["MINUS"], -amount, c["NUMBER"]]]
    return entries, lines


def check_pay(soldiers, lines):
    """What the books owe each soldier, against the new pay that the COBOL program worked out."""
    for s in soldiers:
        owed = -sum(amount for _, _, account, amount, number in lines if account == OWED and number == s["NUMBER"])
        if owed != Decimal(s["NEW_PAY"]):
            raise ValueError(f"soldier {s['NUMBER']}: the books say {owed}, the pay program {s['NEW_PAY']}")


def save(path, head, rows):
    path.write_text("\n".join([head] + [",".join(map(str, row)) for row in rows]) + "\n", encoding="ascii", newline="\n")


def main(pay=PAY, books=BOOKS):
    soldiers, changes, forms = (table(pay / f"pay_{name}.csv") for name in ("soldiers", "changes", "forms"))
    check_forms(forms, changes)
    entries, lines = post(soldiers, changes, {r["INSTR"]: r for r in table(HERE / "posting.csv")})
    check_pay(soldiers, lines)
    (books / "schemas").mkdir(parents=True, exist_ok=True)
    save(books / "entries.csv", "ENTRY,DAY,KIND,SOURCE,MADE_BY", entries)
    save(books / "entry_lines.csv", "ENTRY,LINE,ACCOUNT,AMOUNT,NUMBER", lines)
    shutil.copy(pay / "pay_soldiers.csv", books / "soldiers.csv")
    print(f"{len(entries)} entries with {len(lines)} lines, for {len(soldiers)} soldiers and {len(forms)} paper forms")
    print(f"plus {sum(l[3] for l in lines if l[3] > 0)}, minus {-sum(l[3] for l in lines if l[3] < 0)}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, KeyError, ValueError) as error:
        sys.exit(f"NOT POSTED: {error}")
