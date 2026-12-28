# Running DotTalk++ from a card clone (mobile setup)

Status: review-needed (written 2026-12-01).

A card clone is a full development clone of the DotTalk++ tree kept on a
removable drive (an SD card, a USB stick, an external SSD), so you can carry
the engine, its data and its tooling between machines. It is a second
development clone, not a copy of the desk clone: it has its own working tree,
its own data root and its own identity catalog.

## What is different on a card

- **The drive letter changes.** Whatever letter the machine hands out is the
  root for that session. Never type `D:\code\ccode` into a command you run on
  the card. Resolve the root instead:

  ```powershell
  cd (git rev-parse --show-toplevel)
  ```

- **The clone names its own role.** The commit and push guard
  (`tools/staging/repository_role_guard.py`) recognises the desk clone by its
  path. A card has no fixed path, so the clone declares itself once with a
  repository-local setting.
- **The Python venv carries the drive letter.** `.venv312` stores absolute
  paths, so it has to be rebuilt whenever the letter changes.
- **Commit hooks do not travel.** Git does not version `.git/hooks`, so a new
  clone has none until you install them.
- **The identity catalog is local.** Since commit b8703c305 (2026-11-30) the
  tables under `dottalkpp\data\metadata\identity` are gitignored, because
  `SYSUSER.dbf` holds password and token hashes. A card clone creates its own
  catalog with `BBS INIT`, with no passwords set. Nothing else creates one: a
  lost catalog must be restored from a backup, not replaced without a word.

## Expected layout

`make_venv.ps1` builds `.venv312` on python.org Python 3.12 when the machine
has it (the house standard since 2026-12-13; install with
`winget install --id Python.Python.3.12 --scope user --source winget`). When
it does not, it falls back, with a warning, to vcpkg's python beside the clone
on the same card. That fallback has no `python3.dll`, so packages built for the
stable ABI (cryptography, the LTI tool) will not import under it.

```
<card>:\
  ccode\      the clone (any folder name works)
  vcpkg\      vcpkg, with installed\x64-windows populated
```

## First-time setup

Run each block from PowerShell with the card inserted. Each block sets up its
own working directory.

1. **Clone onto the card and switch to the development branch.** Replace `E:`
   with the card's letter.

   ```powershell
   cd E:\; git clone https://github.com/deraldg/x64base.git ccode; cd E:\ccode; git switch development
   ```

   If git refuses with "detected dubious ownership" (common on exFAT and FAT
   cards, which record no file owner), mark that one path as safe:

   ```powershell
   git config --global --add safe.directory E:/ccode
   ```

2. **Declare the clone a development clone.** This must be repository-local.
   A global value is ignored on purpose, because it would bless every clone on
   the machine. A card can only declare `development`; staging stays path-only.

   ```powershell
   cd (git rev-parse --show-toplevel); git config --local x64base.role development
   ```

3. **Build the Python venv.**

   ```powershell
   cd (git rev-parse --show-toplevel); .\make_venv.ps1
   ```

4. **Install the commit hooks.**

   ```powershell
   cd (git rev-parse --show-toplevel); $py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'; & $py12 .\tools\staging\prepush_gate.py --install-hook
   ```

5. **Build the engine.** The default `pro-md` preset reads `VCPKG_ROOT`, so
   point it at the card's vcpkg for this shell. The host machine needs MSVC
   (Visual Studio Build Tools) and CMake.

   ```powershell
   cd (git rev-parse --show-toplevel); $env:VCPKG_ROOT = Join-Path (Split-Path (Get-Location)) 'vcpkg'; cmake --preset pro-md; cmake --build build --target dottalkpp --config Release
   ```

6. **Run it.** `datarun.ps1` stages the newest build into `dottalkpp\bin` and
   runs it over the card's own `dottalkpp\data`.

   ```powershell
   cd (git rev-parse --show-toplevel); .\datarun.ps1
   ```

