"""Drive the Turbo Vision screens in a real Windows console and read the screen back.

Used by Check-TVSCREENS-Windows.ps1. Starts the CLI in its own hidden console,
types into it, and reads whatever screen buffer is in FRONT, which is what a
person would see. Standard library only.

    python tv_screens_console_check.py --exe <dottalkpp.exe> --cwd <data folder> --out <log>
        [--screens GENERIC,FOXTUI,FOXPRO,ARCTICTALK] [--table dbf/x64/STUDENTS]

Prints one "NAME: PASS|FAIL ..." line per check; exit 1 if any failed. The
screens' saved layout goes to a scratch APPDATA, never to the owner's.
"""
import argparse
import ctypes as C
import os
import subprocess
import sys
import tempfile
import time
from ctypes import wintypes as W

k32 = C.WinDLL("kernel32", use_last_error=True)
u32 = C.WinDLL("user32")
u32.VkKeyScanW.argtypes = [W.WCHAR]

VK = {"ENTER": (0x0D, "\r"), "ESC": (0x1B, "\x1b"), "DOWN": (0x28, "\0"),
      "PGDN": (0x22, "\0"), "F2": (0x71, "\0")}
LEFT_ALT, LEFT_CTRL, ENHANCED = 0x0002, 0x0008, 0x0100
ENABLE_PROCESSED_INPUT = 0x0001


class KEY(C.Structure):
    _fields_ = [("down", W.BOOL), ("repeat", W.WORD), ("vk", W.WORD),
                ("scan", W.WORD), ("ch", W.WCHAR), ("state", W.DWORD)]


class REC(C.Structure):
    # The union in INPUT_RECORD starts at offset 4, as KEY does here.
    _fields_ = [("type", W.WORD), ("key", KEY)]


class INFO(C.Structure):
    _fields_ = [("size", W._COORD), ("cursor", W._COORD), ("attr", W.WORD),
                ("win", W.SMALL_RECT), ("maxwin", W._COORD)]


k32.CreateFileW.restype = W.HANDLE
k32.CreateFileW.argtypes = [W.LPCWSTR, W.DWORD, W.DWORD, C.c_void_p, W.DWORD, W.DWORD, W.HANDLE]
k32.CloseHandle.argtypes = [W.HANDLE]
k32.WriteConsoleInputW.argtypes = [W.HANDLE, C.POINTER(REC), W.DWORD, C.POINTER(W.DWORD)]
k32.GetConsoleScreenBufferInfo.argtypes = [W.HANDLE, C.POINTER(INFO)]
k32.ReadConsoleOutputCharacterW.argtypes = [W.HANDLE, W.LPWSTR, W.DWORD, W._COORD, C.POINTER(W.DWORD)]
k32.GetConsoleMode.argtypes = [W.HANDLE, C.POINTER(W.DWORD)]
INVALID = W.HANDLE(-1).value


def opened(name):
    h = k32.CreateFileW(name, 0xC0000000, 3, None, 3, 0, None)
    if h in (None, INVALID):
        raise OSError(f"cannot open {name}: error {C.get_last_error()}")
    return h


