# The timing log: what changed our speeds

    status : draft, owner review needed
    owner  : member.derald
    date   : 2026-12-25
    lane   : AIF-207
    seed   : dottalkpp/data/scripts/metadata/SYSTIMING_SEED_v1.dts
    tool   : tools/registries/timing_log.py

`SYSTIMING` has one row for each change that moved a speed: the time before, the time after, the
machine, and what we did. Slower results stay in it. The owner asked for it on 2026-12-25: "keep
track of the timing changes and what we did to affect them".

## Adding a row

1. Measure **before** the change is merged, on the machine you will use again. Grimwood is the one
   that counts; say so when a number is from Linux only.
2. Add a line to `dottalkpp/data/scripts/metadata/SYSTIMING_IMPORT_v1.csv` in the same pull request.
3. `python tools/registries/timing_log.py lint` checks it. No engine is needed.
4. After the merge and a build, measure again the same way and fill in `AFTER_MS`.

`timing_log.py rebuild` builds the table with the engine, and `check` compares it with the CSV. The
table lands in `dottalkpp/data/metadata/reports/`, which git ignores; the CSV is the copy that is kept.

## SYSTIMING

| Field | Type | Width | Meaning |
| --- | --- | --- | --- |
| TIM_ID | C | 48 | `tim.<ON_DATE>.<name>`. Never reused |
| ON_DATE | D | - | the day it was measured, Pacific time (YYYYMMDD in the CSV) |
| WHAT | C | 80 | what was timed |
| BEFORE_MS | N | 12,2 | milliseconds before the change |
| AFTER_MS | N | 12,2 | milliseconds after it; blank until measured, and NOTE says when |
| MACHINE | C | 12 | `grimwood` (Windows), `cloud-linux`, or `github` (the machines that run the pull request checks) |
| CHANGE | C | 120 | what we did, in one line |
| PR | C | 16 | the pull request, or several |
| NOTE | C | 80 | a caveat |

Ask it like any table:

    SETPATH DBF metadata/reports
    USE SYSTIMING
    SQLSEL SELECT WHAT, BEFORE_MS, AFTER_MS, PR FROM SYSTIMING WHERE MACHINE = 'grimwood' ORDER BY ON_DATE

## The log and the benchmark ledger

`SYSBENCHRUN` and `SYSBENCHITEM` (the benchmark recipe book, `docs/manuals/user/benchmark-recipes.md`)
hold runs: the same recipe, cooked many times, with the program's SHA-256. They live on one machine
and have no place for the change or the pull request. This log holds the changes. Where a recipe
exists, take both numbers from it. `RCP.SQLD.CASCADE.JS` times the SQL server.

To time the server that is running on Grimwood now, in an ordinary PowerShell 7 window:

    cd D:\code\ccode
    node .\tools\recipes\sqld_timing.mjs 127.0.0.1:8766/cascade member.ai.cascadeapp "$env:LOCALAPPDATA\x64base\bbs\tokens\member.ai.cascadeapp.token"

The rows dated before 2026-12-25 were collected from the pull requests and the Windows check logs of
their day. Each kept its own method, so compare a row's two numbers, not one row with another.
