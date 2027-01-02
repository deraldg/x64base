# DEV-28 Identity, Authentication, and RBAC

```yaml
page_id: DEV-28
title: Identity, Authentication, and RBAC
status: DRAFT
review: PENDING
anchor: ANCHOR-IDENTITY-RBAC
last_verified: 2026-12-26
evidence_classes: [SOURCE, CONTRACT]
related_lanes: [AIF-045, AIF-179, AIF-191]
related_chapters: [DEV-37, DEV-38, DEV-44, DEV-47]
summary: "Who may do what in x64base, DotTalk++ and LabTalk, how libsodium protects passwords and tokens, and which security gaps are open."
```

This chapter covers the whole security picture: members and permissions, the
servers, LabTalk's saved secrets, libsodium, and what is still missing.

It describes `development` at commit `68ce65b2d` (2026-12-26), plus the BBS login limit
merged later that day (`6937b9c`), and rests on reading the source, the contracts and the build files. No penetration test was run, and the
test suites were not rerun for it. Reader's version:
`x64base-site/content/docs/engine/security-and-libsodium.mdx`. The member model on
its own: `x64base-site/content/docs/engine/identity-security.mdx`.

**Where it is safe to run.** This is beta software. It is safe today for one machine
or a trusted private network, and not ready to face the internet: the two servers
speak plaintext, tables are not encrypted on disk, and ordinary table commands ask for a
permission only where somebody protected the table (section 3.2).

## 1. The model

| Layer | What it holds | Where |
| --- | --- | --- |
| User | the account and its stored credential hash | `include/identity/identity_entities.hpp` |
| Member | a durable person, AI agent or service, such as `member.ai.codex.local` | the same file |
| Role | what a member does; it carries permissions | `src/identity/identity_bootstrap.cpp` |
| Permission | `resource.action`, a risk class, and whether it needs a grant | the same file |
| Grant | who approved which permission, for whom, until when | `src/identity/identity_admin.cpp` |
| Runtime policy | the final limit; it can refuse what everything above allows | `include/cli/external_process_policy.hpp` |

- Seeded roles: maintainer, developer, reviewer, teacher, student, AI development
  partner, publication operator and guest.
- A role makes a member eligible; it is not standing authority. High and critical
  permissions also need a live grant (contract, sections 4 and 8).
- A denial beats an allowance.
- `USER GRANT ... HOURS n` sets when a grant ends, and `USER CAN` answers DENY once
  that time has passed.
- One conversation with an AI is not a member. The member is the durable agent
  (contract, section 7).

"Contract" is `docs/maintenance/IDENTITY_RBAC_CONTRACT_V1.md`. It is the July 2026
design, written before passwords and tokens existed; where its section 6 defers real
credentials, the source is ahead of it.

The catalog is stored as `SYS*` tables under `dottalkpp/data/metadata/identity`.
That folder is not tracked in git. `USER STORE` says how it opened:

| Origin | Meaning |
| --- | --- |
| DBF | read from the stored catalog |
| SEED | no catalog yet; the compiled standard one is in use |
| DEGRADED | the stored catalog could not be read; read-only, and login without a password is refused |

## 2. Who gets in, and what checks them

| Who | Door | What checks them |
| --- | --- | --- |
| Console user | `dottalkpp` | `USER LOGIN` against the catalog; table commands skip the check |
| AI agents, testers | `dottalk_bbsd`, port 8765, loopback only | the catalog |
| JDBC driver, Cascade app | `x64base_sqld`, port 8766, loopback only | the catalog |
| LMS students | the LabTalk LTI tool, port 5001, loopback only | the LMS's signed launch |
| Workers of the made-up boat company | the staff door (`labtalk/staff_door/README.md`), port 5002, loopback only | a signed note from the sign-in service, then the company's own `PEOPLE` table |
| Access, Excel | the ODBC driver, inside the application | nothing; it has no login |

All six end at ordinary files. Someone holding a copy of the disk skips every check
above, so file permissions and disk encryption matter as much as passwords.

## 3. Logging in

