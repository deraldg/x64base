#!/usr/bin/env python3
"""Model of DOT_LANGUAGE_REFERENCE_V1.md. It checks that document; it is not Dot.

The grammar, the reserved words and the error texts are read from the reference,
so they cannot drift from it. SQLite stands in for the SQL engine. Python 3.10+,
standard library only.

    dot_model.py                  check every program in CONFORMANCE.csv
    dot_model.py FILE.prg         check and run one program
    dot_model.py --tree FILE.prg  print how the grammar reads it
"""
import csv
import datetime as dt
import math
import re
import sqlite3
import sys
import threading
from decimal import Decimal, localcontext
from pathlib import Path

HERE = Path(__file__).resolve().parent
REFERENCE = (HERE.parent / "DOT_LANGUAGE_REFERENCE_V1.md").read_text(encoding="utf-8")
CALL_LIMIT = 1000
AREA_FUNCTIONS = set("RECNO EOF BOF FOUND DELETED RECCOUNT ERROR_STATE ERROR_GEN".split())
ENGINE_FUNCTIONS = set("""ABS ACOS ALLTRIM ASC ASIN AT ATAN ATC BETWEEN CDOW CEILING CHR CHRTRAN
CMONTH COALESCE CONCAT COS CTOD DATE DATEADD DATEDIFF DATETIME DAY DOW DTOC DTOS EMPTY EXP FLOOR
GOMONTH IFNULL INT ISNULL LEFT LEN LENGTH LIKE LOG LOWER LTRIM MAX MIN MOD MONTH NOW NULLIF NVL
PADC PADL PADR PROPER RAND RAT REPLICATE RIGHT ROUND RTRIM SECONDS SIN SPACE SQRT STR STRTRAN
STUFF SUBSTR TAN TIME TODAY TRANSFORM TRIM UPPER VAL YEAR""".split())


class DotError(Exception):
    def __init__(self, code, line=0, says=None, **values):
        self.code, self.line, self.values = code, line, values
        self.text = says if says is not None else message(code, values)


class Leave(Exception):
    def __init__(self, how, value=None):
        self.how, self.value = how, value


# ---- what is read from the reference --------------------------------------

def fenced(language, containing):
    for block in re.findall(r"```%s\n(.*?)```" % language, REFERENCE, re.S):
        if containing in block:
            return block
    raise SystemExit("the reference has no block with " + containing)


RESERVED = set(fenced("reserved", "ENDCLASS").split())
TEMPLATES = dict(re.findall(r"^\| `([A-Z_]+)` \| \w+ \| `(.*)` \|$", REFERENCE, re.M))
TEMPLATES.update({   # ids that x64base already has: src/help/helpdata_messages.cpp
    "FUNC_DEPTH": "Call to {name} exceeds the maximum call depth of {limit}.",
    "FUNC_PARAM_COUNT": "{name} takes {expected} argument(s) but got {actual}.",
    "FUNC_UNDEFINED": "No function named {name} is defined.",
    "FUNC_REDEFINE_BUILTIN": "{name} is a built-in function and cannot be redefined.",
    "FUNC_NAME_CONFLICT": "{name} is already defined by {origin}.",
    "LOCAL_REDECLARED": "Variable {name} is already declared in this function.",
    "RETURN_OUTSIDE_FRAME": "RETURN is allowed only inside a function.",
    "ARRAY_INDEX_RANGE": "Array index {index} is outside the valid range 1..{length}.",
})


def message(code, values):
    return re.sub(r"\{(\w+)\}", lambda m: str(values.get(m[1], m[0])), TEMPLATES.get(code, code))


def read_grammar():
    """Turn the EBNF text into nested tuples."""
    rules, parts = {}, re.split(r"^(\w+)\s*:=", fenced("text", "program      :="), flags=re.M)
    for name, body in zip(parts[1::2], parts[2::2]):
        words = re.findall(r'"[^"]+"|\w+|[\[\]{}()|]', body)
        at = 0

        def choice(stop):
            nonlocal at
            options, series = [], []
            while at < len(words) and words[at] != stop:
                word = words[at]
                at += 1
                if word == "|":
                    options.append(("seq", series))
                    series = []
                elif word in "[{(":
                    inner = choice({"[": "]", "{": "}", "(": ")"}[word])
                    at += 1
                    series.append(({"[": "opt", "{": "many", "(": "group"}[word], inner))
                elif word[0] == '"':
                    series.append(("word", word[1:-1]))
                else:
                    series.append(("rule", word))
            return ("or", options + [("seq", series)])

        rules[name] = choice(None)
    return rules


GRAMMAR = read_grammar()

# ---- lines and words -------------------------------------------------------

TOKEN = re.compile(r"""\s*(?:
    (?P<DATE>\{\^[^}]*\}) | (?P<DOTTED>\.(?:T|F|NULL)\.) | (?P<NUMBER>\d+(?:\.\d+)?|\.\d+)
  | (?P<TEXT>"(?:[^"]|"")*"|'(?:[^']|'')*') | (?P<WORD>[A-Za-z_]\w*)
  | (?P<SIGN><>|!=|<=|>=|[-+*/=<>()\[\]{},.?]))""", re.X | re.I | re.A)
QUOTED = r'"(?:[^"]|"")*"|\'(?:[^\']|\'\')*\''


def strip_comment(line):
    found = re.match(r"(?:%s|(?!&&).)*" % QUOTED, line)
    return found[0].rstrip()


def words_of(source):
    """Tokens as (kind, text, line). SQL text is one token."""
    out, lines, at = [], source.lstrip("\ufeff").splitlines(), 0
    while at < len(lines):
        start, text = at + 1, strip_comment(lines[at])
        at += 1
        while text.endswith(";") and at < len(lines):
            text = text[:-1] + " " + strip_comment(lines[at])
            at += 1
        if not text.strip():
            continue
        if re.match(r"\s*(INSERT|UPDATE|DELETE)\b", text, re.I):
            out += [("SQL", text.strip(), start), ("NEWLINE", "", start)]
            continue
        where = 0
        while text[where:].strip():
            found = TOKEN.match(text, where)
            if not found:
                raise DotError("DOT_SYNTAX", start, text=text[where:].strip()[:20])
            kind, word = found.lastgroup, found[found.lastgroup]
            if kind == "DOTTED":
                kind, word = "WORD", {".T.": "TRUE", ".F.": "FALSE", ".NULL.": "NULL"}[word.upper()]
            if kind == "DATE":
                make_date(word, start)
            out.append((kind, word, start))
            where = found.end()
        out.append(("NEWLINE", "", start))
        if out[-2][1].upper() == "QUERY" and (len(out) < 3 or out[-3][1] != "."):
            body = []
            while at < len(lines) and strip_comment(lines[at]).strip().upper() != "ENDQUERY":
                body.append(strip_comment(lines[at]))
                at += 1
            if at == len(lines):
                raise DotError("DOT_BLOCK", start, opener="QUERY", closer="ENDQUERY")
            out += [("SQL", "\n".join(body).strip(), start + 1), ("NEWLINE", "", at)]
    return out


