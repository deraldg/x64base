# CS101 Topic Map v0

Status: draft, review needed
Lane: AIF-225
Date: 2027-01-01

## What this is

`cs101.txt` was an index of 51 topics written by an AI, which the file does not name. It had page
numbers but no book behind them. This map keeps the topics, drops the page numbers, and says where
each topic stands here. It is a checklist, not a textbook. The file itself is not in this tree.

Read the examples in order: EX_VALUES, EX_DECISIONS, EX_LOOPS, EX_BITS, EX_FUNCTIONS,
EX_SORTING, EX_STACKS, EX_CASE. At the prompt: `HELP /ED EX_VALUES`.

| State | Topics | Meaning |
| --- | --- | --- |
| Shown | 19 | An example in `HELP /ED` runs, and a test compares its output with the page |
| Linked | 11 | A lesson or manual chapter touches it. Not written as a CS101 page |
| Not yet | 4 | DotScript cannot show it properly today |
| General | 17 | Not ours to teach. Use a textbook |

For the general topics, one free choice is OpenStax, *Introduction to Computer Science*:
https://openstax.org/books/introduction-computer-science/pages/preface . Its license is
CC BY-NC-SA 4.0, so link to it and do not copy from it. Only its preface was read for this map.
The preface names algorithms, hardware, programming languages and software engineering. It does
not name operating systems or objects, so check those before you send a class there.

## The topics

| Topic | State | Where |
| --- | --- | --- |
| Abstraction | Linked | [DEV-04 Architecture Overview](../docs/manuals/developer/dev/dev-04-architecture-overview.md) |
| Algorithms | Shown | `HELP /ED EX_SORTING` |
| Arrays | Shown | `HELP /ED EX_SORTING` |
| ASCII | Shown | `HELP /ED EX_BITS` |
| Binary numbers | Shown | `HELP /ED EX_BITS` |
| Boolean logic | Shown | `HELP /ED EX_BITS` |
| Bug reports | Linked | [The Worst Failure Is the One That Returns a Number](lessons/career/a_wrong_answer_that_looks_right_v0.md) |
| Bytecode | General | a textbook |
| Classes | General | a textbook |
| Compilation | Linked | [DEV-21 Build System](../docs/manuals/developer/dev/dev-21-build-system.md) |
| Conditionals | Shown | `HELP /ED EX_DECISIONS`, `HELP /ED EX_CASE` |
| Control flow | Shown | `HELP /ED EX_DECISIONS`, `HELP /ED EX_LOOPS` |
| CPU basics | General | a textbook |
| Data structures | Shown | `HELP /ED EX_SORTING`, `HELP /ED EX_STACKS` |
| Debugging | Linked | [Explained Is Not Correct](lessons/career/explained_is_not_correct_v0.md) |
| Digital logic | Shown | `HELP /ED EX_BITS` (the logic, not the circuits) |
| Encapsulation | General | a textbook |
| Exceptions | Not yet | No TRY/CATCH in DotScript. Deferred by owner ruling D5, AIF-219 |
| Expressions | Shown | `HELP /ED EX_VALUES` |
| Files & I/O | Linked | [Records, Fields, and Tables](lessons/student/records_fields_tables_v0.md) |
| Functions | Shown | `HELP /ED EX_FUNCTIONS` |
| Garbage collection | General | a textbook |
| Graphs (intro) | Linked | [What Goes Next?](lessons/student/what_goes_next_v0.md) (dependency order) |
| Hardware overview | General | a textbook |
| Heap vs stack | General | a textbook |
| IDE usage | General | a textbook |
| Iteration | Shown | `HELP /ED EX_LOOPS` |
| Lists | Not yet | An array has a fixed size. A table can grow: `HELP /ED EX_STACKS` |
| Loops | Shown | `HELP /ED EX_LOOPS` |
| Memory | General | a textbook |
| Methods | General | a textbook |
| Modularity | Linked | [DEV-03 Source Tree Map](../docs/manuals/developer/dev/dev-03-source-tree-map.md) |
| Objects | General | a textbook |
| Operating systems (intro) | General | a textbook |
| Pointers (conceptual) | General | a textbook |
| Programming paradigms | General | a textbook |
| Python/Java/C syntax overview | General | a textbook |
| Recursion | Shown | `HELP /ED EX_FUNCTIONS` |
| Runtime errors | Linked | [DEV-27 Error Codes and Diagnostics](../docs/manuals/developer/dev/dev-27-error-codes-and-diagnostics.md) |
| Software engineering basics | Linked | [Proof-First Development Lessons](lessons/career/proof_first_development_v0.md) |
| Sorting algorithms | Shown | `HELP /ED EX_SORTING`; then [Sorted Array vs B+Tree](lessons/student/sorted_array_vs_btree_v0.md) |
| Strings | Shown | `HELP /ED EX_VALUES` |
| Testing | Linked | [DEV-16 Smoke Tests and Canaries](../docs/manuals/developer/dev/dev-16-smoke-tests-and-canaries.md) |
| Time complexity | Shown | `HELP /ED EX_SORTING` |
| Types | Shown | `HELP /ED EX_VALUES` |
| Unicode | General | a textbook |
| User input | Not yet | No INPUT or ACCEPT in DotScript |
| Variables | Shown | `HELP /ED EX_VALUES` |
| Version control (intro) | Linked | [A Machine You Never See](lessons/student/a_machine_you_never_see_v0.md) (sends a job from a fork) |
| While loops | Not yet | WHILE walks records and cannot count. `HELP /ED EX_LOOPS` shows why |
| Writing pseudocode | General | a textbook |

## What the examples found (Linux build, 2027-01-01)

- `WHILE` and `UNTIL` move one record each turn. With no table open they run once. The loops page
  in `HELP /ED` taught `WHILE counter < 10`; it is corrected.
- `"1" + "1"` gives 2. Text that looks like a number is added as a number.
- `LEN` of an array counts the letters of its printed form, not its items.
- `IF NOT $x` is refused. `IF .NOT. $x` and `IF NOT ($x)` work.

The last three are described, not changed. Whether to change them is the owner's call.

## CASE

Scripts have no CASE statement, but the SQL query command does. `EX_CASE` (AIF-226) grades the same
scores as `EX_DECISIONS`, and the test compares it with SQLite.

## Proof and next gate

- Test: `src/tests/test_cs101_examples_cli.py` (ctest `dottalkpp_cs101_examples_test`)
- Proof records: `proof.lab.cs101_examples`, `proof.lab.cs101_case`
- Not claimed: that anyone has learned from them. No student has tried them.
- Next gate: a student who did not write them works through all eight on Windows.

Credit: the topic list came from an AI-written index (the file does not say which AI). Claude wrote
the examples, the test and this map.