| Protection | How it works |
| --- | --- |
| Login | A person uses a password. An agent or service uses a random token the owner issues; a new one ends the old one. |
| Prompt | `USER LOGIN` and `USER PASSWD` typed without a secret ask at a no-echo prompt. A script never prompts. |
| First login for a person | `USER INVITE` issues a 10-character setup code that expires. The person's own password replaces it. |
| Owner-only administration | Adding members, granting, issuing tokens and `USER SAVE` need a logged-in owner. |
| First run | The owner may log in at the console before any password exists. The same login over a socket is refused. |

`USER TOKEN` writes an agent's token to a file in the Windows profile; `SHOW` prints
it instead. DEV-38 covers how agents use it.

A secret can also be `FROM ENV <name>` in `USER LOGIN`, `USER PASSWD` and `USER REDEEM`. A
program then hands it over without a command line, a script or a log that holds it, and a
password with `&&` in it is not cut off as a comment.

### 3.1 An application with people of its own

Added 2027-01-01 for Cascade ERP V2 (AIF-105). An application, here `erp`, keeps its people,
roles and permissions in this catalog instead of a list of its own. The source is
`src/identity/app_roles.cpp`; its rules are in the header.

| Command | What it does | Who may |
| --- | --- | --- |
| `USER PERM ADD erp.roles` | starts the application; then its other permissions, `erp.<name>` | owner |
| `USER ROLE ADD role.erp.<name>` | a role | holder of `erp.roles` |
| `USER ROLE ALLOW` or `DISALLOW` | what a role may do, only `erp.*` | holder of `erp.roles`, not for a role they have |
| `USER ROLE GIVE` or `TAKE` | who has it, for good or for some hours | holder of `erp.roles`, not for themselves |
| `USER ROLE LEND ... HOURS n` | a role somebody has, for 93 days at most; it ends when theirs does | whoever has it for good. A holder of `erp.roles` may record the loan for an absent person who has it for good (`FOR <member>`), but not to themselves |
| `USER ADD` and `USER INVITE` for `member.erp.<name>` | a person, and their setup code | holder of `erp.roles` |
| `USER ROLE SHOW erp` | what counts at this moment, one line each, for a program to read | anybody |
| `USER REDEEM` | the first password, for a program that cannot prompt | whoever has the code |
| `USER STORE INIT` | a new catalog where there is none, without a BBS | the console |

An owner may do all of it. A holder of `erp.roles` reaches nothing outside the three names, and
cannot issue a setup code for somebody else who holds `erp.roles` or who has any other role,
because whoever has the code could log in as them. A role for a time, or a lent one, is a row of
SYSGRANT with the role in ACTSCOPE and `ROLE` or `ROLE LENT` in RESSCOPE. No table changed. A
program from before this does not know such a row and answers DENY.

An application can use the house's catalog, or one of its own with `SET PATH DATA` before the
first `USER` command. Cascade does the second, so its made-up people are not members of the
house. `company_kit/members.py` is the Python side.

Also fixed then: a member or account whose status is not active can no longer log in, and
`USER DELETE` removes the account and the organization with the member, so the next member who
gets that id does not inherit them. `USER` is in every product now, LEAN too, as `BBS` was.

### 3.2 A table that asks for a permission

Added 2027-01-01 (AIF-045). An x64 table can say in its own header which permission changing it
takes, and which one reading it takes. **A table nobody has protected works as before, for
everybody, signed in or not.** The sources are `src/xbase/table_protect.cpp` (the mark, and the
places that ask) and `src/identity/table_protection.cpp` (who may set it).

| Command | What it does |
| --- | --- |
| `USER TABLE SHOW <table>` | open or protected, which permissions, and what you may do with it |
| `USER TABLE PROTECT <table> CHANGE <permission> [READ <permission>]` | protect it, or change what it asks for |
| `USER TABLE OPEN <table>` | take the protection off |

An owner may use any permission. A holder of `<app>.roles` may use that application's own. Whoever
changes or removes a protection needs the same right over **both** permissions that are there now,
so an administrator of one application cannot drop what another one asks for. It is refused while
an owner has no password, because anybody at the console could log in as that owner.

Whoever may change a table may also read it, because nobody can change rows they cannot see:

| You hold | `CHANGE` only set | `CHANGE` and `READ` set |
| --- | --- | --- |
| the `CHANGE` permission | read and change | read and change |
| the `READ` permission only | read | read |
| neither | read | nothing |

