# Message Locale Phase 22AE.1 -- Execution Script Constant Repair

The first 22AE execution attempt failed while writing the final status summary:

```text
NameError: name 'CURRENT_MESSAGES' is not defined
```

That failure occurs late in the script, so the active catalog may already have
been modified. This repair only fixes the execution script constants so the
script can be rerun with `-AllowAlreadyPromotedNoop`.

No active DBF/CDX/LMDB, source, HELP DATA, or CMDHELPCHK mutation occurs in
22AE.1.
