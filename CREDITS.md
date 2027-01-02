# Credits

Contributions to x64base / DotTalk++ that shaped the system without appearing in `git log`.

This file exists for a specific reason. The project's agency model
(`docs/ai-friendly/AGENCY_MODEL_V1.md`) draws a hard line: **influence is not authority.** Someone can
originate an idea that changes the system's direction without ever holding a member row, a token, or
a commit bit. Git records the committer. It has no field for the person whose idea it was.

`labtalk/registries/ai_runs.yaml` solves that for AI partners with its
`planned_by` / `authored_by` / `owner` / `committer` split. This file does the same for people.
Recording influence honestly costs nothing and keeps the record true.

---

## Maintainer / owner

**Derald Grimwood** (`member.derald`) -- architect, designer, owner and maintainer; sole committer. Authority for every change
in this repository rests here. The conversational surface of the system (the AI-BBS lane, AIF-052..057:
`BBS CHAT`, The Lounge, the guestbook, and ultimately `board.worklog`) is Derald's idea and work.

## Contributors

**Nathaniel A. Strickland** -- contributed to the **Ollama server** and **GPTbase**.

Nathaniel A. Strickland's contributions to the Ollama server and GPTbase informed the project's
local-inference and hosted knowledge-bundle directions. Their effect on the architecture is larger
than their footprint suggests: the isolated local model is what makes `CHAT` answerable while
`host.network.egress` stays blocked -- the AFB egress-isolation property the BBS lane depends on (verified revocable egress
isolation, not an air-gap) -- and
GPTbase established the "ask the project expert" front-end pattern. Both are documented in
`docs/ai-friendly/AI_ROLES_TAXONOMY_V1.md`, where they are named as distinct roles precisely because
neither is an agent. Nathaniel A. Strickland is also a permanent beta tester on the x64base BBS.

**Nathaniel L. "Nate" Grimwood** -- inspired the **SelfDoc / MDO concept**.

The idea that the source should document itself: `@dottalk.usage` / `@dottalk.contract` SelfDoc
contracts in the code, harvested and organized (MDO) into the manuals and the website, so the
documentation is built from the same tree it describes. Also gave advice and guidance on AI use
during the LabTalk/x64base work, and is a permanent beta tester on the x64base BBS.

**Nathaniel L. Grimwood's oldest son** -- used the other phone in the voice chat between two
phones' AIs that inspired the SelfDoc / MDO concept.

---

## Software we build on

**Ollama** (MIT license, `github.com/ollama/ollama`) -- the local model server behind `CHAT`.

Ollama is what lets the house run a language model on Grimwood with nothing leaving the machine:
`dottalk_bbsd` sends `CHAT` prompts to a loopback Ollama server, and the house keeps Ollama's cloud
features switched off. Its inference runs on **ggml / llama.cpp** (MIT), which is credited with it.
Each model the house pulls carries its own license and is credited in the model roster when it is
added. Lane: AIF-187 (`docs/maintenance/X64BASE_OLLAMA_EXPANSION_SCOPING_V1.md`).

The models the house runs or has measured, each under its own open license (roster:
`dottalkpp/data/scripts/metadata/SYSMODEL_IMPORT_v1.csv`):

- **Qwen3** and **Qwen3-Coder** by the Qwen team (Alibaba Cloud), Apache-2.0. `qwen3:8b` is the
  default model for `CHAT` and `TALK`, and `qwen3-coder:30b` is the deep tier (owner, 2026-12-21).
  **Qwen2.5-Coder**, also Apache-2.0, was the `CHAT` default before that.
- **MiMo-V2.6** by Xiaomi MiMo, MIT. Measured as a default-tier candidate on 2026-12-21.
- **Inkling 2 Mini** by Thinking Machines, Apache-2.0. Measured on 2026-12-21; it does not run yet
  on the house's Ollama version.
- **nomic-embed-text** by Nomic AI, Apache-2.0, the embedding model for local RAG; and
  **Mistral 7B** by Mistral AI, Apache-2.0, kept for the benchmark and the lab.

Measurements: `docs/maintenance/X64BASE_HOUSE_MODEL_SHORTLIST_2026-12_V1.md`.

