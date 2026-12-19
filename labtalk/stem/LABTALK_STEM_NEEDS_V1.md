---
doc_id: LABTALK-STEM-NEEDS-V1
title: "STEM: Where x64base Could Fill a Need"
status: DRAFT (owner review pending)
created: 2026-12-19
owner: Derald
anchor: ANCHOR-LABTALK-STEM
derived_site_pages: tools/fullstack_docs/derive_stem_pages.py
---

# STEM: Where x64base Could Fill a Need

<!-- stem-hub | STEM: Where x64base Could Fill a Need | A question, not a claim: where x64base, DotTalk++ and LabTalk could fill a need in STEM, and how they could support the sciences we work in. One hub, one page per field. -->

This topic asks a question. It does not make a claim. The question is:

> Where could x64base, DotTalk++ and LabTalk fill a need in STEM, and how
> could they integrate with and support the sciences we are working on?

x64base does not cover STEM, and nothing here says it does. Each field page
below follows the same three steps: the need, what already exists in the tree
that could serve it, and the gap that is still open. A gap is a candidate for
future work, not a promise.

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

The owner chose four core fields, plus seven more that existing work already
touches. Each has its own page.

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

## How to read the field pages

- **"What we have"** names only work that exists in the tree, with a pointer to
  where it is documented. Work that is designed but not built says so.
- **"Gap"** is open. Turning a gap into work goes through the dev queue and the
  owner's ruling, like any other lane.
- **No dataset yet.** These pages are text only for now. Whether to build a
  small fictional sample dataset (for example a message log) is an open owner
  question.

## Credits

- Wikipedia contributors, "Science, technology, engineering, and mathematics,"
  *Wikipedia, The Free Encyclopedia*,
  https://en.wikipedia.org/wiki/Science,_technology,_engineering,_and_mathematics
  (text available under CC BY-SA 4.0). This topic paraphrases its definition
  and the needs it names; it copies no text from it.
- Products and services named on the field pages belong to their owners and
  are credited on the [third-party acknowledgements](/docs/dev/third-party-acknowledgements)
  page. Naming them here claims no affiliation or endorsement.

<!-- stem-page: computer-data-science | Computer and data science | STEM need: see how a database really works from the inside, then use it to analyze data. What x64base already has, and the gap. -->

## Computer and data science

**The need.** Most students meet databases as a black box: they type a query
and an answer appears. Data science courses then ask them to reason about query
cost, indexes and data quality without ever having seen inside an engine.

**What we have.**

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

**Gap.** There is no notebook-style analysis path yet, no cost-based query
optimizer, and no science or measurement dataset; the sample data today is
campus and business data.

<!-- stem-page: information-systems | Information systems | STEM need: realistic business systems that information systems students can open, query and change at no licence cost. What x64base already has, and the gap. -->

## Information systems

**The need.** Information systems students need real-looking business systems
to study: many related tables, reports, and a client tool to reach them. The
commercial systems used in industry are costly and closed.

**What we have.**

- The Cascade ERP sample system and its sample app, with customers, sales,
  purchasing, inventory and reports. Over ODBC it opens fully in Microsoft
  Access (43 tables and 9 views).
- A pseudo-SAP bundle: an S/4-style schema generator of our own (not
  affiliated with SAP), loaded with IMPORTSQL.
- The campus schemas (My Community College and its LabTalk house copy) and the
  TPC-derived bundles. All are listed on the [schemas page](/schemas).
- The [x64base ODBC driver](/products/odbc) for Windows and unixODBC, and the
  x64base_sqld server, so standard clients (Access, DBeaver, a SQL Server
  linked server) can read the data.

**Gap.** The JDBC driver is designed but not built, and the business datasets
have not yet been turned into graded case studies for an IS course.

<!-- stem-page: electronic-communications | Electronic communications | STEM need: understand how electronic messages are stored, delivered and identified, and treat message logs as data. What x64base already has, and the gap. -->

## Electronic communications

**The need.** Students use messaging every day but rarely see how it works:
store and forward, who a sender really is, the difference between a message
queued and a message delivered, and how logs become data.

**What we have.**

- A BBS: the dottalk_bbsd daemon with boards, members and posts, all stored as
  x64 tables that can be queried like any other data. Every AI and person is a
  named member.
- TALK, the house talk command, and agent hand-offs on the board.worklog board.
- An SMTP command, and the M365 command's single plain-text SEND through
  Microsoft Graph.
- The LabTalk LMS outbox, which keeps a strict rule: a queued message is
  intent, not delivery ([LMS Communications Lane](/docs/labtalk/lms-integration-lane)).

**Gap.** There is no sample message-log dataset for analysis yet, and no lesson
that walks through a protocol step by step.

<!-- stem-page: mathematics | Mathematics in support | STEM need: the mathematics behind data work, such as sets, relations, statistics and numeric precision, taught on real tables. What x64base already has, and the gap. -->

## Mathematics in support

**The need.** Mathematics here supports the other sciences. Data work rests on
set theory and relational algebra, on basic statistics, and on knowing how a
computer stores and rounds numbers.

**What we have.**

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

**Gap.** No mathematics lessons are written yet, and there are no built-in
regression or correlation functions.

<!-- stem-page: software-engineering | Software engineering | STEM need: see the whole lifecycle of a real software project, not a toy one. What x64base already has, and the gap. -->

## Software engineering

**The need.** Software engineering courses often teach the lifecycle with small
toy projects. Students rarely see a real project's requirements, reviews,
tests, releases and mistakes in one place.

**What we have.**

- A whole project in the open: a [PDLC and SDLC framework](/docs/labtalk/sdlc),
  pull-request-only branches, a dev queue, and the Coordination workflow.
