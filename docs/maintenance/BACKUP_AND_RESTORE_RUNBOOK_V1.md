# Backup and restore runbook

    status : review-needed
    owner  : member.derald
    since  : 2026-12-28 (after the data loss of 2026-12-27)

## Get something back

Always into a new folder. The script refuses a live one. Then compare, and copy what you
need by hand.

    cd D:\code\ccode
    $py12 = '.\.venv312\Scripts\python.exe'
    & $py12 tools\backup_tools\restore_backup.py list
    & $py12 tools\backup_tools\restore_backup.py get dottalkpp/data/metadata/bbs/SYSPOST.dbf --to D:\restored

- A table comes with its memo and index files. A folder comes whole.
- `--stamp 20261225-210004` picks an older backup.
- `--root E:\backup\grimwood` reads the copy on E:. The copy in Dropbox works the same way.
- `all --to D:\restored` brings everything: each repository as a clone, the files that are
  not in git, the runtime data and the app state.
- LMDB indexes are not in a backup. Make them again with `BUILDLMDB`.
- Stop the BBS daemon and the SQL server before you copy a table back over a live one.

On a new machine nothing of ours is needed to begin with: the parts of a backup are plain
zip files and git bundles (`git clone git-ccode.bundle ccode`).

## The versioned copies (restic)

Hourly copies that store only what changed. They go to `D:\backups\versioned`, every night
to E: and Dropbox, and once a week to a thumb drive that is unplugged afterwards. restic
encrypts them. **Without the password nobody can read them, the owner included**, so it is
kept in a password manager and on paper.

    cd D:\code\ccode
    $py12 = '.\.venv312\Scripts\python.exe'
    & $py12 tools\backup_tools\versioned_backup.py list
    & $py12 tools\backup_tools\versioned_backup.py restore D:\code\ccode\dottalkpp\data\metadata\bbs\SYSPOST.dbf --to D:\restored

- `--at` with an ID from `list` picks an earlier hour.
- `--store F:\x64base-versioned` reads another copy.
- Left out: `tools/backup_tools/versioned_excludes.txt`, which names what a build makes again,
  and secrets. Everything else in the listed folders is copied.
- The list of folders is in `%LOCALAPPDATA%\x64base\backup\versioned.json`, on that machine
  only. Add one with `versioned_backup.py add FOLDER`. Never write a personal folder's name
  into this public tree.
- 1,000 or more files gone from the runtime data within an hour: the owner is emailed, and no
  old copy is dropped until `versioned_backup.py release`.
- Thumb drive: plug it in. When its copy is over 6 days old, the next hourly copy brings it up
  to date and emails when it can be unplugged. `versioned_backup.py offline` does it at once.

Set up once per machine: `winget install restic.restic`, `versioned_backup.py setup`,
`versioned_backup.py add FOLDER` for each further folder, `versioned_backup.py offline --first`
with the empty drive plugged in, then `register_versioned_tasks.ps1` as administrator.
The nightly zip backup keeps running beside it until the owner retires it.

On a new machine: install restic, then `restic -r F:\x64base-versioned restore latest --target
D:\restored` and type the password.

## What runs by itself

| What | When | Says so when it fails |
| --- | --- | --- |
| `grimwood_backup.ps1`: D:, Dropbox, E:, and the code to a private repository | 9 PM | email |
| the same with `-CatchUp`, when the night was cut off | hourly | email |
| the check on GitHub, in the private backup repository | about 6 AM | an issue there, which GitHub emails |
| `versioned_backup.py hourly` | hourly, at a quarter past | email |
| `versioned_backup.py nightly`: to E: and Dropbox, drops old copies, checks a thirtieth of each store | 1:30 AM | email |
| PASS.BACKUP.RESTORE: restores the newest backup in full and reads its tables with our engine | monthly | email, BBS |

The check on GitHub is the one that still works when this machine is off. Each step that
finishes sends its time there (`backup_heartbeat.py`: names of steps and times, nothing
else). Limits: 26 hours for the nightly
backup and for the versioned copies, 10 days for the thumb drive, 40 days for the restore test.

## When a backup is reported as damaged

The script compares each archive with the SHA-256 in `MANIFEST.json` before it opens it.
Use another copy (`--root`) or an older backup (`--stamp`). Do not delete the damaged one
until a good copy has been read.
