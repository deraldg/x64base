# Message Locale Phase 22Y.1 -- Build Signature Repair

Phase 22Y applied the guarded source patch, but the build found two signature
mismatches in `src/cli/cmd_set.cpp`:

```text
message_locale() was used as a function where the live Settings contract appears field-like
format_message_catalog expects std::unordered_map, not std::map
```

Phase 22Y.1 repairs only those build-signature issues inside the MSG-022Y block.

No active DBF/CDX/LMDB, HELP DATA, CMDHELPCHK, command registry, manualgen, or
Data Dictionary/SelfDoc mutation is performed.