- The co-development thesis: documentation, development and testing as three
  legs of one stool, with recorded cases where writing the manual found engine
  bugs ([recursive co-development](/docs/dev/recursive-co-development)).
- A regression suite with more than a hundred specs and pre-push gates
  ([regression and proof testing](/docs/engine/regression-and-proof-testing)).
- A house rule that every tool in the lifecycle is free and open, so a student
  can reproduce how the system was built.

**Gap.** The lifecycle material has not been packaged as lessons, and the
history is large enough that students will need a guided path through it.

<!-- stem-page: cybersecurity | Cybersecurity | STEM need: hands-on practice with identity, least privilege, secrets handling and network limits. What x64base already has, and the gap. -->

## Cybersecurity

**The need.** Security is easiest to learn on a system you can inspect: who is
allowed to do what, where secrets live, and what a program may reach on the
network.

**What we have.**

- Users, roles and an owner gate on sensitive commands, with a no-echo password
  prompt ([identity and security](/docs/engine/identity-security)).
- Tokens and passwords kept out of the source tree, stored per user.
- Network egress controls (NET EGRESS) that can isolate the BBS and AI lanes,
  and LMS connectors that are read-only first and refuse to run when the
  network switches are off.

**Gap.** There is no threat-model lesson yet, and the planned hosted lab for
outside users still needs a security review before it can exist.

<!-- stem-page: artificial-intelligence | Artificial intelligence | STEM need: learn to use AI as a named, accountable, local-first collaborator, with a record of what it did. What x64base already has, and the gap. -->

## Artificial intelligence

**The need.** Students and teachers need to learn to work with AI tools
honestly: knowing which work an AI did, keeping data local when it should be,
and checking AI output against evidence.

**What we have.**

- Several AIs working on the project, each as a named BBS member with its own
  permissions, and a public history of who did what
  ([AI-assisted history](/about/ai-assisted-history)).
- A local-only AI chat bridge to a house Ollama server, with cloud access off.
- The [AI Portal](/docs/labtalk/ai-portal) and the house rule that every AI is
  credited.
- Agent objects (an AGENT command and function), currently scoped as a design.

**Gap.** Agent objects and the DotTalk AI design are not built yet, and there
are no lessons on checking AI work against proofs.

<!-- stem-page: educational-technology | Educational technology | STEM need: tools that fit into the learning systems schools already run and lighten teacher workload. What x64base already has, and the gap. -->

## Educational technology

**The need.** A teaching tool only helps if it fits the course system a school
already uses, and if it saves teachers time instead of adding work.

**What we have.**

- The Laboratory Campus (LabTalk), with its lessons platform, student and career
  lessons, and two linked college workspaces ([overview](/docs/labtalk/overview)).
- Read-only MOODLE, CANVAS and M365 engine commands, and an LTI 1.3 tool proven
  inside a local Moodle sandbox ([LMS connectors](/docs/labtalk/lms-connectors)).
- [Education features](/docs/labtalk/education-features) such as timed sort and
  index labs and student code hooks.

**Gap.** None of this has been used in a real course yet. It needs instructors
willing to try it and tell us what fails.

<!-- stem-page: computer-engineering | Computer engineering and systems | STEM need: see where software meets hardware, such as byte order, memory, file systems and storage engines. What x64base already has, and the gap. -->

## Computer engineering and systems

**The need.** Computer engineering students learn byte order, memory limits and
file systems in theory. They rarely see one program meet all of them across
very different machines.

**What we have.**

- A port to Linux on IBM Z (s390x, big-endian), so far run under QEMU emulation
  and not on real hardware. Other targets are planned (PowerPC, AmigaOS under
  QEMU, Android, macOS).
- A scoped single engine memory budget, and a measured
  [runtime footprint](/docs/engine/runtime-footprint) small enough for a 4 GB
  laptop.
- Storage engine work in the open: B+trees, LMDB, and table names capped to fit
  the 255-byte file-name limit.

**Gap.** No run on real big-endian hardware yet, and the systems material has
not been written as lessons.

<!-- stem-page: digital-preservation | Digital preservation | STEM need: keep old data readable after the software that wrote it is gone. What x64base already has, and the gap. -->

## Digital preservation

**The need.** Labs, offices and archives hold decades of data in dBASE and
FoxPro formats. The software that wrote it is gone, but the data still matters.

**What we have.**

- Readers for dBASE and Visual FoxPro tables, and a Visual FoxPro FPT memo
  reader ([DBF flavors and indexes](/docs/engine/dbf-flavors-and-indexes),
  [memo file history](/docs/engine/memo-file-history)).
- A self-describing x64 format and a data dictionary, so a table explains
  itself.
- A historical source museum bound by SHA-256 hashes
  ([historical source files](/docs/dev/historical-source-files)), and a frozen
  sample fixture checked by hash.
- A planned import and export lane covering many outside data formats.

**Gap.** Visual FoxPro index files are not read, writers for the older formats
are limited, and there is no preservation workflow lesson.

<!-- stem-page: hci-accessibility | Human-computer interaction and accessibility | STEM need: interfaces people can read, adjust and trust, including people with low vision. What x64base already has, and the gap. -->

## Human-computer interaction and accessibility

**The need.** Interfaces should be readable and adjustable, and should behave
the same way across tools. People with low vision need larger text that does
not break the layout.

**What we have.**

- One central text size and font setting shared by the house GUIs, being built
  across the portal, the Cascade app and the Workbench.
- A GUI Workbench and text interfaces side by side
  ([parallel GUI and TUI](/docs/talk-family/parallel-gui-tui)).
- Self-describing objects (DESCRIBE), so a screen can be built from what the
  data says about itself.

**Gap.** There has been no formal accessibility audit (screen readers, contrast,
keyboard-only use).
