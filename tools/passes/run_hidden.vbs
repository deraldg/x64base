' @dottalk.file v1
' subsystem: passes
' layer: tool
' owns: starting a console program in a console that exists but is never shown, and returning its exit code
' project: project.x64base.runtime
' lane: AIF-193
' owner: member.derald
' status: candidate
' entry: wscript.exe //B //Nologo tools\passes\run_hidden.vbs <program> [args...]
' invoked_by: the x64base Pass Runner task, when register_pass_runner.ps1 finds conhost --headless unusable
'
' Why: a program started with no console (pythonw) makes every console child it
' runs (dottalkpp.exe, duckdb, git) open a window of its own, and closing one
' kills that child (2026-12-17 first scheduled run). WshShell.Run with window
' style 0 starts the program in a console that is hidden; its children share
' that console, so nothing pops up and nothing can be closed.
' The working directory is inherited from wscript (the task's start folder).
Option Explicit
Dim args, i, a, cmd, rc
Set args = WScript.Arguments
If args.Count = 0 Then
    WScript.Quit 2
End If
cmd = ""
For i = 0 To args.Count - 1
    a = args(i)
    If InStr(a, " ") > 0 Or Len(a) = 0 Then a = Chr(34) & a & Chr(34)
    If i > 0 Then cmd = cmd & " "
    cmd = cmd & a
Next
rc = CreateObject("WScript.Shell").Run(cmd, 0, True)
WScript.Quit rc
