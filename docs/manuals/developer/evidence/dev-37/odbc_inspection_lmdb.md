# ODBC inspection report 20261206-142416 -- DEV37-LMDB-20261206

**gate PASS -- PASS 209, KNOWN-GAP 0, GAP-CLOSED 0, FAIL 0, SKIP 0**

| | |
|---|---|
| Run | 2026-12-06 14:26:30 -08:00 on GRIMWOOD, Windows 10.0.26300.0, PowerShell 7.6.10 64-bit |
| Source | `development` @ `94f35f9b0` User manual on release v1.3.0-beta: install page reproven (release zip hash/FirstRun, clean clone of main 336740829), all user proofs retaken on the release package, v1.2.0-beta version note removed, upgrade note added, troubleshooting marks fixes as shipped; ANCHOR-USER-INSTALL next action updated |
| Uncommitted driver sources | 1 file(s), fingerprinted below |
| Driver DLL | `D:\code\ccode\build-odbc-inspect-lmdb\odbc\Release\x64base_odbc_lmdb.dll` sha256 `0d8072efe786b263` |
| Build | rebuilt in 53s |
| Codex ctest | 100% tests passed, 0 tests failed out of 5 |
| Fixtures | 44 files generated fresh in `D:\code\ccode\build-odbc-inspect-lmdb\inspection-work\run-20261206-142416\data`; 0 table(s) skipped |
| Compared with | no previous report (this is the baseline) |
| Harness | tools/odbc_inspect, probes.psd1 sha256 `a67283a868fe369b` |

## Probe matrix

