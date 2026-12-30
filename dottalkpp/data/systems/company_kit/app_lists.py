"""The lists of an app that any company can show: its books, its people, its recipes, what it buys, and the statements. Plain SELECTs that run in the
engine and in SQLite alike. An app's own lists are in its own file (orf_app_reports.py, ltc_app_reports.py); app_maker.py writes them all as tables.

    QUESTIONS   what lists are built from. Their names start with Q_; no screen shows one
    Lists       what a screen or a report shows, V_ and R_, each with captions for its columns. A company calls the methods in the order it wants

A list reads the tables each time it is shown, so a step done on an input form shows at once. Numbers of orders, runs and invoices are shown plain
(926, not 0000000926), which the steps take too. Money and stock are never kept twice: what is owed or promised is worked out here.
"""
from __future__ import annotations

THIS_YEAR = "2026-01-01"        # the generated year is before this day, what you do in the app after it
TODAY = "(SELECT MAX(DAY) FROM ENTRIES)"      # the last day in the books
MONEY, QTY, WHOLE, DAY = "N13.2", "N13.3", "I", "D"


def no(column, name):
    return f"CAST({column} AS INT) AS {name}"


def names(cols):
    return ", ".join(c[0] for c in cols)



def words(column, pairs, other):
    return f"CASE {column} " + " ".join(f"WHEN '{k}' THEN '{v}'" for k, v in pairs) + f" ELSE {other} END"


def quoted(items):
    return ", ".join("'" + x + "'" for x in items)


def amounts(plus, sign):
    """The two columns of a statement, summed: 2025 and since. sign turns a credit into a plus."""
    return ", ".join(f"{sign}SUM(CASE WHEN ACCOUNT IN ({quoted(plus)}) THEN {c} ELSE 0 END) AS {c}" for c in ("BEFORE", "SINCE"))


def lines_of(ALL, sections):
    """One row for each line of a statement, in one pass over the accounts: sections is [(its name, its lines)], ALL the books.Lines of the company."""
    number, title, place, sign, inside, n = [], [], [], [], [], 0
    for section, lines in sections:
        for line in lines:
            n += 10
            accounts, way = ALL[line]
            inside += accounts
            number.append(f"WHEN ACCOUNT IN ({quoted(accounts)}) THEN {n}")
            title.append((n, line.replace("'", "''")))
            place.append((n, section))
            if way < 0:
                sign.append(n)
    amount = lambda c: f"ROUND(CASE WHEN g.NO IN ({', '.join(map(str, sign)) or '0'}) THEN 0 - g.{c} ELSE g.{c} END, 2) AS {c}"  # noqa: E731
    grouped = (f"SELECT CASE {' '.join(number)} END AS NO, SUM(BEFORE) AS BEFORE, SUM(SINCE) AS SINCE FROM Q_YEARS WHERE ACCOUNT IN ({quoted(inside)}) "
               f"GROUP BY CASE {' '.join(number)} END")
    return (f"SELECT g.NO AS NO, CASE {' '.join(f'WHEN g.NO = {k} THEN {chr(39)}{v}{chr(39)}' for k, v in place)} END AS SECTION, "
            f"CASE {' '.join(f'WHEN g.NO = {k} THEN {chr(39)}{v}{chr(39)}' for k, v in title)} END AS LINE, {amount('BEFORE')}, {amount('SINCE')} FROM ({grouped}) g")


def sum_row(ALL, at, section, text, lines, sign="0 - "):
    return f"SELECT {at} AS NO, '{section}' AS SECTION, '{text}' AS LINE, {amounts([a for x in lines for a in ALL[x][0]], sign)} FROM Q_YEARS"