CLOSERS = {"FUNCTION": "ENDFUNC", "CLASS": "ENDCLASS", "METHOD": "ENDMETHOD", "IF": "ENDIF",
           "FOR": "ENDFOR", "WHILE": "ENDWHILE", "WALK": "ENDWALK", "USING": "ENDUSING",
           "TRY": "ENDTRY", "TRANSACTION": "ENDTRANSACTION"}


def check_blocks(tokens):
    open_blocks, first = [], True
    for kind, text, line in tokens:
        word = text.upper() if kind == "WORD" and first else ""
        first = kind == "NEWLINE"
        if word in CLOSERS:
            open_blocks.append((word, line))
        elif word in CLOSERS.values():
            if not open_blocks:
                raise DotError("DOT_SYNTAX", line, text=word)
            opener, at = open_blocks.pop()
            if CLOSERS[opener] != word:
                raise DotError("DOT_BLOCK", at, opener=opener, closer=CLOSERS[opener])
    if open_blocks:
        opener, at = open_blocks.pop()
        raise DotError("DOT_BLOCK", at, opener=opener, closer=CLOSERS[opener])


# ---- parsing with the grammar of the reference ------------------------------

class Node(list):
    """One use of a grammar rule. Its items are Nodes and (kind, text, line)."""
    def __init__(self, rule, items, line):
        super().__init__(items)
        self.rule, self.line = rule, line

    def nodes(self, rule=None):
        return [i for i in self if isinstance(i, Node) and rule in (None, i.rule)]

    def one(self, rule):
        found = self.nodes(rule)
        return found[0] if found else None

    def has(self, word):
        return any(not isinstance(i, Node) and i[1].upper() == word for i in self)

    def names(self):
        """Names in this rule, in order: words that are not written in the grammar."""
        return [i[1].upper() for i in self if not isinstance(i, Node) and i[0] == "NAME"]


def parse(tokens):
    memo, furthest = {}, 0

    def match(what, at):
        nonlocal furthest
        kind, body = what
        if kind in ("or", "group"):
            if kind == "group":
                return match(body, at)
            for option in body:
                found = match(option, at)
                if found:
                    return found
            return None
        if kind == "seq":
            items = []
            for part in body:
                found = match(part, at)
                if not found:
                    return None
                items += found[0]
                at = found[1]
            return items, at
        if kind == "opt":
            return match(body, at) or ([], at)
        if kind == "many":
            items = []
            while (found := match(body, at)) and found[1] > at:
                items += found[0]
                at = found[1]
            return items, at
        if kind == "rule" and body in GRAMMAR:
            if (body, at) not in memo:
                found = match(GRAMMAR[body], at)
                line = tokens[at][2] if at < len(tokens) else 0
                memo[body, at] = found and ([Node(body, found[0], line)], found[1])
            return memo[body, at]
        furthest = max(furthest, at)
        if at >= len(tokens):
            return None
        have, text, line = tokens[at]
        if kind == "word":
            ok = have in ("WORD", "SIGN") and text.upper() == body
            return ([("LITERAL", text, line)], at + 1) if ok else None
        if body in ("NAME", "WORD"):
            ok = have == "WORD" and (body == "WORD" or text.upper() not in RESERVED)
            return ([("NAME", text, line)], at + 1) if ok else None
        return ([(have, text, line)], at + 1) if have == body else None

    found = match(("rule", "program"), 0)
    if not found or found[1] < len(tokens):
        where = tokens[min(furthest, len(tokens) - 1)]
        raise DotError("DOT_SYNTAX", where[2], text=where[1] or "the end of the line")
    return found[0][0]


# ---- the check before anything runs -----------------------------------------

