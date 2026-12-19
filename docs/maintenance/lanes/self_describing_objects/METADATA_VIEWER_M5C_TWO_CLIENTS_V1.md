# Metadata viewer M5c: two apps over one server (findings V1)

Status: review-needed. Measured 2026-12-19 PT (cloud Linux, g++ 13, Xvfb). Windows:
Grimwood `Check-M5C-Windows.ps1` PASS 2026-12-19 PT at d1a00130f (48/48, sqld_smoke
186/186, LMDB 34/34, 4395 data files unchanged).
Lane: AIF-201, DQ-0095. Owner ask (2026-12-17 PT): "when we get to it we should open two
guiapps over the server to see how they interact". Plan in
`METADATA_VIEWER_SCOPING_V1.md` (phase M5, ruling V-l "test at M5").

## Decisions already made (do not re-derive)

- Writers lock the **table**, not the row: each connection is its own lock owner, and
  record-level writer concurrency is parked (ODBC write mode OW3,
  `docs/maintenance/X64BASE_ODBC_WRITE_MODE_SCOPING_V1.md` section 5.3). Readers keep
  reading while a writer stages (OW4, ruled 2026-12-04 PT, option A).
- Locks never wait. A refused table lock is `40001` and the statement's transaction is
  rolled back (ruling D2, `X64BASE_ODBC_SQLSEL_SEAM_HANDOFF_V1.md`).
- The server writes by primary key only, through the ODBC driver's own write path
  (server contract 9c). The Cascade app's edits are optimistic: an edit or delete is
  refused when the cell no longer holds what the grid showed (9f, DQ-0047).
- The app re-reads a grid after every edit, refusal, commit, rollback, add, delete and
  tab change (9f "Re-reads"; owner: "shouldn't it be automatic").

## How it was run

`uidef_two_client_test <x64base_sqld> <dottalkpp>` (gui/uidef/two_client_test.cpp, ctest
`uidef_two_client_test`):

1. Copies the Cascade x64 bundle into a scratch folder, laid out like the app launcher
   (`Start-CascadeApp.ps1`: CDX beside the DBF). It then builds each table's LMDB index with
   `BUILDLMDB YES QUIET` through the CLI, which gave 34 of 34 envs.
2. Admits two AI members, A and B, with `data.sql.read` + `data.sql.write`, and starts a
   scratch server with the database `read_write` and its own `lmdb` folder (9d).
3. Clients:
   - A and B are two copies of the Cascade app's own server data layer
     (`gui/uidef/uidef_data_server.cpp`, made by the new `make_server_provider()`). They
     run the code the app runs, not a rewrite.
   - R is a plain XWP reader that sees only committed data.
   - The Workbench Metadata page's reader (`inspect_metadata_server`) is a fourth client.
4. After the server stops, the CLI SEEKs through tag `CUSTOMER_C` to check that the
   server's writes kept the CDX/LMDB index current.

`--serve N` serves a fresh copy instead, for trying the apps by hand
(`Try-TwoApps-Windows.ps1`).

## What happened

| # | Scenario | Result |
| --- | --- | --- |
| S1 | A stages `Contact_Name` on customer 1 | B's re-read grid and R both show the committed value; A's own grid shows its staged value. No dirty reads. |
| S2 | B edits the same cell while A's edit is staged | Refused at once (43 ms, no wait): `40001 ... lock exists; the transaction was rolled back`. A commits; its value stands. No lost update. |
| S2b | B edits a **different** customer while A holds customer 1 | Also refused with `40001`. Lock files while A's transaction is open: `CASCADE_Customers.dbf.lock` and `.dbf.tbj.lock`. The lock is the whole table (OW3). |
| S2c | B stages an Items edit, then edits A's locked Customers row | The refusal rolls back B's **whole** server transaction, so the Items edit is gone too. **Before the fix**, the app still counted it: Commit edits said "Committed 1 change(s) on the server" and nothing was written. **Fixed** (below). |
| S3 | B commits `Bob B`; A edits from its stale grid | Refused with the current value: "Someone changed this row since the grid read it: Contact_Name was Ann A, now Bob B." A's grid shows the committed value after its re-read. |
| S4 | A adds a row | The key (7) is returned. R counts 6 -> 7. The **Metadata page** reports 7 rows for the table. B's re-read grid holds the row. |
| S5 | A stages a delete; B edits that row after A commits | B still sees the row while the delete is staged. After A's commit, B's edit is refused: "No row has Customer_ID = 7 any more; someone deleted it." |
| S6 | A quits with an edit staged | The server rolls it back; R reads the old value. |
| S7 | B commits a new `Customer_Code` (a tagged field) | R finds it by `WHERE`. After the server stops, the CLI `SET ORDER TO TAG CUSTOMER_C` + `SEEK` finds the new code and does not find the deleted row's code, so the index is current. (DQ-0050 is fixed, so Cascade copies can be served `read_write`.) |

Final run: 48 checks passed, 0 failed.

Both Cascade apps and the Workbench were also opened at the same time over one served
copy, under Xvfb. The server log shows one `auth_ok` per app. Screens are in the project
files, `metadata-viewer/m5c-screens/`.

## Fixed here (app code, not engine)

`ServerProvider::stage` (`gui/uidef/uidef_data_server.cpp`):

- **Lost staged edits.** When a refused statement ends the server transaction (READY says
  none is open), the app stops counting the earlier staged changes, turns autocommit back
  on, and says so: "The server rolled back this connection's transaction, so the 1
  change(s) staged before it were not written either. Refresh the grids and make them
  again." Commit edits then says "Nothing is staged." This is checked by S2c.
- **The lock message.** A `lock exists` refusal now reads "Another user is changing this
  table and has not committed yet, so it is locked until they commit or roll back. Nothing
  staged; try again after that.", followed by the server's text.

## What the owner may want to decide (no code without a go)

1. **One app's open edit locks the table for everyone.** This is ruled behaviour (OW3), but
   in a GUI it means a user who stages one cell and goes to lunch blocks every other app's
   edits on that table. Options are:
   - record-level writer locks (parked in OW3 5.3; engine-core);
   - the app commits each cell at once unless the user asks for a batch;
   - a staged-edit timeout.
2. **No "who holds it".** The refusal does not name the lock owner. `LOCK WHO` exists in
   the CLI (WM-6), but XWP has no way to ask.
3. **No push refresh.** Another app's committed change shows only on the next re-read (tab
   change, an edit, Commit). The Metadata page shows new row counts only on Refresh. That
   is by design (pull, 9f); a server notice channel would be new protocol.

## Side observation

The CLI expression engine has no `IIF()`: `? IIF(.T., "T", "F")` gives "function
evaluation failed". The SEEK check prints markers instead. VFP has `IIF()`, so this may be
worth a dev-queue row.

## NOT CLAIMED

- The apps were not clicked through by a script (no UI driver in the container); the
  scenarios drive the apps' own data layer.
- Two **processes** writing the folder directly (CLI + server) are covered by the ODBC
  probes `lock.cli-replace-refused` / `lock.cli-holds-odbc-refused`, not re-run here.
