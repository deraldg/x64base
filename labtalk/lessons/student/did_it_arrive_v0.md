# Did It Arrive? v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.did_it_arrive

## Purpose

You send a quiz score to a school's computer, and no answer comes back. Did the score arrive?
You cannot tell. If you do nothing, it may be lost. If you send it again, it may be counted
twice. Every program that talks over a network has this problem.

The project's answer is an **outbox**: write the message down first, send it later, and cross it
off only when a receipt comes back. In this lesson you send scores to a pretend school that
misbehaves on purpose.

## Concepts

| Word | Meaning | In the outbox |
| --- | --- | --- |
| Outbox | messages that are written down before they are sent | a folder with one file per message |
| Receipt | the other side says "I have it" | the only way into the `sent` folder |
| Retry | try again after a failure that may pass | the message stays `pending` |
| Refusal | a failure that will not pass | the message goes to `failed`, with the reason |
| Idempotent | doing it twice has the same effect as doing it once | the message carries a name, such as `quiz-1` |

## Apps, dataset and commands

- Python 3.11 or newer, and one file of the project: `src/labtalk/lms/pipe.py`
- Dataset: three made-up scores. No school is contacted, and there is no real student.

## Setup

Open a terminal in the top folder of the project, start `python`, and paste this:

```python
import sys
sys.path.insert(0, "src")
import tempfile
from pathlib import Path
from labtalk.lms.pipe import DeliveryFailed, FileOutbox, LmsMessage

def score(name, points):
    return LmsMessage("score", {"student": "ana"}, {"points": points}, correlation_id=name)

class School:
    def __init__(self, *plan):
        self.plan, self.book = list(plan), []
    def send(self, message):
        what = self.plan.pop(0)
        if what == "down": raise DeliveryFailed("network down")
        if what == "refuse": raise DeliveryFailed("no such student", retryable=False)
        self.book.append((message.correlation_id, message.payload["points"]))
        if what == "answer lost": raise DeliveryFailed("no answer")
        return {"accepted": True}

def new_box():
    return FileOutbox(Path(tempfile.mkdtemp()))

def deliver(box, school):
    return [row["outcome"] for row in box.deliver(school)], box.counts()

```

`School("down", "ok")` is a school whose network fails on the first try and works on the second.
`school.book` is what the school has written down.

## Student Path

**1. The network is down, then up.**

```python
box, school = new_box(), School("down", "ok")
path, new = box.enqueue_once(score("quiz-1", 9))
deliver(box, school)
deliver(box, school)
school.book
```

**2. You press the button twice.** Put the same score in the same outbox again.

```python
path, new = box.enqueue_once(score("quiz-1", 9))
new, box.counts()
```

**3. The school says no.**

```python
box, school = new_box(), School("refuse")
path, new = box.enqueue_once(score("quiz-2", 7))
deliver(box, school)
```

**4. The answer gets lost.** The school writes the score down, but its answer never reaches you.
Predict what is in `school.book` after two deliveries. Then run it.

```python
box, school = new_box(), School("answer lost", "ok")
path, new = box.enqueue_once(score("quiz-3", 8))
deliver(box, school)
deliver(box, school)
school.book
```

**5. Let the name do the work.** Keep one score for each name.

```python
dict(school.book)
```

## Expected Observations

- **Step 1.** First `retry`, with 1 message still pending. Then `sent`. The school has the score
  once.
- **Step 2.** `new` is `False`, and nothing is pending. The outbox knows the name `quiz-1`.
- **Step 3.** `failed`, at once. Asking again would not help.
- **Step 4.** `[('quiz-3', 8), ('quiz-3', 8)]`. The school has the score **twice**, although
  every part worked as designed.
- **Step 5.** `{'quiz-3': 8}`. Once.

## What step 4 shows

"The message was lost" and "the answer was lost" look the same to the sender. A careful sender
therefore sends again, and a message can arrive more than once. This is called *at least once*
delivery. The sender cannot repair it alone. The receiver has to recognize the name and ignore
the repeat.

## Questions

1. Why is the message written to disk before it is sent, and not after?
2. The outbox sends again after "network down" but not after "no such student". Put these in the
   right group: a wrong password, a busy server, a time-out.
3. "Set the score to 8" and "add 8 points" both arrive twice. Which one does harm?
4. A shop asks you not to press "Pay" twice. What could the shop do so that it would not matter?

## Safety

- The outbox lives in a temporary folder. In this project live delivery to a school system is
  off until the owner turns it on. Never test with real student data.

## Proof Links

- `proof.queue.outbox_delivery`: the project's own tests of the outbox, and the output above
- `src/labtalk/lms/pipe.py`, class `FileOutbox`

## Instructor Notes

- Allow about 25 minutes (an estimate, not yet timed with a class).
- Pairs well with *Long Messages, Like TCP*: there a lost part is noticed by the reader, here a
  lost answer troubles the sender.

## Next Gate

A student who did not write the lesson follows it on Windows. The steps were run on Linux with
Python 3.13 on 2026-12-24.
