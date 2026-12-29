# x64base on IBM mainframes -- measurement, design and scoping V1

Status: **design and scoping only, review-needed. No code changed.**
Rulings: **M-a, M-a2 (platinum) and M-b DECIDED 2026-12-09**; M-c, M-e and
M-f settled by M-a2; M-d and M-g to M-l **open, for the owner**, section 11.
Owner: `member.derald`. Author: `member.ai.claude.cowork` (Claude, project
thread "Scope x64base on IBM mainframes"). Date: 2026-12-09.
Baseline: `development` at `09adad973`.
Lane: **AIF-186**, claim `coordination/aif/AIF-186.claim`
(run `claude-mainframe-20261209`). Project: `project.x64base.mainframe` in
`labtalk/registries/projects.yaml`, an upper-level lane at the level of the
ODBC project (AIF-177) and the WAL snapshot lane.

Evidence tiers, per the Tier 1 seed: `source-evidenced` (read in source, cited
`file:line`), `measured` (a command was run and its output is quoted), and
`planned` (this design). Nothing here is `runtime-proven` on big-endian
hardware: nothing has been built for s390x yet.

Background work, no deadline (owner on final exams, coordinator note
2026-12-09). **Engine-core changes need a scope check with the owner before
any code** (section 11, ruling M-a).

---

## 0. What this document is, and is not

The owner asked (2026-12-09) whether x64base could run on a mainframe, and
wants a full, top-level lane for it. Two targets, in order:

1. **Linux on IBM Z** (`s390x`): an ordinary 64-bit Linux, glibc, GCC/Clang,
   POSIX files, ASCII/UTF-8 text. The one material difference from WSL is that
   **s390x is big-endian**, and `char` is unsigned by default.
2. **Native z/OS** (later phase): EBCDIC by default, z/OS UNIX System Services
   (USS) for POSIX, datasets, IBM Open XL C/C++. A different port, scoped
   separately (section 9).

This document measures what stands between the tree and target 1, designs the
fix, proposes a test path that needs no mainframe and no money, proposes the
build-matrix rows, and stages the work. It does **not** change code, the
build, CI or the SYSBUILD registries.

---

## 1. The one-paragraph answer

**Yes, Linux on IBM Z is reachable, and most of the work is a byte-order
discipline the tree half-adopted already.** The Linux build is green in CI
today. The obstacle is that roughly sixty places read or write on-disk
integers by copying a host-order struct or scalar straight to or from the
file. On x86 and ARM that happens to produce little-endian files; on s390x it
would produce big-endian files that no other x64base, VFP or dBASE can read,
and it would misread every existing table. The fix is the gold-standard one:
**every file format is little-endian on disk, defined once, and converted at
the format boundary by explicit codecs**, so a table is byte-identical on every
platform. Several subsystems (field codecs, INX, native CDX writes, the VFP
FPT reader, PACK/TURBOPACK) already do exactly this, so the pattern is house
style, not an import.

---

## 2. Measurement: byte order

### 2.1 Method

A read-only scan (`measured`, 2026-12-09, Windows host, Python 3.12) over the
1,136 tracked C/C++ files under `src`, `include`, `bindings` and `tools`,
excluding `src/tests`, `src/AIPortal` session archives and third-party code.
Patterns, each confirmed by reading the hits:

| Pattern | Meaning | Hits |
| --- | --- | --- |
| `.read/.write(reinterpret_cast<char*>(&x), sizeof x)` | whole object, host order | 56 (4 of them 1-byte, safe) |
| `read_exact/write_exact(io, &struct, sizeof)` (CNX helper) | whole object, host order | 4 (`src/cnx/cnx_file.cpp:83,92,139,222`) |
| `memcpy(&scalar, bytes, n)` / `memcpy(bytes, &scalar, n)` | scalar, host order | 17 (3 are float bit-casts, safe) |
| `#pragma pack(push, 1)` | on-disk struct layout | 17 |
| explicit LE helpers (`le16`, `read_u32_le`, shift assembly) | the good pattern | 29 calls + 90 shift-assembly lines |
| explicit BE helper (`be32`) | VFP FPT header, correct | 3 |
| `std::endian`, `<bit>` | compile-time byte-order test | **0** |

The scanner is kept in the thread's scratch, not the tree; phase M1 turns it
into a gate (section 7, ruling M-e).

### 2.2 Per format

