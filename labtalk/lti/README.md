# x64base LabTalk LTI 1.3 tool (AIF-194)

Status: **candidate**, slice L1 (core launch). Local only, bound to `127.0.0.1`.

Design and rulings: `docs/maintenance/X64BASE_LTI13_TOOL_SCOPING_V1.md`.
Code: `src/labtalk/lti/` (Python, LabTalk layer). Test platform: the local
Moodle sandbox in `labtalk/lti/sandbox/`.

Layer rule (owner, 2026-12-11): the MOODLE command stays in the engine and LTI
lives above it at the LabTalk level. DotTalk++ is not about grading, so no
launch, grade or LMS identity code goes into the engine.

## What L1 does

- OIDC third-party login (`/lti/login`), then the signed id_token launch
  (`/lti/launch`). The page says hello with the course, activity and role.
- Publishes the tool's public key at `/lti/jwks`.
- Checks the platform signature, issuer, client id, deployment id, state and
  nonce (PyLTI1p3). Each nonce is also retired on the server, so a replayed
  launch is refused (finding F5: PyLTI1p3 keeps nonces in the client-side
  Flask session and never retires them).
- Records each launch with opaque ids only: issuer, deployment, `sub`, roles,
  course and link ids and titles. No names, no email (ruling L-g).

Not yet: Deep Linking (L2), grades through the LMS outbox (L3), rosters (L4),
dynamic registration (L5), x64 tables in place of the interim JSON files, and
DPAPI protection for the private key (ruling L-h).

## State folder

`%LOCALAPPDATA%\x64base\lti` on Windows, `~/.x64base/lti` elsewhere, or
`X64BASE_LTI_HOME`. It holds the tool key pair (private key 0600), the Flask
session secret, `platforms.json`, `launches.jsonl` and `nonces/`. Nothing in
it goes into git.

## Use

Python 3.12 or later. Install the pinned packages first (one time):

```powershell
cd D:\code\ccode
.\.venv312\Scripts\python.exe -m pip install -r .\src\labtalk\lti\requirements.txt
```

Then, with the Moodle sandbox up and seeded (keep one WSL shell open so WSL
does not idle-stop Docker):

```powershell
cd D:\code\ccode
.\.venv312\Scripts\python.exe .\src\labtalk\lti\cli.py keys
.\.venv312\Scripts\python.exe .\src\labtalk\lti\cli.py register-moodle
.\.venv312\Scripts\python.exe .\src\labtalk\lti\cli.py serve
```

Open `http://localhost:8000`, sign in as `lti_student1` (or log in as admin
and use "Log in as"), open course LTI101 and the activity
"LabTalk hello (LTI L1)". A new window shows the hello page.
`cli.py status` lists the platform and the launch count.

## Tests

```bash
python labtalk/lti/tests/test_lti_state.py -v      # offline, no Moodle
python labtalk/lti/tests/e2e_moodle_launch.py      # needs the sandbox up and seeded
```

Run the unit test by file path, not with `python -m unittest labtalk/...`:
the repo-root `labtalk/` folder would shadow `src/labtalk`. The end-to-end
test runs the tool on 127.0.0.1:5001 with a temporary state folder and checks
student launch, teacher launch, replay refused, tampered signature refused,
privacy-safe records and the JWKS key. Proof:
`labtalk/proofs/runs/20261213_092346_lti_l1_core_launch_cloud.txt`.

## Credits

PyLTI1p3 (MIT, Dmitry Viskov and contributors), Flask (BSD-3-Clause, Pallets),
PyJWT (MIT), jwcrypto (LGPL-3.0, Latchset), cryptography (Apache-2.0/BSD),
requests (Apache-2.0). Moodle and moodle-docker by Moodle HQ (GPL-3.0).

LTI(R) is a trademark of the 1EdTech(R) Consortium, Inc. (1edtech.org).
x64base is not 1EdTech certified.
