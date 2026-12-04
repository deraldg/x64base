# Generated HELP Runtime Smoke Contract

Established by EN-B and repaired in EN-B v1.1 after EI-B/EN-B exposed brittle temporary validation behavior.

Temporary generated HELP runtime smokes must be self-contained:

```text
ECHO OFF
SET PAGING OFF
SETPATH DBF <repo>/dottalkpp/data/HELP
SETPATH INDEXES <repo>/dottalkpp/data/INDEXES/HELP
WORKSPACE CLOSE
WORKSPACE OPEN DBF
WORKSPACE
SELECT HELP_TOPIC
GOTO <real-recno>
TUP ...
QUIT
```

Rules:

1. Do not call `DO cmdhelp` from temporary proof packages.
2. Do not copy, shadow, or modify system `.dts` scripts.
3. Do not pipe generated commands into the runtime as the canonical proof path unless that interface is separately proven.
4. Prefer `DOTSCRIPT <file> OUT <transcript>` for runtime proof and then review the transcript with Python.
5. Do not generate placeholders such as `GOTO <n>`.
6. Treat DotTalk++ startup/banner markers as optional in `DOTSCRIPT OUT` transcripts.
7. Require active HELP workspace markers, target keys, target recnos, and absence of blank/malformed generated-candidate markers.
8. The generator must self-test under direct file execution and package import mode.
