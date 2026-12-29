# @dottalk.file v1
# subsystem: labtalk
# layer: tool
# owns: the punched-card deck simulation for the lesson The Card That Came Back
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: python labtalk/labs/the_card_that_came_back/deck.py new
# invoked_by: labtalk/labs/a_machine_you_never_see/run_job.py, manual
"""The card deck for the lesson The Card That Came Back. A simulation: made-up soldiers, instructions, card layout and money.

A form has four lines. Each line is one instruction with its arguments, and becomes one card.

  python deck.py new                       write a fresh deck with the punch operator's mistakes in it
  python deck.py forms                     the paper forms, as the clerk wrote them
  python deck.py show 3                    draw card 3 with its holes, and say what each field holds
  python deck.py rekey 3 AMOUNT 0009000    punch card 3 again with a new value in one field
  python deck.py pull 11                   take card 11 out of the deck
  python deck.py run                       compile and run the pay program without DotTalk++

A batch in balance is handed on as pay_soldiers.csv and pay_changes.csv, which pay_handover.dts loads into tables.

The files go to dottalkpp/data/projects/cobol/data, where COBOL TEST pay_cards.cob looks for them.
"""
import pathlib
import subprocess
import sys

COBOL = pathlib.Path(__file__).resolve().parents[3] / "dottalkpp/data/projects/cobol"
CARDS, MASTER = "pay_cards.dat", "pay_master.dat"
ROWS = ["12", "11", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9"]

# field, first column, last column (columns count from 1, as on the card)
FIELDS = [("INSTR", 1, 6), ("NUMBER", 7, 12), ("NAME", 13, 17), ("DATE", 18, 23), ("AMOUNT", 24, 30), ("FORM", 75, 79), ("LINE", 80, 80)]
INSTRUCTIONS = {"ADDHSG": "add housing money", "ADDFOD": "add food money", "ADDTRV": "pay back travel costs", "DEDFAM": "take out money sent to the family", "DEDBND": "take out a savings bond"}

SOLDIERS = [("100417", "ALDER JUNE", "0061200"), ("100428", "BIRCH TOMAS", "0068450"), ("100482", "CEDAR RUTH", "0068450"), ("100533", "DOUGLAS AMOS", "0074900"),
            ("100561", "LAUREL VIOLA", "0061200"), ("100608", "SPRUCE WALTER", "0091300"), ("100672", "HAZEL IONE", "0074900"), ("100719", "JUNIPER CARL", "0082100")]

# form, line, instruction, number, name, date, amount: what the clerk wrote
FORMS = [("00021", "1", "ADDHSG", "100417", "ALDER", "830301", "0012500"), ("00021", "2", "DEDBND", "100428", "BIRCH", "830301", "0002500"),
         ("00021", "3", "ADDFOD", "100533", "DOUGL", "830301", "0009000"), ("00021", "4", "DEDFAM", "100561", "LAURE", "830315", "0005000"),
         ("00022", "1", "ADDHSG", "100482", "CEDAR", "830301", "0014000"), ("00022", "2", "DEDBND", "100608", "SPRUC", "830401", "0005000"),
         ("00022", "3", "ADDHSG", "100672", "HAZEL", "830213", "0013000"), ("00022", "4", "ADDFOD", "100719", "JUNIP", "830301", "0007500"),
         ("00023", "1", "DEDFAM", "100417", "ALDER", "830401", "0010000"), ("00023", "2", "ADDTRV", "100608", "SPRUC", "830315", "0016000")]

# form and line, field, what was punched instead
MISTAKES = [("000213", "AMOUNT", "00090O0"), ("000221", "NUMBER", "100428"), ("000223", "DATE", "830231"), ("000224", "AMOUNT", "0075000")]
FED_TWICE = "000212"


def put(card, field, value):
    first, last = next((a, b) for name, a, b in FIELDS if name == field)
    width = last - first + 1
    if len(value) > width:
        raise ValueError(f"{field} has {width} columns; {value!r} needs {len(value)}")
    for ch in value:
        holes(ch)
    return card[:first - 1] + value.ljust(width) + card[last:]


def get(card, field):
    first, last = next((a, b) for name, a, b in FIELDS if name == field)
    return card[first - 1:last]


def punch(form, line, instruction, number, name, date, amount):
    card = " " * 80
    for field, value in zip(("FORM", "LINE", "INSTR", "NUMBER", "NAME", "DATE", "AMOUNT"), (form, line, instruction, number, name, date, amount)):
        card = put(card, field, value)
    return card


def control_card():
    return f"CONTRL{len(FORMS):04}{sum(int(f[6]) for f in FORMS):09}".ljust(80)


def new_deck():
    cards = {f[0] + f[1]: punch(*f) for f in FORMS}
    for form_line, field, value in MISTAKES:
        cards[form_line] = put(cards[form_line], field, value)
    return [control_card(), *cards.values(), cards[FED_TWICE]]


def form_totals():
    """What the clerk added up on each paper form, before anyone touched the keypunch. The lesson Follow the Ring uses it."""
    amounts = {}
    for f in FORMS:
        amounts.setdefault(f[0], []).append(int(f[6]))
    return ["FORM,LINES,TOTAL"] + [f"{form},{len(a)},{sum(a) / 100:.2f}" for form, a in amounts.items()]


def holes(ch):
    """The rows punched for one character: a digit is one hole, a letter is a zone hole and a digit hole."""
    if ch == " ":
        return []
    if "0" <= ch <= "9":
        return [ch]
    if "A" <= ch <= "I":
        return ["12", str(ord(ch) - ord("A") + 1)]
    if "J" <= ch <= "R":
        return ["11", str(ord(ch) - ord("J") + 1)]
    if "S" <= ch <= "Z":
        return ["0", str(ord(ch) - ord("S") + 2)]
    raise ValueError(f"this keypunch has only capital letters, digits and the space bar, not {ch!r}")


def draw(card):
    ruler = "".join(str(c // 10) if c % 10 == 0 else " " for c in range(1, 81)), "".join(str(c % 10) for c in range(1, 81))
    lines = ["      " + card] + [f"  {row:>2}  " + "".join("#" if row in holes(ch) else "." for ch in card) for row in ROWS]
    return "\n".join(lines + ["      " + r for r in ruler])


def write(folder, name, lines):
    folder.mkdir(parents=True, exist_ok=True)
    (folder / name).write_text("\n".join(lines) + "\n", encoding="ascii", newline="\n")


def read(folder):
    try:
        return [line.ljust(80) for line in (folder / CARDS).read_text(encoding="ascii").splitlines()]
    except FileNotFoundError:
        raise ValueError("there is no deck yet: python deck.py new") from None


def pick(deck, position):
    # card 0 is the control card
    if not position.isdigit() or not 1 <= int(position) < len(deck):
        raise ValueError(f"the deck has cards 1 to {len(deck) - 1}")
    return int(position)


def run():
    (COBOL / "bin").mkdir(parents=True, exist_ok=True)
    program = COBOL / "bin" / ("pay_cards.exe" if sys.platform == "win32" else "pay_cards")
    try:
        subprocess.run(["cobc", "-x", "-free", str(COBOL / "src/pay_cards.cob"), "-o", str(program)], check=True)
    except FileNotFoundError:
        raise ValueError("GnuCOBOL (cobc) is not on this computer's path") from None
    return subprocess.run([str(program)], cwd=COBOL / "bin").returncode


def main(args):
    data = COBOL / "data"
    match args:
        case ["new"]:
            write(data, MASTER, [n + name.ljust(20) + pay for n, name, pay in SOLDIERS])
            write(data, CARDS, new_deck())
            write(data, "pay_forms.csv", form_totals())
            for name in ("office", "counter"):  # the hand-over scripts make their tables here
                (COBOL.parents[1] / "tmp/pay_history" / name / "schemas").mkdir(parents=True, exist_ok=True)
            print(f"{len(new_deck()) - 1} cards and a control card are in {data / CARDS}")
        case ["forms"]:
            for at, (form, line, instruction, number, name, date, amount) in enumerate(FORMS):
                if line == "1":
                    print(("" if at == 0 else "\n") + f"FORM {form}")
                print(f"  {line}  {instruction}{number}{name:<5}{date}{amount}")
            print("\nNot printed on the form: boxes " + ", ".join(f"{first}-{last} {field}" for field, first, last in FIELDS[:5]))
            for instruction, meaning in INSTRUCTIONS.items():
                print(f"{instruction}  {meaning}")
            print(f"{len(FORMS)} lines, total {sum(int(f[6]) for f in FORMS) / 100:.2f}")
        case ["show", position]:
            deck = read(data)
            card = deck[pick(deck, position)]
            print(draw(card))
            for field, first, last in FIELDS:
                print(f"  {field:<7} columns {first:>2}-{last:<2}  {get(card, field)}")
        case ["rekey", position, field, value]:
            deck = read(data)
            at = pick(deck, position)
            if field.upper() not in [f[0] for f in FIELDS]:
                raise ValueError("the fields are " + ", ".join(f[0] for f in FIELDS))
            was = get(deck[at], field.upper())
            deck[at] = put(deck[at], field.upper(), value)
            write(data, CARDS, deck)
            print(f"card {at} {field.upper()}: was {was}, now {get(deck[at], field.upper())}")
        case ["pull", position]:
            deck = read(data)
            card = deck.pop(pick(deck, position))
            write(data, CARDS, deck)
            print(f"pulled the card for form {get(card, 'FORM')} line {get(card, 'LINE')}; {len(deck) - 1} cards left")
        case ["run"]:
            return run()
        case _:
            print(__doc__)
            return 2
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except ValueError as problem:
        sys.exit(str(problem))