class Console:
    def __init__(self, exe, cwd, env):
        si = subprocess.STARTUPINFO()
        si.dwFlags = subprocess.STARTF_USESHOWWINDOW
        si.wShowWindow = 0
        self.proc = subprocess.Popen([exe], cwd=cwd, env=env, startupinfo=si,
                                     creationflags=subprocess.CREATE_NEW_CONSOLE)
        k32.FreeConsole()
        for _ in range(50):
            if k32.AttachConsole(self.proc.pid):
                break
            time.sleep(0.1)
        else:
            raise OSError(f"cannot attach to the CLI's console: error {C.get_last_error()}")
        self.hin = opened("CONIN$")

    def send(self, vk, ch, state=0):
        recs = (REC * 2)()
        for i, down in enumerate((1, 0)):
            recs[i].type = 1
            recs[i].key = KEY(down, 1, vk, 0, ch, state)
        n = W.DWORD()
        if not k32.WriteConsoleInputW(self.hin, recs, 2, C.byref(n)):
            raise OSError(f"cannot type: error {C.get_last_error()}")

    def key(self, name, wait=1.0):
        vk, ch = VK[name]
        self.send(vk, ch, ENHANCED if ch == "\0" else 0)
        time.sleep(wait)

    def alt_x(self, wait=1.5):
        self.send(ord("X"), "x", LEFT_ALT)
        time.sleep(wait)

    def ctrl_q(self, wait=0.5):
        self.send(ord("Q"), "\x11", LEFT_CTRL)
        time.sleep(wait)

    def line(self, text, wait=1.0):
        for ch in text:
            self.send(u32.VkKeyScanW(ch) & 0xFF, ch)
        time.sleep(0.3)
        self.key("ENTER", wait)

    def screen(self):
        """The visible rows of the screen buffer in front."""
        h = opened("CONOUT$")
        try:
            info = INFO()
            k32.GetConsoleScreenBufferInfo(h, C.byref(info))
            wide = info.win.Right - info.win.Left + 1
            rows = []
            for y in range(info.win.Top, info.win.Bottom + 1):
                buf, n = C.create_unicode_buffer(wide + 1), W.DWORD()
                k32.ReadConsoleOutputCharacterW(h, buf, wide, W._COORD(info.win.Left, y), C.byref(n))
                rows.append(buf[:n.value].rstrip())
            return rows
        finally:
            k32.CloseHandle(h)

    def input_mode(self):
        m = W.DWORD()
        k32.GetConsoleMode(self.hin, C.byref(m))
        return m.value

    def close(self):
        if self.proc.poll() is None:
            self.proc.kill()      # only the process this script started
        self.proc.wait(10)
        k32.CloseHandle(self.hin)
        k32.FreeConsole()
        k32.AttachConsole(W.DWORD(-1))


def has(rows, text):
    return any(text in r for r in rows)


def answered(rows, text):
    return any(r.strip().endswith(text) and "CALC" not in r for r in rows)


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
        results.append((name, ok, why))

    def snap(label, rows):
        log.write(f"---- {label}\n" + "\n".join(rows) + "\n")
        log.flush()
        return rows

    env = dict(os.environ)
    scratch = tempfile.mkdtemp(prefix="tvscreens_")
    env["APPDATA"] = env["HOME"] = scratch

    def session(name, steps):
        con = None
        try:
            con = Console(a.exe, a.cwd, env)
            time.sleep(4)
            steps(con)
        except Exception as e:  # one screen's trouble must not hide the others
            verdict(name, False, f"{type(e).__name__}: {e}")
        finally:
            if con:
                con.close()

    screens = [s for s in a.screens.split(",") if s]
    for s in screens:
        def leave_and_return(con, s=s):
            mode = con.input_mode()
            for n, (sum_, answer) in enumerate((("611*7", "4277"), ("613*7", "4291")), 1):
                con.line(s, 2.5)
                up = has(snap(f"{s} open {n}", con.screen()), "F10")
                con.alt_x()
                con.line(f"CALC {sum_}", 1.5)
                back = answered(snap(f"{s} after Alt-X {n}", con.screen()), answer)
                verdict(f"{s} opens ({n})", up)
                verdict(f"{s} Alt-X, then the prompt answers ({n})", back)
            now = con.input_mode()
            verdict(f"{s} keyboard settings put back", now == mode, f"before {mode:#x}, after {now:#x}")
        session(s, leave_and_return)

    if "ARCTICTALK" in screens and a.table:
        def browse(con):
            con.line("ARCTICTALK", 2.5)
            con.line(f"USE {a.table}", 2)
            con.line("BROWSETV", 2)
            rows = snap("BROWSETV", con.screen())
            verdict("BROWSETV opens", has(rows, "Browse (TV)"))
            foot = [r for r in rows if "Esc" in r and "close" in r and "Enter" in r]
            verdict("BROWSETV footer has no ~ marks", bool(foot) and "~" not in "".join(foot))
            con.key("ENTER", 1.5)
            verdict("BROWSETV Enter opens the record", has(snap("record", con.screen()), "Record (read-only)"))
            con.key("ESC", 1.5)
            verdict("Esc closes the record only", not has(snap("Esc 1", con.screen()), "Record (") and
                    has(con.screen(), "Browse (TV)"))
            con.key("ESC", 1.5)
            verdict("Esc closes BROWSETV", not has(snap("Esc 2", con.screen()), "Browse (TV)"))
            con.line("CALC 617*7", 1.5)
            con.key("F2", 1)
            verdict("Command line has the keyboard again", has(snap("after", con.screen()), "4319"))
            con.alt_x()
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
