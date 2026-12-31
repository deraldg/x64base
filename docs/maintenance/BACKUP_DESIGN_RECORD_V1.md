# Backup design record

    status : review-needed (design approved by the owner, 2026-12-28)
    owner  : member.derald
    lane   : AIF-190, together with the GitHub fallback
    date   : 2026-12-28, Pacific

Why the backup system is the way it is: what was decided and by whom, what was measured,
and what it still does not cover. To use it, read the runbook,
`BACKUP_AND_RESTORE_RUNBOOK_V1.md`. For how the code works, read developer manual chapter
DEV-54.

## Why it was redesigned

On 2026-12-27 a cleaning program followed a leftover link and deleted 23,780 files of the
runtime data (`FINDING_A_TEMP_CLEANER_DELETED_LIVE_DATA_THROUGH_A_LEFTOVER_LINK_V1.md`).
Nearly everything came back, but the loss showed five weak points:

1. The two nights before the restore had no whole backup, and nothing outside the machine
   could notice that.
2. Whatever changed after the last whole backup, more than two days earlier, had no copy.
3. 10,106 of the deleted files were in no nightly backup. Most can be made again. Six small
   logs cannot.
4. Every copy could be deleted from the machine itself.
5. Nobody had ever practised a restore of the runtime data.

The owner asked: "design a better backup system for us".

## Decisions already made

| Date (Pacific) | Decision | By |
| --- | --- | --- |
| 2026-12-08 | Copies go to Dropbox, in the account already paid for, and to the E: drive | owner |
| 2026-12-09 | A code copy goes to a private GitHub repository | owner |
| 2026-12-28 | Build all four: the watcher, the restore script with its monthly test, the hourly restic copies, and an unplugged weekly copy | owner |
| 2026-12-28 | The unplugged copy is a thumb drive. No cloud storage is bought | owner |
| 2026-12-28 | restic may be installed on Grimwood | owner |
| 2026-12-28 | "The old job keeps running until the new copies prove themselves" | card text the owner approved |
| 2026-12-28 | The two LTI secret files are left out of both kinds of copy | owner |
| 2026-12-28 | "approved design, document thoroughly" | owner |
| 2026-12-28 | The E: card keeps the 3 newest nightly runs. D: and Dropbox still keep 7 daily and 4 weekly | owner |

**Not approved, so do not do it:** stopping the nightly zips, buying cloud storage, and
`BACKUP` / `RESTORE` commands in the engine. Each needs its own question to the owner. The
proposal for the nightly zips is to stop them after 30 clean nights in a row and two passed
restore tests.

## The parts

| Part | Files | State on 2026-12-28 |
| --- | --- | --- |
| Nightly backup | `tools/backup_tools/grimwood_backup.ps1`, `backup_runs.psm1`, `register_backup_tasks.ps1` | running since 2026-12-08; repaired 2026-12-28 (PR 1120) |
| Watcher outside the machine | `watch.py` in the private repository `x64base-backup`; `backup_heartbeat.py` here | watching since 2026-12-28 |
| Restore script and monthly test | `restore_backup.py`, pass `PASS.BACKUP.RESTORE` | merged 2026-12-28 (PR 1126) |
| Versioned copies, and the thumb drive | `versioned_backup.py`, `versioned_excludes.txt`, `register_versioned_tasks.ps1` | merged 2026-12-28 (PR 1127); first copy made by hand the same evening; running by itself since 2026-12-29. First thumb drive copy 2026-12-30 |

## The yardstick: 3-2-1-1-0

Three copies, on two kinds of storage, one away from home, one that cannot be changed, and
zero errors when they are checked.

| Rule | Before | With this design |
| --- | --- | --- |
| Three copies, two kinds of storage, one away | met on a night that finished | met every night, by two separate programs |
| One copy that cannot be changed | missing | the thumb drive, while it is unplugged |
| Checked, with zero errors | missing | checksums every night, a full restore every month |
| Loss limited to a short time | up to a day, longer after a failed night | about an hour while the machine is on |
| An alarm when nothing happens | missing | a daily check on GitHub |

