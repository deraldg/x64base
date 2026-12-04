# MSG-022AE.6.5.10DR shutdown isolation proof review package

Reviews the 10DQ shutdown-isolation probe results.

Expected conclusion when all probes return `-1073741819 / 0xC0000005`:

- QUIT-only crashes at process exit.
- HELP and MAINT are not uniquely responsible.
- Runtime transcript evidence is useful for accounting, but clean runtime proof remains unaccepted.
- Reuse/apply/source changes remain blocked.
- Next package should plan DotScript/shutdown exit crash fix/triage without applying source changes yet.
