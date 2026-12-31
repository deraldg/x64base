# A public SQL page on its own small server

Status: alpha (the owner's word, 2026-12-30), AIF-215 step 3. Online since 2026-12-29 PT at
<https://try.x64base.ai/sql>, on a rented server with 1 GB of memory (DigitalOcean, $6 a
month; the owner's go the same day). This folder is what is on it.

    browser --HTTPS--> Caddy --> the page (gui/web) --> bindings/js --> x64base_sqld --> the tables
                       :443      127.0.0.1:3020                         127.0.0.1:8766

Only Caddy can be reached from outside. The companies' moving screens under `/show/` are files
that Caddy sends itself; they ask nothing of the page or the SQL server. The databases, each an app of `HOUSE_Apps`:

| Address | App | The data |
| --- | --- | --- |
| `/` | Cascade Precision Mfg | 330 made-up records |
| `/chinook` | Chinook Music Store | a sample by Luis Rocha, MIT; the credit is at the foot of its pages, the license beside its tables |
| `/students` | My Community College | made-up people and courses (`labtalk/house_schema`) |
| `/sap` | Pseudo-SAP ERP | made-up records in SAP's table names; every page says that it is not affiliated with or endorsed by SAP SE |
| `/creamery` | Long Tom Creamery | a made-up company; its input forms are only in the desktop app |
| `/boats` | Oregon Rain Forest | the same |

`APPS` in `bundle.sh` and `databases` in `sqld.json` name them. Add only data that may be
public. The one login may read them all.

A visitor of Cascade can also change it, on a practice copy: see below.

## The home page

<https://x64base.ai> says what the site is before a visitor meets a table: two companies to
watch, three questions to ask, then every database. It is files in `home/`, which Caddy sends
itself, so it opens when the SQL server is busy or away.

- **The words** are in `home/index.html`, the three questions in `home/questions.json`.
- **The list of databases** is written by `home.mjs` from the same rows as the page's, so an
  app added to `APPS` is there too. The colors are the first app's theme in `HOUSE_Themes`.
- **A question** opens the SQL page with the query in the box (`/sql#ask=...`). Nothing runs
  before the visitor presses Run.
- **The pictures** are of the companies' screens on one date, which the foot of the page says;
  `home/pictures.provenance.json` has how they were made. Take new ones when the screens change.
- The FAQ repeats limits from "What a visitor can and can't do" below: change both together.
- **Home**, first at the top of every database page and of the moving screens, leads back to it.
  The screens' link is `/home`, which Caddy sends to the home page, or to `/` when there is none.

It has a name of its own, which `setup.sh` takes as a second word; without one there is no
home page. That name and its `www.` must point at the server first (two A records), or Caddy
can't get their certificates. `Update-PublicPage.ps1` looks at that before it gives the name.

## The companies at work

`/show/creamery/screens/` and `/show/boats/screens/` are the companies' own screens
(`dottalkpp/data/systems/<company>/screens`), where one dial takes the whole company through
its year. `SHOWS` in `bundle.sh` names the companies; `shows.mjs` copies their screens and
adds the link **Its database**. On the page, **Watch it work** goes the other way, and
**Other databases** lists them too.

They show a saved copy of the year, made from the same tables, and don't change when somebody
runs a query. The tables here are read-only, so the two stay the same.

## Practice copies

**Try editing** gives a visitor a copy of Cascade's tables that nobody else sees. They change,
add and delete rows in it, and every screen, report and query of theirs shows the result.
**Refresh data** puts the first data back in that one copy. After 30 quiet minutes the next
visitor may have it, with the first data put back before they get it.

- `sqld.json` names eight copies, `cascade_try1` to `cascade_try8`, each a folder below
  `/var/lib/x64base-practice/cascade`; `original/` beside them is what they are made from. To
  have more or fewer, change the list there; `setup.sh` makes the folders. When all are taken,
  a ninth visitor is told so and can still look around.
- `PRACTICE` in `bundle.sh` names the apps that have them. The rules a row must pass come from
  the bundle's `scripts/<bundle>_rules.dts` and `meta/`, as in the desktop app, except that
  the page also checks the links that `meta/` calls SOFT.
- They are for practice only. An update or a restart of the page puts every copy away.

The two statements at once are what keep the memory in bounds, measured 2026-12-30 PT in a Linux cloud
container, with this bundle set up by `setup.sh` (stand-ins for apt and the firewall) and both
services under a real systemd with all their restrictions. Eight visitors editing, refreshing and opening every
report, twelve reading the six databases, and too large queries beside them: the SQL server
used 345 MB at the most and the page 203 MB, no answer was wrong, and the slowest took 2.7 s.
Without that limit the server used 516 MB. Neither program could write to `original/`
or to the tables everybody sees.

## Try the public rules first, on Grimwood

    .\cascade_app.run.ps1 -AsPublic

It opens `http://127.0.0.1:3021/sql`, on this computer only, and can run beside `-Web`. It
uses Grimwood's own SQL server and logins, so the time and memory limits there are the
ones in Grimwood's `sqld.json`. Rebuild the SQL server first (`.\build.ps1`), or the
backstop of contract S, 9m is not in it.

## What a visitor can and can't do

| | |
| --- | --- |
| Read these apps' tables | yes, 200 or 1,000 rows at a time |
| Change what others see | no: the connection, the login and the tables' files are all read-only |
| Change a practice copy of Cascade | yes, one row at a time in the page's own form; SQL typed there only reads, as everywhere |
| Reach another file | no: a table is a name in one folder, and no function here opens a file |
| Run a long query | it is stopped after 5 seconds, or ended with its connection after 8 |
| Use much memory | 128 MB for a query |
| Run many | 2 at once and 60 a minute for one address; 8 at once for everybody, 3 of them running |
| Change much | 60 changes a minute, and in one copy 500 changes and 200 new rows until it is refreshed; 4 copies for one address |
| Send much | 4,000 bytes for a query, 12,000 for a changed row; 600 requests a minute |
| Get in anywhere else | each program has a user of its own, and systemd is told to keep both off the internet (that one rule is not tested) |

A report that takes a second or more there is asked once: `UIDEF_WEB_KEEP=1` lets the page
keep the answer of a slow query while it runs, which is right only because nobody writes to
these tables. Answers from a practice copy are never kept. `x64base-warm` opens every screen once after a start or an update, one at a
time, so the first visitor does not wait either. In the minutes before it is done, the
screens' queries run one at a time, so a slow report waits its turn and still fits in the
5 seconds. What it found is in
`journalctl -u x64base-warm`.

One address can be a whole class or office. Sixty a minute is then shared.

## Set up

1. A computer with Ubuntu 24.04 that does nothing else and has 1 GB of memory. A name that
   points at it (an A record with its address), added first: Caddy needs it to get the
   certificate.
2. On Ubuntu 24.04 (WSL is fine), in the clone, make the bundle:

       cmake --build <build folder> --target x64base_sqld sqld_new_login dottalkpp house_app_check
       tools/sqld/public_page/bundle.sh <build folder> /tmp/page.tar.gz

   The build folder is configured with `-DDOTTALK_BUILD_UIDEF_WORKBENCH=ON
   -DDOTTALK_INDEX_MODE=LMDB`. `bundle.sh` makes each app's tables with the engine, from
   what git holds, so commit first. Node.js in it is the newest 22 from nodejs.org, and
   `THIRD_PARTY_LICENSES.txt` has the license of every outside program.

3. Copy it to the server, and there:

       tar xzf page.tar.gz
       cd x64base-public-page
       sudo ./setup.sh try.example.org example.org     # the second is the home page's

`setup.sh` makes a new list of members with one login that may only read. It never needs
Grimwood's list or tokens: don't copy them. It also turns the firewall on: only SSH, 80
and 443 stay open.

Then bring Ubuntu up to date, which `setup.sh` leaves to you because it needs a restart:

       sudo apt-get -y upgrade --with-new-pkgs && sudo reboot

`--with-new-pkgs` is for the kernel, which is held back without it. After that Ubuntu
installs its security updates by itself, but a new kernel still waits for a restart.

- **Update:** a new bundle and `setup.sh` again. The login stays; the last programs are kept
  in `/opt/x64base.old`. `Update-PublicPage.ps1` does it from the computer that holds the
  server's key: it copies the newest `x64base-public-page-*.tar.gz` in Downloads, runs
  `setup.sh`, then looks at the page and runs a query. With `-Check` it only looks.
- **What is online:** the branch `site/x64base.ai` on GitHub is at the commit of the bundle
  that runs. `Update-PublicPage.ps1` moves it when the page has passed, with the `gh` program,
  signed in; if that fails, the update is still good and it says why the branch stayed. Do not
  work on that branch: changes go to `development`.
- **Keep it on GitHub:** `Release-PublicPage.ps1 -Bundle <file>` says what a release of the
  bundle would hold, and with `-Draft` makes a draft that only the owner sees. He publishes
  it with the button there, or not. The nightly backup then keeps the file too. The commit
  must be in `development` first, so that everybody can read the source of the programs.
- **Stop it:** `sudo systemctl disable --now caddy x64base-page x64base-sqld`
- **Look:** `systemctl status x64base-sqld x64base-page`, `/var/log/x64base-sqld/sqld.log`.
  The log has a line for each query, without its text. Caddy keeps no access log, so
  visitors' addresses are not collected.

## Files

| File | What |
| --- | --- |
| `bundle.sh` | builds the page and packs everything into one file |
| `setup.sh` | sets up or updates the server |
| `Update-PublicPage.ps1` | the update, from Windows |
| `Release-PublicPage.ps1` | the bundle as a draft release on GitHub, from Windows |
| `shows.mjs` | a company's moving screens, for the bundle |
| `home.mjs`, `home/` | the home page, for the bundle |
| `Caddyfile.home` | the home page's name, added to the `Caddyfile` when there is one |
| `licenses.mjs` | the outside programs' licenses, for the bundle |
| `x64base-sqld.service`, `x64base-page.service` | the two programs as services, locked down |
| `x64base-warm.service`, `warm.mjs` | opens every screen once after a start |
| `sqld.json`, `Caddyfile`, `logrotate` | the settings of the SQL server, the HTTPS door and the log |

## Tested, and not

2026-12-28 PT, in a Linux cloud container with Ubuntu 24.04: the bundle, `setup.sh` twice
(new, then update), both services under a real systemd with all their restrictions, and
the page through Caddy with a certificate Caddy made for itself. A count, a refused
DELETE, a query past its memory and one past its time each gave the right answer, and the
next query worked. Neither service's user could change a table or read the other's files.

2026-12-29 PT, on the real server, from outside over HTTPS with its public certificate:
DELETE, UPDATE, INSERT, DROP and CREATE refused; table names with a path refused; a query
past its time stopped after 5 seconds and one past its memory at once, and the next one
worked; of 5 slow queries at once from one address 2 ran and 3 were told to wait; of 90
quick ones 64 ran before it said to slow down; a query without the page's own origin, or
from another site, refused; `/api/sql` not there. In one run of 80 queries 6 failed with no
answer or a 502, while Ubuntu's updates were restarting the services on the server; the 85
sent afterwards were all answered.

A visitor is counted by address. One whose provider changes the address from request to
request (a cloud service does) gets round the limits for one visitor, not the ones for
everybody.

2026-12-29 PT, a bundle with the themes, its programs started by hand in a cloud container:
each of Cascade's six live reports has the same rows as the same view in the SQLite
original. `Update-PublicPage.ps1` ran there against stand-ins for `ssh` and `scp` only.

With three databases, on Linux, 2026-12-29 PT: `setup.sh` with the bundle of one database,
then with the new one (stand-ins for apt, systemd and the firewall), kept the login; both
programs then ran as their own users from the installed folders, and each database answered.
Twelve too large queries at once, four on each database: 8 stopped by the memory limit, 4
told to try again, the longest 5 s; the server used 264 MB at the most, the page 89 MB, and
all three answered at once afterwards.

With pseudo-SAP as the fourth, the same day: each of its 85 screens and reports answered, the
slowest in 0.25 s. Sixteen too large queries at once: 8 stopped by the memory limit, 8 told
to try again, the longest 9 s, and the server used 336 MB at the most.

With the creamery and the boat company as the fifth and sixth, the same day: their 124
screens and reports answered, the slowest in 1.3 s. Twenty-four too large queries at once: 8
stopped by the memory limit, 16 told to try again, the longest 5 s; the server used 446 MB
at the most and the page 144 MB.

The real server is about three times slower than that container. Checked there the same
evening: "What we own and what we owe" took 3 seconds, and opened for three readers at once in
both companies it passed the 5 seconds and said that the database was not answering. Hence the
kept answers. With the SQL server slowed down to the same pace in the container, those eight
readers waited 5 seconds at most before the answers were kept, and 0.1 s after. The same check found
one list of the boat company over its memory and, in both companies, lists that did not
follow the row selected above them; both are fixed.

With the companies' screens, 2026-12-29 PT, from the bundle in a cloud container (stand-ins for
apt, systemd and the firewall, Caddy as its own user): both sets of screens opened in
Chromium and played their year with no error under the content rules of the `Caddyfile`, the
links between screens and database worked both ways, and an address that tried to leave
`/show/` got no file. The 153 other pages still opened. The numbers of orders, runs and people
on the screens were the ones the live databases gave. The boats are 1.4 MB to load, the
creamery 0.2 MB. The look `Update-PublicPage.ps1` takes at them has not run on Windows.

The step that moves the branch, 2026-12-31 PT, in a cloud container with PowerShell 7.4: made, moved
ahead, moved back, left alone when it was right, when it held a commit of its own, when the
commit was unknown and when `gh` was missing. GitHub answered the questions; the moves went to
a stand-in, so the first real update is the first real move.

Not tested: a flood of traffic, more than a few visitors at once. Nobody from outside has
tried to break in. On that server `apt-get update` and the firewall were typed by hand;
`setup.sh` has done both only since then.