| Verdict | Probe | Want | Observed | Change |
|---|---|---|---|---|
| PASS | `conn.open` | Rc=OK; Like=*DATABASE=* | SQL_SUCCESS; rows=1; first=DRIVER={x64base-odbc-inspection};DATABASE={D:\code\ccode\build-odbc-inspect-lmdb\inspection-work\run-20261206-142416\data}; |  |
| PASS | `conn.missing-root` | Rc=SQL_ERROR; State=08001 | SQL_ERROR [08001] |  |
| PASS | `info.read-only` | Rc=OK; Contains=Y | SQL_SUCCESS; rows=5; first=SQL_DRIVER_NAME \| x64base_odbc_lmdb.dll |  |
| PASS | `attr.read-write-downgraded` | Rc=SQL_SUCCESS_WITH_INFO; State=01S02; ReadBack=1 | SQL_SUCCESS_WITH_INFO [01S02]; rows=1; first=1 |  |
| PASS | `attr.autocommit-off-refused` | Rc=SQL_SUCCESS; ReadBack=0 | SQL_SUCCESS; rows=1; first=0 |  |
| PASS | `info.client-sweep` | Rc=OK; NoState=HYC00 | SQL_SUCCESS; rows=129; first=0 \| SQL_SUCCESS |  |
| PASS | `info.unknown-id-named` | Rc=SQL_ERROR; State=HYC00 | SQL_ERROR [HYC00] |  |
| PASS | `typeinfo.all` | Rc=OK; Rows=11; First=LOGICAL \| -7; NoFetchError=True | SQL_SUCCESS; rows=11; first=LOGICAL \| -7 \| 1 \| NULL \| NULL \| NULL \| 1 \| 0 \| 2 \| NULL \| 0 \| NULL \| LOGICAL \| NULL \| NULL \| -7 \| NULL \| NULL \| NULL |  |
| PASS | `typeinfo.longvarbinary` | Rc=OK; Rows=2; First=BLOB \| -4; NoFetchError=True | SQL_SUCCESS; rows=2; first=BLOB \| -4 \| 2147483647 \| NULL \| NULL \| NULL \| 1 \| 0 \| 0 \| NULL \| 0 \| NULL \| BLOB \| NULL \| NULL \| -4 \| NULL \| NULL \| NULL |  |
| PASS | `typeinfo.date-odbc2` | Rc=OK; Rows=1; First=DATE \| 91 | SQL_SUCCESS; rows=1; first=DATE \| 91 \| 10 \| NULL \| NULL \| NULL \| 1 \| 0 \| 2 \| NULL \| 0 \| NULL \| DATE \| NULL \| NULL \| 9 \| 1 \| NULL \| NULL |  |
| PASS | `typeinfo.none` | Rc=OK; Rows=0 | SQL_SUCCESS; rows=0 |  |
| PASS | `stmtattr.query-timeout` | Rc=SQL_SUCCESS_WITH_INFO; State=01S02; ReadBack=0 | SQL_SUCCESS_WITH_INFO [01S02]; rows=1; first=0 |  |
| PASS | `stmtattr.max-rows` | Rc=OK; Rows=2; First=1 | SQL_SUCCESS [01000]; rows=2; first=1 |  |
| PASS | `stmtattr.scrollable-refused` | Rc=SQL_ERROR; State=HYC00 | SQL_ERROR [HYC00] |  |
| PASS | `select.not-comparison` | Rc=OK; Rows=2; First=2 | SQL_SUCCESS_WITH_INFO [01000]; rows=2; first=2 |  |
| PASS | `select.not-is-null` | Rc=OK; Rows=4 | SQL_SUCCESS; rows=4; first=1 |  |
| PASS | `client.powerquery-filter` | Rc=OK; Rows=2; First=1 | SQL_SUCCESS; rows=2; first=1 \| Alpha Robotics \| WA \| 75000.00 |  |
| PASS | `functions.truthful` | Rc=OK | SQL_SUCCESS; rows=9; first=SQLExecDirect \| TRUE |  |
| PASS | `select.where-order` | Rc=OK; Rows=3; First=1 \| Alpha Robotics \| WA; NoFetchError=True | SQL_SUCCESS_WITH_INFO [01000]; rows=3; first=1 \| Alpha Robotics \| WA |  |
| PASS | `select.order-desc` | Rc=OK; Rows=4; First=Columbia Process | SQL_SUCCESS_WITH_INFO [01000]; rows=4; first=Columbia Process |  |
| PASS | `select.empty` | Rc=OK; Rows=0 | SQL_SUCCESS; rows=0 |  |
| PASS | `select.info-diagnostic` | Rc=SQL_SUCCESS_WITH_INFO; State=01000 | SQL_SUCCESS_WITH_INFO [01000]; rows=4; first=Alpha Robotics |  |
| PASS | `join.two-table` | Rc=OK; Rows=3; First=101 \| Alpha Robotics \| 2040.00; NoFetchError=True | SQL_SUCCESS_WITH_INFO [01000]; rows=3; first=101 \| Alpha Robotics \| 2040.00 |  |
| PASS | `join.three-table` | Rc=OK; Rows=2; Contains=SERV-CAL | SQL_SUCCESS_WITH_INFO [01000]; rows=2; first=101 \| PDU-100 \| 2 |  |
| PASS | `select.subquery-in` | Rc=OK; Rows=2 | SQL_SUCCESS_WITH_INFO [01000]; rows=2; first=Alpha Robotics |  |
| PASS | `select.null-vs-blank` | Rc=OK; Rows=3; Contains=NULL; NoFetchError=True | SQL_SUCCESS_WITH_INFO [01000]; rows=3; first=1 \| abcdef |  |
| PASS | `select.bigint-above-32bit` | Rc=OK; First=4294967296 | SQL_SUCCESS; rows=1; first=4294967296 |  |
| PASS | `type.decimal` | Rc=OK; First=12345678901234.5678 | SQL_SUCCESS; rows=1; first=12345678901234.5678 |  |
| PASS | `type.date-struct` | Rc=OK; First=2024-02-29 | SQL_SUCCESS; rows=1; first=2024-02-29 |  |
| PASS | `type.date-as-text` | Rc=OK; First=2024-02-29 | SQL_SUCCESS; rows=1; first=2024-02-29 |  |
| PASS | `type.date-blank-default` | State=22007 | SQL_SUCCESS [22007]; rows=0; fetch SQL_ERROR |  |
| PASS | `type.numeric-blank-null` | Rc=OK; Rows=2; First=NULL \| NULL \| NULL \| NULL; NoFetchError=True | SQL_SUCCESS_WITH_INFO [01000]; rows=2; first=NULL \| NULL \| NULL \| NULL |  |
| PASS | `type.numeric-blank-as-number` | Rc=OK; Rows=2; First=NULL; NoFetchError=True | SQL_SUCCESS_WITH_INFO [01000]; rows=2; first=NULL |  |
| PASS | `type.numeric-blank-where` | Rc=OK; Rows=1; First=2 | SQL_SUCCESS; rows=1; first=2 |  |
| PASS | `type.logical-bit` | Rc=OK; Rows=2; First=1 | SQL_SUCCESS_WITH_INFO [01000]; rows=2; first=1 |  |
| PASS | `type.logical-as-text` | Rc=OK; First=1 | SQL_SUCCESS_WITH_INFO [01000]; rows=2; first=1 |  |
| PASS | `type.integer` | Rc=OK; First=42 | SQL_SUCCESS; rows=1; first=42 |  |
| PASS | `type.currency` | Rc=OK; First=1234.5678 | SQL_SUCCESS; rows=1; first=1234.5678 |  |
| PASS | `type.float` | Rc=OK; First=2.500 | SQL_SUCCESS; rows=1; first=2.500 |  |
| PASS | `type.double` | Rc=OK; First=3.1416 | SQL_SUCCESS; rows=1; first=3.1416 |  |
| PASS | `type.memo` | Rc=OK; Rows=1; First=1 \| memo text; NoFetchError=True | SQL_SUCCESS; rows=1; first=1 \| memo text |  |
| PASS | `type.memo-not-selected` | Rc=OK; First=1 \| visible | SQL_SUCCESS; rows=1; first=1 \| visible |  |
| PASS | `type.memo-long` | Rc=OK; State=01004; Rows=1; First=memo chunks verified: 10008; NoFetchError=True | SQL_SUCCESS [01004]; rows=1; first=memo chunks verified: 10008 |  |
| PASS | `type.blob-long` | Rc=OK; State=01004; Rows=1; First=blob chunks verified: 1000; NoFetchError=True | SQL_SUCCESS [01004]; rows=1; first=blob chunks verified: 1000 |  |
| PASS | `type.blob-hex` | Rc=OK; Rows=1; First=1 \| 0001ABFF; NoFetchError=True | SQL_SUCCESS; rows=1; first=1 \| 0001ABFF |  |
| PASS | `type.blob-describe` | Rc=OK; Columns=NOTES LONGVARBINARY(2147483647) | SQL_SUCCESS; rows=1; first=0001ABFF |  |
| PASS | `type.general-not-selected` | Rc=OK; Rows=1; First=1; NoFetchError=True | SQL_SUCCESS; rows=1; first=1 |  |
| PASS | `type.general-selected` | Rc=SQL_ERROR; State=0A000 | SQL_ERROR [0A000] |  |
| PASS | `type.join-unused-undecodable` | Rc=OK; Rows=2; First=1 \| first; NoFetchError=True | SQL_SUCCESS_WITH_INFO [01000]; rows=2; first=1 \| first |  |
| PASS | `type.join-selected-undecodable` | Rc=SQL_ERROR; State=0A000 | SQL_ERROR [0A000] |  |
| PASS | `prepare.repeat` | Rc=OK; Rows=2; SameEachRun=True | SQL_SUCCESS; rows=2; first=101 |  |
| PASS | `prepare.parameter-marker` | Rc=OK; Rows=2; First=101; NoFetchError=True | SQL_SUCCESS_WITH_INFO [01000]; rows=2; first=101 |  |
| PASS | `params.two-markers` | Rc=OK; Rows=1; First=101 | SQL_SUCCESS; rows=1; first=101 |  |
| PASS | `params.null` | Rc=OK; Rows=0 | SQL_SUCCESS; rows=0 |  |
| PASS | `params.type-mismatch` | Rc=SQL_ERROR; State=22018 | SQL_ERROR [22018] |  |
| PASS | `params.unbound` | Rc=SQL_ERROR; State=07002 | SQL_ERROR [07002] |  |
| PASS | `params.injection-quote` | Rc=OK; Rows=0 | SQL_SUCCESS; rows=0 |  |
| PASS | `params.injection-backslash` | Rc=OK; Rows=0 | SQL_SUCCESS; rows=0 |  |
| PASS | `params.marker-in-string` | Rc=OK; Rows=1; First=2 | SQL_SUCCESS; rows=1; first=2 |  |
| PASS | `params.apostrophe-match` | Rc=OK; Rows=1; First=1 | SQL_SUCCESS; rows=1; first=1 |  |
| PASS | `params.backslash-match` | Rc=OK; Rows=1; First=2 | SQL_SUCCESS; rows=1; first=2 |  |
| PASS | `params.wchar` | Rc=OK; Rows=1; First=3 | SQL_SUCCESS; rows=1; first=3 |  |
| PASS | `params.date` | Rc=OK; Rows=1; First=1 | SQL_SUCCESS; rows=1; first=1 |  |
| PASS | `params.bit` | Rc=OK; Rows=1; First=1 | SQL_SUCCESS; rows=1; first=1 |  |
| PASS | `params.negative-double` | Rc=OK; Rows=4 | SQL_SUCCESS; rows=4; first=1 |  |
| PASS | `prepare.dml-refused` | Rc=SQL_ERROR; State=25006 | SQL_ERROR [25006] |  |
| PASS | `guard.insert` | Rc=SQL_ERROR; State=25006 | SQL_ERROR [25006] |  |
| PASS | `guard.update` | Rc=SQL_ERROR; State=25006 | SQL_ERROR [25006] |  |
| PASS | `guard.delete` | Rc=SQL_ERROR; State=25006 | SQL_ERROR [25006] |  |
| PASS | `guard.stacked` | Rc=SQL_ERROR | SQL_ERROR [42000] |  |
| PASS | `write.readonly-default` | Rc=SQL_ERROR; State=25006; TableBytes=unchanged | SQL_ERROR [25006]; check=-1; files unchanged |  |
| PASS | `write.access-readwrite` | Rc=OK; First=N | SQL_SUCCESS; first=N; check=-1; files unchanged |  |
| PASS | `write.access-attr-substituted` | Rc=SQL_SUCCESS_WITH_INFO; State=01S02 | SQL_SUCCESS_WITH_INFO [01S02]; check=-1; files unchanged |  |
| PASS | `write.access-attr-tightened` | Rc=SQL_ERROR; State=25006; TableBytes=unchanged | SQL_ERROR [25006]; check=-1; files unchanged |  |
| PASS | `write.insert` | Rc=SQL_SUCCESS; Rows=1; First=5 \| Echo Labs; CheckRows=1; TableBytes=changed | SQL_SUCCESS; rows=1; first=5 \| Echo Labs; check=1; files changed |  |
| PASS | `write.insert-prepared` | Rc=SQL_SUCCESS; Rows=1; First=8 \| Eight; CheckRows=1 | SQL_SUCCESS; rows=1; first=8 \| Eight; check=1; files changed |  |
| PASS | `write.update-param` | Rc=SQL_SUCCESS; Rows=2; CheckRows=2 | SQL_SUCCESS; rows=2; first=2; check=2; files changed |  |
| PASS | `write.delete-param` | Rc=SQL_SUCCESS; Rows=1; CheckRows=3 | SQL_SUCCESS; rows=1; first=1; check=3; files changed |  |
| PASS | `write.multi-row-values` | Rc=SQL_SUCCESS; Rows=3; CheckRows=7 | SQL_SUCCESS; rows=3; first=1; check=7; files changed |  |
| PASS | `write.second-statement` | Rc=SQL_SUCCESS; Rows=1; First=Fifth; CheckRows=1 | SQL_SUCCESS; rows=1; first=Fifth; check=1; files changed |  |
| PASS | `write.no-where` | Rc=SQL_ERROR; State=0A000; TableBytes=unchanged | SQL_ERROR [0A000]; check=-1; files unchanged |  |
| PASS | `write.rowcount-zero` | Rc=SQL_SUCCESS; Rows=0; TableBytes=unchanged | SQL_SUCCESS; rows=0; check=-1; files unchanged |  |
| PASS | `write.stacked` | Rc=SQL_ERROR; State=0A000; TableBytes=unchanged | SQL_ERROR [0A000]; check=-1; files unchanged |  |
| PASS | `write.null-nullable` | Rc=SQL_SUCCESS; Rows=1; First=5 \| NULL | SQL_SUCCESS; rows=1; first=5 \| NULL; check=1; files changed |  |
| PASS | `write.null-not-nullable` | Rc=SQL_ERROR; State=23000; TableBytes=unchanged | SQL_ERROR [23000]; check=-1; files unchanged |  |
| PASS | `write.empty-string-c` | Rc=SQL_SUCCESS; Rows=1; First=6 \|  | SQL_SUCCESS; rows=1; first=6 \| ; check=1; files changed |  |
| PASS | `write.empty-numeric` | Rc=SQL_ERROR; State=22018; TableBytes=unchanged | SQL_ERROR [22018]; check=-1; files unchanged |  |
| PASS | `write.overwide` | Rc=SQL_ERROR; State=22001; TableBytes=unchanged | SQL_ERROR [22001]; check=-1; files unchanged |  |
| PASS | `write.overflow` | Rc=SQL_ERROR; State=22003; TableBytes=unchanged | SQL_ERROR [22003]; check=-1; files unchanged |  |
| PASS | `write.decimals-over` | Rc=SQL_ERROR; State=22003; First=75000.00; CheckRows=1 | SQL_ERROR [22003]; check=1; files unchanged |  |
| PASS | `write.empty-date` | Rc=SQL_ERROR; State=22007; TableBytes=unchanged | SQL_ERROR [22007]; check=-1; files unchanged |  |
| PASS | `write.empty-date-param` | Rc=SQL_ERROR; State=22007; TableBytes=unchanged | SQL_ERROR [22007]; check=-1; files unchanged |  |
| PASS | `write.empty-date-omitted` | Rc=SQL_SUCCESS; Rows=1; CheckRows=1; TableBytes=changed | SQL_SUCCESS; rows=1; first=2; check=1; files changed |  |
| PASS | `write.iso-date` | Rc=SQL_SUCCESS; Rows=1; First=3 \| 2024-01-15; CheckRows=1 | SQL_SUCCESS; rows=1; first=3 \| 2024-01-15; check=1; files changed |  |
| PASS | `write.iso-datetime` | Rc=SQL_SUCCESS; Rows=1; TableBytes=changed | SQL_SUCCESS [0A000]; rows=1; check=-1; files changed |  |
| PASS | `write.foreign-format-dbase` | Rc=SQL_ERROR; State=0A000; TableBytes=unchanged | SQL_ERROR [0A000]; check=-1; files unchanged |  |
| PASS | `write.foreign-format-vfp` | Rc=SQL_ERROR; State=0A000; TableBytes=unchanged | SQL_ERROR [0A000]; check=-1; files unchanged |  |
| PASS | `write.memo` | Rc=SQL_SUCCESS; Rows=1; First=1 \| new; CheckRows=1; Cow=PASS | SQL_SUCCESS; rows=1; first=1 \| new; check=1; files changed; memo census PASS |  |
| PASS | `write.memo-insert` | Rc=SQL_SUCCESS; Rows=1; First=2 \| second memo; CheckRows=1; Cow=PASS | SQL_SUCCESS; rows=1; first=2 \| second memo; check=1; files changed; memo census PASS |  |
| PASS | `write.memo-param` | Rc=SQL_SUCCESS; Rows=1; First=1 \| from a parameter; Cow=PASS | SQL_SUCCESS; rows=1; first=1 \| from a parameter; check=1; files changed; memo census PASS |  |
| PASS | `write.memo-long-param` | Rc=SQL_SUCCESS; Rows=1; CheckRows=1; Cow=PASS | SQL_SUCCESS [01004]; rows=1; first=1 \| 012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234; check=1; files changed; memo census PASS |  |
| PASS | `write.memo-rollback` | Rc=SQL_SUCCESS; First=1 \| memo text; CheckRows=1; Cow=PASS | SQL_SUCCESS; first=1 \| memo text; check=1; files changed; memo census PASS |  |
| PASS | `write.memo-container-value` | Rc=SQL_ERROR; State=0A000; TableBytes=unchanged | SQL_ERROR [0A000]; check=-1; files unchanged |  |
| PASS | `write.memo-container-row` | Rc=SQL_ERROR; State=0A000; CheckRows=1; TableBytes=unchanged | SQL_ERROR [0A000]; check=1; files unchanged |  |
| PASS | `write.memo-binary` | Rc=SQL_ERROR; State=0A000; TableBytes=unchanged | SQL_ERROR [0A000]; check=-1; files unchanged |  |
| PASS | `write.memo-binary-param` | Rc=SQL_SUCCESS; Rows=1; First=1 \| 00FF00AB10; CheckRows=1; Cow=PASS | SQL_SUCCESS; rows=1; first=1 \| 00FF00AB10; check=1; files changed; memo census PASS |  |
| PASS | `write.memo-binary-insert-long` | Rc=SQL_SUCCESS; Rows=1; CheckRows=1; Cow=PASS | SQL_SUCCESS; rows=1; first=2; check=1; files changed; memo census PASS |  |
| PASS | `write.memo-dae-binary` | Rc=SQL_SUCCESS; Rows=1; CheckRows=1; Cow=PASS | SQL_SUCCESS; rows=1; first=1; check=1; files changed; memo census PASS |  |
| PASS | `write.memo-dae-text` | Rc=SQL_SUCCESS; Rows=1; CheckRows=1; Cow=PASS | SQL_SUCCESS; rows=1; first=1; check=1; files changed; memo census PASS |  |
| PASS | `write.memo-binary-into-text` | Rc=SQL_ERROR; State=0A000; TableBytes=unchanged | SQL_ERROR [0A000]; check=-1; files unchanged |  |
| PASS | `write.memo-binary-in-where` | Rc=SQL_ERROR; State=07006; TableBytes=unchanged | SQL_ERROR [07006]; check=-1; files unchanged |  |
| PASS | `crash.memo-after-decision` | Rc=SQL_SUCCESS; Rows=1; First=1 \| survived the crash; ChildExit=86; Cow=PASS | SQL_SUCCESS; rows=1; first=1 \| survived the crash; check=1; files changed; child exit 86; memo census PASS |  |
| PASS | `write.memo-row-delete` | Rc=SQL_SUCCESS; Rows=1; CheckRows=0 | SQL_SUCCESS; rows=1; check=0; files changed |  |
| PASS | `write.txn-text` | Rc=SQL_ERROR; State=0A000 | SQL_ERROR [0A000]; check=-1; files unchanged |  |
| PASS | `write.txn-text-commit` | Rc=SQL_ERROR; State=0A000 | SQL_ERROR [0A000]; check=-1; files unchanged |  |
| PASS | `write.network-share` | Rc=SQL_SUCCESS; Rows=1; CheckRows=1; TableBytes=changed | SQL_SUCCESS; rows=1; first=9 \| Nine; check=1; files changed |  |
| PASS | `txn.commit` | Rc=SQL_SUCCESS; CheckRows=6; TableBytes=changed | SQL_SUCCESS; first=1; check=6; files changed |  |
| PASS | `txn.rollback` | Rc=SQL_SUCCESS; CheckRows=4; TableBytes=unchanged | SQL_SUCCESS; first=1; check=4; files unchanged |  |
| PASS | `txn.nothing-open` | Rc=SQL_SUCCESS; TableBytes=unchanged | SQL_SUCCESS; check=-1; files unchanged |  |
| PASS | `txn.read-own-writes` | Rc=SQL_SUCCESS; Rows=5; TableBytes=unchanged | SQL_SUCCESS; rows=5; first=1; check=-1; files unchanged |  |
| PASS | `txn.no-dirty-read` | Rc=SQL_SUCCESS; Rows=4 | SQL_SUCCESS; rows=4; first=1; check=-1; files unchanged |  |
| PASS | `txn.statement-atomic` | Rc=SQL_SUCCESS; State=22001; CheckRows=7 | SQL_SUCCESS [22001]; first=1; check=7; files changed |  |
| PASS | `txn.multi-table` | Rc=SQL_SUCCESS; First=104 \| Five; CheckRows=1 | SQL_SUCCESS [01000]; first=104 \| Five; check=1; files changed |  |
| PASS | `txn.autocommit-on-commits` | Rc=SQL_SUCCESS; CheckRows=5 | SQL_SUCCESS; first=1; check=5; files changed |  |
| PASS | `txn.disconnect-open` | Rc=SQL_ERROR; State=25000; TableBytes=unchanged | SQL_ERROR [25000]; check=-1; files unchanged |  |
| PASS | `txn.isolation-read-committed` | Rc=SQL_SUCCESS | SQL_SUCCESS; check=-1; files unchanged |  |
| PASS | `txn.isolation-uncommitted-substituted` | Rc=SQL_SUCCESS_WITH_INFO; State=01S02 | SQL_SUCCESS_WITH_INFO [01S02]; check=-1; files unchanged |  |
| PASS | `txn.isolation-serializable-refused` | Rc=SQL_ERROR; State=HYC00 | SQL_ERROR [HYC00]; check=-1; files unchanged |  |
| PASS | `txn.info-capable` | Rc=OK; First=1 | SQL_SUCCESS; first=1; check=-1; files unchanged |  |
| PASS | `txn.info-default-isolation` | Rc=OK; First=2 | SQL_SUCCESS; first=2; check=-1; files unchanged |  |
| PASS | `txn.info-isolation-option` | Rc=OK; First=2 | SQL_SUCCESS; first=2; check=-1; files unchanged |  |
| PASS | `txn.info-multiple-active` | Rc=OK; First=Y | SQL_SUCCESS; first=Y; check=-1; files unchanged |  |
| PASS | `txn.info-insert-statement` | Rc=OK; First=1 | SQL_SUCCESS; first=1; check=-1; files unchanged |  |
| PASS | `txn.cursor-preserved` | Rc=SQL_SUCCESS; Rows=5 | SQL_SUCCESS; rows=5; first=1; check=-1; files changed |  |
| PASS | `lock.two-conn-one-process` | Rc=SQL_ERROR; State=40001 | SQL_ERROR [40001]; check=-1; files changed |  |
| PASS | `lock.first-writer-untouched` | Rc=SQL_SUCCESS; First=1; CheckRows=5 | SQL_SUCCESS [40001]; first=1; check=5; files changed |  |
| PASS | `lock.reader-during-staging` | Rc=SQL_SUCCESS; Rows=1; First=Alpha Robotics | SQL_SUCCESS; rows=1; first=Alpha Robotics; check=-1; files unchanged |  |
| PASS | `journal.readonly-refused` | Rc=SQL_ERROR; State=HY000 | SQL_ERROR [HY000] |  |
| PASS | `journal.readwrite-recovers` | Rc=SQL_SUCCESS; Rows=1; First=after; CheckRows=1; TableBytes=changed | SQL_SUCCESS; rows=1; first=after; check=1; files changed |  |
| PASS | `journal.recovered-before-write` | Rc=SQL_SUCCESS; Rows=1 | SQL_SUCCESS; rows=1; check=-1; files changed |  |
| PASS | `journal.presumed-abort-readable` | Rc=OK; Rows=1; First=before | SQL_SUCCESS; rows=1; first=before |  |
| PASS | `journal.r3-kept-log` | Rc=SQL_ERROR; State=HY000; TableBytes=unchanged | SQL_ERROR [HY000]; check=-1; files unchanged |  |
| PASS | `index.insert-every-tag` | Rc=SQL_SUCCESS; Rows=1; IndexOrder=alpha,bravo,charlie,delta\|bravo,delta,alpha,charlie | SQL_SUCCESS; rows=1; check=-1; files changed; index alpha,bravo,charlie,delta\|bravo,delta,alpha,charlie |  |
| PASS | `index.update-key` | Rc=SQL_SUCCESS; Rows=1; IndexOrder=charlie,delta,zulu\|delta,zulu,charlie | SQL_SUCCESS; rows=1; check=-1; files changed; index charlie,delta,zulu\|delta,zulu,charlie |  |
| PASS | `index.update-other-tag` | Rc=SQL_SUCCESS; Rows=1; IndexOrder=alpha,charlie,delta\|alpha,charlie,delta | SQL_SUCCESS; rows=1; check=-1; files changed; index alpha,charlie,delta\|alpha,charlie,delta |  |
| PASS | `index.delete` | Rc=SQL_SUCCESS; Rows=1; IndexOrder=charlie,delta\|delta,charlie | SQL_SUCCESS; rows=1; check=-1; files changed; index charlie,delta\|delta,charlie |  |
| PASS | `index.manual-commit` | Rc=SQL_SUCCESS; Rows=1; IndexOrder=alpha,charlie,delta,echo\|charlie,delta,alpha,echo | SQL_SUCCESS; rows=1; check=-1; files changed; index alpha,charlie,delta,echo\|charlie,delta,alpha,echo |  |
| PASS | `index.manual-rollback` | Rc=SQL_SUCCESS; Rows=1; TableBytes=unchanged; IndexOrder=alpha,charlie,delta\|delta,alpha,charlie | SQL_SUCCESS; rows=1; check=-1; files unchanged; index alpha,charlie,delta\|delta,alpha,charlie |  |
| PASS | `index.unopenable-refused` | Rc=SQL_ERROR; State=HY000; TableBytes=unchanged | SQL_ERROR [HY000]; check=-1; files unchanged |  |
| PASS | `index.lmdb-readable` | Rc=SQL_SUCCESS; Rows=1; TableBytes=unchanged | SQL_SUCCESS; rows=1; first=delta; check=-1; files unchanged |  |
| PASS | `lmdb.broken-index-refused` | Rc=SQL_ERROR; State=HY000; TableBytes=unchanged | SQL_ERROR [HY000]; check=-1; files unchanged |  |
| PASS | `lmdb.insert-maintained` | Rc=SQL_SUCCESS; Rows=1; TableBytes=changed; CliTrue=L_TOP \| L_SEEK \| S_SEEK \| S_ROW \| S_TOP \| S_BOTTOM | SQL_SUCCESS; rows=1; check=-1; files changed; CLI L_TOP=.T.\|L_SEEK=.T.\|S_SEEK=.T.\|S_ROW=.T.\|S_TOP=.T.\|S_BOTTOM=.T. |  |
| PASS | `lmdb.update-maintained` | Rc=SQL_SUCCESS; Rows=1; TableBytes=changed; CliTrue=U_NEW \| U_SID_NEW; CliFalse=U_OLD \| U_SID_OLD | SQL_SUCCESS; rows=1; check=-1; files changed; CLI U_NEW=.T.\|U_OLD=.F.\|U_SID_NEW=.T.\|U_SID_OLD=.F. |  |
| PASS | `lmdb.delete-maintained` | Rc=SQL_SUCCESS; Rows=1; TableBytes=changed; CliTrue=D_TOP_MILLER \| D_SID_KEPT; CliFalse=D_NAME \| D_SID | SQL_SUCCESS; rows=1; check=-1; files changed; CLI D_NAME=.F.\|D_TOP_MILLER=.T.\|D_SID=.F.\|D_SID_KEPT=.T. |  |
| PASS | `lmdb.transaction-commit` | Rc=SQL_SUCCESS; TableBytes=changed; CliTrue=T_INSERTED \| T_UPDATED; CliFalse=T_OLD | SQL_SUCCESS; rows=1; check=-1; files changed; CLI T_INSERTED=.T.\|T_UPDATED=.T.\|T_OLD=.F. |  |
| PASS | `lmdb.transaction-rollback` | Rc=SQL_SUCCESS; CliTrue=R_TOP_ANDERSON; CliFalse=R_NEW | SQL_SUCCESS; rows=1; check=-1; files unchanged; CLI R_NEW=.F.\|R_TOP_ANDERSON=.T. |  |
| PASS | `lmdb.crash-after-decision-marks` | Rc=SQL_ERROR; State=HY000; ChildExit=86; CliTrue=C_RECOVERED; CliFalse=C_OLD \| C_REFUSED; CliLike=*needs a rebuild* | SQL_ERROR [HY000]; check=-1; files changed; child exit 86; CLI C_RECOVERED=.T.\|C_OLD=.F.\|C_REFUSED=.F. |  |
| PASS | `lmdb.crash-mid-apply-marks` | Rc=SQL_SUCCESS; Rows=3; ChildExit=86; CliFalse=C_OLD_A \| C_OLD_B; CliLike=*needs a rebuild* | SQL_SUCCESS; rows=3; first=QQQQQ; check=-1; files changed; child exit 86; CLI C_OLD_A=.F.\|C_OLD_B=.F. |  |
| PASS | `lmdb.share-refused` | Rc=SQL_ERROR; State=0A000; TableBytes=unchanged | SQL_ERROR [0A000]; check=-1; files unchanged |  |
| PASS | `error.missing-table` | Rc=SQL_ERROR; State=42S02 | SQL_ERROR [42000,42S02] |  |
| PASS | `error.missing-column` | Rc=SQL_ERROR; State=42S22 | SQL_ERROR [42S22] |  |
| PASS | `error.syntax` | Rc=SQL_ERROR | SQL_ERROR [0A000] |  |
| PASS | `catalog.tables` | Rc=OK; Contains=customers; NoFetchError=True | SQL_SUCCESS; rows=32; first=NULL \| NULL \| customers \| TABLE \| NULL |  |
| PASS | `catalog.tables-pattern` | Rc=OK; Rows=2; Contains=t_date_blank; NoFetchError=True | SQL_SUCCESS; rows=2; first=NULL \| NULL \| t_date \| TABLE \| NULL |  |
| PASS | `catalog.columns` | Rc=OK; Rows=4; Contains=NAME; NoFetchError=True | SQL_SUCCESS; rows=4; first=NULL \| NULL \| customers \| CUST_ID \| -5 \| BIGINT \| 10 \| 8 \| 0 \| 10 \| 2 \| NULL \| NULL \| -5 \| NULL \| NULL \| 1 \|  |  |
| PASS | `catalog.columns-decimal` | Rc=OK; Contains=DECIMAL; Like=20; NoFetchError=True | SQL_SUCCESS; rows=2; first=NULL \| NULL \| t_decimal \| ID \| 5 \| SMALLINT \| 5 \| 2 \| 0 \| 10 \| 2 \| NULL \| NULL \| 5 \| NULL \| NULL \| 1 \|  |  |
| PASS | `catalog.columns-memo` | Rc=OK; Contains=NOTES; Like=-1; NoFetchError=True | SQL_SUCCESS; rows=2; first=NULL \| NULL \| t_memo \| ID \| 5 \| SMALLINT \| 5 \| 2 \| 0 \| 10 \| 2 \| NULL \| NULL \| 5 \| NULL \| NULL \| 1 \|  |  |
| PASS | `catalog.columns-blob` | Rc=OK; Contains=BLOB; Like=-4; NoFetchError=True | SQL_SUCCESS; rows=2; first=NULL \| NULL \| t_blob_small \| ID \| 5 \| SMALLINT \| 5 \| 2 \| 0 \| 10 \| 2 \| NULL \| NULL \| 5 \| NULL \| NULL \| 1 \|  |  |
| PASS | `catalog.columns-general` | Rc=OK; Contains=GENERAL; Like=-4; NoFetchError=True | SQL_SUCCESS; rows=2; first=NULL \| NULL \| t_general \| ID \| 5 \| SMALLINT \| 5 \| 2 \| 0 \| 10 \| 2 \| NULL \| NULL \| 5 \| NULL \| NULL \| 1 \|  |  |
| PASS | `catalog.primary-keys` | Rc=OK; Rows=1; First=NULL \| NULL \| t_primary \| ID \| 1 \| NULL; NoFetchError=True | SQL_SUCCESS; rows=1; first=NULL \| NULL \| t_primary \| ID \| 1 \| NULL |  |
| PASS | `catalog.primary-keys-none` | Rc=OK; Rows=0 | SQL_SUCCESS; rows=0 |  |
| PASS | `dotnet.memo` | Rc=OK; Rows=1; Columns=NOTES String; First=memo text | SQL_SUCCESS; rows=1; first=memo text |  |
| PASS | `dotnet.numeric-blank` | Rc=OK; Rows=2; First=NULL \| NULL \| NULL | SQL_SUCCESS [01000]; rows=2; first=NULL \| NULL \| NULL |  |
| PASS | `dotnet.blob` | Rc=OK; Rows=1; Columns=NOTES Byte[]; First=0 1 171 255 | SQL_SUCCESS; rows=1; first=0 1 171 255 |  |
| PASS | `dotnet.join-labels` | Rc=OK; Rows=4; Columns=NAME String \| NAME String; First=Alpha Robotics \| Alpha Robotics | SQL_SUCCESS [01000]; rows=4; first=Alpha Robotics \| Alpha Robotics |  |
| PASS | `dotnet.explicit-labels` | Rc=OK; Rows=4; Columns=CUSTOMER String \| PEER String | SQL_SUCCESS [01000]; rows=4; first=Alpha Robotics \| Alpha Robotics |  |
| PASS | `dotnet.read-values` | Rc=OK; Rows=4; First=Alpha Robotics \| WA | SQL_SUCCESS [01000]; rows=4; first=Alpha Robotics \| WA |  |
| PASS | `dotnet.parameter` | Rc=OK; Rows=1; First=Columbia Process | SQL_SUCCESS; rows=1; first=Columbia Process |  |
| PASS | `dotnet.computed-number` | Rc=OK; Rows=4 | SQL_SUCCESS [01000]; rows=4; first=1 \| 74999.500000 |  |
| PASS | `dotnet.projected-aggregate` | Rc=OK | SQL_SUCCESS [01000]; rows=2; first=1 \| 2938.25 \| 2 |  |
| PASS | `crash.before-decision` | Rc=SQL_SUCCESS; Rows=3; CheckRows=0; IndexOrder=alpha,charlie,delta; ChildExit=86 | SQL_SUCCESS; rows=3; check=0; files changed; index alpha,charlie,delta; child exit 86 |  |
| PASS | `crash.after-decision-readonly` | Rc=SQL_ERROR; State=HY000; ChildExit=86 | SQL_ERROR [HY000]; check=-1; files changed; child exit 86 |  |
| PASS | `crash.after-decision-recovers` | Rc=SQL_SUCCESS; Rows=3; CheckRows=2; IndexOrder=DIRTY\|DIRTY; ChildExit=86 | SQL_SUCCESS; rows=3; first=2; check=2; files changed; index DIRTY\|DIRTY; child exit 86 |  |
| PASS | `crash.mid-apply` | Rc=SQL_SUCCESS; Rows=1; CheckRows=2; IndexOrder=echo,zulu,zulu\|echo,zulu,zulu; ChildExit=86 | SQL_SUCCESS; rows=1; first=2; check=2; files changed; index echo,zulu,zulu\|echo,zulu,zulu; child exit 86 |  |
| PASS | `crash.stale-lock-reclaimed` | Rc=SQL_SUCCESS; Rows=1; CheckRows=1; ChildExit=86 | SQL_SUCCESS; rows=1; first=1; check=1; files changed; child exit 86 |  |
| PASS | `index.rebuild-fails-after-decision` | Rc=SQL_SUCCESS; Rows=1; CheckRows=2; IndexOrder=echo,zulu,zulu\|echo,zulu,zulu; ChildExit=2 | SQL_SUCCESS; rows=1; first=2; check=2; files changed; index echo,zulu,zulu\|echo,zulu,zulu; child exit 2 |  |
| PASS | `dotnet.typed-values` | Rc=OK; Rows=1; First=1 \| 12345678901234.5678 | SQL_SUCCESS; rows=1; first=1 \| 12345678901234.5678 |  |
| PASS | `dotnet.schema-tables` | Rc=OK; Contains=customers | SQL_SUCCESS; rows=32; first=NULL \| NULL \| customers \| TABLE \| NULL |  |
| PASS | `dotnet.schema-columns` | Rc=OK; Contains=CREDIT | SQL_SUCCESS; rows=74; first=NULL \| NULL \| customers \| CUST_ID \| -5 \| BIGINT \| 10 \| 8 \| 0 \| 10 \| 2 \| NULL \| NULL \| -5 \| NULL \| NULL \| 1 \|  |  |
| PASS | `wm11.n-integer` | Rc=OK; Contains=INTEGER; NoFetchError=True | SQL_SUCCESS; rows=2; first=NULL \| NULL \| t_primary \| CODE \| 1 \| CHAR \| 8 \| 8 \| NULL \| NULL \| 2 \| NULL \| NULL \| 1 \| NULL \| 8 \| 1 \|  |  |
| PASS | `wm11.n-smallint` | Rc=OK; Contains=SMALLINT; NoFetchError=True | SQL_SUCCESS; rows=2; first=NULL \| NULL \| t_text \| ID \| 5 \| SMALLINT \| 5 \| 2 \| 0 \| 10 \| 2 \| NULL \| NULL \| 5 \| NULL \| NULL \| 1 \|  |  |
| PASS | `wm11.dotnet-int32` | Rc=OK; Rows=2; Columns=ID Int32; First=1 | SQL_SUCCESS [01000]; rows=2; first=1 |  |
| PASS | `wm11.special-columns` | Rc=OK; Rows=1; First=2 \| ID \| 4 \| INTEGER \| 10 \| 4 \| 0 \| 1; NoFetchError=True | SQL_SUCCESS; rows=1; first=2 \| ID \| 4 \| INTEGER \| 10 \| 4 \| 0 \| 1 |  |
| PASS | `wm11.special-columns-rowver` | Rc=OK; Rows=0 | SQL_SUCCESS; rows=0 |  |
| PASS | `wm11.special-columns-none` | Rc=OK; Rows=0 | SQL_SUCCESS; rows=0 |  |
| PASS | `wm11.statistics` | Rc=OK; Rows=1; First=NULL \| NULL \| t_primary \| 0 \| NULL \| PRIMARY \| 3 \| 1 \| ID \| A \| NULL \| NULL \| NULL; NoFetchError=True | SQL_SUCCESS; rows=1; first=NULL \| NULL \| t_primary \| 0 \| NULL \| PRIMARY \| 3 \| 1 \| ID \| A \| NULL \| NULL \| NULL |  |
| PASS | `wm11.insert-mints-key` | Rc=SQL_SUCCESS; Rows=1; First=C \| 3; CheckRows=1 | SQL_SUCCESS; rows=1; first=C \| 3; check=1; files changed |  |
| PASS | `wm11.timestamp-into-date` | Rc=SQL_SUCCESS; Rows=1; First=5 \| 2024-01-15; CheckRows=1 | SQL_SUCCESS; rows=1; first=5 \| 2024-01-15; check=1; files changed |  |
| PASS | `wm11.timestamp-time-into-date` | Rc=SQL_ERROR; State=22007; TableBytes=unchanged | SQL_ERROR [22007]; check=-1; files unchanged |  |
| PASS | `wm11.timestamp-into-t` | Rc=SQL_SUCCESS; Rows=1; TableBytes=changed | SQL_SUCCESS; rows=1; check=-1; files changed |  |
| PASS | `wm11.timestamp-fraction` | Rc=SQL_ERROR; State=22008; TableBytes=unchanged | SQL_ERROR [22008]; check=-1; files unchanged |  |
| PASS | `wm12.remote-lock-respected` | Rc=SQL_ERROR; State=40001; TableBytes=unchanged; PlantedLock=kept | SQL_ERROR [40001]; check=-1; files unchanged |  |
| PASS | `wm12.remote-lock-respected-unc` | Rc=SQL_ERROR; State=40001; TableBytes=unchanged; PlantedLock=kept | SQL_ERROR [40001]; check=-1; files unchanged |  |
| PASS | `wm12.legacy-remote-lock-respected` | Rc=SQL_ERROR; State=40001; TableBytes=unchanged; PlantedLock=kept | SQL_ERROR [40001]; check=-1; files unchanged |  |
| PASS | `wm12.local-dead-lock-reclaimed` | Rc=SQL_SUCCESS; Rows=1; CheckRows=1; TableBytes=changed; PlantedLock=gone | SQL_SUCCESS; rows=1; first=1; check=1; files changed |  |
| PASS | `wm12.legacy-local-dead-lock-reclaimed` | Rc=SQL_SUCCESS; Rows=1; CheckRows=1; TableBytes=changed; PlantedLock=gone | SQL_SUCCESS; rows=1; first=1; check=1; files changed |  |
| PASS | `guard.fixture-bytes-unchanged` | all 44 fixture files byte-identical after the run | 44 files identical |  |
| PASS | `guard.registry-view-removed` | process-local scratch registry key removed | removed |  |
| PASS | `ctest.bindings-odbc` | every bindings/odbc ctest passes | 100% tests passed, 0 tests failed out of 5 |  |

