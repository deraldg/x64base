# Views saved in a workspace -- scope, V1

- Status: APPROVED 2026-12-22 PT, V-a to V-i as recommended (owner card: "Yes,
  save in the workspace"). All four steps built 2026-12-22 PT.
- Item: DQ-0263. Lane: AIF-120 (workspaces and minidbs).
- Owner, 2026-12-22 PT: a saved workspace holds "not the contents (that IS the
  minidb) but the metadata. I can also save the relations, it's just another
  item to add the sql formula with it"; "go" for this scope; "we reserve
  workview for something cool -- maybe an actual viewer".

## What it is

A view is a SELECT saved under a name. It holds no rows. Each time it is used,
it runs against the tables as they are then. It is saved as one more line in
the workspace file, beside the tables, indexes and relations.

    VIEW ADD AVAIL AS SELECT s.Item_ID, s.Qty_OnHand - s.Qty_Committed AS Available FROM CASCADE_Stock_Levels s
    SQLSEL SELECT * FROM AVAIL WHERE Available < 10
    WORKSPACE SAVE stock

## What already exists (measured 2026-12-22 PT, Linux, development 907bd2b)

| Need | Already there |
| --- | --- |
| Run a named SELECT and read it like a table | `SQLSEL WITH name AS (SELECT ...)`: filtered, joined to a table and read by another WITH name, all three run |
| A place to save it | the workspace file; `RELATION` and `KEY` lines are the pattern |
| Carry it in a minidb | a minidb embeds the workspace text |
| Say what columns it returns | `DESCRIBE SQLSEL` (it does not accept WITH yet) |
| A saved view | nothing. `CREATE VIEW` and `CREATE SQL VIEW` appear only in the FoxPro reference catalog |

Two facts shape the design:

- **An older engine loads the new file and says so** (`Unknown line (ignored)`).
  If it then saves the workspace again, the view is lost.
- **Cascade ERP's nine "views" are ordinary tables of copied rows.** They do not
  change when the tables under them do. Run as live SELECTs, six of the nine
  work today and return the stored row counts. Two need the SQLite function
  `julianday`; one (`v_Three_Way_Match`) uses columns outside its GROUP BY,
  which SQLSEL refuses.

Outside: SQL's `CREATE VIEW`; SQLite and PostgreSQL store the text in the
database's own catalog; Visual FoxPro stored views in the database container.

## Choices (all approved 2026-12-22 PT)

| | Choice | Ruling |
| --- | --- | --- |
| V-a | Name | `VIEW`, the SQL word. `WORKVIEW` stays reserved for a viewer |
| V-b | Commands | `VIEW ADD <name> AS SELECT ...`, `VIEW LIST`, `VIEW SHOW <name>`, `VIEW DROP <name>`. Reading one is a plain `SQLSEL SELECT` |
| V-c | Where it is saved | a `VIEW <name> AS <select>` line in the workspace file, in both kinds (DEFINITION and SESSION). No new file, no header version change |
| V-d | Scope | belongs to one workspace, like its relations. It reads the tables open there |
| V-e | Name clash | refused when a table of that name is open in the workspace; a table opened later under the same name wins, with a warning |
| V-f | When it is checked | `VIEW ADD` checks it is a single SELECT and warns when a table is not open; it is still saved |
| V-g | Changing data | read-only: INSERT, UPDATE and DELETE on a view are refused |
| V-h | A view that reads a view | allowed; a circle is refused by name |
| V-i | ODBC, JDBC and the server | not in the first version. They open a database folder, not a workspace, so they would not see views |

The cost of V-c and V-d: most databases keep views with the database, so every
program sees them. Ours would be seen only by a session that loaded the
workspace. Field rules were ruled per database for that reason. If ODBC should
see views later, a per-database list can be added beside this one.

## Steps, each its own PR

1. **VIEW commands and lookup.** SQLSEL finds a view name the way it finds a
   WITH name. A query that names no view runs as before. BUILT: `VIEW`
   (`src/cli/cmd_view.cpp`), spec `WORKSPACE_VIEWS`. A name is found through the
   current area's workspace, as a table is, so an empty current area finds
   neither.
2. **Save and load.** The workspace line, and a minidb that is loaded in RAM and
   answers from its packed tables. BUILT: the `VIEW` line in
   `workspace_save_to_string` and its branch in `workspace_load_from_stream`
   (`src/cli/cmd_workspace.cpp`), spec `WORKSPACE_VIEWS_SAVE`. Like relations,
   only the current workspace's views are written, not a nested workspace's.
3. **Proof on Cascade ERP.** The six views that run today, live, compared row by
   row with the stored copies. The stored tables stay as they are. BUILT:
   `systems/cascade_erp/scripts/cascade_erp_views.dts`, spec `CASCADE_VIEWS`.
   Five of the six are equal, both ways. `v_Work_Order_Status` differs in two of
   its six rows: the live view gives NULL where a work order has no sales order,
   as SQLite does, and the stored copy has a blank.
4. **DESCRIBE a view**, so a form or grid can use it. BUILT: `DESCRIBE VIEW
   <name>` and `DESCRIBE <name>` (`src/cli/cmd_describe.cpp`), and views inside
   `DESCRIBE SQLSEL` (`src/cli/describe_query.cpp`), spec `DESCRIBE_VIEW`.
5. **A view on a screen.** BUILT (2026-12-24): a grid with a `View` runs its
   SELECT at every read (`AIF120_DESIGN_TABLE_CONTRACT_V1.md` section 10d). The
   Cascade app's six live reports use the lines of step 3. The app holds the
   SELECT in its own document, so V-i stands: the server still knows no views.

Each step ships a regression spec with a control that must fail. A new command
also needs the command catalog rebuild (DQ-0096).

## Not in this scope

Saved copies of a view's rows, views with parameters, editing through a view,
the WORKVIEW viewer, and views in the server or drivers.

## What could go wrong

- A view name silently hiding a table: V-e, with a test for each order.
- A slow SELECT hidden behind a short name: the engine already prints each WITH
  it ran and its row count; views print the same line.
- Losing views by saving with an older engine: stated in the manual page.
