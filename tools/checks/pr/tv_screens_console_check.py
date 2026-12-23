"""Drive the Turbo Vision screens in a real Windows console and read what it shows.

Used by Check-TVSCREENS-Windows.ps1. Runs the CLI in a Windows pseudoconsole
(what Windows Terminal uses), types into it, and reads what the console paints,
which is what a person would see. Text the CLI prints behind a Turbo Vision
screen is not painted, so it does not count. Standard library only.

    python tv_screens_console_check.py --exe <dottalkpp.exe> --cwd <data folder> --out <log>
        [--screens GENERIC,FOXTUI,FOXPRO,ARCTICTALK] [--table dbf/x64/STUDENTS]

(Reading the screen buffer directly does not work: Turbo Vision opens its own
without sharing, so another process gets error 32.)

Prints one "NAME: PASS|FAIL ..." line per check; exit 1 if any failed. The
screens' saved layout goes to a scratch APPDATA, never to the owner's.
"""
import argparse
import ctypes as C
import os
import re
import sys
import tempfile
import threading
import time
from ctypes import wintypes as W

k32 = C.WinDLL("kernel32", use_last_error=True)

ENTER, ESC, DOWN, F2, ALT_X = "\r", "\x1b", "\x1b[B", "\x1bOQ", "\x1bx"
PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE = 0x00020016
EXTENDED_STARTUPINFO_PRESENT, CREATE_UNICODE_ENVIRONMENT = 0x00080000, 0x00000400
STARTF_USESTDHANDLES = 0x00000100
STILL_ACTIVE = 259


class STARTUPINFO(C.Structure):
    _fields_ = [("cb", W.DWORD), ("r1", W.LPWSTR), ("desktop", W.LPWSTR), ("title", W.LPWSTR),
                ("x", W.DWORD), ("y", W.DWORD), ("xs", W.DWORD), ("ys", W.DWORD),
                ("xc", W.DWORD), ("yc", W.DWORD), ("fill", W.DWORD), ("flags", W.DWORD),
                ("show", W.WORD), ("cb2", W.WORD), ("r2", C.c_void_p),
                ("hin", W.HANDLE), ("hout", W.HANDLE), ("herr", W.HANDLE)]


class STARTUPINFOEX(C.Structure):
    _fields_ = [("si", STARTUPINFO), ("attrs", C.c_void_p)]


class PROCESS_INFORMATION(C.Structure):
    _fields_ = [("process", W.HANDLE), ("thread", W.HANDLE), ("pid", W.DWORD), ("tid", W.DWORD)]


k32.CreatePipe.argtypes = [C.POINTER(W.HANDLE), C.POINTER(W.HANDLE), C.c_void_p, W.DWORD]
k32.CreatePseudoConsole.argtypes = [W._COORD, W.HANDLE, W.HANDLE, W.DWORD, C.POINTER(W.HANDLE)]
k32.CreatePseudoConsole.restype = C.c_long
k32.ClosePseudoConsole.argtypes = [W.HANDLE]
k32.ClosePseudoConsole.restype = None
k32.InitializeProcThreadAttributeList.argtypes = [C.c_void_p, W.DWORD, W.DWORD, C.POINTER(C.c_size_t)]
k32.UpdateProcThreadAttribute.argtypes = [C.c_void_p, W.DWORD, C.c_size_t, C.c_void_p, C.c_size_t,
                                          C.c_void_p, C.c_void_p]
k32.CreateProcessW.argtypes = [W.LPCWSTR, W.LPWSTR, C.c_void_p, C.c_void_p, W.BOOL, W.DWORD,
                               C.c_void_p, W.LPCWSTR, C.c_void_p, C.POINTER(PROCESS_INFORMATION)]
k32.ReadFile.argtypes = [W.HANDLE, C.c_void_p, W.DWORD, C.POINTER(W.DWORD), C.c_void_p]
k32.WriteFile.argtypes = [W.HANDLE, C.c_void_p, W.DWORD, C.POINTER(W.DWORD), C.c_void_p]
k32.CloseHandle.argtypes = [W.HANDLE]
k32.GetExitCodeProcess.argtypes = [W.HANDLE, C.POINTER(W.DWORD)]
k32.TerminateProcess.argtypes = [W.HANDLE, W.UINT]
k32.WaitForSingleObject.argtypes = [W.HANDLE, W.DWORD]