## Probe details

### PASS `conn.open`

SQLDriverConnectW through the Driver Manager returns a completed connection string.

Calls: SQLAllocHandle(ENV) -> SQL_SUCCESS; SQLSetEnvAttr(ODBC3) -> SQL_SUCCESS; SQLAllocHandle(DBC) -> SQL_SUCCESS; SQLDriverConnectW -> SQL_SUCCESS

```text
DRIVER={x64base-odbc-inspection};DATABASE={D:\code\ccode\build-odbc-inspect-lmdb\inspection-work\run-20261206-142416\data};
```

### PASS `conn.missing-root`

A data root that does not exist is refused with 08001.

Calls: SQLAllocHandle(ENV) -> SQL_SUCCESS; SQLSetEnvAttr(ODBC3) -> SQL_SUCCESS; SQLAllocHandle(DBC) -> SQL_SUCCESS; SQLDriverConnectW -> SQL_ERROR

- SQLDriverConnectW: `08001` Cannot open data root

### PASS `info.read-only`

SQL_DATA_SOURCE_READ_ONLY reports Y.

Calls: SQLGetInfoW(SQL_DRIVER_NAME) -> SQL_SUCCESS; SQLGetInfoW(SQL_DRIVER_VER) -> SQL_SUCCESS; SQLGetInfoW(SQL_DBMS_NAME) -> SQL_SUCCESS; SQLGetInfoW(SQL_DBMS_VER) -> SQL_SUCCESS; SQLGetInfoW(SQL_DATA_SOURCE_READ_ONLY) -> SQL_SUCCESS

Columns: info, value

```text
SQL_DRIVER_NAME | x64base_odbc_lmdb.dll
SQL_DRIVER_VER | 00.03.0002 lmdb
SQL_DBMS_NAME | x64base experimental SQL
SQL_DBMS_VER | 00.03.0002 lmdb
SQL_DATA_SOURCE_READ_ONLY | Y
```

### PASS `attr.read-write-downgraded`

Asking for read/write access is substituted with read-only (01S02).

Calls: SQLSetConnectAttrW(101,0) -> SQL_SUCCESS_WITH_INFO; SQLGetConnectAttrW(101) -> SQL_SUCCESS

Columns: readback

```text
1
```
- SQLSetConnectAttrW(101,0): `01S02` Access mode substituted with read-only; ACCESS=READWRITE in the connection string allows writes

### PASS `attr.autocommit-off-refused`

Manual-commit mode is offered since WM-7b, read-only connections included (their DML is still 25006). The id is kept so the report shows the change.

Calls: SQLSetConnectAttrW(102,0) -> SQL_SUCCESS; SQLGetConnectAttrW(102) -> SQL_SUCCESS

Columns: readback

```text
0
```

### PASS `info.client-sweep`

Every SQLGetInfo id 0-126 and 10000-10005 answers (except 3, 4, 5 and 76: handle ids the Driver Manager answers itself; 5 needs a statement handle as input). Excel / Power Query reads a broad set at connect and gives up on the first HYC00 (ODBC-013).

Calls: SQLGetInfoW(0) -> SQL_SUCCESS; SQLGetInfoW(1) -> SQL_SUCCESS; SQLGetInfoW(2) -> SQL_SUCCESS; SQLGetInfoW(6) -> SQL_SUCCESS; SQLGetInfoW(7) -> SQL_SUCCESS; SQLGetInfoW(8) -> SQL_SUCCESS; SQLGetInfoW(9) -> SQL_SUCCESS; SQLGetInfoW(10) -> SQL_SUCCESS; ... (129 calls)

Columns: info, rc

```text
0 | SQL_SUCCESS
1 | SQL_SUCCESS
2 | SQL_SUCCESS
6 | SQL_SUCCESS
7 | SQL_SUCCESS
8 | SQL_SUCCESS
... (129 rows)
```

### PASS `info.unknown-id-named`

An info id the driver does not know is refused with HYC00, and the message names the number.

Calls: SQLGetInfoW(9999) -> SQL_ERROR

Columns: info, rc

```text
9999 | SQL_ERROR
```
- SQLGetInfoW(9999): `HYC00` Info type 9999 is not implemented

### PASS `typeinfo.all`

SQLGetTypeInfo(SQL_ALL_TYPES) lists the eleven types the driver reports (BLOB and GENERAL added by D7, ODBC-018), ordered by DATA_TYPE.

Calls: SQLGetTypeInfoW(0) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS; SQLFetch#3 -> SQL_SUCCESS; SQLFetch#4 -> SQL_SUCCESS; SQLFetch#5 -> SQL_SUCCESS; SQLFetch#6 -> SQL_SUCCESS; SQLFetch#7 -> SQL_SUCCESS; ... (12 calls)

Columns: TYPE_NAME CHAR(32), DATA_TYPE SMALLINT(5), COLUMN_SIZE INTEGER(10) NULL, LITERAL_PREFIX CHAR(8) NULL, LITERAL_SUFFIX CHAR(8) NULL, CREATE_PARAMS CHAR(32) NULL, NULLABLE SMALLINT(5), CASE_SENSITIVE SMALLINT(5), SEARCHABLE SMALLINT(5), UNSIGNED_ATTRIBUTE SMALLINT(5) NULL, FIXED_PREC_SCALE SMALLINT(5), AUTO_UNIQUE_VALUE SMALLINT(5) NULL, LOCAL_TYPE_NAME CHAR(32) NULL, MINIMUM_SCALE SMALLINT(5) NULL, MAXIMUM_SCALE SMALLINT(5) NULL, SQL_DATA_TYPE SMALLINT(5), SQL_DATETIME_SUB SMALLINT(5) NULL, NUM_PREC_RADIX INTEGER(10) NULL, INTERVAL_PRECISION SMALLINT(5) NULL

```text
LOGICAL | -7 | 1 | NULL | NULL | NULL | 1 | 0 | 2 | NULL | 0 | NULL | LOGICAL | NULL | NULL | -7 | NULL | NULL | NULL
BIGINT | -5 | 18 | NULL | NULL | NULL | 1 | 0 | 2 | 0 | 0 | 0 | BIGINT | 0 | 0 | -5 | NULL | 10 | NULL
BLOB | -4 | 2147483647 | NULL | NULL | NULL | 1 | 0 | 0 | NULL | 0 | NULL | BLOB | NULL | NULL | -4 | NULL | NULL | NULL
GENERAL | -4 | 2147483647 | NULL | NULL | NULL | 1 | 0 | 0 | NULL | 0 | NULL | GENERAL | NULL | NULL | -4 | NULL | NULL | NULL
MEMO | -1 | 2147483647 | ' | ' | NULL | 1 | 1 | 0 | NULL | 0 | NULL | MEMO | NULL | NULL | -1 | NULL | NULL | NULL
CHAR | 1 | 254 | ' | ' | length | 1 | 1 | 3 | NULL | 0 | NULL | CHAR | NULL | NULL | 1 | NULL | NULL | NULL
... (11 rows)
```

### PASS `typeinfo.longvarbinary`

D7: SQL_LONGVARBINARY lists BLOB (binary memo) and GENERAL, the two names SQLColumns can report for it.

Calls: SQLGetTypeInfoW(-4) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS

Columns: TYPE_NAME CHAR(32), DATA_TYPE SMALLINT(5), COLUMN_SIZE INTEGER(10) NULL, LITERAL_PREFIX CHAR(8) NULL, LITERAL_SUFFIX CHAR(8) NULL, CREATE_PARAMS CHAR(32) NULL, NULLABLE SMALLINT(5), CASE_SENSITIVE SMALLINT(5), SEARCHABLE SMALLINT(5), UNSIGNED_ATTRIBUTE SMALLINT(5) NULL, FIXED_PREC_SCALE SMALLINT(5), AUTO_UNIQUE_VALUE SMALLINT(5) NULL, LOCAL_TYPE_NAME CHAR(32) NULL, MINIMUM_SCALE SMALLINT(5) NULL, MAXIMUM_SCALE SMALLINT(5) NULL, SQL_DATA_TYPE SMALLINT(5), SQL_DATETIME_SUB SMALLINT(5) NULL, NUM_PREC_RADIX INTEGER(10) NULL, INTERVAL_PRECISION SMALLINT(5) NULL

```text
BLOB | -4 | 2147483647 | NULL | NULL | NULL | 1 | 0 | 0 | NULL | 0 | NULL | BLOB | NULL | NULL | -4 | NULL | NULL | NULL
GENERAL | -4 | 2147483647 | NULL | NULL | NULL | 1 | 0 | 0 | NULL | 0 | NULL | GENERAL | NULL | NULL | -4 | NULL | NULL | NULL
```

### PASS `typeinfo.date-odbc2`

An ODBC 2 SQL_DATE request finds the one DATE type.

Calls: SQLGetTypeInfoW(9) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: TYPE_NAME CHAR(32), DATA_TYPE SMALLINT(5), COLUMN_SIZE INTEGER(10) NULL, LITERAL_PREFIX CHAR(8) NULL, LITERAL_SUFFIX CHAR(8) NULL, CREATE_PARAMS CHAR(32) NULL, NULLABLE SMALLINT(5), CASE_SENSITIVE SMALLINT(5), SEARCHABLE SMALLINT(5), UNSIGNED_ATTRIBUTE SMALLINT(5) NULL, FIXED_PREC_SCALE SMALLINT(5), AUTO_UNIQUE_VALUE SMALLINT(5) NULL, LOCAL_TYPE_NAME CHAR(32) NULL, MINIMUM_SCALE SMALLINT(5) NULL, MAXIMUM_SCALE SMALLINT(5) NULL, SQL_DATA_TYPE SMALLINT(5), SQL_DATETIME_SUB SMALLINT(5) NULL, NUM_PREC_RADIX INTEGER(10) NULL, INTERVAL_PRECISION SMALLINT(5) NULL

```text
DATE | 91 | 10 | NULL | NULL | NULL | 1 | 0 | 2 | NULL | 0 | NULL | DATE | NULL | NULL | 9 | 1 | NULL | NULL
```

### PASS `typeinfo.none`

A type the driver never reports (VARCHAR) yields an empty result, not an error.

Calls: SQLGetTypeInfoW(12) -> SQL_SUCCESS

Columns: TYPE_NAME CHAR(32), DATA_TYPE SMALLINT(5), COLUMN_SIZE INTEGER(10) NULL, LITERAL_PREFIX CHAR(8) NULL, LITERAL_SUFFIX CHAR(8) NULL, CREATE_PARAMS CHAR(32) NULL, NULLABLE SMALLINT(5), CASE_SENSITIVE SMALLINT(5), SEARCHABLE SMALLINT(5), UNSIGNED_ATTRIBUTE SMALLINT(5) NULL, FIXED_PREC_SCALE SMALLINT(5), AUTO_UNIQUE_VALUE SMALLINT(5) NULL, LOCAL_TYPE_NAME CHAR(32) NULL, MINIMUM_SCALE SMALLINT(5) NULL, MAXIMUM_SCALE SMALLINT(5) NULL, SQL_DATA_TYPE SMALLINT(5), SQL_DATETIME_SUB SMALLINT(5) NULL, NUM_PREC_RADIX INTEGER(10) NULL, INTERVAL_PRECISION SMALLINT(5) NULL


### PASS `stmtattr.query-timeout`

A query timeout is substituted with zero (no timeout), as 01S02, and reads back as 0.

Calls: SQLSetStmtAttrW(0,30) -> SQL_SUCCESS_WITH_INFO; SQLGetStmtAttrW(0) -> SQL_SUCCESS

Columns: readback

```text
0
```
- SQLSetStmtAttrW(0,30): `01S02` Query timeout substituted with zero (no timeout)

### PASS `stmtattr.max-rows`

SQL_ATTR_MAX_ROWS is honoured: the cursor stops after two rows.

