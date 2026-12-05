# DotTalk++ User Manual

Working title: **DotTalk++ User Manual: Practical Command Workflows and Reference**

Purpose: help a knowledge worker operate DotTalk++ reliably.

Generated HELP/CMDHELP owns command existence and syntax. The User Manual explains workflows, examples, context, traps, and recovery.

## Available chapters

- [Data dictionary and metadata recipe book](../../datadict/DDICT_METADATA_RECIPE_BOOK_V1.md) -- builds, native long-name regression, catalog reports, candidate generation and reviewed updates.
- [SQLsel: typed SQL over x64base work areas](sqlsel.md) -- queries, joins,
  sets, aggregates, subqueries, DML, transactions, and safety boundaries.
- [ODBC write mode](odbc.md) -- reading and writing x64base tables from Excel,
  .NET or any ODBC client: connecting, values, transactions, other users,
  indexes, crash recovery, and what is refused (experimental, 2026-12).
- [Workspaces and MiniDBs](workspaces-and-minidbs.md) -- workspace membership,
  durable identity, nesting, and MiniDB lifecycle.
- [Performance](performance.md) -- where the time goes, SET PARALLEL and the
  worker curve, the three walls that fell (2026-09), and the owed sections
  (memory, disk, topology).
- [Running DotTalk++ from a card clone](card-clone.md) -- the mobile setup:
  a development clone on a removable drive, its role declaration, venv,
  hooks, build, local identity catalog, and the pre-pull identity backup.

Blocked sections include SET, command reference, indexes/orders, HELP/CMDHELP, ERSATZ, and troubleshooting details until their review items are resolved.
