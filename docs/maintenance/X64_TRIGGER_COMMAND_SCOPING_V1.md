# A TRIGGER command -- plan for evaluation V1

Status: **approved 2026-12-23 PT, T0 (tests only) done** (section 9). No engine code yet; T1, T2
and T3 each need their own go. Owner `member.derald`;
author Claude (project thread "Plan a TRIGGER command"), 2026-12-23 PT.
Read from `development` 32b7382 plus pull request 806 (required and default values).
Lane: AIF-087 (triggers), which built the engine half and left the command for later.
Ticket: asked for in this pull request's dev-queue block. Related plans:
`X64_REQUIRED_DEFAULT_SCOPING_V1.md` (RD), `X64_COMPOSITE_KEYS_SCOPING_V1.md` (K),
`X64_FOREIGN_KEYS_SCOPING_V1.md` (FK), `X64_CALCULATED_FIELDS_SCOPING_V1.md` (G).

## 0. In plain words

A trigger is a rule the database runs by itself when a row is added, changed or deleted. Two
kinds are useful:

- **Refuse**: "do not let an order's end date come before its start date."
- **Do something else as well**: "when a GPA changes, write the old and new value to a log."

The engine can already run both kinds, but only for triggers written in C++ and compiled in.
There is no `TRIGGER` command. Some ways of writing a row also skip triggers entirely.

**The approach.** First make every kind of write go past the trigger point. Then add the
command with refuse-only triggers. Then add triggers that write to other tables, in the same
transaction as the change that caused them.

**Key assumptions.**

- A table with no trigger behaves exactly as today, at the same speed.
- A trigger's condition and action are data: an expression and one SQL statement. They are not
  DotScript, because the ODBC driver and the server contain no script engine (section 3).
- x64 tables only, and a trigger reaches only tables in its own database.
- The write path is engine core: each building phase that touches it needs Derald's OK.

## 1. What already exists (prior art)

| Where | What it does today | What it means for this plan |
|---|---|---|
| `include/xbase/trigger_hooks.hpp`, `src/xbase/trigger_hooks.cpp` | one before and one after C++ callback per open table | keep as the engine seam; the command feeds it. Its comments still say nothing calls the before kind. That is out of date |
| `commit_prepare_area`, `src/cli/table_commit_core.cpp` | asks the before trigger once per row, after the locks and before the journal marker. One refusal refuses the whole commit and keeps the buffer | the right place for a refusal |
| `apply_one_recno`, same file | fires the after trigger once per row, after the row is written and unlocked | right for a notice, too late for an action that must not be lost (section 3) |
| `DbArea::replaceFieldEnveloped_`, `src/xbase/dbarea.cpp` | fires only the after trigger, once per field | the coverage gap (section 2) |
| `REGRESSION TRIGGERVETO`, `test_trigger_hooks_smoke.cpp` | prove the veto, the after count and that crash replay does not fire twice | extend; do not write a second harness |
| `src/cli/cmd_trigger.cpp` | reserves the name, no handler. Its lifecycle marker still says LabTalk, which decision A corrected | becomes the handler, with its usage contract in the same commit, as the stub requires |
| `commit_group` (AIF-160) | commits several tables as one, with all refusals before any durable write | what makes a trigger's own writes all-or-nothing with the change |
| `RULE` and SYSRULE/SYSRULEBIND (AIF-184) | per-database catalog, history kept, carried by minidbs | store triggers the same way |
| `complete_new_rows` (RD1, PR 806) | completes a new row, with a marked place after it for keys and foreign keys | the order in section 3 is built around it |
| `COMMIT_REFUSED_BY_TRIGGER_TEXT` | names the record, and the reason only as a number | needs the trigger's name and message |
| `fox_standard_catalog.cpp` | lists FoxPro's CREATE TRIGGER for reference | help text only |

Decisions already signed (2026-08-04, `TRIGGERS_PHASE0_DECISIONS_SIGNOFF_V1.md`): the engine
lifecycle owns triggers (A), they attach per open table (D), and `SET POLLING` stays
diagnostics only (F). The code comments say the buffered part was re-ruled on 2026-09-03 and
the two-pass order on 2026-09-11. The sheet still says "Phase-2 not authorized" and needs a
dated amendment; TR-a asks for it.

