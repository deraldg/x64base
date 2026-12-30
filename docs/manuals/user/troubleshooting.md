---
page_id: USER-TS-01
title: Troubleshooting and known issues
audience: all users
status: DEVELOPMENT-RUNTIME-VERIFIED
maturity: M3
last_verified: 2026-12-24
runtime_scope: "Windows x64; release v1.4.0-beta (beta 1.e, b82e4015)"
anchor: ANCHOR-USER-TROUBLESHOOTING
---

# Troubleshooting and known issues

The user-manual proof runs of 2026-12-06 measured each item below. **Known
issues** are engine bugs being fixed (owner ruling 2026-12-06: pages teach
only the forms that work, and the bugs are listed here). When a fix lands,
its row moves to **Fixed** and the page that names it is updated. Seven issues
(KI-1..KI-7) were found; six were fixed in c53e59e04 and proven by a green
rerun. The two rows still open are tracked as open items OI-053 and OI-054.

## Known issues

| ID | Symptom | Use instead |
| --- | --- | --- |
| OI-053 | `SET ECHO ON` does not echo commands in a `--script` run. | Add ECHO markers to the script |
| OI-054 | Bare `SMARTLIST` prints its usage before the listing. | `SMARTLIST ALL` or `SMARTLIST <n>` |

## Fixed (c53e59e04, shipped in v1.3.0-beta)

- **KI-1:** plain `CONTINUE` after `LOCATE` now finds the next match.
- **KI-2:** `LIST NEXT <n>` lists n records.
- **KI-3:** LOCATE and CONTINUE both follow the active order.
- **KI-4:** `INDEX ON <f> TAG <f>` on an x64 table adds the tag to the
  table's CDX, builds it and sets the order; a mismatched tag name is refused
  with a hint ([Indexes and orders](indexes-and-orders.md)).
- **KI-5:** `DOTSCRIPT ... OUT <file>` captures the full output.
- **KI-7:** HELP CONTINUE, HELP INDEX ON, HELP SET ORDER (`TO TAG`) and
  HELP DOTSCRIPT (`OUT`) are corrected, and INDEX STATUS reports the order.
  KI-6 is still open as OI-053, and the bare-SMARTLIST part of KI-7 as OI-054.

Green run: `proofs/user_known_issues_v1.dts` and
`proofs/user_known_issues_v1.console.txt` (rerun 2026-12-24 on release v1.4.0-beta, beta 1.e b82e4015).

## Common surprises (by design)

- **No records, or only one, from LIST.** Plain LIST starts at the current
  record and hides deleted records. Use `GO TOP` and then `LIST ALL`.
- **Deleted records don't show.** SET DELETED starts ON, the opposite of
  classic xBase. Run `SET DELETED OFF`. (`HELP SET DELETED` shows the
  default.)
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
- **`SET PATH` warns `path does not exist`.** On a fresh install the scratch
  folder does not exist until the first write creates it; the warning is
  harmless.
- **A Bible verse and a tree at startup.** `dottalkpp\bin\init_interactive.ini`
  prints them. Edit that file if you don't want them.
