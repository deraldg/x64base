# User manual proofs

These are the runtime proof scripts for the user manual pages. Owner ruling
2026-12-06: a user-manual workflow is published only once it is
runtime-proven (M3 in `DOTTALKPP_MANUAL_MATURITY_MODEL_V1.md`), and the page
then carries purpose, syntax, example, readback, caveats and proof (M4). This
folder is tracked on purpose, so that a page can cite its proof. The
developer proofs folder, `docs/manuals/developer/proofs/`, is gitignored.

## Run

Run the scripts in the order below. Each runs as its own process, from the
data root. This is the same setup `datarun.ps1` gives. The proof is the full
console capture. Since c53e59e04 `DOTSCRIPT ... OUT` captures full output; the
console capture stays the proof because it also records startup.

The committed captures were taken on 2026-12-24 on the v1.4.0-beta release
package (beta 1.e, b82e4015), through `start.ps1 --script <file>` from the
unzipped folder. `start.ps1` starts the exe from the package's `data\`, so the
`tmp/userproof` paths resolve under the package's `data\`.

Release package:

```powershell
cd <unzipped x64base-v1.4.0-beta-windows-x64 folder>
foreach ($n in 'user_quickstart_v1','user_first_table_v1','user_change_delete_v1','user_index_order_v1','user_known_issues_v1') { .\start.ps1 --script D:\code\ccode\docs\manuals\user\proofs\$n.dts *> <scratch>\$n.console.txt }
```

Development tree:

```powershell
cd D:\code\ccode\dottalkpp\data
foreach ($n in 'user_quickstart_v1','user_first_table_v1','user_change_delete_v1','user_index_order_v1','user_known_issues_v1') { cmd /c "..\bin\dottalkpp.exe --script D:\code\ccode\docs\manuals\user\proofs\$n.dts > D:\code\ccode\docs\manuals\user\proofs\$n.console.txt 2>&1" }
```

- **`user_quickstart_v1`** only reads the x64 sample lane (DO X64). Opening
  the lane touches the mtime of the LMDB `data.mdb`, but no records change.
- **The other three** work on the scratch table `USR_GS_V1` under
  `dottalkpp\data\tmp\userproof\` (gitignored). `user_first_table_v1` erases
  and recreates the table, so a rerun starts from the same state.
- **`user_known_issues_v1`** erases and recreates its own scratch table
  `USR_KI_V1` there. Its KI-5 block writes the DOTSCRIPT OUT file to an
  absolute path; for the committed captures that was a scratch path, and
  `user_known_issues_ki5_out.txt` in this folder is the committed reference
  copy. Point the OUT path at scratch when you rerun it.
- **Console differences between runs:** `init.ini` prints a random verse, so
  two captures are never byte-identical. Compare from the `START` marker on.

| Script | Page | Proves |
| --- | --- | --- |
| `user_quickstart_v1.dts` | getting-started | VERSION, HELP, DO X64, WORKSPACE OPEN DBF CDX, SELECT, STATUS, SET ORDER TO TAG, SMARTLIST, SEEK, COUNT FOR, LOCATE / CONTINUE under an order |
| `user_first_table_v1.dts` | getting-started, core-commands | SET PATH, ERASE TABLE, CREATE X64, STRUCT, APPEND, REPLACE, LIST ALL, COUNT, GO, SKIP, DISPLAY, LIST NEXT, LOCATE / CONTINUE, LIST FOR, SEEK field, CLOSE, USE |
| `user_change_delete_v1.dts` | core-commands | REPLACE, DELETE, LIST DELETED, COUNT DELETED, RECALL ALL, DELETE FOR, SET DELETED, PACK |
| `user_index_order_v1.dts` | indexes-and-orders | INDEX ON ... TAG, INDEX STATUS, CDX TAGS, SET ORDER TO TAG, SEEK, SET ORDER TO 0, reattach on reopen |
| `user_index_engine_v1.dts` | indexes-and-orders | CNX CREATE, ADDTAG, REBUILD, SET INDEXENGINE, SET CNX, edits under a CNX order, a MiniDB that carries its order and engine, a stale CDX order in RAM and REINDEX CDX, INDEXBENCH and IDXBENCH. Linux cloud run 2026-12-22, development cc28bb81. Create `data/tmp/userproof/workspaces` first: the MiniDB is saved to a scratch catalog there. Run with `DOTTALK_INDEX_TRACE=0` and `DOTTALK_APPEND_TRACE=0` for a readable capture |
| `user_known_issues_v1.dts` | troubleshooting | green check for KI-1..KI-7 after c53e59e04 |
| `user_install_release_v1.dts` | install | release zip: hash check, unzip, start.ps1 -FirstRun, Anderson check |
| `user_install_startcmd_v1.dts` | install | release zip through `start.cmd`: the index build by hand, CLOSE ALL, Anderson check. Run it in a freshly unzipped copy |
| (no .dts; console only) `user_install_source_v1.console.txt` | install | clean clone of main, pro-md configure and build, databuild -Yes, datarun quickstart |
| `user_pydottalk_read_v1.py` (run by `user_pydottalk_read_v1.ps1`) | pydottalk | import with only `build-pydottalk\python` on `sys.path` (`python -I`), version, open, fields, record count, first 3 records, skip-driven loop (eof() stays False), close; on a scratch copy of HEAD's `dbf/x32/STUDENTS.dbf`. Red: `user_pydottalk_import_RED.console.txt` (module not on path; Python 3.11) |
| `user_bbs_v1.dts` | bbs | USER STORE, WHOAMI, BBS BOARDS, READ LAST 3, POST, READ LAST 1, LOGOUT. Owner run 2026-12-07 (log in at the prompt, then DOTSCRIPT ... OUT, in a temp root): `user_bbs_v1.console.txt`, post #67 and its readback. Red: `user_bbs_v1_unauth_RED.console.txt` (POST refused without login) |
| `user_lms_connectors_v1.dts` | lms-connectors | CANVAS SITE, STATUS, PROBE, COURSES, PULL, SQLSEL over CNVCOURSE and CNVGRADE; MOODLE SITE, PROBE, PULL, SQLSEL over MDLGRADE; refusals (non-loopback http SITE, access_token in CALL, inline TOKEN SET). Linux cloud run 2026-12-13 (owner bootstrap login, then DOTSCRIPT), CANVAS against the fixture server, MOODLE against the moodle-docker sandbox: `user_lms_connectors_v1.console.txt`. Red: `user_lms_connectors_v1_netoff_RED.console.txt` (network switches off: every network verb refuses) |
| `user_m365_v1.dts` | m365 | M365 STATUS, AUTH (browser and DEVICE), ME, LIST CAL, MAIL and FILES, INTO with SQLSEL over the tables, SEND, two refusals, LOGOUT. Linux cloud run 2026-12-28 PT (owner bootstrap login, then DOTSCRIPT) against `dottalkpp/tools/m365/fake_graph.py`, which also stands in for the sign-in helper: `user_m365_v1.console.txt`. The browser sign-in itself is proven by `dottalkpp/tools/m365/test_m365_token.py`. Red: `user_m365_v1_netoff_RED.console.txt` (network switch off) |

A capture is evidence only for the build that wrote it. After an engine
change, rerun the scripts and compare before you update a page.

## TALK on Android (capture only)

`user_talk_android_v1.console.txt` is a console capture, not a script in the
run order above: it needs a phone, an Ollama server and, for route B, an SSH
tunnel from a PC, so it cannot run from this folder. It backs
[`../talk-on-android.md`](../talk-on-android.md) at M3. A scripted run is owed.