class Check:
    def __init__(self, program):
        self.errors, self.functions, self.classes = [], {}, {}
        items = [i.nodes()[0] for i in program.nodes("item")]
        for node in items:
            if node.rule in ("function", "class"):
                name = node.names()[0]
                if name in ENGINE_FUNCTIONS | AREA_FUNCTIONS:
                    self.add("FUNC_REDEFINE_BUILTIN", node.line, name=name)
                if name in self.functions or name in self.classes:
                    self.add("FUNC_NAME_CONFLICT", node.line, name=name, origin="this program")
                (self.functions if node.rule == "function" else self.classes)[name] = node
        self.public = {n for p in every(program, "public") for i in p.nodes() for n in i.names()}
        self.file = set(program.one("parameters").one("names").names() if program.one("parameters") else [])
        for node in items:
            if node.rule == "statement" and node.one("local"):
                self.file |= {n for i in node.one("local").nodes() for n in i.names()}
        for name in sorted(self.public & set(self.classes)):
            self.add("FUNC_NAME_CONFLICT", self.classes[name].line, name=name, origin="a global")
        for name, node in self.classes.items():
            self.parents(name, node)
        top = {}
        if program.one("parameters"):
            self.declare(program.one("parameters").one("names"), top)
        for node in items:
            if node.rule == "function":
                self.routine(node, None)
            elif node.rule == "class":
                for member in [m.nodes()[0] for m in node.nodes("member")]:
                    if member.rule == "method":
                        self.routine(member, node)
                    elif member.one("expr"):
                        self.walk(member.one("expr"), {}, dict(owner=node, seen=self.file))
            else:
                self.walk(node, top, dict(top=True))
        self.errors.sort(key=lambda e: e.line)

    def add(self, code, line, **values):
        self.errors.append(DotError(code, line, **values))

    def parents(self, name, node):
        seen, here = [name], node
        while here is not None and here.has("INHERITS"):
            parent = here.names()[1]
            if parent in seen or parent not in self.classes and parent != "WORKSPACE":
                self.add("DOT_CLASS_PARENT", node.line, name=name, parent=parent)
                return
            seen.append(parent)
            here = self.classes.get(parent)
            for method in [m for m in members(node, "method") if here is not None]:
                for old in members(here, "method"):
                    mine, theirs = count_names(method), count_names(old)
                    if method.names()[0] == old.names()[0] != "INIT" and mine != theirs:
                        self.add("DOT_OVERRIDE", method.line, name=method.names()[0],
                                 actual=mine, expected=theirs)

    def declare(self, names, scope):
        for name in names.names():
            self.variable(name, names.line, scope)

    def variable(self, name, line, scope):
        if name in scope:
            self.add("LOCAL_REDECLARED", line, name=name)
        if name in self.classes:
            self.add("FUNC_NAME_CONFLICT", line, name=name, origin="a class")
        scope[name] = True

    def shared(self, name, where):
        return name in self.public or name in where.get("seen", ())

    def routine(self, node, owner):
        scope, where = {}, dict(owner=owner, seen=self.file)
        if node.one("names"):
            self.declare(node.one("names"), scope)
        self.walk(node.one("block"), scope, where)

    def walk(self, node, scope, where):
        rule = node.rule
        if rule == "block":
            scope = dict(scope)
        names = node.names()
        if rule == "local_item":
            self.each(node, scope, where)
            self.variable(names[0], node.line, scope)
        elif rule == "public":
            for item in node.nodes():
                self.each(item, scope, where)
                if item.names()[0] in scope or item.names()[0] in self.file:
                    self.add("LOCAL_REDECLARED", item.line, name=item.names()[0])
        elif rule in ("foreach", "for", "walk", "using"):
            for part in node.nodes():
                if part.rule != "block":
                    self.walk(part, scope, where)
            if len(names) > 1 and names[1] not in scope and not self.shared(names[1], where):
                self.add("DOT_NAME_UNKNOWN", node.line, name=names[1])
            inner = dict(where, using=True) if rule == "using" else dict(where, loop=True)
            within = dict(scope)
            self.variable(names[0], node.line, within)
            self.walk(node.one("block"), within, inner)
        elif rule == "while":
            self.walk(node.one("expr"), scope, where)
            self.walk(node.one("block"), scope, dict(where, loop=True))
        elif rule == "try":
            self.walk(node.nodes("block")[0], scope, where)
            within = dict(scope)
            self.variable(names[0], node.line, within)
            self.walk(node.nodes("block")[1], within, where)
        elif rule == "transaction":
            if where.get("transaction"):
                self.add("DOT_TXN_NESTED", node.line)
            self.each(node, scope, dict(where, transaction=True))
        else:
            if rule in ("exit", "continue") and not where.get("loop"):
                self.add("DOT_LOOP_WORD", node.line, word=rule.upper())
            if rule == "open" and not where.get("using"):
                self.add("DOT_CONTEXT", node.line, word="OPEN TABLES", context="outside USING")
            if rule == "return" and where.get("top") and node.nodes():
                self.add("RETURN_OUTSIDE_FRAME", node.line)
            if rule in ("assign", "call"):
                target = node.one("postfix")
                last = target[-1].rule if isinstance(target[-1], Node) else ""
                if rule == "call" and last != "call_args":
                    self.add("DOT_SYNTAX", node.line, text="a value on a line of its own")
                if rule == "assign" and last not in ("member_of", "index") and \
                        not (last == "primary" and target[-1].names()):
                    self.add("DOT_ASSIGN", node.line)
            if rule == "postfix":
                self.postfix(node, scope, where)
            if rule in ("query", "sql"):
                for name, line in bind_names(node).items():
                    if name not in scope and not self.shared(name, where):
                        self.add("DOT_NAME_UNKNOWN", line, name=name)
            if rule == "primary" and (node.has("THIS") or node.has("SUPER")) and not where.get("owner"):
                self.add("DOT_CONTEXT", node.line, word=node[0][1].upper(), context="outside a class")
            self.each(node, scope, where)

    def each(self, node, scope, where):
        for part in node.nodes():
            self.walk(part, scope, where)

    def postfix(self, node, scope, where):
        name = (node[0].names() or [None])[0]
        if not name:
            return
        following = node[1].rule if len(node) > 1 else ""
        if following == "call_args":
            given = count_args(node[1])
            if name in AREA_FUNCTIONS:
                self.add("DOT_CONTEXT", node.line, word=name, context="in a Dot program")
            elif name in self.functions:
                wanted = count_names(self.functions[name])
                if wanted != given:
                    self.add("FUNC_PARAM_COUNT", node.line, name=name, expected=wanted, actual=given)
            elif name not in self.classes and name not in ENGINE_FUNCTIONS:
                self.add("FUNC_UNDEFINED", node.line, name=name)
        elif name not in scope and not self.shared(name, where) and not (following == "member_of" and name in self.classes):
            self.add("DOT_NAME_UNKNOWN", node.line, name=name)


def every(node, rule):
    for part in node.nodes():
        if part.rule == rule:
            yield part
        yield from every(part, rule)


def members(node, rule):
    return [m.nodes()[0] for m in node.nodes("member") if m.nodes()[0].rule == rule]


def count_names(node):
    return len(node.one("names").names()) if node.one("names") else 0


def count_args(node):
    return len(node.one("args").nodes()) if node.one("args") else 0


def sql_text(node):
    return next(i[1] for i in node if not isinstance(i, Node) and i[0] == "SQL")


def bind_names(node):
    """{name: line} of the variables that SQL text asks for."""
    line = next(i[2] for i in node if not isinstance(i, Node) and i[0] == "SQL")
    plain = re.sub(QUOTED, "", sql_text(node))
    return {m[1].upper(): line + plain[:m.start()].count("\n")
            for m in reversed(list(re.finditer(r":([A-Za-z_]\w*)", plain)))}


# ---- values ------------------------------------------------------------------

def make_date(text, line):
    try:
        body = text[2:-1].strip()
        return dt.datetime.fromisoformat(body) if " " in body else dt.date.fromisoformat(body)
    except ValueError:
        raise DotError("DOT_SYNTAX", line, text=text) from None


class Array(list):
    def get(self, name):
        if name == "COUNT":
            return Decimal(len(self))
        raise DotError("DOT_MEMBER", kind="array", name=name)

    def put(self, name, value, inside):
        self.get(name)
        raise DotError("DOT_READ_ONLY", name=name)

    def call(self, name, args):
        raise DotError("DOT_MEMBER", kind="array", name=name)


