# @dottalk.file v1
# subsystem: bindings
# layer: test
# owns: cross-path SMB exclusive-create and file semantics
# project: project.x64base.odbc
# lane: AIF-177
# owner: member.derald
# status: experimental
# entry: pwsh -File tools/odbc_inspect/smb/Measure-SmbSemantics.ps1 -PathA C:/Temp/x64-smb -PathB \\localhost\x64-smb
# invoked_by: manual

<#
.SYNOPSIS
  WM-12 (AIF-177; AIF-178 R-f): measure the file semantics the x64base lock and
  journal code relies on, when one side reaches the folder over SMB.

.DESCRIPTION
  Two names for ONE folder: -PathA and -PathB (for example D:\x\share and
  \\localhost\D$\x\share, or two machines' UNC paths to the same share). Each
  test drives both names at once and counts what each side saw.

    race      exclusive create (CREATE_NEW) of one name from both sides at the
              same moment, many rounds: exactly one winner per round, or the
              lock sidecars are not mutual exclusion
    body      a file created and written on one side, read at once on the
              other: the whole body, or a reader can see a lock with no pid
              (that reader fails closed, but count it)
    pending   delete on one side while the other holds a read handle, then
              create again: what the error is (WM-1 treats ACCESS_DENIED
              right after a delete as contention)
    append    append + FlushFileBuffers on one side, length and last bytes
              read on the other after every write: what a journal reader sees
    lockfile  CREATE_NEW from side B while side A holds the file open for
              write (the lock writer's window)

  Run from 64-bit PowerShell 7. One machine with a loopback share measures
  the SMB client and server on one host; two machines need -PathB on the
  second machine and this script run on both (see -Role).

.PARAMETER Rounds   race rounds (default 500)
.PARAMETER Out      report file (default: smb-semantics.txt beside the folder)
#>
param(
    [Parameter(Mandatory)][string]$PathA,
    [Parameter(Mandatory)][string]$PathB,
    [int]$Rounds = 500,
    [string]$Out
)
$ErrorActionPreference = 'Stop'
if (-not [Environment]::Is64BitProcess) { throw 'Run from 64-bit PowerShell 7.' }
foreach ($p in $PathA, $PathB) { if (-not (Test-Path -LiteralPath $p)) { New-Item -ItemType Directory -Force $p | Out-Null } }

Add-Type -TypeDefinition @'
using System;
using System.IO;
using System.Text;
using System.Threading;
using System.Runtime.InteropServices;
using Microsoft.Win32.SafeHandles;

public static class Smb {
    const uint GENERIC_READ = 0x80000000, GENERIC_WRITE = 0x40000000;
    const uint FILE_SHARE_READ = 1, FILE_SHARE_WRITE = 2, FILE_SHARE_DELETE = 4;
    const uint CREATE_NEW = 1, OPEN_EXISTING = 3, OPEN_ALWAYS = 4;
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern SafeFileHandle CreateFileW(string n, uint a, uint s, IntPtr sa, uint d, uint f, IntPtr t);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool FlushFileBuffers(SafeFileHandle h);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool DeleteFileW(string n);

    public static int CreateNew(string path, string body, out SafeFileHandle keep, bool hold) {
        keep = null;
        var h = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, IntPtr.Zero, CREATE_NEW, 0x80, IntPtr.Zero);
        if (h.IsInvalid) return Marshal.GetLastWin32Error();
        if (body != null) {
            using (var fs = new FileStream(h, FileAccess.Write, 1, false)) {
                var b = Encoding.ASCII.GetBytes(body); fs.Write(b, 0, b.Length); fs.Flush(true);
                if (hold) { keep = null; }
            }
            return 0;
        }
        if (hold) keep = h; else h.Dispose();
        return 0;
    }

    // race: both sides CREATE_NEW the same file at a barrier; count winners.
    public static string Race(string a, string b, int rounds) {
        int one = 0, none = 0, two = 0; int aw = 0, bw = 0;
        var errs = new System.Collections.Generic.Dictionary<int,int>();
        for (int r = 0; r < rounds; r++) {
            string na = Path.Combine(a, "race_" + r + ".lock"), nb = Path.Combine(b, "race_" + r + ".lock");
            int ra = -1, rb = -1;
            var go = new Barrier(2);
            var t1 = new Thread(() => { go.SignalAndWait(); SafeFileHandle kk; ra = CreateNew(na, "owner=A\npid=1\n", out kk, false); });
            var t2 = new Thread(() => { go.SignalAndWait(); SafeFileHandle kk; rb = CreateNew(nb, "owner=B\npid=2\n", out kk, false); });
            t1.Start(); t2.Start(); t1.Join(); t2.Join();
            int w = (ra == 0 ? 1 : 0) + (rb == 0 ? 1 : 0);
            if (w == 1) one++; else if (w == 0) none++; else two++;
            if (ra == 0) aw++; if (rb == 0) bw++;
            foreach (var e in new[]{ra, rb}) if (e != 0) { int c; errs.TryGetValue(e, out c); errs[e] = c + 1; }
            string body = File.ReadAllText(na);
            if (w == 1 && !(body.Contains(ra == 0 ? "owner=A" : "owner=B"))) two++;   // loser overwrote
            for (int i = 0; i < 50 && File.Exists(na); i++) { try { File.Delete(na); } catch { Thread.Sleep(1); } }
        }
        var sb = new StringBuilder();
        sb.AppendFormat("race: rounds {0}; exactly one winner {1}; none {2}; two or overwritten {3}; A won {4}, B won {5}; loser errors:", rounds, one, none, two, aw, bw);
        foreach (var kv in errs) sb.AppendFormat(" {0}x{1}", kv.Key, kv.Value);
        return sb.ToString();
    }

    // body: create+write on one side, read at once on the other.
    public static string Body(string w, string r, int rounds, string label) {
        int full = 0, partial = 0, missing = 0;
        string body = "DotTalk++ lock\nowner=X:1:2\nhost=X\nhostid=win-0\npid=1234\nms=5678\n";
        for (int i = 0; i < rounds; i++) {
            string nw = Path.Combine(w, "body_" + i + ".lock"), nr = Path.Combine(r, "body_" + i + ".lock");
            SafeFileHandle k; CreateNew(nw, body, out k, false);
            string got = null;
            try { got = File.ReadAllText(nr); } catch { }
            if (got == null) missing++; else if (got == body) full++; else partial++;
            try { File.Delete(nw); } catch { }
        }
        return string.Format("body {0}: rounds {1}; whole body read {2}; partial {3}; not found {4}", label, rounds, full, partial, missing);
    }

    // pending: B holds a read handle, A deletes, A or B creates again.
    public static string Pending(string a, string b, string label) {
        string na = Path.Combine(a, "pending.lock"), nb = Path.Combine(b, "pending.lock");
        SafeFileHandle k; CreateNew(na, "x", out k, false);
        var hold = CreateFileW(nb, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, IntPtr.Zero, OPEN_EXISTING, 0x80, IntPtr.Zero);
        bool held = !hold.IsInvalid;
        bool del = DeleteFileW(na); int delErr = del ? 0 : Marshal.GetLastWin32Error();
        bool existsA = File.Exists(na), existsB = File.Exists(nb);
        int reA = CreateNew(na, "y", out k, false);
        if (reA == 0) { try { File.Delete(na); } catch { } }
        int reB = CreateNew(nb, "z", out k, false);
        if (held) hold.Dispose();
        Thread.Sleep(20);
        int after = CreateNew(na, "w", out k, false);
        try { File.Delete(na); } catch { }
        return string.Format("pending {0}: read handle held on B {1}; delete on A {2} (err {3}); exists A {4} B {5}; create again on A err {6}; on B err {7}; after B closes, create on A err {8}",
            label, held, del, delErr, existsA, existsB, reA, reB, after);
    }

    // append: writer appends + flushes on one side; reader checks length on the other.
    public static string Append(string w, string r, int writes, string label) {
        string nw = Path.Combine(w, "append.tbj"), nr = Path.Combine(r, "append.tbj");
        try { File.Delete(nw); } catch { }
        int ok = 0, shortLen = 0, wrong = 0;
        var h = CreateFileW(nw, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, IntPtr.Zero, OPEN_ALWAYS, 0x80, IntPtr.Zero);
        using (var fs = new FileStream(h, FileAccess.Write, 1, false)) {
            for (int i = 0; i < writes; i++) {
                var chunk = Encoding.ASCII.GetBytes(i.ToString("D8") + new string('.', 4088));
                fs.Seek(0, SeekOrigin.End); fs.Write(chunk, 0, chunk.Length); fs.Flush(true);
                long expect = (long)(i + 1) * 4096;
                using (var rd = new FileStream(nr, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)) {
                    if (rd.Length < expect) { shortLen++; continue; }
                    rd.Seek(expect - 4096, SeekOrigin.Begin);
                    var buf = new byte[8]; rd.Read(buf, 0, 8);
                    if (Encoding.ASCII.GetString(buf) == i.ToString("D8")) ok++; else wrong++;
                }
            }
        }
        try { File.Delete(nw); } catch { }
        return string.Format("append {0}: writes {1}; reader saw the flushed write {2}; length short {3}; wrong bytes {4}", label, writes, ok, shortLen, wrong);
    }

    // lockfile: while A holds the new file open for write, B tries CREATE_NEW and a read.
    public static string LockWindow(string a, string b, string label) {
        string na = Path.Combine(a, "window.lock"), nb = Path.Combine(b, "window.lock");
        var h = CreateFileW(na, GENERIC_WRITE, FILE_SHARE_READ, IntPtr.Zero, CREATE_NEW, 0x80, IntPtr.Zero);
        int createA = h.IsInvalid ? Marshal.GetLastWin32Error() : 0;
        SafeFileHandle k; int createB = CreateNew(nb, "B", out k, false);
        string read = "ok"; try { File.ReadAllText(nb); } catch (Exception e) { read = e.GetType().Name; }
        if (!h.IsInvalid) h.Dispose();
        try { File.Delete(na); } catch { }
        return string.Format("lockfile {0}: A holds CREATE_NEW handle (err {1}); B CREATE_NEW err {2}; B read while held: {3}", label, createA, createB, read);
    }
}
'@

$lines = New-Object System.Collections.Generic.List[string]
$lines.Add("WM-12 SMB semantics, $(Get-Date -Format s), host $env:COMPUTERNAME, pwsh $($PSVersionTable.PSVersion)")
$lines.Add("A = $PathA")
$lines.Add("B = $PathB")
$lines.Add("Error codes: 80 FILE_EXISTS, 183 ALREADY_EXISTS, 5 ACCESS_DENIED, 32 SHARING_VIOLATION.")
$lines.Add([Smb]::Race($PathA, $PathB, $Rounds))
$lines.Add([Smb]::Body($PathA, $PathB, 200, 'A writes, B reads'))
$lines.Add([Smb]::Body($PathB, $PathA, 200, 'B writes, A reads'))
$lines.Add([Smb]::Pending($PathA, $PathB, 'delete on A, B holds'))
$lines.Add([Smb]::Pending($PathB, $PathA, 'delete on B, A holds'))
$lines.Add([Smb]::Append($PathA, $PathB, 200, 'A writes, B reads'))
$lines.Add([Smb]::Append($PathB, $PathA, 200, 'B writes, A reads'))
$lines.Add([Smb]::LockWindow($PathA, $PathB, 'A then B'))
$lines.Add([Smb]::LockWindow($PathB, $PathA, 'B then A'))
$lines | ForEach-Object { $_ }
if ($Out) { $lines | Set-Content -LiteralPath $Out -Encoding utf8 }
