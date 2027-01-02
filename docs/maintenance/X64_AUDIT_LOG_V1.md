# Audit log and kept documents V1

Status: **step 2, the log of events, built 2027-01-01 PT (section 4).** Changed values are not
logged yet. Steps 3 to 7 each need the owner's own go; 5 and 6 change the engine core.
Owner `member.derald`; author Claude (project thread "Scope professional audit logging").
The plan with its choices A to K, accepted by the owner 2027-01-01 PT, is the Claude Doc
"Audit logging for DotTalk++ and Cascade: scope". This file holds what the tree needs.

## 1. In plain words

Two logs: one of events (who signed in, was refused, was given a right) and one of changes (old
and new value of a field). A change and its log rows are saved in one commit, or neither is.
Papers are kept as they went out, for a period that is a setting, and a legal hold wins over it.

The ideas come from public documentation (section 8). Names, tables and wording are our own.

## 2. What already exists

| What | Where | What an audit lacks |
|---|---|---|
| Cascade's step log | `CASCADE_Step_Log` | no old and new values; only its own steps |
| SQL server log | `x64base_sqld`, its `log` setting | a text file; no row or field |
| Waiting changes after a crash | the `.tbj` journal | deleted after the commit; no person |
| Rule history | `SYSRULE` and its kin | definitions, not data. Its way of keeping old rows is used here |
| The trigger points | `include/xbase/trigger_hooks.hpp`, `X64_TRIGGER_COMMAND_SCOPING_V1.md` | not every kind of write reaches them; that plan's T1 repairs this |
| `USER LOGIN` | `src/cli/cmd_user.cpp` | wrote nothing down before step 2 |

The tables are made by `DDL CREATE` and filled by `IMPORTSQL`. Nothing new was written for that.

## 3. The four tables

In `dottalkpp/data/schemas/audit`:

| Table | One row is |
|---|---|
| `SYSEVENT` | something that happened: when (UTC), who, in whose place, from where, what, and did it work |
| `SYSCHANGE` | one field of one record that changed, with the event it belongs to |
| `SYSWATCH` | a table or field somebody chose to log: `VALUES`, `HIDDEN` (that it changed, not to what) or `OFF` |
| `SYSKEEP` | how long a country wants one kind of document kept, from what date, and its official source |

What the tests take as decided, and steps 2 and 6 may still question:

- One commit is one row of `SYSEVENT`.
- `INSERT` and `RECALL` log one row without values. `DELETE` logs every watched field. `UPDATE`
  logs only the fields that changed.
- A record is named by its primary key and not by its number, which `PACK` changes. So a table
  needs a primary key before it can be watched.
- The log of an installation is in `<DATA>/metadata/audit`. The change log of a database is in
  that database's own folder, because one commit has to hold both.
- The commands will be `AUDIT WATCH`, `AUDIT SEAL` and `AUDIT CHECK`. None exists today.

## 4. The log of events

`<DATA>/metadata/audit/SYSEVENT.dbf`, beside the member list. The first event makes the table.
The source is `src/identity/audit_event.cpp`; the functions that check a sign-in, a password or a
right write the row themselves. So the prompt, the SQL server, the BBS and `pydottalk` are all
logged when they sign somebody in.

| `KIND` | A row for |
|---|---|
| `SIGN_IN` | every sign-in, and every one that failed, with the name that was tried |
| `SIGN_OUT` | `USER LOGOUT`, and the end of a server's connection |
| `REFUSED` | a `USER` or other command that was refused for want of a right |
| `PASSWORD` | a password, setup code or token made or changed, or a failed try |
| `ROLE` | members, roles, permissions and grants: added, given, taken away |
| `PROTECT` | `USER TABLE PROTECT` and `OPEN` |

Who acted, for whom, the computer's own account, the computer, the address of a network
connection, the program and the time in UTC are in the same row. No password, token or setup code
is. `USER ENFORCE` only asks, and a command that changed nothing did nothing, so neither is logged.

