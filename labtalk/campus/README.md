# LabTalk Campus Spine v1

Status: **candidate** (review needed). Owner "go" 2026-12-11 PT; the spine
lives in `labtalk/` (owner pick, same day).
Lane: AIF-194 (LabTalk LMS / LTI sandbox). Project: `project.labtalk.campus`.

## What it is

`LABTALK_CAMPUS_ARCHITECTURE_v0.md` describes LabTalk as a campus of
buildings: the Runtime Systems Lab, the LMS, the AI lab, the Campus Map and
others. Until now nothing listed the services those buildings run, how to
start them, or whether they are up. The spine is that list plus one command
that reads it.

```text
labtalk/registries/campus_services.yaml   one row per long-running service
src/labtalk/campus/cli.py                 list | status | up <svc> | stop <svc>
campus.ps1  (repo root)                   Windows entry; picks the venv python
LabTalk Portal -> Campus                  the same rows, plus "Check campus services"
```

The spine **dispatches**; it does not own. Each service keeps its own start
script in its own lane (`labtalk/lti/sandbox/moodle_sandbox.sh`,
`start_dtbbsd.ps1`, ...), and that script stays the authority.

## Use

```powershell
cd D:\code\ccode
.\campus.ps1 status
.\campus.ps1 up moodle_sandbox
.\campus.ps1 stop moodle_sandbox
```

`status` changes nothing. It opens a TCP connection to each listen address
and, where the row names a probe path, does one HTTP GET. Example output:

```text
STATE     SERVICE          LISTEN           HTTP  LANE
up        moodle_sandbox   127.0.0.1:8000   200   AIF-194
up        bbs_daemon       127.0.0.1:8765         AIF-057
up        house_ollama     127.0.0.1:11434  200   AIF-053
down      site_dev         127.0.0.1:3000         AIF-107
```

`up moodle_sandbox` opens its own window running WSL with the sandbox up and
a `sleep infinity` attached. **Leave that window open.** WSL stops its VM,
and Docker with it, once nothing is attached; that is why the Moodle site
went away after the first install on Grimwood. `stop moodle_sandbox` stops
the containers (the site survives); then close the window.

## Rules for a registry row

- **Loopback only.** A row whose `listen` is not `127.0.0.1`, `localhost` or
  `::1` is refused by the CLI and the test. A campus service reachable from
  other machines needs its own owner ruling first.
- **No credential values.** `credential_location` names a folder; the test
  fails on any `password:`, `token:`, `secret:` key.
- `start` / `stop` are argv lists run without a shell from the repo root,
  keyed by platform (`windows`, `wsl`). `{repo}` and `{repo_wsl}` are filled
  in by the CLI.
- A service with no registered command says so and points at its docs; the
  spine never guesses.

## The LMS building: Moodle sandbox

The Moodle sandbox (`labtalk/lti/sandbox`, Moodle 5.3 in WSL Docker on
`http://localhost:8000`) is the LMS lane's dev Moodle. Read path, all
read-only:

```bash
# in WSL, from the repo root, with the sandbox up and seeded
bash labtalk/lti/sandbox/moodle_sandbox.sh ws-token
```

That turns on web services and REST, creates the service `x64base_readonly`
holding only six read functions, authorises the fake student
`lti_student1`, adds one fake graded assignment to LTI101, and writes the
student's token to 0600 files **outside the repo**:
`~/.x64base/moodle-sandbox/ws_readonly.token`,
`~/.local/share/x64base/moodle/localhost-8000.token`, and under WSL the
Windows user's `%LOCALAPPDATA%\x64base\moodle\localhost-8000.token`.

```powershell
cd D:\code\ccode
$py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
& $py12 .\src\labtalk\lms\moodle_probe.py
```

The probe (also Portal -> LMS -> "Read Moodle sandbox") prints the site,
user, courses, assignments and grade items. It refuses any function not on
its allow-list before anything goes on the wire, sends the token only in the
POST body, never prints it, and accepts plain http only for a loopback host.
Writes stay behind the LMS outbox and `ReservedTransport` (owner pick
2026-12-09: read-only first, writes later).

## Tests

```powershell
cd D:\code\ccode
$py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
& $py12 .\labtalk\campus\tests\test_campus_services.py
& $py12 .\labtalk\lms\tests\test_moodle_probe.py
```

Run them by path, not with `-m unittest` from the repo root: there the
`labtalk/` folder shadows the `src/labtalk` package.

## Open

- More buildings can register services as they gain one (dottalk-webui,
  an LTI tool server in a later AIF-194 slice).
- Whether the spine earns its own AIF number is the owner's call; it rides
  AIF-194 for now because its first service is that lane's sandbox.
