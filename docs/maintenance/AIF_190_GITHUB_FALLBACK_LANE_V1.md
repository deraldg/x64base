# AIF-190 GitHub Fallback: PR and Release Export, BBS SHIPPED Index, Portal Feed

Status: built and measured on Grimwood 2026-12-10. Review needed.
Owner: `member.derald`. Steward: `member.ai.claude`.
Lane: AIF-190 (claim `coordination/aif/AIF-190.claim`).

## Why

Owner, 2026-12-10, asking what the fallback is if GitHub went away ("space
invaders, zombies, github goes bankrupt"), then "are not those on the bbs", then
"build 1 and 2 as 1 pr" and "isn't this a good asset for the ai portal".

Code history was already covered: the nightly Grimwood backup
(`tools/backup_tools/grimwood_backup.ps1`) bundles every repository and copies
the bundles to three places. What lived ONLY on GitHub was:

* pull request bodies (they carry the gate tables and the reasons behind
  changes), issue comments, reviews and review comments;
* release pages and their files: the ODBC driver builds and the beta zips.

Measured before this lane: none of that was on the BBS. Of 108 posts in
`SYSPOST.dbf`, none was a PR or release record; a few lane updates mentioned an
ODBC tag in passing.

## Decisions already made

| # | Decision |
| --- | --- |
| G1 | Owner: build (1) the backup export and (2) the BBS index as one PR. |
| G2 | A BBS post body is capped at 240 bytes, so the BBS holds the INDEX (one thread per merged PR and per release) and the backup's `github.zip` holds the full text and the files. |
| G3 | The shipped index is also an AI portal feed, `feed.github.shipped`, so an onboarding AI can see what shipped without GitHub. It holds no local paths. |
| G4 | A mirror remote (Codeberg or GitLab) is NOT built; it needs an account only the owner can create. Open for his ruling. |

## What was built

| Piece | Path | Does |
| --- | --- | --- |
| Export | `tools/backup_tools/github_export.py` | Every PR of `deraldg/x64base` and `deraldg/dottalkpp` with issue comments, reviews and review comments; every release with notes, `assets.json` (sha256 per file) and the files; `shipped.json`. PR detail is re-fetched only when `updated_at` changes; release files download once into the cache. |
| BBS index | `tools/backup_tools/shipped_bbs_index.py` | One thread per merged PR or published release on `board.notice`, subject `SHIPPED <repo> PR <n>: <title>` or `SHIPPED <repo> REL <tag>: <name>`. The subject prefix is the key: it reads `SYSTHREAD.dbf` and never posts an item twice. After posting it re-reads the store and fails unless every item landed. |
| Nightly wiring | `tools/backup_tools/grimwood_backup.ps1`, step 4b | Runs the export into `github.zip`, writes the feed copy, then posts new SHIPPED threads. `data.zip` is made first since 2026-12-28, so the night's posts are inside the next night's `data.zip`. `-SkipGitHub`, `-SkipShippedBbs`, `-Python` switches. |
| Feed | `labtalk/registries/portal_feeds.yaml`, `feed.github.shipped` | Output `docs/reports/daily/shipped/shipped_latest.json` and `.md` (gitignored, regenerated nightly). |

Cache: `<LocalRoot>\github_cache` (default `D:\backups\grimwood\github_cache`).
It is NOT inside a dated run folder, so pruning never empties it.

## Measurements (Grimwood, Windows, Python 3.15, gh 2.x, 2026-12-10)

* Cold export: 19 PRs, 14 releases, 28 files, 40.2 MB, 85 s, exit 0.
* Warm export (cache full): 0 PRs and 0 files fetched, 4.3 s, exit 0.
* Shipped index: 12 merged PRs, 14 releases.
* BBS backfill: 26 SHIPPED threads on `board.notice` (threads 51-76). Bodies
  checked in `SYSPOST.dbf`, e.g. thread 76: "Merged 2026-12-10 into development
  by deraldg. AIF-082 AIF-186. Gates: ADVISORY 2, PASS 8.
  https://github.com/deraldg/x64base/pull/15 Full text in the nightly
  github.zip."
* Re-run: "26 shipped items, 26 already on the BBS, 0 pending".

### Feed proof

`docs/reports/daily/shipped/shipped_latest.json`, generated 2026-12-10, sha256
`85aed8a1c58e682da7b91c0ae0ab9752d9044ab70de24584f5339e739df375e3`;
and `shipped_latest.md` from the same run, sha256
`45837894d5b7ef1c65cea89e2d3163db8ac9e595a75da93ef1fa5f28152529ce`.
The feed is `run_scoped`: each nightly run supersedes this snapshot, and the
validator then reports `ATTESTATION_STALE`, which means "re-pin", not "broken".

## Defect found and fixed while testing

The first reader of `SYSTHREAD.dbf` summed field widths from byte 32. The BBS
store is the x64 flavour (signature `0x64`), whose header has two extra 32-byte
blocks before the field descriptors, so the SUBJECT column was read from the
wrong offset, every item looked unposted, and two re-runs posted PR 1 again
(threads 77 and 78). The reader now takes each column's displacement from its
descriptor (bytes 12-15), which x64 and FoxPro both fill. Threads 77 and 78 were
closed with `BBS CLOSE`; they no longer list on the board. Lesson for any other
tool that reads a store DBF by hand: use the descriptor displacement.

## Open for the owner

* **Posting identity.** The nightly job posts as `member.ai.claude.cowork`,
  using that member's token file. A service member (as `member.svc.contract_audit`
  is for the weekly audit) would be more honest for an unattended job: mint
  `member.svc.backup` and run the backup with `-BbsMember member.svc.backup`.
* **Board.** There is no BBS command to create a board, so SHIPPED threads go on
  `board.notice`. A dedicated `board.shipped` needs a SYSBOARD row.
* **Mirror remote** (G4).

## Restore

Everything else in a backup: `BACKUP_AND_RESTORE_RUNBOOK_V1.md`. The wider backup design,
approved 2026-12-28: `BACKUP_DESIGN_RECORD_V1.md`.

Unzip `github.zip` from any backup copy (D:, Dropbox, E:). `shipped.json` lists
what shipped; `<owner>__<repo>/pulls/<n>.json` has the full PR;
`<owner>__<repo>/releases/<tag>/assets/` has the release files, checked against
`assets.json`.
