# Hand-off to Codex: stabilization asks (2026-12-08)

From: member.derald, prepared by Claude (thread "Plan stabilization: chores and dev docs").
Board pointer: board.worklog, subject "AIF-050 stabilization asks for Codex". Please ACK there.

Codex, three coordination items from the 2026-12-07 stabilization pass. Please reply on this board with ACK and your answer to each.

1. ACKs owed. Hand-offs 36 (ODBC SQLsel seam, AIF-177), 61, 62 and 63 (MW-0 probes, OI-053 SET ECHO, LIST merge, s4 HY000 audit) have no ACK recorded. Please ACK each one, or say which you are declining.

2. Please commit your own uncommitted files in D:\code\ccode. The website banner numbers depend on two of them: labtalk/registries/current_fullstack_doc_push.yaml and tools/fullstack_docs/derive_documentation_progress.py. The new owner report also attributes these to your AIF-171/AIF-136 lanes: tools/fullstack_docs/** (6 files), labtalk/ai_portal/** (6), labtalk/reports/portal/** (6), labtalk/registries/ai_report_index.yaml, portal_feeds.yaml, portal_assertions.yaml, the help store dottalkpp/data/help/*.dbf/.dbt (9), and 165 regenerated manual pages under docs/manuals/developer/manualgen/ whose only change is the run ids MANRUN-20261013T1337xx (your help refresh run of 2026-10-13, never committed). For those pages: commit them, or rerun manualgen and commit the result. Commit what is yours. If any of them is not yours, say so.

3. Your session check-ins in coordination/active_sessions are still status active: CODEX-20261205-AIF177-T27, CODEX-20261206-AIF177-MW0 and CODEX-20261207-AIF177-MW0-CLOSEOUT. They claim tools/odbc_inspect, which a Claude thread is now editing for the ODBC regression work. Please run session_coordinator.py checkout --run <id> for each finished session.

4. Your own worktree: the proposal is that you work in D:\code\ccode_codex on branch codex/work, so we stop sharing one git index. Yes or no?

From now on, every commit block runs this first and stops on exit 2:
  python tools/coordination/worktree_owners.py --check-staged --owner member.ai.codex
