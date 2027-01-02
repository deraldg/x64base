# DotTalk++ running natively on an Android phone (Termux, aarch64)

Captured by the owner on a Samsung Galaxy S23 Ultra, 2026-12-19 PT. Filed 2026-12-22 PT by
member.ai.claude.cowork. Runtime output from a real phone, not a simulation. Review state:
review-needed.

| File | Captured (PT) | What it shows |
|---|---|---|
| `android-01-dottalkpp-startup-paths.png` | 12-19 21:48 | Termux on the phone. The launcher prints `Executing:` with a path ending in `dottalkpp/bin/dottalkpp`, then the program prints `INIT: Paths`. Every path is under `/data/data/com.termux/files/home/x64base/dottalkpp`. |
| `android_milestone_run.txt` | 12-19 22:00 | The run log: device, tool versions, build, test counts, then a session that creates MILESTONE.dbf, lists one record, closes it, reopens it and counts 1. |

What the pair supports: the program starts on the phone (picture) and can create, write, reopen
and read a table there (log).

What it does not show:

- The picture shows no version line, commit, processor type or table. Those come from the log.
- They are two runs. The picture is from the source tree (`~/x64base/dottalkpp`); the log, twelve
  minutes later, is from the runtime folder (`~/dottalkpp`), with a program built at 21:59.
- The log is not a clean pass: `x64base_sqld` failed to build in that configuration, and 66 of 69
  tests passed. The three failures are named in the log.
- ArcticTalk, the Workbench, TALK and the home-screen icons are not covered here.

Redaction: only the phone's own screen is filed; the PC window it was viewed in is not. The log
text is unchanged; only its extension differs from the original.

See `docs/getting-started/ANDROID_TERMUX_QUICKSTART.md` for the build steps.
