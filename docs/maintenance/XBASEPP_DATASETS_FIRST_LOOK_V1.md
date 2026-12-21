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

## Licensing (needs the owner's ruling)

Xbase++ is a commercial product (Alaska Software); its sample data is not
known to be redistributable. The VFP Northwind is Microsoft sample data. Until
ruled: keep the folder out of git (this PR adds it to .gitignore), use it only
as local test input, and credit Alaska Software and Microsoft wherever results
are published.