```sql
SELECT CUST_ID FROM customers ORDER BY CUST_ID
```
Calls: SQLSetStmtAttrW(1,2) -> SQL_SUCCESS; SQLGetStmtAttrW(1) -> SQL_SUCCESS; SQLExecDirectW -> SQL_SUCCESS_WITH_INFO; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS

Columns: CUST_ID BIGINT(10)

```text
1
2
```
- SQLExecDirectW: `01000` SQLSEL: ORDER BY CUST_ID ASC -- materialized sort over 4 matching row(s).

### PASS `stmtattr.scrollable-refused`

A scrollable cursor is refused, not accepted and ignored.

Calls: SQLSetStmtAttrW(-1,1) -> SQL_ERROR; SQLGetStmtAttrW(-1) -> SQL_SUCCESS

Columns: readback

```text
0
```
- SQLSetStmtAttrW(-1,1): `HYC00` Scrollable cursors are unsupported

### PASS `select.not-comparison`

NOT binds below a comparison: NOT STATE = WA is NOT (STATE = WA). It used to compare (NOT STATE) with WA and match no row, silently.

```sql
SELECT CUST_ID FROM customers WHERE NOT STATE = 'WA' ORDER BY CUST_ID
```
Calls: SQLExecDirectW -> SQL_SUCCESS_WITH_INFO; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS

Columns: CUST_ID BIGINT(10)

```text
2
3
```
- SQLExecDirectW: `01000` SQLSEL: ORDER BY CUST_ID ASC -- materialized sort over 2 matching row(s).

### PASS `select.not-is-null`

NOT STATE IS NULL is NOT (STATE IS NULL).

```sql
SELECT CUST_ID FROM customers WHERE NOT STATE IS NULL
```
Calls: SQLExecDirectW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS; SQLFetch#3 -> SQL_SUCCESS; SQLFetch#4 -> SQL_SUCCESS

Columns: CUST_ID BIGINT(10)

```text
1
2
3
4
```

### PASS `client.powerquery-filter`

The exact SQL Excel Power Query sent for a navigator filter (driver trace, 2026-12-03): line breaks, a bound WCHAR and AND NOT ... IS NULL.

```sql
select CUST_ID,
    NAME,
    STATE,
    CREDIT
from customers
where STATE = ? and not STATE is null
```
Calls: SQLPrepareW -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,wchar) -> SQL_SUCCESS; SQLExecute -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS

Columns: CUST_ID BIGINT(10), NAME CHAR(24), STATE CHAR(2), CREDIT DECIMAL(12,2)

```text
1 | Alpha Robotics | WA | 75000.00
4 | Dynatek Marine | WA | 40000.00
```

### PASS `functions.truthful`

Lists what the Driver Manager reports as supported; recorded for comparison, compared by the catalog probes below.

Calls: SQLGetFunctions(SQLExecDirect) -> SQL_SUCCESS; SQLGetFunctions(SQLPrepare) -> SQL_SUCCESS; SQLGetFunctions(SQLBindParameter) -> SQL_SUCCESS; SQLGetFunctions(SQLColAttribute) -> SQL_SUCCESS; SQLGetFunctions(SQLTables) -> SQL_SUCCESS; SQLGetFunctions(SQLColumns) -> SQL_SUCCESS; SQLGetFunctions(SQLPrimaryKeys) -> SQL_SUCCESS; SQLGetFunctions(SQLExtendedFetch) -> SQL_SUCCESS; ... (9 calls)

Columns: function, supported

```text
SQLExecDirect | TRUE
SQLPrepare | TRUE
SQLBindParameter | TRUE
SQLColAttribute | TRUE
SQLTables | TRUE
SQLColumns | TRUE
... (9 rows)
```

### PASS `select.where-order`

WHERE filters, ORDER BY sorts.

```sql
SELECT CUST_ID, NAME, STATE FROM customers WHERE CREDIT > 50000 ORDER BY NAME
```
Calls: SQLExecDirectW -> SQL_SUCCESS_WITH_INFO; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS; SQLFetch#3 -> SQL_SUCCESS

Columns: CUST_ID BIGINT(10), NAME CHAR(24), STATE CHAR(2)

```text
1 | Alpha Robotics | WA
2 | Blue River Pumps | OR
3 | Columbia Process | OR
```
- SQLExecDirectW: `01000` SQLSEL: ORDER BY NAME ASC -- materialized sort over 3 matching row(s).

### PASS `select.order-desc`

Descending numeric sort.

```sql
SELECT NAME FROM customers ORDER BY CREDIT DESC
```
Calls: SQLExecDirectW -> SQL_SUCCESS_WITH_INFO; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS; SQLFetch#3 -> SQL_SUCCESS; SQLFetch#4 -> SQL_SUCCESS

Columns: NAME CHAR(24)

```text
Columbia Process
Alpha Robotics
Blue River Pumps
Dynatek Marine
```
- SQLExecDirectW: `01000` SQLSEL: ORDER BY CREDIT DESC -- materialized sort over 4 matching row(s).

### PASS `select.empty`

An empty result is a result, not an error.

```sql
SELECT NAME FROM customers WHERE CUST_ID = 999
```
Calls: SQLExecDirectW -> SQL_SUCCESS

Columns: NAME CHAR(24)


### PASS `select.info-diagnostic`

The engine explains its plan as 01000 information records.

```sql
SELECT NAME FROM customers ORDER BY NAME
```
Calls: SQLExecDirectW -> SQL_SUCCESS_WITH_INFO; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS; SQLFetch#3 -> SQL_SUCCESS; SQLFetch#4 -> SQL_SUCCESS

Columns: NAME CHAR(24)

```text
Alpha Robotics
Blue River Pumps
Columbia Process
Dynatek Marine
```
- SQLExecDirectW: `01000` SQLSEL: ORDER BY NAME ASC -- materialized sort over 4 matching row(s).

### PASS `join.two-table`

Inner join under the shared reader lock.

```sql
SELECT o.ORDER_ID, c.NAME, o.TOTAL FROM orders o JOIN customers c ON o.CUST_ID = c.CUST_ID ORDER BY o.ORDER_ID
```
Calls: SQLExecDirectW -> SQL_SUCCESS_WITH_INFO; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS; SQLFetch#3 -> SQL_SUCCESS

Columns: ORDER_ID BIGINT(10), NAME CHAR(24), TOTAL DECIMAL(14,2)

```text
101 | Alpha Robotics | 2040.00
102 | Blue River Pumps | 1286.50
103 | Alpha Robotics | 898.25
```
- SQLExecDirectW: `01000` SQLSEL: INNER JOIN read transaction -- table fence (CUSTOMERS -> ORDERS).
- SQLExecDirectW: `01000` SQLSEL: INNER JOIN access path -- nested-loop scan (outer=3 row(s), inner=4 row(s)).

### PASS `join.three-table`

Chained joins.

```sql
SELECT o.ORDER_ID, i.SKU, l.QTY FROM lines l JOIN orders o ON l.ORDER_ID = o.ORDER_ID JOIN items i ON l.ITEM_ID = i.ITEM_ID WHERE o.ORDER_ID = 101
```
Calls: SQLExecDirectW -> SQL_SUCCESS_WITH_INFO; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS

Columns: ORDER_ID BIGINT(10), SKU CHAR(12), QTY INTEGER(10)

```text
101 | PDU-100 | 2
101 | SERV-CAL | 1
```
- SQLExecDirectW: `01000` SQLSEL: multi-join read transaction -- table fence (ITEMS -> LINES -> ORDERS).
- SQLExecDirectW: `01000` SQLSEL: INNER JOIN stage 1 access path -- nested-loop scan (outer=3 row(s), inner=3 row(s), output=3).
- SQLExecDirectW: `01000` SQLSEL: INNER JOIN stage 2 access path -- nested-loop scan (outer=3 row(s), inner=2 row(s), output=3).

### PASS `select.subquery-in`

Uncorrelated IN subquery.

```sql
SELECT NAME FROM customers WHERE CUST_ID IN (SELECT CUST_ID FROM orders)
```
Calls: SQLExecDirectW -> SQL_SUCCESS_WITH_INFO; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS

Columns: NAME CHAR(24)

```text
Alpha Robotics
Blue River Pumps
```
- SQLExecDirectW: `01000` SQLSEL: subquery evaluation count -- correlated=0, uncorrelated=1.

### PASS `select.null-vs-blank`

A stored NULL reads as NULL; a blank reads as empty text.

```sql
SELECT ID, LABEL FROM nulls ORDER BY ID
```
Calls: SQLExecDirectW -> SQL_SUCCESS_WITH_INFO; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS; SQLFetch#3 -> SQL_SUCCESS

Columns: ID BIGINT(18), LABEL CHAR(12) NULL

```text
1 | abcdef
2 | NULL
4294967296 | 
```
- SQLExecDirectW: `01000` SQLSEL: ORDER BY ID ASC -- materialized sort over 3 matching row(s).

### PASS `select.bigint-above-32bit`

Integers above 32-bit range survive as SQL_C_SBIGINT.

```sql
SELECT ID FROM nulls WHERE ID > 100
```
Calls: SQLExecDirectW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: ID BIGINT(18)

```text
4294967296
```

### PASS `type.decimal`

N(20,4) keeps every digit.

```sql
SELECT AMOUNT FROM t_decimal
```
Calls: SQLExecDirectW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: AMOUNT DECIMAL(20,4)

```text
12345678901234.5678
```

### PASS `type.date-struct`

D read as SQL_C_TYPE_DATE.

```sql
SELECT DAY FROM t_date
```
Calls: SQLExecDirectW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: DAY DATE(10)

```text
2024-02-29
```

### PASS `type.date-as-text`

D read as text follows the ODBC date literal form.

```sql
SELECT DAY FROM t_date
```
Calls: SQLExecDirectW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: DAY DATE(10)

```text
2024-02-29
```

### PASS `type.date-blank-default`

D1 blank policy default: a blank date fails the fetch with 22007.

```sql
SELECT DAY FROM t_date_blank
```
Calls: SQLExecDirectW -> SQL_SUCCESS; SQLFetch#1 -> SQL_ERROR

Columns: DAY DATE(10)

- SQLFetch#1: `22007` Blank date/logical is not NULL; explicit blank policy required

### PASS `type.numeric-blank-null`

Owner ruling 2026-12-05: a blank N or F reads as NULL under the default policy, unlike D1 blank D/L. Was empty text, and 22018 as a number.

```sql
SELECT QTY, RATE, SMALL, RATIO FROM t_numeric_blank ORDER BY ID
```
Calls: SQLExecDirectW -> SQL_SUCCESS_WITH_INFO; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS

Columns: QTY DECIMAL(20), RATE DECIMAL(10,2), SMALL SMALLINT(5), RATIO DOUBLE(15,3)

```text
NULL | NULL | NULL | NULL
7 | 1.50 | 3 | 2.500
```
- SQLExecDirectW: `01000` SQLSEL: ORDER BY ID ASC -- materialized sort over 2 matching row(s).

### PASS `type.numeric-blank-as-number`

A blank N read as SQL_C_SBIGINT is NULL, not 22018 and not zero.

```sql
SELECT QTY FROM t_numeric_blank ORDER BY ID
```
Calls: SQLExecDirectW -> SQL_SUCCESS_WITH_INFO; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS

Columns: QTY DECIMAL(20)

```text
NULL
7
```
- SQLExecDirectW: `01000` SQLSEL: ORDER BY ID ASC -- materialized sort over 2 matching row(s).

### PASS `type.numeric-blank-where`

The read rule changes what a client sees, not SQLSEL filtering: the blank row is not greater than zero.

```sql
SELECT ID FROM t_numeric_blank WHERE QTY > 0
```
Calls: SQLExecDirectW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: ID SMALLINT(5)

```text
2
```

### PASS `type.logical-bit`

L read as SQL_C_BIT.

```sql
SELECT FLAG FROM t_logical ORDER BY ID
```
Calls: SQLExecDirectW -> SQL_SUCCESS_WITH_INFO; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS

Columns: FLAG BIT(1)

```text
1
0
```
- SQLExecDirectW: `01000` SQLSEL: ORDER BY ID ASC -- materialized sort over 2 matching row(s).

### PASS `type.logical-as-text`

L read as text follows the ODBC bit form.

```sql
SELECT FLAG FROM t_logical ORDER BY ID
```
Calls: SQLExecDirectW -> SQL_SUCCESS_WITH_INFO; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS

Columns: FLAG BIT(1)

```text
1
0
```
- SQLExecDirectW: `01000` SQLSEL: ORDER BY ID ASC -- materialized sort over 2 matching row(s).

### PASS `type.integer`

I (4-byte binary integer).

```sql
SELECT QTY FROM t_integer
```
Calls: SQLExecDirectW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: QTY INTEGER(10)

```text
42
```

### PASS `type.currency`

Y (currency, 4 implied decimals).

```sql
SELECT PRICE FROM t_currency
```
Calls: SQLExecDirectW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: PRICE DECIMAL(19,4)

```text
1234.5678
```

### PASS `type.float`

F (character float).

```sql
SELECT RATIO FROM t_float
```
Calls: SQLExecDirectW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: RATIO DOUBLE(15,3)

```text
2.500
```

### PASS `type.double`

B (binary double).

```sql
SELECT VALUE FROM t_double
```
Calls: SQLExecDirectW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: VALUE DOUBLE(15,4)

```text
3.1416
```

### PASS `type.memo`

M (memo) column readable.

```sql
SELECT ID, NOTES FROM t_memo
```
Calls: SQLExecDirectW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: ID SMALLINT(5), NOTES LONGVARCHAR(2147483647)

```text
1 | memo text
```

### PASS `type.memo-not-selected`

An unselected memo column does not block the other columns.

```sql
SELECT ID, NAME FROM t_memo_side
```
Calls: SQLExecDirectW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: ID SMALLINT(5), NAME CHAR(10)

```text
1 | visible
```

### PASS `type.memo-long`

Real DTX text is reconstructed through partial chunks, remaining-byte indicators, final SUCCESS and terminal NO_DATA.

```sql
SELECT NOTES FROM t_memo_long
```
Calls: SQLExecDirectW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; SQLGetData memo chunk -> SQL_SUCCESS_WITH_INFO; SQLGetData memo chunk -> SQL_SUCCESS_WITH_INFO; SQLGetData memo chunk -> SQL_SUCCESS_WITH_INFO; SQLGetData memo chunk -> SQL_SUCCESS_WITH_INFO; SQLGetData memo chunk -> SQL_SUCCESS_WITH_INFO; SQLGetData memo chunk -> SQL_SUCCESS_WITH_INFO; ... (160 calls)

Columns: NOTES LONGVARCHAR(2147483647)

```text
memo chunks verified: 10008
```
- SQLGetData memo chunk: `01004` String data right truncated
- SQLGetData memo chunk: `01004` String data right truncated
- SQLGetData memo chunk: `01004` String data right truncated
- SQLGetData memo chunk: `01004` String data right truncated
- SQLGetData memo chunk: `01004` String data right truncated
- SQLGetData memo chunk: `01004` String data right truncated

### PASS `type.blob-long`

D7: a binary memo (descriptor flag 0x04, DTX Binary object) is read as SQL_C_BINARY in partial chunks with NUL bytes intact, then SUCCESS and NO_DATA.

```sql
SELECT NOTES FROM t_blob
```
Calls: SQLExecDirectW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; SQLGetData blob chunk -> SQL_SUCCESS_WITH_INFO; SQLGetData blob chunk -> SQL_SUCCESS_WITH_INFO; SQLGetData blob chunk -> SQL_SUCCESS_WITH_INFO; SQLGetData blob chunk -> SQL_SUCCESS_WITH_INFO; SQLGetData blob chunk -> SQL_SUCCESS_WITH_INFO; SQLGetData blob chunk -> SQL_SUCCESS_WITH_INFO; ... (13 calls)

Columns: NOTES LONGVARBINARY(2147483647)

```text
blob chunks verified: 1000
```
- SQLGetData blob chunk: `01004` Binary data right truncated
- SQLGetData blob chunk: `01004` Binary data right truncated
- SQLGetData blob chunk: `01004` Binary data right truncated
- SQLGetData blob chunk: `01004` Binary data right truncated
- SQLGetData blob chunk: `01004` Binary data right truncated
- SQLGetData blob chunk: `01004` Binary data right truncated

### PASS `type.blob-hex`

D7: a binary memo read as character data is hex, two characters per byte (the standard ODBC binary-to-char conversion).

```sql
SELECT ID, NOTES FROM t_blob_small
```
Calls: SQLExecDirectW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: ID SMALLINT(5), NOTES LONGVARBINARY(2147483647)

```text
1 | 0001ABFF
```

### PASS `type.blob-describe`

D7: SQLDescribeCol reports a binary memo as SQL_LONGVARBINARY (-4).

```sql
SELECT NOTES FROM t_blob_small
```
Calls: SQLExecDirectW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: NOTES LONGVARBINARY(2147483647)

```text
0001ABFF
```

### PASS `type.general-not-selected`

D7: an unselected General (G) column does not block its table.

```sql
SELECT ID FROM t_general
```
Calls: SQLExecDirectW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: ID SMALLINT(5)

```text
1
```

### PASS `type.general-selected`

D7 scope (ODBC-018): no flavour creates G and x64 has no G storage, so a selected General column is refused with 0A000, not guessed.

```sql
SELECT PIC FROM t_general
```
Calls: SQLExecDirectW -> SQL_ERROR

- SQLExecDirectW: `0A000` General field storage has no x64 decoder

### PASS `type.join-unused-undecodable`

D7: a JOIN source field the query never names (T, no ODBC decoder yet) does not block the JOIN.

```sql
SELECT a.ID, b.NAME FROM t_stamp a JOIN t_stamp b ON a.ID=b.ID ORDER BY a.ID
```
Calls: SQLExecDirectW -> SQL_SUCCESS_WITH_INFO; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS

Columns: ID SMALLINT(5), NAME CHAR(10)

```text
1 | first
2 | second
```
- SQLExecDirectW: `01000` SQLSEL: INNER JOIN read transaction -- table fence (T_STAMP -> T_STAMP).
- SQLExecDirectW: `01000` SQLSEL: INNER JOIN access path -- nested-loop scan (outer=2 row(s), inner=2 row(s)).

### PASS `type.join-selected-undecodable`

D7: the same field, once named, is still refused with 0A000; pruning never hides a real refusal.

```sql
SELECT a.STAMP FROM t_stamp a JOIN t_stamp b ON a.ID=b.ID
```
Calls: SQLExecDirectW -> SQL_ERROR

- SQLExecDirectW: `0A000` Field needs a lossless session-owned ODBC decoder

### PASS `prepare.repeat`

Prepare once, execute three times, same rows each time.

```sql
SELECT ORDER_ID FROM orders WHERE TOTAL > 1000
```
Calls: SQLPrepareW -> SQL_SUCCESS; SQLExecute#1 -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS; SQLExecute#2 -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS; SQLExecute#3 -> SQL_SUCCESS; ... (10 calls)

