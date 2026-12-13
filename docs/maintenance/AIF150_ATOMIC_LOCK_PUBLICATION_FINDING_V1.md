# AIF-150 -- atomic lock publication was fixed before it was directly raced

Status: review-needed, runtime-proven on Windows, not pushed

Owner: `member.derald`

Author: `member.ai.codex.local`

Related lane: AIF-074 SQLsel P4.2/P4.3

## Finding

SQLsel's two-table read fence exposed a pre-existing defect in the shared xBase
lock primitive. The former `exists()` followed by truncating file creation was
a time-of-check/time-of-use race: two processes could both observe no sidecar,
both report acquisition, and the later writer could replace the live owner's
identity. Commit `240240faf` replaced that sequence with atomic
`CREATE_NEW`/`O_EXCL` publication.

The five-arm native protocol test added with that fix checked real table and
record sidecars, fail-closed owner parsing, the table/record handshake, and
same-owner re-entry. It did not release two real processes against the same
absent sidecar. The source mechanism was corrected, but the defining race had
no direct regression.

## Repair to the proof

`src/tests/test_lock_protocol.cpp` now has a sixth arm. For sixteen rounds it:

1. starts two child processes with different owner identities;
2. waits until both children announce readiness;
3. releases both through one filesystem start gate;
4. requires exactly one successful `try_lock_table()` result;
5. reads the live sidecar from a third process context and requires the stored
   owner to equal the winner; and
6. holds the winner until inspection, releases it, waits for both children,
   and requires the sidecar to self-erase.

This is a protocol regression, not a SQLsel-only test. SQLsel is how the defect
was found; every table lock, record lock, and FLOCK consumer depends on the
same publication primitive.

## Evidence

Runtime, Windows MSVC Release build, 2026-09-03:

```text
lock_protocol: PASS -- table/record handshake and atomic publication 6/6
```

Mutation test: the Windows publication branch was temporarily changed to the
old check-then-create shape, with a 25 ms post-check delay and overwrite-capable
creation. The new arm failed in every round with both children reporting `WIN`;
some rounds also observed a missing or overwritten owner. Exit status was 1.
The mutation was removed, the atomic source restored, and the target rebuilt.

## Limits

- The synchronized race was run on Windows. The child-process harness includes
  a POSIX `fork`/`exec` path, but that path has not yet been built or run here.
- Filesystem sidecars remain a cooperative protocol, not an OS byte-range lock
  and not MVCC.
- This record does not widen SQLsel's transaction claim. A JOIN gets a
  statement read fence across two tables; it does not gain cross-table write
  atomicity.

## Review disposition

Ships local and review-needed. The author does not self-approve. No push or
publication is authorized by this record.

## Addendum 2026-12-12: OI-084, a lock is now published complete

`CREATE_NEW`/`O_EXCL` made creation atomic but still wrote the owner body
AFTER the file existed. A process stopped between the two steps left a 0-byte
sidecar that names no owner, which the fail-closed rule must presume alive,
so it was never reclaimed. Measured on Grimwood 2026-12-12:
`dbf/sandbox/PARLL.dbf.lock` (0 bytes, left when two check runs collided and
one was stopped) failed SQLSEL_PARALLEL in every later run until it was moved
aside by hand. Owner card "Yes, both parts":

1. `write_lock_file` writes the body to a temp file in the lock's folder,
   flushes it, then publishes it under the lock name with an operation that
   fails if the name exists (Windows `MoveFileExW` without
   `MOVEFILE_REPLACE_EXISTING`; POSIX `link()`). Exclusion is unchanged and a
   lock is never visible empty. POSIX filesystems without hard links fall
   back to the old create-then-write path. The temp name (`.x64lock-<pid>-<n>.tmp`)
   is deliberately OUTSIDE the `<table>.lock.` namespace: the first version
   named it after the lock, `foreign_sidecars()` read it as a record lock, and
   this file's race arm went red 5 of 20 runs. The race arm caught it.
2. A 0-byte sidecar older than 10 seconds is reclaimed (table lock, record or
   reader sidecar) with one stderr line naming it. A sidecar that carries any
   owner text still follows the fail-closed rule and is never reclaimed on age.

Proof: arm G9 of `src/tests/test_lock_protocol.cpp` (fresh empty table lock
respected, aged one reclaimed and retaken by the caller; the same for an empty
record sidecar under a table fence; no temp file left), 30 of 30 runs green on
Linux; and a planted aged `PARLL.dbf.lock` makes SQLSEL_PARALLEL FAIL on the
old build and PASS on the new one.
