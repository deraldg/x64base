# x64base JDBC Driver License Exception -- Draft V1 (ruling J-n)

Date: 2026-12-12 (Pacific). Status: **Sub-rulings N-a..N-e APPROVED by Derald
2026-12-12 1:28 PM PT, all as recommended. Not legal advice. Nothing here is in force
yet:** per N-d the exception takes effect at the first published driver build (J2), after
a lawyer's read (section 6). `LICENSING.md` is NOT changed by this document.
Lane AIF-196. Parent: `docs/maintenance/X64BASE_JDBC_DRIVER_SCOPING_V1.md` section 12 and
ruling J-n (APPROVED 2026-12-12: driver jar GPLv3 plus a FOSS exception; server plain
GPLv3). Author: Claude, requested by Derald, who named J-n a focus item.

---

## 1. What J-n decided, in plain words

- The engine, the CLI, the ODBC driver and the coming server `x64base_sqld` stay under
  the project's GPLv3, with a commercial license available on request (`LICENSING.md`,
  decided 2026-08-08).
- The JDBC driver jar (`bindings/jdbc`) is also GPLv3, **plus one added permission**: other
  free and open-source programs may ship the jar inside themselves even when their own
  license is not the GPL (Apache 2.0, MIT, BSD, EPL, MPL, LGPL, AGPL ...).
- A **closed-source** product that wants to ship the jar still needs the commercial
  license. That keeps the income door in `LICENSING.md` open.

Why the jar needs this and the engine does not: nobody "links" the engine into their
program; they run it. A driver jar is loaded *into* someone else's program, and that is
exactly where the GPL's reach is strongest and least predictable.

## 2. Who this helps (worked cases)

| Case | Plain GPLv3 jar | GPLv3 + FOSS exception |
| --- | --- | --- |
| A student's own Java program, kept private | fine | fine |
| A student publishes their program under MIT on GitHub, with our jar | must license the whole program as GPL | fine |
| DBeaver Community (Apache 2.0) bundles our jar in its driver list | cannot | fine |
| SQuirreL SQL (LGPL) bundles it | unclear, likely cannot | fine |
| Metabase (AGPL) bundles it | fine (AGPL and GPLv3 are combinable by their own terms) | fine |
| A company ships a closed BI product with our jar inside | cannot without commercial license | **still cannot** without commercial license |
| A company's staff download our jar themselves and point a closed tool at it | not distribution by the company; lawyer question (section 6, L3) | same |
| Someone forks the driver | fork stays GPLv3 (+ exception if they keep it) | same |

## 3. Options for the text

| # | Option | For | Against | Verdict |
| --- | --- | --- | --- | --- |
| T1 | **Adopt the Universal FOSS Exception, Version 1.0** by reference. It is on the SPDX exception list as `Universal-FOSS-exception-1.0`; MySQL Connector/J uses it with GPLv2. | A recognized, already-reviewed text; SPDX tooling, Maven Central, distro packagers and license scanners already know it; no home-made legal wording. | Written by Oracle for GPLv2 products; a lawyer should confirm it reads cleanly with GPLv3 and confirm the terms on reusing the text itself (the SPDX page states no reuse grant). | **RECOMMENDED (gold).** |
| T2 | Write our own "x64base JDBC FOSS Exception" | Fits our words exactly. | Home-made legal text is the riskiest kind; scanners flag it as unknown; needs a lawyer to write, not just read. | Fallback only if T1's reuse terms or GPLv3 fit fail the lawyer's read. |
| T3 | GPLv3 with the Classpath Exception (the OpenJDK model) | Well known. | Lets **any** program, closed ones included, link and ship the jar: closes the commercial door J-n meant to keep. | Rejected. |
| T4 | LGPL-3.0 for the jar only | Simple, well known (MariaDB Connector/J, Jaybird). | A second license in one codebase, which `LICENSING.md` says not to do; also allows closed bundling. | Rejected. |
| T5 | Apache 2.0 or BSD for the jar | Maximum reach (PgJDBC). | Same objections as T4, more so. | Rejected. |

The Universal FOSS Exception in summary (from the SPDX listing, checked 2026-12-12): it
is an additional permission on top of the software's license. "Other FOSS" means
software shipped with full source under an OSI-approved or FSF-free license. It allows
copying the software's interfaces into Other FOSS, and Other FOSS's interfaces into the
software, and linking and distributing the two together with each part under its own
license. It grants nothing for non-FOSS software and no right to distribute the software
itself on other terms.

## 4. Where the exception applies (and where it does not)

- **Applies:** everything under `bindings/jdbc/` that ends up in the published jar, and
  the jar itself.
- **Does not apply:** the engine, `x64base_sqld`, the ODBC driver, tools, docs. They stay
  plain GPLv3. A FOSS program that wants to *embed the engine* still takes the GPL.
- **The protocol spec (XWP, `docs/contracts/` at J0)** is a separate question: a protocol
  is a set of rules, and others may want to write clients in Python, Go or C#. Sub-ruling
  N-c proposes licensing the spec text under CC BY 4.0 so anyone can implement it under
  any license, with credit. Our own Java driver stays as above.