def kind_of(value):
    for types, name in ((type(None), "NULL"), (bool, "logical"), ((Decimal, float), "number"),
                        (str, "text"), (dt.datetime, "date-time"), (dt.date, "date"), (Array, "array")):
        if isinstance(value, types):
            return name
    return value.title


def show(value):
    if value is None:
        return ".NULL."
    if isinstance(value, bool):
        return ".T." if value else ".F."
    if isinstance(value, (Decimal, float)):
        text = format(value, ".10f" if isinstance(value, float) else "f")
        return (text.rstrip("0").rstrip(".") if "." in text else text) if value else "0"
    if isinstance(value, Array):
        return "{array:%d}" % len(value)
    return str(value) if isinstance(value, (str, dt.date)) else "{%s}" % value.title


def wrong(operation, *values):
    return DotError("DOT_TYPE", operation=operation, kinds=" and ".join(kind_of(v) for v in values))


def moved(date, days, sign, direction):
    try:
        if days == int(days):
            return date + dt.timedelta(days=int(days) * direction)
    except OverflowError:
        pass
    raise DotError("DOT_RANGE", value=show(days), operation=sign)


def arithmetic(sign, left, right):
    if left is None or right is None:
        return None
    a, b = kind_of(left), kind_of(right)
    if a == b == "number":
        if sign == "/":
            if not right:
                raise DotError("DOT_DIVIDE_ZERO")
            return float(left) / float(right)
        if isinstance(left, float) or isinstance(right, float):
            left, right = float(left), float(right)
            return left + right if sign == "+" else left - right if sign == "-" else left * right
        with localcontext() as context:
            context.prec = 200
            value = left + right if sign == "+" else left - right if sign == "-" else left * right
            digits = format(value.normalize(), "f").lstrip("-").replace(".", "").lstrip("0")
        if len(digits) > 38:
            raise DotError("DOT_NUMBER_RANGE")
        return value
    if sign == "+" and a == b == "text":
        return left + right
    if a == "date" and b == "number" and sign in "+-":
        return moved(left, right, sign, 1 if sign == "+" else -1)
    if sign == "+" and a == "number" and b == "date":
        return moved(right, left, sign, 1)
    if sign == "-" and a == b == "date":
        return Decimal((left - right).days)
    raise wrong(sign, left, right)


def same(left, right):
    if isinstance(left, float) or isinstance(right, float):
        return abs(float(left) - float(right)) < 1e-9
    if isinstance(left, Array):
        return len(left) == len(right) and all(
            kind_of(a) == kind_of(b) and (a is None or same(a, b)) for a, b in zip(left, right))
    return left is right if isinstance(left, Thing) else left == right


def compare(sign, left, right):
    if left is None or right is None:
        return None
    things = isinstance(left, Thing) and isinstance(right, Thing)
    if kind_of(left) != kind_of(right) and not things:
        raise wrong(sign, left, right)
    if sign in ("=", "<>", "!="):
        return same(left, right) == (sign == "=")
    if kind_of(left) not in ("number", "text", "date", "date-time"):
        raise wrong(sign, left, right)
    if same(left, right):
        return sign in ("<=", ">=")
    return left < right if sign[0] == "<" else left > right


def logical(word, value):
    if value is not None and not isinstance(value, bool):
        raise wrong(word, value)
    return value


def to_sql(value):
    if isinstance(value, Decimal):
        return int(value) if value == value.to_integral() else float(value)
    if isinstance(value, dt.date):
        return str(value)
    return value


def from_sql(value):
    if isinstance(value, (int, float)):
        return Decimal(str(value))
    if isinstance(value, str) and re.fullmatch(r"\d{4}-\d\d-\d\d", value):
        return dt.date.fromisoformat(value)     # SQLite has no date type
    return value


# ---- objects -----------------------------------------------------------------

class Thing:
    """Every object. get/put/call are what a program can do to it."""
    title = "Object"

    def get(self, name):
        raise DotError("DOT_MEMBER", kind=self.title, name=name)

    def put(self, name, value, inside):
        self.get(name)
        raise DotError("DOT_READ_ONLY", name=name)

    def call(self, name, args):
        raise DotError("DOT_MEMBER", kind=self.title, name=name)


class Record(Thing):
    """A row of a query, or an error."""
    def __init__(self, title, names, values):
        self.title, self.names, self.values = title, [n.upper() for n in names], list(values)

    def get(self, name):
        found = self.names.count(name)
        if found > 1:
            raise DotError("DOT_MEMBER_AMBIGUOUS", name=name)
        return self.values[self.names.index(name)] if found else super().get(name)


class Result(Thing):
    title = "Result"

    def __init__(self, names, rows):
        self.names, self.rows = names, rows

    def get(self, name):
        if name == "COUNT":
            return Decimal(len(self.rows))
        return Array(self.names) if name == "COLUMNS" else super().get(name)

    def call(self, name, args):
        if name == "FIRST" and not args:
            return self.rows[0] if self.rows else None
        if name == "ROW" and len(args) == 1:
            return element(self.rows, args[0])
        return super().call(name, args)


class Instance(Thing):
    """An object of a class written in the program."""
    def __init__(self, world, name):
        self.world, self.name = world, name
        self.title = world.check.classes[name].names()[0].capitalize()
        self.data, self.fields, self.original, self.closed = {}, {}, None, False

    def family(self):
        name = self.name
        while name in self.world.check.classes:
            node = self.world.check.classes[name]
            yield name, node
            name = node.names()[1] if node.has("INHERITS") else None

    def find(self, rule, name, above=None):
        past = above is None
        for owner, node in self.family():
            for member in members(node, rule) if past else []:
                if member.names()[0] == name:
                    return owner, member
            past = past or owner == above
        return None, None

    def get(self, name):
        if self.closed:
            raise DotError("DOT_CLOSED", name=self.title)
        if name in self.fields:
            return self.fields[name]
        if name in self.data:
            return self.data[name]
        owner, member = self.find("property", name)
        if member:
            return self.world.evaluate(member.one("expr"), Frame(self, owner))
        return super().get(name)

    def put(self, name, value, inside):
        if name in self.fields:
            self.fields[name] = value
        elif name in self.data and inside:
            self.data[name] = value
        else:
            super().put(name, value, inside)

    def call(self, name, args, above=None):
        if self.closed:
            raise DotError("DOT_CLOSED", name=self.title)
        owner, member = self.find("method", name, above)
        if member:
            return self.world.call(member, args, Frame(self, owner))
        table = self.world.table_of(self.name)
        if table and not args and name == "CHILDREN":
            return Visit(self.world, self).children()
        if table and not args and name == "SAVE":
            return self.world.save(self, table)
        if name == "TABLES" and len(args) == 1 and self.world.is_workspace(self.name):
            return TableObject(self, args[0].upper())
        return super().call(name, args)


