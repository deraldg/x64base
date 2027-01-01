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
| `.\solution.run.ps1 book_shelf -Draw` | draws its diagrams and opens them in the browser; needs no build |
| `.\solution.run.ps1 shared_purse -As P2` | opens an example as that person, without a sign-in; see "A second person says yes" |
| `.\solution.run.ps1 case_calendar -Google` | asks for your DotTalk++ login first, so that a button can put events on your own Google calendar; see "A Google calendar" |
| `.\solution.run.ps1 toy_library -Send` | shows each letter in its outbox, and sends the ones you say yes to; see "A letter" |
| `.\solution.run.ps1 toy_library -Send -ToMe` | a trial: they go to your own mailbox, and stay in the outbox |
| `.\solution.run.ps1 -Look C:\old\books.csv` | shows what a customer's old file holds, and writes nothing |

On Linux: `./solution.run.sh book_shelf`, with `--check`, `--reset`, `--draw`, `--as P2`, `--send` or `--to-me`, and `--look <file>`. It needs `dottalkpp`,
`house_app` and `house_app_check` built, as for every house app (`dottalkpp/data/apps/README.md`).

The first example is [`book_shelf/solution.yaml`](book_shelf/solution.yaml). The lesson about it is
`labtalk/lessons/student/from_a_problem_to_an_app_v0.md`. The second, [`art_room/solution.yaml`](art_room/solution.yaml),
has two paint cupboards, teams with a limit, and jars that must be used first. The third, [`seed_club/solution.yaml`](seed_club/solution.yaml),
has orders with many lines, each filled from one or more bags. The fourth, [`tool_shed/solution.yaml`](tool_shed/solution.yaml),
has a waiting list, so its forms go one way or the other. The fifth, [`old_library/solution.yaml`](old_library/solution.yaml),
starts with the files of three old programs, and hands its books back in the form the old one had. In the sixth,
[`shared_purse/solution.yaml`](shared_purse/solution.yaml), nobody can agree to their own request.
The seventh, [`toy_library/solution.yaml`](toy_library/solution.yaml), writes letters to everybody who is late.
The eighth, [`case_calendar/solution.yaml`](case_calendar/solution.yaml), keeps the times of a volunteer advocate for children. It shows
what to leave out: it works without a name, and a name that is there is covered for those who may not see it. Read [its own page](case_calendar/README.md) first.

## Start your own

Make a folder here (small letters, digits, `_`), copy `book_shelf/solution.yaml` into it, and change
it. Run it with `-Check` after each small change. It names what to fix, and the app is not opened
until it is right.

## What the file holds

| Part | Holds |
| --- | --- |
| `name`, `problem` | the title of the app, and the problem in the words of the person who has it |
| `numbers` | numbers of the problem, such as `DAYS: 14`. `{DAYS}` stands for it everywhere below |
| `kept` | the tables: columns, and the made-up rows the app starts with, or the old file they come from |
| `people` | only when it matters who presses a button: which table says whose account it is |
| `input` | the forms: a title, a button, and boxes |
| `choices` | what a box offers, each a SELECT: first the value it takes, then the words shown |
| `process` | for each form, the rules, one plain word for each step |
| `output` | the lists and reports, each a SELECT with a caption for every column. The app opens on the first |
| `try` | cases, each with the answer you expect |

**A column** is `[kind, caption]`. The kinds are `text 40` (or another length), `whole`, `number`
(three decimals), `money` (two) and `date`. After the caption can come `may be empty`, and
`from BOOKS` when it must be a key of that table. The first column of a kept table is its key. Put
a table below the ones it points at. A day in a row can be `today` or `today-24`, so an example does not grow old.

**A box** has `ask` and either `pick` (one of the choices) or `type` (`text`, `whole`, `number`,
`money`, `date`, `check`). It can have `if_empty: today`, `optional: yes` and `help`. Give a box the
name of the column it fills: that is how a choice knows its kind, and a text how long it can be.

