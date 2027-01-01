# Backup and restore runbook

    status : review-needed
    owner  : member.derald
    since  : 2026-12-28 (after the data loss of 2026-12-27)

What to do. Why it is built this way: `BACKUP_DESIGN_RECORD_V1.md`. How the code works:
developer manual, chapter DEV-54.

| You want to | Section |
| --- | --- |
| get a file, a table or a folder back | 1 |
| put it back in place | 2 |
| start again on a new or empty machine | 3 |
| know what an email from the backup means | 4 |
| set up the hourly copies, or change them | 5 |
| see that everything is running | 6 |

There are two kinds of backup. The **versioned copies** are made every hour, so try them
first. The **nightly backups** need no password and open with ordinary tools.

Until section 5 has been done on a machine, only the nightly backups exist there.

## 1. Get something back

Always into a new folder. Both scripts refuse a live one, and never write over anything.

### From the hourly copies

    cd D:\code\ccode
    $py12 = '.\.venv312\Scripts\python.exe'
    & $py12 tools\backup_tools\versioned_backup.py list
    & $py12 tools\backup_tools\versioned_backup.py restore D:\code\ccode\dottalkpp\data\metadata\bbs\SYSPOST.dbf --to D:\restored

- Give the full path the file had. A table comes with its memo and index files. A folder
  comes whole.
- `list` shows an ID and a time for each copy. `--at` with that ID picks an earlier one.
- `--store E:\backup\versioned` reads the copy on E:, `--store F:\x64base-versioned` the one
  on the thumb drive. Write `--store` after `restore`.

### From the nightly backups

    cd D:\code\ccode
    $py12 = '.\.venv312\Scripts\python.exe'
    & $py12 tools\backup_tools\restore_backup.py list
    & $py12 tools\backup_tools\restore_backup.py get dottalkpp/data/metadata/bbs/SYSPOST.dbf --to D:\restored

- Give the path as it is inside the clone.
- `--stamp 20261225-210004` picks an older backup. `list` shows which ones are whole.
- `--root E:\backup\grimwood` reads the copy on E:. The copy in Dropbox works the same way.
- `all --to D:\restored` brings everything: each repository as a clone, the files that are
  not in git, the runtime data and the app state.

### Unsaved code from one night

Every night the uncommitted work of each repository is saved as a commit. To see one file
as it was, without changing your tree:

    cd D:\code\ccode
    $stamp = '20261225-210004'
    git fetch D:\backups\grimwood\$stamp\git-ccode.bundle "refs/snapshots/ccode/${stamp}:refs/restore/wip"
    git show refs/restore/wip:build.ps1

A night with nothing uncommitted has no snapshot, and the first command then says so.

## 2. Put it back in place

1. Look at what came back before you use it. Open a restored table from its new folder, or
   count its records.
2. Stop what uses the live file. The BBS daemon needs an administrator PowerShell:

        cd D:\code\ccode
        .\start_dtbbsd.ps1 stop
        .\start_sqld.ps1 stop

3. Copy the live version aside first, even if it looks broken. It may hold newer records
   than the backup.
4. Copy the restored files over the live ones by hand. **BBS and login tables point at each
   other, so take the whole folder from the same copy**, not one table of it.
5. Make the LMDB indexes of that table again with `BUILDLMDB`. No backup holds them.
6. Start both servers again: the same two commands with `start`.

## 3. A new or empty machine

Nothing of ours is needed to begin with. Pick the newest copy you can reach:

| Copy | Holds | At most this old | Needs |
| --- | --- | --- | --- |
| Dropbox or E:, versioned | everything | a day | restic and the password |
| thumb drive, versioned | everything | a week or so | restic and the password |
| Dropbox or E:, nightly | code, files outside git, runtime data, app state | a day | nothing special |
| private GitHub repository | code only | a day | the GitHub sign-in |

**With restic.** Install it, then restore the newest copy and type the password:

    winget install restic.restic
    restic -r F:\x64base-versioned restore latest --target D:\restored

Each folder comes back under its drive letter, so `D:\code\ccode` is in
`D:\restored\D\code\ccode`, a complete clone with its history.

**Without restic.** The parts of a nightly backup are plain zip files and git bundles.
Unzip `data.zip` into `dottalkpp\data` of the clone:

    git clone git-ccode.bundle ccode

Then, in this order:

1. Move the folders to where they were. The scripts expect `D:\code\ccode`.
2. Install what `BUILDING.md` lists, make the Python environment with `make_venv.ps1`, and
   build.
3. Make the LMDB indexes again with `BUILDLMDB`.
4. Give each BBS member a new token (`AI_BBS_OPERATIONS_RUNBOOK_V1.md`). Tokens are in no
   backup. The members and their passwords are.
