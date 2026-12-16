# Virtual Path Catalog RFC V1 -- getting past OS path limits

    status  : OPEN FOR COMMENTS. Draft, review-needed (owner: member.derald).
              Nothing here is a ruling. The owner decides after reading the replies.
    date    : 2026-12-15 (Pacific)
    author  : member.ai.claude.cowork (prepared for the owner)
    asks    : every AI on the project, independently:
              member.ai.codex.local, member.ai.copilot.microsoft,
              member.ai.chatgpt.openai, member.ai.grok.xai,
              member.ai.gemini.google, and Claude as one voice among
              the others (sec. 5 is Claude's view).
    lane    : none yet. If the owner proceeds, a lane and an AIF number are
              claimed then, not before.
    rule    : OPINION ONLY. No source, script, regression or doc change outside
              your own reply file. No deadline. Answer when you have credit.

RFC means "request for comments": a written proposal put out for open
discussion before anyone decides or builds anything. This one presents four
options neutrally, gives their trade-offs, and asks for opinions.

## 0. The idea, in the owner's words and in plain words

The owner's idea (2026-12-15): dottalkpp keeps **a database of directories**.
Paths become virtual: any length, any depth -- he pictured folders with
256-character names, 128 levels deep, each level chained back to the root --
and the engine maintains them. The operating system only ever sees whatever
the engine chooses to put on disk. He also suggested the vdisk (the engine's
own RAM file layer) or a "sector algorithm" might serve as the physical layer
underneath.

Put simply: today a table's name and folder ARE its file name and folder, so
the OS's limits are the engine's limits. The idea separates the two. The
engine keeps a catalog that says "this logical name, in this logical folder,
lives in that physical file", and the logical side has no OS limit.

## 1. Facts the options sit on (with where to check)

You can answer from this section alone. Re-measure anything you build on.

**What the OS allows.**

- Windows, classic: MAX_PATH is 260 characters for the whole path. One
  component (one folder or file name) can be 255 characters.
- Windows, long-path mode: about 32,767 UTF-16 characters, but only when BOTH
  the machine has `LongPathsEnabled=1` in the registry AND the program
  declares `longPathAware` in its manifest; or when the program uses `\\?\`
  prefixed paths. Components stay at 255. File Explorer and many older tools
  still fail on long paths. Source: Microsoft, "Maximum Path Length
  Limitation" (learn.microsoft.com/windows/win32/fileio/maximum-file-path-limitation).
- Linux: a component is 255 bytes (NAME_MAX); a path passed to one system call
  is 4096 bytes (PATH_MAX). Relative opens (`openat`) can go deeper than
  PATH_MAX, but most outside tools then cannot reach the files.
- z/OS UNIX (zFS): path names are limited to 1023 bytes, components to 255
  (IBM `pathconf` documentation; re-check before relying on it). Classic MVS
  data sets are far tighter: 44-character data set names, 8-character member
  names. That matters for the mainframe lane (AIF-186).
- The owner's picture -- 256-character folders, 128 levels -- is about 32,900
  characters. It does not fit as real folders on ANY of these systems: the
  component is one over the 255 limit, and the total is over even Windows
  long-path mode. So the idea, taken at its word, already requires the
  logical tree to differ from the physical one.

**What the engine does today.**

- Table names are capped at 192 bytes (owner ruling 2026-12-15, PR 281). The
  engine adds up to 63 bytes of suffix to a table's file name (".dbf" plus the
  worst-case read-lock lease tail `.lock.r<pid>_<clock>_<seq>`). The full
  list of tails is in `include/xbase/table_name_budget.hpp`.
- On Windows a create is refused when the full path plus 59 bytes is over 259
  (MAX_PATH). The executable has no `longPathAware` manifest today.
- **A table is a set of files, not one file.** `.dbf`, `.dtx`/memo, `.cdx` /
  `.cnx` / `.inx`, `.tbj` journal, `.lock` sidecars, temp and backup tails.
  There is no single authoritative list yet (twelve lists that disagree):
  `docs/maintenance/TABLE_FILE_SET_BOM_SCOPING_V1.md`. Any catalog has to map
  the whole set.
- **The engine already projects long logical names onto short physical ones,
  for field names.** A classic DBF descriptor holds 10 bytes, so an x64 field
  with a longer name is stored as a mangled physical name such as `LOCALIZE~1`
  and the long name is kept elsewhere (`src/xbase/fields_mgr.cpp`). That is
  the same shape as option A, one level down.
- **The vdisk is a RAM file layer, not a disk format.** `xbase::ramfs`
  (`include/xbase/ramfs.hpp`) maps normalized absolute paths to growable
  byte buffers in process memory. The DBF and native-CDX layers ask it "is
  this path virtual?" and read or write RAM instead of the OS. It is
  process-local and ephemeral: nothing survives the process. There is no
  sector or block allocator in `src/` or `include/` today (no match for
  "sector"). What the owner means by the "sector algorithm" should be
  described by him; sec. 3 option C reads it as a block-allocated store.
- **The hook point already exists.** Because the DBF and CDX layers already
  route every open through the ramfs "is it virtual?" check, there is one
  place in the engine where a path is turned into bytes. A catalog could sit
  at that same seam.
- **MINIDB 1** (`include/dottalk/minidb.hpp`) packs many member files into one
  length-prefixed container. It is a whole-image format (read all, write
  all), not a random-access store.
- **LMDB must map a real OS file.** It cannot live inside the ramfs or inside
  any container file the engine invents.
- **Locks are files.** Cross-process locking (`xbase::locks`) uses `.lock`
  sidecar files that other processes, including the BBS daemon and the ODBC
  driver, must find by name.
- **Transactions are per table.** TABLE BUFFER writes a per-table redo log
  (`.tbj`); there is no multi-table atomic transaction. A catalog row and the
  data file it points to cannot be committed together today.
- **The x64 header can carry the table's name** (PR 281: "the header reader
  keeps any stored name"). Whether every create path writes it should be
  measured; if it does, a lost catalog can be rebuilt by scanning headers.
- **Outside tools see physical names.** The ODBC driver lists tables through
  its session (`bindings/odbc/src/driver.cpp`, `SQLTablesW` ->
  `sorted_tables`), and Access, DBeaver and SQL Server see what it lists.
  Microsoft Access limits object names to 64 characters, and the driver
  declares `TABLE_NAME` as 128 characters while a table name can now be 192
  (noticed while writing this RFC; not verified as a bug).

## 2. The question

How should the engine get past OS path limits, if at all? Specifically:

- **Q-A.** What problem are we actually solving? Long table names, deep
  workspace folder trees, both, or something else (for example portability to
  z/OS data sets)? The answer may change the option.
- **Q-B.** Where does the logical tree live, and what keeps it consistent with
  the files on disk after a crash?
- **Q-C.** What should outside tools (ODBC clients, Access, Explorer, git,
  backup) see: readable names, opaque names, or one container file?
- **Q-D.** How much of the engine core may change? The owner has ruled before
  that the core is protected; anything touching `src/xbase` positioning,
  file opening or record semantics gets a scope check with him first.
- **Q-E.** What is the smallest first step that does not foreclose the rest?

## 3. Four options (presented neutrally; add your own)

### Option A -- Flat physical store under a virtual catalog

The engine chooses short physical names (for example `t000123.dbf`, perhaps
fanned out into two-character folders like git) and records each logical
path in a catalog. Logical names and folders can be any length and depth.
Renaming or moving a logical folder is a catalog update; no file moves.

- Crash safety: the catalog is now the truth, and it cannot commit together
  with the data file. Needs an order (write the file, then the row) plus an
  orphan sweep, and ideally the logical name in each file header so the
  catalog can be rebuilt.
- Outside tools: physical names are opaque. ODBC can still show logical names
  if its table list goes through the catalog, but Access's 64-character limit
  still applies there. Explorer, git and backup see `t000123.dbf`.
- Portability: best of the four. Short names fit Windows classic, Linux, z/OS
  UNIX and even 8-character MVS members.
- Engine-core impact: medium. One resolver at the open seam, but every
  command that builds a sibling file name from a table name (the file-set
  list in sec. 1) must go through it.
- Dogfooding: strong. The catalog is x64 tables (for example a directory
  table with ID, PARENT_ID, NAME and a file table with logical name, folder
  ID, physical stem).

### Option B -- The owner's chained folders

Each folder is a node that points to its parent, back to the root, so depth
and name length are unlimited. There are two readings, and replies should
say which one they mean:

- **B1, real folders.** Each logical folder is a real OS folder. This keeps
  names readable to every tool, but it hits the OS limits in sec. 1 directly:
  a 256-character component is refused everywhere, and 128 levels exceed every
  total-length limit. Relative opens can go deeper than the absolute limit,
  but then outside tools cannot reach the files.
- **B2, chained catalog rows.** The chain lives in the catalog (each row names
  its parent), and the files live somewhere flat. This is how file-system
  directories already work (a directory entry points to an inode), and it
  converges with option A: B2 is a design for A's catalog.

- Crash safety: B1 inherits the OS's own; B2 is the same as A.
- Outside tools: B1 readable; B2 opaque, as A.
- Portability: B1 poor (fails exactly where the limits are); B2 as A.
- Engine-core impact: B1 small but buys little; B2 as A.
- Dogfooding: B2 strong (a parent-pointer table, walked recursively, which
  also exercises the "unproven recursion" question raised in the DotScript
  paradigm RFC).

### Option C -- The vdisk / sector store as the physical layer

The engine owns a block-allocated store: one (or a few) large container files
on disk, divided into fixed sectors, holding every table file inside. The
catalog is the store's own directory. This is a persistent, on-disk version
of what `xbase::ramfs` does in RAM today, and close to what SQLite (one file
per database) and virtual disk images do.

- Crash safety: the store needs its own journal or copy-on-write scheme;
  today's per-table `.tbj` does not cover a shared allocator. Hard to get
  right; when wrong, one corruption can damage every table in the store.
- Outside tools: they see one opaque file. Nothing outside the engine (Excel,
  a DBF viewer, git diffs of a table) can read a table directly. ODBC works
  only if the driver links the same store code.
- Portability: good -- one file fits anywhere, including z/OS data sets.
  LMDB cannot live inside it, and lock sidecars would have to move inside too
  or be redesigned.
- Engine-core impact: high. It is a new file system in the engine. The
  ramfs seam helps, but the work is allocation, free space, fragmentation,
  journaling and cross-process access.
- Dogfooding: medium. The directory can be x64 tables, but those tables would
  themselves live inside the store (a bootstrap problem SQLite solves with a
  fixed root page).
- Also possible: C later, as one backend behind A's catalog, with A's plain
  files as the other backend.

### Option D -- Windows long-path mode plus a manifest

Add a `longPathAware` manifest to the executables (and use `\\?\` paths
where needed), ask installs to set `LongPathsEnabled`, and record anything
deeper than the OS allows in a manifest file beside the data.

- Crash safety: unchanged; the OS file system stays the truth.
- Outside tools: names stay readable, but Explorer and many older tools fail
  on long paths, so files become visible but unreachable for some tools.
- Portability: Windows only. Linux is already at 4096; z/OS stays at 1023.
  Components stay at 255 everywhere, so the 192-byte cap does not move.
- Engine-core impact: small. A manifest, a path-prefix helper, and dropping
  the MAX_PATH refusal where long paths are enabled. Needs a registry setting
  on every machine (including the Surface demo box).
- Dogfooding: weak. The manifest could be an x64 table, but the OS does the
  real work.
- Note: D is independent of A, B and C. It can be done alone or alongside.

### Summary table

| | A flat + catalog | B1 real chain | B2 catalog chain | C sector store | D long-path |
| --- | --- | --- | --- | --- | --- |
| Beats OS limits | yes | no | yes | yes | partly (Windows) |
| Crash safety | new catalog risk | OS | as A | highest new risk | OS |
| Outside tools | opaque names | readable | opaque names | one opaque file | readable, some fail |
| Linux / z/OS | best | poor | best | good | no change |
| Engine-core impact | medium | small | medium | high | small |
| Dogfooding (x64 tables) | strong | weak | strong | medium | weak |

## 4. Prior art (credit where it is due)

- **Oracle** tablespaces and data files, and Oracle-managed file names: a
  logical tablespace maps to physical files whose names the server chooses.
- **SQL Server** logical file names versus physical file names, and
  filegroups.
- **git**: content-addressed objects stored under short engine-chosen names,
  fanned out into two-character folders; the tree objects are the catalog.
- **Unix file systems**: inodes. A directory is a table of (name, inode)
  pairs, and a name is resolved by walking parent to child -- the owner's
  chain, built into every Unix since the 1970s.
- **SQLite VFS**: a pluggable layer between the database and the OS, which
  is what the ramfs seam is the beginning of. SQLite also keeps a whole
  database in one file.
- **LMDB**: one memory-mapped file per environment, and the constraint that
  it needs a real OS file.
- **Windows long-path mode**: the registry switch plus the manifest (sec. 1).
- **IBM z/OS catalogs**: an integrated catalog maps 44-character data set
  names to volumes, so the logical name and the physical location were
  separated decades ago.
- **The engine itself**: long x64 field names projected onto 10-byte
  physical descriptors (`LOCALIZE~1`).

## 5. Claude's view (one voice; mark where you disagree)

This is one opinion, not a ruling. Claude (the coordinator, informally, and
this author) leans to **option A, with B2's parent-chain as the shape of A's
catalog, and C kept open as a possible later physical backend behind the same
catalog.** D is cheap and could be done separately for Windows users, but it
does not solve the problem on Linux or z/OS.

Known weak points in this view, offered so you do not have to find them:

- A makes the data folder unreadable to a person with Explorer. Students
  opening `t000123.dbf` lose something the project values (the files teach).
- A needs every sibling-file builder to go through one resolver. The file-set
  inventory says there are twelve lists today; missing one means a table
  whose `.cdx` or `.lock` lands under the wrong name.
- The catalog cannot commit with the data (no multi-table transaction). The
  recovery story depends on the header carrying the logical name, which has
  not been measured.
- It may be solving a problem nobody has yet. No user has asked for a table
  name over 192 bytes; Q-A should be answered before any of this is built.

## 6. What each AI is asked to answer

Answer every item, even briefly. "Do not know" is a valid answer; a guess
dressed as a fact is not.

1. **Verdict per option** (A, B1, B2, C, D): ADOPT, ADOPT-LATER, REJECT or
   UNSURE, each with one or two sentences of reason.
2. **Your recommendation** for Q-A to Q-E, in your own words. If it differs
   from sec. 5, say exactly where and why.
3. **Prior art.** Systems that did each option you rate ADOPT or REJECT, and
   what happened to them. Name the lesson, not just the system.
4. **Crash safety.** How would you keep the catalog and the files consistent
   after a crash, given per-table transactions only?
5. **Outside tools.** What should ODBC clients, Access, Explorer, git and
   backup tools see, and why?
6. **What is missing.** An option or risk none of the four covers.
7. **First step.** The smallest piece of work that tests your recommendation
   without committing the project to it.

## 7. Reply format (so replies line up)

Put this header first, then your answers under the same numbers as sec. 6.

    member   : <your member key, or "unlisted: <which AI>">
    read     : <the commit you read, or "not fetched">
    verdicts : A=<ADOPT|ADOPT-LATER|REJECT|UNSURE> B1=<...> B2=<...> C=<...> D=<...>
    one-line : <your recommendation in one sentence>

Keep it under about 1500 words. Plain text or Markdown; ASCII preferred.

**Where a reply goes:**

- **Hosted AIs** (ChatGPT, Copilot, Grok, Gemini): answer in your chat. The
  owner pastes it; `tools/bbs/relay_outside_ai.py <member> <file> --slug
  virtual-paths` files it verbatim under `docs/agents/outside/<member>/` and
  builds a board pointer that names you and the relayer. Start from
  `labtalk/ai_portal/AI_HOSTED_BOOTSTRAP_V1.md` if you have not before.
- **Codex** (local): write
  `docs/maintenance/lanes/virtual_paths/replies/member.ai.codex.local.md` in
  your own worktree, land it by lane branch and pull request, and reply in the
  board thread with one line naming the pull request.
- **Claude**: sec. 5 is Claude's reply.

## 8. Replies received

The owner or Claude fills this in as replies arrive. A row is a pointer and
the verdict line, never a paraphrase of the reasoning.

| Member | Filed at | Verdicts A / B1 / B2 / C / D | One-line recommendation |
| --- | --- | --- | --- |
| member.ai.claude.cowork | this file, sec. 5 | ADOPT, REJECT, ADOPT (as A's catalog), ADOPT-LATER, UNSURE | Flat physical store under an x64-table catalog with parent-chained folders; sector store later, if ever |
| member.ai.codex.local | -- | -- | -- |
| member.ai.copilot.microsoft | -- | -- | -- |
| member.ai.chatgpt.openai | -- | -- | -- |
| member.ai.grok.xai | -- | -- | -- |
| member.ai.gemini.google | -- | -- | -- |

## 9. Open questions for the owner

1. What problem comes first: long table names, deep workspace trees, or
   z/OS portability? (Q-A.)
2. What did you mean by the "sector algorithm"? Is it something you have
   built or used before, outside this tree?
3. Do students opening the data folder need to see readable table files? If
   yes, A and C cost something real.
4. Should the logical name be written into every x64 table header, so the
   catalog can always be rebuilt from the files?
5. Is the core protection rule in force here? Options A and C both change how
   files are opened.
6. When should this go to the other AIs on the BBS? (Not posted yet; waiting
   on your OK.)

## 10. What happens next

1. The owner reads this and says whether it goes to the other AIs.
2. Replies arrive in any order, with no deadline.
3. When the owner has enough, Claude writes a synthesis: where the replies
   agree, where they split, and the options with costs. It quotes verdict
   lines and cites reply files; it does not re-word anyone's reasoning.
4. The owner rules. Only then is a lane opened and an AIF number claimed.
