# DotTalk++ on a Mac -- quickstart

Status: review-needed. First built 2026-12-28 PT, on GitHub's Mac runner. Nobody
has run it on a Mac on a desk yet; see "What has been verified" below.

## What this is

A native build with Apple's own compiler: the `dottalkpp` shell and the SQL
server `x64base_sqld`, with LMDB indexes. No Turbo Vision screens, no Workbench
and no Python module.

## Build it

Once, in Terminal (the first line installs Apple's compiler, the third needs
Homebrew, https://brew.sh):

    xcode-select --install
    git clone https://github.com/microsoft/vcpkg ~/vcpkg && ~/vcpkg/bootstrap-vcpkg.sh -disableMetrics
    brew install cmake ninja autoconf autoconf-archive automake libtool pkgconf
    git clone -b development https://github.com/deraldg/x64base ~/x64base

Then:

    cd ~/x64base
    export VCPKG_INSTALLATION_ROOT=~/vcpkg
    cmake --preset macos-core
    cmake --build --preset macos-core --target dottalkpp
    ./datarun.sh

`datarun.sh` copies the build into `dottalkpp/bin` and runs it over
`dottalkpp/data`. Leave the `dottalkpp` program where that script puts it: on
its own it does not find its `.ini` files. If your shell says permission denied,
use `bash ./datarun.sh`.

The preset needs vcpkg because Homebrew's LMDB is a later one than the 0.9.33
this tree is pinned to. If the LMDB download from openldap.org fails, the
workflow below shows the GitHub copy it uses instead.

## The SQL server

    cmake --build --preset macos-core --target x64base_sqld

`member_limits` works, including `memory_mb`. macOS does not hold a process to a
data limit, so the server counts what the program itself allocates; memory that
LMDB maps is not counted (contract `X64BASE_SQLD_SERVER_V1.md`, 9l).

## What has been verified

On GitHub's runner (macOS 26.7.3, Apple silicon, Apple clang 21), 2026-12-29,
run 52469967500: the whole tree builds, and 92 of 92 tests pass. Among them are
the SQL server's own test (`sqld_smoke`, memory limit included) and the two
narrated demos, replayed line for line against the Windows transcript.
`datarun.sh` built the Cascade sample's indexes there with the bash 3.2 that
comes with macOS.

Not run: a Mac outside GitHub, an Intel Mac, the ODBC driver, the BBS daemon as a
service, the web page on top of the SQL server, and signing or packaging a
download for other people's Macs.

## What the first Mac build found

- One file did not compile: a file time counts in 128 bits there.
- **A long computer name lost a group's commit decision.** Saving to several
  tables at once writes one decision row, keyed by a name that begins with the
  computer's name. With a name of about 40 letters (30 in the SQL server) the end of the key
  was cut off, so after a crash a finished save would have been thrown away. It
  was wrong on Linux too; Windows names are too short to reach it. Fixed for all.
- **A closed table still counted as open.** The Mac's C++ library turns an empty
  file name into the current folder, so `WORKSPACE CLOSE` found tables that were
  already closed. Only a Mac did this.
- A folder standing where a lock file belongs was reported as "someone else has
  it" instead of as a disk error.

The job that repeats all this is `.github/workflows/build-macos.yml`.