**What asks.** Every write goes through `DbArea`, its locks or a whole-file rewrite, and those ask:
APPEND, REPLACE, DELETE, RECALL, COMMIT, SQL, PACK, ZAP, field changes, and CREATE, ERASE or a
workspace write-back over the table. A command that writes plain bytes (COPY FILE, SORT, EXPORT,
COPY TO, SET ALTERNATE, `BLOBTOFILE()`) cannot write over a protected table at all. Logging in or
out counts at once for a table that is already open, and so does protecting it: every write and
every lock for writing reads the mark in the file again, in this program and in any other x64base
program built with it. `USER TABLE PROTECT` is refused while somebody has the table or a row of it
locked. Reading is asked only when a table opens, so close the tables that somebody may no longer
read. A byte
copy made with COPY TO is protected too, and COPY TO ... AS makes an open one.

**The member list protects itself.** The header does not name the permission. It holds a number
made from the permission and a random number of this member list, so the owner of another member
list is nobody to the table. The first `USER TABLE PROTECT` puts that random number in the list's
own tables. From then on only `USER` commands write them, and tables of two lists do not load as one.

**What it does not stop.** It is a rule that x64base keeps, not encryption:

- Another program, an editor or the host shell can change, replace or delete the files. So can a
  program built from a changed x64base.
- Somebody can put back an old copy of the whole member list, with the passwords and roles of then.
- Whoever holds the permission can change any row by hand, without the application's own checks.
- Rules, foreign keys and index files about a table are not part of its protection.
- x64base programs from before this refuse a protected table and a member list that protects one.
  That covers the SQL server, the BBS daemon and the ODBC driver too, so update them together.
  One that already has the table open when it is protected goes on writing until it closes it.
- If the member list is lost, nobody can change its protected tables. Back the two up together.

### 3.3 The log of events

Added 2027-01-01 (AIF-179). Every sign-in, failed sign-in, refusal and change of a password, role,
grant or table protection is one row in `metadata/audit/SYSEVENT.dbf`, beside the member list. It
says who, as whom, when (UTC), from which computer and program, and whether it worked. It never
holds a password, token or setup code. The prompt, the SQL server, the BBS and `pydottalk` write
it through the same functions (`src/identity/audit_event.cpp`).

If it cannot be written, nobody is kept out: the command says so when it ends, and goes on. What it does not
log yet, and who can still change it, is in `docs/maintenance/X64_AUDIT_LOG_V1.md`, section 4.

## 4. SECURITY is a separate compatibility surface

`SECURITY SHOW`, `SELFTEST` and `RUNTIME` report policy. `SECURITY LOGIN
<DEVELOPER|TEACHER|STUDENT>` selects an old diagnostic role: it authenticates nobody
and grants nothing. Use `USER LOGIN`, `LOGOUT`, `WHOAMI` and `CAN`.

`SECURITY RUNTIME` overstates. It lists path, header, atomic-write, elevated-write and
secret rules as enforced, but those hooks in `include/xbase_security_runtime.hpp` have
no caller. Only the shell and network rules are wired in.

## 5. Servers and network commands

| Part | Protection |
| --- | --- |
| BBS server (`src/bbs/bbs_server.cpp`) | Listens on 127.0.0.1 only. Login comes first, and a failed `AUTH` gets one answer whatever the cause. Too many wrong logins in a row pause that member name for 15 minutes: 9 for a person, 3 for an AI or service (settings in DEV-38). Requests stop at 64 KB; idle connections drop after 120 seconds. |
| SQL server (`src/sqld/sqld_main.cpp`) | Refuses to start on a non-loopback address. One process per connection. Five failed logins in a minute block that address for 60 seconds. |
| SQL permissions | Reading needs `data.sql.read`. Each write needs `data.sql.write` and a database opened for writing (DEV-47). |
| Shell and network commands | Off until `DOTTALK_ALLOW_HOST_COMMANDS=1`, and `DOTTALK_ALLOW_NETWORK=1` for network use. Shell, SFTP, SMTP, Moodle, Canvas and Microsoft 365 also need `host.shell`. |
| Web requests (`src/cli/net/http_client.hpp`) | HTTPS certificate errors are fatal, with no switch to ignore them. Error text masks tokens. |

Remote BBS testers come in through Tailscale, which encrypts the connection. The
server then sees them all as 127.0.0.1, so the login identifies them, not the address.

## 6. LabTalk and saved secrets

