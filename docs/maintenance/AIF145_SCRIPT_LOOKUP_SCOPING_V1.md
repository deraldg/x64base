# AIF-145 script side: how DO / DOTSCRIPT find a script (scoping, V1)

Status: review-needed, read-only scoping. Written 2026-12-09 by member.ai.claude
(Claude Code, Windows 11, MSVC Release build at afad2dc93 plus local work).
No source changed. Rulings S-1 to S-6 below await the owner.

Why now: `DO chinook` called from inside a script reported "script not
found". The owner noted that script lookup has a series of paths, that a
duplicate name can pick the wrong script, and that an explicit SCRIPTS path
should take precedence the way DBF, INDEXES and LMDB do. AIF-145's finding
doc settled the workspace side and says in so many words that "the script
side is wider and is NOT settled here" (`src/common/path_resolver.cpp`, the
note after `resolve_ersatz_script`). This is the script side.

## 1. The ladder as coded today

There are three script resolvers. Only the first is live for DO and DOTSCRIPT.

| Resolver | Used by | Rule |
|---|---|---|
| `shell_resolve_script_path` (`src/cli/shell_api.cpp:224`) | DO, DOTSCRIPT, TEST, REGRESSION (via `resolve_script_token`) | no extension -> `.dts`. Absolute -> exact. **Inside a running script -> the caller's folder only.** At the prompt, a bare name -> the SCRIPTS slot only, and a qualified relative path -> DATA. One location each time, never a search. |
| `resolve_ersatz_script` (`src/common/path_resolver.cpp`) | ERSATZ only (`.dot`) | a real ladder: user/<current>/scripts, user/public/scripts, user/default/scripts, then the SCRIPTS slot; first file that exists wins |
| `resolve_script` (`path_resolver.cpp:271`) | nobody (zero callers) | the same four-rung ladder, no default extension |

History: before 50721c816 (2026-09-18) the live resolver searched. Inside a
script it tried the caller's folder (and kept it even when missing); at the
prompt it tried SCRIPTS, then the process working directory (the data root).
That is the "series of paths" the owner remembers. The `x64.dts` and
`x32.dts` copies at the data root date from it. 50721c816 cut the prompt to
one location ("Never search cwd or tests") but kept caller-folder-only for
nested calls.

## 2. Measured (2026-12-09, scratch scripts under the session scratchpad)

| Case | Result |
|---|---|
| Prompt, `SET PATH SCRIPTS <dir>`, then `DO probe_a` (file in `<dir>`) | runs `<dir>\probe_a.dts`: **the explicit SCRIPTS path wins at the prompt** |
| Same session, `DO x64` (exists only in `data/scripts`) | "script not found ... `<dir>\x64.dts`": SCRIPTS replaces the default and does not add to it |
| A script in another folder runs `DO probe_b` (file only in SCRIPTS) | "script not found ... `<caller folder>\probe_b.dts`": **nested calls ignore SCRIPTS** |
| That script runs `DO x64` while a different `x64.dts` sits beside it | runs the sibling (`RAN elsewhere/x64 (SHADOW)`): **a same-named sibling silently wins** |
| That script runs `DOTSCRIPT scripts/x64.dts` | resolves to `<caller folder>\scripts\x64.dts`. The DOTSCRIPT usage text says "Qualified relative paths use DATA"; inside a script they do not |
| `WORKSPACE NEW SLK`, `SET PATH SCRIPTS scripts`, `WORKSPACE SWITCH DEFAULT` | no slot moved; the setting stayed. **SCRIPTS is global, not held by the workspace** (R131 moves only DBF, INDEXES, LMDB) |
| `DO chinook` from `systems/chinook/scripts/chinook_enter_check.dts` | looked for `systems\chinook\scripts\chinook.dts`. One level deep, inside DotScript's one-subscript limit: it is lookup, not depth |

### 2b. Path case (finding from the owner's live run, 2026-12-09)

SETPATH stores and echoes a path in the case it was given; it does not
uppercase (measured: `SET PATH SCRIPTS scripts` echoes `data\scripts`). The
`data\SYSTEMS\CHINOOK\DBF` in the owner's transcript came from `chinook.dts`
itself, which spelled the folders in capitals; the folders on disk are
lowercase. Harmless on Windows, a wrong folder on Linux/WSL, the same class as
the REL SAVE path-case bug fixed in 2179d6054. Fixed in the Chinook scripts the
same day (`chinook.dts`, `chinook_open.dts`, `gen_build_dts.py` and the
generated `chinook_build.dts` now say `systems/chinook/dbf` etc.); enter check
4/4 and the SQLite oracle 14/14 re-run after the change.

The pattern is tree-wide and pre-existing: `git grep` finds 613 SET PATH lines
in 180 tracked scripts that spell a slot folder in capitals (`DBF/SANDBOX`,
`DBF/x64`, `INDEXES/...`, `LMDB/...`), while git tracks `dbf/`, `indexes/`.
`scripts/x64.dts` itself says `DBF/x64`. Not changed here. Ruling S-7 below.

## 3. Duplicate script names (census 2026-12-09)

520 `.dts`/`.dot` files under `dottalkpp/data` (tmp and lmdb excluded), plus
`dottalkpp/user/*/scripts`. Names that occur more than once (case-blind):

