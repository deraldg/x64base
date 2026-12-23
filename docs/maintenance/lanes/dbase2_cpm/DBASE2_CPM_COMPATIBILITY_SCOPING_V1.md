# dBASE II (CP/M) compatibility -- scope and plan, V1

- Status: the owner chose "Reader and family tree" on 2026-12-22 PT. That
  answers D2-a to D2-d and D2-h as recommended. The read-only reader (DQ-0269)
  is built; what it does is in section 10. D2-e and D2-f were settled on
  2026-12-23 PT and the RunCPM check is done (section 11). D2-g still waits.
- Lane: AIF-212 (`dbase2_cpm`). Items: DQ-0269 to DQ-0272.
- Owner, 2026-12-22 PT: "new aif number" (with a pasted outline from another
  AI: run dBASE II in RunCPM, then read its files with DotTalk++); "it would add
  a lot of depth to our history"; "8 bits to ARM"; "we cover 16,32, and x64base
  is 64."; "we can show all of the branches like xbase++ and harbour etc".
- Parent idea: `X32_TRADITIONAL_XBASE_SUPPORT_LANE_V1.md`, milestone M2
  (read-only preservation bridge) and its rule that proof needs real old files.

## 1. The answer to the open question

**Before this lane, DotTalk++ did not read a dBASE II file. It refused it cleanly.**
The reader in section 10 changes that; this section is the measurement it started from.

Measured 2026-12-22 PT on Linux (preset `core`, development 1bfdb85e1), with a
2,048-byte dBASE II file from the MIT-licensed `infused/dbf` project
(`spec/fixtures/dbase_02.dbf`, SHA-256 `aef6c148...47998`):

    . USE D2.dbf
    Open failed: Unsupported DBF version: 0x02

The file was not changed, and no table was left open. The refusal is
`vfp_loader::readHeader` in `include/xbase_vfp.hpp`. `tools/fullstack_docs/dbfread.py`
fails on the same file with an IndexError.

The same run over that project's other files:

| Version byte | Format | Result |
| --- | --- | --- |
| 0x02 | dBASE II (the byte is also used for FoxBASE) | refused |
| 0x03, 0x83 | dBASE III, without and with memo | opens |
| 0xF5 | FoxPro 2.x with memo | opens |
| 0x30, 0x31, 0x32 | Visual FoxPro | opens |
| 0x8B, 0x8C | dBASE IV and later | refused |

"Opens" means USE and the record count. It is not a claim about every value.

## 2. What is different in a dBASE II file

