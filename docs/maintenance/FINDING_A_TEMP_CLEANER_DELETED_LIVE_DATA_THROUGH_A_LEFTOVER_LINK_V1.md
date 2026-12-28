# FINDING: a temp cleaner deleted live data through a link our own test left behind

Status: open. The links are removed and every deleted file is accounted for, and the BBS store of 12-25 is back.
Putting later BBS posts back and the prevention steps are not finished. Found 2026-12-28 by Claude (Anthropic) during a Windows check of PR 1110. Written 2026-12-28 by
another Claude thread from the project's records; this thread did not read the machine itself. Owner
`member.derald`. Times are Pacific.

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
| 12-27, 9:18 PM | Grimwood powers off during the nightly backup, before `data.zip` | Windows event log |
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
benchmark logs and two test logs. Of the rest, 36 (a data dictionary safety copy) came back from git history. The others
are temporary files, index folders, old test output, and data that the Oregon Rain Forest, Long Tom Creamery and
company kit programs can make again. The owner has confirmed that no records had been typed into those desktop apps.

Also gone is what was written between the last good copy and the loss:

- BBS: the Dec 25 backup has posts 1 to 1383. The text of 1384 to 1429 survives in a mail log, and most of 1430 and
  1433 in other notes. The end of 1430, all of 1431 and 1432, and anything after 1433 up to the loss have not been found.
  None of the posts from 1384 on is back in the store yet.
- Six history logs of the daily checks, contract audits and dev queue: the older rows end between 12-21 and 12-26.
- Any other file restored from the 12-25 or 12-26 backup lacks its later changes.

## Why it could happen

1. **The link was not needed.** A copied program looks for its data in `..\data`. Earlier the same day, the same
   thread ran another timing test with a new, empty `data` folder in its scratch folder. That would have worked here.
2. **TEMP is a place other programs empty, and this one has a published fault with links.** ZDI-26-402
   (CVE-2026-15684, made public in July 2026) says that a junction can make the "Disk Clean" part of Glary Utilities
   delete files elsewhere. It was reported to the maker in May 2025; the advisory names no fix. The CVE record lists
   version 6.24.0.28 as affected and says nothing about others. The version on Grimwood is still being checked, so
   that this fault was at work here is likely, not proven. A well-made cleaner removes the link and leaves its target.
3. **Keeping test data also kept the link.** The rule protects test tables. The link was not test data.
4. **No check looks there.** `PASS.TEMP` reads only the temp folder inside `dottalkpp\data`, not Windows TEMP. The
   housekeeping steps look for links only when an agent is about to delete.
5. **The backup was already failing.** `grimwood_backup.ps1` makes `data.zip` after the git bundles, the
   essential copy and the GitHub export. On both nights the run stopped before that step. This did not cause the
   loss, but it made it larger: a complete run three hours earlier would have held the BBS and its member tables.
   On 12-27 the computer powered off during the run. On 12-26 the GitHub export was interrupted; by what is not known.

Reasons 1 to 3 are a reading of the records. Reasons 4 and 5 can be read in the source.

Ruled out by the machine check: worktree removals, `Sync-Development.ps1`, and PR 1110's own check, which began
after the loss.

## The lesson

**Never leave a door to live data in a place that anyone may empty.** A link looks like a folder in the scratch area,
but deleting through it deletes the real thing.

- Give a test its own data: an empty folder, or a copy of the few tables it needs.
- If a link truly cannot be avoided, keep it out of TEMP and `tmp`, and let the script that makes it remove it, also
  when the test fails. Remove the link only (`cmd /c rmdir <link>`, never `/s`), before anything else.
- "Remember to remove it" in a report is not a safeguard.
- A backup counts only if it finished. Two short nights in a row are an incident, even while nothing is missing.

## Prevention

The owner, 2026-12-28: "we need to stop it from happening again". That is separate work, in the project thread
"Protect live data from cleanup tools"; nothing is built yet. What this finding hands to it: the five reasons above,
and two gaps that are still there. No check looks for links under Windows TEMP, and `data.zip` comes late in the
nightly backup. `PASS.BACKUP.RESTORE`, a monthly practice restore, is in `tools/passes/passes.csv` but was never built.

## Still open

- which version of the cleaner ran, and whether the published fault applies to it
- what interrupted the 12-26 backup
- putting the BBS posts after 1383 back, as far as their text survives

## Sources

- https://zerodayinitiative.com/advisories/ZDI-26-402 (found by Sharkkcode and Zeze, TeamT5)
- https://cveawg.mitre.org/api/cve/CVE-2026-15684
