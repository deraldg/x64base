# A Machine You Never See v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.a_machine_you_never_see

## Purpose

The pay run has come from paper forms to the books of a company, always on a computer you could
touch. Now it leaves the room. You send the cards to a computer that you never see. It starts empty,
does the whole job, sends two papers back, and is gone.

How do you know that it did the same work as your own computer? And what have you given away?

**This is a simulation.** The soldiers and the money are made up. That matters more here than before:
what you send to somebody else's computer should be safe to send.

## Concepts

| Word | Meaning | In this lesson |
| --- | --- | --- |
| Cloud | computers of somebody else, used over a network when you need them | a Linux machine that GitHub lends for some minutes |
| Job | work that is described completely, and then runs with nobody there | from the cards to the answer |
| Recipe | the job, written down for a machine that knows nothing | `pay-run-cloud.yml` |
| Reproducible | the same input gives the same output, anywhere | `answer.txt` |
| Hash | a short number worked out from a whole file | SHA-256: 64 characters |
| Evidence | what is left when the machine is gone | the two papers |

## Source Story

**A machine far away is not new.** In the first lesson, forms and cards went from many Army posts to
one pay center. Nobody at the post saw the UNIVAC. A listing came back, and putting one rejected card
right took six days on average at two posts. The sources are in
[The Card That Came Back](the_card_that_came_back_v0.md).

**What is new?** In 2011 the American standards institute NIST wrote down what makes a cloud. It names
five things [1]: you help yourself, you reach it over the network, many customers share the machines,
you get more or less as you need, and the use is measured. Question 1 asks you to test the pay center
and GitHub against that list.

**Whose machine is it?** GitHub says that each of its standard machines is a new virtual machine. It
runs its Windows machines, and some of its Linux ones, at Microsoft Azure. Other Linux jobs can run at
Amazon's AWS or at Azure [2]. So you ask GitHub, and GitHub asks somebody else. For public projects
the standard machines are free [3].

## Data / Command Setup

On your own computer you need Python 3.10 or newer, GnuCOBOL (`cobc`) and DotTalk++. If DotTalk++ is
not in `dottalkpp/bin`, name the program in the environment variable `DOTTALKPP`.

For step 5 you need a GitHub account and a copy of the project under your own name, a fork. Without
them, read the saved run named under Proof Links. GitHub shows the pages of a run only to people who
are logged in [4].

The job works in its own folder, `dottalkpp/data/tmp/pay_history/cloud`, which it empties each time.
Your cards and tables of the other lessons are not touched.

## Student Path

**1. Look at what you send.** Open `cards.txt` in `labtalk/labs/a_machine_you_never_see`. It has the ten
cards you know, put right, behind the control card with their count and total.

**2. Run the job at home first.** In a terminal, in that folder:

```text
python run_job.py
```

One command now does the work of three lessons: it compiles the pay program, runs the cards, posts the
entries, makes the books and asks four questions. Write down the last line, or its first eight
characters.

**3. Look at the two papers.** Which of them would be the same on another computer? Which would not?

**4. Read the recipe.** Open `.github/workflows/pay-run-cloud.yml`. You never installed a compiler for
this machine. Who does? Make a list of everything that your own computer already had.

**5. Send it.** In your copy of the project, make a branch whose name starts with `pay-run/`, and push it:

```text
git switch -c pay-run/my-first
git push -u origin pay-run/my-first
```

Then open the page Actions of your copy on GitHub. You may have to allow workflows there first.
Follow the step "Run the pay run" to its last line. Compare it with yours.

**6. Break it.** Copy `cards.txt` to `bad.txt` and let two figures change places, as a tired hand does: on
Cedar Ruth's card, `0014000` becomes `0041000`. Predict first: which programs run, and which do not?

```text
python run_job.py bad.txt
```

**7. Look for the machine.** Where is the computer of step 5 now? What is left of its work, and for how
long? The recipe says.

## Expected Observations

**Step 2.** The pay run ends with `BATCH IN BALANCE: PAY IT`, the posting program reports 11 entries with
36 lines, and the last line is:

```text
SHA-256 of answer.txt: 818dbac5355aa84b76df2f08bb032ce15098e84c3ac0107c23bd6ec9c0805b66
```

**Step 3.** `answer.txt` is the same everywhere. It has the answer you know:

```text
HOW MUCH DO WE OWE SPRUCE WALTER?
  OWED
  -1023.00
```

`machine.txt` is different each time, if only by the clock.

**Step 4.** The machine installs the COBOL compiler and the build tools itself, and builds DotTalk++ from
its source. That took six and a half minutes of our run. The pay run took one second.

**Step 5.** The same 64 characters. On our run the other paper said:

```text
system    Linux 7.0.0-1024-azure x86_64
cobol     cobc (GnuCOBOL) 3.2.0
machine   GitHub Actions 1000004747, image ubuntu26 20261214.36.1
```

At home we had an older compiler, 3.1.2, on another Linux. The answer did not notice. In this run the word
`azure` tells whose computer it was.

**Step 6.** The pay program runs and holds the batch. The posting program and DotTalk++ never start, and
there is no `answer.txt`:

```text
TOTAL OF FORMS         945.00
TOTAL OF CARDS       1,215.00
DIFFERENCE             270.00
HOLD THE BATCH: CARDS AND FORMS DO NOT AGREE

JOB STOPPED: the pay program holds the batch
```

**Step 7.** The machine is gone. GitHub keeps the papers for 14 days, because the recipe asks for that.

## How it works

**The recipe has to say everything.** Your computer has a history: programs you installed, folders that an
earlier lesson made. The machine in the cloud has none. If a step is missing, the job stops. That is a
nuisance, and it is a test: a job that works there does not depend on something you forgot.

It caught us twice. The pay run was fine, but the tests of two older lessons failed. First, this
DotTalk++ had no `CODASYL` command: the recipe built a small edition of it, and nobody had written down
that Follow the Ring needs a bigger one. Then the counter of Two Clerks, One Soldier stopped with an
error. The machine had a newer Node.js than ours at home, and a mistake in our program that the old one
forgives. The first was a gap in the recipe, the second a fault in the program. Both had been there all
along.

**Two papers, because there are two questions.** "Is the answer right?" must not depend on the place, so
`answer.txt` names no computer, no date and no folder. "Where does it come from?" is all about the place,
so `machine.txt` has the system, the compiler, the exact version of the project and the time. Mixed on
one sheet, the papers of two computers could never be equal.

**What the hash proves.** Two equal hashes mean two equal files, for all practical purposes. They do not
mean that the answer is right. Both computers ran the same programs, and would make the same mistake.

**A step waits for the one before it.** The posting program starts only when the batch is in balance, and
the books are asked only when everything is posted. Nobody sits beside the machine to stop it, so the
rule has to be in the job.

## Through History

| From the books of the company | In the cloud | What changed on the way |
| --- | --- | --- |
| tables on your disk | tables made new for each job, then thrown away | only what is sent back is kept |
| you start each program | a push starts all of them | nobody watches, so each step checks the last one |
| the same computer every time | another one every time | everything needed is written down |
| the cards in your folder | the cards in a public project | everybody can read them |
| the question "why 1023.00?" | the same question | nothing: the answer is the same, letter by letter |

Next stop: [An Answer With a Receipt](an_answer_with_a_receipt_v0.md), where an AI is asked the question and
has to show its evidence.

## Questions

1. Take NIST's five points one by one. Which were true of the Army's pay center? Which are true of
   GitHub's machine?
2. The cards here hold made-up soldiers. What would have to change before a real pay run may go this way?
   Who would have to agree?
3. `machine.txt` does not say in which country the machine stood. When does that matter?
4. The machine is free for public projects. Who pays, and what might change that?
5. The recipe says `ubuntu-latest`. What can happen to this job next year, when nobody has touched it?

## Where the comparison stops

- This is a job that runs and ends. Many people mean something else by the cloud: a database that is on
  day and night, with users, passwords and a monthly bill. The books here are gone when the job ends.
- The answer comes back in minutes and the Army's took days. Much of those days was mail and people, not
  the computer.
- We build DotTalk++ from its source each time. That is most of the time, and a real service would not.
- The recipe takes a new compiler when Ubuntu has one. It is written down, but not frozen.

## Proof Links

- `proof.lesson.a_machine_you_never_see`: the job at home and on GitHub's machine, and the tests

## Sources

None of these was read in full. Open the source before you quote it.

1. Peter Mell and Timothy Grance, [The NIST Definition of Cloud Computing](https://nvlpubs.nist.gov/nistpubs/Legacy/SP/nistspecialpublication800-145.pdf), SP 800-145, September 2011.
2. GitHub, [GitHub-hosted runners](https://docs.github.com/en/actions/concepts/runners/github-hosted-runners).
3. GitHub, [GitHub-hosted runners reference](https://docs.github.com/en/actions/reference/runners/github-hosted-runners).
4. GitHub, [Using workflow run logs](https://docs.github.com/en/actions/how-tos/monitor-workflows/use-workflow-run-logs).

## Instructor Notes

- Allow about 45 minutes, and more if the class has no GitHub accounts yet (an estimate, not yet timed).
- Let step 5 run while the class does step 6.
- It works on paper: one group writes the recipe for making a sandwich, another follows it to the
  letter in an empty kitchen.

## Next Gate

A student who did not write the lesson sends the job from a copy of their own. Step 5 has been tried from
the project itself, not from a fork.