## 5. Proposed text (NOT applied)

### 5.1 Paragraph for `LICENSING.md`, section "What each license covers"

> **JDBC driver exception.** The x64base JDBC driver (the files under `bindings/jdbc/`
> and the driver jar built from them) is licensed under the GNU GPL v3
> [version wording per N-b] **with the Universal FOSS Exception, Version 1.0** as an
> additional permission. In short: free and open-source programs under any
> OSI-approved or FSF-free license may include and distribute the driver jar with
> their own code under their own license. The exception gives nothing to closed-source
> products; to ship the driver inside one, use the commercial license. The engine, the
> SQL server `x64base_sqld`, the ODBC driver and everything else in this repository are
> under the GNU GPL v3 without this exception. This is an added permission on one
> component, not a separate license for a subsystem.

### 5.2 File header for each Java source under `bindings/jdbc/`

    // SPDX-License-Identifier: GPL-3.0-only WITH Universal-FOSS-exception-1.0
    // Copyright (C) 2026 Derald R Grimwood Jr.
    // Part of the x64base JDBC driver. Commercial licensing: see LICENSING.md.

(`GPL-3.0-or-later` in place of `GPL-3.0-only` if N-b says so.)

### 5.3 Jar and build metadata

- `META-INF/LICENSE` = the GPLv3 text (`COPYING`) plus a file
  `META-INF/LICENSE-EXCEPTION` holding the exception text, copied byte for byte from
  its official source once the lawyer has cleared reuse.
- `META-INF/NOTICE` = copyright line, "commercial license available", pointer to the
  source repository (the GPL's source offer).
- Maven `pom.xml` `<licenses>`: name `GPL-3.0-only WITH Universal-FOSS-exception-1.0`,
  URL to the repository's `LICENSING.md` section.
- The jar never bundles third-party code (driver has no dependencies, J2), so no other
  notices are needed. JUnit and Maven are build tools only and are not shipped.

## 6. Questions for the lawyer (keep the list short)

- **L1.** Does the Universal FOSS Exception 1.0 work cleanly as an additional permission
  under GPLv3 section 7? (It was written for GPLv2 products.)
- **L2.** May we reuse the exception text verbatim, and with what attribution? If not,
  what is the minimum change for our own version (T2)?
- **L3.** A closed tool whose user downloads our jar separately and points the tool at
  it: is anything required of the tool's vendor? (Our position stays "if you ship it,
  you need the commercial license.")
- **L4.** Our network protocol: is licensing the spec text under CC BY 4.0 (N-c)
  enough for third parties to write clean-room clients under any license?
- **L5.** Contributor License Agreement: `LICENSING.md` already says outside
  contributions need a CLA. The driver is the component most likely to attract outside
  pull requests (and AI coding agents such as GitHub Copilot open PRs under the owner's
  account today). Confirm that AI-authored commits under the owner's account need no
  CLA, and that human contributors to the driver do.

## 7. Sub-rulings (APPROVED 2026-12-12 1:28 PM PT, all as recommended)

| # | Question | Recommendation |
| --- | --- | --- |
| N-a | Which exception text | **T1, the Universal FOSS Exception 1.0 by reference**, T2 only if the lawyer says so. |
| N-b | GPL version wording for the jar | **Match the project.** `LICENSE`/`COPYING` hold the GPLv3 text and `LICENSING.md` says "GPL-3.0" without "only" or "or later". Recommend deciding this once for the whole project (`GPL-3.0-only` keeps control with the owner, which suits dual licensing), then using the same identifier on the jar. |
| N-c | License for the XWP protocol spec text | **CC BY 4.0**, so anyone can implement a client under any license with credit. |
| N-d | When the exception takes effect | **At the first published driver build (J2)**, after the lawyer's read. Until then the code lives in the GPLv3 tree like everything else. |
| N-e | Where the decision is recorded | **`LICENSING.md` (5.1), the per-file SPDX header (5.2), jar metadata (5.3)**, and the public `/licensing` site page at the next site review. |

## 8. Credits

- Universal FOSS Exception, Version 1.0: Oracle; SPDX identifier
  `Universal-FOSS-exception-1.0` (SPDX Workgroup). Used as precedent by MySQL Connector/J.
- GNU GPL v3: Free Software Foundation.
- Creative Commons Attribution 4.0 (CC BY 4.0), if N-c is chosen: Creative Commons.

## References

- SPDX listing: https://spdx.org/licenses/Universal-FOSS-exception-1.0.html
- Oracle's copy: https://oss.oracle.com/licenses/universal-foss-exception
- `LICENSING.md` (decided 2026-08-08), `LICENSE`, `COPYING`.
- `docs/maintenance/X64BASE_JDBC_DRIVER_SCOPING_V1.md` section 12, ruling J-n.

## NOT CLAIMED

No license file changed. No legal review done. The exception text itself is not copied
into the tree; that waits for L2.
