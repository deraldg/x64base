* ============================================================
* make_general_fixture.prg -- AIF-070 / ruling G-d proof fixture
*
* Builds GENFIX.DBF + GENFIX.FPT in the CURRENT VFP directory:
*   row 1  PIC = a packaged text file (OLE class "Package")
*   row 2  PIC = a 2x2 24-bit BMP (OLE class "PBrush" where Paint
*                is the registered handler; record what it was)
* Every input is written by this program, so nothing licensed is
* vendored. Run from VFP 9:  CD <scratch dir>  then  DO make_general_fixture
*
* Then, in DotTalk++ (expected results in parentheses):
*   USE genfix.dbf
*   GO 1
*   COPY MEMO PIC TO note_out.txt      (byte-equal to note.txt,
*                                       "packaged file from Package")
*   GO 2
*   COPY MEMO PIC TO pic_out.bmp       (byte-equal to pic.bmp when the
*                                       class is PBrush or Package; any
*                                       other class must refuse, naming it)
*
* RUN 2026-12-04 (VFP 9 on the Windows 11 host, via vfp9.exe -t and a
* wrapper that CDs to a scratch dir and QUITs). GENFIX.DBF 379 B,
* GENFIX.FPT 1,664 B. BOTH rows came in as class "Package" -- Paint is
* not a registered OLE server here, so the BMP was packaged too. That
* is the row-2 branch above, recorded rather than assumed.
* DotTalk++ results: row 1 General 549 B -> note_out.txt 47 B, byte-
* equal to note.txt; row 2 General 563 B -> pic_out.bmp 70 B, byte-
* equal to pic.bmp. RAW wrote the 549 / 563-byte stored blocks.
* PBrush unwrap is proven on the VFPX corpus instead (scoping doc 8b).
* ============================================================
SET SAFETY OFF
SET TALK OFF

LOCAL lcNote, lcBmp
lcNote = "packaged payload line 1" + CHR(13) + CHR(10) + ;
         "line 2 with bytes " + CHR(1) + CHR(2) + CHR(13) + CHR(10)
STRTOFILE(lcNote, "note.txt")

* 2x2, 24 bpp, rows padded to 4 bytes: 14 + 40 + 2*8 = 70 bytes.
lcBmp = "BM" + BINTOC(70, "4RS") + REPLICATE(CHR(0), 4) + BINTOC(54, "4RS") + ;
        BINTOC(40, "4RS") + BINTOC(2, "4RS") + BINTOC(2, "4RS") + ;
        BINTOC(1, "2RS") + BINTOC(24, "2RS") + BINTOC(0, "4RS") + ;
        BINTOC(16, "4RS") + BINTOC(2835, "4RS") + BINTOC(2835, "4RS") + ;
        BINTOC(0, "4RS") + BINTOC(0, "4RS") + ;
        CHR(0) + CHR(0) + CHR(255) + CHR(0) + CHR(255) + CHR(0) + CHR(0) + CHR(0) + ;
        CHR(255) + CHR(0) + CHR(0) + CHR(255) + CHR(255) + CHR(255) + CHR(0) + CHR(0)
STRTOFILE(lcBmp, "pic.bmp")

CREATE TABLE genfix FREE (id I, pic G)
APPEND BLANK
REPLACE id WITH 1
APPEND GENERAL pic FROM (FULLPATH("note.txt"))
APPEND BLANK
REPLACE id WITH 2
APPEND GENERAL pic FROM (FULLPATH("pic.bmp"))
USE
? "genfix written in " + SYS(5) + SYS(2003)