## Reasons

**Two programs side by side.** The nightly zips and git bundles open with nothing but
ordinary tools. The restic store needs restic and a password, but keeps hourly history in
little space. A fault in one does not reach the other.

**restic for the versioned copies.** It is free and open source (BSD 2-Clause), runs on
Windows and Linux, encrypts, stores each piece of data once, and stores a link as a link
instead of following it.

| Considered | Verdict |
| --- | --- |
| Kopia | good second choice; it has a graphical screen, but full restores were slower in one published comparison |
| Borg | built around Linux and SSH servers |
| hourly zips from our own script | repeats every file each time, and we would have to write versioning, encryption and checking ourselves |
| Healthchecks.io as the watcher | made for the job, but one more account. GitHub was already in place |
| Backblaze B2 as a fifth copy | cheap, but a purchase. Its delete lock is not supported by restic directly |

**Whole folders, minus a short list.** The nightly job names what to take, so a new kind of
file is missed until somebody adds it. The versioned copies take whole folders and name only
what is left out (`versioned_excludes.txt`): what a build makes again, and secrets.

**The folder list lives on the machine**, in `%LOCALAPPDATA%\x64base\backup\versioned.json`.
This tree is public. Never copy the list, or a name from it, into the tree, the BBS or GitHub.

**A restore never writes over live files.** Both scripts accept only a new or empty folder
outside everything live, and follow links before they compare. A mistake during a restore
must not cost the copy that was still good.

**The watcher sends times only.** The heartbeat holds the names of four steps and when each
last finished.

**Pruning stops when something looks wrong.** If 1,000 or more watched files vanish between
two hourly copies, or `data.zip` shrinks to under three quarters of the last one, the owner
is emailed and old copies are kept until a person says otherwise.

## Prior art in this tree

Read these before building anything new here.

| What | State |
| --- | --- |
| `tools/backup_tools/backup_essential_drop.ps1` | in use: makes `essential.zip` for the nightly backup |
| `tools/backup_tools/github_export.py` (AIF-190) | in use: pull requests and releases, for `github.zip` |
| `tools/passes/run_passes.py` (AIF-193) | in use: runs the monthly restore test and records it |
| `tools/passes/live_links.py` | in use: finds links from scratch folders to live data |
| AIF-136 restore drill, September 2026 | proved one index restore by checksum; the pattern for the monthly test |
| `tools/register_backup_schedule.ps1`, `labtalk/aops/register_backup_schedule.ps1` and the drop scripts beside them | older. Their task was not registered on 2026-12-06 (DEV-40). Do not register it beside the present ones |
| `WORKSPACE SAVE ... MINIDB` | the engine can seal tables into one file. It has no `BACKUP` command |

## Measurements

