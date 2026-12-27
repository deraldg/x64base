# FINDING: an SQL UPDATE can wipe out another writer's change and report success

Status: repaired 2026-12-27 on the owner's decision; see "The repair" below. Not yet run on Windows. Found
2026-12-27 by Claude (Anthropic) while building the LabTalk lesson Two Clerks, One Soldier. Owner
`member.derald`. It was OI-101. The sections up to "The repair" describe the engine before it.

## What happens

Two connections to `x64base_sqld` send `UPDATE SOLDIERS SET NEW_PAY = NEW_PAY + 1.00 WHERE ID = 6` again and
again, at the same time. The server accepts nearly all of them, each with "1 record". The pay grows by about half.

Naming the old value, `... WHERE ID = 6 AND NEW_PAY = <the value just read>`, does not help. That is the check
the desktop apps use to see that a row has changed (DEV-47, section 5.2).

## Measured

Linux cloud container, engine built from development at the merge of PR 1082, 40 statements per connection.

| Run | Row locks (default) | `DOTTALK_ROW_WRITE_LOCKS=0` |
| --- | --- | --- |
| one connection, `NEW_PAY + 1.00` | accepted 40, grew 40 | accepted 40, grew 40 |
| two connections, `NEW_PAY + 1.00` | accepted 78, grew 41 | accepted 28, refused 52, grew 28 |
| two connections, old value named | accepted 68, grew 42 | accepted 23, refused 56, grew 23 |

With row locks, repeated runs gave 74 accepted and 32 grown, 75 and 44; and with the old value named 70 and 20.
With the whole table locked, nothing accepted was lost.

To see it: `node labtalk/labs/two_clerks/race.mjs`, set up as that lesson says.

## Likely cause, from reading the source

`execute_update_statement` in `src/cli/sqlsel_statement.cpp` reads the rows, decides the WHERE and works out the
new values first. Only then does `lock_dml_rows` lock the rows. Nothing reads them again after the lock. If
another connection commits in between, this statement writes a value worked out from the old row.

Before record-level writers (DQ-0161, `RECORD_LOCKS_SCOPE_V1.md`) the table lock was taken in `prepare_dml_table`,
before the read, so the gap was not there. That agrees with the second column of the table.

This is a reading, not a proof. The runs that kept fewer than half of the changes suggest there may be more than
one gap, for example a row served from memory after another process has written it. `execute_delete_statement` has
the same order of steps; it was not tested. ODBC uses the same function; it was not tested either.

## The repair

`reread_locked_rows` in `src/cli/sqlsel_statement.cpp`. Once an UPDATE or DELETE holds its row locks, it reads the
same records again and folds in its own transaction's staged rows. If anything differs, it decides the WHERE and
the values again. A record that no longer matches, or was deleted meanwhile, is left alone and not counted. With a
table lock nothing is read twice, because there the lock comes first.

A record that only began to match in between is not looked for; the statement did not lock it. An older program
that writes the same tables beside a repaired one can still lose changes: every writer needs the repair, or
`DOTTALK_ROW_WRITE_LOCKS=0`.

| Run after the repair, row locks on, Linux | Accepted | Grew |
| --- | --- | --- |
| two connections, `NEW_PAY + 1.00`, 40 each, five runs | 79, 78, 79, 79, 78 | 79, 78, 79, 79, 78 |
| two connections, old value named, 60 each, three runs | 90, 98, 104 | 90, 98, 104 |

Tests RL4, RL5 and RL6 in `bindings/odbc/tests/dml_context_test.cpp` hold a statement still between its read and its
lock while another writer changes the row: an UPDATE that adds, an UPDATE whose WHERE stops being true, and a
DELETE whose WHERE stops being true. All three fail with the second read switched off. The lab's race test now
demands equal numbers.

## Not covered

Windows, and the desktop apps on a real screen (the two-client test of their server layer passed, 94 of 94 with
row locks). The tests above use the ODBC driver's own statement path and
explicit transactions; two ODBC client programs racing were not run.