class TableObject(Thing):
    title = "Table"

    def __init__(self, workspace, name):
        self.workspace, self.name = workspace, name

    def get(self, name):
        if self.workspace.closed:
            raise DotError("DOT_CLOSED", name=self.name)
        return self.name if name == "NAME" else super().get(name)


class RowClass(Thing):
    """The class itself: Student.Find(1)."""
    def __init__(self, world, name):
        self.world, self.name, self.title = world, name, name.capitalize()

    def call(self, name, args):
        table = self.world.table_of(self.name)
        if table and name == "FIND" and len(args) == 1:
            return self.world.find_row(self.name, args[0])
        if table and name == "ALL" and not args:
            columns, rows = self.world.select(f"SELECT * FROM {table} ORDER BY 1")
            return Result(columns, [self.world.make_row(self.name, columns, r) for r in rows])
        return super().call(name, args)


class Visit(Thing):
    """One use of a row in a WALK or in Children()."""
    def __init__(self, world, row, above=None, quantity=Decimal(1)):
        self.world, self.row, self.above, self.quantity, self.skipped = world, row, above, quantity, False
        self.title, self.key = row.title, row.fields[world.tree(row.name)[0]]

    def line(self):
        here = self
        while here:
            yield here
            here = here.above

    def get(self, name):
        line = list(self.line())
        if name == "DEPTH":
            return Decimal(len(line) - 1)
        if name == "PATH":
            return "/".join(show(v.key) for v in reversed(line))
        if name == "PATHQUANTITY":
            return math.prod((v.quantity for v in line), start=Decimal(1))
        plain = {"QUANTITY": self.quantity, "LOOPSKIPPED": self.skipped, "ROW": self.row}
        return plain[name] if name in plain else self.row.get(name)

    def put(self, name, value, inside):
        self.row.put(name, value, inside)

    def call(self, name, args):
        if name in ("PARENT", "ROOT", "CHILDREN") and not args:
            return {"PARENT": lambda: self.above, "ROOT": lambda: list(self.line())[-1],
                    "CHILDREN": self.children}[name]()
        return self.row.call(name, args)

    def children(self, order=()):
        found = Array(Visit(self.world, row, self, quantity)
                      for row, quantity in self.world.child_rows(self.row))
        for name, down in reversed(order):
            found.sort(key=lambda v: v.row.get(name), reverse=down)
        return found


# ---- running -----------------------------------------------------------------

class Frame:
    def __init__(self, this=None, owner=None):
        self.names, self.this, self.owner = {}, this, owner

    def holder(self, name, world):
        """Where a variable lives: this call, the file, or the globals."""
        if name in self.names:
            return self.names
        return world.top.names if name in world.check.file else world.public


def element(array, index):
    if not isinstance(index, (Decimal, float)) or index != int(index):
        raise DotError("ARRAY_INDEX_TYPE")
    if not 1 <= index <= len(array):
        raise DotError("ARRAY_INDEX_RANGE", index=show(index), length=len(array))
    return array[int(index) - 1]