**The rules** of a form are steps, done from top to bottom. Each is one word and what it is about:

```yaml
process:
  LEND:
    - find:  {title: BOOKS.TITLE, name: READERS.NAME}
    - check: {none in: LOANS, where: {BOOK: "{BOOK}", BACK: empty}, else: "{title} is already out"}
    - store: {in: LOANS, LOAN: new, BOOK: "{BOOK}", READER: "{READER}", LENT: "{DAY}"}
    - say:   "{name} has {title} for {DAYS} days"
```

| Word | What it does | Written as |
| --- | --- | --- |
| `find` | looks a value up | `{title: BOOKS.TITLE}` |
| `choose` | takes the best row by a rule | `{batch: BATCHES.BATCH, first by: USE_BY, where: {LITERS: "at least {QTY}"}, else: ...}`, or `last by` |
| `total` | counts rows, or adds up a column | `{loans: LOANS, where: {...}}`, `{owed: BILLS.AMOUNT}` |
| `calculate` | works a value out | `{due: "{DAY} + 14", amount: "{QTY} * {price}"}` |
| `decide` | gives one of two words, or does one of two lists of steps | `{state: {if: "{owed} more than {limit}", then: WAITS, else: OK}}`, and see below |
| `check` | refuses the form with the sentence after `else` | see below |
| `store` | keeps a new row | `{in: LOANS, LOAN: new, BOOK: "{BOOK}"}` |
| `save` | changes one row | `{in: LOANS, BACK: "{DAY}"}`, `{in: STOCK, where: {...}, JARS: "JARS - {QTY}"}` |
| `transfer` | less in one row, more in another, both or neither | `{in: STOCK, column: JARS, amount: "{QTY}", from: {SHELF: 1}, to: {SHELF: 2}, else: ...}` |
| `remove` | takes one row away | `{in: TEAMS}` |
| `approve` | a second person says yes | see below |
| `export` | hands rows over in a file others can open | see below |
| `paper` | prints rows on a page, with totals | see below |
| `send` | puts a letter in the outbox. A person sends it | see below |
| `calendar` | puts rows on a Google calendar of your own | see below |
| `repeat` | does steps for each row of a table | see below |
| `split` | spreads an amount over rows, one after another | see below |
| `say` | tells what was done; always the last step | `"{title} is lent"` |

Two more words live elsewhere: a person **picks** in a box, and rows are **sorted** in a choice or an output.

- **All or nothing.** What `store`, `save`, `transfer` and `remove` do is seen by every step below them, but it is written
  only at the end. When a check refuses, nothing is written, also when the check is the last step.
- **`new`** gives a new row the next free number. The number of a row that was removed is not given again. After that, `{new ORDERS.ORDER_NO}` is the number it was given, for the rows that point at it.
- **`{me}`** is the key of the person who is signed in, when the file has a part `people`.
- **`{BOOK}`** is what was typed in that box, `{title}` what a step above found, `{DAYS}` one of the numbers.
  `{today}` and `{today-7}` are days. Put quotes around a value that starts with `{`. Nothing typed can become part of a statement.
- **`where`** says which rows, such as `{BOOK: "{BOOK}", BACK: empty}`. All of it must be true. A value can have
  `not`, `before`, `after`, `less than`, `more than`, `at least` or `at most` before it, or be `empty` or `not empty`.
  Two of them, such as `{DONE: ["at least {SINCE}", "at most {UNTIL}"]}`, give a stretch of days. Without a `where`, `find`, `save` and `remove` take the row whose key is in the box of the same name.
- **`check`** is one of these, with an `else`:
  `{none in: LOANS, where: ...}`, `{some in: LOANS, where: ...}`,
  `{fewer than: 2, in: LOANS, where: ...}` (also `more than`, `at least`, `at most`), or
  `{that: "{DAY} at least {lent}"}` (also `is`, `is not`, `before`, `after`, `less than`, `more than`, `at most`).