**If the log cannot be written, nothing stops** (choice D). The command that lost its
row ends with `USER LOG: the audit log could not be written` and why, whichever command it was. The
servers write the same in their own logs (`audit_log_fail` in the SQL server's), also at sign-out.

To read it: `USE` the table in that folder, or ask it with `SQLSEL`. It has no screen until step 7.

What it does not do:

- A program that ends without `USER LOGOUT` leaves no `SIGN_OUT`.
- A write refused by a protected table is not logged. That refusal is in the engine core (step 6).
- While the BBS pauses a name after too many tries, the pause is one row and not each further try.
- The ODBC driver opens tables without a sign-in, so there is none to log.
- Whoever may write files in that folder can change the log or remove it, until step 5. An
  owner can already ask for a permission with `USER TABLE PROTECT` (DEV-28, section 3.2); the log
  goes on being written. Nothing protects it unless somebody does that.
- Anybody who can open the folder can read it. Failed names are logged as they were typed, so a
  password typed in place of a name is in the log.
- It grows by about 770 bytes a row, and nothing shortens it. Files over 2 GB were not tested.

Cost, measured 2027-01-01 PT on a cloud machine: a sign-in took 60.3 ms with the log and 58.5 ms
without, a sign-out 0.7 and 0.3 ms. Nearly all of a sign-in is the check of the password.

## 5. Countries

`SYSKEEP.csv` has 32 rows for the United States, Germany and the United Kingdom (owner,
2027-01-01 PT: "record the differencess in us germany and uk, then we will have the a place built
for other countries"). Another country is more rows with its ISO code, and no new code. A state or
province goes in `REGION`.

**Every row is switched off and approved by nobody.** They are examples with a source and the day
it was read, not legal advice. Which apply is a question for the legal review. Not in the table:
the UK's working time rules, whose page could not be opened, and sign-in logs, for which no period
was found.

## 6. The tests

    python tools/checks/audit_log_arms.py --exe <dottalkpp> --sqld <x64base_sqld> --bbsd <dottalk_bbsd>
    python tools/checks/audit_log_arms.py --self-test

52 arms, each of which does the thing for real in a temporary folder and then looks for the log:

| Step | Arms | Today |
|---|---|---|
| 1 layouts | 2 | green |
| 2 sign-ins, refusals, passwords, rights | 19 | green |
| 3 Cascade keeps old and new values | 1 | missing |
| 4 an invoice printed again is the one sent | 1 | missing |
| 5 add-only tables and seals | 8 | missing |
| 6 every way of writing, and the rules of section 3 | 21 | missing |

"Missing" is right until the step is built. The pull request that builds a step adds its arms to
`GREEN` in the tool. An arm that turns green without that fails the run too.

Not covered yet: writes through ODBC and the SQL server, the two editors that need a
terminal, and the screens of step 4. A process killed in the middle of a commit is a case of
`tools/checks/trigger_sessions.py`.

## 7. What logging changes would cost

    python tools/bench/audit_log_cost.py --exe <dottalkpp>

Measured 2027-01-01 PT on a cloud machine (Linux, 4 processors), Release build, median of 5. The
same `UPDATE` of one field, alone and with its log rows in the same commit:

| Rows changed | Alone | With the log | Times |
|---:|---:|---:|---:|
| 1 | 12.8 ms | 15.6 ms | 1.2 |
| 10 | 12.6 ms | 15.9 ms | 1.3 |
| 100 | 13.7 ms | 20.6 ms | 1.5 |
| 1,000 | 22.3 ms | 64.2 ms | 2.9 |
| 4,500 | 61.6 ms | 267.5 ms | 4.3 |

- **Everyday steps cost about 3 ms more.** Large updates cost up to about 4 times as much. The
  log rows were written by SQL `INSERT`, so the engine's own writing in step 6 may be cheaper.
- **Space: 349 bytes for one changed field**, short values in memo fields. Fixed `C(60)` fields
  take 325 and cut off longer values; `C(254)` takes 713. The time is about the same for all three,
  so the layout keeps memo fields, which cut off nothing.
- **The limit.** One table takes 10,000 rows in a commit. The changed table and the log each have
  their own count, but all log rows of a commit go into one table. So a commit can log 10,000
  changed fields: 10,000 rows with one field, or 5,000 with two. One more is refused.
- **A trap for step 6.** Over that limit only the log's `INSERT` is refused. The transaction stays
  open, and a `COMMIT` then saves the change with part of its log. Step 6 has to refuse the whole
  commit (choice C), or write the log without the limit.
- A fingerprint (SHA-256) of 1 MB of log takes about 1 ms, so sealing is not a cost to plan around.

A computer with a different disk gives other times.

## 8. Credits

Read 2027-01-01 PT; no text, table name, field name or code was taken from them. SAP and Oracle are
trademarks of their owners, and this project has no connection with either.

- SAP: public help pages on the audit trail and on data retention, and the user-group slides on the
  security audit log.
- Oracle: Database Security Guide, Reference, Development Guide and PL/SQL package reference.
- OWASP: Logging Cheat Sheet (what never to write in a log).
- Record-keeping periods: the official page named in each row of `SYSKEEP.csv`.