class World:
    def __init__(self, program, check, walk_limit=1000):
        self.program, self.check, self.walk_limit = program, check, walk_limit
        self.public, self.top = dict.fromkeys(check.public), Frame()
        self.top.names = dict.fromkeys(check.file)
        self.out, self.calls, self.in_transaction, self.line = [], 0, False, 0
        self.db = sqlite3.connect(":memory:", isolation_level=None)
        for path in sorted((HERE / "tables").glob("*.csv")):
            rows = list(csv.reader(path.open(encoding="utf-8")))
            kinds = [n.split(":") for n in rows[0]]
            self.db.execute("CREATE TABLE %s (%s)" % (path.stem, ", ".join(
                f"{n} {'NUMERIC' if k == 'N' else 'TEXT'}" for n, k in kinds)))
            self.db.executemany("INSERT INTO %s VALUES (%s)" % (path.stem, ", ".join("?" * len(kinds))),
                                [[None if v == ".NULL." else v for v in row] for row in rows[1:]])

    # tables

    def select(self, sql, values=()):
        cursor = self.db.execute(sql, values)
        return [c[0].upper() for c in cursor.description], [[from_sql(v) for v in r] for r in cursor]

    def family_of(self, name):
        return Instance(self, name).family()

    def table_of(self, name):
        return next((n.names()[-1] for _, n in self.family_of(name) if n.has("TABLE")), None)

    def is_workspace(self, name):
        return any(n.has("INHERITS") and n.names()[1] == "WORKSPACE" for _, n in self.family_of(name))

    def tree(self, name):
        for _, node in self.family_of(name):
            for tree in members(node, "tree"):
                link = tree.one("link")
                return (tree.names()[0], None, link.names()) if link else (*tree.names()[:2], None)
        raise DotError("DOT_MEMBER", kind=name.capitalize(), name="CHILDREN")

    def make_row(self, name, columns, values):
        row = Instance(self, name)
        row.fields = dict(zip(columns, values))
        row.original = dict(row.fields)
        for rule in ("data", "property", "method"):
            for _, node in row.family():
                for member in members(node, rule):
                    if member.names()[0] in row.fields:
                        raise DotError("DOT_FIELD_CLASH", name=member.names()[0], table=self.table_of(name))
        self.start_data(row)
        return row

    def key_of(self, name):
        try:
            return self.tree(name)[0]
        except DotError:
            return self.select(f"SELECT * FROM {self.table_of(name)} LIMIT 0")[0][0]

    def find_row(self, name, key):
        columns, rows = self.select(
            f"SELECT * FROM {self.table_of(name)} WHERE {self.key_of(name)} = ?", [to_sql(key)])
        return self.make_row(name, columns, rows[0]) if rows else None

    def child_rows(self, row):
        key, parent, link = self.tree(row.name)
        table, value = self.table_of(row.name), [to_sql(row.fields[key])]
        if link:
            use = link[3] if len(link) > 3 else "1"
            sql = (f"SELECT T.*, L.{use} FROM {link[0]} L JOIN {table} T ON T.{key} = L.{link[2]} "
                   f"WHERE L.{link[1]} = ? ORDER BY T.{key}")
        else:
            sql = f"SELECT *, 1 FROM {table} WHERE {parent} = ? ORDER BY {key}"
        columns, rows = self.select(sql, value)
        return [(self.make_row(row.name, columns[:-1], r[:-1]), r[-1]) for r in rows]

    def save(self, row, table):
        key = self.key_of(row.name)
        now = self.find_row(row.name, row.original[key])
        if now is None or now.fields != row.original:
            raise DotError("DOT_ROW_CHANGED", table=table)
        self.db.execute(f"UPDATE {table} SET " + ", ".join(f"{n} = ?" for n in row.fields) +
                        f" WHERE {key} = ?", [to_sql(v) for v in row.fields.values()] + [to_sql(row.original[key])])
        row.original = dict(row.fields)

    # calls

    def call(self, node, args, frame):
        name, wanted = node.names()[0], node.one("names").names() if node.one("names") else []
        if len(wanted) != len(args):
            raise DotError("FUNC_PARAM_COUNT", name=name, expected=len(wanted), actual=len(args))
        if self.calls >= CALL_LIMIT:
            raise DotError("FUNC_DEPTH", name=name, limit=CALL_LIMIT)
        self.calls, line = self.calls + 1, self.line
        frame.names = dict(zip(wanted, args))
        try:
            self.block(node.one("block"), frame)
        except Leave as leave:
            return leave.value
        finally:
            self.calls, self.line = self.calls - 1, line

    def start_data(self, thing):
        for _, node in reversed(list(thing.family())):
            for data in members(node, "data"):
                value = self.evaluate(data.one("expr"), Frame(thing)) if data.one("expr") else None
                thing.data[data.names()[0]] = value

    def create(self, name, args, in_using=False):
        if self.is_workspace(name) and not in_using:
            raise DotError("DOT_CONTEXT", word=name.capitalize() + "()", context="outside a USING line")
        thing = Instance(self, name)
        self.start_data(thing)
        if thing.find("method", "INIT")[1]:
            thing.call("INIT", args)
        elif args:
            raise DotError("FUNC_PARAM_COUNT", name=name, expected=0, actual=len(args))
        return thing

    def builtin(self, name, args):
        text = {"TRIM": str.rstrip, "RTRIM": str.rstrip, "LTRIM": str.lstrip, "ALLTRIM": str.strip,
                "UPPER": str.upper, "LOWER": str.lower, "LEN": lambda t: Decimal(len(t)),
                "VAL": lambda t: Decimal(t)}
        if name in text:
            if args[0] is not None and not isinstance(args[0], str):
                raise wrong(name, args[0])
            return None if args[0] is None else text[name](args[0])
        if name == "SPACE":
            return " " * int(args[0])
        if name == "STR":
            return show(args[0]).rjust(10)
        if name == "ROUND":
            return args[0].quantize(Decimal(1).scaleb(-int(args[1])), "ROUND_HALF_UP")
        raise SystemExit(f"the model does not have the built-in {name}")

    # statements

    def block(self, node, frame):
        outside = set(frame.names)
        try:
            for statement in node.nodes("statement"):
                self.statement(statement.nodes()[0], frame)
        finally:
            self.forget(frame, outside)

    def forget(self, frame, outside):
        """What a block declared ends with it."""
        for name in set(frame.names) - outside:
            del frame.names[name]

    def statement(self, node, frame):
        self.line, outside = node.line, set(frame.names)
        try:
            getattr(self, "do_" + node.rule)(node, frame)
        except DotError as error:
            error.line = error.line or self.line
            raise
        except sqlite3.Error as error:
            raise DotError("SQL", self.line, says=str(error)) from None
        finally:
            if node.rule != "local":
                self.forget(frame, outside)

    def do_local(self, node, frame):
        for item in node.nodes("local_item"):
            frame.names[item.names()[0]] = self.evaluate(item.one("value"), frame) if item.one("value") else None

    def do_public(self, node, frame):
        for item in node.nodes("local_item"):
            if item.one("value"):
                self.public[item.names()[0]] = self.evaluate(item.one("value"), frame)

    def do_print(self, node, frame):
        args = node.one("args").nodes() if node.one("args") else []
        self.out.append(" ".join([show(self.evaluate(a, frame)) for a in args]))

    def do_if(self, node, frame):
        tests, blocks = node.nodes("expr"), node.nodes("block")
        for test, block in zip(tests, blocks):
            if logical("IF", self.evaluate(test, frame)):
                return self.block(block, frame)
        if len(blocks) > len(tests):
            self.block(blocks[-1], frame)

    def loop(self, node, frame, values):
        for value in values:
            if node.names():
                frame.names[node.names()[0]] = value
            try:
                self.block(node.one("block"), frame)
            except Leave as leave:
                if leave.how == "EXIT":
                    return
                if leave.how != "CONTINUE":
                    raise
            self.line = node.line

    def do_foreach(self, node, frame):
        values = self.evaluate(node.one("value"), frame)
        if not isinstance(values, (Array, Result)):
            raise wrong("FOR EACH", values)
        self.loop(node, frame, list(values.rows if isinstance(values, Result) else values))

    def do_for(self, node, frame):
        start, end, *step = [self.evaluate(e, frame) for e in node.nodes("expr")]
        step = step[0] if step else Decimal(1)
        for value in (start, end, step):
            if kind_of(value) != "number":
                raise wrong("FOR", value)
        if not step:
            raise DotError("DOT_RANGE", value=0, operation="STEP")

        def numbers():
            now = start
            while now <= end if step > 0 else now >= end:
                yield now
                now = arithmetic("+", now, step)
        self.loop(node, frame, numbers())

    def do_while(self, node, frame):
        self.loop(node, frame, iter(lambda: bool(logical("WHILE", self.evaluate(node.one("expr"), frame))), False))

    def do_walk(self, node, frame):
        start = self.evaluate(node.one("expr"), frame)
        if start is None:
            raise DotError("DOT_NULL_OBJECT", name="WALK")
        if not isinstance(start, (Instance, Visit)):
            raise wrong("WALK", start)
        row = start.row if isinstance(start, Visit) else start
        order = [(i.names()[0], i.has("DESC")) for i in node.one("order").nodes()] if node.one("order") else []
        breadth = node.one("direction") is not None and node.one("direction").has("BREADTH")

        def visits():
            waiting = [Visit(self, row)]
            while waiting:
                visit, below = waiting.pop(0), []
                line = list(visit.line())
                for child in visit.children(order):
                    if any(child.key == v.key for v in line):
                        if not node.has("NOCYCLE"):
                            raise DotError("TREE_LOOP", path=child.get("PATH"))
                        visit.skipped = True
                    else:
                        below.append(child)
                yield visit
                if below and len(line) > self.walk_limit:
                    raise DotError("TREE_DEPTH", limit=self.walk_limit)
                waiting = waiting + below if breadth else below + waiting
        self.loop(node, frame, visits())

    def do_using(self, node, frame):
        name = node.names()[0]
        if node.one("expr"):
            expr = node.one("expr")
            post = expr
            while post.rule != "postfix":
                post = post.nodes()[0]
            made = (post[0].names() or [""])[0]
            args = [self.evaluate(a, frame) for a in post[1].one("args").nodes()] if \
                len(post) > 1 and post[1].one("args") else []
            space = self.create(made, args, True) if made in self.check.classes else self.evaluate(expr, frame)
        else:
            space = Record("Workspace", ["NAME"], [name])
        frame.names[name] = space
        try:
            self.block(node.one("block"), frame)
        finally:
            space.closed = True

    def do_open(self, node, frame):
        for name in node.names():
            self.db.execute(f"SELECT 1 FROM {name}")

    def do_try(self, node, frame):
        calls = self.calls
        try:
            self.block(node.nodes("block")[0], frame)
        except DotError as error:
            self.calls = calls
            caught = Record("Error", ["CODE", "MESSAGE", "LINE"], [error.code, error.text, Decimal(error.line)])
            caught.error = error
            frame.names[node.names()[0]] = caught
            self.block(node.nodes("block")[1], frame)

    def do_transaction(self, node, frame):
        if self.in_transaction:
            raise DotError("DOT_TXN_NESTED")
        self.db.execute("BEGIN")
        self.in_transaction, done = True, False
        try:
            self.block(node.one("block"), frame)
            done = True
        finally:
            self.in_transaction = False
            self.db.execute("COMMIT" if done else "ROLLBACK")

    def do_return(self, node, frame):
        raise Leave("RETURN", self.evaluate(node.one("value"), frame) if node.one("value") else None)

    def do_exit(self, node, frame):
        raise Leave("EXIT")

    def do_continue(self, node, frame):
        raise Leave("CONTINUE")

    def do_throw(self, node, frame):
        value, *code = [self.evaluate(e, frame) for e in node.nodes("expr")]
        if hasattr(value, "error"):
            raise value.error
        if not isinstance(value, str):
            raise wrong("THROW", value)
        raise DotError(code[0] if code else "DOT_THROWN", says=value)

    def do_sql(self, node, frame):
        self.db.execute(sql_text(node), {k: to_sql(v) for k, v in self.binds(node, frame).items()})

    def do_assign(self, node, frame):
        target, value = node.one("postfix"), self.evaluate(node.one("value"), frame)
        last = target[-1]
        if last.rule == "primary":
            frame.holder(last.names()[0], self)[last.names()[0]] = value
            return
        owner = self.postfix(target, frame, len(target) - 1)
        if last.rule == "index":
            *path, index = [self.evaluate(a, frame) for a in last.one("args").nodes()]
            for step in path:
                owner = element(owner, step)
            if not isinstance(owner, Array):
                raise DotError("ARRAY_EXPECTED")
            element(owner, index)
            if contains(value, owner):
                raise DotError("ARRAY_CYCLE", target="the array")
            owner[int(index) - 1] = value
            return
        name = last.names()[0]
        if owner is None:
            raise DotError("DOT_NULL_OBJECT", name=name)
        if not isinstance(owner, (Thing, Array)):
            raise DotError("DOT_MEMBER", kind=kind_of(owner), name=name)
        owner.put(name, value, owner is frame.this)

    def do_call(self, node, frame):
        self.evaluate(node.one("postfix"), frame)

    # expressions

    def binds(self, node, frame):
        text, wanted = sql_text(node), set(bind_names(node))
        spelled = {n for n in re.findall(r":([A-Za-z_]\w*)", text) if n.upper() in wanted}
        return {n: frame.holder(n.upper(), self)[n.upper()] for n in spelled}

    def evaluate(self, node, frame):
        rule = node.rule
        if rule == "query":
            names, rows = self.select(sql_text(node), {k: to_sql(v) for k, v in self.binds(node, frame).items()})
            return Result(names, [Record("Row", names, r) for r in rows])
        if rule in ("expr", "and_expr"):
            word, stop = ("OR", True) if rule == "expr" else ("AND", False)
            parts = node.nodes()
            value = self.evaluate(parts[0], frame)
            for part in parts[1:]:
                if logical(word, value) is stop:
                    return stop
                right = logical(word, self.evaluate(part, frame))
                value = stop if right is stop else None if value is None or right is None else not stop
            return value
        if rule == "not_expr" and node.has("NOT"):
            value = logical("NOT", self.evaluate(node.nodes()[0], frame))
            return None if value is None else not value
        if rule == "compare" and len(node) > 1:
            left = self.evaluate(node[0], frame)
            if node.has("IS"):
                return (left is None) != node.has("NOT")
            return compare(node[1][0][1], left, self.evaluate(node[2], frame))
        if rule in ("sum", "product"):
            value = self.evaluate(node[0], frame)
            for sign, part in zip(node[1::2], node[2::2]):
                value = arithmetic(sign[1], value, self.evaluate(part, frame))
            return value
        if rule == "unary" and len(node) > 1:
            value = self.evaluate(node[1], frame)
            if value is not None and kind_of(value) != "number":
                raise wrong(node[0][1], value)
            return value if value is None or node[0][1] == "+" else value.copy_negate() if isinstance(value, Decimal) else -value
        if rule == "postfix":
            return self.postfix(node, frame, len(node))
        if rule == "primary":
            return self.primary(node, frame)
        return self.evaluate(node.nodes()[0], frame)

    def primary(self, node, frame):
        if node.nodes():
            inner = node.nodes()[0]
            if inner.rule != "array":
                return self.evaluate(inner, frame)
            return Array(self.evaluate(a, frame) for a in (inner.one("args").nodes() if inner.one("args") else []))
        kind, text, line = node[0]
        if kind == "NUMBER":
            return Decimal(text)
        if kind == "TEXT":
            return text[1:-1].replace(text[0] * 2, text[0])
        if kind == "DATE":
            return make_date(text, line)
        if kind == "NAME":
            name = text.upper()
            held = frame.holder(name, self)
            return held[name] if name in held else RowClass(self, name)
        return {"TRUE": True, "FALSE": False, "NULL": None, "THIS": frame.this, "SUPER": frame.this}[text.upper()]

    def postfix(self, node, frame, upto):
        name, at = (node[0].names() or [""])[0], 1
        if upto > 1 and node[1].rule == "call_args" and name:
            args = self.args(node[1], frame)
            at = 2
            if name in self.check.functions:
                value = self.call(self.check.functions[name], args, Frame())
            elif name in self.check.classes:
                value = self.create(name, args)
            else:
                value = self.builtin(name, args)
        else:
            value = self.primary(node[0], frame)
        above = frame.owner if node[0].has("SUPER") else None
        while at < upto:
            part = node[at]
            at += 1
            if part.rule == "index":
                for index in self.args(part, frame):
                    if not isinstance(value, Array):
                        raise DotError("ARRAY_EXPECTED")
                    value = element(value, index)
                continue
            if part.rule == "call_args":
                raise wrong("a call", value)
            word = part.names()[0]
            if value is None:
                raise DotError("DOT_NULL_OBJECT", name=word)
            if not isinstance(value, (Thing, Array)):
                raise DotError("DOT_MEMBER", kind=kind_of(value), name=word)
            if at < upto and node[at].rule == "call_args":
                args = self.args(node[at], frame)
                at += 1
                value = value.call(word, args, above) if above else value.call(word, args)
                above = None
            else:
                value = value.get(word)
        return value

    def args(self, node, frame):
        return [self.evaluate(a, frame) for a in node.one("args").nodes()] if node.one("args") else []