def need(ok, what):
    if not ok:
        raise OSError(f"{what}: error {C.get_last_error()}")


# Cursor moves and line ends separate pieces of text; colors do not.
MOVES = re.compile(r"\x1b\[[0-9;?]*[ABDEFGHJKdfSTLMhl]|[\r\n]+")
RIGHT = re.compile(r"\x1b\[(\d*)C")
OTHER = re.compile(r"\x1b\][^\x07\x1b]*(?:\x07|\x1b\\)|\x1b\[[0-9;?<>=!]*[ -/]*[@-~]|\x1b[()][0-9A-B]|\x1b[=>78M]|\x08")


def plain(raw):
    s = raw.decode("utf-8", "replace")
    s = RIGHT.sub(lambda m: " " * int(m.group(1) or 1), s)
    return OTHER.sub("", MOVES.sub("\n", s))


class Console:
    def __init__(self, exe, cwd, env, cols=110, rows=34):
        in_r, self.in_w, self.out_r, out_w = (W.HANDLE() for _ in range(4))
        need(k32.CreatePipe(C.byref(in_r), C.byref(self.in_w), None, 0), "input pipe")
        need(k32.CreatePipe(C.byref(self.out_r), C.byref(out_w), None, 0), "output pipe")
        self.pc = W.HANDLE()
        hr = k32.CreatePseudoConsole(W._COORD(cols, rows), in_r, out_w, 0, C.byref(self.pc))
        if hr:
            raise OSError(f"no pseudoconsole: {hr & 0xFFFFFFFF:#x}")
        k32.CloseHandle(in_r)
        k32.CloseHandle(out_w)

        size = C.c_size_t()
        k32.InitializeProcThreadAttributeList(None, 1, 0, C.byref(size))
        self.attrs = C.create_string_buffer(size.value)
        need(k32.InitializeProcThreadAttributeList(self.attrs, 1, 0, C.byref(size)), "attributes")
        need(k32.UpdateProcThreadAttribute(self.attrs, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE,
                                           self.pc, C.sizeof(W.HANDLE), None, None), "attribute")
        six = STARTUPINFOEX()
        six.si.cb = C.sizeof(STARTUPINFOEX)
        # Empty standard handles: otherwise the CLI would get this script's own
        # redirected output instead of the console.
        six.si.flags = STARTF_USESTDHANDLES
        six.attrs = C.cast(self.attrs, C.c_void_p)
        block = C.create_unicode_buffer("".join(f"{k}={v}\0" for k, v in sorted(env.items())) + "\0")
        self.pi = PROCESS_INFORMATION()
        need(k32.CreateProcessW(exe, C.create_unicode_buffer(f'"{exe}"'), None, None, False,
                                EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT,
                                block, cwd, C.byref(six), C.byref(self.pi)), "cannot start the CLI")
        self.raw = bytearray()
        self.mark = 0
        self.reader = threading.Thread(target=self._read, daemon=True)
        self.reader.start()

    def _read(self):
        buf, n = C.create_string_buffer(65536), W.DWORD()
        while k32.ReadFile(self.out_r, buf, len(buf), C.byref(n), None) and n.value:
            self.raw += buf.raw[:n.value]

    def send(self, text, wait):
        """Type, wait, and return what the console painted since the last call."""
        data, n = text.encode("utf-8"), W.DWORD()
        need(k32.WriteFile(self.in_w, data, len(data), C.byref(n), None), "cannot type")
        time.sleep(wait)
        return self.painted()

    def line(self, text, wait):
        for ch in text:
            self.send_only(ch)
        time.sleep(0.4)
        return self.send(ENTER, wait)

    def send_only(self, ch):
        data, n = ch.encode("utf-8"), W.DWORD()
        need(k32.WriteFile(self.in_w, data, len(data), C.byref(n), None), "cannot type")
        time.sleep(0.02)

    def painted(self):
        end = len(self.raw)
        part = plain(bytes(self.raw[self.mark:end]))
        self.mark = end
        return part

    def running(self):
        code = W.DWORD()
        k32.GetExitCodeProcess(self.pi.process, C.byref(code))
        return code.value == STILL_ACTIVE

    def close(self):
        if self.running():
            k32.TerminateProcess(self.pi.process, 1)   # only the process started here
        k32.WaitForSingleObject(self.pi.process, 10000)
        k32.ClosePseudoConsole(self.pc)
        self.reader.join(5)
        for h in (self.in_w, self.out_r, self.pi.thread, self.pi.process):
            k32.CloseHandle(h)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", required=True)
    ap.add_argument("--cwd", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--screens", default="GENERIC,FOXTUI,FOXPRO,ARCTICTALK")
    ap.add_argument("--table", default="dbf/x64/STUDENTS")
    a = ap.parse_args()

    log = open(a.out, "w", encoding="utf-8", newline="\n")
    results = []

    def verdict(name, ok, why=""):
        results.append((name, bool(ok), why))

    def note(label, text):
        log.write(f"---- {label}\n{text}\n")
        log.flush()
        return text

    env = dict(os.environ)
    scratch = tempfile.mkdtemp(prefix="tvscreens_")
    env["APPDATA"] = env["HOME"] = scratch

    def session(name, steps):
        con = None
        try:
            con = Console(a.exe, a.cwd, env)
            time.sleep(4)
            note(f"{name}: start", con.painted())
            steps(con)
        except Exception as e:  # one screen's trouble must not hide the others
            verdict(name, False, f"{type(e).__name__}: {e}")
        finally:
            if con:
                con.close()

    screens = [s for s in a.screens.split(",") if s]
    for s in screens:
        def leave_and_return(con, s=s):
            for n, (task, answer) in enumerate((("611*7", "4277"), ("613*7", "4291")), 1):
                up = note(f"{s}: open {n}", con.line(s, 2.5))
                verdict(f"{s} opens ({n})", "F10" in up)
                note(f"{s}: Alt-X {n}", con.send(ALT_X, 1.5))
                got = note(f"{s}: CALC {n}", con.line(f"CALC {task}", 1.5))
                verdict(f"{s} Alt-X, then the prompt answers ({n})", answer in got and con.running())
        session(s, leave_and_return)

    if "ARCTICTALK" in screens and a.table:
        def browse(con):
            con.line("ARCTICTALK", 2.5)
            note("USE", con.line(f"USE {a.table}", 2))
            got = note("BROWSETV", con.line("BROWSETV", 2))
            verdict("BROWSETV opens", "Browse (TV)" in got)
            foot = [r for r in got.split("\n") if "Esc" in r and "close" in r and "record" in r]
            verdict("BROWSETV footer has no ~ marks", foot and "~" not in "".join(foot))
            con.send(DOWN, 1)
            got = note("Enter", con.send(ENTER, 1.5))
            verdict("BROWSETV Enter opens the record", "Record (read-only)" in got)
            verdict("Down moved to the second record", "Record 2" in got)
            note("Esc 1", con.send(ESC, 1.5))
            note("Esc 2", con.send(ESC, 1.5))
            # Both windows are closed only if this reaches the command line.
            got = con.line("CALC 617*7", 1.5) + con.send(F2, 1)
            verdict("Esc closes both; the command line has the keyboard", "4319" in note("CALC, F2", got))
        session("BROWSETV", browse)

    log.close()
    for name, ok, why in results:
        print(f"{name}: {'PASS' if ok else 'FAIL'}{' (' + why + ')' if why and not ok else ''}")
    # The scratch settings folder holds only what the screens saved here.
    for root, dirs, files in os.walk(scratch, topdown=False):
        for f in files:
            os.remove(os.path.join(root, f))
        for d in dirs:
            os.rmdir(os.path.join(root, d))
    os.rmdir(scratch)
    return 0 if results and all(ok for _, ok, _ in results) else 1


if __name__ == "__main__":
    sys.exit(main())
