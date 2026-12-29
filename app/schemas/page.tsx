import redrawnParts from "@/diagrams/redrawn-parts.json";
import type { Metadata } from "next";
import Link from "@/components/StaticLink";
import { Diagram } from "@/components/Diagram";
import moduleDiagrams from "@/config/cascade-module-diagrams.json";
import { ArrowRight, Database, GitBranch, Layers3 } from "lucide-react";
import {
  CATEGORY_BLURB,
  CATEGORY_TITLE,
  type CatalogFamily,
  fmt,
  loadSchemaCatalog,
  relationCount
} from "@/lib/schema-catalog";

/* Every count on this page comes from public/artifacts/schema-catalog-v1.json
 * (DQ-0040), written by scripts/derive-schema-catalog-authority.mjs from the
 * engine tree's labtalk/registries/schema_catalog_v1.json: measured from the
 * data by tools/fullstack_docs/measure_test_schemas.py. The only typed list is
 * the Cascade module grouping below, and the build refuses it if it names a
 * table the measurement does not have, or misses one it does. */

export const metadata: Metadata = {
  title: "Database Schema Catalog",
  description:
    "A public catalog of Cascade ERP, MCC, HELP, metadata, governance, documentation, and teaching database schemas.",
};

const groups = [
  {
    name: "Finance",
    tables: ["GL_Accounts", "GL_Journal", "AP_Invoices", "AP_Payments", "AR_Invoices", "AR_Payments"],
  },
  {
    name: "Sales",
    tables: ["Customers", "Sales_Orders", "SO_Lines", "Price_Lists", "Shipments", "Shipment_Lines"],
  },
  {
    name: "Procurement",
    tables: ["Vendors", "Vendor_Items", "Purchase_Orders", "PO_Lines", "Receiving"],
  },
  {
    name: "Inventory",
    tables: ["Items", "Warehouses", "Stock_Levels", "Inventory_Movements"],
  },
  {
    name: "Manufacturing",
    tables: ["BOM_Headers", "BOM_Details", "Routings", "Work_Centers", "Work_Orders", "WO_Operations", "WO_Materials"],
  },
  { name: "Quality", tables: ["Quality_Tests", "Quality_Results"] },
  {
    name: "People",
    tables: ["Departments", "Employees", "Payroll_Runs", "Time_Cards"],
  },
];

/* The engine and flavor key for the "at a glance" table: what the short names in
 * each family's `engines` list (test_schemas.yaml) mean. Definitions only; no
 * counts. From the 2026-12-16 databases-and-schemas inventory. */
const ENGINE_KEY: [string, string][] = [
  ["x64", "x64base native DBF, with DTX memo files"],
  ["x32 / VFP / dBASE III / FoxPro 2.6", "older DBF formats the engine reads"],
  ["CDX / CNX / INX", "index containers"],
  ["LMDB", "LMDB index environments (*.cdx.d)"],
  ["ODBC", "both x64base ODBC drivers (nolmdb and lmdb) serve any x64 folder"],
  ["SQLite / DuckDB / MS Access / SQL Server", "outside engines used as the answer key (oracles and twins)"]
];

const CASCADE_ID = "schema.cascade_erp";

function cascadeFacts(families: CatalogFamily[]) {
  const cascade = families.find((f) => f.id === CASCADE_ID);
  if (!cascade) throw new Error(`/schemas: ${CASCADE_ID} is missing from schema-catalog-v1.json`);
  const tables = cascade.tables.filter((t) => t.kind !== "view").map((t) => t.name);
  const views = cascade.tables.filter((t) => t.kind === "view").map((t) => t.name);
  const grouped = groups.flatMap((g) => g.tables);
  const missing = tables.filter((t) => !grouped.includes(t));
  const extra = grouped.filter((t) => !tables.includes(t));
  if (missing.length || extra.length) {
    throw new Error(
      `/schemas: the Cascade module grouping drifted from the measurement. ` +
        `Not grouped: ${missing.join(", ") || "-"}; grouped but not measured: ${extra.join(", ") || "-"}.`
    );
  }
  return { cascade, tables, views, relations: relationCount(cascade) };
}