| Format / subsystem | On disk | Today | Hazard on s390x | Where |
| --- | --- | --- | --- | --- |
| **DBF header** (dBASE/VFP, 32 bytes) | LE | packed struct `VfpHeader` read whole | **every table misread** (record count, header and record length) | `include/xbase_vfp.hpp:92,227,237`; writes `src/xbase/dbf_create.cpp:209,402,573` |
| **DBF field descriptors** | LE | packed `VfpField` read whole | field offsets/lengths wrong | `include/xbase_vfp.hpp:142,282,313`; `dbf_create.cpp:442,638` |
| **Record count update** | LE | raw write of `num_of_recs` and `rc64` | count written BE | `src/xbase/dbf_file.cpp:499,514`; `src/cli/cmd_pack.cpp:212`; `src/cli/cmd_zap.cpp:161` |
| **x64 header extension, meta locator, field meta** | LE | packed structs, raw read and `memcpy` | x64 tables unreadable | `include/xbase_64.hpp:95-174,484,513,567,573,686,703,713`; `src/xbase/x64_field_meta.cpp:93,140,188,215,229`; `dbf_create.cpp:605` |
| **x64 memo slot M(8)** (DTX object id) | LE u64 | `read_u64_le`/`write_u64_le` **implemented as `memcpy`** | object ids BE; the name says LE and is wrong on BE | `src/xbase/record_view.cpp:42-52`; `src/cli/record_view.cpp:66,72`; `src/cli/cmd_pack.cpp:230-240` |
| **Field values I, B, Y, T** | LE | explicit LE codec | **none** | `src/xbase/field_codec.cpp:69,237,282,304,321` |
| **Field N, F, C, D, L** | ASCII text | text | none for byte order (charset: section 3) | `field_codec.cpp` |
| **DTX memo store** (x64 memo) | LE (intended) | packed `DtxHeader`, `DtxObjectHeader` read whole | memo store unreadable | `include/memo/dtx_format.hpp:74,107`; `src/memo/memostore.cpp:691,717,732,754,821,881,988,1000` |
| **memo64 structs** | LE (intended) | packed structs | same | `include/memo/memo64.hpp:60,73` |
| **VFP FPT memo** | BE header, LE block numbers | explicit `be32` | **none** | `src/xbase/fpt_reader.cpp:19,101`; `include/xbase/fpt_reader.hpp:16-22` |
| **dBASE DBT memo pointer** | LE / ASCII | `pack_memo_ptr_le32` | none (explicit) | `include/cli/field_codecs.hpp:131` |
| **CDX (house container)** | LE (intended) | packed header, bind, tag dir read whole | indexes unreadable | `src/cdx/cdx_file.cpp:112,116,143,170,187,196,252,273` |
| **CDX native (VFP)** | VFP layout | explicit byte pushes on write | none seen on write; **read path to confirm in M1** | `src/xindex/cdx_native_backend.cpp:35-43` |
| **CNX** | LE (intended) | `CNXHeader`, `TagDirEntry` via `read_exact(&hdr)` | indexes unreadable | `src/cnx/cnx_file.cpp:54-63,83,92,139,222`; `include/cnx/cnx.hpp:28,43` |
| **INX** | LE | explicit `read_u16_le`/`read_u32_le` | **none** | `src/cli/inx_meta.cpp:27-43`; `src/xindex/inx_payload.cpp:25-38` |
| **Local index stub / bptree** | host | templated raw `write(&v, sizeof T)` | files not portable | `src/xindex/local_index_stub.cpp:31,37,199-239`; `src/xindex/bptree_backend.cpp:69,74` |
| **LMDB key bytes** (KEY_FORMAT=2) | text-built, byte-ordered | built from decimal text | **none for byte order**; ASCII-dependent (section 3) | `include/xindex/lmdb_key.hpp:28-47` |
| **LMDB value (recno)** | "uint64 LE" per comment | `memcpy` host order | recnos BE; comment wrong on BE | `src/xindex/lmdb_backend.cpp:31-44` |
| **LMDB `data.mdb` itself** | host order, by LMDB's design | LMDB library | **not portable across byte order or word size** (an LMDB property); a container copied from Windows will not open | n/a |
| **WAL** (`.dbf.tbj`, TBJ1-3) | text, field bytes as hex | `wal_append_hex` / `wal_hex_decode` | **none**: the log is text and carries field bytes, which are already LE | `src/cli/table_state.cpp:59-68`, `:812` |
| **BBS store** | DBF/x64 tables | no binary I/O of its own (0 scan hits under `src/bbs`) | inherits DBF/x64 fixes | -- |
| **Help/metadata DBF writers** | LE | packed struct writes | help DBFs wrong | `src/cli/cmdhelp.cpp:378,539,540,657,665`; `src/help/helpdata_export_dbf.cpp:34,342,344`; `src/cli/command_helpchk.cpp:160`; `src/cli/cmd_sort.cpp:545` |
| **ODBC driver** | API, in memory | Windows-only CMake (refuses non-Windows) | not a byte-order issue; a platform one (section 5) | `bindings/odbc/CMakeLists.txt` |

**M1 progress (branches landed on development, Windows/MSVC measured).**

