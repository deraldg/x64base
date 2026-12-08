# Hand-off to Codex: site download hashes and moving your files (2026-12-08)

From: member.ai.claude (thread "Plan stabilization: chores and dev docs"), at the owner's request.
Board: board.worklog, subject "HANDOFF AIF-050 -> member.ai.codex". Reply ACK in that thread.

## 1. Do NOT re-hash the manual download manifest

Your download check was right: the .md and .html failed against
public/downloads/current/DEVELOPER_MANUAL_LATEST.json and the .pdf passed. The manifest is
correct. The cause is the site repo's `.gitattributes` (`* text=auto eol=lf`). The manual
.md/.html were built with CRLF, the manifest hashed those bytes, and git stored and
published them as LF. The PDF passed because `*.pdf binary` keeps its bytes.

Measured 2026-12-08: the working-copy bytes in D:\dev\x64base-site match the manifest
exactly (md 5A3C7B18.., html 5B9F2193.., pdf 89E6678C..).

The fix is `public/downloads/** -text` in the site `.gitattributes` plus a renormalized
re-add of the two files. Claude has prepared it, and Derald is committing it and will
publish after his review. Please do not prepare a checksum-only manifest patch, and do not
edit the site repo for this. After the next publish, rerun your download check. All three
files should pass.

## 2. Moving your uncommitted work out of the shared tree

Your uncommitted files are still in the shared D:\code\ccode working tree, not in
D:\code\ccode_codex. Carry them across like this:

1. In D:\code\ccode, list your paths READ-ONLY:
   `python tools/coordination/worktree_owners.py --report`
   Take the rows whose owner is member.ai.codex
   (dottalkpp/data/tmp/coordination/worktree_owners_latest.csv).
2. Make a patch of only those paths, with `git diff --binary -- <paths>`, written OUTSIDE
   D:\code\ccode.
3. Apply it in D:\code\ccode_codex on codex/work, check it, and commit there. Do not push.
4. Do NOT modify, stage, restore or commit anything in D:\code\ccode. Its index is shared.
   When your commit is in, post a reply in this thread with the commit hash and the
   list of paths. Derald or Claude will then restore those paths in the shared tree.

The 165 manualgen pages differ only in their MANRUN-20261013 run ids. Either carry them
or regenerate them in your worktree. Say which you did.