function FamilyCard({ f }: { f: CatalogFamily }) {
  const tables = f.measured.tables ?? f.tables.length;
  return (
    <Link
      href={`/schemas/${f.slug}`}
      className="group flex flex-col rounded-lg border border-border bg-card/50 p-4 transition-colors hover:border-brand"
    >
      <div className="flex items-start justify-between gap-3">
        <h4 className="font-semibold text-fg">{f.name}</h4>
        <span className="whitespace-nowrap rounded-full border border-border px-2 py-1 font-mono text-[10px] text-brand">
          {tables} tables{f.measured.views ? ` + ${f.measured.views} views` : ""}
          {typeof f.measured.rows === "number" ? `, ${fmt(f.measured.rows)} rows` : ""}
        </span>
      </div>
      <p className="mt-3 text-sm leading-6 text-muted">{f.purpose}</p>
      {f.engines.length ? (
        <p className="mt-3 font-mono text-[11px] text-muted">{f.engines.join(" / ")}</p>
      ) : null}
      <span className="mt-auto inline-flex items-center gap-1 pt-3 text-xs font-semibold text-brand group-hover:underline">
        Tables, fields, indexes and relations <ArrowRight size={12} aria-hidden="true" />
      </span>
    </Link>
  );
}


const catalogParts = redrawnParts["database-ecology-schema-catalog"];

