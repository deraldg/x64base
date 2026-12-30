# Where should the counter live?

Status: draft, review-needed. Measured on Grimwood (Windows 11) on 2026-12-30. AUTOINC plan, step A3, AIF-156.

A dBASE or FoxPro 2.6 table should number its rows by itself. Somewhere the next number has to be written down. We
built two ways that both work, and then compared them.

- **Table:** the number is a row of a small table, SYSKEYSEQ, in the database's `schemas` folder (PR 1211 as first
  opened).
- **Header:** the number sits in seven spare bytes, 24 to 30, of the field's own entry in the file's header: a mark, a
  step, the next number and a check byte.

## How it came to two ways

The plan said a classic file "has no room" for a counter. Nobody had looked. Claude built the table version on that
sentence. Derald asked: "what happened to the extra byte in the header for the most recent primary key --- couldn't you
have used that?" The bytes were empty in all 89 classic tables of the data folder. Then Derald asked for the comparison:
"we can go two ways, which is better, faster, safer, can we compare them?"

## Faster

Median seconds of 10 rounds. Each program is also timed on a table without a counter, so the cost of the counter
itself can be seen.

| Work | No counter | Table | No counter | Header |
| --- | --- | --- | --- | --- |
| 100 rows, one APPEND each | 1.30 | 2.70 | 1.08 | 1.57 |
| 100 rows, one SQL INSERT each | 2.13 | 3.17 | 2.00 | 2.23 |
| 2,000 rows, one APPEND 2000 | 0.017 | 0.051 | 0.015 | 0.031 |
| 500 rows, one COMMIT | 0.054 | 0.068 | 0.049 | 0.049 |

One APPEND at a time costs about 14 ms more a row with the table and about 5 ms more with the header: 2.1 times and
1.45 times the plain cost. The header is cheaper, not free.

## Safer

Each cell is the ID column afterwards; `-` is a row without a number. Every test but one ran twice with the same
outcome, except for the row counts of the two that depend on timing (the second run is shown). The one with rows 5 and
2 was added for the second run and ran once.

| What happens to the table | Table | Header |
| --- | --- | --- |
| Row 4 is packed away, then a new row | 1 2 3 5 | 1 2 3 5 |
| ZAP, then a new row | 6 | 6 |
| 3 is packed away, FIELDMGR adds a field, then a new row | 1 2 4 | 1 2 4 |
| Only the .dbf is copied elsewhere, then a new row | 1 2 3 **-** | 1 2 3 4 |
| The file is renamed outside DotTalk++, then a new row | 1 2 3 **-** | 1 2 3 4 |
| A backup with 3 rows is put back after 6 were used | 1 2 3 7 | 1 2 3 **4** |
| Two programs add 300 rows each at once | 293 rows got in, none repeated | 409 rows got in, none repeated |
| FoxPro's driver adds row 9, then a new row | 1 2 3 9 10 | 1 2 3 9 10 |
| FoxPro's driver adds 5 and then 2, then three new rows | 1 2 3 5 2 4 **5** 6 | 1 2 3 5 2 4 **5** 6 |
| FoxPro's driver adds a field, then a new row | no number | no number |
| An older DotTalk++ adds a row | no number | no number |
| The counter is lost, then a new row | no number | no number |
| The field is declared again | goes on above the highest | goes on above the highest |
| One byte of the counter is damaged (10 becomes 8) | hands out **8** again | sees the damage, no number |
| The program is killed while adding rows, 12 times | none repeated, 8 rows without a number | none repeated, 3 rows without a number |

In the test with two programs, the rows that did not get in were refused with "table locked"; none was lost silently.

## What we learned

1. Where a fact lives decides what it survives. A number in the file goes where the file goes. A number beside it knows
   what the file has forgotten: only the table version noticed that a backup had been put back.
2. The check byte was cheap and made the header version notice damage. The table version could have one too.
3. Both ways share the same weak spot: when another program adds numbers out of order, one can be used twice. The
   comparison found that; neither version's own tests had.
4. "It has no room" was a claim about a file, and a file can be looked at.

## What was decided

Derald, 2026-12-30: "we go with the header all around unless you run into something, the lesson is still valid - it was a
choice with consequences". Grok had reviewed the comparison and also chose the header. Two weak spots were fixed with
it, so the header column above shows the program of that morning and not the one that was kept:

- Numbers that another program adds out of order are now seen: 1 2 3 5 2 is followed by 6, 7 and 8. Each row is read
  once after the table is opened. On a million rows of 51 bytes that took 0.11 s, once.
- A row is refused when its counter cannot be written.

Forcing the counter to the disk for every row was measured (0.5 ms, at worst 23 ms) and left out: APPEND does not force
the row itself to the disk either. COMMIT does, and the counter is in the same file, so it goes along. The table version stays in Git as commit e1a4a7f991, for reading.

## Not tested

FoxPro 2.6 and dBASE themselves, only Microsoft's Visual FoxPro driver. A network share. A power cut.

## The records

`run1/` and `run2/` hold every timing (`speed.csv`), every outcome (`safety.csv`) and what the programs said
(`transcript.txt`). The table program also had the end of numbering by the name SID in it (step A4), which these tables
do not use. SHA-256: table c2e8882915247d64, header d69046d7a55c816c, older DotTalk++ 13c2cf28e8caea0c (first 16 digits).

    python compare.py <table program> <header program> <older program> <folder for the records>
