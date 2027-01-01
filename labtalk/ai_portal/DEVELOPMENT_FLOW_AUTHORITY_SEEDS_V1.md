# x64base Development Flow, Locations, and Authority Seeds v1

Status: **Mandatory AI cold-start context**
Declared by: x64base maintainer
Applies to: x64base, DotTalk++, LabTalk, public repository, and website work

These seeds prevent a new AI conversation from inventing a new source tree,
branch, or publication route. Read them before inspecting, changing, staging,
committing, or publishing project work.

## Seed 1 — Development Source Authority

`D:\code\ccode` is the authoritative development tree for source and runtime
truth.

- Begin source investigation and implementation here.
- Inspect the current branch and relevant working-tree state before acting.
- A dirty or mixed working tree may contain valid maintainer work. Preserve it.
- Do not clean, reset, replace, or broadly stage unrelated work.
- Do not treat a clean public checkout as newer or more authoritative merely
  because it is cleaner.

The checked-out branch is current workspace state, not a universal branch name.
A new chat is not a reason to create, switch, or rename a branch. Branch changes
require an explicit maintainer instruction for the task.

## Seed 2 — Curated Publication Flow

The publication flow is one-way and selective:

```text
D:\code\ccode
  authoritative development source and runtime work
        |
        | reviewed, relevant, clean work only
        v
C:\x64base
  curated publication staging tree and Git working repository
        |
        | commit and push from here
        v
github.com/deraldg/x64base
  public projection / snapshot
```

`C:\x64base` is **sterilized publication staging, not a second authority.**
It is rebuilt through the governed staging process from a verified public
baseline plus reviewed promotion material. Rebuildable does not mean an AI may
wipe, reset, clean, or repurpose it. The mechanics of the allow-list projection,
source-promotion lane, preservation requirements, and why development keeps its
own history are in `PROMOTION_MODEL_SEED_V1.md`. Read it before changing how
promotion works.

`C:\x64base` is not a competing development source. It receives the clean,
relevant subset promoted from `D:\code\ccode`. Before committing, compare the
staged copy with the intended development files and run proof appropriate to the
change.

That comparison has three required states: the authoritative development file,
the `C:\x64base` working-copy file, and the Git index/commit that will actually
be pushed. A byte-identical untracked file can participate in a local CMake
build while remaining absent from GitHub. Working-copy equality and a
successful build therefore do not prove publication completeness; verify every
required source with `git ls-files` or the equivalent committed-blob check.

The GitHub `main` branch is canonical for the current **public snapshot** only.
It is not the authority over active development in `D:\code\ccode`.

**Remote/hosted agents -- baseline on `development`, not `main`.** `development`
is pushed to `origin` and is the richer, current branch; `main` lags it. A
hosted AI that sees only GitHub MUST enumerate branches
(`git ls-remote --heads origin`) and baseline feature/source/prior-art work on
`development`, recording its exact commit. Do not treat `main` as authority
merely because it is the default branch or the only branch checked. If you
cannot reconcile against `development`, say so and mark the work provisional --
do not claim `main` == authority. (Observed 2026-08: a hosted agent based
trigger work on the `main` snapshot and missed the richer `development` surface.)

Repository and branch roles are binding:

- `D:\code\ccode` is the `development` authoring worktree and may push only
  `development`.
- `C:\x64base` is the sterilized `main` staging worktree and is the only local
  workflow permitted to update GitHub `main`.
- Never push `development:main` and never merge the `development` branch into
  `main`. A reviewed source-promotion branch is created from `main` in staging;
  it is not the development branch.
- Run `python tools\staging\repository_role_guard.py` before commit or push.

The durable rule is
`docs/contracts/REPOSITORY_ROLE_AND_PROMOTION_CONTRACT_V1.md`.

## Seed 3 — Public-Only Work Is Not Integrated Work

A change made directly in `C:\x64base` or on GitHub does not prove that the
authoritative development tree contains the change.

If a public-only fix exists:

1. identify the exact public commit and changed files;
2. inspect the corresponding files in `D:\code\ccode`;
3. implement or reconcile the fix in the development tree without overwriting
   unrelated maintainer work;
