# Xbase++ sample datasets: first look (DQ-0221)

Measured 2026-12-21 PT by Claude. Owner ask 2026-12-21 PT: "examine xbase++
(commercial product) datasets saved in d:\code\ccode\xbasepp_datasets, can we
read the dbf?"

## What is in the folder

`D:\code\ccode\xbasepp_datasets\data` (18 MB, 54 files, file dates 2023-01-13,
untracked and NOT ignored by git):

- `misc/` (Xbase++ samples): cars, customer (+ .dbt, custa/custb .ntx),
  dgetcust, mhelp (+ .fpt/.cdx), parts (+ 4 MB .fpt of PNG images),
  bmpdb (+ 11 MB .fpt of bitmaps).
- `northwind/dbf/`: Northwind as Visual FoxPro tables (13 .dbf, .cdx, .fpt),
  a VFP database container (northwind.dbc/.dct/.dcx), and an Advantage Data
  Dictionary (northwind.add/.ai/.am).
- `northwind/`: the same Northwind as `northwind.sqlite3.db`,
  `northwind.postgresql.sql` and a `northwind.pdf` diagram.

Header versions: 0x03 (dBASE III, cars/dgetcust), 0x83 (dBASE III + DBT,
customer), 0x30/0x31/0x32 (VFP, VFP autoinc, VFP varchar/varbinary).
Field types seen: C N D L M I Y W, plus VFP `_NullFlags`. Code page bytes:
0x00, 0x02 (850), 0x03 (Windows-1252), 0xC8 (Windows-1250).

## Can we read the DBF? Yes, all 20 tables

