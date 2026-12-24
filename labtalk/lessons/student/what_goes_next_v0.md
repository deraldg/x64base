# What Goes Next? v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.what_goes_next

## Purpose

Several people, and several AI programs, finish work for this project at the same time. Each
piece arrives as a pull request, and they must be added one at a time. Some only make sense
after another one is in. Who goes first?

The answer is older than the problem. It is the same idea that tells you to put on socks before
shoes, or to take the first course before the second. In this lesson you run the project's own
ordering code on six small jobs.

## Concepts

| Word | Meaning | In the house queue |
| --- | --- | --- |
| Queue | a line: first in, first out | the oldest pull request goes first |
| Dependency | something that must be done before | the line `Depends-on: #12` in a pull request |
| Dependency order (topological sort) | an order where nothing comes before what it needs | the order the queue prints |
| Cycle | jobs that wait for each other in a ring | reported, and never given a place |

## Apps, dataset and commands

- Python 3 and one file of the project: `tools/git/queue_core.py`
- Dataset: six made-up jobs, typed in below. Nothing is read from GitHub.

## Setup

Open a terminal in the top folder of the project, start `python`, and paste this:

```python
import sys
sys.path.insert(0, "tools/git")
from queue_core import topo_order

arrived = {"A": 3, "B": 1, "C": 2, "D": 4, "X": 5, "Y": 6}   # 1 came first
needs = {"B": ["A"], "X": ["Y"], "Y": ["X"]}                 # B needs A

def order():
    return topo_order(arrived, lambda job: needs.get(job, []), lambda job: (arrived[job],))

```

## Student Path

**1. Predict first.** On paper, write the order you expect: first using only arrival, then
obeying `needs`. What should happen to X and Y? Keep the paper.

**2. By arrival only.**

```python
sorted(arrived, key=arrived.get)
```

**3. Obeying what each job needs.**

```python
order()
```

**4. Make a chain.** Now C also needs B. Predict, then run.

```python
needs["C"] = ["B"]
order()
```

**5. Break the ring.** Y no longer needs X. Predict, then run.

```python
needs["Y"] = []
order()
```

## Expected Observations

- **Step 2.** `['B', 'C', 'A', 'D', 'X', 'Y']`. B is first, although it needs A.
- **Step 3.** `(['C', 'A', 'B', 'D'], ['X', 'Y'])`. The first list is the order. The second list
  holds the jobs that could not be placed. B moved back only as far as it had to.
- **Step 4.** `(['A', 'B', 'C', 'D'], ['X', 'Y'])`.
- **Step 5.** `(['A', 'B', 'C', 'D', 'Y', 'X'], [])`. Y goes before X, although X arrived first.

## How it works

Look for every job whose needs are already met. Take the oldest of them. Repeat. If jobs remain
and none is free, those jobs contain a ring or wait behind one, and no order can help.

## Questions

1. In step 3, why did C go before A, when A is needed and C is not?
2. X and Y cannot be placed. Why is it better to report them than to guess an order?
3. A job can sit in the second list without being part of a ring. Invent one and test it.
4. A spreadsheet recalculates its cells in an order like this. What is a "circular reference"?
5. Where else do you meet dependency order? Think of courses, recipes and building a house.

## Where the comparison stops

- The real queue also looks at whether a pull request is a draft, has a conflict or fails its
  checks. The code you ran decides only the order.
- The queue gives advice. It merges nothing, and the owner can choose another order.

## Proof Links

- `proof.queue.dependency_order`: the project's own tests of this code, and the output above
- `tools/git/queue_core.py`, function `topo_order`

## Instructor Notes

- Allow about 20 minutes (an estimate, not yet timed with a class).
- Collect the predictions before anyone runs step 3. Expect some students to put X and Y
  somewhere in the order, or to move B to the very end.
- The method is usually credited to A. B. Kahn, "Topological sorting of large networks",
  Communications of the ACM 5(11), 1962.

## Next Gate

A student who did not write the lesson follows it on Windows. The steps were run on Linux with
Python 3.13 on 2026-12-24.
