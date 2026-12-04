# Message Locale Phase 22AE.6.5.3.1.1 -- V64 Record Layout Repair, Backup Fallback

This repairs the repair tool's Windows backup path.

The previous 6.5.3.1 package failed before mutation because `shutil.copy2`
hit WinError 32 while creating a tool backup. This variant uses safe byte-copy
backups with sanitized backup names, then applies the same v64 parser/layout
repair to the 6.5.3 stage and validate tools.

No active catalog, source tree, HELP DATA, or CMDHELPCHK mutation is performed.
