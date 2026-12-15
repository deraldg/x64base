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

Registry path policy:

- `portal.yaml` uses repo-relative paths
- PowerShell launchers resolve from the repo root through `..`
- WSL launchers resolve through repo-relative shell scripts so the same entries
  work from `D:\code\ccode`, `C:\x64base`, or another checkout

Launcher section (`portal.launchers`, in menu order; every script is tracked
in git, and `tests/test_launcher_paths_tracked.py` fails if one is not):

| Label | Script | Kind |
| --- | --- | --- |
| DotTalk++ CLI | `datarun.ps1` | PowerShell |
| ArcticTalk Workbench GUI (UIDEF) | `arctictalk_workbench.run.ps1` | PowerShell |
| ArcticTalk Turbo Vision TUI (TVISION) | `tvision.run.ps1` | PowerShell |
| DotTalk command window (FOXTUI) | `foxtui.run.ps1` | PowerShell |
| ArcticTalk Tk GUI | `tk.run.ps1` | PowerShell |
| ArcticTalk Tk GUI (WSL) | `tk.run.sh` | WSL |
| ERP Runtime | `run-erp.ps1` | PowerShell |
| BibleTalk Runtime | `run-bible.ps1` | PowerShell |
| DotTalk++ Workbench GUI beta 1.b (reference until UIDEF M4) | `run-wb.ps1` | PowerShell |
| ArcticTalk Runtime | `arctictalk.datarun.ps1` | PowerShell |
| ArcticTalk Runtime (WSL) | `arctictalk.datarun.sh` | WSL |
| Artic Runtime Alias (WSL) | `artic.datarun.sh` | WSL |
| PyDotTalk | `run-pydottalk.ps1` | PowerShell |
| pycrud GUI + API | `run-pycrud.ps1` | PowerShell |
| WSL Build DotTalk++ | `wsl_build_dottalkpp.sh` | WSL |
| WSL DotTalk++ CLI | `datarun_wsl.sh` | WSL |
| WSL DotTalk++ Runtime | `wslrun.sh` | WSL |
| AI views + maintenance console (:3000) | `start-ai.ps1` | PowerShell |
| Campus services status | `campus.ps1` | PowerShell |
| x64base.com dev site (localhost:3000; needs D:\dev\x64base-site) | `start-localhost.ps1` | PowerShell |

All paths are relative to the repository root. Aliases that only forward to
another launcher (`wb.run.ps1` -> `run-wb.ps1`, `run-cli.ps1` beside
`datarun.ps1`) still exist for the command line but are not listed twice in
the menu.

Binding note:

- `run-pydottalk.ps1` expects the LabTalk/pydottalk lane to be built first.
- Canonical Windows bindings build root: `D:\code\ccode\build-labtalk`
- Canonical launcher/build entrypoint: `D:\code\ccode\labtalk\aops\build-labtalk.ps1`

These are interactive launchers. The portal starts them as external PowerShell
or WSL processes instead of trying to capture them as short proof runs.