Outside practice:

| | PostgreSQL | SQLite | SQL Server | Visual FoxPro |
|---|---|---|---|---|
| A before trigger can change the row | yes | not directly | has no before kind | no: a trigger cannot change its own table |
| Trigger's writes are in the same transaction | yes | yes | yes | not checked |
| Fires per | row or statement | row | statement | row |
| Several on one event | by name order | allowed | allowed | one per event |
| Chain limit | none | not checked | 32 levels | not checked |
| Emptying the table | separate TRUNCATE trigger | not checked | not checked | ZAP fires none |

SQLite also advises preferring after triggers to before triggers, and says a new row's
number is undefined in a before trigger. VFP fires the insert trigger on RECALL, and buffering
postpones triggers until the commit, as ours does.

## 2. Which writes reach a trigger today

| How the row is written | Before trigger asked | After trigger fires |
|---|---|---|
| `SQLSEL INSERT`, `UPDATE`, `DELETE` | yes | yes |
| Under `TABLE ON`, then `COMMIT`: `REPLACE`, `MULTIREP`, `INSERT`, `DELETE` | yes | yes |
| `REPLACE`, `CALCWRITE` | **no** | yes |
| `MULTIREP` | **no** | **no** |
| `APPEND`, also under `TABLE ON` | **no** | **no** |
| `INSERT`, `UPDATE`, `SQLERASE` (the short forms) | **no** | **no** |
| `DELETE` | **no** | **no** |
| `RECALL`, also under `TABLE ON` | **no** | **no** |
| `IMPORT`, `IMPORTSQL` | **no** | **no** |
| `SIMPLEBROWSER`, an edit or a delete | **no** | **no** |
| `BROWSER`, an edit | **no** | yes |
| `PACK`, `ZAP` | no | no |

Measured 2026-12-23 PT on cloud Linux: a throwaway build of the pull request 806 branch printed
a line each time the engine asked or fired a trigger, and one script made each kind of write.
`APPEND` and `RECALL` write at once even under `TABLE ON`. For `APPEND` the RD0 tests had
already found that. ODBC and the server use the SQL path but were not run. T0 added the two
browser rows and turned the table into a test, `REGRESSION TRIGGERVETO COVERAGE`. BROWSETUI and
RECORDVIEW need a terminal and were not run.

Three more gaps came out of the same work:

- **A new row has no usable number** when the before trigger runs. PRIMARY and other minted
  values are set during the write, after the decision. The record number it is handed is only
  the buffer's own label and can belong to another row: in the test it said 4, which was an
  existing row, and the new row became 5. A trigger must read new values from the buffer,
  never from that record.
- **An after trigger that writes fires no further triggers.** A guard silences nested ones.
- **An ODBC program gets no error code of its own** for a trigger refusal.
  `commit_sql_transaction` sets one for a rule refusal and for a lock conflict only.

## 3. Design

**What a definition looks like.** The verbs follow `RULE`:

```
TRIGGER DEFINE ORDER_DATES ON ORDERS BEFORE INSERT, UPDATE
    WHEN NEW.END_DT < NEW.START_DT
    REFUSE "The end date is before the start date."

TRIGGER DEFINE GPA_AUDIT ON STUDENTS AFTER UPDATE OF GPA
    WHEN OLD.GPA <> NEW.GPA
    DO INSERT INTO GPA_LOG (SID, OLD_GPA, NEW_GPA) VALUES (NEW.SID, OLD.GPA, NEW.GPA)

TRIGGER LIST | SHOW <name> | TEST <name> [FOR <cond>] | ENABLE <name> | DISABLE <name> | DROP <name>
```

These are shown on several lines for reading. `OLD` is the row as it was, `NEW` as it will be.
INSERT has no OLD and DELETE has no NEW. `TRIGGER TEST` runs the condition over existing rows
and changes nothing, so an author can see what a trigger would have refused. A condition that uses OLD
cannot be tested that way, and TEST says so.

