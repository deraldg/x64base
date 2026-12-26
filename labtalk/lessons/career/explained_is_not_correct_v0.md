# Explained Is Not Correct v0

Status: draft
Audience: developer, maintainer, technical writer, ai_partner
Registry ID: lesson.career.explained_is_not_correct
Observed: 2026-08-17 (the case), 2026-12-26 (the exercise)

## Career Lesson

```text
an explanation tells you why something could be true, not that it is
```

A good explanation feels like evidence. It is not. Before you write "X, therefore Y", measure Y.

## The Fundamental, and the Modern Problem

The fundamental is old: keep the **reading** (what the instrument showed) apart from the
**hypothesis** (why you think it showed that), and test the hypothesis by itself.

The modern problem is an assistant that explains everything fluently, right or wrong. An explanation
used to cost effort, so having one was a weak sign that somebody had looked. Now it costs nothing.

## The Case

In one session on 2026-08-17 an AI agent working on this project drew four wrong conclusions. Each
time the measurement was right.

| The reading, which was true | The explanation, which was false | What a second look showed |
| --- | --- | --- |
| Our web address showed a stranger's site with a bad certificate | Our registration ran out and somebody took the name | The registry still listed it as ours, paid until June 2027 |
| A menu item was not on the page | Two settings disagree, so the item is held back | The menu was closed; it adds its items when it opens |
| `dark` came before `light` in the file | The page sets dark first | The first `dark` was in a script that only asks a question |
| `git status` printed nothing for a folder | The folder is clean | Untracked files were hidden: 20 in one case, 21 in the other |

The second one went furthest. A new source file was written, with a confident comment, to repair a
fault that did not exist. The owner ended it with one remark: the item "does live in more", the menu
that had been closed.

## What Hid It

- **The evidence was true.** Reading it again changed nothing, because nothing was wrong with it.
- **The explanation fitted.** It covered every fact in hand. So did the right one.
- **It was written down as a finding.** Once a comment says "because", the next reader does not ask.

A second way of measuring caught three of them. A person who knew the menu caught the fourth.

## Try It

You need Python 3 and git. The program makes a small folder in your computer's temporary space, asks
git about it, and deletes it. It changes nothing else. From the top folder of the project:

    python labtalk/labs/explained_is_not_correct/three_claims.py

It prints three claims. Each has a real reading and an explanation. Before you go on, write down for
each one how sure you are that the explanation is right, from 0 to 100. Then run:

    python labtalk/labs/explained_is_not_correct/three_claims.py --check

Do not read on until you have your three numbers.

### What you should see

Run on Linux, 2026-12-26:

```text
Claim 1
  Measured: git status --porcelain
    (nothing)
  Explained: Git lists every change, and it lists none. So nobody has added a file here.
  Second measurement: git status --porcelain -uall
    ?? report.txt
  The explanation did NOT hold.

Claim 2
  Measured: git grep -n "color-scheme: " -- page.html
    page.html:2:if (matchMedia('(prefers-color-scheme: dark)').matches) { note('dark') }
    page.html:5::root { color-scheme: light }
    page.html:6:.night { color-scheme: dark }
  Explained: Dark is on line 2 and light is on line 5. Styles apply in order, so the page sets dark first.
  Second measurement: read only the lines between <style> and </style>
    5::root { color-scheme: light }
    6:.night { color-scheme: dark }
  The explanation did NOT hold.

Claim 3
  Measured: git ls-files run.log
    (nothing)
  Explained: Git does not know run.log. An ignore rule in .gitignore keeps log files out.
  Second measurement: git check-ignore -v run.log
    .gitignore:1:*.log	run.log
  The explanation held.
```

Claim 1 fails because this folder has a setting that hides new files. Claim 3 holds. That matters as
much: the lesson is not "explanations are wrong". It is that claims 1 and 3 start from the same
reading, nothing printed, and only the second measurement tells them apart.

### Questions

1. How sure were you of the ones that failed? Of the one that held?
2. For claim 1, what else could make git print nothing? Name one more cause and how you would test it.
3. Find a "because" in something you wrote this week. What did you measure: the cause, or only the effect?
4. Ask an AI assistant to explain the reading in claim 1, and give it nothing else. Does it say what it
   would need to check?

## The Rule

1. Write the reading as a reading: "git printed nothing", not "the folder is clean".
2. Mark the explanation as a guess until something else confirms it.
3. Ask what you would see if the explanation were false, then go and look for that.
4. Measure a second way. The same command run twice is one measurement.

## Where the Rule Stops

- Checking has a cost. If being wrong is cheap and easy to undo, act on the guess and say it is one.
- A second measurement can share the first one's blind spot. `git status` run in two terminals agrees
  with itself.
- Explanations are useful. In a study of 17 people, those given fuller explanations of a music
  recommender understood it better (Kulesza and others, 2013). Use one to decide what to check next.

## What Others Found

Bansal and others (2021) gave about 1,600 people an AI helper for three tasks. Explanations did not
make the pairs more accurate than a plain confidence number. They did raise the chance that people
accepted the AI's advice, whether it was right or wrong. The people were paid online workers, not
experts, so do not stretch it further than that.

Claude read these two papers through a machine summary, not in full. Open them before quoting them.
They are `src.bansal2021` and `src.kulesza2013` in `docs/datadict/PRIOR_ART_TABLES_V1.md`.

## Proof Links

- `proof.lesson.explained_is_not_correct`: the exercise, run and tested. Its tests change the folder
  and see each verdict flip
- `proof.evidence.inference_dressed_as_measurement`: the record of the four cases. It is a record
  written at the time, not a run you can repeat

Neither shows that anyone learned from this lesson. No learner has tried it.

## Credit

Idea, text and exercise: Claude (Anthropic, member.ai.claude). Derald accepted the idea on
2026-12-26, as "an ai suggested lesson". The four mistakes were an AI's too.

## Next Gate

A reader who did not write it follows the lesson on Windows (run on Linux only, 2026-12-26), then
owner review.