def statements(lines):
    """{Q_PROFIT, Q_OWNS}: the statements, each line and each sum a row. lines: the company's books.Lines."""
    ALL, costs = lines.ALL, [x for x in lines.PROFIT if x not in lines.INCOME]
    n = len(lines.OWN) * 10 + 5
    return {"Q_PROFIT": " UNION ALL ".join([
        lines_of(ALL, [("What came in", lines.INCOME), ("What it cost", costs)]),
        sum_row(ALL, len(lines.INCOME) * 10 + 5, "What came in", "EVERYTHING THAT CAME IN", lines.INCOME),
        sum_row(ALL, 900, "What it cost", "EVERYTHING IT COST", costs, ""),
        sum_row(ALL, 910, "What is left", "PROFIT", lines.PROFIT)]),
        "Q_OWNS": " UNION ALL ".join([
            lines_of(ALL, [("We own", lines.OWN), ("We owe", lines.OWE), ("The owners put in", lines.OWNERS)]),
            sum_row(ALL, n, "We own", "EVERYTHING WE OWN", lines.OWN, ""),
            sum_row(ALL, n + len(lines.OWE) * 10, "We owe", "EVERYTHING WE OWE", lines.OWE),
            sum_row(ALL, 900, "The owners'' share", "Profit since the first day", lines.PROFIT),
            sum_row(ALL, 910, "The owners'' share", "WHAT IS LEFT FOR THE OWNERS", [*lines.OWNERS, *lines.PROFIT])])}


QUESTIONS = {
    "Q_STEPS": "SELECT s.RUN AS RUN, COUNT(*) AS STEPS, COUNT(s.REPORT) AS DONE, MIN(CASE WHEN s.REPORT IS NULL THEN s.STEP ELSE 9999 END) AS NEXT_STEP "
               "FROM RUN_STEPS s GROUP BY s.RUN",
    "Q_RUNS": "SELECT r.RUN AS RUN, r.SALESORDER AS SALESORDER, r.QTY AS QTY, r.OPENED AS OPENED, r.DUE_DAY AS DUE_DAY, b.PART AS PART, b.PLANT AS PLANT, "
              "p.NAME AS NAME, q.STEPS AS STEPS, q.DONE AS DONE, COALESCE(t.ERG, '') AS ERG, COALESCE(e.NAME, '') AS ERG_NAME, COALESCE(t.WORK, '') AS WORK, "
              "COALESCE(t.MINUTES, 0) AS MINUTES FROM RUNS r JOIN Q_STEPS q ON q.RUN = r.RUN JOIN BOMS b ON b.BOM = r.BOM JOIN PARTS p ON p.PART = b.PART "
              "LEFT JOIN BOM_STEPS t ON t.BOM = r.BOM AND t.STEP = q.NEXT_STEP LEFT JOIN ERGS e ON e.ERG = t.ERG",
    "Q_USED": "SELECT RUN, PART, 0 - SUM(QTY) AS USED FROM MOVES WHERE KIND = 'USED' GROUP BY RUN, PART",
    "Q_OPEN": "SELECT r.RUN AS RUN, r.PLANT AS PLANT FROM Q_RUNS r WHERE r.DONE < r.STEPS",
    "Q_PROMISED": "SELECT p.PART AS PART, o.PLANT AS PLANT, SUM(p.QTY - COALESCE(u.USED, 0)) AS PROMISED FROM Q_OPEN o JOIN RUN_PARTS p ON p.RUN = o.RUN "
                  "LEFT JOIN Q_USED u ON u.RUN = p.RUN AND u.PART = p.PART GROUP BY p.PART, o.PLANT",
    "Q_CAME": "SELECT PURCHASE, MIN(DAY) AS CAME FROM MOVES WHERE KIND = 'BOUGHT' GROUP BY PURCHASE",
    "Q_COMING": "SELECT l.PART AS PART, h.PLANT AS PLANT, SUM(l.QTY) AS COMING FROM PURCH_LINES l JOIN PURCHASES h ON h.PURCHASE = l.PURCHASE "
                "LEFT JOIN Q_CAME c ON c.PURCHASE = l.PURCHASE WHERE c.CAME IS NULL GROUP BY l.PART, h.PLANT",
    "Q_COST": "SELECT PURCHASE, SUM(ROUND(QTY * PRICE / PRICE_PER, 2)) AS AMOUNT FROM PURCH_LINES GROUP BY PURCHASE",
    "Q_BILLED": "SELECT l.PURCHASE AS PURCHASE, MIN(l.BILL) AS BILL FROM BILL_LINES l GROUP BY l.PURCHASE",
    "Q_BILLS": "SELECT BILL, SUM(CASE WHEN SETTLED_BY IS NULL THEN 0 - AMOUNT ELSE 0 END) AS TO_PAY, SUM(CASE WHEN AMOUNT < 0 THEN 0 - AMOUNT ELSE 0 END) AS AMOUNT "
               "FROM ENTRY_LINES WHERE ACCOUNT = '211000' AND BILL IS NOT NULL GROUP BY BILL",
    "Q_BUYS": "SELECT h.PURCHASE AS PURCHASE, s.NAME AS SUPPLIER, h.SUPPLIER AS SUPPLIER_NO, h.PLANT AS PLANT, h.ORDERED AS ORDERED, h.DUE AS DUE, c.CAME AS CAME, k.AMOUNT AS AMOUNT, "
              "CASE WHEN h.ORDERED IS NULL THEN 'Asked for' WHEN c.CAME IS NULL AND h.DUE < " + TODAY + " THEN 'Late' WHEN c.CAME IS NULL THEN 'On its way' "
              "WHEN b.BILL IS NULL THEN 'Here, no bill yet' WHEN w.TO_PAY > 0 THEN 'Bill to pay' ELSE 'Paid' END AS STATE FROM PURCHASES h "
              "JOIN SUPPLIERS s ON s.SUPPLIER = h.SUPPLIER JOIN Q_COST k ON k.PURCHASE = h.PURCHASE LEFT JOIN Q_CAME c ON c.PURCHASE = h.PURCHASE "
              "LEFT JOIN Q_BILLED b ON b.PURCHASE = h.PURCHASE LEFT JOIN Q_BILLS w ON w.BILL = b.BILL",
    "Q_OWING": "SELECT b.BILL AS BILL, s.NAME AS SUPPLIER, b.SUPPLIER AS SUPPLIER_NO, b.DAY AS DAY, b.DAY + s.PAY_DAYS AS PAY_BY, w.AMOUNT AS AMOUNT, w.TO_PAY AS TO_PAY "
               "FROM BILLS b JOIN SUPPLIERS s ON s.SUPPLIER = b.SUPPLIER JOIN Q_BILLS w ON w.BILL = b.BILL",
    "Q_YEARS": "SELECT l.ACCOUNT AS ACCOUNT, SUM(CASE WHEN e.DAY < '" + THIS_YEAR + "' THEN l.AMOUNT ELSE 0 END) AS BEFORE, "
               "SUM(CASE WHEN e.DAY < '" + THIS_YEAR + "' THEN 0 ELSE l.AMOUNT END) AS SINCE, SUM(l.AMOUNT) AS BALANCE, COUNT(*) AS LINES "
               "FROM (SELECT ENTRY, ACCOUNT, AMOUNT FROM ENTRY_LINES) l JOIN (SELECT ENTRY, DAY FROM ENTRIES) e ON e.ENTRY = l.ENTRY GROUP BY l.ACCOUNT",   # only these columns: Q_OWNS reads this five times
}

