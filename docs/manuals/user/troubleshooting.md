---
page_id: USER-TS-01
title: Troubleshooting and known issues
audience: all users
status: DEVELOPMENT-RUNTIME-VERIFIED
maturity: M3
last_verified: 2026-12-06
runtime_scope: development, Windows x64, build beta 1.c 23452b21
anchor: ANCHOR-USER-TROUBLESHOOTING
---

# Troubleshooting and known issues

The user-manual proof runs of 2026-12-06 measured each item below. **Known
issues** are engine bugs being fixed (owner ruling 2026-12-06: pages teach
only the forms that work, and the bugs are listed here). When a fix lands,
its row is removed and the page that names it is updated.

## Known issues

| ID | Symptom | Use instead |
| --- | --- | --- |
| KI-1 | Plain `CONTINUE` after `LOCATE` reports "not found" when a later record matches. | `CONTINUE FOR <same condition>` |
| KI-2 | `LIST NEXT <n>` ignores n and lists up to 20 rows. | `DISPLAY` with `SKIP`, or `LIST FOR` |
| KI-3 | Under an active order, LOCATE stops at the first match in physical order, but CONTINUE FOR follows the order, so matches are skipped. | `SET ORDER TO 0` before LOCATE, or SEEK |
| KI-4 | `INDEX ON <f> TAG <t>` on an x64 table writes `<t>.inx`, which SET INDEX refuses; SET ORDER TO TAG then looks for `<table>.cdx`. | `CDX CREATE`, `CDX ADDTAG`, `BUILDLMDB` ([Indexes and orders](indexes-and-orders.md)) |
| KI-5 | `DOTSCRIPT ... OUT <file>` captures only part of the output, mostly LIST and STRUCT. | Redirect the console: `dottalkpp.exe --script x.dts > x.txt 2>&1` |
| KI-6 | `SET ECHO ON` does not echo commands in a `--script` run. | Add ECHO markers to the script |
| KI-7 | Some HELP is wrong or missing: HELP CONTINUE describes a loop verb; HELP INDEX ON finds nothing; HELP SET ORDER omits `TO TAG`; HELP DOTSCRIPT omits OUT; INDEX STATUS prints usage. Bare SMARTLIST prints its usage before the listing. | These pages, and `DOTSCRIPT USAGE`, `CDX USAGE` |

## Common surprises (by design)

- **No records, or only one, from LIST.** Plain LIST starts at the current
  record and hides deleted records. Use `GO TOP` and then `LIST ALL`.
- **Deleted records don't show.** SET DELETED starts ON, the opposite of
  classic xBase. Run `SET DELETED OFF`.
- **"No table open." after PACK.** PACK closes the table. Run `USE <table>`.
- **SEEK prints its usage text.** No order is active. Use `SEEK <field>
  <value>`, or set an order first.
- **"SET ORDER: numeric tag orders not yet implemented".** Name the tag:
  `SET ORDER TO TAG <name>`.
- **Your table appeared under `build\src\Release`.** You started the exe from
  the build folder, so that folder became the data root. Start with
  `datarun.ps1`.
- **A DOTSCRIPT relative path is not found.** DOTSCRIPT resolves relative
  paths against the data root, not the folder you started in. Give an
  absolute path.
- **`[APPEND TRACE]` lines on every APPEND.** The diagnostic trace is on
  unless `DOTTALK_APPEND_TRACE=0` is set. `datarun.ps1` sets it for you.
- **A Bible verse and a tree at startup.** `dottalkpp\bin\init.ini` prints
  them. Edit `init.ini` if you don't want them.
