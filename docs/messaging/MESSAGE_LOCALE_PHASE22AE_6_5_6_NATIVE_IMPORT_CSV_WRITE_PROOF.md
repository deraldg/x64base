# Message Locale Phase 22AE.6.5.6 -- Native IMPORT CSV Write Proof

This package realigns the Messaging catalog workflow.

The previous raw byte/header DBF append lane is closed for promotion. 6.5.6
uses DotTalk++ native `IMPORT <csvfile>` against isolated sandbox DBF copies.

Design rules:

- Actual DBF/memo mutation happens through DotTalk++/x64base native runtime.
- Python stages files, generates CSVs/DTS, hashes, compares, and validates only.
- Absolute DBF and CSV paths are the primary proof path.
- A DBF path-location setup DTS is also generated for manual/native workflows.
- Active messaging catalogs, HELP DATA, CMDHELPCHK, source, active CDX, and
  active LMDB are not mutated.

Primary runtime script:

```text
docs/messaging/scripts/MESSAGE_CATALOG_PHASE22AE_6_5_6_NATIVE_IMPORT_CSV_ABSOLUTE_PATH_PROOF.dts
```

Path setup helper:

```text
docs/messaging/scripts/MESSAGE_CATALOG_PHASE22AE_6_5_6_DBF_PATH_LOCATION_SETUP.dts
```
