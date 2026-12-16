# LTI sandbox: local Moodle test LMS (AIF-194 slice L0)

Status: **candidate**. Local only, bound to `127.0.0.1`. No LTI code yet.

This is the test platform for the x64base LTI 1.3 tool lane
(`docs/maintenance/X64BASE_LTI13_TOOL_SCOPING_V1.md`, ruling L-j). It's also
the sandbox the MOODLE command lane asked for (ruling M-k), so both lanes test
against the same Moodle.

Layer rule (owner, 2026-12-11): the LTI tool lives at the LabTalk level, and
DotTalk++ is not about grading. Nothing in this folder touches the engine.

## What it runs

| Piece | Source | License | Pinned |
| --- | --- | --- | --- |
| Moodle LMS | github.com/moodle/moodle | GPL-3.0 | branch `MOODLE_503_STABLE` |
| moodle-docker | github.com/moodlehq/moodle-docker (Moodle HQ) | GPL-3.0 | commit `f0583ec8b` |
| Postgres 17, PHP 8.3 Apache, Mailpit | Docker Hub images used by moodle-docker | open source | via moodle-docker |

Only three containers start: db, webserver and mailpit. Behat's selenium and
exttests containers are skipped, which saves about 3.8 GB. Expect about 3.6 GB
of images plus the Moodle checkout.

Credit: Moodle and moodle-docker by Moodle HQ and contributors. LTI(R) is a
trademark of the 1EdTech(R) Consortium, Inc. (1edtech.org).

## Use (WSL bash, or any Linux with Docker)

```bash
cd /mnt/d/code/ccode
bash labtalk/lti/sandbox/moodle_sandbox.sh up       # first run ~2 min + image pulls
bash labtalk/lti/sandbox/moodle_sandbox.sh seed     # course LTI101, 1 teacher, 2 students
python3 labtalk/house_schema/scripts/house_bundle.py moodle   # house schema -> Moodle upload CSVs
bash labtalk/lti/sandbox/moodle_sandbox.sh house-seed   # AIF-200 S4: the fictional house college
bash labtalk/lti/sandbox/moodle_sandbox.sh house-course MCC-W26HIST150-03   # S5: course id + member idnumbers (JSON)
bash labtalk/lti/sandbox/moodle_sandbox.sh ws-token # read-only web service + token for lti_student1
bash labtalk/lti/sandbox/moodle_sandbox.sh status
bash labtalk/lti/sandbox/moodle_sandbox.sh stop     # keeps the site
bash labtalk/lti/sandbox/moodle_sandbox.sh down     # removes containers: site database is gone
```

Browse to `http://localhost:8000` and sign in as `admin`. The password is
generated on the first `up` and kept in `~/.x64base/moodle-sandbox/admin.pass`
(mode 600, outside the repo). All state lives in `~/.x64base/moodle-sandbox/`,
which you can override with `X64BASE_MOODLE_SANDBOX`. The port can be changed
with `X64BASE_MOODLE_PORT` (default `127.0.0.1:8000`).

Seeded users (`lti_teacher`, `lti_student1`, `lti_student2`) get random
passwords that are neither printed nor stored. Later slices sign in as them
through LTI launches, or through the admin's "Log in as".

## Needs

- `git`, `curl`, and Docker reachable without sudo. In WSL that means Docker
  Engine installed in the distro (with the user in the `docker` group), or
  Docker Desktop with WSL integration turned on.
- No inbound network. The site is reachable from this machine only.

## Grimwood notes (measured 2026-12-11)

- **First `up` needs egress.** Grimwood's WSL VM has outbound traffic blocked
  by design (AIF-053 egress isolation; Windows itself is not affected). The
  first `up` has to clone two repos and pull about 3.6 GB of images, so open
  egress for that one run. You have to be logged in as owner in an
  interactive DotTalk++ session (datarun's batch mode runs as `member.public`
  and is refused):
  `USER LOGIN member.derald`, then `NET EGRESS OPEN MINUTES 20 <reason>`,
  then run `up`, then `NET EGRESS CLOSE`. Each OPEN or CLOSE raises a UAC
  prompt, so you don't need an elevated shell. After that first run
  everything is cached and the sandbox runs with egress closed, because it
  uses only localhost. Since 2026-12-13, `up` probes GitHub for 10 s and
  prints these steps instead of hanging in git for two minutes.
- **WSL shuts down when its last window closes**, and that stops Docker and
  the containers. Separate `wsl -- ...` commands each start and leave the VM,
  so after `seed` the next `status` found nothing running. The containers
  and the site are only stopped, not deleted: `up` brings them back in
  seconds. Either keep one `wsl` shell open while you use Moodle, or use
  `.\campus.ps1 up moodle_sandbox`, which keeps its own window attached.
  `status`, `seed` and `ws-token` now say "containers NOT RUNNING ... Run:
  up" instead of the misleading "site not installed".

## Proof

- Cloud container (Linux, Docker 29.9.3), 2026-12-11:
  `labtalk/proofs/runs/20261211_064429_lti_l0_moodle_sandbox_cloud.txt`.
  That proof covers up, seed, an idempotent re-seed, status, stop, up again
  with the site surviving, and down. Every exit code was 0, and the login page
  returned HTTP 200.
- Grimwood WSL (Docker 29.2.1), 2026-12-11: `up` (after NET EGRESS OPEN) and
  `seed` passed with Moodle 5.3.2+ and LTI101 plus three users. The `status`
  that followed found the containers stopped by WSL idle shutdown (see above).
- Status/egress fixes, cloud container, 2026-12-13:
  `labtalk/proofs/runs/20261213_091319_lti_sandbox_status_egress_cloud.txt`.

## Findings while building (co-development record)

- Moodle 5.3 deprecates `user_create_user()` (MDL-82650). The seed uses
  `\core\user::create_user()` when it exists and falls back otherwise.
- Docker Hub answered 429 (rate limit) once from the cloud. A retry worked.
- Under `set -o pipefail`, a `tr </dev/urandom | head` pipeline dies with
  SIGPIPE (exit 141). The password generator now reads a fixed number of bytes.

## Read-only web service (`ws-token`)

`ws-token` (script `ws_readonly_sandbox.php`, idempotent) makes this sandbox
the LabTalk LMS lane's dev Moodle. It turns on web services and REST, creates
the service `x64base_readonly` with six read functions only, authorises
`lti_student1`, adds one fake graded assignment to LTI101, and writes that
student's token to 0600 files outside the repo (see `labtalk/campus/README.md`).
The LabTalk probe `src/labtalk/lms/moodle_probe.py` reads it. Writes are
refused twice: by the probe's allow-list, and by Moodle, because the service
holds no write function. Proof:
`labtalk/proofs/runs/20261211_183323_campus_spine_moodle_readonly_cloud.txt`.

The sandbox is listed on the campus spine as `moodle_sandbox`
(`labtalk/registries/campus_services.yaml`); on Windows,
`.\campus.ps1 up moodle_sandbox` starts it in a window that keeps WSL alive.