Read from the bytes of the real file, and matching two independent descriptions
(HelpPC's dBASE page; the "DBPROG.TIP" note on the CP/M CD-ROM).

| | dBASE II | dBASE III and later (what the engine reads) |
| --- | --- | --- |
| Record count | 2 bytes at offset 1, so 65,535 at most | 4 bytes at offset 4 |
| Last update | month, day, year at offset 3 | year, month, day at offset 1 |
| Record length | 2 bytes at offset 6 | 2 bytes at offset 10 |
| Field descriptors | 16 bytes each, from offset 8, 32 at most | 32 bytes each, from offset 32 |
| First record | always offset 521 | stored in the header |
| Field types | C, N, L | C, N, L, D, M and more |
| Memo fields, date type | none | yes |

Three things a reader must get right:

1. **The header cannot be read through the existing 32-byte structure.** Every
   number sits somewhere else.
2. **Bytes after the last record are leftovers.** In the real file, record 9 is
   followed by the end mark (0x1A) and then old data. Only the header count is
   right.
3. **Field names may contain a colon** (`EMP:NMBR`, `ZIP:CODE`, `START:PAY`).

**The record part needs no new code.** As a test, the same file was given a
dBASE III header outside the engine, with the records untouched. DotTalk++ then
listed all 9 records, `COUNT FOR PAYRATE > 20` gave 4 and SQLSEL returned the
same 4 rows. The colon was the one failure: `? EMP:NMBR` could not be evaluated
and `LIST FOR EMP:NMBR = 7` was refused ("unexpected character ':'").

## 3. What already exists

| Need | Already there |
| --- | --- |
| Header tables with byte offsets, generated code, big-endian safe | `src/formats/spec/dbf_header.json` -> `include/xbase/formats/dbf_header.gen.hpp`; codec test `src/tests/test_format_codec_dbf_header.cpp` |
| One place that picks the reader by version byte | `DbArea::readHeader` / `readFields` in `src/xbase/dbf_file.cpp` |
| Open a table that can never be written | `OpenMode::ReadOnly`, checked by the write paths |
| Copy an old table into a new one | `COPY TO ... AS`, IMPORT, DDL |
| Old text in its own code page | `CODEPAGE` and the `.cpg` file (DQ-0243) |
| Old-screen look | `src/cli/retro_screen.cpp` has a CP/M 2.2 screen |
| History pages | site: `foxpro-sql-history`, `memo-file-history` (has a dBase II section), `historical-family-tree` (our own source only) |
| ARM end of the story | PR 695, first Android (Termux) runtime evidence, open |
| dBASE II header reader, dBASE II test file, CP/M emulator | **nothing** |

## 4. The outside pieces, checked

| Piece | Finding |
| --- | --- |
| RunCPM | MIT license. Its readme names dBase II as a program to run on it. Each CP/M drive is a plain folder (`A/0`), so files copy in and out with no disk image. `AUTOEXEC.TXT` runs one command at start. The readme does not describe feeding it scripted input, so a fully automatic run is unproven. Not downloaded, not run. |
| dBASE II itself | Proprietary. No free license found. WinWorld carries CP/M-80 versions (2.35, 2.40, 2.41, 2.43) but states no license; its "abandonware" label is not one. |
| `infused/dbf` file | MIT. Real data shape, but it holds names, addresses and SSN-shaped numbers. Fine to test with, wrong to publish in our repository. |
| `kz80_db` | BSD-3 clone of a dBASE II subset. Its own readme describes the record length as one byte at offset 7, which does not match the real file. Not usable as proof. |

So the emulator is free, and the program that runs in it is not. A legal copy is
one the owner already has (an original disk) or buys.

## 5. The plan

| Step | Item | What | Proof |
| --- | --- | --- | --- |
| 1 | DQ-0269 | Read-only dBASE II reader | New spec `DBASE2_READ`: field list, count, GO/SKIP/TOP/BOTTOM, deleted rows, numbers, every write command refused, file bytes unchanged |
| 2 | DQ-0270 | Real files made by dBASE II in RunCPM on Grimwood | What dBASE II lists equals what DotTalk++ lists |
| 3 | DQ-0271 | Write a dBASE II file and open it in dBASE II | dBASE II lists, edits and packs our file |
| 4 | DQ-0272 | xBase family tree: page and diagram | Every date and parent link has a source |

Steps 1 and 4 need neither RunCPM nor dBASE II.

**Step 1 in detail.** Add the 8-byte header and 16-byte descriptor to
`dbf_header.json`, a loader beside `vfp_loader`, and one branch in each of the
two functions in `dbf_file.cpp`. Before it accepts a file, the loader checks that
the field lengths plus one equal the record length, and that the file is long
enough for the count. A file that fails is refused, never guessed at. This is
engine core, so it needs the owner's OK first.

**The step 1 test file** is written by us from the published layout, with our
own student rows, a deleted row, a logical field, a colon name and leftovers
after the end mark. Such a file proves our reading of the layout. Only step 2
proves dBASE II agrees.

## 6. The bit story

"8 bits to ARM" holds up, with one line to keep straight: the bits of the
**machine** and the size of the numbers in the **file** are different things.

| Era | Machine | File | DotTalk++ today |
| --- | --- | --- | --- |
| 8-bit | Z80, CP/M | dBASE II, 16-bit record count | refused; step 1 |
| 16-bit | DOS | dBASE III, 32-bit record count | opens |
| 32-bit | Windows | Visual FoxPro | opens |
| 64-bit | x64 | x64base, 64-bit record count | native |
| ARM | Android | the same x64base files | evidence in PR 695, not merged |

## 7. The family tree (step 4)

A page and a Mermaid diagram of the xBase family, each branch with its vendor,
year, parent, license, source, and whether DotTalk++ reads its files. The rows
live in a table; the diagram is generated from it.

**Not the same as the existing page.** `historical-family-tree` is the lineage
of our own 1990s source. The new page needs a different name, such as "The
xBase family", and the two should link to each other.

Starting rows. "To check" means no primary source has been read yet; the years
below come from Wikipedia's dBASE and Harbour pages and are leads, not facts.

| Branch | Lead | Still to check |
| --- | --- | --- |
| JPLDIS -> Vulcan -> dBASE II | JPLDIS at JPL, 1971; Vulcan and dBASE II by Wayne Ratliff | dBASE II release date; Ratliff interviews |
| dBASE III, IV, later Windows versions | 1984; 1988; Borland; dBase LLC | who holds the rights now |
| FoxBASE -> FoxPro -> Visual FoxPro | Fox Software; Microsoft in 1992 | reuse the sources on `foxpro-sql-history` |
| Clipper | Nantucket; later Computer Associates | dates |
| Harbour, xHarbour | Harbour began 1999; xHarbour is a fork of it | xHarbour date, licenses |
| Xbase++ | Alaska Software, commercial | dates; whether Clipper is the parent |
| X# | 2015, .NET | parents, license |
| x64base | first written about 1993, resurrected 2025 (owner) | inspired by FoxPro, no shared code |

Case HIST-040 (`docs/cases/CASE_HIST_040_XBASE_MAJOR_PLATFORM.md`) is still
marked "needs source review". The same sources can settle both.

## 8. Rulings asked for

| # | Question | Recommended |
| --- | --- | --- |
| D2-a | Build the reader (engine core)? | Yes, read-only |
| D2-b | Which files does 0x02 cover? | dBASE II layout only; anything else with that byte is refused |
| D2-c | Colon in field names | Show the name as stored; accept `_` for `:` when typed in an expression (`EMP_NMBR`); if that clashes with a real field, say so |
| D2-d | Test file in the repository | Our own, not the `infused/dbf` one |
| D2-e | Where dBASE II comes from | A copy the owner holds; never put in the repository, a release or a download |
| D2-f | RunCPM on Grimwood | Yes, for step 2, after the owner approves that download |
| D2-g | Writing dBASE II files | Parked until step 2 passes |
| D2-h | Family tree | Yes, as its own item, shown in dev before publishing |

## 9. Not in this lane

dBASE II indexes (`.NDX`) and command files (`.CMD`/`.PRG`), dBASE IV files
(0x8B, 0x8C), and any change to how other formats are read.

## Sources

- HelpPC 2.10, dBASE file header structure: https://people.cs.nycu.edu.tw/~lwhsu/course/os/helppc/dbase_files.html
- "DBPROG.TIP", CP/M CD-ROM: https://discmaster.textfiles.com/view/7022/CPM_CDROM.iso/lambda/soundpot/a/dbtips.lbr/DBPROG.TZP/DBPROG.TIP
- `infused/dbf`, MIT, Keith Morrison: https://github.com/infused/dbf
- RunCPM, MIT: https://github.com/MockbaTheBorg/RunCPM
- WinWorld, dBASE II: https://winworldpc.com/product/dbase/ii-v2x
- `kz80_db`, BSD-3: https://docs.rs/crate/kz80_db/latest
- Library of Congress, 0x02 listed as FoxBASE: https://www.loc.gov/preservation/digital/formats/fdd/fdd000325.shtml
- Wikipedia, leads only: https://en.wikipedia.org/wiki/DBASE and https://en.wikipedia.org/wiki/Harbour_(programming_language)

## 10. The reader as built (DQ-0269, 2026-12-22 PT)

Code: `include/xbase_dbase2.hpp` (loader), two records in
`src/formats/spec/dbf_header.json`, one branch each in `DbArea::readHeader` and
`DbArea::readFields`, and the read-only decision in `DbArea::open`.

- **A file is checked before a row is shown.** Field names, types and widths,
  the sum of the widths against the record length, and the file size against the
  record count. Anything that does not add up is refused with the reason (D2-b).
- **Read-only from the first byte.** The file is never opened for writing, so
  the write commands are refused by the checks the engine already had. DELETE
  and RECALL now say "table is read-only" instead of "0 deleted".
- **To edit, copy:** `COPY TO <file> AS X64`. A plain `COPY TO <file>` copies the
  dBASE II file byte for byte, and the copy is read-only too.
- **One difference from D2-c.** The engine shows and uses `EMP_NMBR`
  everywhere, not only in expressions, and USE prints which stored name each one
  stands for. Showing the colon would have meant changing the name lookup in
  about 20 places. A file where the change would make two names equal is refused.
- **Indexes** can be built over such a table; they are separate files.
- **Not stopped:** `CREATE` and `ERASE ... CONFIRM` replace or delete a dBASE II
  file by name, as they do any table file.

Proof: spec `DBASE2_READ` on our own handmade tables
(`tools/dbase2/make_dbase2_fixture.py`), which also hashes the files afterwards;
the codec test; and `dbase_02.dbf` from `infused/dbf`, read by hand (9 records,
`COUNT FOR PAYRATE > 20` = 4) and not copied here. Tables made by dBASE II
itself under our control are section 11.

## 11. Checked against dBASE II itself (DQ-0270, 2026-12-23 PT)

The owner approved the RunCPM download ("ok download runcpm") and pointed to his
own dBASE II copy. dBASE II 2.41 for CP/M (1 February 1984) ran in RunCPM 6.9
and made two tables from invented rows. DotTalk++ then read the same files.

| Table | What it tests | dBASE II | DotTalk++ |
| --- | --- | --- | --- |
| PEOPLE | 5 rows, one deleted, colon names, a negative and a zero | rows, delete mark, values | same rows, mark and values |
| PEOPLE | `SUM PAY:RATE` | 1171.59 | 1171.59 with `SET DELETED ON` |
| PEOPLE | `COUNT FOR PAY:RATE > 10` | 3, the deleted row counted | 3 with `SET DELETED OFF`, 2 with `ON` |
| WIDE | 32 fields, the most allowed; a row packed out, its bytes still after the end mark | 3 rows | the same 3 rows, all 32 fields |

- Both files hashed the same before and after DotTalk++ read them.
- **Deleted rows differ by design of dBASE II:** its `SUM` skips them and its
  `COUNT` includes them. In DotTalk++ one setting covers both.
- **Where it ran:** RunCPM and dBASE II ran in a Linux shell on Grimwood, and
  DotTalk++ in a Linux cloud build of the reader branch. RunCPM's own Windows
  program was built but not started yet.
- **Scripted input works.** RunCPM took its keys from a pseudo-terminal, which
  its readme does not describe.
- dBASE II is proprietary. Neither the program nor its disk images are in the
  repository, and the two tables stay on Grimwood.

RunCPM is by Marcelo Dantas (Mockba the Borg), MIT:
https://github.com/MockbaTheBorg/RunCPM, commit 3c11bdb2.