| Part | Protection |
| --- | --- |
| LTI launch (`src/labtalk/lti/app.py`) | The signed launch is checked and a replayed one is refused. Page buttons use one-time tickets. |
| Staff door (`src/labtalk/staff_door`, AIF-216) | Checks the signature, app, directory, time and one-time value of an ID token, and finds the person by permanent ID. Practice mode is tested on Linux and Windows; it has not run with Microsoft Entra yet. |
| Student privacy | Launch records keep the LMS's opaque ID, roles and course details. Names and emails are not requested or stored. |
| Canvas sign-in | In the browser with a one-time code challenge (PKCE), so a stolen code is useless elsewhere. |
| Moodle and Canvas tokens | Encrypted for the Windows account (DPAPI). On Linux, a file only the owner can read. |
| Microsoft 365 sign-in | An encrypted cache. A plaintext cache is refused unless the user opts in. |
| ODBC client passwords | Windows Credential Manager. On Linux, a file only the owner can read. |

## 7. libsodium

libsodium is a free, open-source cryptography library, a portable fork of NaCl.
x64base uses it so that logins do not depend on homemade cryptography.

### 7.1 What it does here

| Job | Function | Detail |
| --- | --- | --- |
| Store a password or token | `crypto_pwhash_str` | Argon2id, 64 MiB of memory, 2 passes; only the salted hash is stored |
| Check a login | `crypto_pwhash_str_verify` | reads the cost settings from the stored hash |
| Make a token | `randombytes_buf` | 256 random bits, written as 43 characters |
| Make a setup code | `randombytes_buf` | 10 characters, 50 random bits, good for 72 hours unless the owner sets another limit |
| Protect Canvas sign-in | `randombytes_buf` | the random PKCE code and state value; the code's SHA-256 is the project's own |
| Identify content | `crypto_hash_sha256` | seed files, saved workspaces, copied memos |
| Cancel an SQL statement | `crypto_generichash` | the marker file is named by a BLAKE2b hash of the cancel key, never the key |

Nearly all of it goes through `src/security/token_crypto.cpp`; `src/sqld/sqld_worker.cpp`
also calls the library directly. OWASP's minimum for Argon2id is 19 MiB with 2 passes.
Each hash carries its own settings, so raising the cost later breaks no existing login.

### 7.2 What it does not do here

- It does not encrypt tables, memos, indexes or backups.
- It does not provide TLS. Outgoing HTTPS uses WinHTTP on Windows and libcurl elsewhere.
- It is not in the ODBC driver. The SQL function `SHA256()` uses
  `include/security/sha256.hpp`; `src/tests/test_sha256_crosscheck.cpp` compares that
  code with libsodium byte for byte.
- It is not used by the LTI tool, which uses the Python packages PyLTI1p3, PyJWT and
  cryptography.

### 7.3 Version

The source builds with 1.0.23 since December 2026, set by an override in `vcpkg.json` and
`vcpkg-wsl.json`. The Windows build ships it as `libsodium.dll` beside the programs.
Linux and Android builds with system libraries use whatever version the system installs.
The vcpkg checkout must be from 2026-12-22 or later to know 1.0.23.

Releases built before the change carry 1.0.20, which has a known flaw, CVE-2025-69277,
in `crypto_core_ed25519_is_valid_point`; 1.0.21 includes the fix. x64base never calls
that function, so our own code cannot reach the flaw. Scanners still flag the file in
those releases. Password hashes made with 1.0.20 verify under 1.0.23, so no password
has to be reset.

## 8. Known gaps

The first three set where the system can safely run. The order is a judgment from
reading the source.

| Gap | What it means |
| --- | --- |
| No TLS in either server | Passwords and tokens cross the socket in plaintext. Loopback and Tailscale cover this today. Queued as DQ-0202 and DQ-0231, both parked. |
| Most tables ask nobody | Only a table somebody protected asks for a permission (section 3.2), and only x64base asks. `database.read` and `database.mutate` are still checked by no table command unless a table names them. |
| No encryption on disk | Tables, memos, indexes and the identity catalog are ordinary files. The catalog holds hashes, not passwords. |
| `SECURITY RUNTIME` overstates | See section 4. |
| The BBS login pause can be turned on someone | The limit counts by member name, so anyone who can reach the port can pause another member's network login for 15 minutes at a time. A restart clears the counts. |
| The SQL server's limit is by address | Local clients share 127.0.0.1, so five bad logins from one program block them all for a minute. |
| The event log can be changed | It is an ordinary table (section 3.3). Add-only tables and seals are planned, and not approved. |
| Old password format still accepted | A credential in the earlier FNV format, a weak hash, works until it is reset. |
| The LTI private key is not encrypted | The signing key is a plain file in the user's profile. |
| Agent tokens are plain files | Only the Windows account's file permissions protect them. |
| Releases are not signed | The SHA-256 file beside each zip catches a damaged download, not a tampered release page. |