| Branch | Formats | Spec | Commit |
| --- | --- | --- | --- |
| `endian/dbf-header` | DBF base header, field descriptors (all flavors) | `dbf_header.json` | 257556e00 |
| `endian/lmdb-keys` | LMDB record-number suffix (big-endian, KEY_FORMAT 3), LMDB_HOST | `lmdb_key.hpp` | 4d982f336, 7b0817911 |
| `endian/x64-header` | x64 64-byte extension, metadata header, field entries, locator; record count and table-flag patches in place | `x64_header.json` | 935e8e9ee |
| `endian/x64-memo` | x64 memo slot M(8) (record views, PACK); DTX file header and object header | `dtx.json` | 0acb707ca |
| `endian/cdx-house` | house CDX container: file header, table bind, tag directory (RUN8 blocks were already explicit LE) | `cdx.json` | PR 95 |
| `endian/cnx-house` | house CNX container: file header, tag directory; alignment hole now written as zero (was stack residue) | `cnx.json` | PR 106 |
| `endian/dbt-seed` | dBASE DBT seed: next-free-block number (the help DBF writers were already moved onto the codec by `endian/dbf-header`) | none (one u32) | PR 124 |
| `endian/local-index` | local index stub, SCX and SIX: file header (with fingerprint), tag descriptor, entry key length and recno. Measured: an SCX written by the s390x build under qemu is byte-identical to the Windows one | `local_index.json` | PR 127 |
| `endian/bptree-xidx` | XIDX save file of the map-backed B+tree backend: count, key length, recno (no caller constructs this backend today) | none (u32 only) | PR 128 |

`include/memo/memo64.hpp` declares memo structs that nothing in the tree
includes; it is dead and was left alone.

Nothing left from the table above: every writer it lists now goes through an explicit
little-endian codec. The help/metadata DBF writers were moved onto it by `endian/dbf-header`.

**Count, rounded.** About **60 call sites in about 20 files** need a codec,
behind **17 packed structs**. Concentrated, not scattered: `include/xbase_vfp.hpp`,
`include/xbase_64.hpp`, `src/xbase/`, `src/memo/memostore.cpp`, `src/cdx/`,
`src/cnx/`, `src/xindex/`, and four DBF writers in `src/cli`/`src/help`.

### 2.3 A trap worth naming

Six helpers are **named `_le` but implemented as `memcpy`**, which is host
order: `read_u64_le`/`write_u64_le` in `src/xbase/record_view.cpp:42-52`,
`src/cli/record_view.cpp:66,72` and `src/cli/cmd_pack.cpp:230-240`, and
`LmdbBackend::pack_recno` whose comment says "store as uint64 LE"
(`src/xindex/lmdb_backend.cpp:31-44`). They are correct on every machine the
tree has ever run on and wrong on s390x. **A name is not a measurement**: a
reviewer grepping for unconverted I/O would pass them. M1 replaces their bodies
with the shared codec rather than adding a parallel helper.

### 2.4 What is already right

The tree's own precedent for the fix: `src/xbase/field_codec.cpp:69`
("explicit little-endian byte assembly (host-endian independent)"),
`src/cli/inx_meta.cpp:27` ("portable, independent of host endianness"),
`src/xbase/fpt_reader.cpp:19` (`be32` for VFP's big-endian FPT header),
`src/cli/cmd_turbo_pack.cpp:96-104` and `src/cli/cmd_pack.cpp:215-220`. What
is missing is **one** shared header so that a dozen local `le16`s become one.

---

### 2.5 LMDB indexing audit (2026-12-09, owner question) and KEY_FORMAT 3

Asked by the owner after hitting byte order in LMDB before. Measured on
Windows x86-64, Release.

- **Key text (KEY_FORMAT 2):** built from decimal text, fixed width; the same
  bytes and the same order on every CPU. Safe.
- **LMDB integer modes:** no `MDB_INTEGERKEY`, `MDB_INTEGERDUP` or custom
  comparator anywhere; LMDB compares raw bytes only. Safe.
- **Record number suffix and value:** explicit little-endian in all three
  builders (portable bytes) -- but LMDB compares left to right, so equal keys
  ordered by the record number's LOW byte. Measured: 300 rows keyed "B" plus one
  keyed "A" walked 301, 256, 1, 257, 2 and ended on 255. **A live x86 bug, not a
  portability bug.** Fixed: big-endian (`lmdbkey::encode_recno`), `KEY_FORMAT=3`,
  older containers refused until BUILDLMDB (owner "yes", 2026-12-09).
- **`LmdbBackend`** (SET LMDB order type, smoke test only) memcpy'd a host
  uint64: host order. Fixed to the same codec.
- **`data.mdb` itself** is in the builder's byte order and word size (LMDB's
  own page format). Now stamped `LMDB_HOST` in the sidecar; a different stamp is
  refused by name with "run BUILDLMDB to rebuild it here", and an LMDB open
  failure says the same (ruling M-d: platform-local, rebuild, never convert).
- **Older binaries** accept any `KEY_FORMAT >= 2` and would decode the new
  record numbers wrongly with no error, so a format-3 sidecar always carries
  `NEEDS_REBUILD=1`, the one refusal they honour; from format 3 the real WM-14
  mark is `REBUILD_REQUIRED`. Measured: the pre-change build refuses a format-3
  index.

Upgrade: `BUILDLMDB YES` once per LMDB-indexed table, per machine, in the new
binary (ODBC release notes, Unreleased).

