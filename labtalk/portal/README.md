# LabTalk Portal

P0 local campus launcher for LabTalk.

Run from this workspace with:

```powershell
python -m pip install -r .\labtalk\requirements.txt
python .\labtalk\portal\labtalk_portal.py
```

Current behavior:

- Docs includes native Data Dictionary recipes and a current dictionary report.
  The report is selected through `registries/current_ddict_feed.json` and labeled
  as a candidate. A development checkout with the source catalog requires full
  source freshness; a clean clone without that ignored catalog is explicitly
  `SNAPSHOT_ONLY`. Missing memos and relationship diagnostics remain visible;
  stale development snapshots do not open.
- reads `registries/portal.yaml`
- reads referenced LabTalk registries
- shows Docs, Apps, Labs, Lessons, Concepts, Proofs, and Runtime sections
- includes a reserved LMS section with a local Moodle-candidate communications pipe
- opens files/directories with the system default handler
- opens a generated diagram's registered `derived_from` source artifact with a
  dedicated one-click action
- runs registered DotTalk++ scripts and commands
- launches registered repo-level PowerShell app launchers
- launches registered WSL build/runtime entry points
- captures transcripts under `proofs/runs`
- audits the portal as a collection of pinned truths and writes Markdown/JSON
  reports under `reports/portal`

Headless proof run:

```powershell
python .\labtalk\portal\labtalk_portal.py --run-item runtime.database_literacy_starter
```

Reserved LMS pipe status:

```powershell
python .\labtalk\portal\labtalk_portal.py --run-item lms.pipe.status
```

This status check is local-only. It reads the outbox and never contacts Moodle.

Truth audit:

```powershell
python .\labtalk\portal\labtalk_portal.py --audit-write
```

The audit checks registry sections, duplicate item IDs, runnable items, proof
records, LabTalk document paths, and the pinned x64base.com SelfDoc/SDLC
publication pages. It also validates every non-grandfathered AI-authored session
closeout against `registries/ai_report_audit.yaml`, including agent identity,
task/chat provenance, registered project/root, git baseline, authorization
scope, report path, and report-ID uniqueness.

Strict AI closeout audit only:

```powershell
python .\labtalk\ai_portal\audit_trail.py
```

DotScript output acceptance:

- registered `dottalk_script` runs reject unknown commands, missing scripts,
  transcript-open failures, and nesting-limit failures even when the runtime
  process returns zero;
- registry items may require proof markers with `required_output_patterns` and
  reject task-specific failures with `reject_output_patterns`;
- the proof transcript records both the runtime process code and the portal's
  output-acceptance decision;
- an intentional negative test must explicitly set
  `use_default_dotscript_reject_patterns: false`.

Runtime path configuration:

```text
labtalk.local.example.yaml
```

Copy it to `labtalk.local.yaml` for machine-local overrides. Relative
`dottalkpp_exe` and `dottalkpp_workdir` values resolve from the repository
root. The checked-in example is deliberately checkout-relative so development,
staging, and public clones cannot silently call one another's runtime.

Text size and font:

- View menu, or Ctrl+= / Ctrl+- / Ctrl+0 (larger, smaller, reset), plus a
  text size list and font lists.
- The choice is the ONE shared setting for all house GUIs
  (`docs/contracts/X64BASE_UI_TEXT_SETTINGS_V1.md`), read through
  `gui/shared/ui_text_settings.py` and saved per user in
  `%LOCALAPPDATA%\x64base\ui\text_size.json`, so the Cascade ERP browser and
  the Workbench use the same size.

Registry path policy:

- `portal.yaml` uses repo-relative paths
- PowerShell launchers resolve from the repo root through `..`
- WSL launchers resolve through repo-relative shell scripts so the same entries
  work from `D:\code\ccode`, `C:\x64base`, or another checkout