7. **Create the member list and secure the owner account on this clone.**
   `BBS INIT` creates a member list with no passwords, and the BBS tables. At
   the dottalkpp prompt, not in a shell argument:

   ```
   BBS INIT
   USER PASSWD member.derald <secret>
   USER LOGIN member.derald <secret>
   ```

   Type secrets only at the dottalkpp prompt. A secret passed through
   `.\datarun.ps1 -CommandLines` or any other shell argument is saved in your
   PowerShell history in plain text. AI members that need to log in on this
   clone need their own `USER TOKEN` here too; tokens minted on the desk clone
   do not travel.

## Each time you plug the card into a machine

If the drive letter is the same as last time, nothing is needed. If it
changed, rebuild the venv:

```powershell
cd (git rev-parse --show-toplevel); .\make_venv.ps1
```

On a machine you have not used the card on before, repeat the
`safe.directory` step if git asks for it, and step 5 if you want a build made
on that machine.

## Moving work between the card and the desk

Both clones push and pull the `development` branch, and nothing else. Commit
on one, push, then pull on the other. The guard refuses any other branch or
push target from a card clone, the same as from the desk clone.

Data under `dottalkpp\data` that is gitignored stays where it was written.
That includes the identity catalog, so the card and the desk keep separate
members, grants, passwords and tokens.

## Updating a card clone made before 2026-11-30

Commit b8703c305 stopped tracking the identity tables. When an older card
clone pulls it, git deletes that clone's copies of those tables. If the card
clone has members, grants or passwords of its own that you want to keep, back
the folder up first.

Check whether the card clone has already pulled that commit:

```powershell
cd (git rev-parse --show-toplevel); git ls-files dottalkpp/data/metadata/identity | Measure-Object | Select-Object Count
```

- **Count is 10:** it has not pulled yet. Back up, then pull:

  ```powershell
  cd (git rev-parse --show-toplevel); $dst = Join-Path (Split-Path (Get-Location)) ("identity_backup_" + (Get-Date -Format yyyyMMdd_HHmmss)); Copy-Item .\dottalkpp\data\metadata\identity $dst -Recurse; Get-ChildItem $dst -Filter *.dbf | Measure-Object | Select-Object Count
  ```

  It should print 10. The backup lands beside the clone, outside the working
  tree, so git never sees it. Then pull:

  ```powershell
  cd (git rev-parse --show-toplevel); git pull origin development
  ```

  To restore the catalog afterwards, copy the `.dbf` files from the backup
  back into `dottalkpp\data\metadata\identity`. They are now ignored, so they
  stay local.

- **Count is 0:** it has already pulled, and a backup no longer helps. On its
  next start the engine rebuilds the catalog from its built-in seed, with no
  passwords. Do step 7 of the first-time setup again.

## What does not travel

- **The BBS daemon.** `dottalk_bbsd` runs as the `DotTalkBBSD` scheduled task
  on the desk machine and is started from the desk clone's path. A card clone
  runs the CLI; it does not register or run the daemon.
- **Environment variables** such as `DOTTALK_ALLOW_HOST_COMMANDS` and
  `VCPKG_ROOT`. Set them in each shell that needs them.
- **Grants and tokens**, as above: the identity catalog is per clone.

## Troubleshooting

- **The guard refuses the root.** Check the declaration:
  `git config --local --get x64base.role` must print `development`, and you
  must be in the main clone, not a linked worktree (a worktree shares the
  config but is refused on purpose).
- **`ModuleNotFoundError: yaml`.** The tool ran under the wrong Python, or the
  venv still points at an old drive letter. Rerun `.\make_venv.ps1` and call
  tools through `$py12`.
- **"No standard Python 3.12 found and no vcpkg python3 fallback".** Install
  python.org 3.12 (the winget line above), or put vcpkg beside the clone with
  `<card>\vcpkg\installed\x64-windows\tools\python3\python.exe` populated.
- **`DLL load failed while importing _rust`** (or another `.pyd`). The venv
  sits on the vcpkg fallback. Install python.org 3.12 and rerun
  `.\make_venv.ps1`, then `.\build_pydottalk.ps1`.
- **The exe fails to load a DLL** (`lmdb.dll`, `sqlite3.dll`, `tvision.dll`).
  Build with a vcpkg preset first so `vcpkg_installed` is populated;
  `datarun.ps1` stages those DLLs beside the exe.
