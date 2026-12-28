import Image from "next/image";
import Link from "@/components/StaticLink";
import { homeCards } from "@/lib/home-cards";
import {
  ArrowRight,
  BarChart3,
  Boxes,
  Database,
  Download,
  LayoutPanelTop,
  FileCode2,
  GitBranch,
  Plug,
  GraduationCap,
  Layers,
  MessagesSquare,
  ScrollText,
  TerminalSquare
} from "lucide-react";

const proofPoints = [
  { label: "Project mode", value: "Co-development", href: "/docs/dev/recursive-co-development" },
  { label: "Runtime", value: "DotTalk++" },
  { label: "SDLC", value: "Proof-gated", href: "/docs/dottalk/sdlc" },
  { label: "Campus", value: "Configurable + proof-aware", href: "/docs/labtalk/sdlc" },
  { label: "Docs flush", value: "9/9 gates", href: "/docs/dev/documentation-progress" }
];

// The ten challenge categories moved to app/challenge/page.tsx, which now OWNS
// them (owner ruling 2026-08-13). Nothing on this subject lives on the cover
// beyond the single button in the notice strip.

// Each card carries a maturity note plus a pointer to where its CURRENT state
// actually lives (evidence gallery, docs progress, curriculum) -- labels stay
// stable, state stays behind a maintained pointer (no perishable claims here).
const ecosystem = [
  {
    title: "x64base Engine",
    href: "/products/x64base-engine",
    desc: "DBF-style runtime, x64-family table work, indexes, memos, work areas, and validation.",
    state: { label: "active beta / proof-gated", stateIn: "runtime evidence", href: "/docs/labtalk/runtime-evidence" },
    icon: Database
  },
  {
    title: "DotTalk++",
    href: "/products/dottalk",
    desc: "A readable command language for teaching, inspection, and scripted workflows.",
    state: { label: "active beta / proof-gated", stateIn: "docs progress", href: "/docs/dev/documentation-progress" },
    icon: TerminalSquare
  },
  {
    title: "DotScript",
    href: "/products/dotscript",
    desc: "The script language product for repeatable command files, loops, variables, comments, and automation.",
    state: { label: "active beta", stateIn: "language guide", href: "/docs/dottalk/dotscript-language-guide" },
    icon: ScrollText
  },
  {
    title: "TupTalk",
    href: "/products/tuptalk",
    desc: "Tuple-centered tools for row inspection, export, validation, and record movement.",
    state: { label: "active beta", stateIn: "runtime evidence", href: "/docs/labtalk/runtime-evidence" },
    icon: Boxes
  },
  {
    title: "RelTalk",
    href: "/products/reltalk",
    desc: "Declared relation graphs, traversal, and joins. REL JOIN walks a parent and its children into one tuple per combination, with a scan limit that reports when it truncates. Separately, on a 34-table ERP schema, SET RELATION navigation and SQLsel answered the same question across 58 foreign-key relations and agreed down to the record.",
    state: { label: "joins runtime-proven; alpha", stateIn: "runtime evidence", href: "/docs/labtalk/runtime-evidence" },
    icon: GitBranch
  },
  {
    title: "SQLsel",
    href: "/products/sqlsel",
    desc: "The house SQL over open work areas: the full join family, set operations, grouping and aggregates, subqueries, standard SQL NULL logic, typed date arithmetic, and transactional INSERT, UPDATE and DELETE that can commit several tables as one decision. Every shipped operator is verified against a SQLite oracle, the joins assert their access path separately from their answer, and the same core runs behind the ODBC driver.",
    state: { label: "the relational algebra ships; validators assert the access path, not just the answer", stateIn: "runtime evidence", href: "/docs/labtalk/runtime-evidence" },
    icon: BarChart3
  },
  {
    title: "ODBC and JDBC Drivers",
    href: "/products/odbc",
    desc: "Other programs use x64base tables through two standard doors. ODBC: Excel, Access, LibreOffice Base and .NET read and write, read-only unless the connection asks for ACCESS=READWRITE. JDBC: Java programs connect through the x64base SQL server and run read-only queries. One regression test asks both drivers and the command line the same questions and compares every answer.",
    state: { label: "ODBC: pre-release for Windows and Linux, no installer. JDBC: experimental, read-only, built from source", stateIn: "the drivers page", href: "/products/odbc" },
    icon: Plug
  },
  {
    title: "Talk",
    href: "/products/talk",
    desc: "The house word for a conversation, in honor of DotTalk, and the TALK command: a local AI talk mode at the dot prompt that stays on this machine and never runs what the model says.",
    state: { label: "TALK command: experimental (AIF-192); vocabulary in review (AIF-188)", stateIn: "the talk page", href: "/products/talk" },
    icon: MessagesSquare
  },
  {
    title: "MemoTalk",
    href: "/products/memotalk",
    desc: "The memo as a byte carrier rather than a text field: notes, workspace postures, and whole databases living inside a single memo field, with a catalog table whose rows are databases.",
    state: { label: "runtime-proven; container format and catalog landed", stateIn: "runtime evidence", href: "/docs/labtalk/runtime-evidence" },
    icon: Database
  },
  {
    title: "Workspaces",
    href: "/docs/engine/workspaces",
    desc: "A named database posture -- which tables are open, where every cursor sat, which area was selected -- saved, restored, declared UNDER a parent, and carried whole inside a memo field.",
    state: { label: "nesting declared and durable; name resolution still open", stateIn: "the workspaces page", href: "/docs/engine/workspaces" },
    icon: Layers
  },
  {
    title: "Laboratory Campus / LabTalk",
    href: "/products/labtalk",
    desc: "The configurable education and collaboration campus where engine work, tools, documentation, and proof become lessons.",
    state: { label: "alpha campus; shipped lessons proof-backed (a deliberate hybrid)", stateIn: "curriculum", href: "/docs/dottalk/curriculum" },
    icon: GraduationCap
  }
];

