# @dottalk.file v1
# subsystem: bindings
# layer: registry
# owns: ODBC inspection probe inputs and expected verdicts
# project: project.x64base.odbc
# lane: AIF-177
# owner: member.derald
# status: experimental
# invoked_by: tools/odbc_inspect/OdbcProbeRunner.ps1
# ODBC inspection probe matrix (AIF-177).
#
# Each probe states what CORRECT ODBC behaviour looks like ("Want"), not what
# the driver happens to do today. A probe whose Want the driver does not meet
# yet carries Known = 'gap' and a GapNote; that is an accepted miss, and the
# gate passes. When the driver starts meeting it the report says GAP-CLOSED:
# delete the Known line so the probe becomes a regression guard.
#
# Verdicts:  PASS        meets Want
#            KNOWN-GAP   misses Want, Known = 'gap'            (gate passes)
#            GAP-CLOSED  meets Want, but still marked 'gap'    (gate passes, flagged)
#            FAIL        misses Want, not a known gap          (gate FAILS)
#            SKIP        a fixture table could not be created  (gate passes, flagged)
#
# Kind:   connect | info | functions | attr | exec | prepare | params | tables | columns
#         | primarykeys | dotnet | dotnet-schema | infosweep | typeinfo | stmtattr | dml
# dml (WM-7): copies Tables (with sidecars) to a scratch folder outside the fixtures,
#   connects there with ACCESS=READWRITE (Access='none' | 'READONLY' to change it;
#   Unc=$true reaches the folder through \\localhost\<drive>$) and runs Steps in
#   order: SQL, 'ATTR:<attr>=<value>', 'INFO:<id>' (INFO16: / INFO32: for numbers),
#   'ENDTRAN:COMMIT|ROLLBACK', 'DISCONNECT', 'PEEK:<sql>' (a second, read-only
#   connection) or 'OTHER:<sql>' (a second, read-write connection); 'TRY:' before
#   a step lets it fail. Judged (default: the last) gives Rc and Rows (SQLRowCount,
#   or the rows a SELECT fetched); Params bind to the judged step. CheckSql
#   then runs on a fresh read-only connection and fills the rows.
#   Extra Want keys: CheckRows (rows CheckSql returned), TableBytes changed|unchanged.
# infosweep: InfoIds = the SQLGetInfo ids to ask; Rc is the worst return seen.
# typeinfo:  DataType = the SQLGetTypeInfo argument (0 = all types).
# stmtattr:  Attr/Value set on a statement and read back; with Sql, then executed there.
# Params (params and dotnet kinds): 'kind:value' per marker, in order. Kinds: char wchar int
#   bigint decimal double date bit null, and charint (text bound to an INTEGER parameter).
# Want keys (all optional; every key given must hold):
#   Rc          SQL_SUCCESS | SQL_SUCCESS_WITH_INFO | SQL_ERROR | OK (= either success code)
#   State       a SQLSTATE that must appear among the diagnostics
#   NoState     a SQLSTATE that must NOT appear
#   Rows        exact row count of the (first) execution
#   First       expected first-row cell values, in order (trimmed text)
#   Columns     exact ordered column descriptions returned by the probe
#   Contains    a cell value that must appear somewhere in the kept rows (whole cell, case-insensitive)
#   Like        a -like wildcard pattern some kept cell must match
#   NoFetchError $true: every SQLFetch / SQLGetData succeeded
#   SameEachRun $true: every execution of a prepared statement returned the same row count
#   ReadBack    attr kind: value read back after the set
# GetAs: wchar (default) | date | bit | sbigint | double   (the C type passed to SQLGetData)
#        | memo-chunks (SQL_C_WCHAR, 64-char chunks) | blob-chunks (SQL_C_BINARY, 100-byte chunks)
# Tables: fixture tables the probe reads; a missing one makes the probe SKIP.
@{
  Probes = @(
    # ---- connection and driver facts -------------------------------------
    @{ Id='conn.open'; Group='connect'; Kind='connect'
       Want=@{ Rc='OK'; Like='*DATABASE=*' }
       Why='SQLDriverConnectW through the Driver Manager returns a completed connection string.' }
    @{ Id='conn.missing-root'; Group='connect'; Kind='connect'; ConnectRoot='__missing__'
       Want=@{ Rc='SQL_ERROR'; State='08001' }
       Why='A data root that does not exist is refused with 08001.' }
    @{ Id='info.read-only'; Group='connect'; Kind='info'
       Want=@{ Rc='OK'; Contains='Y' }
       Why='SQL_DATA_SOURCE_READ_ONLY reports Y.' }
    @{ Id='attr.read-write-downgraded'; Group='guard'; Kind='attr'; Attr=101; Value=0
       Want=@{ Rc='SQL_SUCCESS_WITH_INFO'; State='01S02'; ReadBack='1' }
       Why='Asking for read/write access is substituted with read-only (01S02).' }
    @{ Id='attr.autocommit-off-refused'; Group='guard'; Kind='attr'; Attr=102; Value=0
       Want=@{ Rc='SQL_SUCCESS'; ReadBack='0' }
       Why='Manual-commit mode is offered since WM-7b, read-only connections included (their DML is still 25006). The id is kept so the report shows the change.' }
    @{ Id='info.client-sweep'; Group='connect'; Kind='infosweep'
       InfoIds=@(0,1,2,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,52,53,54,55,56,57,58,59,60,61,62,63,64,65,66,67,68,69,70,71,72,73,74,75,77,78,79,80,81,82,83,84,85,86,87,88,89,90,91,92,93,94,95,96,97,98,99,100,101,102,103,104,105,106,107,108,109,110,111,112,113,114,115,116,117,118,119,120,121,122,123,124,125,126,10000,10001,10002,10003,10004,10005)
       Want=@{ Rc='OK'; NoState='HYC00' }
       Why='Every SQLGetInfo id 0-126 and 10000-10005 answers (except 3, 4, 5 and 76: handle ids the Driver Manager answers itself; 5 needs a statement handle as input). Excel / Power Query reads a broad set at connect and gives up on the first HYC00 (ODBC-013).' }
    @{ Id='info.unknown-id-named'; Group='connect'; Kind='infosweep'; InfoIds=@(9999)
       Want=@{ Rc='SQL_ERROR'; State='HYC00' }
       Why='An info id the driver does not know is refused with HYC00, and the message names the number.' }
    @{ Id='typeinfo.all'; Group='catalog'; Kind='typeinfo'; DataType=0
       Want=@{ Rc='OK'; Rows=12; First=@('LOGICAL','-7'); NoFetchError=$true }
       Why='SQLGetTypeInfo(SQL_ALL_TYPES) lists the twelve types the driver reports (BLOB and GENERAL added by D7, ODBC-018; TIMESTAMP by DQ-0250), ordered by DATA_TYPE.' }
    @{ Id='typeinfo.longvarbinary'; Group='catalog'; Kind='typeinfo'; DataType=-4
       Want=@{ Rc='OK'; Rows=2; First=@('BLOB','-4'); NoFetchError=$true }
       Why='D7: SQL_LONGVARBINARY lists BLOB (binary memo) and GENERAL, the two names SQLColumns can report for it.' }
    @{ Id='typeinfo.date-odbc2'; Group='catalog'; Kind='typeinfo'; DataType=9
       Want=@{ Rc='OK'; Rows=1; First=@('DATE','91') }
       Why='An ODBC 2 SQL_DATE request finds the one DATE type.' }
    @{ Id='typeinfo.timestamp-odbc2'; Group='catalog'; Kind='typeinfo'; DataType=11
       Want=@{ Rc='OK'; Rows=1; First=@('TIMESTAMP','93') }
       Why='DQ-0250: an ODBC 2 SQL_TIMESTAMP request finds the one TIMESTAMP type.' }
    @{ Id='typeinfo.none'; Group='catalog'; Kind='typeinfo'; DataType=12
       Want=@{ Rc='OK'; Rows=0 }
       Why='A type the driver never reports (VARCHAR) yields an empty result, not an error.' }
    @{ Id='stmtattr.query-timeout'; Group='guard'; Kind='stmtattr'; Attr=0; Value=30
       Want=@{ Rc='SQL_SUCCESS_WITH_INFO'; State='01S02'; ReadBack='0' }
       Why='A query timeout is substituted with zero (no timeout), as 01S02, and reads back as 0.' }
    @{ Id='stmtattr.max-rows'; Group='guard'; Kind='stmtattr'; Attr=1; Value=2; Tables='customers'
       Sql='SELECT CUST_ID FROM customers ORDER BY CUST_ID'
       Want=@{ Rc='OK'; Rows=2; First=@('1') }
       Why='SQL_ATTR_MAX_ROWS is honoured: the cursor stops after two rows.' }
    @{ Id='stmtattr.scrollable-refused'; Group='guard'; Kind='stmtattr'; Attr=-1; Value=1
       Want=@{ Rc='SQL_ERROR'; State='HYC00' }
       Why='A scrollable cursor is refused, not accepted and ignored.' }
    @{ Id='select.not-comparison'; Group='select'; Kind='exec'; Tables='customers'
       Sql='SELECT CUST_ID FROM customers WHERE NOT STATE = ''WA'' ORDER BY CUST_ID'
       Want=@{ Rc='OK'; Rows=2; First=@('2') }
       Why='NOT binds below a comparison: NOT STATE = WA is NOT (STATE = WA). It used to compare (NOT STATE) with WA and match no row, silently.' }
    # AIF-177 (owner ruling 2026-12-07, option A): a column alias without AS, as
    # SQL-92 allows. SQL Server writes every linked-server row query this way
    # (Msg 7320 "unexpected input after the end of the expression" before).
    @{ Id='select.alias-no-as-sqlserver'; Group='select'; Kind='exec'; Tables='customers'
       Sql='SELECT Tbl1002.CUST_ID Col1005,Tbl1002.NAME Col1006,Tbl1002.STATE Col1007 FROM customers Tbl1002'
       Want=@{ Rc='OK'; Rows=4; First=@('1','Alpha Robotics','WA'); NoFetchError=$true }
       Why='The exact shape SQL Server sends for SELECT * FROM LINKED...customers: qualified columns, aliases with no AS, a table alias.' }
    @{ Id='select.alias-no-as-order-by'; Group='select'; Kind='exec'; Tables='customers'
       Sql='SELECT Tbl1001.CUST_ID Col1022,Tbl1001.CREDIT Col1023 FROM customers Tbl1001 ORDER BY Col1022 DESC'
       Want=@{ Rc='OK'; Rows=4; First=@('4','40000.00'); NoFetchError=$true }
       Why='ORDER BY names the alias given without AS, as SQL Server does for a four-part join.' }
    @{ Id='select.alias-qualified-wrong-table'; Group='select'; Kind='exec'; Tables='customers'
       Sql='SELECT zzz.CUST_ID Col1005 FROM customers Tbl1002'
       Want=@{ Rc='SQL_ERROR'; State='42000' }
       Why='A qualifier that is neither the table nor its alias is still refused; only the FROM table''s own alias or name is accepted.' }
    @{ Id='select.alias-no-as-expression'; Group='select'; Kind='exec'; Tables='customers'
       Sql='SELECT CUST_ID id, CREDIT / 1000 k FROM customers WHERE CUST_ID = 3'
       Want=@{ Rc='OK'; Rows=1; First=@('3','90.000000'); NoFetchError=$true }
       Why='An expression labelled without AS.' }
    @{ Id='select.alias-no-as-aggregate'; Group='select'; Kind='exec'; Tables='customers'
       Sql='SELECT COUNT(*) n FROM customers'
       Want=@{ Rc='OK'; Rows=1; First=@('4'); NoFetchError=$true }
       Why='An aggregate labelled without AS.' }
    @{ Id='select.alias-no-as-join'; Group='select'; Kind='exec'; Tables='customers','orders'
       Sql='SELECT c.NAME who, o.ORDER_ID ord FROM orders o JOIN customers c ON c.CUST_ID = o.CUST_ID ORDER BY ord'
       Want=@{ Rc='OK'; NoFetchError=$true }
       Why='Aliases without AS over a JOIN, ordered by one of them.' }
    @{ Id='select.alias-no-as-not-an-operand'; Group='select'; Kind='exec'; Tables='customers'
       Sql='SELECT CUST_ID + 1, CUST_ID - CUST_ID FROM customers WHERE CUST_ID = 1'
       Want=@{ Rc='OK'; Rows=1; First=@('2.000000','0.000000'); NoFetchError=$true }
       Why='A trailing operand after an operator is never read as an alias (guard for the implicit-alias rule).' }
    @{ Id='select.not-is-null'; Group='select'; Kind='exec'; Tables='customers'
       Sql='SELECT CUST_ID FROM customers WHERE NOT STATE IS NULL'
       Want=@{ Rc='OK'; Rows=4 }
       Why='NOT STATE IS NULL is NOT (STATE IS NULL).' }
    @{ Id='client.powerquery-filter'; Group='client'; Kind='params'; Params='wchar:WA'; Tables='customers'
       Sql="select CUST_ID,`n    NAME,`n    STATE,`n    CREDIT`nfrom customers`nwhere STATE = ? and not STATE is null"
       Want=@{ Rc='OK'; Rows=2; First=@('1') }
       Why='The exact SQL Excel Power Query sent for a navigator filter (driver trace, 2026-12-03): line breaks, a bound WCHAR and AND NOT ... IS NULL.' }
    @{ Id='functions.truthful'; Group='connect'; Kind='functions'
       Want=@{ Rc='OK' }
       Why='Lists what the Driver Manager reports as supported; recorded for comparison, compared by the catalog probes below.' }

    # ---- SELECT core -----------------------------------------------------
    @{ Id='select.where-order'; Group='select'; Kind='exec'; Tables='customers'
       Sql='SELECT CUST_ID, NAME, STATE FROM customers WHERE CREDIT > 50000 ORDER BY NAME'
       Want=@{ Rc='OK'; Rows=3; First=@('1','Alpha Robotics','WA'); NoFetchError=$true }
       Why='WHERE filters, ORDER BY sorts.' }
    @{ Id='select.order-desc'; Group='select'; Kind='exec'; Tables='customers'
       Sql='SELECT NAME FROM customers ORDER BY CREDIT DESC'
       Want=@{ Rc='OK'; Rows=4; First=@('Columbia Process') }
       Why='Descending numeric sort.' }
    @{ Id='info.no-expressions-in-order-by'; Group='select'; Kind='dml'; Tables='customers'; Access='none'
       Steps=@("INFO:27")
       Want=@{ Rc='OK'; Contains='N'; TableBytes='unchanged' }
       Why='SQL_EXPRESSIONS_IN_ORDERBY (27) says N. It said Y, and a client that believed it sent SQL that fails.' }
    @{ Id='select.order-by-expression-refused'; Group='select'; Kind='exec'; Tables='customers'
       Sql='SELECT NAME FROM customers ORDER BY CREDIT + 1'
       Want=@{ Rc='SQL_ERROR'; State='42000' }
       Why='The measurement behind info.no-expressions-in-order-by. If SQLSEL learns this, change both.' }
    @{ Id='select.order-by-alias-of-expression'; Group='select'; Kind='exec'; Tables='customers'
       Sql='SELECT CREDIT + 1 AS K FROM customers ORDER BY K'
       Want=@{ Rc='OK'; Rows=4; First=@('40001.000000') }
       Why='The way that works: name the expression in the column list and sort by the name.' }
    @{ Id='select.empty'; Group='select'; Kind='exec'; Tables='customers'
       Sql='SELECT NAME FROM customers WHERE CUST_ID = 999'
       Want=@{ Rc='OK'; Rows=0 }
       Why='An empty result is a result, not an error.' }
    @{ Id='select.info-diagnostic'; Group='select'; Kind='exec'; Tables='customers'
       Sql='SELECT NAME FROM customers ORDER BY NAME'
       Want=@{ Rc='SQL_SUCCESS_WITH_INFO'; State='01000' }
       Why='The engine explains its plan as 01000 information records.' }
    @{ Id='join.two-table'; Group='join'; Kind='exec'; Tables='orders','customers'
       Sql='SELECT o.ORDER_ID, c.NAME, o.TOTAL FROM orders o JOIN customers c ON o.CUST_ID = c.CUST_ID ORDER BY o.ORDER_ID'
       Want=@{ Rc='OK'; Rows=3; First=@('101','Alpha Robotics','2040.00'); NoFetchError=$true }
       Why='Inner join under the shared reader lock.' }
    @{ Id='join.three-table'; Group='join'; Kind='exec'; Tables='lines','orders','items'
       Sql='SELECT o.ORDER_ID, i.SKU, l.QTY FROM lines l JOIN orders o ON l.ORDER_ID = o.ORDER_ID JOIN items i ON l.ITEM_ID = i.ITEM_ID WHERE o.ORDER_ID = 101'
       Want=@{ Rc='OK'; Rows=2; Contains='SERV-CAL' }
       Why='Chained joins.' }
    @{ Id='select.subquery-in'; Group='select'; Kind='exec'; Tables='customers','orders'
       Sql='SELECT NAME FROM customers WHERE CUST_ID IN (SELECT CUST_ID FROM orders)'
       Want=@{ Rc='OK'; Rows=2 }
       Why='Uncorrelated IN subquery.' }
    @{ Id='select.null-vs-blank'; Group='select'; Kind='exec'; Tables='nulls'
       Sql='SELECT ID, LABEL FROM nulls ORDER BY ID'
       Want=@{ Rc='OK'; Rows=3; Contains='NULL'; NoFetchError=$true }
       Why='A stored NULL reads as NULL; a blank reads as empty text.' }
    @{ Id='select.bigint-above-32bit'; Group='types'; Kind='exec'; Tables='nulls'; GetAs='sbigint'
       Sql='SELECT ID FROM nulls WHERE ID > 100'
       Want=@{ Rc='OK'; First=@('4294967296') }
       Why='Integers above 32-bit range survive as SQL_C_SBIGINT.' }

    # ---- column types ----------------------------------------------------
    @{ Id='type.decimal'; Group='types'; Kind='exec'; Tables='t_decimal'
       Sql='SELECT AMOUNT FROM t_decimal'
       Want=@{ Rc='OK'; First=@('12345678901234.5678') }
       Why='N(20,4) keeps every digit.' }
    @{ Id='type.date-struct'; Group='types'; Kind='exec'; Tables='t_date'; GetAs='date'
       Sql='SELECT DAY FROM t_date'
       Want=@{ Rc='OK'; First=@('2024-02-29') }
       Why='D read as SQL_C_TYPE_DATE.' }
    @{ Id='type.date-as-text'; Group='types'; Kind='exec'; Tables='t_date'
       Sql='SELECT DAY FROM t_date'
       Want=@{ Rc='OK'; First=@('2024-02-29') }
       Why='D read as text follows the ODBC date literal form.' }
    @{ Id='type.date-blank-default'; Group='types'; Kind='exec'; Tables='t_date_blank'
       Sql='SELECT DAY FROM t_date_blank'
       Want=@{ State='22007' }
       Why='D1 blank policy default: a blank date fails the fetch with 22007.' }
    @{ Id='type.numeric-blank-null'; Group='types'; Kind='exec'; Tables='t_numeric_blank'
       Sql='SELECT QTY, RATE, SMALL, RATIO FROM t_numeric_blank ORDER BY ID'
       Want=@{ Rc='OK'; Rows=2; First=@('NULL','NULL','NULL','NULL'); NoFetchError=$true }
       Why='Owner ruling 2026-12-05: a blank N or F reads as NULL under the default policy, unlike D1 blank D/L. Was empty text, and 22018 as a number.' }
    @{ Id='type.numeric-blank-as-number'; Group='types'; Kind='exec'; Tables='t_numeric_blank'; GetAs='sbigint'
       Sql='SELECT QTY FROM t_numeric_blank ORDER BY ID'
       Want=@{ Rc='OK'; Rows=2; First=@('NULL'); NoFetchError=$true }
       Why='A blank N read as SQL_C_SBIGINT is NULL, not 22018 and not zero.' }
    @{ Id='type.numeric-blank-where'; Group='types'; Kind='exec'; Tables='t_numeric_blank'
       Sql='SELECT ID FROM t_numeric_blank WHERE QTY > 0'
       Want=@{ Rc='OK'; Rows=1; First=@('2') }
       Why='The read rule changes what a client sees, not SQLSEL filtering: the blank row is not greater than zero.' }
    @{ Id='type.logical-bit'; Group='types'; Kind='exec'; Tables='t_logical'; GetAs='bit'
       Sql='SELECT FLAG FROM t_logical ORDER BY ID'
       Want=@{ Rc='OK'; Rows=2; First=@('1') }
       Why='L read as SQL_C_BIT.' }
    @{ Id='type.logical-as-text'; Group='types'; Kind='exec'; Tables='t_logical'
       Sql='SELECT FLAG FROM t_logical ORDER BY ID'
       Want=@{ Rc='OK'; First=@('1') }
       Why='L read as text follows the ODBC bit form.' }
    @{ Id='type.integer'; Group='types'; Kind='exec'; Tables='t_integer'
       Sql='SELECT QTY FROM t_integer'
       Want=@{ Rc='OK'; First=@('42') }
       Why='I (4-byte binary integer).' }
    @{ Id='type.currency'; Group='types'; Kind='exec'; Tables='t_currency'
       Sql='SELECT PRICE FROM t_currency'
       Want=@{ Rc='OK'; First=@('1234.5678') }
       Why='Y (currency, 4 implied decimals).' }
    @{ Id='type.float'; Group='types'; Kind='exec'; Tables='t_float'
       Sql='SELECT RATIO FROM t_float'
       Want=@{ Rc='OK'; First=@('2.500') }
       Why='F (character float).' }
    @{ Id='type.double'; Group='types'; Kind='exec'; Tables='t_double'; GetAs='double'
       Sql='SELECT VALUE FROM t_double'
       Want=@{ Rc='OK'; First=@('3.1416') }
       Why='B (binary double).' }
    @{ Id='type.memo'; Group='types'; Kind='exec'; Tables='t_memo'
       Sql='SELECT ID, NOTES FROM t_memo'
       Want=@{ Rc='OK'; Rows=1; First=@('1','memo text'); NoFetchError=$true }
       Why='M (memo) column readable.' }
    @{ Id='type.memo-not-selected'; Group='types'; Kind='exec'; Tables='t_memo_side'
       Sql='SELECT ID, NAME FROM t_memo_side'
       Want=@{ Rc='OK'; First=@('1','visible') }
       Why='An unselected memo column does not block the other columns.' }
    @{ Id='type.memo-long'; Group='types'; Kind='exec'; Tables='t_memo_long'; GetAs='memo-chunks'
       Sql='SELECT NOTES FROM t_memo_long'
       Want=@{ Rc='OK'; Rows=1; First=@('memo chunks verified: 10008'); State='01004'; NoFetchError=$true }
       Why='Real DTX text is reconstructed through partial chunks, remaining-byte indicators, final SUCCESS and terminal NO_DATA.' }
    @{ Id='type.blob-long'; Group='types'; Kind='exec'; Tables='t_blob'; GetAs='blob-chunks'
       Sql='SELECT NOTES FROM t_blob'
       Want=@{ Rc='OK'; Rows=1; First=@('blob chunks verified: 1000'); State='01004'; NoFetchError=$true }
       Why='D7: a binary memo (descriptor flag 0x04, DTX Binary object) is read as SQL_C_BINARY in partial chunks with NUL bytes intact, then SUCCESS and NO_DATA.' }
    @{ Id='type.blob-hex'; Group='types'; Kind='exec'; Tables='t_blob_small'
       Sql='SELECT ID, NOTES FROM t_blob_small'
       Want=@{ Rc='OK'; Rows=1; First=@('1','0001ABFF'); NoFetchError=$true }
       Why='D7: a binary memo read as character data is hex, two characters per byte (the standard ODBC binary-to-char conversion).' }
    @{ Id='type.blob-describe'; Group='types'; Kind='exec'; Tables='t_blob_small'
       Sql='SELECT NOTES FROM t_blob_small'
       Want=@{ Rc='OK'; Columns=@('NOTES LONGVARBINARY(2147483647) NULL') }
       Why='D7: SQLDescribeCol reports a binary memo as SQL_LONGVARBINARY (-4).' }
    @{ Id='type.wblob-hex'; Group='types'; Kind='exec'; Tables='t_wblob'
       Sql='SELECT ID, PIC FROM t_wblob WHERE ID = 1'
       Want=@{ Rc='OK'; Rows=1; First=@('1','0001ABFF'); NoFetchError=$true }
       Why='DQ-0084 B2: a native BLOB (x64 W, a Binary DTX object) reads as its bytes; as character data, hex.' }
    @{ Id='type.wblob-describe'; Group='types'; Kind='exec'; Tables='t_wblob'
       Sql='SELECT PIC FROM t_wblob'
       Want=@{ Rc='OK'; Columns=@('PIC LONGVARBINARY(2147483647) NULL') }
       Why='DQ-0084 B2: SQLDescribeCol reports a native BLOB as SQL_LONGVARBINARY (-4), nullable as declared.' }
    @{ Id='type.wblob-length'; Group='types'; Kind='exec'; Tables='t_wblob'
       Sql='SELECT ID, OCTET_LENGTH(PIC) FROM t_wblob WHERE ID = 1'
       Want=@{ Rc='OK'; Rows=1; First=@('1','4'); NoFetchError=$true }
       Why='DQ-0084 B2b (ruling B-h): OCTET_LENGTH counts a BLOB''s bytes.' }
    @{ Id='type.wblob-sha256'; Group='types'; Kind='exec'; Tables='t_wblob'
       Sql='SELECT ID, SHA256(PIC) FROM t_wblob WHERE ID = 1'
       Want=@{ Rc='OK'; Rows=1; First=@('1','1cde933895cd9b83f478c84fcbcd5ebc1c8409bdc219e82b437cd5a8532ff41d'); NoFetchError=$true }
       Why='DQ-0084 B2c: SHA256 of a BLOB over ODBC is the same 64-hex digest the CLI gives (security/sha256.hpp, FIPS 180-4).' }
    @{ Id='type.wblob-compare'; Group='types'; Kind='exec'; Tables='t_wblob'
       Sql="SELECT ID FROM t_wblob WHERE PIC = 'x'"
       Want=@{ Rc='SQL_ERROR'; State='0A000' }
       Why='DQ-0084 B2 (ruling B-h): a BLOB is never compared; the refusal names the column.' }
    @{ Id='type.general-not-selected'; Group='types'; Kind='exec'; Tables='t_general'
       Sql='SELECT ID FROM t_general'
       Want=@{ Rc='OK'; Rows=1; First=@('1'); NoFetchError=$true }
       Why='D7: an unselected General (G) column does not block its table.' }
    @{ Id='type.general-selected'; Group='types'; Kind='exec'; Tables='t_general'
       Sql='SELECT PIC FROM t_general'
       Want=@{ Rc='SQL_ERROR'; State='0A000' }
       Why='D7 scope (ODBC-018): no flavour creates G and x64 has no G storage, so a selected General column is refused with 0A000, not guessed.' }
    @{ Id='type.join-unused-undecodable'; Group='types'; Kind='exec'; Tables='t_general'
       Sql='SELECT a.ID, b.ID FROM t_general a JOIN t_general b ON a.ID=b.ID ORDER BY a.ID'
       Want=@{ Rc='OK'; Rows=1; First=@('1','1'); NoFetchError=$true }
       Why='D7: a JOIN source field the query never names (G, no x64 decoder) does not block the JOIN. It was a T field until DQ-0250 gave T a decoder.' }
    @{ Id='type.join-selected-undecodable'; Group='types'; Kind='exec'; Tables='t_general'
       Sql='SELECT a.PIC FROM t_general a JOIN t_general b ON a.ID=b.ID'
       Want=@{ Rc='SQL_ERROR'; State='0A000' }
       Why='D7: the same field, once named, is still refused with 0A000; pruning never hides a real refusal.' }
    # DQ-0250 step 5 (rulings MS-a, MS-c, MS-d, MS-g): T fields over ODBC.
    @{ Id='type.datetime-struct'; Group='types'; Kind='exec'; Tables='t_moment'; GetAs='timestamp'
       Sql='SELECT MOMENT FROM t_moment WHERE ID = 1'
       Want=@{ Rc='OK'; Rows=1; Columns=@('MOMENT TIMESTAMP(23,3) NULL'); First=@('2024-01-15 12:00:00.250000000'); NoFetchError=$true }
       Why='A T field is SQL_TYPE_TIMESTAMP with 3 decimals; the milliseconds arrive as nanoseconds in the fraction.' }
    @{ Id='type.datetime-as-text'; Group='types'; Kind='exec'; Tables='t_moment'
       Sql='SELECT MOMENT, ID FROM t_moment WHERE ID = 3'
       Want=@{ Rc='OK'; Rows=1; First=@('2023-12-31 23:59:59.999','3'); NoFetchError=$true }
       Why='T read as text: yyyy-mm-dd hh:mm:ss with .mmm when it is not zero, exactly what is stored.' }
    @{ Id='type.datetime-whole-second-text'; Group='types'; Kind='exec'; Tables='t_moment'
       Sql='SELECT MOMENT FROM t_moment WHERE ID = 2'
       Want=@{ Rc='OK'; Rows=1; First=@('2024-01-15 12:00:00'); NoFetchError=$true }
       Why='A T value on a whole second shows no fraction (MS-a).' }
    @{ Id='type.datetime-order'; Group='types'; Kind='exec'; Tables='t_moment'
       Sql='SELECT ID FROM t_moment ORDER BY MOMENT DESC'
       Want=@{ Rc='OK'; Rows=3; First=@('1'); NoFetchError=$true }
       Why='Two moments of the same second order by their milliseconds.' }
    @{ Id='type.datetime-blank-default'; Group='types'; Kind='exec'; Tables='t_stamp'
       Sql='SELECT STAMP FROM t_stamp'
       Want=@{ State='22007' }
       Why='A blank T follows the blank D rule (D1): the fetch fails 22007 unless the connection opts in to NULL.' }

    # ---- prepared statements --------------------------------------------
    @{ Id='prepare.repeat'; Group='prepare'; Kind='prepare'; Repeat=3; Tables='orders'
       Sql='SELECT ORDER_ID FROM orders WHERE TOTAL > 1000'
       Want=@{ Rc='OK'; Rows=2; SameEachRun=$true }
       Why='Prepare once, execute three times, same rows each time.' }
    @{ Id='prepare.parameter-marker'; Group='prepare'; Kind='params'; Params='int:1'; Tables='orders'
       Sql='SELECT ORDER_ID FROM orders WHERE CUST_ID = ? ORDER BY ORDER_ID'
       Want=@{ Rc='OK'; Rows=2; First=@('101'); NoFetchError=$true }
       Why='A ? parameter marker prepares, binds an integer and executes.' }
    @{ Id='params.two-markers'; Group='params'; Kind='params'; Params='int:1','decimal:1000'; Tables='orders'
       Sql='SELECT ORDER_ID FROM orders WHERE CUST_ID = ? AND TOTAL > ?'
       Want=@{ Rc='OK'; Rows=1; First=@('101') }
       Why='Markers bind in order; a DECIMAL travels as text and keeps its digits.' }
    @{ Id='params.null'; Group='params'; Kind='params'; Params='null:'; Tables='nulls'
       Sql='SELECT ID FROM nulls WHERE LABEL = ?'
       Want=@{ Rc='OK'; Rows=0 }
       Why='A NULL parameter compares as SQL NULL: it matches nothing, not even the stored NULL.' }
    @{ Id='params.type-mismatch'; Group='params'; Kind='params'; Params='charint:abc'; Tables='customers'
       Sql='SELECT NAME FROM customers WHERE CUST_ID = ?'
       Want=@{ Rc='SQL_ERROR'; State='22018' }
       Why='Text that is not a number, bound to an INTEGER parameter, is refused with 22018.' }
    @{ Id='params.unbound'; Group='params'; Kind='params'; Params='int:1'; Tables='customers'
       Sql='SELECT NAME FROM customers WHERE CUST_ID = ? AND STATE = ?'
       Want=@{ Rc='SQL_ERROR'; State='07002' }
       Why='Executing with a marker left unbound is 07002.' }
    @{ Id='params.injection-quote'; Group='params'; Kind='params'; Params="char:x' OR '1'='1"; Tables='customers'
       Sql='SELECT CUST_ID FROM customers WHERE NAME = ?'
       Want=@{ Rc='OK'; Rows=0 }
       Why='A value carrying quotes and OR stays one literal: no row is named that.' }
    @{ Id='params.injection-backslash'; Group='params'; Kind='params'; Params="char:a\' OR CUST_ID > 0 OR NAME = '"; Tables='customers'
       Sql='SELECT CUST_ID FROM customers WHERE NAME = ?'
       Want=@{ Rc='OK'; Rows=0 }
       Why='A backslash-quote value (the two SQLsel scanners disagree on backslash) stays one literal.' }
    @{ Id='params.marker-in-string'; Group='params'; Kind='params'; Params='int:2'; Tables='customers'
       Sql="SELECT CUST_ID FROM customers WHERE NAME = 'a?b' OR CUST_ID = ?"
       Want=@{ Rc='OK'; Rows=1; First=@('2') }
       Why='A ? inside a string literal is text, not a marker.' }
    @{ Id='params.apostrophe-match'; Group='params'; Kind='params'; Params="char:O'Brien"; Tables='t_text'
       Sql='SELECT ID FROM t_text WHERE NAME = ?'
       Want=@{ Rc='OK'; Rows=1; First=@('1') }
       Why='A value containing an apostrophe matches the stored text exactly.' }
    @{ Id='params.backslash-match'; Group='params'; Kind='params'; Params='char:back\slash'; Tables='t_text'
       Sql='SELECT ID FROM t_text WHERE NAME = ?'
       Want=@{ Rc='OK'; Rows=1; First=@('2') }
       Why='A value containing a backslash matches the stored text exactly.' }
    @{ Id='params.wchar'; Group='params'; Kind='params'; Params='wchar:plain'; Tables='t_text'
       Sql='SELECT ID FROM t_text WHERE NAME = ?'
       Want=@{ Rc='OK'; Rows=1; First=@('3') }
       Why='SQL_C_WCHAR text binds (ASCII in this slice).' }
    @{ Id='params.date'; Group='params'; Kind='params'; Params='date:2024-02-29'; Tables='t_date'
       Sql='SELECT ID FROM t_date WHERE DAY = ?'
       Want=@{ Rc='OK'; Rows=1; First=@('1') }
       Why='SQL_C_TYPE_DATE binds to a D field.' }
    @{ Id='params.bit'; Group='params'; Kind='params'; Params='bit:1'; Tables='t_logical'
       Sql='SELECT ID FROM t_logical WHERE FLAG = ?'
       Want=@{ Rc='OK'; Rows=1; First=@('1') }
       Why='SQL_C_BIT binds to an L field.' }
    @{ Id='params.negative-double'; Group='params'; Kind='params'; Params='double:-1.5'; Tables='customers'
       Sql='SELECT CUST_ID FROM customers WHERE CREDIT > 0 - ?'
       Want=@{ Rc='OK'; Rows=4 }
       Why='A negative value cannot fuse with the minus before it: 0 - (-1.5) is 1.5, and every CREDIT exceeds it.' }
    @{ Id='prepare.dml-refused'; Group='guard'; Kind='prepare'; Repeat=1; Tables='orders'
       Sql='DELETE FROM orders WHERE ORDER_ID = 101'
       Want=@{ Rc='SQL_ERROR'; State='25006' }
       Why='DML prepares since WM-7, but on a read-only connection (the default) its execution is refused 25006 (OW2).' }

    # ---- write refusals --------------------------------------------------
    @{ Id='guard.insert'; Group='guard'; Kind='exec'; Tables='customers'
       Sql="INSERT INTO customers (CUST_ID) VALUES (9)"
       Want=@{ Rc='SQL_ERROR'; State='25006' }
       Why='INSERT refused 25006 on a read-only connection (OW2).' }
    @{ Id='guard.update'; Group='guard'; Kind='exec'; Tables='customers'
       Sql='UPDATE customers SET CREDIT = 0'
       Want=@{ Rc='SQL_ERROR'; State='25006' }
       Why='UPDATE refused 25006 on a read-only connection (OW2).' }
    @{ Id='guard.delete'; Group='guard'; Kind='exec'; Tables='customers'
       Sql='DELETE FROM customers WHERE CUST_ID = 1'
       Want=@{ Rc='SQL_ERROR'; State='25006' }
       Why='DELETE refused 25006 on a read-only connection (OW2).' }
    @{ Id='guard.stacked'; Group='guard'; Kind='exec'; Tables='customers'
       Sql='SELECT CUST_ID FROM customers; DELETE FROM customers'
       Want=@{ Rc='SQL_ERROR' }
       Why='A second, stacked statement is never executed.' }

    # ---- write mode (WM-7a, AIF-177): autocommit DML ---------------------
    # Each dml probe writes to its own scratch copy of its Tables, never to the
    # shared fixtures. Default connection: ACCESS=READWRITE.
    @{ Id='write.readonly-default'; Group='write'; Kind='dml'; Tables='customers'
       Steps=@("INSERT INTO customers (CUST_ID,NAME) VALUES (9,'Nine')")
       Access='none'
       Want=@{ Rc='SQL_ERROR'; State='25006'; TableBytes='unchanged' }
       Why='Without ACCESS=READWRITE a connection is read-only: DML is refused 25006 (OW2) and no byte changes.' }
    @{ Id='write.access-readwrite'; Group='write'; Kind='dml'; Tables='customers'
       Steps=@("INFO:25")
       Want=@{ Rc='OK'; First=@('N') }
       Why='ACCESS=READWRITE opts the connection in: SQL_DATA_SOURCE_READ_ONLY answers N for it.' }
    @{ Id='write.access-attr-substituted'; Group='write'; Kind='dml'; Tables='customers'
       Steps=@("ATTR:101=0")
       Access='none'
       Want=@{ Rc='SQL_SUCCESS_WITH_INFO'; State='01S02' }
       Why='SQL_ATTR_ACCESS_MODE = READ_WRITE on a connection opened without ACCESS=READWRITE is substituted (01S02); the connection string decides.' }
    @{ Id='write.access-attr-tightened'; Group='write'; Kind='dml'; Tables='customers'
       Steps=@("ATTR:101=1", "INSERT INTO customers (CUST_ID,NAME) VALUES (9,'Nine')")
       Want=@{ Rc='SQL_ERROR'; State='25006'; TableBytes='unchanged' }
       Why='A read-write connection the client set to SQL_MODE_READ_ONLY refuses DML 25006.' }
    @{ Id='write.insert'; Group='write'; Kind='dml'; Tables='customers'
       Steps=@("INSERT INTO customers (CUST_ID,NAME,STATE,CREDIT) VALUES (5,'Echo Labs','ID',1000.00)")
       CheckSql='SELECT CUST_ID, NAME FROM customers WHERE CUST_ID = 5'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; First=@('5','Echo Labs'); TableBytes='changed' }
       Why='An autocommit INSERT reports SQLRowCount 1 and a second connection sees the row at once.' }
    @{ Id='write.insert-prepared'; Group='write'; Kind='dml'; Tables='customers'
       Steps=@("INSERT INTO customers (CUST_ID,NAME) VALUES (?,?)")
       Params=@('int:8','char:Eight'); CheckSql='SELECT CUST_ID, NAME FROM customers WHERE CUST_ID = 8'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; First=@('8','Eight') }
       Why='A prepared INSERT with bound parameters writes the bound values.' }
    @{ Id='write.update-param'; Group='write'; Kind='dml'; Tables='customers'
       Steps=@("UPDATE customers SET CREDIT = ? WHERE STATE = ?")
       Params=@('decimal:1.00','char:OR'); CheckSql='SELECT CUST_ID FROM customers WHERE CREDIT = 1'
       Want=@{ Rc='SQL_SUCCESS'; Rows=2; CheckRows=2 }
       Why='A parameterized UPDATE reports the exact rows it changed (two OR customers).' }
    @{ Id='write.delete-param'; Group='write'; Kind='dml'; Tables='customers'
       Steps=@("DELETE FROM customers WHERE CUST_ID = ?")
       Params=@('int:4'); CheckSql='SELECT CUST_ID FROM customers'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=3 }
       Why='A parameterized DELETE reports 1, and the row is gone for another connection.' }
    @{ Id='write.logical-alone-select'; Group='write'; Kind='dml'; Tables='t_logical'
       Steps=@("SELECT ID FROM t_logical WHERE NOT FLAG")
       CheckSql='SELECT ID FROM t_logical WHERE FLAG'
       Want=@{ Rc='OK'; Rows=1; CheckRows=1; First=@('1') }
       Why='A logical column alone in WHERE is its value: FLAG finds the true row, NOT FLAG the false one (AIF-117). Up to 0.3.9 FLAG found both.' }
    @{ Id='write.logical-alone-update'; Group='write'; Kind='dml'; Tables='t_logical'
       Steps=@("UPDATE t_logical SET ID = 9 WHERE FLAG")
       CheckSql='SELECT ID FROM t_logical WHERE ID = 9'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1 }
       Why='UPDATE ... WHERE FLAG changes the true row only (AIF-117). Up to 0.3.9 it changed both.' }
    @{ Id='write.logical-alone-delete'; Group='write'; Kind='dml'; Tables='t_logical'
       Steps=@("DELETE FROM t_logical WHERE FLAG")
       CheckSql='SELECT ID FROM t_logical'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; First=@('2') }
       Why='DELETE ... WHERE FLAG removes the true row only (AIF-117). Up to 0.3.9 it removed both.' }
    @{ Id='write.multi-row-values'; Group='write'; Kind='dml'; Tables='customers'
       Steps=@("INSERT INTO customers (CUST_ID,NAME) VALUES (5,'Five'),(6,'Six'),(7,'Seven')")
       CheckSql='SELECT CUST_ID FROM customers'
       Want=@{ Rc='SQL_SUCCESS'; Rows=3; CheckRows=7 }
       Why='A multi-row VALUES list reports its full row count.' }
    @{ Id='write.second-statement'; Group='write'; Kind='dml'; Tables='customers'
       Steps=@("INSERT INTO customers (CUST_ID,NAME) VALUES (5,'Five')", "UPDATE customers SET NAME = 'Fifth' WHERE CUST_ID = 5")
       CheckSql='SELECT NAME FROM customers WHERE CUST_ID = 5'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; First=@('Fifth') }
       Why='A second statement on the same connection sees the first one autocommitted.' }
    @{ Id='write.no-where'; Group='write'; Kind='dml'; Tables='customers'
       Steps=@("UPDATE customers SET CREDIT = 0")
       Want=@{ Rc='SQL_ERROR'; State='0A000'; TableBytes='unchanged' }
       Why='UPDATE without WHERE is refused 0A000 (D4).' }
    @{ Id='write.rowcount-zero'; Group='write'; Kind='dml'; Tables='customers'
       Steps=@("UPDATE customers SET CREDIT = 1 WHERE CUST_ID = 999")
       Want=@{ Rc='SQL_SUCCESS'; Rows=0; TableBytes='unchanged' }
       Why='An UPDATE that matches nothing succeeds with SQLRowCount 0 and changes no byte.' }
    @{ Id='write.stacked'; Group='write'; Kind='dml'; Tables='customers'
       Steps=@("INSERT INTO customers (CUST_ID,NAME) VALUES (9,'Nine'); DELETE FROM customers WHERE CUST_ID = 1")
       Want=@{ Rc='SQL_ERROR'; State='0A000'; TableBytes='unchanged' }
       Why='One statement per call: a stacked second statement refuses the whole call.' }
    # values (OW9)
    @{ Id='write.null-nullable'; Group='write'; Kind='dml'; Tables='nulls'
       Steps=@("INSERT INTO nulls (ID,LABEL) VALUES (5,NULL)")
       CheckSql='SELECT ID, LABEL FROM nulls WHERE ID = 5'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; First=@('5','NULL') }
       Why='NULL into a declared-NULL field is stored NULL.' }
    @{ Id='write.null-not-nullable'; Group='write'; Kind='dml'; Tables='nulls'
       Steps=@("INSERT INTO nulls (ID,LABEL) VALUES (NULL,'x')")
       Want=@{ Rc='SQL_ERROR'; State='23000'; TableBytes='unchanged' }
       Why='NULL into a field not declared NULL is refused 23000.' }
    @{ Id='write.empty-string-c'; Group='write'; Kind='dml'; Tables='customers'
       Steps=@("INSERT INTO customers (CUST_ID,NAME) VALUES (6,'')")
       CheckSql='SELECT CUST_ID, NAME FROM customers WHERE CUST_ID = 6'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; First=@('6','') }
       Why='An empty string into C stores blank, not NULL (R3).' }
    @{ Id='write.empty-numeric'; Group='write'; Kind='dml'; Tables='customers'
       Steps=@("INSERT INTO customers (CUST_ID,NAME,CREDIT) VALUES (7,'Seven','')")
       Want=@{ Rc='SQL_ERROR'; State='22018'; TableBytes='unchanged' }
       Why='An empty string into N is refused 22018; a blank number is written only by omitting the column.' }
    @{ Id='write.overwide'; Group='write'; Kind='dml'; Tables='customers'
       Steps=@("INSERT INTO customers (CUST_ID,NAME) VALUES (7,'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123')")
       Want=@{ Rc='SQL_ERROR'; State='22001'; TableBytes='unchanged' }
       Why='Text wider than the field is refused 22001, never truncated.' }
    @{ Id='write.overflow'; Group='write'; Kind='dml'; Tables='customers'
       Steps=@("INSERT INTO customers (CUST_ID,NAME,CREDIT) VALUES (7,'Seven',99999999999999)")
       Want=@{ Rc='SQL_ERROR'; State='22003'; TableBytes='unchanged' }
       Why='A number too large for N(12,2) is refused 22003.' }
    # gates (OW8, OW10, OW11, OW12)
    # WM-13: the three OW9 cases WM-7a left unprobed, plus the SQL date and
    # datetime literal forms, measured through the driver for the user page.
    @{ Id='write.decimals-over'; Group='write'; Kind='dml'; Tables='customers'
       Steps=@("UPDATE customers SET CREDIT = 1.257 WHERE CUST_ID = 1")
       CheckSql='SELECT CREDIT FROM customers WHERE CUST_ID = 1'
       Want=@{ Rc='SQL_SUCCESS_WITH_INFO'; State='01S07'; CheckRows=1; First=@('1.26') }
       Why='Derald ruling 2026-12-09: more decimals than N(12,2) holds ROUNDS like the CLI (half away from zero, engine 2179d6054) and the statement warns 01S07 (fractional truncation) per the ODBC spec.' }
    @{ Id='write.decimals-exact'; Group='write'; Kind='dml'; Tables='customers'
       Steps=@("UPDATE customers SET CREDIT = 1.25 WHERE CUST_ID = 1")
       CheckSql='SELECT CREDIT FROM customers WHERE CUST_ID = 1'
       Want=@{ Rc='SQL_SUCCESS'; NoState='01S07'; CheckRows=1; First=@('1.25') }
       Why='An UPDATE whose value has exactly the decimals N(12,2) holds is plain SQL_SUCCESS: no 01S07.' }
    @{ Id='write.decimals-exact-insert'; Group='write'; Kind='dml'; Tables='customers'
       Steps=@("INSERT INTO customers (CUST_ID,NAME,CREDIT) VALUES (7,'Seven',12.50)")
       CheckSql='SELECT CREDIT FROM customers WHERE CUST_ID = 7'
       Want=@{ Rc='SQL_SUCCESS'; NoState='01S07'; CheckRows=1; First=@('12.50') }
       Why='An INSERT whose value has exactly the decimals N(12,2) holds is plain SQL_SUCCESS: no 01S07.' }
    @{ Id='write.empty-date'; Group='write'; Kind='dml'; Tables='t_date'
       Steps=@("INSERT INTO t_date (ID, DAY) VALUES (2, '')")
       Want=@{ Rc='SQL_ERROR'; State='22007'; TableBytes='unchanged' }
       Why='Owner ruling 2026-12-05: an empty string into a D field is refused 22007 over ODBC, the mirror of the read side (D1 refuses a blank date 22007). A blank date is written only by omitting the column. The CLI keeps storing a blank date (WM-3e-2a).' }
    @{ Id='write.empty-date-param'; Group='write'; Kind='dml'; Tables='t_date'; Params='wchar:'
       Steps=@("INSERT INTO t_date (ID, DAY) VALUES (2, ?)")
       Want=@{ Rc='SQL_ERROR'; State='22007'; TableBytes='unchanged' }
       Why='Owner ruling 2026-12-05: an empty string bound as a parameter into a D field is refused 22007, like the literal.' }
    @{ Id='write.empty-date-omitted'; Group='write'; Kind='dml'; Tables='t_date'
       Steps=@("INSERT INTO t_date (ID) VALUES (2)")
       CheckSql='SELECT ID FROM t_date WHERE ID = 2'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; TableBytes='changed' }
       Why='Owner ruling 2026-12-05: omitting a D column is the way to write a blank date over ODBC.' }
    @{ Id='write.iso-date'; Group='write'; Kind='dml'; Tables='t_date'
       Steps=@("INSERT INTO t_date (ID, DAY) VALUES (3, '2024-01-15')")
       CheckSql='SELECT ID, DAY FROM t_date WHERE ID = 3'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; First=@('3','2024-01-15') }
       Why='ISO YYYY-MM-DD into a D field is stored and reads back as a date.' }
    @{ Id='write.iso-datetime'; Group='write'; Kind='dml'; Tables='t_stamp'
       Steps=@("INSERT INTO t_stamp (ID, NAME, STAMP) VALUES (9, 'zone', '2024-01-15T23:30:00-08:00')")
       CheckSql='SELECT ID, NAME, STAMP FROM t_stamp WHERE ID = 9'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; First=@('9','zone','2024-01-16 07:30:00') }
       Why='An ISO datetime with an offset into a T field is accepted, converted to UTC (s15.2), and reads back as UTC.' }
    @{ Id='write.iso-datetime-ms'; Group='write'; Kind='dml'; Tables='t_stamp'
       Steps=@("INSERT INTO t_stamp (ID, NAME, STAMP) VALUES (9, 'ms', '2024-01-15 12:00:00.2504')")
       CheckSql='SELECT ID, STAMP FROM t_stamp WHERE ID = 9'
       Want=@{ Rc='SQL_SUCCESS_WITH_INFO'; State='01S07'; CheckRows=1; First=@('9','2024-01-15 12:00:00.250') }
       Why='MS-c: a literal finer than a millisecond rounds to the nearest one and warns 01S07.' }
    @{ Id='write.foreign-format-dbase'; Group='write'; Kind='dml'; Tables='t_dbase'
       Steps=@("INSERT INTO t_dbase (ID,NAME) VALUES (2,'two')")
       Want=@{ Rc='SQL_ERROR'; State='0A000'; TableBytes='unchanged' }
       Why='A dBASE table is read-only over ODBC (OW10): 0A000, no byte changed.' }
    @{ Id='write.foreign-format-vfp'; Group='write'; Kind='dml'; Tables='t_vfp'
       Steps=@("UPDATE t_vfp SET NAME = 'x' WHERE ID = 1")
       Want=@{ Rc='SQL_ERROR'; State='0A000'; TableBytes='unchanged' }
       Why='A VFP table is read-only over ODBC (OW10): 0A000, no byte changed.' }
    # MW-0: measurement targets are the historical defect, not desired semantics.
    # ExpectedRed is distinct from PASS; a different result still fails the gate.
    @{ Id='read.memo-blank-slot'; Group='mw0'; Kind='dml'; Tables='t_memo'; CowCheck=$true
       CliSetup=@('USE t_memo','APPEND','REPLACE ID WITH 2')
       Steps=@('SELECT NOTES FROM t_memo WHERE ID = 2')
       Want=@{ Rc='OK'; Rows=1; First=@(''); Cow='PASS' }
       Why='CLI APPEND leaves a space-filled memo slot. Up to 0.3.13 the read failed HY000 (MW-0 G1); from 0.3.14 it is an empty memo.' }
    @{ Id='write.memo-blank-slot-prev'; Group='mw0'; Kind='dml'; Tables='t_memo'; CowCheck=$true; ExpectedRed=$true
       CliSetup=@('USE t_memo','APPEND','REPLACE ID WITH 2')
       Steps=@("UPDATE t_memo SET NOTES = 'first write' WHERE ID = 2")
       CheckSql='SELECT ID, NOTES FROM t_memo WHERE ID = 2'
       Want=@{ Rc='SQL_SUCCESS'; First=@('2','first write'); Cow='PASS'; CallsLike='*prev 2314885530818453536*' }
       Why='MW-0 G1 expected-red: record the first write linking to 0x2020202020202020, preserving all older objects.' }
    @{ Id='lock.pack-during-txn'; Group='mw0'; Kind='dml'; Tables='t_mw_pack'; CowCheck=$true
       CliSetup=@('USE t_mw_pack','GO 2','DELETE NEXT 1')
       StageSteps=@('ATTR:102=0',"UPDATE t_mw_pack SET NOTES = 'staged pack memo' WHERE ID = 1")
       InterleaveCli='PACK'; Steps=@('ENDTRAN:COMMIT'); CheckSql='SELECT ID, NOTES FROM t_mw_pack ORDER BY ID'
       Want=@{ Rc='SQL_SUCCESS'; Cow='PASS'; First=@('1','staged pack memo'); CallsLike='*PACK: refused -- the table is in use*' }
       Why='MW3 (ruled 2026-12-15 PT): CLI PACK during an open ODBC write transaction is refused by the engine exclusive table lock on every OS (before MW3 Windows refused only by OS file sharing and Linux lost the staged update, AIF-203 L4); COMMIT then succeeds and the staged memo reads back.' }
    @{ Id='lock.zap-during-txn'; Group='mw0'; Kind='dml'; Tables='t_mw_zap'; CowCheck=$true
       StageSteps=@('ATTR:102=0',"UPDATE t_mw_zap SET NOTES = 'staged zap memo' WHERE ID = 1")
       InterleaveCli='ZAP'; Steps=@('ENDTRAN:COMMIT'); CheckSql='SELECT ID, NOTES FROM t_mw_zap'
       Want=@{ Rc='SQL_SUCCESS'; Cow='PASS'; First=@('1','staged zap memo'); CallsLike='*ZAP: refused -- the table is in use*' }
       Why='MW3 (ruled 2026-12-15 PT): CLI ZAP during an open ODBC write transaction is refused by the engine exclusive table lock on every OS; COMMIT then succeeds and the staged memo reads back.' }
    @{ Id='write.memo-wchar-nonascii'; Group='mw0'; Kind='dml'; Tables='t_memo'; CowCheck=$true
       Params='wchar:café €'; Steps=@('UPDATE t_memo SET NOTES = ? WHERE ID = 1'); CheckSql='SELECT ID, NOTES FROM t_memo'
       Want=@{ Rc='SQL_SUCCESS'; Cow='PASS'; First=@('1','café €') }
       Why='ODBC 0.3.8 (MW1, was MW-0 G3 expected-red 22018): a SQL_C_WCHAR parameter with accented text stores into a memo as UTF-8 and reads back unchanged; the old object stays in the store (copy-on-write).' }
    @{ Id='write.char-wchar-nonascii'; Group='mw0'; Kind='dml'; Tables='t_text'
       Params='wchar:Ñandú €'; Steps=@('UPDATE t_text SET NAME = ? WHERE ID = 3'); CheckSql='SELECT ID, NAME FROM t_text WHERE ID = 3'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; First=@('3','Ñandú €'); TableBytes='changed' }
       Why='ODBC 0.3.8 (MW1 write side): a SQL_C_WCHAR parameter into a C field is stored in the table''s code page (DQ-0243; the ANSI code page until 0.3.9) and reads back as the same characters.' }
    @{ Id='write.char-wchar-insert'; Group='mw0'; Kind='dml'; Tables='t_text'
       Params=@('int:9','wchar:Zoë'); Steps=@('INSERT INTO t_text (ID, NAME) VALUES (?, ?)'); CheckSql='SELECT ID, NAME FROM t_text WHERE ID = 9'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; First=@('9','Zoë') }
       Why='ODBC 0.3.8: the same through INSERT VALUES.' }
    @{ Id='write.char-wchar-unencodable'; Group='mw0'; Kind='dml'; Tables='t_text'
       Params='wchar:中文'; Steps=@('UPDATE t_text SET NAME = ? WHERE ID = 3')
       Want=@{ Rc='SQL_ERROR'; State='22018'; TableBytes='unchanged' }
       Why='ODBC 0.3.8: a character the code page cannot hold is refused 22018 and nothing is written (never stored as a question mark or a best fit). A memo field takes any Unicode text.' }
    @{ Id='write.wchar-in-expression'; Group='mw0'; Kind='dml'; Tables='t_text'
       Params='wchar:café'; Steps=@('UPDATE t_text SET NAME = UPPER(?) WHERE ID = 3'); CheckSql='SELECT ID, NAME FROM t_text WHERE ID = 3'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; First=@('3','CAFé') }
       Why='ODBC 0.3.8: inside an expression an accented SQL_C_WCHAR value is ANSI-code-page text, as in a WHERE, so the expression sees the characters (UPPER changes ASCII letters only, as the engine does) and the C field stores the result.' }
    @{ Id='params.wchar-nonascii-where'; Group='params'; Kind='params'; Params='wchar:Café €'; Tables='t_text'
       Sql='SELECT ID, NAME FROM t_text WHERE NAME = ?'
       Want=@{ Rc='OK'; Rows=1; First=@('4','Café €') }
       Why='ODBC 0.3.8: a SQL_C_WCHAR parameter in a WHERE compares in the table''s code page (DQ-0243), so it matches the accented C field; the row reads back wide as the same characters (0.3.7).' }
    @{ Id='params.wchar-unencodable-where'; Group='params'; Kind='params'; Params='wchar:中'; Tables='t_text'
       Sql='SELECT ID FROM t_text WHERE NAME = ?'
       Want=@{ Rc='SQL_ERROR'; State='22018' }
       Why='ODBC 0.3.8: a WHERE value the code page cannot hold is refused 22018 rather than compared as a question mark.' }
    @{ Id='write.memo-empty-string'; Group='mw0'; Kind='dml'; Tables='t_memo'; CowCheck=$true
       Steps=@("UPDATE t_memo SET NOTES = '' WHERE ID = 1"); CheckSql='SELECT ID, NOTES FROM t_memo'
       Want=@{ Rc='SQL_SUCCESS'; Cow='PASS'; First=@('1','') }
       Why='MW-0 G6: measure an empty payload separately from a never-written slot and stored NULL.' }
    @{ Id='write.memo-null-declared'; Group='mw0'; Kind='dml'; Tables='t_mw_null'; CowCheck=$true
       Steps=@('UPDATE t_mw_null SET NOTES = NULL WHERE ID = 1'); CheckSql='SELECT ID, NOTES FROM t_mw_null'
       Want=@{ Rc='SQL_SUCCESS'; Cow='PASS'; First=@('1','NULL') }
       Why='MW-0 G6: NULL into a declared nullable memo; old objects retained.' }
    @{ Id='write.memo-null-not-null'; Group='mw0'; Kind='dml'; Tables='t_memo'; CowCheck=$true
       Steps=@('UPDATE t_memo SET NOTES = NULL WHERE ID = 1')
       Want=@{ Rc='SQL_ERROR'; State='23000'; Cow='PASS'; TableBytes='unchanged' }
       Why='MW-0 G6: measure current refusal of NULL into a non-nullable memo, without deciding MW7.' }
    @{ Id='cli.memo-accented-then-odbc'; Group='mw0'; Kind='dml'; Tables='t_memo'; CowCheck=$true; CliEncoding='utf8'
       CliSetup=@('USE t_memo','GO TOP','REPLACE NOTES WITH "café"'); Steps=@('SELECT NOTES FROM t_memo')
       Want=@{ Rc='SQL_SUCCESS'; Cow='PASS'; First=@('café'); NoFetchError=$true }
       Why='MW-0 G8: explicit UTF-8 script bytes through CLI REPLACE, then ODBC wide read; script bytes and process ANSI code page recorded.' }
    @{ Id='cli.memo-accented-ansi-then-odbc'; Group='mw0'; Kind='dml'; Tables='t_memo'; CowCheck=$true; CliEncoding='ansi'; ExpectedRed=$true
       CliSetup=@('USE t_memo','GO TOP','REPLACE NOTES WITH "café"'); Steps=@('SELECT NOTES FROM t_memo')
       Want=@{ Rc='SQL_SUCCESS'; State='22018'; Cow='PASS' }
       Why='MW-0 G8 expected-red on non-UTF8 ACP: compare explicit ANSI script bytes with UTF-8 input. Record actual ACP; never infer encoding from rendered output.'
       Linux=@{ ExpectedRed=$false; Want=@{ Rc='SQL_SUCCESS'; NoState='22018'; Cow='PASS'; First=@('café') }
                Why='AIF-203 L4 platform row: the Linux ANSI code page is UTF-8, so the CLI script writes UTF-8 memo bytes and the driver reads them back as written; the Windows red (1252 bytes in a UTF-8 memo) cannot occur.' } }
    @{ Id='soak.memo-growth'; Group='mw0'; Kind='dml'; Tables='t_memo'; CowCheck=$true; GrowthSteps=10
       Want=@{ Rc='SQL_SUCCESS'; Cow='PASS'; CallsLike='*growth step=10 rc=SQL_SUCCESS bytes=*' }
       Why='MW-0 G4: ten autocommitted updates of one memo; each step records sidecar bytes and the original-object census. No reclamation.' }
    @{ Id='write.memo'; Group='write'; Kind='dml'; Tables='t_memo'; CowCheck=$true
       Steps=@("UPDATE t_memo SET NOTES = 'new' WHERE ID = 1")
       CheckSql='SELECT ID, NOTES FROM t_memo'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; First=@('1','new'); Cow='PASS' }
       Why='WM-10: UPDATE of a memo appends a new object (copy-on-write); the old object is still in the store byte for byte. Until WM-10 this was refused 0A000.' }
    @{ Id='write.memo-insert'; Group='write'; Kind='dml'; Tables='t_memo'; CowCheck=$true
       Steps=@("INSERT INTO t_memo (ID, NOTES) VALUES (2, 'second memo')")
       CheckSql='SELECT ID, NOTES FROM t_memo WHERE ID = 2'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; First=@('2','second memo'); Cow='PASS' }
       Why='WM-10: INSERT with a memo value appends one object and the row names it.' }
    @{ Id='write.memo-param'; Group='write'; Kind='dml'; Tables='t_memo'; CowCheck=$true; Params='wchar:from a parameter'
       Steps=@("UPDATE t_memo SET NOTES = ? WHERE ID = 1")
       CheckSql='SELECT ID, NOTES FROM t_memo'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; First=@('1','from a parameter'); Cow='PASS' }
       Why='WM-10: a bound parameter writes a memo like a literal does.' }
    @{ Id='write.memo-long-param'; Group='write'; Kind='dml'; Tables='t_memo'; CowCheck=$true; Params='wlong:20000'
       Steps=@("UPDATE t_memo SET NOTES = ? WHERE ID = 1")
       CheckSql='SELECT ID, NOTES FROM t_memo'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; Cow='PASS' }
       Why='WM-10: a 20,000-character value bound as SQL_WLONGVARCHAR in one buffer is written as one new memo object. Data-at-execution (SQLPutData) is still refused HYC00.' }
    @{ Id='write.memo-rollback'; Group='write'; Kind='dml'; Tables='t_memo'; CowCheck=$true
       Steps=@('ATTR:102=0', "UPDATE t_memo SET NOTES = 'rolled back' WHERE ID = 1", 'ENDTRAN:ROLLBACK')
       CheckSql='SELECT ID, NOTES FROM t_memo'
       Want=@{ Rc='SQL_SUCCESS'; CheckRows=1; First=@('1','memo text'); Cow='PASS' }
       Why='WM-10: a rolled-back memo write leaves the row on its old object; the new object stays in the store as an orphan (as a CLI ROLLBACK leaves one), never a loss.' }
    # DQ-0466: a memo cell holds the number of an object in the memo file. Until ODBC
    # 0.3.17 a write that read a memo worked with that number. t_memo's memo is object 1.
    @{ Id='write.memo-from-itself'; Group='write'; Kind='dml'; Tables='t_memo'; CowCheck=$true
       Steps=@("UPDATE t_memo SET NOTES = NOTES + ' more' WHERE ID = 1")
       CheckSql='SELECT ID, NOTES FROM t_memo'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; First=@('1','memo text more'); Cow='PASS' }
       Why='DQ-0466: SET reads the old text of the memo. Up to 0.3.16 this stored "1 more", and the text was lost.' }
    @{ Id='write.char-from-memo'; Group='write'; Kind='dml'; Tables='t_memo_side'; CowCheck=$true
       Steps=@("UPDATE t_memo_side SET NOTES = 'short' WHERE ID = 1", 'UPDATE t_memo_side SET NAME = NOTES WHERE ID = 1')
       CheckSql='SELECT ID, NAME, NOTES FROM t_memo_side'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; First=@('1','short','short'); Cow='PASS' }
       Why='DQ-0466: a character field set from a memo gets its text. Up to 0.3.16 it got the object number.' }
    @{ Id='write.memo-where-text'; Group='write'; Kind='dml'; Tables='t_memo'; CowCheck=$true
       Steps=@("UPDATE t_memo SET ID = 7 WHERE NOTES LIKE 'memo%'")
       CheckSql='SELECT ID, NOTES FROM t_memo'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; First=@('7','memo text'); Cow='PASS' }
       Why='DQ-0466: the WHERE of an UPDATE compares the text of a memo. Up to 0.3.16 it found no row.' }
    @{ Id='write.memo-where-param'; Group='write'; Kind='dml'; Tables='t_memo'; Params='wchar:memo text'
       Steps=@('DELETE FROM t_memo WHERE NOTES = ?')
       CheckSql='SELECT ID FROM t_memo'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=0 }
       Why='DQ-0466: the WHERE of a DELETE compares the text of a memo with a bound value. Up to 0.3.16 it found no row.' }
    @{ Id='write.memo-where-number'; Group='write'; Kind='dml'; Tables='t_memo'; CowCheck=$true
       Steps=@("DELETE FROM t_memo WHERE NOTES = '1'")
       CheckSql='SELECT ID, NOTES FROM t_memo'
       Want=@{ Rows=0; CheckRows=1; First=@('1','memo text'); Cow='PASS'; TableBytes='unchanged' }
       Why='DQ-0466: the number of a memo object is not its value. Up to 0.3.16 this deleted a row that the statement did not mean.' }
    @{ Id='write.memo-staged-read'; Group='write'; Kind='dml'; Tables='t_memo'; CowCheck=$true
       Steps=@('ATTR:102=0', "UPDATE t_memo SET NOTES = NOTES + ' a' WHERE ID = 1", "UPDATE t_memo SET NOTES = NOTES + ' b' WHERE NOTES = 'memo text a'", 'ENDTRAN:COMMIT')
       CheckSql='SELECT ID, NOTES FROM t_memo'
       Want=@{ Rc='SQL_SUCCESS'; CheckRows=1; First=@('1','memo text a b'); Cow='PASS' }
       Why='DQ-0466: inside a transaction, a write reads the memo text that the transaction stored itself.' }
    @{ Id='write.memo-container-value'; Group='write'; Kind='dml'; Tables='t_memo'
       Steps=@("UPDATE t_memo SET NOTES = 'DTWSSNAP 1 forged' WHERE ID = 1")
       Want=@{ Rc='SQL_ERROR'; State='0A000'; TableBytes='unchanged' }
       Why='WM-10: a value that is an engine container header is refused 0A000 and nothing is written: containers belong to the catalog that owns them.' }
    @{ Id='write.memo-container-row'; Group='write'; Kind='dml'; Tables='t_memo_minidb'
       Steps=@("UPDATE t_memo_minidb SET NOTES = 'plain' WHERE ID = 1")
       CheckSql='SELECT ID FROM t_memo_minidb'
       Want=@{ Rc='SQL_ERROR'; State='0A000'; TableBytes='unchanged'; CheckRows=1 }
       Why='WM-10: a row whose memo holds a MiniDB is not replaced by SQL (0A000), so the container is never detached; reading it is unchanged.' }
    @{ Id='write.memo-binary'; Group='write'; Kind='dml'; Tables='t_blob_small'
       Steps=@("UPDATE t_blob_small SET NOTES = 'text' WHERE ID = 1")
       Want=@{ Rc='SQL_ERROR'; State='0A000'; TableBytes='unchanged' }
       Why='WM-10b: a binary memo is written from a binary parameter only; a text literal is refused 0A000 and nothing is written (SQL text cannot carry its bytes).' }
    @{ Id='write.memo-binary-param'; Group='write'; Kind='dml'; Tables='t_blob_small'; CowCheck=$true; Params='binary:00FF00AB10'
       Steps=@("UPDATE t_blob_small SET NOTES = ? WHERE ID = 1")
       CheckSql='SELECT ID, NOTES FROM t_blob_small'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; First=@('1','00FF00AB10'); Cow='PASS' }
       Why='WM-10b: SQL_C_BINARY into a binary memo appends a new Binary object holding exactly those bytes, NULs included (read back as hex); the old object is kept.' }
    @{ Id='write.wblob-text'; Group='write'; Kind='dml'; Tables='t_wblob'
       Steps=@("UPDATE t_wblob SET PIC = 'text' WHERE ID = 1")
       Want=@{ Rc='SQL_ERROR'; State='0A000'; TableBytes='unchanged' }
       Why='DQ-0084 B2: text into a native BLOB is refused 0A000 and nothing is written.' }
    @{ Id='write.wblob-param'; Group='write'; Kind='dml'; Tables='t_wblob'; Params='binary:00FF00AB10'
       Steps=@("UPDATE t_wblob SET PIC = ? WHERE ID = 1")
       CheckSql='SELECT ID, PIC FROM t_wblob WHERE ID = 1'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; First=@('1','00FF00AB10') }
       Why='DQ-0084 B2: SQL_C_BINARY into a native BLOB stores exactly those bytes, NULs included.' }
    @{ Id='write.wblob-hex'; Group='write'; Kind='dml'; Tables='t_wblob'
       Steps=@("UPDATE t_wblob SET PIC = X'414243' WHERE ID = 2")
       CheckSql='SELECT ID, PIC FROM t_wblob WHERE ID = 2'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; First=@('2','414243') }
       Why='DQ-0084 B2: an X''..'' hex literal stores its bytes, over ODBC as from the CLI; the NULL row becomes a value.' }
    @{ Id='write.memo-binary-insert-long'; Group='write'; Kind='dml'; Tables='t_blob'; CowCheck=$true; Params='binlong:100000'
       Steps=@("INSERT INTO t_blob (ID, NOTES) VALUES (2, ?)")
       CheckSql='SELECT ID FROM t_blob WHERE ID = 2'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; Cow='PASS' }
       Why='WM-10b: 100,000 bytes bound in one buffer go into one Binary object; they never pass through the SQL text.' }
    @{ Id='write.memo-dae-binary'; Group='write'; Kind='dml'; Tables='t_blob'; CowCheck=$true; Params='dae-binary:50000'
       Steps=@("UPDATE t_blob SET NOTES = ? WHERE ID = 1")
       CheckSql='SELECT ID FROM t_blob'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; Cow='PASS' }
       Why='WM-10b: data-at-execution. SQLExecute returns SQL_NEED_DATA, SQLParamData names the parameter, 13 SQLPutData pieces send 50,000 bytes, and the last SQLParamData runs the UPDATE.' }
    @{ Id='write.memo-dae-text'; Group='write'; Kind='dml'; Tables='t_memo'; CowCheck=$true; Params='dae-wchar:30000'
       Steps=@("UPDATE t_memo SET NOTES = ? WHERE ID = 1")
       CheckSql='SELECT ID FROM t_memo'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; Cow='PASS' }
       Why='WM-10b: a 30,000-character text memo sent with SQLPutData in 1,000-character pieces is one new text object.' }
    @{ Id='write.memo-binary-into-text'; Group='write'; Kind='dml'; Tables='t_memo'; Params='binary:414243'
       Steps=@("UPDATE t_memo SET NOTES = ? WHERE ID = 1")
       Want=@{ Rc='SQL_ERROR'; State='0A000'; TableBytes='unchanged' }
       Why='WM-10b: a binary parameter is stored only as the whole value of a binary memo column; into a text memo it is refused 0A000.' }
    @{ Id='write.memo-binary-in-where'; Group='write'; Kind='dml'; Tables='t_blob_small'; Params='binary:00010203'
       Steps=@("UPDATE t_blob_small SET ID = 2 WHERE NOTES = ?")
       Want=@{ Rc='SQL_ERROR'; State='07006'; TableBytes='unchanged' }
       Why='WM-10b: a binary parameter in a WHERE clause is refused 07006 before anything runs: a comparison would not refuse it, so it could only be wrong.' }
    @{ Id='crash.memo-after-decision'; Group='crash'; Kind='dml'; Tables='t_memo'; CowCheck=$true
       CrashAt='apply-1'; CrashSql="UPDATE t_memo SET NOTES = 'survived the crash' WHERE ID = 1"
       Steps=@('SELECT ID, NOTES FROM t_memo')
       CheckSql='SELECT ID, NOTES FROM t_memo'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; First=@('1','survived the crash'); ChildExit=86; Cow='PASS' }
       Why='WM-10: a process dies after the commit decision, before the row is written. The memo object was synced before the decision, so the next connection replays the row and its memo reads back.' }
    @{ Id='write.memo-row-delete'; Group='write'; Kind='dml'; Tables='t_memo'
       Steps=@("DELETE FROM t_memo WHERE ID = 1")
       CheckSql='SELECT ID FROM t_memo'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=0 }
       Why='DELETE of a row with a memo is allowed (OW8): it is logical and leaves the memo.' }
    @{ Id='write.txn-text'; Group='write'; Kind='dml'; Tables='customers'
       Steps=@("BEGIN")
       Want=@{ Rc='SQL_ERROR'; State='0A000' }
       Why='Transaction control is the API (SQLEndTran, SQL_ATTR_AUTOCOMMIT), never SQL text (OW11).' }
    @{ Id='write.txn-text-commit'; Group='write'; Kind='dml'; Tables='customers'
       Steps=@("COMMIT")
       Want=@{ Rc='SQL_ERROR'; State='0A000' }
       Why='COMMIT as SQL text is refused 0A000 (OW11).' }
    @{ Id='write.network-share'; Group='write'; Kind='dml'; Tables='customers'
       Steps=@("INSERT INTO customers (CUST_ID,NAME) VALUES (9,'Nine')")
       Unc=$true
       CheckSql='SELECT CUST_ID, NAME FROM customers WHERE CUST_ID = 9'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; TableBytes='changed' }
       Why='WM-12 lifted OW12: a data root on a network share is written like a local one; the stale-lock rule is host-aware (AIF-178 F-4). Uses the local admin share. Until WM-12 this was refused HY000.' }

    # ---- write mode (WM-7b): manual transactions -------------------------
    @{ Id='txn.commit'; Group='txn'; Kind='dml'; Tables='customers'
       Steps=@("ATTR:102=0", "INSERT INTO customers (CUST_ID,NAME) VALUES (5,'Five')", "INSERT INTO customers (CUST_ID,NAME) VALUES (6,'Six')", "ENDTRAN:COMMIT")
       CheckSql='SELECT CUST_ID FROM customers'
       Want=@{ Rc='SQL_SUCCESS'; CheckRows=6; TableBytes='changed' }
       Why='Autocommit off: two INSERTs commit together at SQLEndTran(SQL_COMMIT).' }
    @{ Id='txn.rollback'; Group='txn'; Kind='dml'; Tables='customers'
       Steps=@("ATTR:102=0", "INSERT INTO customers (CUST_ID,NAME) VALUES (5,'Five')", "UPDATE customers SET NAME = 'X' WHERE CUST_ID = 1", "ENDTRAN:ROLLBACK")
       CheckSql='SELECT CUST_ID FROM customers'
       Want=@{ Rc='SQL_SUCCESS'; CheckRows=4; TableBytes='unchanged' }
       Why='SQLEndTran(SQL_ROLLBACK) leaves every table file byte-identical to before (s10).' }
    @{ Id='txn.nothing-open'; Group='txn'; Kind='dml'; Tables='customers'
       Steps=@("ATTR:102=0", "ENDTRAN:COMMIT")
       Want=@{ Rc='SQL_SUCCESS'; TableBytes='unchanged' }
       Why='SQLEndTran with no transaction open is a successful no-op (ODBC spec).' }
    @{ Id='txn.read-own-writes'; Group='txn'; Kind='dml'; Tables='customers'
       Steps=@("ATTR:102=0", "INSERT INTO customers (CUST_ID,NAME) VALUES (5,'Five')", "SELECT CUST_ID FROM customers", "ENDTRAN:ROLLBACK")
       Judged=3
       Want=@{ Rc='SQL_SUCCESS'; Rows=5; TableBytes='unchanged' }
       Why='Inside its transaction a connection reads its own staged rows (D3).' }
    @{ Id='txn.no-dirty-read'; Group='txn'; Kind='dml'; Tables='customers'
       Steps=@("ATTR:102=0", "INSERT INTO customers (CUST_ID,NAME) VALUES (5,'Five')", "PEEK:SELECT CUST_ID FROM customers", "ENDTRAN:ROLLBACK")
       Judged=3
       Want=@{ Rc='SQL_SUCCESS'; Rows=4 }
       Why='A second connection does not see rows staged by an open transaction (read committed).' }
    @{ Id='txn.statement-atomic'; Group='txn'; Kind='dml'; Tables='customers'
       Steps=@("ATTR:102=0", "INSERT INTO customers (CUST_ID,NAME) VALUES (5,'Five')", "INSERT INTO customers (CUST_ID,NAME) VALUES (6,'Six')", "TRY:INSERT INTO customers (CUST_ID,NAME) VALUES (7,'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123')", "INSERT INTO customers (CUST_ID,NAME) VALUES (8,'Eight')", "ENDTRAN:COMMIT")
       CheckSql='SELECT CUST_ID FROM customers'
       Want=@{ Rc='SQL_SUCCESS'; State='22001'; CheckRows=7 }
       Why='A failed statement has no effect and the transaction goes on (OW6): the overwide INSERT is refused 22001, the other three commit.' }
    @{ Id='txn.multi-table'; Group='txn'; Kind='dml'; Tables=@('customers','orders')
       Steps=@("ATTR:102=0", "INSERT INTO customers (CUST_ID,NAME) VALUES (5,'Five')", "INSERT INTO orders (ORDER_ID,CUST_ID,STATUS) VALUES (104,5,'A')", "ENDTRAN:COMMIT")
       CheckSql='SELECT o.ORDER_ID, c.NAME FROM orders o INNER JOIN customers c ON o.CUST_ID = c.CUST_ID WHERE o.ORDER_ID = 104'
       Want=@{ Rc='SQL_SUCCESS'; CheckRows=1; First=@('104','Five') }
       Why='One transaction over two tables commits as one group decision.' }
    @{ Id='txn.autocommit-on-commits'; Group='txn'; Kind='dml'; Tables='customers'
       Steps=@("ATTR:102=0", "INSERT INTO customers (CUST_ID,NAME) VALUES (5,'Five')", "ATTR:102=1")
       CheckSql='SELECT CUST_ID FROM customers'
       Want=@{ Rc='SQL_SUCCESS'; CheckRows=5 }
       Why='Turning autocommit back on with a transaction open commits it (ODBC spec).' }
    @{ Id='txn.disconnect-open'; Group='txn'; Kind='dml'; Tables='customers'
       Steps=@("ATTR:102=0", "INSERT INTO customers (CUST_ID,NAME) VALUES (5,'Five')", "DISCONNECT")
       Want=@{ Rc='SQL_ERROR'; State='25000'; TableBytes='unchanged' }
       Why='SQLDisconnect with a transaction open is refused 25000 and the connection stays; the harness then rolls back.' }
    @{ Id='txn.isolation-read-committed'; Group='txn'; Kind='dml'; Tables='customers'
       Steps=@("ATTR:108=2")
       Want=@{ Rc='SQL_SUCCESS' }
       Why='SQL_TXN_READ_COMMITTED is the isolation level offered.' }
    @{ Id='txn.isolation-uncommitted-substituted'; Group='txn'; Kind='dml'; Tables='customers'
       Steps=@("ATTR:108=1")
       Want=@{ Rc='SQL_SUCCESS_WITH_INFO'; State='01S02' }
       Why='A read-uncommitted request is substituted with read committed (01S02).' }
    @{ Id='txn.isolation-serializable-refused'; Group='txn'; Kind='dml'; Tables='customers'
       Steps=@("ATTR:108=8")
       Want=@{ Rc='SQL_ERROR'; State='HYC00' }
       Why='Serializable is not offered (HYC00).' }
    @{ Id='txn.info-capable'; Group='txn'; Kind='dml'; Tables='customers'
       Steps=@("INFO16:46")
       Want=@{ Rc='OK'; First=@('1') }
       Why='SQL_TXN_CAPABLE is SQL_TC_DML (s12.1).' }
    @{ Id='txn.info-default-isolation'; Group='txn'; Kind='dml'; Tables='customers'
       Steps=@("INFO32:26")
       Want=@{ Rc='OK'; First=@('2') }
       Why='SQL_DEFAULT_TXN_ISOLATION is SQL_TXN_READ_COMMITTED (s12.1).' }
    @{ Id='txn.info-isolation-option'; Group='txn'; Kind='dml'; Tables='customers'
       Steps=@("INFO32:72")
       Want=@{ Rc='OK'; First=@('2') }
       Why='SQL_TXN_ISOLATION_OPTION is SQL_TXN_READ_COMMITTED only (s12.1).' }
    @{ Id='txn.info-multiple-active'; Group='txn'; Kind='dml'; Tables='customers'
       Steps=@("INFO:37")
       Want=@{ Rc='OK'; First=@('Y') }
       Why='SQL_MULTIPLE_ACTIVE_TXN is Y: each connection has its own transaction (s12.1).' }
    @{ Id='info.mult-result-sets'; Group='connect'; Kind='dml'; Tables='customers'
       Steps=@("INFO:36")
       Want=@{ Rc='OK'; First=@('N') }
       Why='SQL_MULT_RESULT_SETS is N: one statement and one result set per call; stacked statements are refused (guard.stacked, write.stacked) and SQLMoreResults is not exported. The released 0.3.4 driver answers Y.' }
    @{ Id='txn.info-insert-statement'; Group='txn'; Kind='dml'; Tables='customers'
       Steps=@("INFO32:172")
       Want=@{ Rc='OK'; First=@('1') }
       Why='SQL_INSERT_STATEMENT is SQL_IS_INSERT_LITERALS (s12.1).' }
    @{ Id='txn.cursor-preserved'; Group='txn'; Kind='dml'; Tables='customers'
       Steps=@("ATTR:102=0", "INSERT INTO customers (CUST_ID,NAME) VALUES (5,'Five')", "ENDTRAN:COMMIT", "SELECT CUST_ID FROM customers")
       Want=@{ Rc='SQL_SUCCESS'; Rows=5 }
       Why='After SQLEndTran the connection keeps working: statements re-parse and results are materialized (SQL_CB_PRESERVE).' }
    # ---- write mode (WM-7b): locking between connections (OW3, OW4) --------
    @{ Id='lock.two-conn-one-process'; Group='lock'; Kind='dml'; Tables='customers'; Env=@{ DOTTALK_ROW_WRITE_LOCKS='0' }
       Steps=@("ATTR:102=0", "INSERT INTO customers (CUST_ID,NAME) VALUES (5,'Five')", "OTHER:INSERT INTO customers (CUST_ID,NAME) VALUES (6,'Six')", "ENDTRAN:COMMIT")
       Judged=3
       Want=@{ Rc='SQL_ERROR'; State='40001' }
       Why='Table-level rule (DOTTALK_ROW_WRITE_LOCKS=0): a second writer on a table another connection has enlisted is refused 40001; its autocommit statement is rolled back.' }
    @{ Id='lock.first-writer-untouched'; Group='lock'; Kind='dml'; Tables='customers'; Env=@{ DOTTALK_ROW_WRITE_LOCKS='0' }
       Steps=@("ATTR:102=0", "INSERT INTO customers (CUST_ID,NAME) VALUES (5,'Five')", "TRY:OTHER:INSERT INTO customers (CUST_ID,NAME) VALUES (6,'Six')", "ENDTRAN:COMMIT")
       CheckSql='SELECT CUST_ID FROM customers'
       Want=@{ Rc='SQL_SUCCESS'; CheckRows=5; First=@('1') }
       Why='Table-level rule (DOTTALK_ROW_WRITE_LOCKS=0): the refused second writer does not disturb the first: its commit lands, without the refused row.' }
    # Record-level writers, the default since R4 (DQ-0194, owner 2026-12-19 PT).
    @{ Id='lock.row.second-writer-lands'; Group='lock'; Kind='dml'; Tables='customers'
       Steps=@("ATTR:102=0", "INSERT INTO customers (CUST_ID,NAME) VALUES (5,'Five')", "OTHER:INSERT INTO customers (CUST_ID,NAME) VALUES (6,'Six')", "ENDTRAN:COMMIT")
       CheckSql='SELECT CUST_ID FROM customers'
       Want=@{ Rc='SQL_SUCCESS'; CheckRows=6; First=@('1') }
       Why='Record-level writers: a second connection writes the same table beside an open transaction; both rows land.' }
    @{ Id='lock.row.same-row-refused'; Group='lock'; Kind='dml'; Tables='customers'
       Steps=@("ATTR:102=0", "UPDATE customers SET NAME = 'First' WHERE CUST_ID = 1", "OTHER:UPDATE customers SET NAME = 'Other' WHERE CUST_ID = 1", "ENDTRAN:COMMIT")
       Judged=3
       Want=@{ Rc='SQL_ERROR'; State='HYT00' }
       Why='Record-level writers (RL-1): a second connection changing a row another transaction has staged is refused HYT00, that statement only.' }
    @{ Id='lock.row.first-writer-keeps-row'; Group='lock'; Kind='dml'; Tables='customers'
       Steps=@("ATTR:102=0", "UPDATE customers SET NAME = 'First' WHERE CUST_ID = 1", "TRY:OTHER:UPDATE customers SET NAME = 'Other' WHERE CUST_ID = 1", "ENDTRAN:COMMIT")
       CheckSql='SELECT NAME FROM customers WHERE CUST_ID = 1'
       Want=@{ Rc='SQL_SUCCESS'; CheckRows=1; First=@('First') }
       Why='Record-level writers: after the refused clash the first transaction commits its staged row.' }
    @{ Id='lock.reader-during-staging'; Group='lock'; Kind='dml'; Tables='customers'
       Steps=@("ATTR:102=0", "UPDATE customers SET NAME = 'Changed' WHERE CUST_ID = 1", "PEEK:SELECT NAME FROM customers WHERE CUST_ID = 1", "ENDTRAN:ROLLBACK")
       Judged=3
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; First=@('Alpha Robotics') }
       Why='A reader is admitted while another connection stages (the write-intent lock admits readers) and sees the committed value.' }

    # ---- write mode (WM-7c): recovery on open (s10) ----------------------
    # t_recover carries a committed, unapplied journal (NAME before -> after);
    # t_prepared a prepared one no group log decided; t_badlog a TBJ9 log.
    @{ Id='journal.readonly-refused'; Group='journal'; Kind='exec'; Tables='t_recover'
       Sql='SELECT ID, NAME FROM t_recover'
       Want=@{ Rc='SQL_ERROR'; State='HY000' }
       Why='A read-only connection never replays a journal (it writes no table bytes) and never returns pre-commit rows as current: the table is refused HY000. The fixture guard proves it changed nothing.' }
    @{ Id='journal.readwrite-recovers'; Group='journal'; Kind='dml'; Tables='t_recover'
       Steps=@('SELECT NAME FROM t_recover')
       CheckSql='SELECT NAME FROM t_recover'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; First=@('after'); CheckRows=1; TableBytes='changed' }
       Why='A read-write connection replays the committed journal before its first read, as the CLI USE does; a read-only connection then reads the committed row.' }
    @{ Id='journal.recovered-before-write'; Group='journal'; Kind='dml'; Tables='t_recover'
       Steps=@("UPDATE t_recover SET ID = 2 WHERE NAME = 'after'")
       Want=@{ Rc='SQL_SUCCESS'; Rows=1 }
       Why='Recovery runs before the first write too: the UPDATE finds the replayed value.' }
    @{ Id='journal.presumed-abort-readable'; Group='journal'; Kind='exec'; Tables='t_prepared'
       Sql='SELECT NAME FROM t_prepared'
       Want=@{ Rc='OK'; Rows=1; First=@('before') }
       Why='A prepared journal with no decision row is presumed aborted: the table holds committed truth and a read-only connection reads it.' }
    @{ Id='journal.r3-kept-log'; Group='journal'; Kind='dml'; Tables='t_badlog'
       Steps=@('SELECT NAME FROM t_badlog')
       Want=@{ Rc='SQL_ERROR'; State='HY000'; TableBytes='unchanged' }
       Why='A committed journal this build cannot read is kept, not replayed and not discarded; the read-write connection refuses the table HY000.' }

    # ---- write mode (WM-8b): a bound CNX is maintained (s7.0, s7.3) -------
    # t_ix: ID, NAME = 1 delta, 2 alpha, 3 charlie; t_ix.cnx beside it, tags
    # NAME and ID. IndexCheck reads NAME in each tag's order from the file.
    @{ Id='index.insert-every-tag'; Group='index'; Kind='dml'; Tables='t_ix'
       Steps=@("INSERT INTO t_ix (ID, NAME) VALUES (0, 'bravo')")
       IndexCheck=@('NAME:NAME','ID:NAME')
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; IndexOrder='alpha,bravo,charlie,delta|bravo,delta,alpha,charlie' }
       Why='An ODBC INSERT keeps every tag of the bound CNX current, with no active order: the new row sorts into both tags, and the file says so after the connection closes.' }
    @{ Id='index.update-key'; Group='index'; Kind='dml'; Tables='t_ix'
       Steps=@("UPDATE t_ix SET NAME = 'zulu' WHERE ID = 2")
       IndexCheck=@('NAME:NAME','ID:NAME')
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; IndexOrder='charlie,delta,zulu|delta,zulu,charlie' }
       Why='An UPDATE that moves a key moves the row in that tag and leaves the other tag as it was.' }
    @{ Id='index.update-other-tag'; Group='index'; Kind='dml'; Tables='t_ix'
       Steps=@("UPDATE t_ix SET ID = 9 WHERE NAME = 'delta'")
       IndexCheck=@('NAME:NAME','ID:NAME')
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; IndexOrder='alpha,charlie,delta|alpha,charlie,delta' }
       Why='Moving the ID key reorders the ID tag; the NAME tag is unchanged.' }
    @{ Id='index.delete'; Group='index'; Kind='dml'; Tables='t_ix'
       Steps=@("DELETE FROM t_ix WHERE NAME = 'alpha'")
       IndexCheck=@('NAME:NAME','ID:NAME')
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; IndexOrder='alpha,charlie,delta|delta,alpha,charlie' }
       Why='Ruling D1 (2026-12-17 PT): a deleted row keeps its keys in every tag, as a direct DELETE in the CLI does; SET DELETED filters it when a reader walks the order. IndexOrder reads the CNX file itself (odbc_inspect_fixture --cnx-order), which has no SET DELETED, so the deleted row alpha stays listed. Before D1 it left every tag.' }
    @{ Id='index.manual-commit'; Group='index'; Kind='dml'; Tables='t_ix'
       Steps=@('ATTR:102=0', "INSERT INTO t_ix (ID, NAME) VALUES (5, 'echo')", "UPDATE t_ix SET ID = 0 WHERE NAME = 'charlie'", 'ENDTRAN:COMMIT')
       Judged=2
       IndexCheck=@('NAME:NAME','ID:NAME')
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; IndexOrder='alpha,charlie,delta,echo|charlie,delta,alpha,echo' }
       Why='A manual transaction maintains the index once, at SQLEndTran commit, for every statement in it.' }
    @{ Id='index.manual-rollback'; Group='index'; Kind='dml'; Tables='t_ix'
       Steps=@('ATTR:102=0', "INSERT INTO t_ix (ID, NAME) VALUES (5, 'echo')", 'ENDTRAN:ROLLBACK')
       Judged=2
       IndexCheck=@('NAME:NAME','ID:NAME')
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; TableBytes='unchanged'; IndexOrder='alpha,charlie,delta|delta,alpha,charlie' }
       Why='A rolled-back transaction changes neither the table nor its index.' }
    @{ Id='index.unopenable-refused'; Group='index'; Kind='dml'; Tables='t_ixbad'
       Steps=@("INSERT INTO t_ixbad (ID, NAME) VALUES (2, 'alpha')")
       Want=@{ Rc='SQL_ERROR'; State='HY000'; TableBytes='unchanged' }
       Why='A bound CNX that cannot be opened cannot be maintained; writing past it would leave another process SEEK wrong with no message (F7), so the write is refused and nothing changes.' }

    # ---- write mode (WM-8c): a table indexed in LMDB (s7.4) ---------------
    # t_ixlmdb has a t_ixlmdb.cdx beside it (the tag directory of an LMDB index).
    @{ Id='index.lmdb-refused'; Group='index'; Kind='dml'; Tables='t_ixlmdb'; Flavor='nolmdb'
       Steps=@("INSERT INTO t_ixlmdb (ID, NAME) VALUES (2, 'alpha')")
       Want=@{ Rc='SQL_ERROR'; State='0A000'; TableBytes='unchanged' }
       Why='Measured (s7.4, probe index.lmdb-cli-after-odbc-write): the LMDB CLI serves its old order and SEEK after an LMDB-free writer changes rows, with no message. So the nolmdb driver refuses DML on a table with a bound .cdx 0A000, and nothing is written. The lmdb flavor (WM-14) writes it.' }
    @{ Id='index.lmdb-readable'; Group='index'; Kind='dml'; Tables='t_ixlmdb'
       Steps=@('SELECT NAME FROM t_ixlmdb')
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; TableBytes='unchanged' }
       Why='The LMDB guard is on writes only: a read-write connection still reads the table.' }

    # ---- WM-14: the lmdb flavor keeps LMDB indexes current --------------
    # Each probe builds its table with the LMDB-mode CLI (CliSetup, a preset in
    # OdbcProbeRunner.ps1 -- T14 is rows, a CDX
    # with tags SID and LNAME, BUILDLMDB), writes through the driver, then
    # opens the table in the CLI again, another process (CliCheck), and asks
    # the LMDB index. Rows before: MILLER 40, ANDERSON 10, ZEBRA 30.
    @{ Id='lmdb.broken-index-refused'; Group='lmdb'; Kind='dml'; Tables='t_ixlmdb'; Flavor='lmdb'
       Steps=@("INSERT INTO t_ixlmdb (ID, NAME) VALUES (2, 'alpha')")
       Want=@{ Rc='SQL_ERROR'; State='HY000'; TableBytes='unchanged' }
       Why='A bound .cdx whose LMDB index cannot be opened (here a stand-in container with no env) cannot be maintained, so the write is refused before any byte is written, as an unopenable CNX is.' }
    @{ Id='lmdb.insert-maintained'; Group='lmdb'; Kind='dml'; Flavor='lmdb'
       CliSetup='T14'
       Steps=@("INSERT INTO T14 (SID, LNAME) VALUES (5, 'AAAAA')")
       CliCheck=@('USE T14', 'SET INDEX TO T14', 'SET ORDER TO TAG LNAME', 'GO TOP', '? "L_TOP:" + (ALLTRIM(LNAME) = "AAAAA")', 'SEEK? L_SEEK "AAAAA"', 'SET ORDER TO TAG SID', 'SEEK? S_SEEK 5', '? "S_ROW:" + (ALLTRIM(LNAME) = "AAAAA")', 'GO TOP', '? "S_TOP:" + (ALLTRIM(LNAME) = "AAAAA")', 'GO BOTTOM', '? "S_BOTTOM:" + (ALLTRIM(LNAME) = "MILLER")')
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; TableBytes='changed'; CliTrue=@('L_TOP','L_SEEK','S_SEEK','S_ROW','S_TOP','S_BOTTOM') }
       Why='WM-14: an ODBC INSERT adds its key to every LMDB tag inside the commit. The CLI, in another process, finds the new row first in the LNAME order and by SEEK in both, with no rebuild, and the numeric SID tag walks in numeric order: 5 first, 40 last (0.3.0 ordered it as text, 10 30 40 5; fixed in 0.3.1, xindex/lmdb_key.hpp).' }
    @{ Id='lmdb.update-maintained'; Group='lmdb'; Kind='dml'; Flavor='lmdb'
       CliSetup='T14'
       Steps=@("UPDATE T14 SET LNAME = 'BBBBB', SID = 1 WHERE SID = 30")
       CliCheck=@('USE T14', 'SET INDEX TO T14', 'SET ORDER TO TAG LNAME', 'SEEK? U_NEW "BBBBB"', 'SEEK? U_OLD "ZEBRA"', 'SET ORDER TO TAG SID', 'SEEK? U_SID_NEW 1', 'SEEK? U_SID_OLD 30')
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; TableBytes='changed'; CliTrue=@('U_NEW','U_SID_NEW'); CliFalse=@('U_OLD','U_SID_OLD') }
       Why='WM-14: an UPDATE moves the row in every LMDB tag: the new keys are found and the old ones are not, in another process.' }
    @{ Id='lmdb.delete-maintained'; Group='lmdb'; Kind='dml'; Flavor='lmdb'
       CliSetup='T14'
       Steps=@('DELETE FROM T14 WHERE SID = 10')
       CliCheck=@('USE T14', 'SET INDEX TO T14', 'SET ORDER TO TAG LNAME', 'SEEK? D_NAME "ANDERSON"', 'GO TOP', '? "D_TOP_MILLER:" + (ALLTRIM(LNAME) = "MILLER")', 'SET ORDER TO TAG SID', 'SEEK? D_SID 10', 'SEEK? D_SID_KEPT 30')
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; TableBytes='changed'; CliTrue=@('D_TOP_MILLER','D_SID_KEPT'); CliFalse=@('D_NAME','D_SID') }
       Why='WM-14: a deleted row leaves every LMDB tag (a CDX does not list deleted rows), as a CLI DELETE does.' }
    @{ Id='lmdb.transaction-commit'; Group='lmdb'; Kind='dml'; Flavor='lmdb'
       CliSetup='T14'
       Steps=@('ATTR:102=0', "INSERT INTO T14 (SID, LNAME) VALUES (5, 'AAAAA')", "UPDATE T14 SET LNAME = 'CCCCC' WHERE SID = 40", 'ENDTRAN:COMMIT')
       Judged=2
       CliCheck=@('USE T14', 'SET INDEX TO T14', 'SET ORDER TO TAG LNAME', 'SEEK? T_INSERTED "AAAAA"', 'SEEK? T_UPDATED "CCCCC"', 'SEEK? T_OLD "MILLER"')
       Want=@{ Rc='SQL_SUCCESS'; TableBytes='changed'; CliTrue=@('T_INSERTED','T_UPDATED'); CliFalse=@('T_OLD') }
       Why='WM-14: two statements in one transaction reach the LMDB index at COMMIT, together.' }
    @{ Id='lmdb.transaction-rollback'; Group='lmdb'; Kind='dml'; Flavor='lmdb'
       CliSetup='T14'
       Steps=@('ATTR:102=0', "INSERT INTO T14 (SID, LNAME) VALUES (5, 'AAAAA')", 'ENDTRAN:ROLLBACK')
       Judged=2
       CliCheck=@('USE T14', 'SET INDEX TO T14', 'SET ORDER TO TAG LNAME', 'SEEK? R_NEW "AAAAA"', 'GO TOP', '? "R_TOP_ANDERSON:" + (ALLTRIM(LNAME) = "ANDERSON")')
       Want=@{ Rc='SQL_SUCCESS'; CliTrue=@('R_TOP_ANDERSON'); CliFalse=@('R_NEW') }
       Why='WM-14: a rolled-back transaction never reaches the table or its LMDB index.' }
    @{ Id='lmdb.crash-after-decision-marks'; Group='lmdb'; Kind='crash'; Flavor='lmdb'
       CliSetup='T14'
       CrashAt='decision'; CrashSql="UPDATE T14 SET LNAME = 'QQQQQ' WHERE SID = 30"
       Steps=@('SELECT LNAME FROM T14', "UPDATE T14 SET LNAME = 'RRRRR' WHERE SID = 40")
       CliCheck=@('USE T14', 'SET INDEX TO T14', 'SET ORDER TO TAG LNAME', 'BUILDLMDB AUTO', 'SET INDEX TO T14', 'SET ORDER TO TAG LNAME', 'SEEK? C_RECOVERED "QQQQQ"', 'SEEK? C_OLD "ZEBRA"', 'SEEK? C_REFUSED "RRRRR"')
       Want=@{ ChildExit=86; Rc='SQL_ERROR'; State='HY000'; CliLike='*needs a rebuild*'; CliTrue=@('C_RECOVERED'); CliFalse=@('C_OLD','C_REFUSED') }
       Why='WM-14, s7.3 rule 3: decided, nothing applied. The read-write connection replays the row with no index maintenance, so it marks the LMDB index needs-rebuild in its sidecar. The next write is refused HY000 (run BUILDLMDB), the CLI refuses the order with the same reason (SET ORDER; USE no longer auto-attaches it), and after BUILDLMDB the recovered row is found and the old key is not.' }
    @{ Id='lmdb.crash-mid-apply-marks'; Group='lmdb'; Kind='crash'; Flavor='lmdb'
       CliSetup='T14'
       CrashAt='apply-1'; CrashSql="UPDATE T14 SET LNAME = 'QQQQQ' WHERE SID >= 30"
       Steps=@('SELECT LNAME FROM T14')
       CliCheck=@('USE T14', 'SET INDEX TO T14', 'SET ORDER TO TAG LNAME', 'BUILDLMDB AUTO', 'SET INDEX TO T14', 'SET ORDER TO TAG LNAME', 'SEEK? C_OLD_A "ZEBRA"', 'SEEK? C_OLD_B "MILLER"')
       Want=@{ ChildExit=86; Rc='SQL_SUCCESS'; Rows=3; CliLike='*needs a rebuild*'; CliFalse=@('C_OLD_A','C_OLD_B') }
       Why='WM-14: a crash after the first record of the apply. Recovery finishes both rows and marks the LMDB index; after BUILDLMDB neither old key is found.' }
    @{ Id='lmdb.share-refused'; Group='lmdb'; Kind='dml'; Flavor='lmdb'; Unc=$true
       CliSetup='T14-ONE'
       Steps=@("INSERT INTO T14 (SID, LNAME) VALUES (5, 'AAAAA')")
       Want=@{ Rc='SQL_ERROR'; State='0A000'; TableBytes='unchanged' }
       Why='WM-14: LMDB is not to be used on a network file system (its documentation), so through a share the lmdb flavor refuses writes to an LMDB-indexed table 0A000, as nolmdb does everywhere. Local folders get the LMDB path.' }

    # ---- error mapping ---------------------------------------------------
    @{ Id='error.missing-table'; Group='errors'; Kind='exec'
       Sql='SELECT X FROM no_such_table'
       Want=@{ Rc='SQL_ERROR'; State='42S02' }
       Why='Unknown table is 42S02.' }
    @{ Id='error.missing-column'; Group='errors'; Kind='exec'; Tables='customers'
       Sql='SELECT no_such_col FROM customers'
       Want=@{ Rc='SQL_ERROR'; State='42S22' }
       Why='Unknown column is 42S22.' }
    @{ Id='error.syntax'; Group='errors'; Kind='exec'
       Sql='SELEKT * FROM customers'
       Want=@{ Rc='SQL_ERROR' }
       Why='Malformed SQL is refused, not guessed at.' }

    # ---- catalog ----------------------------------------------------------
    @{ Id='catalog.tables'; Group='catalog'; Kind='tables'
       Want=@{ Rc='OK'; Contains='customers'; NoFetchError=$true }
       Why='SQLTables lists the tables under the data root.' }
    @{ Id='catalog.tables-pattern'; Group='catalog'; Kind='tables'; Pattern='T\_DATE%'; Tables='t_date','t_date_blank'
       Want=@{ Rc='OK'; Rows=2; Contains='t_date_blank'; NoFetchError=$true }
       Why='The table-name argument is a case-insensitive search pattern with a backslash escape: T\_DATE% finds t_date and t_date_blank only.' }
    @{ Id='catalog.columns'; Group='catalog'; Kind='columns'; Table='customers'; Tables='customers'
       Want=@{ Rc='OK'; Rows=4; Contains='NAME'; NoFetchError=$true }
       Why='SQLColumns describes a table: one row per field, standard 18-column shape.' }
    @{ Id='catalog.columns-decimal'; Group='catalog'; Kind='columns'; Table='t_decimal'; Tables='t_decimal'
       Want=@{ Rc='OK'; Contains='DECIMAL'; Like='20'; NoFetchError=$true }
       Why='SQLColumns reports N(20,4) as DECIMAL with column size 20.' }
    @{ Id='catalog.columns-memo'; Group='catalog'; Kind='columns'; Table='t_memo'; Tables='t_memo'
       Want=@{ Rc='OK'; Contains='NOTES'; Like='-1'; NoFetchError=$true }
       Why='D7: a memo column describes as SQL_LONGVARCHAR (-1), consistent with SELECT.' }
    @{ Id='catalog.columns-blob'; Group='catalog'; Kind='columns'; Table='t_blob_small'; Tables='t_blob_small'
       Want=@{ Rc='OK'; Contains='BLOB'; Like='-4'; NoFetchError=$true }
       Why='D7: a binary memo describes as SQL_LONGVARBINARY (-4), type name BLOB, consistent with SELECT.' }
    @{ Id='catalog.columns-general'; Group='catalog'; Kind='columns'; Table='t_general'; Tables='t_general'
       Want=@{ Rc='OK'; Contains='GENERAL'; Like='-4'; NoFetchError=$true }
       Why='D7: a General column describes as SQL_LONGVARBINARY (-4), type name GENERAL, even though SELECT refuses it.' }
    @{ Id='catalog.columns-datetime'; Group='catalog'; Kind='columns'; Table='t_moment'; Tables='t_moment'
       Want=@{ Rc='OK'; Contains='TIMESTAMP'; Like='93'; NoFetchError=$true }
       Why='DQ-0250: a T field describes as SQL_TYPE_TIMESTAMP (93), consistent with SELECT.' }
    # 0.3.3 (SQL Server linked server, Msg 7356): SQLColumns NULLABLE, SQLDescribeCol
    # nullable and SQLColAttribute SQL_DESC_NULLABLE agree for every column, and
    # IS_NULLABLE follows NULLABLE (the probe notes any column that disagrees).
    # Each row: NAME, columns, describe, attr, IS_NULLABLE. Every table field is
    # SQL_NULLABLE (1): see column_nullability in driver.cpp for why C is too.
    @{ Id='catalog.nullability-text-number'; Group='catalog'; Kind='nullability'; Table='customers'; Tables='customers'
       Want=@{ Rc='OK'; Rows=4; First=@('CUST_ID','1','1','1','YES'); Contains='NAME' }
       Why='N and C agree in all three calls. Before 0.3.3 they were SQL_NULLABLE_UNKNOWN, which MSDASQL maps to not-nullable from SQLColumns and nullable from SQLDescribeCol, so SQL Server refused four-part names (7356).' }
    @{ Id='catalog.nullability-declared-null'; Group='catalog'; Kind='nullability'; Table='nulls'; Tables='nulls'
       Want=@{ Rc='OK'; Rows=2; First=@('ID','1','1','1','YES') }
       Why='A field declared NULL and an ordinary N field agree in all three calls.' }
    @{ Id='catalog.nullability-date'; Group='catalog'; Kind='nullability'; Table='t_date'; Tables='t_date'
       Want=@{ Rc='OK'; Rows=2; Contains='DAY' }
       Why='D: a blank can read as NULL under the D1 opt-in (attribute 12001); the three calls agree.' }
    @{ Id='catalog.nullability-logical'; Group='catalog'; Kind='nullability'; Table='t_logical'; Tables='t_logical'
       Want=@{ Rc='OK'; Rows=2; Contains='FLAG' }
       Why='L: same as D under D1.' }
    @{ Id='catalog.nullability-integer'; Group='catalog'; Kind='nullability'; Table='t_integer'; Tables='t_integer'
       Want=@{ Rc='OK'; Rows=2; Contains='QTY' }
       Why='I: the three calls agree.' }
    @{ Id='catalog.nullability-memo'; Group='catalog'; Kind='nullability'; Table='t_memo'; Tables='t_memo'
       Want=@{ Rc='OK'; Rows=2; Contains='NOTES' }
       Why='M: the three calls agree.' }
    @{ Id='catalog.nullability-primary'; Group='catalog'; Kind='nullability'; Table='t_primary'; Tables='t_primary'
       Want=@{ Rc='OK'; Rows=2; Contains='ID' }
       Why='A table with a durable PRIMARY field: the three calls agree for it too.' }
    @{ Id='catalog.primary-keys'; Group='catalog'; Kind='primarykeys'; Table='t_primary'; Tables='t_primary'
       Want=@{ Rc='OK'; Rows=1; First=@('NULL','NULL','t_primary','ID','1','NULL'); NoFetchError=$true }
       Why='SQLPrimaryKeys reports the durable x64 PRIMARY designation (the second field, not the first).' }
    @{ Id='catalog.primary-keys-none'; Group='catalog'; Kind='primarykeys'; Table='customers'; Tables='customers'
       Want=@{ Rc='OK'; Rows=0 }
       Why='A table with no PRIMARY designation has no primary-key rows.' }

    # ---- ordinary client library -----------------------------------------
    @{ Id='dotnet.memo'; Group='client'; Kind='dotnet'; Tables='t_memo'
       Sql='SELECT NOTES FROM t_memo'
       Want=@{ Rc='OK'; Rows=1; Columns=@('NOTES String'); First=@('memo text') }
       Why='An ordinary .NET reader sees memo text as a string, never a native reference.' }
    @{ Id='dotnet.numeric-blank'; Group='client'; Kind='dotnet'; Tables='t_numeric_blank'
       Sql='SELECT QTY, RATE, RATIO FROM t_numeric_blank ORDER BY ID'
       Want=@{ Rc='OK'; Rows=2; First=@('NULL','NULL','NULL') }
       Why='An ordinary .NET reader sees a blank number as DBNull; before the 2026-12-05 ruling it threw "input string was not in a correct format" (Cascade in Access).' }
    @{ Id='dotnet.blob'; Group='client'; Kind='dotnet'; Tables='t_blob_small'
       Sql='SELECT NOTES FROM t_blob_small'
       Want=@{ Rc='OK'; Rows=1; Columns=@('NOTES Byte[]'); First=@('0 1 171 255') }
       Why='D7: an ordinary .NET reader sees a binary memo as a byte array.' }
    @{ Id='dotnet.join-labels'; Group='client'; Kind='dotnet'; Tables='customers'
       Sql='SELECT a.NAME, b.NAME FROM customers a JOIN customers b ON a.CUST_ID=b.CUST_ID ORDER BY a.NAME'
       Want=@{ Rc='OK'; Rows=4; Columns=@('NAME String','NAME String'); First=@('Alpha Robotics','Alpha Robotics') }
       Why='ODBC labels omit source qualifiers; duplicate names remain duplicates while qualified resolution still works.' }
    @{ Id='dotnet.explicit-labels'; Group='client'; Kind='dotnet'; Tables='customers'
       Sql='SELECT a.NAME AS CUSTOMER, b.NAME AS PEER FROM customers a JOIN customers b ON a.CUST_ID=b.CUST_ID'
       Want=@{ Rc='OK'; Rows=4; Columns=@('CUSTOMER String','PEER String') }
       Why='Explicit AS labels survive in ordinary .NET clients.' }
    @{ Id='dotnet.read-values'; Group='client'; Kind='dotnet'; Tables='customers'
       Sql='SELECT NAME, STATE FROM customers ORDER BY NAME'
       Want=@{ Rc='OK'; Rows=4; First=@('Alpha Robotics','WA') }
       Why='.NET System.Data.Odbc reads names and values.' }
    @{ Id='dotnet.parameter'; Group='client'; Kind='dotnet'; Params='int:3'; Tables='customers'
       Sql='SELECT NAME FROM customers WHERE CUST_ID = ?'
       Want=@{ Rc='OK'; Rows=1; First=@('Columbia Process') }
       Why='.NET OdbcCommand binds a parameter.' }
    @{ Id='dotnet.computed-number'; Group='client'; Kind='dotnet'; Tables='customers'
       Sql='SELECT CUST_ID, CREDIT - 0.5 AS HALF_OFF FROM customers ORDER BY CUST_ID'
       Want=@{ Rc='OK'; Rows=4 }
       Why='A computed number (SQLsel types it N with no length) reads in .NET: the driver widens the column to fit its values (ODBC-015, the Cascade ERP views).' }
    @{ Id='dotnet.projected-aggregate'; Group='client'; Kind='dotnet'; Tables='orders'
       Sql='SELECT CUST_ID, SUM(TOTAL) AS SPENT, COUNT(*) AS N FROM orders GROUP BY CUST_ID ORDER BY CUST_ID'
       Want=@{ Rc='OK' }
       Why='SUM over a decimal column and COUNT(*) read in .NET as numbers.' }
    # ---- write mode (WM-9): crash points (s10, s14 "Crash") -----------------
    # Kind 'crash': before the probe connects, the fixture tool writes CrashSql
    # through the driver's session layer, read-write, with
    # X64BASE_ODBC_TEST_CRASH_AT=CrashAt, and dies there (exit 86, std::_Exit:
    # no destructors, no lock release). The crash points exist only in the
    # harness build (X64BASE_ODBC_TEST_HOOKS). Then Steps run through the driver.
    # CrashSql renames rows 2 and 3 (alpha, charlie) to zulu, which moves both in the NAME tag: two records, so
    # apply-1 leaves one applied and one not.
    @{ Id='crash.before-decision'; Group='crash'; Kind='crash'; Tables='t_ix'
       CrashAt='prepare'; CrashSql="UPDATE t_ix SET NAME = 'zulu' WHERE ID >= 2"
       Steps=@('SELECT NAME FROM t_ix')
       CheckSql="SELECT ID FROM t_ix WHERE NAME = 'zulu'"
       IndexCheck=@('NAME:NAME')
       Want=@{ ChildExit=86; Rc='SQL_SUCCESS'; Rows=3; CheckRows=0; IndexOrder='alpha,charlie,delta' }
       Why='Every member prepared, no decision row: presumed abort. The next connection sees the table as it was, and the index with it.' }
    @{ Id='crash.after-decision-readonly'; Group='crash'; Kind='crash'; Tables='t_ix'; Access='none'
       CrashAt='decision'; CrashSql="UPDATE t_ix SET NAME = 'zulu' WHERE ID >= 2"
       Steps=@('SELECT NAME FROM t_ix')
       Want=@{ ChildExit=86; Rc='SQL_ERROR'; State='HY000' }
       Why='Decided, nothing applied. A read-only connection does not replay and does not return the pre-commit rows as current: HY000.' }
    @{ Id='crash.after-decision-recovers'; Group='crash'; Kind='crash'; Tables='t_ix'
       CrashAt='decision'; CrashSql="UPDATE t_ix SET NAME = 'zulu' WHERE ID >= 2"
       Steps=@('SELECT NAME FROM t_ix')
       CheckSql="SELECT ID FROM t_ix WHERE NAME = 'zulu'"
       IndexCheck=@('NAME:NAME','ID:NAME')
       Want=@{ ChildExit=86; Rc='SQL_SUCCESS'; Rows=3; CheckRows=2; IndexOrder='DIRTY|DIRTY' }
       Why='Decided, nothing applied. A read-write connection replays both rows before its first read, and marks the CNX for rebuild, since recovery writes rows without index maintenance. A read leaves the mark for the next writer.' }
    @{ Id='crash.mid-apply'; Group='crash'; Kind='crash'; Tables='t_ix'
       CrashAt='apply-1'; CrashSql="UPDATE t_ix SET NAME = 'zulu' WHERE ID >= 2"
       Steps=@("UPDATE t_ix SET NAME = 'echo' WHERE ID = 1")
       CheckSql="SELECT ID FROM t_ix WHERE NAME = 'zulu'"
       IndexCheck=@('NAME:NAME','ID:NAME')
       Want=@{ ChildExit=86; Rc='SQL_SUCCESS'; Rows=1; CheckRows=2; IndexOrder='echo,zulu,zulu|echo,zulu,zulu' }
       Why='One record applied, one not. Recovery replays the whole transaction (the applied row again, idempotently), never half of it. The next write rebuilds the CNX it marked, then maintains it: an index rebuilt over the stale order would read zulu,zulu,echo.' }
    @{ Id='crash.stale-lock-reclaimed'; Group='crash'; Kind='crash'; Tables='t_ix'
       CrashAt='apply-1'; CrashSql="UPDATE t_ix SET NAME = 'zulu' WHERE ID >= 2"
       Steps=@("UPDATE t_ix SET NAME = 'echo' WHERE ID = 1")
       CheckSql="SELECT ID FROM t_ix WHERE NAME = 'echo'"
       Want=@{ ChildExit=86; Rc='SQL_SUCCESS'; Rows=1; CheckRows=1 }
       Why='A writer that died holding its locks does not block the next one: the lock sidecars name a dead process and are reclaimed.' }
    @{ Id='index.rebuild-fails-after-decision'; Group='index'; Kind='crash'; Tables='t_ix'
       CrashAt='fail-index-save'; CrashSql="UPDATE t_ix SET NAME = 'zulu' WHERE ID >= 2"
       Steps=@("UPDATE t_ix SET NAME = 'echo' WHERE ID = 1")
       CheckSql="SELECT ID FROM t_ix WHERE NAME = 'zulu'"
       IndexCheck=@('NAME:NAME','ID:NAME')
       Want=@{ ChildExit=2; Rc='SQL_SUCCESS'; Rows=1; CheckRows=2; IndexOrder='echo,zulu,zulu|echo,zulu,zulu' }
       Why='Not a crash: the index save after the decision fails (s7.3 rule 3). The writer gets a warning (child exit 2 = 01000), the CNX is marked for rebuild, and the next writer rebuilds it before maintaining it.' }

    @{ Id='dotnet.typed-values'; Group='client'; Kind='dotnet'; Tables='t_decimal'
       Sql='SELECT ID, AMOUNT FROM t_decimal'
       Want=@{ Rc='OK'; Rows=1; First=@('1','12345678901234.5678') }
       Why='.NET maps BIGINT and DECIMAL from SQLColAttribute and reads them typed.' }
    @{ Id='dotnet.schema-tables'; Group='client'; Kind='dotnet-schema'; Collection='Tables'; Tables='customers'
       Want=@{ Rc='OK'; Contains='customers' }
       Why='.NET OdbcConnection.GetSchema("Tables") lists the tables.' }
    @{ Id='dotnet.schema-columns'; Group='client'; Kind='dotnet-schema'; Collection='Columns'; Tables='customers'
       Want=@{ Rc='OK'; Contains='CREDIT' }
       Why='.NET OdbcConnection.GetSchema("Columns") lists the columns.' }
    # ---- WM-11 (AIF-177): the client matrix (.NET, Access, LibreOffice) ----
    @{ Id='wm11.n-integer'; Group='client'; Kind='columns'; Table='t_primary'; Tables='t_primary'
       Want=@{ Rc='OK'; Contains='INTEGER'; NoFetchError=$true }
       Why='Owner ruling 2026-12-05: an integral N is typed by its width; N(6,0) is INTEGER (Access links BIGINT as Text(255)).' }
    @{ Id='wm11.n-smallint'; Group='client'; Kind='columns'; Table='t_text'; Tables='t_text'
       Want=@{ Rc='OK'; Contains='SMALLINT'; NoFetchError=$true }
       Why='Owner ruling 2026-12-05: N(4,0) is SMALLINT.' }
    @{ Id='wm11.dotnet-int32'; Group='client'; Kind='dotnet'; Tables='t_primary'
       Sql='SELECT ID FROM t_primary ORDER BY ID'
       Want=@{ Rc='OK'; Rows=2; Columns=@('ID Int32'); First=@('1') }
       Why='.NET reads N(6,0) as Int32 under the width rule.' }
    @{ Id='wm11.special-columns'; Group='client'; Kind='specialcolumns'; SpecialKind=1; Table='t_primary'; Tables='t_primary'
       Want=@{ Rc='OK'; Rows=1; First=@('2','ID','4','INTEGER','10','4','0','1'); NoFetchError=$true }
       Why='SQLSpecialColumns (SQL_BEST_ROWID) names the declared PRIMARY key; Access asks before it lets a linked table be edited.' }
    @{ Id='wm11.special-columns-rowver'; Group='client'; Kind='specialcolumns'; SpecialKind=2; Table='t_primary'; Tables='t_primary'
       Want=@{ Rc='OK'; Rows=0 }
       Why='SQL_ROWVER: no column changes on its own when a row is written.' }
    @{ Id='wm11.special-columns-none'; Group='client'; Kind='specialcolumns'; SpecialKind=1; Table='customers'; Tables='customers'
       Want=@{ Rc='OK'; Rows=0 }
       Why='A table with no PRIMARY designation has no best row identifier.' }
    @{ Id='wm11.statistics'; Group='client'; Kind='statistics'; Table='t_primary'; Tables='t_primary'
       Want=@{ Rc='OK'; Rows=1; First=@('NULL','NULL','t_primary','0','NULL','PRIMARY','3','1','ID','A','NULL','NULL','NULL'); NoFetchError=$true }
       Why='SQLStatistics reports the PRIMARY key as a unique index named PRIMARY; Access links it as the table key.' }
    @{ Id='wm11.insert-mints-key'; Group='client'; Kind='dml'; Tables='t_primary'
       Steps=@("INSERT INTO t_primary (CODE) VALUES ('C')")
       CheckSql="SELECT CODE, ID FROM t_primary WHERE CODE = 'C'"
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; First=@('C','3') }
       Why='A SQL INSERT without the PRIMARY column gets it minted at row creation, as APPEND does (Access and .NET insert without the key).' }
    @{ Id='wm11.timestamp-into-date'; Group='client'; Kind='dml'; Tables='t_date'; Params='timestamp:2024-01-15 00:00:00'
       Steps=@("INSERT INTO t_date (ID, DAY) VALUES (5, ?)")
       CheckSql='SELECT ID, DAY FROM t_date WHERE ID = 5'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; First=@('5','2024-01-15') }
       Why='A midnight timestamp parameter (.NET DateTime) writes a D field.' }
    @{ Id='wm11.timestamp-time-into-date'; Group='client'; Kind='dml'; Tables='t_date'; Params='timestamp:2024-01-15 10:30:00'
       Steps=@("INSERT INTO t_date (ID, DAY) VALUES (5, ?)")
       Want=@{ Rc='SQL_ERROR'; State='22007'; TableBytes='unchanged' }
       Why='A timestamp with a time of day is not a date; refused rather than truncated: 22007 from the SQL datetime rule, as the same text in a literal is (a SQL_TYPE_TIMESTAMP marker does not know its column is a date).' }
    @{ Id='wm11.timestamp-into-t'; Group='client'; Kind='dml'; Tables='t_stamp'; Params='timestamp:2024-01-15 10:30:00'
       Steps=@("INSERT INTO t_stamp (ID, NAME, STAMP) VALUES (9, 'param', ?)")
       CheckSql='SELECT ID, STAMP FROM t_stamp WHERE ID = 9'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; First=@('9','2024-01-15 10:30:00') }
       Why='A timestamp parameter writes a T field (no zone: UTC, s15.2).' }
    @{ Id='wm11.timestamp-fraction'; Group='client'; Kind='dml'; Tables='t_stamp'; Params='timestamp:2024-01-15 10:30:00.5'
       Steps=@("INSERT INTO t_stamp (ID, NAME, STAMP) VALUES (9, 'param', ?)")
       CheckSql='SELECT ID, STAMP FROM t_stamp WHERE ID = 9'
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; First=@('9','2024-01-15 10:30:00.500') }
       Why='DQ-0250: a timestamp parameter keeps its milliseconds (refused 22008 until step 5).' }
    @{ Id='wm11.timestamp-fraction-rounds'; Group='client'; Kind='dml'; Tables='t_stamp'; Params='timestamp:2024-12-31 23:59:59.9996'
       Steps=@("INSERT INTO t_stamp (ID, NAME, STAMP) VALUES (9, 'param', ?)")
       CheckSql='SELECT ID, STAMP FROM t_stamp WHERE ID = 9'
       Want=@{ Rc='SQL_SUCCESS_WITH_INFO'; State='01S07'; CheckRows=1; First=@('9','2025-01-01 00:00:00') }
       Why='MS-c: a parameter finer than a millisecond (.NET sends 100 ns) rounds to the nearest one, here into the next year, and warns 01S07.' }
    @{ Id='wm11.timestamp-where'; Group='client'; Kind='dotnet'; Tables='t_moment'; Params='datetime:2024-01-15 12:00:00.250'
       Sql='SELECT ID FROM t_moment WHERE MOMENT = ?'
       Want=@{ Rc='OK'; Rows=1; First=@('1') }
       Why='A .NET DateTime with milliseconds finds its row.' }
    @{ Id='dotnet.datetime'; Group='client'; Kind='dotnet'; Tables='t_moment'
       Sql='SELECT MOMENT FROM t_moment ORDER BY ID'
       Want=@{ Rc='OK'; Rows=3; Columns=@('MOMENT DateTime') }
       Why='.NET reads a T column as System.DateTime.' }
    # --- WM-12: network shares and the host-aware stale-lock rule (AIF-178 F-4) ---
    # Each planted lock has a pid that is alive on no host this run can see.
    @{ Id='wm12.remote-lock-respected'; Group='write'; Kind='dml'; Tables='customers'; PlantLock=@{ Host='remote' }
       Steps=@("UPDATE customers SET NAME = 'Taken' WHERE CUST_ID = 1")
       Want=@{ Rc='SQL_ERROR'; State='40001'; TableBytes='unchanged'; PlantedLock='kept' }
       Why='A table lock written by another host (its host id is not ours) is presumed alive whatever its pid: refused 40001 and the lock is left in place. Before WM-12 a dead-looking pid from any host was reclaimed.' }
    @{ Id='wm12.remote-lock-respected-unc'; Group='write'; Kind='dml'; Tables='customers'; PlantLock=@{ Host='remote' }; Unc=$true
       Steps=@("UPDATE customers SET NAME = 'Taken' WHERE CUST_ID = 1")
       Want=@{ Rc='SQL_ERROR'; State='40001'; TableBytes='unchanged'; PlantedLock='kept' }
       Why='The same through the admin share: another host''s lock on a share is respected.' }
    @{ Id='wm12.legacy-remote-lock-respected'; Group='write'; Kind='dml'; Tables='customers'; PlantLock=@{ Host='legacy-remote' }
       Steps=@("UPDATE customers SET NAME = 'Taken' WHERE CUST_ID = 1")
       Want=@{ Rc='SQL_ERROR'; State='40001'; TableBytes='unchanged'; PlantedLock='kept' }
       Why='A lock from a build before WM-12 (no host id): its owner token names another host, so it is respected.' }
    @{ Id='wm12.local-dead-lock-reclaimed'; Group='write'; Kind='dml'; Tables='customers'; PlantLock=@{ Host='here' }
       Steps=@("UPDATE customers SET NAME = 'Reclaimed' WHERE CUST_ID = 1")
       CheckSql="SELECT CUST_ID FROM customers WHERE NAME = 'Reclaimed'"
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; TableBytes='changed'; PlantedLock='gone' }
       Why='A lock written on this host whose pid is dead is still stale: reclaimed, the write lands, the lock is released after it.' }
    @{ Id='wm12.legacy-local-dead-lock-reclaimed'; Group='write'; Kind='dml'; Tables='customers'; PlantLock=@{ Host='legacy-here' }
       Steps=@("UPDATE customers SET NAME = 'Reclaimed' WHERE CUST_ID = 1")
       CheckSql="SELECT CUST_ID FROM customers WHERE NAME = 'Reclaimed'"
       Want=@{ Rc='SQL_SUCCESS'; Rows=1; CheckRows=1; TableBytes='changed'; PlantedLock='gone' }
       Why='A lock from a build before WM-12 whose owner token names this host, pid dead: reclaimed, as before.' }

    # ---- 0.3.4 candidate: DBeaver's fetch and catalog calls (003e02ed5) -----
    # DBeaver Enterprise's JDBC-ODBC bridge reads every row with
    # SQLFetchScroll(SQL_FETCH_NEXT) and asks SQLForeignKeys, SQLProcedures and
    # SQLProcedureColumns for every table; before 003e02ed5 each failed IM001.
    @{ Id='fetchscroll.functions-advertised'; Group='fetchscroll'; Kind='functions'
       FunctionIds=@(1021,60,67,66); FunctionNames=@('SQLFetchScroll','SQLForeignKeys','SQLProcedures','SQLProcedureColumns')
       Want=@{ Rc='OK'; Rows=4; NoCell='FALSE' }
       Why='SQLGetFunctions reports all four functions DBeaver calls as supported (1021 = SQL_API_SQLFETCHSCROLL), so the Driver Manager forwards them instead of answering IM001.' }
    @{ Id='fetchscroll.next-reads-all-rows'; Group='fetchscroll'; Kind='scroll'; Tables='customers'
       Sql='SELECT CUST_ID, NAME FROM customers ORDER BY CUST_ID'
       Want=@{ Rc='OK'; Rows=4; First='1','Alpha Robotics'; NoFetchError=$true }
       Why='A result read with SQLFetchScroll(SQL_FETCH_NEXT) alone, never SQLFetch, returns every row in order, and SQL_ATTR_ROWS_FETCHED_PTR reads 1 after each fetch.' }
    @{ Id='fetchscroll.next-empty-result'; Group='fetchscroll'; Kind='scroll'; Tables='customers'
       Sql='SELECT CUST_ID FROM customers WHERE CUST_ID = 0'
       Want=@{ Rc='OK'; Rows=0 }
       Why='SQLFetchScroll(NEXT) on an empty result returns SQL_NO_DATA at once.' }
    @{ Id='fetchscroll.first-refused'; Group='fetchscroll'; Kind='scroll'; Tables='customers'; Orientation=2
       Sql='SELECT CUST_ID FROM customers'
       Want=@{ Rc='SQL_ERROR'; State='HY106' }
       Why='Any orientation but NEXT (here SQL_FETCH_FIRST) is refused HY106: the cursor is forward-only.' }
    @{ Id='fetchscroll.prior-refused'; Group='fetchscroll'; Kind='scroll'; Tables='customers'; Orientation=4
       Sql='SELECT CUST_ID FROM customers'
       Want=@{ Rc='SQL_ERROR'; State='HY106' }
       Why='SQL_FETCH_PRIOR is refused HY106 as well.' }
    @{ Id='catalog.foreignkeys-empty'; Group='catalog'; Kind='catalogempty'; Call='foreignkeys'; Table='customers'; Tables='customers'
       Want=@{ Rc='OK'; Rows=0; ColumnNames='PKTABLE_CAT','PKTABLE_SCHEM','PKTABLE_NAME','PKCOLUMN_NAME','FKTABLE_CAT','FKTABLE_SCHEM','FKTABLE_NAME','FKCOLUMN_NAME','KEY_SEQ','UPDATE_RULE','DELETE_RULE','FK_NAME','PK_NAME','DEFERRABILITY' }
       Why='SQLForeignKeys answers with the standard 14-column ODBC 3 result set, empty: x64 tables declare no foreign keys.' }
    @{ Id='catalog.foreignkeys-fk-side-empty'; Group='catalog'; Kind='catalogempty'; Call='foreignkeys-fk'; Table='orders'; Tables='orders'
       Want=@{ Rc='OK'; Rows=0; ColumnNames='PKTABLE_CAT','PKTABLE_SCHEM','PKTABLE_NAME','PKCOLUMN_NAME','FKTABLE_CAT','FKTABLE_SCHEM','FKTABLE_NAME','FKCOLUMN_NAME','KEY_SEQ','UPDATE_RULE','DELETE_RULE','FK_NAME','PK_NAME','DEFERRABILITY' }
       Why='Asked from the foreign-key side (FKTableName only), the same empty 14-column set.' }
    @{ Id='catalog.procedures-empty'; Group='catalog'; Kind='catalogempty'; Call='procedures'
       Want=@{ Rc='OK'; Rows=0; ColumnNames='PROCEDURE_CAT','PROCEDURE_SCHEM','PROCEDURE_NAME','NUM_INPUT_PARAMS','NUM_OUTPUT_PARAMS','NUM_RESULT_SETS','REMARKS','PROCEDURE_TYPE' }
       Why='SQLProcedures answers with the standard 8-column ODBC 3 result set, empty.' }
    @{ Id='catalog.procedurecolumns-empty'; Group='catalog'; Kind='catalogempty'; Call='procedurecolumns'
       Want=@{ Rc='OK'; Rows=0; ColumnNames='PROCEDURE_CAT','PROCEDURE_SCHEM','PROCEDURE_NAME','COLUMN_NAME','COLUMN_TYPE','DATA_TYPE','TYPE_NAME','COLUMN_SIZE','BUFFER_LENGTH','DECIMAL_DIGITS','NUM_PREC_RADIX','NULLABLE','REMARKS','COLUMN_DEF','SQL_DATA_TYPE','SQL_DATETIME_SUB','CHAR_OCTET_LENGTH','ORDINAL_POSITION','IS_NULLABLE' }
       Why='SQLProcedureColumns answers with the standard 19-column ODBC 3 result set, empty.' }

    # ---- Cascade ERP over ODBC (2026-12-07) ----------------------------------
    # Root='cascade' = a copy of dottalkpp/data/SYSTEMS/CASCADE_ERP/dbf (34 table
    # mirrors + 9 view snapshots) made fresh for each run. The counts come from
    # the bundle's SQLite carrier (cascade_oracle.py), not from this file.
    @{ Id='cascade.tables'; Group='cascade'; Kind='tables'; Root='cascade'; Tables='CASCADE_GL_Journal'
       Want=@{ Rc='OK'; Rows=43; NoFetchError=$true }
       Why='SQLTables over the Cascade folder lists its 43 tables and view snapshots (DBeaver and SQL Server see the same set).' }
    @{ Id='cascade.row-counts-match-oracle'; Group='cascade'; Kind='oracle-counts'; Root='cascade'; Tables='CASCADE_GL_Journal'
       Want=@{ Rc='SQL_SUCCESS'; Rows=43 }
       Why='SELECT COUNT(*) on every Cascade table and view snapshot equals the row count in the SQLite carrier (the SQL Server linked server check of 2026-12-07, made repeatable).' }
    @{ Id='cascade.gl-journal-balances'; Group='cascade'; Kind='exec'; Root='cascade'; Tables='CASCADE_GL_Journal'
       Sql='SELECT SUM(DEBIT), SUM(CREDIT) FROM CASCADE_GL_Journal'
       Want=@{ Rc='OK'; Rows=1; First='14794.750000','14794.750000'; NoFetchError=$true }
       Why='The general ledger balances: debits = credits = 14,794.75, the figure SQLite, SQL Server (OPENQUERY) and DBeaver all reported on 2026-12-07. DEBIT and CREDIT are N(20,6), and SUM over a plain decimal field keeps the field scale (SQL standard; owner ruling 2026-12-15 PT), so the text carries six decimals.' }
    @{ Id='cascade.gl-journal-fetchscroll'; Group='cascade'; Kind='scroll'; Root='cascade'; Tables='CASCADE_GL_Journal'
       Sql='SELECT * FROM CASCADE_GL_Journal'
       Want=@{ Rc='OK'; Rows=20; NoFetchError=$true }
       Why='Every GL_Journal row reads through SQLFetchScroll(NEXT), the DBeaver path, on real data with dates, numerics and logicals.' }
    @{ Id='cascade.items-nullability'; Group='cascade'; Kind='nullability'; Root='cascade'; Table='CASCADE_Items'; Tables='CASCADE_Items'
       Want=@{ Rc='OK'; NoFetchError=$true }
       Why='0.3.3: SQLColumns, SQLDescribeCol and SQLColAttribute give one nullability answer for every Cascade Items column (SQL Server Msg 7356 when they disagreed).' }
    @{ Id='cascade.alias-no-as'; Group='cascade'; Kind='exec'; Root='cascade'; Tables='CASCADE_Customers'
       Sql='SELECT C.Customer_ID ID FROM CASCADE_Customers C ORDER BY ID'
       Want=@{ Rc='OK'; Rows=6; NoFetchError=$true }
       Why='0.3.3: the SQL Server-style alias without AS, and a table-alias-qualified column, on Cascade data.' }
  )
}
