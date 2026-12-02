# Peer review: AIF-177 ODBC read-only + connection slice (2026-12-01)

Reviewer: Claude (Anthropic), at maintainer request (member.derald).
Subject: CODEX-20261201-ODBC-003 (native read-only) and the follow-on, unclosed
handle/diagnostics/connection slice in `bindings/odbc/`.
Method: source reading of the working tree plus `build-odbc-spike` test logs.
NOT built or run by the reviewer (no MSVC on the review side).
Status: review findings; nothing in this note is a fix.

## Verdict

Sound design, careful code, but the tree is RED.

- "CTest passed 1/1" is the earlier read-only slice (11:34).
- Latest run, 11:48 (`build-odbc-spike/Testing/Temporary/LastTest.log`):
  `odbc_driver_manager_connection` FAILED. Last printed step was "Second statement
  allocation"; "Disconnect A" never printed, so the process died inside
  `SQLDisconnect` with a statement still allocated.
- The current test still contains that case (`tests/connection_test.cpp:114-116`).

## B1 (blocker): crash on disconnect with a live statement

The driver's own disconnect path (`src/driver.cpp:216-225`) shows no memory error
on reading: children are erased, then the session is reset; no freed `Handle` is
touched. Explicit free-first passes, so the fault likely lies in the Driver
Manager / driver cleanup interplay (for example, the DM calling back for a
statement the driver already erased). Do not fix by guessing:

1. Record the real exit code in hex. CTest said plain "Test Failed", not
   "Exception: SegFault". 0xC0000374 = heap corruption, 0xC0000409 = fast-fail,
   0xC0000005 = access violation.
2. Trace every driver entry point (function, handle type, id) to a file to see
   exactly what the DM calls around and after `SQLDisconnect`.
3. If still unclear, take a dump (`procdump -e`) or run under WinDbg.

Likely fix shape if the DM calls back after disconnect: detach statements in
`SQLDisconnect` rather than erase them, and let the later free succeed.

## Engine (shared C3 surface)

Good: the real guarantee is OS-level (input-only stream); entry-point refusals are
defence in depth. READONLY-attribute negative control and byte readback (instead
of stream failbit) are the right evidence.

- E1. Dead guard / non-discriminating proof. `release_held` looks up
  `book().find(&a)` (`src/xbase/xbase_locks.cpp:690`). A read-only area can never
  enter `book()` because `try_lock_*` now refuse it. So
  `if (!_read_only)` in `DbArea::close()` (`src/xbase/dbarea.cpp:80`) is dead,
  and `session_test.cpp:104` ("Reader close released writer lock") passes with or
  without it. Remove the guard, or stop counting that assertion as evidence.
- E2. `DbArea::supports()` (`dbarea.cpp:208`) ignores `_read_only`: a read-only
  V64 area reports `WriteRows`/`DeleteRows`. No current callers, but SQLSEL
  integration may use it. One-line fix.
- E3. `set()` / `setFieldNull()` still succeed on a read-only area (buffer only);
  `writeCurrent()`/`appendBlank()`/`deleteCurrent()` then return bare `false` with
  no reason. Buffer and disk silently diverge. Gate or document before SQLSEL.

## Driver correctness and compatibility

Strictness is acceptable for a spike, but these will block real clients; make the
choice consciously.

- D1. Only `SQL_DRIVER_NOPROMPT` accepted (`driver.cpp:201`). Excel and others pass
  `SQL_DRIVER_COMPLETE`. Treat COMPLETE/COMPLETE_REQUIRED as NOPROMPT when the
  string is complete; refuse only PROMPT.
- D2. `SQL_ATTR_ACCESS_MODE=READ_WRITE` and non-zero `LOGIN_TIMEOUT` are hard
  errors (`:229-232`). Conventional: accept, substitute, return `01S02` "Option
  value changed"; reads still report READ_ONLY.
- D3. Unknown connection-string keys refused. Good for credential safety, but
  tools append keys (e.g. `APP=`). Consider `DBQ` as an alias for `DATABASE`
  (file-based ODBC convention).
- D4. Diagnostic origins (`:273-274`): `HY` is an ISO CLI class, so class origin
  is "ISO 9075"; "ODBC 3.0" is for `IM` and a listed set of subclasses.
- D5. `SQLConnectW` returns `IM001` (`:143`). `IM` is reserved for the DM; use
  `HYC00`.
- D6. `SQLAllocHandle(SQL_HANDLE_DESC)` returns `SQL_ERROR` with no diagnostic;
  post `HY092` on the parent.
- D7. `SQLFreeHandle` erases the `Handle` while the lambda holds a reference to it
  (`:172`). Safe today; any code added after the erase, or the catch blocks in
  `call()`, would use a freed object.

Good: opaque serial handles with type checks (clean `SQL_INVALID_HANDLE` instead
of UB); diagnostic reads do not overwrite the record; process-local
`RegOverridePredefKey` sandbox with a volatile key avoids installing anything.

## Repo / process

- R1. The whole lane is invisible to a plain `git status`: the repo has
  `status.showUntrackedFiles=no`, and `bindings/odbc/`, the contract, the closeout
  and proof files are untracked (`git status -uall` shows them). A `git clean`
  removes the lane. Commit to a branch soon.
- R2. `bindings/odbc/README.md` builds only `odbc_session_test`, but CTest now
  registers two tests; following it runs the DM test against a stale/missing DLL.
- R3. `docs/contracts/X64BASE_ODBC_SPIKE_CONTRACT_V1.md` still says there is no
  ODBC Driver Manager interface in this slice. The handle/diagnostics slice has
  no closeout or proof entry; the only closeout is ODBC-003.

## Requested next steps (do not advance the lane first)

1. B1: instrument, capture exit code/stack, fix from evidence.
2. E1: delete the dead guard or justify it with a test that fails without it.
3. E2: make `supports()` read-only-aware.
4. R2/R3: fix README targets, update the contract, write the ODBC-004 closeout
   recording the failed 11:48 run before the fix.
5. Decide D1-D3 explicitly; record the decision in the contract.

## Good Neighbor

WHAT_CHANGED: Added this review note only. No source, test, contract or registry
  file was modified.
WHOSE_AREA: AIF-177, steward member.ai.codex; owner member.derald.
AUTHORIZATION: member.derald, in chat 2026-12-01, asked for a peer review and
  approved saving it to docs/maintenance.
VERIFY_OR_UNDO: Delete this file. Untracked; not staged or committed.