**Moodle** (GPL-3.0, Moodle HQ and contributors, `github.com/moodle/moodle`) and **moodle-docker**
(GPL-3.0, `github.com/moodlehq/moodle-docker`) -- the LMS behind `MOODLE` and the local test site it
is proven against (`labtalk/lti/sandbox/moodle_sandbox.sh`), which is also the LTI 1.3 test platform.
Lanes: AIF-197, AIF-194.

**canvas-lms** (AGPL-3.0, Instructure, Inc. and contributors, `github.com/instructure/canvas-lms`) --
the LMS behind `CANVAS`. The house runs Instructure's published image as a local test site
(`labtalk/canvas/sandbox/canvas_sandbox.sh`) and only calls its REST API; no canvas-lms code is
copied into the tree. Hosted Canvas is Instructure's own service. Canvas is a trademark of
Instructure, Inc.; Moodle is a trademark of Moodle Pty Ltd; x64base is not affiliated with either.
Lane: AIF-198 (`docs/maintenance/CANVAS_COMMAND_SCOPING_V1.md`).

**OAuth 2.0 for native apps** -- `CANVAS LOGIN` follows three IETF standards: RFC 6749 (The OAuth 2.0
Authorization Framework, D. Hardt, ed.), RFC 7636 (Proof Key for Code Exchange, N. Sakimura, J. Bradley,
N. Agarwal) and RFC 8252 (OAuth 2.0 for Native Apps, W. Denniss, J. Bradley): the browser signs in, the
answer comes back to a one-shot listener on 127.0.0.1, and PKCE ties the code to the program that asked.
The sandbox consent helper (`labtalk/canvas/sandbox/sandbox_consent.js`) drives a browser with
**Playwright** (Apache-2.0, Microsoft, `github.com/microsoft/playwright`). Lane: AIF-198 C4.

**Next.js** (MIT, Vercel and contributors, `github.com/vercel/next.js`) and **React** (MIT, Meta and
contributors, `github.com/facebook/react`) -- the house apps' web page (`gui/web`). npm fetches them;
no code of theirs is copied into the tree. Its menu follows the menu bar pattern of the **ARIA
Authoring Practices Guide** (W3C). Lane: AIF-201.

**DBF code pages** (DQ-0243). The byte tables follow the **Unicode Consortium** mapping files, the
header byte list follows Microsoft's Visual FoxPro documentation, and the `.cpg` file beside a table
is the **ESRI** shapefile convention as **GDAL** (MIT) reads it. No code was copied.

**How regions write dates and numbers** (AIF-120). The rows of `dottalkpp/data/apps/HOUSE_Regions.csv`
are taken from the **Unicode Common Locale Data Repository** (CLDR 48, `cldr.unicode.org`), as Node.js
carries it: Copyright (c) 2004-2025 Unicode, Inc., under the **Unicode License v3**. Its notice goes with
the data: `dottalkpp/data/apps/HOUSE_Regions-LICENSE.txt`. The regions' names in the other languages, in
`dottalkpp/data/messaging/app_messages.csv`, are from the same place. The names of the date formats and the picture code `@D` are
Visual FoxPro's.

**ODBC** -- the Open Database Connectivity API (Microsoft, after the SQL Access Group's Call Level
Interface, later ISO/IEC 9075-3 SQL/CLI). The `ODBC` command reads other databases through a driver
manager: the **Microsoft ODBC Driver Manager** (`odbc32`, part of Windows) on Windows and **unixODBC**
(LGPL-2.1, Peter Harvey, Nick Gorham and contributors, `www.unixodbc.org`, linked dynamically, never
copied) elsewhere. Drivers it is tested with are used, not shipped: the **SQLite ODBC driver** by
Christian Werner (BSD-style license, `www.ch-werner.de/sqliteodbc`), the **Microsoft Access Database
Engine** and **Microsoft ODBC Driver for SQL Server**. The test data is **Chinook** by Luis Rocha (MIT,
`github.com/lerocha/chinook-database`). In the other direction, **Power BI Desktop** (Microsoft) read x64base
tables through the x64base ODBC driver on 2026-12-30; it is used as a client, not shipped (`docs/manuals/user/odbc.md`,
"Clients measured"). Lane: AIF-205 (`docs/maintenance/X64BASE_ODBC_CLIENT_SCOPING_V1.md`).