const quickLinks = [
  { title: "Engine architecture", href: "/docs/engine/architecture" },
  { title: "Proven capabilities", href: "/docs/engine/proven-capabilities" },
  { title: "Open Engine APIs", href: "/docs/engine/api-reference" },
  { title: "Indexing rules", href: "/docs/engine/indexing-rules" },
  { title: "Pinocchio benchmarks", href: "/docs/engine/pinocchio-benchmarks" },
  { title: "DotScript language guide", href: "/docs/dottalk/dotscript-language-guide" },
  { title: "Documentation progress", href: "/docs/dev/documentation-progress" },
  { title: "Application UI DSL lane", href: "/docs/dev/application-ui-dsl-lane" },
  { title: "Developer handbook", href: "/docs/dev/developer-handbook" }
];

const siteNoticeVersion = "x64base engine: active beta / proof-gated SDLC";

const openArchitectureLanes = [
  {
    title: "Open Index API",
    text: "Indexing is not a sealed implementation detail. x64base publishes attach, rebuild, order, seek, and verification seams so CNX, CDX, LMDB, INX, and teaching-lab formats can be reasoned about as architecture.",
    href: "/docs/engine/api-reference",
    icon: Database
  },
  {
    title: "Workbench Front Ends",
    text: "GUI, TUI, and scriptable workbench surfaces are consumers of the same runtime truth. Ordering, cursor state, relations, validation, and command execution stay in DotTalk++ and the engine, not in duplicate UI logic. The schema, the command surface and the portal are documented in enough detail that UI work here is AI-EXPECTED: an agent should be able to read the specification and generate a front end without a human relaying it. That expectation is the reason the API is being opened in spec rather than left as an internal seam. Cross-language C++ and Python CRUD examples continue as the worked templates.",
    href: "/docs/dev/application-ui-dsl-lane",
    icon: LayoutPanelTop
  },
  {
    title: "Custom Commands and Functions",
    text: "Built-in commands stay centrally governed, while student and local extensions can self-register through protected extension lanes. The same pattern supports custom functions, controlled hooks, and curriculum work.",
    href: "/docs/labtalk/education-features",
    icon: TerminalSquare
  },
  {
    title: "Polling, Triggers, and Lifecycle Hooks",
    text: "Pre/post polling seams, command lifecycle observation, mutation hooks, and relation/order maintenance are treated as explicit integration boundaries. They belong to the engine contract, not to ad hoc side effects.",
    href: "/docs/labtalk/education-features",
    icon: GitBranch
  }
];

