# Asking TALK questions on an Android phone

Status: review-needed. Runtime-proven on one Android phone (Termux, aarch64)
on 2026-12-21 and 2026-12-22. The proof capture is
[proofs/user_talk_android_v1.console.txt](proofs/user_talk_android_v1.console.txt).

`TALK` is DotTalk++'s house AI at the dot prompt. You ask a question in plain
words and a local model answers, using the DotTalk++ manuals and built-in help
as its sources. This chapter shows two ways to run it on a phone:

| Route | Model runs on | Typical answer time (measured) | Needs |
| --- | --- | --- | --- |
| A. The phone alone | the phone's CPU | 30 s to 4 min, sources off | Ollama in Termux |
| B. A PC on the same network | the PC | 4 to 18 s, sources on | the PC on and signed in, an SSH tunnel |

Route B is the one to use for real questions. Route A works with no PC, but
it is slow and only manages short questions with sources turned off. The
launcher in "The `dottalkpp` command" below picks route B whenever the tunnel
is up and falls back to route A when it is not.

Before you start, DotTalk++ itself must already run on the phone:
[`docs/getting-started/ANDROID_TERMUX_QUICKSTART.md`](../../getting-started/ANDROID_TERMUX_QUICKSTART.md).

## How TALK finds a model

TALK sends every question to an Ollama model server at `127.0.0.1`, the
machine it is running on. That address is fixed in the code
(`src/cli/cmd_talk.cpp`) by the owner's local-only rule for TALK (AIF-187,
ruling O-a), and no setting changes it. Two settings do exist:

| Variable | Default | What it does |
| --- | --- | --- |
| `DOTTALK_TALK_PORT` | `11434` | the port of the model server on `127.0.0.1` |
| `DOTTALK_TALK_MODEL` | `qwen3:8b` | the model TALK asks; `TALK MODEL <name>` changes it for one session |

TALK refuses Ollama's hosted cloud models (names ending in `:cloud` or
`-cloud`). A reply that takes longer than 300 seconds is abandoned with
`the model server closed the connection without a reply (timeout?)`.

So a phone can only reach a PC's model if something makes the PC's server
appear on the phone's own `127.0.0.1`. Route B does that with an SSH tunnel.

## What SOURCES does

`TALK SOURCES ON|OFF` controls two things TALK adds to each question before
it goes to the model:

1. **Manual excerpts**: the closest passages from the DotTalk++ documents,
   looked up in the store `data/tmp/rag/SYSRAGCHUNK.dbf`. Answers then end with
   a numbered `Sources:` list.
2. **Built-in reference**: the HELP entry of any command named in the
   question, so the model copies real syntax. Answers then end with a
   `Reference:` line.

Sources are ON by default and the setting is not saved: every new
`dottalkpp` session starts with sources on. `TALK STATUS` shows both.

On a phone's CPU the extra text makes each question much slower. In the
proof run, one short question with sources on ran past the 300-second limit,
and the same question with sources off was answered in 258 seconds. With
route B, keep sources on.

The manual store is not in the repository: it is built on a PC by
`tools/ollama/house_rag.py` and loaded by
`scripts/metadata/SYSRAGCHUNK_LOAD_v1.dts`. To give the phone the same
sources, copy the PC's `dottalkpp/data/tmp/rag` folder into the phone's data
folder. The files `SYSRAGCHUNK_IMPORT.csv` and `chunks.jsonl` are build
inputs and can be left behind (measured: 142 MB copied without them).
Without the store, TALK still answers and says `answering without manual
sources`.

## Route A: a model on the phone

1. Install and start Ollama in Termux. `ollama serve` keeps its session busy,
   so run it in its own Termux session (swipe in from the left edge, then
   **New session**):

       pkg install ollama
       ollama serve

2. In another session, download a small model. The proof run used
   `llama3.2:1b` (1.3 GB); a phone with about 2 GB of free memory cannot hold
   an 8B model.

       ollama pull llama3.2:1b

3. Start DotTalk++, choose the model and turn sources off:

       TALK MODEL llama3.2:1b
       TALK SOURCES OFF
       TALK In one sentence, what is a DBF file?

Measured on the proof phone (CPU only): "Say hi." took 30 seconds and the DBF
question took 258 seconds. Treat the answers as a novelty: a 1B model with
no sources does not know DotTalk++ commands.

## Route B: use a PC's model through an SSH tunnel

The PC opens an SSH connection TO the phone and asks the phone's `sshd` to
forward a phone port back to the PC's Ollama:

    phone 127.0.0.1:11435  --(ssh -R, opened by the PC)-->  PC 127.0.0.1:11434

Nothing on the PC listens on the network: the PC only dials out. The model
traffic is on loopback at both ends and encrypted by SSH in between. Your
questions do leave the phone, for your own PC.

You need:

- **On the phone:** Termux `sshd` running (`pkg install openssh`, then
  `sshd`; it listens on port 8022), and the PC's public key in
  `~/.ssh/authorized_keys`. Termux's `sshd` allows the forward by default.