Launcher tabs (`portal.launchers` and `portal.launchers.*`, in menu order).
Every script is tracked in git (`tests/test_launcher_paths_tracked.py`), and
every tracked root script whose `@dottalk.file` banner says `layer: launcher`
is in a tab or in `launcher_exclusions` with a reason
(`tests/test_root_launchers_registered.py`), so a new root launcher fails the
portal tests until it is added. An item's optional `arguments:` list is passed
to the script, one argv entry per value (`tests/test_launcher_arguments.py`).

**Launchers - apps** (`portal.launchers`)

| Label | Script | Arguments | Kind |
| --- | --- | --- | --- |
| DotTalk++ CLI | `datarun.ps1` | - | PowerShell |
| ArcticTalk Workbench GUI (UIDEF) | `arctictalk_workbench.run.ps1` | - | PowerShell |
| Cascade ERP sample app (generated UIDEF, edits a copy) | `cascade_app.run.ps1` | - | PowerShell |
| Student app (a row in HOUSE_Apps, edits a copy) | `house_app.run.ps1` | `students` | PowerShell |
| Pseudo-SAP ERP sample app (generated UIDEF, edits a copy) | `house_app.run.ps1` | `sap` | PowerShell |
| Students, a FoxPro form (a row in HOUSE_Apps, edits a copy) | `house_app.run.ps1` | `foxpro` | PowerShell |
| ArcticTalk Turbo Vision TUI (TVISION) | `tvision.run.ps1` | - | PowerShell |
| DotTalk command window (FOXTUI) | `foxtui.run.ps1` | - | PowerShell |
| ArcticTalk Tk GUI | `tk.run.ps1` | - | PowerShell |
| ArcticTalk Tk GUI (WSL) | `tk.run.sh` | - | WSL |
| ERP Runtime | `run-erp.ps1` | - | PowerShell |
| BibleTalk Runtime | `run-bible.ps1` | - | PowerShell |
| DotTalk++ Workbench GUI beta 1.b (frozen) | `run-wb.ps1` | - | PowerShell |
| ArcticTalk Runtime | `arctictalk.datarun.ps1` | - | PowerShell |
| ArcticTalk Runtime (WSL) | `arctictalk.datarun.sh` | - | WSL |
| Artic Runtime Alias (WSL) | `artic.datarun.sh` | - | WSL |
| PyDotTalk | `run-pydottalk.ps1` | - | PowerShell |
| PyDotTalk import check (is the module built?) | `pydottalk.ps1` | - | PowerShell |
| pycrud GUI + API | `run-pycrud.ps1` | - | PowerShell |
| WSL DotTalk++ CLI | `datarun_wsl.sh` | - | WSL |
| WSL DotTalk++ Runtime | `wslrun.sh` | - | WSL |

**Launchers - sync and queues** (`portal.launchers.sync`)

| Label | Script | Arguments | Kind |
| --- | --- | --- | --- |
| Sync development - dry run (changes nothing) | `Sync-Development.ps1` | `-DryRun` | PowerShell |
| Sync development (after merging a lane PR) | `Sync-Development.ps1` | - | PowerShell |
| Sync set-aside - dry run (when Sync stops on "different" paths) | `Sync-SetAside.ps1` | `-DryRun` | PowerShell |
| Sync set-aside (back up, stash those files, sync, re-apply) | `Sync-SetAside.ps1` | - | PowerShell |
| PR queue - the one PR to merge next | `PR-Queue.ps1` | `-Next` | PowerShell |
| PR queue - whole queue | `PR-Queue.ps1` | - | PowerShell |
| Dev queue - the one item to pick up next | `Dev-Queue.ps1` | `-Next` | PowerShell |
| Dev queue - whole queue | `Dev-Queue.ps1` | - | PowerShell |
| x64de front door (house processes and their steps) | `x64de.ps1` | - | PowerShell |
| x64de - every root script with its banner status | `x64de.ps1` | `scripts` | PowerShell |
| x64de - registry check | `x64de.ps1` | `check` | PowerShell |

