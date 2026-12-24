# The Log Only Knows What It Saw v0

Status: draft
Audience: developer, maintainer, technical writer, ai_partner
Registry ID: lesson.career.the_log_only_knows_what_it_saw
Observed: 2026-12-24

## Career Lesson

```text
a record of what was noticed is not a record of what happened
```

Before you draw a conclusion from a log, ask how often it looked, and what it could not see
between two looks.

## The Case

The pull request queue prints the order in which to merge. It also keeps a history, so that one
question can be answered later: were things merged in the right order?

The history is written when somebody runs the queue with recording on. When a merged pull request
is entered, the queue checks whether an earlier recorded run had seen it open. If one had, the row
says `yes` (it was ready when last seen) or `no` (it was not). If none had, the row says `?`.

Measured on 2026-12-24, for pull requests merged from 2026-12-14 to 2026-12-24:

| Value | Rows | Share |
| --- | --- | --- |
| `yes` | 16 | 2.8% |
| `no` | 13 | 2.3% |
| `?` | 541 | 94.9% |
| all merged | 570 | |

There were 14 recorded runs. On 2026-12-19, 107 pull requests were merged and one run was
recorded. Most pull requests opened and closed between two looks.

## Three Wrong Readings

- **"16 yes against 13 no, so about half were merged out of order."** The 29 judged rows are not a
  fair sample. They are the ones that were open when somebody happened to look, so slow and
  blocked work is likely to be over-represented.
- **"`no` means a mistake."** It means the pull request was not ready when last *seen*. It may have
  been repaired and merged properly an hour later.
- **"541 unknown rows, so the order was ignored."** Nothing was recorded about them. The history
  cannot say whether the queue was looked at without recording, or what was merged when.

## What Was Done Right

The code writes `?`. It would have been easy to leave the field empty, or to count an unseen pull
request as `yes`. Because "not seen" has its own value, this gap could be found by counting.

## The Rule

1. Give "not observed" its own value. Never fold it into yes, no or zero.
2. Print the coverage beside the result: "16 of 29 judged, 541 not seen".
3. If every event matters, record at the event. If you sample, sample often enough for the
   shortest thing you want to see.

4. Sometimes another record kept the dates. Then you can work out the past, as long as you say
   that you worked it out.

## The Second Measurement

The queue took the fourth way, on the same day. GitHub keeps the moment of every merge, every
check and every dependency. So the queue now asks, for each merged pull request: at that moment,
were the pull requests it depends on already in, and were its checks finished and green?

The same 570 merges, judged this way:

| | Rows |
| --- | --- |
| in order | 559 |
| not in order | 11 |
| not judged | 0 |

Of the 11, ten were merged before their checks had finished or with a red check. One was merged
before a pull request it depends on.

Now compare the two records. The first had said `no` for 13 merges. Eleven of those were fine.
The first record was not lying: the pull requests were not ready when it looked. And nine of the 11
real exceptions were in the part it had never seen.

The new answer sits in its own column, `AT_MERGE`, beside the old one, `IN_ORDER`. One is what the
queue saw. The other is a conclusion, and it has a limit of its own: it reads each pull request's
text as it is today, so a dependency line edited after the merge would change the answer.

## Student Use

1. Ask a friend to turn a lamp on and off for one minute, and look only every ten seconds.
2. Write down what you saw, then compare it with your friend's list.
3. Which statements about the lamp can you defend from your notes alone?

## Proof Links

- `proof.queue.pr_history_coverage`: the count above, with checksums of the files it was read from
- `proof.queue.pr_history_judged`: the second measurement, stored in an x64 table and read with SQLSEL
- `tools/git/pr_queue.py`, functions `in_order` and `judge_merge`

## Next Gate

A reader who did not write this lesson follows it, then owner review.