| What | Result | How |
| --- | --- | --- |
| Nights 2026-12-14 to 12-27 | 10 clean, 2 with errors, 2 cut off | run logs on D: |
| Newest whole run before the loss, 2026-12-25 | all 8 archives match their SHA-256; 1,383 BBS posts | D: copy only. E: and Dropbox were not checked |
| Size of one nightly run | 3.6 GB, about 1.9 GB of it files outside git | same run |
| First run of the repaired job, 2026-12-28 2:25 PM | whole; all 8 archives match their SHA-256 on D:, on E: and in the local Dropbox folder. 46 minutes, 6 of them the link check. `data.zip` was done after 13 | reported by the thread that owns the nightly job |
| New data a night | about 24 MB | whole files compared across the runs of 12-19 to 12-25 |
| Restore script tests | 11 of 11 | Linux, with a Linux build of the engine |
| Engine count against table header | 250 of 250 tables agree | the tables tracked in git, Linux |
| Versioned backup tests | 11 of 11 | Linux and Windows (Grimwood), restic 0.20.0, made-up folders |
| First restic copy of the eight project folders | reads 31.9 GB, stores 6.4 GB, about 7 minutes | dry run on Grimwood, 2026-12-28; nothing was written |
| The real first copy, 2026-12-28 5:48 PM | 130,218 files in 103 seconds; the store is 8.5 GB; made with the frozen view | Grimwood, all folders |
| Files restored from it | the BBS folder, 4,721 files, all equal to the live ones by SHA-256; the two LTI secrets are not in the copy; `check` passed | Grimwood |
| Restore script, one table and a folder | the first check failed on Windows, which looked in the wrong zip (PR 1143). With the fix, 4,553 BBS files are equal to `data.zip` by SHA-256 | Grimwood |
| First night by itself, 2026-12-29 | 18 of 18 hourly runs from 12:15 PM to 5:15 AM, about 2 minutes each, the slowest 232 seconds. At 1:30 AM both E: and Dropbox got the copy, 8.6 GB each, in 12 minutes | Grimwood |
| GitHub export, 2026-12-29 | one timeout ended it: 19 pull requests in `github.zip` instead of about 1,200. The nightly job reported PARTIAL and sent its email. Fixed since (PR 1206): it tries again, and a lost one no longer takes the rest | Grimwood |
| The night after, 2026-12-30 | whole in all three places, status OK, 42 minutes; all 1,240 pull requests are in `github.zip` | Grimwood |
| Thumb drive, first copy 2026-12-30 | done and checked. The drive had more than 15 GB free | Grimwood |
| Free space on D: | 60.7 GB to 23.7 GB in one day, by other work. Nothing warned, so the hourly run now emails when a drive with backups is under 15 GB | Grimwood, 2026-12-31 |
| E: after the change to 3 runs | 21.2 GB free with the versioned copy on it | Grimwood, 2026-12-30 |
| Room on E: | 10.9 GB free. With 11 nightly runs kept, the card would be full on 2027-01-04 | the real pruning rule on the real run list, with pretend new nights of 3.6 GB |

## Not proven yet

- Whether Dropbox has finished uploading a copy is not checked. The scripts look at its folder on
  this machine.
- An hourly run takes about 2 minutes. Whether it slows other work down has not been measured.
- GitHub can start a daily check late, so its email can come some hours after the limit.

## What no copy covers

- **LMDB indexes and build output.** Left out on purpose. `BUILDLMDB` and a build make them.
- **Secrets**: the BBS tokens, the mail and LMS sign-ins and the backup password. They
  belong in the owner's password manager. BBS tokens can be issued again. The two LabTalk LTI
  secrets (`lti\tool_private.pem`, `lti\flask_secret`) were still copied until 2026-12-28.
  The owner chose to leave them out (PR 1137). Zips made before that still hold them.
- **Windows' own settings**: scheduled tasks, ODBC data source names, installed programs. The
  runbook lists what to set up again.
- **Loose files directly in `D:\code`**, such as `register-bbsd-startup.ps1` and
  `afb-startup.ps1`, until `add --files-only D:\code` has been run on the machine (runbook,
  section 5). After that the hourly copies hold them. The nightly zips do not.
- **The WSL side**, including the house Ollama models.
- **Files and notes that live only in the Claude project**, until `project_files.py setup` has
  been run on the machine (runbook, section 5). After that the project sends what is new once
  a week, and up to a week of it can be missing. Release packages (`*.tar.gz`) are left out.
- **A write in progress.** The frozen view shows every file at one instant, but a BBS post
  being written at that instant can be half done. Only an engine command could close that.
- **The time between hourly copies**, and any time the machine is off.

## Sources

- restic: https://restic.readthedocs.io/en/latest/040_backup.html (links, frozen Windows
  view) and https://restic.readthedocs.io/en/latest/030_preparing_a_new_repo.html (a lost
  password means lost data)
- 3-2-1-1-0: https://www.manageengine.com/ad-recovery-manager/blog/32110-backup-rule-strengthening-data-protection-against-ransomware.html
- restic, Borg and Kopia compared: https://beancount.io/blog/2026/11/28/restic-vs-borg-vs-kopia-open-source-backup-small-business-guide
- restic and the B2 delete lock: https://forum.restic.net/t/backblaze-object-lock-ransomware-protection/6651
- why copying a database file in use is risky: https://sqlite.org/backup.html
