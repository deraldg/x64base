# EU-B Maintenance Engine Adoption Decision Report

Status: `MESSAGE_CATALOG_PHASE22AE_6_5_10EU_B_MAINTENANCE_ENGINE_ADOPTION_DECISION_REPORT_ONLY_GREEN_ADOPTION_DECISION_CAPTURED_IMPLEMENTATION_HELD`

## Decision

Adopt the Python 3.12 generated-HELP maintenance engine as the canonical repeatable maintenance logic for generated HELP validation, runtime-smoke preparation, and transcript review. Keep PowerShell as a convenience launcher only. Keep C++ runtime integration behavior-held until separately authorized.

## Adoption rows

- **ADOPT** `Python 3.12 maintenance engine`: Use tools/messaging/help_generator as the canonical repeatable generated-HELP validation and smoke-preparation lane.
- **ADOPT** `Schema and row completeness contracts`: Generated HELP rows must pass table/field completeness checks before any active apply package can be proposed.
- **ADOPT** `Self-contained DotScript smoke contract`: Runtime smoke scripts must set DBF and INDEXES explicitly and must not depend on DO cmdhelp or copied system scripts.
- **ADOPT** `Transcript review proof`: DotTalk++ runtime transcript review is required proof for generated HELP visibility.
- **ADOPT** `Behavior-held C++ contract source`: C++ contract files document future runtime integration but remain behavior-held until a separate source/runtime patch is authorized.
- **PROVISIONAL** `PowerShell launchers`: PowerShell wrappers remain local convenience launchers only; Python is the canonical maintenance logic.
- **HELD** `Active HELP apply automation`: Active HELP DBF writes remain explicitly gated and are not adopted as automatic maintenance behavior.
- **HELD** `CMDHELPCHK apply`: CMDHELPCHK apply remains a separate authorization gate.
- **HELD** `Latest pointer automation`: Latest pointer mutation remains a separate authorization gate.
- **HELD** `Active CDX/LMDB rebuild automation`: Active CDX/LMDB rebuild remains a separate authorization gate.
- **HELD** `C++ runtime command integration`: No runtime command registration or CMake wiring is adopted by EU-B.
- **NEXT** `Adoption registration plan`: Future EV-B may plan how to register the Python engine as a maintained repo lane without changing active HELP data.

## Boundary

EU-B wrote reports only. It did not mutate active HELP DBFs, HELP DATA, CMDHELPCHK, latest pointers, active CDX/LMDB, or C++ runtime behavior.
