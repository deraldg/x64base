# Message Catalog HELP Lane Support Rules

1. Temporary runtime proof packages should be self-contained and use explicit SETPATH DBF/INDEXES to the target workspace.
2. Do not copy, modify, or depend on system DotScript files such as cmdhelp.dts for temporary smoke runs.
3. Do not require nested DotScript for HELP workspace setup in temporary validation packages.
4. Do not pipe Get-Content into datarun as a green-path runtime proof unless that execution mode is separately proven.
5. Prefer: package prepares .dts, user runs DOTSCRIPT ... OUT, package reviews captured transcript.
6. Generated runtime smoke scripts must never contain placeholder commands such as GOTO <n>.
7. Runtime smoke review should require active workspace marker, target keys, target recnos, and absence of old blank generated-candidate patterns.
8. Startup/banner markers are optional for DOTSCRIPT OUT transcripts because the transcript may begin at script execution.
9. Any active HELP apply must be followed by active DBF readback and runtime-visible proof before the lane can close.
10. CMDHELPCHK, source, latest pointer, CDX, and LMDB remain separate gates and must not be silently advanced by HELP apply packages.
