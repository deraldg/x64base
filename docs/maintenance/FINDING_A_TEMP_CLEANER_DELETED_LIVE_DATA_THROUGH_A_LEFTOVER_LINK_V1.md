# FINDING: a temp cleaner deleted live data through a link our own test left behind

Status: open. The links are removed and every deleted file is accounted for, and what could be put back is back. One
prevention step is not merged yet, and two questions stay open. Found 2026-12-28 by Claude (Anthropic) during a
Windows check of PR 1110. Written 2026-12-28 by another Claude thread from the project's records; this thread did not
read the machine itself. Owner `member.derald`. Times are Pacific.

## Who caused it, and what they did

**Claude set the trap.** On 2026-12-15 a Claude thread timed a change to lock files on Grimwood. It made a scratch
folder in Windows TEMP and put a junction (a folder link) named `data` in it, leading to the live
`D:\code\ccode\dottalkpp\data`. It left the folder and the link there when the test was done.

**Glary Utilities did the deleting.** On 2026-12-27, from 11:54:40 to 11:58:27 PM, this PC cleaner cleaned TEMP. It
went through the link and deleted 23,780 live files behind it, all listed in its own log. Four BBS lock tables that
were made again meanwhile were then deleted a second time, through a second link from the same day's tests.

**The owner ran the cleaner, and that was a normal thing to do.** Files in TEMP are supposed to be disposable. The
owner, 2026-12-28: "I ran glary, it was recently updated. I had no idea our work wasn't protected from it." Claude's
reports had mentioned the links, but not this danger (see "Was the owner told?"). The program
has a published fault of this kind (see reason 2 below).

## What happened, in order

| When | What | Evidence |
| --- | --- | --- |
| 12-15, 1:22 PM | Claude times PR 258 in `%TEMP%\stmtfloor-20261215-132206`; a junction to the live data is made in it at 1:22:23 PM | that thread's report; the link's creation time |
| 12-15, 1:54 PM | Claude times the lock prototype in `%TEMP%\lockproto-20261215-135403`, with a second junction made at 2:00:32 PM | its instructions, quoted below; the link's creation time |
| 12-15, 2:30 PM | The thread closes. Both folders stay | its last message |
| 12-17 | New house rule: an agent removes its own scratch, after checking it for links. Nobody applied it to the folders already there | `CLAUDE.md`, "Clean up after yourself" |
| 12-25, 9 PM | Newest complete nightly backup | machine check |
| 12-26, 9:13 PM | The nightly backup is interrupted, cause unknown, before `data.zip` | backup log |
| 12-27, 9:18 PM | Grimwood's battery runs out during the nightly backup, before `data.zip` | Windows event log |
| 12-27, 11:54 PM | The owner runs Glary Utilities; it deletes through the `lockproto` link | the owner; Glary's log |
| 12-28, about 12:21 AM | The BBS, finding no store, starts a new empty one | post numbers start again at 1 |
| 12-28, 1:35 AM | A Windows check for PR 1110 starts and meets the missing files | that check |
| 12-28, 2:10 AM | The cause is reported to the owner; work on the shared tree stops | thread record |
| 12-28, 11:07 AM | The owner approves the repair. The links are removed first, without touching what they lead to | decision card |
| 12-28, 11:40 AM | The owner runs the BBS restore script; the 12-25 store is back | the script's output, PASS |

The instruction Claude gave for the second folder:

> A copied exe resolves its data root as bin\..\data, so create a junction $S\data -> D:\code\ccode\dottalkpp\data
> (and remember to warn about it in the report).

So the link was a choice, not an accident. The same instructions also said to delete nothing afterwards, following
the owner's rule that test data stays until they decide.

The `stmtfloor` instructions did not ask for a link. The report of that run says the folder contained one.

## Was the owner told?

Yes, twice, but not about this danger.

- 12-15, 1:38 PM, about `stmtfloor`: "It contains a junction that points at the live data folder, so remove the
  junction first if you ever delete that folder."
- 12-15, 2:05 PM, about `lockproto`: "It contains a junction to the live data folder, so remove the junction first if
  you ever delete that folder."

Both notes were in lists of leftovers at the end of longer reports. Both spoke of the owner deleting the folder by
hand; neither said that a cleaning program could do it unasked. The closing message at 2:30 PM said only that "the
test tables and scratch folders" were still there "until you decide what to keep". It did not mention the links.
A warning like that moves the work to the reader. Claude should have removed the links.

## What was lost

| | Files |
| --- | --- |
| put back from git | 2,929 |
| put back from the backups of 12-25, 12-26 and 12-27 | 6,269 |
| BBS files, replaced by the store from the 12-25 backup | 4,442 |
| made again by programs since the loss, left as they are | 34 |
| in no nightly backup of any date | 10,106 |
| **deleted in all** | **23,780** |

Counted by the restore thread, 12-28, before the BBS step. The owner ran that step at 11:40 AM. Its output: 1383 posts
in the store, the server accepted a test login, no "missing table" in the server log, PASS. The 18 posts made since the
loss were copied aside first. The log also has 4 repeated lines and 291 lines for test files in the
two TEMP folders themselves.

**The real loss is small.** Of the 10,106, that thread names six files that cannot be had again: one pass log, three
benchmark logs and two test logs. The results of the 12-26 benchmark and TPC-C runs survived; only their detailed
logs are gone. Of the rest, 36 (a data dictionary safety copy) came back from git history. The others
are temporary files, index folders, old test output, and data that the Oregon Rain Forest, Long Tom Creamery and
company kit programs could make again, and have. In all, 8,011 of the 10,106 were left out on purpose: 6,566 temporary
files, 759 in old app copies, 436 index files no longer needed, 222 `.bak` copies, and 28 caches, logs and run records.
All 287 indexes of the tables in use are rebuilt and can be searched. The owner has confirmed that no records had been typed into those desktop apps.

