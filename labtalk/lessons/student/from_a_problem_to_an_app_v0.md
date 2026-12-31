# From a Problem to an App v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.from_a_problem_to_an_app

## Purpose

A teacher says: "We lend books from a shelf in our classroom. I keep the loans in a notebook and
lose track." That is a problem, not a program. In this lesson you see it become a working app from
one readable file, and you change a rule and prove that your change works.

The idea is one of the oldest in computing: input, process, output, and what must be remembered in
between. It works the same whether you or an AI writes the file.

## Concepts

| Word | Meaning | In the book shelf |
| --- | --- | --- |
| Kept | what must be remembered | books, readers, loans |
| Input | what somebody types or picks | which book, which reader, which day |
| Process | the rules, and what is written | refuse a third book; write the loan |
| Output | what we want to know | who has which book, and what is late |
| Case | an example with the answer you expect | Ben has two books, so a third is refused |

## Apps, dataset and commands

- The solution: `dottalkpp/data/systems/solutions/book_shelf/solution.yaml`
- The command: `solution.run.ps1` on Windows, `solution.run.sh` on Linux
- Dataset: six real book titles, four made-up readers and five made-up loans, in the solution file

## Safety

The app and the cases work on copies of their own, inside the solution's folder. You will work on your own copy
of the file, `my_shelf`, so the example stays as it is.

## Setup

```powershell
cd D:\code\ccode
mkdir dottalkpp\data\systems\solutions\my_shelf
copy dottalkpp\data\systems\solutions\book_shelf\solution.yaml dottalkpp\data\systems\solutions\my_shelf
```

`D:\code\ccode` is where the project is; yours may be elsewhere. On Linux the command below is
`./solution.run.sh my_shelf`, and `--check` stands for `-Check`.

## Student Path

**1. On paper first.** Read only the `problem` at the top of `my_shelf/solution.yaml`. Write four lists:
what must be kept, what goes in, the rules, what must come out. Then read the rest of the file and compare.

**2. Run it and use it.**

```powershell
.\solution.run.ps1 my_shelf
```

Lend a book to Cora. Then try to lend one to Ben. What does the app say, and which line of the
file says it? Close the app.

**3. Change a number.** The teacher now allows three books. Before you change it, predict which
cases at the bottom of the file will go wrong. Then change `MOST: 2` to `MOST: 3` and run:

```powershell
.\solution.run.ps1 my_shelf -Check
```

Is the program wrong, or are the cases? Put the 2 back.

**4. A new rule: write the case first.** The teacher wants every book to go around: nobody borrows
the same book twice. Add this as the last line of the file, and run `-Check`. It must go wrong. Why is that good?

```yaml
  - {do: LEND, with: {BOOK: B001, READER: R001}, get: refused, because: had it before}
```

**5. Now the rule.** Read the steps under `process`, `LEND`, aloud. Add this one below the two other checks,
with the same indent. Run `-Check` again.

```yaml
    - check: {none in: LOANS, where: {BOOK: "{BOOK}", READER: "{READER}"}, else: "{name} had it before. Let someone else read it"}
```

## Expected Observations

- **Step 2.** Cora gets the book, and it appears in the list at once. For Ben: `Not done: Ben Example already has 2
  books, and that is the most`. Nothing is written.
- **Step 3.** `2 went wrong`. Case 7 expected a refusal, and the book was lent. Case 11 then goes wrong too,
  because the book it wants to lend is already out. One change, two red cases, one cause.
- **Step 4.** `WRONG case 13: LEND B001, R001: done. Ana Example has Charlotte's Web for 14 days`,
  then `you expected refused, because: had it before`, and `1 went wrong`.
- **Step 5.** `5 reasons to refuse`, 13 cases, and `All went as expected`.

## How it works

The command writes five kinds of tables from the file: the data, its captions, the screens, the menu and the forms. One
program, `house_app`, reads those tables and draws the window. No program was written for the book shelf.
The same program draws the boat company's and the creamery's apps. The drawing is
`labtalk/diagrams/app_from_database_to_window_v1.mmd`.

## Questions

1. Step 3 changed one number. How many places used it? What if the 2 had been typed in each of them?
2. A case of a refusal must say `because`. What could go wrong without it?
3. An AI can write the whole file, the cases too. If it misunderstood the teacher, what will the cases say?
   Who can notice?
4. Which rule in step 5 is checked first when Ana already has two books? Does it matter?
5. Which steps of LEND only ask, and which one writes? What is written when a check refuses?
6. Write the four lists for another problem: a sign-up sheet, a tool shed, a pet's medicine.

## Where the comparison stops

- Real library systems also handle holds, fines, several copies of one book, and who may see what.
- A case shows that one example works. It does not show that every example does.
- Anyone who opens this app can change a table by hand, past the rules.

## Proof Links

- `proof.gui.solution_words`: the example and the steps above, with the rules as words, run on Linux
- `proof.gui.solution_file_book_shelf`: the same with the rules as SQL, as the lesson first had them
- `dottalkpp/data/systems/solutions/README.md`: what a solution file can hold

## Instructor Notes

- Allow about 45 minutes (an estimate, not yet timed with a class).
- Collect the paper lists before anyone reads past the problem. Expect the day a book came back to be missing.
- Step 4 is test-first development. The red run is the point: it shows that the case can fail.

## Next Gate

A student who did not write the lesson follows it on Windows. The steps were run on Linux on
2026-12-31 (UTC).

## Credits

The problem idea, "describe the problem", input, process, output as its shape, and the task words that start with store, save, transfer and choose: Derald, the owner of this project.
The solution file, its programs and this draft: Claude (Anthropic).
