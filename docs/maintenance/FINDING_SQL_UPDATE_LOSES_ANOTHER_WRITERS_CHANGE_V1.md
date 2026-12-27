# FINDING: an SQL UPDATE can wipe out another writer's change and report success

Status: open, not repaired. Found 2026-12-27 by Claude (Anthropic) while building the LabTalk lesson Two Clerks,
One Soldier. Owner `member.derald`. Registered as OI-101. This document changes no engine code.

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

## What a repair could look like

After the locks are held, read the locked rows again. If one differs from what was used, work out the WHERE and
the values again. Whether that belongs in the statement or in the lock is for the engine lane to decide. The
proof is the race above: with two connections, accepted and grown must be equal, with row locks on.

## Until then

`DOTTALK_ROW_WRITE_LOCKS=0` in the environment of the server or program restores the table lock. More statements are
then refused and must be sent again. It has to be set for every program that writes the same tables.

## Not covered

Windows, the ODBC driver, the desktop apps, DELETE, and explicit transactions. People typing by hand are far
apart in time, so they will hardly ever meet this. Programs will.
