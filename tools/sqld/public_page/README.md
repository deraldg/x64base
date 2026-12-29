# A public SQL page on its own small server

Status: experimental, AIF-215 step 3, the safety part (owner's go 2026-12-28 PT). Nothing
is rented, bought or online. This folder is what would be put on a server.

    browser --HTTPS--> Caddy --> the page (gui/web) --> bindings/js --> x64base_sqld --> Cascade's tables
                       :443      127.0.0.1:3020                         127.0.0.1:8766

Only Caddy can be reached from outside. The data is Cascade's 330 made-up records.

## Try the public rules first, on Grimwood

    .\cascade_app.run.ps1 -AsPublic

It opens `http://127.0.0.1:3021/sql`, on this computer only, and can run beside `-Web`. It
uses Grimwood's own SQL server and logins, so the time and memory limits there are the
ones in Grimwood's `sqld.json`. Rebuild the SQL server first (`.\build.ps1`), or the
backstop of contract S, 9m is not in it.

## What a visitor can and can't do

| | |
| --- | --- |
| Read Cascade's tables | yes, 200 or 1,000 rows at a time |
| Change anything | no: the connection, the login and the tables' files are all read-only |
| Reach another file | no: a table is a name in one folder, and no function here opens a file |
| Run a long query | it is stopped after 5 seconds, or ended with its connection after 8 |
| Use much memory | 128 MB for a query |
| Run many | 2 at once and 60 a minute for one address; 8 at once for everybody, 3 of them running |
| Send much | 4,000 bytes for a query; 600 requests a minute |
| Get in anywhere else | each program has a user of its own, and systemd is told to keep both off the internet (that one rule is not tested) |

One address can be a whole class or office. Sixty a minute is then shared.

## Set up

1. A computer with Ubuntu 24.04 that does nothing else, 1 GB of memory, ports 22, 80 and
   443 open and no others. A name that points at it.
2. On Ubuntu 24.04 (WSL is fine), in the clone, make the bundle:

       cmake --build <build folder> --target x64base_sqld sqld_new_login
       tools/sqld/public_page/bundle.sh <build folder> /tmp/page.tar.gz

3. Copy it to the server, and there:

       tar xzf page.tar.gz
       cd x64base-public-page
       sudo ./setup.sh try.example.org

`setup.sh` makes a new list of members with one login that may only read. It never needs
Grimwood's list or tokens: don't copy them.

- **Update:** a new bundle and `setup.sh` again. The login stays; the last programs are kept
  in `/opt/x64base.old`.
- **Stop it:** `sudo systemctl disable --now caddy x64base-page x64base-sqld`
- **Look:** `systemctl status x64base-sqld x64base-page`, `/var/log/x64base-sqld/sqld.log`.
  The log has a line for each query, without its text. Caddy keeps no access log, so
  visitors' addresses are not collected.

## Files

| File | What |
| --- | --- |
| `bundle.sh` | builds the page and packs everything into one file |
| `setup.sh` | sets up or updates the server |
| `x64base-sqld.service`, `x64base-page.service` | the two programs as services, locked down |
| `sqld.json`, `Caddyfile`, `logrotate` | the settings of the SQL server, the HTTPS door and the log |

## Tested, and not

2026-12-28 PT, in a Linux cloud container with Ubuntu 24.04: the bundle, `setup.sh` twice
(new, then update), both services under a real systemd with all their restrictions, and
the page through Caddy with a certificate Caddy made for itself. A count, a refused
DELETE, a query past its memory and one past its time each gave the right answer, and the
next query worked. Neither service's user could change a table or read the other's files.

Not tested: a real server, a public certificate, a flood of traffic, more than a few
visitors at once. Nobody from outside has tried to break in. The owner decides whether,
where and when it goes online.
