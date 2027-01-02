# DotTalk++ User Manual

Working title: **DotTalk++ User Manual: Practical Command Workflows and Reference**

Purpose: help a knowledge worker operate DotTalk++ reliably.

Generated HELP/CMDHELP owns command existence and syntax. The User Manual explains workflows, examples, context, traps, and recovery.

## Start here

- [Installing DotTalk++](install.md) -- release zip or build from source, both proven on Windows x64.
- [Getting started](getting-started.md) -- the sample database (DO X64, an
  LNAME order, SEEK, LOCATE), then a table of your own.
- [Core commands](core-commands.md) -- move, change, delete, recall, pack.
- [Indexes and orders](indexes-and-orders.md) -- which index to use, CDX tags on
  x64 tables, SET ORDER, SEEK, a CNX order in a MiniDB, and the entries for
  SET INDEXENGINE and INDEXBENCH.
- [Troubleshooting and known issues](troubleshooting.md).

## Available chapters

- [Data dictionary and metadata recipe book](../../datadict/DDICT_METADATA_RECIPE_BOOK_V1.md) -- builds, native long-name regression, catalog reports, candidate generation and reviewed updates.
- [SQLsel: typed SQL over x64base work areas](sqlsel.md) -- queries, joins,
  sets, aggregates, subqueries, DML, transactions, and safety boundaries.
- [Learn Dot](dot.md) -- the programming language of x64base from the first line:
  variables, functions, errors, queries, rows as objects, classes, transactions,
  trees and workspaces.
- [The Dot Language Guide](dot-language-guide.md) -- every part of Dot explained in
  full for people who write real programs, with an example and the errors of each.
- [Dot quick reference](dot-quick-reference.md) -- all of Dot on one page: every
  statement, operator, built-in function, limit and error.
- [ODBC write mode](odbc.md) -- reading and writing x64base tables from Excel,
  .NET or any ODBC client: connecting, values, transactions, other users,
  indexes, crash recovery, and what is refused (experimental, 2026-12).
- [ODBC capability matrix](odbc-capability-matrix.md) -- every ODBC function,
  info answer and client status, generated from driver answers and probe runs.
- [Reading tables over JDBC](jdbc.md) -- connect from Java, read rows, and
  find columns and keys (experimental, read-only).
- [Workspaces and MiniDBs](workspaces-and-minidbs.md) -- workspace membership,
  durable identity, nesting, and MiniDB lifecycle.
- [Performance](performance.md) -- where the time goes, SET PARALLEL and the
  worker curve, the three walls that fell (2026-09), and the owed sections
  (memory, disk, topology).
- [The benchmark recipe book](benchmark-recipes.md) -- named, versioned
  benchmark runs (TPC-derived, Chinook, pseudo-SAP, Cascade ERP) checked
  against DuckDB or SQLite, the results ledger read with SQLSEL, and the
  scheduled daily run.
- [Reading tables from Python (pydottalk)](pydottalk.md) -- build the module,
  open a table, read fields and records, close; read path only.
- [The BBS (boards and posts)](bbs.md) -- log in, list boards, read, post and
  read back.
- [Reading your courses from Moodle and Canvas](lms-connectors.md) -- the
  read-only MOODLE and CANVAS commands: switches, site and token, PULL into
  x64 tables, SQLSEL over them, and the local test sites (experimental,
  2026-12).
- [Putting an app's dates on your Google Calendar](google.md) -- the GOOGLE
  command: a table's events on a calendar it makes itself (experimental)
- [Reading your Microsoft calendar, mail and files](m365.md) -- the M365
  command: signing in through the browser, reading your calendar, Inbox and
  OneDrive, saving them as x64 tables, and sending one mail (experimental,
  2026-12).
- [Asking TALK questions on an Android phone](talk-on-android.md) -- the house
  AI in Termux: a small model on the phone, or a PC's model through an SSH
  tunnel, what SOURCES does, and the launcher that picks between them
  (2026-12-22).
- [DuckDB (optional)](duckdb.md) -- installing the separate DuckDB library and
  querying CSV, Parquet, JSON and `.duckdb` files with the DUCKDB command
  (2026-12-22).
- [Running DotTalk++ from a card clone](card-clone.md) -- the mobile setup:
  a development clone on a removable drive, its role declaration, venv,
  hooks, build, local identity catalog, and the pre-pull identity backup.

## Section maturity

Owner ruling 2026-12-06: a workflow is taught only once it is runtime-proven
(M3). A user-guide page needs M4: purpose, syntax, example, readback,
caveats and proof. Levels are defined in `DOTTALKPP_MANUAL_MATURITY_MODEL_V1.md`.
Proof scripts and their console captures are in [proofs/](proofs/README.md).

| Section | Level | Next step |
| --- | --- | --- |
| Getting started | M4 | -- |
| Core commands (move, change, delete, pack) | M4 | -- |
| Indexes and orders (x64 CDX) | M4 | -- |
| Index choice, CNX in a MiniDB, SET INDEXENGINE, INDEXBENCH | M4 | proven on Linux 2026-12-22; owed: a Windows run |
| Troubleshooting and known issues | M3 | remove OI-053/OI-054 when fixed; error-code coverage owed |
| Installation (release zip, source build, sample data) | M4 | -- |
| SET reference | M1 | owed: proofs per SET family |
| Command reference | M1 | HELP/CMDHELP owns it; owed: a generated page |
| HELP/CMDHELP guide | M1 | HELP gaps fixed in c53e59e04; guide page owed |
| ERSATZ | M0 | not started |
| Reading tables from Python (pydottalk) | M4 | read path only; owed: a write workflow, after the trust contract's shipping ruling |
| Reading your courses from Moodle and Canvas | M4 | proven on Linux with fake data; CANVAS also on Windows (WinHTTP, DPAPI, 2026-12-19); in the manual build (manifest part user-lms-connectors, 2026-12-18); owed: a MOODLE Windows run |
| Reading your Microsoft calendar, mail and files (M365) | M3 | every command proven on Linux against a pretend server; owed: Windows runs of the browser sign-in and of `LIST ... INTO` |
| Putting an app's dates on your Google Calendar (GOOGLE) | M2 | every command run on Linux against a stand-in server; owed: one run against Google, on Windows |
| Learn Dot, The Dot Language Guide, Dot quick reference | M4 | every example run on Linux, and again by ctest `dottalkpp_dot_manual_cli_test` on each build with Dot; owed: a reader's first try on Windows |
| BBS (boards and posts) | M4 | owner run landed 2026-12-07; REPLY not proven; remove OI-052/OI-055 notes when fixed; teach CLOSE after OI-056 |
| TALK on an Android phone | M3 | runtime-proven on one phone 2026-12-22 (proof capture in proofs/); owed: a scripted proof run and a second device |
