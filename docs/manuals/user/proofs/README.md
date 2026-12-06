# User manual proofs

These are the runtime proof scripts for the user manual pages. Owner ruling
2026-12-06: a user-manual workflow is published only once it is
runtime-proven (M3 in `DOTTALKPP_MANUAL_MATURITY_MODEL_V1.md`), and the page
then carries purpose, syntax, example, readback, caveats and proof (M4). This
folder is tracked on purpose, so that a page can cite its proof. The
developer proofs folder, `docs/manuals/developer/proofs/`, is gitignored.

## Run

Run the scripts in the order below. Each runs as its own process, from the
data root, with the trace lines off. This is the same setup `datarun.ps1`
gives. The proof is the full console capture.
`DOTSCRIPT ... OUT` is partial (KI-5), so it is not used.

```powershell
cd D:\code\ccode\dottalkpp\data
$env:DOTTALK_APPEND_TRACE = '0'
$env:DOTTALK_INDEX_TRACE = '0'
foreach ($n in 'user_quickstart_v1','user_first_table_v1','user_change_delete_v1','user_index_order_v1') { cmd /c "..\bin\dottalkpp.exe --script D:\code\ccode\docs\manuals\user\proofs\$n.dts > D:\code\ccode\docs\manuals\user\proofs\$n.console.txt 2>&1" }
```

- **`user_quickstart_v1`** only reads the x64 sample lane (DO X64). Opening
  the lane touches the mtime of the LMDB `data.mdb`, but no records change.
- **The other three** work on the scratch table `USR_GS_V1` under
  `dottalkpp\data\tmp\userproof\` (gitignored). `user_first_table_v1` erases
  and recreates the table, so a rerun starts from the same state.
- **Console differences between runs:** `init.ini` prints a random verse, so
  two captures are never byte-identical. Compare from the `START` marker on.

| Script | Page | Proves |
| --- | --- | --- |
| `user_quickstart_v1.dts` | getting-started | VERSION, HELP, DO X64, WORKSPACE OPEN DBF CDX, SELECT, STATUS, SET ORDER TO TAG, SMARTLIST, SEEK, COUNT FOR, LOCATE / CONTINUE FOR |
| `user_first_table_v1.dts` | getting-started, core-commands | SET PATH, ERASE TABLE, CREATE X64, STRUCT, APPEND, REPLACE, LIST ALL, COUNT, GO, SKIP, DISPLAY, LOCATE / CONTINUE FOR, LIST FOR, SEEK field, CLOSE, USE |
| `user_change_delete_v1.dts` | core-commands | REPLACE, DELETE, LIST DELETED, COUNT DELETED, RECALL ALL, DELETE FOR, SET DELETED, PACK |
| `user_index_order_v1.dts` | indexes-and-orders | CDX CREATE / ADDTAG / TAGS, BUILDLMDB, SET ORDER TO TAG, SEEK, SET ORDER TO 0, reattach on reopen |
| `user_known_issues_v1.dts` | troubleshooting | KI-1..KI-7 reproduction; fix check after engine fixes. |

A capture is evidence only for the build that wrote it. After an engine
change, rerun the scripts and compare before you update a page.
