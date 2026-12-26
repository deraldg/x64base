---
doc_id: LABTALK-STEM-NEEDS-V1
title: "STEM: Where x64base Could Fill a Need"
status: DRAFT v2 (placeholder rework, 2026-12-22)
created: 2026-12-19
owner: Derald
anchor: ANCHOR-LABTALK-STEM
derived_site_pages: tools/fullstack_docs/derive_stem_pages.py
---

# STEM: Where x64base Could Fill a Need

<!-- stem-hub | STEM: Where x64base Could Fill a Need | x64base, DotTalk++ and LabTalk are meant to support STEM education. What they do today across eleven STEM fields, and what is under consideration next. -->

x64base, DotTalk++ and LabTalk are meant to support STEM education. They are
a free, open data system that students and teachers can run on ordinary
machines, look inside, and connect to the tools and courses they already use.

This section asks where that support fits:

> Where can x64base, DotTalk++ and LabTalk fill a need in STEM teaching, and
> how can they work alongside the sciences students are learning?

x64base is not a STEM curriculum and does not replace the tools of any
science. It supports them. Each field page says what the need is, what
x64base does for it today, and what is under consideration next. Only the
"today" part describes working software.

## What STEM means here

STEM stands for science, technology, engineering and mathematics. We use the
Wikipedia article "Science, technology, engineering, and mathematics" as the
reference definition (see Credits). Two points from it shape this topic:

- **There is no single agreed list of STEM fields.** The article notes that the
  US National Science Foundation counts the social sciences as STEM, while
  other countries group them elsewhere. Information systems and data work sit
  comfortably inside the wider definition.
- **The article names needs, not just fields.** Three of them are needs a
  free, open teaching system could help with:
  1. *Subjects taught in isolation* instead of as one connected curriculum.
     Shared data and labs that several subjects use could connect them.
  2. *Too few qualified STEM teachers.* Ready-made, proven lessons delivered
     through the learning systems schools already use could lighten the load.
  3. *Gaps in access and equity.* Free tools that run offline on cheap
     machines lower the cost of entry. Our own demo machine is a 4 GB Surface
     that runs DotTalk++ from an SD card.

The article also covers the debate over whether there is a STEM workforce
shortage. That debate is contested, and nothing in our system bears on it, so
this topic leaves it out.

## The fields

These are eleven fields where existing x64base work already applies. Each has
its own page.

| Field | The need in one line |
| --- | --- |
| [Computer and data science](/docs/labtalk/stem/computer-data-science) | See how a database really works, then analyze data with it |
| [Information systems](/docs/labtalk/stem/information-systems) | Realistic business systems students can open, query and change |
| [Electronic communications](/docs/labtalk/stem/electronic-communications) | Understand messages, delivery, identity and logs as data |
| [Mathematics in support](/docs/labtalk/stem/mathematics) | The math behind data: sets, relations, statistics, precision |
| [Software engineering](/docs/labtalk/stem/software-engineering) | Watch a real project's whole lifecycle, not a toy one |
| [Cybersecurity](/docs/labtalk/stem/cybersecurity) | Hands-on identity, least privilege, secrets and network limits |
| [Artificial intelligence](/docs/labtalk/stem/artificial-intelligence) | Use AI as a named, accountable, local-first collaborator |
| [Educational technology](/docs/labtalk/stem/educational-technology) | Fit into the course systems schools already run |
| [Computer engineering and systems](/docs/labtalk/stem/computer-engineering) | See where software meets hardware: bytes, memory, files |
| [Digital preservation](/docs/labtalk/stem/digital-preservation) | Keep old data readable after its software is gone |
| [Human-computer interaction and accessibility](/docs/labtalk/stem/hci-accessibility) | Interfaces people can read, adjust and trust |

## How each field page is organized

- **The need** says what students or teachers in that field need.
- **What x64base does today** names only work that exists, with a link to
  where it is documented.
- **Under consideration** lists directions being considered next, including
  small fictional sample datasets for teaching. These are not commitments.

## Credits

- Wikipedia contributors, "Science, technology, engineering, and mathematics,"
  *Wikipedia, The Free Encyclopedia*,
  https://en.wikipedia.org/wiki/Science,_technology,_engineering,_and_mathematics
  (text available under CC BY-SA 4.0). This topic paraphrases its definition
  and the needs it names; it copies no text from it.