const lanes = [
  {
    title: "Build with the engine",
    text: "Start with the DBF_64 and FPT64 references, then move into APIs and index rules.",
    href: "/docs/engine/architecture",
    icon: FileCode2
  },
  {
    title: "Teach with the shell",
    text: "Use DotTalk++, DotTalk++ Workbench, Parallel GUI/TUI, Arctic TUI, and Laboratory Campus material for labs, front-end learning, command literacy, and database fundamentals.",
    href: "/docs/dottalk/curriculum",
    icon: GraduationCap
  }
];

const startPoints = [
  {
    title: "Downloads",
    text: "Source, build notes, runtime footprint, command catalog, and evidence starting points.",
    href: "/downloads",
    icon: Download
  },
  {
    title: "Cases & storyboard",
    text: "The visible doorway into campus cases, source-memory stories, and the systems storyboard deck.",
    href: "/docs/labtalk/cases-storyboard",
    icon: GraduationCap
  },
  {
    title: "Runtime footprint",
    text: "Why dottalkpp.exe is the full command/runtime host while LMDB and SQLite stay external.",
    href: "/docs/engine/runtime-footprint",
    icon: Database
  },
  {
    title: "Important documents",
    text: "SelfDoc, MDO, generated manuals, diagrams, matrices, and reviewed documentation layers.",
    href: "/docs/dev/important-documents",
    icon: ScrollText
  },
  {
    title: "Documentation progress",
    text: "Nine-gate publication status, accepted manual metadata, Pinocchio follow-up, and separate backlog missions.",
    href: "/docs/dev/documentation-progress",
    icon: BarChart3
  }
];

// Written by hand, unlike the derived cards they sit beside. Each opens a site page
// and has no developer-manual chapter, so it can't be a row in the engine tree's
// home_cards_v1.csv. If one gets a chapter, add the row and delete it here.
//   - JDBC and ODBC (owner, 2026-12-25): one shared product card in `ecosystem`
//     above, but a recent event each, here and in the News ledger.
//   - Android/ARM (owner, 2026-12-22).
const pageNotices = [
  {
    kicker: "Driver, 2026-12-25",
    title: "A JDBC driver for Java",
    text: "Java programs can connect to the x64base SQL server, run read-only queries and list tables, columns and keys. On Linux and Windows its answers match the ODBC driver and the command line, apart from 12 explained differences.",
    href: "/products/odbc#jdbc-the-java-driver",
    linkLabel: "JDBC driver"
  },
  {
    kicker: "Driver, 2026-12-24",
    title: "ODBC driver 0.3.13",
    text: "Money is worked out in exact decimals, a repeated key or a division by zero is refused instead of saved, and a quoted column name now means the column. For Windows and Linux.",
    href: "/products/odbc#new-from-0310-to-0313",
    linkLabel: "ODBC driver"
  },
  {
    kicker: "Platform",
    title: "x64base on Android and ARM",
    text: "The engine and the DotTalk++ shell run natively on a 64-bit ARM Android phone, inside Termux, and gave correct answers to all 23 queries of a TPC-H-derived check.",
    href: "/docs/engine/android-native-milestone",
    linkLabel: "Android milestone"
  }
];