**What may the action be?**

| Option | For | Against |
|---|---|---|
| A. One SQL statement, or REFUSE (recommended) | runs wherever the SQL core runs: command line, ODBC driver, server. Cannot reach files, the network or the shell. SQLite's model | no loops or variables; several steps need several triggers |
| B. A DotScript body | familiar and more powerful | the SQL core has no command interpreter, so an ODBC write would skip the trigger or be refused. DotScript functions are designed but not built. A script can also run host commands |
| C. C++ only, as today | nothing to build | nobody but a developer can add one |

B can come later for a trigger marked "command line only", once DotScript has functions.

**The order for every row at commit** (steps 1 to 6 are the order the other lanes agreed):

1. DEFAULT values.
2. IDENTITY: the minted number.
3. Calculated fields.
4. REQUIRED and the other field rules.
5. Keys.
6. Foreign keys.
7. **BEFORE triggers: may refuse, may not change the row.**
8. **AFTER triggers with a DO action: their writes are staged, and each staged row goes
   through steps 1 to 8 itself.**
9. The journal marker. This is the moment the commit becomes true.
10. The rows are written.
11. The existing C++ after callback, as a notice.

Because step 7 cannot change the row, nothing after step 4 needs checking twice.

**Why DO actions run before the marker, not after it.** Today's after callback runs once the
row is already committed, and may write "in its own transaction". For an audit log that leaves
a hole: a crash in between keeps the change and loses the log row. If the actions are staged
as members of the same group commit, they are kept or lost together with the change, and crash
replay restores both without firing anything again. PostgreSQL and SQL Server give the same
promise. The word AFTER then means "after the row has passed every check". This adds to the
2026-09-03 ruling rather than replacing it: the C++ callback keeps its place.

**This is the same machinery as a foreign key CASCADE** (FK3): one write causes further staged
writes, which are checked and may cause more. It should be built once. Whichever lane gets
there first builds it, and the other uses it.

**Chains.** A trigger may cause another. A chain deeper than 32 refuses the whole commit and
prints the chain. A trigger whose action writes its own table is refused when it is defined.

**Locks.** The tables a trigger writes are known from its definition, so all of them are
locked before the first row is checked, in sorted path order, as FK-h does. If one cannot be
locked or opened, the commit is refused.

**A row counts once per commit.** A row inserted and then changed in one transaction is one
INSERT with its final values. SQL databases would fire twice. This follows from checking at
the commit, and the manual must say so.

**Storage.** `SYSTRIGGER` in the database's `schemas/` folder beside SYSRULE: name, table,
timing, events, fields, condition, action, message, active, and who changed it. A change adds a
row and retires the old one. A minidb carries it. An enabled trigger that cannot be read or
compiled **refuses the write**; it is never skipped.

**Several triggers on one event** run in name order, as in PostgreSQL. A field changed to the
value it already had does not count for `UPDATE OF`.

**Refusals.** The whole commit is refused, as today. The message gives the trigger's name, the
record and the author's text. SQLSTATE 09000, "triggered action exception".

**Closing the coverage gap.** A native write on a table with a trigger would run as **one commit
per command**: staged, checked, then written, which is how an SQL statement outside a
transaction already works. A single APPEND or REPLACE is a commit of one row. `REPLACE ALL` or
an import is one commit of many, so a refusal leaves nothing half done. The buffer has a size
limit (`kMaxChanges`), so T0 measures a large `REPLACE ALL` and a large import first, and T1
settles what a command bigger than the buffer does.

The other way is to add a call to each command in section 2, which leaves the next new command
free to forget it. RD2 and FK2 have the same problem on the same commands, so it should be built
once, and RD2 is the natural place because it must buffer APPEND anyway. RECALL has no staged
form today and needs one, for FK2 as well. The cost falls only on tables that have such a rule.

**What a trigger does not see**, said plainly in the manual: pydottalk's raw writes, the
engine's own system tables, and other programs that edit the file directly.

