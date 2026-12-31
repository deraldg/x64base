# DEV-54 Backup and Restore

```yaml
page_id: DEV-54
title: Backup and Restore
status: DRAFT
review: PENDING
anchor: ANCHOR-BACKUP-RESTORE
last_verified: 2026-12-28
evidence_classes: [SOURCE, PROCESS]
related_lanes: [AIF-190, AIF-193, AIF-136]
related_chapters: [DEV-28, DEV-38, DEV-40, DEV-50]
summary: "How the project's own files are backed up, restored, tested and watched: the scripts, their file formats, the safety rules in them, and how to change them."
```

This chapter explains the code. To get a file back, or to read an alert, use
`docs/maintenance/BACKUP_AND_RESTORE_RUNBOOK_V1.md`. The decisions and the measurements are
in `docs/maintenance/BACKUP_DESIGN_RECORD_V1.md`.

It rests on reading the source on 2026-12-28 and on the tests named in section 7, which ran
on Linux. It covers the machine the project is developed on. **The engine itself has no
`BACKUP` command**: a user who wants a copy of a database closes it and copies its folder.

## 1. The map

Drawing: `labtalk/diagrams/backup_copies_v1.mmd`.

Two programs copy the same files in different ways, and a third party watches both.

| Part | Source | Started by |
| --- | --- | --- |
| Nightly backup | `tools/backup_tools/grimwood_backup.ps1` | task `x64base Grimwood Backup`, 9 PM |
| Catch-up of a cut-off night | the same, `-CatchUp` | task `x64base Backup Catch-up`, hourly |
| Rules for runs, pruning and links | `tools/backup_tools/backup_runs.psm1` | imported by the nightly script |
| Restore, and the monthly test | `tools/backup_tools/restore_backup.py` | a person; `PASS.BACKUP.RESTORE` |
| Versioned copies | `tools/backup_tools/versioned_backup.py` | tasks `x64base Versioned Backup` (hourly) and `x64base Versioned Copy` (1:30 AM) |
| Heartbeat | `tools/backup_tools/backup_heartbeat.py` | each of the above, when it finishes |
| Watcher | `watch.py`, in the private repository `x64base-backup` | GitHub, once a day |

None of them uses an AI.

## 2. The nightly backup

One run writes one folder, named `yyyyMMdd-HHmmss`, in this order:

| Step | Writes | Why there |
| --- | --- | --- |
| 0 | a warning when a scratch folder links to live data | a backup is needed most on such a night, so it goes on |
| 1 | `data.zip`, `appstate.zip` | the runtime data has no other copy. Git history also lives on GitHub |
| 2 | a commit of each tree's uncommitted work, under `refs/snapshots/` | made through a throwaway index, so no working tree and no shared index is touched |
| 3 | `git-<name>.bundle` for each repository | every branch, tag, stash and snapshot |
| 4 | `essential.zip`, `github.zip` | files outside git; pull requests and releases (AIF-190) |
| 5 | `MANIFEST.json` | sizes, SHA-256, commits and errors. Written last |
| 6 | copies in Dropbox and on E:, the code to the private repository, then pruning | |
| 7 | the heartbeat | only for a whole run whose data looks right |

**A run is whole** when `MANIFEST.json` is there, names `data.zip` and `git-ccode.bundle`,
and every file it names is on disk at its recorded size. The rule is written twice, in
`Test-RunComplete` (`backup_runs.psm1`) and `is_whole` (`restore_backup.py`). Change both.

Only whole runs count when old ones are dropped. A zip is written as `.part` and renamed, so
a file named `.zip` is finished.

The manifest's `status` covers the steps up to 5. The last line of the run's log has the
result of the copies too.

## 3. Restoring

`restore_backup.py` does four things in this order, and stops at the first that fails:

1. **Choose the target.** `safe_target` follows links first, then refuses any folder that is
   inside a live one, holds a live one, or is not empty. The live folders come from
   `tools/passes/live_links.py`, the same list the link check uses.
2. **Check the archive** against its SHA-256 before opening it.
3. **Extract**, refusing names that would leave the target. Reading a file to its end checks
   its CRC.
4. **Take what belongs together.** Asking for a `.dbf` brings the files beside it with the
   same name: its memo and its indexes.

A restored repository keeps everything from the bundle under `refs/backup/`, and its files
are checked out at the recorded commit without a branch. So nothing in it looks like a
branch somebody is working on.

### The monthly test

`check()` is a pass of the Pass Runner (DEV-40, AIF-193). It restores the newest whole
backup in full, then:

- compares each repository's commit with the manifest;
- opens the BBS, login and 25 other tables with `dottalkpp`, which reads every record, and
  compares each `COUNT` with the number in the table's header. The 25 differ from backup to
  backup;
- removes the folder it made, whatever the result.

It fails when anything differs, or when the newest whole backup is over 3 days old. It needs
free space of five times the size of the backup.

## 4. The versioned copies

`versioned_backup.py` runs restic, which cuts files into pieces, stores each piece once and
encrypts it. The script adds what restic does not decide by itself:

| Rule | Where |
| --- | --- |
| Copy whole folders and name only what to leave out | `versioned_excludes.txt` |
| Copy only the files directly in a folder, when asked | `loose`, listed again every hour, so a new file is not forgotten. `loose_files` applies the exclude list itself, by file name only: restic copies a file given by name even when the list names it |
| Hold the disk still while reading, so a table and its memo are from one instant | `frozen_view`: restic's `--use-fs-snapshot`, only when run as administrator |
| Copy from the first store to the others, so every place has the same history | `copy_to`: `restic copy`, into a store made with the same chunking |
| Notice a wipe | `vanished`: compares the last two copies; 1,000 files gone sets `hold.json` |
| Say when a drive with backups has under 15 GB free | `low_space`, at the start of each hourly run |
| Drop nothing while `hold.json` exists | `drop_old`; `release` removes the file |
| Group copies by machine, not by folder list | `forget --group-by host`, so adding a folder does not start a second history. `backup --group-by host` for the same reason: unchanged files are not read again |
| Read every store completely over 30 nights | `check --read-data-subset=n/30` |

`project_files.py` brings the files of the Claude project to the machine. The project cannot
reach the machine, so a weekly run there locks what is new (`openssl cms`, AES-256-GCM, for a
key that only the machine has) and pushes it to the private backup repository. `nightly`
fetches it. Nothing is deleted on the machine when it goes in the project. The branch shows
hashes, never file names.

A file that another program holds open can fail to copy. restic then ends with 3 and the
rest is saved. The script logs how many and goes on.

Files in `%LOCALAPPDATA%\x64base\backup`. None of them belongs in the repository:

| File | Holds |
| --- | --- |
| `versioned.json` | `store`, `copies`, `offline`, `folders`, `loose`, `watched`, `watched_not` |
| `hold.json` | exists while old copies are being kept |
| `project_files.json`, `project_files_key.pem` | where the project's files go and which packs have come; the key that opens them, which no backup holds |
| `alerts.json` | when each email subject was last sent, for the 20-hour limit |
| `versioned_<year-month>.log` | the log |

The password is in Windows Credential Manager, entry `x64base-backup-password`. The tests
use the variables `X64BASE_BACKUP_PASSWORD` and `X64BASE_BACKUP_HOME` instead.

## 5. The watcher

A machine that is off cannot say so. Each step that finishes writes its time to
`heartbeat.json`, on the branch `heartbeat` of the private repository. The file holds times
and nothing else:

| Key | Sent by | Allowed age |
| --- | --- | --- |
| `whole_run_utc` | the nightly backup | 26 hours |
| `versioned_utc` | the nightly copy to the other stores; the time is that of the newest hourly copy | 26 hours |
| `offline_utc` | the thumb drive copy | 10 days |
| `restore_test_utc` | the monthly test | 40 days |

`watch.py` opens an issue when a time is too old and closes it when a new one arrives.
Until the first heartbeat it looks at the name of the newest snapshot. A key that has never
been sent is not reported, except the first, so a new step is watched from its first run on.

The branch always has one commit. A write is refused if another step wrote in between, and
is then tried again with that step's time kept. Failing to send never fails a backup.

## 6. Exit codes

| Program | 0 | Otherwise |
| --- | --- | --- |
| `grimwood_backup.ps1` | done, or nothing to catch up | 1: a step failed |
| `restore_backup.py list`, `get`, `all` | done | 2: stopped, with the reason |
| `restore_backup.py test` | OK | 3: REVIEW, 4: FAIL, 2: could not run |
| `versioned_backup.py` | done | 1: failed, 2: not set up or a wrong request |
| `backup_heartbeat.py` | sent | 1: not sent |

## 7. Tests, and changing something

    python tools/backup_tools/test_restore_backup.py
    python tools/backup_tools/test_versioned_backup.py
    python tools/backup_tools/test_project_files.py
    python tools/backup_tools/test_github_export.py
    pwsh -NoProfile -File tools/backup_tools/test_backup_runs.ps1

The restore test needs an engine for two of its tests; set `X64BASE_ENGINE` to one that is not in
`dottalkpp/bin`. The versioned test needs restic. All make their own small folders and touch no real
backup.

| Change | Also change |
| --- | --- |
| A new repository to back up | `$worktrees` and `$bundles` in the nightly script; `default_config` in the versioned one |
| What makes a run whole | both copies of the rule (section 2) |
| A new step for the watcher | `KINDS` in `backup_heartbeat.py` and `LIMITS` in `watch.py` |
| A new alert | the table in the runbook, section 4 |
| A new live folder | `live_roots` in `tools/passes/live_links.py`, which protects it from restores and links at once |

Change the nightly script and its catch-up only with a test of `backup_runs.psm1`. It is the
copy that has already saved the project once.

## 8. What the code learned the hard way

- **PowerShell ends each line it pipes to a program with CRLF.** `git update-ref --stdin`
  refused every ref, and the off-site push failed from 2026-12-08 until it was fixed on 12-14.
- **A cut-off run looked like a run.** Pruning counted empty folders, and would have dropped
  the last whole backup in favour of them. Hence the rule in section 2.
- **A small, valid zip can be a disaster.** A wiped folder makes one. Hence the size check.
- **Robocopy can delete through a link.** `Remove-Tree` removes links first, as links.
- **`COUNT` answers 0 when no table is open.** The restore test looks for "Open failed"
  before it believes a number.
- **One late answer from GitHub cost 1,137 pull requests.** The export stopped at the first error,
  so `github.zip` held 19. It now tries again and goes on with the others.
- **A store opened by a relative path stays relative.** Give restic absolute paths.

## 9. Limits today

What no copy covers, and what is not proven, is listed in the design record, which is the place
to correct when that changes.

## 10. Credits

- **restic** (BSD 2-Clause, Alexander Neumann and contributors) makes the versioned copies.
- **Git**, **GitHub**, **Dropbox** and **Windows Task Scheduler** belong to their owners.
- The design was asked for and approved by Derald Grimwood on 2026-12-28.