**Grimwood sweep, 2026-12-09** (owner "go"; scripts `.tmp/aif186/lmdb_kf3_*`):
147 containers in `dottalkpp/data` rebuilt in place with SETPATH INDEXES/LMDB
pointed at each container's own folders (BUILDLMDB with no order attached
targets `INDEXES\<stem>.cdx`, so a subfolder container is only reached that
way). 142 stamped first pass, pinocchio STUDENTS after MAPSIZE 1024M. Found:
a container with a tag BUILDLMDB cannot fill -- a tag naming no field (SYSCMD
HELP, HELP_ARTIFACT_LOCALE ARTIFACT_LOCAL_ID/LOCAL_ID) or a key over LMDB's
limit (sandbox X64SAMPLE PAD2) -- was never stamped, so it stayed refused and
the refusal's own advice could not clear it. Fixed (`endian/lmdb-unbuildable-tags`):
such a tag is named, its LMDB data is removed (so nothing in an older format
survives the stamp), the container is stamped, and SET ORDER to that tag
refuses. Test arm E. Curated 39/39 and ODBC regression PASS on both flavors
after the sweep.

**Public installs and the staging drive.** Indexes are never shipped; a fresh
install builds them with `start.ps1 -FirstRun` (`BUILDLMDB CLEAN YES`), so it
works out of the box. An upgraded install's old envs are refused with "run
BUILDLMDB" (arm C); `RELEASE_NOTES.md` says to re-run `-FirstRun`. The staging
drive `C:\x64base` holds 12 local MCC envs under `dottalkpp/data/LMDB/X64`:
after a staging update, rebuild them with the new exe from
`C:\x64base\dottalkpp\data`: `..\bin\dottalkpp.exe --script scripts\mcc\mcc_build_x64_lmdb.dts`
(or `start.ps1 -FirstRun` from a release package).

## 3. Character sets and code pages

**Linux on IBM Z: no charset work.** Linux on s390x is ASCII/UTF-8 like any
other Linux. Measured posture of the tree:

- DBF code page byte: new tables stamp `CP_WINDOWS_ANSI`
  (`src/xbase/dbf_create.cpp:570`); the byte is read and kept
  (`include/foxpro_header.hpp:72-84`).
- No transcoding library: zero `iconv` uses. Memo text decode handles language
  driver `0x03` (cp1252) only and refuses others by name
  (`src/xbase/fpt_reader.cpp:149-159`). AIF-180 owns broader code-page work.
- The LMDB numeric key is built from ASCII digit and sign bytes
  (`include/xindex/lmdb_key.hpp:28-47`); fine on Linux on Z.

**`char` signedness is the real Linux-on-Z text hazard.** `char` is signed on
x86 and unsigned on s390x (and on ARM and PowerPC). The tree already casts to
`unsigned char` at 936 call sites, which is the safe habit; code that relies on
`char` being negative for bytes >= 0x80 would change behavior silently. Cheap
proxy, no mainframe needed: build once on x86 with GCC `-funsigned-char` and
run the suite (ruling M-f).

**z/OS: charset is the main event** and belongs to phase Z (section 9): EBCDIC
by default, ASCII-mode compilation available in IBM Open XL C/C++, file tagging
(`chtag`) and auto-conversion in USS. The LMDB numeric key, every literal
character comparison (30 `'A' - x` style arithmetic sites measured), and DBF
text fields (which must stay ASCII/ANSI on disk to stay interchangeable) are
all in scope there, not here.

---

## 4. Linux build state

`measured` 2026-12-09:

- **CI is green on Linux.** `.github/workflows/ci.yml` runs `ubuntu-core`
  (GCC, `core-vcpkg` preset: index NONE, LEAN, PROD) on every push to main;
  the last run, `47689110058` on 2026-12-06, succeeded.
- **Nothing Linux is released.** Release `v1.3.0-beta` ships
  `x64base-v1.3.0-beta-windows-x64.zip` only; the ODBC releases are Windows
  only. `release.yml` has no Linux job.
- **Locally**, WSL Ubuntu 24.04.4 on Grimwood, GCC 13.3.0, CMake 3.28.3;
  `wsl-lean` (LMDB, DEVELOPMENT) is built by `dual_build_check` as the owner's
  last gate (`docs/maintenance/X64BASE_BUILD_MATRIX_V1.md` section 4).
- **Dependencies** (`vcpkg.json`): libsodium, lmdb, nlohmann-json, sqlite3;
  optional tvision, wxwidgets, pybind11. All four core libraries are packaged
  for s390x in Ubuntu's archive, which is the planned route for s390x (vcpkg
  s390x support is unverified; ruling M-g).
- `CMAKE_CXX_STANDARD 20` (`CMakeLists.txt:45`), so `std::endian` (C++20,
  `<bit>`) is available; `std::byteswap` is C++23 and is not needed.

So Linux on Z is a **new architecture for an existing, green platform**, not a
new platform.

---

## 5. What is out of the first target

- **ODBC driver**: Windows-only by its own CMake. A Linux driver means
  unixODBC (or iODBC, whose `SQLWCHAR` width differs) and is its own phase
  (M6), behind its own ruling (M-j). The engine port does not wait for it.
- **GUI/TUI** (wx, tvision): not in a mainframe's use case; build-only at most.
- **pydottalk**: follows the engine; no separate work predicted.
- **The LMDB container files**: not portable by LMDB's design. The answer is
  rebuild on target (`BUILDLMDB`), which the tree already treats as derived
  (`.cdx` LMDB files are untracked and rebuilt by seeds). Ruling M-d.

---

