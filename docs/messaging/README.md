# docs/messaging -- what is authored, what is generated, and what makes it

Owner ruling 2026-12-04: this lane is SPLIT. The authored part is tracked; the
generated part is ignored, "BUT the processes that PRODUCE generated parts need
to be documented". This file and `GENERATED_OUTPUTS_MANIFEST.csv` are that
documentation. The lane has been dormant since 2026-06-25 (every file is dated
May or June 2026).

## Tracked (authored)

| what | where |
| --- | --- |
| lane record: phase documents, schemas, savepoint and apply journals | the `*.md` at this level |
| contracts | `contracts/` |
| source patches proposed by the lane | `patches/` |
| DotScript proofs and promotion sequences, run by hand | `scripts/*.dts` |
| the deliverable-D active apply ledger (its producer was never committed) | `active/` |
| this file, and the producer manifest | `README.md`, `GENERATED_OUTPUTS_MANIFEST.csv` |

The journals (`MESSAGE_CATALOG_SAVEPOINT_JOURNAL.md` and friends) are appended
by `tools/messaging/append_messaging_savepoint*.py`, but they are the lane's
record of decisions, so they are tracked like prose.

## Ignored (generated) -- and what produces each

Measured 2026-12-04 by `tools/messaging/build_generated_outputs_manifest.py`.

| folder | files | size | producer |
| --- | ---: | ---: | --- |
| `reports/` | 2,325 | 16.3 MB | phase scripts in `tools/messaging/*.py` (`review_*`, `validate_*`, `plan_*`, `stage_*`, `package_*`, ...), one per step; most name their output path literally |
| `apply/` | 1,258 | 13.7 MB | phase-22AE apply/staging/review packages, one folder per step, written by the matching `tools/messaging/*phase22ae_6_5_10*` script |
| `backups/` | 1,139 | 376.7 MB | pre-mutation copies taken by each repair/apply script before it writes (`MSG-<id>_..._BACKUP_<UTC stamp>/`) |
| `candidates/` | 57 | 268.8 MB | candidate DBF/CDX/LMDB rebuilds (phases 10-16X), built by the phase scripts and the `.dts` under each candidate's own `scripts/` |
| `sandbox/` | 140 | 0.8 MB | isolated write proofs from `scripts/MESSAGE_CATALOG_PHASE22AE_6_*_SANDBOX_*.dts` |
| `runlog/` | 51 | 0.1 MB | per-run logs written by the phase scripts |

To find the producer of one file, look its path up in
`GENERATED_OUTPUTS_MANIFEST.csv` (`path, bytes, sha256, method, producer`).
`method` says how strong the link is:

- `path` -- the script names the file's full path. Firm.
- `basename` -- the script names the file name. Usually firm; weak for common
  names such as `README.md` or `SUMMARY.json`, where several scripts match.
- `folder` -- the script names the run folder (timestamp stripped). The folder
  is that script's output; the file is one of its members.
- `none` -- **no tracked script names it.** Spot-checked on 10EA-B:
  `git log --all -S` finds no script that ever did. See below.

To regenerate, run the producer from the clone root. 547 of the 548 Python producers take `--repo-root .`;
read the script's argparse block first, because many of them MUTATE catalog
tables and were written to run once behind an authorization gate.

## Orphans: 731 generated files with no producer

731 files, 12.6 MB -- `apply/` 440, `reports/` 275, `backups/` 15, `active/` 1 -- carry
`method=none`. They are the outputs of phases 22AE.6.5.10DS-B through 10GS-B,
whose scripts were run and never committed. They cannot be regenerated.

**FROZEN RECORDS, TRACKED (owner ruling 2026-12-04, "do it").** The 715 under
`reports/` (275) and `apply/` (440), about 3 MB, are force-added despite the
folder ignore rules, because they are the only record of what those steps did.
Treat them as evidence: they have no producer, nothing regenerates them, and
they must not be edited -- several are hash ledgers (`*_CMDHELPCHK_HASHES_*.csv`)
whose content is what the hashes describe. `check_house_style.py` lists both
folders as output for the same reason, so their em-dashes stay as written. A
new file in either folder is still ignored; only these are tracked. The one under
`active/` is tracked with the authored set. The 15 under `backups/` (9.5 MB,
pre-change copies of the help memo files and the `help_generator` package) stay
ignored, and the complete set is preserved in the
owner's backup: `E:\backup\ccode_docs_messaging_20261204` (all 5,296 files,
copied 2026-12-04, zero failures). Whether to track them instead is an open
owner decision (OI-036).

## Re-deriving this file's numbers

```powershell
cd D:\code\ccode
python tools/messaging/build_generated_outputs_manifest.py
```

Add `--no-hash` for a fast run; the default also writes sha256 per file, which
is what lets a restored backup be checked against this manifest.
