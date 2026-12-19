# Canvas sandbox (AIF-198 slice C2b)

A local Canvas LMS site for testing the `CANVAS` command. FAKE data only,
bound to 127.0.0.1:8791 only. Ruling CV-l.

- canvas-lms is Instructure's open-source LMS, AGPL-3.0. We run Instructure's
  own published image and only call its REST API; nothing of canvas-lms is
  copied into this tree. Hosted Canvas is Instructure's service and is a
  different thing from this local copy.
- Image: `instructure/canvas-lms:stable`, pinned by digest in
  `canvas_sandbox.compose.yml`. It was built 2019-06-05 (Ruby 2.4). The owner
  chose it on 2026-12-13 PT because the current canvas-lms Docker build needs
  hosts the cloud container cannot reach; a script for the current build on
  Grimwood WSL is a later slice. Every read endpoint CANVAS calls exists in
  this version.

## Use (WSL or Linux with Docker)

    bash labtalk/canvas/sandbox/canvas_sandbox.sh up
    bash labtalk/canvas/sandbox/canvas_sandbox.sh token
    bash labtalk/canvas/sandbox/canvas_sandbox.sh status

`up` pulls the pinned images, sets up the database on the first run (a few
minutes), and starts four containers: postgres, redis, web, and jobs. The
jobs container (delayed_job) is required: without it the fake student sees
no assignments, because Canvas creates submission rows in background jobs.

`token` seeds the fake courses and users (safe to repeat) and writes a
60-day API token for the fake student `cnv_student1` to 0600 files outside
the repo, never to the screen:

- `~/.local/share/x64base/canvas/localhost-8791.token` and `.expires`
- under WSL also `%LOCALAPPDATA%\x64base\canvas\` (same names), where the
  Windows build of dottalkpp looks

Then in dottalkpp (owner login, both network switches on):

    CANVAS SITE http://localhost:8791
    CANVAS PROBE
    CANVAS PULL

`stop` keeps the site; `down` deletes the containers and the database volume.
The generated admin password is in `~/.x64base/canvas-sandbox/admin.pass`.

## OAuth2 sign-in (`devkey`, AIF-198 C4)

    bash labtalk/canvas/sandbox/canvas_sandbox.sh devkey

On the sandbox we are the admin, so `devkey` issues the developer key a
school would: name "x64base CANVAS (sandbox, confidential)", redirect URI
`http://127.0.0.1` (any port), turned on for the account. It writes
`localhost-8791.client` and `.secret` (0600) into the same token folders, as
`CANVAS CLIENT SET` would, and gives `cnv_student1` a fresh random password in
`~/.x64base/canvas-sandbox/student1.pass` (0600) so a browser can sign in.
Nothing is printed. Then in dottalkpp:

    CANVAS SITE http://localhost:8791
    CANVAS LOGIN

Sign in as `cnv_student1` and press Authorize. This 2019 image predates PKCE
and public keys, so it issues confidential keys only; `canvas_current.sh
devkey` (default `public`) covers the PKCE-only path. For an unattended run,
`node labtalk/canvas/sandbox/sandbox_consent.js <address> <password file>`
plays the browser (Playwright; refuses any host but localhost/127.0.0.1).

## Fake data

Courses CNV101 (2 assignments, 2 modules, an event, Lab 1 graded 87.5) and
CNV103 (12 quizzes, enough for Link-header paging at per_page=5). Users
cnv_teacher, cnv_student1 "Casey Student (fake)", cnv_student2, each with a
random password nobody needs (`devkey` resets `cnv_student1`'s into a 0600 file).

## The current canvas-lms build (`canvas_current.sh`)

The 2019 image is old. `canvas_current.sh` builds canvas-lms from a pinned
**current** release instead, with canvas-lms's own Docker development setup
(owner choice 2026-12-13 PT: "Both: 2019 now, current later"). It runs on
127.0.0.1:8792, so both sites can run side by side, and it uses the same fake
seed and the same token folders. It is meant for Grimwood WSL: the image
build downloads from deb.nodesource.com, apt.postgresql.org, rubygems.org
and the npm registry, which the cloud container cannot reach.

    bash labtalk/canvas/sandbox/canvas_current.sh fetch
    bash labtalk/canvas/sandbox/canvas_current.sh build
    bash labtalk/canvas/sandbox/canvas_current.sh up
    bash labtalk/canvas/sandbox/canvas_current.sh token

- `fetch` clones the release tag named in the script (shallow, about 1 GB)
  into `~/.x64base/canvas-current/canvas-lms` and refuses to go on unless the
  commit is the pinned one. To move to a newer release, change the tag and the
  commit together.
- `build` is the long step, about an hour the first time. It builds the
  images, installs the gems, node modules and assets, and sets up the
  database. The log is `~/.x64base/canvas-current/build.log`.
- `up` starts postgres, redis, web and jobs. In development mode the first
  page can take several minutes.
- `stop` keeps everything; `down` deletes the containers and the database
  volumes but keeps the clone.
- It writes only gitignored files inside the clone: `config/*.yml` copied from
  `docker-compose/config/`, `config/domain.yml`, `docker-compose.override.yml`
  (from canvas-lms's example), `docker-compose.x64base.yml` (our loopback port
  and admin settings) and an empty `.env`.

Then in dottalkpp: `CANVAS SITE http://localhost:8792`, `CANVAS PROBE`, and
`REGRESSION RUN CANVASRO` with `DOTTALK_CANVAS_TEST_SITE=http://localhost:8792`.

## Campus spine

Registered as `campus.svc.canvas_sandbox` in
`labtalk/registries/campus_services.yaml`, so `campus.ps1 status` sees it.
Containers stop when WSL idles out; the campus start command keeps a WSL
window open for that reason. The first `up` on Grimwood needs WSL egress for
the image pulls (`NET EGRESS OPEN`).