5. Put the mail password and the backup password into Windows Credential Manager again.
   Until then no backup email can be sent.
6. Register the scheduled tasks again. For the backups: `register_backup_tasks.ps1`,
   `register_versioned_tasks.ps1` (both in `tools\backup_tools`) and
   `tools\passes\register_pass_runner.ps1`, which runs the monthly restore test.
7. Set up the ODBC data source names again. Windows keeps them, not a folder.
8. Run section 5 for this machine. If the old stores are still on E: or in Dropbox, `setup`
   goes on using those it finds, so type the same password. A new computer name starts a
   history of its own beside the old one, and gets its own Dropbox folder.

## 4. What an email means

Emails from the machine begin with `[x64base alert]`. The one from GitHub is about an issue
in the private backup repository.

| Subject | What happened | What to do |
| --- | --- | --- |
| Grimwood backup is overdue (GitHub) | A step has not reported in time. The issue says which | Is the machine on, and are you signed in? Then section 6. The issue closes itself when the step reports |
| Nightly backup did not finish; running it again now | The night was cut off, by an empty battery for example | Nothing. After three cut-off tries it stops trying; then read the log it names |
| Nightly backup finished with errors | One or more steps failed. The others were done | Read the lines in the email. One bad night is not a loss, two in a row are an incident |
| Backup: the data folder is much smaller than last time | `data.zip` is under three quarters of the last one | Find out what is gone from `dottalkpp\data` before anything else. No old backup is dropped meanwhile. If the change is right, see below |
| A scratch folder links to live data | A cleaner could follow the link and empty the real folder | Remove the link only, with the command in the email |
| The live link check could not run | The check itself failed | Read the message; run `python tools\passes\live_links.py` by hand |
| Many files vanished from the live data | 1,000 or more files went between two hourly copies | **Do not run a cleaner or a sync.** Restore from the copy before (section 1). No old copy is dropped until you run `release` |
| A backed-up folder is missing | A folder in the list is not there. The others were copied | Bring it back, or take it off the list (section 5) |
| A drive that holds backups is nearly full | D:, E: or the drive with the Dropbox folder has under 15 GB free | Make room before 9 PM. A nightly run needs about 4 GB, and is written before an old one is dropped. The backups go on until the drive is full |
| The project's files could not be fetched | GitHub could not be reached, a pack is damaged, or the key is gone | It tries again the next night. For a lost key, run the setup of the project's files again (section 5) |
| The project has stopped sending its files | Nothing has come for 10 days | Look at the weekly task in the Claude project |
| The hourly backup copy failed | The reason is in the email | It tries again in an hour. The same trouble is emailed at most once in 20 hours |
| The nightly backup copy failed | A place could not be reached, a store failed its check, or the hourly copies have stopped | Read which. For a damaged store see below |
| The thumb drive copy is done | Good news: finished and checked | Eject the drive and unplug it |
| PASS.BACKUP.RESTORE FAIL | The monthly restore did not match | Treat that backup as bad. Run the test on another copy, below |

**After a data folder that is smaller on purpose**, run the night once more:

    cd D:\code\ccode
    pwsh -NoProfile -File tools\backup_tools\grimwood_backup.ps1 -AcceptSmallerData

**After files that vanished on purpose, or once they are back:**

    cd D:\code\ccode
    $py12 = '.\.venv312\Scripts\python.exe'
    & $py12 tools\backup_tools\versioned_backup.py release

**Test another nightly copy:**

    cd D:\code\ccode
    $py12 = '.\.venv312\Scripts\python.exe'
    & $py12 tools\backup_tools\restore_backup.py test --root E:\backup\grimwood

### A backup reported as damaged

The restore script compares each archive with the SHA-256 in `MANIFEST.json` before it opens
it. Use another copy (`--root`) or an older one (`--stamp`). For a versioned store, use
another one (`--store`). Do not delete the damaged one until a good copy has been read. A
damaged disk usually shows up here first, so check the drive too.

## 5. The versioned copies: setup and changes

restic encrypts these copies. **Without the password nobody can read them, the owner
included.** Put it in a password manager and on paper, away from the machine, before you
type it here. Never put it in chat, in a file in this tree or on the BBS.

### Set up, once per machine

1. In PowerShell 7:

        winget install restic.restic

2. Open a new PowerShell 7, so that it finds restic. The password needs at least 14
   characters and is asked twice:

        cd D:\code\ccode
        $py12 = '.\.venv312\Scripts\python.exe'
        & $py12 tools\backup_tools\versioned_backup.py setup