# ------------------------------------------------------------------ columns: (name, type, caption, help)
ORDER = ("SALESORDER", "I", "Order", "Order number")
STEP_COLS = [("STEP", "I", "Step", "Step of the recipe"), ("ERG_NAME", "C40", "Erg", "Where it is done"), ("WORK", "C40", "Work", "What is done"),
             ("MAKES", "C40", "Hands on", "What it hands to the next step"), ("PLANNED", QTY, "Planned minutes", "Labor minutes the recipe gives it"),
             ("MINUTES", QTY, "Minutes it took", "Labor minutes reported"), ("NAME", "C40", "Done by", "Who did it"), ("DONE_DAY", DAY, "Done on", "Day it was done")]
STEPS = ("s.STEP AS STEP, e.NAME AS ERG_NAME, t.WORK AS WORK, t.MAKES AS MAKES, t.MINUTES * r.QTY AS PLANNED, s.MINUTES AS MINUTES, w.NAME AS NAME, s.DONE_DAY AS DONE_DAY "
         "FROM RUN_STEPS s JOIN RUNS r ON r.RUN = s.RUN JOIN BOM_STEPS t ON t.BOM = r.BOM AND t.STEP = s.STEP JOIN ERGS e ON e.ERG = t.ERG "
         "LEFT JOIN RUN_CREW c ON c.RUN = s.RUN AND c.STEP = s.STEP LEFT JOIN PEOPLE w ON w.PERSON = c.PERSON")