- **Checked for you.** A changed or removed row must be there, and be one row. A stored or saved key of
  another table must be there. A transfer needs an amount above 0, two different rows, and enough to take. A row that
  another table points at with `from` is not removed.

**One way or the other.** `decide` with `if` on top does the steps under `then`, or the ones under `else`:

```yaml
    - decide:
        if: "{line} more than 0"
        then:
          - choose: {next: WAITING.WAIT, first by: WAIT, where: {TOOL: "{which}"}}
          - save:   {in: WAITING, where: {WAIT: "{next}"}, HELD: "{today}"}
          - say:    The {tool} is set aside.
        else:
          - say:    The {tool} goes in the shed.
```

`if` takes the same comparisons as `check: {that: ...}`. Without an `else`, nothing is done when it is not so. Any step can stand under `then` and `else`, also
another `decide`. A name that both ways give, such as `{n}` in each, is known after them; a name that only one gives is not. `say` stands either at the end of
both ways, and then `decide` is the last step, or once after them.

**For each row.** `repeat` does the steps under `do` once for each row it finds. `words` names the values of the row at hand:

```yaml
    - repeat:
        for each: LINES
        where: {ORDER_NO: "{ORDER_NO}"}
        words: {line: LINE, seed: SEED, qty: QTY}
        else: This order has no lines
        do:
          - split:
              amount: "{qty}"
              over: BAGS
              column: PACKETS
              where: {SEED: "{seed}", PACKETS: more than 0}
              first by: USE_BY
              words: {bag: BAG}
              else: "There are fewer than {qty} packets left"
              do:
                - save:  {in: BAGS, where: {BAG: "{bag}"}, PACKETS: "PACKETS - {part}"}
                - store: {in: PARCELS, PARCEL: new, LINE: "{line}", BAG: "{bag}", QTY: "{part}"}
```

`split` takes from the first row what it has, then from the next, until the amount is used up. `{part}` is what comes from
the row at hand. When all the rows together have too little, the form is refused with `else`. The steps under `do` write down what
was taken; `split` itself changes nothing. The second line of an order sees what the first line took. Words named inside are not
known after the last step of `do`. A form can go through 500 rows. Both take `first by` or `last by`; without one, the key gives the order.

**A second person says yes.** First say who is who, then use `approve`:

```yaml
people:
  in: PEOPLE
  account: ACCOUNT
```

```yaml
    - approve:
        in: REQUESTS
        asked by: WHO
        approved by: AGREED_BY
        on: AGREED_ON
        who: {BOARD: "Y"}
        else: Only the board can agree
```

- **Who you are** comes from the computer: the account you signed in to Windows or Linux with. The column after `account` holds it for each person,
  as `cora` or, with the name of the computer or domain before it, `SHOP\cora`. Nothing typed in the app changes it, and the app has no password of its own.
- `approve` refuses the person who asked, a row that somebody approved already, and everybody `who` leaves out. Then it fills in who and, with `on`, the day.
- `asked by` and `approved by` are columns `from` the table of people. Only `store` can fill the first, with `{me}`, and only `approve` the second. A solution that
  does it another way is named as a mistake. A `save` may set the second back to `empty`: then the yes is gone, and somebody must say it again.
- A change to the row later on does not take the yes away. When the amount may still change, let that form set `AGREED_BY: empty`, or `check` that it is empty.
- A case says who presses the button: `{do: AGREE, as: P3, with: {REQUEST: 1}, get: done}`.
- `practice: yes` under `people` lets one person play all parts: `-As P2` opens the app as P2, and every answer says it was practice. It is for examples. Leave it out of a real app.
- This is a rule, not a lock. Somebody who opens the tables themselves, in the page "What is kept" or with another program, is past it.

**Not for everybody's eyes.** Write `covered` after the caption of a text column, and say who may see it:

