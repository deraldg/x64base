import { Enlarge } from "@/components/Enlarge";
import type { Metadata } from "next";
import Link from "@/components/StaticLink";
import { ArrowRight } from "lucide-react";
import { SampleCompanies } from "@/components/SampleCompanies";
import { homeCards } from "@/lib/home-cards";
import { doors } from "@/lib/site-map";

// SANDBOX. A cover page written from the site's own mission, not from its
// page counts. Its order follows what the site says it is for:
//   1. the public identity (about/mission-vision)
//   2. three journeys into one evidence system (same page)
//   3. the story of data systems (the storyboard)
//   4. one engine, many ways in (products/suite)
//   5. glass but real: what has been measured (pinocchio-benchmarks)
//   6. the campus: step inside a sample company
//   7. the doors, and what is new
// The doors, companies and "new" cards come from lists. The sentences quoted
// from the mission and the three measured results are typed here once and
// belong in the facts file when the plan's facts stage is built.
// The real cover page (app/page.tsx) is unchanged.

export const metadata: Metadata = {
  title: { absolute: "x64base: a glass-box database engine for building and teaching data systems" },
  description:
    "x64base is building a glass-but-real Laboratory Campus: a database engine that works as a product and stays open enough to teach from."
};

const journeys = [
  {
    who: "Learner",
    path: "concept, example, data, command, observation, proof, lesson",
    links: [
      { label: "Step inside a sample company", href: "/products/labtalk" },
      { label: "A guided lesson", href: "/docs/labtalk/lesson-records-fields-tables" },
      { label: "The story of data systems", href: "/docs/labtalk/cases-storyboard" }
    ]
  },
  {
    who: "Developer",
    path: "request, source, change, test, proof, documentation, publication",
    links: [
      { label: "Quickstart", href: "/docs/getting-started/quickstart" },
      { label: "The suite: one engine, many ways in", href: "/products/suite" },
      { label: "How it is built", href: "/docs/dev/recursive-co-development" }
    ]
  },
  {
    who: "AI collaborator",
    path: "task, curated context, constraints, action, verification, closeout",
    links: [
      { label: "AI portal (alpha, experimental)", href: "/docs/labtalk/ai-portal" },
      { label: "AI views", href: "/AI/index.html" },
      { label: "Current project truth", href: "/docs/dev/project-truth" }
    ]
  }
];

const waysIn = [
  { label: "Command shell, text screens and windows", note: "DotTalk++, ArcticTalk and the Workbench", href: "/products/dottalk" },
  { label: "Client and server", note: "the SQL server and its clients, alpha", href: "/products/suite#servers" },
  { label: "ODBC and JDBC drivers", note: "Excel, Access, LibreOffice, .NET and Java", href: "/products/odbc" },
  { label: "Python", note: "pydottalk opens tables directly", href: "/docs/engine/python-integration" },
  { label: "Windows, Linux and Android", note: "Windows is the released build", href: "/docs/getting-started/installation" },
  { label: "IBM Z mainframes", note: "passing under emulation, not yet on real hardware", href: "/docs/engine/pinocchio-benchmarks#byte-order-and-ibm-mainframes" }
];

const measured = [
  { claim: "Past the 2 GB barrier, for record addressing", href: "/docs/engine/pinocchio-benchmarks#becoming-a-real-boy" },
  { claim: "Running on IBM Z (s390x), under emulation", href: "/docs/engine/pinocchio-benchmarks#byte-order-and-ibm-mainframes" },
  { claim: "The TPC-derived runs answer correctly, and every one is slower", href: "/docs/engine/pinocchio-benchmarks#scorecard" }
];

const panels = [1, 2, 3, 4, 5, 6, 7, 8].map((n) => `/images/labtalk/storyboard/storyboard-panel-0${n}.jpg`);