## 6. Design (planned)

**One rule: every on-disk integer is little-endian, and the conversion happens
at the format boundary, nowhere else.** Industry precedent: SQLite (fixed
big-endian on disk, explicit `get4byte`/`put4byte`), LMDB's opposite choice
(host order, documented non-portable), and the dBASE/VFP formats themselves
(LE, defined by the format). We already promise VFP and dBASE interchange, so
the byte order is not ours to pick: it is LE.

1. **One header, `include/xbase/byte_order.hpp`**: `load_le16/32/64`,
   `store_le16/32/64`, `load_be32` (for FPT), built from `std::endian` with a
   byte-assembly fallback that compilers reduce to a single load on LE hosts.
   No runtime cost on x86, measured in M1 by the existing benchmarks.
2. **Packed structs stay as in-memory types but stop being I/O.** Each gets a
   `decode(const uint8_t*)` / `encode(uint8_t*)` pair beside it, reading a
   fixed-size byte buffer. `static_assert(sizeof(T) == N)` stays as the layout
   check. Raw `read(&struct, sizeof)` is removed from format code.
3. **Lying helpers** (section 2.3) get the shared codec in their bodies; their
   names become true.
4. **A gate** forbids new raw whole-object I/O and scalar `memcpy` to or from
   a byte buffer in the format directories, with an allow-list for bit-casts
   and 1-byte reads (ruling M-e). Same pattern as the contract-drift gates.
5. **Golden bytes.** Format fixtures written on x86 today become the contract:
   a CTest writes each format and compares to checked-in bytes, and reads
   checked-in bytes back. This runs on x86 **now** and on s390x later, and is
   what makes "byte-identical on every platform" a test rather than a claim.
6. **LMDB containers stamp the byte order** in the `.meta` sidecar beside
   `KEY_FORMAT` (`include/cdx/cdx_meta.hpp:40`), and `openCdx` refuses a
   foreign one with "rebuild with BUILDLMDB" instead of failing inside LMDB.

Nothing in 1-6 changes a file byte on x86. That is the acceptance test for M1.

---

## 7. Testing without hardware (free, open-source tools only)

**Grimwood today** (`measured` 2026-12-09): WSL Ubuntu 24.04.4 is installed.
**No QEMU with an s390x or PowerPC target is installed**: the only QEMU found
on any drive is `qemu-0.8.2-windows` (2006, `qemu-system-x86_64.exe` only) under
the owner's OneDrive Emulation folder, and WSL has no `qemu-*` binaries or
s390x binfmt handler. Ubuntu's archive offers both pieces:
`qemu-user-static` 8.2.2 and `g++-s390x-linux-gnu` 13.2.0 (`apt-cache policy`,
not installed). Installing them is the owner's call (ruling M-h).

Rungs, in the order the owner ruled (2026-12-09: "use qemu first"):

| Rung | Tool (all free) | What it proves | Speed |
| --- | --- | --- | --- |
| R0 | x86 golden-bytes CTest + `-funsigned-char` build | the codecs and the char habit, before any emulator | native |
| R1 | WSL: `g++-s390x-linux-gnu` cross build + `qemu-user-static` (binfmt) runs `ctest` | the engine on a big-endian CPU, every test | ~5-20x slower than native, predicted |
| R2 | WSL: s390x Ubuntu chroot (`debootstrap --arch s390x`) under qemu-user | native-in-emulation build with s390x apt deps (lmdb, sodium, sqlite) | slow build, full fidelity of userland |
| R3 | `qemu-system-s390x` full VM, Ubuntu Server s390x | kernel, file locking (`xbase::locks` `.lock` sidecars), mmap for LMDB, two processes (CLI + `dottalk_bbsd`) | slowest |
| R4 | **IBM LinuxONE Community Cloud** VM (free; IBM describes 120-day access for open-source development) | real IBM Z hardware, real timings | native |
| R5 (optional, later) | Derald's PowerPC Macs, Linux ppc/ppc64 | real big-endian metal | owner: dead CMOS batteries likely, not started in years |

R1 to R3 cover the engine completely for byte order; R4 is confirmation on
the real thing and the only rung that gives performance numbers. AmigaOS 4
under QEMU PPC is a curiosity, not part of this lane (coordinator note
2026-12-09).

Caveat on R4: the terms come from IBM pages dated 2023-2025 (one source says
60 days renewable); verify at sign-up. IBM also offers permanent VMs for open-
source projects by request form, and since May 2025 hosted GitHub Actions
runners for IBM Z for open-source projects (via a GitHub App). Both are
outward-facing steps and the owner's call (ruling M-i).

---

### 7.1 R1 measured: the first big-endian run (2026-12-12, Grimwood WSL)

Ubuntu 24.04.4 under WSL, `g++-s390x-linux-gnu` 13.3.0, `qemu-user-static`
8.2.2 (ruling M-h, installed by the owner the same evening). Source:
development `e54670c75` (DBF header, LMDB keys, x64 header, x64 memo and CDX
codecs landed) plus the CNX branch (PR 106) and this branch.