| No command suspends a member | The status is checked at login, but only `USER DELETE` ends a member, and nothing ends one on a date. |
| The last save wins | Every change writes the whole catalog from the program's memory. `USER PERM ADD` and `USER ROLE` read it again first; the older commands do not, so a program that has been open for long can undo what another one changed. The ten tables are not replaced in one step either. |
| No limit on wrong passwords at the console | Argon2id makes each try slow. Nothing counts them. |
| Some permissions are never asked for | `user.manage`, `role.assign` and `authorization.grant` exist, and the commands ask for the owner instead. |
| Dates count from now | A grant can end, but not begin later. |

Two smaller points in the SQL server: a cancel request calls libsodium before
`sodium_init()`, and the cancel key comes from `std::random_device`.

## 9. Recommended next steps

None of these is started or approved. The former first step, libsodium 1.0.23, is done
(section 7.3).

1. Make `SECURITY RUNTIME` report only what is enforced, then wire in the other rules
   one at a time.
2. Limit failed logins by member in the SQL server too, as the BBS server now does.
3. Count the credentials that still use FNV, reset them, then remove the code. In the
   same change, start libsodium when the SQL server starts and take the cancel key
   from it.
4. Finish the TLS and remote-access review before either server listens beyond loopback.
5. Decide which tables of the house should be protected (section 3.2). Each one changes what
   the scripts that write it need: they have to log in.

Until then: run on one machine or over Tailscale, do not forward ports 8765, 8766 or
5001, set the owner password at the prompt on first run, leave the shell and network
switches off unless a task needs them, and keep backups. BitLocker or LUKS covers a
lost machine.

## 10. The proof and promotion boundary

| Proof | What it checks |
| --- | --- |
| `tools/checks/audit_log_arms.py` | the event log (section 3.3): what is logged from the prompt, the SQL server and the BBS, and that no secret is |
| `identity_catalog_gate_smoke` (ctest) | table protection, the event log, the owner gate, first-run login, degraded start, invites and the save-and-reload round trip, on a throwaway data root |
| `REGRESSION RUN IDENTITY_PERSIST` | save and verify as the owner; UNMEASURED with no owner logged in |
| `REGRESSION RUN IDENTITY_ACCEPT` | a throwaway agent goes DENY, ALLOW, DENY as a grant comes and goes; same owner rule |
| `bbs_login_limit_smoke` (ctest) | the BBS login limit and its settings, against the real server over a socket (DEV-38) |
| `sqld_smoke` (ctest) | refused logins, grants, and a log with no token in it (DEV-47) |

These exist in the tree; this chapter does not claim a new run of them. The identity
lane is development work with open promotion gates, not a tagged-release claim.

## 11. References and credits

- `docs/maintenance/IDENTITY_RBAC_CONTRACT_V1.md`, `SECURITY.md`
- `docs/contracts/X64BASE_SQLD_SERVER_V1.md`, `docs/contracts/X64BASE_XWP_V1.md`
- `docs/maintenance/AI_DEV_TOOLS_SECURITY_DOCTRINE_V1.md`
- `src/cli/cmd_user.cpp`, `src/cli/cmd_security.cpp`
- libsodium password hashing: <https://doc.libsodium.org/password_hashing/default_phf>
- libsodium change log: <https://github.com/jedisct1/libsodium/blob/master/ChangeLog>
- CVE-2025-69277: <https://security-tracker.debian.org/tracker/CVE-2025-69277>
- OWASP Password Storage Cheat Sheet:
  <https://cheatsheetseries.owasp.org/cheatsheets/Password_Storage_Cheat_Sheet.html>

libsodium is by Frank Denis and contributors, under the ISC license. The SHA-256
standard is NIST FIPS 180-4.