export default function SchemasPage() {
  const catalog = loadSchemaCatalog();
  const { cascade, tables: cascadeTables, views, relations } = cascadeFacts(catalog.families);
  return (
    <div className="space-y-12">
      <header className="max-w-4xl border-b border-border pb-8">
        <p className="font-mono text-xs uppercase tracking-[0.24em] text-brand">database schema catalog</p>
        <h1 className="mt-3 text-3xl font-semibold tracking-tight md:text-4xl">
          The database ecology, family by family.
        </h1>
        <p className="mt-4 leading-7 text-muted">
          Cascade ERP is one governed teaching system, not the whole estate. This page also catalogs
          the MCC datasets, HELP, runtime metadata, identity and AI stores, DataDict, documentation
          catalogs, localization tables, applications, and fixtures. Counts are measured local
          snapshots; they describe schema families rather than claiming every replica is a separate
          logical database.
        </p>
        <div className="mt-6 flex flex-wrap gap-3">
          <Link href="/docs/labtalk/database-evolution" className="inline-flex items-center gap-2 text-sm font-semibold text-brand hover:underline">
            Database evolution lesson <ArrowRight size={14} aria-hidden="true" />
          </Link>
          <Link href="/docs/engine/architecture" className="inline-flex items-center gap-2 text-sm font-semibold text-brand hover:underline">
            Engine architecture <ArrowRight size={14} aria-hidden="true" />
          </Link>
        </div>
      </header>

      <section>
        <p className="font-mono text-xs uppercase tracking-[0.22em] text-brand">featured relational system</p>
        <h2 className="mt-2 text-3xl font-semibold tracking-tight">Cascade ERP dual-carrier schema</h2>
        <Link href={`/schemas/${cascade.slug}`} className="mt-3 inline-flex items-center gap-2 text-sm font-semibold text-brand hover:underline">
          Every Cascade table with its fields, indexes and relations <ArrowRight size={14} aria-hidden="true" />
        </Link>
      </section>

      <section className="grid gap-4 sm:grid-cols-3">
        {[
          [String(cascadeTables.length), "relational tables", Database],
          [String(relations), "foreign-key field edges", GitBranch],
          [String(views.length), "analytical views", Layers3],
        ].map(([value, label, Icon]) => {
          const MetricIcon = Icon as typeof Database;
          return (
            <div key={String(label)} className="rounded-lg border border-border bg-card/60 p-5">
              <MetricIcon className="h-5 w-5 text-brand" aria-hidden="true" />
              <div className="mt-4 font-mono text-3xl text-fg">{String(value)}</div>
              <div className="mt-1 text-sm text-muted">{String(label)}</div>
            </div>
          );
        })}
      </section>

      <section className="space-y-5">
        <div>
          <p className="font-mono text-xs uppercase tracking-[0.22em] text-brand">Mermaid -&gt; SVG</p>
          <h2 className="mt-2 text-3xl font-semibold tracking-tight">Relational schema by working module</h2>
          <p className="mt-3 max-w-4xl leading-7 text-muted">
            This readable system map names every table and shows the principal cross-module paths.
            Field-level foreign keys remain in the governed dual-schema contract; the public map
            avoids turning a {relations}-edge schema into an unreadable wall of lines.
          </p>
        </div>
        <div className="mx-auto max-w-3xl">
          <Diagram
            src={moduleDiagrams.overview}
            alt={`The ${moduleDiagrams.modules.length} modules of the Cascade ERP schema and which module links to which: ${moduleDiagrams.modules
              .map((m) => `${m.name} (${m.tables} tables)`)
              .join(", ")}`}
          />
          <p className="mt-2 text-sm text-muted">
            The modules, and which links to which. Each module has its own drawing below: what feeds it is on the left, what it feeds is on the right. All of them on{" "}
            <a href="/images/schemas/cascade-erp-module-schema-v1.svg" className="font-medium text-brand hover:underline">
              one large drawing
            </a>
            .
          </p>
        </div>
        <div className="mx-auto max-w-4xl space-y-8">
          {moduleDiagrams.modules.map((m) => (
            <figure key={m.id} id={`module-${m.id}`} className="scroll-mt-24">
              <figcaption className="mb-2">
                <span className="text-lg font-semibold tracking-tight">{m.name}</span>{" "}
                <span className="text-sm text-muted">
                  {m.tables} tables. {m.fedBy.length ? `Fed by ${m.fedBy.join(", ")}. ` : ""}
                  {m.feeds.length ? `Feeds ${m.feeds.join(", ")}.` : ""}
                </span>
              </figcaption>
              <Diagram
                src={m.src}
                alt={`${m.name} module: its ${m.tables} tables${m.linksTo.length ? ` and their links to ${m.linksTo.join(", ")}` : ""}`}
              />
            </figure>
          ))}
        </div>
      </section>

      <section className="space-y-5">
        <div>
          <p className="font-mono text-xs uppercase tracking-[0.22em] text-brand">carrier contract</p>
          <h2 className="mt-2 text-3xl font-semibold tracking-tight">SQLite authority and x64base mirror</h2>
          <p className="mt-3 max-w-4xl leading-7 text-muted">
            Structural parity is visible without claiming identical native capabilities. SQLite
            retains foreign-key, CHECK and view-SQL semantics (foreign keys are enforced when a
            connection turns them on). The x64base side carries 43 inspectable X64 DBFs: 34 table
            projections with native primary keys and 9 read-only view snapshots. Sidecars preserve
            what DBF does not enforce: the 58 foreign-key relations, CHECK constraints, defaults and
            view SQL.
          </p>
        </div>
        <Diagram fit src="/images/redrawn/cascade-dual-carrier-schema.svg" alt="Read-only SQLite schema inspection flowing through the dual-carrier contract into x64base DBF projections and sidecars" />
      </section>

      <section>
        <h2 className="text-3xl font-semibold tracking-tight">All {cascadeTables.length} tables</h2>
        <div className="mt-5 grid gap-4 md:grid-cols-2 lg:grid-cols-3">
          {groups.map((group) => (
            <div key={group.name} className="rounded-lg border border-border bg-card/50 p-5">
              <h3 className="font-semibold text-fg">{group.name}</h3>
              <ul className="mt-3 space-y-1 font-mono text-xs leading-5 text-muted">
                {group.tables.map((table) => <li key={table}>{table}</li>)}
              </ul>
            </div>
          ))}
        </div>
      </section>

      <section className="rounded-lg border border-border bg-card/40 p-6">
        <h2 className="text-2xl font-semibold tracking-tight">{views.length} analytical views</h2>
        <div className="mt-4 grid gap-2 sm:grid-cols-2 lg:grid-cols-3">
          {views.map((view) => (
            <div key={view} className="rounded-md border border-border bg-bg/30 px-3 py-2 font-mono text-xs text-muted">
              {view}
            </div>
          ))}
        </div>
        <p className="mt-5 text-sm leading-6 text-muted">
          In SQLite these remain executable views. In the x64base teaching mirror they are labeled
          materialized snapshots, not silently presented as live relational views.
        </p>
      </section>

      <section id="schema-catalog" className="space-y-6 border-t border-border pt-10">
        <div>
          <p className="font-mono text-xs uppercase tracking-[0.22em] text-brand">every schema, measured</p>
          <h2 className="mt-2 text-3xl font-semibold tracking-tight">
            {catalog.totals.families} schemas and catalogs, {fmt(catalog.totals.tables)} tables
          </h2>
          <p className="mt-3 max-w-4xl leading-7 text-muted">
            Cascade is one system among many. These are the test and benchmark schemas, the
            teaching databases, the development fixtures, and the engine&apos;s own system catalogs.
            Open a card to see every table with its fields, indexes and relations. Nothing here is
            typed by hand: each count, field and relation is measured from the data (DBF headers,
            SQLite catalogs, DDL files) at engine commit{" "}
            <span className="font-mono">{catalog.engine.commit_short}</span>, and rows come from
            DBF headers or SQLite (a DBF header count includes deleted records). Benchmark results
            are on the{" "}
            <Link href="/docs/engine/pinocchio-benchmarks" className="text-brand hover:underline">
              Pinocchio benchmarks
            </Link>{" "}
            page; the two MCC copies are explained under{" "}
            <Link href="/docs/labtalk/overview#two-college-workspaces-distinct-but-linked" className="text-brand hover:underline">
              two college workspaces
            </Link>.
          </p>
        </div>

        <div id="by-category" className="scroll-mt-24 space-y-4">
          <h3 className="text-xl font-semibold tracking-tight text-fg">
            At a glance: every database by category
          </h3>
          <p className="max-w-4xl text-sm leading-6 text-muted">
            The same {catalog.totals.families} families as the cards below, one line each: where
            the data lives in the engine tree and the engines and flavors it runs on or is checked
            against. Measured at engine commit{" "}
            <span className="font-mono">{catalog.engine.commit_short}</span> on{" "}
            {catalog.engine.commit_date}.
          </p>
          <dl className="grid gap-x-6 gap-y-2 rounded-lg border border-border bg-bg/30 p-4 text-xs leading-5 text-muted sm:grid-cols-2">
            {ENGINE_KEY.map(([term, meaning]) => (
              <div key={term}>
                <dt className="inline font-mono font-semibold text-fg">{term}</dt>{" "}
                <dd className="inline">{meaning}</dd>
              </div>
            ))}
          </dl>
          <div className="overflow-x-auto rounded-lg border border-border">
            <table className="w-full min-w-[760px] text-left text-sm">
              <thead className="bg-card/60 font-mono text-[11px] uppercase tracking-[0.12em] text-muted">
                <tr>
                  <th className="px-3 py-2">Database or catalog</th>
                  <th className="px-3 py-2">Tables</th>
                  <th className="px-3 py-2">Where</th>
                  <th className="px-3 py-2">Engines / flavors</th>
                </tr>
              </thead>
              {catalog.categories.map((cat) => {
                const fams = catalog.families.filter((f) => f.category === cat);
                if (!fams.length) return null;
                return (
                  <tbody key={cat} className="border-t border-border">
                    <tr>
                      <th colSpan={4} className="bg-card/30 px-3 py-2 font-mono text-xs uppercase tracking-[0.16em] text-orange">
                        {CATEGORY_TITLE[cat] ?? cat}
                      </th>
                    </tr>
                    {fams.map((f) => (
                      <tr key={f.id} className="border-t border-border/60 align-top">
                        <td className="px-3 py-2">
                          <Link href={`/schemas/${f.slug}`} className="font-semibold text-fg hover:text-brand hover:underline">
                            {f.name}
                          </Link>
                        </td>
                        <td className="whitespace-nowrap px-3 py-2 font-mono text-xs text-muted">
                          {f.measured.tables ?? f.tables.length}
                          {f.measured.views ? ` + ${f.measured.views} views` : ""}
                        </td>
                        <td className="px-3 py-2 font-mono text-xs text-muted">
                          {f.lives || f.tables.map((t) => t.where).filter(Boolean).map((w) => w!.replace(/\/[^/]*$/, "")).filter((w, i, a) => a.indexOf(w) === i).join(", ") || "-"}
                        </td>
                        <td className="px-3 py-2 font-mono text-xs text-muted">{f.engines.join(" / ") || "-"}</td>
                      </tr>
                    ))}
                  </tbody>
                );
              })}
            </table>
          </div>
        </div>
        <div className="space-y-8">
          {catalog.categories.map((cat) => {
            const fams = catalog.families.filter((f) => f.category === cat);
            if (!fams.length) return null;
            return (
              <div key={cat} id={cat === "testing" ? "test-and-benchmark-schemas" : `schemas-${cat}`} className="scroll-mt-24">
                <h3 className="font-mono text-sm uppercase tracking-[0.16em] text-orange">
                  {CATEGORY_TITLE[cat] ?? cat}
                </h3>
                {CATEGORY_BLURB[cat] ? <p className="mt-1 text-sm text-muted">{CATEGORY_BLURB[cat]}</p> : null}
                <div className="mt-3 grid gap-3 md:grid-cols-2 lg:grid-cols-3">
                  {fams.map((f) => <FamilyCard key={f.id} f={f} />)}
                </div>
              </div>
            );
          })}
        </div>
        {/* Restored under the catalog cards (owner 2026-12-19, DDECOLOGY-029:
          * "Put it back on /schemas"); markup as it stood before e9f8816d3. */}
        {catalogParts.map((part, i) => (
          <div key={part.src} className="space-y-2">
            {i > 0 ? <p className="text-sm font-semibold text-fg">{part.title}</p> : null}
            <Diagram fit src={part.src} alt={i === 0 ? "Overview of the parts. Database schema catalog showing MCC, HELP, metadata, identity, AI-BBS, AI Portal, DataDict, documentation, locale, application, and fixture families" : part.title} />
          </div>
        ))}
        <p className="text-sm text-muted">
          A box with a dashed outline belongs to another part.{" "}
          <a className="text-accent underline" href="/images/redrawn/database-ecology-schema-catalog.svg">The whole drawing in one picture</a>.
        </p>
        <div className="rounded-lg border border-border bg-bg/30 p-5 text-sm leading-6 text-muted">
          <strong className="text-fg">What is not here:</strong> the identity and access-control
          tables (members, roles, grants, tokens) are never published. LMDB environments, CDX and
          CNX are derived index carriers: they are inventoried and governed, but they are not
          promoted here as independent table schemas. Backups, proof copies, and browser-profile
          SQLite files are likewise excluded.
          <p className="mt-3">
            <strong className="text-fg">Also in the tree, not cataloged as schemas</strong> (as of
            2026-12-17): scratch tables that regression specs create and erase (<span className="font-mono">dbf/sandbox</span>, the loose test tables at the top of{" "}
            <span className="font-mono">dbf/</span>, <span className="font-mono">import/</span>,{" "}
            <span className="font-mono">tmp/</span>); the field-rules fixture, whose tables exist
            only while its specs run (its rules are on the{" "}
            <Link href="/schemas/catalog-per-database" className="text-brand hover:underline">per-database catalog</Link>{" "}
            card); saved workspaces and minidbs, which are rows of the{" "}
            <Link href="/schemas/catalog-workspace-catalog" className="text-brand hover:underline">workspace catalog</Link>;
            and two demos with no tables of their own: the COBOL demo reads a fixed-record export of
            STUDENTS, and the Hangman match runs over the BBS.
          </p>
          <p className="mt-3">
            <strong className="text-fg">Known untidiness</strong> (as of 2026-12-17): the data
            dictionary still has two table sets side by side (the short DD* names and the
            DATA_DICTIONARY_* long names), and Cascade is kept twice (<span className="font-mono">systems/cascade_erp</span> and{" "}
            <span className="font-mono">dbf/cascade_dbf</span>).
          </p>
        </div>
      </section>

      <section className="space-y-6 border-t border-border pt-10">
        <div>
          <p className="font-mono text-xs uppercase tracking-[0.22em] text-brand">the inversion</p>
          <h2 className="mt-2 text-3xl font-semibold tracking-tight">A table of databases</h2>
          <p className="mt-3 max-w-4xl leading-7 text-muted">
            Every schema above describes a database made of tables. The catalog described here is the
            other way round: <strong className="text-fg">a table whose rows are databases</strong>.
            Not a registry that points at databases living elsewhere -- rows that carry them.
          </p>
        </div>

        <div className="space-y-4 text-[15px] leading-7 text-muted">
          <p>
            The <span className="font-mono text-fg">WORKSPACES</span> catalog is an ordinary x64 table
            with an ordinary memo field. Each row is one saved workspace: a unique id, the human name
            you load it by, the flavor and format measured at save time, size, lineage to the row it
            superseded, who saved it and when, and the roots its tables lived under. The memo field
            holds the payload. What varies is how much of the database that payload is:
          </p>
          <ul className="ml-5 list-disc space-y-2">
            <li>
              <strong className="text-fg">A posture</strong> -- which tables, which indexes, which tag
              orders, which relations, and where each cursor sat. Roughly a kilobyte for a
              thirteen-table system. The tables stay on disk; the row describes how to stand them up.
            </li>
            <li>
              <strong className="text-fg">A mini-database</strong> -- the posture <em>plus</em> every
              table's bytes and every attached index's bytes, in one binary-safe container. Ninety-four
              kilobytes for the same thirteen-table system. Nothing stays on disk; the row
              <em> is </em>the database, and it can be stood up into memory with no disk source at all.
            </li>
          </ul>
          <p>
            That is the inversion worth sitting with. A database normally contains tables; here a table
            contains databases, versioned by the same append-only history the engine gives any other
            table, attributed to a real member, and verified byte-for-byte when written. Ordinary
            database machinery -- rows, a memo field, a record lock, an append -- turns out to be enough
            to hold databases, because nothing in the memo layer ever asked what it was storing.
          </p>
        </div>

        <div className="rounded-lg border border-border bg-card/40 p-6">
          <h3 className="text-xl font-semibold tracking-tight text-fg">Why there is a Cascade-sized limit</h3>
          <div className="mt-3 space-y-4 text-[15px] leading-7 text-muted">
            <p>
              A mini-database is deliberately <em>mini</em>, and Cascade -- 34 tables, 43 work areas --
              is roughly the shape of the ceiling. Three real budgets set it, none of them arbitrary:
            </p>
            <ul className="ml-5 list-disc space-y-2">
              <li>
                <strong className="text-fg">Work areas.</strong> A hydrated workspace occupies engine
                work-area slots, and the slot table is allocated eagerly rather than on demand. The
                budget is a build-time vector, measured rather than guessed, and every simultaneous
                workspace draws from the same pool.
              </li>
              <li>
                <strong className="text-fg">Memory.</strong> Hydration puts the whole payload in RAM
                twice at the moment of transfer -- once as the memo string, once as the virtual-disk
                files. A container that would exceed the RAM budget must be refused, not attempted.
              </li>
              <li>
                <strong className="text-fg">Honest carriage.</strong> Some things cannot ride at all:
                LMDB index environments must map a real operating-system file, so they stay on disk by
                contract rather than by preference.
              </li>
            </ul>
            <p>
              The governing rule is the house growth doctrine -- <em>strict first, then dynamic</em>.
              A fixed, stated ceiling that refuses clearly beats an elastic one that degrades
              mysteriously, and the elastic version is only earned once the fixed one has been
              measured against real systems. Cascade is that measuring stick: big enough to be a real
              ERP, small enough to prove the mechanism, and the reason a size-governance seam
              (estimated hydration cost per row) exists as a column in the catalog before it exists as
              an enforcement.
            </p>
          </div>
        </div>
      </section>
    </div>
  );
}