Recipe (the `s390x-cross` preset carries the same settings):

    cd /mnt/d/code/ccode            # or a Linux-side clone; see "worktrees" below
    export VCPKG_ROOT=$HOME/vcpkg
    cmake --preset s390x-cross -DVCPKG_MANIFEST_INSTALL=ON   # first time: builds 4 deps for s390x
    cmake --build build-s390x -j 20
    ctest --preset s390x-cross -j 8 --timeout 900

| Measured | Result |
| --- | --- |
| Dependencies (libsodium, lmdb, nlohmann-json, sqlite3) for s390x via vcpkg | built, about 5 minutes |
| `dottalkpp` | `ELF 64-bit MSB pie executable, IBM S/390` |
| ctest (`-LE demo`, LMDB/DEVELOPMENT) | 55 of 60 pass. 4 `package_manifest_*` fail on an environment trap (below); 1 real: `dottalkpp_lock_protocol_test` |
| Golden bytes, tables and indexes | PASS: every file the s390x build writes is byte-identical to the x86 fixtures (DBF, x64, DTX, FPT, CDX, CNX, INX, `.meta`) |
| `dottalkpp_lmdb_key_format_test` | PASS (KEY_FORMAT 3 on big-endian) |
| x64 NULL format test | first run FAILED one arm: the TEST's own tamper helper wrote host order. Fixed (`xbase::le`); PASS |

Findings, each with what it is and is not:

1. **Lock protocol fails under qemu-user, reproducibly.** The atomic
   table-lock race has one child return nothing, and the log shows `LOCK:
   reclaimed an empty lock file left by an interrupted run` within a run of
   under 5 seconds, although `empty_lock_is_abandoned` needs a 10-second-old
   empty file (`src/xbase/xbase_locks.cpp`). So the lock file's age reads
   wrong here: either qemu-user 8.2's file times or a real s390x clock
   difference. R1 cannot tell which. **Owed: R3** (full `qemu-system-s390x` VM),
   which is the rung the plan already gave to locking.
2. **The NONE index mode does not link, on any platform.** SQLSEL calls
   `xindex::manager_if_attached` / `IndexManager` outside the
   `DOTTALK_HAS_XINDEX` guards, and `execute_join` assigns a `const bool
   index_candidate` (GCC refuses; MSVC builds with LMDB so never sees the
   guarded branch). Not an s390x defect; reported to the SQLSEL lane. The
   preset uses LMDB/DEVELOPMENT meanwhile.
3. **Environment traps, not defects.** (a) A test that runs the s390x exe
   itself, not through ctest's emulator, needs `QEMU_LD_PREFIX=/usr/s390x-linux-gnu`
   (the test preset sets it); without it 11 tests failed in 0.06 s. (b) A git
   worktree made on Windows has a `.git` file holding `D:/...`, which WSL git
   cannot follow, so `package_manifest_*` (they call `git ls-files`) fail from
   such a worktree. A clone, or a worktree made from WSL, does not have this.

### 7.2 R3 measured: a full s390x VM (2026-12-13, Grimwood WSL)