Columns: ORDER_ID BIGINT(10)

```text
101
102
```

### PASS `prepare.parameter-marker`

A ? parameter marker prepares, binds an integer and executes.

```sql
SELECT ORDER_ID FROM orders WHERE CUST_ID = ? ORDER BY ORDER_ID
```
Calls: SQLPrepareW -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,int) -> SQL_SUCCESS; SQLExecute -> SQL_SUCCESS_WITH_INFO; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS

Columns: ORDER_ID BIGINT(10)

```text
101
103
```
- SQLExecute: `01000` SQLSEL: ORDER BY ORDER_ID ASC -- materialized sort over 2 matching row(s).

### PASS `params.two-markers`

Markers bind in order; a DECIMAL travels as text and keeps its digits.

```sql
SELECT ORDER_ID FROM orders WHERE CUST_ID = ? AND TOTAL > ?
```
Calls: SQLPrepareW -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (2); SQLBindParameter(1,int) -> SQL_SUCCESS; SQLBindParameter(2,decimal) -> SQL_SUCCESS; SQLExecute -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: ORDER_ID BIGINT(10)

```text
101
```

### PASS `params.null`

A NULL parameter compares as SQL NULL: it matches nothing, not even the stored NULL.

```sql
SELECT ID FROM nulls WHERE LABEL = ?
```
Calls: SQLPrepareW -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,null) -> SQL_SUCCESS; SQLExecute -> SQL_SUCCESS

Columns: ID BIGINT(18)


### PASS `params.type-mismatch`

Text that is not a number, bound to an INTEGER parameter, is refused with 22018.

```sql
SELECT NAME FROM customers WHERE CUST_ID = ?
```
Calls: SQLPrepareW -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,charint) -> SQL_SUCCESS; SQLExecute -> SQL_ERROR

- SQLExecute: `22018` Value is not a number (parameter 1)

### PASS `params.unbound`

Executing with a marker left unbound is 07002.

```sql
SELECT NAME FROM customers WHERE CUST_ID = ? AND STATE = ?
```
Calls: SQLPrepareW -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (2); SQLBindParameter(1,int) -> SQL_SUCCESS; SQLExecute -> SQL_ERROR

- SQLExecute: `07002` Parameter 2 is not bound

### PASS `params.injection-quote`

A value carrying quotes and OR stays one literal: no row is named that.

```sql
SELECT CUST_ID FROM customers WHERE NAME = ?
```
Calls: SQLPrepareW -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,char) -> SQL_SUCCESS; SQLExecute -> SQL_SUCCESS

Columns: CUST_ID BIGINT(10)


### PASS `params.injection-backslash`

A backslash-quote value (the two SQLsel scanners disagree on backslash) stays one literal.

```sql
SELECT CUST_ID FROM customers WHERE NAME = ?
```
Calls: SQLPrepareW -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,char) -> SQL_SUCCESS; SQLExecute -> SQL_SUCCESS

Columns: CUST_ID BIGINT(10)


### PASS `params.marker-in-string`

A ? inside a string literal is text, not a marker.

```sql
SELECT CUST_ID FROM customers WHERE NAME = 'a?b' OR CUST_ID = ?
```
Calls: SQLPrepareW -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,int) -> SQL_SUCCESS; SQLExecute -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: CUST_ID BIGINT(10)

```text
2
```

### PASS `params.apostrophe-match`

A value containing an apostrophe matches the stored text exactly.

```sql
SELECT ID FROM t_text WHERE NAME = ?
```
Calls: SQLPrepareW -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,char) -> SQL_SUCCESS; SQLExecute -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: ID SMALLINT(5)

```text
1
```

### PASS `params.backslash-match`

A value containing a backslash matches the stored text exactly.

```sql
SELECT ID FROM t_text WHERE NAME = ?
```
Calls: SQLPrepareW -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,char) -> SQL_SUCCESS; SQLExecute -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: ID SMALLINT(5)

```text
2
```

### PASS `params.wchar`

SQL_C_WCHAR text binds (ASCII in this slice).

```sql
SELECT ID FROM t_text WHERE NAME = ?
```
Calls: SQLPrepareW -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,wchar) -> SQL_SUCCESS; SQLExecute -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: ID SMALLINT(5)

```text
3
```

### PASS `params.date`

SQL_C_TYPE_DATE binds to a D field.

```sql
SELECT ID FROM t_date WHERE DAY = ?
```
Calls: SQLPrepareW -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,date) -> SQL_SUCCESS; SQLExecute -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: ID SMALLINT(5)

```text
1
```

### PASS `params.bit`

SQL_C_BIT binds to an L field.

```sql
SELECT ID FROM t_logical WHERE FLAG = ?
```
Calls: SQLPrepareW -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,bit) -> SQL_SUCCESS; SQLExecute -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: ID SMALLINT(5)

```text
1
```

### PASS `params.negative-double`

A negative value cannot fuse with the minus before it: 0 - (-1.5) is 1.5, and every CREDIT exceeds it.

```sql
SELECT CUST_ID FROM customers WHERE CREDIT > 0 - ?
```
Calls: SQLPrepareW -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,double) -> SQL_SUCCESS; SQLExecute -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS; SQLFetch#3 -> SQL_SUCCESS; SQLFetch#4 -> SQL_SUCCESS

Columns: CUST_ID BIGINT(10)

```text
1
2
3
4
```

### PASS `prepare.dml-refused`

DML prepares since WM-7, but on a read-only connection (the default) its execution is refused 25006 (OW2).

```sql
DELETE FROM orders WHERE ORDER_ID = 101
```
Calls: SQLPrepareW -> SQL_SUCCESS; SQLExecute#1 -> SQL_ERROR

- SQLExecute#1: `25006` The connection is read-only; ACCESS=READWRITE in the connection string allows writes

### PASS `guard.insert`

INSERT refused 25006 on a read-only connection (OW2).

```sql
INSERT INTO customers (CUST_ID) VALUES (9)
```
Calls: SQLExecDirectW -> SQL_ERROR

- SQLExecDirectW: `25006` The connection is read-only; ACCESS=READWRITE in the connection string allows writes

### PASS `guard.update`

UPDATE refused 25006 on a read-only connection (OW2).

```sql
UPDATE customers SET CREDIT = 0
```
Calls: SQLExecDirectW -> SQL_ERROR

- SQLExecDirectW: `25006` The connection is read-only; ACCESS=READWRITE in the connection string allows writes

### PASS `guard.delete`

DELETE refused 25006 on a read-only connection (OW2).

```sql
DELETE FROM customers WHERE CUST_ID = 1
```
Calls: SQLExecDirectW -> SQL_ERROR

- SQLExecDirectW: `25006` The connection is read-only; ACCESS=READWRITE in the connection string allows writes

### PASS `guard.stacked`

A second, stacked statement is never executed.

```sql
SELECT CUST_ID FROM customers; DELETE FROM customers
```
Calls: SQLExecDirectW -> SQL_ERROR

- SQLExecDirectW: `42000` SQLSEL: expected <table> [AS] <alias>.

### PASS `write.readonly-default`

Without ACCESS=READWRITE a connection is read-only: DML is refused 25006 (OW2) and no byte changes.

Calls: SQLExecDirectW#1 -> SQL_ERROR

- SQLExecDirectW#1: `25006` The connection is read-only; ACCESS=READWRITE in the connection string allows writes

### PASS `write.access-readwrite`

ACCESS=READWRITE opts the connection in: SQL_DATA_SOURCE_READ_ONLY answers N for it.

Calls: SQLGetInfoW(25) -> SQL_SUCCESS

Columns: value

```text
N
```

### PASS `write.access-attr-substituted`

SQL_ATTR_ACCESS_MODE = READ_WRITE on a connection opened without ACCESS=READWRITE is substituted (01S02); the connection string decides.

Calls: SQLSetConnectAttrW(101,0) -> SQL_SUCCESS_WITH_INFO

- SQLSetConnectAttrW(101,0): `01S02` Access mode substituted with read-only; ACCESS=READWRITE in the connection string allows writes

### PASS `write.access-attr-tightened`

A read-write connection the client set to SQL_MODE_READ_ONLY refuses DML 25006.

Calls: SQLSetConnectAttrW(101,1) -> SQL_SUCCESS; SQLExecDirectW#2 -> SQL_ERROR

- SQLExecDirectW#2: `25006` The connection is read-only; ACCESS=READWRITE in the connection string allows writes

### PASS `write.insert`

An autocommit INSERT reports SQLRowCount 1 and a second connection sees the row at once.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; files changed: customers.dbf

Columns: CUST_ID BIGINT(10), NAME CHAR(24)

```text
5 | Echo Labs
```

### PASS `write.insert-prepared`

A prepared INSERT with bound parameters writes the bound values.

Calls: SQLPrepareW#1 -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (2); SQLBindParameter(1,int) -> SQL_SUCCESS; SQLBindParameter(2,char) -> SQL_SUCCESS; SQLExecute#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; ... (10 calls)

Columns: CUST_ID BIGINT(10), NAME CHAR(24)

```text
8 | Eight
```

### PASS `write.update-param`

A parameterized UPDATE reports the exact rows it changed (two OR customers).

Calls: SQLPrepareW#1 -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (2); SQLBindParameter(1,decimal) -> SQL_SUCCESS; SQLBindParameter(2,char) -> SQL_SUCCESS; SQLExecute#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (2); side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; ... (11 calls)

Columns: CUST_ID BIGINT(10)

```text
2
3
```

### PASS `write.delete-param`

A parameterized DELETE reports 1, and the row is gone for another connection.

Calls: SQLPrepareW#1 -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,int) -> SQL_SUCCESS; SQLExecute#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; ... (11 calls)

Columns: CUST_ID BIGINT(10)

```text
1
2
3
```

### PASS `write.multi-row-values`

A multi-row VALUES list reports its full row count.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (3); side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS; SQLFetch#3 -> SQL_SUCCESS; SQLFetch#4 -> SQL_SUCCESS; ... (12 calls)

Columns: CUST_ID BIGINT(10)

```text
1
2
3
4
5
6
```

### PASS `write.second-statement`

A second statement on the same connection sees the first one autocommitted.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); SQLExecDirectW#2 -> SQL_SUCCESS; SQLRowCount#2 -> SQL_SUCCESS (1); side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; files changed: customers.dbf

Columns: NAME CHAR(24)

```text
Fifth
```

### PASS `write.no-where`

UPDATE without WHERE is refused 0A000 (D4).

Calls: SQLExecDirectW#1 -> SQL_ERROR

- SQLExecDirectW#1: `0A000` SQLSEL: UPDATE requires SET assignments and an explicit WHERE predicate.

### PASS `write.rowcount-zero`

An UPDATE that matches nothing succeeds with SQLRowCount 0 and changes no byte.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (0)


### PASS `write.stacked`

One statement per call: a stacked second statement refuses the whole call.

Calls: SQLExecDirectW#1 -> SQL_ERROR

- SQLExecDirectW#1: `0A000` One statement per call

### PASS `write.null-nullable`

NULL into a declared-NULL field is stored NULL.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; files changed: nulls.dbf

Columns: ID BIGINT(18), LABEL CHAR(12) NULL

```text
5 | NULL
```

### PASS `write.null-not-nullable`

NULL into a field not declared NULL is refused 23000.

Calls: SQLExecDirectW#1 -> SQL_ERROR

- SQLExecDirectW#1: `23000` SQLSEL: INSERT refused -- ID: NULL cannot be stored in a field not declared NULL.

### PASS `write.empty-string-c`

An empty string into C stores blank, not NULL (R3).

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; files changed: customers.dbf

Columns: CUST_ID BIGINT(10), NAME CHAR(24)

```text
6 | 
```

### PASS `write.empty-numeric`

An empty string into N is refused 22018; a blank number is written only by omitting the column.

Calls: SQLExecDirectW#1 -> SQL_ERROR

- SQLExecDirectW#1: `22018` SQLSEL: INSERT refused -- CREDIT: invalid numeric for field.

### PASS `write.overwide`

Text wider than the field is refused 22001, never truncated.

Calls: SQLExecDirectW#1 -> SQL_ERROR

- SQLExecDirectW#1: `22001` SQLSEL: INSERT refused -- value for 'NAME' exceeds its declared width 24.

### PASS `write.overflow`

A number too large for N(12,2) is refused 22003.

Calls: SQLExecDirectW#1 -> SQL_ERROR

- SQLExecDirectW#1: `22003` SQLSEL: INSERT refused -- CREDIT: invalid numeric for field.

### PASS `write.decimals-over`

More decimals than N(12,2) holds is refused 22003 and the row is unchanged: the shared type gate refuses it, as REPLACE does. Not rounded with 01S07 (s9 had proposed that).

Calls: SQLExecDirectW#1 -> SQL_ERROR; side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: CREDIT DECIMAL(12,2)

```text
75000.00
```
- SQLExecDirectW#1: `22003` SQLSEL: UPDATE refused -- CREDIT: invalid numeric for field.

### PASS `write.empty-date`

Owner ruling 2026-12-05: an empty string into a D field is refused 22007 over ODBC, the mirror of the read side (D1 refuses a blank date 22007). A blank date is written only by omitting the column. The CLI keeps storing a blank date (WM-3e-2a).

Calls: SQLExecDirectW#1 -> SQL_ERROR

- SQLExecDirectW#1: `22007` SQLSEL: INSERT refused -- DAY: an empty value is not a date; a blank date is written by omitting the column.

### PASS `write.empty-date-param`

Owner ruling 2026-12-05: an empty string bound as a parameter into a D field is refused 22007, like the literal.

Calls: SQLPrepareW#1 -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,wchar) -> SQL_SUCCESS; SQLExecute#1 -> SQL_ERROR

- SQLExecute#1: `22007` SQLSEL: INSERT refused -- DAY: an empty value is not a date; a blank date is written by omitting the column.

### PASS `write.empty-date-omitted`

Owner ruling 2026-12-05: omitting a D column is the way to write a blank date over ODBC.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; files changed: t_date.dbf

Columns: ID SMALLINT(5)

```text
2
```

### PASS `write.iso-date`

ISO YYYY-MM-DD into a D field is stored and reads back as a date.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; files changed: t_date.dbf

Columns: ID SMALLINT(5), DAY DATE(10)

```text
3 | 2024-01-15
```

### PASS `write.iso-datetime`

An ISO datetime with an offset into a T field is accepted (converted to UTC, s15.2). A T field cannot yet be read back over ODBC (0A000, no decoder), so this checks the write only.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_ERROR; files changed: t_stamp.dbf

- side SQLExecDirectW (check): `0A000` Field needs a lossless session-owned ODBC decoder

### PASS `write.foreign-format-dbase`

A dBASE table is read-only over ODBC (OW10): 0A000, no byte changed.

Calls: SQLExecDirectW#1 -> SQL_ERROR

- SQLExecDirectW#1: `0A000` Table t_dbase is not an x64 table; dBASE, FoxPro and VFP tables are read-only over ODBC

### PASS `write.foreign-format-vfp`

A VFP table is read-only over ODBC (OW10): 0A000, no byte changed.

Calls: SQLExecDirectW#1 -> SQL_ERROR

- SQLExecDirectW#1: `0A000` Table t_vfp is not an x64 table; dBASE, FoxPro and VFP tables are read-only over ODBC

### PASS `write.memo`

WM-10: UPDATE of a memo appends a new object (copy-on-write); the old object is still in the store byte for byte. Until WM-10 this was refused 0A000.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; census: objects before 1, after 2, kept intact 1, new 1; census:   new id 2 at 4176: text 3 B, prev 1, live; census:   header next_id: 2 -> 3; ... (12 calls)

Columns: ID SMALLINT(5), NOTES LONGVARCHAR(2147483647)

```text
1 | new
```

### PASS `write.memo-insert`

WM-10: INSERT with a memo value appends one object and the row names it.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; census: objects before 1, after 2, kept intact 1, new 1; census:   new id 2 at 4176: text 11 B, prev 0, live; census:   header next_id: 2 -> 3; ... (12 calls)

Columns: ID SMALLINT(5), NOTES LONGVARCHAR(2147483647)

```text
2 | second memo
```

### PASS `write.memo-param`

WM-10: a bound parameter writes a memo like a literal does.

Calls: SQLPrepareW#1 -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,wchar) -> SQL_SUCCESS; SQLExecute#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; ... (15 calls)

Columns: ID SMALLINT(5), NOTES LONGVARCHAR(2147483647)

```text
1 | from a parameter
```

### PASS `write.memo-long-param`

WM-10: a 20,000-character value bound as SQL_WLONGVARCHAR in one buffer is written as one new memo object. Data-at-execution (SQLPutData) is still refused HYC00.

Calls: SQLPrepareW#1 -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,wlong) -> SQL_SUCCESS; SQLExecute#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; ... (16 calls)

Columns: ID SMALLINT(5), NOTES LONGVARCHAR(2147483647)

```text
1 | 012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234
```
- SQLGetData(col2,WCHAR): `01004` String data right truncated

### PASS `write.memo-rollback`

WM-10: a rolled-back memo write leaves the row on its old object; the new object stays in the store as an orphan (as a CLI ROLLBACK leaves one), never a loss.

Calls: SQLSetConnectAttrW(102,0) -> SQL_SUCCESS; SQLExecDirectW#2 -> SQL_SUCCESS; SQLRowCount#2 -> SQL_SUCCESS (1); SQLEndTran(ROLLBACK)#3 -> SQL_SUCCESS; side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; census: objects before 1, after 2, kept intact 1, new 1; ... (14 calls)

Columns: ID SMALLINT(5), NOTES LONGVARCHAR(2147483647)

```text
1 | memo text
```

### PASS `write.memo-container-value`

WM-10: a value that is an engine container header is refused 0A000 and nothing is written: containers belong to the catalog that owns them.

Calls: SQLExecDirectW#1 -> SQL_ERROR

- SQLExecDirectW#1: `0A000` SQLSEL: UPDATE refused -- NOTES: the value is an engine container (MiniDB or workspace snapshot); SQL does not write containers -- use the CLI command that owns it.

### PASS `write.memo-container-row`

WM-10: a row whose memo holds a MiniDB is not replaced by SQL (0A000), so the container is never detached; reading it is unchanged.

Calls: SQLExecDirectW#1 -> SQL_ERROR; side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: ID SMALLINT(5)

```text
1
```
- SQLExecDirectW#1: `0A000` SQLSEL: UPDATE refused -- NOTES: record 1 holds an engine container (MiniDB or workspace snapshot); SQL does not replace it -- use the CLI command that owns it.

### PASS `write.memo-binary`

WM-10b: a binary memo is written from a binary parameter only; a text literal is refused 0A000 and nothing is written (SQL text cannot carry its bytes).

Calls: SQLExecDirectW#1 -> SQL_ERROR

- SQLExecDirectW#1: `0A000` SQLSEL: UPDATE refused -- NOTES: a binary memo is written from a binary parameter (SQL_C_BINARY) only; SQL text cannot carry its bytes.