```yaml
kept:
  CHILDREN:
    columns:
      NAME: [text 30, Name, may be empty, covered]
people:
  in: PEOPLE
  account: ACCOUNT
  may see: {NAMES: "Y"}
```

- In every output and choice, everybody else gets `**********` in its place. An empty value stays empty. The page "What is kept" leaves the column out, for all.
- Who you are comes from the computer, as above. The app looks at it when it starts, so a change of account needs a new start.
- A form can fill a covered column. It cannot read one, because what it says is seen by everybody who uses it.
- A case can look as somebody: `{see: MINE, as: P2, where: {NR: 2}, shows: {NAME: "**********"}}`. Without `as` it looks as nobody, who may see nothing.
- This too is a rule and not a lock. The value is in the table file, and "Open table" shows it, as does another program.

**A file for somebody else.** `export` puts rows of a kept table or an output in a file:

```yaml
    - export:
        from: BOOKS
        file: BOOKS_{today}.DAT
        fixed: {number: 1-6, title: 7-36, author: 37-56, bought: 57-64, price: 65-71}
        columns: {BOOK: number, TITLE: title, AUTHOR: author, BOUGHT: bought, PRICE: price}
        dates: YYYYMMDD
        cents: [PRICE]
```

- The name says the shape: `.csv`, `.tsv`, `.psv` or `.json`. A `.txt` or `.dat` needs `separator` or `fixed`. `separator`, `fixed`, `encoding`, `dates`,
  `decimal` and `cents` mean the same as under `import` below, `empty` is the one word to write for nothing, and `change` turns ours into theirs. Two of ours cannot become the same word.
- The engine writes the file, with `EXPORT MAP`. A number has as many decimals as its column in the table, and money always two.
- `columns` is ours, then theirs. Without it every column goes along under our name. `where`, `first by`, `last by` and `else` work as in the other words.
- The file is in `<name>/app/out`, and the form shows where. An older file is never written over: the new one becomes `out-2.csv`.
- Nothing is cut off to make it fit. The engine reads each row back before it writes it. When one value would come back different, the form is refused and there is no file.
- It is done with the rest of the form: the file has what the steps above it did, and when a step below refuses, there is no file.
- A case can hold it against an example the customer gave: `{do: GIVE_BOOKS, get: done, same as: old/BOOKS.DAT}`. How the lines end does not count.

**A paper.** `paper` puts rows of a kept table or an output on a page, and the browser opens it. Ctrl+P there prints it, or keeps it as a PDF:

```yaml
    - paper:
        title: "Hours and miles, {SINCE} to {UNTIL}"
        text: "{hours} hours and {miles} miles"
        from: LOG
        columns: [DONE, WHAT, TREE, MINUTES, MILES]
        where: {DONE: ["at least {SINCE}", "at most {UNTIL}"]}
        first by: DONE
        total per: TREE
        add up: [MINUTES, MILES]
        else: Nothing was done between {SINCE} and {UNTIL}
```

- Only `title` and `from` are needed. `columns` is a list, with the captions the columns have, or gives each another caption: `{DONE: Day}`. Without it every column is on
  the paper, apart from covered ones.
- `add up` puts a total at the end, and `total per` one under each group of rows with the same value. They add up what is on the paper.
- When there are no rows, the form is refused with the sentence after `else`, and there is no paper.
- To print the list on screen as it is, no form is needed: that is "Print this list" in the menu File, or Ctrl+P.
- The page is in `<name>/app/data/papers`. A paper with the same title takes the place of the older one. It is the same kind of page as the invoices of the sample companies.
- `paper: words` in a case says what must be on one: `{do: SHEET, get: done, paper: "All together 225 48"}`.

**A letter.** Mail cannot be taken back, so a form never sends any. `send` puts a letter in an outbox, and it goes when a person says so:

```yaml
    - send:
        to: "{mail}"
        subject: "{toy} is late"
        text: |
          Dear {name},

          "{toy}" was due back on {due}.
        else: "{name} has no mail address"
```

