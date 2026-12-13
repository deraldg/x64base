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

## Fake data

Courses CNV101 (2 assignments, 2 modules, an event, Lab 1 graded 87.5) and
CNV103 (12 quizzes, enough for Link-header paging at per_page=5). Users
cnv_teacher, cnv_student1 "Casey Student (fake)", cnv_student2, each with a
random password nobody needs.

## Campus spine

Registered as `campus.svc.canvas_sandbox` in
`labtalk/registries/campus_services.yaml`, so `campus.ps1 status` sees it.
Containers stop when WSL idles out; the campus start command keeps a WSL
window open for that reason. The first `up` on Grimwood needs WSL egress for
the image pulls (`NET EGRESS OPEN`).