Run: Linux build `build-wsl-lean/src/dottalkpp` (built 2026-12-12, older than
today's development 8f36d1bae), on a scratch copy of the files.
Per table: USE, COUNT, LIST NEXT 2, GO BOTTOM, DISPLAY.

- All 20 tables open with record counts that match the header; first and last
  records read with the right values (cars 1500, orders 830, orderdetails 2155,
  customers 91, products 77, ...).
- VFP NULLs show as .NULL. (REGION, SHIPPEDDAT, FAX, HOMEPAGE).
- I (integer), Y (currency, e.g. FREIGHT 32.38), autoinc and text memos
  (employees.NOTES from .fpt) read correctly.

## Gaps found

1. Binary memo content is printed raw by DISPLAY (bmpdb.BITMAP, parts.BMPIMAGE
   are BMP/PNG bytes; ~230 KB of terminal noise). LIST shows "Memo", which is fine.
2. VFP W (blob) fields (categories.PICTURE, employees.PHOTO) show the 4 raw
   pointer bytes, not the blob. Relates to the BLOB type lane DQ-0084 (AIF-070).
3. LIST and DISPLAY on a 0-record table print "Internal error" and GO BOTTOM
   prints "GO: failed." (customercustomerdemo, customerdemographics).
   COUNT says 0 correctly.
4. Code page: Windows-1252/1250 bytes are passed through unconverted
   ("Mexico D.F." and "Constitucion" lose their accents: the raw bytes show as
   invalid UTF-8 on a Linux terminal). Windows console not checked.
5. Not tried yet: the .cdx (VFP compound index) and .ntx (Clipper/Xbase++
   DBFNTX) indexes, the VFP .dbc long field names (fields stay at 10 chars,
   e.g. COMPANYNAM), and the Advantage .add dictionary.

## Proposed steps for the item

1. Re-run the read pass on the current Windows build (dottalkpp.exe) and
   current Linux build, and keep it as a check script.
2. Oracle: compare every Northwind DBF table row by row with
   northwind.sqlite3.db (prior art: the SQLSEL/SQLite Cascade oracle,
   AIF-169, and the Chinook keys checks).
3. File fixes for gaps 1 and 3 (small), route gap 2 to DQ-0084, and scope
   gap 4 (code page on read) and gap 5 (CDX/NTX/DBC/ADD read-only) as their
   own items.

## Licensing (ruled by the owner 2026-12-21 PT)

A sample database is not public domain, so each source is ruled on its own:

- Northwind (Microsoft's Northwind Traders, first shipped as the Access
  sample): may be published for comparison work, but only from Microsoft's
  sql-server-samples repository (https://github.com/microsoft/sql-server-samples),
  which states its samples are under the MIT licence. Credit Microsoft with
  the MIT notice. The VFP DBF copy in xbasepp_datasets is not the published
  source.
- Xbase++ sample tables (cars, customer, dgetcust, mhelp, parts, bmpdb): ship
  with Alaska Software's commercial product; no public licence found. Local
  test input only; neither the data nor results built on it are published.
- The folder's SQLite and PostgreSQL Northwind copies: no source or licence
  attached; local oracle only.

The folder stays out of git (.gitignore). Credit Alaska Software for Xbase++
wherever these local findings are described.

## Results (2026-12-21 PT)

Run: tmp\Check-XBPP-Windows.ps1 on Grimwood, ccode c637cd8e3, dottalkpp.exe
built 2026-12-21 12:17 PM PT; Northwind compare tool tmp\xbpp_nw_compare.py
(EXPORT CSV MEMO TEXT vs the SQLite copy, row by row on the key, memo and
blob columns skipped).

- All 20 DBFs open with record counts matching their headers.
- Northwind: 13/13 tables compared, no difference caused by the DBF reader.
  Every difference is an edit in the SQLite copy: 2 extra customers (VALON,
  Val2), employee birth dates shifted about 20 years, "Westerns", apostrophes
  turned into "-", postal codes stored as numbers (leading zeros lost), line
  breaks in addresses, and 96 values that are not valid UTF-8.
- products.dbf holds DOS code page 850 text although its header says
  Windows-1252 (a mislabelled source file, not a reader fault).
- EXPORT writing raw memo pointer bytes into CSV: gone with MEMO TEXT.

Still open, filed as their own items:

- DQ-0240 LIST/DISPLAY/GO BOTTOM on a 0-record table: Internal error.
- DQ-0241 DISPLAY prints binary memo content raw.
- DQ-0242 VFP W (blob) fields not read from the .fpt (see DQ-0084).
- DQ-0243 DBF code page byte not honored on read: done 2026-12-22 PT (next section).
- DQ-0244 Read-only .cdx/.ntx/.dbc/.add: scoping, parked.

## Code page on read (DQ-0243, ruled 2026-12-22 PT)

Owner ruling 2026-12-22 PT: read each DBF file in its own code page, with an
override for a mislabelled file. No file on disk is rewritten.

How a text value (types C, V, M) is read, first match wins:

1. The override: a `<table>.cpg` file beside the table (the ESRI and GDAL
   convention), written by `CODEPAGE TO <page>`.
2. Text that is already valid UTF-8 is left alone. Measured 2026-12-22 PT over
   the 266 DBFs in git: 193 x64 tables carry header byte 0x03 (Windows-1252),
   and every accented value found in them is UTF-8 (Chinook, Northwind). The
   header alone would have garbled them.
3. The header byte (offset 29). A blank or unknown byte reads as Windows-1252.

Single-byte pages only: DOS 437, 737, 850, 852, 857, 861, 865, 866, Windows
874, 1250 to 1256. A double-byte page is refused by CODEPAGE and shown as
stored. COPY, SORT and ERASE treat the `.cpg` as part of the table.

Where it applies: LIST, DISPLAY and SMARTLIST (step 1); SQLSEL results, TUPLE,
BROWSE, SIMPLEBROWSER, SMARTBROWSER, BROWSETUI, and the text EXPORT writes to
CSV, PIPE, JSON, NDJSON, GeoJSON, vCard and SQLite, and TUPEXPORT (step 2). SDF
keeps the stored bytes, because its columns are counted in bytes. A SQLSEL
expression has no one table, so its text is read in the page of the first table
in the statement. The Turbo Vision and GUI windows are unchanged.

The ODBC driver and the SQL server (step 3, owner 2026-12-22 PT "Fix both now")
use the same rule for the text they hand to a client; both used to read every
table as Windows-1252. The driver also has to go the other way: a Unicode
parameter is stored in the table's page (`encode()`), and one compared with `=`
or `<>` is tried in the page's bytes and in UTF-8, because Access finds a row
again by its old values. Released drivers up to 0.3.9 do not have this.

Limits: searches, indexes and writes still use the stored bytes, so typing
`Forets` with its accent does not find a row stored in Windows-1252, and
REPLACE stores what was typed (UTF-8). Code: `include/xbase/code_page.hpp`;
column width: `include/cli/text_cells.hpp`; rows and exports:
`include/cli/text_show.hpp`.
