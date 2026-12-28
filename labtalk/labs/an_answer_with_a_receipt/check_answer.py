"""Ask an AI why a soldier is paid this much, and check its answer against the books. A simulation: made-up soldiers.

  python check_answer.py ask                 prints the question, the rules and the facts, to give to an AI
  python check_answer.py check answer.json   checks what came back

Run labtalk/labs/a_machine_you_never_see/run_job.py first: the books it leaves are the ones that are asked. The AI
never touches them. It writes a query for each number, and this program runs that query on a copy.
It needs DotTalk++: name it in the DOTTALKPP environment variable, or let it find the staged copy in dottalkpp/bin.
"""
import csv
import json
import pathlib
import re
import shutil
import sys
import tempfile
from decimal import Decimal, InvalidOperation

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "a_machine_you_never_see"))
import run_job  # noqa: E402

TABLES = ("ACCOUNTS", "ENTRIES", "SOLDIERS", "POSTING", "ENTRY_LINES")
QUERY = re.compile(r"SELECT [\w .,()=<>'*+/-]+", re.A | re.I)  # one plain SELECT: no new line, no semicolon, no &
MONEY = re.compile(r"\d[\d,]*\.\d\d")

ASK = """Why is soldier {number} paid {pay}?

Answer from the facts below and from nothing else. If they do not say something, say that they do not.
Give back one JSON object and nothing around it:

{{"answered_by": "your name and version",
 "answer": "your answer, in at most five sentences",
 "claims": [{{"says": "one thing you state", "value": "0.00", "sql": "SELECT ...", "entries": ["the entries it rests on"]}}],
 "not_in_the_books": ["what you were asked, or would like to say, and cannot show"]}}

Every amount in your answer needs a claim with the same value. Each claim needs one query that gives that value and
nothing else: one row, one column. The query is run on these tables, and you will not see the result:

  ENTRIES      ENTRY, DAY, KIND, SOURCE, MADE_BY
  ENTRY_LINES  ENTRY, LINE, ACCOUNT, AMOUNT, NUMBER (the soldier)
  ACCOUNTS     ACCOUNT, NAME, KIND

A minus on an account that says "owed" means that we owe it. SUM works. ABS and subqueries are not needed.
The value may leave out the sign.

ENTRY, DAY, SOURCE, ACCOUNT, AMOUNT
{lines}

{accounts}"""


def table(path):
    with open(path, encoding="ascii", newline="") as file:
        return list(csv.DictReader(file))


def ask(number="100608"):
    """Only this soldier's lines go to the AI. It does not need the others, so it does not get them."""
    books, entries = run_job.OUT / "books", {}
    for entry in table(books / "entries.csv"):
        entries[entry["ENTRY"]] = entry
    soldier = next(s for s in table(books / "soldiers.csv") if s["NUMBER"] == number)
    lines = [", ".join((x["ENTRY"], entries[x["ENTRY"]]["DAY"], entries[x["ENTRY"]]["SOURCE"], x["ACCOUNT"], x["AMOUNT"]))
             for x in table(books / "entry_lines.csv") if x["NUMBER"] == number]
    accounts = [f"{a['ACCOUNT']} {a['NAME']}" for a in table(HERE.parent / "every_dollar_twice/accounts.csv")]
    return ASK.format(number=number, pay=soldier["NEW_PAY"], lines="\n".join(lines), accounts="\n".join(accounts))


def money(text):
    try:
        return abs(Decimal(str(text).replace(",", "").strip()))
    except InvalidOperation:
        return None


def run_queries(queries):
    """Each query on a copy of the books: the rows of its answer, or None when DotTalk++ gave none."""
    engine = run_job.find_engine()
    with tempfile.TemporaryDirectory() as home:
        copy = pathlib.Path(home) / "books"
        shutil.copytree(run_job.OUT / "books", copy)
        lines = [f"SETPATH {what} {copy.as_posix()}" for what in ("DBF", "INDEXES", "LMDB")]
        for area, name in enumerate(TABLES, 1):
            lines += [f"SELECT {area}", f"USE {name}"]
        for at, query in enumerate(queries):
            lines += [f"ECHO QUESTION {at} BEGINS", f"SQLSEL {query}"]
        answers = run_job.talk(engine, lines)
    if len(answers) != len(queries):
        raise ValueError("DotTalk++ gave more or fewer answers than there were queries")
    return [run_job.rows(answer) for answer in answers]


def check(answer):
    """One line for each thing looked at: OK or NO, and why."""
    claims, paper = answer["claims"], []
    if not claims:
        return [(False, "the answer makes no claim, so there is nothing to check")]
    for claim in claims:
        if not QUERY.fullmatch(claim["sql"]):
            return [(False, f"not one plain SELECT, so nothing was run: {claim['sql']!r}")]
    entries = {e["ENTRY"]: e for e in table(run_job.OUT / "books/entries.csv")}
    for claim, rows in zip(claims, run_queries([c["sql"] for c in claims])):
        found = rows[1] if rows and len(rows) == 2 and " | " not in rows[1] else None
        same = found is not None and money(found) is not None and money(found) == money(claim["value"])
        paper.append((same, f"{claim['says']}: it says {claim['value']}, the books say {found if found is not None else 'nothing usable'}"))
        paper.append((None, f"asked with: {claim['sql']}"))
        for name in claim["entries"]:
            entry = entries.get(name)
            paper.append((entry is not None, f"entry {name}: " + (f"{entry['SOURCE']}, {entry['DAY']}" if entry else "there is no such entry")))
    shown = {money(c["value"]) for c in claims}
    for amount in MONEY.findall(answer["answer"]):
        if money(amount) not in shown:
            paper.append((False, f"{amount} stands in the answer, and no claim shows it"))
    return paper


def main(args):
    match args:
        case ["ask"]:
            print(ask())
        case ["check", name]:
            answer = json.loads(pathlib.Path(name).read_text(encoding="utf-8"))
            print(f"{answer['answered_by']}:\n  {answer['answer']}\n")
            paper = check(answer)
            for good, line in paper:
                print({True: "OK  ", False: "NO  ", None: "    "}[good] + line)
            for gap in answer.get("not_in_the_books", []):
                print("??  not in the books, it says: " + gap)
            wrong = sum(good is False for good, _ in paper)
            print(f"\n{'EVERY NUMBER IS SHOWN' if not wrong else f'SEND IT BACK: {wrong} not shown'}. "
                  "Now read the queries. Do they ask what the answer says?")
            return 1 if wrong else 0
        case _:
            print(__doc__)
            return 2
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except (OSError, KeyError, TypeError, ValueError) as problem:
        sys.exit(f"NOT CHECKED: {type(problem).__name__}: {problem}")
