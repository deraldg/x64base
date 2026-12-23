#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: staging
# layer: hook
# owns: the development/staging repository-role contract: refuses commits and pushes from the wrong clone, and installs the managed git hooks
# project: project.x64base.runtime
# lane: AIF-082
# owner: member.derald
# status: candidate
# entry: python tools/staging/repository_role_guard.py
# invoked_by: hook
r"""
Enforce the x64base development/staging repository-role contract.

RAW DOCSTRING, DELIBERATELY. Before 2026-07-31 this was a plain triple-quoted
string containing Windows paths, so Python read the backslash sequences as
escapes: "\c" merely warned, but "\x64" is a VALID hex escape for "d", and the
staging root below rendered at runtime as "C:dbase". The file that enforces the
staging-root contract was misdocumenting that root, silently, to every reader --
help(), pydoc, and any tool reading __doc__. The constants themselves were
always correct because they are raw strings; only the documentation lied.

Known roles:
  D:\code\ccode  -> development authoring worktree; may push development only.
  C:\x64base     -> sterilized staging worktree; may push main only.
  D:\code\ccode_codex -> authorized linked checkout on codex/work; local only.
  linked worktree of D:\code\ccode on a topic branch cut from development ->
      may commit, and may push ITS OWN lane branch only, for opening a pull
      request into development (owner ruling 2026-12-10, branch-and-PR
      workflow P5, reopening AIF-186 M-a). Never development, never main,
      never a tag. See detect_development_topic_role for the conditions.
  a clone whose LOCAL config sets x64base.role=development -> the same
      development contract at another path (the travelling card clone). See
      detect_declared_clone_role for the three conditions.
  linked worktree cut from origin/main -> may push its OWN topic branch only,
      for opening a pull request into main. Never main, never development, and
      never a branch that carries development history. See
      detect_branch_cut_role for the four conditions, all of which must hold.

KNOWN, AND DELIBERATELY NOT A ROLE:
  D:\dev\x64base-site -> the website source tree. detect_role() returns None for
      it, so this guard REFUSES it, and that refusal is BY DESIGN rather than an
      unrecognised path. It is recorded here because the two readings are not
      distinguishable from the error text: "not a declared root" is emitted for
      an unknown directory AND for this known one. Do NOT resolve that by adding
      a website RepositoryRole -- granting a role grants a push target, which is
      a change to the permitted set and needs the owner, not a docstring.

      The site tree shares this repository. github.com/deraldg/x64base holds
      FOUR UNRELATED HISTORIES as orphan branches, no common ancestor, proven by
      `git rev-list --max-parents=0`: engine 7c56022a1 (owns main), development
      ee49498b1, site 6ee42f04c (branch codex/lean-sites-publish), gh-pages
      572f33cd5. So a branch NAME identifies no project here, and `main` belongs
      to the ENGINE. Full statement, with the consequences and what each has
      already cost: docs/contracts/REPOSITORY_ROLE_AND_PROMOTION_CONTRACT_V1.md,
      "ONE REMOTE, FOUR UNRELATED HISTORIES".

The pre-push mode reads Git's update records from stdin:
  <local-ref> <local-sha> <remote-ref> <remote-sha>

Exit codes:
  0 role and ref updates are valid
  2 repository role, branch, or push target is forbidden
  4 environment, Git, or usage error
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
from dataclasses import dataclass, replace
from pathlib import Path
from typing import Iterable


DEVELOPMENT_ROOT = r"D:\code\ccode"
STAGING_ROOT = r"C:\x64base"
CODEX_ROOT = r"D:\code\ccode_codex"
ZERO_SHA = "0" * 40


@dataclass(frozen=True)
class RepositoryRole:
    name: str
    root: str
    required_branch: str
    allowed_remote_branch: str
    # True only for a PR branch cut from origin/main. Carries the obligation
    # that EVERY pushed commit is re-checked for ancestry, not just HEAD --
    # see validate_push_updates. Default False so the two fixed roles are
    # unaffected.
    branch_cut: bool = False
    local_only: bool = False
    # True only for a lane branch cut from development (development-topic).
    # Like branch_cut, every pushed commit is re-checked, here for
    # development-only history -- see validate_push_updates.
    topic_branch: bool = False


DEVELOPMENT_ROLE = RepositoryRole(
    name="development",
    root=DEVELOPMENT_ROOT,
    required_branch="development",
    allowed_remote_branch="development",
)
STAGING_ROLE = RepositoryRole(
    name="staging",
    root=STAGING_ROOT,
    required_branch="main",
    allowed_remote_branch="main",
)


CODEX_ROLE = RepositoryRole(
    name="codex-local", root=CODEX_ROOT, required_branch="codex/work",
    allowed_remote_branch="", local_only=True,
)


def is_codex_root(root: str) -> bool:
    return windows_key(windows_form(root)) == windows_key(CODEX_ROOT)


def detect_codex_role(root: str) -> RepositoryRole | None:
    """Owner-authorized linked checkout only; never grants publication rights."""
    if not is_codex_root(root):
        return None
    parent = linked_worktree_parent(root)
    if parent is None or windows_key(windows_form(parent)) != windows_key(DEVELOPMENT_ROOT):
        return None
    try:
        # The local branch may lag development. Require shared development
        # history, not the latest development tip as an ancestor.
        if not git_output(root, "merge-base", "refs/heads/development", "HEAD"):
            return None
    except RuntimeError:
        return None
    return CODEX_ROLE


def normalized_path(path: str) -> str:
    return os.path.normcase(os.path.normpath(os.path.abspath(path)))


def windows_form(path: str) -> str:
    """Translate a WSL drive mount to its Windows spelling.

    "/mnt/d/code/ccode" -> "D:\\code\\ccode". Anything that is not a
    /mnt/<single-drive-letter> path is returned unchanged.

    This RECOGNISES an existing root under a second spelling; it does NOT add
    a new one. The permitted set is still exactly DEVELOPMENT_ROOT and
    STAGING_ROOT -- "/mnt/d/code/other" translates to "D:\\code\\other" and is
    still refused, and a native Linux path like "/home/x/ccode" does not
    translate at all.
    """
    match = re.fullmatch(r"/mnt/([A-Za-z])(/.*)?", path)
    if not match:
        return path
    drive = match.group(1).upper()
    remainder = (match.group(2) or "").replace("/", "\\")
    return f"{drive}:{remainder}"


def windows_key(path: str) -> str:
    """Comparison key for a WINDOWS-form path, usable from any OS.

    Deliberately does NOT call os.path.abspath. That is what made the guard
    unusable outside Windows: on POSIX, abspath("D:\\code\\ccode") resolves the
    literal against the current directory and yields nonsense, so even
    DEVELOPMENT_ROOT failed to compare equal to itself. Pure string
    normalisation is correct here because both operands are already absolute
    Windows paths by construction.
    """
    return path.replace("/", "\\").rstrip("\\").casefold()


def detect_role(root: str) -> RepositoryRole | None:
    """Identify the repository role of `root`, on Windows or under WSL.

    Two comparisons, in order:
      1. Native normalisation -- the original Windows behaviour, unchanged.
      2. Windows-form comparison after translating a WSL /mnt/<drive> path,
         so /mnt/d/code/ccode is recognised as D:\\code\\ccode.

    Before this, a commit from WSL hard-failed with "repository root is not a
    declared x64base development or staging root" -- not because the worktree
    was wrong, but because it was spelled in POSIX. AI_README/CLAUDE.md
    attributed that block to the sandbox; it is a path-FORM issue and WSL hit
    it too.
    """
    resolved = normalized_path(root)
    root_windows = windows_key(windows_form(root))

    for role in (DEVELOPMENT_ROLE, STAGING_ROLE):
        if resolved == normalized_path(role.root):
            return role
        if root_windows == windows_key(role.root):
            return role
    return None


DECLARED_ROLE_KEY = "x64base.role"


def detect_declared_clone_role(
    root: str, env: dict[str, str] | None = None
) -> RepositoryRole | None:
    """Recognise a development clone that is not at DEVELOPMENT_ROOT.

    ADDED 2026-09-25 for the travelling clone. The engine tree now lives on a
    removable card as well as at D:\\code\\ccode, and the card's drive letter
    is whatever the machine it is plugged into hands out. A path cannot name
    it, so the clone names itself, once, by the owner:

        git config --local x64base.role development

    ALL of these must hold, or the role is refused and the old message stands:

      1. The key is set in the REPOSITORY-LOCAL config. A global or system
         value would bless every repository on the machine, so it is ignored.
      2. The value is exactly "development". The staging role stays PATH-ONLY:
         a clone cannot declare itself C:\\x64base, and that is deliberate --
         staging pushes main.
      3. `root` is the MAIN worktree of that clone. A linked worktree shares
         .git/config, so without this every worktree cut from the card would
         inherit the development role and pre-empt detect_branch_cut_role.

    The role returned is DEVELOPMENT_ROLE's contract under this root: branch
    development only, push development only. The permitted push SET does not
    grow; one more place may push the branch that was already permitted.

    `env` is for is_declared_clone_parent() only; leave it out for the
    repository being committed to or pushed from.
    """
    if linked_worktree_parent(root, env) is not None:
        return None
    try:
        value = git_output(root, "config", "--local", "--get", DECLARED_ROLE_KEY, env=env)
    except RuntimeError:
        return None
    if value != "development":
        return None
    return RepositoryRole(
        name=DEVELOPMENT_ROLE.name,
        root=root,
        required_branch=DEVELOPMENT_ROLE.required_branch,
        allowed_remote_branch=DEVELOPMENT_ROLE.allowed_remote_branch,
    )


# The variables with which Git tells a hook, and so every git the hook starts,
# which repository to use. The same list as HOOK_GIT_ENV_VARS in
# tools/fullstack_docs/run_fullstack_tests.py.
REPOSITORY_ENV_VARS = (
    "GIT_DIR",
    "GIT_WORK_TREE",
    "GIT_INDEX_FILE",
    "GIT_COMMON_DIR",
    "GIT_OBJECT_DIRECTORY",
    "GIT_ALTERNATE_OBJECT_DIRECTORIES",
    "GIT_PREFIX",
    "GIT_NAMESPACE",
    "GIT_QUARANTINE_PATH",
)


def environment_without_repository() -> dict[str, str]:
    """os.environ without the variables that pin Git to one repository."""
    return {k: v for k, v in os.environ.items() if k not in REPOSITORY_ENV_VARS}


def is_declared_clone_parent(parent: str, root: str) -> bool:
    """Is `parent` the declared development clone that owns the worktree `root`?

    ADDED 2026-12-23. In a hook, Git exports GIT_DIR=<clone>/.git/worktrees/<name>,
    and GIT_DIR outranks `git -C <parent>`. So asking detect_declared_clone_role()
    about the parent got the WORKTREE's answer, "a linked worktree", and every
    commit and push from a worktree of a declared clone was refused, though the
    same command run by hand passed. (D:\\code\\ccode is recognised by path, so
    its worktrees never showed it.)

    Only the questions about the PARENT are asked without those variables. Those
    about `root` still follow them, because they name the repository the commit
    or push really goes to: dropping them there would let GIT_DIR point at one
    repository while the guard inspected another.

    ALL of these must hold, or the answer is False:

      1. `parent` is the MAIN worktree of a repository whose LOCAL config sets
         x64base.role to exactly "development" (detect_declared_clone_role).
      2. That repository is the one `root` belongs to: parent's own git
         directory is root's common directory. Without this, a bare repository
         lying inside a declared clone would lend that clone's role to its own
         worktrees, because the search for a repository walks up from `parent`.
    """
    env = environment_without_repository()
    if detect_declared_clone_role(parent, env=env) is None:
        return False
    try:
        parent_dir = git_output(parent, "rev-parse", "--absolute-git-dir", env=env)
        common = git_output(root, "rev-parse", "--git-common-dir")
    except RuntimeError:
        return False
    if not os.path.isabs(common):
        common = os.path.join(root, common)
    return os.path.normcase(os.path.realpath(parent_dir)) == os.path.normcase(
        os.path.realpath(common))


def linked_worktree_parent(root: str, env: dict[str, str] | None = None) -> str | None:
    """Return the main repository root if `root` is a LINKED worktree of it.

    In a linked worktree Git's own directory is <common>/worktrees/<name> while
    --git-common-dir still points at the main repository's .git. When the two
    differ, this is a linked worktree, and the parent root is the directory
    holding that common .git.

    Returns None for the main worktree itself, and for anything Git refuses to
    answer about.
    """
    try:
        git_dir = git_output(root, "rev-parse", "--absolute-git-dir", env=env)
        common = git_output(root, "rev-parse", "--git-common-dir", env=env)
    except RuntimeError:
        return None
    if not os.path.isabs(common):
        common = os.path.normpath(os.path.join(root, common))
    if normalized_path(git_dir) == normalized_path(common):
        return None
    parent = os.path.dirname(common.rstrip("\\/"))
    return parent or None


DEVELOPMENT_REFS = ("refs/remotes/origin/development", "refs/heads/development")


def ref_exists(root: str, ref: str) -> bool:
    return (
        subprocess.run(
            ["git", "-C", root, "show-ref", "--verify", "--quiet", ref]
        ).returncode
        == 0
    )


def ref_is_ancestor(root: str, ref: str, sha: str) -> bool:
    """True when `ref` exists locally and is an ancestor of `sha`.

    CAUTION -- returns False for BOTH "not an ancestor" and "ref not present".
    Callers that need to distinguish those must use ref_exists() as well.
    See carries_development() for why, and what it cost.
    """
    if not ref_exists(root, ref):
        return False
    return (
        subprocess.run(
            ["git", "-C", root, "merge-base", "--is-ancestor", ref, sha]
        ).returncode
        == 0
    )


def carries_development(root: str, sha: str) -> bool | None:
    """Does `sha` contain development history?

    True  -- yes, a development ref is an ancestor.
    False -- no, and that was positively established.
    None  -- UNDETERMINABLE: no development ref exists to compare against.

    THE THIRD VALUE IS THE POINT, AND ITS ABSENCE WAS A REAL HOLE.
    The first version of detect_branch_cut_role() asked
    `if ref_is_ancestor(root, "refs/remotes/origin/development", head)` and
    treated False as safe. But ref_is_ancestor returns False when the ref is
    MISSING too, so a worktree in a repository lacking the remote-tracking ref
    was accepted as branch-cut-from-main even when it sat directly on the
    development branch. Unverifiable history read as clean history.

    Found by Codex review on PR #13, 2026-08-16, and reproduced: delete only
    refs/remotes/origin/development, keep the local branch, base a worktree on
    it -- accepted. Callers must FAIL CLOSED on None.

    Recorded because of what it is: the same defect as
    proof.tooling.catalog_state_blindness, in which a helper returned one
    answer for "absent" and "empty" and a guard therefore could not see an
    empty catalog. That proof was written hours before this function was, by
    the same author, and the bug was reintroduced anyway. Knowing a failure
    shape is not the same as recognising it in your own new code.

    WIDENED 2026-12-10 (Copilot review on PR #16): asking only whether the
    development TIP is an ancestor missed a commit that merges an OLDER
    development commit -- once development moved on, its tip is no longer an
    ancestor, yet the pushed history still carries development. So the test
    is now SHARED development-only ancestry: any merge-base of `sha` and a
    development ref that is not itself on origin/main. main and development
    are unrelated histories, so a clean promotion shares nothing with
    development at all. If origin/main is absent, any shared history counts.
    """
    present = [r for r in DEVELOPMENT_REFS if ref_exists(root, r)]
    if not present:
        return None
    has_main = ref_exists(root, "refs/remotes/origin/main")
    for ref in present:
        if ref_is_ancestor(root, ref, sha):
            return True
        result = subprocess.run(
            ["git", "-C", root, "merge-base", "--all", ref, sha],
            capture_output=True, text=True,
        )
        for base in result.stdout.split():
            if not has_main:
                return True
            if subprocess.run(
                ["git", "-C", root, "merge-base", "--is-ancestor", base,
                 "refs/remotes/origin/main"],
                capture_output=True,
            ).returncode != 0:
                return True
    return False


RESERVED_BRANCHES = ("", "main", "development", "codex/work")
# Prefixes a lane branch may not take: staging's promotion branches.
RESERVED_TOPIC_PREFIXES = ("promote/", "promotion/")


def is_lane_branch_name(branch: str) -> bool:
    """A lane branch is `<agent>/<lane>`: one slash at least, not reserved."""
    if branch in RESERVED_BRANCHES or "/" not in branch:
        return False
    if branch.startswith("/") or branch.endswith("/"):
        return False
    return not branch.startswith(RESERVED_TOPIC_PREFIXES)


def carries_development_only_history(root: str, sha: str) -> bool:
    """True when `sha` shares development history that main does not have.

    The merge-base of `sha` and development must exist and must NOT be an
    ancestor of origin/main. A commit cut from main fails, so a development
    lane branch can never carry main-only history toward development, and the
    branch-cut role and this one never both claim one commit. Fails closed:
    no development ref, or any git error, answers False.
    """
    for ref in ("refs/heads/development", "refs/remotes/origin/development"):
        if not ref_exists(root, ref):
            continue
        result = subprocess.run(
            ["git", "-C", root, "merge-base", ref, sha],
            capture_output=True, text=True,
        )
        base = result.stdout.strip()
        if result.returncode != 0 or not base:
            continue
        # Not ref_is_ancestor(): `base` is a bare commit id, not a ref.
        if ref_exists(root, "refs/remotes/origin/main") and subprocess.run(
            ["git", "-C", root, "merge-base", "--is-ancestor", base,
             "refs/remotes/origin/main"],
            capture_output=True,
        ).returncode == 0:
            return False
        return True
    return False


def detect_development_topic_role(root: str, branch: str) -> RepositoryRole | None:
    """Recognise a short-lived topic branch cut from development, in a worktree.

    ADDED 2026-12-09, owner ruling (AIF-186 M-a, option A). Engine work runs as
    one short-lived branch per change, each in its own linked worktree so it
    never collides with the concurrent sessions sharing D:\\code\\ccode. Before
    this role the guard refused every such worktree, so the only way to commit
    there was --no-verify -- the outcome detect_branch_cut_role's docstring
    calls the worst available.

    WIDENED 2026-12-10, owner ruling (branch-and-PR workflow, P5): the role
    may now push ITS OWN lane branch, so the lane can open a pull request into
    development and the owner merges it on GitHub. It still may push no other
    branch, no tag and no deletion, and every pushed commit must carry
    development-only history (validate_push_updates re-checks each one, the
    PR #13 lesson). Before this ruling the role was LOCAL ONLY, like
    codex-local, and the branch was merged into development in D:\\code\\ccode.
    Workflow: docs/maintenance/AI_LANE_BRANCH_PR_WORKFLOW_V1.md.

    ALL of these must hold:

      1. `root` is not the reserved Codex root (that path has its own role and
         must never fall through to a broader one).
      2. The branch is a lane name, `<agent>/<lane>`: not main, development
         or codex/work, at least one slash, and not under promote/ or
         promotion/ (staging's prefixes). See is_lane_branch_name.
      3. `root` is a LINKED worktree whose parent is the development root or a
         declared development clone. A staging parent, a stray clone, or the
         main worktree itself is refused.
      4. HEAD shares DEVELOPMENT-ONLY history: the merge-base of HEAD and
         refs/heads/development exists and is NOT an ancestor of origin/main.
         A branch cut from main fails this, because its merge-base is main
         history, so this role and the branch-cut role can never both claim one
         branch. The merge-base, not the development tip, keeps the role valid
         after development moves on, as the codex-local check does. When
         origin/main is absent the main-history test cannot run; the branch
         still needs a merge-base with local development.
    """
    if not is_lane_branch_name(branch) or is_codex_root(root):
        return None
    parent = linked_worktree_parent(root)
    if parent is None:
        return None
    if detect_role(parent) is not DEVELOPMENT_ROLE and not is_declared_clone_parent(parent, root):
        return None
    try:
        base = git_output(root, "merge-base", "refs/heads/development", "HEAD")
    except RuntimeError:
        return None
    if not base:
        return None
    # Not ref_is_ancestor(): that helper show-ref-verifies its first argument,
    # and `base` is a bare commit id, so it would always answer False and this
    # test would never refuse anything.
    if ref_exists(root, "refs/remotes/origin/main") and subprocess.run(
        ["git", "-C", root, "merge-base", "--is-ancestor", base,
         "refs/remotes/origin/main"],
        capture_output=True,
    ).returncode == 0:
        return None
    return RepositoryRole(
        name="development-topic",
        root=root,
        required_branch=branch,
        allowed_remote_branch=branch,
        topic_branch=True,
    )


def detect_branch_cut_role(root: str, branch: str) -> RepositoryRole | None:
    """Recognise a PR branch cut from main, in a linked worktree.

    ADDED 2026-08-14. The guard knew two roots and nothing else, so the
    documented way to get a CI fix onto main -- cut a branch from origin/main in
    a worktree, push it, open a pull request -- was refused outright, and the
    only way through was `git commit --no-verify` plus `git push --no-verify`.
    That is the worst outcome available: the guard did not permit a safe
    operation, so the operator learned to switch it off entirely, and a habit of
    --no-verify erodes every check it fronts, not just this one. A guard people
    route around protects nothing.

    So this permits exactly that workflow and nothing wider. ALL of these must
    hold, or the role is refused and the old message stands:

      1. `root` is a LINKED worktree whose parent is a declared root. A random
         clone elsewhere on the disk is still refused.
      2. The branch is neither `main` nor `development`. Those two keep their
         existing single-root rules; a worktree cannot be used to reach them.
      3. origin/main is an ancestor of HEAD -- the branch really was cut from
         main and is proposing something main can fast-forward from.
      4. origin/development is NOT an ancestor of HEAD. This is the load-bearing
         one: without it, someone could branch off development inside a
         worktree and push it as a "pull request", smuggling the whole
         development history toward main and defeating the rule that
         development is never merged into main.

    The role it returns can push only its own branch, so the pre-push validator
    needs no change: pushing anything else from this worktree is still refused.
    """
    if branch in ("", "main", "development"):
        return None
    parent = linked_worktree_parent(root)
    if parent is None or (
        detect_role(parent) is None and not is_declared_clone_parent(parent, root)
    ):
        return None
    try:
        head = git_output(root, "rev-parse", "HEAD")
    except RuntimeError:
        return None
    if not ref_is_ancestor(root, "refs/remotes/origin/main", head):
        return None
    # Fail CLOSED: None means no development ref exists to compare against, so
    # the claim "this does not carry development" cannot be established.
    if carries_development(root, head) is not False:
        return None
    return RepositoryRole(
        name="branch-cut-from-main",
        root=root,
        required_branch=branch,
        allowed_remote_branch=branch,
        branch_cut=True,
    )


def staging_promotion_role(branch: str) -> RepositoryRole:
    """The staging role while it is on an authorized promotion/* branch.

    ADDED 2026-12-10 (branch-and-PR workflow; PROMOTION_PROCESS.md section 5
    step 5). Promotion to main is now a pull request: staging commits the
    overlay on `promotion/YYYY-MM-DD` and pushes THAT branch, never main. The
    role may push only its own branch, and it is a branch-cut role, so every
    pushed commit must descend from origin/main and must not carry
    development history (validate_push_updates). That needs a development
    ref to compare against: run `git fetch origin development` in staging
    first, or the push fails closed. Only reached with the explicit
    X64BASE_ALLOW_STAGING_BRANCH=1 / --allow-staging-branch authorization.
    """
    return replace(
        STAGING_ROLE,
        name="staging-promotion",
        required_branch=branch,
        allowed_remote_branch=branch,
        branch_cut=True,
    )


def git_output(root: str, *args: str, env: dict[str, str] | None = None) -> str:
    try:
        result = subprocess.run(
            ["git", "-C", root, *args],
            check=True,
            capture_output=True,
            text=True,
            env=env,
        )
    except FileNotFoundError as exc:
        raise RuntimeError("git not found on PATH") from exc
    except subprocess.CalledProcessError as exc:
        message = exc.stderr.strip() or exc.stdout.strip() or "unknown Git error"
        raise RuntimeError(f"git {' '.join(args)} failed: {message}") from exc
    return result.stdout.strip()


def resolve_root(explicit_root: str | None) -> str:
    if explicit_root:
        return str(Path(explicit_root))
    return git_output(os.getcwd(), "rev-parse", "--show-toplevel")


def resolve_branch(root: str, explicit_branch: str | None) -> str:
    if explicit_branch is not None:
        return explicit_branch
    return git_output(root, "branch", "--show-current")


def validate_worktree(
    role: RepositoryRole | None,
    branch: str,
    *,
    allow_staging_branch: bool = False,
) -> list[str]:
    if role is None:
        return [
            "repository root is not a declared x64base development or staging root"
        ]
    if role is STAGING_ROLE and allow_staging_branch:
        if branch == "main" or branch.startswith("promotion/"):
            return []
    if branch != role.required_branch:
        return [
            f"{role.name} worktree requires branch {role.required_branch!r}; "
            f"observed {branch!r}"
        ]
    return []


def parse_push_updates(lines: Iterable[str]) -> list[tuple[str, str, str, str]]:
    updates: list[tuple[str, str, str, str]] = []
    for raw in lines:
        line = raw.strip()
        if not line:
            continue
        parts = line.split()
        if len(parts) != 4:
            raise ValueError(f"invalid pre-push update record: {line!r}")
        updates.append((parts[0], parts[1], parts[2], parts[3]))
    return updates


def development_is_ancestor(root: str, local_sha: str) -> bool:
    refs = ("refs/remotes/origin/development", "refs/heads/development")
    for ref in refs:
        exists = subprocess.run(
            ["git", "-C", root, "show-ref", "--verify", "--quiet", ref]
        )
        if exists.returncode != 0:
            continue
        result = subprocess.run(
            ["git", "-C", root, "merge-base", "--is-ancestor", ref, local_sha]
        )
        return result.returncode == 0
    return False


def sha_is_published_on(root: str, sha: str, ref: str) -> bool:
    """True when `sha` is REACHABLE FROM `ref` -- i.e. already published there.

    NOT ref_is_ancestor() WITH THE ARGUMENTS SWAPPED, and the distinction cost a
    failing test to find. ref_is_ancestor(root, ref, sha) asks "is REF an
    ancestor of SHA", which is what a branch-cut push needs: the pushed tip must
    DESCEND from origin/main. A tag needs the opposite direction -- its target
    must be CONTAINED IN the published branch -- and the first cut of the tag arm
    called ref_is_ancestor and therefore accepted a tag naming an UNPUSHED
    commit, because origin/development is indeed an ancestor of a commit built
    on top of it. That is the exact smuggling route the arm exists to close, and
    it read as correct because the helper's name is a true sentence about the
    wrong relation.

    Fails closed when `ref` is absent, same posture as ref_is_ancestor.
    """
    if not ref_exists(root, ref):
        return False
    return (
        subprocess.run(
            ["git", "-C", root, "merge-base", "--is-ancestor", sha, ref]
        ).returncode
        == 0
    )


def annotated_tag_target(root: str, sha: str) -> str | None:
    """The commit an ANNOTATED tag object points at, or None.

    None means "not an annotated tag object" -- a lightweight tag (whose ref is
    the commit itself), a missing object, or anything else. The caller treats
    None as a refusal, so this fails closed by construction.

    WHY ANNOTATED ONLY. The tag convention in
    docs/contracts/REPOSITORY_ROLE_AND_PROMOTION_CONTRACT_V1.md requires an
    annotated tag, on the grounds that a snapshot with no message is a date and
    a hash the log already gives you. Enforcing it here means the convention is
    checked rather than merely written down -- the difference this project keeps
    measuring between an obligation with a gate and one without.
    """
    kind = subprocess.run(
        ["git", "-C", root, "cat-file", "-t", sha],
        capture_output=True, text=True,
    )
    if kind.returncode != 0 or kind.stdout.strip() != "tag":
        return None
    peeled = subprocess.run(
        ["git", "-C", root, "rev-list", "-n", "1", sha],
        capture_output=True, text=True,
    )
    if peeled.returncode != 0:
        return None
    target = peeled.stdout.strip()
    return target or None


def validate_push_updates(
    role: RepositoryRole,
    updates: list[tuple[str, str, str, str]],
    *,
    root: str | None = None,
    development_ancestor_override: bool | None = None,
) -> list[str]:
    if role.local_only:
        return [f"{role.name} worktree may not push any branch, tag, or deletion"]
    errors: list[str] = []
    expected_ref = f"refs/heads/{role.allowed_remote_branch}"
    for local_ref, local_sha, remote_ref, remote_sha in updates:
        if local_sha == ZERO_SHA or local_ref == "(delete)":
            errors.append(f"branch or tag deletion is not permitted: {remote_ref}")
            continue
        if remote_ref.startswith("refs/tags/"):
            # NARROWED 2026-08-30, owner-directed. Tags were refused wholesale
            # by the "not refs/heads/" arm below, which was defensible and
            # coarse: a tag is a ref that may point at ANY commit, so pushing
            # one can publish content from any branch under a name, and the
            # role check is about the branch being updated -- which a tag push
            # does not update.
            #
            # THE FOUR CONDITIONS BELOW ARE THE CONVENTION, MECHANISED. Each
            # maps to a numbered rule in the tag convention added to
            # docs/contracts/REPOSITORY_ROLE_AND_PROMOTION_CONTRACT_V1.md, so
            # the document and the gate cannot drift apart -- which is exactly
            # what happened the hour this arm was written, when that document
            # asserted tags were pushable while this file refused them.
            #
            # AND THE PR #13 LESSON IS THE REASON FOR CONDITION 3. That scar
            # (see the branch-cut block below) was a check that validated the
            # DESTINATION ref and never looked at what was actually being sent.
            # A tag is the same trap wearing a different hat: "it is a tag" says
            # nothing about which commit it names. Every pushed object must earn
            # its own passage.
            if role.branch_cut or role.topic_branch:
                errors.append(
                    f"a {role.name} role may not push tags: {remote_ref}"
                )
                continue
            if not root:
                errors.append(
                    f"cannot validate a tag push without a repository root: {remote_ref}"
                )
                continue
            if remote_sha != ZERO_SHA:
                # Convention rule 5: a tag is never moved once pushed. The
                # remote already has this name, so this push would repoint it.
                errors.append(
                    f"tag already exists on the remote and may not be moved: {remote_ref}"
                )
                continue
            target = annotated_tag_target(root, local_sha)
            if target is None:
                # Convention rule 3.
                errors.append(
                    f"only an ANNOTATED tag may be pushed: {remote_ref} "
                    f"is lightweight or unreadable"
                )
                continue
            published = f"refs/remotes/origin/{role.allowed_remote_branch}"
            if not sha_is_published_on(root, target, published):
                # Convention rules 1 and 4, and the safety property that makes
                # this arm defensible at all: the target must ALREADY BE PUBLIC
                # on the declared branch. Deliberately the REMOTE ref and not
                # the local branch -- a tag must not be the thing that publishes
                # a commit. If origin/<branch> is absent this fails closed.
                #
                # THE DIRECTION HERE IS THE WHOLE CHECK AND THE FIRST CUT HAD IT
                # BACKWARDS: it called ref_is_ancestor(root, published, target),
                # which asks whether the BRANCH is an ancestor of the TAG, and
                # that is true of every commit built on top of origin/development
                # -- including unpushed ones. The test written alongside this arm
                # caught it. See sha_is_published_on().
                errors.append(
                    f"a tag may name only a commit already published on "
                    f"{published}; {remote_ref} names {target[:12]}, which is not"
                )
                continue
            continue
        if not remote_ref.startswith("refs/heads/"):
            errors.append(f"only the declared branch may be pushed: {remote_ref}")
            continue
        if remote_ref != expected_ref:
            errors.append(
                f"{role.name} worktree may push only {expected_ref}; "
                f"attempted {local_ref} -> {remote_ref}"
            )
            continue
        # A branch-cut role was granted on the basis of HEAD's ancestry. That
        # says nothing about what is actually being pushed.
        #
        # `git push origin development:ci/fix` sends development's tip at the
        # accepted destination ref. The destination matched, the role was
        # valid, and nothing looked at local_sha -- so the exact development
        # history this role exists to exclude would publish, and a pull request
        # from that branch would carry it into main. Found by Codex review on
        # PR #13, 2026-08-16, and reproduced before fixing: the validator
        # returned no errors for a development SHA targeting refs/heads/ci/fix.
        #
        # So the ancestry checks are re-applied here, per update record. HEAD
        # is what earns the role; every pushed commit must earn its own passage.
        if role.branch_cut:
            if not root:
                errors.append(
                    "branch-cut role cannot validate a push without a repository root"
                )
                continue
            if not ref_is_ancestor(root, "refs/remotes/origin/main", local_sha):
                errors.append(
                    f"branch-cut push must descend from origin/main; "
                    f"{local_ref} -> {remote_ref} does not"
                )
                continue
            carries = carries_development(root, local_sha)
            if carries is None:
                errors.append(
                    "branch-cut push cannot be validated: no development ref "
                    "exists to compare against (failing closed)"
                )
                continue
            if carries:
                errors.append(
                    f"branch-cut push carries development history; "
                    f"{local_ref} -> {remote_ref} is forbidden"
                )
                continue

        # A development lane branch: the same per-commit rule, the other way
        # round. HEAD earned the role; each pushed commit must itself carry
        # development-only history, so `git push origin main:claude/x` from a
        # lane worktree cannot open a PR that drags main history into
        # development.
        if role.topic_branch:
            if not root:
                errors.append(
                    "development-topic role cannot validate a push without a "
                    "repository root"
                )
                continue
            if not carries_development_only_history(root, local_sha):
                errors.append(
                    f"lane push must carry development-only history; "
                    f"{local_ref} -> {remote_ref} does not (failing closed)"
                )
                continue

        if role is STAGING_ROLE and remote_ref == "refs/heads/main":
            is_ancestor = development_ancestor_override
            if is_ancestor is None and root:
                is_ancestor = development_is_ancestor(root, local_sha)
            if is_ancestor:
                errors.append(
                    "development is an ancestor of the proposed main tip; "
                    "merging development into main is forbidden"
                )
    return errors


def _write_managed_hook(
    path: str,
    body: str,
    *,
    accepted_legacy_markers: tuple[str, ...] = (),
) -> None:
    marker = "# Managed by tools/staging/repository_role_guard.py"
    if os.path.exists(path):
        existing = Path(path).read_text(encoding="utf-8", errors="replace")
        accepted = marker in existing or any(
            legacy in existing for legacy in accepted_legacy_markers
        )
        if not accepted:
            raise RuntimeError(
                f"refusing to overwrite unmanaged hook: {path}"
            )
    Path(path).write_text(body, encoding="utf-8", newline="\n")
    try:
        os.chmod(path, 0o755)
    except OSError:
        pass


def install_hooks(root: str) -> None:
    hook_dir = git_output(root, "rev-parse", "--git-path", "hooks")
    if not os.path.isabs(hook_dir):
        hook_dir = os.path.join(root, hook_dir)
    os.makedirs(hook_dir, exist_ok=True)
    pre_commit_path = os.path.join(hook_dir, "pre-commit")
    pre_push_path = os.path.join(hook_dir, "pre-push")
    preserved_pre_push = pre_push_path + ".x64base-preserved"
    marker = "# Managed by tools/staging/repository_role_guard.py\n"
    # Interpreter resolution, not a bare "python".
    #
    # The hook body is /bin/sh and runs from whatever shell invoked git. A bare
    # "python" resolves on Windows but NOT on Debian-family WSL, which ships
    # only "python3" -- so every WSL commit died at
    # ".git/hooks/pre-commit: 4: python: not found" before the guard could even
    # run. Hardcoding "python3" instead would break Windows, where python3 is
    # an unreliable Store alias. Prefer python3, fall back to python, and fail
    # with a legible message rather than a shell "not found".
    common = (
        'ROOT="$(git rev-parse --show-toplevel)"\n'
        'PY="$(command -v python3 || command -v python)"\n'
        'if [ -z "$PY" ]; then\n'
        '  echo "x64base hooks: no python3 or python on PATH" >&2\n'
        '  exit 1\n'
        'fi\n'
    )
    pre_commit = (
        "#!/bin/sh\n"
        + marker
        + common
        + '"$PY" "$ROOT/tools/staging/repository_role_guard.py" || exit 1\n'
        + '"$PY" "$ROOT/tools/staging/prepush_gate.py" || exit 1\n'
    )
    pre_push = (
        "#!/bin/sh\n"
        + marker
        + common
        + 'HOOK_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"\n'
        + 'UPDATES="${TMPDIR:-/tmp}/x64base-pre-push-$$"\n'
        + 'trap \'rm -f "$UPDATES"\' EXIT HUP INT TERM\n'
        + 'cat > "$UPDATES" || exit 1\n'
        + '"$PY" "$ROOT/tools/staging/repository_role_guard.py" '
        + '--pre-push < "$UPDATES" || exit 1\n'
        + 'if [ -x "$HOOK_DIR/pre-push.x64base-preserved" ]; then\n'
        + '  "$HOOK_DIR/pre-push.x64base-preserved" "$@" '
        + '< "$UPDATES" || exit $?\n'
        + "fi\n"
    )

    if os.path.exists(pre_commit_path):
        existing_pre_commit = Path(pre_commit_path).read_text(
            encoding="utf-8", errors="replace"
        )
        accepted_pre_commit = (
            marker.strip() in existing_pre_commit
            or "# Installed by tools/staging/prepush_gate.py --install-hook"
            in existing_pre_commit
        )
        if not accepted_pre_commit:
            raise RuntimeError(
                f"refusing to overwrite unmanaged hook: {pre_commit_path}"
            )

    if os.path.exists(pre_push_path):
        existing = Path(pre_push_path).read_text(
            encoding="utf-8", errors="replace"
        )
        if marker not in existing:
            if os.path.exists(preserved_pre_push):
                raise RuntimeError(
                    "refusing to replace pre-push: preserved hook already exists: "
                    f"{preserved_pre_push}"
                )
            os.replace(pre_push_path, preserved_pre_push)
            try:
                os.chmod(preserved_pre_push, 0o755)
            except OSError:
                pass

    _write_managed_hook(
        pre_commit_path,
        pre_commit,
        accepted_legacy_markers=(
            "# Installed by tools/staging/prepush_gate.py --install-hook",
        ),
    )
    _write_managed_hook(pre_push_path, pre_push)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Enforce x64base repository path, branch, and push roles."
    )
    parser.add_argument("--root", help="override repository root for validation")
    parser.add_argument("--branch", help="override current branch for validation")
    parser.add_argument(
        "--pre-push",
        action="store_true",
        help="read and validate Git pre-push update records from stdin",
    )
    parser.add_argument(
        "--install-hooks",
        action="store_true",
        help="install managed pre-commit and pre-push hooks",
    )
    parser.add_argument(
        "--allow-staging-branch",
        action="store_true",
        help="allow an explicitly authorized promotion/* branch in staging",
    )
    args = parser.parse_args(argv)

    try:
        root = resolve_root(args.root)
        branch = resolve_branch(root, args.branch)
    except RuntimeError as exc:
        print(f"repository-role-guard: {exc}", file=sys.stderr)
        return 4

    # This reserved path must not fall through to a broader role on refusal.
    role = detect_codex_role(root) if is_codex_root(root) else (
        detect_role(root)
        or detect_declared_clone_role(root)
        or detect_development_topic_role(root, branch)
        or detect_branch_cut_role(root, branch)
    )
    allow_staging_branch = (
        args.allow_staging_branch
        or os.environ.get("X64BASE_ALLOW_STAGING_BRANCH") == "1"
    )
    errors = validate_worktree(
        role,
        branch,
        allow_staging_branch=allow_staging_branch,
    )
    if errors:
        for error in errors:
            print(f"repository-role-guard: BLOCKED: {error}", file=sys.stderr)
        return 2
    assert role is not None
    if (role is STAGING_ROLE and allow_staging_branch
            and branch.startswith("promotion/")):
        role = staging_promotion_role(branch)

    if args.install_hooks:
        try:
            install_hooks(root)
        except RuntimeError as exc:
            print(f"repository-role-guard: {exc}", file=sys.stderr)
            return 4
        print(f"repository-role-guard: installed managed hooks in {root}")
        return 0

    if args.pre_push:
        try:
            updates = parse_push_updates(sys.stdin)
        except ValueError as exc:
            print(f"repository-role-guard: {exc}", file=sys.stderr)
            return 4
        errors = validate_push_updates(role, updates, root=root)
        if errors:
            for error in errors:
                print(f"repository-role-guard: BLOCKED: {error}", file=sys.stderr)
            return 2

    print(
        "repository-role-guard: PASS: "
        f"{root} is the {role.name} worktree on {branch}; "
        + ("pushes are forbidden" if role.local_only else
         f"allowed remote branch is {role.allowed_remote_branch}")
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