### PASS `write.memo-binary-param`

WM-10b: SQL_C_BINARY into a binary memo appends a new Binary object holding exactly those bytes, NULs included (read back as hex); the old object is kept.

Calls: SQLPrepareW#1 -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,binary) -> SQL_SUCCESS; SQLExecute#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; ... (15 calls)

Columns: ID SMALLINT(5), NOTES LONGVARBINARY(2147483647)

```text
1 | 00FF00AB10
```

### PASS `write.memo-binary-insert-long`

WM-10b: 100,000 bytes bound in one buffer go into one Binary object; they never pass through the SQL text.

Calls: SQLPrepareW#1 -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,binlong) -> SQL_SUCCESS; SQLExecute#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; ... (15 calls)

Columns: ID SMALLINT(5)

```text
2
```

### PASS `write.memo-dae-binary`

WM-10b: data-at-execution. SQLExecute returns SQL_NEED_DATA, SQLParamData names the parameter, 13 SQLPutData pieces send 50,000 bytes, and the last SQLParamData runs the UPDATE.

Calls: SQLPrepareW#1 -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,dae-binary) -> SQL_SUCCESS; SQLExecute#1 -> SQL_NEED_DATA; SQLParamData -> SQL_NEED_DATA (token 1000); SQLParamData (runs the statement) -> SQL_SUCCESS; SQLPutData pieces: 13; SQLRowCount#1 -> SQL_SUCCESS (1); ... (18 calls)

Columns: ID SMALLINT(5)

```text
1
```

### PASS `write.memo-dae-text`

WM-10b: a 30,000-character text memo sent with SQLPutData in 1,000-character pieces is one new text object.

Calls: SQLPrepareW#1 -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,dae-wchar) -> SQL_SUCCESS; SQLExecute#1 -> SQL_NEED_DATA; SQLParamData -> SQL_NEED_DATA (token 1000); SQLParamData (runs the statement) -> SQL_SUCCESS; SQLPutData pieces: 30; SQLRowCount#1 -> SQL_SUCCESS (1); ... (18 calls)

Columns: ID SMALLINT(5)

```text
1
```

### PASS `write.memo-binary-into-text`

WM-10b: a binary parameter is stored only as the whole value of a binary memo column; into a text memo it is refused 0A000.

Calls: SQLPrepareW#1 -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,binary) -> SQL_SUCCESS; SQLExecute#1 -> SQL_ERROR

- SQLExecute#1: `0A000` SQLSEL: UPDATE refused -- NOTES: a binary parameter is stored only as the whole value of a binary memo column.

### PASS `write.memo-binary-in-where`

WM-10b: a binary parameter in a WHERE clause is refused 07006 before anything runs: a comparison would not refuse it, so it could only be wrong.

Calls: SQLPrepareW#1 -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,binary) -> SQL_SUCCESS; SQLExecute#1 -> SQL_ERROR

- SQLExecute#1: `07006` A binary parameter is accepted only as a value INSERT or UPDATE stores (parameter 1)

### PASS `crash.memo-after-decision`

WM-10: a process dies after the commit decision, before the row is written. The memo object was synced before the decision, so the next connection replays the row and its memo reads back.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (-1); SQLFetch#1 -> SQL_SUCCESS; side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; census: objects before 1, after 2, kept intact 1, new 1; census:   new id 2 at 4176: text 18 B, prev 1, live; ... (13 calls)

Columns: ID SMALLINT(5), NOTES LONGVARCHAR(2147483647)

```text
1 | survived the crash
```

### PASS `write.memo-row-delete`

DELETE of a row with a memo is allowed (OW8): it is logical and leaves the memo.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; files changed: t_memo.dbf

Columns: ID SMALLINT(5)


### PASS `write.txn-text`

Transaction control is the API (SQLEndTran, SQL_ATTR_AUTOCOMMIT), never SQL text (OW11).

Calls: SQLExecDirectW#1 -> SQL_ERROR

- SQLExecDirectW#1: `0A000` Transaction control is not accepted as SQL text; use SQLEndTran or SQL_ATTR_AUTOCOMMIT

### PASS `write.txn-text-commit`

COMMIT as SQL text is refused 0A000 (OW11).

Calls: SQLExecDirectW#1 -> SQL_ERROR

- SQLExecDirectW#1: `0A000` Transaction control is not accepted as SQL text; use SQLEndTran or SQL_ATTR_AUTOCOMMIT

### PASS `write.network-share`

WM-12 lifted OW12: a data root on a network share is written like a local one; the stale-lock rule is host-aware (AIF-178 F-4). Uses the local admin share. Until WM-12 this was refused HY000.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; files changed: customers.dbf

Columns: CUST_ID BIGINT(10), NAME CHAR(24)

```text
9 | Nine
```

### PASS `txn.commit`

Autocommit off: two INSERTs commit together at SQLEndTran(SQL_COMMIT).

Calls: SQLSetConnectAttrW(102,0) -> SQL_SUCCESS; SQLExecDirectW#2 -> SQL_SUCCESS; SQLRowCount#2 -> SQL_SUCCESS (1); SQLExecDirectW#3 -> SQL_SUCCESS; SQLRowCount#3 -> SQL_SUCCESS (1); SQLEndTran(COMMIT)#4 -> SQL_SUCCESS; side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; ... (15 calls)

Columns: CUST_ID BIGINT(10)

```text
1
2
3
4
5
6
```

### PASS `txn.rollback`

SQLEndTran(SQL_ROLLBACK) leaves every table file byte-identical to before (s10).

Calls: SQLSetConnectAttrW(102,0) -> SQL_SUCCESS; SQLExecDirectW#2 -> SQL_SUCCESS; SQLRowCount#2 -> SQL_SUCCESS (1); SQLExecDirectW#3 -> SQL_SUCCESS; SQLRowCount#3 -> SQL_SUCCESS (1); SQLEndTran(ROLLBACK)#4 -> SQL_SUCCESS; side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; ... (12 calls)

Columns: CUST_ID BIGINT(10)

```text
1
2
3
4
```

### PASS `txn.nothing-open`

SQLEndTran with no transaction open is a successful no-op (ODBC spec).

Calls: SQLSetConnectAttrW(102,0) -> SQL_SUCCESS; SQLEndTran(COMMIT)#2 -> SQL_SUCCESS


### PASS `txn.read-own-writes`

Inside its transaction a connection reads its own staged rows (D3).

Calls: SQLSetConnectAttrW(102,0) -> SQL_SUCCESS; SQLExecDirectW#2 -> SQL_SUCCESS; SQLRowCount#2 -> SQL_SUCCESS (1); SQLExecDirectW#3 -> SQL_SUCCESS; SQLRowCount#3 -> SQL_SUCCESS (-1); SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS; SQLFetch#3 -> SQL_SUCCESS; ... (11 calls)

Columns: CUST_ID BIGINT(10)

```text
1
2
3
4
5
```

### PASS `txn.no-dirty-read`

A second connection does not see rows staged by an open transaction (read committed).

Calls: SQLSetConnectAttrW(102,0) -> SQL_SUCCESS; SQLExecDirectW#2 -> SQL_SUCCESS; SQLRowCount#2 -> SQL_SUCCESS (1); side SQLDriverConnectW#3 -> SQL_SUCCESS; side SQLExecDirectW#3 -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS; SQLFetch#3 -> SQL_SUCCESS; ... (10 calls)

Columns: CUST_ID BIGINT(10)

```text
1
2
3
4
```

### PASS `txn.statement-atomic`

A failed statement has no effect and the transaction goes on (OW6): the overwide INSERT is refused 22001, the other three commit.

Calls: SQLSetConnectAttrW(102,0) -> SQL_SUCCESS; SQLExecDirectW#2 -> SQL_SUCCESS; SQLRowCount#2 -> SQL_SUCCESS (1); SQLExecDirectW#3 -> SQL_SUCCESS; SQLRowCount#3 -> SQL_SUCCESS (1); SQLExecDirectW#4 -> SQL_ERROR; SQLExecDirectW#5 -> SQL_SUCCESS; SQLRowCount#5 -> SQL_SUCCESS (1); ... (19 calls)

Columns: CUST_ID BIGINT(10)

```text
1
2
3
4
5
6
```
- SQLExecDirectW#4: `22001` SQLSEL: INSERT refused -- value for 'NAME' exceeds its declared width 24.

### PASS `txn.multi-table`

One transaction over two tables commits as one group decision.

Calls: SQLSetConnectAttrW(102,0) -> SQL_SUCCESS; SQLExecDirectW#2 -> SQL_SUCCESS; SQLRowCount#2 -> SQL_SUCCESS (1); SQLExecDirectW#3 -> SQL_SUCCESS; SQLRowCount#3 -> SQL_SUCCESS (1); SQLEndTran(COMMIT)#4 -> SQL_SUCCESS; side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS_WITH_INFO; ... (10 calls)

Columns: ORDER_ID BIGINT(10), NAME CHAR(24)

```text
104 | Five
```
- side SQLExecDirectW (check): `01000` SQLSEL: INNER JOIN read transaction -- table fence (CUSTOMERS -> ORDERS).
- side SQLExecDirectW (check): `01000` SQLSEL: INNER JOIN access path -- nested-loop scan (outer=4 row(s), inner=5 row(s)).

### PASS `txn.autocommit-on-commits`

Turning autocommit back on with a transaction open commits it (ODBC spec).

Calls: SQLSetConnectAttrW(102,0) -> SQL_SUCCESS; SQLExecDirectW#2 -> SQL_SUCCESS; SQLRowCount#2 -> SQL_SUCCESS (1); SQLSetConnectAttrW(102,1) -> SQL_SUCCESS; side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS; ... (12 calls)

Columns: CUST_ID BIGINT(10)

```text
1
2
3
4
5
```

### PASS `txn.disconnect-open`

SQLDisconnect with a transaction open is refused 25000 and the connection stays; the harness then rolls back.

Calls: SQLSetConnectAttrW(102,0) -> SQL_SUCCESS; SQLExecDirectW#2 -> SQL_SUCCESS; SQLRowCount#2 -> SQL_SUCCESS (1); SQLDisconnect#3 -> SQL_ERROR

- SQLDisconnect#3: `25000` A transaction is open; commit or roll it back with SQLEndTran before disconnecting

### PASS `txn.isolation-read-committed`

SQL_TXN_READ_COMMITTED is the isolation level offered.

Calls: SQLSetConnectAttrW(108,2) -> SQL_SUCCESS


### PASS `txn.isolation-uncommitted-substituted`

A read-uncommitted request is substituted with read committed (01S02).

Calls: SQLSetConnectAttrW(108,1) -> SQL_SUCCESS_WITH_INFO

- SQLSetConnectAttrW(108,1): `01S02` Isolation substituted with SQL_TXN_READ_COMMITTED

### PASS `txn.isolation-serializable-refused`

Serializable is not offered (HYC00).

Calls: SQLSetConnectAttrW(108,8) -> SQL_ERROR

- SQLSetConnectAttrW(108,8): `HYC00` Only SQL_TXN_READ_COMMITTED is supported

### PASS `txn.info-capable`

SQL_TXN_CAPABLE is SQL_TC_DML (s12.1).

Calls: SQLGetInfoW(46)#1 -> SQL_SUCCESS

Columns: value

```text
1
```

### PASS `txn.info-default-isolation`

SQL_DEFAULT_TXN_ISOLATION is SQL_TXN_READ_COMMITTED (s12.1).

Calls: SQLGetInfoW(26)#1 -> SQL_SUCCESS

Columns: value

```text
2
```

### PASS `txn.info-isolation-option`

SQL_TXN_ISOLATION_OPTION is SQL_TXN_READ_COMMITTED only (s12.1).

Calls: SQLGetInfoW(72)#1 -> SQL_SUCCESS

Columns: value

```text
2
```

### PASS `txn.info-multiple-active`

SQL_MULTIPLE_ACTIVE_TXN is Y: each connection has its own transaction (s12.1).

Calls: SQLGetInfoW(37) -> SQL_SUCCESS

Columns: value

```text
Y
```

### PASS `txn.info-insert-statement`

SQL_INSERT_STATEMENT is SQL_IS_INSERT_LITERALS (s12.1).

Calls: SQLGetInfoW(172)#1 -> SQL_SUCCESS

Columns: value

```text
1
```

### PASS `txn.cursor-preserved`

After SQLEndTran the connection keeps working: statements re-parse and results are materialized (SQL_CB_PRESERVE).

Calls: SQLSetConnectAttrW(102,0) -> SQL_SUCCESS; SQLExecDirectW#2 -> SQL_SUCCESS; SQLRowCount#2 -> SQL_SUCCESS (1); SQLEndTran(COMMIT)#3 -> SQL_SUCCESS; SQLExecDirectW#4 -> SQL_SUCCESS; SQLRowCount#4 -> SQL_SUCCESS (-1); SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS; ... (12 calls)

Columns: CUST_ID BIGINT(10)

```text
1
2
3
4
5
```

### PASS `lock.two-conn-one-process`

A second writer on a table another connection has enlisted is refused 40001; its autocommit statement is rolled back.

Calls: SQLSetConnectAttrW(102,0) -> SQL_SUCCESS; SQLExecDirectW#2 -> SQL_SUCCESS; SQLRowCount#2 -> SQL_SUCCESS (1); side SQLDriverConnectW#3 -> SQL_SUCCESS; side SQLExecDirectW#3 -> SQL_ERROR; SQLEndTran(COMMIT)#4 -> SQL_SUCCESS; files changed: customers.dbf

- side SQLExecDirectW#3: `40001` SQLSEL: INSERT refused -- lock exists.

### PASS `lock.first-writer-untouched`

The refused second writer does not disturb the first: its commit lands, without the refused row.

Calls: SQLSetConnectAttrW(102,0) -> SQL_SUCCESS; SQLExecDirectW#2 -> SQL_SUCCESS; SQLRowCount#2 -> SQL_SUCCESS (1); side SQLDriverConnectW#3 -> SQL_SUCCESS; side SQLExecDirectW#3 -> SQL_ERROR; SQLEndTran(COMMIT)#4 -> SQL_SUCCESS; side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; ... (14 calls)

Columns: CUST_ID BIGINT(10)

```text
1
2
3
4
5
```
- side SQLExecDirectW#3: `40001` SQLSEL: INSERT refused -- lock exists.

### PASS `lock.reader-during-staging`

A reader is admitted while another connection stages (the write-intent lock admits readers) and sees the committed value.

Calls: SQLSetConnectAttrW(102,0) -> SQL_SUCCESS; SQLExecDirectW#2 -> SQL_SUCCESS; SQLRowCount#2 -> SQL_SUCCESS (1); side SQLDriverConnectW#3 -> SQL_SUCCESS; side SQLExecDirectW#3 -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; SQLEndTran(ROLLBACK)#4 -> SQL_SUCCESS

Columns: NAME CHAR(24)

```text
Alpha Robotics
```

### PASS `journal.readonly-refused`

A read-only connection never replays a journal (it writes no table bytes) and never returns pre-commit rows as current: the table is refused HY000. The fixture guard proves it changed nothing.

```sql
SELECT ID, NAME FROM t_recover
```
Calls: SQLExecDirectW -> SQL_ERROR

- SQLExecDirectW: `HY000` Table t_recover has a committed transaction not yet applied; open it once read-write or in the CLI to recover

### PASS `journal.readwrite-recovers`

A read-write connection replays the committed journal before its first read, as the CLI USE does; a read-only connection then reads the committed row.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (-1); SQLFetch#1 -> SQL_SUCCESS; side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; files changed: t_recover.dbf, t_recover.dbf.tbj

Columns: NAME CHAR(10)

```text
after
```

### PASS `journal.recovered-before-write`

Recovery runs before the first write too: the UPDATE finds the replayed value.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); files changed: t_recover.dbf, t_recover.dbf.tbj


### PASS `journal.presumed-abort-readable`

A prepared journal with no decision row is presumed aborted: the table holds committed truth and a read-only connection reads it.

```sql
SELECT NAME FROM t_prepared
```
Calls: SQLExecDirectW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: NAME CHAR(10)

```text
before
```

### PASS `journal.r3-kept-log`

A committed journal this build cannot read is kept, not replayed and not discarded; the read-write connection refuses the table HY000.

Calls: SQLExecDirectW#1 -> SQL_ERROR

- SQLExecDirectW#1: `HY000` Table t_badlog has a committed transaction that could not be applied here; open it in the CLI to see why

### PASS `index.insert-every-tag`

An ODBC INSERT keeps every tag of the bound CNX current, with no active order: the new row sorts into both tags, and the file says so after the connection closes.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); files changed: t_ix.cnx, t_ix.dbf


### PASS `index.update-key`

An UPDATE that moves a key moves the row in that tag and leaves the other tag as it was.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); files changed: t_ix.cnx, t_ix.dbf


### PASS `index.update-other-tag`

Moving the ID key reorders the ID tag; the NAME tag is unchanged.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); files changed: t_ix.cnx, t_ix.dbf


### PASS `index.delete`

A deleted row leaves every tag, as a direct DELETE in the CLI does.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); files changed: t_ix.cnx, t_ix.dbf


### PASS `index.manual-commit`

A manual transaction maintains the index once, at SQLEndTran commit, for every statement in it.

Calls: SQLSetConnectAttrW(102,0) -> SQL_SUCCESS; SQLExecDirectW#2 -> SQL_SUCCESS; SQLRowCount#2 -> SQL_SUCCESS (1); SQLExecDirectW#3 -> SQL_SUCCESS; SQLRowCount#3 -> SQL_SUCCESS (1); SQLEndTran(COMMIT)#4 -> SQL_SUCCESS; files changed: t_ix.cnx, t_ix.dbf


### PASS `index.manual-rollback`

A rolled-back transaction changes neither the table nor its index.

Calls: SQLSetConnectAttrW(102,0) -> SQL_SUCCESS; SQLExecDirectW#2 -> SQL_SUCCESS; SQLRowCount#2 -> SQL_SUCCESS (1); SQLEndTran(ROLLBACK)#3 -> SQL_SUCCESS


### PASS `index.unopenable-refused`

A bound CNX that cannot be opened cannot be maintained; writing past it would leave another process SEEK wrong with no message (F7), so the write is refused and nothing changes.

Calls: SQLExecDirectW#1 -> SQL_ERROR

- SQLExecDirectW#1: `HY000` Table t_ixbad has an index that could not be opened for maintenance (t_ixbad.cnx); rebuild it in the CLI

### PASS `index.lmdb-readable`

The LMDB guard is on writes only: a read-write connection still reads the table.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (-1); SQLFetch#1 -> SQL_SUCCESS

Columns: NAME CHAR(10)

```text
delta
```

### PASS `lmdb.broken-index-refused`

A bound .cdx whose LMDB index cannot be opened (here a stand-in container with no env) cannot be maintained, so the write is refused before any byte is written, as an unopenable CNX is.

