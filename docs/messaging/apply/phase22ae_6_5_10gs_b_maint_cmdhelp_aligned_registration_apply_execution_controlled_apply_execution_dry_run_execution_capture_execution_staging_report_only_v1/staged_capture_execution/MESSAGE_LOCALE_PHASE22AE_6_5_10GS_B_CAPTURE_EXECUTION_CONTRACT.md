# GS-B Capture Execution Staging Contract

This artifact stages the capture-execution lane only. It does not execute the dry run and does not authorize active apply.

Required invariants:
- dry-run execution by GS-B: 0
- authorization execution by GS-B: 0
- registration execution by GS-B: 0
- active HELP DBF write by GS-B: 0
- HELP DATA apply by GS-B: 0
- CMDHELPCHK apply by GS-B: 0
- latest pointer changed by GS-B: 0
- active CDX/LMDB rebuild by GS-B: 0
- C++ behavior changed by GS-B: 0