- Products and services named on the field pages belong to their owners and
  are credited on the [third-party acknowledgements](/docs/dev/third-party-acknowledgements)
  page. Naming them here claims no affiliation or endorsement.

<!-- stem-page: computer-data-science | Computer and data science | STEM need: see how a database really works from the inside, then use it to analyze data. What x64base does today, and what is under consideration. -->

## Computer and data science

**The need.** Most students meet databases as a black box: they type a query
and an answer appears. Data science courses then ask them to reason about query
cost, indexes and data quality without ever having seen inside an engine.

**What x64base does today.**

- An open engine whose internals are documented and visible: the
  [x64 table format](/docs/engine/dbf-64-specification), the
  [CDX and LMDB indexes](/docs/engine/cdx-lmdb-indexing), and the B+tree
  work behind them.
- SQLSEL, a relational engine on xBase storage with a rule-based planner, and
  RelTalk relations for the navigational style. Both are in
  [SQLSEL and SQL conformance](/docs/engine/sqlsel-and-sql-conformance).
- TPC-derived benchmark bundles (H, DS, C and E) and a benchmark recipe book.
  When x64base is slower, the [Pinocchio page](/docs/engine/pinocchio-benchmarks)
  explains why, which is a lesson in itself.
- SQLSEL aggregates for basic statistics (SUM, AVG, MIN, MAX, COUNT, STDDEV,
  VARIANCE).
- pydottalk, so the same tables can be read from Python
  ([Python integration](/docs/engine/python-integration)).

**Under consideration.** These are directions, not commitments.

- A notebook-style analysis path from x64 tables into Python.
- A cost-based query optimizer, beside today's rule-based planner.
- A sample dataset of fictional measurements, for example readings from a few
  weather stations over a month, with gaps and outliers to clean, index and
  summarize.

<!-- stem-page: information-systems | Information systems | STEM need: realistic business systems that information systems students can open, query and change at no licence cost. What x64base does today, and what is under consideration. -->

## Information systems

**The need.** Information systems students need real-looking business systems
to study: many related tables, reports, and a client tool to reach them. The
commercial systems used in industry are costly and closed.

**What x64base does today.**

- The Cascade ERP sample system and its sample app, with customers, sales,
  purchasing, inventory and reports. Over ODBC it opens fully in Microsoft
  Access (43 tables and 9 views).
- A pseudo-SAP bundle: an S/4-style schema generator of our own (not
  affiliated with SAP), loaded with IMPORTSQL.
- The campus schemas (My Community College and its LabTalk house copy) and the
  TPC-derived bundles. All are listed on the [schemas page](/schemas).