BOM = ("BOM", "C8", "Recipe", "Recipe number")
PART = ("PART", "C40", "Part no.", "Part number")
NAME = ("NAME", "C40", "What", "What it is")
PURCHASE = ("PURCHASE", "C10", "Purchase", "Purchase number")
BILL_COLS = [("BILL", "C10", "Bill", "Bill number"), ("SUPPLIER", "C40", "Supplier", "Who sent it"), ("DAY", DAY, "Came on", "Day it came"), ("PAY_BY", DAY, "Pay by", "Last day to pay it"),
             ("AMOUNT", MONEY, "Asks for", "What it asks for"), ("TO_PAY", MONEY, "Still to pay", "What we have not paid")]
ENTRY = ("ENTRY", "C10", "Entry", "Entry number; an invoice's entry has the invoice's number")
ACCOUNT = ("ACCOUNT", "C6", "Account", "Account number")
PERSON = ("PERSON", "C6", "Number", "Person number")
TWO_YEARS = [("SECTION", "C24", "Part", "Part of the statement"), ("LINE", "C48", "Line", "Line"), ("BEFORE", MONEY, "2025", "The generated year"),
             ("SINCE", MONEY, "2026 so far", "What the steps in this app added"), ("NOW", MONEY, "Together", "Both")]
SUPPLIER = ("SUPPLIER", "C10", "Supplier no.", "Supplier number")
KINDS = dict((
    ("APPLIED", "Deposit used"), ("BILL", "Supplier bill"), ("COSTS", "Costs of the month"), ("HOURS", "Hours at an Erg"), ("INVOICE", "Invoice"),
    ("LOAN", "Bank loan"), ("MOVE", "Goods moved"), ("OFFPLAN", "Off the planned cost"), ("OPENING", "Opening balance"), ("OURTAX", "Business tax"),
    ("PAID", "We paid"), ("PAYRUN", "Pay day"), ("PAYTAX", "Payroll taxes paid"), ("RECEIVED", "Money came in"), ("SALESTAX", "Sales tax paid"),
    ("UNFINISHED", "Unfinished work"), ("WARRANTY", "Set aside for warranty"), ("WEAR", "Wear on equipment")))


def shared(*asked):
    """{name: question} of the questions above, for a company to put among its own in the order they build on each other."""
    return {name: QUESTIONS[name] for name in asked}


