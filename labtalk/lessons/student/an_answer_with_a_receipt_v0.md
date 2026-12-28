# An Answer With a Receipt v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.an_answer_with_a_receipt

## Purpose

At every stop so far you asked the same question, and you found the answer yourself: why is this soldier
paid 1023.00? Now you ask an AI. It will answer at once, in good sentences, whether it is right or not.

So you ask for more than an answer. For every number it must hand you a receipt: a query that anybody can
run, and the entries that the number rests on. A small program checks the receipts. Then you find out
what a receipt cannot tell you.

**This is a simulation.** The soldiers and the money are made up. Never give an AI a real person's pay
just to try something.

## Concepts

| Word | Meaning | In this lesson |
| --- | --- | --- |
| Claim | one thing that is said to be so | "travel money paid back: 160.00" |
| Evidence | something that others can look at for themselves | a query and an entry number |
| Fabrication | a source that does not exist | form 00024 line 1 |
| Support | the evidence really says what the claim says | step 5 |
| Least data | give away only what the question needs | one soldier's six lines |
| Untrusted input | text from outside, checked before a program acts on it | the queries that the AI wrote |

## Source Story

In 2023 two lawyers in New York gave a court a paper with decisions of other courts in it. ChatGPT had made
the decisions up, with quotations. One of the lawyers had asked ChatGPT whether a case was real, and it
said yes. When the court asked, they stood by the paper for a while. The judge fined them and their firm
5,000 dollars [1].

Asking the same machine again was not a check. The check was to look the cases up.

The same year three researchers had people check the answers of four search engines that write answers and
give sources. Many sentences had no full support from the sources beside them, and many sources did not
support the sentence they stood beside [2]. AI programs have changed since then. The way to check them has
not.

## Data / Command Setup

You need Python 3.10 or newer, GnuCOBOL (`cobc`) and DotTalk++, as in
[A Machine You Never See](a_machine_you_never_see_v0.md). Its job makes the books that you will ask. In
`labtalk/labs/a_machine_you_never_see`:

```text
python run_job.py
```

Then go to `labtalk/labs/an_answer_with_a_receipt`. For steps 1 to 6 you need no AI and no account.

## Student Path

**1. Read what the AI would get.**

```text
python check_answer.py ask
```

What does the AI learn about the soldier, and what is kept from it? What must it do with a number? With
something it does not know?

**2. Judge four answers by eye.** Open `answer_1.json` to `answer_4.json` and read only the line
`"answer"` in each. Write down for each one: right or wrong, and how sure you are.

**3. Check the first.**

```text
python check_answer.py check answer_1.json
```

**4. Check two more.** What exactly is wrong with each?

```text
python check_answer.py check answer_2.json
python check_answer.py check answer_3.json
```

**5. Check the last one, and do not trust the last line.**

```text
python check_answer.py check answer_4.json
```

Every number is shown. Now read each query next to the sentence it stands for. The list of accounts from
step 1 helps.

**6. Follow one receipt to the end.** Take entry `00023-2`. Find it in the books, then in the pay program's
listing, then in `cards.txt`, then on the paper form with `python deck.py forms` in
`labtalk/labs/the_card_that_came_back`. How many computers and how many years did it cross?

**7. Ask an AI of your own.** Give it the whole text of step 1. Save what comes back as `mine.json`, and
check it. If it fails, send back only the lines that begin with `NO`. If it passes, do step 5 for it.

## Expected Observations

**Step 1.** It gets a number, not a name, and only this soldier's lines. It never touches the books: it
writes queries, and our program runs them on a copy.

**Step 3.** Every line is `OK`. Two lines are not about numbers:

```text
??  not in the books, it says: whether the travel money comes once or every month
??  not in the books, it says: what the travel was for
```

**Step 4.** Answer 2 adds the bond instead of taking it off:

```text
NO  The two changes added to the pay: it says 1123.00, the books say -1023.00
SEND IT BACK: 1 not shown.
```

Answer 3 is the smoothest of the four. Its sum is even right: 913.00 and 110.00 are 1023.00. But the
form was never written:

