# What the large table test found (2026-12-30)

Status: review-needed until committed. Author: Claude
(member.ai.claude.chan_014MvuW4nTRJxA7dx3ivhXNm), for member.derald. Written
2026-12-30 PT, thread "Fix searches past 2 billion rows". Lane AIF-027, thesis T1.

Sibling of `X64BASE_BULK_WRITE_CODEVELOPMENT_GAINS_V1.md`,
`X64BASE_DOGFOOD_COORDINATION_CODEVELOPMENT_GAINS_V1.md`,
`X64BASE_ODBC_CODEVELOPMENT_CLI_GAINS_V1.md` and
`X64BASE_USER_MANUAL_CODEVELOPMENT_ENGINE_GAINS_V1.md`, in the same section
shape (A fixed, B structural, C open), plus the lessons (D).

Derald, on the result: "very important ---- glad we are testing".

## The chain, in order

1. Derald: "we broke 2gb already -- I was wanting to get a much larger test".
2. Two tables were built with the engine's own commands on Grimwood: run 1,
   120,000,000 student rows with an index; run 2, 2,200,000,000 real rows, a
   26.4 GB file. Run 2 is past 2,147,483,647 rows, the largest 32-bit number.
3. The rows were stored right and could be reached by number. Most commands that
   search them were not right: section A.
4. Reading the same commands for the fix found a worse case, further out: A5.

## A. Fixed (PR 1229)

| Id | What was wrong past 2,147,483,647 rows | Found by |
|---|---|---|
| A1 | SEEK, FIND and LOCATE found nothing, not even row 2, and printed an ordinary "not found". CONTINUE failed too | test: run 2, then a sparse table |
| A2 | SQLSEL returned no rows, and `SELECT COUNT(*)` returned 0. The ODBC driver shares this code | test: run 2 |
| A3 | COUNT printed 18446744073709551615 on the sparse table with deleted rows shown (SET DELETED OFF). On run 2 COUNT was right | test: the sparse table |
| A4 | APPEND into an indexed table failed. USE and SKIP named the row "-1" | test: the sparse table |
| A5 | DELETE and RECALL cut each selected row number to 32 bits. Past 4,294,967,296 rows, DELETE FOR could have marked row n - 4,294,967,296 instead of row n | code: reading, not a run at that size |

Fixed in the second pull request (LIST, COPY, SORT, REINDEX):

| Id | What was wrong past 2,147,483,647 rows | Found by |
|---|---|---|
| A6 | COPY TO ... AS wrote a table with no rows and reported "Copied table". The worst of this set: a backup made this way held nothing | code, then the sparse table |
| A7 | REINDEX INX replaced a good index with an empty one | code, then the sparse table |
| A8 | LIST said the table was empty, and its "Cursor:" line named row -1 | code; the line was found by the test |
| A9 | SORT and REINDEX CNX failed, without saying that the size was the reason | code, then the sparse table |

## B. Structural

| Id | What | Where |
|---|---|---|
| B1 | A walk in record order no longer lists every row number before it reads the first row | `src/cli/scan_selector.cpp`, `src/cli/cmd_locate.cpp` |
| B2 | SQLSEL counts the matches past a LIMIT instead of keeping them. The first run of the new test had grown past 4 GB of memory here when it was stopped | `src/cli/sqlsel_statement.cpp` |
| B3 | A test that runs the real CLI past the limit in seconds, on a sparse file that takes almost no disk | `src/tests/test_cli_rows_past_int32.cpp` |

## C. Open

| Id | Finding |
|---|---|
| C1 | Ordered SKIP over an INX, the walks inside SUM/AVG/MIN/MAX, relations, SMARTLIST and the browse screens still use 32-bit row numbers |
| C2 | REPLACE ALL took about 10 ms a row on a 3,000 row x64 table, the same before and after the fix. Not looked into |
| C3 | KEYS, REQUIRED_DEFAULT and FOREIGN_KEYS fail when they run after certain other specs in one session, and pass alone, before and after the fix. Not looked into |

## D. Lessons

**D1. The lane was called proven, and it was, one layer down.** The lane document
said 64-bit addressing was proven end to end past 2^31. `test_recno64_sparse_e2e`
does prove it for `DbArea`. No test ran the commands a person types. The document
even named the leftover in SEEK and called it an "unreachable path". A table
of that size reached it.

**D2. A wrong answer that looks normal is the expensive kind.** Nothing crashed
and nothing warned. "Not found" and "0 rows" are ordinary answers, so only a
table whose contents were known could show they were wrong.

**D3. Each leg found what the others had missed.** The test found A1 to A4.
Reading the code for that fix found A5, which the test could not reach. The
document showed why nobody had looked: it said the work was done.

**D4. Test at the real size once, then keep a cheap stand-in.** Run 2 took real
disk and minutes a query. The sparse test keeps the same boundary under test in
about 15 seconds.

**D5. "Next pull request" is where the silent ones hide.** The first pull request
listed LIST, COPY, SORT and REINDEX as "still 32-bit", which reads like a missing
feature. Two of the four destroyed or lost data without a warning.