4. build or test from the development tree;
5. promote the reviewed result through `C:\x64base` again.

For example, a COMMIT fix present on GitHub but absent from
`D:\code\ccode\src\cli\cmd_commit.cpp` is public-only, not integrated.

## Seed 4 — Documentation and Website Authority

`D:\dev\x64base-site` is the website source tree; until the sandbox has moved in
there, new web work goes to `D:\dev\x64base-site-sandbox` (`AI_PORTAL.md`, "New web
work goes to the sandbox"). The live website and its
repository content are downstream documentation surfaces.

- Public documentation may summarize reviewed project truth.
- Website prose, AI conversation, and generated summaries do not override
  source or runtime evidence.
- Runtime claims must trace back to `D:\code\ccode` and appropriate proof.
- Website work follows its own repository workflow and must not be used to
  reverse-populate runtime source automatically.

## Mandatory Task Start

Every AI-assisted task in this project must begin with this orientation:

1. classify the task as development, publication staging, public-repository,
   website, or read-only review work;
2. identify the authoritative root for that class of work;
3. inspect the relevant files, current branch, and local changes before edits;
4. state any conflict between the request, this seed, and observed workspace
   state instead of silently choosing a different authority;
5. keep the task on the existing branch unless the maintainer explicitly asks
   for a branch operation.

Before any source-code mutation, also complete the mandatory contract preflight
in `D:\code\ccode\labtalk\ai_portal\SOURCE_MUTATION_CONTRACT_GATE_SEED_V1.md`.
Source authority does not mean source is unconstrained; registered contracts
and source usage/contract annotations must be read before editing.

For runtime/source work, continue in this order:

1. change and prove the work in `D:\code\ccode`;
2. select only the clean, relevant files for `C:\x64base`;
3. compare staged files with the intended development result;
4. verify that every required staged source is tracked in the intended Git
   commit, not merely present in the C working tree;
5. test the staged/public form in proportion to risk;
6. commit and push from `C:\x64base` only when authorized.

## Mandatory Long-Build Operator Handoff

Full, clean, dependency-restoring, or otherwise long-running compile/build
scripts are maintainer-operated PowerShell handoffs. An AI partner must prepare
the exact command, working directory, expected outputs, and success/failure
evidence, then return control to the maintainer to run it.

- Do not start, poll, or babysit a long build unless the maintainer explicitly
  authorizes that build in the current task.
- Quick, bounded configuration checks, targeted tests, and artifact inspection
  may be run by the AI when they are proportionate to the task.
- Treat an interrupted or timed-out build as unproven. Do not infer success from
  partial output or prior artifacts.
- After the maintainer runs the handoff, record the command, exit status, key
  output, artifact timestamp, and any supplied transcript before advancing the
  proof or promotion gate.
- Never assume the artifact directory from the configuration name. Read the
  actual target path from the final build output and verify that exact file.
  In the current staged Visual Studio layout the DotTalk++ target is
  `C:\x64base\build\src\Release\dottalkpp.exe`, not
  `C:\x64base\build\Release\dottalkpp.exe`.

This handoff rule applies in both `D:\code\ccode` and `C:\x64base`, and to a
long website build in `D:\dev\x64base-site`. It does not move source authority
or permit a build result to replace behavioral proof.

## Mandatory Task Closeout

Do not report a source task as complete without distinguishing these states:

- development files changed in `D:\code\ccode`;
- development proof run and its result;
- files promoted to `C:\x64base`;
- staging/public proof run and its result;
- commit created in `C:\x64base`;
- branch and commit pushed to GitHub.

Report only the states actually completed. Name the root, branch, and commit
when relevant so the next AI conversation can resume without guessing.

## Authority and Permission Boundary

This seed records project truth and workflow; it does not grant standing
permission to mutate, commit, push, publish, delete, reset, clean, or change
branches.

- The maintainer declares project locations, workflow, and task authorization.
- Source defines implementation.
- Runtime and tests provide proof.
- HELP and reviewed documentation explain proven behavior.
- The AI Portal selects and carries this context forward.

If another document or AI conversation conflicts with these seeds, surface the
conflict to the maintainer. Do not invent a third workflow.
