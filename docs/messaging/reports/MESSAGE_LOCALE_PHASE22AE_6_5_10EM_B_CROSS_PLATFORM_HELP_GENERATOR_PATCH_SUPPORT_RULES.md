# EM-B Cross-Platform Patch Support Rules

1. Implement repeatable maintenance in Python 3.12 and/or C++/DotTalk++ only; wrappers are convenience.
2. Do not patch active HELP data in generator hardening packages.
3. Do not patch CMDHELPCHK, source command docs, latest pointers, CDX, or LMDB without separate gates.
4. Future source patches must include usage/source-comment contract updates where command/runtime behavior changes.
5. Tests must prove no blank generated HELP fields, no `GOTO <n>`, no `DO cmdhelp` dependency, and no shell-pipe-only runtime proof.