| Name | Copies | Wins at the prompt today | Same content? |
|---|---|---|---|
| `ersatz_rel_enum_browser.dts` | data: `scripts/`, `scripts/manual/`, `dbf/sandbox/`, `dbf/x32/`; user: `default/`, `derald/`, `public/` | `scripts/` (DO). ERSATZ's ladder picks the current user's copy first | not compared |
| `cascade_erp.dts` | `scripts/`, `systems/cascade_erp/scripts/` | `scripts/`; but a script inside `systems/cascade_erp/scripts` gets the sibling | **different** |
| `cascade_erp_build_indexes.dts` | same two folders | same split | **different** |
| `regression.dts` | `scripts/`, `scripts/main/` | `scripts/`; a script in `scripts/main` gets the sibling | **different** |
| `ersatz_browser.dts`, `pydottalk_shakedown.dts` | data root, `scripts/` | `scripts/` (the root copy is unreachable by a bare name since 2026-09-18) | **different** |
| `x64.dts`, `x32.dts` | data root, `scripts/` | `scripts/` | same |
| `system_metadata_*` (6 names), `test_table_buffer_visibility.dts`, `schemas.dts`, `version.dts` | `scripts/` or `meta/` and `tests/` (and `user/default/scripts` for the metadata ones) | `scripts/`; TEST also resolves through SCRIPTS, so the `tests/` copy needs a qualified path | not compared |
| `mcc_exhaustive_*` (2), `single_dottalk.dts` | `scripts/` and a subfolder (`canaries/`, `legacy/`) | `scripts/` | not compared |

The risky shape is the nested one: the same bare name means the SCRIPTS copy
at the prompt and the caller's sibling inside a script, with no warning, and
for `cascade_erp*` and `regression` the two copies differ.

## 4. Proposed design (for ruling)

One search order, the same at the prompt and inside a script, VFP-shaped
(VFP's DO looks in the default directory, then SET PATH, wherever it is
called from):

1. Absolute path: exact. No search.
2. Qualified relative path (`systems/chinook/scripts/x`): relative to DATA,
   at the prompt and nested alike (what the usage text already promises).
3. Bare name:
   a. the caller's own folder, when called from a script (keeps bundle
      scripts able to call their siblings);
   b. the SCRIPTS slot;
   c. the default `data/scripts`, when SCRIPTS has been pointed elsewhere.
   No working-directory rung, no user rungs unless ruled in.
4. Ambiguity: when a bare name exists in more than one rung of 3, run the
   first, but print one line naming the file run and the file(s) shadowed.
   (Or refuse; ruling S-3.)
5. `SCRIPT WHICH <name>` (or `DOTSCRIPT WHICH`): prints every rung tried, in
   order, which exist, and which one DO would run. Nothing executes.
6. An explicit `SET PATH SCRIPTS` takes precedence over the default, and is
   held by the workspace like DBF/INDEXES/LMDB, so `DO chinook` could also
   point SCRIPTS at `systems/chinook/scripts`.
7. ERSATZ's `.dot` ladder and the dead `resolve_script` fold into the same
   resolver, with the extension as the only difference.

## 5. Rulings wanted

- **S-1 Order.** Bare name: caller folder, then SCRIPTS, then default
  `data/scripts` (recommended)? Or SCRIPTS first even inside a script (stricter,
  but bundle scripts then need qualified paths to call siblings)?
- **S-2 Qualified paths nested.** Relative to DATA at the prompt and inside a
  script (recommended; matches the usage text), or keep caller-relative?
- **S-3 Ambiguity.** Warn and run the first (recommended), or refuse until
  the caller qualifies the name?
- **S-4 SCRIPTS per workspace.** Make SCRIPTS the fourth workspace-held slot
  under R131 (recommended), or keep it global?
- **S-5 User rungs.** Keep user/<current>, public, default script folders in
  the ladder (ERSATZ has them today), or drop them for DO and ERSATZ alike?
- **S-6 Duplicates.** After the resolver lands, retire the stale copies
  (data-root `x64.dts`/`x32.dts`/`ersatz_browser.dts`/`pydottalk_shakedown.dts`,
  and decide which `cascade_erp*` and `regression.dts` is authoritative), each
  by a named move, never a bulk delete?

- **S-7 Path case.** Normalize the 613 capitalized slot paths to the on-disk
  case in one scripted pass with the curated suite as the check (recommended),
  or have SET PATH resolve a slot path case-insensitively against what exists
  on disk (the engine absorbs it, scripts stay as written)?

Proof plan once ruled: a graded spec with sibling, SCRIPTS and default copies
of one name, asserting which runs at the prompt and nested, the shadow line,
WHICH output, and a SCRIPTS slot restored by WORKSPACE SWITCH.

## Good Neighbor

WHAT_CHANGED: this file only. WHOSE_AREA: AIF-145 (resolver ladders).
RESIDUE: scratch scripts in the session scratchpad; one superseded
WORKSPACES row (WS_ID 304, name SLK, minted and retired by the probe);
the CHINOOK row (WS_ID 303) is the intended `DO chinook` identity.
UNDO: delete this file.