def contains(value, array):
    return value is array or isinstance(value, Array) and any(contains(v, array) for v in value)


# ---- the two ways in ---------------------------------------------------------

def check_source(source):
    first = source.lstrip("\ufeff").splitlines()[0] if source else ""
    found = re.fullmatch(r"DOT\s+(\S+)", strip_comment(first), re.I)
    if not found:
        raise SystemExit("not a Dot program: the first line is not DOT 1.0")
    if found[1] != "1.0":
        raise DotError("DOT_VERSION", 1, version=found[1])
    tokens = words_of(source)
    check_blocks(tokens)
    program = parse(tokens)
    return program, Check(program)


def run_program(path, walk_limit=1000):
    """(refusals, output lines)"""
    try:
        program, check = check_source(path.read_text(encoding="utf-8"))
    except DotError as error:
        return [error], []
    if check.errors:
        return check.errors, []
    world = World(program, check, walk_limit)
    frame = world.top
    try:
        for item in program.nodes("item"):
            if item.one("statement"):
                world.statement(item.one("statement").nodes()[0], frame)
    except Leave:
        pass
    except DotError as error:
        world.out.append(report(path, error))
    return [], world.out


def report(path, error):
    return f"DOT: {path.name}:{error.line}: error {error.code}: {error.text}"