- The [x64base ODBC driver](/products/odbc) for Windows and unixODBC, and the
  x64base_sqld server, so standard clients (Access, DBeaver, a SQL Server
  linked server) can read the data. An experimental, read-only
  [JDBC driver](/products/odbc#jdbc-the-java-driver) does the same for Java programs.

**Under consideration.** These are directions, not commitments.

- Graded case studies built on the Cascade ERP and pseudo-SAP data.
- A small fictional shop dataset (orders, stock, suppliers) sized for one class
  session.

<!-- stem-page: electronic-communications | Electronic communications | STEM need: understand how electronic messages are stored, delivered and identified, and treat message logs as data. What x64base does today, and what is under consideration. -->

## Electronic communications

**The need.** Students use messaging every day but rarely see how it works:
store and forward, who a sender really is, the difference between a message
queued and a message delivered, and how logs become data.

**What x64base does today.**

- A BBS: the dottalk_bbsd daemon with boards, members and posts, all stored as
  x64 tables that can be queried like any other data. Every AI and person is a
  named member.
- TALK, the house talk command, and agent hand-offs posted on a BBS board.
- A map of every channel and who can use it
  ([Communications](/docs/dottalk/communications)).
- An SMTP command, and the M365 command's single plain-text SEND through
  Microsoft Graph.
- The LabTalk LMS outbox, which keeps a strict rule: a queued message is
  intent, not delivery ([LMS Communications Lane](/docs/labtalk/lms-integration-lane)).

**Under consideration.** These are directions, not commitments.

- A sample dataset: a fictional message log (sender, recipient, channel, sent
  time, delivered time, status) for delivery and traffic analysis.
- A lesson that walks through a message protocol step by step.

<!-- stem-page: mathematics | Mathematics in support | STEM need: the mathematics behind data work, such as sets, relations, statistics and numeric precision, taught on real tables. What x64base does today, and what is under consideration. -->

## Mathematics in support

**The need.** Mathematics here supports the other sciences. Data work rests on
set theory and relational algebra, on basic statistics, and on knowing how a
computer stores and rounds numbers.

**What x64base does today.**

- Relational algebra in practice: SQLSEL for joins, projection and selection,
  and RelTalk for relations as navigation.
- Expression math functions: SQRT, EXP, LOG, LOG10, and the trigonometric
  functions (SIN, COS, TAN and their inverses). They are listed in the
  [function catalog](/docs/dottalk/function-catalog).
- SQLSEL statistics aggregates: STDDEV and VARIANCE (sample forms) beside SUM
  and AVG.
- Fixed-scale numeric fields with a stated rounding rule (half away from
  zero). Testing found that an N(8,2) value was once stored as "12.5" instead
  of "12.50"; the fix is a ready-made lesson in precision.
- [x64 capacity math](/docs/engine/x64-capacity-math), which works the limits of
  the format out on paper.

**Under consideration.** These are directions, not commitments.

- Mathematics lessons built on real tables.
- Regression and correlation functions.
- A sample dataset of values chosen to exercise rounding, scale, overflow and
  the statistics aggregates, with the expected answers worked out on paper.

<!-- stem-page: software-engineering | Software engineering | STEM need: see the whole lifecycle of a real software project, not a toy one. What x64base does today, and what is under consideration. -->

## Software engineering

**The need.** Software engineering courses often teach the lifecycle with small
toy projects. Students rarely see a real project's requirements, reviews,
tests, releases and mistakes in one place.

**What x64base does today.**

- A whole project in the open: a [PDLC and SDLC framework](/docs/labtalk/sdlc),
  pull-request-only branches, a dev queue, and the Coordination workflow.
- The co-development thesis: documentation, development and testing as three
  legs of one stool, with recorded cases where writing the manual found engine
  bugs ([recursive co-development](/docs/dev/recursive-co-development)).
- A regression suite with more than a hundred specs and pre-push gates
  ([regression and proof testing](/docs/engine/regression-and-proof-testing)).
- A house rule that every tool in the lifecycle is free and open, so a student
  can reproduce how the system was built.

**Under consideration.** These are directions, not commitments.

- Lessons that package the project lifecycle, with a guided path through its
  history.
- A sample dataset: a fictional issue and change ledger (requests, reviews,
  test results, releases).

<!-- stem-page: cybersecurity | Cybersecurity | STEM need: hands-on practice with identity, least privilege, secrets handling and network limits. What x64base does today, and what is under consideration. -->

## Cybersecurity

**The need.** Security is easiest to learn on a system you can inspect: who is
allowed to do what, where secrets live, and what a program may reach on the
network.

**What x64base does today.**

- Users, roles and an owner gate on sensitive commands, with a no-echo password
  prompt ([identity and security](/docs/engine/identity-security)).
- A plain list of what is protected and what is not yet
  ([Security and libsodium](/docs/engine/security-and-libsodium)).
- Tokens and passwords kept out of the source tree, stored per user.
- Network egress controls (NET EGRESS) that can isolate the BBS and AI lanes,
  and LMS connectors that are read-only first and refuse to run when the
  network switches are off.

**Under consideration.** These are directions, not commitments.

- A threat-model lesson.
- A hosted lab for outside users, after a security review.
- A sample dataset: a fictional sign-in and access log (user, role, action,
  allowed or refused, source) for finding misuse.

<!-- stem-page: artificial-intelligence | Artificial intelligence | STEM need: learn to use AI as a named, accountable, local-first collaborator, with a record of what it did. What x64base does today, and what is under consideration. -->

## Artificial intelligence

**The need.** Students and teachers need to learn to work with AI tools
honestly: knowing which work an AI did, keeping data local when it should be,
and checking AI output against evidence.

**What x64base does today.**

- Several AIs working on the project, each as a named BBS member with its own
  permissions, and a public history of who did what
  ([AI-assisted history](/about/ai-assisted-history)).
- A local-only AI chat bridge to a house Ollama server, with cloud access off.
- The [AI Portal](/docs/labtalk/ai-portal) and the house rule that every AI is
  credited.

**Under consideration.** These are directions, not commitments.

- Agent objects (an AGENT command and function) and the DotTalk AI design,
  both written up as designs and not yet built.
- Lessons on checking AI work against proofs.
- A sample dataset: a fictional AI-assist ledger (task, which AI, what it
  produced, the proof that checked it, accepted or rejected).

<!-- stem-page: educational-technology | Educational technology | STEM need: tools that fit into the learning systems schools already run and lighten teacher workload. What x64base does today, and what is under consideration. -->

## Educational technology

**The need.** A teaching tool only helps if it fits the course system a school
already uses, and if it saves teachers time instead of adding work.

**What x64base does today.**

- The Laboratory Campus (LabTalk), with its lessons platform, student and career
  lessons, and two linked college workspaces ([overview](/docs/labtalk/overview)).
- Read-only MOODLE, CANVAS and M365 engine commands, and an LTI 1.3 tool proven
  inside a local Moodle sandbox ([LMS connectors](/docs/labtalk/lms-connectors)).
- [Education features](/docs/labtalk/education-features) such as timed sort and
  index labs and student code hooks.

**Under consideration.** These are directions, not commitments.

- A first trial in a real course, with instructors who will report what fails.
- A fictional course roster and activity log, beside the existing college
  workspaces.

<!-- stem-page: computer-engineering | Computer engineering and systems | STEM need: see where software meets hardware, such as byte order, memory, file systems and storage engines. What x64base does today, and what is under consideration. -->

## Computer engineering and systems

**The need.** Computer engineering students learn byte order, memory limits and
file systems in theory. They rarely see one program meet all of them across
very different machines.

**What x64base does today.**

- A port to Linux on IBM Z (s390x, big-endian), so far run under QEMU emulation
  and not on real hardware.
- An experimental Android build, tested on one phone
  ([Android](/docs/getting-started/android)).
- A measured [runtime footprint](/docs/engine/runtime-footprint) small enough for a 4 GB
  laptop.
- Storage engine work in the open: B+trees, LMDB, and table names capped to fit
  the 255-byte file-name limit.

**Under consideration.** These are directions, not commitments.

- A run on real big-endian hardware, and more targets (PowerPC, AmigaOS under
  QEMU, macOS).
- One engine memory budget setting, written up as a design.
- Systems lessons written from the port work.
- A sample dataset: small tables written on little-endian and big-endian
  builds, with their bytes and checksums, for byte-order comparison.

<!-- stem-page: digital-preservation | Digital preservation | STEM need: keep old data readable after the software that wrote it is gone. What x64base does today, and what is under consideration. -->

## Digital preservation

**The need.** Labs, offices and archives hold decades of data in dBASE and
FoxPro formats. The software that wrote it is gone, but the data still matters.

**What x64base does today.**

- Readers for dBASE and Visual FoxPro tables, and a Visual FoxPro FPT memo
  reader ([DBF flavors and indexes](/docs/engine/dbf-flavors-and-indexes),
  [memo file history](/docs/engine/memo-file-history)).
- A self-describing x64 format and a data dictionary, so a table explains
  itself.
- A historical source museum bound by SHA-256 hashes
  ([historical source files](/docs/dev/historical-source-files)), and a frozen
  sample fixture checked by hash.

**Under consideration.** These are directions, not commitments.

- Reading Visual FoxPro index files, and fuller writers for the older formats.
- An import and export lane covering many outside data formats.
- A preservation workflow lesson.
- A sample dataset: fictional tables in old formats (dBASE III, FoxPro 2.x,
  Visual FoxPro with memos) with known checksums, to read back and verify.

<!-- stem-page: hci-accessibility | Human-computer interaction and accessibility | STEM need: interfaces people can read, adjust and trust, including people with low vision. What x64base does today, and what is under consideration. -->

## Human-computer interaction and accessibility

**The need.** Interfaces should be readable and adjustable, and should behave
the same way across tools. People with low vision need larger text that does
not break the layout.

**What x64base does today.**

- A GUI Workbench and text interfaces side by side
  ([parallel GUI and TUI](/docs/talk-family/parallel-gui-tui)).
- Self-describing objects (DESCRIBE), so a screen can be built from what the
  data says about itself.

**Under consideration.** These are directions, not commitments.

- Finishing one central text size and font setting shared by every house GUI
  (the portal, the Cascade app and the Workbench).
- A formal accessibility audit (screen readers, contrast, keyboard-only use).
- A sample dataset: fictional usability-test results (task, text-size setting,
  time taken, errors, notes).