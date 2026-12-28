"""Run the whole pay run as one job, for the lesson A Machine You Never See. A simulation: made-up soldiers and money.

  python run_job.py              runs cards.txt, the deck in this folder
  python run_job.py other.txt    runs another deck

Cards, pay program, posting program, books, question: each step starts only when the one before it is right.
It works in dottalkpp/data/tmp/pay_history/cloud, which it makes new, and leaves two papers there:
  answer.txt    what the books say. The same cards must give the same answer on every computer.
  machine.txt   where and when it ran. This is different every time.
It needs GnuCOBOL (cobc) and DotTalk++. Name DotTalk++ in the DOTTALKPP environment variable, or let it find
the staged copy in dottalkpp/bin. On GitHub's machines .github/workflows/pay-run-cloud.yml starts it.
"""
import hashlib
import os
import pathlib
import platform
import re
import shutil
import subprocess
import sys
from datetime import datetime, timezone

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path[:0] = [str(HERE.parent / "the_card_that_came_back"), str(HERE.parent / "every_dollar_twice")]
import deck  # noqa: E402
import post  # noqa: E402

OUT = ROOT / "dottalkpp/data/tmp/pay_history/cloud"
STAGED = [ROOT / "dottalkpp/bin/dottalkpp.exe", ROOT / "dottalkpp/bin/dottalkpp"]
QUESTIONS = [
    ("DO THE BOOKS BALANCE?", "SELECT COUNT(*) AS LINES, SUM(AMOUNT) AS TOTAL FROM ENTRY_LINES"),
    ("WHY IS SPRUCE WALTER PAID THIS MUCH?", "SELECT ENTRY, AMOUNT FROM ENTRY_LINES WHERE NUMBER = '100608' AND ACCOUNT = '225000' ORDER BY ENTRY"),
    ("HOW MUCH DO WE OWE SPRUCE WALTER?", "SELECT SUM(AMOUNT) AS OWED FROM ENTRY_LINES WHERE NUMBER = '100608' AND ACCOUNT = '225000'"),
    ("WHAT DOES EACH ACCOUNT SAY?", "SELECT ACCOUNT, SUM(AMOUNT) AS TOTAL FROM ENTRY_LINES GROUP BY ACCOUNT ORDER BY ACCOUNT"),
]


def said(*command, **options):
    try:
        return subprocess.run([str(c) for c in command], capture_output=True, text=True, timeout=300, **options)
    except FileNotFoundError:
        raise ValueError(f"{command[0]} is not on this computer") from None


def pay_the_cards(cards):
    """Compile the pay program and run it on the cards. It hands on its files only when the batch is in balance."""
    data, program = OUT / "data", OUT / "bin" / ("pay_cards.exe" if sys.platform == "win32" else "pay_cards")
    program.parent.mkdir()
    deck.write(data, deck.MASTER, [n + name.ljust(20) + pay for n, name, pay in deck.SOLDIERS])
    deck.write(data, "pay_forms.csv", deck.form_totals())
    deck.write(data, deck.CARDS, [line.ljust(80) for line in cards.read_text(encoding="ascii").splitlines()])
    built = said("cobc", "-x", "-free", deck.COBOL / "src/pay_cards.cob", "-o", program)
    if built.returncode:
        raise ValueError(built.stderr)
    listing = said(program, cwd=program.parent)
    print(listing.stdout, flush=True)
    if listing.returncode or "BATCH IN BALANCE" not in listing.stdout:
        raise ValueError("the pay program holds the batch")
    return data


def find_engine():
    engine = os.environ.get("DOTTALKPP") or next((str(p) for p in STAGED if p.exists()), None)
    if not engine:
        raise ValueError("DotTalk++ not found: set DOTTALKPP to the program")
    return engine


def talk(engine, lines):
    """Give DotTalk++ these lines. Back comes what it said after each ECHO QUESTION n BEGINS."""
    run = said(engine, cwd=ROOT / "dottalkpp/data", input="\n".join([*lines, "QUIT", ""]))
    if run.returncode:
        raise ValueError("DotTalk++ stopped:\n" + run.stdout[-2000:] + run.stderr[-500:])
    return re.split(r"QUESTION \d+ BEGINS", run.stdout)[1:]


def rows(answer):
    """The line of names and the records of an answer, or nothing when the question was not answered."""
    if "row(s) selected" not in answer:
        return []
    # what stands after the count is the program closing down, with a folder name of this computer in it
    lines = [line.removeprefix(". ").strip() for line in answer.split("row(s) selected")[0].splitlines()[:-1] if "SQLSEL:" not in line]
    return [line for line in lines if line not in ("", ".")]


def ask_the_books(engine):
    """Make the tables with the script of Every Dollar Twice, in this job's folder, and ask the questions."""
    script = (HERE.parent / "every_dollar_twice/pay_books.dts").read_text(encoding="ascii").replace("&_DATA/tmp/pay_history/books", (OUT / "books").as_posix())
    lines = [line for line in script.splitlines() if line and not line.startswith("*")]
    for at, (_, question) in enumerate(QUESTIONS):
        lines += [f"ECHO QUESTION {at} BEGINS", f"SQLSEL {question}"]
    paper = []
    for (title, _), answer in zip(QUESTIONS, talk(engine, lines)):
        found = rows(answer)
        if not found:
            raise ValueError(f"DotTalk++ did not answer: {title}")
        paper += [title, *("  " + row for row in found), ""]
    return paper


def where(started):
    """The computer and the source, as far as a program can see them. On your own computer its name is left out."""
    cobc = said("cobc", "--version").stdout.splitlines()[0]
    commit = os.environ.get("GITHUB_SHA") or said("git", "rev-parse", "HEAD", cwd=ROOT).stdout.strip()
    paper = [f"system    {platform.system()} {platform.release()} {platform.machine()}", f"cobol     {cobc}", f"source    {commit or 'unknown'}",
             f"started   {started:%Y-%m-%d %H:%M:%S} UTC", f"finished  {datetime.now(timezone.utc):%Y-%m-%d %H:%M:%S} UTC"]
    if os.environ.get("GITHUB_ACTIONS") == "true":
        env = os.environ
        paper += [f"machine   {env.get('RUNNER_NAME')}, image {env.get('ImageOS')} {env.get('ImageVersion')}",
                  f"run       {env.get('GITHUB_SERVER_URL')}/{env.get('GITHUB_REPOSITORY')}/actions/runs/{env.get('GITHUB_RUN_ID')}"]
    return paper


def main(cards):
    started = datetime.now(timezone.utc)
    engine = find_engine()
    shutil.rmtree(OUT, ignore_errors=True)
    OUT.mkdir(parents=True)
    deck.write(OUT, "machine.txt", where(started))  # so that a job that stops half way still says where
    post.main(pay_the_cards(cards), OUT / "books")
    deck.write(OUT, "answer.txt", ask_the_books(engine))
    deck.write(OUT, "machine.txt", where(started))
    print()
    for name in ("answer.txt", "machine.txt"):
        print(name.upper() + "\n" + (OUT / name).read_text(encoding="ascii"))
    print("SHA-256 of answer.txt: " + hashlib.sha256((OUT / "answer.txt").read_bytes()).hexdigest())


if __name__ == "__main__":
    try:
        main(pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else HERE / "cards.txt")
    except (OSError, KeyError, ValueError) as problem:
        sys.exit(f"JOB STOPPED: {problem}")
