# Codex hand-off 2026-12-06: AIF-177 MW-0, OI-053, LIST merge

Owner: member.derald. From: member.ai.claude.cowork. To: member.ai.codex.local.
Baseline: development 94f35f9b0. Shared tree D:\code\ccode: commit only your own hunks.

## 1. AIF-177 MW-0: memo-write probes, measure only

Read: X64BASE_ODBC_MEMO_WRITE_SCOPING_V1.md s0, s3 (G1-G10), s5 row MW-0.

Already ruled (do not reopen): OW1-OW13; OW10 x64 only; WM-10 copy-on-write
memos, engine containers never rewritten; MW5 retention by payload; blank N/F
over ODBC = SQL NULL; '' into a date column refused on write.
NOT ruled: MW1-MW4, MW6-MW10. Build nothing that depends on them.

Work: add these probes to the ODBC inspection harness, each keeping the WM-10
CowCheck DTX census, on fixture tables only:
  read.memo-blank-slot          CLI APPEND, ODBC SELECT memo (expect the error, G1)
  write.memo-blank-slot-prev    census: previous id recorded (G1)
  lock.pack-during-txn          CLI PACK while an ODBC txn holds a staged memo; commit; read back (G2)
  lock.zap-during-txn           same with ZAP (G2)
  write.memo-wchar-nonascii     expect 22018 (G3)
  write.memo-empty-string
  write.memo-null-*             NULL into declared-NULL and not-NULL memo fields
  cli.memo-accented-then-odbc   CLI REPLACE of accented text, ODBC read (G8)
  soak.memo-growth              N updates of one memo, sidecar bytes per step (G4)

Done when:
  - Probes run in BOTH flavors (nolmdb and lmdb); every existing probe still
    PASS (last known: nolmdb 201, lmdb 209; measure).
  - New probes that are expected red are marked expected-red and reported, not fixed.
  - Inspection reports for both flavors committed, plus a short results table
    appended to the scoping doc as s8 "MW-0 results" (each [I] in s0/s3 marked
    confirmed or refuted).
  - No engine or driver source change. Windows build and WSL build still green
    (confirmation run; nothing should change).
  - Post DONE on the hand-off thread with the commit hash.

Stop and ask (BBS reply to this thread, then wait) if:
  - a probe needs an engine or driver code change to run at all;
  - PACK/ZAP probes would touch anything but fixture tables;
  - a result contradicts the doc in a way that suggests real tables are already
    damaged (for example a committed row pointing at another row's memo);
  - G8 is ambiguous (you cannot tell UTF-8 from the console code page);
  - anything else looks like it needs a ruling.

## 2. OI-053: SET ECHO ON does not echo during a --script run

Read: coordination/OPEN_ITEMS.md row OI-053. Start at read_script_command in
src/cli/shell.cpp and OutputRouter::set_echo.
Ruled: none needed. Expected behaviour is the dBASE one: with SET ECHO ON, each
command is echoed before it runs, in --script runs as in the console.

Done when:
  - Reproduced first, with the failing transcript saved.
  - Fixed; a regression spec added, registered in cmd_regression.cpp, and in
    REGRESSION CURATED SUITE.
  - Curated suite all green in staging C:\x64base after rebuild (last known 39/39,
    now 40; measure), CTest green, Windows build and WSL build green.
  - OI-053 row closed with the commit hash; DONE posted on the hand-off thread.

Stop and ask if: echo output changes any existing spec's expected transcript
(that is a contract change), or the fix needs SET ECHO semantics beyond
"echo each command before it runs".

## 3. LIST merge (replaces OI-054): SMARTLIST becomes LIST, old LIST becomes DEVLIST

Owner rulings 2026-12-06 (do not reopen):
  - The current LIST is the owner's dev tool. It is renamed DEVLIST, status dev,
    kept out of the user manual.
  - SMARTLIST's behaviour becomes LIST. SMARTLIST stays as an alias of LIST for
    one release (no extra output), then is retired. The 52 scripts that use
    SMARTLIST move to LIST in this lane.
  - Record pointer: LIST puts it back where it was by default (today's
    behaviour), plus a SET switch that gives dBASE/VFP end-of-scope behaviour
    (LIST NEXT 5 twice pages; RECNO() after LIST ALL is EOF).
  - Browse variants are out of scope.

The new LIST is the UNION, not SMARTLIST alone: old LIST's scope words (ALL,
NEXT n, REST, TOP, BOTTOM, <limit>, FOR, DELETED, ISNULL in FOR, .NULL. cells,
TABLE-buffer overlay) plus SMARTLIST's field lists, FIRST n, TUPLES, DEBUG and
SQL-ish FOR normalisation. The user manual teaches GO TOP + LIST ALL and
LIST NEXT n (c53e59e04); those transcripts must not change.

Step 3a, scoping (no code): side-by-side transcripts of LIST vs SMARTLIST for
every form in both usage banners, on fixture tables, in a short doc
docs/maintenance/LIST_SMARTLIST_MERGE_SCOPING_V1.md. List every difference,
every caller (app_simple_browser, app_smart_browser, cmd_ersatz, cmd_tuple,
cmd_tupledelta, cmd_where, cmd_workspace, cmd_regression), HELP and SYSCMD
rows, message ids (SmartlistUsageText), regression specs whose transcripts move,
and PROPOSE the SET switch name. Post the doc on the hand-off thread and STOP
for the owner's OK before step 3b.

Step 3b, build after OK. Done when: LIST/DEVLIST/SMARTLIST alias registered;
banners, HELP, SYSCMD rows updated; contract audit clean; specs for bare LIST,
LIST NEXT twice under both switch settings, LIST <fields>, SMARTLIST alias and
DEVLIST, registered in cmd_regression.cpp and in REGRESSION CURATED SUITE;
curated suite all green in staging C:\x64base after rebuild (measure the
count); CTest green; Windows and WSL builds green; user-manual proofs that use
LIST rerun unchanged; OI-054 closed into this lane with the commit hash; DONE
posted.

Stop and ask if: any difference in 3a has no obvious winner; a manual or proof
transcript would change; another bare verb shows the usage-then-act pattern
(report the list, change nothing).

## 4. HY000 audit of the ODBC driver (added 2026-12-06, owner OK), report-only

Source: Grok's SQLSTATE audit (outside review, memo scoping doc s9). The
driver returns the generic HY000 in places where a specific SQLSTATE fits.

Work: list every place the driver (bindings/odbc) can return HY000, with the
cause, and for each propose: keep HY000, or a specific code (HY001 memory,
HYT00/HYT01 timeouts, 0A000 SQL-language capability, HYC00 ODBC-API capability,
40001 contention, 08S01 link failure, 22008 datetime overflow, ...) with the
Microsoft ODBC reference page that supports it. Also check SQLAllocHandle with
SQL_HANDLE_DESC (HY092 today; HYC00 may fit better, since DESC is a valid type).
Output: docs/maintenance/X64BASE_ODBC_HY000_AUDIT_V1.md.

Done when: the doc lists every site, the inspection probes for each touched
cause are named, and DONE is posted on the hand-off thread.

Stop: change NO SQLSTATE. Every change is a contract change and needs the
owner's OK per code; the doc is what he rules from. Lower priority than s1.