- `to` is one address, or one name that holds it. When it is empty, the form is refused with the sentence after `else`. Nothing can be added to a letter: it is plain text.
- The letter is in `<name>/app/outbox`, as a text file you can read. It is there only when the whole form is done. Each letter has its own number.
- In a subject, `"` becomes `'`, `%` becomes `percent` and `&` becomes `and`, because the engine's command does not take them. The text stays as you wrote it.
- `-Send` shows the letters one by one, from whom, to whom, and every word, and asks each time. Only `y` sends. `x` puts a letter aside for good, and anything else leaves it waiting.
- What went is in `outbox/sent`, with the day and the sender. When a try breaks off, the letter is called `.sending`. Nobody knows whether it went, so it is not tried again by itself.
- The engine's own `SMTP SEND` takes it to the mail server. It wants a DotTalk++ member who may use `host.shell`, so `-Send` asks for your member name and password, and keeps neither.
- Mail settings are `SMTP_USER` and `SMTP_PASS` (with `SMTP_HOST` when it is not Gmail), or on Windows the entry `x64base-gmail-smtp` in the Credential Manager,
  the one the project's other mail uses. **Everybody who gets a letter sees that address as the sender.** Without settings, `-Send` only shows the letters.
- Addresses at `example.com`, `.example` or `.test` are for examples. No letter is ever sent to one, and `-ToMe` is the way to try such a solution with real mail.
- Cases never send. `letter: words` in a case says what must be in one: `{do: REMIND, get: done, letter: "Subject: Wooden train is late"}`.
  The words of a letter may be on more lines than yours.

**A Google calendar.** `calendar` makes a calendar in the person's own Google account the same as the rows of a table or an output:

```yaml
    - calendar:
        name: Case calendar
        from: AGENDA
        key: EVENT
        title: [WHAT, TREE]
        day: DAY
        time: CLOCK
        minutes: 60
```

- `name`, `from`, `title` and `day` are needed, and `key` for an output: the column that tells the events apart and never changes. A kept table has its own.
- `title`, `place` and `note` are one column or a list of them, and empty ones are left out. `time` is a text column with times such as `15:30`. A row without a time is
  an event of the whole day. An event with one takes `minutes`, or an hour. `where` picks rows, as everywhere.
- Press the button again when the rows change. New rows are added, changed ones are changed, and the event of a row that is gone is taken off. Nobody has to remember what went before.
- The engine's own `GOOGLE PUT CAL` does it, on a calendar it made itself. It cannot see or change the other calendars of the account. The guide is
  [`google.md`](../../../../docs/manuals/user/google.md). Parts 1 and 2 of it are needed once: a client of your own at Google, and the sign-in.
- Nothing goes to Google unless the app was started with `-Google`. That asks for your DotTalk++ member name and password, because the engine lets only a member who may use
  `host.shell` go to the network. They are kept while the app is open, and in no file. When nobody is signed in at Google yet, your browser opens for it.
- What is covered cannot go to a calendar. Give the events an output of their own, as the case calendar does: then the page shows exactly what goes.
- `calendar` goes alone: a form with it changes no table, and a solution has one such form. So when Google says no, nothing is half done.
- Cases send nothing. `calendar: words` in a case says what must be among the events: `{do: GOOGLE, get: done, calendar: "15:30 to 16:30 Visit, Maple"}`.

**SQL, for what the words cannot say.** A step can be `run: UPDATE ...`, or `run: {run: UPDATE ..., rows: 3}` when it must change
3 rows. `find` can take a whole SELECT, and `check: {no rows: SELECT ..., else: ...}` refuses when the SELECT finds a row. A form can also
have all its rules as SQL, in four parts: `find`, `refuse` (each a `when` and a `say`), `do` and `say`.
`test_solution.py` holds the book shelf that way, and both ways must pass the same cases. In SQL, `{new LOANS.LOAN}` is the next free
number, and `{BOOK}` needs no quotes around it.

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