Calls: SQLExecDirectW#1 -> SQL_ERROR

- SQLExecDirectW#1: `HY000` Table t_ixlmdb has an LMDB index that could not be opened for maintenance (t_ixlmdb.cdx: no LMDB env at D:\code\ccode\build-odbc-inspect-lmdb\inspection-work\run-20261206-142416\data-write\lmdb.broken-index-refused\lmdb\t_ixlmdb.cdx.d); rebuild it in the CLI with BUILDLMDB

### PASS `lmdb.insert-maintained`

WM-14: an ODBC INSERT adds its key to every LMDB tag inside the commit. The CLI, in another process, finds the new row first in the LNAME order and by SEEK in both, with no rebuild, and the numeric SID tag walks in numeric order: 5 first, 40 last (0.3.0 ordered it as text, 10 30 40 5; fixed in 0.3.1, xindex/lmdb_key.hpp).

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); CLI setup: ; CLI check: L_TOP=.T.\|L_SEEK=.T.\|S_SEEK=.T.\|S_ROW=.T.\|S_TOP=.T.\|S_BOTTOM=.T.; files changed: T14.dbf


### PASS `lmdb.update-maintained`

WM-14: an UPDATE moves the row in every LMDB tag: the new keys are found and the old ones are not, in another process.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); CLI setup: ; CLI check: U_NEW=.T.\|U_OLD=.F.\|U_SID_NEW=.T.\|U_SID_OLD=.F.; files changed: T14.dbf


### PASS `lmdb.delete-maintained`

WM-14: a deleted row leaves every LMDB tag (a CDX does not list deleted rows), as a CLI DELETE does.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); CLI setup: ; CLI check: D_NAME=.F.\|D_TOP_MILLER=.T.\|D_SID=.F.\|D_SID_KEPT=.T.; files changed: T14.dbf


### PASS `lmdb.transaction-commit`

WM-14: two statements in one transaction reach the LMDB index at COMMIT, together.

Calls: SQLSetConnectAttrW(102,0) -> SQL_SUCCESS; SQLExecDirectW#2 -> SQL_SUCCESS; SQLRowCount#2 -> SQL_SUCCESS (1); SQLExecDirectW#3 -> SQL_SUCCESS; SQLRowCount#3 -> SQL_SUCCESS (1); SQLEndTran(COMMIT)#4 -> SQL_SUCCESS; CLI setup: ; CLI check: T_INSERTED=.T.\|T_UPDATED=.T.\|T_OLD=.F.; ... (9 calls)


### PASS `lmdb.transaction-rollback`

WM-14: a rolled-back transaction never reaches the table or its LMDB index.

Calls: SQLSetConnectAttrW(102,0) -> SQL_SUCCESS; SQLExecDirectW#2 -> SQL_SUCCESS; SQLRowCount#2 -> SQL_SUCCESS (1); SQLEndTran(ROLLBACK)#3 -> SQL_SUCCESS; CLI setup: ; CLI check: R_NEW=.F.\|R_TOP_ANDERSON=.T.


### PASS `lmdb.crash-after-decision-marks`

WM-14, s7.3 rule 3: decided, nothing applied. The read-write connection replays the row with no index maintenance, so it marks the LMDB index needs-rebuild in its sidecar. The next write is refused HY000 (run BUILDLMDB), the CLI refuses the order with the same reason (SET ORDER; USE no longer auto-attaches it), and after BUILDLMDB the recovered row is found and the old key is not.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (-1); SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS; SQLFetch#3 -> SQL_SUCCESS; SQLExecDirectW#2 -> SQL_ERROR; CLI setup: ; CLI check: C_RECOVERED=.T.\|C_OLD=.F.\|C_REFUSED=.F.; ... (9 calls)

- SQLExecDirectW#2: `HY000` Table T14 has an LMDB index that could not be opened for maintenance (T14.cdx: openCdx: the LMDB index of D:\code\ccode\build-odbc-inspect-lmdb\inspection-work\run-20261206-142416\data-write\lmdb.crash-after-decision-marks\T14.dbf needs a rebuild: rows were recovered without index maintenance; run BUILDLMDB); rebuild it in the CLI with BUILDLMDB

### PASS `lmdb.crash-mid-apply-marks`

WM-14: a crash after the first record of the apply. Recovery finishes both rows and marks the LMDB index; after BUILDLMDB neither old key is found.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (-1); SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS; SQLFetch#3 -> SQL_SUCCESS; CLI setup: ; CLI check: C_OLD_A=.F.\|C_OLD_B=.F.; files changed: T14.dbf, T14.dbf.lock, T14.dbf.lock.pending, T14.dbf.tbj, T14.dbf.tbj.lock

Columns: LNAME CHAR(20)

```text
QQQQQ
ANDERSON
QQQQQ
```

### PASS `lmdb.share-refused`

WM-14: LMDB is not to be used on a network file system (its documentation), so through a share the lmdb flavor refuses writes to an LMDB-indexed table 0A000, as nolmdb does everywhere. Local folders get the LMDB path.

Calls: SQLExecDirectW#1 -> SQL_ERROR

- SQLExecDirectW#1: `0A000` Table T14 is indexed in LMDB, which is not used on a network share; it is read-only from here

### PASS `error.missing-table`

Unknown table is 42S02.

```sql
SELECT X FROM no_such_table
```
Calls: SQLExecDirectW -> SQL_ERROR

- SQLExecDirectW: `42S02` SQLSEL: table 'no_such_table' is not open.
- SQLExecDirectW: `42000` Open it first (USE no_such_table) -- SQLSEL reads open work areas.

### PASS `error.missing-column`

Unknown column is 42S22.

```sql
SELECT no_such_col FROM customers
```
Calls: SQLExecDirectW -> SQL_ERROR

- SQLExecDirectW: `42S22` SQLSEL: column 'no_such_col' was not found in customers.

### PASS `error.syntax`

Malformed SQL is refused, not guessed at.

```sql
SELEKT * FROM customers
```
Calls: SQLExecDirectW -> SQL_ERROR

- SQLExecDirectW: `0A000` Only SELECT is accepted by this context

### PASS `catalog.tables`

SQLTables lists the tables under the data root.

Calls: SQLTablesW(%) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS; SQLFetch#3 -> SQL_SUCCESS; SQLFetch#4 -> SQL_SUCCESS; SQLFetch#5 -> SQL_SUCCESS; SQLFetch#6 -> SQL_SUCCESS; SQLFetch#7 -> SQL_SUCCESS; ... (33 calls)

Columns: TABLE_CAT CHAR(128) NULL, TABLE_SCHEM CHAR(128) NULL, TABLE_NAME CHAR(128), TABLE_TYPE CHAR(32), REMARKS CHAR(254) NULL

```text
NULL | NULL | customers | TABLE | NULL
NULL | NULL | items | TABLE | NULL
NULL | NULL | lines | TABLE | NULL
NULL | NULL | nulls | TABLE | NULL
NULL | NULL | orders | TABLE | NULL
NULL | NULL | t_badlog | TABLE | NULL
... (32 rows)
```

### PASS `catalog.tables-pattern`

The table-name argument is a case-insensitive search pattern with a backslash escape: T\_DATE% finds t_date and t_date_blank only.

Calls: SQLTablesW(T\_DATE%) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS

Columns: TABLE_CAT CHAR(128) NULL, TABLE_SCHEM CHAR(128) NULL, TABLE_NAME CHAR(128), TABLE_TYPE CHAR(32), REMARKS CHAR(254) NULL

```text
NULL | NULL | t_date | TABLE | NULL
NULL | NULL | t_date_blank | TABLE | NULL
```

### PASS `catalog.columns`

SQLColumns describes a table: one row per field, standard 18-column shape.

Calls: SQLColumnsW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS; SQLFetch#3 -> SQL_SUCCESS; SQLFetch#4 -> SQL_SUCCESS

Columns: TABLE_CAT CHAR(128) NULL, TABLE_SCHEM CHAR(128) NULL, TABLE_NAME CHAR(128), COLUMN_NAME CHAR(128), DATA_TYPE SMALLINT(5), TYPE_NAME CHAR(32), COLUMN_SIZE INTEGER(10) NULL, BUFFER_LENGTH INTEGER(10) NULL, DECIMAL_DIGITS SMALLINT(5) NULL, NUM_PREC_RADIX SMALLINT(5) NULL, NULLABLE SMALLINT(5), REMARKS CHAR(254) NULL, COLUMN_DEF CHAR(254) NULL, SQL_DATA_TYPE SMALLINT(5), SQL_DATETIME_SUB SMALLINT(5) NULL, CHAR_OCTET_LENGTH INTEGER(10) NULL, ORDINAL_POSITION INTEGER(10), IS_NULLABLE CHAR(3) NULL

```text
NULL | NULL | customers | CUST_ID | -5 | BIGINT | 10 | 8 | 0 | 10 | 2 | NULL | NULL | -5 | NULL | NULL | 1 | 
NULL | NULL | customers | NAME | 1 | CHAR | 24 | 24 | NULL | NULL | 2 | NULL | NULL | 1 | NULL | 24 | 2 | 
NULL | NULL | customers | STATE | 1 | CHAR | 2 | 2 | NULL | NULL | 2 | NULL | NULL | 1 | NULL | 2 | 3 | 
NULL | NULL | customers | CREDIT | 3 | DECIMAL | 12 | 14 | 2 | 10 | 2 | NULL | NULL | 3 | NULL | NULL | 4 | 
```

### PASS `catalog.columns-decimal`

SQLColumns reports N(20,4) as DECIMAL with column size 20.

Calls: SQLColumnsW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS

Columns: TABLE_CAT CHAR(128) NULL, TABLE_SCHEM CHAR(128) NULL, TABLE_NAME CHAR(128), COLUMN_NAME CHAR(128), DATA_TYPE SMALLINT(5), TYPE_NAME CHAR(32), COLUMN_SIZE INTEGER(10) NULL, BUFFER_LENGTH INTEGER(10) NULL, DECIMAL_DIGITS SMALLINT(5) NULL, NUM_PREC_RADIX SMALLINT(5) NULL, NULLABLE SMALLINT(5), REMARKS CHAR(254) NULL, COLUMN_DEF CHAR(254) NULL, SQL_DATA_TYPE SMALLINT(5), SQL_DATETIME_SUB SMALLINT(5) NULL, CHAR_OCTET_LENGTH INTEGER(10) NULL, ORDINAL_POSITION INTEGER(10), IS_NULLABLE CHAR(3) NULL

```text
NULL | NULL | t_decimal | ID | 5 | SMALLINT | 5 | 2 | 0 | 10 | 2 | NULL | NULL | 5 | NULL | NULL | 1 | 
NULL | NULL | t_decimal | AMOUNT | 3 | DECIMAL | 20 | 22 | 4 | 10 | 2 | NULL | NULL | 3 | NULL | NULL | 2 | 
```

### PASS `catalog.columns-memo`

D7: a memo column describes as SQL_LONGVARCHAR (-1), consistent with SELECT.

Calls: SQLColumnsW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS

Columns: TABLE_CAT CHAR(128) NULL, TABLE_SCHEM CHAR(128) NULL, TABLE_NAME CHAR(128), COLUMN_NAME CHAR(128), DATA_TYPE SMALLINT(5), TYPE_NAME CHAR(32), COLUMN_SIZE INTEGER(10) NULL, BUFFER_LENGTH INTEGER(10) NULL, DECIMAL_DIGITS SMALLINT(5) NULL, NUM_PREC_RADIX SMALLINT(5) NULL, NULLABLE SMALLINT(5), REMARKS CHAR(254) NULL, COLUMN_DEF CHAR(254) NULL, SQL_DATA_TYPE SMALLINT(5), SQL_DATETIME_SUB SMALLINT(5) NULL, CHAR_OCTET_LENGTH INTEGER(10) NULL, ORDINAL_POSITION INTEGER(10), IS_NULLABLE CHAR(3) NULL

```text
NULL | NULL | t_memo | ID | 5 | SMALLINT | 5 | 2 | 0 | 10 | 2 | NULL | NULL | 5 | NULL | NULL | 1 | 
NULL | NULL | t_memo | NOTES | -1 | MEMO | 2147483647 | 2147483647 | NULL | NULL | 2 | NULL | NULL | -1 | NULL | 2147483647 | 2 | 
```

### PASS `catalog.columns-blob`

D7: a binary memo describes as SQL_LONGVARBINARY (-4), type name BLOB, consistent with SELECT.

Calls: SQLColumnsW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS

Columns: TABLE_CAT CHAR(128) NULL, TABLE_SCHEM CHAR(128) NULL, TABLE_NAME CHAR(128), COLUMN_NAME CHAR(128), DATA_TYPE SMALLINT(5), TYPE_NAME CHAR(32), COLUMN_SIZE INTEGER(10) NULL, BUFFER_LENGTH INTEGER(10) NULL, DECIMAL_DIGITS SMALLINT(5) NULL, NUM_PREC_RADIX SMALLINT(5) NULL, NULLABLE SMALLINT(5), REMARKS CHAR(254) NULL, COLUMN_DEF CHAR(254) NULL, SQL_DATA_TYPE SMALLINT(5), SQL_DATETIME_SUB SMALLINT(5) NULL, CHAR_OCTET_LENGTH INTEGER(10) NULL, ORDINAL_POSITION INTEGER(10), IS_NULLABLE CHAR(3) NULL

```text
NULL | NULL | t_blob_small | ID | 5 | SMALLINT | 5 | 2 | 0 | 10 | 2 | NULL | NULL | 5 | NULL | NULL | 1 | 
NULL | NULL | t_blob_small | NOTES | -4 | BLOB | 2147483647 | 2147483647 | NULL | NULL | 2 | NULL | NULL | -4 | NULL | NULL | 2 | 
```

### PASS `catalog.columns-general`

D7: a General column describes as SQL_LONGVARBINARY (-4), type name GENERAL, even though SELECT refuses it.

Calls: SQLColumnsW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS

Columns: TABLE_CAT CHAR(128) NULL, TABLE_SCHEM CHAR(128) NULL, TABLE_NAME CHAR(128), COLUMN_NAME CHAR(128), DATA_TYPE SMALLINT(5), TYPE_NAME CHAR(32), COLUMN_SIZE INTEGER(10) NULL, BUFFER_LENGTH INTEGER(10) NULL, DECIMAL_DIGITS SMALLINT(5) NULL, NUM_PREC_RADIX SMALLINT(5) NULL, NULLABLE SMALLINT(5), REMARKS CHAR(254) NULL, COLUMN_DEF CHAR(254) NULL, SQL_DATA_TYPE SMALLINT(5), SQL_DATETIME_SUB SMALLINT(5) NULL, CHAR_OCTET_LENGTH INTEGER(10) NULL, ORDINAL_POSITION INTEGER(10), IS_NULLABLE CHAR(3) NULL

```text
NULL | NULL | t_general | ID | 5 | SMALLINT | 5 | 2 | 0 | 10 | 2 | NULL | NULL | 5 | NULL | NULL | 1 | 
NULL | NULL | t_general | PIC | -4 | GENERAL | 2147483647 | 2147483647 | NULL | NULL | 2 | NULL | NULL | -4 | NULL | NULL | 2 | 
```

### PASS `catalog.primary-keys`

SQLPrimaryKeys reports the durable x64 PRIMARY designation (the second field, not the first).

Calls: SQLPrimaryKeysW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: TABLE_CAT CHAR(128) NULL, TABLE_SCHEM CHAR(128) NULL, TABLE_NAME CHAR(128), COLUMN_NAME CHAR(128), KEY_SEQ SMALLINT(5), PK_NAME CHAR(128) NULL

```text
NULL | NULL | t_primary | ID | 1 | NULL
```

### PASS `catalog.primary-keys-none`

A table with no PRIMARY designation has no primary-key rows.

Calls: SQLPrimaryKeysW -> SQL_SUCCESS

Columns: TABLE_CAT CHAR(128) NULL, TABLE_SCHEM CHAR(128) NULL, TABLE_NAME CHAR(128), COLUMN_NAME CHAR(128), KEY_SEQ SMALLINT(5), PK_NAME CHAR(128) NULL


### PASS `dotnet.memo`

An ordinary .NET reader sees memo text as a string, never a native reference.

```sql
SELECT NOTES FROM t_memo
```
Calls: OdbcConnection.Open -> OK; ExecuteReader -> OK

Columns: NOTES String

```text
memo text
```

### PASS `dotnet.numeric-blank`

An ordinary .NET reader sees a blank number as DBNull; before the 2026-12-05 ruling it threw "input string was not in a correct format" (Cascade in Access).

```sql
SELECT QTY, RATE, RATIO FROM t_numeric_blank ORDER BY ID
```
Calls: OdbcConnection.Open -> OK; ExecuteReader -> OK

Columns: QTY Decimal, RATE Decimal, RATIO Double

```text
NULL | NULL | NULL
7 | 1.50 | 2.5
```
- InfoMessage: `01000` SQLSEL: ORDER BY ID ASC -- materialized sort over 2 matching row(s). 

### PASS `dotnet.blob`

D7: an ordinary .NET reader sees a binary memo as a byte array.

```sql
SELECT NOTES FROM t_blob_small
```
Calls: OdbcConnection.Open -> OK; ExecuteReader -> OK

Columns: NOTES Byte[]

```text
0 1 171 255
```

### PASS `dotnet.join-labels`

ODBC labels omit source qualifiers; duplicate names remain duplicates while qualified resolution still works.

```sql
SELECT a.NAME, b.NAME FROM customers a JOIN customers b ON a.CUST_ID=b.CUST_ID ORDER BY a.NAME
```
Calls: OdbcConnection.Open -> OK; ExecuteReader -> OK

Columns: NAME String, NAME String

```text
Alpha Robotics | Alpha Robotics
Blue River Pumps | Blue River Pumps
Columbia Process | Columbia Process
Dynatek Marine | Dynatek Marine
```
- InfoMessage: `01000` SQLSEL: INNER JOIN read transaction -- table fence (CUSTOMERS -> CUSTOMERS). 
- InfoMessage: `01000` SQLSEL: INNER JOIN read transaction -- table fence (CUSTOMERS -> CUSTOMERS). SQLSEL: INNER JOIN access path -- nested-loop scan (outer=4 row(s), inner=4 row(s)). 

### PASS `dotnet.explicit-labels`

Explicit AS labels survive in ordinary .NET clients.

```sql
SELECT a.NAME AS CUSTOMER, b.NAME AS PEER FROM customers a JOIN customers b ON a.CUST_ID=b.CUST_ID
```
Calls: OdbcConnection.Open -> OK; ExecuteReader -> OK

Columns: CUSTOMER String, PEER String

