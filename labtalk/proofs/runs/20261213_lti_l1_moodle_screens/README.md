# LTI L1 on Grimwood: Moodle sandbox screens (AIF-194)

Captured by the owner on Grimwood (Windows 11 host, Moodle in WSL Docker), 2026-12-11 and
2026-12-13 PT. Filed from the owner's screenshots folder on 2026-12-13 PT by
member.ai.claude.cowork (screenshot harvest; owner picked "all curated").

These complement the launch evidence already in the tree:
`../20261213_103937_lti_l1_grimwood_launch.txt` and `.png` (the "Hello, instructor" page from
the same session) and the cloud proof `../20261213_092346_lti_l1_core_launch_cloud.txt`.

| File | Captured (PT) | What it shows |
|---|---|---|
| `moodle-sandbox-up-and-seed.png` | 2026-12-11 08:24 | WSL shell: `moodle_sandbox.sh up` and `status` -> Moodle 5.3.2+ (Build 20261208) with db (postgres:17), mailpit and webserver containers, webserver on 127.0.0.1:8000; then the seed script: course LTI101, lti_teacher, lti_student1 and lti_student2 enrolled, mod_lti (External tool) enabled. |
| `moodle-signin-lti-sandbox.png` | 2026-12-13 10:30 | The sandbox sign-in page ("Log in to x64base LTI sandbox"), form side only. |
| `moodle-dashboard-admin.png` | 2026-12-13 10:38 | Signed in as the sandbox admin: site name x64lti, Dashboard, one minute before the 10:39 launch. |

Redaction (house pattern): each image is cropped to the page or window body. Browser tabs, the address bar (IDs), the bookmarks bar, signed-in account names, email addresses and personal directory names were removed. Nothing inside the kept area was edited unless a note below says so.

Extra redaction: `moodle-sandbox-up-and-seed.png` is cut ABOVE the last two lines of the
window. Those lines printed the sandbox admin password (`cat ~/.x64base/moodle-sandbox/admin.pass`)
and the user@host prompt. The crop also drops the earlier prompt lines. The repo path
`/mnt/d/code/ccode/labtalk/lti/sandbox/seed_lti_sandbox.php` in the docker cp line is kept.
The sign-in crop drops Moodle's stock photo panel; the red icons in the form fields are a
password-manager browser extension, not part of Moodle.
