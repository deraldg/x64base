# Move the Workbench's table views onto the shared data grids (plan v1)

Status: APPROVED. Owner "go" 2026-12-19 12:15 AM PT on rulings W1-W5 as recommended
(section 9). Phase 0 = DQ-0128 (PR 508), filter gap DQ-0129 (PR 509), phase 1 = DQ-0131,
phase 2 = DQ-0132, phase 3 = DQ-0133.
Phase 3 RULED 2026-12-19 8:10 AM PT (owner accepted the recommendation "skip it, flip
the default"): the Workbench keeps its own edit buttons, since its edits already write
through the shared path (stage_field_edit, TABLE buffer, COMMIT/ROLLBACK). DQ-0133 =
make the shared Table grid the default; the old grid stays behind `--old-table-grid`
or `X64BASE_WB_SHARED_GRID=0` for one beta (W2). Merge only after the Grimwood check.
Measured on D:\code\ccode at development e613df730 (PR 503 merge), 2026-12-19 PT.
Thread: "Move the Workbench onto the shared data grids".

## 1. What we are doing, in plain words

The house GUI (the generated ArcticTalk Workbench) and the Cascade sample app
already start the same way: a UIDEF design table, the same generator
(uidef_wx.py), the same session library, text-size reader and build rules.
They differ in how a grid gets its rows:

- The Cascade app's grids are declared in the document and fill themselves
  through the data seam (gui/uidef/uidef_data.hpp, `uidef::data::Provider` and
  `Cursor`), with captions and widths from DESCRIBE, drill-down to child tabs,
  staged edits, add and delete row, and local or server mode.
- The Workbench fills every list by hand (wx_workbench.cpp, 2,806 lines).

The goal is to keep the Workbench as the house app and move its table views
onto the same grid code, one page at a time, so both apps behave the same and
fixes land once.

## 2. A correction to the earlier estimate

The coordinator's summary said "about 2,800 lines of hand-written list code".
Measured, that is the whole file, and most of it is not table code:

| Part of wx_workbench.cpp | Lines (approx.) |
|---|---|
| Smoke-test drivers (--live/--browse/--edit/--save/... -smoke) | 757 |
| Table page (browse, record view, edit, record tools) | 256 |
| Catalog, live session, navigator, images, paths, metadata, dialogs, polling | the rest (~1,800) |

So the honest gain is about 250 to 400 lines removed plus one shared grid
behaviour (DESCRIBE, fit, text size, drill, add/delete row), not 2,800 lines.
Most Workbench panes show session state, not table rows, and stay hand-written.

## 3. Prior art (house rule: what already exists for each step)

| Step | What already exists |
|---|---|
| Declared grids | uidef_wx.py `--stream` / `--edit`; author_cascade.py; BINDING `alias.*`; SOURCE Alias/Table/Relation lines |
| Data seam | gui/uidef/uidef_data.hpp: Provider::cursor(spec, slot, anchor) already takes the slot at run time; describe(slot); edit_begin/stage/finish; row_add/row_delete; match_count |
| Providers | uidef_data_local.cpp (in-process, UI thread, shell_engine()); uidef_data_server.cpp (x64base_sqld over XWP) |
| Grid fill, drill, edit wiring | emitted as text by uidef_wx.py into each generated .cpp (uidef_fill_grid, uidef_drill, uidef_fill_pending, edit wire) |
| Workbench engine | workbench_session.hpp/.cpp: one private engine on its own worker thread; Requests in, SessionSnapshot futures out; TablePage carries DESCRIBE captions, fit widths, 100-row pages |
| Workbench table service | workbench_table.cpp (431 lines): pages via order_stream_display + filter::visible, staged edit, memo/image |
| DESCRIBE + FIT in grids | PR 275 / 279 (TableField caption/format/width, cli::fielddisp::fit) |
| Text size | gui/uidef/ui_text_settings (uidef_text::install, fit_list), PR 483-504 |
| Area-change ruling | R146 (docs/maintenance/AIF120_PAGER_AREA_BINDING_V1.md): a grid's structure is bound to the AREA and must be re-derived on area change |
| Tests | 10 uidef ctests (catalog, session, paths, metadata, images, table, save, memo_image, store_image, describe), workbench_m1_test.py, the Workbench --*-smoke modes, --metadata-smoke screenshots, D:\code\ccode\tmp\Check-HouseGUI-Windows.ps1 |
| Outside | data-bound grids over a provider interface (ADO.NET DataGridView + BindingSource, JDBC RowSet, Delphi TDataSource/TDBGrid): the screen binds to a source that can be re-pointed at run time |

## 4. Named gaps (the only new things to build)

- **G1. The grid code lives inside generated text.** uidef_fill_grid, drill and
  edit wiring are strings in uidef_wx.py, so hand-written code (the Workbench)
  cannot call them. Fix: lift them into one shared file
  (gui/uidef/uidef_grid.hpp/.cpp) that the generated code calls. Cascade output
  must behave the same.
- **G2. Run-time binding.** Stream grids are bound once, from SOURCE, when the
  app starts. The Workbench's Table page shows whatever table the user picks.
  The seam already takes a slot at run time; the shared grid needs a
  `rebind(slot)` that drops the old cursor and re-reads DESCRIBE (R146).
- **G3. Threading.** The Workbench's engine runs on its own worker and the UI
  never touches it; LocalProvider calls the engine on the UI thread. Fix: a
  third provider, `SessionProvider`, that answers the same seam by sending each
  call to the WorkbenchSession worker and waiting on its future. The seam was
  written message-shaped for a socket, so this fits without changing it.

## 5. Which Workbench views move, and which stay

| Page / view | UIDEF object | Shows | Plan |
|---|---|---|---|
| Live session > Table: row grid | TABLE_GRID | rows of the selected table | **Move** (phases 2-3) |
| Live session > Table: record view | FIELD_GRID | one record pivoted (field, type, value) | Stays a hand pivot, but reads through the same provider (describe + field_text) |
| Saved catalogs: workspace list | WORKSPACES | rows of WORKSPACES.dbf, with filter + "include superseded" | Candidate (phase 5, ruling W1) |
| Saved catalogs: Workspace / MINIDB contents / Saved definition | IDENTITY_V, MEMBERS_V, POSTURE_V | key/value facts about one catalog record | Stay |
| Live session: tree, Workspace, Tables, Engine response | LIVE_TREE, LIVE_WS_V, AREA_ROWS, LIVE_LOG_V | engine session state and transcript | Stay |
| Database images | IMG_LIST_V, IMG_INFO_V | minidb image tree | Stay |
| Paths and defaults | PATHS_ROWS | SET PATH state | Stay |
| Metadata | META_* grids | Data Dictionary graph (edges, not plain rows) | Stay for now; owned by the metadata viewer thread (PR 497) |

## 6. Phases

Each phase is its own PR to development, with the old path still working.

0. **Lift the grid runtime (G1).** Move fill/drill/edit/status helpers out of
   uidef_wx.py strings into gui/uidef/uidef_grid.cpp. Cascade app unchanged on
   screen. This edits files the Cascade thread owns, so it is done by that
   thread or handed to it as a reviewed PR (ruling W3).
1. **SessionProvider (G3).** uidef::data::Provider over WorkbenchSession, plus
   a unit test beside uidef_table_test (same fixture, same 100-row pages).
2. **Table page browse on the shared grid (G2), read-only.** TABLE_GRID becomes
   a shared grid that rebinds when the selected area changes. Paging, order,
   filter, show/hide deleted keep their buttons. Behind a switch (ruling W2).
3. **Edits and rows through the provider.** Edit value, commit, rollback,
   append, delete, recall, set NULL, memo/image go through the same seam calls
   the Cascade app uses; the record view reads through the provider.
4. **Related tables under the Table page (new feature, optional).** If the
   selected table has declared relations, its children appear as tabs below it,
   following the clicked row, like Cascade. Ruling W4.
5. **Workspace catalog list as a shared grid (optional).** Ruling W1.
6. **Retire the old Table page code** after a Grimwood PASS and one beta.

## 7. Tests for every phase

- Cloud: build arctictalk_workbench and cascade_app on Linux, run all uidef
  ctests (Workbench 10 + Cascade ones) and workbench_m1_test.py; run the
  Workbench --browse/--edit/--save/--memo-image/--store-image smokes under Xvfb
  with the shared grid on and off; Xvfb screenshots at 8, 14, 24, 32 pt.
- The --metadata-smoke screenshots must not change (the Metadata page is not
  touched).
- Cascade app: its screenshots before and after phase 0 must match.
- Grimwood: Check-HouseGUI-Windows.ps1 plus a check script that runs a COPY of
  the exe outside dottalkpp\bin, with LOCALAPPDATA pointed at a scratch folder
  (scratch text_size.json), never synthesizes keys or mouse input, drives the
  app only by its own smoke flags, and never runs while another Check-*.ps1
  (such as Check-C1A) is running.

## 8. Fallback

The old hand-filled Table page stays in the file until phase 6, behind a
switch. If the shared grid misbehaves on Windows, the switch puts the old page
back without a rebuild. Each phase is a separate PR, so any one can be reverted
alone.

## 9. Rulings for Derald

- **W1. Scope.** Recommend: the Table page only (phases 0-3), then decide on
  the catalog list and related tabs after you have used it. Option: include the
  catalog list now.
- **W2. Switch.** Recommend: keep the old path behind a switch for one beta
  (default = shared grid once Grimwood passes). Option: hard cut.
- **W3. Who lifts the grid runtime (phase 0).** Recommend: the Cascade app
  thread does it, since it owns uidef_wx.py and wx_host.cpp. Option: this
  thread writes it and the Cascade thread reviews.
- **W4. Related tables under the Table page.** Recommend: later, as a
  separate feature. Option: include it in phase 3.
- **W5. Server mode for the Workbench.** Not in this plan: most Workbench
  actions (images, catalogs, paths, scripts) are not grid calls, so the server
  provider would cover only the grids. Recommend: leave the Workbench
  in-process for now.
