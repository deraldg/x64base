# @dottalk.file v1
# subsystem: ci
# layer: build
# owns: the compile cache (ccache) of the GitHub build jobs: fetch, cache key, save decision
# project: project.x64base.runtime
# lane: AIF-191
# owner: member.derald
# status: candidate
# entry: python3 tools/ci/compile_cache.py install|key|report
# invoked_by: .github/actions/compile-cache/action.yml
"""Keep compiled files between GitHub runs (owner "1 yes", 2026-12-30 PT).

Every GitHub job starts on an empty machine, so a one-file change used to compile
the whole engine. ccache (GPL-3.0, github.com/ccache/ccache) stands in front of the
compiler. It returns a stored object only when the source, every header it includes,
the options and the compiler are the same as when that object was made.

What keeps a green check honest:

* The compiler's own files are hashed (`fingerprint`). The hash is part of the cache
  name and of every lookup, so a new compiler starts with nothing.
* The first development build of each UTC day finds no cache of that day and compiles
  every file. Later builds of the day and pull requests start from there. A pull
  request's own cache can't reach development: GitHub keeps them apart.
* Only development and pull requests into it use the cache. main never does.
* Linking and tests are never cached.
* Anything that goes wrong here means a build without a cache, not a failed build.
"""
from __future__ import annotations

import hashlib
import os
import re
import shutil
import subprocess
import sys
import tarfile
import urllib.request
import zipfile
from datetime import datetime, timezone
from pathlib import Path

VERSION = "4.14"
ARCHIVES = {  # from https://github.com/ccache/ccache/releases/tag/v4.14
    "Windows": ("ccache-4.14-windows-x86_64.zip",
                "2568347a697e103ca1b073981c704ad76fb2507d066c38dba038dd73399d968f"),
    "Linux": ("ccache-4.14-linux-x86_64-glibc.tar.xz",
              "45a91165db7092e67c6208ada03f54700e684c4cd3735f9031de95669ed9272c"),
}
# The programs that do the compiling. cl.exe and g++ only start them.
COMPILER_PARTS = {"cl.exe": ("c1.dll", "c1xx.dll", "c2.dll")}
MAX_SIZE = "1G"
SAVE_ABOVE = 0.10  # save again when more than this share had to be compiled


def wanted(env: dict[str, str]) -> bool:
    if env.get("GITHUB_EVENT_NAME") == "pull_request":
        return env.get("GITHUB_BASE_REF") == "development"
    return env.get("GITHUB_REF") == "refs/heads/development"


def set_output(name: str, value: str) -> None:
    print(f"{name}={value}")
    if os.environ.get("GITHUB_OUTPUT"):
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as f:
            f.write(f"{name}={value}\n")


def set_env(**values: str) -> None:
    with open(os.environ["GITHUB_ENV"], "a", encoding="utf-8") as f:
        for name, value in values.items():
            print(f"{name}={value}")
            f.write(f"{name}={value}\n")


def home() -> Path:
    return Path(os.environ["RUNNER_TEMP"]) / "ccache-tool"


def install(system: str) -> None:
    """Fetch ccache; print the configure options that put it in front of the compiler."""
    if not wanted(dict(os.environ)):
        print("No compile cache: only development and pull requests into it use one.")
        return
    name, want = ARCHIVES[system]
    folder = home()
    folder.mkdir(parents=True, exist_ok=True)
    url = f"https://github.com/ccache/ccache/releases/download/v{VERSION}/{name}"
    with urllib.request.urlopen(url, timeout=60) as r:
        data = r.read()
    got = hashlib.sha256(data).hexdigest()
    if got != want:
        raise RuntimeError(f"{name} has SHA256 {got}, expected {want}; not used")
    archive = folder / name
    archive.write_bytes(data)
    program = "ccache.exe" if system == "Windows" else "ccache"
    if system == "Windows":
        with zipfile.ZipFile(archive) as z:
            inside = next(n for n in z.namelist() if n.endswith("/" + program))
            (folder / program).write_bytes(z.read(inside))
        # Visual Studio projects take no launcher. There ccache runs under the name cl.exe
        # and finds the real one on PATH (ccache wiki, "MS Visual Studio").
        (folder / "vs").mkdir(exist_ok=True)
        shutil.copy2(folder / program, folder / "vs" / "cl.exe")
    else:
        with tarfile.open(archive) as t:
            inside = next(n for n in t.getnames() if n.endswith("/" + program))
            (folder / program).write_bytes(t.extractfile(inside).read())
        (folder / program).chmod(0o755)
    exe = (folder / program).as_posix()
    subprocess.run([exe, "--version"], check=True)
    set_output("launcher", f"-DCMAKE_C_COMPILER_LAUNCHER={exe} -DCMAKE_CXX_COMPILER_LAUNCHER={exe}")
    set_output("vs-globals", '"-DCMAKE_VS_GLOBALS=CLToolExe=cl.exe;'
               f'CLToolPath={(folder / "vs").as_posix()};UseMultiToolTask=true;'
               'EnforceProcessCountAcrossBuilds=true"')


