# EK-B Repeatable HELP Support Rules

1. Temporary validation scripts should set target paths explicitly with SETPATH DBF and SETPATH INDEXES.
2. Temporary validation packages should not copy, modify, or depend on system .dts scripts.
3. Nested DotScript should not be required for HELP workspace setup in package smoke tests.
4. Runtime proof should prefer package-prepared DotScript plus manual or harnessed DOTSCRIPT ... OUT transcript capture.
5. Do not pipe Get-Content into datarun as the assumed green path unless that mode is separately proven.
6. Generated runtime scripts must contain concrete target recnos or proven search/index logic, never placeholders.
7. DOTSCRIPT OUT transcript review should treat startup/banner markers as optional.
8. Active HELP apply is not closed until both DBF readback and DotTalk++ runtime smoke are green.
9. Field repair packages must be in-place and row-count guarded unless append is explicitly authorized.
10. CMDHELPCHK, source, latest pointer, CDX, and LMDB remain separate gates.