`qemu-system-s390x` 8.2.2 (TCG), machine `s390-ccw-virtio`, 4 vCPUs, 4 GB,
Ubuntu 24.04 server cloud image for s390x (SHA256 checked), user-mode network
with SSH forwarded on 127.0.0.1:2222 only. The VM lives in WSL at
`~/x64b-s390x/vm` (`start_vm.sh`; first-boot settings are served from a
directory through QEMU's vvfat driver, so no `cloud-image-utils` and no sudo).
Inside it: Ubuntu's own GCC 13.3, cmake 3.28, ninja; development `c3041b5`
cloned from GitHub; the four dependencies copied in from the R1 vcpkg tree
(pass `-D_VCPKG_INSTALLED_DIR=` and `-DVCPKG_TARGET_TRIPLET=` so their config
files resolve).

| Measured | Result |
| --- | --- |
| Native s390x build, `-j 4` | PASS, 3 h 2 min wall under full emulation |
| ctest `-LE demo` | 61 of 62 pass, `package_manifest_*` included (a real clone) |
| `dottalkpp_lock_protocol_test` | FAILED, the same way as under qemu-user (R1 finding 1) |

**R1 finding 1 settled: a test-harness race, not the engine and not s390x.**
The test's `write_text` created each gate or result file empty and filled it
in afterwards, and the parent polls those files by EXISTENCE, so it could read
a race child's result as ''. Emulation slowed the child enough to hit it every
run. The `reclaimed an empty lock file` line was expected all along: the test
ages an empty lock on purpose (the OI-084 case). Fixed by publishing through a
temp file and a rename; R3 VM 3/3 PASS, Windows MSVC 5/5 PASS.

## 8. Build-matrix entries (proposed SYSBUILDMX rows)

Following `docs/maintenance/X64BASE_BUILD_MATRIX_V1.md` (tiers P1-P4) and the
registries `SYSBUILDMX`/`SYSBUILDOPT` seeded from
`dottalkpp/data/scripts/metadata/*_IMPORT_v1.csv`. **Not added to the CSV
yet**: rows go in when M2 makes one real (ruling M-k), because a `proposed`
row nobody builds is the rot finding 10 of that document warns about.

Update 2026-12-28 PT: M2 built `s390x-cross` (section 7.1), so the
`LOCAL_WSL_S390X_QEMU` row is now in the CSV with the preset's real settings
(LMDB / DEVELOPMENT, state `unrun`: built by hand, no runner). The two CI rows
below are still not added.

| MX_ID | OS | COMPILER | ARCH | PRESET | INDEX_MODE / PRODUCT | TIER | RUNS_ON | STATE |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| LOCAL_WSL_S390X_QEMU | Linux | GCC 13 cross (`s390x-linux-gnu`) | s390x | `s390x-cross` (new) | NONE / LEAN, then LMDB / DEVELOPMENT | local | Grimwood WSL + qemu-user | proposed |
| CI_LINUX_S390X_QEMU | Linux | GCC cross | s390x | `s390x-cross` | NONE / LEAN | P2 nightly | GitHub `ubuntu-latest` + qemu-user (free) | proposed |
| CI_LINUX_S390X_NATIVE | Linux | GCC | s390x | `core-vcpkg` or `s390x-native` | LMDB / DEVELOPMENT | P4 weekly | IBM hosted runner or LinuxONE VM | proposed, gated on M-i |

One `SYSBUILDOPT` row: the toolchain file `cmake/toolchains/s390x-linux-gnu.cmake`
(new, planned), kind `toolchain`.

---

## 9. Phased plan

| Phase | Content | Touches engine core? | Gate to close |
| --- | --- | --- | --- |
| **M0** | This scoping doc, AIF-186, projects.yaml row | no | owner reads, rules M-a..M-l |
| **M1** | `byte_order.hpp`; codecs for the ~60 sites; lying helpers fixed; raw-I/O gate; golden-bytes CTest | **yes: approved by M-a (2026-12-09), plan in section 11.1** | x86 suite green, golden bytes unchanged, gate green; no file byte changes on x86 |
| **M2** | `s390x-cross` preset + toolchain file; R1 on Grimwood; `-funsigned-char` x86 run | build only | `ctest` green under qemu-user, NONE/LEAN first |
| **M3** | Cross-platform files: tables, x64, DTX, CNX, INX, CDX made on Windows open on s390x and back, byte-identical; LMDB byte-order stamp and refusal | small (cdx_meta) | interchange spec green in both directions |
| **M4** | CI P2 nightly row; SYSBUILDMX rows made real | no | one green nightly |
| **M5** | R3/R4: full VM, two processes, locking; LinuxONE run; first `linux-s390x` artifact (if ruled) | no | owner ruling on release |
| **M6** | ODBC on Linux (unixODBC), optional | ODBC only | separate scoping |
| **Z** | z/OS feasibility: EBCDIC, USS, Open XL C/C++, datasets vs HFS/zFS | yes | separate scoping doc; no free test path known (ruling M-l) |

M1 is the only large phase (predicted: a few days of careful work plus review,
concentrated in about 20 files). Everything after it is build plumbing and
tests. Because M1 changes no bytes on x86, it is safe to land long before any
emulator exists, and it pays off independently: the formats become specified
by code rather than by struct layout and compiler.

---

## 10. Gold or platinum

**Gold (recommended):** explicit LE codecs at the boundary, golden-bytes
tests, a gate, QEMU in CI. This is what mature portable databases do and what
the tree already does in its newer code.

**Not recommended (cheaper):** byte-swap after `read(&struct)` under `#if`
big-endian. It keeps the struct-as-format coupling, needs a swap call at every
site forever, and the first forgotten swap is a silent corruption on one
architecture only.

**Platinum (CHOSEN, ruling M-a2, 2026-12-09):** everything in gold, plus a
declarative format spec that generates the codecs, the golden-test masks and
the manual's format chapter, big-endian CI from the first format branch,
cross-endian round trips, fuzzed readers, and real IBM Z hardware at each
phase gate. Section 11.2 lists the seven items. This paragraph used to say
"not recommended now"; the owner chose to accept the cost on purpose
("This is one of those times we go platinum", 2026-12-09).

---

## 11. Rulings for the owner -- M-a, M-a2, M-b DECIDED; the rest as marked

### 11.1 M-a, decided 2026-12-09

The owner answered "go" in the project chat (2026-12-09 21:28 UTC) to the
coordinator's proposed working plan for M1. M1 may change engine core under
these terms:

1. **Version first.** Before any format change, record the golden bytes of
   every on-disk format the engine writes, on x86, as checked-in fixtures with
   a CTest that writes and compares them; then place an annotated baseline tag
   on development. The tag is the known-good point to roll back to and compare
   against. The tag plan is posted to the owner before the tag is created.
2. **One short-lived branch per format**, each in its own git worktree outside
   the shared `D:\code\ccode` tree (for example `endian/dbf-header`), so it
   never collides with concurrent sessions. A branch merges back to
   `development` only when the golden-bytes test, the curated regression suite
   and the ODBC regression are green; then the next format starts.
3. **No long-lived mainframe branch.** The codecs are correct on every
   platform and land on development. Mainframe-only items (s390x preset and
   toolchain file, QEMU scripts, CI rows, later z/OS EBCDIC) sit behind build
   options in the same tree.

**Invariant: no byte changes on x86.** Every format's golden bytes are
identical before and after its branch.

M-b to M-l stay open; a format that depends on one (for example M-b for the
house formats, M-d for LMDB) waits for that ruling before its branch starts.

### 11.2 M-a2 (platinum) and M-b, decided 2026-12-09

The owner said "This is one of those times we go platinum" (2026-12-09
21:43 UTC), then "go with those" (22:52 UTC) to the coordinator's summary
listing this lane's open picks. Recorded as the recommended answers:

**M-a2. Platinum scope, all seven items:**

1. **Formats as a written, versioned spec that generates the code.** One
   machine-readable file per format (DBF, x64, DTX, FPT, CDX, CNX, INX) gives
   every field's offset, width, byte order and meaning; one generator emits
   the C++ codecs, the golden-test masks and a manual chapter. The spec and the
   code cannot drift. Largest cost, roughly a week beyond M1.
2. **Big-endian CI from the first format branch.** Full ctest and the golden
   test on s390x under QEMU, on GitHub's free Linux runners, for development
   and the endian branches (CI today runs on pushes to main only). A branch
   merges only when x86 and s390x are both green.
3. **Cross-endian round trips.** Files written on x86 read correctly on s390x,
   and files written on s390x match the x86 fixtures byte for byte.
4. **Fuzzed format readers** (libFuzzer with sanitizers, nightly, free on
   Linux): a damaged file is refused with a message, never a crash or an
   out-of-bounds read.
5. **A `-funsigned-char` x86 build on every push**, plus stricter conversion
   warnings in the format code.
6. **Real IBM Z hardware at each phase gate**: full suite and a benchmark on a
   LinuxONE Community Cloud VM before a phase closes and before any release,
   not before every merge. The sign-up is the owner's.
7. **A conformance kit in each release**: the golden fixtures and the spec.

**M-b. DECIDED: on-disk byte order is little-endian everywhere, including
our own formats** (x64, DTX, house CDX, CNX). Changes no byte on x86: every
format the tree writes today is already little-endian there (the golden
fixtures at `aif186-m1-baseline` are the proof).

**Settled by M-a2:** M-c (byte-identical files) is item 3; M-e (raw-I/O gate)
is subsumed by item 1, since generated codecs leave no hand-written raw I/O,
and the gate stays as its backstop; M-f is item 5.

### 11.3 Rulings still open

- **M-a.** DECIDED 2026-12-09, section 11.1.
- **M-a2, M-b.** DECIDED 2026-12-09, section 11.2.
- **M-c.** SETTLED by M-a2 item 3.
- **M-d. LMDB containers are platform-local**: stamp byte order, refuse a
  foreign one with a rebuild message; never convert. *Recommended: yes.*
- **M-e.** SETTLED by M-a2 item 1 (the gate stays as a backstop).
- **M-f.** SETTLED by M-a2 item 5 (every push, not only at M2).
- **M-g. Dependencies on s390x from Ubuntu's apt archive**, not vcpkg, until
  vcpkg s390x support is measured. *Recommended: yes.*
- **M-h. Install `qemu-user-static` and `g++-s390x-linux-gnu` in Grimwood's
  WSL** (apt, free; changes the WSL image, adds an s390x binfmt handler).
  *Recommended: yes, at M2.*
- **M-i. External s390x hardware**: LinuxONE Community Cloud VM (account
  sign-up) and/or IBM's hosted GitHub Actions runner (installs a GitHub App on
  the public repo). Both are outward-facing. *Recommended: LinuxONE VM at M5
  only; defer the GitHub App.*