**Launchers - servers** (`portal.launchers.servers`)

| Label | Script | Arguments | Kind |
| --- | --- | --- | --- |
| Campus services status (all services, changes nothing) | `campus.ps1` | `status` | PowerShell |
| BBS daemon - status | `start_dtbbsd.ps1` | `status` | PowerShell |
| BBS daemon - start (elevated) | `start_dtbbsd.ps1` | `start` | PowerShell |
| BBS daemon - stop (elevated) | `start_dtbbsd.ps1` | `stop` | PowerShell |
| BBS daemon - restart (elevated; puts a new build live) | `start_dtbbsd.ps1` | `restart` | PowerShell |
| SQL server (x64base_sqld) - status | `start_sqld.ps1` | `status` | PowerShell |
| SQL server (x64base_sqld) - start | `start_sqld.ps1` | `start` | PowerShell |
| SQL server (x64base_sqld) - stop | `start_sqld.ps1` | `stop` | PowerShell |
| SQL server (x64base_sqld) - restart (puts a new build live) | `start_sqld.ps1` | `restart` | PowerShell |
| House Ollama - status | `tools/ollama/start_house_ollama.ps1` | `-Action Status` | PowerShell |
| House Ollama - start (WSL, local only) | `tools/ollama/start_house_ollama.ps1` | `-Action Start -Target wsl` | PowerShell |
| House Ollama - stop | `tools/ollama/start_house_ollama.ps1` | `-Action Stop` | PowerShell |
| AI views + maintenance console (:3000) | `start-ai.ps1` | - | PowerShell |
| x64base.com dev site (localhost:3000; needs D:\dev\x64base-site) | `start-localhost.ps1` | - | PowerShell |

**Launchers - build** (`portal.launchers.build`)

| Label | Script | Arguments | Kind |
| --- | --- | --- | --- |
| Build DotTalk++ (Release) | `build.ps1` | `-Config Release` | PowerShell |
| Build pydottalk | `build_pydottalk.ps1` | - | PowerShell |
| Rebuild the house venv (.venv312) | `make_venv.ps1` | - | PowerShell |
| Build every target, then check HELP (slow) | `build_help.ps1` | - | PowerShell |
| WSL Build DotTalk++ | `wsl_build_dottalkpp.sh` | - | WSL |

Left out on purpose (`launcher_exclusions` in `portal.yaml`):

| Script | Reason |
| --- | --- |
| `launch_portal.ps1` | starts this portal itself |
| `launch-common.ps1` | shared functions dot-sourced by the other launchers, not run on its own |
| `run-cli.ps1` | second CLI entry beside datarun.ps1 (launcher.cli) |
| `wb.run.ps1` | alias for arctictalk_workbench.run.ps1 (launcher.arctictalk_workbench) |
| `AIFgen.ps1` | allocates an AIF number and needs arguments typed at the prompt |

All paths are relative to the repository root. Aliases that only forward to
another launcher still exist for the command line but are not listed twice in
the menu; they are in the exclusions table above.

Binding note:

- `run-pydottalk.ps1` expects the LabTalk/pydottalk lane to be built first.
- Canonical Windows bindings build root: `D:\code\ccode\build-labtalk`
- Canonical launcher/build entrypoint: `D:\code\ccode\labtalk\aops\build-labtalk.ps1`

These are interactive launchers. The portal starts them as external PowerShell
(pwsh, PowerShell 7, when it is on PATH; Windows PowerShell 5.1 only as the
fallback or when `tools.powershell` in `labtalk.local.yaml` names it)
(`-NoExit`, so the window stays open with the script's output) or WSL processes
instead of trying to capture them as short proof runs. BBS daemon start, stop
and restart need an elevated shell: start the portal as administrator for
those, or run `.\start_dtbbsd.ps1 <verb>` from an elevated prompt. Status
entries work from any shell.