Outputs and choices are SQL of our own engine. A SELECT can read an output by its name, like a table.
YAML needs quotes around a sentence that starts with `{`, or has `: ` in it. Inside `{ }`, also when it has a comma.

## Show it before it is built

Every run draws the solution from its file, so the diagrams cannot fall behind the app. `-Draw` does only that, and opens them:

| Diagram | Ask the customer |
| --- | --- |
| What is kept: the tables | Is everything we must remember here? |
| How the work goes: what goes in, what is kept, what comes out | Is this how the work goes? |
| What you see: the lists, reports and buttons | Can you find what you need? |
| Each form: its rules, and where it says no | Would you refuse this too? |

Each has two views. "In plain words" has the captions a customer knows, "For developers" has table and column names and the SQL. Start with the first.

**Anchors.** Each diagram has a name that does not change, such as `DIAG-BOOKSHELF-LEND`: the folder, then the name of the form, or `DATA`, `FLOW` or
`SCREENS`. A remark such as "in DIAG-BOOKSHELF-LEND, a teacher may have four" still points at the right place when the diagram has been drawn again.
A form that is taken out leaves its anchor under "Retired", so keep the names of folders and forms.

`<name>/diagrams.md` holds them as Mermaid text, for GitHub and for documents; commit it with `solution.yaml`. The page for the browser is
`<name>/app/diagrams.html`, made again each time. It fetches the Mermaid program from cdnjs.cloudflare.com and sends nothing there; without
a connection it shows the text. The drawings hold names and rules, none of the kept rows.

## Start with a customer's own data

A kept table can take its rows from an old file, with `import` in place of `rows`. Working out what the old file
holds is the real work. Do it in four steps, and let the program check each one.

1. **Look.** `.\solution.run.ps1 -Look C:\old\members.csv` shows each column: what it looks like, the longest value, how many are empty,
   and examples. For a file without separators it shows the first lines under a ruler, and the places that are always empty.
2. **Name.** Ask the customer what each column means. Ask for two things they know by heart: how many rows there are, and a total.
3. **Map.** Say which old column fills which of ours. What nobody needs is named too, so that nothing is lost in silence.
4. **Prove.** DotTalk++ reads the old file, and compares the rows and the totals with what the customer said before it loads anything. Then the
   table itself is asked for both again. Put a few rows the customer knows under `try`.

```yaml
kept:
  MEMBERS:
    columns:
      MEMBER: [whole, Number]
      NAME:   [text 30, Name]
      JOINED: [date, Joined]
      OWES:   [money, Owes, may be empty]
      KIND:   [text 8, Kind]
    import:
      file: old/members.csv
      separator: semicolon
      rows: 5
      totals: {OWES: 1254.25}
      columns: {MEMBER: Nr, NAME: Full name, JOINED: Joined, OWES: Owes, KIND: Kind}
      left out: [Remarks]
      dates: MM/DD/YYYY
      empty: [n/a]
      change: {KIND: {A: adult, C: child, S: senior}}
```

| Part | Holds |
| --- | --- |
| `file` | the old file, inside the folder of the solution. It is only read |
| `rows` | how many rows the customer says there are. Always needed |
| `columns` | our column, then theirs |
| `left out` | their columns that nobody needs. One that is in neither place is an error |
| `totals` | sums the customer knows, for columns of numbers |
| `separator` | `comma`, `semicolon`, `tab` or `pipe`. Without it, `.csv` has commas, `.tsv` tabs and `.psv` pipes |
| `fixed` | for lines of fixed lengths: `{number: 1-6, title: 7-36}`, a name for each column and its first and last place |
| `table` | which table of a SQLite file (`.db`, `.sqlite`) |
| `encoding` | `utf-8` when left out; `windows-1252`, or `cp437` and `cp850` for DOS files |
| `dates` | how their days are written, such as `MM/DD/YYYY` or `YYYYMMDD`. A year of two digits is refused: it does not say its century |
| `decimal` | `comma` when they write 1.234,50. In JSON and SQLite, numbers are plain unless you say `point` or `comma` |
| `cents` | columns without a point, where 0001299 is 12.99 |
| `empty` | words that mean nothing was filled in |
| `change` | their codes, and ours |
| `number` | our key, when they had none. The rows are numbered from 1 |

