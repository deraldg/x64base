# Message Locale Phase 22AE.6.5.3.1 -- V64 Record Layout Repair

This is a tool repair package only.

It repairs the 6.5.3 stage/validate scripts so the v64 DBF parser ignores
non-field layout markers such as `<` and builds new records by absolute offsets
inside the declared DBF record length.

It does not rebuild dottalkpp.exe and does not mutate active messaging catalogs.