def print_tree(node, depth=0):
    if not isinstance(node, Node):
        return print("  " * depth + node[1])
    while len(node) == 1 and isinstance(node[0], Node):
        node = node[0]
    print("  " * depth + node.rule)
    for item in node:
        print_tree(item, depth + 1)


def conformance():
    failed = counted = 0
    rules = set()
    listed = list(csv.DictReader((HERE / "CONFORMANCE.csv").open(encoding="utf-8")))
    for row in listed:
        path = HERE / "programs" / (row["id"] + ".prg")
        rules |= set(row["rules"].split())
        if row["kind"] == "engine":
            continue
        counted += 1
        limit = int(row["walk_limit"] or 1000)
        refused, out = run_program(path, limit)
        if row["kind"] == "refuse":
            got, want = " ".join(f"{e.code}:{e.line}" for e in refused), row["expect"]
        else:
            want = (HERE / "expected" / (row["id"] + ".out")).read_text(encoding="utf-8").splitlines()
            got = [report(path, e) for e in refused] + out
        if got != want:
            failed += 1
            print(f"FAIL {row['id']}\n  want {want}\n  got  {got}")
    on_disk = {p.stem for p in (HERE / "programs").glob("*.prg")}
    for missing in sorted(on_disk ^ {r["id"] for r in listed if r["kind"] != "engine"}):
        failed += 1
        print("FAIL not both listed and on disk:", missing)
    brief = (HERE.parent / "DOT_LANGUAGE_DESIGN_BRIEF_V1.md").read_text(encoding="utf-8")
    samples = re.findall(r"^```(\w*)\n(.*?)^```", brief, re.M | re.S)
    samples = [body for language, body in samples if not language]
    for number, sample in enumerate(samples, 1):
        try:
            tokens = words_of("DOT 1.0\n" + sample)
            check_blocks(tokens)
            parse(tokens)
        except DotError as error:
            failed += 1
            print(f"FAIL sample {number} of the brief, line {error.line - 1}: {error.text}")
    known = set(re.findall(r"\*\*(DL\d+) ", REFERENCE))
    for rule in sorted(rules - known):
        failed += 1
        print("FAIL no such rule:", rule)
    untested = sorted(known - rules, key=lambda r: int(r[2:]))
    print(f"{counted - failed} of {counted} programs match; {len(listed) - counted} need the real engine")
    print(f"{len(samples)} samples of the brief read with the grammar")
    print(f"{len(known & rules)} of {len(known)} rules are named by a test; not named: {' '.join(untested) or 'none'}")
    return 1 if failed else 0


def main():
    args = [a for a in sys.argv[1:] if a != "--tree"]
    if not args:
        return conformance()
    path = Path(args[0])
    if "--tree" in sys.argv:
        print_tree(check_source(path.read_text(encoding="utf-8"))[0])
        return 0
    refused, out = run_program(path)
    print("\n".join([report(path, e) for e in refused] + out))
    return 1 if refused else 0


if __name__ == "__main__":
    sys.setrecursionlimit(200000)
    threading.stack_size(512 * 1024 * 1024)
    status = []
    worker = threading.Thread(target=lambda: status.append(main()))
    worker.start()
    worker.join()
    sys.exit(status[0] if status else 1)
