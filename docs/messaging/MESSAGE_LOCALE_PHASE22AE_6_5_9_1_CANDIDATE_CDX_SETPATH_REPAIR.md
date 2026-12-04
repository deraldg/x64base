# Message Locale Phase 22AE.6.5.9.1 -- Candidate CDX SETPATH Repair

6.5.9 failed because `SET INDEXES TO ...` is not a valid DotTalk++ command and
`CDX CREATE` fell back to the default index path.

This repair records the user's corrected command doctrine:

```text
Do not use SET CDX.
Do not use SET INDEXES TO.
Use a simple DTS path setup:
  SETPATH DBF <dbf-root>
  SETPATH INDEXES <index-root>

Then:
  SELECT 0
  USE <dbfname>
  CDX CREATE
  CDX ADDTAG <tag>
  SET INDEX TO <indexname>
  SET ORDER TO TAG <tagname>
  TOP
  COUNT
```

It also records the simple path example from `cmdhelp.dts`:

```text
SETPATH DBF HELP
SETPATH INDEXES INDEXES\HELP
```

The repair is candidate-only and must not touch active/default indexes.
