# FINDING -- USER SAVE WRITES THE IDENTITY CATALOG WITHOUT THE OWNER GATE

    Found     : 2026-12-03, by the owner (member.derald), in an interactive
                dottalkpp session acting as member.public (unauthenticated,
                role STUDENT). USER ADD, USER GRANT and USER TOKEN were
                refused with "requires an authenticated owner"; USER SAVE in
                the same session succeeded and wrote the catalog to
                dottalkpp/data/metadata/identity.
    Traced    : 2026-12-03, Claude (claude.ai project thread), by reading
                source at development fcafdde33. NOT yet reproduced by a
                regression; every claim below is a source read unless it
                says "measured".
    Lane      : AIF-179, lane identity-catalog-write-gate, claimed
                2026-12-03 with session_coordinator.py claim-aif (run
                CLAUDE-20261203-OI049). Raised as OI-049 and promoted the
                same day, so OPEN_ITEMS carries no row (its promote rule).
    AUTHORIZATION: owner said "yes" to logging this finding, then approved
                the fix (2026-12-03): owner gate on SAVE and VERIFY, SAVE
                refuses read-only and free paths, no passwordless login when
                degraded or over the socket. History purge NOT authorized.

## 1. The defect in one sentence

Every identity mutator in `src/identity/identity_admin.cpp` opens with
`require_owner()` (`:53`), and the one sanctioned write path,
`persist_identity_store()` (`identity_bootstrap.cpp`), refuses when the store
booted read-only -- but `USER SAVE` and `USER VERIFY` call
`save_identity_tables()` directly from the CLI layer and pass through NEITHER
check.

## 2. Where

| Verb | Dispatch | Body | Owner gate | Read-only check | Writes |
| --- | --- | --- | --- | --- | --- |
| USER SAVE [dir] | `src/cli/cmd_user.cpp:567` | `user_save`, `:140` | none | none | nine SYS* tables at `dir` (default `data/metadata/identity`) |
| USER VERIFY [dir] | `:569` | `user_verify`, `:415` | none | n/a | nine SYS* tables at `dir + "_verify"` |
| USER LOAD [dir] | `:568` | `user_load`, `:150` | none | n/a | nothing (loads into a local, prints counts) |

Contrast, all gated: ADD, ORG ADD/BIND/BACKFILL, APPROVE, DENY, REVOKE, GRANT,
UNGRANT, TOKEN, DELETE (`require_owner`); REQUEST (owner or self); PASSWD
(owner, self, or fresh-system bootstrap); AS (owner).

`save_identity_tables()` (`src/identity/identity_dbf_store.cpp:130`) creates
the target directory, then DELETES and recreates each table (`create_table`,
`fs::remove` at `:96-98`) before refilling it. The comment at `:147` already
says this rewrite is not fenced.

## 3. Why it matters, worst first

