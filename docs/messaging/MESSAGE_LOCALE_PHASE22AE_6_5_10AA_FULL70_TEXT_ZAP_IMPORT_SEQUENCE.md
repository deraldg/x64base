# Message Locale Phase 22AE.6.5.10AA -- Full70 Text ZAP/Import Sequence Execution

10AA is a guarded diagnostic execution package.

It temporarily ZAPs active `SYSTEM_MESSAGE_TEXT`, imports the exact 70-row text CSV
matching the failed 6.5.10 full-state path, captures runtime COUNT/LIST evidence,
then restores the exact backup before any savepoint.

Do not append 10AA until the restore step is green.
