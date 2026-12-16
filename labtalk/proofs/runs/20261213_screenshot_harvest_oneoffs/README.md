# One-off evidence from the owner's screenshots, 2026-12-08 to 2026-12-12

Captured by the owner on Grimwood. Filed 2026-12-13 PT by member.ai.claude.cowork
(screenshot harvest; owner picked "all curated").

| File | Captured (PT) | What it shows | Supports |
|---|---|---|---|
| `talk-local-denied-before-backfill.png` | 12-10 19:33 | `TALK` enters talk mode on qwen3:8b at 127.0.0.1:11434, then: `talk.local denied: unknown permission 'talk.local'` and `this identity catalog predates talk.local; the owner runs USER PERMS BACKFILL once.` | TALK lane (AIF-188): the refusal names its own fix; found by use. |
| `user-login-no-echo-conch-log.png` | 12-12 21:29 | `user login member.derald` with a no-echo `Password:` prompt, `USER LOGIN: logged in`, then `conch log last 10` asking for the password "sent only to the local BBS daemon". | Identity (OI-050 no-echo prompt), conch lease (AIF-195). |
| `ddl-usage.png` | 12-12 04:41 | `ddl` usage text: FETCH, VALIDATE, CREATE DBF with flavor tokens (MSDOS/DBASE/FOX26/FOXPRO/VFP/X64), SEED CSV / SEED BLANK, REJECTS, EMIT SIDECARS, path rules and notes. | DDL as the schema source (dogfooding rule). |
| `malwarebytes-false-positive-dottalkpp.png` | 12-08 17:01 | Malwarebytes real-time protection quarantined `dottalkpp\bin\dottalkpp.exe` as `Malware.Ransom.Agent.Generic`. | A false positive on the engine binary; worth an open item (signing / vendor false-positive report / user-manual note). |
| `manual-pdf-dev33-diagram-over-text.png` | 12-09 10:45 | Developer manual PDF, chapter DEV-33: a Mermaid flowchart ("Development gates pass?") is drawn over the chapter's body text and boxes. | Manual build defect (Mermaid render / PDF layout). |

Redaction (house pattern): each image is cropped to the page or window body. Browser tabs, the address bar (IDs), the bookmarks bar, signed-in account names, email addresses and personal directory names were removed. Nothing inside the kept area was edited unless a note below says so.

Notes: the console crops drop the window tab bar ("Administrator: PowerShell"). The Malwarebytes
path is the repo's runtime path and is kept. The PDF crop drops the reader's tab (file name)
and toolbars.
