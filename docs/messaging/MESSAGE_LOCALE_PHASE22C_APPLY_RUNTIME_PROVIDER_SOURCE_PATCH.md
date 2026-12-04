# Message Locale Phase 22C -- Apply Runtime Provider Source Patch

Phase 22C is the explicitly authorized source mutation step.

## Allowed source mutation

- Create/replace `src/help/message_catalog.hpp`
- Create/replace `src/help/message_catalog.cpp`
- Update `src/help/CMakeLists.txt` only to add `message_catalog.cpp` if missing

## Not included

- No build
- No runtime smoke
- No active DBF/CDX/LMDB mutation
- No HELP DATA mutation
- No CMDHELPCHK mutation
- No manualgen mutation
- No Data Dictionary/SelfDoc mutation

## Next gate

`HOLD_OR_RUN_PHASE22D_BUILD_AND_PROVIDER_STATUS_SMOKE`