export default function OldHomePage() {
  return (
    <div className="space-y-16">
      <section className="grid min-h-[620px] items-center gap-10 lg:grid-cols-[0.92fr_1.08fr]">
        <div className="max-w-2xl">
          <p className="font-mono text-xs uppercase tracking-[0.24em] text-brand">x64base</p>
          <h1 className="mt-4 text-4xl font-semibold tracking-tight text-fg md:text-5xl">
            A glass-box database engine for building and teaching data systems.
          </h1>
          <p className="mt-5 text-lg leading-8 text-muted">
            x64base is the stateful substrate of a configurable Laboratory Campus. DotTalk++ makes the
            engine executable and observable; SelfDoc and MDO turn source, HELP, metadata, contracts, and
            proof into documentation and curriculum. The goal is a glass-but-real system whose development
            can be inspected, taught, and improved from the same evidence.
          </p>
          <div className="mt-5 rounded-lg border border-border bg-card/50 p-4 text-sm leading-6 text-muted">
            <p className="font-mono text-xs uppercase tracking-[0.2em] text-brand">{siteNoticeVersion}</p>
            <p className="mt-2">
              Recent runtime proofs: two independent relational walkers agreeing over a 34-table ERP
              (2026-08-10), a database posture saved into and restored from a memo field, and a seeded
              stress harness clearing 104,044 chaotic operations against the memo store without a
              divergence (2026-08-11). Each is listed with its evidence tier on Proven Capabilities.
            </p>
            {/* The challenge's cover presence, deliberately ONE BUTTON (owner
                ruling 2026-08-13). It was a 117-line hero taking the whole
                second screen; the owner's read was that it crowded an already
                busy front page. Placed HERE rather than in the CTA row because
                this strip already names the zoo's 104,044 without linking
                anywhere -- so the button turns dead text into a door instead of
                adding a fifth button beside View products. The material itself
                lives at /challenge, which owns it. */}
            <Link
              href="/challenge"
              className="mt-3 inline-flex items-center gap-2 rounded-lg border border-brand/60 bg-bg/50 px-3 py-2 text-xs font-semibold text-fg transition hover:border-brand hover:text-brand"
            >
              From the Quantum Memo Zoo to MiniDB <ArrowRight size={14} />
            </Link>
          </div>
          <Link
            href="/docs/labtalk/runtime-evidence"
            className="mt-4 inline-flex items-center gap-2 text-sm font-semibold text-brand hover:underline"
          >
            Runtime evidence gallery
            <ArrowRight size={14} aria-hidden="true" />
          </Link>
          <div className="mt-8 flex flex-wrap gap-3">
            <Link
              href="/docs/getting-started/overview"
              className="inline-flex items-center gap-2 rounded-lg bg-brand px-4 py-2.5 text-sm font-semibold text-bg transition hover:bg-brand/80"
            >
              Start reading
              <ArrowRight size={16} aria-hidden="true" />
            </Link>
            <Link
              href="/products"
              className="inline-flex items-center gap-2 rounded-lg border border-border bg-card/70 px-4 py-2.5 text-sm font-semibold text-fg transition hover:border-brand/60"
            >
              View products
            </Link>
            <a
              href="https://github.com/deraldg/x64base"
              target="_blank"
              rel="noreferrer"
              className="inline-flex items-center gap-2 rounded-lg border border-border bg-card/70 px-4 py-2.5 text-sm font-semibold text-fg transition hover:border-brand/60"
            >
              View GitHub
            </a>
            <a
              href="https://dottalkpp.com"
              className="inline-flex items-center gap-2 rounded-lg border border-border bg-card/70 px-4 py-2.5 text-sm font-semibold text-fg transition hover:border-brand/60"
            >
              dottalkpp.com - the lean site
              <ArrowRight size={16} aria-hidden="true" />
            </a>
          </div>

          <dl className="mt-10 grid grid-cols-2 gap-3 sm:grid-cols-5">
            {proofPoints.map((item) => {
              const content = (
                <>
                  <dt className="text-xs text-muted">{item.label}</dt>
                  <dd className="mt-1 font-mono text-sm text-fg">{item.value}</dd>
                </>
              );

              return "href" in item ? (
                <Link
                  key={item.label}
                  href={item.href!}
                  className="rounded-lg border border-border bg-card/50 p-4 transition hover:border-brand/60"
                >
                  {content}
                </Link>
              ) : (
                <div key={item.label} className="rounded-lg border border-border bg-card/50 p-4">
                  {content}
                </div>
              );
            })}
          </dl>
        </div>

        <div className="relative overflow-hidden rounded-lg border border-border bg-card shadow-soft">
          <Image
            src="/x64base-hero-engine.png"
            alt="Abstract x64base database engine made from record grids, index nodes, and memo blocks"
            width={1792}
            height={1024}
            priority
            className="h-full min-h-[360px] w-full object-cover"
          />
          <div className="absolute inset-x-0 bottom-0 border-t border-border bg-bg/80 px-5 py-4 backdrop-blur">
            <div className="flex flex-wrap items-center justify-between gap-3">
              <div>
                <p className="font-mono text-xs text-brand">engine status</p>
                <p className="mt-1 text-sm text-fg">DotTalk++ CLI + DBF runtime + metadata validation</p>
              </div>
              <Link href="/docs/engine/api-reference" className="text-sm font-semibold text-brand hover:underline">
                API reference
              </Link>
            </div>
          </div>
        </div>
      </section>

      {/* New in x64base: DERIVED from the engine tree (lib/home-cards.ts), except
          pageNotices above. Do not add a card here by hand; add a row to docs/manuals/anchors/home_cards_v1.csv
          in the engine tree, give it a manual chapter, and re-derive. */}
      <section aria-labelledby="new-in-x64base" className="rounded-lg border border-border bg-card/40 p-5">
        <p className="font-mono text-xs uppercase tracking-wide text-brand">New in x64base</p>
        <h2 id="new-in-x64base" className="mt-2 text-2xl font-semibold tracking-tight">
          Recently landed, each with its chapter or page.
        </h2>
        <p className="mt-2 text-sm leading-6 text-muted">
          Each card opens its developer-manual chapter, or its page on this site. The dated record, with the commits behind
          each item, is in <Link href="/news" className="font-semibold text-brand hover:underline">News</Link>.
        </p>
        <div className="mt-5 grid gap-4 md:grid-cols-2 lg:grid-cols-3">
          {homeCards.map((card) => (
            <a
              key={card.anchor_id}
              href={card.href}
              className="group rounded-lg border border-border bg-card/70 p-5 shadow-soft transition hover:border-brand/60 hover:bg-card/90"
            >
              <p className="font-mono text-xs text-muted">{card.kicker}</p>
              <h3 className="mt-2 text-lg font-semibold tracking-tight">{card.title}</h3>
              <p className="mt-2 text-sm leading-6 text-muted">{card.summary}</p>
              <span className="mt-4 inline-flex items-center gap-2 text-sm font-semibold text-brand">
                {card.chapter} in the developer manual <ArrowRight size={14} aria-hidden="true" />
              </span>
            </a>
          ))}
          {pageNotices.map((notice) => (
            <Link
              key={notice.href}
              href={notice.href}
              className="group rounded-lg border border-border bg-card/70 p-5 shadow-soft transition hover:border-brand/60 hover:bg-card/90"
            >
              <p className="font-mono text-xs text-muted">{notice.kicker}</p>
              <h3 className="mt-2 text-lg font-semibold tracking-tight">{notice.title}</h3>
              <p className="mt-2 text-sm leading-6 text-muted">{notice.text}</p>
              <span className="mt-4 inline-flex items-center gap-2 text-sm font-semibold text-brand">
                {notice.linkLabel} <ArrowRight size={14} aria-hidden="true" />
              </span>
            </Link>
          ))}
        </div>
      </section>
      <section className="grid gap-4 md:grid-cols-2 lg:grid-cols-4">
        {ecosystem.map((item) => {
          const Icon = item.icon;
          return (
            <Link
              key={item.href}
              href={item.href!}
              className="group rounded-lg border border-border bg-card/70 p-5 shadow-soft transition hover:border-brand/60 hover:bg-card/90"
            >
              <Icon className="h-5 w-5 text-brand" aria-hidden="true" />
              <h2 className="mt-4 text-lg font-semibold tracking-tight">{item.title}</h2>
              <p className="mt-2 text-sm leading-6 text-muted">{item.desc}</p>
              {item.state ? (
                <p className="mt-3 font-mono text-xs text-muted">
                  {item.state.label} · latest state in {item.state.stateIn}
                </p>
              ) : null}
              <span className="mt-4 inline-flex items-center gap-2 text-sm font-semibold text-brand">
                Open <ArrowRight size={14} aria-hidden="true" />
              </span>
            </Link>
          );
        })}
      </section>

      <section className="rounded-lg border border-border bg-card/50 p-6">
        <div className="grid gap-6 lg:grid-cols-[0.88fr_1.12fr] lg:items-center">
          <div>
            <p className="font-mono text-xs uppercase tracking-[0.24em] text-brand">LMS boundary</p>
            <h2 className="mt-3 text-3xl font-semibold tracking-tight">Learning modules, without pretending to grade students.</h2>
            <p className="mt-4 leading-7 text-muted">
              LabTalk can organize lessons, cases, evidence, and local delivery messages, but it is
              not currently a full learning-management system. It does not enroll or grade students.
              A lesson module can stand alone, become an agent skill or plugin, or later connect to
              an external LMS through the reserved provider-neutral boundary.
            </p>
            <div className="mt-6 flex flex-wrap gap-3">
              <Link href="/products/labtalk" className="text-sm font-semibold text-brand hover:underline">
                LabTalk module
              </Link>
              <Link href="/docs/labtalk/lms-integration-lane" className="text-sm font-semibold text-brand hover:underline">
                Communications boundary
              </Link>
              <Link href="/lms-architecture/" className="text-sm font-semibold text-brand hover:underline">
                Architecture assessment
              </Link>
            </div>
          </div>
          <div className="grid gap-3 sm:grid-cols-3">
            {[
              ["module", "Lessons, cases, schemas, and proof can travel as a focused teaching unit."],
              ["skill", "An AI-facing package can reduce the same material to a governed capability."],
              ["plugin", "A host can add the module without turning LabTalk into the host LMS."],
            ].map(([title, text]) => (
              <div key={title} className="rounded-lg border border-border bg-bg/30 p-4">
                <div className="font-mono text-xs uppercase text-brand">{title}</div>
                <p className="mt-3 text-sm leading-6 text-fg">{text}</p>
              </div>
            ))}
          </div>
        </div>
      </section>

      <section className="rounded-lg border border-border bg-card/30 p-5">
        <div className="grid gap-5 lg:grid-cols-[0.72fr_1.28fr] lg:items-start">
          <div>
            <p className="font-mono text-xs uppercase tracking-[0.24em] text-muted">supporting architecture</p>
            <h2 className="mt-3 text-2xl font-semibold tracking-tight">Extension seams remain inspectable.</h2>
            <p className="mt-3 text-sm leading-6 text-muted">
              Architecture supports the learning module and runtime; it is not the homepage hero.
              Index backends, workbench front ends, extension commands, and lifecycle hooks remain
              visible as evidence-bearing implementation boundaries.
            </p>
          </div>
          <div className="grid gap-3 sm:grid-cols-2">
            {openArchitectureLanes.map((item) => {
              const Icon = item.icon;
              return (
                <Link
                  key={`${item.title}-${item.href}`}
                  href={item.href!}
                  className="rounded-lg border border-border bg-bg/25 p-4 transition hover:border-brand/60"
                >
                  <Icon className="h-5 w-5 text-muted" aria-hidden="true" />
                  <h3 className="mt-3 text-sm font-semibold tracking-tight text-fg">{item.title}</h3>
                  <p className="mt-2 text-xs leading-5 text-muted">{item.text}</p>
                </Link>
              );
            })}
          </div>
        </div>
      </section>

      <section className="rounded-lg border border-border bg-card/30 p-5">
        <div className="grid gap-4 md:grid-cols-[0.75fr_1.25fr] md:items-center">
          <div>
            <p className="font-mono text-xs uppercase tracking-[0.24em] text-brand">start points</p>
            <h2 className="mt-2 text-xl font-semibold tracking-tight">A practical place to begin.</h2>
            <p className="mt-2 text-sm leading-6 text-muted">
              Source, build notes, runtime evidence, and generated-documentation paths are gathered
              without turning the homepage into a release page.
            </p>
          </div>
          <div className="grid gap-3 sm:grid-cols-2 lg:grid-cols-5">
            {startPoints.map((item) => {
              const Icon = item.icon;
              return (
                <Link
                  key={item.href}
                  href={item.href!}
                  className="rounded-lg border border-border bg-bg/30 p-4 transition hover:border-brand/60"
                >
                  <Icon className="h-5 w-5 text-brand" aria-hidden="true" />
                  <div className="mt-3 text-sm font-semibold text-fg">{item.title}</div>
                  <p className="mt-1 text-xs leading-5 text-muted">{item.text}</p>
                </Link>
              );
            })}
          </div>
        </div>
      </section>

      <section className="grid gap-6 lg:grid-cols-[0.95fr_1.05fr]">
        <div>
          <p className="font-mono text-xs uppercase tracking-[0.24em] text-brand">documentation</p>
          <h2 className="mt-3 text-3xl font-semibold tracking-tight">Readable status for real implementation work.</h2>
          <p className="mt-4 leading-7 text-muted">
            The site tracks reviewed implementation truth: C++20 CMake build options, DotTalk++
            command surfaces, workspaces over DbArea objects, object-oriented memos, custom field type
            hooks, Open Index API, Open GUI API, and runtime validation work.
          </p>
        </div>
        <div className="grid gap-3 sm:grid-cols-2">
          {quickLinks.map((item) => (
            <Link
              key={item.href}
              href={item.href!}
              className="rounded-lg border border-border bg-card/50 p-4 text-sm font-semibold text-fg transition hover:border-brand/60"
            >
              {item.title}
            </Link>
          ))}
          <a
            href="https://github.com/deraldg/x64base"
            target="_blank"
            rel="noreferrer"
            className="rounded-lg border border-border bg-card/50 p-4 text-sm font-semibold text-fg transition hover:border-brand/60"
          >
            GitHub repository
          </a>
          <Link
            href="/docs/dev/selfdoc-website-publication"
            className="rounded-lg border border-border bg-card/50 p-4 text-sm font-semibold text-fg transition hover:border-brand/60"
          >
            SelfDoc website publication
          </Link>
        </div>
      </section>

      <section className="grid gap-6 rounded-lg border border-border bg-card/40 p-6 lg:grid-cols-[0.85fr_1.15fr]">
        <div>
          <p className="font-mono text-xs uppercase tracking-[0.24em] text-brand">research context</p>
          <h2 className="mt-3 text-2xl font-semibold tracking-tight">The xBase ecosystem is still alive.</h2>
          <p className="mt-4 leading-7 text-muted">
            x64base belongs in the xBase conversation, but it is not a claim to replace every
            compiler, migration tool, DBF library, or commercial modernization platform. It is a
            focused 64-bit DBF-style architecture experiment with a recognizable table workflow.
          </p>
          <Link
            href="/docs/engine/xbase-ecosystem-context"
            className="mt-5 inline-flex items-center gap-2 text-sm font-semibold text-brand hover:underline"
          >
            Read the ecosystem context
            <ArrowRight size={14} aria-hidden="true" />
          </Link>
          <Link
            href="/docs/engine/ecosystem-feature-comparison"
            className="mt-3 inline-flex items-center gap-2 text-sm font-semibold text-brand hover:underline"
          >
            View the feature comparison
            <ArrowRight size={14} aria-hidden="true" />
          </Link>
        </div>
        <div className="grid gap-3 sm:grid-cols-3">
          <div className="rounded-lg border border-border bg-bg/30 p-4">
            <div className="font-mono text-xs uppercase text-muted">ecosystem</div>
            <p className="mt-3 text-sm leading-6 text-fg">
              Open-source, commercial, migration, DBF-engine, and legacy branches all still matter.
            </p>
          </div>
          <div className="rounded-lg border border-border bg-bg/30 p-4">
            <div className="font-mono text-xs uppercase text-muted">constraint</div>
            <p className="mt-3 text-sm leading-6 text-fg">
              Classic DBF-family formats carry structural assumptions from earlier computing eras.
            </p>
          </div>
          <div className="rounded-lg border border-border bg-bg/30 p-4">
            <div className="font-mono text-xs uppercase text-muted">approach</div>
            <p className="mt-3 text-sm leading-6 text-fg">
              x64base uses its own metadata and documentation infrastructure to describe,
              validate, and increasingly prove itself.
            </p>
          </div>
          <div className="rounded-lg border border-border bg-bg/30 p-4 sm:col-span-3">
            <div className="flex items-center gap-2 font-mono text-xs uppercase text-muted">
              <BarChart3 size={14} aria-hidden="true" />
              comparison
            </div>
            <p className="mt-3 text-sm leading-6 text-fg">
              A feature matrix compares x64base with Harbour, xHarbour, Alaska Xbase++, XSharp,
              dBASE tools, and Python DBF libraries without overstating active-beta work.
            </p>
          </div>
          <div className="rounded-lg border border-border bg-bg/30 p-4 sm:col-span-3">
            <div className="flex items-center gap-2 font-mono text-xs uppercase text-muted">
              <LayoutPanelTop size={14} aria-hidden="true" />
              planned lane
            </div>
            <p className="mt-3 text-sm leading-6 text-fg">
              DotTalk++ can script database workflows today; the Application UI DSL lane explores
              menus, windows, dialogs, controls, and event handlers for future TUI/GUI targets.
            </p>
          </div>
        </div>
      </section>

      <section className="grid gap-4 md:grid-cols-2">
        <Link href="/docs/labtalk/selfdoc-lane" className="rounded-lg border border-border bg-card/70 p-6 transition hover:border-brand/60">
          <ScrollText className="h-6 w-6 text-orange" aria-hidden="true" />
          <h2 className="mt-4 text-xl font-semibold tracking-tight">Co-development documentation</h2>
          <p className="mt-2 leading-7 text-muted">
            SelfDoc and the Master Documentation Organizer are part of the engine’s working loop, not a
            separate after-the-fact publishing process.
          </p>
        </Link>
        {lanes.map((lane) => {
          const Icon = lane.icon;
          return (
            <Link
              key={lane.href}
              href={lane.href}
              className="rounded-lg border border-border bg-card/70 p-6 transition hover:border-brand/60"
            >
              <Icon className="h-6 w-6 text-orange" aria-hidden="true" />
              <h2 className="mt-4 text-xl font-semibold tracking-tight">{lane.title}</h2>
              <p className="mt-2 leading-7 text-muted">{lane.text}</p>
            </Link>
          );
        })}
      </section>

    </div>
  );
}