**3a. Degraded startup: an unauthenticated SAVE replaces the real catalog
with the seed, and the seed's owner has no password.** When `SYSUSER.dbf`
exists but fails to load, boot falls back to `build_seed()` read-only and
leaves the DBF untouched on purpose (`identity_bootstrap.cpp:251`, "DBF
untouched"). `USER SAVE` ignores that flag and writes the seed over the real
tables, destroying the real credentials, members and grants. Seed users carry
an empty `credential_ref`, and `login()` lets ANY caller log in as an
owner-class member whose credential is empty (`identity_admin.cpp:484`,
the bootstrap branch checks the TARGET is owner, not who is asking). After
the overwrite the next boot is `DBF (authoritative)` with that empty owner
credential, so the bypass becomes permanent: any console user can
`USER LOGIN member.derald`, and the BBS daemon's `AUTH member.derald <any
token>` succeeds because the daemon authenticates through the same `login()`
(`src/bbs/bbs_server.cpp:355`). Chain: member.public -> USER SAVE ->
restart -> owner.

Note the bootstrap-login half is live in degraded mode even WITHOUT a SAVE:
the in-memory seed also has an empty owner credential for as long as the
process runs degraded.

**3b. Arbitrary-path write and credential copy.** `USER SAVE <dir>` and
`USER VERIFY <dir>` accept any path. Effects: create directories anywhere the
process can write; delete and recreate any file named SYSUSER.dbf,
SYSMEMBER.dbf (etc., and their .dbt/.fpt) in that directory; and write a copy
of `SYSUSER.CRED` -- the Argon2id hashes -- wherever the caller chose,
including a shared or published folder. That moves offline-crackable
material out of the protected location without authentication.

**3c. Lost update across processes.** The booted store is cached once per
process (`booted()`). A long-lived shell that runs `USER SAVE` writes ITS
snapshot over changes another process persisted since it booted (a token
issued in a second shell, a grant approved elsewhere). Unauthenticated
members can therefore roll back an owner's later change.

**3d. Normal mode, default dir, same process:** effectively an idempotent
rewrite, because every gated mutator already persisted. Lowest impact, and
the likely reason this slipped: SAVE was written as a persistence PROOF verb
(APH-5) before 2d added the owner gate, and 2d gated the admin verbs only.

## 4. What is NOT exposed

- **BBS daemon:** `handle_conn` (`bbs_server.cpp:345-370`) dispatches only
  CHAT, BBS, SHUTDOWN (owner-only) and QUIT; anything else is "ERR unknown
  command". There is no USER verb over the socket. The daemon is exposed only
  to the 3a consequence (bootstrap login), not to SAVE itself.
- **USER LOAD** writes nothing. It will read any path and print row counts;
  noted, not ruled.
- Read-only verbs (LIST, ROLES, PERMS, WHOAMI, STORE, ORGS, CAN ... FOR any
  member) are ungated by design ("report modes are read-only",
  `include/dotref.hpp:56`). Roster disclosure to member.public is a policy
  question, not part of this defect.

## 5. Why the fix is not a one-liner

`dottalkpp/data/scripts/dotscript/identity_persistence_regression.dts`
(`REGRESSION RUN IDENTITY_PERSIST`, registered at `cmd_regression.cpp:733`)
runs `USER SAVE`, `USER LOAD`, `USER VERIFY` as the boot identity,
member.public. Gating SAVE/VERIFY turns that proof red. The spec must move to
an authenticated identity -- the AIF-156 `ActingIdentityBracket` in
`cmd_regression.cpp` is the existing precedent -- or to a sandbox directory
the gate permits.

## 6. Recommendation (gold standard)

1. **Owner gate on SAVE and VERIFY.** Same rule as every other identity
   writer: export `require_owner()` (or move SAVE/VERIFY into
   `identity_admin` as `save_catalog()` / `verify_catalog()`) and call it
   first. Prefer this over a new `identity.save` permission: a grantable
   permission would create a second, delegable route to copying credential
   hashes, and nothing needs one. Owner-only matches the existing
   least-privilege rule for the catalog.
2. **Honor the read-only flag.** SAVE to the live directory must refuse when
   `identity_store_writable()` is false, exactly as `persist_identity_store()`
   does. Simplest correct form: SAVE with no argument calls
   `persist_identity_store()`.
3. **Constrain the path.** Drop the free `dir` argument from SAVE, or confine
   it under `DATA/metadata/` (canonicalized, no `..`). VERIFY should write to
   a temp/sandbox directory it removes afterwards, not to a caller-chosen
   sibling.
4. **Close the bootstrap hole separately (adjacent, same root idea).**
   Refuse credential-less bootstrap login when the store origin is
   `DegradedSeed`, and never accept bootstrap login over the BBS socket
   (remote AUTH should require a real credential in every mode).
5. **Regression:** move IDENTITY_PERSIST under an authenticated bracket, and
   add a negative spec: as member.public, `USER SAVE` and `USER VERIFY` must
   print the owner-gate refusal and leave the directory's mtimes unchanged.

## 7. Adjacent finding found while checking: the hashes are in git history

Commit b8703c305 ("Gitignore the identity catalog: SYSUSER.CRED now holds
credential hashes") added `/dottalkpp/data/metadata/identity/` to
`.gitignore` but did not `git rm --cached` the tables; it COMMITTED new
versions of them instead. Measured 2026-12-03: `git show
HEAD:dottalkpp/data/metadata/identity/SYSUSER.dbf` contains two Argon2id
credential strings (for user.derald and user.ai.codex.local); 2fa18b88b
contained none. b8703c305 is on `origin/development`. The ten tables are
still tracked, which is why `git status` shows them modified despite the
ignore rule.

Recommended: `git rm --cached -r dottalkpp/data/metadata/identity` in its own
commit; rotate the owner password (USER PASSWD) and reissue the Codex token
(USER TOKEN member.ai.codex.local). Argon2id slows cracking but does not make
a published hash safe for a guessable password; the random token's hash is
low risk, but reissue is cheap. Rewriting development history is an owner
decision and is not needed if the credentials are rotated.

## 8. How to verify (once fixed)

    USER LOGOUT
    USER SAVE                      -> refused, owner gate
    USER VERIFY                    -> refused, owner gate
    USER SAVE C:\temp\x            -> refused; C:\temp\x not created
    REGRESSION RUN IDENTITY_PERSIST  -> PASS under the authenticated bracket

## 9. The fix (AIF-179), as landed in the working tree 2026-12-03

| Change | Where |
| --- | --- |
| `save_catalog()`: owner gate, refuses a read-only (degraded) store, writes only to `default_identity_dir()` via `persist_identity_store()` | `src/identity/identity_admin.cpp`, declared in `include/identity/identity_admin.hpp` |
| `require_owner_principal()`: the existing gate, exported for the CLI | same |
| `USER SAVE` calls `save_catalog()`; any argument is refused ("takes no path") | `src/cli/cmd_user.cpp` |
| `USER VERIFY` is owner-only, refuses an argument, and round-trips through a private dir under the system temp root that is removed on exit | `src/cli/cmd_user.cpp` |
| `login(..., LoginChannel)`: the credential-less bootstrap branch is refused over the socket and when the store booted `DegradedSeed`; console first-run bootstrap is unchanged | `src/identity/identity_admin.cpp` |
| The BBS daemon authenticates with `LoginChannel::Socket` | `src/bbs/bbs_server.cpp` |
| `identity_catalog_gate_smoke` ctest: G1 bootstrap predicate, G2 anon SAVE refused and SYSUSER.dbf untouched, G3 socket bootstrap refused, G4 console bootstrap + owner SAVE, G5 APH-5 round-trip, G6 unreadable catalog boots degraded and is left byte-identical | `src/tools/identity_catalog_gate_smoke.cpp`, `CMakeLists.txt` |
| IDENTITY_PERSIST inherits the operator session (the IDENTITY_ACCEPT rule, c46bf153d) and adds two "takes no path" refusals that must appear in every session | `identity_persistence_regression.dts`, its description in `src/cli/cmd_regression.cpp` |

**Why not the AIF-156 bracket.** `ActingIdentityBracket` swaps only the
ACTING member, to member.ai.regression. The owner gate checks the
authenticated PRINCIPAL, which the bracket does not touch, and
member.ai.regression is not owner-class. Carrying the regression through it
would need a delegable save permission (rejected in section 6) or a test-only
bypass. The house already settled this for IDENTITY_ACCEPT: owner-gated specs
inherit the operator's session and read a refusal as unrun.

**Left as is:** USER LOAD still reads any path (report-only, writes nothing).
The help and comment harvests (`HELP_LINE.dbf`, `SRCLINE.dbf`, ...) still show
the old `[dir]` usage until the next help rebuild regenerates them.

**Verified so far:** the four changed C++ files and the smoke pass a
`g++ -std=c++20 -fsyntax-only` check. NOT yet built with MSVC, not yet run.