def compiler_of(build_dir: Path) -> Path:
    """The C++ compiler that CMake chose."""
    for f in sorted(build_dir.glob("CMakeFiles/*/CMakeCXXCompiler.cmake")):
        m = re.search(r'^set\(CMAKE_CXX_COMPILER "(.+)"\)', f.read_text(encoding="utf-8"), re.M)
        if m:
            return Path(m.group(1))
    raise RuntimeError(f"no C++ compiler found in {build_dir}")


def compiler_files(compiler: Path) -> list[Path]:
    if compiler.name.lower() in COMPILER_PARTS:
        return [compiler] + [compiler.parent / p for p in COMPILER_PARTS[compiler.name.lower()]]
    parts = [subprocess.run([str(compiler), f"-print-prog-name={p}"], check=True,
                            capture_output=True, text=True).stdout.strip()
             for p in ("cc1", "cc1plus", "as")]
    return [compiler] + [Path(shutil.which(p) or p) for p in parts]


def fingerprint(files: list[Path]) -> str:
    h = hashlib.sha256()
    for f in files:
        h.update(f.name.encode() + b"\0" + hashlib.sha256(f.read_bytes()).digest())
    return h.hexdigest()[:16]


def keys(env: dict[str, str], print16: str, now: datetime) -> tuple[str, str]:
    """(name to save under, start of the names that may be restored)."""
    base = f"ccache1-{env['RUNNER_OS']}-{env['GITHUB_JOB']}-{print16}-"
    day = f"{base}{now:%Y%m%d}-"
    # Development looks at today's caches only, so its first build of a day is a clean one.
    restore = base if env.get("GITHUB_EVENT_NAME") == "pull_request" else day
    return f"{day}{env['GITHUB_RUN_ID']}-{env.get('GITHUB_RUN_ATTEMPT', '1')}", restore


def key(build_dir: Path) -> None:
    print16 = fingerprint(compiler_files(compiler_of(build_dir)))
    save, restore = keys(dict(os.environ), print16, datetime.now(timezone.utc))
    cache = Path(os.environ["RUNNER_TEMP"]) / "ccache"
    cache.mkdir(exist_ok=True)
    set_env(CCACHE_DIR=str(cache), CCACHE_COMPILERCHECK=f"string:{print16}", CCACHE_MAXSIZE=MAX_SIZE)
    # The test odbc_driver_build_and_test configures and builds the ODBC driver by itself.
    # CMake and MSBuild take these from the environment.
    if os.environ["RUNNER_OS"] == "Windows":
        exe = (home() / "ccache.exe").as_posix()
        set_env(CMAKE_C_COMPILER_LAUNCHER=exe, CMAKE_CXX_COMPILER_LAUNCHER=exe,
                CLToolPath=str(home() / "vs"), UseMultiToolTask="true")
    set_output("key", save)
    set_output("restore", restore)


def share_compiled(stats: str) -> tuple[int, int]:
    """(compiled, all) from `ccache --print-stats`."""
    n = {}
    for line in stats.splitlines():
        name, _, value = line.partition("\t")
        if value.strip().isdigit():
            n[name] = int(value)
    found = n.get("direct_cache_hit", 0) + n.get("preprocessed_cache_hit", 0)
    missed = n.get("cache_miss", 0)
    return missed, found + missed


def report(system: str) -> None:
    exe = str(home() / ("ccache.exe" if system == "Windows" else "ccache"))
    subprocess.run([exe, "--show-stats", "-vv"], check=True)
    stats = subprocess.run([exe, "--print-stats"], check=True, capture_output=True, text=True).stdout
    compiled, total = share_compiled(stats)
    line = f"Compile cache: {compiled} of {total} files compiled, {total - compiled} taken from the cache"
    print(line)
    if os.environ.get("GITHUB_STEP_SUMMARY"):
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as f:
            f.write(line + "\n")
    set_output("save", "true" if total and compiled / total > SAVE_ABOVE else "false")


def main(argv: list[str]) -> int:
    system = os.environ.get("RUNNER_OS", "Linux")
    try:
        if argv[:1] == ["install"]:
            install(system)
        elif argv[:1] == ["key"]:
            key(Path(argv[1]))
        elif argv[:1] == ["report"]:
            report(system)
        else:
            print(__doc__)
            return 2
    except Exception as exc:  # never fail a build over its cache
        print(f"::warning::compile cache, {argv[0]}: {type(exc).__name__}: {exc}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