3. For each further folder, with its own path in the first line:

        $folder = 'D:\some\folder'
        & $py12 tools\backup_tools\versioned_backup.py add $folder

   For the files directly in a folder, without the folders below it:

        cd D:\code\ccode
        $py12 = '.\.venv312\Scripts\python.exe'
        & $py12 tools\backup_tools\versioned_backup.py add --files-only D:\code

   A new file there is copied from the next hour on. Look first for scripts with a password
   or token written into them, and name those in `versioned_excludes.txt`.

   For the files of the Claude project, which only the project can reach:

        cd D:\code\ccode
        $py12 = '.\.venv312\Scripts\python.exe'
        & $py12 tools\backup_tools\project_files.py setup --to D:\backups\project_files
        & $py12 tools\backup_tools\versioned_backup.py add D:\backups\project_files

   This makes a key that never leaves the machine. The project locks its files for that key
   and puts them on the `project-files` branch of the private backup repository, once a week.
   The nightly copy fetches and unlocks them. To fetch at once, use `project_files.py fetch`.

4. Make the first copy and see how long it takes. It copies everything, so it is the long
   one. Use a PowerShell 7 opened as administrator, or files that are in use may be left out:

        & $py12 tools\backup_tools\versioned_backup.py hourly

5. Plug in the thumb drive and fill it for the first time:

        & $py12 tools\backup_tools\versioned_backup.py offline --first

6. In a PowerShell 7 opened **as administrator**, register the two tasks:

        cd D:\code\ccode
        pwsh -NoProfile -File tools\backup_tools\register_versioned_tasks.ps1

### Every week

Plug in the thumb drive and leave it in. When its copy is over 6 days old, the next hourly
copy brings it up to date and emails when it can be unplugged. `versioned_backup.py offline`
does it at once. A drive that stays plugged in protects against much less.

### Changes

| Change | How |
| --- | --- |
| Add a folder | `versioned_backup.py add`, as in step 3 |
| Take a folder off, or use another drive letter | edit `%LOCALAPPDATA%\x64base\backup\versioned.json`. Backslashes are doubled there |
| Leave a kind of file out | `tools\backup_tools\versioned_excludes.txt`, by pull request. Only for what a build makes again, or a secret |
| Stop the two tasks | `register_versioned_tasks.ps1 -Remove`, as administrator. The copies stay |
| Change the password | below |

The list of folders is on the machine only. Never write a private folder's name into this
public tree.

**Change the password.** Do it just after an hourly copy, for every store, with the thumb
drive plugged in. restic asks for the old password, then the new one:

    restic -r D:\backups\versioned key passwd
    restic -r E:\backup\versioned key passwd
    restic -r F:\x64base-versioned key passwd

Do the same for the Dropbox store. Its path is under `copies` in `versioned.json`. Then let
Windows forget the old one and type the new one:

    cmdkey /delete:x64base-backup-password
    cd D:\code\ccode
    $py12 = '.\.venv312\Scripts\python.exe'
    & $py12 tools\backup_tools\versioned_backup.py setup

## 6. Is it running?

| What | When | Says so when it fails |
| --- | --- | --- |
| `grimwood_backup.ps1`: D:, Dropbox, E:, and the code to a private repository | 9 PM | email |
| the same with `-CatchUp`, when the night was cut off | hourly | email |
| the check on GitHub, in the private backup repository | about 6 AM | an issue there, which GitHub emails |
| `versioned_backup.py hourly` | hourly, at a quarter past | email |
| `versioned_backup.py nightly`: to E: and Dropbox, drops old copies, checks a thirtieth of each store | 1:30 AM | email |
| PASS.BACKUP.RESTORE: restores the newest backup in full and reads its tables with our engine | monthly | email, BBS |

The check on GitHub is the one that still works when this machine is off. Its limits: 26
hours for the nightly backup and for the versioned copies, 10 days for the thumb drive, 40
days for the restore test. The last three count from their first report on.

    cd D:\code\ccode
    $py12 = '.\.venv312\Scripts\python.exe'
    Get-ScheduledTask -TaskName 'x64base*' | Get-ScheduledTaskInfo | Select-Object TaskName, LastRunTime, LastTaskResult, NextRunTime
    & $py12 tools\backup_tools\restore_backup.py list
    & $py12 tools\backup_tools\versioned_backup.py list
    & $py12 tools\backup_tools\versioned_backup.py check

The last one reads a twentieth of every store it can reach, so it takes a while.

| Log | Where |
| --- | --- |
| one file per nightly run | `D:\backups\grimwood\logs` |
| one file per month for the versioned copies | `%LOCALAPPDATA%\x64base\backup` |
| the monthly restore test | `python tools\passes\run_passes.py status` |

| Copy | Kept |
| --- | --- |
| nightly backups on D: and in Dropbox | the newest 7 whole ones, then one a week for 4 weeks |
| nightly backups on E: | the newest 3 whole ones, because the card is smaller |
| unsaved-code snapshots | 35 days |
| versioned copies | 24 hourly, 14 daily, 8 weekly, 12 monthly |