- **On the PC:** Ollama running with the model you want (the proof run used
  `qwen3:8b`), an SSH client, and the matching private key. On Windows the
  SSH client from Git for Windows works.
- **The phone's address:** its address on your home Wi-Fi, a Tailscale
  address, or both. Android shows the Wi-Fi one under the network's details in
  Settings; in Termux, `pkg install net-tools` and then `ifconfig` shows it too.

### Try it once

From the PC, with your own key file and the phone's address:

    ssh -i ~/.ssh/<your key> -p 8022 -N -R 11435:127.0.0.1:11434 <phone address>

Leave that running. On the phone:

    DOTTALK_TALK_PORT=11435 DOTTALK_TALK_MODEL=qwen3:8b dottalkpp

then ask `TALK How do I open a table named STUDENTS and show its structure?`.
In the proof run the answer, with sources on, took 4 seconds and gave
`USE STUDENTS` then `STRUCT`, with five manual sources listed.

The tunnel closes when that `ssh` stops.

### Keep the tunnel open (Windows PC)

`tools/termux/talk-tunnel.ps1` runs the same `ssh` in a loop: it tries each
phone address in turn, reconnects when the link drops, and logs to
`%LOCALAPPDATA%\x64base\talk-tunnel\tunnel.log`. Copy it somewhere outside
the clone and register it to start when you sign in:

    $script = "$env:USERPROFILE\talk-tunnel.ps1"
    Copy-Item tools\termux\talk-tunnel.ps1 $script
    $arg = "-NoProfile -WindowStyle Hidden -ExecutionPolicy Bypass -File `"$script`" -PhoneHosts 192.168.1.50,100.64.0.12"
    $act = New-ScheduledTaskAction -Execute (Get-Command pwsh).Source -Argument $arg
    $trg = New-ScheduledTaskTrigger -AtLogOn -User "$env:USERDOMAIN\$env:USERNAME"
    $set = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries `
           -ExecutionTimeLimit ([TimeSpan]::Zero) -RestartCount 999 `
           -RestartInterval (New-TimeSpan -Minutes 1) -MultipleInstances IgnoreNew
    Register-ScheduledTask -TaskName TalkTunnel -Action $act -Trigger $trg -Settings $set
    Start-ScheduledTask TalkTunnel

Replace the two example addresses with your phone's. Pass `-KeyFile` if your
key is not `~/.ssh/id_ed25519_termux`. The task needs no administrator
rights. It runs only while you are signed in to the PC.

To stop it: `Stop-ScheduledTask TalkTunnel`. To keep it from starting at the
next sign-in as well: `Disable-ScheduledTask TalkTunnel`.

On a Linux or macOS PC, the `ssh` line from "Try it once" with
`-o ServerAliveInterval=30 -o ExitOnForwardFailure=yes` added does the same
job under a systemd user unit, `autossh` or a login script.

## The `dottalkpp` command

`tools/termux/dottalkpp-launcher.sh` is the `dottalkpp` command for a
standalone runtime folder on the phone (`~/dottalkpp/bin` and
`~/dottalkpp/data`). Install it once:

    cp tools/termux/dottalkpp-launcher.sh $PREFIX/bin/dottalkpp
    chmod +x $PREFIX/bin/dottalkpp

Each time it starts, it checks for the tunnel:

- **Tunnel answering on 11435:** TALK uses the PC with `qwen3:8b`.
- **No tunnel:** TALK uses the phone's own server on 11434 with `llama3.2:1b`.

`DOTTALK_TALK_PORT` and `DOTTALK_TALK_MODEL` set by hand override both.
`TALK STATUS` shows the model and port the session ended up with.

## Troubleshooting

| You see | Meaning | Do |
| --- | --- | --- |
| `TALK: the model server closed the connection without a reply (timeout?)` | the answer took over 300 s | on route A, `TALK SOURCES OFF` and a shorter question; or use route B |
| `TALK STATUS` shows `Endpoint : 127.0.0.1:11434` while you expected the PC | no tunnel when `dottalkpp` started | check the PC is on and signed in, the task is running, and `sshd` runs on the phone; then restart `dottalkpp` |
| `Server : not running` | nothing answers on that port | route A: start `ollama serve`; route B: the tunnel is down |
| `Unknown command: PKG` (or another shell command) | you typed a Termux command at the dot prompt | `QUIT` back to the `$` prompt first |
| tunnel log shows `remote port forwarding failed` | port 11435 is already taken on the phone | an old tunnel is still open; it clears within about 90 s, or pass another `-RemotePort` and set `DOTTALK_TALK_TUNNEL_PORT` to match |

## Proof

[proofs/user_talk_android_v1.console.txt](proofs/user_talk_android_v1.console.txt)
holds the console captures: route A with sources on (timeout) and off
(answered), route B with sources on, and the launcher choosing each route.
Phone: Termux on Android, aarch64, about 11 GB RAM with about 2.3 GB free,
Ollama 0.40.25. PC: Windows 11, Ollama 0.40.21 under WSL.
