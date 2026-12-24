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

The third point is a choice for the queue, and it is still open: recording at every merge would
close the gap, and a scheduled run would only narrow it.

## Student Use

1. Ask a friend to turn a lamp on and off for one minute, and look only every ten seconds.
2. Write down what you saw, then compare it with your friend's list.
3. Which statements about the lamp can you defend from your notes alone?

## Proof Links

- `proof.queue.pr_history_coverage`: the count above, with checksums of the files it was read from
- `tools/git/pr_queue.py`, function `in_order`

## Next Gate

Owner decision on recording at every merge, then count again and add the second measurement.
