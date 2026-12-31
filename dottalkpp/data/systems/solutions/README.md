# Solutions: one file in, one app out

A solution is a problem and its answer in one readable file, `solution.yaml`: what must be kept,
what goes in, what is done with it, what comes out, and cases to try. One command checks the
file, makes the app, tries every case, and opens the window.

```powershell
cd D:\code\ccode
.\solution.run.ps1 book_shelf
```

| Command | What it does |
| --- | --- |
| `.\solution.run.ps1` | lists the solutions |
| `.\solution.run.ps1 book_shelf` | checks, makes, tries, and opens the app when every case went as expected |
| `.\solution.run.ps1 book_shelf -Check` | the same without opening it; ends with 0 when all went as expected |
| `.\solution.run.ps1 book_shelf -Reset` | opens it on the rows it started with; the old copy is moved aside |

On Linux: `./solution.run.sh book_shelf`, with `--check` or `--reset`. It needs `dottalkpp`,
`house_app` and `house_app_check` built, as for every house app (`dottalkpp/data/apps/README.md`).

The first example is [`book_shelf/solution.yaml`](book_shelf/solution.yaml). The lesson about it is
`labtalk/lessons/student/from_a_problem_to_an_app_v0.md`.

## Start your own

Make a folder here (small letters, digits, `_`), copy `book_shelf/solution.yaml` into it, and change
it. Run it with `-Check` after each small change. It names what to fix, and the app is not opened
until it is right.

## What the file holds

| Part | Holds |
| --- | --- |
| `name`, `problem` | the title of the app, and the problem in the words of the person who has it |
| `numbers` | numbers of the problem, such as `DAYS: 14`. `{DAYS}` stands for it everywhere below |
| `kept` | the tables: columns, and the made-up rows the app starts with |
| `input` | the forms: a title, a button, and boxes |
| `choices` | what a box offers, each a SELECT: first the value it takes, then the words shown |
| `process` | for each form, the rules: `find`, `refuse`, `do`, `say` |
| `output` | the lists and reports, each a SELECT with a caption for every column. The app opens on the first |
| `try` | cases, each with the answer you expect |

**A column** is `[kind, caption]`. The kinds are `text 40` (or another length), `whole`, `number`
(three decimals), `money` (two) and `date`. After the caption can come `may be empty`, and
`from BOOKS` when it must be a key of that table. The first column of a kept table is its key. Put
a table below the ones it points at. A day in a row can be `today` or `today-24`, so an example does not grow old.

**A box** has `ask` and either `choose` (one of the choices) or `type` (`text`, `whole`, `number`,
`money`, `date`, `check`). It can have `if_empty: today`, `optional: yes` and `help`. Give a box the
name of the column it fills: that is how a choice knows its kind, and a text how long it can be.

**The rules** are done in this order:

1. `find` looks a word up, to use in what is said: `title: SELECT TITLE FROM BOOKS WHERE BOOK = {BOOK}`.
2. `refuse`: when the SELECT finds a row, the form is refused with that sentence. The first one that fits counts.
3. `do`: INSERT, UPDATE or DELETE statements, all of them or none. Each must change one row, unless
   it says how many: `{run: UPDATE ..., rows: 3}`. `{new LOANS.LOAN}` is the next free number.
4. `say` tells what was done.

`{BOOK}` in a statement is what was typed, written as a value of its own kind. Do not put quotes
around it. Nothing typed can become part of the statement.

**A case** either does a form or sees an output. They run in order, on a copy that is thrown away,
so a case can count on the ones above it.

```yaml
try:
  - {do: LEND, with: {BOOK: B004, READER: R004}, get: refused, because: already out}
  - {see: OUT, where: {TITLE: Holes}, shows: {STATE: LATE, DUE: today-10}}
  - {see: OUT, rows: 3}
```

A case of a refusal needs `because`, words of the sentence you expect. Without it, a form refused
for the wrong reason would look right.

Statements are the SQL of our own engine. A SELECT can read an output by its name, like a table.
YAML needs quotes around a sentence that starts with `{`, or has `: ` in it.

## Ask an AI to write one

Any AI will do, and none is needed. Give it this file, `book_shelf/solution.yaml`, and this request:

> Here is a problem: (your words). Write a solution.yaml for it, like the example. First list what
> must be kept, what goes in, the rules, and what must come out, and ask me what you cannot know.
> Write the cases before the rules, with at least one refusal for each rule. Use made-up people.

Then read it before you run it. The AI wrote the rules and the cases, so when it
misunderstood you, both can be wrong together and every case still passes. Check the
expected answers by hand, and add a case of your own. Paste what `-Check` prints back to the
AI when something is wrong.

## What it makes, and where the work goes

Everything made is in `<name>/app`, which git ignores: tables, captions, screens, menu, forms, and
the row that names them. They are the same kinds of tables as the sample companies' apps, written by the same
program (`company_kit/app_maker.py`). `house_app` draws them. The drawing is
`labtalk/diagrams/app_from_database_to_window_v1.mmd`.

What you do in the app is kept in `<name>/app/data`. When you change the columns, captions or
starting rows in the file, the app gets a new copy and the old one is moved to `app/data.old-...`; nothing
is deleted. A change to rules, choices or lists keeps your data. Close the app before you run the command again.

## What it cannot do yet

- One column is the key of a table, not two together.
- A page shows one list. The layout is always pages, buttons and a list.
- A `do` cannot repeat a step for each row it finds, as an order with many lines needs. The sample
  companies do that with Python steps.
- Nobody logs in. Anyone who opens the app can change any kept row in its table, past the
  rules of the forms.

## Files

- `solution.py`: reads the file, makes the app, tries the cases
- `solution_work.py`: carries out the rules when a button is pressed
- `test_solution.py`: mistakes that must be named, and rules that must go wrong when broken.
  `python test_solution.py`, or with `--engine <dottalkpp>` for the ones that run the engine
