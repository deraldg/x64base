# Whose Turn Is It? v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.whose_turn_is_it

## Purpose

When two programs change the same thing at the same moment, one can spoil the work of the other.
So they take turns. This lesson looks at two ways to do that, both used in this project: a
**lock**, and a **lease**. You try the lock yourself, find its weak spot, and then read how a
lease repairs it.

## Concepts

| Word | Meaning | In this project |
| --- | --- | --- |
| Mutual exclusion | only one at a time | one session lands code while the others wait |
| Lock | "in use" until the holder gives it back | a small file beside the queue's history |
| Lease | a lock with a due date | the conch, kept by the BBS server |
| Fair queue | those who wait are served in order | the ticket numbers of the conch |

A library book is a lease. You check it out, you can renew it, others can reserve it, and it has
a due date even if you forget about it.

## Apps, dataset and commands

- Python 3 and one file of the project: `tools/git/queue_core.py`
- A saved record of the project's conch test (part 2). You do not need the BBS.

## Setup

Open a terminal in the top folder of the project, start `python`, and paste this:

```python
import sys
sys.path.insert(0, "tools/git")
import tempfile
from pathlib import Path
from queue_core import FileLock

turn = Path(tempfile.mkdtemp()) / "turn.lock"

def try_it(name):
    try:
        with FileLock(turn, wait=1):
            print(name, "has the turn")
    except TimeoutError:
        print(name, "gave up waiting")

```

## Student Path, part 1: a lock

**1. Nobody has it.**

```python
try_it("Ben")
```

**2. Ana has it.** While Ana holds the lock, Ben tries. Then Ana is done, and Ben tries again.

```python
with FileLock(turn):
    try_it("Ben")

try_it("Ben")
```

**3. Ana's computer dies.** A program that is cut off cannot clean up, so its lock file stays.
Predict what Ben sees, now and tomorrow. Then make the leftover file and try.

```python
turn.write_text("Ana was here")
try_it("Ben")
turn.exists()
```

**4. A person decides.** Remove the file, and try once more.

```python
turn.unlink()
try_it("Ben")
```

## Student Path, part 2: a lease

Open `labtalk/proofs/runs/20261224_queue_conch_lease_cloud.txt`. It is the output of the
project's own test of the conch. The test uses a pretend clock, so it does not have to wait.

**5.** Find the first `GRANTED` line. For how many seconds is the lease good, and how often
should the holder renew it?

**6.** Find the `K1` line with `QUEUED`. What does the second member get in place of the turn?

**7.** In `K5` the holder has stopped renewing. What does the status line say about the conch?

**8.** Follow the lease numbers from `K1` to `K8`. Do they ever go down?

## Expected Observations

- **Step 1.** `Ben has the turn`.
- **Step 2.** `Ben gave up waiting`, then `Ben has the turn`.
- **Step 3.** Python first shows `12`, the length of the text you wrote. Then `Ben gave up
  waiting`, and the file is still there (`True`). Tomorrow is the same:
  nothing in this lock knows that Ana is gone.
- **Step 4.** `Ben has the turn`.
- **Step 5.** `expires_in=900` and `renew_every=300`: 15 minutes, renewed every 5.
- **Step 6.** A ticket and a place in line: `ticket=1 position=1`.
- **Step 7.** `FREE`. Nobody had to clean up. Time did it.
- **Step 8.** They only rise: 1, 2, 3, 4. A new holder never gets an old number.

## Questions

1. Why must "is it free?" and "it is mine now" happen in one single step?
2. In step 4 a person removed the file. What must that person be sure of first?
3. A lease can end while its holder is only slow, not gone. What could then go wrong, and how
   could the rising lease numbers help to notice it?
4. What is the drawback of a very short lease? And of a very long one?

## Where the comparison stops

- The conch is a promise between those who take part. Git does not ask for it, so somebody who
  ignores it is not stopped. Git has its own lock for the instant of one write.
- The lock in part 1 is meant for work that takes seconds. For that it is simple and good enough.

## Safety

- Part 1 uses a new temporary folder. Never delete a real lock file, such as `.git/index.lock`,
  because a lesson showed you how. First find out who made it.

## Proof Links

- `proof.queue.conch_lease`: the conch test, 53 of 53 checks
- `docs/maintenance/X64BASE_CONCH_LEASE_LOCK_SCOPING_V1.md`: the design, with its sources
- `tools/git/queue_core.py`, class `FileLock`

## Instructor Notes

- Allow about 25 minutes (an estimate, not yet timed with a class).
- "The conch" comes from William Golding, *Lord of the Flies* (1954). The idea of a lease is from
  C. Gray and D. Cheriton, "Leases" (SOSP 1989).

## Next Gate

A student who did not write the lesson follows it on Windows. The steps were run on Linux with
Python 3.13 on 2026-12-24.