class Lists:
    """run: how the company shows a run, a column like ORDER. kinds: its words for some kinds of entry. plants: what the plant numbers mean.
    no_plant: who has no plant."""

    def __init__(self, run, kinds, plants="Plant", no_plant="Empty for the office"):
        self.lists, self.RUN, self.PLANT, self.no_plant = [], run, ("PLANT", "C4", "Plant", plants), no_plant
        self.kind = words("e.KIND", {**KINDS, **kinds}.items(), "e.KIND")
        self.BUY_COLS = [PURCHASE, ("STATE", "C20", "Where it stands", "On its way, here, or paid"), ("SUPPLIER", "C40", "Supplier", "Who sells it"), self.PLANT,
                    ("ORDERED", DAY, "Ordered", "Day it was ordered"), ("DUE", DAY, "Due", "Day it should arrive"), ("CAME", DAY, "Came", "Day it arrived"),
                    ("AMOUNT", MONEY, "Price", "Price agreed for all of it")]

    def add(self, name, desc, cols, sql):
        self.lists.append(dict(name=name, desc=desc, cols=cols, sql=sql))

    # ---- the shop
    def run_steps(self):
        self.add("V_RUN_STEPS", f"The steps of a {self.RUN[2].lower()}", [self.RUN, *STEP_COLS], f"SELECT {no('r.RUN', 'RUN')}, {STEPS} ORDER BY RUN, STEP")

    def recipes(self):
        self.add("V_COOKBOOK", "The recipes: how each thing is made", [
            BOM, ("NAME", "C40", "Makes", "What it makes"), self.PLANT, ("VERSION", "I", "Version", "1 for the first"),
            ("STEPS", "I", "Steps", "How many steps"), ("HOURS", QTY, "Labor hours", "For one"), ("FROM_DAY", DAY, "Used from", f"First day a {self.RUN[2].lower()} may use it")],
            "SELECT b.BOM AS BOM, p.NAME AS NAME, b.PLANT AS PLANT, b.VERSION AS VERSION, COUNT(*) AS STEPS, ROUND(SUM(s.MINUTES) / 60.0, 1) AS HOURS, b.FROM_DAY AS FROM_DAY "
            "FROM BOMS b JOIN PARTS p ON p.PART = b.PART JOIN BOM_STEPS s ON s.BOM = b.BOM GROUP BY b.BOM, p.NAME, b.PLANT, b.VERSION, b.FROM_DAY ORDER BY BOM")
        self.add("V_BOM_STEPS", "A recipe's steps", [BOM, STEP_COLS[0], STEP_COLS[1], STEP_COLS[2], ("MINUTES", QTY, "Minutes", "Labor minutes for one"), STEP_COLS[3]],
            "SELECT s.BOM AS BOM, s.STEP AS STEP, e.NAME AS ERG_NAME, s.WORK AS WORK, s.MINUTES AS MINUTES, s.MAKES AS MAKES FROM BOM_STEPS s JOIN ERGS e ON e.ERG = s.ERG ORDER BY BOM, STEP")
        self.add("V_BOM_PARTS", "A recipe's parts", [BOM, ("STEP", "I", "At step", "Step that takes it in"), ("NAME", "C40", "Part", "Part"), ("QTY", QTY, "For one", "Quantity for one"),
                                               ("UNIT", "C3", "Unit", "Unit it is counted in"), ("OFFCUT", "N5.2", "Offcuts %", "Planned offcuts, percent")],
            "SELECT l.BOM AS BOM, l.STEP AS STEP, p.NAME AS NAME, l.QTY AS QTY, p.UNIT AS UNIT, l.OFFCUT AS OFFCUT FROM BOM_LINES l JOIN PARTS p ON p.PART = l.PART ORDER BY BOM, STEP, NAME")

    # ---- buying
    def offers(self):
        self.add("V_OFFERS", "Who sells it to us", [
            PART, ("SUPPLIER", "C40", "Supplier", "Who sells it"), ("PRICE", MONEY, "Price", "Price"), ("PRICE_PER", "I", "for", "this many"), ("UNIT", "C3", "Unit", "Unit"),
            ("DAYS", "I", "Days", "Days from order to arrival")],
            "SELECT o.PART AS PART, s.NAME AS SUPPLIER, o.PRICE AS PRICE, o.PRICE_PER AS PRICE_PER, p.UNIT AS UNIT, o.DAYS AS DAYS FROM OFFERS o JOIN SUPPLIERS s ON s.SUPPLIER = o.SUPPLIER "
            "JOIN PARTS p ON p.PART = o.PART ORDER BY PART")

    def purchases(self):
        self.add("V_PURCHASES", "What we ordered from suppliers, the newest first", self.BUY_COLS, f"SELECT {names(self.BUY_COLS)} FROM Q_BUYS ORDER BY PURCHASE DESC")
        self.add("V_PURCHASE_LINES", "What is on a purchase", [PURCHASE, ("LINE", "I", "Line", "Line"), NAME, ("QTY", QTY, "How many", "How many"), ("UNIT", "C3", "Unit", "Unit"),
                                                         ("PRICE", MONEY, "Price", "Price agreed"), ("PRICE_PER", "I", "for", "this many"), ("AMOUNT", MONEY, "Together", "For the line")],
            "SELECT l.PURCHASE AS PURCHASE, l.LINE AS LINE, p.NAME AS NAME, l.QTY AS QTY, p.UNIT AS UNIT, l.PRICE AS PRICE, l.PRICE_PER AS PRICE_PER, "
            "ROUND(l.QTY * l.PRICE / l.PRICE_PER, 2) AS AMOUNT FROM PURCH_LINES l JOIN PARTS p ON p.PART = l.PART ORDER BY PURCHASE, LINE")
        self.add("V_BILLS", "Suppliers' bills, the newest first", BILL_COLS, f"SELECT {names(BILL_COLS)} FROM Q_OWING ORDER BY BILL DESC")

    def of_a_supplier(self):
        self.add("V_THEIR_PURCHASES", "What we ordered from a supplier", [SUPPLIER] + self.BUY_COLS[:2] + self.BUY_COLS[3:],
            f"SELECT SUPPLIER_NO AS SUPPLIER, {names(self.BUY_COLS[:2] + self.BUY_COLS[3:])} FROM Q_BUYS ORDER BY PURCHASE DESC")
        self.add("V_THEY_SELL", "What a supplier sells us", [SUPPLIER] + [PART, NAME, ("PRICE", MONEY, "Price", "Price"), ("PRICE_PER", "I", "for", "this many"), ("UNIT", "C3", "Unit", "Unit"),
                                                              ("DAYS", "I", "Days", "Days from order to arrival")],
            "SELECT o.SUPPLIER AS SUPPLIER, o.PART AS PART, p.NAME AS NAME, o.PRICE AS PRICE, o.PRICE_PER AS PRICE_PER, p.UNIT AS UNIT, o.DAYS AS DAYS FROM OFFERS o "
            "JOIN PARTS p ON p.PART = o.PART ORDER BY SUPPLIER, NAME")

    # ---- the books, and people. No pay: PAYRATES and PAYLINES are in no app at all
    def books(self):
        self.add("V_ENTRIES", "What happened, in dollars, the newest first", [
            ENTRY, ("DAY", DAY, "Day", "Day"), ("KIND", "C24", "What happened", "What happened"), ("SOURCE", "C12", "From", "The paper it came from"),
            ("AMOUNT", MONEY, "Dollars", "All its debits together, which are its credits too"), ("LINES", "I", "Lines", "How many lines")],
            f"SELECT e.ENTRY AS ENTRY, e.DAY AS DAY, {self.kind} AS KIND, e.SOURCE AS SOURCE, "
            "SUM(CASE WHEN l.AMOUNT > 0 THEN l.AMOUNT ELSE 0 END) AS AMOUNT, COUNT(*) AS LINES FROM ENTRIES e JOIN ENTRY_LINES l ON l.ENTRY = e.ENTRY "
            "GROUP BY e.ENTRY, e.DAY, e.KIND, e.SOURCE ORDER BY DAY DESC, ENTRY DESC LIMIT 200")
        self.add("V_ENTRY_LINES", "The lines of an entry: they add up to zero", [
            ENTRY, ("LINE", "I", "Line", "Line"), ("ACCOUNT", "C6", "Account", "Account"), ("NAME", "C40", "Its name", "The account's name"), ("AMOUNT", MONEY, "Dollars", "Plus is a debit, minus a credit"),
            ("PART", "C40", "Part no.", "Part it is about"), self.RUN, ORDER],
            f"SELECT l.ENTRY AS ENTRY, l.LINE AS LINE, l.ACCOUNT AS ACCOUNT, a.NAME AS NAME, l.AMOUNT AS AMOUNT, l.PART AS PART, {no('l.RUN', 'RUN')}, {no('l.SALESORDER', 'SALESORDER')} "
            "FROM ENTRY_LINES l JOIN ACCOUNTS a ON a.ACCOUNT = l.ACCOUNT ORDER BY ENTRY, LINE")
        self.add("V_ACCOUNTS", "Every account and what is in it", [
            ACCOUNT, ("NAME", "C40", "Name", "Its name"), ("KIND", "C24", "Kind", "What it tells"), ("BEFORE", MONEY, "At the end of 2025", "Plus is a debit, minus a credit"),
            ("SINCE", MONEY, "Since then", "What the steps in this app changed"), ("BALANCE", MONEY, "Now", "Both together"), ("LINES", "I", "Lines", "Lines in the books")],
            "SELECT a.ACCOUNT AS ACCOUNT, a.NAME AS NAME, " + words("a.KIND", (("OWN", "We own"), ("OWE", "We owe"), ("OWNERS", "The owners put in"), ("INCOME", "Came in"), ("COST", "Cost"),
                                                                                  ("INSIDE", "Between Ergs and runs")), "a.KIND") +
            " AS KIND, y.BEFORE AS BEFORE, y.SINCE AS SINCE, y.BALANCE AS BALANCE, y.LINES AS LINES FROM ACCOUNTS a JOIN Q_YEARS y ON y.ACCOUNT = a.ACCOUNT ORDER BY ACCOUNT")
        self.add("V_ACCOUNT_LINES", "What went into an account, the newest first", [
            ACCOUNT, ("DAY", DAY, "Day", "Day"), ("KIND", "C24", "What happened", "What happened"), ("AMOUNT", MONEY, "Dollars", "Plus is a debit, minus a credit"),
            ("ENTRY", "C10", "Entry", "Entry in the books"), ORDER, self.RUN],
            f"SELECT l.ACCOUNT AS ACCOUNT, e.DAY AS DAY, {self.kind} AS KIND, l.AMOUNT AS AMOUNT, l.ENTRY AS ENTRY, "
            f"{no('l.SALESORDER', 'SALESORDER')}, {no('l.RUN', 'RUN')} FROM (SELECT ENTRY, ACCOUNT, AMOUNT, SALESORDER, RUN FROM ENTRY_LINES) l "
            "JOIN (SELECT ENTRY, DAY, KIND FROM ENTRIES) e ON e.ENTRY = l.ENTRY ORDER BY DAY DESC, ENTRY DESC")   # only these columns, like Q_YEARS
        self.add("V_EQUIPMENT", "What the shop owns to work with", [
            ("ITEM", "C10", "Item", "Item"), ("NAME", "C40", "What it is", "What it is"), ("CENTER", "C40", "Used by", "Cost center that uses it"), ("FROM_DAY", DAY, "On the books from", "First day"),
            ("WORTH", MONEY, "Worth that day", "What it was worth that day"), ("YEARS", "I", "Years left", "From that day")],
            "SELECT q.ITEM AS ITEM, q.NAME AS NAME, c.NAME AS CENTER, q.FROM_DAY AS FROM_DAY, q.WORTH AS WORTH, q.YEARS AS YEARS FROM EQUIPMENT q "
            "JOIN COSTCENTERS c ON c.COSTCENTER = q.COSTCENTER ORDER BY ITEM")

    def people(self):
        self.add("V_PEOPLE", "Who works here. What they are paid is not in this app", [
            PERSON, ("NAME", "C40", "Name", "Name"), ("JOB", "C40", "Job", "Job"), ("TEAM", "C6", "Team", "OFFICE or FLOOR"), ("PLANT", "C4", "Plant", self.no_plant),
            ("BOSS", "C40", "Reports to", "Who they report to"), ("FIRST_DAY", DAY, "First day", "First day"), ("LAST_DAY", DAY, "Last day", "Empty for people who stay")],
            "SELECT p.PERSON AS PERSON, p.NAME AS NAME, p.JOB AS JOB, p.TEAM AS TEAM, p.PLANT AS PLANT, b.NAME AS BOSS, p.FIRST_DAY AS FIRST_DAY, p.LAST_DAY AS LAST_DAY "
            "FROM PEOPLE p LEFT JOIN PEOPLE b ON b.PERSON = p.BOSS ORDER BY PERSON")
        self.add("V_SKILLS", "What a person is signed off for", [PERSON, ("KIND", "C8", "Kind of work", "As at the Ergs"), ("SIGNED_OFF", DAY, "Signed off", "Day they were signed off")],
            "SELECT PERSON, KIND, SIGNED_OFF FROM SKILLS ORDER BY PERSON, KIND")
        self.add("V_THEIR_WORK", "The steps a person did, the newest first", [
            PERSON, ("DONE_DAY", DAY, "Day", "Day"), ("ERG_NAME", "C40", "Erg", "Where"), ("WORK", "C40", "Work", "What they did"), ("NAME", "C40", "For", "What was being made"),
            ("MINUTES", QTY, "Minutes", "Labor minutes"), self.RUN],
            f"SELECT c.PERSON AS PERSON, s.DONE_DAY AS DONE_DAY, e.NAME AS ERG_NAME, t.WORK AS WORK, p.NAME AS NAME, s.MINUTES AS MINUTES, {no('s.RUN', 'RUN')} FROM RUN_CREW c "
            "JOIN RUN_STEPS s ON s.RUN = c.RUN AND s.STEP = c.STEP JOIN RUNS r ON r.RUN = s.RUN JOIN BOMS b ON b.BOM = r.BOM JOIN PARTS p ON p.PART = b.PART "
            "JOIN BOM_STEPS t ON t.BOM = r.BOM AND t.STEP = s.STEP JOIN ERGS e ON e.ERG = t.ERG ORDER BY DONE_DAY DESC, RUN DESC")
        self.add("V_TIME", "A person's hours in the generated year", [PERSON, ("KIND", "C24", "Kind of time", "Kind of time"), ("HOURS", QTY, "Hours", "Hours"), ("DAYS", "I", "Days", "On how many days")],
            "SELECT PERSON, " + words("KIND", (("WORK", "Work"), ("EXTRA", "Overtime"), ("HOLIDAY", "Holiday"), ("VACATION", "Vacation"), ("SICK", "Sick")), "KIND") +
            " AS KIND, SUM(HOURS) AS HOURS, COUNT(*) AS DAYS FROM TIMECARDS GROUP BY PERSON, KIND ORDER BY PERSON, HOURS DESC")

    # ---- reports
    def profit(self, note, only_used=False):
        """note: what a reader of this company's report should know, added to its title. only_used: leave out lines that never had a cent."""
        where = " WHERE BEFORE <> 0 OR SINCE <> 0" if only_used else ""
        self.add("R_PROFIT", "Profit and loss: what came in, what it cost, and what is left. " + note, TWO_YEARS, "SELECT SECTION, LINE, BEFORE, SINCE, BEFORE + SINCE AS NOW FROM Q_PROFIT" + where + " ORDER BY NO")
        self.add("R_OWNS", "What we own and what we owe", [*TWO_YEARS[:2], ("BEFORE", MONEY, "At the end of 2025", "The generated year"), ("SINCE", MONEY, "Change since then", "What the steps in this app changed"),
                                                     ("NOW", MONEY, "Now", "Both")], "SELECT SECTION, LINE, BEFORE, SINCE, BEFORE + SINCE AS NOW FROM Q_OWNS" + where + " ORDER BY NO")

    def we_owe(self):
        self.add("R_WE_OWE", "Suppliers' bills we have not paid", BILL_COLS, f"SELECT {names(BILL_COLS)} FROM Q_OWING WHERE TO_PAY > 0 ORDER BY PAY_BY, BILL")

    def coming(self):
        self.add("R_COMING", "Parts on their way to us", self.BUY_COLS, f"SELECT {names(self.BUY_COLS)} FROM Q_BUYS WHERE CAME IS NULL ORDER BY DUE, PURCHASE")

    def hours_by_erg(self):
        self.add("R_ERGS", "Hours at each Erg: planned and reported", [
            ("ERG", "C12", "Erg", "Erg"), ("NAME", "C40", "Name", "Its name"), ("STEPS", "I", "Steps done", "Steps reported there"), ("PLANNED", QTY, "Planned hours", "By the recipes"),
            ("HOURS", QTY, "Hours it took", "Reported"), ("OVER", QTY, "Over the plan", "Minus is faster than planned")],
            "SELECT e.ERG AS ERG, e.NAME AS NAME, COUNT(*) AS STEPS, ROUND(SUM(t.MINUTES * r.QTY) / 60, 1) AS PLANNED, ROUND(SUM(s.MINUTES) / 60, 1) AS HOURS, "
            "ROUND((SUM(s.MINUTES) - SUM(t.MINUTES * r.QTY)) / 60, 1) AS OVER FROM RUN_STEPS s JOIN RUNS r ON r.RUN = s.RUN JOIN BOM_STEPS t ON t.BOM = r.BOM AND t.STEP = s.STEP "
            "JOIN ERGS e ON e.ERG = t.ERG WHERE s.REPORT IS NOT NULL GROUP BY e.ERG, e.NAME ORDER BY ERG")

    def cash(self):
        self.add("R_CASH", "Money in the bank, month by month", [
            ("YEAR", "I", "Year", "Year"), ("MONTH", "I", "Month", "Month"), ("CAME_IN", MONEY, "Came in", "Into the bank"), ("WENT_OUT", MONEY, "Went out", "Out of the bank"),
            ("CHANGE", MONEY, "Change", "One less the other")],
            "SELECT YEAR(e.DAY) AS YEAR, MONTH(e.DAY) AS MONTH, SUM(CASE WHEN l.AMOUNT > 0 THEN l.AMOUNT ELSE 0 END) AS CAME_IN, SUM(CASE WHEN l.AMOUNT < 0 THEN 0 - l.AMOUNT ELSE 0 END) AS WENT_OUT, "
            "SUM(l.AMOUNT) AS CHANGE FROM ENTRY_LINES l JOIN ENTRIES e ON e.ENTRY = l.ENTRY WHERE l.ACCOUNT = '110000' GROUP BY YEAR(e.DAY), MONTH(e.DAY) ORDER BY YEAR, MONTH")