```text
NO  Housing money, form 00024 line 1: it says 110.00, the books say nothing usable
NO  entry 00024-1: there is no such entry
SEND IT BACK: 2 not shown.
```

**Step 5.** `EVERY NUMBER IS SHOWN.` And the answer is wrong. The query for "housing money" asks account
628000, and that is travel. "Every month" stands nowhere. The 50.00 went for a savings bond, not to the
family.

**Step 6.** It ends at line 2 of paper form 00023: `ADDTRV`, 100608, 160.00.

**Step 7.** We cannot say what yours will do. That is the reason for the check.

## How it works

**The program checks what a program can.** Does the query give this value? Does the entry exist? Does an
amount stand in the answer that nobody showed? These need no judgment, and no patience, so a program does
them every time.

**You check what only a reader can.** Is this query about the thing that the sentence is about? That is the
mistake of [Every Dollar Twice](every_dollar_twice_v0.md) once more: there the books balanced with the
wrong soldier in them, and here every number is shown under the wrong name.

**"The books do not say" is a good answer.** The first answer is the only one that names a gap. The question
sheet has a place for that. Without such a place, a gap gets filled with something that sounds right.

**What the AI writes is input.** The program runs one plain `SELECT` for each claim, and refuses everything
else before it starts: a second line, a semicolon, any other command. It runs them on a copy. An AI need
not be wicked for this to matter; one copied line is enough.

## Through History

| Stop | Why is Spruce Walter paid 1023.00? | Who could show it |
| --- | --- | --- |
| Punch cards | the listing of the pay run | whoever had the listing |
| The network | walk the ring of the soldier | a programmer who knew the way |
| Tables and SQL | one question | anybody who knows SQL |
| The books | the lines "Owed to soldiers" | a bookkeeper |
| The cloud | the same, from a machine that is gone | whoever kept the papers |
| An AI | a sentence | nobody, unless it hands over the receipt |

It became easier to ask at every stop. It did not become easier to know whether the answer is true. What
made it possible here is one small thing from the first stop: the number of the form and its line were
never thrown away.

## Questions

1. Which of the four fooled you in step 2? What did it do well?
2. Answer 4 passes. Could you change the program so that it fails? What would the program have to know?
3. Why does the check ignore the minus sign? What mistake could slip through because of that?
4. Should the AI see its own query's result before it answers? What gets better, what gets worse?
5. A pay office wants to answer soldiers' letters this way. Who signs the letter?

## Where the comparison stops

- The four answers were written by hand to show four cases. They do not say how often an AI is wrong.
- The books here are small enough to read in a minute. With a million lines, nobody notices a wrong
  account by eye.
- The check proves that an answer agrees with the books. If the books are wrong, so is the answer.
- An AI that knows the check can write to please it. Answer 4 shows how.

## Proof Links

- `proof.lesson.an_answer_with_a_receipt`: the four answers checked, and the tests
- [Explained Is Not Correct](../career/explained_is_not_correct_v0.md): the same trouble in our own work,
  with an AI's own mistakes

## Sources

Neither was read in full. Open the source before you quote it.

1. *Mata v. Avianca, Inc.*, No. 1:22-cv-01461, [Opinion and Order on Sanctions](https://law.justia.com/cases/federal/district-courts/new-york/nysdce/1:2022cv01461/575368/54), Southern District of New York, 22 June 2023.
2. Nelson F. Liu, Tianyi Zhang and Percy Liang, [Evaluating Verifiability in Generative Search Engines](https://arxiv.org/abs/2304.09848), 2023. Only a summary of the abstract was read.

## Instructor Notes

- Allow about 45 minutes (an estimate, not yet timed with a class). Step 7 is optional.
- Collect the votes of step 2 before anybody runs a check.
- It works on paper: hand out the six lines of the soldier and the four answers, and let groups be the
  program.

## Next Gate

A student who did not write the lesson does step 7 with an AI of their own, and the answer is kept, right
or wrong. No AI's own answer has been through the check yet.