**In the download itself** -- **LMDB** (OpenLDAP Public License 2.8, Howard Chu, Symas Corp., after Martin
Hedenfalk's btree code), **libsodium** (ISC, Frank Denis), **SQLite** (public domain, D. Richard Hipp and team),
**JSON for Modern C++** (MIT, Niels Lohmann), **Turbo Vision** (Borland's public source, in the MIT-licensed modern port by
magiblot) and **wxWidgets** (wxWindows Library Licence, Julian Smart, Robert Roebling and the wxWidgets team) with the image, text and
compression libraries it uses. The package carries each one's own license in `licenses/`, listed in
`THIRD_PARTY_NOTICES.txt` (`tools/packaging/package_licenses.py`; the list is `config/package/outside_pieces.csv`).

**DuckDB** (MIT, Stichting DuckDB Foundation and contributors, `github.com/duckdb/duckdb`, `duckdb.org`) --
the analytical database behind the optional `DUCKDB` command, and the independent check on `SQLSEL` in the
benchmark recipes and the Northwind conformance suite. Its C header is in the tree unmodified apart from line
endings (`third_party/duckdb/`, with the licence); the library is a separate download that is never changed.

**Model Context Protocol** (open specification, `modelcontextprotocol.io`; introduced by Anthropic in 2024 and
now developed in the open) -- the protocol the local x64base MCP server speaks so AI clients on Grimwood
(Claude desktop, Codex, Grok Build) can read and post on the BBS as their own members
(`tools/ai_plugins/mcp_server/`). The server implements the specification directly with the Python
standard library; no MCP SDK code is copied. Lane: AIF-183 (`docs/maintenance/X64BASE_MCP_SERVER_V1.md`).

**ccache** (GPL-3.0, Andrew Tridgell, Joel Rosdahl and contributors, `github.com/ccache/ccache`) --
keeps compiled files between the GitHub builds, so a small change compiles only what it touches. Used
by the build jobs only; none of it is in the product. Lane: AIF-191.

**restic** (BSD 2-Clause, Alexander Neumann and contributors, `github.com/restic/restic`, `restic.net`) --
the backup program behind the hourly versioned copies (`tools/backup_tools/versioned_backup.py`). It is used,
not shipped: installed with `winget install restic.restic`, and no code of it is in the tree.

**Mermaid** (MIT, Knut Sveidqvist and contributors, `github.com/mermaid-js/mermaid`) and
**mermaid-cli** (MIT, `github.com/mermaid-js/mermaid-cli`) -- the free diagram tool behind the house's
`.mmd` diagram sources. Every diagram in the manual and on the site is written as text and rendered by
the one pinned renderer in x64base-site (`diagrams/manifest.json`), because the house builds with the
tools it teaches with and students can reproduce every figure. The attachment matrix
(`docs/manuals/assets/diagrams/diagram_attachment_matrix_v1.csv`) lists each source. The systems
storyboard deck (`labtalk/diagrams/systems_storyboard/`, DQ-0140) was rebuilt in Mermaid from Derald's
May 2026 storyboard deck, whose images were generated with ChatGPT (OpenAI).

**Wikipedia** -- Wikipedia contributors, "Science, technology, engineering, and mathematics"
(CC BY-SA 4.0, `en.wikipedia.org/wiki/Science,_technology,_engineering,_and_mathematics`). The STEM
chapter (`labtalk/stem/LABTALK_STEM_NEEDS_V1.md`, manual part `art-stem`) and the site's STEM pages
derived from it paraphrase the article's working definition of STEM; no text is copied (2026-12-19).

**"The C Toolbox" by William Hunt** -- the book behind the index in Derald's original 1993 C program.

All three preserved copies of `XBINDEX.C` (the 1993 xBase, the XDLL and the 1995 xBase2) carry the
comment `book code - "The C Toolbox" by William Hunt`. The comment does not say where the book code
ends, and which edition was used is not known. The files are in the site's historical source browser. That index is not part of today's engine.

This entry replaces one that credited `include/xindex/bptree.hpp` to an open-source B+tree library
from about 1992. That was the owner's recollection, given as unsure on 2026-12-13. No trace of such a
library was found in git or in the older source checked on Grimwood, and on 2026-12-23 the owner
agreed that the memory could have been of Hunt's book. `bptree.hpp` first appears in git on 2025-08-16
(`06ba79e93`) with no source named, and it was mostly rewritten from 2026-12-13 (`55a1e4889`).

## Techniques we borrow

**Rushmore, by the Fox Software development team led by Dr. David Fulton** -- the technique behind
**Rangefinder**, x64base's index-assisted selection.

Rushmore is the query optimization technique of FoxPro 2.0 (Fox Software, Perrysburg, Ohio,
announced May 20, 1991). Dave Fulton and Eric Christensen designed it, and Christensen implemented
it. Microsoft acquired Fox Software in 1992 and carried Rushmore into Visual FoxPro. Rangefinder
borrows the idea (match each FOR/WHERE condition to an index, combine the row sets, read only the
rows that survive, and report how a command was optimized); no Fox or Microsoft code or text is
used, and "Rushmore" is used only to name the technique. The Rushmore name is usually said to come
from the Mount Rushmore climax of Alfred Hitchcock's *North by Northwest* (1959), as the story is
told. Lane docs: `docs/maintenance/lanes/rushmore_style_selection/` (name rationale:
`ENGINE_NAME_RATIONALE_V1.md`).

**xTuple PostBooks, by OpenMFG LLC, d/b/a xTuple, and its contributors** -- the design behind the
accounting periods and posting in **Cascade**, x64base's ERP system.

PostBooks is the free and open source edition of xTuple ERP: a complete ERP, with accounting, sales,
purchasing, inventory and manufacturing, written in C++ with Qt over PostgreSQL, with its business
rules kept in the database where every program meets the same ones. It was given away in full source
for years, and it is one of the best places there is to read how a real ERP is put together. We are
grateful to everyone who built it and published it.

Cascade's general ledger learned these ideas from it:

- an accounting period is a record of its own, and a closed one refuses a posting;
- every module posts through one routine, which takes a whole set of lines at once;
- that routine checks that the set balances before it writes a line (PostBooks books a difference to a
  discrepancy account; Cascade refuses the entry);
- a posted entry can be undone by posting its opposite.

The ideas are xTuple's; the mistakes in our version are ours. No PostBooks code or text is copied or
translated: it is under the Common Public Attribution License 1.0, and Cascade's routines are written
new in DotScript (`dottalkpp/data/systems/cascade_erp/scripts/cascade_erp_gl.dts`). xTuple and PostBooks
are names of their owners; x64base is not affiliated with them. Owner, 2026-12-31: "we credit xtuple
profusely". Lane: AIF-105.

**Apache OFBiz, by the Apache Software Foundation and its contributors** (Apache License 2.0, `ofbiz.apache.org`) -- ideas
in the purchasing, the material management and the returns of **Cascade**, x64base's ERP system.

OFBiz is a complete open source ERP whose data model is published for anyone to read and learn from. Cascade learned five ideas from it:

- a table says which account a kind of posting uses, so no step has an account number of its own;
- goods that came in wait in an account of their own until the vendor's invoice comes, so what we owe is only what was invoiced;
- a movement of stock names its lot and its place, and every difference in stock has a reason;
- a return names the line of the order it was sold on, so its price is known;
- a payment is one thing and what it pays is another, so one payment can go to several invoices, and some of it can wait.

No OFBiz code or data is copied. Cascade's rules are written new (`cascade_purchasing.py`, `cascade_places.py`, `cascade_materials.py`, `cascade_returns.py` and `cascade_payments.py` in `dottalkpp/data/systems/cascade_erp/scripts`).
Apache OFBiz is a trademark of the Apache Software Foundation; x64base is not affiliated with it. Lane: AIF-105.

---

## How to read this file

Being credited here is **not** a grant of authority. None of these contributions carry a member row,
a permission set, or commit rights, and this file does not create them. It records *whose thinking is
in the system* -- which the agency model treats as a real and separate thing from *who may act on it*.

Additions are an owner action. If your work is in here and unlisted, that is an omission worth
fixing, not a slight.

Owner: `member.derald`. Lane: AIF-060 (agency model).