Spaces before and after a value are dropped. It reads `.csv`, other separated text, lines of fixed lengths, `.json` (a list of rows, or one row on each line) and SQLite.
From Access, Excel or a database server, save the table as CSV first.
A yes or no in JSON arrives as `true` or `false`; `change` turns it into your word.
A problem is named with its line in the old file, the first eight at once, and that file is not loaded until every one is solved.

What you write under `import` becomes a map file, `app/tables/<table>.map`, and the engine's own `IMPORTSQL MAP` reads the old file by it.
No other program changes the data on the way. The same map works by hand in DotTalk++: `IMPORTSQL MAP CHECK` shows what would come in and writes nothing.

**Real customers' files** hold real people. Put them in a folder `private` inside your solution (`file: private/members.csv`): git ignores it.
What the app makes from them, in `app`, is ignored too. Do not put such rows under `try`, and do not give the file to an AI
unless the customer agreed.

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
starting rows in the file, the app gets a new copy and the old one is moved to `app/data.old-...`; no
table is deleted, and only the newest old copy keeps its indexes. A change to rules, choices or lists keeps your data. Close the app before you run the command again.

## What it cannot do yet

- A text cannot hold a `|` between spaces, or a line break, because that is how the forms tell values and rows apart. An old file that has one is named.
- One column is the key of a table, not two together.
- The button "Add row" in the page "What is kept" adds nothing: it is for tables whose numbers the engine gives out. Give the app a form that
  does a `store`, as `NEW_FAMILY` does in `toy_library`. Changing and deleting rows works there.
  In `shared_purse` there is none for people: who may say yes should not be added with a button that everybody has.
- A page shows one list. The layout is always pages, buttons and a list.
- A form has the boxes you gave it, not a list to fill in. An order with many lines is typed one line at a time.
- `decide` looks at one comparison. For more than one, put a `decide` inside the other, or `total` the rows for which all of it is true.
- `send` writes plain letters to one address each, and adds no file to them. `export` makes a file, and a person takes it from there.
- `paper` prints one table of rows on a page, with words above it. It has no picture, no logo and no line to sign on.
- `calendar` sends to Google and reads nothing back. What is typed in Google does not come into the app.
- `export` makes no Excel or SQLite file, and does not write into another database.
- `import` fills the tables when the app is made. A form cannot read a file, and a new file from the customer means a new copy of the app.
- `remove` marks a row as deleted, as the engine does. No list shows it, but it is in the file until the table is packed.
- It has no sign-in of its own; `{me}` comes from the computer. Anyone who opens the app can change any kept row in its table, past the
  rules of the forms.

## Files

- `solution.py`: reads the file, makes the app, tries the cases
- `solution_words.py`: the words, checked against the tables and turned into steps
- `solution_import.py`: shows a customer's old file, and writes the map file by which the engine reads it
- `solution_export.py`: writes the map file by which the engine writes a file for somebody else
- `solution_paper.py`: makes the page of a paper
- `solution_calendar.py`: hands events to the engine, for a Google calendar
- `solution_send.py`: puts letters in the outbox, and goes through them with a person
- `solution_diagrams.py`: draws the diagrams, in both views
- `solution_work.py`: carries out the steps when a button is pressed
- `test_solution.py`: mistakes that must be named, and rules that must go wrong when broken.
  `python test_solution.py`, or with `--engine <dottalkpp>` for the ones that run the engine