**Rule, foreign key or trigger?** One field's values: use `RULE`. A reference to another
table: use `FKEY`. A condition over several fields, or a side effect: use a trigger. The first
of those is what the RD plan left out ("rules that compare two fields").

## 4. Phases

| Phase | What | Touches | Waits for | OK needed |
|---|---|---|---|---|
| T0 | Spec first: a TRIGGER spec with red arms for every row of section 2 and every rule in section 3; crash and two-session checks; tables open in different workspaces; speed and memory of a large `REPLACE ALL` and a large import. Amend the 2026-08-04 sheet | specs, docs | nothing | plan go |
| T1 | Coverage: every native write reaches the commit point when the table has a trigger. Tested through the existing C++ seam | commit core, native write commands (**core**) | RD2, which buffers APPEND | core |
| T2 | The command, refuse-only: SYSTRIGGER, all verbs, OLD and NEW, message and SQLSTATE, DESCRIBE, minidb. Same behavior in the ODBC driver and the server | catalog, SQL core, driver (**core**) | T1 | core |
| T3 | DO actions in the same transaction, chains, the lock order | commit core (**core**) | T2, K3, and key numbers set before the marker; shares its machinery with FK3 | core |
| T4 | Docs and examples: manual page, a two-field rule and an audit log on the college data, site page (dev review first), credits | docs, data | T2, T3 | data go |

Rough size: T0 S, T1 L (M if RD2 brings the commit per command), T2 M, T3 L (M after FK3), T4 S.

The command arrives only in T2, after coverage, so nobody can create a trigger that some writes
skip. Step 2 of the order puts minted key numbers before the check; RD1 still leaves them to the
write. Until they move, T2 refuses an INSERT trigger that asks for one, and T3 waits for that
change. FK2 needs them early too, so that a new parent and its first child can commit together.
It should be a small step of its own before FK2 and T3, agreed with the keys lane;
`complete_new_rows()` already holds the insert lock and looks like the place, not yet tried. A
new row's record number stays unknown until the row exists (ruling of 2026-09-19),
so triggers identify rows by key.

## 5. Left for later

- **Before triggers that change values** (`SET NEW.X = ...`). PostgreSQL has them. They would
  run between steps 2 and 3, so that every check sees the final row. DEFAULT and calculated
  fields already cover the common uses.
- **Command-level events.** `pre_poll` and `post_poll` in `src/cli/shell.cpp` wrap a whole
  typed command and only print a line. They could one day log or refuse a command, much as DDL
  triggers do elsewhere. They cannot protect data: `REPLACE ALL` is one command over many rows,
  script lines take another path, and ODBC writes never pass them. Decision F3 keeps them
  diagnostics only, and this plan does not change that.
- DotScript bodies, statement-level triggers, `SQLSEL CREATE TRIGGER`, and conditions that
  look into other tables.

## 6. What a load, a copy or an emptied table does

| Command | Proposed |
|---|---|
| IMPORT, IMPORTSQL, `DDL ... SEED` | every row is checked before the first is written; a refusal refuses the file and names the line. DO actions run |
| COPY, SORT to a new table | none fire: the new table has no triggers |
| RECALL | fires INSERT triggers, as VFP does |
| PACK | fires none: its rows were already deleted |
| ZAP | refused while the table has an enabled DELETE trigger, naming it |
| ERASE of the table | retires its triggers and says so |

## 7. Rulings for Derald

| # | Question | Recommendation |
|---|---|---|
| TR-a | Reopen the lane and amend the 2026-08-04 sheet to match what was built? | Yes |
| TR-b | What may a trigger do? | REFUSE, or one SQL statement (option A) |
| TR-c | When do DO actions run? | Staged before the commit marker, kept or lost with the change |
| TR-d | May a before trigger change the row? | Not in the first version |
| TR-e | Coverage first, then the command? | Yes; T2 does not ship before T1 |
| TR-f | How do native writes reach the trigger? | As one commit per command, built once and shared with RD2 and FK2 |
| TR-g | Where are triggers stored? | SYSTRIGGER in the database's `schemas/`, carried by minidbs |
| TR-h | A trigger that cannot be read or run? | Refuse the write |
| TR-i | Chains? | Allowed to 32 levels; a trigger may not write its own table |
| TR-j | Turning triggers off? | Per trigger, recorded with who did it. No session-wide switch |
| TR-k | ZAP, RECALL and loads? | As in section 6 |
| TR-l | Command-level events? | A separate later option; F3 stays |

