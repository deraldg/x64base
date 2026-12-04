* ============================================================
* measure_fpt_writes.prg -- AIF-070 FPT-writes scoping (section 8c)
* Run from VFP 9 in a SCRATCH dir:  CD <scratch>  then  DO measure_fpt_writes
* Snapshots m1.dbf/.fpt as s<step>.dbf/.fpt after each REPLACE so the
* allocation rule can be read off the files. Results recorded in
* docs/maintenance/GENERAL_FIELD_FPT_READS_SCOPING_V1.md section 8c.2
* (RUN 2026-12-04, VFP 9, Windows 11 host).
* ============================================================
SET SAFETY OFF
SET TALK OFF

CREATE TABLE m1 FREE (id I, notes M, bin M NOCPTRANS)
DO snap WITH "0"
APPEND BLANK
REPLACE id WITH 1, notes WITH REPLICATE("a", 10)
DO snap WITH "1"
REPLACE notes WITH REPLICATE("b", 10)
DO snap WITH "2"
REPLACE notes WITH REPLICATE("c", 50)
DO snap WITH "3"
REPLACE notes WITH REPLICATE("d", 200)
DO snap WITH "4"
REPLACE notes WITH REPLICATE("e", 5)
DO snap WITH "5"
REPLACE bin WITH CHR(0) + CHR(1) + CHR(200) + "x"
DO snap WITH "6"
REPLACE notes WITH ""
DO snap WITH "7"
APPEND BLANK
REPLACE id WITH 2, notes WITH "row two"
DO snap WITH "8"
DELETE FOR id = 2
USE m1 EXCLUSIVE
PACK
DO snap WITH "9"
PACK MEMO
DO snap WITH "a"
USE
TRY
  CREATE TABLE p1 FREE (id I, pic P)
  STRTOFILE("P create ok" + CHR(13) + CHR(10), "notes.log", .T.)
CATCH TO lo
  STRTOFILE("P create failed: " + lo.Message + CHR(13) + CHR(10), "notes.log", .T.)
ENDTRY
USE
* Codepage: a table created under another code page
TRY
  CREATE TABLE c1 FREE (id I, notes M)
  USE
  STRTOFILE("CPCURRENT " + TRANSFORM(CPCURRENT()) + CHR(13) + CHR(10), "notes.log", .T.)
CATCH TO lo
  STRTOFILE("cp failed: " + lo.Message + CHR(13) + CHR(10), "notes.log", .T.)
ENDTRY
* Does VFP open DotTalk++ CREATE VFP output?
TRY
  USE vnew
  STRTOFILE("vnew opened, notes=[" + TRANSFORM(notes) + "]" + CHR(13) + CHR(10), "notes.log", .T.)
  USE
CATCH TO lo
  STRTOFILE("vnew failed: " + TRANSFORM(lo.ErrorNo) + " " + lo.Message + CHR(13) + CHR(10), "notes.log", .T.)
ENDTRY

PROCEDURE snap(tcN)
  USE
  COPY FILE m1.dbf TO ("s" + tcN + ".dbf")
  COPY FILE m1.fpt TO ("s" + tcN + ".fpt")
  USE m1
ENDPROC