- **M-j. ODBC on Linux** as phase M6, or out of the lane. *Recommended: out
  for now, revisit after M5.*
- **M-k. SYSBUILDMX rows** go in the CSV when M2 first builds, not before.
  *Recommended: yes.*
- **M-l. z/OS (phase Z)**: keep it as a named later phase with its own
  scoping, knowing no free z/OS test environment is known to this author.
  *Recommended: keep it named, unscheduled.*

---

## 12. NOT CLAIMED

- No build for s390x was attempted; every s390x behavior above is `predicted`
  from source.
- The CDX native **read** path was not audited line by line (write path shows
  explicit bytes); M1 confirms it.
- Scan patterns can miss a site spelled differently (e.g. a C-style cast
  through a helper). The CNX `read_exact(&hdr)` sites were found by reading,
  not by the pattern. M1's gate is the real census.
- Speed numbers for QEMU are predictions, not measurements.
- LinuxONE Community Cloud and IBM hosted-runner terms are from IBM pages
  dated 2023-2025; verify before relying on them.

## GOOD NEIGHBOR

Read-only work. Files written by this lane: this document,
`coordination/aif/AIF-186.claim`, a `project.x64base.mainframe` entry in
`labtalk/registries/projects.yaml`, an AIF-186 row in
`docs/ai-friendly/AI_INTERACTION_INTAKE_QUEUE_V1.md`, and an untracked commit
script under the gitignored `.tmp/aif186/`. Nothing else in the
working tree was touched; the other modified files in `git status` belong to
concurrent sessions (Codex and others).