**Answered 2026-12-23 4:16 AM PT.** Derald picked "Approve and start tests" on the card: TR-a to
TR-l as recommended, and T0. T1, T2 and T3 were not part of it.

## 8. Credits

PostgreSQL (row triggers, name order, same transaction); SQLite, D. Richard Hipp and team (SQL
statements as the body, RAISE); Microsoft SQL Server (nesting limit); Fox Software and
Microsoft Visual FoxPro (trigger per event, RECALL as insert); Tamar E. Granor, Ted Roche and
co-authors, "Hacker's Guide to Visual FoxPro", for the VFP behavior quoted here; Grok (xAI), who
drafted the 2026-08-04 decisions memo.

Sources, read 2026-12-23 PT: postgresql.org/docs/18 (sql-createtrigger, trigger-definition,
errcodes-appendix); sqlite.org/lang_createtrigger.html; learn.microsoft.com, "Create nested
triggers" and "How to: Create Triggers" (VFP 9); hackfox.github.io/section4/s4g346.html. The
SQL Server "no before kind" and "per statement" cells, and the SQLite "same transaction" and
"several on one event" cells, are general knowledge and were not looked up.

## 9. Status and what T0 found (2026-12-23 PT)

All results are from cloud Linux. The Windows run is
`tools/checks/pr/Check-TRG0-Windows.ps1`.

- **T0 = spec TRIGGERS** (`dottalkpp/data/scripts/triggers_regression.dts`, fixture
  `systems/trigger_fixture`, grader TriggersV1): 15 guards green, 0 of 33 arms green, as
  `kTriggerAcceptanceExpected = 0` records. A copy of the script with the refused writes left out
  and the log rows added by hand turned all 29 marker arms green, so they can turn.
- **`REGRESSION TRIGGERVETO COVERAGE`** is section 2 as a test: 7 of 23 kinds of write reach both
  triggers. T1 turns the rest and edits the table in its own pull request. Later the same day
  AIF-184 RD2 made `APPEND` under `TABLE ON` wait for COMMIT, so it reaches both: 8 of 23.
- **`tools/checks/trigger_sessions.py`** runs separate processes: a trigger defined by another
  session, a log table locked by another session, and a process killed after the commit marker. In
  the crash case recovery brought back all 3,000 changed rows; there are no log rows yet.
- **An older test was red.** `REGRESSION TRIGGERVETO RECOVERY` expected one commit, but its script
  has made two since AIF-177 added a second write. The count is corrected; the arm passes.

**A commit holds at most 10,000 rows** (`kMaxChanges`, the build default). Timed once each on one
machine, a table of three fields with no index:

| Step | 10,000 rows | 100,000 rows |
|---|---|---|
| `REPLACE ALL`, as today | 1.17 s, 15 MB | 11.88 s, 23 MB |
| `REPLACE ALL` under `TABLE ON`, then `COMMIT` | 0.73 s, 21 MB | refused, nothing written |
| `SQLSEL UPDATE` of every row | 0.10 s, 25 MB | refused, nothing written |
| `IMPORTSQL`, as today | 0.03 s, 16 MB | 0.28 s, 37 MB |
| `INSERT` lines under `TABLE ON`, then `COMMIT` | 2.55 s, 23 MB | not run |

So one commit per command (TR-f) costs `REPLACE ALL` no speed. But on a table with a trigger, a
command or an import over 10,000 rows would be refused, and rows written by DO actions count
too. T1 therefore needs one more answer before it starts: raise the limit, or accept the refusal.
RD2 and FK2 meet the same limit. What a larger limit costs in memory was not measured.