```text
Alpha Robotics | Alpha Robotics
Blue River Pumps | Blue River Pumps
Columbia Process | Columbia Process
Dynatek Marine | Dynatek Marine
```
- InfoMessage: `01000` SQLSEL: INNER JOIN read transaction -- table fence (CUSTOMERS -> CUSTOMERS). 
- InfoMessage: `01000` SQLSEL: INNER JOIN read transaction -- table fence (CUSTOMERS -> CUSTOMERS). SQLSEL: INNER JOIN access path -- nested-loop scan (outer=4 row(s), inner=4 row(s)). 
- InfoMessage: `01000` SQLSEL: INNER JOIN read transaction -- table fence (CUSTOMERS -> CUSTOMERS). SQLSEL: INNER JOIN access path -- nested-loop scan (outer=4 row(s), inner=4 row(s)). SQLSEL: expression projection evaluated 4 typed TupleRow source row(s). 

### PASS `dotnet.read-values`

.NET System.Data.Odbc reads names and values.

```sql
SELECT NAME, STATE FROM customers ORDER BY NAME
```
Calls: OdbcConnection.Open -> OK; ExecuteReader -> OK

Columns: NAME String, STATE String

```text
Alpha Robotics | WA
Blue River Pumps | OR
Columbia Process | OR
Dynatek Marine | WA
```
- InfoMessage: `01000` SQLSEL: ORDER BY NAME ASC -- materialized sort over 4 matching row(s). 

### PASS `dotnet.parameter`

.NET OdbcCommand binds a parameter.

```sql
SELECT NAME FROM customers WHERE CUST_ID = ?
```
Calls: OdbcConnection.Open -> OK; ExecuteReader -> OK

Columns: NAME String

```text
Columbia Process
```

### PASS `dotnet.computed-number`

A computed number (SQLsel types it N with no length) reads in .NET: the driver widens the column to fit its values (ODBC-015, the Cascade ERP views).

```sql
SELECT CUST_ID, CREDIT - 0.5 AS HALF_OFF FROM customers ORDER BY CUST_ID
```
Calls: OdbcConnection.Open -> OK; ExecuteReader -> OK

Columns: CUST_ID Int16, HALF_OFF Decimal

```text
1 | 74999.500000
2 | 54999.500000
3 | 89999.500000
4 | 39999.500000
```
- InfoMessage: `01000` SQLSEL: ORDER BY 1 result column(s) -- materialized sort over 4 row(s). 
- InfoMessage: `01000` SQLSEL: ORDER BY 1 result column(s) -- materialized sort over 4 row(s). SQLSEL: expression projection evaluated 4 typed TupleRow source row(s). 

### PASS `dotnet.projected-aggregate`

SUM over a decimal column and COUNT(*) read in .NET as numbers.

```sql
SELECT CUST_ID, SUM(TOTAL) AS SPENT, COUNT(*) AS N FROM orders GROUP BY CUST_ID ORDER BY CUST_ID
```
Calls: OdbcConnection.Open -> OK; ExecuteReader -> OK

Columns: CUST_ID Int64, SPENT Decimal, N Int16

```text
1 | 2938.25 | 2
2 | 1286.50 | 1
```
- InfoMessage: `01000` SQLSEL: aggregate ORDER BY CUST_ID ASC -- materialized sort over 2 group(s). 
- InfoMessage: `01000` SQLSEL: aggregate ORDER BY CUST_ID ASC -- materialized sort over 2 group(s). SQLSEL: aggregation produced 2 group row(s) from 3 source row(s). 

### PASS `crash.before-decision`

Every member prepared, no decision row: presumed abort. The next connection sees the table as it was, and the index with it.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (-1); SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS; SQLFetch#3 -> SQL_SUCCESS; side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; files changed: t_ix.dbf.lock, t_ix.dbf.lock.pending, t_ix.dbf.tbj.lock

Columns: ID SMALLINT(5)


### PASS `crash.after-decision-readonly`

Decided, nothing applied. A read-only connection does not replay and does not return the pre-commit rows as current: HY000.

Calls: SQLExecDirectW#1 -> SQL_ERROR; files changed: t_ix.dbf.tbj.lock

- SQLExecDirectW#1: `HY000` Table t_ix has a committed transaction not yet applied; open it once read-write or in the CLI to recover

### PASS `crash.after-decision-recovers`

Decided, nothing applied. A read-write connection replays both rows before its first read, and marks the CNX for rebuild, since recovery writes rows without index maintenance. A read leaves the mark for the next writer.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (-1); SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS; SQLFetch#3 -> SQL_SUCCESS; side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; ... (10 calls)

Columns: ID SMALLINT(5)

```text
2
3
```

### PASS `crash.mid-apply`

One record applied, one not. Recovery replays the whole transaction (the applied row again, idempotently), never half of it. The next write rebuilds the CNX it marked, then maintains it: an index rebuilt over the stale order would read zulu,zulu,echo.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS; files changed: t_ix.cnx, t_ix.dbf, t_ix.dbf.lock, t_ix.dbf.lock.pending, t_ix.dbf.tbj, t_ix.dbf.tbj.lock

Columns: ID SMALLINT(5)

```text
2
3
```

### PASS `crash.stale-lock-reclaimed`

A writer that died holding its locks does not block the next one: the lock sidecars name a dead process and are reclaimed.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; files changed: t_ix.cnx, t_ix.dbf, t_ix.dbf.lock, t_ix.dbf.lock.pending, t_ix.dbf.tbj, t_ix.dbf.tbj.lock

Columns: ID SMALLINT(5)

```text
1
```

### PASS `index.rebuild-fails-after-decision`

Not a crash: the index save after the decision fails (s7.3 rule 3). The writer gets a warning (child exit 2 = 01000), the CNX is marked for rebuild, and the next writer rebuilds it before maintaining it.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS; files changed: t_ix.cnx, t_ix.dbf, t_ix.dbf.tbj

Columns: ID SMALLINT(5)

```text
2
3
```

### PASS `dotnet.typed-values`

.NET maps BIGINT and DECIMAL from SQLColAttribute and reads them typed.

```sql
SELECT ID, AMOUNT FROM t_decimal
```
Calls: OdbcConnection.Open -> OK; ExecuteReader -> OK

Columns: ID Int16, AMOUNT Decimal

```text
1 | 12345678901234.5678
```

### PASS `dotnet.schema-tables`

.NET OdbcConnection.GetSchema("Tables") lists the tables.

Calls: OdbcConnection.Open -> OK; GetSchema(Tables) -> OK

Columns: TABLE_CAT String, TABLE_SCHEM String, TABLE_NAME String, TABLE_TYPE String, REMARKS String

```text
NULL | NULL | customers | TABLE | NULL
NULL | NULL | items | TABLE | NULL
NULL | NULL | lines | TABLE | NULL
NULL | NULL | nulls | TABLE | NULL
NULL | NULL | orders | TABLE | NULL
NULL | NULL | t_badlog | TABLE | NULL
... (32 rows)
```

### PASS `dotnet.schema-columns`

.NET OdbcConnection.GetSchema("Columns") lists the columns.

Calls: OdbcConnection.Open -> OK; GetSchema(Columns) -> OK

Columns: TABLE_CAT String, TABLE_SCHEM String, TABLE_NAME String, COLUMN_NAME String, DATA_TYPE Int16, TYPE_NAME String, COLUMN_SIZE Int32, BUFFER_LENGTH Int32, DECIMAL_DIGITS Int16, NUM_PREC_RADIX Int16, NULLABLE Int16, REMARKS String, COLUMN_DEF String, SQL_DATA_TYPE Int16, SQL_DATETIME_SUB Int16, CHAR_OCTET_LENGTH Int32, ORDINAL_POSITION Int32, IS_NULLABLE String

```text
NULL | NULL | customers | CUST_ID | -5 | BIGINT | 10 | 8 | 0 | 10 | 2 | NULL | NULL | -5 | NULL | NULL | 1 | 
NULL | NULL | customers | NAME | 1 | CHAR | 24 | 24 | NULL | NULL | 2 | NULL | NULL | 1 | NULL | 24 | 2 | 
NULL | NULL | customers | STATE | 1 | CHAR | 2 | 2 | NULL | NULL | 2 | NULL | NULL | 1 | NULL | 2 | 3 | 
NULL | NULL | customers | CREDIT | 3 | DECIMAL | 12 | 14 | 2 | 10 | 2 | NULL | NULL | 3 | NULL | NULL | 4 | 
NULL | NULL | items | ITEM_ID | -5 | BIGINT | 10 | 8 | 0 | 10 | 2 | NULL | NULL | -5 | NULL | NULL | 1 | 
NULL | NULL | items | SKU | 1 | CHAR | 12 | 12 | NULL | NULL | 2 | NULL | NULL | 1 | NULL | 12 | 2 | 
... (74 rows)
```

### PASS `wm11.n-integer`

Owner ruling 2026-12-05: an integral N is typed by its width; N(6,0) is INTEGER (Access links BIGINT as Text(255)).

Calls: SQLColumnsW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS

Columns: TABLE_CAT CHAR(128) NULL, TABLE_SCHEM CHAR(128) NULL, TABLE_NAME CHAR(128), COLUMN_NAME CHAR(128), DATA_TYPE SMALLINT(5), TYPE_NAME CHAR(32), COLUMN_SIZE INTEGER(10) NULL, BUFFER_LENGTH INTEGER(10) NULL, DECIMAL_DIGITS SMALLINT(5) NULL, NUM_PREC_RADIX SMALLINT(5) NULL, NULLABLE SMALLINT(5), REMARKS CHAR(254) NULL, COLUMN_DEF CHAR(254) NULL, SQL_DATA_TYPE SMALLINT(5), SQL_DATETIME_SUB SMALLINT(5) NULL, CHAR_OCTET_LENGTH INTEGER(10) NULL, ORDINAL_POSITION INTEGER(10), IS_NULLABLE CHAR(3) NULL

```text
NULL | NULL | t_primary | CODE | 1 | CHAR | 8 | 8 | NULL | NULL | 2 | NULL | NULL | 1 | NULL | 8 | 1 | 
NULL | NULL | t_primary | ID | 4 | INTEGER | 10 | 4 | 0 | 10 | 2 | NULL | NULL | 4 | NULL | NULL | 2 | 
```

### PASS `wm11.n-smallint`

Owner ruling 2026-12-05: N(4,0) is SMALLINT.

Calls: SQLColumnsW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; SQLFetch#2 -> SQL_SUCCESS

Columns: TABLE_CAT CHAR(128) NULL, TABLE_SCHEM CHAR(128) NULL, TABLE_NAME CHAR(128), COLUMN_NAME CHAR(128), DATA_TYPE SMALLINT(5), TYPE_NAME CHAR(32), COLUMN_SIZE INTEGER(10) NULL, BUFFER_LENGTH INTEGER(10) NULL, DECIMAL_DIGITS SMALLINT(5) NULL, NUM_PREC_RADIX SMALLINT(5) NULL, NULLABLE SMALLINT(5), REMARKS CHAR(254) NULL, COLUMN_DEF CHAR(254) NULL, SQL_DATA_TYPE SMALLINT(5), SQL_DATETIME_SUB SMALLINT(5) NULL, CHAR_OCTET_LENGTH INTEGER(10) NULL, ORDINAL_POSITION INTEGER(10), IS_NULLABLE CHAR(3) NULL

```text
NULL | NULL | t_text | ID | 5 | SMALLINT | 5 | 2 | 0 | 10 | 2 | NULL | NULL | 5 | NULL | NULL | 1 | 
NULL | NULL | t_text | NAME | 1 | CHAR | 16 | 16 | NULL | NULL | 2 | NULL | NULL | 1 | NULL | 16 | 2 | 
```

### PASS `wm11.dotnet-int32`

.NET reads N(6,0) as Int32 under the width rule.

```sql
SELECT ID FROM t_primary ORDER BY ID
```
Calls: OdbcConnection.Open -> OK; ExecuteReader -> OK

Columns: ID Int32

```text
1
2
```
- InfoMessage: `01000` SQLSEL: ORDER BY ID ASC -- materialized sort over 2 matching row(s). 

### PASS `wm11.special-columns`

SQLSpecialColumns (SQL_BEST_ROWID) names the declared PRIMARY key; Access asks before it lets a linked table be edited.

Calls: SQLSpecialColumnsW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: SCOPE SMALLINT(5) NULL, COLUMN_NAME CHAR(128), DATA_TYPE SMALLINT(5), TYPE_NAME CHAR(32), COLUMN_SIZE INTEGER(10) NULL, BUFFER_LENGTH INTEGER(10) NULL, DECIMAL_DIGITS SMALLINT(5) NULL, PSEUDO_COLUMN SMALLINT(5) NULL

```text
2 | ID | 4 | INTEGER | 10 | 4 | 0 | 1
```

### PASS `wm11.special-columns-rowver`

SQL_ROWVER: no column changes on its own when a row is written.

Calls: SQLSpecialColumnsW -> SQL_SUCCESS

Columns: SCOPE SMALLINT(5) NULL, COLUMN_NAME CHAR(128), DATA_TYPE SMALLINT(5), TYPE_NAME CHAR(32), COLUMN_SIZE INTEGER(10) NULL, BUFFER_LENGTH INTEGER(10) NULL, DECIMAL_DIGITS SMALLINT(5) NULL, PSEUDO_COLUMN SMALLINT(5) NULL


### PASS `wm11.special-columns-none`

A table with no PRIMARY designation has no best row identifier.

Calls: SQLSpecialColumnsW -> SQL_SUCCESS

Columns: SCOPE SMALLINT(5) NULL, COLUMN_NAME CHAR(128), DATA_TYPE SMALLINT(5), TYPE_NAME CHAR(32), COLUMN_SIZE INTEGER(10) NULL, BUFFER_LENGTH INTEGER(10) NULL, DECIMAL_DIGITS SMALLINT(5) NULL, PSEUDO_COLUMN SMALLINT(5) NULL


### PASS `wm11.statistics`

SQLStatistics reports the PRIMARY key as a unique index named PRIMARY; Access links it as the table key.

Calls: SQLStatisticsW -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS

Columns: TABLE_CAT CHAR(128) NULL, TABLE_SCHEM CHAR(128) NULL, TABLE_NAME CHAR(128), NON_UNIQUE SMALLINT(5) NULL, INDEX_QUALIFIER CHAR(128) NULL, INDEX_NAME CHAR(128) NULL, TYPE SMALLINT(5), ORDINAL_POSITION SMALLINT(5) NULL, COLUMN_NAME CHAR(128) NULL, ASC_OR_DESC CHAR(1) NULL, CARDINALITY INTEGER(10) NULL, PAGES INTEGER(10) NULL, FILTER_CONDITION CHAR(128) NULL

```text
NULL | NULL | t_primary | 0 | NULL | PRIMARY | 3 | 1 | ID | A | NULL | NULL | NULL
```

### PASS `wm11.insert-mints-key`

A SQL INSERT without the PRIMARY column gets it minted at row creation, as APPEND does (Access and .NET insert without the key).

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; files changed: t_primary.dbf

Columns: CODE CHAR(8), ID INTEGER(10)

```text
C | 3
```

### PASS `wm11.timestamp-into-date`

A midnight timestamp parameter (.NET DateTime) writes a D field.

Calls: SQLPrepareW#1 -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,timestamp) -> SQL_SUCCESS; SQLExecute#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; ... (9 calls)

Columns: ID SMALLINT(5), DAY DATE(10)

```text
5 | 2024-01-15
```

### PASS `wm11.timestamp-time-into-date`

A timestamp with a time of day is not a date; refused rather than truncated: 22007 from the SQL datetime rule, as the same text in a literal is (a SQL_TYPE_TIMESTAMP marker does not know its column is a date).

Calls: SQLPrepareW#1 -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,timestamp) -> SQL_SUCCESS; SQLExecute#1 -> SQL_ERROR

- SQLExecute#1: `22007` SQLSEL: INSERT refused -- DAY: invalid date for field.

### PASS `wm11.timestamp-into-t`

A timestamp parameter writes a T field (no zone: UTC, s15.2).

Calls: SQLPrepareW#1 -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,timestamp) -> SQL_SUCCESS; SQLExecute#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); files changed: t_stamp.dbf


### PASS `wm11.timestamp-fraction`

Fractional seconds are not stored; refused rather than dropped.

Calls: SQLPrepareW#1 -> SQL_SUCCESS; SQLNumParams -> SQL_SUCCESS (1); SQLBindParameter(1,timestamp) -> SQL_SUCCESS; SQLExecute#1 -> SQL_ERROR

- SQLExecute#1: `22008` Fractional seconds are not stored; round the value to whole seconds (parameter 1)

### PASS `wm12.remote-lock-respected`

A table lock written by another host (its host id is not ours) is presumed alive whatever its pid: refused 40001 and the lock is left in place. Before WM-12 a dead-looking pid from any host was reclaimed.

Calls: SQLExecDirectW#1 -> SQL_ERROR; planted lock (remote): kept

- SQLExecDirectW#1: `40001` SQLSEL: UPDATE refused -- lock exists (held from host OTHERHOST).

### PASS `wm12.remote-lock-respected-unc`

The same through the admin share: another host's lock on a share is respected.

Calls: SQLExecDirectW#1 -> SQL_ERROR; planted lock (remote): kept

- SQLExecDirectW#1: `40001` SQLSEL: UPDATE refused -- lock exists (held from host OTHERHOST).

### PASS `wm12.legacy-remote-lock-respected`

A lock from a build before WM-12 (no host id): its owner token names another host, so it is respected.

Calls: SQLExecDirectW#1 -> SQL_ERROR; planted lock (legacy-remote): kept

- SQLExecDirectW#1: `40001` SQLSEL: UPDATE refused -- lock exists (held from host OTHERHOST).

### PASS `wm12.local-dead-lock-reclaimed`

A lock written on this host whose pid is dead is still stale: reclaimed, the write lands, the lock is released after it.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; planted lock (here): gone; files changed: customers.dbf

Columns: CUST_ID BIGINT(10)

```text
1
```

### PASS `wm12.legacy-local-dead-lock-reclaimed`

A lock from a build before WM-12 whose owner token names this host, pid dead: reclaimed, as before.

Calls: SQLExecDirectW#1 -> SQL_SUCCESS; SQLRowCount#1 -> SQL_SUCCESS (1); side SQLDriverConnectW (check) -> SQL_SUCCESS; side SQLExecDirectW (check) -> SQL_SUCCESS; SQLFetch#1 -> SQL_SUCCESS; planted lock (legacy-here): gone; files changed: customers.dbf

Columns: CUST_ID BIGINT(10)

```text
1
```

### PASS `guard.fixture-bytes-unchanged`

A read-only driver must not change a byte of the tables it read.

### PASS `guard.registry-view-removed`

The harness installs nothing.

### PASS `ctest.bindings-odbc`

Codex's own suite, built in this build directory.

## Uncommitted driver-source fingerprint

| Status | Path | sha256 (16) |
|---|---|---|
| ?? | `include/cli/workspace_persistence_grader.hpp` | `8f2356be5da8ae54` |


