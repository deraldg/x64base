# Message Locale Phase 22AE.6.5.9 -- Candidate CDX Rebuild

Candidate-only CDX rebuild for the 6.5.8 active-basename candidate.

This package stages a DotTalk++ script that opens candidate DBFs by absolute path,
sets the candidate index root, and runs native `CDX CREATE` / `CDX ADDTAG`.
If DotTalk++ rejects `SET INDEXES TO ...` or any CDX syntax, stop and report
the runtime output; do not improvise on active paths.