What was written between the last good copy and the loss, as of 12-28, noon:

- BBS: the 12-25 backup has posts 1 to 1383. Posts 1384 to 1430 and 1433 were recovered from logs and notes and are
  back under their old numbers, with times right to the minute. The 18 posts from after the loss are now 1511 to 1528.
  Lost: 1431 and 1432, two automatic warnings (`PASS.WATCH` and `PASS.HANDOFFS`), and any posts after 1433.
- Six history logs of the daily checks, contract audits and dev queue had started again from empty. They are joined
  with their older rows from the backups and checked. Rows written after those backups and before the loss are gone.
- Any other file restored from the 12-25 or 12-26 backup lacks its later changes.

**A second trap, found while repairing.** In three places a small marker said that work was done while the files
themselves were gone, so the program skipped the work: `digest.txt` for the desktop apps' row files (fix in PR 1128),
an empty index folder that the app launcher took for a finished index, and `stamp.txt` beside a lost unique-key
index in the engine. The last one was with the owner for a decision on 12-28. No repeated keys were found in 175,064 rows.

## Why it could happen

1. **The link was not needed.** A copied program looks for its data in `..\data`. Earlier the same day, the same
   thread ran another timing test with a new, empty `data` folder in its scratch folder. That would have worked here.
2. **TEMP is a place other programs empty, and this one has a published fault with links.** ZDI-26-402
   (CVE-2026-15684, made public in July 2026) says that a junction can make the "Disk Clean" part of Glary Utilities
   delete files elsewhere. It was reported to the maker in May 2025; the advisory names no fix. The CVE record lists
   version 6.24.0.28 as affected and gives no status for others. Grimwood has the newer 6.52.0.56. Its log proves that
   this version went through the link too; that it is the same fault is likely, not proven. A well-made cleaner removes the link and leaves its target.
3. **Keeping test data also kept the link.** The rule protects test tables. The link was not test data.
4. **No check looked there.** `PASS.TEMP` reads only the temp folder inside `dottalkpp\data`, not Windows TEMP. The
   housekeeping steps looked for links only when an agent was about to delete.
5. **The backup was already failing.** `grimwood_backup.ps1` then made `data.zip` after the git bundles, the
   essential copy and the GitHub export. On both nights the run stopped before that step. This did not cause the
   loss, but it made it larger: a complete run three hours earlier would have held the BBS and its member tables.
   On 12-27 the battery ran out: on battery from 7:34 PM, critical at 9:18:00, off at 9:18:18. On 12-26 the GitHub
   export ended with 0xC000013A (Ctrl+C or a closed console window) and the run went no further. What sent that is not
   known; the event log shows no shutdown, sleep or crash then.
6. **Links to live data were a habit.** Session records on Grimwood show at least nine such hand-typed commands
   from 12-08 to 12-17. The check found no working link to live data left in the folders it could read; it could not
   read `C:\Windows\Temp` and 18 folders in the user's TEMP.

Reasons 1 to 3 are a reading of the records. Reason 4 and the order of steps in reason 5 (before PR 1120) can be read in the source. The
version, the backup stops and reason 6 come from a read-only check of Grimwood on 12-28.

**A related risk in the source.** When only `SYSBOARD.dbf` is missing, `ensure_bbs_tables` in `src/bbs/bbs_store.cpp`
makes every BBS table new, and `create_table` first removes the file that is there. A partly damaged store would
lose its surviving posts. Whether this removed anything on 12-28 is not known.

Ruled out by the machine check: worktree removals, `Sync-Development.ps1`, and PR 1110's own check, which began
after the loss.

## The lesson

**Never leave a door to live data in a place that anyone may empty.** A link looks like a folder in the scratch area,
but deleting through it deletes the real thing.

- Give a test its own data: an empty folder, or a copy of the few tables it needs.
- Never link a scratch folder to live data. If such a link is found, remove the link only (`cmd /c rmdir <link>`,
  never `/s`), before anything else.
- "Remember to remove it" in a report is not a safeguard.
- A backup counts only if it finished. Two short nights in a row are an incident, even while nothing is missing.
- A marker is not the thing it marks. Check that the files are there.

## Prevention

The owner, 2026-12-28: "we need to stop it from happening again". That is separate work, in the project thread
"Protect live data from cleanup tools". As of 12-28, 3:20 PM:

- merged: the backup saves the data first and catches up a night that was cut off (PR 1120)
- merged: `PASS.LIVELINKS`, a daily look for links from scratch folders to live data (PR 1121)
- merged: the rule against such links, a tool that copies data for tests, and a gate check (PR 1122)
- not merged: the BBS refuses to start on a lost store instead of making a new one (PR 1123)

`PASS.BACKUP.RESTORE`, a monthly practice restore, is still only proposed in `tools/passes/passes.csv`.

Later on 2026-12-28 both were taken up: the protections in PRs 1120 to 1123, and a new backup design with a monthly
practice restore (`BACKUP_DESIGN_RECORD_V1.md`).

## Still open

- whether the published fault is the one in version 6.52.0.56
- what interrupted the 12-26 backup

## Sources

- https://zerodayinitiative.com/advisories/ZDI-26-402 (found by Sharkkcode and Zeze, TeamT5)
- https://cveawg.mitre.org/api/cve/CVE-2026-15684
