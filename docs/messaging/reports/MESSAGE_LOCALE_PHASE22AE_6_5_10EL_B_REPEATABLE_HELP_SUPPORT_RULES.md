# EL-B Repeatable HELP Support Rules

1. All repeatable maintenance logic must be implemented in Python 3.12 and/or C++/DotTalk++ runtime code; shell wrappers are transitional convenience only.
2. Generated HELP rows must be complete before active append; numeric/link/count/text fields must be validated against table contracts.
3. Temporary runtime smoke DotScripts must be self-contained and use explicit SETPATH DBF/INDEXES for the active HELP workspace.
4. Temporary proof packages must not copy, edit, or shadow system .dts scripts such as cmdhelp.dts.
5. Runtime proof must not rely on Get-Content piped into datarun unless that stdin contract is explicitly implemented and validated.
6. Python should prepare DotScript and review transcripts; DotTalk++ should execute DOTSCRIPT ... OUT for runtime proof until a stable C++ automation interface exists.
7. Generated runtime scripts must never contain unresolved placeholders such as GOTO <n>.
8. DOTSCRIPT OUT transcript review must not require startup/banner text when command-output markers prove runtime execution.
9. CMDHELPCHK, source mutation, latest-pointer mutation, active CDX rebuild, and active LMDB rebuild remain separate authorization gates.
10. Every future source/tooling patch must preserve source-comment usage contracts and SelfDoc-harvestable provenance.