export default function CoverPage() {
  const all = doors();
  return (
    <div className="space-y-14">
      <section className="grid items-center gap-10 lg:grid-cols-[1fr_1fr]">
        <div className="max-w-2xl">
          <p className="font-mono text-xs uppercase tracking-[0.24em] text-brand">x64base</p>
          <h1 className="mt-4 text-4xl font-semibold tracking-tight text-fg md:text-5xl">
            A glass-box database engine for building and teaching data systems.
          </h1>
          <p className="mt-5 text-lg leading-8 text-muted">
            x64base is building a glass-but-real Laboratory Campus where the database is infrastructure and subject,
            DotTalk++ is the teaching language, documentation is executable institutional memory, and development itself
            becomes proof-backed curriculum.
          </p>
          <p className="mt-3 text-sm text-muted">
            More than a product, but not less than one.{" "}
            <Link href="/about/mission-vision" className="font-semibold text-brand hover:underline">Mission and vision</Link>
          </p>
          <p className="mt-6 flex flex-wrap items-center gap-x-4 gap-y-2">
            <a
              href="https://try.x64base.ai/sql"
              target="_blank"
              rel="noreferrer"
              className="inline-flex items-center gap-2 rounded-lg border border-brand px-4 py-2 font-semibold text-brand transition hover:bg-brand/10"
            >
              Try it live <ArrowRight size={16} aria-hidden="true" />
            </a>
            <span className="text-sm text-muted">
              Run SQL on a sample company in your browser.{" "}
              <Link href="/docs/engine/client-and-server#try-it-live" className="font-semibold text-brand hover:underline">How it works</Link>
            </span>
          </p>
        </div>
        <a href="/images/story/x64base-glass-engine.png">
          {/* eslint-disable-next-line @next/next/no-img-element */}
          <img
            src="/images/story/x64base-glass-engine.png"
            alt="The x64base Glass Engine: a transparent cutaway showing DBF work areas, record pointers, index lanes, commit, rollback, a transaction log, and CLI, TUI, GUI, and API ports"
            width={1672}
            height={941}
            className="w-full rounded-2xl border border-border shadow-soft"
          />
        </a>
      </section>

      <section aria-labelledby="journeys">
        <h2 id="journeys" className="text-2xl font-semibold tracking-tight">One campus, three journeys</h2>
        <p className="mt-2 text-muted">Different entrances into the same evidence.</p>
        <ul className="mt-5 grid gap-5 md:grid-cols-3">
          {journeys.map((j) => (
            <li key={j.who} className="rounded-2xl border border-border bg-card/70 p-5 shadow-soft">
              <h3 className="text-lg font-semibold tracking-tight">{j.who}</h3>
              <p className="mt-1 font-mono text-xs leading-5 text-muted">{j.path}</p>
              <ul className="mt-4 space-y-2 text-sm">
                {j.links.map((l) => (
                  <li key={l.href}>
                    <Link href={l.href} className="inline-flex items-center gap-2 font-semibold text-brand hover:underline">
                      {l.label} <ArrowRight size={14} aria-hidden="true" />
                    </Link>
                  </li>
                ))}
              </ul>
            </li>
          ))}
        </ul>
      </section>

      <section aria-labelledby="storyboard">
        <h2 id="storyboard" className="text-2xl font-semibold tracking-tight">The story of data systems</h2>
        <p className="mt-2 max-w-3xl text-muted">
          Database systems are not only commands and formats. They are stories about records, people, operations,
          mistakes, evidence, recovery, and learning: punch cards and COBOL, a mainframe pay system, CODASYL, xBase, local
          applications, ERP, and this engine.{" "}
          <Link href="/docs/labtalk/cases-storyboard" className="font-semibold text-brand hover:underline">Open the storyboard</Link>
        </p>
        <div className="mt-5 grid grid-cols-2 gap-3 md:grid-cols-4">
          {panels.map((src, i) => (
            <Enlarge key={src} src={src} alt={i === 0 ? "Storyboard title panel" : `Storyboard panel ${i} of 7`} width={960} height={540} className="overflow-hidden rounded-xl border border-border" />
          ))}
        </div>
      </section>

      <section aria-labelledby="ways-in" className="grid gap-8 lg:grid-cols-[1.1fr_0.9fr]">
        <div>
          <h2 id="ways-in" className="text-2xl font-semibold tracking-tight">One engine, many ways in</h2>
          <p className="mt-2 text-muted">
            The shell, the windows, the drivers and the servers all run the same engine code, so they can work on the same
            tables. The pieces are not equally ready, and{" "}
            <Link href="/products/suite" className="font-semibold text-brand hover:underline">the suite page</Link> says which is which.
          </p>
          <ul className="mt-5 divide-y divide-border rounded-2xl border border-border bg-card/40">
            {waysIn.map((w) => (
              <li key={w.label} className="px-4 py-3">
                <Link href={w.href} className="font-medium text-fg hover:text-brand">{w.label}</Link>
                <span className="ml-2 text-sm text-muted">{w.note}</span>
              </li>
            ))}
          </ul>
        </div>
        <a href="/images/engine/x64base-suite-map-v1.svg" data-diagram="/images/engine/x64base-suite-map-v1.svg" title="Open large to read, drag and zoom" className="block self-start overflow-hidden rounded-2xl border border-border bg-white p-3">
          {/* eslint-disable-next-line @next/next/no-img-element */}
          <img
            src="/images/engine/x64base-suite-map-v1.svg"
            alt="Map of the x64base suite: other programs reach the engine through the ODBC driver and pydottalk, the sample app through the SQL server or directly, and the Workbench, shell and text UI directly"
            className="h-auto w-full"
          />
        </a>
      </section>

      <section aria-labelledby="proof" className="rounded-2xl border border-border bg-card/40 p-6">
        <h2 id="proof" className="text-2xl font-semibold tracking-tight">Glass but real</h2>
        <p className="mt-2 max-w-3xl text-muted">
          Is it a real database, or just teaching code? We do not argue it. We measure x64base against mature systems and
          publish the result either way.
        </p>
        <ul className="mt-5 grid gap-4 md:grid-cols-3">
          {measured.map((m) => (
            <li key={m.claim} className="rounded-lg border border-border bg-card/70 p-4 text-sm">
              <Link href={m.href} className="font-semibold text-fg hover:text-brand">{m.claim}</Link>
            </li>
          ))}
        </ul>
        <p className="mt-4 text-sm">
          <Link href="/docs/engine/proven-capabilities" className="font-semibold text-brand hover:underline">Proven capabilities</Link>
          <span className="mx-2 text-muted">·</span>
          <Link href="/docs/engine/pinocchio-benchmarks" className="font-semibold text-brand hover:underline">Pinocchio benchmarks</Link>
          <span className="mx-2 text-muted">·</span>
          <Link href="/challenge" className="font-semibold text-brand hover:underline">The challenge</Link>
        </p>
      </section>

      <SampleCompanies />

      <section aria-labelledby="doors">
        <h2 id="doors" className="text-2xl font-semibold tracking-tight">Everything on the site</h2>
        <ul className="mt-5 grid gap-4 sm:grid-cols-2 lg:grid-cols-4">
          {all.map((d) => (
            <li key={d.id} className="relative rounded-2xl border border-border bg-card/70 p-5 shadow-soft transition hover:border-brand/60">
              <h3 className="text-lg font-semibold tracking-tight">
                <Link href={d.href} className="after:absolute after:inset-0">{d.label}</Link>
              </h3>
              <p className="mt-2 text-sm leading-6 text-muted">{d.blurb}</p>
            </li>
          ))}
        </ul>
      </section>

      <section aria-labelledby="new" className="rounded-2xl border border-border bg-card/40 p-5">
        <h2 id="new" className="text-2xl font-semibold tracking-tight">New in x64base</h2>
        <p className="mt-2 text-sm text-muted">
          The dated record is in <Link href="/news" className="font-semibold text-brand hover:underline">News</Link>.
        </p>
        <div className="mt-5 grid gap-4 md:grid-cols-2 lg:grid-cols-3">
          {homeCards.slice(0, 6).map((card) => (
            <a key={card.anchor_id} href={card.href} className="rounded-lg border border-border bg-card/70 p-5 shadow-soft transition hover:border-brand/60">
              <p className="font-mono text-xs text-muted">{card.kicker}</p>
              <h3 className="mt-2 text-lg font-semibold tracking-tight">{card.title}</h3>
              <p className="mt-2 text-sm leading-6 text-muted">{card.summary}</p>
            </a>
          ))}
        </div>
      </section>
    </div>
  );
}
